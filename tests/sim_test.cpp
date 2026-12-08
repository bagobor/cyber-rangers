#include "sim/world.h"
#include "sim/standing.h"
#include "sim/tech.h"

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
	s.flow[0] = 2.f;
	const int asks = buyPrice(s, Good::Bandwidth);
	s.flow[0] = -2.f;
	CHECK(asks > sellPrice(s, Good::Bandwidth));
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
	s.flow[size_t(Good::Bandwidth)] = 0.f;	// the same stock, at a server that buys it
	s.flow[size_t(Good::Firmware)] = 2.f;	// (a hub with nothing else would run off bandwidth)
	REQUIRE(sell(w, w.player, Good::Bandwidth, 10));
	CHECK(me.cargo[size_t(Good::Bandwidth)] == 0);
	CHECK(me.credits < credits);	// the spread costs something
	CHECK(me.costBasis[size_t(Good::Bandwidth)] == 0);

	std::string why;
	CHECK_FALSE(sell(w, w.player, Good::Bandwidth, 1, &why));
	CHECK(!why.empty());

	// the hold is a limit
	s.flow[size_t(Good::Bandwidth)] = 2.f;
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

TEST_CASE("a quote says what a trade will move, the price shifting with each unit")
{
	World w = generate(7);
	Agent& me = w.me();
	REQUIRE(me.docked >= 0);
	me.skills[size_t(Skill::MarketOps)] = 3;	// quotes carry the rig's own prices
	me.credits = 900;
	const Good g = Good::Bandwidth;

	const Quote buying = quoteBuy(w, w.player, g, 1000);
	REQUIRE(buying.qty > 0);
	World after = w;
	REQUIRE(buy(after, after.player, g, 1000));
	CHECK(after.me().cargo[size_t(g)] == buying.qty);
	CHECK(w.me().credits - after.me().credits == buying.credits);

	after.servers[size_t(after.me().docked)].flow[size_t(g)] = 0.f;	// a server that buys it
	const Quote selling = quoteSell(after, after.player, g, 7);
	REQUIRE(selling.qty == 7);
	World sold = after;
	REQUIRE(sell(sold, sold.player, g, 7));
	CHECK(sold.me().credits - after.me().credits == selling.credits);
}

TEST_CASE("there is no quote for what cannot be traded")
{
	World w = generate(7);
	CHECK(quoteSell(w, w.player, Good::Bandwidth, 5).qty == 0);	// none in the cargo
	w.me().credits = 0;
	CHECK(quoteBuy(w, w.player, Good::Bandwidth, 5).qty == 0);
	w.me().docked = -1;
	w.me().credits = 1000;
	CHECK(quoteBuy(w, w.player, Good::Bandwidth, 5).qty == 0);
}

TEST_CASE("a full cargo takes nothing more, and says so")
{
	World w = generate(7);
	Agent& me = w.me();
	REQUIRE(me.docked >= 0);
	me.cargo[size_t(Good::Firmware)] = me.capacity;
	CHECK(quoteBuy(w, w.player, Good::Bandwidth, 10).qty == 0);
	std::string why;
	CHECK_FALSE(buy(w, w.player, Good::Bandwidth, 10, &why));
	CHECK(why == "cargo full");
}

TEST_CASE("every good has a line of lore that fits the market's row")
{
	for (int g = 0; g < kGoods; ++g) {
		const std::string line = goodBlurb(Good(g));
		CHECK(line.size() > 20);
		CHECK(line.size() <= 56);
		CHECK(line.back() == '.');
	}
}

TEST_CASE("a server sells only the goods it produces")
{
	World w = generate(7);
	Agent& me = w.me();
	Server& s = w.servers[size_t(me.docked)];
	const size_t g = size_t(Good::Bandwidth);
	s.stock[g] = 50;
	me.credits = 100000;

	s.flow[g] = 2.f;
	CHECK(produces(s, Good::Bandwidth));
	CHECK(buyPrice(s, Good::Bandwidth) > 0);

	for (float flow : { 0.6f, 0.f, -2.f }) {	// a trickle is not production
		s.flow[g] = flow;
		CHECK_FALSE(produces(s, Good::Bandwidth));
		CHECK(buyPrice(s, Good::Bandwidth) == 0);
		CHECK(buyPriceFor(me, s, Good::Bandwidth) == 0);
		CHECK(quoteBuy(w, w.player, Good::Bandwidth, 5).qty == 0);
		std::string why;
		CHECK_FALSE(buy(w, w.player, Good::Bandwidth, 5, &why));
		CHECK(why == "not made here");
		CHECK(me.cargoUsed() == 0);
	}

	// it still buys what it does not make
	CHECK(sellPrice(s, Good::Bandwidth) > 0);
	me.cargo[g] = 3;
	CHECK(sell(w, w.player, Good::Bandwidth, 3));
}

TEST_CASE("every good has somewhere to buy it, and every start sells something")
{
	for (uint64_t seed = 1; seed <= 30; ++seed) {
		CAPTURE(seed);
		const World w = generate(seed);
		for (int g = 0; g < kGoods; ++g) {
			CAPTURE(g);
			bool sold = false;
			for (const Server& s : w.servers) sold |= buyPrice(s, Good(g)) > 0;
			CHECK(sold);
		}
		const Server& start = w.servers[size_t(w.me().docked)];
		int forSale = 0;
		for (int g = 0; g < kGoods; ++g)
			forSale += buyPrice(start, Good(g)) > 0 && start.stock[size_t(g)] > 0 && goodTech(Good(g)) <= goodsCap(w, w.me().docked);
		CHECK(forSale > 0);
	}
}

