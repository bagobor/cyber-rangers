#include "sim/battle.h"
#include "sim/fitting.h"
#include "sim/salvage.h"
#include "sim/skills.h"

#include <doctest/doctest.h>

#include <algorithm>

using namespace cr;

namespace {

/// The player alone and undocked in the home subnet with `swarms` Purger
/// swarms and `fleet` security daemons; everyone else is gone.
World arena(int swarms, int fleet = 0, uint64_t seed = 1)
{
	World w = generate(seed);
	const int s = w.me().subnet;
	w.me().docked = -1;
	int placed = 0;
	for (Agent& a : w.agents) {
		if (a.kind == AgentKind::Player) continue;
		if (a.kind == AgentKind::Purger && placed < swarms) {
			a.subnet = s;
			a.destination = -1;
			++placed;
		} else {
			a.alive = false;
		}
	}
	REQUIRE(placed == swarms);
	w.subnets[size_t(s)].fleet = fleet;
	return w;
}

/// Plays rounds with the player on autopilot until the battle ends.
void autoplay(Battle& b, int maxRounds = 80)
{
	for (int r = 0; r < maxRounds && !b.over(); ++r) {
		aiPlot(b, b.player);
		battleRound(b);
	}
}

int count(const Battle& b, BattleSide side)
{
	return int(std::count_if(b.units.begin(), b.units.end(), [&](const Combatant& c) { return c.side == side; }));
}

} // namespace

TEST_CASE("a battle lines up both sides inside the ring")
{
	World w = arena(2, 2);
	const Battle b = startBattle(w, w.me().subnet);
	REQUIRE(b.units.size() == 5);
	CHECK(b.units[size_t(b.player)].agent == w.player);
	CHECK(count(b, BattleSide::Coalition) == 3);	// you and two daemons
	CHECK(count(b, BattleSide::Purger) == 2);
	CHECK_FALSE(b.raid);
	for (const Combatant& c : b.units) {
		CHECK(glm::length(c.pos) < b.radius);
		CHECK((c.side == BattleSide::Coalition ? c.pos.x < 0.f : c.pos.x > 0.f));
		CHECK(c.cooldown.size() == c.mounts.size());
	}
	CHECK(b.hostile(0, 3));
	CHECK_FALSE(b.hostile(0, 1));
}

TEST_CASE("a move goes no further than the unit's speed")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	const glm::vec2 start = b.units[0].pos;
	plotMove(b, 0, start + glm::vec2(100.f, 0.f));
	CHECK(glm::distance(b.units[0].plot, start) == doctest::Approx(b.units[0].speed));
	plotMove(b, 0, start + glm::vec2(1.f, 0.f));
	CHECK(glm::distance(b.units[0].plot, start) == doctest::Approx(1.f));
	CHECK_FALSE(plotTarget(b, 0, 0));	// not yourself
	CHECK(plotTarget(b, 0, 1));
}

TEST_CASE("the player beats one swarm and collects the bounty")
{
	World w = arena(1);
	const int credits = w.me().credits;
	Battle b = startBattle(w, w.me().subnet);
	const int swarm = b.units[1].agent;
	autoplay(b);
	REQUIRE(b.outcome == BattleOutcome::Won);
	CHECK(b.round > 1);
	finishBattle(w, b);
	CHECK_FALSE(w.agents[size_t(swarm)].alive);
	CHECK(w.me().kills == 1);
	CHECK(w.me().credits == credits + 150);
	CHECK(w.swarmsDeleted == 1);
	CHECK(w.pendingBattle == -1);
	// shooting wore the mounts down, and the patch bill shows it
	float wear = 0.f;
	for (const Mount& m : w.me().mounts) wear += m.wear;
	CHECK(wear > 0.f);
	CHECK(patchCost(w.me()) > int(float(w.me().maxHull - w.me().hull) * kHullPatchCost));
	finishBattle(w, b);	// once only
	CHECK(w.me().kills == 1);
}

