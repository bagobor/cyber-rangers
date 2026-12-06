#include "sim/prototypes.h"
#include "sim/fitting.h"
#include "sim/rift.h"
#include "sim/internal.h"

#include <doctest/doctest.h>

#include <algorithm>

using namespace cr;

namespace {

int findServer(const World& w, ServerKind kind)
{
	for (int i = 0; i < int(w.servers.size()); ++i)
		if (w.servers[size_t(i)].kind == kind) return i;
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

// runs the lab until its project is done; returns the turns it took
int finishLab(World& w)
{
	int turns = 0;
	while (w.me().labProject >= 0 && turns < 100) {
		advanceLab(w);
		++turns;
	}
	return turns;
}

} // namespace

TEST_CASE("blueprints cost carrier cores and credits, at an R&D Sandbox only")
{
	World w = generate(4);
	Agent& me = w.me();
	std::string why;
	dockAt(w, findServer(w, ServerKind::Hub));
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Icebreaker, &why));
	CHECK(why == "dock at an R&D Sandbox first");
	dockAt(w, findServer(w, ServerKind::RnD));
	me.credits = 100000;
	me.cores = 1;
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Icebreaker, &why));
	CHECK(why.find("carrier cores") != std::string::npos);
	me.cores = 30;
	const BlueprintSpec& ice = blueprintSpec(Blueprint::Icebreaker);
	REQUIRE_MESSAGE(researchBlueprint(w, w.player, Blueprint::Icebreaker, &why), why);
	CHECK(me.cores == 30 - ice.cores);
	CHECK(me.credits == 100000 - ice.credits);
	// the lab takes its time, one project at a time
	CHECK_FALSE(knows(me, Blueprint::Icebreaker));
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Icebreaker, &why));
	CHECK(why == "in the lab now");
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Core, &why));
	CHECK(why.find("busy") != std::string::npos);
	CHECK(finishLab(w) == ice.cycles);
	CHECK(knows(me, Blueprint::Icebreaker));
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Icebreaker, &why));
	CHECK(why == "already researched");
	// the Leviathan needs the Mk IV core first
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Leviathan, &why));
	CHECK(why.find("energy core") != std::string::npos);
	REQUIRE(researchBlueprint(w, w.player, Blueprint::Core, &why));
	finishLab(w);
	CHECK(researchBlueprint(w, w.player, Blueprint::Leviathan, &why));
}

TEST_CASE("quarantine scrubbing: five tiers in order, each dearer and slower")
{
	World w = generate(4);
	Agent& me = w.me();
	std::string why;
	dockAt(w, findServer(w, ServerKind::RnD));
	me.credits = 1000000;
	const float bonus[] = { 0.f, 0.05f, 0.10f, 0.25f, 0.50f, 0.80f };
	for (int t = 1; t <= kScrubTiers; ++t) {
		CHECK(scrubBonus(t) == doctest::Approx(bonus[t]));
		CHECK(scrubPrice(t) > scrubPrice(t - 1));
		CHECK(scrubCycles(t) > scrubCycles(t - 1));
		const int credits = me.credits;
		REQUIRE_MESSAGE(researchScrub(w, w.player, &why), why);
		CHECK(me.credits == credits - scrubPrice(t));
		CHECK(me.scrubTier == t - 1);
		CHECK(finishLab(w) == scrubCycles(t));
		CHECK(me.scrubTier == t);
	}
	CHECK_FALSE(researchScrub(w, w.player, &why));
	CHECK(why == "every tier researched");
}

TEST_CASE("a boost costs half the project's price and adds 10% to the pace, stacking")
{
	World w = generate(4);
	Agent& me = w.me();
	std::string why;
	dockAt(w, findServer(w, ServerKind::RnD));
	me.credits = 1000000;
	me.cores = 30;
	CHECK_FALSE(boostLab(w, w.player, &why));
	REQUIRE(researchBlueprint(w, w.player, Blueprint::Leviathan, &why) == false);	// needs the core first
	REQUIRE(researchBlueprint(w, w.player, Blueprint::Modules, &why));
	const BlueprintSpec& mods = blueprintSpec(Blueprint::Modules);
	CHECK(boostPrice(me) == mods.credits / 2);
	CHECK(labCyclesLeft(me) == mods.cycles);
	for (int i = 0; i < 5; ++i) {
		const int credits = me.credits;
		REQUIRE_MESSAGE(boostLab(w, w.player, &why), why);
		CHECK(me.credits == credits - mods.credits / 2);
	}
	CHECK(labPace(me) == doctest::Approx(1.5f));
	CHECK(labCyclesLeft(me) == 4);	// 6 cycles of work at 1.5 a turn
	CHECK(finishLab(w) == 4);
	CHECK(knows(me, Blueprint::Modules));
	// a project that finishes next turn anyway takes no boost
	REQUIRE(researchScrub(w, w.player, &why));
	advanceLab(w);
	CHECK(labCyclesLeft(me) == 1);
	CHECK_FALSE(boostLab(w, w.player, &why));
	CHECK(why == "it finishes next cycle anyway");
	// boosting needs an R&D Sandbox
	dockAt(w, findServer(w, ServerKind::Hub));
	CHECK_FALSE(canBoostLab(w, w.player, &why));
}

