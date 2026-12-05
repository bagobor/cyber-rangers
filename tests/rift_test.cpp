#include "sim/rift.h"
#include "sim/fitting.h"

#include <doctest/doctest.h>

using namespace cr;

namespace {

/// A world with a rift of `tier` where the player is, the player undocked there.
World withRift(uint64_t seed, int tier)
{
	World w = generate(seed);
	w.rifts.clear();
	openRift(w, w.me().subnet, tier, 8);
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
		CHECK(w.news.back().text.find("You clear the rift") == 0);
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
