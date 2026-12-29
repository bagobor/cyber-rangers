#include "sim/sortie.h"
#include "sim/flight.h"
#include "sim/internal.h"
#include "sim/salvage.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <numeric>

using namespace cr;

namespace {

float dist(glm::vec2 a, glm::vec2 b) { return detail::len(a - b); }

bool open(const Subnet& s) { return !s.deep && !s.quarantined; }

/// The subnet's field holds these units, or is gone when they are none.
void setField(World& w, int subnet, int units)
{
	w.fields.erase(std::remove_if(w.fields.begin(), w.fields.end(), [&](const PacketField& f) { return f.subnet == subnet; }), w.fields.end());
	if (units > 0) w.fields.push_back({ subnet, { units, 0, 0, 0 }, -1 });
}

/// An open subnet as far from the Deep Subnet as any, or one next to it.
int farthest(const World& w, bool front = false)
{
	int best = -1;
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		if (!open(w.subnets[size_t(i)])) continue;
		const float a = detail::nearDeep(w, i), b = best < 0 ? 0.f : detail::nearDeep(w, best);
		if (best < 0 || (front ? a > b : a < b)) best = i;
	}
	return best;
}

int unitsOf(const std::vector<SortieCluster>& cs, bool loose)
{
	int n = 0;
	for (const SortieCluster& c : cs)
		if (c.loose == loose) n += c.count();
	return n;
}

struct Floors {
	struct Floor { size_t world; int subnet; Sector sector; };
	std::vector<World> worlds;
	std::vector<Floor> floors;
};

/// Seeds 1 to 40 and the sectors of their open subnets, made once for all the tests.
const Floors& allFloors()
{
	static const Floors all = [] {
		Floors a;
		for (uint64_t seed = 1; seed <= 40; ++seed) {
			a.worlds.push_back(generate(seed));
			const World& w = a.worlds.back();
			for (int i = 0; i < int(w.subnets.size()); ++i)
				if (open(w.subnets[size_t(i)])) a.floors.push_back({ a.worlds.size() - 1, i, makeSector(w, i) });
		}
		return a;
	}();
	return all;
}

/// Runs `f(world, subnet, sector)` over them.
template <class F> void eachSector(F f)
{
	const Floors& all = allFloors();
	for (const Floors::Floor& at : all.floors) f(all.worlds[at.world], at.subnet, at.sector);
}

/// The autopilot flies until the flight ends, `seconds` at most. It decides ten times a second:
/// every step is six times the work for the same flight.
void autopilotFlies(Sortie& s, bool foundry = false, int seconds = 300)
{
	RiftInput in;
	for (int i = 0; i < seconds * 60 && !s.over(); ++i) {
		if (i % 6 == 0) in = sortieAutopilot(s, foundry);
		sortieStep(s, in);
	}
}

bool same(const Sector& a, const Sector& b)
{
	if (a.gate != b.gate || a.clusters.size() != b.clusters.size() || a.walls.size() != b.walls.size() || a.foundry != b.foundry) return false;
	for (size_t i = 0; i < a.clusters.size(); ++i)
		if (a.clusters[i].pos != b.clusters[i].pos || a.clusters[i].units != b.clusters[i].units) return false;
	for (size_t i = 0; i < a.walls.size(); ++i)
		if (a.walls[i].lo != b.walls[i].lo || a.walls[i].hi != b.walls[i].hi) return false;
	return true;
}

} // namespace

// ---------------------------------------------------------------------------
// the sector
// ---------------------------------------------------------------------------

TEST_CASE("a sector replays from the seed, the subnet and the cycle")
{
	World w = generate(7);
	const int home = w.me().subnet;
	const uint64_t rng = w.rng.state();
	const Sector a = makeSector(w, home);
	CHECK(same(a, makeSector(w, home)));
	CHECK(w.rng.state() == rng);
	++w.cycle;
	CHECK_FALSE(same(a, makeSector(w, home)));
}

TEST_CASE("the floor holds the field up to 20 units, and at least 12")
{
	World w = generate(7);
	const int home = farthest(w);
	w.subnets[size_t(home)].infection = 0.f;
	const auto floor = [&](int field) {
		setField(w, home, field);
		const Sector s = makeSector(w, home);
		return std::pair(unitsOf(s.clusters, false), unitsOf(s.clusters, true));
	};
	CHECK(floor(40) == std::pair(20, 0));
	CHECK(floor(12) == std::pair(12, 0));
	CHECK(floor(5) == std::pair(5, 7));
	CHECK(floor(0) == std::pair(0, 12));
	CHECK(fieldIn(w, home) == nullptr);
	// two more a grade, from the field only
	w.subnets[size_t(home)].infection = 0.75f;
	CHECK(floor(60) == std::pair(26, 0));
	CHECK(floor(0) == std::pair(0, 12));
}

TEST_CASE("a sector's field clusters hold only what the field holds")
{
	World w = generate(7);
	const int home = w.me().subnet;
	setField(w, home, 1);
	fieldIn(w, home)->units = { 3, 0, 20, 7 };
	SalvageArray sum{};
	for (const SortieCluster& c : makeSector(w, home).clusters)
		for (int k = 0; k < kSalvage; ++k) sum[size_t(k)] += c.units[size_t(k)];
	CHECK(sum[0] <= 3);
	CHECK(sum[1] == 0);
	CHECK(sum[2] <= 20);
	CHECK(sum[3] <= 7);
}

TEST_CASE("clusters hold 4 to 6 units")
{
	World w = generate(7);
	const int home = w.me().subnet;
	for (const int field : { 12, 13, 14, 15, 19, 20, 40 }) {
		setField(w, home, field);
		for (const SortieCluster& c : makeSector(w, home).clusters) {
			CHECK(c.count() >= 4);
			CHECK(c.count() <= 6);
		}
	}
	setField(w, home, 3);
	int ofField = 0;
	for (const SortieCluster& c : makeSector(w, home).clusters)
		if (!c.loose) {
			++ofField;
			CHECK(c.count() == 3);
		}
	CHECK(ofField == 1);
}

