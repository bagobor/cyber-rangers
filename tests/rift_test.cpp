#include "sim/rift.h"
#include "sim/fitting.h"
#include "sim/flight.h"
#include "sim/save.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <sstream>

using namespace cr;

namespace {

/// A world with a rift of the old mark `tier` (I F, II D, III B) where the player is.
World withRift(uint64_t seed, int tier)
{
	World w = generate(seed);
	w.rifts.clear();
	openRift(w, w.me().subnet, (tier - 1) * 2, 8);
	return w;
}

/// Plays the run on autopilot until it ends or `seconds` pass.
void autopilot(RiftRun& r, float seconds = 400.f)
{
	for (int i = 0; i < int(seconds * 60.f) && !r.over(); ++i) riftStep(r, riftAutopilot(r));
}

} // namespace

TEST_CASE("the same seed and inputs replay the same run")
{
	World a = withRift(3, 2), b = withRift(3, 2);
	RiftRun ra = startRift(a), rb = startRift(b);
	autopilot(ra, 30.f);
	autopilot(rb, 30.f);
	CHECK(ra.pos == rb.pos);
	CHECK(ra.hull == rb.hull);
	CHECK(ra.kills == rb.kills);
	CHECK(ra.shardCredits == rb.shardCredits);
	CHECK(ra.enemies.size() == rb.enemies.size());
}

TEST_CASE("diving closes the rift and takes the rig's guns and hull")
{
	World w = withRift(1, 1);
	std::string why;
	REQUIRE_MESSAGE(canDive(w, &why), why);
	w.me().hull = w.me().maxHull - 20;
	const RiftRun r = startRift(w);
	CHECK(riftIn(w, r.subnet) < 0);
	CHECK(r.hull == float(w.me().hull));
	CHECK(r.firewall == float(w.me().maxFirewall));
	CHECK_FALSE(r.guns.empty());
	CHECK(r.waves == 3);
	CHECK_FALSE(canDive(w, &why));
	CHECK(why == "no rift here");
}

TEST_CASE("the autopilot clears Mk I rifts with the starting rig")
{
	int cleared = 0;
	for (uint64_t seed = 1; seed <= 30; ++seed) {
		World w = withRift(seed, 1);
		RiftRun r = startRift(w);
		autopilot(r);
		CHECK(r.over());
		if (r.outcome == RiftOutcome::Cleared) {
			++cleared;
			CHECK(r.kills > 0);
			CHECK(r.shardCredits > 0);
		}
	}
	MESSAGE("Mk I cleared " << cleared << "/30");
	CHECK(cleared >= 18);
}

TEST_CASE("deeper rifts are harder")
{
	int cleared[3] = {};
	for (int tier = 1; tier <= 3; ++tier)
		for (uint64_t seed = 1; seed <= 30; ++seed) {
			World w = withRift(seed, tier);
			RiftRun r = startRift(w);
			autopilot(r);
			if (r.outcome == RiftOutcome::Cleared) ++cleared[tier - 1];
		}
	MESSAGE("cleared Mk I " << cleared[0] << ", Mk II " << cleared[1] << ", Mk III " << cleared[2]);
	CHECK(cleared[0] > cleared[2]);
	CHECK(cleared[2] < 30);
}

TEST_CASE("a cleared rift pays shards and a cache")
{
	for (uint64_t seed = 1; seed <= 30; ++seed) {
		World w = withRift(seed, 1);
		RiftRun r = startRift(w);
		autopilot(r);
		if (r.outcome != RiftOutcome::Cleared) continue;
		const Agent before = w.me();
		finishRift(w, r);
		const Agent& me = w.me();
		CHECK(me.riftsCleared == 1);
		const bool gotSomething = me.relics.size() > before.relics.size() || me.modules.size() > before.modules.size() ||
				me.credits > before.credits + r.shardCredits;
		CHECK(gotSomething);
		CHECK(me.credits >= before.credits + r.shardCredits);
		CHECK(w.news.back().text.find("You clear the grade F rift") == 0);
		// written back once only
		const int credits = me.credits;
		finishRift(w, r);
		CHECK(w.me().credits == credits);
		return;
	}
	FAIL("no seed cleared a Mk I rift");
}

TEST_CASE("standing still lets the rift collapse or crash the rig")
{
	World w = withRift(2, 1);
	RiftRun r = startRift(w);
	for (int i = 0; i < 60 * 200 && !r.over(); ++i) riftStep(r, RiftInput{});
	REQUIRE(r.over());
	CHECK((r.outcome == RiftOutcome::Collapsed || r.outcome == RiftOutcome::Crashed));
	const int hullBefore = w.me().hull;
	finishRift(w, r);
	if (r.outcome == RiftOutcome::Crashed) CHECK(w.me().downTurns > 0);
	else CHECK(w.me().hull < hullBefore);
	CHECK(w.me().riftsCleared == 0);
}

TEST_CASE("jacking out keeps the shards and costs some hull")
{
	World w = withRift(4, 1);
	RiftRun r = startRift(w);
	autopilot(r, 8.f);
	REQUIRE_FALSE(r.over());
	const float hull = r.hull;
	jackOutRift(r);
	CHECK(r.outcome == RiftOutcome::JackedOut);
	CHECK(r.hull < hull);
	const int credits = w.me().credits;
	finishRift(w, r);
	CHECK(w.me().credits == credits + r.shardCredits);
	CHECK(w.me().riftsCleared == 0);
}

TEST_CASE("firing wears the guns")
{
	World w = withRift(5, 1);
	RiftRun r = startRift(w);
	autopilot(r, 20.f);
	jackOutRift(r);
	finishRift(w, r);
	float wear = 0.f;
	for (const Mount& m : w.me().mounts) wear += m.wear;
	CHECK(wear > 0.f);
}

