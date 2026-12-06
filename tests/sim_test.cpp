#include "sim/world.h"

#include <doctest/doctest.h>

#include <queue>

using namespace cr;

namespace {

bool connected(const World& w)
{
	std::vector<bool> seen(w.subnets.size(), false);
	std::queue<int> q;
	q.push(0);
	seen[0] = true;
	while (!q.empty()) {
		const int s = q.front();
		q.pop();
		for (int l : w.subnets[size_t(s)].links)
			if (!seen[size_t(l)]) { seen[size_t(l)] = true; q.push(l); }
	}
	for (bool b : seen)
		if (!b) return false;
	return true;
}

int hubIn(const World& w, int subnet)
{
	for (int sv : w.subnets[size_t(subnet)].servers)
		if (w.servers[size_t(sv)].kind == ServerKind::Hub) return sv;
	return -1;
}

} // namespace

TEST_CASE("generation is deterministic and well formed")
{
	for (uint64_t seed : { 1ull, 7ull, 42ull, 12345ull }) {
		const World a = generate(seed), b = generate(seed);
		REQUIRE(a.subnets.size() == b.subnets.size());
		CHECK(a.subnets.size() >= 14);
		for (size_t i = 0; i < a.subnets.size(); ++i) {
			CHECK(a.subnets[i].name == b.subnets[i].name);
			CHECK(a.subnets[i].pos == b.subnets[i].pos);
		}
		CHECK(connected(a));
		CHECK(a.deepSubnet >= 0);
		CHECK(a.subnets[size_t(a.deepSubnet)].quarantined);
		CHECK(a.subnets[size_t(a.deepSubnet)].servers.empty());
		// every other subnet has a faction and a hub
		for (int i = 0; i < int(a.subnets.size()); ++i) {
			if (i == a.deepSubnet) continue;
			CHECK(a.subnets[size_t(i)].owner != Faction::None);
			CHECK(hubIn(a, i) >= 0);
		}
		// the player starts docked at a hub
		CHECK(a.me().docked >= 0);
		CHECK(a.servers[size_t(a.me().docked)].subnet == a.me().subnet);
	}
}

TEST_CASE("prices follow stock")
{
	World w = generate(3);
	Server& s = w.servers[size_t(w.me().docked)];
	s.stock[0] = 10;
	const int scarce = marketPrice(s, Good::Bandwidth);
	s.stock[0] = 150;
	const int glut = marketPrice(s, Good::Bandwidth);
	CHECK(scarce > glut);
	CHECK(buyPrice(s, Good::Bandwidth) > sellPrice(s, Good::Bandwidth));
}

TEST_CASE("buying and selling move credits, cargo and stock")
{
	World w = generate(5);
	Agent& me = w.me();
	Server& s = w.servers[size_t(me.docked)];
	s.stock[size_t(Good::Bandwidth)] = 100;
	const int credits = me.credits;
	REQUIRE(buy(w, w.player, Good::Bandwidth, 10));
	CHECK(me.cargo[size_t(Good::Bandwidth)] == 10);
	CHECK(s.stock[size_t(Good::Bandwidth)] == 90);
	CHECK(me.credits < credits);
	REQUIRE(sell(w, w.player, Good::Bandwidth, 10));
	CHECK(me.cargo[size_t(Good::Bandwidth)] == 0);
	CHECK(me.credits < credits);	// the spread costs something
	CHECK(me.costBasis[size_t(Good::Bandwidth)] == 0);

	std::string why;
	CHECK_FALSE(sell(w, w.player, Good::Bandwidth, 1, &why));
	CHECK(!why.empty());

	// the hold is a limit
	s.stock[size_t(Good::Bandwidth)] = 500;
	me.credits = 100000;
	REQUIRE(buy(w, w.player, Good::Bandwidth, 1000));
	CHECK(me.cargoUsed() == me.capacity);
}

TEST_CASE("jumps need a link and take turns")
{
	World w = generate(9);
	Agent& me = w.me();
	const int from = me.subnet;
	int notLinked = -1;
	for (int i = 0; i < int(w.subnets.size()); ++i)
		if (i != from && !w.linked(from, i)) { notLinked = i; break; }
	if (notLinked >= 0) CHECK_FALSE(orderJump(w, w.player, notLinked));

	const int to = w.subnets[size_t(from)].links.front();
	REQUIRE(orderJump(w, w.player, to));
	CHECK(me.docked == -1);
	const int turns = me.travelTotal;
	CHECK(turns == jumpTurns(w, from, to));
	for (int t = 0; t < turns; ++t) {
		CHECK(me.travelling());
		endTurn(w);
	}
	if (me.retreats == 0) {	// a crash on arrival would move us
		CHECK_FALSE(me.travelling());
		CHECK(me.subnet == to);
	}
}

TEST_CASE("the network lives on its own")
{
	World w = generate(11);
	const int startAgents = int(w.agents.size());
	int quarantined = 0, deleted = 0;
	for (int t = 0; t < 120; ++t) {
		endTurn(w);
		for (const Subnet& s : w.subnets) {
			CHECK(s.infection >= 0.f);
			CHECK(s.infection <= 1.f);
		}
		for (const Server& s : w.servers)
			for (int st : s.stock) CHECK(st >= 0);
	}
	for (const Subnet& s : w.subnets) quarantined += s.quarantined && !s.deep;
	deleted = w.swarmsDeleted;
	CHECK((w.cycle == 120 || w.ending != Ending::None));	// an idle player may lose the war first
	CHECK(int(w.agents.size()) > startAgents);	// swarms spawned
	CHECK(quarantined + deleted > 0);			// the war moved
	CHECK(w.news.size() > 5);
	// Rangers made money trading
	int profit = 0;
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger) profit += a.tradeProfit;
	CHECK(profit > 0);
	// the leaderboard holds every Ranger and the player
	CHECK(leaderboard(w).size() == 11);
}

TEST_CASE("same seed, same orders, same game")
{
	World a = generate(77), b = generate(77);
	for (int t = 0; t < 60; ++t) {
		endTurn(a);
		endTurn(b);
	}
	CHECK(a.news.size() == b.news.size());
	CHECK(a.swarmsDeleted == b.swarmsDeleted);
	CHECK(a.agents.size() == b.agents.size());
	CHECK(score(a) == score(b));
}

TEST_CASE("patching costs credits")
{
	World w = generate(2);
	w.standing.fill(0);	// Neutral everywhere: no standing bonus (standing.h)
	Agent& me = w.me();
	me.hull = 20;
	const int credits = me.credits;
	REQUIRE(patch(w, w.player));
	CHECK(me.hull == me.maxHull);
	CHECK(me.credits == credits - 120);	// 100 hull points at kHullPatchCost (200 before the 40% cut)
	CHECK_FALSE(patch(w, w.player));
}

TEST_CASE("a turn reports where things happened")
{
	World w = generate(11);
	int deleted = 0;
	for (int t = 0; t < 60; ++t) {
		endTurn(w);
		for (const SimEvent& e : w.events) {
			CHECK(e.subnet >= 0);
			CHECK(e.subnet < int(w.subnets.size()));
			deleted += e.type == SimEvent::Type::SwarmDeleted;
		}
	}
	CHECK(deleted == w.swarmsDeleted);
}
