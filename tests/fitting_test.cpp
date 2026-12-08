#include "sim/battle.h"
#include "sim/fitting.h"

#include <doctest/doctest.h>

#include <algorithm>

using namespace cr;

namespace {

/// The first server of `kind` (owned by `owner`, unless None) or -1.
int findServer(const World& w, ServerKind kind, Faction owner = Faction::None)
{
	for (int i = 0; i < int(w.servers.size()); ++i) {
		const Server& s = w.servers[size_t(i)];
		if (s.kind != kind) continue;
		if (owner != Faction::None && w.subnets[size_t(s.subnet)].owner != owner) continue;
		return i;
	}
	return -1;
}

/// Puts the player at a server, docked.
void dockAt(World& w, int server)
{
	Agent& me = w.me();
	me.subnet = w.servers[size_t(server)].subnet;
	me.destination = -1;
	me.docked = server;
}

int findItem(const Server& s, ShopItem::Kind kind, int id = -1, int tier = 0)
{
	for (int i = 0; i < int(s.shop.size()); ++i) {
		const ShopItem& it = s.shop[size_t(i)];
		if (it.kind == kind && (id < 0 || it.id == id) && (tier == 0 || it.tier == tier)) return i;
	}
	return -1;
}

/// A world (seed tried in turn) with a server of `kind` owned by `owner`.
World worldWith(ServerKind kind, Faction owner, int& server)
{
	for (uint64_t seed = 1; seed < 60; ++seed) {
		World w = generate(seed);
		server = findServer(w, kind, owner);
		if (server >= 0) return w;
	}
	FAIL("no such server in 60 seeds");
	return generate(1);
}

} // namespace

TEST_CASE("the player starts on a Pathfinder with three weapons and a firewall generator")
{
	const World w = generate(1);
	const Agent& me = w.me();
	CHECK(me.chassis == kPathfinder);
	CHECK(me.mounts.size() == 3);
	REQUIRE(me.modules.size() == 1);
	CHECK(me.maxHull == 120);
	CHECK(me.hull == 120);
	CHECK(me.capacity == 40);
	CHECK(me.maxFirewall == 30);
	CHECK(me.speed == doctest::Approx(3.5f));
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger) CHECK(a.chassis >= 0);
}

TEST_CASE("shops follow the hub's tech tier")
{
	for (uint64_t seed : { 1ull, 2ull, 3ull }) {
		const World w = generate(seed);
		for (const Server& s : w.servers) {
			if (s.kind == ServerKind::Hub) {
				const int top = s.tech;
				CHECK(findItem(s, ShopItem::Kind::Weapon, int(Weapon::Icebreaker), 1) >= 0);
				CHECK(findItem(s, ShopItem::Kind::Chassis, 0) >= 0);	// Couriers everywhere
				for (const ShopItem& it : s.shop) {
					CHECK(it.tier <= top);
					CHECK(it.kind != ShopItem::Kind::Relic);
					if (it.kind == ShopItem::Kind::Chassis) CHECK(chassisSpec(it.id).tier <= top);
				}
			} else if (s.kind == ServerKind::Darknet) {
				for (const ShopItem& it : s.shop)
					if (it.kind == ShopItem::Kind::Weapon) CHECK(it.price > weaponPrice(Weapon(it.id), it.tier));
			} else {
				CHECK(s.shop.empty());
			}
		}
	}
}