TEST_CASE("rifts open on the map, age out, and draw AI Rangers in")
{
	World w = generate(1);
	CHECK(w.rifts.size() == 1);	// the first one, near home
	int opened = 0, dived = 0, collapsed = 0;
	for (int t = 0; t < 120; ++t) {
		const size_t newsBefore = w.news.size();
		endTurn(w);
		for (size_t i = newsBefore; i < w.news.size(); ++i) {
			const std::string& s = w.news[i].text;
			if (s.find("tears open") != std::string::npos) ++opened;
			if (s.find("collapses.") != std::string::npos) ++collapsed;
		}
		CHECK(w.rifts.size() <= 2);
		for (const Rift& r : w.rifts) {
			CHECK(r.cyclesLeft > 0);
			CHECK_FALSE(w.subnets[size_t(r.subnet)].deep);
		}
	}
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger) dived += a.riftsCleared;
	MESSAGE("opened " << opened << ", collapsed " << collapsed << ", cleared by AI Rangers " << dived);
	CHECK(opened > 3);
	CHECK(collapsed > 0);
	CHECK(dived > 0);
}

TEST_CASE("canDive explains why not")
{
	World w = generate(1);
	w.rifts.clear();
	std::string why;
	CHECK_FALSE(canDive(w, &why));
	CHECK(why == "no rift here");
	openRift(w, w.me().subnet, 1);
	w.me().downTurns = 2;
	CHECK_FALSE(canDive(w, &why));
	CHECK(why == "rig still patching up");
	w.me().downTurns = 0;
	CHECK(canDive(w));
}

TEST_CASE("rift grades run F to SSS and parse from names or numbers")
{
	CHECK(std::string(gradeName(0)) == "F");
	CHECK(std::string(gradeName(4)) == "B");
	CHECK(std::string(gradeName(8)) == "SSS");
	CHECK(parseGrade("ss") == 7);
	CHECK(parseGrade("A") == 5);
	CHECK(parseGrade("3") == 3);
	CHECK(parseGrade("Q") == -1);
	CHECK(parseGrade("9") == -1);
	for (int g = 0; g < kRiftGrades; ++g) CHECK(parseGrade(gradeName(g)) == g);
}

TEST_CASE("higher grades hold more waves, a longer clock and a richer cache")
{
	int lastWaves = 0;
	float lastClock = 0.f, lastRelic = 0.f;
	for (int g = 0; g < kRiftGrades; ++g) {
		World w = generate(1);
		w.rifts.clear();
		openRift(w, w.me().subnet, g, 8);
		const RiftRun r = startRift(w);
		CHECK(r.grade == g);
		CHECK(r.waves >= lastWaves);
		CHECK(r.collapseAt > lastClock);
		const RiftCache c = riftCache(g);
		CHECK(c.relicOdds >= lastRelic);
		lastWaves = r.waves;
		lastClock = r.collapseAt;
		lastRelic = c.relicOdds;
	}
	CHECK(lastWaves == 5);
	CHECK(riftCache(8).both);
	CHECK(riftCache(8).credits > riftCache(4).credits);
	CHECK_FALSE(riftCache(0).both);
}

TEST_CASE("past B the grades climb steeply: tougher daemons, richer pay, slower ratings")
{
	// daemon hull in a fresh run's first wave, against grade F's
	auto droneHp = [](int g) {
		World w = generate(3);
		w.rifts.clear();
		openRift(w, w.me().subnet, g, 8);
		RiftRun r = startRift(w);
		for (int i = 0; i < 300 && r.enemies.empty(); ++i) riftStep(r, RiftInput{});
		for (const RiftEnemy& e : r.enemies)
			if (e.kind == RiftFoe::Drone) return e.maxHp;
		return 0.f;
	};
	const float f = droneHp(0);
	REQUIRE(f > 0.f);
	CHECK(droneHp(4) / f == doctest::Approx(1.8f));
	CHECK(droneHp(5) / f == doctest::Approx(2.0f * 1.3f));
	CHECK(droneHp(8) / f == doctest::Approx(2.6f * 1.3f * 1.3f * 1.3f * 1.3f));
	// each grade past B adds more than the one before it did
	for (int g = 5; g < kRiftGrades; ++g) CHECK(droneHp(g) - droneHp(g - 1) > droneHp(g - 1) - droneHp(g - 2));
	// the pay keeps up: more shards a grade past B than below it
	CHECK(float(riftShardTotal(8)) / float(riftShardTotal(4)) > 3.f);
	CHECK(riftCache(8).credits > 2 * 250 * 6);	// over twice the straight 250 a grade above D
	// a strong rig no longer rates at the top: past B, power buys grades at a third of the rate
	World w = generate(1);
	Agent& me = w.me();
	me.chassis = kLeviathan;
	me.core = 4;
	me.mounts.assign(6, Mount{ Weapon::Icebreaker, 4 });
	me.modules.assign(5, Module{ ModuleKind::FirewallGen, 4 });
	refit(me);
	CHECK(riftPower(me) > 2.5f);
	CHECK(riftSkill(me) < kRiftGrades - 1);
	CHECK(riftSkill(me) >= 5);
}

TEST_CASE("a better rig rates higher, and the starting rig handles D rifts")
{
	World w = generate(1);
	Agent& me = w.me();
	CHECK(riftPower(me) == doctest::Approx(1.f).epsilon(0.05));
	CHECK(riftSkill(me) == 2);
	CHECK(std::string(riskName(2, riftSkill(me))) == "fair");
	CHECK(std::string(riskName(0, 2)) == "easy");
	CHECK(std::string(riskName(4, 2)) == "hard");
	CHECK(std::string(riskName(6, 2)) == "deadly");
	const int before = riftSkill(me);
	for (Mount& m : me.mounts) m.tier = 3;
	me.maxHull += 100;
	CHECK(riftPower(me) > 1.2f);
	CHECK(riftSkill(me) > before);
	// the war moves new rifts up even for a rig that stands still
	World late = generate(1);
	late.cycle = 300;
	CHECK(riftRating(late, late.me()) == riftSkill(late.me()) + 2);
}

