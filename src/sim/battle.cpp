// Turn-based combat inside a subnet (battle.h).

#include "sim/battle.h"
#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/salvage.h"
#include "sim/skills.h"
#include "sim/strain.h"
#include "sim/internal.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

constexpr int kPerColumn = 6;
constexpr float kSpacing = 3.f;

/// Places `n` units in columns of kPerColumn around x, the first column at
/// x and the next ones `step` further out.
glm::vec2 formation(int k, int n, float x, float step, float y0 = 0.f)
{
	const int col = k / kPerColumn;
	const int inCol = std::min(kPerColumn, n - col * kPerColumn);
	const int row = k % kPerColumn;
	return { x + step * float(col), y0 + (float(row) - float(inCol - 1) * 0.5f) * kSpacing };
}

Combatant fromAgent(const Agent& a, BattleSide side)
{
	Combatant c;
	c.name = a.kind == AgentKind::Player ? "You" : a.name;
	c.agent = a.id;
	c.kind = a.kind;
	c.side = side;
	if (a.kind == AgentKind::Purger) {
		c.strain = a.strain;
		if (purgerMark(a) > 1) c.name += std::string(" ") + tierName(purgerMark(a));	// dug in (strain.h)
	}
	c.chassis = a.chassis;
	c.hull = a.hull;
	c.maxHull = a.maxHull;
	c.firewall = c.maxFirewall = a.maxFirewall;
	c.speed = a.speed;
	c.evasion = a.evasion;
	c.mounts = a.mounts;
	c.modules = a.modules;
	c.corruption = a.corruption;
	c.turn = turnRate(a);
	c.wearMul = wearFactor(a);
	if (a.core > 0) {
		const CoreSpec& core = coreSpec(a.core);
		c.charge = std::max(1, core.output - moduleDraw(a));	// modules first; 0 would mean no core at all
		c.energy = c.maxEnergy = core.store;
	}
	if (a.kind == AgentKind::Wingman) c.temper = temper(a);
	if (a.chassis >= 0) {
		const RigBonus bonus = rigBonus(a);
		c.accuracy = bonus.accuracy;
		c.targeting = bonus.targeting;
		c.chargeMul = bonus.targeting;	// the same systems share
		c.damage = bonus.damage;
		c.patchPerRound = bonus.patchPerRound;
		c.snap = bonus.firewallSnap;
	}
	return c;
}

/// A Botnet Command drone: tougher and better armed with the skill.
Combatant drone(int n, int skill)
{
	Combatant c;
	c.name = "Botnet drone " + std::to_string(n);
	c.agent = -1;
	c.kind = AgentKind::Ranger;
	c.side = BattleSide::Coalition;
	c.botnet = true;
	c.turn = 2.f;
	c.hull = c.maxHull = 24 + 4 * skill;
	c.firewall = c.maxFirewall = skill;
	c.speed = 3.2f;
	c.evasion = 0.08f;
	c.mounts = { { Weapon::Icebreaker, skill >= 4 ? 2 : 1 } };
	return c;
}

Combatant daemon(int n)
{
	Combatant c;
	c.name = "Daemon " + std::to_string(n);
	c.agent = -1;
	c.kind = AgentKind::Ranger;
	c.side = BattleSide::Coalition;
	c.hull = c.maxHull = 45;
	c.firewall = c.maxFirewall = 10;
	c.speed = 2.6f;
	c.turn = 1.3f;
	c.evasion = 0.05f;
	c.mounts = { { Weapon::Icebreaker } };
	return c;
}

/// The angle between a heading and a direction, 0..pi (0 with either of no length).
float offNose(glm::vec2 heading, glm::vec2 dir)
{
	const float hl = glm::length(heading), dl = glm::length(dir);
	if (hl < 1e-4f || dl < 1e-4f) return 0.f;
	return std::acos(std::clamp(glm::dot(heading, dir) / (hl * dl), -1.f, 1.f));
}

} // namespace

glm::vec2 turnToward(glm::vec2 heading, glm::vec2 dir, float limit)
{
	const float hl = glm::length(heading), dl = glm::length(dir);
	if (dl < 1e-4f) return heading;
	const glm::vec2 want = dir / dl;
	if (hl < 1e-4f) return want;
	const glm::vec2 h = heading / hl;
	const float angle = std::atan2(h.x * want.y - h.y * want.x, glm::dot(h, want));
	if (std::abs(angle) <= limit) return want;
	const float a = angle > 0.f ? limit : -limit;
	return { h.x * std::cos(a) - h.y * std::sin(a), h.x * std::sin(a) + h.y * std::cos(a) };
}

float narrowestArc(const Combatant& c)
{
	float a = kAllRound;
	for (const Mount& m : c.mounts)
		if (!m.broken()) a = std::min(a, weaponSpec(m.weapon).arc);
	return a;
}

namespace {

/// The largest minimum range among the unit's working mounts.
float minReach(const Combatant& c)
{
	float r = 0.f;
	for (const Mount& m : c.mounts)
		if (!m.broken()) r = std::max(r, weaponSpec(m.weapon).minRange);
	return r;
}

} // namespace

float maxReach(const Combatant& c)
{
	float r = 0.f;
	for (const Mount& m : c.mounts)
		if (!m.broken()) r = std::max(r, weaponSpec(m.weapon).range);
	return r;
}

bool inArc(const Combatant& c, int mount, glm::vec2 at)
{
	const float arc = weaponSpec(c.mounts[size_t(mount)].weapon).arc;
	return arc >= kAllRound || offNose(c.heading, at - c.pos) <= arc + 1e-3f;
}

bool underStrike(const Battle& b, int unit, glm::vec2 at)
{
	for (const Strike& s : b.strikes)
		if (s.from >= 0 && b.hostile(s.from, unit) && glm::distance(s.at, at) <= kShellBlast) return true;
	return false;
}

bool Battle::hostile(int a, int b) const
{
	const BattleSide x = units[size_t(a)].side, y = units[size_t(b)].side;
	if (x == y) return false;
	if (x == BattleSide::Purger || y == BattleSide::Purger) return true;
	return raid;
}