TEST_CASE("a won fight reports what the rig came out with")
{
	World w = arena(2);
	const int credits = w.me().credits, xp = w.me().xp;
	const PacketField* adrift = fieldIn(w, w.me().subnet);
	const int packets = adrift ? adrift->total() : 0;
	Battle b = startBattle(w, w.me().subnet);
	autoplay(b);
	REQUIRE(b.outcome == BattleOutcome::Won);
	finishBattle(w, b);
	const BattleReport& r = b.report;
	CHECK(r.swarms == 2);
	CHECK(r.allies == 0);
	CHECK(r.bounty > 0);
	CHECK(r.bounty + r.siphon == w.me().credits - credits);
	CHECK(r.xp == w.me().xp - xp);
	CHECK(r.fragments == w.me().fragments);
	CHECK(r.fragments >= 2);
	REQUIRE(fieldIn(w, b.subnet));
	CHECK(r.packets == fieldIn(w, b.subnet)->total() - packets);
	CHECK(r.packets > 0);
}

/// The fight's one swarm, deleted by the unit at `by`.
void fell(Battle& b, int by)
{
	for (Combatant& c : b.units)
		if (c.side == BattleSide::Purger) {
			c.alive = false;
			c.downedBy = by;
		}
	b.outcome = BattleOutcome::Won;
}

TEST_CASE("a swarm your botnet deletes pays you")
{
	World w = arena(1);
	w.me().skills[size_t(Skill::Botnet)] = 2;
	const int credits = w.me().credits;
	Battle b = startBattle(w, w.me().subnet);
	int drone = -1;
	for (int u = 0; u < int(b.units.size()); ++u)
		if (b.units[size_t(u)].botnet) drone = u;
	REQUIRE(drone >= 0);
	fell(b, drone);
	finishBattle(w, b);
	CHECK(b.report.swarms == 1);
	CHECK(b.report.bounty > 0);
	CHECK(w.me().credits == credits + b.report.bounty);
}

TEST_CASE("a swarm a security daemon deletes pays you nothing, and the report says who had it")
{
	World w = arena(1, 1);
	const int credits = w.me().credits;
	Battle b = startBattle(w, w.me().subnet);
	int daemon = -1;
	for (int u = 0; u < int(b.units.size()); ++u)
		if (b.units[size_t(u)].agent < 0 && b.units[size_t(u)].side == BattleSide::Coalition) daemon = u;
	REQUIRE(daemon >= 0);
	fell(b, daemon);
	finishBattle(w, b);
	CHECK(b.report.swarms == 0);
	CHECK(b.report.allies == 1);
	CHECK(b.report.bounty == 0);
	CHECK(w.me().credits == credits);
}

TEST_CASE("worn mounts miss more, broken ones stay silent, patching fixes them")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	// put the swarm in reach of every mount
	b.units[1].pos = b.units[0].pos + glm::vec2(2.f, 0.f);
	const float fresh = hitChance(b, 0, 1, 0);
	b.units[0].mounts[0].wear = 0.5f;
	CHECK(hitChance(b, 0, 1, 0) < fresh);
	CHECK(fireTarget(b, 0, 0) == 1);
	b.units[0].mounts[0].wear = 1.f;
	CHECK(fireTarget(b, 0, 0) == -1);
	toggleMount(b, 0, 1);
	CHECK(fireTarget(b, 0, 1) == -1);	// switched off

	Agent& me = w.me();
	me.mounts[0].wear = 0.5f;
	me.docked = w.subnets[size_t(me.subnet)].servers[0];
	CHECK(patchCost(me) == int(std::lround(0.5f * kPartPatchCost)));	// 36
	CHECK(patch(w, w.player));
	CHECK(me.mounts[0].wear == 0.f);
	CHECK(patchCost(me) == 0);
	CHECK_FALSE(patch(w, w.player));
}