namespace {

/// A rig of one mark with every mount and slot full (the setup of tools/balance/rift_ladder.cpp).
void fullRig(Agent& a, int chassis, int mark, bool maxed)
{
	if (maxed) {
		a.skills[size_t(Skill::Targeting)] = a.skills[size_t(Skill::Evasion)] = 5;
		a.relics = { Relic::PayloadAmp, Relic::GhostHandshake, Relic::FirewallSnap };
	}
	a.chassis = chassis;
	a.core = mark;
	const Weapon guns[] = { Weapon::Icebreaker, Weapon::FragPacket, Weapon::LogicBomb };
	const ModuleKind kinds[] = { ModuleKind::FirewallGen, ModuleKind::AutoPatcher, ModuleKind::Router, ModuleKind::PingRadar,
		ModuleKind::DataSiphon };
	a.mounts.clear();
	a.modules.clear();
	for (int i = 0; i < chassisSpec(chassis).mounts; ++i) a.mounts.push_back({ guns[i % 3], mark });
	for (int i = 0; i < chassisSpec(chassis).slots; ++i) a.modules.push_back({ kinds[i], mark });
	refit(a);
	a.hull = a.maxHull;
}

/// How many of 30 rifts of a grade that rig clears on autopilot.
int riftClears(int chassis, int mark, bool maxed, int grade)
{
	int clears = 0;
	for (uint64_t seed = 1; seed <= 30; ++seed) {
		World w = generate(seed);
		fullRig(w.me(), chassis, mark, maxed);
		w.rifts.clear();
		openRift(w, w.me().subnet, grade, 8, RiftKind::Standard);
		RiftRun r = startRift(w);
		autopilot(r);
		clears += r.outcome == RiftOutcome::Cleared;
	}
	return clears;
}

} // namespace

TEST_CASE("a rift costs a rig a quarter of its energy shortfall, and all of corruption's cut")
{
	World w = generate(1);
	Agent& me = w.me();
	CHECK(riftFireRate(me) == 1.f);	// the starting rig is fed
	fullRig(me, kLeviathan, 4, false);
	const float clean = fireRate(me);
	REQUIRE(clean < 0.7f);
	CHECK(riftFireRate(me) == doctest::Approx(1.f - 0.25f * (1.f - clean)));
	const float fed = riftFireRate(me);
	me.corruption = 0.5f;
	CHECK(fireRate(me) < clean);
	CHECK(riftFireRate(me) == doctest::Approx(fed - (clean - fireRate(me))));
	// a core the modules drain dry still fires in a rift
	me.corruption = 0.f;
	me.core = 1;
	CHECK(fireRate(me) == 0.f);
	CHECK(riftFireRate(me) == doctest::Approx(0.75f));
}

TEST_CASE("the big rigs on autopilot reach the grades they were built for")
{
	CHECK(riftClears(5, 3, false, 6) >= 14);			// a Mk III Arbiter, S
	CHECK(riftClears(kLeviathan, 4, false, 7) >= 9);	// a Mk IV Leviathan, SS
	const int top = riftClears(kLeviathan, 4, true, 8);	// the same, maxed, SSS: a long shot
	CHECK(top >= 4);
	CHECK(top <= 15);
}

TEST_CASE("new rifts open around the player's rating")
{
	int below = 0, near = 0, above = 0, n = 0;
	for (uint64_t seed = 1; seed <= 40; ++seed) {
		World w = generate(seed);
		for (int c = 0; c < 60; ++c) {
			const size_t before = w.rifts.size();
			std::vector<Rift> old = w.rifts;
			endTurn(w);
			if (w.ending != Ending::None) break;
			for (const Rift& r : w.rifts) {
				const bool fresh = std::none_of(old.begin(), old.end(), [&](const Rift& o) { return o.subnet == r.subnet; });
				if (!fresh) continue;
				const int d = r.grade - riftRating(w, w.me());
				(d < 0 ? below : d == 0 ? near : above) += 1;
				CHECK(d >= -2);
				CHECK(d <= 3);
				++n;
			}
			(void)before;
		}
	}
	MESSAGE("new rifts: ", below, " below the rating, ", near, " at it, ", above, " above");
	REQUIRE(n > 20);
	CHECK(near > 0);
	CHECK(above > 0);
	CHECK(below > 0);
}

TEST_CASE("a higher grade pays more shards and experience")
{
	auto run = [](int grade) {
		World w = generate(2);
		Agent& me = w.me();
		for (Mount& m : me.mounts) m.tier = 3;
		for (int k = 0; k < 4; ++k) me.modules.push_back({ ModuleKind(k % kModuleKinds), 3 });
		refit(me);
		me.core = 4;	// gear this heavy needs the power for it
		me.maxHull += 160;
		me.hull = me.maxHull;
		me.maxFirewall += 140;
		w.rifts.clear();
		openRift(w, me.subnet, grade, 8);
		RiftRun r = startRift(w);
		autopilot(r);
		return r;
	};
	const RiftRun low = run(0), high = run(5);
	REQUIRE(low.outcome == RiftOutcome::Cleared);
	REQUIRE(high.outcome == RiftOutcome::Cleared);
	CHECK(high.shardCredits > 2 * low.shardCredits);
}