Battle startBattle(World& w, int subnet)
{
	Battle b;
	b.subnet = subnet;
	b.rng = Rng(w.rng.next());
	const Subnet& sn = w.subnets[size_t(subnet)];
	const bool purgers = w.countIn(subnet, AgentKind::Purger) > 0;
	b.raid = !purgers;

	std::vector<int> wing, rigs, swarms, pirates;
	for (int id : w.agentsIn(subnet)) {
		const Agent& a = w.agents[size_t(id)];
		if (a.kind == AgentKind::Player) continue;
		if (a.docked >= 0 || a.downTurns > 0) continue;
		if (a.kind == AgentKind::Wingman) {
			if (a.leader == w.player) wing.push_back(id);
			continue;
		}
		if (a.kind == AgentKind::Ranger) rigs.push_back(id);
		else if (a.kind == AgentKind::Purger) swarms.push_back(id);
		else pirates.push_back(id);
	}
	const float R = b.radius;
	// the Coalition on the left: the player in front, Rangers beside, daemons behind
	b.units.push_back(fromAgent(w.me(), BattleSide::Coalition));
	b.player = 0;
	for (int id : wing) b.units.push_back(fromAgent(w.agents[size_t(id)], BattleSide::Coalition));
	for (int id : rigs) b.units.push_back(fromAgent(w.agents[size_t(id)], BattleSide::Coalition));
	const int nRigs = int(b.units.size());
	for (int k = 0; k < nRigs; ++k) b.units[size_t(k)].pos = formation(k, nRigs, -0.55f * R, -2.f);
	if (purgers)
		for (int f = 0; f < sn.fleet; ++f) {
			Combatant c = daemon(f + 1);
			c.pos = formation(f, sn.fleet, -0.78f * R, -1.6f);
			b.units.push_back(c);
		}
	// the Purgers on the right
	// close-in strains in the front column, Husks at its middle; the ranged ones (Lancers,
	// Broods, Cruisers, Bombarders) in the columns behind
	std::vector<int> front, husks, back;
	for (int id : swarms) {
		const Strain st = w.agents[size_t(id)].strain;
		if (st == Strain::Husk) husks.push_back(id);
		else if (st == Strain::Lancer || st == Strain::Brood || st == Strain::Cruiser || st == Strain::Bombarder) back.push_back(id);
		else front.push_back(id);
	}
	front.insert(front.begin() + std::ptrdiff_t(front.size() / 2), husks.begin(), husks.end());
	const int frontCols = (int(front.size()) + kPerColumn - 1) / kPerColumn;
	for (int k = 0; k < int(front.size()); ++k) {
		Combatant c = fromAgent(w.agents[size_t(front[size_t(k)])], BattleSide::Purger);
		c.pos = formation(k, int(front.size()), 0.55f * R, 1.8f);
		b.units.push_back(c);
	}
	// the last column stays inside the ring
	const int backCols = (int(back.size()) + kPerColumn - 1) / kPerColumn;
	const float backX = std::min(0.55f * R + 1.8f * float(frontCols), 0.88f * R - 1.8f * float(std::max(0, backCols - 1)));
	for (int k = 0; k < int(back.size()); ++k) {
		Combatant c = fromAgent(w.agents[size_t(back[size_t(k)])], BattleSide::Purger);
		c.pos = formation(k, int(back.size()), backX, 1.8f);
		b.units.push_back(c);
	}
	// black-hats: across from the player in a raid, off to the side otherwise
	for (int k = 0; k < int(pirates.size()); ++k) {
		Combatant c = fromAgent(w.agents[size_t(pirates[size_t(k)])], BattleSide::Pirate);
		if (b.raid) c.pos = formation(k, int(pirates.size()), 0.5f * R, 1.8f);
		else c.pos = glm::vec2((float(k) - float(pirates.size() - 1) * 0.5f) * kSpacing, 0.7f * R);
		b.units.push_back(c);
	}
	// the player's botnet, just behind the rigs; last in the list, so the
	// other units keep their indices (and their AI's fan-out) with or without it
	const int drones = botnetDrones(w.me());
	for (int d = 0; d < drones; ++d) {
		Combatant c = drone(d + 1, skillLevel(w.me(), Skill::Botnet));
		c.pos = formation(d, drones, -0.68f * R, -1.6f, 0.5f * kSpacing);
		c.escort = c.pos - b.units[size_t(b.player)].pos;
		b.units.push_back(c);
	}
	for (Combatant& c : b.units) {
		c.boss = c.agent >= 0 && (c.agent == w.wardenPrime || c.agent == w.vexCorrin);
		c.from = c.plot = c.pos;
		c.heading = glm::vec2(c.side == BattleSide::Coalition ? 1.f : -1.f, 0.f);
		c.cooldown.assign(c.mounts.size(), 0);
	}

	std::string who;
	if (!swarms.empty()) who = std::to_string(swarms.size()) + " Purger swarm" + (swarms.size() > 1 ? "s" : "");
	if (!pirates.empty())
		who += (who.empty() ? "" : " and ") + std::to_string(pirates.size()) + " black-hat" + (pirates.size() > 1 ? "s" : "");
	b.log.push_back((b.raid ? "Black-hats jump you in " : "Battle in ") + sn.name + ": " + who + ".");
	if (!wing.empty())
		b.log.push_back("Your wing: " + std::to_string(wing.size()) + (wing.size() == 1 ? " rig." : " rigs."));
	if (!rigs.empty() || (purgers && sn.fleet > 0))
		b.log.push_back("On your side: " + std::to_string(rigs.size()) + " Ranger" + (rigs.size() == 1 ? "" : "s") + ", " +
			std::to_string(purgers ? sn.fleet : 0) + " security daemon" + (purgers && sn.fleet == 1 ? "" : "s") + ".");
	return b;
}

glm::vec2 clampMove(const Battle& b, int unit, glm::vec2 to)
{
	const Combatant& c = b.units[size_t(unit)];
	const glm::vec2 d = to - c.pos;
	const float len = glm::length(d);
	if (len <= c.speed || len < 1e-5f) return to;
	return c.pos + d * (c.speed / len);
}

glm::vec2 steerFrom(glm::vec2 pos, glm::vec2 heading, float speed, float radius, glm::vec2 to, float turn, glm::vec2* nose)
{
	glm::vec2 d = to - pos;
	float len = glm::length(d);
	if (len < 1e-4f || speed <= 0.f) return pos;
	if (len > speed) {
		d *= speed / len;
		len = speed;
	}
	const glm::vec2 want = d / len;
	const float hl = glm::length(heading);
	const glm::vec2 h = hl > 1e-4f ? heading / hl : want;
	if (nose) *nose = h;
	// a short hop well behind the nose: the unit backs off on its thrusters, nose kept
	if (offNose(h, want) > kBackArc && len <= speed * kReverse) {
		glm::vec2 end = to;
		if (glm::length(end) > radius * 0.97f && glm::length(to) <= radius) end *= radius * 0.97f / glm::length(end);
		return end;
	}
	// a full-speed move turns `turn` at most; a slower one further, up to kPivot times that
	const float slow = 1.f - std::min(1.f, len / speed);
	const float limit = std::min(kAllRound, turn * (1.f + (kPivot - 1.f) * slow));
	const glm::vec2 dir = turnToward(h, want, limit);
	// the turn costs way: a half turn takes kTurnDrag off the move
	len *= 1.f - kTurnDrag * offNose(h, dir) / kAllRound;
	glm::vec2 end = pos + dir * len;
	if (nose) *nose = dir;
	// a swing wide never takes the unit out through the ring by itself
	if (glm::length(end) > radius * 0.97f && glm::length(to) <= radius) end *= radius * 0.97f / glm::length(end);
	return end;
}