TEST_CASE("crossing the ring breaks off the fight")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	for (int r = 0; r < 20 && !b.over(); ++r) {
		plotMove(b, 0, glm::vec2(-100.f, 0.f));
		battleRound(b);
	}
	REQUIRE(b.outcome == BattleOutcome::Escaped);
	finishBattle(w, b);
	CHECK(w.me().alive);
	CHECK(w.me().docked == -1);
	CHECK(w.news.back().text.find("break off") != std::string::npos);
}

TEST_CASE("a lost battle restores the player from the last dock's snapshot")
{
	World w = arena(3);
	Agent& me = w.me();
	const int home = me.subnet;
	const int server = w.subnets[size_t(home)].servers[0];
	REQUIRE(orderDock(w, w.player, server));
	me.credits = 2000;
	me.xp = xpForLevel(2) + 30;
	me.fragments = 4;	// in the hold at the dock: lost all the same
	const int hull = me.hull;
	orderUndock(w, w.player);	// the snapshot
	REQUIRE(w.snapshots.size() == 1);
	CHECK(w.snapshots.back().server == server);
	CHECK(w.snapshots.back().credits == 2000);
	// what happens after the dock is lost
	me.credits = 2600;
	me.cargo[0] = 10;
	me.fragments = 7;
	me.mounts[0].tier = 3;
	me.hull = 5;
	me.maxFirewall = 0;
	Battle b = startBattle(w, home);
	autoplay(b);
	REQUIRE(b.outcome == BattleOutcome::Lost);
	finishBattle(w, b);
	CHECK(me.retreats == 1);
	CHECK(me.cargoUsed() == 0);
	CHECK(me.fragments == 0);
	CHECK(w.restore.fragmentsLost >= 7);
	CHECK(me.credits == 2000);
	CHECK(me.hull == hull);
	CHECK(me.mounts[0].tier == 1);
	CHECK(me.docked == server);
	CHECK(me.xp == xpForLevel(2));	// the level stays, the progress toward the next is gone
	CHECK(w.restore.pending);
	CHECK(w.restore.server == server);
	CHECK(w.restore.cargoLost == 10);
	CHECK(w.restore.xpLost >= 30);	// and what the fatal fight's kills earned
	CHECK(w.restore.nextLevel == 3);
	CHECK(w.restore.creditsBefore >= 2600);	// bounties from the fatal fight included
	CHECK(w.restore.creditsAfter == 2000);
}

TEST_CASE("snapshots in infected subnets are lost: the restore takes the last good one")
{
	World w = generate(1);
	chartAll(w);
	Agent& me = w.me();
	// two docks: an older one at home, a newer one next door
	const int home = me.subnet;
	REQUIRE(orderDock(w, w.player, w.subnets[size_t(home)].servers[0]));
	me.credits = 1000;
	orderUndock(w, w.player);
	const int next = w.subnets[size_t(home)].links[0];
	me.subnet = next;
	REQUIRE(orderDock(w, w.player, w.subnets[size_t(next)].servers[0]));
	me.credits = 3000;
	orderUndock(w, w.player);
	REQUIRE(w.snapshots.size() == 2);
	w.subnets[size_t(home)].infection = 0.f;
	w.subnets[size_t(home)].quarantined = false;
	w.subnets[size_t(next)].infection = 0.2f;	// the newer one is corrupted
	crashPlayer(w, "a test");
	CHECK(w.restore.corrupted == 1);
	CHECK_FALSE(w.restore.fallback);
	CHECK(me.docked == w.subnets[size_t(home)].servers[0]);
	CHECK(me.credits == 1000);
	CHECK(w.snapshots.size() == 1);
	// that one falls too: nothing clean left, the rig reboots as it is at a safe hub
	me.credits = 1500;
	orderUndock(w, w.player);
	w.snapshots.clear();
	REQUIRE(orderDock(w, w.player, w.subnets[size_t(home)].servers[0]));
	orderUndock(w, w.player);
	w.subnets[size_t(home)].quarantined = true;
	crashPlayer(w, "a test");
	CHECK(w.restore.corrupted == 1);
	CHECK(w.restore.fallback);
	CHECK(w.snapshots.empty());
	CHECK(me.credits == 1500);
	REQUIRE(me.docked >= 0);
	CHECK(me.subnet != home);
	CHECK(w.servers[size_t(me.docked)].kind == ServerKind::Hub);
	CHECK(w.subnets[size_t(me.subnet)].infection == 0.f);	// a clean hub
}

