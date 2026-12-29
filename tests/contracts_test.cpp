#include "sim/contracts.h"
#include "sim/internal.h"
#include "sim/standing.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

using namespace cr;

namespace {

void dockAt(World& w, int server)
{
	Agent& me = w.me();
	me.subnet = w.servers[size_t(server)].subnet;
	me.destination = -1;
	me.docked = server;
}

/// The first offer of a kind anywhere, or -1 (an index into World::contracts).
int firstOffer(const World& w, ContractKind kind)
{
	for (int i = 0; i < int(w.contracts.size()); ++i)
		if (w.contracts[size_t(i)].kind == kind && w.contracts[size_t(i)].holder < 0) return i;
	return -1;
}

/// Takes the first offer of a kind for the player, docking where it is posted. Returns its id.
int take(World& w, ContractKind kind)
{
	const int index = firstOffer(w, kind);
	REQUIRE(index >= 0);
	const Contract c = w.contracts[size_t(index)];
	dockAt(w, c.issuer);
	std::string why;
	REQUIRE_MESSAGE(acceptContract(w, w.player, c.id, &why), why);
	return c.id;
}

} // namespace

TEST_CASE("boards: hubs post deliveries and bounties, darknet relays smuggling runs")
{
	const World w = generate(1);
	int deliveries = 0, smuggles = 0, bounties = 0;
	for (const Contract& c : w.contracts) {
		CHECK(c.holder < 0);
		CHECK(c.reward > 0);
		CHECK(c.deadline > w.cycle);
		const Server& issuer = w.servers[size_t(c.issuer)];
		switch (c.kind) {
		case ContractKind::Delivery:
			++deliveries;
			CHECK(issuer.kind == ServerKind::Hub);
			CHECK(w.servers[size_t(c.target)].subnet != issuer.subnet);
			CHECK(travelCycles(w, issuer.subnet, w.servers[size_t(c.target)].subnet) >= 2);
			break;
		case ContractKind::Smuggle:
			++smuggles;
			CHECK(issuer.kind == ServerKind::Darknet);
			CHECK(w.servers[size_t(c.target)].kind == ServerKind::Hub);
			break;
		case ContractKind::Bounty:
			++bounties;
			CHECK(c.amount > 0);
			break;
		case ContractKind::Quest: FAIL("no quests without a catalogue"); break;
		}
	}
	CHECK(deliveries >= 10);
	CHECK(smuggles >= 1);
	CHECK(bounties >= 3);
	// the same seed posts the same boards
	const World again = generate(1);
	REQUIRE(again.contracts.size() == w.contracts.size());
	for (size_t i = 0; i < w.contracts.size(); ++i) CHECK(again.contracts[i].reward == w.contracts[i].reward);
}

TEST_CASE("travel time follows the links and the rig")
{
	const World w = generate(1);
	const int a = w.me().subnet;
	CHECK(travelCycles(w, a, a) == 0);
	for (int b = 0; b < int(w.subnets.size()); ++b) {
		if (w.subnets[size_t(b)].deep) continue;
		const int t = travelCycles(w, a, b);
		CHECK(t >= 0);
		if (w.linked(a, b)) CHECK(t <= jumpTurns(w, a, b));
	}
	CHECK(travelCycles(w, a, w.deepSubnet) >= 0);	// it may be the target, just not a stop on the way
}

TEST_CASE("a delivery loads sealed packages and pays at the target")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	const Contract c = w.contracts[size_t(findContract(w, id))];
	Agent& me = w.me();
	CHECK(me.sealed == c.amount);
	CHECK(me.cargoUsed() == c.amount);
	CHECK(offersAt(w, c.issuer).size() < 4);
	CHECK(contractsOf(w, w.player).size() == 1);
	// sealed packages cannot be sold, and they leave less room to buy
	std::string why;
	const int credits = me.credits;
	me.subnet = w.servers[size_t(c.target)].subnet;
	me.docked = -1;
	REQUIRE(orderDock(w, w.player, c.target, &why));
	CHECK(findContract(w, id) < 0);
	CHECK(me.credits == credits + c.reward);
	CHECK(me.sealed == 0);
	CHECK(me.contractsDone == 1);
	// docking finished it: the screen gets a confirmation to show
	REQUIRE(w.settled.size() == 1);
	CHECK(w.settled[0].title == contractTitle(w, c));
	CHECK(w.settled[0].credits == c.reward);
	CHECK(w.settled[0].xp == kContractXp);
	CHECK(w.settled[0].server == c.target);
}

