#include "sim/offensive.h"
#include "sim/internal.h"
#include "sim/save.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <sstream>

using namespace cr;

namespace {

std::string text(const World& w)
{
	std::ostringstream out;
	writeSave(w, out, 0);
	return out.str();
}

/// Ends turns until an offensive is planned; returns a copy of it.
Offensive firstOffensive(World& w)
{
	for (int c = 0; c < 20 && w.offensives.empty(); ++c) endTurn(w);
	REQUIRE_FALSE(w.offensives.empty());
	return w.offensives.front();
}

int fallenCount(const World& w)
{
	int n = 0;
	for (const Subnet& s : w.subnets) n += s.quarantined && !s.deep;
	return n;
}

} // namespace

TEST_CASE("the first offensive musters in the Deep Subnet against a clean neighbour, announced")
{
	World w = generate(1);
	const Offensive o = firstOffensive(w);
	CHECK(o.from == w.deepSubnet);
	CHECK(w.linked(o.from, o.target));
	CHECK_FALSE(w.subnets[size_t(o.target)].quarantined);
	CHECK(o.strikeAt == w.cycle - 1 + kMusterCycles);
	CHECK(o.size <= 3);
	CHECK(o.size == hostSize(w));
	CHECK_FALSE(o.launched);
	CHECK(offensiveOn(w, o.target) != nullptr);
	CHECK(offensiveFrom(w, o.from) != nullptr);
	const bool told = std::any_of(w.news.begin(), w.news.end(), [&](const NewsItem& n) {
		return n.text.find("will strike " + w.subnets[size_t(o.target)].name) != std::string::npos;
	});
	CHECK(told);
}

TEST_CASE("the host holds while it musters, then strikes the target together")
{
	World w = generate(1);
	const Offensive o = firstOffensive(w);
	while (w.cycle <= o.strikeAt) {
		// no swarm leaves the staging ground early
		for (const Agent& a : w.agents)
			if (a.alive && a.kind == AgentKind::Purger && a.subnet == o.from) CHECK(a.destination != o.target);
		endTurn(w);
	}
	const Offensive* now = offensiveOn(w, o.target);
	REQUIRE(now);
	CHECK(now->launched);
	CHECK_FALSE(now->host.empty());
	CHECK(int(now->host.size()) <= o.size);
	for (int id : now->host) {
		const Agent& a = w.agents[size_t(id)];
		CHECK((a.destination == o.target || a.subnet == o.target));
	}
}

TEST_CASE("an offensive ends when its host is deleted, and the next one waits a few cycles")
{
	World w = generate(1);
	const Offensive o = firstOffensive(w);
	while (w.cycle <= o.strikeAt) endTurn(w);
	REQUIRE(offensiveOn(w, o.target));
	for (int id : offensiveOn(w, o.target)->host) w.agents[size_t(id)].alive = false;
	detail::runOffensives(w);
	CHECK(offensiveOn(w, o.target) == nullptr);
	CHECK(w.nextOffensive >= w.cycle + kOffensiveLull);
}

TEST_CASE("only a few offensives run at once, a second from cycle 30")
{
	World w = generate(2, campaignOptions(NetworkSize::Standard, Pressure::Standard));
	CHECK(offensiveSlots(w) == 1);
	int most = 0;
	for (int c = 0; c < 250 && w.ending == Ending::None; ++c) {
		endTurn(w);
		CHECK(int(w.offensives.size()) <= offensiveSlots(w));
		most = std::max(most, int(w.offensives.size()));
		// one offensive a target, one a staging ground
		for (size_t i = 0; i < w.offensives.size(); ++i)
			for (size_t j = i + 1; j < w.offensives.size(); ++j) {
				CHECK(w.offensives[i].target != w.offensives[j].target);
				if (!w.offensives[i].launched && !w.offensives[j].launched) CHECK(w.offensives[i].from != w.offensives[j].from);
			}
	}
	CHECK(most >= 2);
	World late = w;
	late.cycle = 200;
	CHECK(offensiveSlots(late) == 2);	// late hosts grow instead (hostSize)
	late.options.pressure = 1.35f;
	CHECK(offensiveSlots(late) == 3);
}

