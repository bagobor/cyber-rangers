// How a Purger pack holds its formation, one rig against it, autopilot on both sides:
//   formation RIG SWARMS MARK CYCLE [SEEDS] [STRAIN K]
// Arguments as strain_fight.cpp. Prints the rig's win rate and, for the pack:
//   splash  Purgers caught in the blast of each frag packet that hits (bunching)
//   close   share of Purger pairs within 1.5 of each other, a round (stacking)
//   firing  share of the pack with a gun that bears on a hostile, a round (engagement)
//   spread  rounds between the first and the last Purger to bring a gun to bear (trickling)
// docs/DESIGN.md ("enemy formations") has results.
#include "sim/battle.h"
#include "sim/fitting.h"
#include "sim/strain.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace cr;

namespace {

bool bears(const Battle& b, int u)
{
	const Combatant& c = b.units[size_t(u)];
	for (int m = 0; m < int(c.mounts.size()); ++m) {
		const WeaponSpec& s = weaponSpec(c.mounts[size_t(m)].weapon);
		for (int j = 0; j < int(b.units.size()); ++j) {
			const Combatant& o = b.units[size_t(j)];
			if (!o.active() || !b.hostile(u, j)) continue;
			const float d = glm::distance(c.pos, o.pos);
			if (d <= s.range && d >= s.minRange && inArc(c, m, o.pos)) return true;
		}
	}
	return false;
}

} // namespace

int main(int argc, char** argv)
{
	if (argc < 5) {
		std::fprintf(stderr, "formation RIG SWARMS MARK CYCLE [SEEDS] [STRAIN K]\n");
		return 1;
	}
	const int rig = std::atoi(argv[1]), swarms = std::atoi(argv[2]), mark = std::atoi(argv[3]), cycle = std::atoi(argv[4]);
	const int seeds = argc > 5 ? std::atoi(argv[5]) : 200;
	const int force = argc > 6 ? std::atoi(argv[6]) : -1, forced = argc > 7 ? std::atoi(argv[7]) : swarms;
	int won = 0;
	long fragHits = 0, splashed = 0;
	double close = 0, closeN = 0, firing = 0, firingN = 0, spread = 0, spreadN = 0;
	for (int i = 0; i < seeds; ++i) {
		World w = generate(uint64_t(500 + i));
		Agent& me = w.me();
		const int s = me.subnet;
		me.docked = -1;
		for (Agent& a : w.agents)
			if (a.kind != AgentKind::Player) a.alive = false;
		w.subnets[size_t(s)].fleet = 0;
		w.cycle = cycle;
		for (int k = 0; k < swarms; ++k) {
			Agent a;
			a.id = int(w.agents.size());
			a.subnet = s;
			detail::makePurger(w, a, force >= 0 && k < forced ? Strain(force) : pickStrain(w.rng, cycle));
			detail::raisePurger(a, mark);
			w.agents.push_back(a);
		}
		auto gear = [&](int chassis, int t, int nm, int nmod) {
			me.chassis = chassis;
			me.core = t;
			me.mounts.clear();
			const Weapon ws[] = { Weapon::Icebreaker, Weapon::FragPacket, Weapon::LogicBomb, Weapon::LogicBomb, Weapon::Icebreaker,
				Weapon::FragPacket };
			for (int m = 0; m < nm; ++m) me.mounts.push_back({ ws[m], t });
			const ModuleKind ks[] = { ModuleKind::FirewallGen, ModuleKind::AutoPatcher, ModuleKind::PingRadar, ModuleKind::Router,
				ModuleKind::FirewallGen };
			me.modules.clear();
			for (int m = 0; m < nmod; ++m) me.modules.push_back({ ks[m], t });
		};
		if (rig == 1) gear(3, 2, 4, 3);
		if (rig == 2) gear(5, 3, 5, 5);
		if (rig == 3) gear(6, 4, 6, 5);
		refit(me);
		me.hull = me.maxHull;
		Battle b = startBattle(w, s);
		std::vector<int> first(b.units.size(), -1);
		for (int r = 0; r < 200 && !b.over(); ++r) {
			aiPlot(b, b.player);
			battleRound(b);
			for (const Shot& sh : b.shots)
				if (sh.from == b.player && sh.weapon == Weapon::FragPacket && sh.hit) ++fragHits;
			for (const Impact& im : b.impacts)
				if (im.splash && b.units[size_t(im.to)].side == BattleSide::Purger) ++splashed;
			std::vector<int> pack;
			for (int u = 0; u < int(b.units.size()); ++u) {
				const Combatant& c = b.units[size_t(u)];
				if (c.active() && c.side == BattleSide::Purger && !c.mite()) pack.push_back(u);
			}
			for (size_t x = 0; x < pack.size(); ++x)
				for (size_t y = x + 1; y < pack.size(); ++y) {
					close += glm::distance(b.units[size_t(pack[x])].pos, b.units[size_t(pack[y])].pos) < 1.5f;
					closeN += 1;
				}
			for (int u : pack) {
				const bool on = bears(b, u);
				firing += on;
				firingN += 1;
				if (on && first[size_t(u)] < 0) first[size_t(u)] = r;
			}
		}
		int lo = 1 << 20, hi = -1;
		for (size_t u = 0; u < first.size(); ++u)
			if (first[u] >= 0) lo = std::min(lo, first[u]), hi = std::max(hi, first[u]);
		if (hi >= 0) spread += hi - lo, spreadN += 1;
		won += b.outcome == BattleOutcome::Won;
	}
	std::printf("rig %d vs %d x Mk %d @c%d: won %5.1f%% | splash %.2f close %4.1f%% firing %4.1f%% spread %.1f\n", rig, swarms, mark,
		cycle, 100.0 * won / seeds, fragHits ? double(splashed) / double(fragHits) : 0.0, closeN ? 100.0 * close / closeN : 0.0,
		firingN ? 100.0 * firing / firingN : 0.0, spreadN ? spread / spreadN : 0.0);
}