TEST_CASE("the player keeps the last eight snapshots")
{
	World w = generate(1);
	Agent& me = w.me();
	const int server = w.subnets[size_t(me.subnet)].servers[0];
	for (int i = 0; i < 12; ++i) {
		REQUIRE(orderDock(w, w.player, server));
		me.credits = 100 * i;
		orderUndock(w, w.player);
	}
	REQUIRE(int(w.snapshots.size()) == kMaxSnapshots);
	CHECK(w.snapshots.front().credits == 400);
	CHECK(w.snapshots.back().credits == 1100);
}

TEST_CASE("daemons that fall leave the subnet's fleet")
{
	// many swarms against two daemons: daemons fall and the fleet shrinks
	World w = arena(3, 2);
	w.me().hull = w.me().maxHull = 2000;	// the player outlives them
	Battle b = startBattle(w, w.me().subnet);
	autoplay(b, 200);
	int fallen = 0;
	for (const Combatant& c : b.units) fallen += c.agent < 0 && !c.alive;
	finishBattle(w, b);
	CHECK(w.subnets[size_t(w.me().subnet)].fleet == 2 - fallen);
}

TEST_CASE("endTurn hands the player's fight to a battle")
{
	World w = arena(1);
	const int hull = w.me().hull;
	endTurn(w);
	CHECK(w.pendingBattle == w.me().subnet);
	CHECK(w.me().hull == hull);	// nobody fought the player off-screen
	// docked, the server's firewall keeps them off
	World d = arena(1);
	d.me().docked = d.subnets[size_t(d.me().subnet)].servers[0];
	endTurn(d);
	CHECK(d.pendingBattle == -1);
}

TEST_CASE("the engagement the turn's end would bring can be read ahead")
{
	// a swarm beside an undocked rig: it will engage, and endTurn does as told
	World w = arena(1);
	CHECK(engageRisk(w) == Engage::Sure);
	endTurn(w);
	CHECK(w.pendingBattle == w.me().subnet);
	// docked, patching up or jumping away: left alone
	World d = arena(1);
	d.me().docked = d.subnets[size_t(d.me().subnet)].servers[0];
	CHECK(engageRisk(d) == Engage::None);
	d.me().docked = -1;
	d.me().downTurns = 2;
	CHECK(engageRisk(d) == Engage::None);
	d.me().downTurns = 0;
	d.me().destination = d.subnets[size_t(d.me().subnet)].links[0];
	CHECK(engageRisk(d) == Engage::None);
	// black-hats alone only may; an empty subnet brings nothing
	World h = arena(1);
	for (Agent& a : h.agents)
		if (a.kind == AgentKind::Purger && a.subnet == h.me().subnet) a.kind = AgentKind::Pirate;
	CHECK(engageRisk(h) == Engage::Maybe);
	for (Agent& a : h.agents)
		if (a.kind == AgentKind::Pirate && a.subnet == h.me().subnet) a.alive = false;
	CHECK(engageRisk(h) == Engage::None);
}

