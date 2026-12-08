#include "sim/standing.h"
#include "sim/contracts.h"
#include "sim/fitting.h"
#include "sim/quest.h"
#include "sim/save.h"
#include "sim/skills.h"
#include "sim/tech.h"

#include <doctest/doctest.h>

#include <sstream>

using namespace cr;

namespace {

/// A hub of `f` at `tech`, with the player docked there.
int dockAtHub(World& w, Faction f, int tech)
{
	for (int i = 0; i < int(w.servers.size()); ++i) {
		Server& s = w.servers[size_t(i)];
		if (s.kind != ServerKind::Hub || w.subnets[size_t(s.subnet)].owner != f || w.subnets[size_t(s.subnet)].quarantined) continue;
		s.tech = tech;
		Agent& me = w.me();
		me.subnet = s.subnet;
		me.docked = -1;
		me.destination = -1;
		REQUIRE(orderDock(w, w.player, i));
		return i;
	}
	FAIL("no hub of that faction");
	return -1;
}

} // namespace

TEST_CASE("standing tiers and their perks")
{
	CHECK(standingTier(-100) == StandingTier::Hostile);
	CHECK(standingTier(-50) == StandingTier::Hostile);
	CHECK(standingTier(-49) == StandingTier::Wary);
	CHECK(standingTier(-15) == StandingTier::Wary);
	CHECK(standingTier(-14) == StandingTier::Neutral);
	CHECK(standingTier(19) == StandingTier::Neutral);
	CHECK(standingTier(20) == StandingTier::Friendly);
	CHECK(standingTier(54) == StandingTier::Friendly);
	CHECK(standingTier(55) == StandingTier::Trusted);
	CHECK(standingTier(100) == StandingTier::Trusted);
	for (int t = 0; t < kStandingTiers; ++t) CHECK(standingTier(standingFloor(StandingTier(t))) == StandingTier(t));
	// each tier gives at least what the one below does
	for (int t = 1; t < kStandingTiers; ++t) {
		const StandingPerks& lo = standingPerks(StandingTier(t - 1));
		const StandingPerks& hi = standingPerks(StandingTier(t));
		CHECK(hi.gear >= lo.gear);
		CHECK(hi.goods >= lo.goods);
		CHECK(hi.pay > lo.pay);
		CHECK(hi.patch >= lo.patch);
	}
	CHECK(standingPerks(StandingTier::Friendly).patch > 0.f);
	CHECK(standingPerks(StandingTier::Trusted).patch <= 0.2f);
}

TEST_CASE("a new Ranger is Friendly with its OS faction and Neutral with the rest")
{
	World w = generate(1);
	for (int f = 0; f < kFactions; ++f)
		CHECK(standingWith(w, Faction(f)) == (Faction(f) == w.me().faction ? StandingTier::Friendly : StandingTier::Neutral));
}

TEST_CASE("standing unlocks gear and goods up to the port's own tier")
{
	World w = generate(1);
	const Faction f = Faction::NeuralWeavers;	// not the player's OS: Neutral
	const int hub = dockAtHub(w, f, 3);
	CHECK(gearCap(w, hub) == 2);
	CHECK(goodsCap(w, hub) == 2);
	CHECK(unlockNeed(w, hub, 3, false) == "Friendly standing with Neural-Weavers");
	CHECK(unlockNeed(w, hub, 2, false).empty());
	w.standing[size_t(f)] = 30;
	CHECK(gearCap(w, hub) == 3);
	CHECK(goodsCap(w, hub) == 3);
	// a tier 2 port stays a tier 2 port, however much they like you
	w.standing[size_t(f)] = 100;
	w.servers[size_t(hub)].tech = 2;
	CHECK(gearCap(w, hub) == 2);
	CHECK(unlockNeed(w, hub, 3, true) == "a tier 3 port");
	w.standing[size_t(f)] = -30;
	CHECK(gearCap(w, hub) == 1);
	CHECK(goodsCap(w, hub) == 1);
}

TEST_CASE("the shop and the market hold back what standing has not unlocked")
{
	World w = generate(1);
	const Faction f = Faction::NeuralWeavers;
	const int hub = dockAtHub(w, f, 3);
	Server& s = w.servers[size_t(hub)];
	s.shop = { { ShopItem::Kind::Weapon, int(Weapon::Icebreaker), 3, 100 }, { ShopItem::Kind::Weapon, int(Weapon::Icebreaker), 2, 100 } };
	Agent& me = w.me();
	me.credits = 100000;
	me.mounts.resize(1);
	std::string why;
	CHECK_FALSE(buyItem(w, w.player, 0, &why));
	CHECK(why == "needs Friendly standing with Neural-Weavers");
	CHECK(buyItem(w, w.player, 1, &why));
	w.standing[size_t(f)] = 30;
	CHECK(buyItem(w, w.player, 0, &why));
	// goods: compute futures are tier 3
	s.stock[size_t(Good::Compute)] = 20;
	s.stock[size_t(Good::Bandwidth)] = 20;
	s.flow[size_t(Good::Compute)] = s.flow[size_t(Good::Bandwidth)] = 2.f;	// both made here, so both for sale
	w.standing[size_t(f)] = 0;
	CHECK_FALSE(buy(w, w.player, Good::Compute, 1, &why));
	CHECK(why == "needs Friendly standing with Neural-Weavers");
	CHECK(buy(w, w.player, Good::Bandwidth, 1, &why));
	w.standing[size_t(f)] = 30;
	CHECK(buy(w, w.player, Good::Compute, 1, &why));
	// selling is never held back
	w.standing[size_t(f)] = -100;
	s.flow[size_t(Good::Compute)] = 0.f;	// a server that buys it
	CHECK(sell(w, w.player, Good::Compute, 1, &why));
}