TEST_CASE("version-9 saves load rifts by mark: I, II and III as F, D and B")
{
	World w = generate(1);
	w.rifts.clear();
	openRift(w, 1, 2, 8);
	openRift(w, 2, 3, 8);
	std::ostringstream out;
	detail::writeSaveVersion(w, out, 9);
	std::istringstream in(out.str());
	World back;
	std::string why;
	REQUIRE_MESSAGE(readSave(in, back, &why), why);
	REQUIRE(back.rifts.size() == 2);
	CHECK(back.rifts[0].grade == 2);	// D: Mk II and back
	CHECK(back.rifts[1].grade == 2);	// C has no mark: Mk II, read as D
	CHECK(w.rifts[1].grade == 3);		// the save leaves the world alone
}

TEST_CASE("the final boss carries 80% of the rift's shards and the cache")
{
	for (int grade = 0; grade < kRiftGrades; ++grade) {
		World w = generate(1);
		w.rifts.clear();
		openRift(w, w.me().subnet, grade, 8);
		RiftRun r = startRift(w);
		CHECK(r.shardTotal == riftShardTotal(grade));
		CHECK(r.bossKind == (grade >= 2 ? RiftFoe::Warden : RiftFoe::Sentinel));
		const int bosses = grade >= 8 ? 2 : 1;
		CHECK(std::abs(r.bossShare * bosses - int(0.8f * float(r.shardTotal))) <= bosses);
		CHECK(r.shardScale < 1.f);
	}
	// a won run: the hoard and the cache come in with the rest
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		World w = withRift(seed, 1);
		RiftRun r = startRift(w);
		autopilot(r);
		if (r.outcome != RiftOutcome::Cleared) continue;
		CHECK(r.won);
		CHECK(r.cacheTaken);
		CHECK(r.bossCredits == r.bossShare);
		CHECK(r.shardCredits >= int(0.8f * float(r.shardTotal)));
		CHECK(r.shardCredits <= r.shardTotal);
		return;
	}
	FAIL("no seed cleared a grade F rift");
}

TEST_CASE("winning pulls every shard in and stops the clock; leaving then keeps it all")
{
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		World w = withRift(seed, 2);
		RiftRun r = startRift(w);
		while (!r.won && !r.over()) riftStep(r, riftAutopilot(r));
		if (!r.won) continue;
		REQUIRE_FALSE(r.shards.empty());	// the hoard is still on its way
		// the rig stands still far from the hoard: the magnet still brings it all
		r.time = r.collapseAt + 5.f;	// past the clock: a won rift no longer collapses
		r.wonAt = r.time;
		for (int i = 0; i < 60 * 4 && !r.shards.empty(); ++i) riftStep(r, RiftInput{});
		CHECK(r.shards.empty());
		CHECK_FALSE(r.over());
		CHECK(r.cacheTaken);
		// leaving with Esc counts as the exit
		const float hull = r.hull;
		jackOutRift(r);
		CHECK(r.outcome == RiftOutcome::Cleared);
		CHECK(r.hull == hull);
		const int credits = w.me().credits;
		finishRift(w, r);
		CHECK(w.me().riftsCleared == 1);
		CHECK(w.me().credits >= credits + r.shardCredits);
		const RiftReport& rep = w.riftReport;
		CHECK(rep.pending);
		CHECK(rep.won);
		CHECK(rep.shardCredits == r.shardCredits);
		CHECK(rep.bossCredits == r.bossShare);
		CHECK_FALSE(rep.cache.empty());
		CHECK(rep.xp == riftXp(r.grade));	// what the subnet panel promised
		CHECK(riftXp(r.grade + 1) > riftXp(r.grade));
		CHECK(rep.kills[size_t(RiftFoe::Warden)] == 1);
		return;
	}
	FAIL("no seed won a grade D rift");
}

TEST_CASE("leaving before the boss falls leaves its share behind")
{
	World w = withRift(4, 1);
	RiftRun r = startRift(w);
	autopilot(r, 8.f);
	REQUIRE_FALSE(r.won);
	jackOutRift(r);
	finishRift(w, r);
	const RiftReport& rep = w.riftReport;
	CHECK(rep.pending);
	CHECK_FALSE(rep.won);
	CHECK(rep.bossCredits == 0);
	CHECK(rep.leftBehind >= int(0.8f * float(r.shardTotal)));
	CHECK(rep.cache.empty());
}

namespace {

World withCarrier(uint64_t seed, int grade)
{
	World w = generate(seed);
	w.rifts.clear();
	openRift(w, w.me().subnet, grade, 8, RiftKind::Carrier);
	return w;
}

const RiftEnemy* carrierOf(const RiftRun& r)
{
	for (const RiftEnemy& e : r.enemies)
		if (e.alive && e.kind == RiftFoe::Carrier) return &e;
	return nullptr;
}

} // namespace

TEST_CASE("a Carrier rift pays half the shards, all but a fifth on the Carrier")
{
	for (int g = 0; g < kRiftGrades; ++g) {
		CHECK(riftShardTotal(g, RiftKind::Carrier) == int(std::lround(kCarrierPay * float(riftShardTotal(g)))));
		CHECK(riftBossKind(g, RiftKind::Carrier) == RiftFoe::Carrier);
		CHECK(riftCores(g) == 2 + g / 2);
	}
	World w = withCarrier(2, 2);
	const RiftRun r = startRift(w);
	CHECK(r.kind == RiftKind::Carrier);
	CHECK(r.waves == riftWaves(2, RiftKind::Carrier));
	CHECK(r.bossKind == RiftFoe::Carrier);
	CHECK(r.bossShare == int(std::lround(kRiftBossShare * float(r.shardTotal))));
}

