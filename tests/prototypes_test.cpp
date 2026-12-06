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
	CHECK(knows(me, Blueprint::Icebreaker));
	CHECK(me.cores == 30 - ice.cores);
	CHECK(me.credits == 100000 - ice.credits);
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Icebreaker, &why));
	CHECK(why == "already researched");
	// the Leviathan needs the Mk IV core first
	CHECK_FALSE(researchBlueprint(w, w.player, Blueprint::Leviathan, &why));
	CHECK(why.find("energy core") != std::string::npos);
	REQUIRE(researchBlueprint(w, w.player, Blueprint::Core, &why));
	CHECK(researchBlueprint(w, w.player, Blueprint::Leviathan, &why));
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