TEST_CASE("contract pay grows with the posting server's tech tier")
{
	// the same boards posted at tier 1 and tier 3 hubs: tier 3 pays 2.5 times as much
	World lo = generate(1), hi = generate(1);
	const int hub = lo.me().docked;
	lo.servers[size_t(hub)].tech = 1;
	hi.servers[size_t(hub)].tech = 3;
	Rng a(7), b(7);
	postContracts(lo, a, hub);
	postContracts(hi, b, hub);
	const std::vector<int> l = offersAt(lo, hub), h = offersAt(hi, hub);
	REQUIRE(l.size() == h.size());
	for (size_t i = 0; i < l.size(); ++i) {
		const Contract& x = lo.contracts[size_t(l[i])];
		const Contract& y = hi.contracts[size_t(h[i])];
		if (x.kind == ContractKind::Quest) continue;
		CHECK(y.reward >= x.reward * 2);
		CHECK(y.reward <= x.reward * 3);
	}
}

TEST_CASE("a missed deadline fails the contract and frees the hold")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	const int deadline = w.contracts[size_t(findContract(w, id))].deadline;
	const int credits = w.me().credits;
	while (w.cycle <= deadline) endTurn(w);
	CHECK(findContract(w, id) < 0);
	CHECK(w.me().sealed == 0);
	CHECK(w.me().contractsDone == 0);
	CHECK(w.me().credits == credits);
	CHECK(std::any_of(w.news.begin(), w.news.end(), [](const NewsItem& n) { return n.text.find("Contract failed") == 0; }));
}

TEST_CASE("a missed deadline is told to the player, with the reason")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	const Contract c = w.contracts[size_t(findContract(w, id))];
	while (w.cycle <= c.deadline) endTurn(w);
	REQUIRE(w.settled.size() == 1);
	CHECK(w.settled[0].title == contractTitle(w, c));
	CHECK(w.settled[0].failed == "The deadline passed.");
	CHECK(w.settled[0].credits == 0);
	CHECK(w.settled[0].faction == serverFaction(w, c.issuer));
	CHECK(w.settled[0].standing == kStandFailed);
}

TEST_CASE("a delivery's outlook: the trip, the time left and what is to spare")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	const Contract c = w.contracts[size_t(findContract(w, id))];
	const int target = w.servers[size_t(c.target)].subnet;
	const int trip = travelCycles(w, w.me().subnet, target, &w.me());
	REQUIRE(trip > 0);
	ContractOutlook o = contractOutlook(w, c);
	CHECK(o.timed);
	CHECK(o.subnet == target);
	CHECK(o.away == trip);
	CHECK(o.left == c.deadline - w.cycle);
	CHECK(o.spare == o.left - trip);
	// the deadline's own cycle counts: a trip as long as the time left still makes it
	w.cycle = c.deadline - trip;
	CHECK(contractOutlook(w, c).spare == 0);
	w.cycle += 1;
	CHECK(contractOutlook(w, c).spare == -1);
	w.cycle = c.deadline;
	checkContracts(w);
	CHECK(findContract(w, id) >= 0);
	// under way, the leg being flown counts too
	Agent& me = w.me();
	const int next = w.subnets[size_t(me.subnet)].links[0];
	me.docked = -1;
	me.destination = next;
	me.travelLeft = 2;
	const int onward = travelCycles(w, next, target, &me);
	REQUIRE(onward >= 0);
	CHECK(contractOutlook(w, c).away == 2 + onward);
	// in the target's subnet there is nothing left to fly
	me.destination = -1;
	me.travelLeft = 0;
	me.subnet = target;
	CHECK(contractOutlook(w, c).away == 0);
	// with no way in, the trip is unknown and the time left stands alone
	me.subnet = w.servers[size_t(c.issuer)].subnet;
	for (Subnet& sn : w.subnets) sn.links.erase(std::remove(sn.links.begin(), sn.links.end(), target), sn.links.end());
	o = contractOutlook(w, c);
	CHECK(o.subnet == target);
	CHECK(o.away == -1);
	CHECK(o.spare == o.left);
}

