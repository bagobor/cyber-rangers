// One rig against a pack of Purgers, autopilot on both sides, over many seeds:
//   strain_fight RIG SWARMS MARK CYCLE [SEEDS] [STRAIN K]
// RIG: 0 the starting rig, 1 Bulwark Mk II, 2 Arbiter Mk III, 3 Leviathan Mk IV.
// SWARMS of the cycle's strain mix, dug in to MARK; K of them of STRAIN (world.h's order,
// 6 Cruiser, 7 Bombarder) when given. DODGE=0.4: the player's autopilot steers clear of
// purge shells' marks in that share of rounds (1 when not given, 0 never). Prints won, lost and broke off,
// hull left after a win, and how often shells and missiles hit. docs/DESIGN.md has results.
#include "sim/battle.h"
#include "sim/fitting.h"
#include "sim/strain.h"

#include <cstdio>
#include <cstdlib>

using namespace cr;

int main(int argc, char** argv)
{
	if (argc < 5) {
		std::fprintf(stderr, "strain_fight RIG SWARMS MARK CYCLE [SEEDS] [STRAIN K]\n");
		return 1;
	}
	const int rig = std::atoi(argv[1]), swarms = std::atoi(argv[2]), mark = std::atoi(argv[3]), cycle = std::atoi(argv[4]);
	const int seeds = argc > 5 ? std::atoi(argv[5]) : 200;
	const int force = argc > 6 ? std::atoi(argv[6]) : -1, forced = argc > 7 ? std::atoi(argv[7]) : swarms;
	const float dodge = std::getenv("DODGE") ? float(std::atof(std::getenv("DODGE"))) : 1.f;
	int won = 0, lost = 0, fled = 0;
	long shells = 0, shellHits = 0, missiles = 0, missileHits = 0;
	double hull = 0, rounds = 0;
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
		for (int r = 0; r < 200 && !b.over(); ++r) {
			if (dodge < 1.f && w.rng.range(0.f, 1.f) >= dodge) {
				const std::vector<Strike> marks = b.strikes;
				b.strikes.clear();
				aiPlot(b, b.player);
				b.strikes = marks;
			} else {
				aiPlot(b, b.player);
			}
			battleRound(b);
			for (const Shot& sh : b.shots) {
				if (sh.weapon == Weapon::PurgeShell) ++shells, shellHits += sh.hit;
				if (sh.weapon == Weapon::PurgeMissile) ++missiles, missileHits += sh.hit;
			}
		}
		rounds += b.round;
		const Combatant& u = b.units[size_t(b.player)];
		if (b.outcome == BattleOutcome::Won) {
			++won;
			hull += double(u.hull) / u.maxHull;
		} else if (b.outcome == BattleOutcome::Lost) {
			++lost;
		} else if (b.outcome == BattleOutcome::Escaped) {
			++fled;
		}
	}
	std::printf("rig %d vs %d x Mk %d @c%d: won %5.1f%% lost %5.1f%% broke off %4.1f%% hull left %3.0f%% rounds %.1f\n", rig, swarms,
		mark, cycle, 100.0 * won / seeds, 100.0 * lost / seeds, 100.0 * fled / seeds, won ? 100 * hull / won : 0, rounds / seeds);
	if (shells || missiles)
		std::printf("  shells %ld, %.0f%% hit; missile salvos %ld, %.0f%% hit\n", shells, shells ? 100.0 * shellHits / shells : 0.0,
			missiles, missiles ? 100.0 * missileHits / missiles : 0.0);
}