TEST_CASE("buying and selling weapons: mounts, prices and the faction discount")
{
	int hub = -1;
	World w = worldWith(ServerKind::Hub, Faction::IronNodes, hub);
	dockAt(w, hub);
	Agent& me = w.me();
	me.credits = 10000;
	const Server& s = w.servers[size_t(hub)];
	const int item = findItem(s, ShopItem::Kind::Weapon, int(Weapon::FragPacket), 2);	// Iron-Nodes' own line
	REQUIRE(item >= 0);
	std::string why;
	CHECK_FALSE(buyItem(w, w.player, item, &why));
	CHECK(why.find("mount") != std::string::npos);

	const int value = sellValue(me, ShopItem::Kind::Weapon, 1);
	CHECK(value == weaponPrice(Weapon::FragPacket, 1) / 2);
	REQUIRE(sellFitted(w, w.player, ShopItem::Kind::Weapon, 1));
	CHECK(me.credits == 10000 + value);
	CHECK(me.mounts.size() == 2);

	// a Standard-OS rig pays full price in an Iron-Nodes hub; recompiled, 15% less
	const int full = shopPrice(w, me, hub, item);
	CHECK(full == s.shop[size_t(item)].price);
	me.faction = Faction::IronNodes;
	CHECK(shopPrice(w, me, hub, item) == int(std::lround(float(full) * 0.85f)));

	const int before = me.credits;
	REQUIRE(buyItem(w, w.player, item));
	CHECK(me.credits == before - shopPrice(w, me, hub, item));
	CHECK(me.mounts.back().tier == 2);
	CHECK(weaponDamage(me.mounts.back()) > weaponDamage({ Weapon::FragPacket, 1 }));
}

TEST_CASE("a new chassis must carry what is fitted and counts the old one in")
{
	World w = generate(1);
	const int hub = w.me().docked;
	Agent& me = w.me();
	me.credits = 5000;
	me.hull = 50;
	const int courier = findItem(w.servers[size_t(hub)], ShopItem::Kind::Chassis, 0);
	REQUIRE(courier >= 0);
	// the Pathfinder counts in at 60% of its price
	CHECK(shopPrice(w, me, hub, courier) <= chassisSpec(0).price - int(chassisSpec(kPathfinder).price * 0.6f));
	std::string why;
	CHECK_FALSE(buyItem(w, w.player, courier, &why));	// three weapons, two mounts
	REQUIRE(sellFitted(w, w.player, ShopItem::Kind::Weapon, 2));
	REQUIRE(buyItem(w, w.player, courier, &why));
	CHECK(me.chassis == 0);
	CHECK(me.maxHull == chassisSpec(0).hull);
	CHECK(me.hull == me.maxHull);	// a new frame
	CHECK(me.capacity == chassisSpec(0).capacity);
}

TEST_CASE("modules: firewall, speed, jumps, wear")
{
	World w = generate(1);
	Agent& me = w.me();
	me.modules = { { ModuleKind::FirewallGen, 2 }, { ModuleKind::Router, 3 } };
	refit(me);
	CHECK(me.maxFirewall == coreSpec(me.core).firewall + 30);
	CHECK(me.speed == doctest::Approx(chassisSpec(kPathfinder).speed + 1.2f));
	// the router shortens long jumps
	const int from = 0, to = w.subnets[0].links[0];
	w.subnets[size_t(to)].pos = w.subnets[0].pos + glm::vec2(40.f, 0.f);	// three cycles' flight
	const int plain = jumpTurns(w, from, to);
	REQUIRE(plain == 3);
	CHECK(jumpTurns(w, from, to, &me) < plain);
	me.relics = { Relic::JumpLattice };
	me.modules.clear();
	refit(me);
	CHECK(jumpTurns(w, from, to, &me) == plain - 1);
	// worn modules give less, broken ones nothing
	me.modules = { { ModuleKind::FirewallGen, 2, 0.5f } };
	refit(me);
	CHECK(me.maxFirewall == coreSpec(me.core).firewall + int(std::lround(15.f * 2.f * 0.7f)));
	me.modules[0].wear = 1.f;
	refit(me);
	CHECK(me.maxFirewall == coreSpec(me.core).firewall);
	// patching pays for module wear too
	me.docked = w.subnets[size_t(me.subnet)].servers[0];
	me.hull = me.maxHull;
	me.mounts.clear();
	CHECK(patchCost(me) == int(std::lround(kPartPatchCost * repairScale(me))));	// no guns: a cheaper rig, a cheaper patch
	CHECK(repairScale(me) < 1.f);
	CHECK(patch(w, w.player));
	CHECK(me.modules[0].wear == 0.f);
	CHECK(me.maxFirewall == coreSpec(me.core).firewall + 30);
}