TEST_CASE("Friendly and Trusted standing take a share off patching")
{
	World w = generate(1);
	const Faction f = Faction::IronNodes;
	dockAtHub(w, f, 2);
	Agent& me = w.me();
	me.hull = me.maxHull - 50;
	const int full = patchCost(me);
	REQUIRE(full > 0);
	w.standing[size_t(f)] = 0;
	CHECK(patchCost(w, me) == full);
	w.standing[size_t(f)] = 30;
	CHECK(patchCost(w, me) == int(std::lround(float(full) * 0.9f)));
	w.standing[size_t(f)] = 80;
	CHECK(patchCost(w, me) == int(std::lround(float(full) * 0.8f)));
	me.credits = 10000;
	REQUIRE(patch(w, w.player));
	CHECK(me.credits == 10000 - int(std::lround(float(full) * 0.8f)));
}

TEST_CASE("contracts move standing and standing moves their pay")
{
	World w = generate(1);
	Agent& me = w.me();
	const int home = me.docked;
	const Faction f = serverFaction(w, home);
	REQUIRE(f != Faction::None);
	int id = -1;
	for (int i : offersAt(w, home))
		if (w.contracts[size_t(i)].kind == ContractKind::Delivery) id = w.contracts[size_t(i)].id;
	REQUIRE(id >= 0);
	const Contract c = w.contracts[size_t(findContract(w, id))];
	CHECK(jobPay(w, me, c) == int(std::lround(float(c.reward) * 1.1f)));	// Friendly at home
	REQUIRE(acceptContract(w, w.player, id));
	const int before = standingValue(w, f);
	const int credits = me.credits;
	me.subnet = w.servers[size_t(c.target)].subnet;
	me.docked = -1;
	REQUIRE(orderDock(w, w.player, c.target));
	CHECK(me.credits == credits + int(std::lround(float(c.reward) * 1.1f)));
	CHECK(standingValue(w, f) == before + kStandDelivery);
	REQUIRE(w.settled.size() == 1);
	CHECK(w.settled[0].faction == f);
	CHECK(w.settled[0].standing == kStandDelivery);
	// a Hostile faction will not hire you
	w.standing[size_t(f)] = -80;
	me.subnet = w.servers[size_t(home)].subnet;
	me.docked = -1;
	REQUIRE(orderDock(w, w.player, home));
	Rng rng(3);
	postContracts(w, rng, home);
	std::string why;
	for (int i : offersAt(w, home)) CHECK_FALSE(acceptContract(w, w.player, w.contracts[size_t(i)].id, &why));
	CHECK(why == "they do not hire Rangers they count Hostile");
}

TEST_CASE("a dropped contract costs standing with its issuer")
{
	World w = generate(1);
	const int home = w.me().docked;
	const Faction f = serverFaction(w, home);
	int id = -1;
	for (int i : offersAt(w, home))
		if (w.contracts[size_t(i)].kind != ContractKind::Quest) id = w.contracts[size_t(i)].id;
	REQUIRE(id >= 0);
	REQUIRE(acceptContract(w, w.player, id));
	const int before = standingValue(w, f);
	REQUIRE(abandonContract(w, w.player, id));
	CHECK(standingValue(w, f) == before + kStandFailed);
}

TEST_CASE("standing stays within its range and a new tier makes the news")
{
	World w = generate(1);
	const Faction f = Faction::ProxyGuild;
	const size_t news = w.news.size();
	detail::shiftStanding(w, f, 15);	// 0 -> 15: still Neutral
	CHECK(w.news.size() == news);
	detail::shiftStanding(w, f, 10);	// 25: Friendly
	REQUIRE(w.news.size() == news + 1);
	CHECK(w.news.back().text.find("Proxy-Guild now count you Friendly") == 0);
	detail::shiftStanding(w, f, 500);
	CHECK(standingValue(w, f) == kStandingMax);
	detail::shiftStanding(w, f, -500);
	CHECK(standingValue(w, f) == kStandingMin);
	detail::shiftStanding(w, Faction::None, 50);	// nobody to thank
}

TEST_CASE("standing survives a save and an older save starts it fresh")
{
	World w = generate(1);
	w.standing[size_t(Faction::IronNodes)] = -42;
	std::stringstream ss;
	writeSave(w, ss);
	World back;
	std::string why;
	REQUIRE_MESSAGE(readSave(ss, back, &why), why);
	CHECK(back.standing == w.standing);
	std::stringstream old;
	detail::writeSaveVersion(w, old, 14);
	World older;
	REQUIRE_MESSAGE(readSave(old, older, &why), why);
	CHECK(standingValue(older, Faction::IronNodes) == 0);
	CHECK(standingWith(older, older.me().faction) == StandingTier::Friendly);
}

TEST_CASE("an older save with a bad player index fails before standing reads it")
{
	World w = generate(1);
	w.swarmsDeleted = 987654321;	// marks the line that starts with the player index
	std::stringstream old;
	detail::writeSaveVersion(w, old, 14);
	std::string text = old.str();
	const size_t mark = text.find(" 987654321");
	REQUIRE(mark != std::string::npos);
	const size_t line = text.rfind('\n', mark) + 1;
	const size_t first = text.find(' ', line);
	REQUIRE(first < mark);
	text.replace(line, first - line, "100000");	// past every agent: sane() must refuse it before initStanding() runs
	std::stringstream bad(text);
	World back;
	std::string why;
	CHECK_FALSE(readSave(bad, back, &why));
	CHECK(why.find("player") != std::string::npos);
}