glm::vec2 steer(const Battle& b, int unit, glm::vec2 to, glm::vec2* nose)
{
	const Combatant& c = b.units[size_t(unit)];
	return steerFrom(c.pos, c.heading, c.speed, b.radius, to, c.turn, nose);
}

void plotMove(Battle& b, int unit, glm::vec2 to) { b.units[size_t(unit)].plot = clampMove(b, unit, to); }

void orderMove(Battle& b, int unit, glm::vec2 to)
{
	Combatant& c = b.units[size_t(unit)];
	c.goal = to;
	c.hasGoal = true;
	c.plot = clampMove(b, unit, to);
}

void holdPosition(Battle& b, int unit)
{
	Combatant& c = b.units[size_t(unit)];
	c.hasGoal = false;
	c.plot = c.pos;
}

bool plotTarget(Battle& b, int unit, int target)
{
	if (target < 0 || target >= int(b.units.size()) || !b.units[size_t(target)].active() || !b.hostile(unit, target)) return false;
	b.units[size_t(unit)].target = target;
	return true;
}

void toggleMount(Battle& b, int unit, int mount)
{
	Combatant& c = b.units[size_t(unit)];
	if (mount < 0 || mount >= int(c.mounts.size())) return;
	c.mounts[size_t(mount)].armed = !c.mounts[size_t(mount)].armed;
}

namespace {

/// What a mount deals in an average round: damage times accuracy, spread over its reload
/// (splash counts a little extra). A mount resting this round counts a third.
float gunValue(const Combatant& c, int mount)
{
	const Mount& m = c.mounts[size_t(mount)];
	if (!m.armed || m.broken()) return 0.f;
	const WeaponSpec& s = weaponSpec(m.weapon);
	float v = float(weaponDamage(m)) * c.damage * weaponAccuracy(m) / shotInterval(s);
	if (s.splash > 0.f) v *= 1.3f;
	if (size_t(mount) < c.cooldown.size() && c.cooldown[size_t(mount)] > 0) v *= 0.33f;
	return v;
}

/// How a strain fights (aiPlot()). `reach`: the share of its longest gun's range it closes
/// to. `caution`: how much the guns that can bear on a spot weigh against what it can deal
/// from there.
struct Tactic {
	float reach = 0.75f;
	float caution = 0.8f;
};

Tactic tactic(const Combatant& c)
{
	Tactic t;
	if (c.side == BattleSide::Pirate) return { 0.75f, 0.8f };
	if (c.side != BattleSide::Purger) return t;
	if (c.mite()) return { 0.5f, 0.3f };
	switch (c.strain) {
	case Strain::Swarm: return { 0.5f, 0.5f };		// a pack: flanks the guns, then swarms in
	case Strain::Leech: return { 0.4f, 1.f };		// frail: in from behind
	case Strain::Husk: return { 0.35f, 0.15f };		// armour: shrugs off the guns and presses in
	case Strain::Lancer: return { 0.9f, 0.9f };		// stands off with its lance on the target
	case Strain::Hex: return { 0.5f, 0.5f };
	case Strain::Brood: return { 0.7f, 1.1f };		// hangs back and compiles mites
	case Strain::Cruiser: return { 0.7f, 1.1f };		// out of the rig's reach, salvos in
	case Strain::Bombarder: return { 0.6f, 1.3f };	// artillery: far off, never close
	default: return t;
	}
}

/// Where an enemy unit moves: of its plan, holding (turned toward its target), backing
/// off and half or full moves in 16 ways, the one that scores best a round ahead. It
/// gains what its guns can deal from there (in range, in arc, its target counting more).
/// It loses a share of what the enemy guns that can bear on the spot deal, by its
/// strain's caution (more once it is hurt), counting only enemies it could keep away
/// from. It loses the distance from where its plan ends, which keeps it closing in.
glm::vec2 tacticalMove(const Battle& b, int u, int target, glm::vec2 plan)
{
	const Combatant& c = b.units[size_t(u)];
	const Tactic tc = tactic(c);
	const float hurt = c.maxHull > 0 ? 1.f - float(std::max(0, c.hull)) / float(c.maxHull) : 0.f;
	const float caution = tc.caution * (1.f + 1.5f * hurt);
	const glm::vec2 wanted = steer(b, u, plan);
	// a close-in strain (a spike's reach) must close in; its pull toward the plan is a
	// little looser, so it can swing round onto the flank
	const bool melee = maxReach(c) <= 6.f;
	const float pull = melee ? 1.5f : 2.f;
	auto ahead = [&](const Combatant& o) { return o.pos + (o.pos - o.from); };
	// how many of its pack mates each enemy gun can bear on now
	constexpr size_t kMaxMounts = 8;
	std::vector<int> exposed(b.units.size() * kMaxMounts, 0);
	for (int j = 0; j < int(b.units.size()); ++j) {
		const Combatant& o = b.units[size_t(j)];
		if (!o.active() || !b.hostile(u, j)) continue;
		for (int m = 0; m < int(std::min(o.mounts.size(), kMaxMounts)); ++m) {
			const WeaponSpec& s = weaponSpec(o.mounts[size_t(m)].weapon);
			for (int k = 0; k < int(b.units.size()); ++k) {
				const Combatant& a = b.units[size_t(k)];
				if (k == u || !a.active() || b.hostile(u, k)) continue;
				const float d = glm::distance(a.pos, o.pos);
				if (d <= s.range && d >= s.minRange && (s.arc >= kAllRound || offNose(o.heading, a.pos - o.pos) <= s.arc + o.turn))
					++exposed[size_t(j) * kMaxMounts + size_t(m)];
			}
		}
	}
	glm::vec2 best = plan;
	float bestScore = -1e9f;
	for (int k = 0; k <= 17; ++k)
		for (float f : { kReverse, 0.5f, 1.f }) {
			if (k >= 16 && f < 1.f) continue;
			const float a = float(k) * 6.2832f / 16.f;
			const glm::vec2 go = k == 17 ? plan : k == 16 ? c.pos : c.pos + glm::vec2(std::cos(a), std::sin(a)) * c.speed * f;
			glm::vec2 nose = c.heading;
			if (target >= 0) nose = turnToward(c.heading, ahead(b.units[size_t(target)]) - c.pos, std::min(kAllRound, c.turn * kPivot));
			const glm::vec2 end = k == 16 ? c.pos : steer(b, u, go, &nose);
			if (k != 17 && glm::length(end) > b.radius * 0.92f && glm::length(end) > glm::length(c.pos)) continue;	// its plan may hug the ring; no detour out to it
			// what it deals from there: each gun at the best it can bear on
			float deal = 0.f;
			for (int m = 0; m < int(c.mounts.size()); ++m) {
				const WeaponSpec& s = weaponSpec(c.mounts[size_t(m)].weapon);
				const float v = gunValue(c, m);
				if (v <= 0.f) continue;
				float bestHit = 0.f;
				for (int j = 0; j < int(b.units.size()); ++j) {
					const Combatant& o = b.units[size_t(j)];
					if (!o.active() || !b.hostile(u, j)) continue;
					const glm::vec2 at = ahead(o);
					const float d = glm::distance(end, at);
					if (d > s.range || d < s.minRange) continue;
					if (s.arc < kAllRound && offNose(nose, at - end) > s.arc) continue;
					bestHit = std::max(bestHit, v * (j == target ? 1.25f : 1.f) * (1.f - o.evasion));
				}
				deal += bestHit;
			}
			// what bears on it there: every enemy gun in reach whose arc covers the spot,
			// or will once its owner turns as far as it can this round. A gun fires at one
			// target a round, so the unit shares the risk with every pack mate that gun can
			// bear on too, unless the gun is locked on it
			float taken = 0.f;
			for (int j = 0; j < int(b.units.size()); ++j) {
				const Combatant& o = b.units[size_t(j)];
				if (!o.active() || !b.hostile(u, j)) continue;
				const float d = glm::distance(end, ahead(o));
				// no use keeping away from what flies faster, nor (with a gun) from what
				// reaches further: the unit could not fire. Close-in strains still weigh
				// what they outrun, to come in on the flank
				const float outrun = o.speed < c.speed && (melee || maxReach(o) < maxReach(c)) ? 1.f : 0.f;
				for (int m = 0; m < int(std::min(o.mounts.size(), kMaxMounts)); ++m) {
					const WeaponSpec& s = weaponSpec(o.mounts[size_t(m)].weapon);
					if (d > s.range + 1.f || d < s.minRange) continue;
					if (s.arc < kAllRound && offNose(o.heading, end - o.pos) > s.arc + o.turn) continue;
					taken += outrun * gunValue(o, m) / (o.target == u ? 1.f : float(1 + exposed[size_t(j) * kMaxMounts + size_t(m)]));
				}
			}
			float score = deal - 0.3f * caution * taken * (1.f - c.evasion) - pull * glm::distance(end, wanted);
			if (score > bestScore) {
				bestScore = score;
				best = go;
			}
		}
	return best;
}

} // namespace