TEST_CASE("energy cores: the chassis bay caps the mark, the core powers the firewall")
{
	int hub = -1;
	World w = worldWith(ServerKind::Hub, Faction::StandardOS, hub);
	dockAt(w, hub);
	Agent& me = w.me();
	CHECK(me.core == 1);
	CHECK(me.maxFirewall == coreSpec(1).firewall + 15);
	Server& s = w.servers[size_t(hub)];
	s.tech = 3;	// a port that may sell every mark (standing.h)
	s.shop = { { ShopItem::Kind::Chassis, 0, 1, chassisSpec(0).price }, { ShopItem::Kind::Core, 0, 1, corePrice(1) },
		{ ShopItem::Kind::Core, 0, 2, corePrice(2) }, { ShopItem::Kind::Core, 0, 3, corePrice(3) } };
	me.credits = 100000;
	std::string why;
	CHECK_FALSE(buyItem(w, w.player, 1, &why));	// fitted already
	CHECK_FALSE(buyItem(w, w.player, 3, &why));	// a Pathfinder's bay takes Mk II at most
	CHECK(why.find("bay") != std::string::npos);
	// the old core counts in at half its price
	const bool own = w.subnets[size_t(s.subnet)].owner == me.faction;
	CHECK(shopPrice(w, me, hub, 2) == int(std::lround(float(corePrice(2)) * (own ? 0.85f : 1.f) - float(corePrice(1) / 2))));
	const int credits = me.credits, price = shopPrice(w, me, hub, 2);
	REQUIRE(buyItem(w, w.player, 2, &why));
	CHECK(me.credits == credits - price);
	CHECK(me.core == 2);
	CHECK(me.maxFirewall == coreSpec(2).firewall + 15);
	CHECK(fireRate(me) == 1.f);
	// a Courier's bay is too small for it
	me.mounts.pop_back();	// two mounts on a Courier
	CHECK_FALSE(buyItem(w, w.player, 0, &why));
	CHECK(why.find("core") != std::string::npos);
	// the core cannot be sold off: the rig needs one
	CHECK_FALSE(sellFitted(w, w.player, ShopItem::Kind::Core, 0, &why));
	// a chassis set directly clamps the core to its bay
	me.chassis = 0;
	refit(me);
	CHECK(me.core == 1);
}

TEST_CASE("energy demand: more guns than the core feeds lower the fire rate")
{
	World w = generate(1);
	Agent& me = w.me();
	// laser 2 a round, frag 3, a logic-bomb 4 every third round
	CHECK(energyDemand(me) == doctest::Approx(2.f + 3.f + 4.f / 3.f));
	CHECK(fireRate(me) == 1.f);	// the Mk I feeds the starting guns
	me.chassis = 3;	// a Bulwark with four guns on the Mk I
	me.mounts.push_back({ Weapon::FragPacket });
	refit(me);
	CHECK(fireRate(me) == doctest::Approx(7.f / (2.f + 3.f + 3.f + 4.f / 3.f)));
	me.mounts[1].armed = false;	// one frag switched off: the Mk I keeps up
	CHECK(fireRate(me) == 1.f);
	me.mounts[1].armed = true;
	me.core = 3;
	refit(me);
	CHECK(fireRate(me) == 1.f);
	CHECK(me.maxFirewall == coreSpec(3).firewall + 15);
}

