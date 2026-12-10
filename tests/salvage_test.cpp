#include "sim/salvage.h"
#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/internal.h"
#include "sim/save.h"

#include <doctest/doctest.h>

#include <sstream>

using namespace cr;

namespace {

/// Puts the player, undocked, in a subnet with a field of `units` header scrap
/// and nothing hostile; returns the subnet.
int parkAtField(World& w, SalvageArray units = { 30, 0, 0, 0 })
{
	int s = -1;
	for (int i = 0; i < int(w.subnets.size()) && s < 0; ++i)
		if (!w.subnets[size_t(i)].deep && !w.subnets[size_t(i)].quarantined) s = i;
	REQUIRE(s >= 0);
	for (Agent& a : w.agents)
		if (a.subnet == s && a.hostileToCoalition()) a.alive = false;
	Agent& me = w.me();
	me.subnet = s;
	me.destination = -1;
	me.docked = -1;
	if (PacketField* f = fieldIn(w, s)) f->units = units;
	else w.fields.push_back({ s, units, -1 });
	w.pendingBattle = -1;
	return s;
}

int dockAt(World& w, ServerKind k)
{
	for (int i = 0; i < int(w.servers.size()); ++i) {
		const Server& s = w.servers[size_t(i)];
		if (s.kind != k || w.subnets[size_t(s.subnet)].quarantined) continue;
		Agent& me = w.me();
		me.subnet = s.subnet;
		me.destination = -1;
		REQUIRE(orderDock(w, w.player, i));
		return i;
	}
	FAIL("no such server");
	return -1;
}

std::string text(const World& w)
{
	std::ostringstream out;
	writeSave(w, out, 0);
	return out.str();
}

} // namespace

TEST_CASE("a new network holds lost-packet fields, none in the Deep Subnet, one near home")
{
	for (uint64_t seed : { 1ull, 2ull, 7ull, 31ull }) {
		const World w = generate(seed);
		CHECK_FALSE(w.fields.empty());
		bool nearHome = fieldIn(w, w.me().subnet) != nullptr;
		for (int l : w.subnets[size_t(w.me().subnet)].links) nearHome = nearHome || fieldIn(w, l) != nullptr;
		CHECK(nearHome);
		for (const PacketField& f : w.fields) {
			CHECK_FALSE(w.subnets[size_t(f.subnet)].deep);
			CHECK(f.total() > 0);
			CHECK(f.cycles == -1);
		}
		CHECK(text(generate(seed)) == text(w));
	}
}

TEST_CASE("fields near the Deep Subnet hold more ghost frames than the far rim")
{
	int nearGhost = 0, nearAll = 0, farGhost = 0, farAll = 0;
	for (uint64_t seed = 1; seed <= 40; ++seed) {
		const World w = generate(seed);
		for (const PacketField& f : w.fields) {
			const bool front = w.linked(f.subnet, w.deepSubnet);
			(front ? nearGhost : farGhost) += f.units[size_t(Salvage::GhostFrames)];
			(front ? nearAll : farAll) += f.total();
		}
	}
	REQUIRE(nearAll > 0);
	REQUIRE(farAll > 0);
	CHECK(float(nearGhost) / float(nearAll) > 1.5f * float(farGhost) / float(farAll));
}

TEST_CASE("recovery pulls packets into the hold a few a cycle and stops when the field is empty")
{
	World w = generate(1);
	const int s = parkAtField(w, { 6, 0, 0, 0 });
	std::string why;
	REQUIRE(toggleRecover(w, w.player, &why));
	CHECK(w.me().recovering);
	detail::updatePackets(w);
	CHECK(w.me().salvage[size_t(Salvage::HeaderScrap)] == recoveryRate(w.me()));
	CHECK(fieldIn(w, s)->total() == 6 - recoveryRate(w.me()));
	CHECK(w.me().recovering);
	detail::updatePackets(w);
	CHECK(w.me().salvage[size_t(Salvage::HeaderScrap)] == 6);
	CHECK_FALSE(w.me().recovering);
	CHECK(fieldIn(w, s) == nullptr);	// an emptied field goes
	CHECK(w.me().cargoUsed() == 6);
}