namespace {

/// A Carrier rift skipped to its last wave, the Carrier materialised; the rig cannot be hurt.
RiftRun carrierFight(World& w)
{
	RiftRun r = startRift(w);
	r.wave = r.waves - 1;	// skip the escort waves: the last wave is the Carrier's
	r.enemies.clear();
	r.waveDelay = 0.f;
	r.invulnerable = 1e9f;
	riftStep(r, RiftInput{});
	for (int i = 0; i < 70; ++i) riftStep(r, RiftInput{});	// it materialises
	return r;
}

} // namespace

TEST_CASE("the Carrier's two shield layers soak hits in turn, break, reboot and regrow")
{
	World w = withCarrier(5, 0);
	RiftRun r = carrierFight(w);
	REQUIRE(carrierOf(r));
	CHECK(carrierOf(r)->boss);
	// by id: launches grow r.enemies, so a reference into it would dangle
	const int id = carrierOf(r)->id;
	auto C = [&]() -> RiftEnemy& { return *std::find_if(r.enemies.begin(), r.enemies.end(), [&](const RiftEnemy& o) { return o.id == id; }); };
	CHECK(C().shield == C().maxShield);
	CHECK(C().maxShield[0] > C().maxShield[1]);
	const float hp = C().hp;
	RiftBullet b;
	b.damage = 50.f;
	b.life = 1.f;
	auto shoot = [&]() {
		b.pos = C().pos;
		r.bullets.push_back(b);
		riftStep(r, RiftInput{});
	};
	// a hit lands on the outer layer, not the inner one or the hull
	shoot();
	CHECK(C().hp == hp);
	CHECK(C().shield[0] == doctest::Approx(C().maxShield[0] - 50.f));
	CHECK(C().shield[1] == C().maxShield[1]);
	// break the outer layer: the inner one takes the next hit
	C().shield[0] = 1.f;
	shoot();
	CHECK(C().shield[0] == 0.f);
	CHECK(C().shieldDown[0] > 0.f);
	CHECK(std::any_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::ShieldBreak && ev.layer == 0; }));
	shoot();
	CHECK(C().hp == hp);
	CHECK(C().shield[1] == doctest::Approx(C().maxShield[1] - 50.f));
	// break the inner one: the hull is open
	C().shield[1] = 1.f;
	shoot();
	CHECK(C().shieldLayer() == -1);
	shoot();
	CHECK(C().hp < hp);
	// both reboot at kShieldReboot once their windows close
	for (int i = 0; i < int(kShieldDown * 60.f) + 2; ++i) riftStep(r, RiftInput{});
	for (int l = 0; l < kShieldLayers; ++l) CHECK(C().shield[size_t(l)] >= kShieldReboot * C().maxShield[size_t(l)]);
	// the Carrier falls: its drones drop dead, and the rift is won
	r.launches.push_back(C().pos);
	riftStep(r, RiftInput{});
	REQUIRE(std::any_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& o) { return o.alive && o.summoned; }));
	C().shield = {};
	C().shieldDown = { kShieldDown, kShieldDown };	// just broken: no regrowth this step
	C().hp = 1.f;
	b.damage = 50.f;
	shoot();
	riftStep(r, RiftInput{});
	CHECK_FALSE(std::any_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& o) { return o.alive && o.summoned; }));
	CHECK(r.killsBy[size_t(RiftFoe::Carrier)] == 1);
}

TEST_CASE("a standard rift's boss carries one shield layer: it soaks hits, breaks with no fury and reboots")
{
	World w = withRift(3, 2);
	RiftRun r = carrierFight(w);	// skipped to the last wave: the Warden boss and its escort
	const auto boss = std::find_if(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& o) { return o.alive && o.boss; });
	REQUIRE(boss != r.enemies.end());
	CHECK(boss->kind == RiftFoe::Warden);
	for (const RiftEnemy& o : r.enemies)
		if (!o.boss) CHECK_FALSE(o.shielded());
	const int id = boss->id;
	auto B = [&]() -> RiftEnemy& { return *std::find_if(r.enemies.begin(), r.enemies.end(), [&](const RiftEnemy& o) { return o.id == id; }); };
	CHECK(B().maxShield[0] == doctest::Approx(kBossShield * B().maxHp));
	CHECK(B().maxShield[1] == 0.f);
	CHECK(B().shield[0] == B().maxShield[0]);
	const float hp = B().hp;
	RiftBullet b;
	b.damage = 50.f;
	b.life = 1.f;
	auto shoot = [&]() {
		b.pos = B().pos;
		r.bullets.push_back(b);
		riftStep(r, RiftInput{});
	};
	r.events.clear();
	shoot();
	CHECK(B().hp == hp);
	CHECK(B().shield[0] == doctest::Approx(B().maxShield[0] - 50.f));
	CHECK(std::any_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::ShieldHit && ev.layer == 0; }));
	// break it: no fury, and the next hit lands on the hull
	B().shield[0] = 1.f;
	r.events.clear();
	shoot();
	CHECK(B().shieldLayer() == -1);
	CHECK(B().fury == 0);
	CHECK(std::any_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::ShieldBreak; }));
	CHECK_FALSE(std::any_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::Fury; }));
	shoot();
	CHECK(B().hp < hp);
	// it reboots once its window closes
	for (int i = 0; i < int(kShieldDown * 60.f) + 2; ++i) riftStep(r, RiftInput{});
	CHECK(B().shield[0] >= kShieldReboot * B().maxShield[0]);
}

