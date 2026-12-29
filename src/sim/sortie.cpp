#include "sim/sortie.h"
#include "sim/fitting.h"
#include "sim/flight.h"
#include "sim/internal.h"
#include "sim/salvage.h"
#include "sim/skills.h"
#include "sim/standing.h"

#include <algorithm>
#include <cmath>

namespace cr {

using detail::len;
using detail::norm;

namespace {

constexpr float kDaemonSight = 14.f;	///< as far as the rig uncovers: nothing shoots from the fog
constexpr float kPackDistance = 25.f;	///< packs come in at least this far from the rig
constexpr float kTowGap = 1.8f;			///< between the rig and the clusters behind it
constexpr float kFoundryRadius = 1.6f;	///< what shots and drones hit

/// Uncovers the cells round the rig.
void uncover(Sortie& s)
{
	const int reach = int(std::ceil(kFogReach / kSectorCell)), at = sectorCell(s.fight.pos);
	const int x = at % kSectorCols, y = at / kSectorCols;
	for (int ay = std::max(0, y - reach); ay <= std::min(kSectorRows - 1, y + reach); ++ay)
		for (int ax = std::max(0, x - reach); ax <= std::min(kSectorCols - 1, x + reach); ++ax) {
			const int cell = ay * kSectorCols + ax;
			if (len(cellCentre(cell) - s.fight.pos) <= kFogReach) s.seen[size_t(cell)] = 1;
		}
}

/// Where a pack comes in: on an edge, away from the rig.
glm::vec2 packEntry(Sortie& s)
{
	const glm::vec2 in = kSectorHalf - glm::vec2(2.f);
	Rng& rng = s.fight.rng;
	glm::vec2 best{ 0.f };
	float bestD = -1.f;
	for (int i = 0; i < 24; ++i) {
		const int edge = rng.below(4);
		const glm::vec2 p = edge < 2 ? glm::vec2(edge ? in.x : -in.x, rng.range(-in.y, in.y)) : glm::vec2(rng.range(-in.x, in.x), edge == 2 ? in.y : -in.y);
		const float d = len(p - s.fight.pos);
		if (d >= kPackDistance + 6.f) return p;		// room for the pack to spread
		if (d > bestD) { bestD = d; best = p; }
	}
	return best;
}

void sendPack(Sortie& s, bool later)
{
	const std::array<int, kRiftFoes> pack = packFor(s.alert, later, s.fight.grade, s.foundry.state == Foundry::State::Working);
	const glm::vec2 entry = packEntry(s);
	// side by side along the edge
	const bool upright = std::abs(entry.x) >= kSectorHalf.x - 2.5f;
	int placed = 0, living = detail::livingDaemons(s.fight);
	for (int k = kRiftFoes - 1; k >= 0; --k)	// the heavy ones first, should the floor be full
		for (int i = 0; i < pack[size_t(k)] && living < kFoesMax; ++i, ++placed, ++living) {
			const float off = (placed % 2 ? -1.f : 1.f) * float((placed + 1) / 2) * 2.f;
			const glm::vec2 p = entry + (upright ? glm::vec2(0.f, off) : glm::vec2(off, 0.f));
			detail::spawnDaemon(s.fight, RiftFoe(k), glm::clamp(p, -kSectorHalf + glm::vec2(1.f), kSectorHalf - glm::vec2(1.f)), 1.f);
		}
}

void raiseAlert(Sortie& s)
{
	s.alert = std::min(kAlertMax, s.alert + 1);
	s.events.push_back({ SortieEvent::Type::Alert, s.fight.pos });
	sendPack(s, false);
}

/// Four times a second, daemons a wall keeps from their target get a way round it.
void guideDaemons(Sortie& s)
{
	RiftRun& r = s.fight;
	if (int(r.time * 4.f) == int((r.time - kRiftStep) * 4.f)) return;
	const glm::vec2 target = r.lure ? r.lure->pos : r.pos;
	std::vector<int> d;
	for (RiftEnemy& e : r.enemies) {
		e.goal.reset();
		if (detail::clearLine(r.walls, e.pos, target)) continue;
		if (d.empty()) d = sectorDistances(r.walls, target);
		e.goal = downhill(d, e.pos);
	}
}

/// The foundry's work, and what the daemons did to it this step.
void stepFoundry(Sortie& s)
{
	if (!s.sector.foundry) return;
	RiftRun& r = s.fight;
	Foundry& f = s.foundry;
	const glm::vec2 at = *s.sector.foundry;
	const float d = len(r.pos - at);
	const auto stop = [&](Foundry::State state, SortieEvent::Type event) {
		f.state = state;
		r.lure.reset();
		s.events.push_back({ event, at });
	};
	if (f.state == Foundry::State::Idle && d <= kFoundryPad) {
		f.state = Foundry::State::Working;
		r.lure = FlightLure{ at, kFoundryRadius, f.hull };
		s.events.push_back({ SortieEvent::Type::FoundryStart, at });
		if (s.alert < kAlertMax) raiseAlert(s);
		else sendPack(s, true);
	} else if (f.state == Foundry::State::Working) {
		f.hull = std::max(0.f, r.lure->hull);
		if (d <= kFoundryReach) f.done += kRiftStep;
		if (f.hull <= 0.f) stop(Foundry::State::Lost, SortieEvent::Type::FoundryLost);
		else if (f.done >= kFoundryTime) stop(Foundry::State::Done, SortieEvent::Type::FoundryDone);
	}
}

void stepTow(Sortie& s, bool shaken)
{
	RiftRun& r = s.fight;
	std::vector<SortieCluster>& clusters = s.sector.clusters;
	for (SortieCluster& c : clusters) c.hookIn = std::max(0.f, c.hookIn - kRiftStep);
	if (shaken && !s.tow.empty()) {
		SortieCluster& c = clusters[size_t(s.tow.back())];
		c.state = SortieCluster::State::Floor;
		c.pos = r.pos;
		c.hookIn = kDropWait;
		s.tow.pop_back();
		s.events.push_back({ SortieEvent::Type::Drop, r.pos });
	}
	for (int i = 0; i < int(clusters.size()) && int(s.tow.size()) < kTowMax; ++i) {
		SortieCluster& c = clusters[size_t(i)];
		if (c.state != SortieCluster::State::Floor || c.hookIn > 0.f || len(c.pos - r.pos) > s.hook) continue;
		c.state = SortieCluster::State::Towed;
		s.tow.push_back(i);
		s.events.push_back({ SortieEvent::Type::Hook, c.pos });
	}
	// the tow trails behind the rig like a chain
	glm::vec2 lead = r.pos;
	for (const int i : s.tow) {
		SortieCluster& c = clusters[size_t(i)];
		const glm::vec2 back = c.pos - lead;
		if (len(back) > kTowGap) c.pos = lead + norm(back) * kTowGap;
		lead = c.pos;
	}
}

/// Loads the tow into the hold as far as it goes.
void bank(Sortie& s)
{
	bool any = false;
	for (size_t t = 0; t < s.tow.size();) {
		SortieCluster& c = s.sector.clusters[size_t(s.tow[t])];
		for (int k = 0; k < kSalvage; ++k) {
			const int n = std::min(c.units[size_t(k)], s.holdFree);
			c.units[size_t(k)] -= n;
			s.banked[size_t(k)] += n;
			if (!c.loose) s.bankedField[size_t(k)] += n;
			s.holdFree -= n;
			any = any || n > 0;
		}
		if (c.count() > 0) {
			++t;
			continue;
		}
		c.state = SortieCluster::State::Banked;
		s.tow.erase(s.tow.begin() + long(t));
	}
	if (any) s.events.push_back({ SortieEvent::Type::Bank, s.sector.gate });
}

} // namespace

int sortieReadyIn(const World& w, int subnet)
{
	const int at = w.subnets[size_t(subnet)].flownAt;
	return at < 0 ? 0 : std::max(0, at + kSortieRefill - w.cycle);
}

int sortieGrade(const World& w, int subnet)
{
	const Subnet& s = w.subnets[size_t(subnet)];
	const int front = int(std::lround(float(kFrontGrades) * detail::nearDeep(w, subnet)));
	return std::clamp(int(std::lround(s.infection * 4.f)) + s.dug + w.cycle / 150 + front, 0, 8);
}

bool canSortie(const World& w, std::string* why)
{
	const auto no = [&](const std::string& m) {
		if (why) *why = m;
		return false;
	};
	const Agent& me = w.me();
	if (!me.alive) return no("rig offline");
	if (me.travelling()) return no("in transit");
	if (me.downTurns > 0) return no("rig still patching up");
	if (w.pendingBattle >= 0 || w.countIn(me.subnet, AgentKind::Purger) > 0 || w.countIn(me.subnet, AgentKind::Pirate) > 0) return no("hostiles first");
	const Subnet& s = w.subnets[size_t(me.subnet)];
	if (s.quarantined) return no("quarantined");
	if (s.deep) return no("too deep to fly alone");
	if (const int n = sortieReadyIn(w, me.subnet); n > 0) return no("refilling: " + std::to_string(n) + (n == 1 ? " cycle" : " cycles"));
	return true;
}

Sortie startSortie(World& w)
{
	Agent& me = w.me();
	Sortie s;
	s.sector = makeSector(w, me.subnet);
	detail::leaveDock(w, me);

	RiftRun& r = s.fight;
	r.subnet = me.subnet;
	r.grade = sortieGrade(w, me.subnet);
	r.half = kSectorHalf;
	r.walls = s.sector.walls;
	r.sight = kDaemonSight;
	r.drops = false;
	r.maxDaemons = kFoesMax;
	r.pos = r.anchor = s.sector.gate;
	// a stream of its own, apart from the sector's
	r.rng = Rng(w.seed * 0x8CB92BA72F3D8DD7ull ^ (uint64_t(w.cycle) * 0x9E3779B97F4A7C15ull) ^ ((uint64_t(me.subnet) + 1) * 0x94D049BB133111EBull));
	detail::fitRig(r, w);
	for (const SortieCluster& c : s.sector.clusters)
		if (c.guarded) detail::spawnDaemon(r, RiftFoe::Turret, c.guard, 1.f);

	s.foundry.hull = kFoundryHull * detail::hitScale(r.grade) * (1.f + 0.5f * float(r.grade));
	s.baseSpeed = r.speed;
	s.hook = kHookReach + 0.8f * moduleStrength(me, ModuleKind::DataSiphon);
	s.holdFree = std::max(0, me.capacity - me.cargoUsed());
	s.seen.assign(size_t(kSectorCols * kSectorRows), 0);
	uncover(s);
	w.subnets[size_t(me.subnet)].flownAt = w.cycle;
	return s;
}

std::array<int, kRiftFoes> packFor(int alert, bool later, int grade, bool foundryWorks)
{
	// drones, turrets, sentinels, Wardens, Carriers
	constexpr std::array<int, kRiftFoes> packs[] = { {}, { 3, 0, 0, 0, 0 }, { 3, 0, 1, 0, 0 }, { 5, 0, 1, 0, 0 }, { 4, 0, 2, 0, 0 }, { 4, 0, 0, 1, 0 } };
	if (alert < 1 && !later) return {};
	std::array<int, kRiftFoes> pack = later ? packs[4] : packs[std::min(alert, kAlertMax)];
	pack[size_t(RiftFoe::Drone)] += grade;
	pack[size_t(RiftFoe::Sentinel)] += foundryWorks ? grade / 2 : grade > 0 ? grade + 1 : 0;
	return pack;
}

void sortieStep(Sortie& s, const RiftInput& in)
{
	if (s.over()) return;
	RiftRun& r = s.fight;
	r.speed = s.baseSpeed * (1.f - kTowDrag * float(s.tow.size()));
	const int hits = r.hullHits;
	detail::stepRig(r, in);

	if ((s.nextPack -= kRiftStep) <= 0.f) {
		if (s.alert < kAlertMax) raiseAlert(s);
		else sendPack(s, true);
		s.nextPack += s.alert < kAlertMax ? kAlertEvery : kPackEvery;
	}
	r.anchor = r.pos;
	guideDaemons(s);
	detail::stepDaemons(r);
	detail::stepShots(r);
	r.enemies.erase(std::remove_if(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return !e.alive; }), r.enemies.end());
	if (s.over()) return;