TEST_CASE("recovery needs a field, an undocked rig and room in the hold")
{
	World w = generate(1);
	parkAtField(w);
	std::string why;

	w.me().cargo[0] = w.me().capacity;
	CHECK_FALSE(toggleRecover(w, w.player, &why));
	CHECK(why == "the hold is full");
	w.me().cargo[0] = w.me().capacity - 2;
	REQUIRE(toggleRecover(w, w.player, &why));
	detail::updatePackets(w);
	CHECK(w.me().salvage[0] == 2);	// only what fits
	CHECK_FALSE(w.me().recovering);
	w.me().cargo[0] = 0;

	// a jump or a dock stops it
	REQUIRE(toggleRecover(w, w.player, &why));
	REQUIRE(orderJump(w, w.player, w.subnets[size_t(w.me().subnet)].links[0]));
	CHECK_FALSE(w.me().recovering);

	World empty = generate(1);
	parkAtField(empty);
	empty.fields.clear();
	CHECK_FALSE(toggleRecover(empty, empty.player, &why));
	CHECK(why == "no lost packets here");
}

TEST_CASE("a field is worth its packets at base prices")
{
	const PacketField f{ 0, { 11, 4, 2, 1 }, -1 };
	int sum = 0;
	for (int k = 0; k < kSalvage; ++k) sum += f.units[size_t(k)] * salvageBasePrice(Salvage(k));
	CHECK(fieldValue(f) == sum);
	CHECK(fieldValue(PacketField{}) == 0);
}

TEST_CASE("each salvage has a kind of server that pays most for it")
{
	CHECK(bestBuyer(Salvage(1)) == ServerKind::Exchange);
	CHECK(bestBuyer(Salvage(3)) == ServerKind::RnD);
	for (int k = 0; k < kSalvage; ++k) {
		Server best, other;
		best.kind = bestBuyer(Salvage(k));
		for (int kind = 0; kind < kServerKinds; ++kind) {
			other.kind = ServerKind(kind);
			CHECK(salvagePrice(best, Salvage(k)) >= salvagePrice(other, Salvage(k)));
		}
	}
}

TEST_CASE("a recovery plan counts what the hold and the field's time allow, and recovery keeps to it")
{
	World w = generate(11);
	const int s = parkAtField(w, { 18, 0, 0, 0 });
	Agent& me = w.me();
	PacketField& f = *fieldIn(w, s);
	const int rate = recoveryRate(me);
	REQUIRE(me.capacity - me.cargoUsed() >= 18);
	// room and time for all of it
	RecoveryPlan plan = recoveryPlan(me, f);
	CHECK(plan.units == 18);
	CHECK(plan.cycles == (18 + rate - 1) / rate);
	// a field about to disperse cuts it short
	f.cycles = 2;
	plan = recoveryPlan(me, f);
	CHECK(plan.cycles == 2);
	CHECK(plan.units == 2 * rate);
	// and so does a hold with little room
	f.cycles = -1;
	me.salvage[1] += me.capacity - me.cargoUsed() - 5;
	plan = recoveryPlan(me, f);
	CHECK(plan.units == 5);
	CHECK(plan.cycles == (5 + rate - 1) / rate);
	// recovery then pulls in what the plan said, in that many cycles
	const int before = me.salvage[0];
	REQUIRE(toggleRecover(w, w.player));
	for (int i = 0; i < plan.cycles; ++i) detail::updatePackets(w);
	CHECK(me.salvage[0] - before == plan.units);
	CHECK_FALSE(me.recovering);
}

TEST_CASE("a recovery plan for a field some cycles away loses that time from a field that disperses")
{
	World w = generate(11);
	const int s = parkAtField(w, { 40, 0, 0, 0 });
	Agent& me = w.me();
	PacketField& f = *fieldIn(w, s);
	const int rate = recoveryRate(me);
	REQUIRE(me.capacity - me.cargoUsed() >= 40);
	// a lasting field waits for the rig
	CHECK(recoveryPlan(me, f, 3).units == recoveryPlan(me, f).units);
	// a dispersing one keeps only the cycles left after the trip
	f.cycles = 5;
	RecoveryPlan plan = recoveryPlan(me, f, 3);
	CHECK(plan.cycles == 2);
	CHECK(plan.units == 2 * rate);
	// and is gone when the trip takes as long as it lasts
	plan = recoveryPlan(me, f, 5);
	CHECK(plan.units == 0);
	CHECK(plan.cycles == 0);
}

TEST_CASE("a recovery plan says about what its packets are worth")
{
	World w = generate(11);
	const int s = parkAtField(w, { 10, 10, 0, 0 });
	Agent& me = w.me();
	const PacketField& f = *fieldIn(w, s);
	REQUIRE(me.capacity - me.cargoUsed() >= 20);
	CHECK(recoveryPlan(me, f).worth == fieldValue(f));
	// half the field: half its worth, whichever kinds the draw brings
	me.salvage[2] += me.capacity - me.cargoUsed() - 10;
	CHECK(recoveryPlan(me, f).units == 10);
	CHECK(recoveryPlan(me, f).worth == fieldValue(f) / 2);
}

