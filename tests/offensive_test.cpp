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

TEST_CASE("only a few offensives run at once, more later in the war")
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
	CHECK(offensiveSlots(late) == 3);
	late.options.pressure = 1.35f;
	CHECK(offensiveSlots(late) == 4);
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