TEST_CASE("clusters lie at least 30 units from the gate")
{
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		World w = generate(seed);
		setField(w, w.me().subnet, 20);
		const Sector s = makeSector(w, w.me().subnet);
		for (const SortieCluster& c : s.clusters) CHECK(glm::length(c.pos - s.gate) >= 30.f);
	}
}

TEST_CASE("loose salvage is as common next to the Deep Subnet as anywhere")
{
	SalvageArray sum{};
	for (uint64_t seed = 1; seed <= 40; ++seed) {
		World w = generate(seed);
		const int front = w.subnets[size_t(w.deepSubnet)].links.front();
		setField(w, front, 0);
		for (const SortieCluster& c : makeSector(w, front).clusters)
			for (int k = 0; k < kSalvage; ++k) sum[size_t(k)] += c.units[size_t(k)];
	}
	CHECK(sum[size_t(Salvage::HeaderScrap)] > sum[size_t(Salvage::GhostFrames)] * 5);
}

TEST_CASE("walls never cut anything off")
{
	int walls = 0, sectors = 0;
	bool reached = true, clear = true;
	eachSector([&](const World&, int, const Sector& s) {
		const std::vector<int> d = sectorDistances(s.walls, s.gate);
		const auto check = [&](glm::vec2 p, float room) {
			reached = reached && d[size_t(sectorCell(p))] >= 0;
			clear = clear && !detail::inWall(s.walls, p, room);
		};
		check(s.gate, kGateRadius);
		for (const SortieCluster& c : s.clusters) {
			check(c.pos, 2.f);
			if (c.guarded) check(c.guard, 1.f);
		}
		for (const SortieLandmark& l : s.landmarks) check(l.pos, 2.f);
		if (s.foundry) check(*s.foundry, 3.f);
		walls += int(s.walls.size());
		++sectors;
	});
	CHECK(reached);
	CHECK(clear);
	CHECK(float(walls) / float(sectors) > 11.f);	// few get dropped
}

TEST_CASE("everything on the floor keeps its distance")
{
	bool ok = true;
	eachSector([&](const World&, int, const Sector& s) {
		for (size_t i = 0; i < s.clusters.size(); ++i) {
			ok = ok && dist(s.clusters[i].pos, s.gate) >= 30.f;
			for (size_t k = 0; k < i; ++k) ok = ok && dist(s.clusters[i].pos, s.clusters[k].pos) >= 8.f;
		}
	});
	CHECK(ok);
}

TEST_CASE("each server has a landmark, and half the clusters a guard, more in higher grades")
{
	bool marks = true, guards = true;
	eachSector([&](const World& w, int i, const Sector& s) {
		marks = marks && s.landmarks.size() == w.subnets[size_t(i)].servers.size();
		const auto n = std::count_if(s.clusters.begin(), s.clusters.end(), [](const SortieCluster& c) { return c.guarded; });
		guards = guards && size_t(n) == std::min(s.clusters.size(), s.clusters.size() / 2 + size_t(sortieGrade(w, i) / 2));
	});
	CHECK(marks);
	CHECK(guards);
}

TEST_CASE("only Iron-Nodes subnets have a foundry")
{
	bool right = true, far = true;
	eachSector([&](const World& w, int i, const Sector& s) {
		right = right && s.foundry.has_value() == (w.subnets[size_t(i)].owner == Faction::IronNodes);
		if (s.foundry) far = far && dist(*s.foundry, s.gate) >= 60.f;
	});
	CHECK(right);
	CHECK(far);
}

TEST_CASE("going downhill leads round a wall")
{
	const std::vector<FlightWall> walls{ { { -2.f, -20.f }, { 2.f, 20.f } } };
	const glm::vec2 to{ 10.f, 0.f };
	const std::vector<int> d = sectorDistances(walls, to);
	glm::vec2 p{ -10.f, 0.f };
	for (int i = 0; i < 60 && dist(p, to) > 3.f; ++i) {
		p = downhill(d, p);
		CHECK_FALSE(detail::inWall(walls, p, 0.6f));
	}
	CHECK(dist(p, to) <= 3.f);
}

// ---------------------------------------------------------------------------
// entry, towing and the gate
// ---------------------------------------------------------------------------

namespace {

/// The player undocked in an open subnet with a field of `units` and no hostiles.
World ready(int units = 24)
{
	World w = generate(7);
	Agent& me = w.me();
	for (int i = 0; i < int(w.subnets.size()); ++i)
		if (open(w.subnets[size_t(i)]) && w.subnets[size_t(i)].owner != Faction::IronNodes) {
			me.subnet = i;
			break;
		}
	for (Agent& a : w.agents)
		if (a.subnet == me.subnet && a.hostileToCoalition()) a.alive = false;
	me.docked = me.destination = -1;
	w.pendingBattle = -1;
	setField(w, me.subnet, units);
	return w;
}

/// A sortie on an empty floor: no walls, no daemons, the gate at the origin.
Sortie quiet(World& w)
{
	Sortie s = startSortie(w);
	s.sector.walls.clear();
	s.fight.walls.clear();
	s.fight.enemies.clear();
	s.sector.gate = s.fight.pos = { 0.f, 0.f };
	for (size_t i = 0; i < s.sector.clusters.size(); ++i) s.sector.clusters[i].pos = { 40.f, -30.f + 8.f * float(i) };
	return s;
}

void fly(Sortie& s, float seconds, const RiftInput& in = {})
{
	for (int i = 0; i < int(std::lround(seconds * 60.f)); ++i) sortieStep(s, in);
}

/// Puts the rig on each of the first `n` clusters in turn.
void hook(Sortie& s, int n)
{
	for (int i = 0; i < n; ++i) {
		s.fight.pos = s.sector.clusters[size_t(i)].pos;
		fly(s, 1.f / 60.f);
	}
}

void hitRig(Sortie& s, float damage)
{
	RiftBullet b;
	b.pos = s.fight.pos;
	b.damage = damage;
	b.life = 1.f;
	b.hostile = true;
	s.fight.invulnerable = 0.f;
	s.fight.bullets.push_back(b);
	fly(s, 1.f / 60.f);
}

int total(const SalvageArray& a) { return a[0] + a[1] + a[2] + a[3]; }

} // namespace