TEST_CASE("a docked rig can recover as soon as it undocks, when nothing else stands in the way")
{
	World w = generate(1);
	const int server = dockAt(w, ServerKind::Hub);
	Agent& me = w.me();
	const int s = w.servers[size_t(server)].subnet;
	for (Agent& a : w.agents)
		if (a.subnet == s && a.hostileToCoalition()) a.alive = false;
	w.pendingBattle = -1;
	if (PacketField* f = fieldIn(w, s)) f->units = { 20, 0, 0, 0 };
	else w.fields.push_back({ s, { 20, 0, 0, 0 }, -1 });
	std::string why;
	CHECK_FALSE(canRecover(w, w.player, &why));
	CHECK(why == "undock first");
	CHECK(recoverNeedsUndock(w, w.player));
	// a full hold stands in the way too
	const int room = me.capacity - me.cargoUsed();
	me.salvage[0] += room;
	CHECK_FALSE(recoverNeedsUndock(w, w.player, &why));
	CHECK(why == "the hold is full");	// the reason that undocking would not cure
	me.salvage[0] -= room;
	// once out of the dock, nothing needs undocking
	orderUndock(w, w.player);
	CHECK(canRecover(w, w.player));
	CHECK_FALSE(recoverNeedsUndock(w, w.player));
}

TEST_CASE("a Data Siphon speeds recovery up")
{
	World w = generate(1);
	Agent& me = w.me();
	const int plain = recoveryRate(me);
	CHECK(plain == 4);
	me.modules.push_back({ ModuleKind::DataSiphon, 3 });
	CHECK(recoveryRate(me) > plain);
	CHECK(recoveryRate(me) == 9);
}

TEST_CASE("servers pay for salvage by kind, and some do not buy it")
{
	Server hub, exchange, rnd, node, darknet;
	hub.kind = ServerKind::Hub;
	exchange.kind = ServerKind::Exchange;
	rnd.kind = ServerKind::RnD;
	node.kind = ServerKind::RangerNode;
	darknet.kind = ServerKind::Darknet;
	for (int k = 0; k < kSalvage; ++k) CHECK(salvagePrice(node, Salvage(k)) == 0);
	CHECK(salvagePrice(exchange, Salvage::OrphanKeys) > salvagePrice(hub, Salvage::OrphanKeys));
	CHECK(salvagePrice(exchange, Salvage::HeaderScrap) == 0);
	CHECK(salvagePrice(rnd, Salvage::GhostFrames) > salvagePrice(darknet, Salvage::GhostFrames));
	CHECK(salvagePrice(darknet, Salvage::GhostFrames) > salvagePrice(hub, Salvage::GhostFrames));
	CHECK(salvagePrice(rnd, Salvage::HeaderScrap) == 0);

	World w = generate(1);
	w.me().docked = -1;
	w.me().salvage = { 10, 3, 0, 0 };
	std::string why;
	CHECK_FALSE(sellSalvage(w, w.player, Salvage::HeaderScrap, 5, &why));	// not docked
	dockAt(w, ServerKind::Exchange);
	CHECK_FALSE(sellSalvage(w, w.player, Salvage::HeaderScrap, 5, &why));
	CHECK(why == "this server does not buy it");
	const int before = w.me().credits;
	const int price = salvagePriceFor(w.me(), w.servers[size_t(w.me().docked)], Salvage::OrphanKeys);
	REQUIRE(sellSalvage(w, w.player, Salvage::OrphanKeys, 99, &why));
	CHECK(w.me().credits == before + 3 * price);
	CHECK(w.me().salvage[size_t(Salvage::OrphanKeys)] == 0);
}

TEST_CASE("an R&D Sandbox analyses firmware shards and ghost frames into research")
{
	World w = generate(1);
	std::string why;
	w.me().salvage = { 0, 0, 2 * kShardsPerPoint + 3, kGhostsPerPoint + 1 };
	CHECK(analysablePoints(w.me()) == 3);
	CHECK_FALSE(analyseSalvage(w, w.player, &why));
	dockAt(w, ServerKind::RnD);
	const int research = w.research.points, credits = w.me().credits;
	REQUIRE(analyseSalvage(w, w.player, &why));
	CHECK(w.research.points == research + 3);
	CHECK(w.me().credits == credits + 3 * kAnalyseCredits);
	CHECK(w.me().salvage[size_t(Salvage::FirmwareShards)] == 3);
	CHECK(w.me().salvage[size_t(Salvage::GhostFrames)] == 1);
	CHECK_FALSE(analyseSalvage(w, w.player, &why));
}