TEST_CASE("the clinic purges corruption, sells stims and recompiles the OS")
{
	int clinic = -1;
	World w = worldWith(ServerKind::Clinic, Faction::NeuralWeavers, clinic);
	dockAt(w, clinic);
	Agent& me = w.me();
	me.credits = 5000;
	me.corruption = 0.5f;
	refit(me);
	const float evasion = me.evasion;
	CHECK(rigBonus(me).targeting == doctest::Approx(0.84f));
	CHECK(purgeCost(me) == 300);
	REQUIRE(purgeCorruption(w, w.player));
	CHECK(me.corruption == 0.f);
	CHECK(me.evasion > evasion);
	CHECK_FALSE(purgeCorruption(w, w.player));

	const float speed = me.speed;
	REQUIRE(buyStim(w, w.player));
	CHECK(me.speed == doctest::Approx(speed + 0.5f));
	CHECK(rigBonus(me).damage == doctest::Approx(1.15f));
	for (int t = 0; t < kStimCycles; ++t) endTurn(w);
	CHECK(me.stimCycles == 0);
	CHECK(me.speed == doctest::Approx(speed));

	dockAt(w, clinic);
	CHECK(recompileTarget(w, w.player) == Faction::NeuralWeavers);
	REQUIRE(recompileOS(w, w.player));
	CHECK(me.faction == Faction::NeuralWeavers);
	std::string why;
	CHECK_FALSE(recompileOS(w, w.player, &why));
	// no clinic services at a hub
	dockAt(w, findServer(w, ServerKind::Hub));
	CHECK_FALSE(buyStim(w, w.player, &why));
}

TEST_CASE("relics sell only at darknet relays")
{
	int relay = -1;
	World w = worldWith(ServerKind::Darknet, Faction::None, relay);
	Agent& me = w.me();
	me.relics = { Relic::PayloadAmp };
	dockAt(w, findServer(w, ServerKind::Hub));
	CHECK_FALSE(sellFitted(w, w.player, ShopItem::Kind::Relic, 0));
	dockAt(w, relay);
	const int credits = me.credits;
	REQUIRE(sellFitted(w, w.player, ShopItem::Kind::Relic, 0));
	CHECK(me.credits == credits + relicPrice(Relic::PayloadAmp) / 2);
	CHECK(me.relics.empty());
}

TEST_CASE("battles leave corruption, and the Data-Siphon pays for kills")
{
	World w = generate(1);
	Agent& me = w.me();
	const int s = me.subnet;
	me.docked = -1;
	me.modules = { { ModuleKind::DataSiphon, 2 } };
	refit(me);
	int placed = 0;
	for (Agent& a : w.agents) {
		if (a.kind == AgentKind::Player) continue;
		if (a.kind == AgentKind::Purger && placed < 2) {
			a.subnet = s;
			++placed;
		} else {
			a.alive = false;
		}
	}
	const int credits = me.credits;
	Battle b = startBattle(w, s);
	for (int r = 0; r < 80 && !b.over(); ++r) {
		aiPlot(b, b.player);
		battleRound(b);
	}
	REQUIRE(b.outcome == BattleOutcome::Won);
	int mine = 0;
	for (const Combatant& c : b.units) mine += !c.alive && c.downedBy == b.player;
	finishBattle(w, b);
	CHECK(mine > 0);
	// corruption from the fight wears the siphon down a little (systemsFactor())
	CHECK(rigBonus(me).salvage > 70);
	CHECK(me.credits >= credits + mine * (150 + rigBonus(me).salvage));
	CHECK(me.corruption == doctest::Approx(b.units[0].corruption));
}

TEST_CASE("Purger hits on the hull corrupt the rig")
{
	World w = generate(1);
	Agent& me = w.me();
	me.docked = -1;
	me.modules.clear();
	refit(me);	// no firewall generator: hits reach the hull sooner
	for (Agent& a : w.agents)
		if (a.kind != AgentKind::Player && a.kind != AgentKind::Purger) a.alive = false;
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger) a.subnet = me.subnet;
	Battle b = startBattle(w, me.subnet);
	for (int r = 0; r < 30 && b.units[0].alive && b.units[0].hull == me.maxHull; ++r) battleRound(b);	// sitting still
	REQUIRE(b.units[0].hull < me.maxHull);
	CHECK(b.units[0].corruption > 0.f);
}

TEST_CASE("AI Rangers spend their money on their rigs")
{
	World w = generate(1);
	auto fitted = [&] {
		int n = 0;
		for (const Agent& a : w.agents) {
			if (a.kind != AgentKind::Ranger) continue;
			for (const Mount& m : a.mounts) n += m.tier;
			n += int(a.modules.size());
		}
		return n;
	};
	const int before = fitted();
	for (int t = 0; t < 80; ++t) endTurn(w);
	CHECK(fitted() > before);
	for (const Agent& a : w.agents)
		if (a.chassis >= 0) {
			CHECK(a.core >= 1);
			CHECK(a.core <= chassisSpec(a.chassis).core);
		}
}

