#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/internal.h"

#include <doctest/doctest.h>

#include <algorithm>

using namespace cr;

namespace {

int findServer(const World& w, ServerKind kind)
{
	for (int i = 0; i < int(w.servers.size()); ++i)
		if (w.servers[size_t(i)].kind == kind && !w.subnets[size_t(w.servers[size_t(i)].subnet)].quarantined) return i;
	return -1;
}

void dockAt(World& w, int server)
{
	REQUIRE(server >= 0);
	Agent& me = w.me();
	me.subnet = w.servers[size_t(server)].subnet;
	me.destination = -1;
	me.docked = server;
}

/// The player undocked in the Deep Subnet.
void toDeep(World& w)
{
	Agent& me = w.me();
	me.subnet = w.deepSubnet;
	me.destination = -1;
	me.docked = -1;
	me.downTurns = 0;
}

void autoplay(Battle& b, int maxRounds = 80)
{
	for (int r = 0; r < maxRounds && !b.over(); ++r) {
		aiPlot(b, b.player);
		battleRound(b);
	}
}

int purgersAlive(const World& w)
{
	return int(std::count_if(w.agents.begin(), w.agents.end(), [](const Agent& a) { return a.alive && a.kind == AgentKind::Purger; }));
}

} // namespace

TEST_CASE("Warden Prime waits in the Deep Subnet and never leaves")
{
	World w = generate(2);
	REQUIRE(w.wardenPrime >= 0);
	const Agent& prime = w.agents[size_t(w.wardenPrime)];
	CHECK(prime.name == "Warden Prime");
	CHECK(prime.kind == AgentKind::Purger);
	CHECK(prime.subnet == w.deepSubnet);
	for (int i = 0; i < 80 && w.ending == Ending::None; ++i) endTurn(w);
	CHECK(w.agents[size_t(w.wardenPrime)].alive);
	CHECK(w.agents[size_t(w.wardenPrime)].subnet == w.deepSubnet);
	CHECK_FALSE(w.agents[size_t(w.wardenPrime)].travelling());
}

TEST_CASE("Warden Prime mends between fights, so lost battles do not wear it down")
{
	World w = generate(2);
	Agent& prime = w.agents[size_t(w.wardenPrime)];
	prime.hull = 100;
	endTurn(w);
	CHECK(prime.hull == 100 + kPrimeRepair);
	for (int i = 0; i < 20; ++i) endTurn(w);
	CHECK(prime.hull == prime.maxHull);
}

TEST_CASE("swarms deleted in the player's battle drop code fragments")
{
	World w = generate(1);
	const int s = w.me().subnet;
	w.me().docked = -1;
	int placed = 0;
	for (Agent& a : w.agents) {
		if (a.kind == AgentKind::Player) continue;
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime && placed < 2) {
			a.subnet = s;
			++placed;
		} else {
			a.alive = false;
		}
	}
	Battle b = startBattle(w, s);
	autoplay(b);
	REQUIRE(b.outcome == BattleOutcome::Won);
	finishBattle(w, b);
	CHECK(w.me().fragments >= 2);
	CHECK(w.me().fragments <= 6);
}

TEST_CASE("R&D pays for fragments, publishes findings and compiles the handshake")
{
	World w = generate(3);
	dockAt(w, findServer(w, ServerKind::RnD));
	Agent& me = w.me();
	const int credits = me.credits;
	me.fragments = 25;
	REQUIRE(deliverFragments(w, w.player));
	CHECK(me.fragments == 0);
	CHECK(me.fragmentsDelivered == 25);
	CHECK(me.credits == credits + 25 * kFragmentCredits);
	CHECK(w.research.points == 25);
	CHECK(w.research.stage == 1);
	CHECK_FALSE(w.research.compiled);
	std::string why;
	CHECK_FALSE(deliverFragments(w, w.player, &why));
	CHECK(why == "no code fragments in the rig");
	CHECK_FALSE(loadHandshake(w, w.player, &why));

	me.fragments = 90;
	REQUIRE(deliverFragments(w, w.player));
	CHECK(w.research.points == kHandshakeGoal);
	CHECK(w.research.stage == kStages);
	CHECK(w.research.compiled);
	REQUIRE(loadHandshake(w, w.player));
	CHECK(me.handshake);
	CHECK_FALSE(loadHandshake(w, w.player, &why));
	CHECK(why == "already loaded");
}

