// What deliveries and smuggling runs pay once flown: the player takes each posted job in a copy
// of the network, plots the route and ends turns until the job is settled. Fights on the way end
// in an escape, so a halted route costs cycles. "Net" counts fines. The war runs on without the
// player between marks. Arguments: [SEEDS] [CREDITS] [BY_HAND: 1 flies
// jump by jump]. docs/DESIGN.md, "Smuggling pay", has the
// results.
#include "sim/battle.h"
#include "sim/contracts.h"
#include "sim/world.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace cr;

struct Row {
	int jobs = 0, paid = 0, caught = 0;
	double posted = 0, net = 0, cycles = 0, trip = 0, guarded = 0, standing = 0;
};

static void endCycle(World& w)
{
	if (w.pendingBattle >= 0) {
		Battle b = startBattle(w, w.pendingBattle);
		b.outcome = BattleOutcome::Escaped;
		finishBattle(w, b);
	}
	endTurn(w);
}

static bool byHand = false;	// one jump at a time, without a plotted route

static void fly(const World& from, const Contract& job, Row& r, int credits, int dice)
{
	World w = from;
	w.rng = Rng(uint64_t(job.id) * 1000 + uint64_t(dice) + 1);	// each flight rolls its own dice
	Agent& me = w.me();
	me.subnet = w.servers[size_t(job.issuer)].subnet;
	me.destination = -1;
	me.route.clear();
	me.docked = job.issuer;
	me.credits = credits;
	chartAll(w);
	if (!acceptContract(w, w.player, job.id)) return;
	const int target = w.servers[size_t(job.target)].subnet;
	const std::vector<int> path = findRoute(w, w.player, target);
	// a player leaves a job that is due before the rig can get there
	if (path.empty() || w.cycle + routeTurns(w, w.player, path) + 1 > job.deadline) return;
	++r.jobs;
	r.posted += job.reward;
	r.trip += routeTurns(w, w.player, path);
	for (int s : path) r.guarded += w.subnets[size_t(s)].fleet > 0;
	int standing = 0;
	for (int s : w.standing) standing -= s;
	const size_t before = w.settled.size();
	int cycles = 0;
	while (findContract(w, job.id) >= 0 && cycles < 60) {
		Agent& a = w.me();
		if (!a.travelling()) {
			if (a.subnet == target) {
				if (orderDock(w, w.player, job.target) && findContract(w, job.id) < 0) break;
			} else if (orderRoute(w, w.player, target) && byHand)
				a.route.clear();
		}
		endCycle(w);
		++cycles;
	}
	for (int s : w.standing) standing += s;
	r.standing += standing;
	r.cycles += cycles;
	r.net += w.me().credits - credits;
	for (size_t i = before; i < w.settled.size(); ++i) {
		r.paid += w.settled[i].failed.empty();
		r.caught += w.settled[i].failed.find("seizes") != std::string::npos;
	}
}

int main(int argc, char** argv)
{
	const int seeds = argc > 1 ? std::atoi(argv[1]) : 20;
	const int credits = argc > 2 ? std::atoi(argv[2]) : 4000;
	byHand = argc > 3 && std::atoi(argv[3]) != 0;
	const int marks[] = { 0, 25, 50, 100, 150 };
	Row rows[5][2];
	for (int seed = 1; seed <= seeds; ++seed) {
		World w = generate(uint64_t(seed));
		for (int c = 0, m = 0; m < 5; ++c) {
			if (c == marks[m]) {
				for (const Contract& k : w.contracts) {
					if (k.holder >= 0 || (k.kind != ContractKind::Delivery && k.kind != ContractKind::Smuggle)) continue;
					if (w.subnets[size_t(w.servers[size_t(k.issuer)].subnet)].quarantined) continue;
					const bool smuggle = k.kind == ContractKind::Smuggle;
					for (int d = 0; d < (smuggle ? 12 : 2); ++d) fly(w, k, rows[m][smuggle], credits, d);	// relays post few jobs
				}
				++m;
			}
			endCycle(w);
		}
	}
	for (int m = 0; m < 5; ++m)
		for (int k = 0; k < 2; ++k) {
			const Row& r = rows[m][k];
			const double n = r.jobs > 0 ? r.jobs : 1, cy = r.cycles > 0 ? r.cycles : 1;
			std::printf("cycle %3d %-9s n%4d | posted %5.0f | trip %.1f, flown %.1f, guarded stops %.1f | paid %3.0f%% caught %3.0f%% | net a cycle %5.0f | standing %+.1f\n",
				marks[m], k ? "smuggling" : "delivery", r.jobs, r.posted / n, r.trip / n, r.cycles / n, r.guarded / n, 100 * r.paid / n,
				100 * r.caught / n, r.net / cy, r.standing / n);
		}
}