TEST_CASE("the player's trip is the route PLOT ROUTE flies: charted subnets only")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	chartAll(w);
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger) a.alive = false;	// no swarm to steer around
	const int here = w.me().subnet;
	// a destination whose quickest way has a first stop the charts can lose, for a longer way round
	bool found = false;
	for (int s = 0; s < int(w.servers.size()) && !found; ++s) {
		const int target = w.servers[size_t(s)].subnet;
		const std::vector<int> quickest = findRoute(w, w.player, target);
		if (quickest.size() < 2) continue;
		World x = w;
		x.charts[size_t(quickest.front())] = Chart::Hidden;
		const std::vector<int> around = findRoute(x, x.player, target);
		const int shortest = travelCycles(x, here, target, &x.me());
		if (around.empty() || routeTurns(x, x.player, around) <= shortest) continue;
		found = true;
		Contract& c = x.contracts[size_t(findContract(x, id))];
		c.target = s;
		const ContractOutlook o = contractOutlook(x, c);
		CHECK(o.charted);
		CHECK(o.away == routeTurns(x, x.player, around));
		CHECK(o.away > shortest);
		CHECK(o.spare == o.left - o.away);
	}
	REQUIRE(found);
}

TEST_CASE("the player's trip goes around swarms where the planner does")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	chartAll(w);
	int swarm = -1;
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger) {
			if (swarm < 0 && a.id != w.wardenPrime) swarm = a.id;
			a.alive = false;
		}
	REQUIRE(swarm >= 0);
	const int here = w.me().subnet;
	// a destination whose quickest way has a first stop a swarm can hold, for a longer way round
	bool found = false;
	for (int s = 0; s < int(w.servers.size()) && !found; ++s) {
		const int target = w.servers[size_t(s)].subnet;
		const std::vector<int> quickest = findRoute(w, w.player, target);
		if (quickest.size() < 2) continue;
		World x = w;
		Agent& held = x.agents[size_t(swarm)];
		held.alive = true;
		held.subnet = quickest.front();
		held.destination = -1;
		const std::vector<int> around = findRoute(x, x.player, target);
		const int shortest = travelCycles(x, here, target, &x.me());
		if (around.empty() || routeTurns(x, x.player, around) <= shortest) continue;
		found = true;
		Contract& c = x.contracts[size_t(findContract(x, id))];
		c.target = s;
		const ContractOutlook o = contractOutlook(x, c);
		CHECK(o.charted);
		CHECK(o.away == routeTurns(x, x.player, around));
		CHECK(o.away > shortest);
	}
	REQUIRE(found);
}

TEST_CASE("with no charted route the outlook gives the network's shortest way and says so")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	Contract& c = w.contracts[size_t(findContract(w, id))];
	chartAll(w);
	const int here = w.me().subnet;
	int far = -1;
	for (int s = 0; s < int(w.servers.size()) && far < 0; ++s)
		if (findRoute(w, w.player, w.servers[size_t(s)].subnet).size() >= 2) far = s;
	REQUIRE(far >= 0);
	c.target = far;
	const int target = w.servers[size_t(far)].subnet;
	CHECK(contractOutlook(w, c).charted);
	// the charts lose every subnet between the rig and the destination
	for (int i = 0; i < int(w.subnets.size()); ++i)
		if (i != here && i != target) w.charts[size_t(i)] = Chart::Hidden;
	REQUIRE(findRoute(w, w.player, target).empty());
	const ContractOutlook o = contractOutlook(w, c);
	CHECK_FALSE(o.charted);
	CHECK(o.away == travelCycles(w, here, target, &w.me()));
	CHECK(o.spare == o.left - o.away);
	// in the destination's subnet no chart is needed
	w.me().subnet = target;
	CHECK(contractOutlook(w, c).charted);
	CHECK(contractOutlook(w, c).away == 0);
}