TEST_CASE("fragments go only to an R&D Sandbox")
{
	World w = generate(3);
	dockAt(w, findServer(w, ServerKind::Hub));
	w.me().fragments = 4;
	std::string why;
	CHECK_FALSE(deliverFragments(w, w.player, &why));
	CHECK(why == "dock at an R&D Sandbox first");
	CHECK(w.me().fragments == 4);
}

TEST_CASE("overclocking takes a mount up a mark for credits and fragments")
{
	World w = generate(4);
	dockAt(w, findServer(w, ServerKind::RnD));
	Agent& me = w.me();
	me.credits = 5000;
	me.fragments = 10;
	REQUIRE(me.mounts[0].tier == 1);
	REQUIRE(overclock(w, w.player, false, 0));
	CHECK(me.mounts[0].tier == 2);
	CHECK(me.credits == 5000 - overclockCost(1).credits);
	CHECK(me.fragments == 10 - overclockCost(1).fragments);
	REQUIRE(overclock(w, w.player, false, 0));
	CHECK(me.mounts[0].tier == 3);
	std::string why;
	CHECK_FALSE(overclock(w, w.player, false, 0, &why));
	CHECK(why == "already Mk III");
	me.fragments = 0;
	CHECK_FALSE(overclock(w, w.player, false, 1, &why));
	CHECK(why == "not enough code fragments");
}

TEST_CASE("the trace needs the third finding and pins Vex Corrin down")
{
	World w = generate(5);
	dockAt(w, findServer(w, ServerKind::Darknet));
	w.me().credits = 6000;
	std::string why;
	CHECK_FALSE(canTrace(w, w.player, &why));
	CHECK(why == "nobody knows whom to trace yet");
	w.research.stage = 3;
	const int at = traceVex(w, w.player, &why);
	REQUIRE_MESSAGE(at >= 0, why);
	CHECK(w.me().credits == 6000 - kTracePrice);
	REQUIRE(w.vexCorrin >= 0);
	CHECK(w.agents[size_t(w.vexCorrin)].name == "Vex Corrin");
	CHECK(w.agents[size_t(w.vexCorrin)].subnet == at);
	CHECK(w.countIn(at, AgentKind::Pirate) >= 3);
	CHECK(traceVex(w, w.player, &why) < 0);
	CHECK(why == "already traced");
	for (int i = 0; i < 20 && w.ending == Ending::None; ++i) endTurn(w);
	if (w.agents[size_t(w.vexCorrin)].alive) CHECK(w.agents[size_t(w.vexCorrin)].subnet == at);

	// the same seed traces to the same place
	World v = generate(5);
	dockAt(v, findServer(v, ServerKind::Darknet));
	v.me().credits = 6000;
	v.research.stage = 3;
	CHECK(traceVex(v, v.player) == at);
}

TEST_CASE("Vex Corrin always engages, and wiping him pays the bounty")
{
	World w = generate(5);
	dockAt(w, findServer(w, ServerKind::Darknet));
	w.me().credits = 6000;
	w.research.stage = 3;
	const int at = traceVex(w, w.player);
	REQUIRE(at >= 0);
	Agent& me = w.me();
	me.subnet = at;
	me.docked = -1;
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger && a.subnet == at) a.alive = false;
	endTurn(w);
	CHECK(w.pendingBattle == at);
	const int credits = me.credits;
	detail::deleted(w, w.agents[size_t(w.vexCorrin)], &me, at);
	CHECK(w.vexDown);
	CHECK(me.credits == credits + kVexBounty);
}