	uncover(s);
	stepFoundry(s);
	stepTow(s, r.hullHits > hits);
	const bool inGate = len(r.pos - s.sector.gate) < kGateRadius;
	if (!inGate) {
		s.leftGate = true;
		s.gateTime = 0.f;
		return;
	}
	bank(s);
	if (s.leftGate && (s.gateTime += kRiftStep) >= kGateHold) r.outcome = RiftOutcome::Cleared;
}

void sortieAdvance(Sortie& s, const RiftInput& in, float dt)
{
	s.fight.events.clear();
	s.events.clear();
	s.fight.carry += dt;
	while (s.fight.carry >= kRiftStep && !s.over()) {
		s.fight.carry -= kRiftStep;
		sortieStep(s, in);
	}
}

void jackOutSortie(Sortie& s)
{
	if (s.over()) return;
	s.tow.clear();
	jackOutRift(s.fight);
}

void finishSortie(World& w, Sortie& s)
{
	if (s.finished) return;
	jackOutSortie(s);	// still running: counts as jacking out
	s.finished = s.fight.finished = true;
	Agent& me = w.me();
	const RiftRun& r = s.fight;
	const std::string where = w.subnets[size_t(r.subnet)].name;
	w.sortieEnd.cycleDue = true;
	w.sortieEnd.subnet = r.subnet;

	SortieReport& rep = w.sortieReport;
	rep = SortieReport{};
	rep.pending = true;
	rep.subnet = r.subnet;
	rep.outcome = uint8_t(r.outcome);
	rep.seconds = r.time;
	rep.alert = s.alert;
	rep.kills = r.kills;
	rep.hullLost = std::max(0, int(std::lround(r.hullAtStart - r.hull)));
	for (const SortieCluster& c : s.sector.clusters) {
		rep.left += c.count();
		if (r.outcome == RiftOutcome::JackedOut && c.state == SortieCluster::State::Towed) rep.towLost += c.count();
	}
	if (r.outcome == RiftOutcome::Crashed)
		for (const int n : s.banked) rep.bankLost += n;
	detail::applyWear(w, r);
	rep.foundryLost = s.foundry.state == Foundry::State::Lost;
	rep.foundryDone = s.foundry.state == Foundry::State::Done;
	if (rep.foundryDone) {
		float& infection = w.subnets[size_t(r.subnet)].infection;
		const float before = infection;
		infection = std::max(0.f, infection - kFoundryCleans);
		rep.cleaned = int(std::lround(100.f * (before - infection)));
	}
	// the part leaves the sector with the rig, so a crash loses it
	w.sortieEnd.partDue = rep.foundryDone && r.outcome != RiftOutcome::Crashed;
	if (r.outcome == RiftOutcome::Crashed) {
		detail::retreat(w, me, "rogue daemons in the subnet");
		return;
	}

	me.hull = std::clamp(int(std::lround(r.hull)), 1, me.maxHull);
	rep.banked = s.banked;
	for (int k = 0; k < kSalvage; ++k) {
		me.salvage[size_t(k)] += s.banked[size_t(k)];
		rep.xp += s.banked[size_t(k)];
	}
	if (PacketField* f = fieldIn(w, r.subnet))
		for (int k = 0; k < kSalvage; ++k) f->units[size_t(k)] = std::max(0, f->units[size_t(k)] - s.bankedField[size_t(k)]);
	if (rep.xp > 0) detail::gainXp(w, me, XpSource::Trade, rep.xp);
	const std::string haul = rep.xp > 0 ? std::to_string(rep.xp) + (rep.xp == 1 ? " unit" : " units") + " of salvage in the hold." : std::string("nothing in the hold to show for it.");
	w.say(NewsKind::Player, (r.outcome == RiftOutcome::Cleared ? "You fly out of the sector at " : "You jack out of the sector at ") + where + ", " + haul);
}