TEST_CASE("under way, the trip counts the leg being flown and the plotted route after it")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	Contract& c = w.contracts[size_t(findContract(w, id))];
	chartAll(w);
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger) a.alive = false;
	int far = -1;
	for (int s = 0; s < int(w.servers.size()) && far < 0; ++s)
		if (findRoute(w, w.player, w.servers[size_t(s)].subnet).size() >= 3) far = s;
	REQUIRE(far >= 0);
	c.target = far;
	const int target = w.servers[size_t(far)].subnet;
	const int whole = contractOutlook(w, c).away;
	REQUIRE(orderRoute(w, w.player, target));
	const Agent& me = w.me();
	REQUIRE(me.travelling());
	CHECK(contractOutlook(w, c).away == whole);
	// hide the stops ahead, so a fresh plot from the leg's end finds no way: the route under way still counts
	for (int stop : me.route)
		if (stop != target) w.charts[size_t(stop)] = Chart::Hidden;
	const ContractOutlook o = contractOutlook(w, c);
	CHECK(o.charted);
	CHECK(o.away == whole);
}

TEST_CASE("a contract in a linked subnet counts the direct jump, as JUMP HERE flies it")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	Contract& c = w.contracts[size_t(findContract(w, id))];
	chartAll(w);
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger) a.alive = false;
	Agent& me = w.me();
	me.relics = { Relic::JumpLattice };	// every jump a cycle less: two short hops can beat one long jump
	// three subnets linked to each other, the third with a server
	int a = -1, b = -1, t = -1;
	for (int i = 0; i < int(w.subnets.size()) && t < 0; ++i)
		for (int j : w.subnets[size_t(i)].links)
			for (int k : w.subnets[size_t(i)].links)
				if (t < 0 && j != k && w.linked(j, k) && !w.subnets[size_t(k)].servers.empty()) a = i, b = j, t = k;
	REQUIRE(t >= 0);
	me.docked = -1;
	me.subnet = a;
	// in a line: the long jump takes 4 cycles (3 with the lattice), each half 2 (1 with it)
	const glm::vec2 at = w.subnets[size_t(a)].pos;
	w.subnets[size_t(b)].pos = at + glm::vec2(1.75f * kJumpSpeed, 0.f);
	w.subnets[size_t(t)].pos = at + glm::vec2(3.5f * kJumpSpeed, 0.f);
	const int direct = jumpTurns(w, a, t, &me);
	REQUIRE(direct == 3);
	REQUIRE(routeTurns(w, w.player, findRoute(w, w.player, t)) < direct);	// the planner would go by two hops
	c.target = w.subnets[size_t(t)].servers[0];
	const ContractOutlook o = contractOutlook(w, c);
	CHECK(o.charted);
	CHECK(o.away == direct);
	// under way to the subnet before it, the last jump is the direct one too
	me.subnet = b;
	me.destination = a;
	me.travelTotal = me.travelLeft = 2;
	CHECK(contractOutlook(w, c).away == 2 + direct);
}

TEST_CASE("a bounty's outlook has a trip only when it names a subnet; a quest has no deadline")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Bounty);
	Contract& c = w.contracts[size_t(findContract(w, id))];
	c.target = -1;
	ContractOutlook o = contractOutlook(w, c);
	CHECK(o.timed);
	CHECK(o.subnet == -1);
	CHECK(o.away == -1);
	CHECK(o.spare == o.left);
	const int far = w.subnets[size_t(w.me().subnet)].links[0];
	c.target = far;
	o = contractOutlook(w, c);
	CHECK(o.subnet == far);
	CHECK(o.away == travelCycles(w, w.me().subnet, far, &w.me()));
	CHECK(o.spare == o.left - o.away);
	Contract q;
	q.kind = ContractKind::Quest;
	q.holder = w.player;
	q.deadline = w.cycle - 5;
	o = contractOutlook(w, q);
	CHECK(!o.timed);
	CHECK(o.subnet == -1);
	CHECK(o.spare >= 0);
}

