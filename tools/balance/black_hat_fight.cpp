// Rigs against black-hats, autopilot on both sides, over many seeds:
//   black_hat_fight [SEEDS] [CYCLE]
// Five rigs (the starting one to a Leviathan Mk IV) against Vex Corrin with his two
// bodyguards, and against 1 to 4 ordinary black-hats. Prints won, lost and broke off, hull
// left after a win, and rounds. docs/DESIGN.md has results.
#include "sim/battle.h"
#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/internal.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace cr;

int main(int argc, char** argv)
{
	const int seeds = argc > 1 ? std::atoi(argv[1]) : 200;
	const int cycle = argc > 2 ? std::atoi(argv[2]) : 100;
	const char* rigs[] = { "start", "Bulwark Mk II", "Bulwark Mk III", "Arbiter Mk III", "Leviathan Mk IV" };
	for (int foe = 0; foe <= 4; ++foe)
		for (int rig = 0; rig < 5; ++rig) {
			int won = 0, lost = 0, fled = 0;
			double hull = 0, rounds = 0;
			for (int i = 0; i < seeds; ++i) {
				World w = generate(uint64_t(500 + i));
				Agent& start = w.me();
				start.docked = -1;
				for (Agent& a : w.agents)
					if (a.kind != AgentKind::Player) a.alive = false;
				int s = start.subnet;
				if (foe == 0) {
					// at a darknet relay with the third finding in: buy the trace, then go there
					for (int k = 0; k < int(w.servers.size()); ++k)
						if (w.servers[size_t(k)].kind == ServerKind::Darknet) {
							start.docked = k;
							start.subnet = w.servers[size_t(k)].subnet;
							break;
						}
					w.research.stage = 3;
					start.credits = kTracePrice;
					s = traceVex(w, w.player);
					if (s < 0) continue;
				}
				for (int k = 0; k < foe; ++k) {
					Agent a;
					a.id = int(w.agents.size());
					a.name = "black-hat";
					a.kind = AgentKind::Pirate;
					a.faction = Faction::None;
					a.subnet = s;
					a.hull = a.maxHull = kBlackHatHull;
					a.attack = 9 + std::min(6, cycle / 15);
					outfit(a, w.rng);
					w.agents.push_back(a);
				}
				w.subnets[size_t(s)].fleet = 0;
				Agent& me = w.me();
				me.subnet = s;
				me.docked = -1;
				if (rig > 0) {
					const int chassis[] = { 0, 3, 3, 5, 6 }, tier[] = { 1, 2, 3, 3, 4 }, guns[] = { 0, 4, 4, 5, 6 }, mods[] = { 0, 3, 3, 5, 5 };
					const Weapon ws[] = { Weapon::Icebreaker, Weapon::FragPacket, Weapon::LogicBomb, Weapon::LogicBomb, Weapon::Icebreaker,
						Weapon::FragPacket };
					const ModuleKind ks[] = { ModuleKind::FirewallGen, ModuleKind::AutoPatcher, ModuleKind::PingRadar, ModuleKind::Router,
						ModuleKind::FirewallGen };
					me.chassis = chassis[rig];
					me.core = tier[rig];
					me.mounts.clear();
					me.modules.clear();
					for (int m = 0; m < guns[rig]; ++m) me.mounts.push_back({ ws[m], tier[rig] });
					for (int m = 0; m < mods[rig]; ++m) me.modules.push_back({ ks[m], tier[rig] });
				}
				refit(me);
				me.hull = me.maxHull;
				Battle b = startBattle(w, s);
				for (int r = 0; r < 200 && !b.over(); ++r) {
					aiPlot(b, b.player);
					battleRound(b);
				}
				rounds += b.round;
				if (b.outcome == BattleOutcome::Won) {
					++won;
					hull += double(b.units[size_t(b.player)].hull) / me.maxHull;
				} else if (b.outcome == BattleOutcome::Lost)
					++lost;
				else
					++fled;
			}
			char name[32];
			std::snprintf(name, sizeof name, foe ? "%d black-hats" : "Vex Corrin", foe);
			std::printf("%-13s %-16s won %5.1f%%  lost %5.1f%%  other %5.1f%%  hull left %3.0f%%  rounds %.0f\n", name, rigs[rig],
				100. * won / seeds, 100. * lost / seeds, 100. * fled / seeds, won ? 100. * hull / won : 0., rounds / seeds);
		}
}