TEST_CASE("researched scrubbing speeds up a quarantine the player helps clean")
{
	auto cyclesToClean = [](int tier) {
		World w = generate(4);
		Agent& me = w.me();
		me.scrubTier = tier;
		me.docked = -1;
		me.destination = -1;
		// a quarantined subnet with no Purgers and no fleet: only the player scrubs it
		int target = -1;
		for (int i = 0; i < int(w.subnets.size()); ++i)
			if (!w.subnets[size_t(i)].deep && w.countIn(i, AgentKind::Purger) == 0) { target = i; break; }
		REQUIRE(target >= 0);
		for (Agent& a : w.agents)
			if (a.id != me.id && a.subnet == target && (a.kind == AgentKind::Ranger || a.kind == AgentKind::Purger)) a.subnet = -1;
		me.subnet = target;
		Subnet& s = w.subnets[size_t(target)];
		s.infection = 1.f;
		s.quarantined = true;
		s.fleet = 0;
		int cycles = 0;
		while (s.quarantined && cycles < 100) {
			detail::spreadAndHeal(w);
			++cycles;
		}
		return cycles;
	};
	const int base = cyclesToClean(0);
	CHECK(base == 20);			// 5% a cycle
	CHECK(cyclesToClean(3) == 16);	// 6.25%
	CHECK(cyclesToClean(5) == 12);	// 9%
}

TEST_CASE("the prototype bay builds Mk IV gear and the Leviathan from known blueprints")
{
	World w = generate(6);
	Agent& me = w.me();
	dockAt(w, findServer(w, ServerKind::RnD));
	CHECK(prototypeBay(me).empty());
	me.blueprints = (1u << unsigned(Blueprint::Modules)) | (1u << unsigned(Blueprint::LogicBomb));
	const std::vector<ShopItem> bay = prototypeBay(me);
	CHECK(int(bay.size()) == kModuleKinds + 1);
	for (const ShopItem& it : bay) CHECK(it.tier == kTopMark);
	CHECK(std::none_of(bay.begin(), bay.end(), [](const ShopItem& it) { return it.kind == ShopItem::Kind::Chassis; }));

	// a Mk IV logic-bomb in a free mount hits harder than Mk III
	me.credits = 1000000;
	me.mounts.resize(1);
	const int bomb = int(std::find_if(bay.begin(), bay.end(), [](const ShopItem& it) { return it.kind == ShopItem::Kind::Weapon; }) - bay.begin());
	std::string why;
	REQUIRE_MESSAGE(buyPrototype(w, w.player, bomb, &why), why);
	const Mount& m = me.mounts.back();
	CHECK(m.weapon == Weapon::LogicBomb);
	CHECK(m.tier == 4);
	CHECK(std::string(tierName(4)) == "Mk IV");
	CHECK(weaponDamage(m) > weaponDamage(Mount{ Weapon::LogicBomb, 3 }));
	CHECK(me.credits == 1000000 - weaponPrice(Weapon::LogicBomb, 4));

	// the Leviathan takes a Mk IV core
	me.blueprints |= (1u << unsigned(Blueprint::Core)) | (1u << unsigned(Blueprint::Leviathan));
	const std::vector<ShopItem> full = prototypeBay(me);
	REQUIRE(full.front().kind == ShopItem::Kind::Chassis);
	REQUIRE_MESSAGE(buyPrototype(w, w.player, 0, &why), why);
	CHECK(me.chassis == kLeviathan);
	CHECK(me.hull == chassisSpec(kLeviathan).hull);
	REQUIRE(full[1].kind == ShopItem::Kind::Core);
	REQUIRE_MESSAGE(buyPrototype(w, w.player, 1, &why), why);
	CHECK(me.core == 4);
	CHECK(coreSpec(4).output > coreSpec(3).output);
	CHECK(moduleStrength(Module{ ModuleKind::Router, 4 }) == doctest::Approx(4.f));
}

TEST_CASE("no hub sells Mk IV gear or the Leviathan")
{
	World w = generate(9);
	for (const Server& s : w.servers)
		for (const ShopItem& it : s.shop) {
			CHECK(it.tier <= 3);
			if (it.kind == ShopItem::Kind::Chassis) CHECK(it.id != kLeviathan);
		}
}

TEST_CASE("a crash loses the carrier cores with the hold; blueprints stay")
{
	World w = generate(11);
	Agent& me = w.me();
	me.cores = 5;
	me.blueprints = 1u;
	detail::retreat(w, me, "a test");
	CHECK(w.me().cores == 0);
	CHECK(w.me().blueprints == 1u);
	CHECK(w.restore.coresLost == 5);
}