TEST_CASE("bounties count the swarms the holder deletes")
{
	World w = generate(1);
	// make the first bounty an "anywhere" one so any kill counts
	const int index = firstOffer(w, ContractKind::Bounty);
	REQUIRE(index >= 0);
	w.contracts[size_t(index)].target = -1;
	w.contracts[size_t(index)].amount = 2;
	const int id = take(w, ContractKind::Bounty);
	const int reward = w.contracts[size_t(findContract(w, id))].reward;
	Agent& me = w.me();
	std::vector<int> swarms;
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Purger) swarms.push_back(a.id);
	REQUIRE(swarms.size() >= 2);
	const int credits = me.credits;
	detail::deleted(w, w.agents[size_t(swarms[0])], &me, me.subnet);
	REQUIRE(findContract(w, id) >= 0);
	CHECK(w.contracts[size_t(findContract(w, id))].progress == 1);
	detail::deleted(w, w.agents[size_t(swarms[1])], &me, me.subnet);
	CHECK(findContract(w, id) < 0);
	CHECK(me.credits == credits + 2 * 150 + reward);
	CHECK(me.contractsDone == 1);
}

TEST_CASE("a bounty on one subnet ignores kills elsewhere")
{
	World w = generate(1);
	const int index = firstOffer(w, ContractKind::Bounty);
	REQUIRE(index >= 0);
	w.contracts[size_t(index)].target = 0;
	const int id = take(w, ContractKind::Bounty);
	Agent& me = w.me();
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Purger) {
			detail::deleted(w, w.agents[size_t(a.id)], &me, 1);
			break;
		}
	CHECK(w.contracts[size_t(findContract(w, id))].progress == 0);
}

TEST_CASE("security scans smugglers in the subnets it guards")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Smuggle);
	Agent& me = w.me();
	me.docked = -1;
	w.subnets[size_t(me.subnet)].fleet = 4;
	// keep the swarms away so nothing else happens to the rig
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger || a.kind == AgentKind::Pirate) a.alive = false;
	const int credits = me.credits;
	const int reward = w.contracts[size_t(findContract(w, id))].reward;
	for (int i = 0; i < 200 && findContract(w, id) >= 0; ++i) detail::scanSmugglers(w);
	CHECK(findContract(w, id) < 0);
	CHECK(me.sealed == 0);
	CHECK(me.credits == credits - std::min(credits, reward / 2));
	// the relay has no faction; the one that scanned you is the one that thinks less of you
	REQUIRE(w.settled.size() == 1);
	CHECK(w.settled[0].failed.find("seizes the contraband") != std::string::npos);
	CHECK(w.settled[0].faction == w.subnets[size_t(me.subnet)].owner);
	CHECK(w.settled[0].standing == (w.settled[0].faction == Faction::None ? 0 : kStandCaught));
}

namespace {

/// Of `flights` rigs with contraband, how many security catches on the first cycle that brings
/// them into a guarded subnet: the last stop, or one a plotted route passes through.
int caughtOnArrival(bool passing, int daemons, int flights)
{
	World base = generate(1);
	chartAll(base);
	for (Agent& a : base.agents)
		if (a.kind == AgentKind::Purger || a.kind == AgentKind::Pirate) a.alive = false;
	const int id = take(base, ContractKind::Smuggle);
	const Contract job = base.contracts[size_t(findContract(base, id))];
	const std::vector<int> path = findRoute(base, base.player, base.servers[size_t(job.target)].subnet);
	REQUIRE(path.size() >= 2);
	for (Subnet& s : base.subnets) s.fleet = 0;
	base.subnets[size_t(path[0])].fleet = daemons;
	REQUIRE(orderRoute(base, base.player, passing ? path[1] : path[0]));
	base.me().travelLeft = 1;
	int caught = 0;
	for (int i = 0; i < flights; ++i) {
		World w = base;
		w.rng = Rng(uint64_t(i) + 1);
		endTurn(w);
		REQUIRE(w.me().subnet == path[0]);
		CHECK(w.me().travelling() == passing);
		caught += findContract(w, id) < 0;
	}
	return caught;
}

} // namespace

TEST_CASE("a plotted route through a guarded subnet faces the scan a stop there does")
{
	const int stop = caughtOnArrival(false, 2, 1000), pass = caughtOnArrival(true, 2, 1000);
	CHECK(stop > 40);
	CHECK(pass > 40);
	CHECK(std::abs(stop - pass) < 40);
}

TEST_CASE("a subnet full of security daemons catches about one smuggler in eight")
{
	const int caught = caughtOnArrival(false, 4, 1000);
	CHECK(caught > 90);
	CHECK(caught < 150);
}