TEST_CASE("a docked rig can ask what leaving the dock would bring")
{
	// CAPTURE from a dock undocks first: the risk it reads is the one the rig meets outside
	World w = arena(1);
	w.me().docked = w.subnets[size_t(w.me().subnet)].servers[0];
	CHECK(engageRisk(w) == Engage::None);
	CHECK(engageRisk(w, true) == Engage::Sure);
	orderUndock(w, w.player);
	endTurn(w);
	CHECK(w.pendingBattle == w.me().subnet);
	// black-hats alone only may; a rig patching up or jumping stays out of it either way
	World h = arena(1);
	for (Agent& a : h.agents)
		if (a.kind == AgentKind::Purger && a.subnet == h.me().subnet) a.kind = AgentKind::Pirate;
	h.me().docked = h.subnets[size_t(h.me().subnet)].servers[0];
	CHECK(engageRisk(h, true) == Engage::Maybe);
	h.me().downTurns = 2;
	CHECK(engageRisk(h, true) == Engage::None);
}

TEST_CASE("battles are deterministic")
{
	World a = arena(2, 1), b = arena(2, 1);
	Battle x = startBattle(a, a.me().subnet), y = startBattle(b, b.me().subnet);
	autoplay(x);
	autoplay(y);
	CHECK(x.round == y.round);
	CHECK(x.log == y.log);
	CHECK(x.outcome == y.outcome);
}

TEST_CASE("a mount rests its reload rounds between shots")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	b.units[1].hull = b.units[1].maxHull = 100000;
	b.units[1].pos = b.units[1].from = b.units[0].pos + glm::vec2(4.f, 0.f);
	b.units[1].speed = 0.f;	// held in front of the guns (it would flank them)
	int laser = 0, bomb = 0;
	for (int r = 0; r < 6; ++r) {
		CHECK(b.units[0].cooldown[0] == 0);	// the laser never rests
		battleRound(b);
		for (const Shot& s : b.shots) {
			if (s.from != 0) continue;
			laser += s.weapon == Weapon::Icebreaker;
			bomb += s.weapon == Weapon::LogicBomb;
		}
	}
	CHECK(laser == 6);
	CHECK(bomb == 2);	// rounds 1 and 4
}

TEST_CASE("a missile salvo fires 35% faster than a one-round rest")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[0];
	me.hull = me.maxHull = 100000;
	me.mounts = { { Weapon::PurgeMissile } };
	me.cooldown.assign(1, 0);
	b.units[1].hull = b.units[1].maxHull = 100000;
	b.units[1].pos = b.units[1].from = me.pos + glm::vec2(4.f, 0.f);
	b.units[1].speed = 0.f;
	CHECK(shotInterval(weaponSpec(Weapon::PurgeMissile)) == doctest::Approx(2.f / 1.35f));
	int salvos = 0;
	for (int r = 0; r < 20; ++r) {
		battleRound(b);
		for (const Shot& s : b.shots) salvos += s.from == 0;
	}
	CHECK(salvos >= 13);	// 20 / 1.48; a one-round rest fires 10
	CHECK(salvos <= 14);
}

TEST_CASE("shots draw on the energy store: a hungry mount waits, then fires first")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[0];
	CHECK(me.charge == coreSpec(1).output);
	CHECK(me.energy == coreSpec(1).store);
	b.units[1].hull = b.units[1].maxHull = 100000;
	b.units[1].pos = me.pos + glm::vec2(4.f, 0.f);
	me.mounts = { { Weapon::LogicBomb }, { Weapon::LogicBomb }, { Weapon::LogicBomb }, { Weapon::LogicBomb } };
	me.cooldown.assign(4, 0);
	me.energy = me.maxEnergy = 12;
	me.charge = 6;
	auto fired = [&] {
		std::vector<int> out;
		for (const Shot& s : b.shots)
			if (s.from == 0) out.push_back(s.mount);
		return out;
	};
	battleRound(b);
	CHECK(fired() == std::vector<int>{ 0, 1, 2 });	// 12 energy: three bombs, the fourth waits
	CHECK(me.energy == 6);
	battleRound(b);
	CHECK(fired() == std::vector<int>{ 3 });	// the hungry one goes first
	// a unit without a core fires freely
	me.charge = 0;
	me.energy = 0;
	me.cooldown.assign(4, 0);
	battleRound(b);
	CHECK(fired().size() == 4);
}

