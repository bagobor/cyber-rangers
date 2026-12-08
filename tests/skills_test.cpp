#include "sim/skills.h"
#include "sim/battle.h"
#include "sim/contracts.h"
#include "sim/fitting.h"
#include "sim/quest.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

using namespace cr;

namespace {

/// The player alone in the home subnet with `swarms` Purger swarms.
World arena(int swarms, uint64_t seed = 1)
{
	World w = generate(seed);
	const int s = w.me().subnet;
	w.me().docked = -1;
	int placed = 0;
	for (Agent& a : w.agents) {
		if (a.kind == AgentKind::Player) continue;
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime && placed < swarms) {
			a.subnet = s;
			++placed;
		} else {
			a.alive = false;
		}
	}
	w.subnets[size_t(s)].fleet = 0;
	return w;
}

void give(World& w, int levels)
{
	w.me().xp = xpForLevel(1 + levels);
}

} // namespace

TEST_CASE("experience buys levels on a rising curve")
{
	CHECK(xpForLevel(1) == 0);
	CHECK(xpForLevel(2) == 80);
	CHECK(xpForLevel(3) == 240);
	CHECK(levelOf(0) == 1);
	CHECK(levelOf(79) == 1);
	CHECK(levelOf(80) == 2);
	CHECK(levelOf(3600) == 10);
	for (int l = 2; l < 30; ++l) CHECK(xpForLevel(l + 1) - xpForLevel(l) > xpForLevel(l) - xpForLevel(l - 1));
}

TEST_CASE("each level is a skill point, and a skill stops at its peak")
{
	World w = generate(1);
	std::string why;
	CHECK(skillPoints(w.me()) == 0);
	CHECK_FALSE(learnSkill(w, w.player, Skill::Targeting, &why));
	CHECK(why == "no skill points to spend");

	const size_t news = w.news.size();
	detail::gainXp(w, w.me(), XpSource::Combat, 300);
	CHECK(level(w.me()) == 3);
	CHECK(skillPoints(w.me()) == 2);
	CHECK(w.news.size() == news + 1);	// one line for the jump from 1 to 3
	REQUIRE(learnSkill(w, w.player, Skill::Targeting));
	CHECK(skillLevel(w.me(), Skill::Targeting) == 1);
	CHECK(skillPoints(w.me()) == 1);

	give(w, 20);
	for (int i = 0; i < kMaxSkill - 1; ++i) REQUIRE(learnSkill(w, w.player, Skill::Targeting));
	CHECK_FALSE(learnSkill(w, w.player, Skill::Targeting, &why));
	CHECK(why == "skill already at its peak");
}

TEST_CASE("the biggest source of experience names the specialization")
{
	World w = generate(1);
	Agent& me = w.me();
	CHECK(std::string(specialization(me)) == "Rookie");
	detail::gainXp(w, me, XpSource::Trade, 300);
	detail::gainXp(w, me, XpSource::Combat, 200);
	CHECK(std::string(specialization(me)) == "Data-Broker");
	detail::gainXp(w, me, XpSource::Darknet, 400);
	CHECK(std::string(specialization(me)) == "Black-Hat");
}

TEST_CASE("Targeting and Evasion show up in the rig's battle numbers")
{
	World w = generate(1);
	Agent& me = w.me();
	const RigBonus before = rigBonus(me);
	const float evasion = me.evasion;
	give(w, 6);
	for (int i = 0; i < 3; ++i) {
		REQUIRE(learnSkill(w, w.player, Skill::Targeting));
		REQUIRE(learnSkill(w, w.player, Skill::Evasion));
	}
	const RigBonus after = rigBonus(me);
	CHECK(after.accuracy == doctest::Approx(before.accuracy + 0.09f));
	CHECK(after.damage == doctest::Approx(before.damage * 1.09f));
	CHECK(me.evasion == doctest::Approx(evasion + 0.15f));
}

TEST_CASE("Market-Ops moves prices, but never so far that a server pays more than it asks")
{
	World w = generate(2);
	Agent& me = w.me();
	me.skills[size_t(Skill::MarketOps)] = kMaxSkill;
	int cheaper = 0, dearer = 0;
	for (const Server& s : w.servers) {
		if (!s.trades) continue;
		for (int g = 0; g < kGoods; ++g) {
			// the same shelf at a maker, which asks, and at an importer, which pays
			Server maker = s, importer = s;
			maker.flow[size_t(g)] = 2.f;
			importer.flow[size_t(g)] = -2.f;
			const int buy = buyPriceFor(me, maker, Good(g)), sell = sellPriceFor(me, importer, Good(g));
			if (buy <= 0) continue;
			CHECK(buy > sell);
			CHECK(buy <= buyPrice(maker, Good(g)));
			CHECK(sell >= sellPrice(importer, Good(g)));
			cheaper += buy < buyPrice(maker, Good(g));
			dearer += sell > sellPrice(importer, Good(g));
		}
	}
	CHECK(cheaper > 10);
	CHECK(dearer > 10);
}