TEST_CASE("a server does not buy what it makes")
{
	World w = generate(7);
	Agent& me = w.me();
	Server& s = w.servers[size_t(me.docked)];
	const size_t g = size_t(Good::Bandwidth);
	s.flow[g] = 2.f;
	s.stock[g] = 50;
	me.credits = 100000;
	REQUIRE(buy(w, w.player, Good::Bandwidth, 10));
	const int credits = me.credits;

	CHECK(sellPrice(s, Good::Bandwidth) == 0);
	CHECK(sellPriceFor(me, s, Good::Bandwidth) == 0);
	CHECK(quoteSell(w, w.player, Good::Bandwidth, 10).qty == 0);
	std::string why;
	CHECK_FALSE(sell(w, w.player, Good::Bandwidth, 10, &why));
	CHECK(why == "made here: sell it elsewhere");
	CHECK(me.credits == credits);
	CHECK(me.cargo[g] == 10);
}

TEST_CASE("a project asks nobody for what its hub makes")
{
	World w = generate(1);
	for (Server& s : w.servers) {
		if (s.project < 0) continue;
		const Good need = projectSpec(s.project).needs[0];
		s.tech = 3;	// a tier that can make any of them
		s.flow[size_t(Good::Compute)] = s.flow[size_t(Good::Blueprints)] = 2.f;	// and goods of its own
		s.flow[size_t(need)] = 2.f;
		CHECK_FALSE(projectNeeds(s, need));
		CHECK(marketTrend(s, need) == 1);
		s.flow[size_t(need)] = -2.f;
		CHECK(projectNeeds(s, need));
		CHECK(marketTrend(s, need) == -1);
	}
}

TEST_CASE("every faction hub has something for a new rig to buy")
{
	for (uint64_t seed = 1; seed <= 40; ++seed) {
		CAPTURE(seed);
		const World w = generate(seed);
		for (int i = 0; i < int(w.servers.size()); ++i) {
			const Server& s = w.servers[size_t(i)];
			if (s.kind != ServerKind::Hub || serverFaction(w, i) == Faction::None) continue;
			CAPTURE(s.name);
			CAPTURE(factionName(serverFaction(w, i)));
			int made = 0, forSale = 0;
			for (int g = 0; g < kGoods; ++g) {
				made += produces(s, Good(g));
				forSale += produces(s, Good(g)) && s.stock[size_t(g)] > 0 && goodTech(Good(g)) <= goodsCap(w, i);
			}
			CHECK(made >= 1);
			CHECK(forSale >= 1);
		}
	}
}

TEST_CASE("a glut hits a maker, a shortage a server that has to import")
{
	int gluts = 0, shortages = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		World w = generate(seed);
		for (int t = 0; t < 120; ++t) {
			const World before = w;
			endTurn(w);
			for (const NewsItem& n : w.news) {
				if (n.cycle != before.cycle || n.kind != NewsKind::Market) continue;
				const bool glut = n.text.find(": prices crash") != std::string::npos;
				if (!glut && n.text.find(": prices spike") == std::string::npos) continue;
				for (const Server& s : before.servers) {
					for (int g = 0; g < kGoods; ++g) {
						const std::string good = goodName(Good(g));
						const std::string text = good + (glut ? " flood " : " run short at ") + s.name + ":";
						if (n.text.rfind(text, 0) != 0) continue;
						CAPTURE(n.text);
						CHECK(produces(s, Good(g)) == glut);
						++(glut ? gluts : shortages);
					}
				}
			}
		}
	}
	CHECK(gluts > 20);
	CHECK(shortages > 20);
}

TEST_CASE("a hub makes nothing above its tier")
{
	World w = generate(7);
	Server& s = w.servers[size_t(w.me().docked)];
	REQUIRE(s.kind == ServerKind::Hub);
	const size_t c = size_t(Good::Compute);	// tier 3
	s.flow[c] = 3.f;
	s.flow[size_t(Good::Bandwidth)] = 3.f;
	s.tech = 2;
	CHECK_FALSE(produces(s, Good::Compute));
	CHECK(buyPrice(s, Good::Compute) == 0);
	CHECK(sellPrice(s, Good::Compute) > 0);	// it has to import it
	CHECK(stockFlow(s, Good::Compute) <= 0.f);	// and none piles up by itself
	s.tech = 3;
	CHECK(produces(s, Good::Compute));
	CHECK(stockFlow(s, Good::Compute) == 3.f);
}

TEST_CASE("a hub with nothing within its tier makes a basic good")
{
	World w = generate(7);
	Server& s = w.servers[size_t(w.me().docked)];
	for (float& f : s.flow) f = -2.f;
	s.flow[size_t(Good::Compute)] = s.flow[size_t(Good::Blueprints)] = 3.f;	// all it had is tier 3
	s.flow[size_t(Good::Firmware)] = -0.5f;
	s.tech = 2;
	CHECK(produces(s, Good::Firmware));	// the basic good it is least short of
	CHECK_FALSE(produces(s, Good::Bandwidth));
	CHECK(stockFlow(s, Good::Firmware) == kMakesFlow);
	s.tech = 3;
	CHECK_FALSE(produces(s, Good::Firmware));	// it has its own again
}

TEST_CASE("no hub makes a good above its tier, in a new network or a long war")
{
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		CAPTURE(seed);
		World w = generate(seed);
		for (int t = 0; t <= 100; ++t) {
			if (t % 50 == 0)
				for (const Server& s : w.servers) {
					if (s.kind != ServerKind::Hub) continue;
					int made = 0;
					for (int g = 0; g < kGoods; ++g) {
						if (!produces(s, Good(g))) continue;
						++made;
						CHECK(goodTech(Good(g)) <= s.tech);
					}
					CHECK(made >= 1);
				}
			endTurn(w);
		}
	}
}
