#include "sim/rift.h"
#include "sim/fitting.h"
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
			if (w.news[i].kind == NewsKind::Ranger && s.find("rift") != std::string::npos) ++dived;
		}
		CHECK(w.rifts.size() <= 2);
		for (const Rift& r : w.rifts) {
			CHECK(r.cyclesLeft > 0);
			CHECK_FALSE(w.subnets[size_t(r.subnet)].deep);
		}
	}
	MESSAGE("opened " << opened << ", collapsed " << collapsed << ", AI dives " << dived);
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
		CHECK(rep.xp > 0);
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

TEST_CASE("the Carrier's shield soaks hits, breaks, reboots and regrows; its bay launches drones")
{
	World w = withCarrier(5, 0);
	RiftRun r = startRift(w);
	// skip the escort waves: the last wave is the Carrier's
	r.wave = r.waves - 1;
	r.enemies.clear();
	r.waveDelay = 0.f;
	riftStep(r, RiftInput{});
	const RiftEnemy* c = carrierOf(r);
	REQUIRE(c);
	CHECK(c->boss);
	CHECK(c->shield == c->maxShield);
	for (int i = 0; i < 120; ++i) riftStep(r, RiftInput{});	// it materialises
	// by id: launches grow r.enemies, so a reference into it would dangle
	const int id = carrierOf(r)->id;
	auto C = [&]() -> RiftEnemy& { return *std::find_if(r.enemies.begin(), r.enemies.end(), [&](const RiftEnemy& o) { return o.id == id; }); };
	const float hp = C().hp;
	// a hit lands on the shield, not the hull
	r.pos = C().pos + glm::vec2(4.f, 0.f);
	RiftBullet b;
	b.pos = C().pos;
	b.damage = 50.f;
	b.life = 1.f;
	b.pos = C().pos;
	r.bullets.push_back(b);
	riftStep(r, RiftInput{});
	CHECK(C().hp == hp);
	CHECK(C().shield == doctest::Approx(C().maxShield - 50.f));
	// break it: it stays down, then reboots at kShieldReboot
	C().shield = 1.f;
	b.pos = C().pos;
	r.bullets.push_back(b);
	riftStep(r, RiftInput{});
	CHECK(C().shield == 0.f);
	CHECK(C().shieldDown > 0.f);
	b.pos = C().pos;
	r.bullets.push_back(b);
	riftStep(r, RiftInput{});
	CHECK(C().hp < hp);
	for (int i = 0; i < int(kShieldDown * 60.f) + 2; ++i) riftStep(r, RiftInput{});
	CHECK(C().shield >= kShieldReboot * C().maxShield);
	// the bay launched drones meanwhile (riftStep keeps the events of every step)
	CHECK(std::any_of(r.events.begin(), r.events.end(), [](const RiftEvent& ev) { return ev.type == RiftEvent::Type::Launch; }));
	// the Carrier falls: its drones drop dead, and the rift is won
	r.launches.push_back(C().pos);
	riftStep(r, RiftInput{});
	REQUIRE(std::any_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& o) { return o.alive && o.summoned; }));
	C().shield = 0.f;
	C().shieldDown = kShieldDown;	// just broken: no regrowth this step
	C().hp = 1.f;
	b.pos = C().pos;
	r.bullets.push_back(b);
	for (int i = 0; i < 2; ++i) riftStep(r, RiftInput{});
	CHECK_FALSE(std::any_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& o) { return o.alive && o.summoned; }));
	CHECK(r.killsBy[size_t(RiftFoe::Carrier)] == 1);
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
