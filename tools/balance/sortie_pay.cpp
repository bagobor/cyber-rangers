// What a sortie pays a new pilot's rig on autopilot: the table in docs/DESIGN.md, "Sorties".
// Build and run from the repo root after `ninja -C build/sim`:
//   c++ -std=c++20 -O2 -Isrc -Ibuild/sim/_deps/glm-src tools/balance/sortie_pay.cpp build/sim/libcrsim.a -o build/sortie_pay
//   ./build/sortie_pay 40        (seeds a row)
// Credits are the banked salvage at its best buyer; a crash pays nothing. The foundry flies
// in rows of its own; what its part is worth stands apart, below the table.
#include "sim/salvage.h"
#include "sim/sortie.h"
#include "sim/tech.h"
#include "sim/world.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <thread>
#include <vector>
using namespace cr;

enum class Where { Rim, Middle, Front };
/// `infection` in quarters; past 4 the Purgers dig in.
struct Row { const char* name; Where where; bool field; int infection; bool foundry = false; };
struct Flight { int pay = 0, grade = 0, units = 0, alert = 0, hull = 0; float time = 0.f; bool crashed = false, home = false, built = false, lost = false; };

std::vector<int> hopsFromDeep(const World& w)
{
	std::vector<int> d(w.subnets.size(), -1);
	std::deque<int> q{ w.deepSubnet };
	d[size_t(w.deepSubnet)] = 0;
	while (!q.empty()) {
		const int s = q.front();
		q.pop_front();
		for (int l : w.subnets[size_t(s)].links)
			if (d[size_t(l)] < 0) { d[size_t(l)] = d[size_t(s)] + 1; q.push_back(l); }
	}
	return d;
}

Flight fly(const Row& row, uint64_t seed)
{
	World w = generate(seed);
	const std::vector<int> hops = hopsFromDeep(w);
	const int middle = (1 + *std::max_element(hops.begin(), hops.end())) / 2;
	// how badly a subnet fits the row, in jumps
	const auto off = [&](int i) {
		const int h = hops[size_t(i)];
		return row.where == Where::Rim ? -h : row.where == Where::Front ? h : std::abs(h - middle);
	};
	int at = -1;
	for (int i = 0; i < int(hops.size()); ++i) {
		if (w.subnets[size_t(i)].deep || hops[size_t(i)] < 0) continue;
		if (at < 0 || off(i) < off(at)) at = i;
	}
	Subnet& sub = w.subnets[size_t(at)];
	sub.infection = std::min(1.f, float(row.infection) / 4.f);
	sub.dug = std::max(0, row.infection - 4);
	sub.owner = row.foundry ? Faction::IronNodes : sub.owner;
	w.me().subnet = at;
	w.me().docked = -1;
	std::erase_if(w.fields, [&](const PacketField& f) { return f.subnet == at; });
	if (row.field) {
		PacketField f;
		f.subnet = at;
		f.cycles = -1;
		Rng r(seed * 977u + 5u);
		const auto mix = detail::salvageMix(w, at);
		for (int i = 0; i < 30; ++i) ++f.units[size_t(detail::pickSalvage(r, mix))];
		w.fields.push_back(f);
	}
	Sortie s = startSortie(w);
	RiftInput in;
	for (int i = 0; i < 600 * 60 && !s.over(); ++i) {
		if (i % 3 == 0) in = sortieAutopilot(s, row.foundry);	// a hand steers no faster, and the probe runs three times as fast
		sortieStep(s, in);
	}
	Flight out;
	out.time = s.fight.time;
	out.grade = s.fight.grade;
	out.alert = s.alert;
	out.hull = int(100.f * std::max(0.f, float(s.fight.hull)) / float(s.fight.maxHull));
	out.crashed = s.fight.outcome == RiftOutcome::Crashed;
	out.home = s.fight.outcome == RiftOutcome::Cleared;
	out.built = s.foundry.state == Foundry::State::Done;
	out.lost = s.foundry.state == Foundry::State::Lost;
	if (out.crashed) return out;
	for (int k = 0; k < kSalvage; ++k) {
		Server buyer;
		buyer.kind = bestBuyer(Salvage(k));
		out.pay += s.banked[size_t(k)] * salvagePrice(buyer, Salvage(k));
		out.units += s.banked[size_t(k)];
	}
	return out;
}