TEST_CASE("a deleted swarm leaves debris that disperses after a while")
{
	World w = generate(1);
	int s = -1;
	for (int i = 0; i < int(w.subnets.size()) && s < 0; ++i)
		if (!w.subnets[size_t(i)].deep && !fieldIn(w, i)) s = i;
	REQUIRE(s >= 0);
	Agent* swarm = nullptr;
	for (Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Purger && a.id != w.wardenPrime) swarm = &a;
	REQUIRE(swarm);
	detail::deleted(w, *swarm, nullptr, s);
	const PacketField* f = fieldIn(w, s);
	REQUIRE(f);
	CHECK(f->cycles == kDebrisCycles);
	CHECK(f->units[size_t(Salvage::FirmwareShards)] >= 2);
	CHECK(f->units[size_t(Salvage::GhostFrames)] >= 1);
	for (int i = 0; i < kDebrisCycles; ++i) detail::updatePackets(w);
	CHECK(fieldIn(w, s) == nullptr);
}

TEST_CASE("salvage does not move the network's random numbers")
{
	World w = generate(3);
	const uint64_t rng = w.rng.state();
	parkAtField(w);
	REQUIRE(toggleRecover(w, w.player));
	detail::updatePackets(w);
	CHECK(w.rng.state() == rng);
}

TEST_CASE("a crash wipes the salvage in the hold")
{
	World w = generate(1);
	parkAtField(w);
	w.me().salvage = { 3, 2, 1, 1 };
	REQUIRE(toggleRecover(w, w.player));
	detail::retreat(w, w.me(), "a test");
	CHECK(w.me().salvage == SalvageArray{});
	CHECK_FALSE(w.me().recovering);
}

TEST_CASE("salvage and fields save and load; a version-5 save loads with fresh fields")
{
	World w = generate(1);
	parkAtField(w, { 4, 5, 6, 7 });
	w.me().salvage = { 1, 2, 3, 4 };
	REQUIRE(toggleRecover(w, w.player));
	{
		std::istringstream in(text(w));
		World back;
		REQUIRE(readSave(in, back));
		CHECK(back.me().salvage == w.me().salvage);
		CHECK(back.me().recovering);
		REQUIRE(back.fields.size() == w.fields.size());
		CHECK(back.fields[0].units == w.fields[0].units);
		CHECK(text(back) == text(w));
	}
	{
		std::ostringstream out;
		detail::writeSaveVersion(w, out, 5);
		std::istringstream in(out.str());
		World back;
		std::string why;
		REQUIRE(readSave(in, back, &why));
		CHECK(back.me().salvage == SalvageArray{});
		CHECK_FALSE(back.me().recovering);
		// an older save gets the fields a new network would hold
		CHECK_FALSE(back.fields.empty());
	}
}

TEST_CASE("recovery runs through a whole turn")
{
	World w = generate(1);
	const int s = parkAtField(w, { 20, 0, 0, 0 });
	REQUIRE(toggleRecover(w, w.player));
	endTurn(w);
	if (w.pendingBattle == s) return;	// hostiles arrived first: nothing to check
	CHECK(w.me().salvage[0] > 0);
}

TEST_CASE("a salvage quote says what a sale will move, as the sale then does")
{
	World w = generate(1);
	Agent& me = w.me();
	REQUIRE(me.docked >= 0);	// a hub: it takes every kind
	me.skills[size_t(Skill::MarketOps)] = 3;
	me.salvage[size_t(Salvage(0))] = 7;
	const Quote some = quoteSalvage(w, w.player, Salvage(0), 5);
	CHECK(some.qty == 5);
	CHECK(quoteSalvage(w, w.player, Salvage(0), 1000).qty == 7);
	const int credits = me.credits;
	REQUIRE(sellSalvage(w, w.player, Salvage(0), 5));
	CHECK(me.credits - credits == some.credits);
	CHECK(quoteSalvage(w, w.player, Salvage(1), 5).qty == 0);	// none held
	me.docked = -1;
	CHECK(quoteSalvage(w, w.player, Salvage(0), 5).qty == 0);
}

TEST_CASE("every kind of salvage has a line of lore that fits the market row")
{
	for (int k = 0; k < kSalvage; ++k) {
		const std::string line = salvageBlurb(Salvage(k));
		CHECK(line.size() > 10);
		CHECK(line.size() <= 56);
	}
}
