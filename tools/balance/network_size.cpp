// The war on each network size with the player sitting it out: the share of subnets fallen
// by a cycle, and when the Mesh falls. Prints averages over 20 seeds for the test default
// and the three campaign sizes. docs/DESIGN.md, Exploration, has the results.
#include "sim/world.h"
#include "sim/battle.h"
#include <cstdio>
using namespace cr;
int main()
{
	const int marks[] = { 50, 100, 150, 200, 250 };
	struct Row { const char* name; bool campaign; NetworkSize size; };
	const Row rows[] = { { "default (18)", false, NetworkSize::Standard }, { "Small", true, NetworkSize::Small },
		{ "Standard", true, NetworkSize::Standard }, { "Large", true, NetworkSize::Large } };
	for (const Row& r : rows) {
		double fallen[5] = {};
		int at[5] = {}, falls = 0, fallSum = 0, subnets = 0;
		for (uint64_t seed = 1; seed <= 20; ++seed) {
			World w = r.campaign ? generate(seed, campaignOptions(r.size, Pressure::Standard)) : generate(seed);
			subnets += int(w.subnets.size());
			int m = 0;
			for (int c = 1; c <= 300 && w.ending == Ending::None; ++c) {
				if (w.pendingBattle >= 0) {	// the player stays out of it
					Battle b = startBattle(w, w.pendingBattle);
					b.outcome = BattleOutcome::Escaped;
					finishBattle(w, b);
				}
				endTurn(w);
				if (m < 5 && c == marks[m]) {
					int f = 0, n = 0;
					for (const Subnet& s : w.subnets)
						if (!s.deep) { f += s.quarantined; ++n; }
					fallen[m] += double(f) / double(n);
					++at[m];
					++m;
				}
			}
			if (w.ending == Ending::Fallen) { ++falls; fallSum += w.endedAt; }
		}
		std::printf("%-13s %4.1f subnets | fallen", r.name, subnets / 20.0);
		for (int m = 0; m < 5; ++m) std::printf("  c%d %3.0f%%", marks[m], at[m] ? 100.0 * fallen[m] / at[m] : 0.0);
		std::printf(" | Mesh fell in %d/20, mean cycle %d\n", falls, falls ? fallSum / falls : 0);
	}
}
