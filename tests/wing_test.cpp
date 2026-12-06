#include "sim/battle.h"
#include "sim/save.h"
#include "sim/skills.h"
#include "sim/wing.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <sstream>

using namespace cr;

namespace {

/// Docks the player at the first Ranger Node; returns the server.
int dockAtNode(World& w)
{
	for (int i = 0; i < int(w.servers.size()); ++i) {
		const Server& s = w.servers[size_t(i)];
		if (s.kind != ServerKind::RangerNode || w.subnets[size_t(s.subnet)].quarantined) continue;
		Agent& me = w.me();
		me.subnet = s.subnet;
		me.destination = -1;
		me.travelLeft = me.travelTotal = 0;
		REQUIRE(orderDock(w, w.player, i));
		return i;
	}
	FAIL("no Ranger Node");
	return -1;
}

/// Hires recruit `index` with credits to spare; returns the wingman's id.
int hire(World& w, int index = 0)
{
	dockAtNode(w);
	w.me().credits += 5000;
	std::string why;
	REQUIRE_MESSAGE(hireWingman(w, index, &why), why);
	return w.agents.back().id;
}

/// The player and its wing undocked in the player's subnet with `swarms` swarms; everyone else gone.
void arena(World& w, int swarms)
{
	orderUndock(w, w.player);
	const int s = w.me().subnet;
	int placed = 0;
	for (Agent& a : w.agents) {
		if (a.kind == AgentKind::Player || a.kind == AgentKind::Wingman) continue;
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime && placed < swarms) {
			a.subnet = s;
			a.destination = -1;
			++placed;
		} else {
			a.alive = false;
		}
	}
	// more swarms than the network holds: copies of the last one placed
	REQUIRE(placed > 0);
	int model = -1;
	for (const Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Purger && a.id != w.wardenPrime) model = a.id;
	for (; placed < swarms; ++placed) {
		Agent copy = w.agents[size_t(model)];
		copy.id = int(w.agents.size());
		copy.name = "Swarm #" + std::to_string(100 + placed);
		w.agents.push_back(copy);
	}
	w.subnets[size_t(s)].fleet = 0;
}

void autoplay(Battle& b)
{
	for (int r = 0; r < 120 && !b.over(); ++r) {
		aiPlot(b, b.player);
		battleRound(b);
	}
}

std::string text(const World& w)
{
	std::ostringstream out;
	writeSave(w, out, 0);
	return out.str();
}

} // namespace

TEST_CASE("Ranger Nodes post recruits and other servers do not")
{
	const World w = generate(1);
	int nodes = 0;
	for (const Server& s : w.servers) {
		if (s.kind != ServerKind::RangerNode) {
			CHECK(s.recruits.empty());
			continue;
		}
		++nodes;
		REQUIRE(int(s.recruits.size()) == kRecruitsPerNode);
		for (const Agent& r : s.recruits) {
			CHECK(r.kind == AgentKind::Wingman);
			CHECK(r.id == -1);
			CHECK(r.wage > 0);
			CHECK(r.hull == r.maxHull);
			CHECK_FALSE(r.mounts.empty());
			CHECK(skillPoints(r) == 0);
		}
	}
	CHECK(nodes > 0);
	// the boards use their own random numbers: the same seed makes the same network
	CHECK(text(generate(1)) == text(w));
}

TEST_CASE("hiring takes the fee, fills the wing up to its cap and empties the board slot")
{
	World w = generate(2);
	std::string why;
	CHECK_FALSE(hireWingman(w, 0, &why));	// not docked at a Ranger Node
	const int node = dockAtNode(w);
	w.me().credits = 0;
	CHECK_FALSE(hireWingman(w, 0, &why));
	CHECK(why.find("credits") != std::string::npos);
	const Agent recruit = w.servers[size_t(node)].recruits[0];
	w.me().credits = 5000;
	REQUIRE(hireWingman(w, 0, &why));
	CHECK(w.me().credits == 5000 - signingFee(recruit));
	CHECK(int(w.servers[size_t(node)].recruits.size()) == kRecruitsPerNode - 1);
	const Agent& wm = w.agents.back();
	CHECK(wm.kind == AgentKind::Wingman);
	CHECK(wm.leader == w.player);
	CHECK(wm.name == recruit.name);
	CHECK(wm.docked == w.me().docked);
	CHECK(wingOf(w, w.player) == std::vector<int>{ wm.id });
	// one rig without Botnet Command
	CHECK(wingCap(w.me()) == 1);
	CHECK_FALSE(hireWingman(w, 0, &why));
	CHECK(why.find("full") != std::string::npos);
	w.me().skills[size_t(Skill::Botnet)] = 4;
	CHECK(wingCap(w.me()) == 3);
	CHECK(hireWingman(w, 0, &why));
	CHECK(wingOf(w, w.player).size() == 2);
	// leaderboards are for Rangers
	for (int id : leaderboard(w)) CHECK(w.agents[size_t(id)].kind != AgentKind::Wingman);
}

TEST_CASE("the wing jumps, flies routes and docks with the player")
{
	World w = generate(3);
	chartAll(w);
	const int wm = hire(w);
	orderUndock(w, w.player);
	CHECK(w.agents[size_t(wm)].docked == -1);
	int far = -1;
	for (int s = 0; s < int(w.subnets.size()); ++s)
		if (findRoute(w, w.player, s).size() >= 2 && w.countIn(s, AgentKind::Purger) == 0) far = s;
	REQUIRE(far >= 0);
	REQUIRE(orderRoute(w, w.player, far));
	for (int t = 0; t < 40 && (w.me().travelling() || w.me().subnet != far); ++t) {
		if (w.pendingBattle >= 0) break;
		endTurn(w);
		const Agent& a = w.agents[size_t(wm)];
		CHECK(a.subnet == w.me().subnet);
		CHECK(a.destination == w.me().destination);
		CHECK(a.travelLeft == w.me().travelLeft);
	}
	CHECK(w.agents[size_t(wm)].alive);
}

