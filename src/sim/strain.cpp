// Purger strains (strain.h).

#include "sim/strain.h"
#include "sim/internal.h"
#include "sim/fitting.h"

#include <string>
#include <vector>

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

//                     name       role
//   hull  attack speed evasion turn firewall weapon infect bounty from weight
const StrainSpec kTable[kStrains] = {
	{ "Swarm", "A plain swarm: purge spikes at close range.",
		1.f, 1.f, 4.f, 0.f, 2.4f, 0, Weapon::PurgeSpike, 1.f, 150, 0, 6 },
	{ "Leech", "Frail and quick, but infects a subnet twice as fast. Delete it first.",
		0.55f, 0.6f, 4.6f, 0.15f, 2.8f, 0, Weapon::PurgeSpike, 2.2f, 120, 0, 3 },
	{ "Husk", "Slow and armoured, with a firewall: it soaks fire for the rest.",
		1.3f, 0.7f, 2.7f, 0.f, 1.3f, 10, Weapon::PurgeSpike, 0.6f, 260, 35, 2 },
	{ "Lancer", "Fires a purge lance from far off; fragile up close.",
		0.75f, 1.1f, 3.4f, 0.05f, 1.5f, 0, Weapon::PurgeLance, 0.8f, 200, 50, 2 },
	{ "Hex", "Hex spikes strip firewalls and leave thick corruption.",
		0.9f, 0.9f, 3.8f, 0.1f, 2.4f, 10, Weapon::HexSpike, 1.f, 220, 80, 2 },
	{ "Brood", "Thin-hulled. Compiles a mite every eighth round, and more swarms where it holds ground.",
		0.75f, 0.8f, 3.f, 0.f, 1.1f, 15, Weapon::PurgeSpike, 1.f, 300, 110, 1 },
	{ "Cruiser", "A missile cruiser: homing salvos from past your guns' reach. Slow to turn and fires only ahead; get on its flank.",
		1.4f, 1.1f, 2.7f, 0.f, 0.9f, 20, Weapon::PurgeMissile, 0.7f, 320, 130, 1 },
	{ "Bombarder", "Lobs purge shells that land a round later in a wide blast. Steer clear of the marks; up close it has only a purge spike.",
		1.5f, 1.2f, 2.4f, 0.f, 0.8f, 10, Weapon::PurgeShell, 0.6f, 280, 150, 1 },
};

} // namespace

const StrainSpec& strainSpec(Strain s) { return kTable[std::clamp(int(s), 0, kStrains - 1)]; }
const char* strainName(Strain s) { return strainSpec(s).name; }

Strain pickStrain(Rng& rng, int cycle)
{
	int total = 0;
	for (const StrainSpec& s : kTable)
		if (cycle >= s.from) total += s.weight;
	int roll = rng.below(total);
	for (int k = 0; k < kStrains; ++k) {
		const StrainSpec& s = kTable[k];
		if (cycle < s.from) continue;
		if (roll < s.weight) return Strain(k);
		roll -= s.weight;
	}
	return Strain::Swarm;
}

void detail::makePurger(World& w, Agent& a, Strain strain)
{
	const StrainSpec& s = strainSpec(strain);
	a.strain = strain;
	a.kind = AgentKind::Purger;
	a.faction = Faction::None;
	a.name = std::string(s.name) + " #" + std::to_string(w.nextSwarmNumber++);
	a.hull = a.maxHull = std::max(10, int(std::lround(float(60 + std::min(60, w.cycle)) * s.hull)));
	a.attack = std::max(3, int(std::lround(float(10 + std::min(10, w.cycle / 10)) * s.attack)));
	a.mounts = { { s.weapon } };
	if (strain == Strain::Bombarder) a.mounts.push_back({ Weapon::PurgeSpike });	// for what its shells cannot reach
	a.modules.clear();
	a.relics.clear();
	a.maxFirewall = s.firewall;
	a.speed = s.speed;
	a.evasion = s.evasion;
}

int purgerMark(const Agent& a) { return a.mounts.empty() ? 1 : std::max(1, a.mounts.front().tier); }

int purgerBounty(const Agent& a) { return strainSpec(a.strain).bounty * (2 + purgerMark(a) - 1) / 2; }

void detail::raisePurger(Agent& a, int mark)
{
	mark = std::clamp(mark, 1, 1 + kDigMax);
	for (int m = purgerMark(a); m < mark; ++m) {
		const float share = a.maxHull > 0 ? float(a.hull) / float(a.maxHull) : 1.f;
		a.maxHull = int(std::lround(float(a.maxHull) * kMarkHull));
		a.hull = std::max(1, int(std::lround(float(a.maxHull) * share)));
		a.attack = int(std::lround(float(a.attack) * kMarkAttack));
		a.maxFirewall += kMarkFirewall;
		for (Mount& mt : a.mounts) mt.tier = m + 1;
	}
}

bool detail::defended(const World& w, int subnet)
{
	if (w.subnets[size_t(subnet)].fleet > 0) return true;
	for (int id : w.agentsIn(subnet)) {
		const Agent& a = w.agents[size_t(id)];
		if ((a.kind == AgentKind::Player || a.kind == AgentKind::Ranger || a.kind == AgentKind::Wingman) && a.downTurns == 0) return true;
	}
	return false;
}

int digInIn(const World& w, int subnet)
{
	const Subnet& s = w.subnets[size_t(subnet)];
	if (s.deep || s.dug >= kDigMax || w.countIn(subnet, AgentKind::Purger) == 0 || detail::defended(w, subnet)) return -1;
	return kDigEvery - s.heldFor % kDigEvery;
}

void detail::digIn(World& w)
{
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		Subnet& s = w.subnets[size_t(i)];
		if (s.deep) continue;
		std::vector<int> swarms;
		for (int id : w.agentsIn(i))
			if (w.agents[size_t(id)].kind == AgentKind::Purger && id != w.wardenPrime) swarms.push_back(id);
		if (swarms.empty()) {
			s.heldFor = 0;
			s.dug = 0;
			continue;
		}
		if (defended(w, i)) {
			s.heldFor = 0;
			continue;
		}
		++s.heldFor;
		if (s.heldFor % kDigEvery == 0 && s.dug < kDigMax) {
			++s.dug;
			for (int id : swarms) raisePurger(w.agents[size_t(id)], 1 + s.dug);
			if (w.chart(i) != Chart::Hidden)
				w.say(NewsKind::War, "Purger swarms dig in at " + s.name + ", left alone for " + std::to_string(s.heldFor) + " cycles: " +
					tierName(1 + s.dug) + " now.");
		}
		const int cap = kGrowCap + kGrowPerMark * s.dug;
		if (s.heldFor % kGrowEvery == 0 && int(swarms.size()) < cap && purgerCount(w) < swarmCap(w) + swarmCap(w) / 4) {
			Agent a;
			a.id = int(w.agents.size());
			a.subnet = i;
			makePurger(w, a, pickStrain(w.rng, w.cycle));
			raisePurger(a, 1 + s.dug);
			w.agents.push_back(a);
		}
	}
}

} // namespace cr