int partHub(const World& w, int subnet)
{
	if (subnet < 0) return -1;
	std::vector<uint8_t> met(w.subnets.size(), 0);
	std::vector<int> ring{ subnet };
	met[size_t(subnet)] = 1;
	while (!ring.empty()) {
		int best = -1;
		std::vector<int> next;
		for (const int at : ring) {
			const Subnet& sub = w.subnets[size_t(at)];
			for (const int i : sub.servers) {
				const Server& s = w.servers[size_t(i)];
				if (!sub.quarantined && s.kind == ServerKind::Hub && s.project >= 0 && (best < 0 || i < best)) best = i;
			}
			for (const int l : sub.links) {
				if (met[size_t(l)]) continue;
				met[size_t(l)] = 1;
				next.push_back(l);
			}
		}
		if (best >= 0) return best;
		ring = std::move(next);
	}
	return -1;
}

bool usePart(World& w, PartUse use, std::string* why)
{
	const auto no = [&](const char* m) {
		if (why) *why = m;
		return false;
	};
	if (!w.sortieEnd.partDue) return no("no part to give out");
	Agent& me = w.me();
	if (use == PartUse::Hub) {
		const int hub = partHub(w, w.sortieEnd.subnet);
		if (hub < 0) return no("no hub has a project");
		Server& s = w.servers[size_t(hub)];
		s.progress += kPartUnits;
		s.playerFed += kPartUnits;
		detail::shiftStanding(w, w.subnets[size_t(w.sortieEnd.subnet)].owner, kPartStanding);
		w.say(NewsKind::Player, "You send the foundry's part to " + s.name + ": " + std::to_string(kPartUnits) + " units for its project.");
	} else {
		float* worst = nullptr;
		for (Mount& m : me.mounts)
			if (!worst || m.wear > *worst) worst = &m.wear;
		for (Module& m : me.modules)
			if (!worst || m.wear > *worst) worst = &m.wear;
		if (worst) *worst = 0.f;
		refit(me);
		me.hull = std::min(me.maxHull, me.hull + int(std::lround(kPartHull * float(me.maxHull))));
		w.say(NewsKind::Player, "You fit the foundry's part to your rig.");
	}
	w.sortieEnd.partDue = false;
	return true;
}

