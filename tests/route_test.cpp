#include "sim/world.h"

#include <doctest/doctest.h>

#include <algorithm>

using namespace cr;

namespace {

/// A quiet network: no swarms, black-hats or AI Rangers to get in the way.
World quiet(uint64_t seed)
{
	World w = generate(seed);
	for (Agent& a : w.agents)
		if (a.kind != AgentKind::Player) a.alive = false;
	for (Subnet& s : w.subnets) {
		s.infection = 0.f;
		s.quarantined = false;
	}
	w.me().docked = -1;
	return w;
}

/// The subnet with the longest quickest route from the player.
int farthest(const World& w)
{
	int best = -1;
	size_t hops = 0;
	for (int s = 0; s < int(w.subnets.size()); ++s) {
		if (w.subnets[size_t(s)].deep) continue;
		const size_t n = findRoute(w, w.player, s).size();
		if (n > hops) {
			hops = n;
			best = s;
		}
	}
	return best;
}

} // namespace

TEST_CASE("a route follows jump links and goes around fallen subnets")
{
	for (uint64_t seed = 1; seed <= 6; ++seed) {
		World w = generate(seed);
		const std::vector<int> route = findRoute(w, w.player, w.deepSubnet);
		REQUIRE_FALSE(route.empty());
		CHECK(route.back() == w.deepSubnet);
		int from = w.me().subnet;
		for (size_t i = 0; i < route.size(); ++i) {
			CHECK(w.linked(from, route[i]));
			if (i + 1 < route.size()) {
				CHECK_FALSE(w.subnets[size_t(route[i])].quarantined);
				CHECK_FALSE(w.subnets[size_t(route[i])].deep);
			}
			from = route[i];
		}
		CHECK(routeTurns(w, w.player, route) >= int(route.size()));
		CHECK(findRoute(w, w.player, w.me().subnet).empty());
	}
}

TEST_CASE("a plotted route flies itself, a jump an arrival")
{
	World w = quiet(2);
	const int target = farthest(w);
	REQUIRE(target >= 0);
	const std::vector<int> route = findRoute(w, w.player, target);
	REQUIRE(route.size() >= 3);
	const int turns = routeTurns(w, w.player, route);
	REQUIRE(orderRoute(w, w.player, target));
	CHECK(w.me().destination == route.front());
	CHECK(w.me().route == std::vector<int>(route.begin() + 1, route.end()));
	int t = 0;
	while (w.me().travelling() && t < 100) {
		endTurn(w);
		++t;
	}
	CHECK(t == turns);
	CHECK(w.me().subnet == target);
	CHECK(w.me().route.empty());
}

TEST_CASE("hostiles where the rig arrives halt the route, and the fight starts there")
{
	World w = quiet(3);
	const int target = farthest(w);
	const std::vector<int> route = findRoute(w, w.player, target);
	REQUIRE(route.size() >= 3);
	REQUIRE(orderRoute(w, w.player, target));
	// a swarm moves into the first stop after the route is plotted
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime) {
			a.alive = true;
			a.subnet = route.front();
			a.destination = -1;
			a.attack = 0;	// it waits for the player instead of fighting
			break;
		}
	REQUIRE(w.countIn(route.front(), AgentKind::Purger) == 1);
	for (int t = 0; t < 30 && w.me().travelling(); ++t) endTurn(w);
	CHECK(w.me().subnet == route.front());
	CHECK(w.me().route.empty());
	CHECK(w.pendingBattle == route.front());
}

TEST_CASE("a jump by hand or docking ends a plotted route")
{
	World w = quiet(4);
	const int target = farthest(w);
	REQUIRE(orderRoute(w, w.player, target));
	REQUIRE_FALSE(w.me().route.empty());
	// land at the first stop with the route still set, then jump somewhere else by hand
	Agent& me = w.me();
	me.subnet = me.destination;
	me.destination = -1;
	me.travelLeft = me.travelTotal = 0;
	const int other = w.subnets[size_t(me.subnet)].links.front();
	REQUIRE(orderJump(w, w.player, other));
	CHECK(me.route.empty());
}

TEST_CASE("the route finder avoids a subnet with swarms when another way costs less")
{
	World w = quiet(5);
	const int target = farthest(w);
	const std::vector<int> plain = findRoute(w, w.player, target);
	REQUIRE(plain.size() >= 2);
	// swarms in the first stop: the route changes, or costs at least as much
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime) {
			a.alive = true;
			a.subnet = plain.front();
			break;
		}
	const std::vector<int> around = findRoute(w, w.player, target);
	REQUIRE_FALSE(around.empty());
	const bool avoids = std::find(around.begin(), around.end() - 1, plain.front()) == around.end() - 1;
	// either it goes around, for at most the 4 cycles the swarms would cost, or there was no way around
	if (avoids) CHECK(routeTurns(w, w.player, around) <= routeTurns(w, w.player, plain) + 4);
	else CHECK(around == plain);
}