TEST_CASE("canSortie explains why not")
{
	const World base = ready();
	const int at = base.me().subnet;
	const auto why = [&](auto change) {
		World w = base;
		change(w);
		std::string s;
		return canSortie(w, &s) ? std::string("yes") : s;
	};
	CHECK(why([](World&) {}) == "yes");
	CHECK(why([](World& w) { w.me().alive = false; }) == "rig offline");
	CHECK(why([](World& w) { w.me().destination = 0; }) == "in transit");
	CHECK(why([](World& w) { w.me().downTurns = 1; }) == "rig still patching up");
	CHECK(why([&](World& w) {
		for (Agent& a : w.agents)
			if (a.kind == AgentKind::Pirate) { a.alive = true; a.subnet = at; a.destination = -1; break; }
	}) == "hostiles first");
	CHECK(why([&](World& w) { w.subnets[size_t(at)].quarantined = true; }) == "quarantined");
	CHECK(why([&](World& w) { w.subnets[size_t(at)].deep = true; }) == "too deep to fly alone");
	CHECK(why([&](World& w) { w.cycle = 20; w.subnets[size_t(at)].flownAt = 17; }) == "refilling: 5 cycles");
	CHECK(why([&](World& w) { w.cycle = 20; w.subnets[size_t(at)].flownAt = 13; }) == "refilling: 1 cycle");
	CHECK(why([&](World& w) { w.cycle = 20; w.subnets[size_t(at)].flownAt = 12; }) == "yes");
}

TEST_CASE("a docked rig leaves the dock to fly")
{
	World w = generate(7);
	REQUIRE(w.me().docked >= 0);
	for (Agent& a : w.agents)
		if (a.subnet == w.me().subnet && a.hostileToCoalition()) a.alive = false;
	const int server = w.me().docked;
	w.snapshots.clear();
	REQUIRE(canSortie(w));
	const uint64_t rng = w.rng.state();
	const Sortie s = startSortie(w);
	CHECK(w.me().docked == -1);
	REQUIRE(w.snapshots.size() == 1);
	CHECK(w.snapshots[0].server == server);
	CHECK(w.rng.state() == rng);
	CHECK(s.fight.pos == s.sector.gate);
	CHECK(w.subnets[size_t(w.me().subnet)].flownAt == w.cycle);
	CHECK_FALSE(canSortie(w));
}

TEST_CASE("the sector's grade comes from the place")
{
	World w = ready();
	const int at = farthest(w);
	w.subnets[size_t(at)].infection = 0.5f;
	w.subnets[size_t(at)].dug = 1;
	w.cycle = 300;
	CHECK(sortieGrade(w, at) == 5);
	for (Mount& m : w.me().mounts) m.tier = 4;
	w.me().maxHull *= 4;
	CHECK(sortieGrade(w, at) == 5);
	w.cycle = 3000;
	CHECK(sortieGrade(w, at) == 8);
}

TEST_CASE("a sector next to the Deep Subnet is three grades harder than one far away")
{
	for (uint64_t seed = 1; seed <= 10; ++seed) {
		World w = generate(seed);
		w.cycle = 0;
		const int rim = farthest(w), front = farthest(w, true);
		REQUIRE(detail::nearDeep(w, rim) < detail::nearDeep(w, front));
		for (const int i : { rim, front }) {
			w.subnets[size_t(i)].infection = 0.f;
			w.subnets[size_t(i)].dug = 0;
		}
		CHECK(sortieGrade(w, rim) == 0);
		CHECK(sortieGrade(w, front) == 3);
	}
}

TEST_CASE("turrets guard their clusters from the start")
{
	World w = ready();
	const Sortie s = startSortie(w);
	const auto guards = std::count_if(s.sector.clusters.begin(), s.sector.clusters.end(), [](const SortieCluster& c) { return c.guarded; });
	CHECK(guards > 0);
	CHECK(detail::livingDaemons(s.fight) == guards);
}

TEST_CASE("flying over a cluster hooks it, three at most")
{
	World w = ready();
	Sortie s = quiet(w);
	REQUIRE(s.sector.clusters.size() >= 4);
	hook(s, 4);
	CHECK(s.tow == std::vector<int>{ 0, 1, 2 });
	CHECK(s.sector.clusters[0].state == SortieCluster::State::Towed);
	CHECK(s.sector.clusters[3].state == SortieCluster::State::Floor);
}

TEST_CASE("each cluster in tow slows the rig by 12%")
{
	World w = ready();
	Sortie s = quiet(w);
	hook(s, 3);
	fly(s, 1.f / 60.f);
	CHECK(s.fight.speed == doctest::Approx(s.baseSpeed * 0.64f));
}

TEST_CASE("a hull hit shakes the last cluster loose")
{
	World w = ready();
	Sortie s = quiet(w);
	hook(s, 2);
	s.fight.firewall = s.fight.maxFirewall = 50.f;
	hitRig(s, 5.f);
	CHECK(s.tow.size() == 2);	// the firewall took it
	s.fight.firewall = s.fight.maxFirewall = 0.f;
	hitRig(s, 5.f);
	REQUIRE(s.tow == std::vector<int>{ 0 });
	const SortieCluster& c = s.sector.clusters[1];
	CHECK(c.state == SortieCluster::State::Floor);
	CHECK(dist(c.pos, s.fight.pos) < 0.5f);
	// it cannot be hooked again for a second
	fly(s, 0.9f);
	CHECK(s.tow.size() == 1);
	fly(s, 0.2f);
	CHECK(s.tow.size() == 2);
}