int aiTarget(const Battle& b, int u)
{
	const Combatant& c = b.units[size_t(u)];
	int best = -1;
	float bestScore = 1e9f;
	for (int j = 0; j < int(b.units.size()); ++j) {
		const Combatant& o = b.units[size_t(j)];
		if (!o.active() || !b.hostile(u, j)) continue;
		const float d = glm::distance(c.pos, o.pos);
		// black-hats go for the weakest; Purgers for the nearest, the hurt and the one already
		// locked first (a pack finishes what it starts), hex code for a firewall to strip;
		// the rest for the nearest, mites and Husks counted farther off
		float score = d;
		if (c.side == BattleSide::Pirate) score = float(o.hull + o.firewall) + d * 3.f;
		else if (c.side == BattleSide::Purger) {
			score = d + 3.f * float(std::max(0, o.hull) + o.firewall) / float(std::max(1, o.maxHull + o.maxFirewall));
			if (j == c.target) score -= 1.5f;
			if (c.strain == Strain::Hex && !c.mite() && o.firewall > 0) score -= 2.f;
		}
		else if (o.mite()) score += kMiteShun;	// the Brood compiles more: go for it
		else if (o.strain == Strain::Husk) score += kHuskShun;	// armour: softer ones first
		if (score < bestScore) { bestScore = score; best = j; }
	}
	if (c.kind == AgentKind::Wingman || c.botnet) {
		const Combatant& lead = b.units[size_t(b.player)];
		if (lead.target >= 0 && b.units[size_t(lead.target)].active() && b.hostile(u, lead.target)) best = lead.target;
	}
	return best;
}

namespace {

/// Where a Purger stands round its target, as a direction from it: the pack mates on
/// the same target (close-in strains and ranged ones apart) share a ring, centred on
/// the side they come from and at least kSlotGap apart along it where there is room
/// (evenly round the whole ring when there is not), so one frag packet catches one of
/// them. Each keeps its place in the order they stand round the target now, so none
/// cross. (A ring centred on the target's tail made swarms walk round under its guns.)
glm::vec2 packSlot(const Battle& b, int u, int target, glm::vec2 to, float rad)
{
	constexpr float kSlotGap = 2.6f;	// past a frag packet's splash (2)
	const Combatant& c = b.units[size_t(u)];
	const bool melee = maxReach(c) <= 6.f;
	auto angleOf = [&](glm::vec2 p) { return std::atan2(p.y - to.y, p.x - to.x); };
	std::vector<int> pack;
	glm::vec2 mean{ 0.f };
	for (int j = 0; j < int(b.units.size()); ++j) {
		const Combatant& o = b.units[size_t(j)];
		if (!o.active() || o.side != c.side || o.mite() || (maxReach(o) <= 6.f) != melee) continue;
		if (j != u && o.target != target) continue;
		pack.push_back(j);
		const glm::vec2 d = o.pos - to;
		if (glm::length(d) > 1e-3f) mean += glm::normalize(d);
	}
	const float centre = glm::length(mean) > 1e-3f ? std::atan2(mean.y, mean.x) : angleOf(c.pos);
	auto offset = [&](int j) {
		float a = angleOf(b.units[size_t(j)].pos) - centre;
		while (a > 3.1416f) a -= 6.2832f;
		while (a < -3.1416f) a += 6.2832f;
		return a;
	};
	std::sort(pack.begin(), pack.end(), [&](int x, int y) {
		const float ox = offset(x), oy = offset(y);
		return ox != oy ? ox < oy : x < y;
	});
	const int n = int(pack.size());
	const int rank = int(std::find(pack.begin(), pack.end(), u) - pack.begin());
	const float step = n > 1 ? std::min(6.2832f / float(n), std::max(kSlotGap / std::max(rad, 0.5f), 0.35f)) : 0.f;
	const float a = centre + (float(rank) - float(n - 1) * 0.5f) * step;
	return { std::cos(a), std::sin(a) };
}

} // namespace