TEST_CASE("selling at a profit and deleting swarms earn experience")
{
	{
		World w = arena(1);
		Battle b = startBattle(w, w.me().subnet);
		for (int r = 0; r < 80 && !b.over(); ++r) {
			aiPlot(b, b.player);
			battleRound(b);
		}
		REQUIRE(b.outcome == BattleOutcome::Won);
		finishBattle(w, b);
		CHECK(w.me().xp == kKillXp);
		CHECK(w.me().xpFrom[size_t(XpSource::Combat)] == kKillXp);
	}
	{
		World w = generate(1);
		Agent& me = w.me();
		REQUIRE(me.docked >= 0);
		me.cargo[0] = 10;
		me.costBasis[0] = 0;	// a gift: every credit is profit
		w.servers[size_t(me.docked)].flow[0] = 0.f;	// a server that buys it
		const int price = sellPriceFor(me, w.servers[size_t(me.docked)], Good(0));
		REQUIRE(price > 0);
		REQUIRE(sell(w, w.player, Good(0), 10));
		CHECK(me.xpFrom[size_t(XpSource::Trade)] == me.tradeProfit / 25);
		CHECK(me.xp > 0);
	}
}

TEST_CASE("Systems Engineering halves wear at five points and cuts the patch bill")
{
	auto wearAfterOneRound = [](int systems) {
		World w = arena(2);
		w.me().skills[size_t(Skill::Systems)] = systems;
		Battle b = startBattle(w, w.me().subnet);
		for (Combatant& c : b.units)
			if (c.side == BattleSide::Purger) c.pos = b.units[size_t(b.player)].pos + glm::vec2(4.f, 0.f);
		aiPlot(b, b.player);
		battleRound(b);
		float wear = 0.f;
		for (const Mount& m : b.units[size_t(b.player)].mounts) wear += m.wear;
		return wear;
	};
	const float plain = wearAfterOneRound(0);
	REQUIRE(plain > 0.f);
	CHECK(wearAfterOneRound(5) == doctest::Approx(plain * 0.5f).epsilon(0.02));

	World w = generate(1);
	w.standing.fill(0);	// Neutral everywhere: no standing bonus (standing.h)
	Agent& me = w.me();
	me.hull = me.maxHull - 50;
	me.mounts[0].wear = 0.5f;
	const int full = patchCost(me);
	me.skills[size_t(Skill::Systems)] = 5;
	CHECK(patchCost(me) == int(std::lround(float(full) * 0.6f)));
	REQUIRE(me.docked >= 0);
	const int credits = me.credits;
	REQUIRE(patch(w, w.player));
	CHECK(credits - me.credits == doctest::Approx(float(full) * 0.6f).epsilon(0.02));
	CHECK(me.hull == me.maxHull);
}

TEST_CASE("Social Engineering raises contract pay")
{
	auto payout = [](int social) {
		World w = generate(3);
		w.standing.fill(0);	// Neutral everywhere: no standing bonus (standing.h)
		Agent& me = w.me();
		me.skills[size_t(Skill::Social)] = social;
		const std::vector<int> offers = offersAt(w, me.docked);
		int id = -1, target = -1, reward = 0;
		for (int i : offers) {
			const Contract& c = w.contracts[size_t(i)];
			if (c.kind != ContractKind::Delivery) continue;
			id = c.id;
			target = c.target;
			reward = c.reward;
			break;
		}
		REQUIRE(id >= 0);
		REQUIRE(acceptContract(w, w.player, id));
		me.subnet = w.servers[size_t(target)].subnet;
		const int before = me.credits;
		REQUIRE(orderDock(w, w.player, target));
		CHECK(me.xpFrom[size_t(XpSource::Contracts)] == kContractXp);
		return std::pair{ me.credits - before, reward };
	};
	const auto [plain, reward] = payout(0);
	CHECK(plain == reward);
	CHECK(payout(5).first == int(std::lround(float(reward) * 1.3f)));
}