TEST_CASE("the gate banks what is in tow")
{
	World w = ready();
	Sortie s = quiet(w);
	s.holdFree = 100;
	hook(s, 2);
	const int units = s.sector.clusters[0].count() + s.sector.clusters[1].count();
	s.fight.pos = s.sector.gate;
	fly(s, 1.f / 60.f);
	CHECK(s.tow.empty());
	CHECK(total(s.banked) == units);
	CHECK(total(s.bankedField) == units);
	CHECK(s.holdFree == 100 - units);
	CHECK(s.sector.clusters[0].state == SortieCluster::State::Banked);
}

TEST_CASE("a hold with room for part of a cluster takes that part")
{
	World w = ready();
	Sortie s = quiet(w);
	s.holdFree = 3;
	s.sector.clusters[0].units = { 5, 0, 0, 0 };
	hook(s, 1);
	s.fight.pos = s.sector.gate;
	fly(s, 1.f / 60.f);
	CHECK(total(s.banked) == 3);
	CHECK(s.holdFree == 0);
	REQUIRE(s.tow.size() == 1);
	CHECK(s.sector.clusters[0].count() == 2);
}

TEST_CASE("loose salvage banks apart from the field's")
{
	World w = ready(0);
	Sortie s = quiet(w);
	s.holdFree = 100;
	hook(s, 1);
	s.fight.pos = s.sector.gate;
	fly(s, 1.f / 60.f);
	CHECK(total(s.banked) > 0);
	CHECK(total(s.bankedField) == 0);
}

TEST_CASE("the gate does not let the rig out before it has left once")
{
	World w = ready();
	Sortie s = quiet(w);
	fly(s, 5.f);
	CHECK_FALSE(s.over());
}

TEST_CASE("1.5 seconds in the gate ends the flight")
{
	World w = ready();
	Sortie s = quiet(w);
	s.fight.pos = { 0.f, 20.f };
	fly(s, 0.1f);
	s.fight.pos = s.sector.gate;
	fly(s, 1.3f);
	CHECK_FALSE(s.over());
	s.fight.pos = { 0.f, 20.f };	// stepping out starts the count again
	fly(s, 0.1f);
	s.fight.pos = s.sector.gate;
	fly(s, 1.3f);
	CHECK_FALSE(s.over());
	fly(s, 0.3f);
	CHECK(s.fight.outcome == RiftOutcome::Cleared);
}

TEST_CASE("jacking out drops the tow and costs a tenth of the hull")
{
	World w = ready();
	Sortie s = quiet(w);
	hook(s, 2);
	const float hull = s.fight.hull;
	jackOutSortie(s);
	CHECK(s.fight.outcome == RiftOutcome::JackedOut);
	CHECK(s.tow.empty());
	CHECK(total(s.banked) == 0);
	CHECK(s.fight.hull == doctest::Approx(hull - s.fight.maxHull * 0.1f));
}

TEST_CASE("a Data Siphon reaches further")
{
	World w = ready();
	w.me().modules.clear();
	World v = w;
	Module m;
	m.kind = ModuleKind::DataSiphon;
	m.tier = 1;
	v.me().modules.push_back(m);
	Sortie a = quiet(w), b = quiet(v);
	CHECK(a.hook == kHookReach);
	CHECK(b.hook > a.hook);
	for (Sortie* s : { &a, &b }) {
		s->fight.pos = s->sector.clusters[0].pos + glm::vec2(kHookReach + 0.2f, 0.f);
		fly(*s, 1.f / 60.f);
	}
	CHECK(a.tow.empty());
	CHECK(b.tow.size() == 1);
}

TEST_CASE("the rig uncovers the floor round it")
{
	World w = ready();
	Sortie s = quiet(w);
	fly(s, 1.f / 60.f);
	CHECK(s.seen[size_t(sectorCell({ 12.f, 0.f }))]);
	CHECK_FALSE(s.seen[size_t(sectorCell({ 20.f, 0.f }))]);
	s.fight.pos = { 20.f, 0.f };
	fly(s, 1.f / 60.f);
	CHECK(s.seen[size_t(sectorCell({ 20.f, 0.f }))]);
	CHECK(s.seen[size_t(sectorCell({ -10.f, 0.f }))]);	// and it stays so
}

// ---------------------------------------------------------------------------
// the alert and its packs
// ---------------------------------------------------------------------------

namespace {

/// Flies on with a rig nothing can crash.
void endure(Sortie& s, float seconds)
{
	for (int i = 0; i < int(std::lround(seconds * 60.f)); ++i) {
		s.fight.hull = s.fight.maxHull = 1e6f;
		sortieStep(s, {});
	}
}

} // namespace

TEST_CASE("the alert climbs every 30 seconds up to 5")
{
	World w = ready();
	Sortie s = quiet(w);
	endure(s, 29.9f);
	CHECK(s.alert == 0);
	CHECK(s.fight.enemies.empty());
	endure(s, 0.2f);
	CHECK(s.alert == 1);
	CHECK(detail::livingDaemons(s.fight) == 3);
	for (const RiftEnemy& e : s.fight.enemies) CHECK(dist(e.pos, s.fight.pos) >= 25.f);
	endure(s, 119.7f);
	CHECK(s.alert == 4);
	endure(s, 0.3f);
	CHECK(s.alert == 5);
	endure(s, 150.f);
	CHECK(s.alert == 5);
}

TEST_CASE("packs match the alert")
{
	using A = std::array<int, kRiftFoes>;	// drones, turrets, sentinels, Wardens, Carriers
	CHECK(packFor(1, false) == A{ 3, 0, 0, 0, 0 });
	CHECK(packFor(2, false) == A{ 3, 0, 1, 0, 0 });
	CHECK(packFor(3, false) == A{ 5, 0, 1, 0, 0 });
	CHECK(packFor(4, false) == A{ 4, 0, 2, 0, 0 });
	CHECK(packFor(5, false) == A{ 4, 0, 0, 1, 0 });
	CHECK(packFor(5, true) == A{ 4, 0, 2, 0, 0 });
	// past grade 0 a sentinel more, then a drone and a sentinel a grade
	CHECK(packFor(1, false, 1) == A{ 4, 0, 2, 0, 0 });
	CHECK(packFor(2, false, 5) == A{ 8, 0, 7, 0, 0 });
	CHECK(packFor(5, true, 4) == A{ 8, 0, 7, 0, 0 });
	CHECK(packFor(0, false, 4) == A{});
}