template <class F> int median(const std::vector<Flight>& v, F f)
{
	std::vector<int> x;
	for (const Flight& a : v) x.push_back(int(f(a)));
	std::sort(x.begin(), x.end());
	return x.empty() ? 0 : x[x.size() / 2];
}

/// The part's worth to a hub: its units at the base price of what the projects ask for.
void foundryWorth(int seeds)
{
	std::vector<int> v;
	for (int seed = 1; seed <= seeds; ++seed) {
		const World w = generate(uint64_t(seed));
		for (const Server& s : w.servers) {
			const int p = s.project;
			if (p < 0) continue;
			v.push_back(kPartUnits * goodBasePrice(projectSpec(p).needs[0]));
		}
	}
	std::sort(v.begin(), v.end());
	if (!v.empty()) std::printf("the foundry's part to a hub: %d units, worth %d cr of its project's goods, and %d standing\n", kPartUnits, v[v.size() / 2], kPartStanding);
	World w = generate(1);
	Agent& me = w.me();
	me.hull = me.maxHull;
	const int whole = patchCost(me);
	me.hull = me.maxHull - int(kPartHull * float(me.maxHull));
	std::printf("fitted to the rig: a quarter of the hull, %d cr at a clinic, and its most worn part like new\n", patchCost(me) - whole);
}

int main(int argc, char** argv)
{
	const int N = argc > 1 ? std::atoi(argv[1]) : 40;
	std::vector<Row> rows = { { "rim, no field", Where::Rim, false, 0 }, { "middle, no field", Where::Middle, false, 0 }, { "front, no field", Where::Front, false, 0 } };
	for (int n : { 0, 1, 2 }) rows.push_back({ "rim, field", Where::Rim, true, n });
	for (int n : { 0, 1, 2 }) rows.push_back({ "middle, field", Where::Middle, true, n });
	for (int n : { 0, 1, 2, 3, 4 }) rows.push_back({ "front, field", Where::Front, true, n });
	for (int n : { 0, 1, 2, 3 }) rows.push_back({ "rim, foundry", Where::Rim, true, n, true });
	rows.push_back({ "middle, foundry", Where::Middle, true, 0, true });
	rows.push_back({ "front, foundry", Where::Front, true, 0, true });

	std::vector<std::vector<Flight>> all(rows.size(), std::vector<Flight>(size_t(N)));
	const int cores = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
	std::vector<std::thread> pool;
	std::atomic<size_t> next{ 0 };
	for (int t = 0; t < cores; ++t)
		pool.emplace_back([&] {
			for (size_t i = next++; i < rows.size() * size_t(N); i = next++) all[i / size_t(N)][i % size_t(N)] = fly(rows[i / size_t(N)], i % size_t(N) + 1);
		});
	for (std::thread& t : pool) t.join();

	std::printf("%-18s infection  grade  pay: median (out by the gate / mean)  units  crash  gate  time  alert  hull  built  lost\n", "flight");
	for (size_t i = 0; i < rows.size(); ++i) {
		const std::vector<Flight>& v = all[i];
		std::vector<Flight> out;
		int crash = 0, home = 0, built = 0, lost = 0;
		long sum = 0;
		for (const Flight& f : v) {
			crash += f.crashed;
			home += f.home;
			built += f.built;
			lost += f.lost;
			sum += f.pay;
			if (f.home) out.push_back(f);
		}
		std::printf("%-18s %8d%%  %5d  %10d %10d %10ld %10d  %4d%%  %3d%%  %3ds  %5d  %3d%%  %4d%%  %3d%%\n", rows[i].name, 25 * rows[i].infection, median(v, [](const Flight& f) { return f.grade; }), median(v, [](const Flight& f) { return f.pay; }),
			median(out, [](const Flight& f) { return f.pay; }), sum / N, median(v, [](const Flight& f) { return f.units; }), 100 * crash / N, 100 * home / N,
			median(v, [](const Flight& f) { return f.time; }), median(v, [](const Flight& f) { return f.alert; }), median(v, [](const Flight& f) { return f.hull; }), 100 * built / N, 100 * lost / N);
	}
	foundryWorth(N);
}