void aiPlot(Battle& b, int u)
{
	Combatant& c = b.units[size_t(u)];
	int best = aiTarget(b, u);
	// a wingman fires at its leader's target and keeps the range its temper likes
	// strains keep their own range: lancers stand off, husks and leeches close in
	float reach = tactic(c).reach;
	if (c.kind == AgentKind::Wingman) {
		if (c.temper == Temper::Cautious && c.hull * 4 < c.maxHull) {
			// hurt: out through the ring, away from the fight
			const glm::vec2 out = glm::length(c.pos) > 1e-3f ? glm::normalize(c.pos) : glm::vec2(-1.f, 0.f);
			c.target = best;
			c.plot = clampMove(b, u, out * b.radius * 1.4f);
			return;
		}
		reach = c.temper == Temper::Cautious ? 0.95f : c.temper == Temper::Reckless ? 0.45f : 0.75f;
	}
	c.target = best;
	if (best < 0) {
		c.plot = c.pos;
		return;
	}
	// close to three quarters of the longest working range (swarms: half),
	// from where the target is heading if it keeps last round's course
	const Combatant& t = b.units[size_t(best)];
	const glm::vec2 to = t.pos + (t.pos - t.from);
	const glm::vec2 d = c.pos - to;
	const float len = glm::length(d);
	glm::vec2 dir = len > 1e-3f ? d / len : glm::vec2(-1.f, 0.f);
	const float rad = maxReach(c) * reach;
	if (c.side == BattleSide::Purger && !c.mite()) {
		// a pack takes its places on a ring round the target (packSlot())
		dir = packSlot(b, u, best, to, rad);
	} else {
		// fan out so a pack does not stack on one spot
		const float fan = float(u % 3 - 1) * 0.35f;
		dir = glm::vec2(dir.x * std::cos(fan) - dir.y * std::sin(fan), dir.x * std::sin(fan) + dir.y * std::cos(fan));
	}
	glm::vec2 want = to + dir * rad;
	if (glm::length(want) > b.radius * 0.9f) want = glm::normalize(want) * b.radius * 0.9f;
	c.plot = clampMove(b, u, want);
	// guns that fire only ahead: near its target, a unit picks the stretch (its plan, a
	// turn on the spot, a back-off on its thrusters, a half or full move in one of 16
	// ways) that ends nearest where it wants to be with the target in front of its
	// narrowest gun, where the target is heading, and out of the reach of enemies it
	// outranges (unless the target is too close for its guns, when it backs off as it
	// planned)
	const float arc = narrowestArc(c), gap = glm::distance(c.pos, t.pos);
	if (c.boss && c.side == BattleSide::Purger) {
		// Warden Prime lumbers straight along its plan: with a pack's footwork its two
		// spikes stay on the target and it deals twice the damage
	} else if (c.side == BattleSide::Purger || c.side == BattleSide::Pirate) {
		// Purgers and black-hats play their strain (tacticalMove())
		c.plot = tacticalMove(b, u, best, c.plot);
	} else if (arc < kAllRound && gap <= maxReach(c) * 1.2f && gap >= minReach(c)) {
		const glm::vec2 wanted = steer(b, u, c.plot);
		glm::vec2 best = c.plot;
		float bestCost = 1e9f;
		for (int k = 0; k <= 17; ++k)
			for (float f : { kReverse, 0.5f, 1.f }) {
				if (k >= 16 && f < 1.f) continue;
				const float a = float(k) * 6.2832f / 16.f;
				const glm::vec2 go = k == 17 ? c.plot : k == 16 ? c.pos : c.pos + glm::vec2(std::cos(a), std::sin(a)) * c.speed * f;
				glm::vec2 nose = turnToward(c.heading, to - c.pos, std::min(kAllRound, c.turn * kPivot));
				const glm::vec2 end = k == 16 ? c.pos : steer(b, u, go, &nose);
				if (glm::length(end) > b.radius * 0.92f) continue;
				const float off = offNose(nose, to - end);
				float threat = 0.f;
				for (int j = 0; j < int(b.units.size()); ++j) {
					const Combatant& o = b.units[size_t(j)];
					// only from an enemy it outranges: one that reaches as far it cannot keep away from
					if (!o.active() || !b.hostile(u, j) || maxReach(o) >= maxReach(c)) continue;
					threat += std::max(0.f, maxReach(o) + 1.f - glm::distance(end, o.pos + (o.pos - o.from)));
				}
				const float cost = glm::distance(end, wanted) + (off > arc ? 6.f + 3.f * (off - arc) : 0.f) + threat;
				if (cost < bestCost) {
					bestCost = cost;
					best = go;
				}
			}
		c.plot = best;
	}
	// a purge shell's mark where the move ends: the nearest stretch that ends clear of
	// every blast instead (holding still, or a half or full move in one of 16 ways)
	if (underStrike(b, u, steer(b, u, c.plot))) {
		const glm::vec2 wanted = c.plot;
		glm::vec2 best = c.plot;
		float bestCost = 1e9f;
		for (int k = 0; k <= 16; ++k)
			for (float f : { 0.5f, 1.f }) {
				const float a = float(k) * 6.2832f / 16.f;
				const glm::vec2 to = k == 16 ? c.pos : c.pos + glm::vec2(std::cos(a), std::sin(a)) * c.speed * f;
				const glm::vec2 end = steer(b, u, to);
				if (glm::length(end) > b.radius * 0.92f || underStrike(b, u, end)) continue;
				const float cost = glm::distance(end, wanted);
				if (cost < bestCost) {
					bestCost = cost;
					best = to;
				}
			}
		c.plot = best;
	}
}

float hitChance(const Battle& b, int from, int to, int mount)
{
	const Combatant& c = b.units[size_t(from)];
	const Mount& m = c.mounts[size_t(mount)];
	const WeaponSpec& s = weaponSpec(m.weapon);
	const float d = glm::distance(c.pos, b.units[size_t(to)].pos);
	float p = (weaponAccuracy(m) + c.accuracy) * (1.f - 0.3f * std::min(m.wear, 1.f));
	if (!s.homing) p *= 1.f - 0.35f * std::min(1.f, d / s.range);
	p *= 1.f - b.units[size_t(to)].evasion;
	p *= c.targeting;
	return std::clamp(p, 0.05f, 0.97f);
}

bool powered(const Battle& b, int unit, int mount)
{
	const Combatant& c = b.units[size_t(unit)];
	return c.charge <= 0 || c.energy >= weaponEnergy(c.mounts[size_t(mount)]);
}

namespace {

/// The rounds a mount rests after a shot: its shotInterval(), with the fraction
/// carried to the next shot, so a weapon with a pace fires 1 and 2 rounds apart in turn.
int restAfterShot(Combatant& c, int m, const WeaponSpec& s)
{
	if (c.reloadCarry.size() < c.cooldown.size()) c.reloadCarry.resize(c.cooldown.size(), 0.f);
	const float due = shotInterval(s) + c.reloadCarry[size_t(m)];
	const int rest = std::max(1, int(due));
	c.reloadCarry[size_t(m)] = due - float(rest);
	return rest;
}

} // namespace