TEST_CASE("after alert 5 a pack comes every 20 seconds")
{
	World w = ready();
	Sortie s = quiet(w);
	endure(s, 150.1f);
	REQUIRE(s.alert == 5);
	s.fight.enemies.clear();
	endure(s, 19.7f);
	CHECK(detail::livingDaemons(s.fight) == 0);
	endure(s, 0.3f);
	CHECK(detail::livingDaemons(s.fight) == 6);
	s.fight.enemies.clear();
	endure(s, 19.7f);
	CHECK(detail::livingDaemons(s.fight) == 0);
	endure(s, 0.3f);
	CHECK(detail::livingDaemons(s.fight) == 6);
}

TEST_CASE("ten idle minutes never hold more than 24 daemons")
{
	World w = ready();
	Sortie s = startSortie(w);
	int most = 0;
	for (int i = 0; i < 600; ++i) {
		s.fight.guns.clear();
		endure(s, 1.f);
		most = std::max(most, detail::livingDaemons(s.fight));
		REQUIRE(s.fight.enemies.size() <= size_t(kFoesMax));
	}
	CHECK(most == kFoesMax);
}

TEST_CASE("a daemon behind a wall finds its way round")
{
	World w = ready();
	Sortie s = quiet(w);
	s.sector.walls = s.fight.walls = { { { 10.f, -20.f }, { 13.f, 20.f } } };
	s.fight.guns.clear();
	detail::spawnDaemon(s.fight, RiftFoe::Drone, { 24.f, 0.f }, 0.f);
	fly(s, 15.f);
	CHECK(s.fight.sinceHit < 15.f);
	CHECK(detail::livingDaemons(s.fight) == 0);	// it burst on the rig
}

TEST_CASE("a higher grade brings tougher daemons")
{
	const auto droneHull = [](int cycle) {
		World w = ready();
		w.cycle = cycle;
		w.subnets[size_t(w.me().subnet)].infection = 0.f;
		Sortie s = quiet(w);
		endure(s, 30.1f);
		REQUIRE_FALSE(s.fight.enemies.empty());
		return s.fight.enemies[0].maxHp;
	};
	CHECK(droneHull(750) > droneHull(0));
}

TEST_CASE("the screen sees the events of its whole frame")
{
	World w = ready();
	Sortie s = quiet(w);
	s.fight.pos = s.sector.clusters[0].pos;
	sortieAdvance(s, {}, 0.05f);
	REQUIRE(s.events.size() == 1);
	CHECK(s.events[0].type == SortieEvent::Type::Hook);
	sortieAdvance(s, {}, 0.05f);
	CHECK(s.events.empty());
}

// ---------------------------------------------------------------------------
// what the flight changes
// ---------------------------------------------------------------------------

namespace {

int fieldUnits(const World& w)
{
	const PacketField* f = fieldIn(w, w.me().subnet);
	return f ? f->total() : -1;
}

void bankSome(Sortie& s, int units, bool loose = false)
{
	s.banked[0] += units;
	if (!loose) s.bankedField[0] += units;
}

void end(World& w, Sortie& s, RiftOutcome how)
{
	s.fight.outcome = how;
	if (how == RiftOutcome::Crashed) s.fight.hull = 0.f;
	finishSortie(w, s);
}

} // namespace

TEST_CASE("banked salvage moves from the field to the hold")
{
	World w = ready(40);
	w.me().salvage = {};
	const int xp = w.me().xp;
	const uint64_t rng = w.rng.state();
	Sortie s = quiet(w);
	bankSome(s, 10);
	s.fight.hull -= 12.f;
	const size_t news = w.news.size();
	end(w, s, RiftOutcome::Cleared);
	CHECK(fieldUnits(w) == 30);
	CHECK(w.me().salvage[0] == 10);
	CHECK(w.me().xp == xp + 10);
	CHECK(w.me().hull == int(std::lround(s.fight.hull)));
	CHECK(w.rng.state() == rng);
	CHECK(w.news.size() == news + 1);
	CHECK(w.sortieEnd.cycleDue);
	CHECK(w.sortieReport.pending);
	CHECK(w.sortieReport.banked[0] == 10);
	CHECK(w.sortieReport.xp == 10);
	CHECK(w.sortieReport.hullLost == 12);
	finishSortie(w, s);	// once
	CHECK(w.me().salvage[0] == 10);
	endTurn(w);
	CHECK_FALSE(w.sortieEnd.cycleDue);
}

TEST_CASE("loose salvage never reaches the field")
{
	World w = ready(0);
	w.me().salvage = {};
	Sortie s = quiet(w);
	bankSome(s, 2, true);
	end(w, s, RiftOutcome::Cleared);
	CHECK(fieldIn(w, w.me().subnet) == nullptr);
	CHECK(w.me().salvage[0] == 2);
}

TEST_CASE("a crash after banking keeps the field whole")
{
	World w = ready(40);
	const int xp = w.me().xp, at = w.me().subnet;
	w.me().salvage = {};
	Sortie s = quiet(w);
	bankSome(s, 10);
	end(w, s, RiftOutcome::Crashed);
	REQUIRE(fieldIn(w, at));
	CHECK(fieldIn(w, at)->total() == 40);
	CHECK(total(w.me().salvage) == 0);
	CHECK(w.me().xp <= xp);
	CHECK(w.sortieEnd.cycleDue);
	CHECK(total(w.sortieReport.banked) == 0);
	CHECK(w.me().hull > 0);
}

