// Rifts on the map, with the player sitting at home: how many open, how long each stays,
// how each ends (its clock runs out, the war takes its subnet, or an AI Ranger dives in),
// how far each opens from the player (jumps, and turns of jumping) and how many the
// player could reach before they close, setting out the cycle they open. 20 seeds of a Standard campaign, 200 cycles each. Build and run from the
// repo root after `ninja -C build/sim`:
//   c++ -std=c++20 -O2 -Isrc -Ibuild/sim/_deps/glm-src tools/balance/rift_map.cpp build/sim/libcrsim.a -o build/rift_map
//   ./build/rift_map
#include "sim/battle.h"
#include "sim/rift.h"
#include "sim/world.h"

#include <cstdio>
#include <queue>
#include <vector>
using namespace cr;

static int hops(const World& w, int from, int to)
{
	std::vector<int> d(w.subnets.size(), -1);
	std::queue<int> q;
	d[size_t(from)] = 0;
	q.push(from);
	while (!q.empty()) {
		const int s = q.front();
		q.pop();
		if (s == to) return d[size_t(s)];
		for (int n : w.subnets[size_t(s)].links)
			if (d[size_t(n)] < 0) { d[size_t(n)] = d[size_t(s)] + 1; q.push(n); }
	}
	return -1;
}

/// The fewest turns of jumping from one subnet to another for the player's rig.
static int travel(const World& w, int from, int to)
{
	std::vector<int> d(w.subnets.size(), 1 << 20);
	using Q = std::pair<int, int>;
	std::priority_queue<Q, std::vector<Q>, std::greater<Q>> q;
	d[size_t(from)] = 0;
	q.push({ 0, from });
	while (!q.empty()) {
		const auto [t, s] = q.top();
		q.pop();
		if (t > d[size_t(s)]) continue;
		if (s == to) return t;
		for (int n : w.subnets[size_t(s)].links) {
			const int nt = t + jumpTurns(w, s, n, &w.me());
			if (nt < d[size_t(n)]) { d[size_t(n)] = nt; q.push({ nt, n }); }
		}
	}
	return 1 << 20;
}

int main()
{
	long opened = 0, collapsed = 0, taken = 0, warred = 0, life = 0, hopSum = 0, turnSum = 0, reachable = 0, openCycles = 0, cycles = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		World w = generate(seed, campaignOptions(NetworkSize::Standard, Pressure::Standard));
		std::vector<Rift> before;
		std::vector<int> age;
		for (int c = 1; c <= 200 && w.ending == Ending::None; ++c) {
			if (w.pendingBattle >= 0) {
				Battle b = startBattle(w, w.pendingBattle);
				b.outcome = BattleOutcome::Escaped;
				finishBattle(w, b);
			}
			endTurn(w);
			++cycles;
			openCycles += long(w.rifts.size());
			// match last cycle's rifts by subnet: gone ones collapsed (out of cycles) or were taken
			std::vector<int> nextAge;
			for (size_t i = 0; i < before.size(); ++i) {
				const bool still = riftIn(w, before[i].subnet) >= 0;
				if (still) continue;
				life += age[i] + 1;
				if (before[i].cyclesLeft <= 1) ++collapsed;
				else if (w.subnets[size_t(before[i].subnet)].quarantined) ++warred;
				else ++taken;
			}
			for (const Rift& r : w.rifts) {
				int a = 0;
				bool known = false;
				for (size_t i = 0; i < before.size(); ++i)
					if (before[i].subnet == r.subnet) { a = age[i] + 1; known = true; }
				if (!known) {
					++opened;
					hopSum += hops(w, w.me().subnet, r.subnet);
					const int t = travel(w, w.me().subnet, r.subnet);
					turnSum += t;
					reachable += t < r.cyclesLeft;
				}
				nextAge.push_back(a);
			}
			before = w.rifts;
			age = nextAge;
		}
	}
	const double ended = double(std::max(1L, collapsed + taken + warred));
	std::printf("kRiftMapLife %d: %.1f rifts open a 100 cycles, %.2f open at a time\n", kRiftMapLife, 100.0 * double(opened) / double(cycles),
		double(openCycles) / double(cycles));
	std::printf("  ended: %.0f%% clock ran out, %.0f%% subnet fell, %.0f%% an AI Ranger dived in; open %.1f cycles on average\n",
		100.0 * double(collapsed) / ended, 100.0 * double(warred) / ended, 100.0 * double(taken) / ended, double(life) / ended);
	std::printf("  from the player: %.1f jumps, %.1f turns of jumping; %.0f%% reachable before the clock runs out\n",
		double(hopSum) / double(std::max(1L, opened)), double(turnSum) / double(std::max(1L, opened)),
		100.0 * double(reachable) / double(std::max(1L, opened)));
}