int fireTarget(const Battle& b, int from, int mount)
{
	const Combatant& c = b.units[size_t(from)];
	const Mount& m = c.mounts[size_t(mount)];
	if (!c.active() || !m.armed || m.broken() || c.cooldown[size_t(mount)] > 0) return -1;
	const float range = weaponSpec(m.weapon).range, closest = weaponSpec(m.weapon).minRange;
	auto inRange = [&](int j) {
		const Combatant& o = b.units[size_t(j)];
		const float d = glm::distance(c.pos, o.pos);
		return o.active() && b.hostile(from, j) && d <= range && d >= closest && inArc(c, mount, o.pos);
	};
	if (c.target >= 0 && inRange(c.target)) return c.target;
	int best = -1;
	float bestD = 1e9f;
	for (int j = 0; j < int(b.units.size()); ++j) {
		if (!inRange(j)) continue;
		const float d = glm::distance(c.pos, b.units[size_t(j)].pos);
		if (d < bestD) { bestD = d; best = j; }
	}
	return best;
}

/// Each Brood in the fight compiles a mite every kMiteEvery rounds, up to
/// kMitesPerBrood of its own alive at once. Mites join at the end of a round.
void compileMites(Battle& b)
{
	if (b.round % kMiteEvery != 0) return;
	const int count = int(b.units.size());
	for (int u = 0; u < count; ++u) {
		const Combatant& brood = b.units[size_t(u)];
		if (!brood.active() || brood.side != BattleSide::Purger || brood.strain != Strain::Brood || brood.mite()) continue;
		int alive = 0;
		for (const Combatant& o : b.units) alive += o.parent == u && o.active();
		if (alive >= kMitesPerBrood) continue;
		Combatant m;
		m.name = "Mite";
		m.agent = -1;
		m.kind = AgentKind::Purger;
		m.side = BattleSide::Purger;
		m.parent = u;
		m.hull = m.maxHull = kMiteHull + brood.maxHull / 20;
		m.speed = 4.4f;
		m.evasion = 0.1f;
		m.mounts = { { Weapon::PurgeSpike } };
		m.damage = kMiteDamage;
		m.cooldown.assign(1, 1);	// it fires from the round after
		const float a = b.rng.range(0.f, 6.2832f);
		m.pos = m.from = m.plot = brood.pos + glm::vec2(std::cos(a), std::sin(a)) * 0.9f;
		m.heading = glm::vec2(std::cos(a), std::sin(a));
		m.turn = kMiteTurn;
		b.log.push_back("R" + std::to_string(b.round) + ": " + brood.name + " compiles a mite.");
		b.units.push_back(m);	// `brood` dangles from here on
	}
}