TEST_CASE("a subnet refills 8 cycles after any ending")
{
	for (const RiftOutcome how : { RiftOutcome::Cleared, RiftOutcome::JackedOut, RiftOutcome::Crashed }) {
		World w = ready();
		const int at = w.me().subnet;
		Sortie s = quiet(w);
		end(w, s, how);
		CHECK(sortieReadyIn(w, at) == 8);
		w.cycle += 7;
		CHECK(sortieReadyIn(w, at) == 1);
		w.cycle += 1;
		CHECK(sortieReadyIn(w, at) == 0);
	}
}

TEST_CASE("leaving a flight that still runs counts as jacking out")
{
	World w = ready();
	Sortie s = quiet(w);
	hook(s, 2);
	bankSome(s, 3);
	finishSortie(w, s);
	CHECK(s.fight.outcome == RiftOutcome::JackedOut);
	CHECK(w.sortieReport.left > 0);
	CHECK(total(w.sortieReport.banked) == 3);	// what the gate took stays in the hold
}

// ---------------------------------------------------------------------------
// the autopilot
// ---------------------------------------------------------------------------

namespace {

/// A new pilot over a clean subnet far from the front, with a field: grade 0.
Sortie flown(uint64_t seed)
{
	World w = generate(seed);
	Agent& me = w.me();
	me.subnet = farthest(w);
	me.docked = -1;
	w.subnets[size_t(me.subnet)].infection = 0.f;
	setField(w, me.subnet, 24);
	Sortie s = startSortie(w);
	REQUIRE(s.fight.grade == 0);
	autopilotFlies(s);
	return s;
}

} // namespace

TEST_CASE("the same seed replays the same sortie")
{
	const Sortie a = flown(3), b = flown(3);
	CHECK(a.fight.pos == b.fight.pos);
	CHECK(a.fight.hull == b.fight.hull);
	CHECK(a.fight.time == b.fight.time);
	CHECK(a.banked == b.banked);
	CHECK(a.fight.kills == b.fight.kills);
}

TEST_CASE("the autopilot banks salvage and leaves")
{
	int good = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		const Sortie s = flown(seed);
		CAPTURE(seed);
		CAPTURE(s.fight.time);
		CAPTURE(s.alert);
		CAPTURE(s.fight.hull);
		CHECK(s.over());
		const bool ok = s.fight.outcome == RiftOutcome::Cleared && total(s.banked) > 0;
		good += ok;
		if (!ok) MESSAGE("seed ", seed, " outcome ", int(s.fight.outcome), " banked ", total(s.banked), " time ", s.fight.time);
	}
	CHECK(good >= 16);
}

// ---------------------------------------------------------------------------
// Iron-Nodes: the foundry
// ---------------------------------------------------------------------------

namespace {

constexpr glm::vec2 kPad{ -30.f, 20.f };
using FState = Foundry::State;

/// A quiet floor in an Iron-Nodes subnet, the foundry at kPad.
Sortie foundryFloor(World& w)
{
	w = ready();
	w.subnets[size_t(w.me().subnet)].owner = Faction::IronNodes;
	Sortie s = quiet(w);
	s.sector.foundry = kPad;
	return s;
}

/// Flies `seconds` with every daemon swept away as it comes.
void flySafe(Sortie& s, float seconds)
{
	for (int i = 0; i < int(std::lround(seconds * 60.f)); ++i) {
		s.fight.enemies.clear();
		s.fight.bullets.clear();
		sortieStep(s, {});
	}
}

void startFoundry(Sortie& s)
{
	s.fight.pos = kPad;
	flySafe(s, 1.f / 60.f);
	REQUIRE(s.foundry.state == FState::Working);
}

/// The world after a flight that finished the foundry.
World withPart()
{
	World w;
	Sortie s = foundryFloor(w);
	startFoundry(s);
	flySafe(s, kFoundryTime + 0.1f);
	end(w, s, RiftOutcome::Cleared);
	REQUIRE(w.sortieEnd.partDue);
	return w;
}

} // namespace

TEST_CASE("docking at the pad starts the foundry and raises the alert")
{
	World w;
	Sortie s = foundryFloor(w);
	s.fight.pos = kPad + glm::vec2(kFoundryPad + 0.5f, 0.f);
	fly(s, 1.f / 60.f);
	CHECK(s.foundry.state == FState::Idle);
	CHECK(s.alert == 0);
	s.fight.pos = kPad;
	s.events.clear();
	fly(s, 1.f / 60.f);
	CHECK(s.foundry.state == FState::Working);
	CHECK(s.alert == 1);
	CHECK(s.fight.enemies.size() == 3);
	CHECK(std::any_of(s.events.begin(), s.events.end(), [](const SortieEvent& e) { return e.type == SortieEvent::Type::FoundryStart; }));
	fly(s, 1.f / 60.f);
	CHECK(s.alert == 1);	// once

	World w2;
	Sortie top = foundryFloor(w2);
	top.alert = kAlertMax;
	top.fight.pos = kPad;
	fly(top, 1.f / 60.f);
	CHECK(top.foundry.state == FState::Working);
	CHECK(top.alert == kAlertMax);
	CHECK(top.fight.enemies.size() == 6);
}

TEST_CASE("the foundry works only with the rig within 12 units")
{
	World w;
	Sortie s = foundryFloor(w);
	startFoundry(s);
	s.fight.pos = kPad + glm::vec2(kFoundryReach - 0.5f, 0.f);
	flySafe(s, 5.f);
	const float done = s.foundry.done;
	CHECK(done == doctest::Approx(5.f).epsilon(0.02));
	s.fight.pos = kPad + glm::vec2(kFoundryReach + 0.5f, 0.f);
	flySafe(s, 10.f);
	CHECK(s.foundry.done == done);
	CHECK(s.foundry.state == FState::Working);
	s.fight.pos = kPad;
	flySafe(s, kFoundryTime - 5.f - 0.5f);
	CHECK(s.foundry.state == FState::Working);
	flySafe(s, 1.f);
	CHECK(s.foundry.state == FState::Done);
}

