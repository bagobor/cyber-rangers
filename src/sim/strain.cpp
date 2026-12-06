// Purger strains (strain.h).

#include "sim/strain.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

//                     name       role
//   hull  attack speed evasion firewall weapon infect bounty from weight
const StrainSpec kTable[kStrains] = {
	{ "Swarm", "A plain swarm: purge spikes at close range.",
		1.f, 1.f, 4.f, 0.f, 0, Weapon::PurgeSpike, 1.f, 150, 0, 6 },
	{ "Leech", "Frail and quick, but infects a subnet twice as fast. Delete it first.",
		0.55f, 0.6f, 4.6f, 0.15f, 0, Weapon::PurgeSpike, 2.2f, 120, 0, 3 },
	{ "Husk", "Slow and armoured, with a firewall: it soaks fire for the rest.",
		1.7f, 0.7f, 2.7f, 0.f, 20, Weapon::PurgeSpike, 0.6f, 260, 35, 2 },
	{ "Lancer", "Fires a purge lance from far off; fragile up close.",
		0.75f, 1.1f, 3.4f, 0.05f, 0, Weapon::PurgeLance, 0.8f, 200, 50, 2 },
	{ "Hex", "Hex spikes strip firewalls and leave thick corruption.",
		0.9f, 0.9f, 3.8f, 0.1f, 10, Weapon::HexSpike, 1.f, 220, 80, 2 },
	{ "Brood", "Compiles a mite every fourth round, and more swarms where it holds ground.",
		1.5f, 0.8f, 3.f, 0.f, 15, Weapon::PurgeSpike, 1.f, 300, 110, 1 },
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
	a.modules.clear();
	a.relics.clear();
	a.maxFirewall = s.firewall;
	a.speed = s.speed;
	a.evasion = s.evasion;
}

} // namespace cr