TEST_CASE("a corrupted rig charges slower and hits less often")
{
	World w = arena(1);
	w.me().corruption = 0.5f;	// systems at 84%
	refit(w.me());
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[0];
	CHECK(me.targeting == doctest::Approx(0.84f));
	CHECK(me.chargeMul == doctest::Approx(0.84f));
	me.charge = 5;
	me.energy = 0;
	me.maxEnergy = 1000;
	me.mounts.clear();
	me.cooldown.clear();
	b.units[1].hull = b.units[1].maxHull = 100000;
	for (int r = 0; r < 10; ++r) battleRound(b);
	CHECK(me.energy == 42);	// 5 x 0.84 x 10, the fractions carried
}

TEST_CASE("impacts point at their shots and mark each kill once")
{
	World w = arena(3, 2);
	Battle b = startBattle(w, w.me().subnet);
	int kills = 0, wore = 0;
	for (int r = 0; r < 80 && !b.over(); ++r) {
		std::vector<bool> before;
		for (const Combatant& c : b.units) before.push_back(c.alive);
		aiPlot(b, b.player);
		battleRound(b);
		for (const Impact& im : b.impacts) {
			REQUIRE(im.shot >= 0);
			REQUIRE(im.shot < int(b.shots.size()));
			const Shot& s = b.shots[size_t(im.shot)];
			CHECK(s.hit);
			if (!im.splash) CHECK(im.to == s.to);
			CHECK(im.soaked >= 0);
			CHECK(im.hull >= 0);
			if (im.stripped > 0) CHECK((s.weapon == Weapon::HexSpike && !im.splash));
			if (im.broke) CHECK(im.soaked + im.stripped > 0);
			if (im.wore) {
				CHECK(im.hull > 0);
				++wore;
			}
			if (im.killed) {
				CHECK(before[size_t(im.to)]);
				CHECK_FALSE(b.units[size_t(im.to)].alive);
				++kills;
			}
		}
		// every unit that fell this round has the impact that felled it
		for (size_t u = 0; u < b.units.size(); ++u) {
			if (!before[u] || b.units[u].alive) continue;
			CHECK(std::count_if(b.impacts.begin(), b.impacts.end(),
					  [&](const Impact& im) { return im.killed && im.to == int(u); }) == 1);
		}
	}
	CHECK(kills > 0);
	CHECK(wore > 0);
}

TEST_CASE("a standing move order carries the rig round after round until it arrives")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[size_t(b.player)];
	// hold the swarm's guns: only the move matters here
	for (Combatant& c : b.units)
		if (c.side == BattleSide::Purger) c.mounts.clear();
	const glm::vec2 start = me.pos;
	glm::vec2 to = -start * 0.5f;	// across the middle, well inside the ring
	REQUIRE(glm::distance(start, to) > me.speed * 2.f);
	orderMove(b, b.player, to);
	CHECK(me.hasGoal);
	int rounds = 0;
	for (; rounds < 20 && me.hasGoal && !b.over(); ++rounds) {
		const glm::vec2 before = me.pos;
		battleRound(b);
		CHECK(glm::distance(before, me.pos) <= me.speed + 1.6f);	// a push apart may add a little
	}
	CHECK_FALSE(me.hasGoal);
	CHECK(rounds >= 2);
	CHECK(glm::distance(me.pos, to) < 1.6f);
	// holding drops the order
	orderMove(b, b.player, start);
	holdPosition(b, b.player);
	const glm::vec2 here = me.pos;
	battleRound(b);
	CHECK(glm::distance(here, me.pos) < 1.6f);
}