TEST_CASE("packs go for the working foundry")
{
	World w;
	Sortie s = foundryFloor(w);
	CHECK_FALSE(s.fight.lure.has_value());
	startFoundry(s);
	REQUIRE(s.fight.lure.has_value());
	CHECK(s.fight.lure->pos == kPad);
	// a drone between the two flies at the foundry
	s.fight.pos = kPad + glm::vec2(11.f, 0.f);
	s.fight.enemies.clear();
	detail::spawnDaemon(s.fight, RiftFoe::Drone, kPad + glm::vec2(7.f, 0.f), 0.f);
	const float hull = s.foundry.hull;
	const float rig = s.fight.hull;
	fly(s, 4.f);
	CHECK(s.foundry.hull < hull);
	CHECK(s.fight.hull == rig);
	s.fight.pos = kPad;
	flySafe(s, kFoundryTime);
	CHECK(s.foundry.state == FState::Done);
	CHECK_FALSE(s.fight.lure.has_value());
}

TEST_CASE("packs bring fewer sentinels while the foundry works")
{
	const auto sentinels = [](bool working) {
		World w;
		Sortie s = foundryFloor(w);
		s.fight.grade = 3;
		s.fight.guns.clear();
		if (working) startFoundry(s);
		s.fight.enemies.clear();
		s.alert = 0;
		s.nextPack = s.fight.time;
		endure(s, 0.1f);
		REQUIRE(s.alert == 1);
		return std::count_if(s.fight.enemies.begin(), s.fight.enemies.end(), [](const RiftEnemy& e) { return e.kind == RiftFoe::Sentinel; });
	};
	CHECK(sentinels(false) == 4);
	CHECK(sentinels(true) == 1);
}

TEST_CASE("the foundry's hull grows with the grade")
{
	World w = ready();
	w.me().subnet = farthest(w);
	Subnet& sub = w.subnets[size_t(w.me().subnet)];
	sub.infection = 0.5f;
	sub.owner = Faction::IronNodes;
	const Sortie s = startSortie(w);
	REQUIRE(s.fight.grade == 2);
	CHECK(s.foundry.hull == doctest::Approx(kFoundryHull * detail::hitScale(2) * 2.f));
	CHECK(s.foundry.hull > kFoundryHull);
}

TEST_CASE("a fallen foundry is gone for the flight")
{
	World w;
	Sortie s = foundryFloor(w);
	Subnet& sub = w.subnets[size_t(w.me().subnet)];
	sub.infection = 0.3f;
	startFoundry(s);
	s.fight.lure->hull = 0.f;
	flySafe(s, 1.f / 60.f);
	CHECK(s.foundry.state == FState::Lost);
	CHECK_FALSE(s.fight.lure.has_value());
	flySafe(s, 1.f);	// still on the pad
	CHECK(s.foundry.state == FState::Lost);
	end(w, s, RiftOutcome::Cleared);
	CHECK_FALSE(w.sortieEnd.partDue);
	CHECK(w.sortieReport.foundryLost);
	CHECK_FALSE(w.sortieReport.foundryDone);
	CHECK(sub.infection == 0.3f);
}

TEST_CASE("a finished foundry lowers infection by 5 points")
{
	for (const RiftOutcome how : { RiftOutcome::Cleared, RiftOutcome::JackedOut, RiftOutcome::Crashed })
		for (const float before : { 0.30f, 0.03f }) {
			World w;
			Sortie s = foundryFloor(w);
			const int at = w.me().subnet;
			w.subnets[size_t(at)].infection = before;
			startFoundry(s);
			flySafe(s, kFoundryTime + 0.1f);
			REQUIRE(s.foundry.state == FState::Done);
			end(w, s, how);
			CHECK(w.subnets[size_t(at)].infection == doctest::Approx(std::max(0.f, before - 0.05f)));
			CHECK(w.sortieReport.foundryDone);
			CHECK(w.sortieReport.cleaned == (before > 0.1f ? 5 : 3));
			CHECK(w.sortieEnd.partDue == (how != RiftOutcome::Crashed));
		}
}

TEST_CASE("a foundry left at work gives nothing")
{
	World w;
	Sortie s = foundryFloor(w);
	w.subnets[size_t(w.me().subnet)].infection = 0.3f;
	const int at = w.me().subnet;
	startFoundry(s);
	flySafe(s, 20.f);
	end(w, s, RiftOutcome::JackedOut);
	CHECK_FALSE(w.sortieEnd.partDue);
	CHECK_FALSE(w.sortieReport.foundryDone);
	CHECK(w.subnets[size_t(at)].infection == 0.3f);
}

TEST_CASE("the part feeds the nearest hub's project as the player's")
{
	World w = withPart();
	const int from = w.sortieEnd.subnet, hub = partHub(w, from);
	REQUIRE(hub >= 0);
	REQUIRE(w.servers[size_t(hub)].kind == ServerKind::Hub);
	// no hub with a project is closer
	std::vector<int> hops(w.subnets.size(), -1), queue{ from };
	hops[size_t(from)] = 0;
	for (size_t i = 0; i < queue.size(); ++i)
		for (const int l : w.subnets[size_t(queue[i])].links)
			if (hops[size_t(l)] < 0) { hops[size_t(l)] = hops[size_t(queue[i])] + 1; queue.push_back(l); }
	const int far = hops[size_t(w.servers[size_t(hub)].subnet)];
	for (int i = 0; i < int(w.servers.size()); ++i) {
		const Server& s = w.servers[size_t(i)];
		if (s.kind != ServerKind::Hub || s.project < 0 || w.subnets[size_t(s.subnet)].quarantined || i == hub) continue;
		const int d = hops[size_t(s.subnet)];
		CHECK((d < 0 || d > far || (d == far && i > hub)));
	}
	const int progress = w.servers[size_t(hub)].progress, fed = w.servers[size_t(hub)].playerFed;
	const int standing = w.standing[size_t(Faction::IronNodes)];
	CHECK(usePart(w, PartUse::Hub));
	CHECK(w.servers[size_t(hub)].progress == progress + 12);
	CHECK(w.servers[size_t(hub)].playerFed == fed + 12);
	CHECK(w.standing[size_t(Faction::IronNodes)] == standing + 3);
	CHECK_FALSE(w.sortieEnd.partDue);
	CHECK_FALSE(usePart(w, PartUse::Hub));	// once
	CHECK(w.servers[size_t(hub)].progress == progress + 12);
}