TEST_CASE("the Carrier launches drones, then fires a ring, a shockwave and rockets, in turn")
{
	World w = withCarrier(7, 3);
	RiftRun r = carrierFight(w);
	REQUIRE(carrierOf(r));
	r.events.clear();
	std::vector<RiftEvent::Type> order;
	bool rocketsTurn = false;
	for (int i = 0; i < 60 * 20 && order.size() < 10; ++i) {
		const size_t before = r.events.size();
		riftStep(r, RiftInput{});
		for (size_t k = before; k < r.events.size(); ++k) {
			const RiftEvent::Type t = r.events[k].type;
			if (t == RiftEvent::Type::Launch || t == RiftEvent::Type::Radial || t == RiftEvent::Type::ShockCharge || t == RiftEvent::Type::Shock ||
				t == RiftEvent::Type::Rockets)
				order.push_back(t);
		}
		// a second after the rockets leave, they all head for the rig
		if (!rocketsTurn && !order.empty() && order.back() == RiftEvent::Type::Rockets) {
			for (int k = 0; k < 60; ++k) riftStep(r, RiftInput{});
			int rockets = 0;
			for (const RiftBullet& b : r.bullets)
				if (b.hostile && b.homing) {
					++rockets;
					CHECK(glm::dot(b.vel, r.pos - b.pos) > 0.f);
				}
			CHECK(rockets >= 4 + r.grade / 3);
			rocketsTurn = true;
		}
	}
	using T = RiftEvent::Type;
	const std::vector<T> want{ T::Launch, T::Radial, T::ShockCharge, T::Shock, T::Rockets, T::Launch };
	REQUIRE(order.size() >= want.size());
	CHECK(std::equal(want.begin(), want.end(), order.begin()));
	CHECK(rocketsTurn);
}

TEST_CASE("each broken shield layer raises the Carrier's fury: it hits back and attacks harder")
{
	World w = withCarrier(9, 2);
	RiftRun r = carrierFight(w);
	REQUIRE(carrierOf(r));
	const int id = carrierOf(r)->id;
	auto C = [&]() -> RiftEnemy& { return *std::find_if(r.enemies.begin(), r.enemies.end(), [&](const RiftEnemy& o) { return o.id == id; }); };
	CHECK(C().fury == 0);
	auto hostileShots = [&] {
		return int(std::count_if(r.bullets.begin(), r.bullets.end(), [](const RiftBullet& b) { return b.hostile && !b.homing && b.life > 0.f; }));
	};
	auto breakLayer = [&](int layer) {
		C().shield[size_t(layer)] = 1.f;
		for (int l = 0; l < layer; ++l) C().shield[size_t(l)] = 0.f;
		RiftBullet b;
		b.damage = 5.f;
		b.life = 1.f;
		b.pos = C().pos;
		r.bullets.push_back(b);
		r.events.clear();
		riftStep(r, RiftInput{});
	};
	// the first break: fury 1, a Fury event, and a ring of shots at once
	const int before = hostileShots();
	breakLayer(0);
	CHECK(C().fury == 1);
	CHECK(std::any_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::Fury && ev.layer == 1; }));
	riftStep(r, RiftInput{});
	CHECK(hostileShots() >= before + 8 + r.grade + 2);
	CHECK(C().cooldown <= 0.8f);
	// every break counts, up to kCarrierFury; past it the Carrier holds its fire
	breakLayer(1);
	CHECK(C().fury == 2);
	for (int k = 0; k < 4; ++k) breakLayer(0);
	CHECK(C().fury == kCarrierFury);
	CHECK(std::none_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::Fury; }));
	CHECK_FALSE(C().lashOut);

	// at full fury a shockwave comes in a pair, the second's gaps turned away from the first's
	C().move = CarrierMove::Shockwave;
	C().cooldown = 0.f;
	C().charge = 0.f;
	int shocks = 0;
	float firstGap = 0.f, secondGap = 0.f;
	for (int i = 0; i < 60 * 4 && shocks < 2; ++i) {
		r.events.clear();
		riftStep(r, RiftInput{});
		for (const RiftEvent& ev : r.events)
			if (ev.type == RiftEvent::Type::Shock) (shocks++ == 0 ? firstGap : secondGap) = r.shocks.back().gapAt;
	}
	CHECK(shocks == 2);
	CHECK(std::abs(std::remainder(secondGap - firstGap, 6.2832f / float(kShockGaps))) > 0.1f);
}

TEST_CASE("the Carrier's rockets swing round and strike the rig from behind and the sides")
{
	World w = withCarrier(5, 0);
	RiftRun r = carrierFight(w);
	REQUIRE(carrierOf(r));
	RiftEnemy& c = const_cast<RiftEnemy&>(*carrierOf(r));
	c.move = CarrierMove::Rockets;
	c.cooldown = c.charge = 0.f;
	// the rig sits still with its nose on the Carrier and its guns silent
	r.pos = c.pos + glm::vec2(-12.f, 0.f);
	r.vel = glm::vec2(0.f);
	int fired = 0, struck = 0, front = 0, behind = 0;
	for (int i = 0; i < 60 * 9; ++i) {
		RiftInput in;
		in.aim = carrierOf(r) ? carrierOf(r)->pos : r.pos + r.facing;
		std::vector<glm::vec2> near;
		for (const RiftBullet& b : r.bullets)
			if (b.hostile && b.homing && b.life > 0.f && glm::length(b.pos - r.pos) < 1.5f) near.push_back(b.pos);
		const glm::vec2 nose = r.facing, at = r.pos;
		const size_t seen = r.events.size();
		riftStep(r, in);
		for (size_t k = seen; k < r.events.size(); ++k)
			if (r.events[k].type == RiftEvent::Type::Rockets && fired == 0)
				for (const RiftBullet& b : r.bullets) fired += b.hostile && b.homing;
		for (const glm::vec2 p : near) {
			const bool gone = std::none_of(r.bullets.begin(), r.bullets.end(),
				[&](const RiftBullet& b) { return b.hostile && b.homing && b.life > 0.f && glm::length(b.pos - p) < 0.6f; });
			if (!gone) continue;
			++struck;
			const float cosine = glm::dot(glm::normalize(p - at), glm::normalize(nose));
			front += cosine > 0.7071f;		// the front quarter
			behind += cosine < 0.f;
		}
		if (fired > 0 && std::none_of(r.bullets.begin(), r.bullets.end(), [](const RiftBullet& b) { return b.hostile && b.homing && b.life > 0.f; }))
			break;
		c.move = CarrierMove::Launch;	// one wave of rockets only
	}
	REQUIRE(fired >= 4);
	CHECK(struck >= fired - 1);
	CHECK(front == 0);
	CHECK(behind * 2 >= struck);	// half or more from astern
}