TEST_CASE("hosts grow with the war, to a third of the network's subnets")
{
	World w = generate(1, campaignOptions(NetworkSize::Large, Pressure::Standard));
	REQUIRE(w.subnets.size() >= 36);
	int last = 0;
	for (int c : { 0, 35, 70, 140, 210, 300, 600 }) {
		w.cycle = c;
		CHECK(hostSize(w) >= last);
		last = hostSize(w);
	}
	w.cycle = 0;
	CHECK(hostSize(w) == 3);
	w.cycle = 600;
	CHECK(hostSize(w) == kMaxHost);
	World small = generate(1);	// 18 subnets: six at most
	small.cycle = 600;
	CHECK(hostSize(small) == 6);
	// bigger hosts, longer lulls; later, a wider and longer muster
	small.cycle = 0;
	const int early = offensiveLull(small);
	CHECK(musterRange(small) == 1);
	CHECK(musterCycles(small) == kMusterCycles);
	small.cycle = 600;
	CHECK(offensiveLull(small) > early);
	CHECK(musterRange(small) == 2);
	CHECK(musterCycles(small) == kWideMusterCycles);
}

TEST_CASE("late in the war, swarms two jumps away gather for a host")
{
	World w = generate(3);
	w.cycle = kWideMusterFrom;
	// a chain of fallen ground: far -> mid -> staging -> clean target
	int staging = -1, mid = -1, far = -1, target = -1;
	for (int s = 0; s < int(w.subnets.size()) && far < 0; ++s) {
		if (w.subnets[size_t(s)].deep) continue;
		for (int m : w.subnets[size_t(s)].links)
			for (int f : w.subnets[size_t(m)].links)
				for (int t : w.subnets[size_t(s)].links)
					if (far < 0 && m != s && f != s && f != m && t != m && t != f && !w.linked(f, s) && !w.subnets[size_t(t)].deep &&
						!w.subnets[size_t(m)].deep && !w.subnets[size_t(f)].deep) {
						staging = s;
						mid = m;
						far = f;
						target = t;
					}
	}
	REQUIRE(far >= 0);
	for (int i : { staging, mid, far }) {
		w.subnets[size_t(i)].quarantined = true;
		w.subnets[size_t(i)].infection = 1.f;
	}
	w.subnets[size_t(target)].quarantined = false;
	Offensive o;
	o.from = staging;
	o.target = target;
	o.strikeAt = w.cycle + kWideMusterCycles;
	o.size = 8;
	w.offensives = { o };
	Agent& swarm = w.agents[size_t(std::find_if(w.agents.begin(), w.agents.end(), [&](const Agent& a) {
		return a.alive && a.kind == AgentKind::Purger && a.id != w.wardenPrime;
	})->id)];
	swarm.subnet = far;
	swarm.destination = -1;
	CHECK(detail::musterPoint(w, swarm) == mid);
	swarm.subnet = mid;
	CHECK(detail::musterPoint(w, swarm) == staging);
	// early in the war only next door gathers
	w.cycle = kWideMusterFrom - 1;
	swarm.subnet = far;
	CHECK(detail::musterPoint(w, swarm) == -1);
}

TEST_CASE("the Coalition rushes daemons to the target of a big host")
{
	CHECK(rushedDaemons(3) == 0);
	CHECK(rushedDaemons(5) == 0);
	CHECK(rushedDaemons(6) == 1);
	CHECK(rushedDaemons(12) == 4);
	World w = generate(2, campaignOptions(NetworkSize::Large, Pressure::Standard));
	bool rushed = false;
	for (int c = 0; c < 400 && w.ending == Ending::None && !rushed; ++c) {
		const size_t before = w.offensives.size();
		std::vector<int> fleets;
		for (const Subnet& s : w.subnets) fleets.push_back(s.fleet);
		detail::runOffensives(w);
		if (w.offensives.size() > before) {
			const Offensive& o = w.offensives.back();
			const int want = std::min(rushedDaemons(o.size), kMaxFleet - fleets[size_t(o.target)]);
			if (want > 0) {
				CHECK(w.subnets[size_t(o.target)].fleet == fleets[size_t(o.target)] + want);
				rushed = true;
			}
		}
		endTurn(w);
	}
	CHECK(rushed);
}