TEST_CASE("a hub the Purgers hold gets no part")
{
	World w = withPart();
	const int hub = partHub(w, w.sortieEnd.subnet);
	REQUIRE(hub >= 0);
	w.subnets[size_t(w.servers[size_t(hub)].subnet)].quarantined = true;
	CHECK(partHub(w, w.sortieEnd.subnet) != hub);
}

TEST_CASE("without a hub project the part fits the rig only")
{
	World w = withPart();
	for (Server& s : w.servers) s.project = -1;
	CHECK(partHub(w, w.sortieEnd.subnet) == -1);
	std::string why;
	CHECK_FALSE(usePart(w, PartUse::Hub, &why));
	CHECK_FALSE(why.empty());
	CHECK(w.sortieEnd.partDue);
	CHECK(usePart(w, PartUse::Rig));
	CHECK_FALSE(w.sortieEnd.partDue);
}

TEST_CASE("the part renews the most worn mount or module")
{
	World w = withPart();
	Agent& me = w.me();
	me.mounts.resize(2);
	me.modules.resize(1);
	me.mounts[0].wear = 0.2f;
	me.mounts[1].wear = 0.6f;
	me.modules[0].wear = 0.4f;
	me.hull = me.maxHull / 2;
	const int hull = me.hull;
	World other = w;
	CHECK(usePart(w, PartUse::Rig));
	CHECK(me.mounts[1].wear == 0.f);
	CHECK(me.mounts[0].wear == 0.2f);
	CHECK(me.modules[0].wear == 0.4f);
	CHECK(me.hull == hull + int(std::lround(0.25f * float(me.maxHull))));

	Agent& rig = other.me();
	rig.modules[0].wear = 1.f;
	rig.hull = rig.maxHull - 1;
	CHECK(usePart(other, PartUse::Rig));
	CHECK(rig.modules[0].wear == 0.f);
	CHECK(rig.mounts[1].wear == 0.6f);
	CHECK(rig.hull == rig.maxHull);
}

TEST_CASE("the autopilot runs the foundry when asked")
{
	int done = 0, out = 0;
	for (uint64_t seed = 1; seed <= 12; ++seed) {
		World w = generate(seed);
		Agent& me = w.me();
		me.subnet = farthest(w);
		me.docked = -1;
		w.subnets[size_t(me.subnet)].infection = 0.f;
		w.subnets[size_t(me.subnet)].owner = Faction::IronNodes;
		setField(w, me.subnet, 24);
		Sortie s = startSortie(w);
		autopilotFlies(s, true);
		CHECK(s.over());
		CHECK(s.foundry.state != FState::Idle);
		done += s.foundry.state == FState::Done;
		out += s.fight.outcome == RiftOutcome::Cleared;
	}
	MESSAGE("foundries finished ", done, ", out by the gate ", out, " of 12");
	CHECK(done >= 10);
	CHECK(out >= 10);
}

TEST_CASE("the autopilot leaves the gate first when it wants to go home at the start")
{
	for (const bool full : { true, false })
		for (uint64_t seed = 1; seed <= 3; ++seed) {
			World w = generate(seed);
			Agent& me = w.me();
			for (int i = 0; i < int(w.subnets.size()); ++i)
				if (open(w.subnets[size_t(i)])) me.subnet = i;
			me.docked = -1;
			w.subnets[size_t(me.subnet)].infection = 0.f;
			setField(w, me.subnet, 20);
			if (full) me.salvage[0] = me.capacity - me.cargoUsed();
			else me.hull = me.maxHull * 35 / 100;
			Sortie s = startSortie(w);
			autopilotFlies(s, false, 30);
			CAPTURE(full);
			CAPTURE(seed);
			CHECK(s.fight.outcome == RiftOutcome::Cleared);
		}
}

TEST_CASE("a part fitted to the rig works at once")
{
	World w = generate(1);
	Agent& me = w.me();
	me.modules.clear();
	Module gen;
	gen.kind = ModuleKind::FirewallGen;
	me.modules.push_back(gen);
	refit(me);
	const int fresh = me.maxFirewall;
	me.modules[0].wear = 0.9f;
	refit(me);
	REQUIRE(me.maxFirewall < fresh);
	w.sortieEnd = { true, true, me.subnet };
	CHECK(usePart(w, PartUse::Rig));
	CHECK(me.maxFirewall == fresh);
}

TEST_CASE("the report says what a jack out and a crash lost")
{
	World w = generate(3);
	Agent& me = w.me();
	for (int i = 0; i < int(w.subnets.size()); ++i)
		if (open(w.subnets[size_t(i)])) me.subnet = i;
	me.docked = -1;
	setField(w, me.subnet, 20);
	const Sortie start = startSortie(w);

	World out = w;
	Sortie s = start;
	finishSortie(out, s);
	CHECK(s.fight.finished);	// the screen plays a crash once
	CHECK(out.sortieReport.towLost == 0);

	out = w;
	s = start;
	s.tow = { 0 };
	s.sector.clusters[0].state = SortieCluster::State::Towed;
	jackOutSortie(s);
	finishSortie(out, s);
	CHECK(out.sortieReport.towLost == start.sector.clusters[0].count());

	out = w;
	s = start;
	s.banked = s.bankedField = s.sector.clusters[0].units;
	s.sector.clusters[0].units = {};
	s.fight.outcome = RiftOutcome::Crashed;
	finishSortie(out, s);
	CHECK(out.sortieReport.bankLost == start.sector.clusters[0].count());
}