TEST_CASE("wages come out every cycle, and an unpaid wingman quits")
{
	World w = generate(4);
	const int wm = hire(w);
	const int wage = w.agents[size_t(wm)].wage;
	REQUIRE(wingWage(w, w.player) == wage);
	w.me().credits = 1000;
	endTurn(w);
	CHECK(w.me().credits <= 1000 - wage);	// docked repairs may cost too, nothing else
	w.me().credits = 0;
	for (int t = 0; t < kUnpaidLimit - 1; ++t) {
		endTurn(w);
		w.me().credits = 0;
		CHECK(w.agents[size_t(wm)].alive);
	}
	endTurn(w);
	CHECK_FALSE(w.agents[size_t(wm)].alive);
	CHECK(wingOf(w, w.player).empty());
}

TEST_CASE("a dismissed wingman leaves, and a wing survives a save")
{
	World w = generate(5);
	const int wm = hire(w);
	std::istringstream in(text(w));
	World back;
	std::string why;
	REQUIRE_MESSAGE(readSave(in, back, &why), why);
	CHECK(text(back) == text(w));
	CHECK(wingOf(back, back.player) == std::vector<int>{ wm });
	REQUIRE(dismissWingman(w, wm, &why));
	CHECK(wingOf(w, w.player).empty());
	CHECK_FALSE(dismissWingman(w, wm, &why));
	// a leader that is out of range does not load
	World broken = back;
	broken.agents[size_t(wm)].leader = 999;
	std::istringstream bad(text(broken));
	CHECK_FALSE(readSave(bad, back, &why));
}

TEST_CASE("in a battle the wing lines up beside the player and fires at its lock")
{
	World w = generate(6);
	const int wm = hire(w);
	w.me().skills[size_t(Skill::Botnet)] = 2;	// one botnet drone too
	arena(w, 3);
	Battle b = startBattle(w, w.me().subnet);
	REQUIRE(b.units.size() >= 2);
	CHECK(b.units[0].agent == w.player);
	CHECK(b.units[1].agent == wm);
	CHECK(b.units[1].side == BattleSide::Coalition);
	CHECK(b.units.back().botnet);
	// lock the swarm furthest from the wingman: it goes for that one anyway
	int lock = -1;
	float far = -1.f;
	for (int u = 0; u < int(b.units.size()); ++u)
		if (b.hostile(0, u) && glm::distance(b.units[u].pos, b.units[1].pos) > far) {
			far = glm::distance(b.units[u].pos, b.units[1].pos);
			lock = u;
		}
	REQUIRE(plotTarget(b, b.player, lock));
	aiPlot(b, 1);
	CHECK(b.units[1].target == lock);
}

TEST_CASE("a wingman's kill pays the player and trains the wingman")
{
	World w = generate(7);
	const int wm = hire(w);
	arena(w, 1);
	int swarm = -1;
	for (const Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Purger && a.id != w.wardenPrime) swarm = a.id;
	REQUIRE(swarm >= 0);
	const int credits = w.me().credits, xp = w.agents[size_t(wm)].xp;
	Battle b = startBattle(w, w.me().subnet);
	for (Combatant& c : b.units)
		if (c.agent == swarm) {
			c.alive = false;
			c.hull = 0;
			c.downedBy = 1;	// the wingman
		}
	b.outcome = BattleOutcome::Won;
	finishBattle(w, b);
	CHECK(w.me().credits >= credits + 150);
	CHECK(w.agents[size_t(wm)].kills == 1);
	CHECK(w.agents[size_t(wm)].xp > xp);
	CHECK(w.me().kills == 0);
}

TEST_CASE("a wingman whose rig crashes bails out; a cautious one breaks off first")
{
	World w = generate(8);
	const int wm = hire(w);
	arena(w, 2);
	{
		Battle b = startBattle(w, w.me().subnet);
		b.units[1].alive = false;
		b.units[1].hull = 0;
		b.outcome = BattleOutcome::Escaped;
		finishBattle(w, b);
		CHECK_FALSE(w.agents[size_t(wm)].alive);
		CHECK(wingOf(w, w.player).empty());
	}
	// a cautious rig at a fifth of its hull heads out through the ring
	World v = generate(8);
	const int c = hire(v);
	v.agents[size_t(c)].aggression = 0.2f;
	arena(v, 2);
	Battle b = startBattle(v, v.me().subnet);
	REQUIRE(b.units[1].temper == Temper::Cautious);
	b.units[1].hull = b.units[1].maxHull / 5;
	for (int r = 0; r < 12 && b.units[1].active() && !b.over(); ++r) {
		plotMove(b, b.player, b.units[0].pos);	// the player holds still
		battleRound(b);
		b.units[1].hull = std::max(1, b.units[1].hull);
	}
	CHECK(b.units[1].escaped);
}

TEST_CASE("a wingman wins fights the player alone loses")
{
	auto wins = [](bool wing) {
		int won = 0;
		for (uint64_t seed = 1; seed <= 24; ++seed) {
			World w = generate(seed);
			if (wing) hire(w);
			else dockAtNode(w);
			arena(w, 6);
			Battle b = startBattle(w, w.me().subnet);
			autoplay(b);
			won += b.outcome == BattleOutcome::Won;
		}
		return won;
	};
	const int alone = wins(false), withWing = wins(true);
	MESSAGE("6 swarms, 24 seeds: won alone " << alone << ", with a wingman " << withWing);
	CHECK(withWing > alone);
}
