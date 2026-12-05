// The war with the player sitting it out: how AI Rangers level, and how the front holds,
// with their skills on or off. Argument: SKILLS (1 = AI Rangers learn skills, 0 = their
// skills are wiped every cycle). Prints averages over 30 seeds. docs/DESIGN.md,
// Milestone 7, has the results.
#include "sim/world.h"
#include "sim/skills.h"
#include "sim/battle.h"
#include "sim/fitting.h"
#include <cstdio>
#include <cstdlib>
#include <numeric>
using namespace cr;
int main(int argc, char** argv)
{
	const bool skills = argc > 1 ? std::atoi(argv[1]) != 0 : true;
	const int marks[] = { 50, 100, 150, 200 };
	double lv[4] = {}, spent[4] = {}, kills[4] = {}, retreats[4] = {}, fallen[4] = {}, swarms[4] = {}, freed[4] = {};
	int n[4] = {}, at[4] = {}, endings[6] = {};
	for (uint64_t seed = 1; seed <= 30; ++seed) {
		World w = generate(seed);
		int m = 0;
		for (int c = 1; c <= 200 && w.ending == Ending::None; ++c) {
			if (w.pendingBattle >= 0) {	// the player stays out of it
				Battle b = startBattle(w, w.pendingBattle);
				b.outcome = BattleOutcome::Escaped;
				finishBattle(w, b);
			}
			endTurn(w);
			if (!skills)
				for (Agent& a : w.agents)
					if (a.kind == AgentKind::Ranger) { a.skills = {}; refit(a); }
			if (m < 4 && c == marks[m]) {
				int rangers = 0;
				for (const Agent& a : w.agents) {
					if (a.kind != AgentKind::Ranger) continue;
					++rangers;
					lv[m] += level(a);
					spent[m] += std::accumulate(a.skills.begin(), a.skills.end(), 0);
					kills[m] += a.kills;
					retreats[m] += a.retreats;
				}
				n[m] += rangers;
				for (const Subnet& s : w.subnets) fallen[m] += s.quarantined && !s.deep;
				for (const Agent& a : w.agents) swarms[m] += a.alive && a.kind == AgentKind::Purger;
				freed[m] += w.subnetsLiberated;
				++at[m];
				++m;
			}
		}
		++endings[int(w.ending)];
	}
	std::printf("AI Ranger skills %s\n", skills ? "on" : "off");
	for (int m = 0; m < 4; ++m)
		std::printf("cycle %3d: Ranger level %.1f, points spent %.1f, kills %.1f, knocked offline %.1f | "
			"fallen subnets %.1f, swarms %.1f, liberated %.1f (%d games running)\n",
			marks[m], lv[m] / n[m], spent[m] / n[m], kills[m] / n[m], retreats[m] / n[m], fallen[m] / at[m], swarms[m] / at[m], freed[m] / at[m], at[m]);
	std::printf("endings by cycle 200: none %d, deleted %d, rerouted %d, complete %d, ruthless %d, fallen %d\n",
		endings[0], endings[1], endings[2], endings[3], endings[4], endings[5]);
}