TEST_CASE("deleting Warden Prime ends the war by force")
{
	World w = generate(6);
	toDeep(w);
	detail::deleted(w, w.agents[size_t(w.wardenPrime)], &w.me(), w.deepSubnet);
	CHECK(w.ending == Ending::Deleted);
	CHECK(w.endedAt == w.cycle);
	CHECK(purgersAlive(w) == 0);
	CHECK(victory(w.ending));
	const int cycle = w.cycle;
	endTurn(w);
	CHECK(w.cycle == cycle);	// the campaign is over
}

TEST_CASE("Warden Prime's fall in battle silences its swarms")
{
	World w = generate(6);
	toDeep(w);
	Battle b = startBattle(w, w.deepSubnet);
	const int prime = primeUnit(b, w);
	REQUIRE(prime >= 0);
	CHECK(b.units[size_t(prime)].boss);
	b.units[size_t(prime)].hull = 1;
	b.units[size_t(prime)].firewall = b.units[size_t(prime)].maxFirewall = 0;
	b.units[size_t(prime)].pos = b.units[size_t(b.player)].pos + glm::vec2(1.5f, 0.f);
	plotTarget(b, b.player, prime);
	autoplay(b, 6);
	REQUIRE(b.outcome == BattleOutcome::Won);
	finishBattle(w, b);
	CHECK(w.ending == Ending::Deleted);
	CHECK(purgersAlive(w) == 0);
}

TEST_CASE("a Mk III Bulwark on autopilot beats Warden Prime more often than not")
{
	int won = 0;
	for (uint64_t seed = 1; seed <= 12; ++seed) {
		World w = generate(seed);
		for (int k = 0; k < 80 && w.ending == Ending::None; ++k) endTurn(w);
		Agent& me = w.me();
		me.chassis = 3;
		me.core = 3;
		me.mounts = { { Weapon::Icebreaker, 3 }, { Weapon::FragPacket, 3 }, { Weapon::LogicBomb, 3 }, { Weapon::LogicBomb, 3 } };
		me.modules = { { ModuleKind::FirewallGen, 3 }, { ModuleKind::AutoPatcher, 3 }, { ModuleKind::PingRadar, 3 } };
		refit(me);
		me.hull = me.maxHull;
		toDeep(w);
		Battle b = startBattle(w, w.deepSubnet);
		autoplay(b, 150);
		won += b.outcome == BattleOutcome::Won;
	}
	CHECK(won >= 7);
}

TEST_CASE("the starting rig on autopilot has an even chance against two black-hats")
{
	int won = 0;
	for (uint64_t seed = 1; seed <= 200; ++seed) {
		World w = generate(seed);
		Agent& me = w.me();
		me.docked = -1;
		int hats = 0;
		for (Agent& a : w.agents) {
			if (a.kind == AgentKind::Player) continue;
			a.alive = a.kind == AgentKind::Pirate && hats < 2;
			if (!a.alive) continue;
			a.subnet = me.subnet;
			++hats;
		}
		REQUIRE(hats == 2);
		w.subnets[size_t(me.subnet)].fleet = 0;
		Battle b = startBattle(w, me.subnet);
		autoplay(b, 150);
		won += b.outcome == BattleOutcome::Won;
	}
	CHECK(won >= 80);
	CHECK(won <= 150);	// a pair stays a threat
}