void battleRound(Battle& b)
{
	if (b.over()) return;
	++b.round;
	b.shots.clear();
	b.impacts.clear();
	Combatant& me = b.units[size_t(b.player)];

	// plots
	if (me.target >= 0 && !b.units[size_t(me.target)].active()) me.target = -1;
	if (me.hasGoal) me.plot = clampMove(b, b.player, me.goal);	// the standing order: this round's stretch of it
	for (int u = 0; u < int(b.units.size()); ++u) {
		Combatant& c = b.units[size_t(u)];
		if (u == b.player || !c.active()) continue;
		aiPlot(b, u);
		// the botnet flies escort: behind the rig, on the rig's target
		if (c.botnet && me.active()) {
			c.plot = clampMove(b, u, me.plot + c.escort);
			if (me.target >= 0) c.target = me.target;
		}
	}

	// everyone moves at once; a unit that holds turns on the spot to face its target
	for (int u = 0; u < int(b.units.size()); ++u) {
		Combatant& c = b.units[size_t(u)];
		c.lastMove = c.pos - c.from;
		c.from = c.pos;
		if (!c.active()) continue;
		glm::vec2 nose = c.heading;
		c.pos = steer(b, u, c.plot, &nose);
		if (glm::distance(c.pos, c.from) > 0.05f) {
			c.heading = nose;
		} else {
			c.pos = c.from;
			int face = c.target >= 0 && b.units[size_t(c.target)].active() && b.hostile(u, c.target) ? c.target : aiTarget(b, u);
			if (face >= 0) c.heading = turnToward(c.heading, b.units[size_t(face)].pos - c.pos, std::min(kAllRound, c.turn * kPivot));
		}
		c.plot = c.pos;
	}
	// no two units share a spot: push close pairs apart
	constexpr float kRoom = 1.5f;
	for (int pass = 0; pass < 4; ++pass)
		for (int i = 0; i < int(b.units.size()); ++i)
			for (int j = i + 1; j < int(b.units.size()); ++j) {
				Combatant& p = b.units[size_t(i)];
				Combatant& q = b.units[size_t(j)];
				if (!p.active() || !q.active()) continue;
				glm::vec2 d = q.pos - p.pos;
				float len = glm::length(d);
				if (len >= kRoom) continue;
				if (len < 1e-4f) {
					const float a = float(i * 7 + j * 13);
					d = glm::vec2(std::cos(a), std::sin(a));
					len = 0.f;
				} else {
					d /= len;
				}
				const glm::vec2 push = d * ((kRoom - len) * 0.5f);
				p.pos -= push;
				q.pos += push;
			}
	for (Combatant& c : b.units) c.plot = c.pos;
	// a standing order ends where it was going (pushes may leave it a little short)
	if (me.hasGoal && glm::distance(me.pos, me.goal) < 0.8f) me.hasGoal = false;
	if (glm::length(me.pos) > b.radius) {
		me.escaped = true;
		b.log.push_back("R" + std::to_string(b.round) + ": you cross the ring and break off.");
	}
	for (Combatant& c : b.units)
		if (c.kind == AgentKind::Wingman && c.active() && glm::length(c.pos) > b.radius) {
			c.escaped = true;
			b.log.push_back("R" + std::to_string(b.round) + ": " + c.name + " crosses the ring and breaks off.");
		}

	// every mount fires at once
	struct Hit {
		int to, damage, from;
		int shot;
		bool splash;
	};
	std::vector<Hit> hits;
	// last round's purge shells land first, on whatever stands in the blast
	std::vector<Strike> flying;
	for (const Strike& st : b.strikes) {
		if (st.round >= b.round) {
			flying.push_back(st);
			continue;
		}
		Shot shot;
		shot.from = st.from;
		shot.mount = st.mount;
		shot.weapon = Weapon::PurgeShell;
		shot.fromPos = st.fromPos;
		shot.toPos = st.at;
		shot.damage = st.damage;
		const int index = int(b.shots.size());
		for (int k = 0; k < int(b.units.size()); ++k) {
			if (!b.units[size_t(k)].active() || !b.hostile(st.from, k)) continue;
			if (glm::distance(b.units[size_t(k)].pos, st.at) > kShellBlast) continue;
			hits.push_back({ k, st.damage, st.from, index, shot.hit });	// the first one caught takes the shot, the rest the blast
			if (!shot.hit) shot.to = k;
			shot.hit = true;
		}
		b.shots.push_back(shot);
	}
	b.strikes = std::move(flying);
	for (int u = 0; u < int(b.units.size()); ++u) {
		Combatant& c = b.units[size_t(u)];
		const int n = int(c.mounts.size());
		const int first = c.starved >= 0 && c.starved < n ? c.starved : 0;	// last round's hungry mount goes first
		c.starved = -1;
		for (int k = 0; k < n; ++k) {
			const int m = (first + k) % n;
			const int t = fireTarget(b, u, m);
			if (t < 0) continue;
			Mount& mount = c.mounts[size_t(m)];
			const WeaponSpec& s = weaponSpec(mount.weapon);
			if (!powered(b, u, m)) {
				if (c.starved < 0) c.starved = m;
				continue;
			}
			if (c.charge > 0) c.energy -= weaponEnergy(mount);
			if (mount.weapon == Weapon::PurgeShell) {
				// lobbed where the target is heading if it keeps its course; it lands next round
				const Combatant& tc = b.units[size_t(t)];
				glm::vec2 at = tc.pos + (tc.pos - tc.from);
				const float d = glm::distance(c.pos, at);
				if (d > s.range) at = c.pos + (at - c.pos) * (s.range / d);
				// a bracket of two: one where it is heading, one where it is now (or beside
				// that, when it hardly moves), so neither holding course nor stopping is safe
				glm::vec2 second = tc.pos;
				if (glm::distance(second, at) < kShellBlast) {
					const glm::vec2 d = at - c.pos;
					const glm::vec2 side = glm::length(d) > 1e-3f ? glm::vec2(-d.y, d.x) / glm::length(d) : glm::vec2(0.f, 1.f);
					second = at + side * (kShellBlast * 1.4f) * (b.rng.chance(0.5f) ? 1.f : -1.f);
				}
				for (const glm::vec2 p : { at, second }) {
					Strike st;
					st.from = u;
					st.mount = m;
					st.at = p;
					st.fromPos = c.pos;
					st.round = b.round;
					const float scale = c.damage * b.rng.range(0.8f, 1.2f);
					st.damage = std::max(1, int(std::lround(float(weaponDamage(mount)) * scale)));
					b.strikes.push_back(st);
				}
				c.cooldown[size_t(m)] = restAfterShot(c, m, s);
				continue;
			}
			Shot shot;
			shot.from = u;
			shot.to = t;
			shot.mount = m;
			shot.weapon = mount.weapon;
			shot.fromPos = c.pos;
			shot.toPos = b.units[size_t(t)].pos;
			shot.hit = b.rng.chance(hitChance(b, u, t, m));
			if (shot.hit) {
				const float scale = c.damage * (1.f - 0.4f * std::min(mount.wear, 1.f)) * b.rng.range(0.8f, 1.2f);
				shot.damage = std::max(1, int(std::lround(float(weaponDamage(mount)) * scale)));
				const int index = int(b.shots.size());
				hits.push_back({ t, shot.damage, u, index, false });
				if (s.splash > 0.f)
					for (int k = 0; k < int(b.units.size()); ++k) {
						if (k == t || !b.units[size_t(k)].active() || !b.hostile(u, k)) continue;
						if (glm::distance(b.units[size_t(k)].pos, shot.toPos) <= s.splash) hits.push_back({ k, shot.damage / 2, u, index, true });
					}
			}
			mount.wear = std::min(1.f, mount.wear + s.wearPerShot * c.wearMul);
			c.cooldown[size_t(m)] = restAfterShot(c, m, s);
			b.shots.push_back(shot);
		}
	}

	// damage lands
	int dealt = 0, taken = 0, absorbed = 0;
	for (const Hit& h : hits) {
		Combatant& t = b.units[size_t(h.to)];
		if (!t.alive || h.damage <= 0) continue;
		const bool hex = b.shots[size_t(h.shot)].weapon == Weapon::HexSpike;
		const int firewallBefore = t.firewall;
		const int soak = std::min(t.firewall, h.damage);
		t.firewall -= soak;
		const int stripped = hex && !h.splash ? std::min(t.firewall, kHexStrip) : 0;
		t.firewall -= stripped;	// hex code eats the firewall behind the hit
		const int rest = h.damage - soak;
		t.hull -= rest;
		Impact imp{ h.shot, h.to, soak, rest, h.splash };
		imp.broke = firewallBefore > 0 && t.firewall == 0;
		imp.stripped = stripped;
		b.impacts.push_back(imp);
		if (h.from == b.player) dealt += h.damage;
		if (h.to == b.player) {
			taken += rest;
			absorbed += soak;
		}
		// a hull hit can wear any weapon or module; Purger code sticks
		const int fitted = int(t.mounts.size() + t.modules.size());
		if (rest > 0 && fitted > 0 && b.rng.chance(0.25f)) {
			const int k = b.rng.below(fitted);
			float& wear = k < int(t.mounts.size()) ? t.mounts[size_t(k)].wear : t.modules[size_t(k) - t.mounts.size()].wear;
			wear = std::min(1.f, wear + 0.06f * t.wearMul);
			b.impacts.back().wore = true;
		}
		if (rest > 0 && t.agent >= 0 && b.units[size_t(h.from)].side == BattleSide::Purger)
			t.corruption = std::min(1.f, t.corruption + (hex ? kHexCorruption : 0.02f));
		if (t.firewall == 0 && t.snap && t.hull > 0) {
			t.snap = false;
			t.firewall = t.maxFirewall;
			b.impacts.back().snapback = true;
			if (h.to == b.player) b.log.push_back("R" + std::to_string(b.round) + ": the Firewall Snapback relic refills your firewall.");
		}
		if (t.hull <= 0) {
			t.alive = false;
			b.impacts.back().killed = true;
			t.downedBy = h.from;
			const std::string by = b.units[size_t(h.from)].name;
			if (h.to == b.player) b.log.push_back("R" + std::to_string(b.round) + ": " + by + " crashes your rig.");
			else if (h.from == b.player) b.log.push_back("R" + std::to_string(b.round) + ": you delete " + t.name + ".");
			else b.log.push_back("R" + std::to_string(b.round) + ": " + by + " deletes " + t.name + ".");
		}
	}
	for (Combatant& c : b.units) {
		if (c.active()) {
			c.firewall = std::min(c.maxFirewall, c.firewall + std::max(1, c.maxFirewall / 10));
			c.hull = std::min(c.maxHull, c.hull + c.patchPerRound);
			const float gain = float(c.charge) * c.chargeMul + c.chargeCarry;	// whole points, the rest carried
			c.chargeCarry = gain - std::floor(gain);
			c.energy = std::min(c.maxEnergy, c.energy + int(std::floor(gain)));
		}
		for (int& cd : c.cooldown) cd = std::max(0, cd - 1);
	}
	if (!me.escaped)
		b.log.push_back("R" + std::to_string(b.round) + ": you deal " + std::to_string(dealt) + ", take " + std::to_string(taken) +
			(absorbed > 0 ? " (firewall soaks " + std::to_string(absorbed) + ")" : "") + ".");

	// a boss Purger down (Warden Prime): its swarms go dark
	for (const Combatant& c : b.units) {
		if (!c.boss || c.side != BattleSide::Purger || c.alive) continue;
		bool dark = false;
		for (Combatant& o : b.units)
			if (o.side == BattleSide::Purger && o.active()) o.escaped = dark = true;
		if (dark) b.log.push_back("The hive kernel is down. Every swarm in the fight goes dark.");
	}

	// outcome
	if (!me.alive) {
		b.outcome = BattleOutcome::Lost;
	} else if (me.escaped) {
		b.outcome = BattleOutcome::Escaped;
	} else {
		bool foes = false;
		for (int u = 0; u < int(b.units.size()); ++u) foes = foes || (b.units[size_t(u)].active() && b.hostile(b.player, u));
		if (!foes) b.outcome = BattleOutcome::Won;
	}
	if (!b.over()) compileMites(b);
}