TEST_CASE("a full-speed move turns at most the unit's turn rate and loses way; a short one turns further")
{
	World w = arena(1);
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[size_t(b.player)];
	me.pos = glm::vec2(0.f);
	me.heading = glm::vec2(1.f, 0.f);
	// a Pathfinder turns at its hull type's rate
	CHECK(me.turn == doctest::Approx(chassisSpec(kPathfinder).turn));
	// straight back, far: the move swings round its turn rate and no further, and the
	// turn costs way
	const glm::vec2 end = steer(b, b.player, glm::vec2(-50.f, 0.f));
	const float turned = std::acos(glm::dot(glm::normalize(end), me.heading));
	CHECK(turned == doctest::Approx(me.turn).epsilon(0.01));
	CHECK(glm::length(end) == doctest::Approx(me.speed * (1.f - kTurnDrag * me.turn / kAllRound)).epsilon(0.01));
	// straight ahead: no turn, the whole way
	CHECK(glm::length(steer(b, b.player, glm::vec2(50.f, 0.f))) == doctest::Approx(me.speed));
	// a short hop back over the shoulder: slow enough to turn that far, a little short
	const glm::vec2 hop = steer(b, b.player, glm::vec2(-0.04f, 0.1f));
	CHECK(glm::dot(glm::normalize(hop), glm::normalize(glm::vec2(-0.04f, 0.1f))) == doctest::Approx(1.f).epsilon(1e-3));
	CHECK(glm::length(hop) < glm::length(glm::vec2(-0.04f, 0.1f)));
	// a short hop well behind: it backs off on its thrusters, the whole way, nose kept
	glm::vec2 nose(0.f);
	const glm::vec2 backOff(-me.speed * kReverse, 0.f);
	CHECK(glm::distance(steer(b, b.player, backOff, &nose), backOff) < 1e-4f);
	CHECK(nose == me.heading);
	// further than its thrusters take it: it turns instead
	steer(b, b.player, backOff * 1.2f, &nose);
	CHECK(glm::dot(nose, me.heading) < 0.5f);
	// swarms turn tighter than rigs
	const int swarm = 1;
	REQUIRE(b.units[swarm].side == BattleSide::Purger);
	CHECK(b.units[swarm].turn > me.turn);
	// a swing near the ring never carries a rig out by itself
	me.pos = glm::vec2(0.f, b.radius - 0.5f);
	me.heading = glm::vec2(0.f, 1.f);
	const glm::vec2 back = steer(b, b.player, glm::vec2(0.f, b.radius - 6.f));	// inside, straight behind
	CHECK(glm::length(back) <= b.radius);
	CHECK(glm::length(back) > b.radius - 1.f);
}

TEST_CASE("a round's moves set each unit's heading, and the view's path leaves along the last one")
{
	World w = arena(2);
	Battle b = startBattle(w, w.me().subnet);
	orderMove(b, b.player, glm::vec2(0.f, 6.f));
	battleRound(b);
	const Combatant& me = b.units[size_t(b.player)];
	REQUIRE(glm::distance(me.pos, me.from) > 0.05f);
	CHECK(glm::dot(me.heading, glm::normalize(me.pos - me.from)) == doctest::Approx(1.f).epsilon(0.001));
	const glm::vec2 first = me.pos - me.from;
	battleRound(b);
	CHECK(glm::distance(b.units[size_t(b.player)].lastMove, first) < 1e-4f);
	// every hostile has someone to go after
	for (int u = 0; u < int(b.units.size()); ++u)
		if (b.units[size_t(u)].side == BattleSide::Purger && b.units[size_t(u)].active()) CHECK(aiTarget(b, u) >= 0);
}