TEST_CASE("a Mk III Bulwark on autopilot beats Vex Corrin and his bodyguards three times in four")
{
	int won = 0;
	for (uint64_t seed = 1; seed <= 48; ++seed) {
		World w = generate(seed);
		for (Agent& a : w.agents)
			if (a.kind != AgentKind::Player) a.alive = false;
		Agent& buyer = w.me();
		for (int k = 0; k < int(w.servers.size()); ++k)
			if (w.servers[size_t(k)].kind == ServerKind::Darknet) {
				buyer.docked = k;
				buyer.subnet = w.servers[size_t(k)].subnet;
				break;
			}
		w.research.stage = 3;
		buyer.credits = kTracePrice;
		const int at = traceVex(w, w.player);
		REQUIRE(at >= 0);
		w.subnets[size_t(at)].fleet = 0;
		Agent& me = w.me();
		me.docked = -1;
		me.subnet = at;
		me.chassis = 3;
		me.core = 3;
		me.mounts = { { Weapon::Icebreaker, 3 }, { Weapon::FragPacket, 3 }, { Weapon::LogicBomb, 3 }, { Weapon::LogicBomb, 3 } };
		me.modules = { { ModuleKind::FirewallGen, 3 }, { ModuleKind::AutoPatcher, 3 }, { ModuleKind::PingRadar, 3 } };
		refit(me);
		me.hull = me.maxHull;
		Battle b = startBattle(w, at);
		autoplay(b, 150);
		won += b.outcome == BattleOutcome::Won;
	}
	CHECK(won >= 36);
}

TEST_CASE("the handshake stops the fight, and the player decides")
{
	auto setUp = [](World& w) {
		toDeep(w);
		w.research.compiled = true;
		w.me().handshake = true;
	};
	{
		World w = generate(7);
		toDeep(w);
		Battle b = startBattle(w, w.deepSubnet);
		std::string why;
		CHECK_FALSE(canHandshake(w, b, &why));
		CHECK(why == "no handshake loaded");
	}
	{
		World w = generate(7);
		setUp(w);
		Battle b = startBattle(w, w.deepSubnet);
		REQUIRE(sendHandshake(w, b));
		CHECK(b.outcome == BattleOutcome::Handshake);
		CHECK(w.handshakeSent);
		finishBattle(w, b);
		CHECK(w.ending == Ending::None);
		endWar(w, false);
		CHECK(w.ending == Ending::Rerouted);
		CHECK(purgersAlive(w) == 0);
	}
	{
		World w = generate(7);
		setUp(w);
		w.vexDown = true;
		Battle b = startBattle(w, w.deepSubnet);
		REQUIRE(sendHandshake(w, b));
		finishBattle(w, b);
		endWar(w, false);
		CHECK(w.ending == Ending::Complete);
	}
	{
		World w = generate(7);
		setUp(w);
		Battle b = startBattle(w, w.deepSubnet);
		REQUIRE(sendHandshake(w, b));
		finishBattle(w, b);
		const int kills = w.me().kills;
		endWar(w, true);
		CHECK(w.ending == Ending::Ruthless);
		CHECK_FALSE(w.agents[size_t(w.wardenPrime)].alive);
		CHECK(w.me().kills == kills + 1);
	}
}

TEST_CASE("left alone, the Mesh falls and the score halves")
{
	World w = generate(1);
	for (int i = 0; i < 400 && w.ending == Ending::None; ++i) endTurn(w);
	REQUIRE(w.ending == Ending::Fallen);
	CHECK(w.endedAt > 60);
	CHECK(w.research.points > 0);	// AI Rangers handed fragments in
	const FinalScore f = finalScore(w);
	CHECK(f.multiplier == doctest::Approx(0.5f));
	CHECK(f.total == int(std::lround(float(f.subtotal) * 0.5f)));
	CHECK(f.rank >= 1);
}

TEST_CASE("better endings and faster victories score more")
{
	auto total = [](Ending e, int at) {
		World w = generate(8);
		w.ending = e;
		w.endedAt = at;
		return finalScore(w).total;
	};
	CHECK(total(Ending::Complete, 120) > total(Ending::Rerouted, 120));
	CHECK(total(Ending::Rerouted, 120) > total(Ending::Ruthless, 120));
	CHECK(total(Ending::Ruthless, 120) > total(Ending::Deleted, 120));
	CHECK(total(Ending::Deleted, 120) > total(Ending::Deleted, 300));
	CHECK(total(Ending::Deleted, 300) > total(Ending::Fallen, 300));
}