void finishBattle(World& w, Battle& b)
{
	if (b.finished) return;
	b.finished = true;
	w.pendingBattle = -1;
	Subnet& sn = w.subnets[size_t(b.subnet)];
	const std::string where = sn.name;
	const int rounds = b.round;

	// what the player stands to come away with, to tell them after
	BattleReport& rep = b.report;
	rep = {};
	rep.faction = sn.owner;
	auto adrift = [&] {
		const PacketField* f = fieldIn(w, b.subnet);
		return f ? f->total() : 0;
	};
	const Agent before = w.me();
	// nobody's ground has no standing to keep
	auto liked = [&] { return sn.owner == Faction::None ? 0 : w.standing[size_t(sn.owner)]; };
	const int packets = adrift(), standing = liked();
	const size_t settled = w.settled.size();

	std::string playerBy;	///< set when the player's rig crashed
	for (const Combatant& c : b.units) {
		if (c.agent < 0) {
			if (!c.alive && !c.botnet && c.side == BattleSide::Coalition && sn.fleet > 0) {
				--sn.fleet;
				w.say(NewsKind::War, "A Coalition security daemon fell defending " + where + ".");
			}
			continue;
		}
		Agent& a = w.agents[size_t(c.agent)];
		a.hull = std::max(0, c.hull);
		a.mounts = c.mounts;
		a.modules = c.modules;
		a.corruption = c.corruption;
		refit(a);
		if (c.alive) continue;
		const Combatant* by = c.downedBy >= 0 ? &b.units[size_t(c.downedBy)] : nullptr;
		// the botnet's drones are yours: their kills are too
		Agent* killer = by && by->botnet ? &w.me() : by && by->agent >= 0 ? &w.agents[size_t(by->agent)] : nullptr;
		if (a.kind == AgentKind::Purger || a.kind == AgentKind::Pirate) {
			const bool yours = killer && (killer->kind == AgentKind::Player ||
				(killer->kind == AgentKind::Wingman && killer->leader == w.player));
			++(!yours ? rep.allies : a.kind == AgentKind::Purger ? rep.swarms : rep.blackhats);
			detail::deleted(w, a, killer, b.subnet);
		}
		else if (a.kind == AgentKind::Wingman) detail::wingDown(w, a, by ? by->name : std::string("hostile code"));
		else if (a.kind == AgentKind::Player) playerBy = by ? by->name : std::string("hostile code");
		else detail::retreat(w, a, by ? by->name : std::string("hostile code"));
	}
	// the player's crash last: the restore also takes back what the fight paid
	if (!playerBy.empty()) detail::retreat(w, w.me(), playerBy);
	detail::battleFragments(w, b);
	// what the player's Data-Siphon pulls out of the wrecks (not after a crash:
	// the rig came back from its snapshot)
	Agent& me = w.me();
	const RigBonus bonus = rigBonus(me);
	const bool crashed = !b.units[size_t(b.player)].alive;
	for (const Combatant& c : b.units) {
		if (crashed) break;
		if (c.alive || c.escaped || c.downedBy != b.player || c.agent < 0) continue;
		if (bonus.salvage > 0) {
			me.credits += bonus.salvage;
			rep.siphon += bonus.salvage;
			w.say(NewsKind::Player, "Your Data-Siphon salvages " + std::to_string(bonus.salvage) + " credits from " + c.name + ".");
		}
		if (w.rng.chance(bonus.relicChance)) {
			const Relic r = Relic(w.rng.below(kRelics));
			if (int(me.relics.size()) < kRelicSlots) {
				me.relics.push_back(r);
				rep.relics.push_back(relicName(r));
				refit(me);
				w.say(NewsKind::Player, std::string("A Zero-Day Relic falls out of ") + c.name + ": " + relicName(r) + " (" + relicEffect(r) + ").");
			} else {
				me.credits += relicPrice(r) / 2;
				rep.siphon += relicPrice(r) / 2;
				w.say(NewsKind::Player, std::string("No room for another relic: you sell the ") + relicName(r) + " on the spot.");
			}
		}
	}
	if (!crashed) {
		// a bounty contract finished by these kills reports itself (World::settled)
		int paid = 0, earned = 0, favour = 0;
		for (size_t i = settled; i < w.settled.size(); ++i) {
			const ContractNotice& n = w.settled[i];
			paid += n.credits;
			earned += n.xp;
			if (n.faction == sn.owner) favour += n.standing;
		}
		rep.bounty = me.credits - before.credits - rep.siphon - paid;
		rep.xp = me.xp - before.xp - earned;
		rep.fragments = me.fragments - before.fragments;
		rep.standing = sn.owner == Faction::None ? 0 : liked() - standing - favour;
		rep.packets = adrift() - packets;
	}
	// the player's own result last: the feed reads bottom up
	if (b.outcome == BattleOutcome::Won)
		w.say(NewsKind::Player, "You win the fight at " + where + " in " + std::to_string(rounds) + " round" + (rounds == 1 ? "" : "s") + ".");
	else if (b.outcome == BattleOutcome::Escaped)
		w.say(NewsKind::Player, "You break off from the fight at " + where + ". Jump out before the next cycle, or they engage again.");
}

} // namespace cr