TEST_CASE("Botnet Command brings drones into battles")
{
	auto drones = [](const Battle& b) {
		return int(std::count_if(b.units.begin(), b.units.end(), [](const Combatant& c) { return c.botnet; }));
	};
	World w = arena(2);
	CHECK(drones(startBattle(w, w.me().subnet)) == 0);
	w.me().skills[size_t(Skill::Botnet)] = 3;
	Battle b = startBattle(w, w.me().subnet);
	CHECK(drones(b) == 2);
	for (const Combatant& c : b.units) {
		if (!c.botnet) continue;
		CHECK(c.side == BattleSide::Coalition);
		CHECK(c.mounts[0].tier == 1);
		CHECK(glm::length(c.pos) < b.radius);
	}
	// a drone lost in the fight is not a security daemon lost
	w.subnets[size_t(w.me().subnet)].fleet = 2;
	for (Combatant& c : b.units)
		if (c.botnet) c.alive = false;
	b.outcome = BattleOutcome::Escaped;
	finishBattle(w, b);
	CHECK(w.subnets[size_t(w.me().subnet)].fleet == 2);
}

TEST_CASE("botnet drones fly escort on the rig's target and leave the other units alone")
{
	World w = arena(2);
	const Battle plain = startBattle(w, w.me().subnet);
	w.me().skills[size_t(Skill::Botnet)] = 5;
	Battle b = startBattle(w, w.me().subnet);
	// the drones come last, so everyone else keeps their place and their AI
	REQUIRE(b.units.size() == plain.units.size() + 3);
	for (size_t i = 0; i < plain.units.size(); ++i) {
		CHECK(b.units[i].name == plain.units[i].name);
		CHECK_FALSE(b.units[i].botnet);
	}
	int target = -1;
	for (int i = 0; i < int(b.units.size()); ++i)
		if (b.units[size_t(i)].side == BattleSide::Purger) target = i;
	REQUIRE(target >= 0);
	REQUIRE(plotTarget(b, b.player, target));
	plotMove(b, b.player, b.units[size_t(b.player)].pos + glm::vec2(0.f, 2.f));
	battleRound(b);
	const Combatant& me = b.units[size_t(b.player)];
	for (const Combatant& c : b.units) {
		if (!c.botnet || !c.active()) continue;
		if (b.units[size_t(target)].active()) CHECK(c.target == target);
		CHECK(glm::distance(c.pos, me.pos + c.escort) < 1.6f);
	}
}

TEST_CASE("quest files may test skills without declaring them")
{
	QuestDef q;
	std::string error;
	REQUIRE_MESSAGE(parseQuest("quest t\ntitle T\nreward 10\nblurb b\n\nnode start\nHello.\n"
							   "* [social >= 2] Talk your way in -> win\n* Walk in -> win\n\nnode win\nend win\nDone.\n",
						q, &error),
		error);
	CHECK(checkQuest(q).empty());
}

TEST_CASE("AI Rangers spend their points on a plan that suits them")
{
	World w = generate(1);
	std::vector<int> rangers;
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger) rangers.push_back(a.id);
	REQUIRE(rangers.size() >= 2);
	Agent& hunter = w.agents[size_t(rangers[0])];
	Agent& trader = w.agents[size_t(rangers[1])];
	hunter.aggression = 0.9f;
	trader.aggression = 0.1f;
	const size_t news = w.news.size();
	detail::gainXp(w, hunter, XpSource::Combat, xpForLevel(9));
	detail::gainXp(w, trader, XpSource::Trade, xpForLevel(9));
	for (const Agent* a : { &hunter, &trader }) {
		CHECK(level(*a) == 9);
		CHECK(skillPoints(*a) == 0);	// all eight spent
		CHECK(skillLevel(*a, Skill::Botnet) == 0);
	}
	// hunter weights 3:3:2:1 over Targeting, Evasion, Systems, Social
	CHECK(skillLevel(hunter, Skill::Targeting) == 3);
	CHECK(skillLevel(hunter, Skill::Evasion) == 2);
	CHECK(skillLevel(hunter, Skill::Systems) == 2);
	CHECK(skillLevel(hunter, Skill::Social) == 1);
	CHECK(skillLevel(hunter, Skill::MarketOps) == 0);
	CHECK(skillLevel(trader, Skill::MarketOps) >= 3);
	CHECK(skillLevel(trader, Skill::Targeting) == 0);
	CHECK(w.news.size() == news);	// no Ranger is at a peak yet

	// evasion from the skill reaches the rig, as it does for the player
	const float before = hunter.evasion;
	detail::gainXp(w, hunter, XpSource::Combat, xpForLevel(30));
	CHECK(skillLevel(hunter, Skill::Targeting) == kMaxSkill);
	CHECK(skillLevel(hunter, Skill::Evasion) == kMaxSkill);
	CHECK(hunter.evasion == doctest::Approx(before + 0.15f));
	CHECK(skillPoints(hunter) > 0);	// nothing left it wants: Market-Ops and Botnet stay untrained
	CHECK(skillLevel(hunter, Skill::MarketOps) == 0);
	CHECK(w.news.size() > news);	// "... masters Targeting ..."
}