RiftInput sortieAutopilot(const Sortie& s, bool foundry)
{
	const RiftRun& r = s.fight;
	RiftInput in;
	in.aim = r.pos + r.facing;

	// where to: a cluster it has seen, else the nearest covered cell, else out
	int towed = 0;
	for (const int i : s.tow) towed += s.sector.clusters[size_t(i)].count();
	const bool leaving = s.alert >= kAlertMax || (s.alert == kAlertMax - 1 && r.hull < 0.7f * r.maxHull) || r.hull < 0.4f * r.maxHull || s.holdFree <= 0;
	glm::vec2 goal = s.sector.gate;
	const bool working = foundry && s.foundry.state == Foundry::State::Working && r.hull >= 0.4f * r.maxHull;
	bool home = leaving || int(s.tow.size()) >= kTowMax || (towed > 0 && towed >= s.holdFree);
	if (!home) {
		const std::vector<int> d = sectorDistances(r.walls, r.pos);
		int best = -1;
		for (const SortieCluster& c : s.sector.clusters) {
			const int cell = sectorCell(c.pos);
			if (c.state != SortieCluster::State::Floor || !s.seen[size_t(cell)] || d[size_t(cell)] < 0) continue;
			if (best < 0 || d[size_t(cell)] < best) { best = d[size_t(cell)]; goal = c.pos; }
		}
		if (best < 0)
			for (int cell = 0; cell < int(d.size()); ++cell) {
				if (s.seen[size_t(cell)] || d[size_t(cell)] < 0) continue;
				if (best < 0 || d[size_t(cell)] < best) { best = d[size_t(cell)]; goal = cellCentre(cell); }
			}
		home = best < 0;
	}
	// the foundry comes before the last trip out: with the floor empty, the hold spoken for or the alert on its way up
	if (foundry && s.sector.foundry) {
		const glm::vec2 pad = *s.sector.foundry;
		if (working) {
			goal = pad;
			home = false;
		} else if (s.foundry.state == Foundry::State::Idle && r.hull >= 0.6f * r.maxHull && (home || s.alert >= 2)) {
			home = false;
			goal = pad;
			if (!s.seen[size_t(sectorCell(pad))]) {
				const std::vector<int> d = sectorDistances(r.walls, r.pos);
				int best = -1;
				for (int cell = 0; cell < int(d.size()); ++cell) {
					if (s.seen[size_t(cell)] || d[size_t(cell)] < 0) continue;
					if (best < 0 || d[size_t(cell)] < best) { best = d[size_t(cell)]; goal = cellCentre(cell); }
				}
			}
		}
	}
	// the gate lets it out only once it has flown out of it: with no work to do, a hop towards the middle and back
	if (home && !s.leftGate) goal = s.sector.gate - norm(s.sector.gate) * (kGateRadius + 2.f);
	glm::vec2 move{ 0.f };
	if (!home || len(goal - r.pos) > 0.5f * kGateRadius) {
		const bool straight = len(goal - r.pos) < 2.f * kSectorCell && detail::clearLine(r.walls, r.pos, goal);
		move = norm((straight ? goal : downhill(sectorDistances(r.walls, goal), r.pos)) - r.pos);
	}

	// the nearest daemon in sight
	const RiftEnemy* target = nullptr;
	for (const RiftEnemy& e : r.enemies)
		if (e.active() && len(e.pos - r.pos) < kDaemonSight + 2.f && detail::clearLine(r.walls, r.pos, e.pos) &&
			(!target || len(e.pos - r.pos) < len(target->pos - r.pos)))
			target = &e;
	if (target) {
		const float d = len(target->pos - r.pos);
		in.aim = target->pos + target->vel * (d / 38.f);
		in.fire = in.bomb = true;
		const glm::vec2 away = norm(r.pos - target->pos);
		const glm::vec2 side = glm::vec2(-away.y, away.x) * (std::fmod(r.time, 6.f) < 3.f ? 0.6f : -0.6f);
		if (target->kind == RiftFoe::Drone) {
			if (d < 6.f) move += away;
		} else if (!home) {
			move = side + (d < 8.f ? away : d > 12.f ? -away * 0.7f : glm::vec2(0.f));	// shoot it down first
		} else {
			move += side;
		}
	}
	if (working && len(goal - r.pos) > 0.6f * kFoundryReach) move = norm(goal - r.pos);	// never out of its reach
	detail::dodge(r, move);
	in.move = len(move) > 1.f ? norm(move) : move;
	return in;
}

} // namespace cr