TEST_CASE("corruption wears every ship system down in steps")
{
	CHECK(corruptionPenalty(0.f) == 0.f);
	CHECK(corruptionPenalty(0.099f) == 0.f);
	CHECK(corruptionPenalty(0.10f) == doctest::Approx(0.01f));
	CHECK(corruptionPenalty(0.19f) == doctest::Approx(0.01f));
	CHECK(corruptionPenalty(0.20f) == doctest::Approx(0.04f));
	CHECK(corruptionPenalty(0.30f) == doctest::Approx(0.08f));
	CHECK(corruptionPenalty(0.34f) == doctest::Approx(0.08f));
	CHECK(corruptionPenalty(0.35f) == doctest::Approx(0.10f));
	CHECK(corruptionPenalty(0.40f) == doctest::Approx(0.12f));
	CHECK(corruptionPenalty(0.50f) == doctest::Approx(0.16f));
	CHECK(corruptionPenalty(1.f) == doctest::Approx(0.36f));
	CHECK(corruptionPenalty(2.f) == doctest::Approx(0.36f));
	CHECK(nextCorruptionStep(0.f) == 10);
	CHECK(nextCorruptionStep(0.15f) == 20);
	CHECK(nextCorruptionStep(0.25f) == 30);
	CHECK(nextCorruptionStep(0.31f) == 35);
	CHECK(nextCorruptionStep(0.97f) == 100);
	CHECK(nextCorruptionStep(1.f) == 101);

	World w = generate(1);
	Agent& me = w.me();
	me.corruption = 0.f;
	refit(me);
	const int firewall = me.maxFirewall;
	const float speed = me.speed, evasion = me.evasion, rate = fireRate(me);
	const RigBonus clean = rigBonus(me);
	const int hull = me.maxHull;

	me.corruption = 0.40f;	// 12%
	refit(me);
	const RigBonus sick = rigBonus(me);
	CHECK(systemsFactor(me) == doctest::Approx(0.88f));
	CHECK(me.maxFirewall == int(std::lround(float(firewall) * 0.88f)));
	CHECK(me.speed == doctest::Approx(speed * 0.88f));
	CHECK(me.evasion == doctest::Approx(evasion * 0.88f));
	CHECK(sick.damage == doctest::Approx(clean.damage * 0.88f));
	CHECK(sick.targeting == doctest::Approx(0.88f));
	CHECK(sick.accuracy == doctest::Approx(clean.accuracy));
	CHECK(fireRate(me) <= rate);
	CHECK(me.maxHull == hull);	// structure, not a system

	me.corruption = 0.05f;	// below the first step: nothing
	refit(me);
	CHECK(me.maxFirewall == firewall);
	CHECK(me.speed == doctest::Approx(speed));
}