TEST_CASE("a shockwave hits the rig once as it passes, and not beyond its reach; shots bring rockets down")
{
	World w = generate(4);
	w.rifts.clear();
	openRift(w, w.me().subnet, 0);
	RiftRun r = startRift(w);
	r.wave = r.waves;	// no daemons come
	r.enemies.clear();
	r.pos = { -8.f, 0.f };	// away from the exit, so the run goes on
	const float before = r.hull + r.firewall;
	r.shocks.push_back({ r.pos + glm::vec2(5.f, 0.f), 0.f, 20.f });
	r.shocks.push_back({ r.pos + glm::vec2(kShockReach + 2.f, 0.f), 0.f, 20.f });
	for (int i = 0; i < 120; ++i) riftStep(r, RiftInput{});
	CHECK(r.shocks.empty());
	CHECK(before - (r.hull + r.firewall) == doctest::Approx(20.f * r.takenMul));
	// a rocket in the path of the rig's bolt is gone, and so is the bolt
	RiftBullet rocket;
	rocket.pos = r.pos + glm::vec2(3.f, 0.f);
	rocket.hostile = rocket.homing = true;
	rocket.radius = 0.35f;
	rocket.life = 5.f;
	RiftBullet bolt;
	bolt.pos = rocket.pos;
	bolt.radius = 0.25f;
	bolt.life = 1.f;
	r.bullets = { rocket, bolt };
	riftStep(r, RiftInput{});
	CHECK(r.bullets.empty());
	CHECK(std::any_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::RocketDown; }));
}

TEST_CASE("a cache's relic and module each need a free slot in the rig")
{
	World w = generate(7);
	Agent& me = w.me();
	me.relics.clear();
	me.modules.clear();
	CHECK(cacheRelicFits(me));
	CHECK(cacheModuleFits(me));
	while (int(me.relics.size()) < kRelicSlots) me.relics.push_back(Relic(0));
	CHECK_FALSE(cacheRelicFits(me));
	CHECK(cacheModuleFits(me));
	while (int(me.modules.size()) < chassisSpec(me.chassis).slots) me.modules.push_back(Module{ ModuleKind(0), 1 });
	CHECK_FALSE(cacheModuleFits(me));
}

TEST_CASE("clearing a Carrier rift brings out carrier cores and no relic or module")
{
	for (uint64_t seed = 1; seed < 12; ++seed) {
		World w = withCarrier(seed, 1);
		const int relics = int(w.me().relics.size()), modules = int(w.me().modules.size());
		RiftRun r = startRift(w);
		autopilot(r);
		if (r.outcome != RiftOutcome::Cleared) continue;
		finishRift(w, r);
		CHECK(w.me().cores == riftCores(1));
		CHECK(int(w.me().relics.size()) == relics);
		CHECK(int(w.me().modules.size()) == modules);
		const RiftReport& rep = w.riftReport;
		CHECK(rep.kind == uint8_t(RiftKind::Carrier));
		CHECK(rep.cores == riftCores(1));
		CHECK(rep.keys == 0);
		CHECK(rep.cache.empty());
		CHECK(rep.kills[size_t(RiftFoe::Carrier)] == 1);
		CHECK(rep.shardCredits >= int(kRiftBossShare * float(riftShardTotal(1, RiftKind::Carrier))));
		CHECK(rep.shardCredits <= riftShardTotal(1, RiftKind::Carrier) + 5);	// rounding
		return;
	}
	FAIL("no seed cleared a grade E Carrier rift");
}

TEST_CASE("the autopilot handles Carrier rifts about as well as standard ones")
{
	int clears = 0;
	for (uint64_t seed = 1; seed <= 12; ++seed) {
		World w = withCarrier(seed, 0);
		RiftRun r = startRift(w);
		autopilot(r);
		clears += r.outcome == RiftOutcome::Cleared;
	}
	CHECK(clears >= 11);
}

TEST_CASE("Carrier rifts and cores survive a save")
{
	World w = withCarrier(3, 4);
	w.me().cores = 7;
	w.me().blueprints = 0b101;
	std::stringstream s;
	writeSave(w, s);
	World back;
	std::string why;
	REQUIRE_MESSAGE(readSave(s, back, &why), why);
	REQUIRE(back.rifts.size() == 1);
	CHECK(back.rifts[0].kind == RiftKind::Carrier);
	CHECK(back.rifts[0].grade == 4);
	CHECK(back.me().cores == 7);
	CHECK(back.me().blueprints == 0b101u);
}