TEST_CASE("swarms on fallen ground rarely cross into clean subnets outside an offensive")
{
	World w = generate(4, campaignOptions(NetworkSize::Standard, Pressure::Standard));
	long attacked = 0, samples = 0;
	for (int c = 0; c < 250 && w.ending == Ending::None; ++c) {
		endTurn(w);
		if (c < 100) continue;
		for (int i = 0; i < int(w.subnets.size()); ++i) {
			const Subnet& s = w.subnets[size_t(i)];
			if (s.quarantined || s.deep || offensiveOn(w, i)) continue;
			attacked += w.countIn(i, AgentKind::Purger) > 0;
		}
		++samples;
	}
	// lone raiders: under one clean subnet at a time on average, beside the offensives
	MESSAGE("raided subnets a cycle, late war: ", double(attacked) / double(samples));
	CHECK(double(attacked) / double(samples) < 1.0);
	CHECK(fallenCount(w) > 0);
}

TEST_CASE("a liberated subnet is patched for a while and gets a Coalition daemon")
{
	World w = generate(1);
	int i = -1;
	for (int k = 0; k < int(w.subnets.size()) && i < 0; ++k)
		if (!w.subnets[size_t(k)].deep && w.countIn(k, AgentKind::Purger) == 0) i = k;
	REQUIRE(i >= 0);
	Subnet& s = w.subnets[size_t(i)];
	s.quarantined = true;
	s.infection = 0.01f;
	s.fleet = 0;
	// the player on the spot scrubs the last of it
	Agent& me = w.me();
	me.subnet = i;
	me.destination = -1;
	me.docked = -1;
	me.downTurns = 0;
	const int liberated = w.subnetsLiberated;
	endTurn(w);
	REQUIRE(w.subnetsLiberated == liberated + 1);
	CHECK_FALSE(s.quarantined);
	CHECK(s.patched > 0);
	CHECK(s.fleet >= 1);
	CHECK(infectionRate(s) == 0.f);
	s.patched = 0;
	CHECK(infectionRate(s) > 0.f);
}

TEST_CASE("Coalition daemons slow the infection")
{
	Subnet s;
	float last = infectionRate(s);
	CHECK(last == doctest::Approx(0.07f));
	for (int f = 1; f <= 4; ++f) {
		s.fleet = f;
		CHECK(infectionRate(s) < last);
		last = infectionRate(s);
	}
	s.fleet = 9;
	CHECK(infectionRate(s) == doctest::Approx(last));	// four at most count
}

TEST_CASE("AI hunters answer an offensive next door")
{
	World w = generate(1);
	const Offensive o = firstOffensive(w);
	Agent* hunter = nullptr;
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger && a.alive && !hunter) hunter = &a;
	REQUIRE(hunter);
	int next = -1;
	for (int l : w.subnets[size_t(o.target)].links)
		if (!w.subnets[size_t(l)].quarantined && !w.subnets[size_t(l)].deep && w.countIn(l, AgentKind::Purger) == 0) next = l;
	REQUIRE(next >= 0);
	hunter->subnet = next;
	hunter->destination = -1;
	hunter->docked = -1;
	hunter->aggression = 0.9f;
	hunter->hull = hunter->maxHull;
	hunter->downTurns = 0;
	endTurn(w);
	CHECK((hunter->destination == o.target || hunter->subnet == o.target));
}

TEST_CASE("offensives and patches save; a version-8 save loads with none under way")
{
	World w = generate(1);
	firstOffensive(w);
	w.subnets[1].patched = 5;
	{
		std::istringstream in(text(w));
		World back;
		REQUIRE(readSave(in, back));
		REQUIRE(back.offensives.size() == w.offensives.size());
		CHECK(back.offensives[0].target == w.offensives[0].target);
		CHECK(back.subnets[1].patched == 5);
		CHECK(text(back) == text(w));
	}
	{
		std::ostringstream out;
		detail::writeSaveVersion(w, out, 8);
		std::istringstream in(out.str());
		World back;
		std::string why;
		REQUIRE_MESSAGE(readSave(in, back, &why), why);
		CHECK(back.offensives.empty());
		CHECK(back.subnets[1].patched == 0);
	}
}