TEST_CASE("patching costs scale with what the rig is worth")
{
	World w = generate(1);
	Agent& me = w.me();
	me.docked = w.subnets[size_t(me.subnet)].servers[0];
	CHECK(rigValue(me) == kStartRigValue);
	CHECK(repairScale(me) == doctest::Approx(1.f));
	me.hull = me.maxHull - 50;
	me.mounts[0].wear = 0.5f;
	const int start = patchCost(me);
	CHECK(start == int(std::lround(50.f * kHullPatchCost + 0.5f * kPartPatchCost)));	// the starting rates: 60 + 36
	CHECK(start == 96);

	// the same damage on a rig worth twice as much costs twice as much
	Agent rich = me;
	rich.chassis = 3;	// a Bulwark
	refit(rich);
	rich.hull = rich.maxHull - 50;
	const float s = repairScale(rich);
	CHECK(s > 1.f);
	CHECK(rigValue(rich) == rigValue(me) - chassisSpec(1).price + chassisSpec(3).price);
	CHECK(patchCost(rich) == int(std::lround((50.f * kHullPatchCost + 0.5f * kPartPatchCost) * s)));

	// a full Mk IV Leviathan: about 25 times the starting rates
	Agent big = me;
	big.chassis = kLeviathan;
	big.core = 4;
	big.mounts.assign(6, Mount{ Weapon::Icebreaker, 4 });
	big.modules.assign(5, Module{ ModuleKind::FirewallGen, 4 });
	refit(big);
	CHECK(repairScale(big) > 15.f);
	big.hull = big.maxHull - 10;
	CHECK(patchCost(big) == int(std::lround(10.f * kHullPatchCost * repairScale(big))));

	// patch() charges what patchCost() quoted
	me.credits = 10000;
	me.chassis = 3;
	refit(me);
	me.hull = me.maxHull - 50;
	me.mounts[0].wear = 0.5f;
	const int quote = patchCost(w, me);
	REQUIRE(patch(w, w.player));
	CHECK(10000 - me.credits == doctest::Approx(quote).epsilon(0.01));
	CHECK(me.hull == me.maxHull);
	CHECK(me.mounts[0].wear == 0.f);
}

TEST_CASE("a swap sells what it gives up and buys in one step")
{
	int hub = -1;
	World w = worldWith(ServerKind::Hub, Faction::StandardOS, hub);
	dockAt(w, hub);
	Agent& me = w.me();
	me.credits = 5000;
	const int frag = findItem(w.servers[size_t(hub)], ShopItem::Kind::Weapon, int(Weapon::FragPacket), 1);
	REQUIRE(frag >= 0);
	const int price = shopPrice(w, me, hub, frag);
	const int back = sellValue(me, ShopItem::Kind::Weapon, 0);

	// every mount taken: nothing fits until something goes
	const Trade full = tradeItem(w, w.player, frag, {});
	CHECK_FALSE(full.fits);
	CHECK_FALSE(full.ok);
	CHECK(full.why.find("mount") != std::string::npos);

	const Trade t = tradeItem(w, w.player, frag, { { ShopItem::Kind::Weapon, 0 } });
	CHECK(t.fits);
	CHECK(t.ok);
	CHECK(t.cost == price - back);
	CHECK(t.after.credits == 5000 - t.cost);
	CHECK(t.after.mounts.size() == 3);
	CHECK(me.credits == 5000);	// a preview changes nothing

	std::string why;
	REQUIRE(swapItem(w, w.player, frag, { { ShopItem::Kind::Weapon, 0 } }, &why));
	CHECK(w.me().credits == 5000 - t.cost);
	REQUIRE(w.me().mounts.size() == 3);
	CHECK(w.me().mounts.back().weapon == Weapon::FragPacket);
}

TEST_CASE("a swap you cannot pay for, or of a part you do not have, changes nothing")
{
	int hub = -1;
	World w = worldWith(ServerKind::Hub, Faction::StandardOS, hub);
	dockAt(w, hub);
	w.me().credits = 0;
	const int bomb = findItem(w.servers[size_t(hub)], ShopItem::Kind::Weapon, int(Weapon::LogicBomb), 1);
	REQUIRE(bomb >= 0);

	const Trade poor = tradeItem(w, w.player, bomb, { { ShopItem::Kind::Weapon, 0 } });
	CHECK(poor.fits);
	CHECK_FALSE(poor.ok);
	std::string why;
	CHECK_FALSE(swapItem(w, w.player, bomb, { { ShopItem::Kind::Weapon, 0 } }, &why));
	CHECK(why == "not enough credits");

	w.me().credits = 5000;
	CHECK_FALSE(swapItem(w, w.player, bomb, { { ShopItem::Kind::Weapon, 7 } }, &why));
	CHECK_FALSE(swapItem(w, w.player, bomb, { { ShopItem::Kind::Weapon, 0 }, { ShopItem::Kind::Weapon, 0 } }, &why));
	CHECK(w.me().credits == 5000);
	CHECK(w.me().mounts.size() == 3);
}