TEST_CASE("security does not scan a smuggler between subnets")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Smuggle);
	Agent& me = w.me();
	for (Subnet& s : w.subnets) s.fleet = 4;
	me.docked = -1;
	me.destination = w.servers[size_t(w.contracts[size_t(findContract(w, id))].target)].subnet;
	me.travelTotal = 3;
	me.travelLeft = 2;
	for (int i = 0; i < 200; ++i) detail::scanSmugglers(w);
	CHECK(findContract(w, id) >= 0);
}

TEST_CASE("contract limits: docked at the issuer, three at a time, room in the hold")
{
	World w = generate(1);
	const int index = firstOffer(w, ContractKind::Delivery);
	const Contract c = w.contracts[size_t(index)];
	std::string why;
	w.me().docked = -1;
	CHECK_FALSE(acceptContract(w, w.player, c.id, &why));
	dockAt(w, c.issuer);
	w.me().cargo[0] = w.me().capacity;
	CHECK_FALSE(acceptContract(w, w.player, c.id, &why));
	CHECK(why.find("hold") != std::string::npos);
	w.me().cargo[0] = 0;
	// fill the slots with whatever is on offer anywhere
	int taken = 0;
	for (int i = 0; i < int(w.contracts.size()) && taken < kMaxContracts; ++i) {
		Contract& o = w.contracts[size_t(i)];
		if (o.holder >= 0 || o.kind == ContractKind::Quest) continue;
		dockAt(w, o.issuer);
		if (acceptContract(w, w.player, o.id)) ++taken;
	}
	REQUIRE(taken == kMaxContracts);
	const int more = firstOffer(w, ContractKind::Delivery);
	dockAt(w, w.contracts[size_t(more)].issuer);
	CHECK_FALSE(acceptContract(w, w.player, w.contracts[size_t(more)].id, &why));
	CHECK(why.find("three") != std::string::npos);
	// dropping one frees a slot and the hold
	const int held = w.contracts[size_t(contractsOf(w, w.player).front())].id;
	CHECK(abandonContract(w, w.player, held));
	CHECK(w.settled.empty());	// you know: you dropped it
	CHECK(contractsOf(w, w.player).size() == size_t(kMaxContracts - 1));
}

TEST_CASE("a crash loses the packages")
{
	World w = generate(1);
	const int id = take(w, ContractKind::Delivery);
	detail::retreat(w, w.me(), "a test");
	CHECK(findContract(w, id) < 0);
	CHECK(w.me().sealed == 0);
	REQUIRE(w.settled.size() == 1);
	CHECK(w.settled[0].failed == "The packages went down with the hold.");
}

TEST_CASE("AI Rangers take jobs off the boards and finish some")
{
	World w = generate(3);
	for (int i = 0; i < 90; ++i) endTurn(w);
	int done = 0;
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger) done += a.contractsDone;
	CHECK(done > 0);
	// boards repost: there is still work on offer
	int offers = 0;
	for (const Contract& c : w.contracts) offers += c.holder < 0;
	CHECK(offers > 5);
}

TEST_CASE("the quest catalogue puts a quest on the home hub's board")
{
	World w = generate(1);
	setQuestCatalogue(w, { { "a", "Quest A", "blurb", ServerKind::Hub, 1000 }, { "b", "Quest B", "blurb", ServerKind::Darknet, 900 } });
	const std::vector<int> home = offersAt(w, w.me().docked);
	CHECK(std::any_of(home.begin(), home.end(), [&](int i) { return w.contracts[size_t(i)].quest == "a"; }));
	// each quest is on one board at most
	int a = 0;
	for (const Contract& c : w.contracts) a += c.quest == "a";
	CHECK(a == 1);
	// quests are for the player only
	const int index = findContract(w, w.contracts[size_t(home.front())].id);
	for (Agent& r : w.agents)
		if (r.kind == AgentKind::Ranger) {
			r.subnet = w.me().subnet;
			r.docked = w.me().docked;
			for (int i : offersAt(w, r.docked))
				if (w.contracts[size_t(i)].kind == ContractKind::Quest) CHECK_FALSE(acceptContract(w, r.id, w.contracts[size_t(i)].id));
			break;
		}
	(void)index;
}
