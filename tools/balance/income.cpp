// What a stop at each hub offers a player, in credits a cycle of travel: the best trade one jump
// away, the best within 8 cycles, deliveries and smuggling runs. The war runs on without the
// player. Arguments: [SEEDS] [HOLD] [CREDITS]. docs/DESIGN.md, "Trade and big holds", has the
// results.
#include "sim/contracts.h"
#include "sim/fitting.h"
#include "sim/world.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace cr;

struct Row {
	std::vector<double> hop, far, job, smuggle;
	int hubs = 0, noHop = 0, noFar = 0;
};

static double mid(std::vector<double> v)
{
	if (v.empty()) return 0;
	std::sort(v.begin(), v.end());
	return v[v.size() / 2];
}

/// Profit of filling the hold with one good at `from` and selling it all at `to`. The two
/// servers are the caller's scratch copies; their stock is put back.
static int haul(const Agent& me, Server& a, Server& b, Good g)
{
	const int stockA = a.stock[size_t(g)], stockB = b.stock[size_t(g)];
	int money = me.credits, gain = 0, best = 0;
	for (int i = 0; i < me.capacity && a.stock[size_t(g)] > 0; ++i) {
		const int cost = buyPriceFor(me, a, g), pay = sellPriceFor(me, b, g);
		if (cost <= 0 || pay <= cost || cost > money) break;	// the gap only narrows
		money -= cost;
		gain += pay - cost;
		best = std::max(best, gain);
		--a.stock[size_t(g)];
		++b.stock[size_t(g)];
	}
	a.stock[size_t(g)] = stockA;
	b.stock[size_t(g)] = stockB;
	return best;
}

int main(int argc, char** argv)
{
	const int seeds = argc > 1 ? std::atoi(argv[1]) : 20;
	const int hold = argc > 2 ? std::atoi(argv[2]) : 40;
	const int credits = argc > 3 ? std::atoi(argv[3]) : 1500;
	const int marks[] = { 0, 25, 50, 100, 150 };
	Row rows[5];
	for (int seed = 1; seed <= seeds; ++seed) {
		World w = generate(uint64_t(seed));
		int m = 0;
		for (int c = 0; c <= 150 && m < 5; ++c) {
			if (c == marks[m]) {
				Row& r = rows[m++];
				Agent me = w.me();
				me.capacity = hold;
				me.credits = credits;
				std::vector<Server> market = w.servers;
				for (int i = 0; i < int(w.servers.size()); ++i) {
					const Server& s = w.servers[size_t(i)];
					const Subnet& sn = w.subnets[size_t(s.subnet)];
					if (sn.quarantined || sn.deep) continue;
					for (const Contract& k : w.contracts) {
						if (k.issuer != i || k.holder >= 0) continue;
						const int t = k.target >= 0 && k.kind != ContractKind::Bounty ? travelCycles(w, s.subnet, w.servers[size_t(k.target)].subnet) : 0;
						if (t <= 0) continue;
						if (k.kind == ContractKind::Delivery) r.job.push_back(double(k.reward) / t);
						if (k.kind == ContractKind::Smuggle) r.smuggle.push_back(double(k.reward) / t);
					}
					if (s.kind != ServerKind::Hub) continue;
					++r.hubs;
					double hop = 0, far = 0;
					for (int j = 0; j < int(w.servers.size()); ++j) {
						const int to = w.servers[size_t(j)].subnet;
						if (to == s.subnet || w.subnets[size_t(to)].quarantined || w.subnets[size_t(to)].deep) continue;
						int most = 0;
						for (int g = 0; g < kGoods; ++g) most = std::max(most, haul(me, market[size_t(i)], market[size_t(j)], Good(g)));
						const int t = most > 0 ? travelCycles(w, s.subnet, to) : 0;
						if (t > 0 && t <= 8) {
							const double p = double(most) / t;
							far = std::max(far, p);
							if (w.linked(s.subnet, to)) hop = std::max(hop, p);
						}
					}
					r.hop.push_back(hop);
					r.far.push_back(far);
					r.noHop += hop < 20;
					r.noFar += far < 20;
				}
			}
			endTurn(w);
		}
	}
	std::printf("hold %d, %d credits, median credits a cycle over %d seeds\n", hold, credits, seeds);
	for (int m = 0; m < 5; ++m) {
		const Row& r = rows[m];
		std::printf("cycle %3d: hubs %4d | one jump %4.0f (none at %2.0f%%) | within 8 %4.0f (none at %2.0f%%) | delivery %4.0f | smuggling %4.0f\n",
			marks[m], r.hubs, mid(r.hop), 100. * r.noHop / std::max(1, r.hubs), mid(r.far), 100. * r.noFar / std::max(1, r.hubs), mid(r.job), mid(r.smuggle));
	}
}