TEST_CASE("a weapon fires only within its arc; a unit that holds turns to face its target")
{
	World w = arena(1);
	w.me().hull = w.me().maxHull = 100000;
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[size_t(b.player)];
	REQUIRE(me.mounts.size() >= 3);
	REQUIRE(me.mounts[0].weapon == Weapon::Icebreaker);
	const int swarm = 1;
	REQUIRE(b.units[swarm].side == BattleSide::Purger);
	// the swarm right behind the rig, in reach of everything
	me.pos = glm::vec2(0.f);
	me.heading = glm::vec2(1.f, 0.f);
	b.units[swarm].pos = glm::vec2(-3.f, 0.f);
	CHECK_FALSE(inArc(me, 0, b.units[swarm].pos));
	CHECK(fireTarget(b, b.player, 0) == -1);	// the icebreaker fires ahead only
	for (int m = 0; m < int(me.mounts.size()); ++m)
		if (me.mounts[size_t(m)].weapon == Weapon::LogicBomb) CHECK(fireTarget(b, b.player, m) == swarm);	// the logic-bomb all round
	// beside it: within the frag packet's broadside arc, not the icebreaker's
	b.units[swarm].pos = glm::vec2(-0.4f, 3.f);
	CHECK_FALSE(inArc(me, 0, b.units[swarm].pos));
	for (int m = 0; m < int(me.mounts.size()); ++m)
		if (me.mounts[size_t(m)].weapon == Weapon::FragPacket) CHECK(inArc(me, m, b.units[swarm].pos));
	// held still with a lock on it, the rig turns to face it: a Pathfinder pivots up to
	// twice its turn rate a round, so a quarter turn takes one round
	b.units[swarm].pos = glm::vec2(0.f, 4.f);
	b.units[swarm].speed = 0.f;
	REQUIRE(plotTarget(b, b.player, swarm));
	me.hasGoal = false;
	me.plot = me.pos;
	for (Mount& m : me.mounts) m.armed = false;
	battleRound(b);
	CHECK(glm::distance(me.pos, glm::vec2(0.f)) < 1.6f);
	CHECK(inArc(me, 0, b.units[swarm].pos));
}

TEST_CASE("turn rates come from the hull type and the engines")
{
	World w = generate(1);
	Agent a = w.me();
	a.modules.clear();
	a.chassis = 3;	// Bulwark
	refit(a);
	const float bulwark = turnRate(a);
	a.chassis = 4;	// Wraith
	refit(a);
	const float wraith = turnRate(a);
	CHECK(bulwark == doctest::Approx(chassisSpec(3).turn));
	CHECK(wraith >= 2.f * bulwark);
	// the Router (the engines) adds speed and turn alike
	const float speed = a.speed;
	a.modules.push_back({ ModuleKind::Router, 2 });
	refit(a);
	CHECK(a.speed > speed);
	CHECK(turnRate(a) == doctest::Approx(wraith * 1.2f));
	// corruption wears the engines down with every other system
	a.corruption = 0.5f;
	refit(a);
	CHECK(turnRate(a) < wraith * 1.2f);
	// Purgers turn by strain: a Cruiser lumbers, a leech darts
	Agent p;
	p.kind = AgentKind::Purger;
	p.strain = Strain::Cruiser;
	const float cruiser = turnRate(p);
	p.strain = Strain::Leech;
	CHECK(turnRate(p) > 2.f * cruiser);
}

TEST_CASE("in battle a marked-up rig pays for its shots and its modules")
{
	World w = arena(1);
	w.me().mounts = { { Weapon::Icebreaker, 3 } };
	w.me().modules = { { ModuleKind::Router, 3 }, { ModuleKind::PingRadar, 3 } };
	refit(w.me());
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[0];
	CHECK(me.charge == coreSpec(1).output - 2);
	b.units[1].hull = b.units[1].maxHull = 100000;
	b.units[1].pos = me.pos + glm::vec2(4.f, 0.f);
	me.energy = 3;	// a Mk III laser wants 4
	me.charge = 0 + 1;
	me.maxEnergy = 100;
	battleRound(b);
	bool fired = false;
	for (const Shot& s : b.shots) fired |= s.from == 0;
	CHECK_FALSE(fired);
}