TEST_CASE("a smaller chassis takes a swap that gives up the gun it cannot carry")
{
	int hub = -1;
	World w = worldWith(ServerKind::Hub, Faction::StandardOS, hub);
	dockAt(w, hub);
	w.me().credits = 5000;
	const int courier = findItem(w.servers[size_t(hub)], ShopItem::Kind::Chassis, kCourier);
	REQUIRE(courier >= 0);
	CHECK_FALSE(tradeItem(w, w.player, courier, {}).fits);
	std::string why;
	REQUIRE(swapItem(w, w.player, courier, { { ShopItem::Kind::Weapon, 2 } }, &why));
	CHECK(w.me().chassis == kCourier);
	CHECK(w.me().mounts.size() == 2);
	CHECK(w.me().hull == w.me().maxHull);
}

TEST_CASE("firepower: damage a round, less the misses and a starved core")
{
	World w = generate(1);
	Agent a = w.me();
	// 10 at 85%, 13 at 70%, 18 at 90% once in three rounds
	CHECK(firepower(a) == doctest::Approx(10 * 0.85f + 13 * 0.7f + 18 * 0.9f / 3.f));
	const float start = firepower(a);
	a.modules.push_back({ ModuleKind::PingRadar, 1 });
	CHECK(firepower(a) > start);
	a.modules.pop_back();
	a.mounts[0] = { Weapon::FragPacket, 1 };	// 7.3 energy a round on a core that makes 7
	CHECK(fireRate(a) < 1.f);
	CHECK(firepower(a) == doctest::Approx((13 * 0.7f * 2 + 18 * 0.9f / 3.f) * fireRate(a)));
}

TEST_CASE("a higher mark of weapon draws more energy a shot")
{
	CHECK(weaponEnergy({ Weapon::Icebreaker, 1 }) == 2);
	CHECK(weaponEnergy({ Weapon::Icebreaker, 3 }) == 4);
	CHECK(weaponEnergy({ Weapon::FragPacket, 2 }) == 4);
	CHECK(weaponEnergy({ Weapon::LogicBomb, 4 }) == 7);
	World w = generate(1);
	Agent a = w.me();
	const float before = energyDemand(a);
	a.mounts[0].tier = 3;	// the laser, every round: two more
	CHECK(energyDemand(a) == doctest::Approx(before + 2.f));
}

TEST_CASE("modules above Mk I draw power, and leave the guns what is left")
{
	World w = generate(1);
	Agent a = w.me();
	a.modules = { { ModuleKind::FirewallGen, 1 }, { ModuleKind::Router, 1 } };
	CHECK(moduleDraw(a) == 0);	// Mk I runs on the core's spare
	a.modules = { { ModuleKind::FirewallGen, 2 } };
	CHECK(moduleDraw(a) == 0);	// half a point, rounded down over the rig
	a.modules = { { ModuleKind::FirewallGen, 3 }, { ModuleKind::Router, 3 }, { ModuleKind::PingRadar, 2 } };
	CHECK(moduleDraw(a) == 2);
	a.modules[0].wear = 1.f;	// broken: off
	CHECK(moduleDraw(a) == 1);
	a.modules[0].wear = 0.f;
	const float guns = 2.f + 3.f + 4.f / 3.f;
	CHECK(energyDemand(a) == doctest::Approx(guns + 2.f));
	CHECK(fireRate(a) == doctest::Approx((7.f - 2.f) / guns));
	a.mounts.clear();
	CHECK(fireRate(a) == 1.f);
}

TEST_CASE("a core of the same mark feeds the rig that matches it")
{
	World w = generate(1);
	Agent a = w.me();	// a Pathfinder with its three guns and three module slots
	a.core = 2;
	for (Mount& m : a.mounts) m.tier = 2;
	a.modules = { { ModuleKind::FirewallGen, 2 }, { ModuleKind::Router, 2 }, { ModuleKind::PingRadar, 2 } };
	CHECK(fireRate(a) == 1.f);
	for (Mount& m : a.mounts) m.tier = 3;	// guns a mark over the core
	CHECK(fireRate(a) < 1.f);
}