TEST_CASE("a logic-bomb that goes off reports a blast where it burst; a plain bolt does not")
{
	World w = withRift(4, 2);
	RiftRun r = startRift(w);
	auto foe = [&]() { return std::find_if(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.active(); }); };
	for (int i = 0; i < 60 * 60 && foe() == r.enemies.end(); ++i) riftStep(r, RiftInput{});
	REQUIRE(foe() != r.enemies.end());
	auto blasts = [&]() { return std::count_if(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::Blast; }); };
	RiftBullet bolt;
	bolt.damage = 1.f;
	bolt.pos = foe()->pos;
	r.bullets.push_back(bolt);
	riftStep(r, RiftInput{});
	CHECK(blasts() == 0);
	RiftBullet bomb = bolt;
	bomb.splash = 3.f;
	bomb.weapon = Weapon::LogicBomb;
	bomb.pos = foe()->pos;
	r.bullets.push_back(bomb);
	riftStep(r, RiftInput{});
	REQUIRE(blasts() == 1);
	const auto ev = std::find_if(r.events.begin(), r.events.end(), [](const RiftEvent& e) { return e.type == RiftEvent::Type::Blast; });
	CHECK(glm::length(ev->pos - foe()->pos) < foe()->radius + bomb.radius + 1.f);
}

// ---------------------------------------------------------------------------
// the parts of the fight sorties share (flight.h)
// ---------------------------------------------------------------------------

namespace {

/// An open floor with a rig on it and nothing else.
RiftRun openFloor()
{
	RiftRun r;
	r.half = { 60.f, 40.f };
	r.hull = r.maxHull = 100.f;
	r.speed = 14.f;
	return r;
}

void fight(RiftRun& r, const RiftInput& in, float seconds)
{
	for (int i = 0; i < int(seconds * 60.f); ++i) {
		detail::stepRig(r, in);
		detail::stepDaemons(r);
		detail::stepShots(r);
	}
}

RiftBullet hostileShot(glm::vec2 pos, glm::vec2 vel, float damage = 10.f)
{
	RiftBullet b;
	b.pos = pos;
	b.vel = vel;
	b.damage = damage;
	b.life = 4.f;
	b.hostile = true;
	return b;
}

} // namespace

TEST_CASE("walls stop the rig and shots")
{
	RiftRun r = openFloor();
	r.walls.push_back({ { 5.f, -4.f }, { 8.f, 4.f } });
	RiftInput in;
	in.move = { 1.f, 0.f };
	fight(r, in, 2.f);
	CHECK(r.pos.x <= 5.f - detail::kRigRadius + 0.01f);
	CHECK(r.pos.x > 4.f);
	r.bullets.push_back(hostileShot({ 12.f, 0.f }, { -15.f, 0.f }));
	fight(r, {}, 2.f);
	CHECK(r.hull == 100.f);
	CHECK(r.bullets.empty());
	r.walls.clear();
	r.bullets.push_back(hostileShot({ 12.f, 0.f }, { -15.f, 0.f }));
	fight(r, {}, 2.f);
	CHECK(r.hull < 100.f);
}

TEST_CASE("daemons out of sight or behind a wall hold fire")
{
	const auto shotsFrom = [](float x, bool wall) {
		RiftRun r = openFloor();
		r.sight = 14.f;
		if (wall) r.walls.push_back({ { 4.f, -8.f }, { 6.f, 8.f } });
		detail::spawnDaemon(r, RiftFoe::Turret, { x, 0.f }, 0.f).vel = {};
		fight(r, {}, 3.f);
		return r.hull < 100.f || !r.bullets.empty();
	};
	CHECK_FALSE(shotsFrom(20.f, false));
	CHECK(shotsFrom(10.f, false));
	CHECK_FALSE(shotsFrom(10.f, true));
}

TEST_CASE("a lure draws daemons and shots")
{
	RiftRun r = openFloor();
	r.pos = { -20.f, 0.f };
	r.lure = FlightLure{ { 20.f, 0.f }, 2.f, 300.f };
	detail::spawnDaemon(r, RiftFoe::Drone, { 8.f, 0.f }, 0.f);
	detail::spawnDaemon(r, RiftFoe::Turret, { 12.f, 4.f }, 0.f).vel = {};
	fight(r, {}, 4.f);
	CHECK(r.lure->hull < 300.f - 8.f);
	CHECK(r.hull == 100.f);
	CHECK(r.killsBy[size_t(RiftFoe::Drone)] == 0);	// it burst on the lure: nobody's kill
	CHECK(detail::livingDaemons(r) == 1);
}

TEST_CASE("a flight without drops leaves no shards")
{
	for (const bool drops : { true, false }) {
		RiftRun r = openFloor();
		r.drops = drops;
		r.magnet = 0.f;
		detail::spawnDaemon(r, RiftFoe::Turret, { 6.f, 0.f }, 0.f).hp = 1.f;
		RiftBullet b = hostileShot({ 3.f, 0.f }, { 30.f, 0.f });
		b.hostile = false;
		r.bullets.push_back(b);
		fight(r, {}, 0.3f);
		CHECK(r.kills == 1);
		CHECK(r.shards.empty() == !drops);
	}
}

TEST_CASE("only hits past the firewall count as hull hits")
{
	RiftRun r = openFloor();
	r.firewall = r.maxFirewall = 100.f;
	r.bullets.push_back(hostileShot({ 1.f, 0.f }, { -15.f, 0.f }));
	fight(r, {}, 0.2f);
	CHECK(r.firewall < 100.f);
	CHECK(r.hullHits == 0);
	r.firewall = r.maxFirewall = 0.f;
	r.bullets.push_back(hostileShot({ 1.f, 0.f }, { -15.f, 0.f }));
	fight(r, {}, 0.2f);
	CHECK(r.hullHits == 1);
}

TEST_CASE("a Warden calls no drones past the flight's limit")
{
	RiftRun r = openFloor();
	r.pos = { -50.f, 0.f };
	r.hull = r.maxHull = 1e6f;
	r.maxDaemons = 2;
	detail::spawnDaemon(r, RiftFoe::Warden, { 50.f, 0.f }, 0.f);
	int most = 0;
	for (int i = 0; i < 30; ++i) {
		fight(r, {}, 1.f);
		most = std::max(most, detail::livingDaemons(r));
	}
	CHECK(most == 2);
}
