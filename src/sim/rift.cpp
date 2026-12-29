#include "sim/rift.h"
#include "sim/flight.h"
#include "sim/skills.h"
#include "sim/fitting.h"
#include "sim/internal.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

using detail::len;
using detail::norm;
constexpr float kShipRadius = detail::kRigRadius;

glm::vec2 rotate(glm::vec2 v, float a) { return { v.x * std::cos(a) - v.y * std::sin(a), v.x * std::sin(a) + v.y * std::cos(a) }; }

/// Past B the grades climb steeply: each one multiplies daemon hull by
/// kSteepHp and their hits by kSteepHit on top of the straight rise below.
constexpr int kSteepFrom = 4;	// B
constexpr float kSteepHp = 1.3f, kSteepHit = 1.08f;
constexpr float kSteepPay = 1.25f;	///< and its shards and cache credits by this
constexpr float kSteepSkill = 3.f;	///< rig power that once bought a grade past B buys a third of one
float steep(int grade, float per) { return std::pow(per, float(std::max(0, grade - kSteepFrom))); }

/// Tougher daemons in higher grades: hull F 1, D 1.4, B 1.8, then A 2.6, S 3.7, SS 5.3,
/// SSS 7.4; hits F 1, B 1.6, then A 1.89, S 2.2, SS 2.6, SSS 3.
float hpScale(int grade) { return (1.f + 0.2f * float(grade)) * steep(grade, kSteepHp); }
} // namespace
float detail::hitScale(int grade) { return (1.f + 0.15f * float(grade)) * steep(grade, kSteepHit); }
namespace {
using detail::hitScale;

/// A gun's hit in a rift. Rift guns aim anywhere, so the icebreaker and the frag
/// packet hit as hard as before battles gave them arcs (and more damage for them).
float riftDamage(const Mount& m)
{
	const float d = float(weaponDamage(m));
	switch (m.weapon) {
	case Weapon::Icebreaker: return d * 0.8f;		// 8 of the battle's 10
	case Weapon::FragPacket: return d * 11.f / 13.f;
	default: return d;
	}
}

/// A rig's damage a second in a rift, roughly, and how much it can take.
float rawFirepower(const Agent& a)
{
	float f = 0.f;
	for (const Mount& m : a.mounts) {
		if (!m.armed || m.broken()) continue;
		const float d = riftDamage(m);
		switch (m.weapon) {
		case Weapon::Icebreaker: f += d * 0.6f / 0.18f; break;
		case Weapon::FragPacket: f += d * 6.f * 0.45f / 0.7f * 0.6f; break;	// about 60% of the spread lands
		case Weapon::LogicBomb: f += d * 1.6f / 2.2f * 1.5f; break;			// the splash
		case Weapon::PurgeSpike:
		case Weapon::PurgeLance:
		case Weapon::HexSpike:
		case Weapon::PurgeMissile:
		case Weapon::PurgeShell: break;	// Purger weapons: never on a rig
		}
	}
	return f * rigBonus(a).damage * riftFireRate(a);	// a small core slows every gun
}
float rawToughness(const Agent& a) { return (float(a.maxHull) + 1.5f * float(a.maxFirewall)) / std::max(0.2f, riftDamageTaken(a)); }

// the starting rig's numbers: Mk I guns (on a Mk I core, which feeds them all), 120 hull, 30 firewall
constexpr float kStartFire = 72.f, kStartTough = 165.f;
constexpr float kRiftShortfall = 0.25f;		///< the part of an energy shortfall that slows the guns in a rift
constexpr float kStartGrade = 2.f;			///< the starting rig clears D rifts four times in five
constexpr float kGradesPerDoubling = 5.3f;	///< grades a doubling of riftPower adds (autopilot, 20 seeds)
constexpr float kCyclesPerGrade = 150.f;	///< the war's progress moves new rifts up a grade this often

void addEnemy(RiftRun& r, RiftFoe kind, glm::vec2 pos, float spawnIn)
{
	RiftEnemy e;
	e.kind = kind;
	e.pos = pos;
	e.id = r.nextId++;
	e.spawnIn = spawnIn;
	e.phase = r.rng.range(0.f, 6.28f);
	const float s = hpScale(r.grade);
	switch (kind) {
	case RiftFoe::Drone: e.maxHp = 16.f * s; e.radius = 0.55f; e.cooldown = 0.f; break;
	case RiftFoe::Turret:
		e.maxHp = 40.f * s;
		e.radius = 0.9f;
		e.cooldown = r.rng.range(0.6f, 1.6f);
		e.vel = norm(glm::vec2(r.rng.range(-1.f, 1.f), r.rng.range(-1.f, 1.f))) * 0.8f;
		break;
	case RiftFoe::Sentinel: e.maxHp = 100.f * s; e.radius = 1.2f; e.cooldown = r.rng.range(1.f, 2.f); break;
	case RiftFoe::Warden: e.maxHp = 450.f * s; e.radius = 2.f; e.cooldown = 2.f; break;
	case RiftFoe::Carrier:
		e.maxHp = 650.f * s;
		e.radius = 2.6f;
		e.cooldown = 2.5f;	// its first move: a launch
		e.maxShield = { 260.f * s, 200.f * s };	// the outer deflector, the inner barrier
		e.shield = e.maxShield;
		break;
	}
	e.hp = e.maxHp;
	r.enemies.push_back(e);
}

/// Somewhere inside the arena, away from the rig.
glm::vec2 spawnPoint(RiftRun& r)
{
	glm::vec2 best{ 0.f };
	float bestD = -1.f;
	for (int i = 0; i < 12; ++i) {
		const glm::vec2 p{ r.rng.range(-r.half.x + 1.5f, r.half.x - 1.5f), r.rng.range(-r.half.y + 1.5f, r.half.y - 1.5f) };
		const float d = len(p - r.pos);
		if (d > 10.f) return p;
		if (d > bestD) { bestD = d; best = p; }
	}
	return best;
}

/// The daemons of one wave, by RiftFoe. A Carrier rift's escort waves are a
/// standard rift's first ones; its last wave is the Carrier with a guard.
std::array<int, kRiftFoes> waveFoes(int g, int wave, RiftKind kind = RiftKind::Standard)
{
	const int more = g / 2;
	int drones = 0, turrets = 0, sentinels = 0, wardens = 0, carriers = 0;
	if (kind == RiftKind::Carrier && wave >= riftWaves(g, kind)) {
		carriers = 1;
		turrets = 1 + g / 3;
		sentinels = g >= 6 ? 1 : 0;
	}
	else if (wave == 1) { drones = 6 + more; turrets = 2 + (g >= 6); }
	else if (wave == 2) { drones = 5 + more; turrets = 2; sentinels = 1 + (g >= 5); }
	else if (wave == 3) { drones = 6 + more; turrets = 1 + (g >= 2); sentinels = 1 + (g >= 7); }
	else if (wave == 4) { drones = 3 + more; turrets = more; wardens = 1; }
	else { drones = 4 + more; sentinels = 2; wardens = 1 + (g >= 8); }
	return { drones, turrets, sentinels, wardens, carriers };
}

int shardValue(int grade, RiftFoe f)
{
	// halves: F 1x, D 2x, B 3x, then A 4.4x, S 6.3x, SS 8.8x, SSS 12.2x
	const float k = float(2 + grade) * steep(grade, kSteepPay);
	auto v = [&](int per) { return int(std::lround(float(per) * k)); };
	switch (f) {
	case RiftFoe::Drone: return v(4);
	case RiftFoe::Turret: return v(10);
	case RiftFoe::Sentinel: return v(25);
	case RiftFoe::Warden:
	case RiftFoe::Carrier: return v(125);
	}
	return 0;
}

/// Every daemon's shards in a run, before the boss's share is set.
int waveValue(int grade, RiftKind kind)
{
	int total = 0;
	for (int wave = 1; wave <= riftWaves(grade, kind); ++wave) {
		const std::array<int, kRiftFoes> n = waveFoes(grade, wave, kind);
		for (int f = 0; f < kRiftFoes; ++f) total += n[size_t(f)] * shardValue(grade, RiftFoe(f));
	}
	return total;
}

void startWave(RiftRun& r)
{
	++r.wave;
	r.waveAt = r.time;
	const std::array<int, kRiftFoes> n = waveFoes(r.grade, r.wave, r.kind);
	const bool last = r.wave >= r.waves;
	float delay = 0.9f;
	auto spawn = [&](RiftFoe kind) {
		for (int i = 0; i < n[size_t(kind)]; ++i) {
			addEnemy(r, kind, spawnPoint(r), delay);
			RiftEnemy& e = r.enemies.back();
			e.boss = last && kind == r.bossKind;
			if (e.boss && kind != RiftFoe::Carrier) {	// a standard rift's boss: one shield layer
				e.maxShield[0] = kBossShield * e.maxHp;
				e.shield[0] = e.maxShield[0];
			}
			delay += 0.12f;
		}
	};
	spawn(RiftFoe::Carrier);
	spawn(RiftFoe::Warden);
	spawn(RiftFoe::Sentinel);
	spawn(RiftFoe::Turret);
	spawn(RiftFoe::Drone);
	r.events.push_back({ RiftEvent::Type::Wave, glm::vec2(0.f) });
}

void fireHostile(RiftRun& r, glm::vec2 from, glm::vec2 dir, float speed, float damage)
{
	RiftBullet b;
	b.pos = from;
	b.vel = norm(dir) * speed;
	b.damage = damage * hitScale(r.grade);
	b.life = 4.f;
	b.radius = 0.28f;
	b.hostile = true;
	r.bullets.push_back(b);
}

void hurtRig(RiftRun& r, float damage)
{
	if (r.invulnerable > 0.f || r.over()) return;
	damage *= r.takenMul;
	const float onWall = std::min(r.firewall, damage);
	r.firewall -= onWall;
	r.hull -= damage - onWall;
	if (damage > onWall) ++r.hullHits;
	r.sinceHit = 0.f;
	r.invulnerable = 0.15f;
	r.events.push_back({ RiftEvent::Type::PlayerHit, r.pos });
	if (r.hull <= 0.f) {
		r.hull = 0.f;
		r.outcome = RiftOutcome::Crashed;
	}
}

constexpr float kMagnetRamp = 30.f;	///< units a second the won rift's pull gains each second
constexpr float kMagnetTop = 45.f;

void collect(RiftRun& r, RiftShard& s)
{
	if (s.life <= 0.f) return;
	r.shardCredits += s.value;
	if (s.boss) r.bossCredits += s.value;
	if (s.cache) r.cacheTaken = true;
	s.life = 0.f;
}

/// The boss's hoard bursts out of it: its share in a ring of shards, and the
/// cache with the last boss to fall.
void dropHoard(RiftRun& r, const RiftEnemy& e)
{
	constexpr int kPieces = 14;
	for (int k = 0; k < kPieces; ++k) {
		const float a = e.phase + 6.2832f * float(k) / float(kPieces);
		RiftShard s;
		s.pos = e.pos;
		s.vel = glm::vec2(std::cos(a), std::sin(a)) * (7.f + 3.f * float(k % 3));
		s.value = r.bossShare / kPieces + (k == 0 ? r.bossShare % kPieces : 0);
		s.life = 1e9f;
		s.boss = true;
		r.shards.push_back(s);
	}
	const bool lastBoss = std::none_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& o) { return o.alive && o.boss; });
	if (lastBoss) {
		RiftShard c;
		c.pos = e.pos;
		c.life = 1e9f;
		c.cache = true;
		r.shards.push_back(c);
	}
}

/// `shieldMul`: how hard the hit lands on a shield (logic-bombs' splash overloads it);
/// `from`: where the shot met the daemon, for the shield's ripple.
void hurtEnemy(RiftRun& r, RiftEnemy& e, float damage, bool drops = true, float shieldMul = 1.f, glm::vec2 from = glm::vec2(1e9f))
{
	if (!e.active()) return;
	e.sinceHit = 0.f;
	if (const int layer = e.shieldLayer(); layer >= 0) {
		// the outermost layer up soaks the whole hit and ripples where it met it;
		// once broken it stays down a while, and the next layer takes the hits
		float& sh = e.shield[size_t(layer)];
		sh -= damage * shieldMul;
		const glm::vec2 at = from.x > 1e8f ? e.pos + norm(r.pos - e.pos) * e.radius : from;
		RiftEvent ev{ RiftEvent::Type::ShieldHit, e.pos, e.kind, at, layer };
		r.events.push_back(ev);
		if (sh <= 0.f) {
			sh = 0.f;
			e.shieldDown[size_t(layer)] = kShieldDown;
			ev.type = RiftEvent::Type::ShieldBreak;
			r.events.push_back(ev);
			// the Carrier's fury rises; it hits back on its own turn (a shot from
			// here could land in r.bullets while the caller walks it)
			if (e.kind == RiftFoe::Carrier && e.fury < kCarrierFury) {
				++e.fury;
				e.furyAt = r.time;
				e.lashOut = true;
				r.events.push_back({ RiftEvent::Type::Fury, e.pos, e.kind, e.pos, e.fury });
			}
		}
		return;
	}
	e.hp -= damage;
	e.flash = 0.1f;
	r.events.push_back({ RiftEvent::Type::Hit, e.pos, e.kind });
	if (e.hp > 0.f) return;
	e.alive = false;
	++r.kills;
	++r.killsBy[size_t(e.kind)];
	r.events.push_back({ RiftEvent::Type::Kill, e.pos, e.kind });
	if (e.kind == RiftFoe::Carrier)
		// its drones lose their link and drop dead
		for (RiftEnemy& o : r.enemies)
			if (o.alive && o.summoned) {
				o.alive = false;
				r.events.push_back({ RiftEvent::Type::Kill, o.pos, o.kind });
			}
	if (!drops || !r.drops || e.summoned) return;
	if (e.boss) dropHoard(r, e);
	else r.shards.push_back({ e.pos, glm::vec2(0.f), std::max(1, int(std::lround(float(shardValue(r.grade, e.kind)) * r.shardScale))), 10.f });
}

RiftEnemy* enemyById(RiftRun& r, int id)
{
	for (RiftEnemy& e : r.enemies)
		if (e.id == id && e.active()) return &e;
	return nullptr;
}

/// The active enemy nearest to a point, or null.
const RiftEnemy* nearest(const RiftRun& r, glm::vec2 p)
{
	const RiftEnemy* best = nullptr;
	float bestD = 1e9f;
	for (const RiftEnemy& e : r.enemies) {
		if (!e.active()) continue;
		const float d = len(e.pos - p);
		if (d < bestD) { bestD = d; best = &e; }
	}
	return best;
}

void fireGuns(RiftRun& r, const RiftInput& in)
{
	const glm::vec2 dir = norm(in.aim - r.pos);
	if (len(dir) > 0.f) r.facing = dir;
	for (RiftGun& g : r.guns) {
		if (g.cooldown > 0.f) continue;
		const Mount m{ g.weapon, g.tier };
		const float dmg = riftDamage(m) * r.damageMul;
		switch (g.weapon) {
		case Weapon::Icebreaker: {
			if (!in.fire) break;
			RiftBullet b;
			b.pos = r.pos + r.facing * 0.7f;
			b.vel = r.facing * 38.f;
			b.damage = dmg * 0.6f;
			b.life = 0.75f;
			b.radius = 0.25f;
			b.weapon = g.weapon;
			r.bullets.push_back(b);
			g.cooldown = 0.18f * r.reloadMul;
			++g.shots;
			break;
		}
		case Weapon::FragPacket: {
			if (!in.fire) break;
			for (int k = 0; k < 6; ++k) {
				RiftBullet b;
				b.pos = r.pos + r.facing * 0.6f;
				b.vel = rotate(r.facing, -0.35f + 0.14f * float(k)) * 26.f;
				b.damage = dmg * 0.45f;
				b.life = 0.32f;
				b.radius = 0.3f;
				b.weapon = g.weapon;
				r.bullets.push_back(b);
			}
			g.cooldown = 0.7f * r.reloadMul;
			++g.shots;
			break;
		}
		case Weapon::LogicBomb: {
			if (!in.bomb) break;
			const RiftEnemy* t = nearest(r, in.aim);
			RiftBullet b;
			b.pos = r.pos + r.facing * 0.6f;
			b.vel = r.facing * 10.f;
			b.damage = dmg * 1.6f;
			b.life = 3.f;
			b.radius = 0.35f;
			b.splash = 3.f;
			b.homing = true;
			b.target = t ? t->id : -1;
			b.weapon = g.weapon;
			r.bullets.push_back(b);
			r.events.push_back({ RiftEvent::Type::Bomb, b.pos });
			g.cooldown = 2.2f * r.reloadMul;
			++g.shots;
			break;
		}
		case Weapon::PurgeSpike:
		case Weapon::PurgeLance:
		case Weapon::HexSpike:
		case Weapon::PurgeMissile:
		case Weapon::PurgeShell: break;
		}
	}
}

/// A shielded daemon's layers (a Carrier's two, a boss's one): each broken layer reboots at
/// kShieldReboot once its window closes, and every layer regrows whenever nothing has hit
/// the daemon for a while.
void tickShields(RiftEnemy& e, float dt)
{
	e.sinceHit += dt;
	for (int i = 0; i < kShieldLayers; ++i) {
		const float top = e.maxShield[size_t(i)];
		if (top <= 0.f) continue;
		float& down = e.shieldDown[size_t(i)];
		float& sh = e.shield[size_t(i)];
		if (down > 0.f && (down -= dt) <= 0.f) {
			down = 0.f;
			sh = std::max(sh, kShieldReboot * top);
		}
		if (down <= 0.f && e.sinceHit > kShieldQuiet) sh = std::min(top, sh + kShieldRegen * top * dt);
	}
}

void thinkEnemy(RiftRun& r, RiftEnemy& e, float dt)
{
	// its target: the rig, or the lure while there is one
	const glm::vec2 toRig = (r.lure ? r.lure->pos : r.pos) - e.pos;
	const glm::vec2 lead = r.lure ? glm::vec2(0.f) : r.vel;
	const float d = len(toRig);
	const glm::vec2 dir = norm(toRig);
	const glm::vec2 way = e.goal ? norm(*e.goal - e.pos) : dir;	// round a wall, if one stands between
	const bool sees = d <= r.sight && detail::clearLine(r.walls, e.pos, e.pos + toRig);
	e.phase += dt;
	e.cooldown -= dt;
	if (e.shielded()) tickShields(e, dt);
	switch (e.kind) {
	case RiftFoe::Drone: {
		const float speed = 7.8f + 0.4f * float(r.grade);
		const glm::vec2 wobble = rotate(way, std::sin(e.phase * 3.f) * 0.6f);
		e.vel = glm::mix(e.vel, wobble * speed, std::min(1.f, dt * 3.f));
		break;
	}
	case RiftFoe::Turret:
		if (e.cooldown <= 0.f && sees) {
			fireHostile(r, e.pos + dir * e.radius, toRig + lead * (d / 15.f) * 0.5f, 15.f, 10.f);
			e.cooldown = 1.1f;
		}
		break;
	case RiftFoe::Sentinel: {
		// circle the rig at a distance
		const glm::vec2 tangent{ -dir.y, dir.x };
		const float radial = (d - 9.f) * 0.8f;
		e.vel = glm::mix(e.vel, e.goal ? way * 5.f : tangent * 4.f + dir * std::min(radial, r.walls.empty() ? 1e9f : 6.f), std::min(1.f, dt * 2.f));
		if (e.cooldown <= 0.f && sees) {
			const int side = r.grade >= 7 ? 3 : r.grade >= 2 ? 2 : 1;
			for (int k = -side; k <= side; ++k) fireHostile(r, e.pos + dir * e.radius, rotate(toRig, 0.22f * float(k)), 13.f, 9.f);
			e.cooldown = 1.6f;
		}
		break;
	}
	case RiftFoe::Warden: {
		e.vel = glm::mix(e.vel, norm((r.anchor - e.pos) * 0.3f + toRig * 0.1f) * 1.5f, std::min(1.f, dt));
		const bool angry = e.hp < e.maxHp * 0.5f;
		if (e.cooldown <= 0.f && sees) {
			const int n = r.grade >= 4 ? 12 : 14;
			for (int k = 0; k < n; ++k) {
				const float a = e.phase * 0.7f + 6.2832f * float(k) / float(n);
				fireHostile(r, e.pos, { std::cos(a), std::sin(a) }, 10.f, 10.f);
			}
			e.cooldown = angry ? 1.1f : 1.6f;
		}
		// it calls drones in now and then
		if (std::fmod(e.phase, 5.f) < dt) {
			r.callIns.push_back(e.pos);	// added after the daemons' turn: `e` lives in r.enemies
		}
		break;
	}
	case RiftFoe::Carrier: {
		// it hangs back at range and turns slowly; it holds still while a shockwave charges
		const glm::vec2 tangent{ -dir.y, dir.x };
		const float radial = std::clamp((d - 11.f) * 0.5f, -2.5f, 2.5f);
		e.vel = glm::mix(e.vel, e.charge > 0.f ? glm::vec2(0.f) : tangent * 1.2f + dir * radial, std::min(1.f, dt * 2.f));
		const bool angry = e.hp < e.maxHp * 0.5f;
		const int fury = e.fury;
		// a layer just broke: a ring of shots at once, and the next attack comes sooner
		if (e.lashOut) {
			e.lashOut = false;
			const int n = 8 + r.grade + 2 * fury;
			for (int k = 0; k < n; ++k) {
				const float a = e.phase + 1.3f + 6.2832f * float(k) / float(n);
				fireHostile(r, e.pos, { std::cos(a), std::sin(a) }, 8.f, 6.f);
			}
			r.events.push_back({ RiftEvent::Type::Radial, e.pos, e.kind });
			e.cooldown = std::min(e.cooldown, 0.8f);
		}
		// a charged shockwave goes off; from fury 3 a second one follows, its gaps elsewhere
		if (e.charge > 0.f && (e.charge -= dt) <= 0.f) {
			e.charge = 0.f;
			r.shocks.push_back({ e.pos, e.radius, 12.f * hitScale(r.grade) * (1.f + 0.1f * float(fury)), e.gapAt });
			r.events.push_back({ RiftEvent::Type::Shock, e.pos, e.kind });
			if (fury >= 3 && !e.echo) {
				e.echo = true;
				e.charge = 0.9f;
				e.gapAt += 3.1416f / float(kShockGaps) + r.rng.range(-0.4f, 0.4f);
				r.events.push_back({ RiftEvent::Type::ShockCharge, e.pos, e.kind });
			} else e.echo = false;
		}
		// the attack cycle: launch drones, a ring of shots, a shockwave, homing rockets
		if (e.cooldown > 0.f || e.charge > 0.f) break;
		const float gap = (angry ? 1.8f : 2.4f) * (1.f - 0.06f * float(fury));
		switch (e.move) {
		case CarrierMove::Launch: {
			const int flying = int(std::count_if(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& o) { return o.alive && o.summoned; }));
			if (flying < 8 + r.grade) r.launches.push_back(e.pos);	// after the daemons' turn, as call-ins
			break;
		}
		case CarrierMove::Radial: {
			// a ring of slow shots, and a second, slower one between them once it is hurt
			// or at fury 2; fury packs the rings tighter
			const int n = 14 + r.grade + fury;
			for (int ring = 0; ring < (angry || fury >= 2 ? 2 : 1); ++ring)
				for (int k = 0; k < n; ++k) {
					const float a = e.phase + 6.2832f * (float(k) + 0.5f * float(ring)) / float(n);
					fireHostile(r, e.pos, { std::cos(a), std::sin(a) }, ring ? 6.5f : 9.f, 6.f);
				}
			r.events.push_back({ RiftEvent::Type::Radial, e.pos, e.kind });
			break;
		}
		case CarrierMove::Shockwave:
			e.charge = kShockCharge;	// a warning first: the rig has a moment to reach a gap
			e.gapAt = r.rng.range(0.f, 6.2832f);
			r.events.push_back({ RiftEvent::Type::ShockCharge, e.pos, e.kind });
			break;
		case CarrierMove::Rockets: {
			// a wave out of the stern; each swings round to strike the rig from behind or
			// from a side, their bearings spread from one side round the tail to the other
			const int n = 4 + r.grade / 3 + (angry ? 1 : 0) + fury;
			for (int k = 0; k < n; ++k) {
				RiftBullet b;
				const glm::vec2 out = rotate(-dir, (float(k) - 0.5f * float(n - 1)) * std::min(0.6f, 3.f / float(n)));
				b.pos = e.pos + out * e.radius;
				b.vel = out * 7.6f;
				b.damage = kRocketDamage * hitScale(r.grade);
				b.life = 7.f;
				b.radius = 0.35f;
				b.hostile = true;
				b.homing = true;
				b.approach = 1.5708f + 3.1416f * (float(k) + 0.5f) / float(n);
				r.bullets.push_back(b);
			}
			r.events.push_back({ RiftEvent::Type::Rockets, e.pos, e.kind });
			break;
		}
		}
		e.move = CarrierMove((int(e.move) + 1) % kCarrierMoves);
		e.cooldown = gap;
		break;
	}
	}
	e.pos += e.vel * dt;
	const glm::vec2 lim = r.half - glm::vec2(e.radius);
	if (std::abs(e.pos.x) > lim.x) { e.pos.x = std::clamp(e.pos.x, -lim.x, lim.x); e.vel.x = -e.vel.x; }
	if (std::abs(e.pos.y) > lim.y) { e.pos.y = std::clamp(e.pos.y, -lim.y, lim.y); e.vel.y = -e.vel.y; }
	if (!r.walls.empty()) e.pos = detail::pushOut(r.walls, e.pos, e.radius);
}

} // namespace

float nearestShockGap(float gapAt, glm::vec2 dir)
{
	const float a = std::atan2(dir.y, dir.x);
	const float step = 6.2832f / float(kShockGaps);
	float best = gapAt, bestD = 1e9f;
	for (int k = 0; k < kShockGaps; ++k) {
		const float g = gapAt + step * float(k);
		const float d = std::abs(std::remainder(a - g, 6.2832f));
		if (d < bestD) { bestD = d; best = g; }
	}
	return best;
}

bool inShockGap(float gapAt, glm::vec2 dir)
{
	const float a = std::atan2(dir.y, dir.x);
	return std::abs(std::remainder(a - nearestShockGap(gapAt, dir), 6.2832f)) < 0.5f * kShockGapWidth;
}

const char* foeName(RiftFoe f)
{
	switch (f) {
	case RiftFoe::Drone: return "drone";
	case RiftFoe::Turret: return "turret";
	case RiftFoe::Sentinel: return "sentinel";
	case RiftFoe::Warden: return "Warden";
	case RiftFoe::Carrier: return "Carrier";
	}
	return "?";
}

int riftIn(const World& w, int subnet)
{
	for (int i = 0; i < int(w.rifts.size()); ++i)
		if (w.rifts[size_t(i)].subnet == subnet) return i;
	return -1;
}

const char* gradeName(int grade)
{
	static const char* names[kRiftGrades] = { "F", "E", "D", "C", "B", "A", "S", "SS", "SSS" };
	return names[std::clamp(grade, 0, kRiftGrades - 1)];
}

int parseGrade(const std::string& s)
{
	for (int g = 0; g < kRiftGrades; ++g) {
		std::string n = gradeName(g);
		if (s.size() == n.size() && std::equal(s.begin(), s.end(), n.begin(), [](char a, char b) { return std::toupper((unsigned char)a) == b; }))
			return g;
	}
	if (!s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }) && s.size() < 3) {
		const int g = std::stoi(s);
		if (g < kRiftGrades) return g;
	}
	return -1;
}

float riftFireRate(const Agent& a)
{
	Agent clean = a;
	clean.corruption = 0.f;
	const float fed = fireRate(clean);
	return 1.f - kRiftShortfall * (1.f - fed) - (fed - fireRate(a));
}

float riftPower(const Agent& a)
{
	const float fire = std::max(0.05f, rawFirepower(a) / kStartFire);
	const float tough = std::max(0.05f, rawToughness(a) / kStartTough);
	return std::pow(fire, 0.6f) * std::pow(tough, 0.4f);
}

int riftSkill(const Agent& a)
{
	float g = kStartGrade + kGradesPerDoubling * std::log2(riftPower(a));
	if (g > float(kSteepFrom)) g = float(kSteepFrom) + (g - float(kSteepFrom)) / kSteepSkill;	// the steep grades cost more
	return std::clamp(int(std::lround(g)), 0, kRiftGrades - 1);
}

int riftRating(const World& w, const Agent& a)
{
	return std::clamp(riftSkill(a) + int(float(w.cycle) / kCyclesPerGrade), 0, kRiftGrades - 1);
}

const char* riskName(int grade, int rating)
{
	const int d = grade - rating;
	return d <= -1 ? "easy" : d == 0 ? "fair" : d <= 2 ? "hard" : "deadly";
}

RiftCache riftCache(int grade)
{
	RiftCache c;
	c.relicOdds = std::min(0.95f, 0.4f + 0.125f * float(grade));
	c.moduleMark = grade >= 2 ? 3 : 2;
	c.credits = grade >= 3 ? int(std::lround(250.f * float(grade - 2) * steep(grade, kSteepPay))) : 0;
	c.both = grade >= 6;
	return c;
}

int riftWaves(int grade, RiftKind kind)
{
	if (kind == RiftKind::Carrier) return grade >= 4 ? 3 : 2;
	return grade >= 6 ? 5 : grade >= 2 ? 4 : 3;
}

int riftShardTotal(int grade, RiftKind kind)
{
	const int standard = waveValue(grade, RiftKind::Standard);
	return kind == RiftKind::Carrier ? int(std::lround(kCarrierPay * float(standard))) : standard;
}

RiftFoe riftBossKind(int grade, RiftKind kind)
{
	if (kind == RiftKind::Carrier) return RiftFoe::Carrier;
	return waveFoes(grade, riftWaves(grade))[size_t(RiftFoe::Warden)] > 0 ? RiftFoe::Warden : RiftFoe::Sentinel;
}

int riftCores(int grade) { return 2 + std::clamp(grade, 0, kRiftGrades - 1) / 2; }

int riftXp(int grade) { return 50 * (grade + 2); }

bool cacheRelicFits(const Agent& a) { return int(a.relics.size()) < kRelicSlots; }

bool cacheModuleFits(const Agent& a) { return a.chassis >= 0 && int(a.modules.size()) < chassisSpec(a.chassis).slots; }

const char* riftKindName(RiftKind k) { return k == RiftKind::Carrier ? "Carrier rift" : "Zero-Day Rift"; }

int openRift(World& w, int subnet, int grade, int cycles, RiftKind kind)
{
	const int existing = riftIn(w, subnet);
	if (existing >= 0) return existing;
	w.rifts.push_back({ subnet, std::clamp(grade, 0, kRiftGrades - 1), cycles, kind });
	reveal(w, subnet);	// its signal shows on the player's charts
	return int(w.rifts.size()) - 1;
}

bool canDive(const World& w, std::string* why)
{
	auto no = [&](const char* m) {
		if (why) *why = m;
		return false;
	};
	const Agent& me = w.me();
	if (!me.alive) return no("rig offline");
	if (me.travelling()) return no("in transit");
	if (me.downTurns > 0) return no("rig still patching up");
	if (w.pendingBattle >= 0) return no("hostiles first");
	if (riftIn(w, me.subnet) < 0) return no("no rift here");
	return true;
}

RiftRun startRift(World& w)
{
	Agent& me = w.me();
	const int index = riftIn(w, me.subnet);
	RiftRun r;
	r.subnet = me.subnet;
	r.grade = index >= 0 ? w.rifts[size_t(index)].grade : 0;
	r.kind = index >= 0 ? w.rifts[size_t(index)].kind : RiftKind::Standard;
	if (index >= 0) w.rifts.erase(w.rifts.begin() + index);
	detail::leaveDock(w, me);
	r.rng = Rng(w.rng.next());
	r.waves = riftWaves(r.grade, r.kind);
	// the boss carries kRiftBossShare of the run's shards; every other daemon shares the rest
	r.shardTotal = riftShardTotal(r.grade, r.kind);
	r.bossKind = riftBossKind(r.grade, r.kind);
	const int bosses = waveFoes(r.grade, r.waves, r.kind)[size_t(r.bossKind)];
	const float bossPot = kRiftBossShare * float(r.shardTotal);
	r.bossShare = int(std::lround(bossPot / float(bosses)));
	const int others = waveValue(r.grade, r.kind) - bosses * shardValue(r.grade, r.bossKind);
	r.shardScale = others > 0 ? (float(r.shardTotal) - bossPot) / float(others) : 0.f;
	r.collapseAt = r.kind == RiftKind::Carrier ? 95.f + 12.f * float(r.grade) + (r.waves == 3 ? 10.f : 0.f)
											   : 70.f + 10.f * float(r.grade) + (r.waves == 5 ? 15.f : 0.f);
	detail::fitRig(r, w);
	return r;
}

namespace detail {

void fitRig(RiftRun& r, const World& w)
{
	const Agent& me = w.me();
	r.chassis = me.chassis;
	r.corruption = me.corruption;
	r.hull = r.hullAtStart = float(me.hull);
	r.maxHull = float(me.maxHull);
	r.maxFirewall = r.firewall = float(me.maxFirewall);
	r.speed = 10.f + 1.2f * me.speed;
	const RigBonus bonus = rigBonus(me);
	r.damageMul = bonus.damage;
	r.takenMul = riftDamageTaken(me);
	r.patchRate = 0.25f * float(bonus.patchPerRound);
	r.reloadMul = 1.f / std::max(0.1f, riftFireRate(me));
	r.magnet = 4.f + 2.f * moduleStrength(me, ModuleKind::DataSiphon);
	for (int i = 0; i < int(me.mounts.size()); ++i) {
		const Mount& m = me.mounts[size_t(i)];
		if (!m.armed || m.broken()) continue;
		r.guns.push_back({ m.weapon, m.tier, i, 0.f, 0 });
	}
}

void applyWear(World& w, const RiftRun& r)
{
	Agent& me = w.me();
	// wear from firing, as in battles
	for (const RiftGun& g : r.guns)
		if (g.mount >= 0 && g.mount < int(me.mounts.size()))
			me.mounts[size_t(g.mount)].wear = std::min(1.f, me.mounts[size_t(g.mount)].wear + float(g.shots) * weaponSpec(g.weapon).wearPerShot * 0.1f * wearFactor(me));
}

RiftEnemy& spawnDaemon(RiftRun& r, RiftFoe kind, glm::vec2 pos, float spawnIn)
{
	addEnemy(r, kind, pos, spawnIn);
	return r.enemies.back();
}

int livingDaemons(const RiftRun& r)
{
	return int(std::count_if(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.alive; }));
}

bool clearLine(const std::vector<FlightWall>& walls, glm::vec2 a, glm::vec2 b)
{
	const glm::vec2 d = b - a;
	for (const FlightWall& w : walls) {
		// the part of the line between each pair of the wall's sides
		float from = 0.f, to = 1.f;
		for (int k = 0; k < 2 && from <= to; ++k) {
			if (std::abs(d[k]) < 1e-6f) {
				if (a[k] <= w.lo[k] || a[k] >= w.hi[k]) to = -1.f;
				continue;
			}
			const float u = (w.lo[k] - a[k]) / d[k], v = (w.hi[k] - a[k]) / d[k];
			from = std::max(from, std::min(u, v));
			to = std::min(to, std::max(u, v));
		}
		if (from <= to) return false;
	}
	return true;
}

bool inWall(const std::vector<FlightWall>& walls, glm::vec2 p, float radius)
{
	return std::any_of(walls.begin(), walls.end(), [&](const FlightWall& w) {
		const glm::vec2 off = p - glm::clamp(p, w.lo, w.hi);
		return off.x * off.x + off.y * off.y <= radius * radius;
	});
}

glm::vec2 pushOut(const std::vector<FlightWall>& walls, glm::vec2 p, float radius)
{
	for (const FlightWall& w : walls) {
		const glm::vec2 near = glm::clamp(p, w.lo, w.hi);
		const float d = len(p - near);
		if (d >= radius) continue;
		if (d > 1e-5f) {
			p = near + (p - near) / d * radius;
			continue;
		}
		// the centre is inside: out by the nearest side
		const float sides[4] = { p.x - w.lo.x, w.hi.x - p.x, p.y - w.lo.y, w.hi.y - p.y };
		switch (std::min_element(sides, sides + 4) - sides) {
		case 0: p.x = w.lo.x - radius; break;
		case 1: p.x = w.hi.x + radius; break;
		case 2: p.y = w.lo.y - radius; break;
		default: p.y = w.hi.y + radius; break;
		}
	}
	return p;
}

void stepRig(RiftRun& r, const RiftInput& in)
{
	const float dt = kRiftStep;
	r.time += dt;
	r.sinceHit += dt;
	r.invulnerable = std::max(0.f, r.invulnerable - dt);

	// the rig
	glm::vec2 move = in.move;
	if (len(move) > 1.f) move = norm(move);
	r.vel = glm::mix(r.vel, move * r.speed, 1.f - std::exp(-12.f * dt));
	r.pos += r.vel * dt;
	r.pos = glm::clamp(r.pos, -r.half + glm::vec2(kShipRadius), r.half - glm::vec2(kShipRadius));
	if (!r.walls.empty()) r.pos = pushOut(r.walls, r.pos, kShipRadius);
	r.hull = std::min(r.maxHull, r.hull + r.patchRate * dt);
	if (r.sinceHit > 2.f) r.firewall = std::min(r.maxFirewall, r.firewall + r.maxFirewall * 0.15f * dt);
	for (RiftGun& g : r.guns) g.cooldown -= dt;
	fireGuns(r, in);
}

void stepDaemons(RiftRun& r)
{
	const float dt = kRiftStep;
	// daemons
	for (size_t i = 0; i < r.enemies.size(); ++i) {
		RiftEnemy& e = r.enemies[i];
		if (!e.alive) continue;
		e.flash = std::max(0.f, e.flash - dt);
		if (e.spawnIn > 0.f) {
			e.spawnIn -= dt;
			continue;
		}
		thinkEnemy(r, r.enemies[i], dt);
		RiftEnemy& me = r.enemies[i];
		if (r.lure && me.kind == RiftFoe::Drone && len(me.pos - r.lure->pos) < me.radius + r.lure->radius) {
			// it bursts on the lure: nobody's kill
			r.lure->hull -= 8.f * hitScale(r.grade);
			me.alive = false;
			r.events.push_back({ RiftEvent::Type::Kill, me.pos, me.kind });
			continue;
		}
		const float d = len(me.pos - r.pos);
		if (d < me.radius + kShipRadius) {
			if (me.kind == RiftFoe::Drone) {
				hurtRig(r, 8.f * hitScale(r.grade));
				me.hp = 0.f;
				hurtEnemy(r, me, 1.f, false);
			} else {
				hurtRig(r, 6.f * hitScale(r.grade));
				r.pos += norm(r.pos - me.pos) * (me.radius + kShipRadius - d);
			}
		}
	}

	// the drones a Warden called in
	for (const glm::vec2 at : r.callIns)
		for (const float side : { 1.f, -1.f }) {
			if (livingDaemons(r) >= r.maxDaemons) break;
			addEnemy(r, RiftFoe::Drone, at + glm::vec2(2.5f * side, 0.f), 0.6f);
			r.enemies.back().summoned = true;
		}
	r.callIns.clear();
	// the drones a Carrier's bay launched, in a ring round it
	for (const glm::vec2 at : r.launches) {
		const int n = 3 + r.grade / 3;
		for (int k = 0; k < n; ++k) {
			const float a = r.time + 6.2832f * float(k) / float(n);
			addEnemy(r, RiftFoe::Drone, at + glm::vec2(std::cos(a), std::sin(a)) * 3.f, 0.5f);
			r.enemies.back().summoned = true;
		}
		r.events.push_back({ RiftEvent::Type::Launch, at, RiftFoe::Carrier });
	}
	r.launches.clear();

	// shockwaves: a growing ring that hits the rig once as it passes
	for (RiftShock& s : r.shocks) {
		s.radius += kShockSpeed * dt;
		if (!s.hitRig && s.radius <= kShockReach && std::abs(len(r.pos - s.pos) - s.radius) < 0.6f + kShipRadius &&
			!inShockGap(s.gapAt, r.pos - s.pos)) {
			s.hitRig = true;
			hurtRig(r, s.damage);
		}
	}
	r.shocks.erase(std::remove_if(r.shocks.begin(), r.shocks.end(), [](const RiftShock& s) { return s.radius > kShockReach; }), r.shocks.end());
}

void stepShots(RiftRun& r)
{
	const float dt = kRiftStep;
	for (RiftBullet& b : r.bullets) {
		if (b.life <= 0.f) continue;
		b.life -= dt;
		if (b.homing && b.hostile) {
			// a Carrier's rocket: it swings round to its bearing behind or beside the rig,
			// then dives in; it turns wide, so the rig can outrun its turn or shoot it down
			const glm::vec2 nose = norm(r.facing), off = b.pos - r.pos, post = r.pos + rotate(nose, b.approach) * kRocketSwing;
			const float d = len(off);
			// it dives once it reaches its post, or once it is past the rig's beam and close
			if (!b.diving && (len(post - b.pos) < 1.5f || (glm::dot(off, nose) < 0.2f * d && d < 0.8f * kRocketSwing))) b.diving = true;
			glm::vec2 want = norm((b.diving ? r.pos : post) - b.pos);
			if (!b.diving && d < kRocketSwing) want = norm(want + norm(off) * (1.f - d / kRocketSwing) * 2.f);	// round the rig, not past its nose
			b.vel = glm::mix(b.vel, want * kRocketSpeed, std::min(1.f, dt * (b.diving ? 2.5f : 2.2f)));
		} else if (b.homing) {
			const RiftEnemy* t = enemyById(r, b.target);
			if (!t) {
				t = nearest(r, b.pos);
				b.target = t ? t->id : -1;
			}
			const glm::vec2 want = t ? norm(t->pos - b.pos) * 20.f : b.vel;
			b.vel = glm::mix(b.vel, want, std::min(1.f, dt * 4.f));
		}
		b.pos += b.vel * dt;
		if (std::abs(b.pos.x) > r.half.x + 1.f || std::abs(b.pos.y) > r.half.y + 1.f) {
			b.life = 0.f;
			continue;
		}
		if (!r.walls.empty() && inWall(r.walls, b.pos, 0.f)) {
			b.life = 0.f;
			continue;
		}
		if (b.hostile) {
			if (r.lure && len(b.pos - r.lure->pos) < b.radius + r.lure->radius) {
				r.lure->hull -= b.damage;
				b.life = 0.f;
				continue;
			}
			if (len(b.pos - r.pos) < b.radius + kShipRadius) {
				hurtRig(r, b.damage);
				b.life = 0.f;
			}
			continue;
		}
		// the rig's shots bring rockets down
		for (RiftBullet& o : r.bullets)
			if (o.life > 0.f && o.hostile && o.homing && len(o.pos - b.pos) < o.radius + b.radius + 0.15f) {
				o.life = 0.f;
				if (b.splash <= 0.f) b.life = 0.f;
				r.events.push_back({ RiftEvent::Type::RocketDown, o.pos });
			}
		if (b.life <= 0.f) continue;
		for (RiftEnemy& e : r.enemies) {
			if (!e.active() || len(e.pos - b.pos) > e.radius + b.radius) continue;
			if (b.splash > 0.f) {
				r.events.push_back({ RiftEvent::Type::Blast, b.pos });
				for (RiftEnemy& o : r.enemies)
					if (o.active() && len(o.pos - b.pos) < b.splash + o.radius) hurtEnemy(r, o, b.damage, true, 2.f, b.pos);
			} else {
				hurtEnemy(r, e, b.damage, true, 1.f, b.pos);
			}
			b.life = 0.f;
			break;
		}
	}
	r.bullets.erase(std::remove_if(r.bullets.begin(), r.bullets.end(), [](const RiftBullet& b) { return b.life <= 0.f; }), r.bullets.end());
}

void dodge(const RiftRun& r, glm::vec2& move)
{
	// drones close in: get away; hostile shots on the way: step aside
	for (const RiftEnemy& e : r.enemies)
		if (e.active() && e.kind == RiftFoe::Drone && len(e.pos - r.pos) < 3.f) move += norm(r.pos - e.pos) * 1.2f;
	for (const RiftBullet& b : r.bullets) {
		if (!b.hostile) continue;
		const glm::vec2 rel = r.pos - b.pos;
		const float d = len(rel);
		if (d > 2.5f || glm::dot(b.vel, rel) <= 0.f) continue;
		const glm::vec2 side = norm(glm::vec2(-b.vel.y, b.vel.x));
		move += side * (glm::dot(side, rel) >= 0.f ? 1.f : -1.f) * (2.5f - d) * 0.4f;
	}
}

} // namespace detail

void riftStep(RiftRun& r, const RiftInput& in)
{
	if (r.over()) return;
	const float dt = kRiftStep;
	detail::stepRig(r, in);

	// waves
	const bool clear = std::none_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.alive; });
	if (clear && !r.exitOpen) {
		if (r.wave >= r.waves) {
			r.exitOpen = true;
			r.won = true;
			r.wonAt = r.time;
			r.events.push_back({ RiftEvent::Type::ExitOpen, glm::vec2(0.f) });
		} else if ((r.waveDelay -= dt) <= 0.f) {
			r.enemies.clear();
			startWave(r);
			r.waveDelay = 2.f;
		}
	}

	detail::stepDaemons(r);
	detail::stepShots(r);

	// shards fly to the rig: when it comes close, and all of them, faster and
	// faster, once the rift is won
	for (RiftShard& s : r.shards) {
		s.life -= dt;
		if (s.life <= 0.f) {
			r.faded += s.value;	// nobody picked it up in time
			continue;
		}
		s.pos += s.vel * dt;
		s.vel *= std::exp(-3.f * dt);
		s.pos = glm::clamp(s.pos, -r.half, r.half);
		const glm::vec2 to = r.pos - s.pos;
		const float d = len(to);
		if (r.won) {
			const float pull = std::min(kMagnetTop, 6.f + kMagnetRamp * (r.time - r.wonAt));
			s.pos += norm(to) * std::min(d, pull * dt);
			s.vel *= std::exp(-6.f * dt);
		} else if (d < r.magnet) {
			s.pos += norm(to) * std::min(d, 18.f * dt);
		}
		if (len(r.pos - s.pos) < 0.8f) {
			collect(r, s);
			r.events.push_back({ RiftEvent::Type::Shard, s.pos });
		}
	}
	r.shards.erase(std::remove_if(r.shards.begin(), r.shards.end(), [](const RiftShard& s) { return s.life <= 0.f; }), r.shards.end());

	if (r.over()) return;
	if (r.exitOpen && r.shards.empty() && len(r.pos) < 1.4f) r.outcome = RiftOutcome::Cleared;
	else if (!r.won && r.time >= r.collapseAt) {
		r.outcome = RiftOutcome::Collapsed;
		r.hull -= r.maxHull * 0.3f;
		if (r.hull <= 0.f) {
			r.hull = 0.f;
			r.outcome = RiftOutcome::Crashed;
		}
	}
}

void riftAdvance(RiftRun& r, const RiftInput& in, float dt)
{
	r.events.clear();
	r.carry += dt;
	while (r.carry >= kRiftStep && !r.over()) {
		r.carry -= kRiftStep;
		riftStep(r, in);
	}
}

void jackOutRift(RiftRun& r)
{
	if (r.over()) return;
	if (r.won) {
		// the rift is won and stable: leave with everything still on its way in
		for (RiftShard& s : r.shards) collect(r, s);
		r.shards.clear();
		r.outcome = RiftOutcome::Cleared;
		return;
	}
	r.outcome = RiftOutcome::JackedOut;
	r.hull = std::max(1.f, r.hull - r.maxHull * 0.1f);
}

RiftInput riftAutopilot(const RiftRun& r)
{
	RiftInput in;
	in.aim = r.pos + r.facing;
	glm::vec2 move{ 0.f };
	const RiftEnemy* target = nearest(r, r.pos);
	// a Carrier's bay never runs dry: go for the mothership when no drone is close
	if (target && target->kind != RiftFoe::Carrier && r.kind == RiftKind::Carrier && len(target->pos - r.pos) > 6.f)
		for (const RiftEnemy& e : r.enemies)
			if (e.active() && e.kind == RiftFoe::Carrier) target = &e;
	if (target) {
		const float d = len(target->pos - r.pos);
		in.aim = target->pos + target->vel * (d / 38.f);
		in.fire = d < 24.f;
		// a rocket closing in comes first
		for (const RiftBullet& b : r.bullets)
			if (b.hostile && b.homing && len(b.pos - r.pos) < 7.f) {
				in.aim = b.pos + b.vel * (len(b.pos - r.pos) / 38.f);
				break;
			}
		in.bomb = true;
		const glm::vec2 away = norm(r.pos - target->pos);
		const float keep = target->kind == RiftFoe::Drone ? 6.f : target->kind == RiftFoe::Carrier ? 9.f : 8.f;
		if (d < keep) move += away;
		else if (d > keep + 4.f) move -= away * 0.7f;
		const float side = std::fmod(r.time, 6.f) < 3.f ? 1.f : -1.f;
		move += glm::vec2(-away.y, away.x) * 0.6f * side;
	} else if (r.exitOpen) {
		move = norm(-r.pos);
	}
	// shards nearby, when nothing is close
	if (!target || len(target->pos - r.pos) > 6.f)
		for (const RiftShard& s : r.shards)
			if (len(s.pos - r.pos) < 8.f) {
				move += norm(s.pos - r.pos) * 0.8f;
				break;
			}
	detail::dodge(r, move);
	// a shockwave charging or on its way: slide round to its nearest gap
	auto toGap = [&](glm::vec2 centre, float gapAt) {
		const glm::vec2 rel = r.pos - centre;
		const float d = std::max(len(rel), 0.1f);
		const float g = nearestShockGap(gapAt, rel);
		const glm::vec2 spot = centre + glm::vec2(std::cos(g), std::sin(g)) * std::max(d, 6.f);
		move = norm(spot - r.pos) * 2.f + move * 0.2f;
	};
	for (const RiftEnemy& e : r.enemies)
		if (e.active() && e.charge > 0.f && len(r.pos - e.pos) < kShockReach + 1.f) toGap(e.pos, e.gapAt);
	for (const RiftShock& s : r.shocks)
		if (!s.hitRig && len(r.pos - s.pos) > s.radius - 0.5f && len(r.pos - s.pos) < kShockReach + 1.f) toGap(s.pos, s.gapAt);
	// walls
	if (r.pos.x > r.half.x - 2.f) move.x -= 1.f;
	if (r.pos.x < -r.half.x + 2.f) move.x += 1.f;
	if (r.pos.y > r.half.y - 2.f) move.y -= 1.f;
	if (r.pos.y < -r.half.y + 2.f) move.y += 1.f;
	in.move = len(move) > 1.f ? norm(move) : move;
	return in;
}

void finishRift(World& w, RiftRun& r)
{
	if (r.finished) return;
	jackOutRift(r);	// still running: counts as jacking out (or leaving, once won)
	r.finished = true;
	Agent& me = w.me();
	const std::string where = w.subnets[size_t(r.subnet)].name;
	RiftReport& rep = w.riftReport;
	rep = RiftReport{};
	rep.pending = true;
	rep.grade = r.grade;
	rep.kind = uint8_t(r.kind);
	rep.subnet = r.subnet;
	rep.outcome = uint8_t(r.outcome);
	rep.won = r.won;
	rep.seconds = r.time;
	for (int f = 0; f < kRiftFoes; ++f) rep.kills[size_t(f)] = r.killsBy[size_t(f)];
	rep.shardCredits = r.outcome == RiftOutcome::Crashed ? 0 : r.shardCredits;
	rep.bossCredits = r.outcome == RiftOutcome::Crashed ? 0 : r.bossCredits;
	// a won rift lost only the shards that faded; any other lost what it still held too
	rep.leftBehind = r.won && r.outcome != RiftOutcome::Crashed ? r.faded : std::max(0, r.shardTotal - rep.shardCredits);
	rep.hullLost = std::max(0, int(std::lround(r.hullAtStart - r.hull)));
	detail::applyWear(w, r);
	if (r.outcome == RiftOutcome::Crashed) {
		detail::retreat(w, me, "rogue daemons in a Zero-Day Rift");
		return;
	}
	me.hull = std::clamp(int(std::lround(r.hull)), 1, me.maxHull);
	me.credits += r.shardCredits;
	const std::string shards = r.shardCredits > 0 ? " Data shards: " + std::to_string(r.shardCredits) + " credits." : std::string();
	if (r.outcome == RiftOutcome::Collapsed) {
		w.say(NewsKind::Player, "The rift at " + where + " collapses around you and spits the rig out, scorched." + shards);
		return;
	}
	if (r.outcome == RiftOutcome::JackedOut) {
		w.say(NewsKind::Player, "You pull out of the rift at " + where + " before it closes." + shards);
		return;
	}
	// cleared: the cache, which came out of the boss
	++me.riftsCleared;
	rep.xp = riftXp(r.grade);
	detail::gainXp(w, me, XpSource::Rifts, rep.xp);
	if (r.kind == RiftKind::Carrier) {
		// the Carrier's bay: carrier cores, no relic, no module, no keys
		rep.cores = riftCores(r.grade);
		me.cores += rep.cores;
		w.say(NewsKind::Player, "You bring down the Carrier in the grade " + std::string(gradeName(r.grade)) + " rift at " + where + ". Its bay held " +
			std::to_string(rep.cores) + " carrier cores for an R&D Sandbox's prototype lab." + shards);
		return;
	}
	const RiftCache rc = riftCache(r.grade);
	std::string cache;
	const bool relicFirst = rc.both || w.rng.chance(rc.relicOdds);
	if (relicFirst) {
		const Relic relic = Relic(w.rng.below(kRelics));
		if (cacheRelicFits(me)) {
			me.relics.push_back(relic);
			cache = std::string("a Zero-Day Relic: ") + relicName(relic) + " (" + relicEffect(relic) + ")";
			rep.cache.push_back(std::string("Zero-Day Relic: ") + relicName(relic) + ", " + relicEffect(relic));
		} else {
			me.credits += relicPrice(relic) / 2;
			cache = std::string("a ") + relicName(relic) + ", sold on the spot for " + std::to_string(relicPrice(relic) / 2) + " credits";
			rep.cache.push_back(std::string(relicName(relic)) + ", sold for " + std::to_string(relicPrice(relic) / 2) + " cr (relic slots full)");
		}
	}
	if (!relicFirst || rc.both) {
		if (!cache.empty()) cache += " and ";
		Module m;
		m.kind = ModuleKind(w.rng.below(kModuleKinds));
		m.tier = rc.moduleMark;
		if (cacheModuleFits(me)) {
			me.modules.push_back(m);
			cache += std::string("a ") + moduleName(m.kind) + " " + tierName(m.tier) + ", fitted";
			rep.cache.push_back(std::string(moduleName(m.kind)) + " " + tierName(m.tier) + ", fitted");
		} else {
			const int value = modulePrice(m.kind, m.tier) / 2;
			me.credits += value;
			cache += std::string("a ") + moduleName(m.kind) + " " + tierName(m.tier) + ", sold for " + std::to_string(value) + " credits (no free slot)";
			rep.cache.push_back(std::string(moduleName(m.kind)) + " " + tierName(m.tier) + ", sold for " + std::to_string(value) + " cr (no free slot)");
		}
	}
	if (rc.credits > 0) {
		me.credits += rc.credits;
		rep.keys = rc.credits;
		cache += ", and " + std::to_string(rc.credits) + " credits of keys";
	}
	refit(me);
	w.say(NewsKind::Player, "You clear the grade " + std::string(gradeName(r.grade)) + " rift at " + where + ". The cache holds " + cache + "." +
		shards);
}

void detail::updateRifts(World& w)
{
	// age and collapse
	for (size_t i = w.rifts.size(); i-- > 0;) {
		Rift& rift = w.rifts[i];
		if (--rift.cyclesLeft > 0 && !w.subnets[size_t(rift.subnet)].quarantined) continue;
		w.say(NewsKind::Info, "The Zero-Day Rift in " + w.subnets[size_t(rift.subnet)].name + " collapses.");
		w.rifts.erase(w.rifts.begin() + std::ptrdiff_t(i));
	}
	// AI Rangers dive into some
	for (size_t i = w.rifts.size(); i-- > 0;) {
		const Rift rift = w.rifts[i];
		for (Agent& a : w.agents) {
			if (a.kind != AgentKind::Ranger || !a.alive || a.travelling() || a.downTurns > 0) continue;
			// Rangers on the spot, or one jump away, go for it
			const std::vector<int>& links = w.subnets[size_t(rift.subnet)].links;
			const bool here = a.subnet == rift.subnet;
			if (!here && std::find(links.begin(), links.end(), a.subnet) == links.end()) continue;
			// they weigh the grade against their own rating: bold ones reach higher
			const int rating = riftSkill(a);
			if (rift.grade > rating + (a.aggression > 0.7f ? 2 : 1)) continue;
			if (a.aggression < 0.35f || a.hull < a.maxHull * 7 / 10 || !w.rng.chance(here ? 0.6f : 0.2f)) continue;
			a.subnet = rift.subnet;
			w.rifts.erase(w.rifts.begin() + std::ptrdiff_t(i));
			const std::string where = w.subnets[size_t(rift.subnet)].name;
			const bool carrier = rift.kind == RiftKind::Carrier;
			if (w.rng.chance(std::clamp(0.75f - 0.15f * float(rift.grade - rating) - (carrier ? 0.1f : 0.f), 0.1f, 0.95f) + riftClearBonus(a))) {
				++a.riftsCleared;
				if (carrier) {
					a.credits += 150 * (rift.grade + 2);
					w.say(NewsKind::Ranger, a.name + " brings down the Carrier at " + where + " and sells its cores.");
				} else if (w.rng.chance(0.5f) && int(a.relics.size()) < kRelicSlots) {
					const Relic relic = Relic(w.rng.below(kRelics));
					a.relics.push_back(relic);
					refit(a);
					w.say(NewsKind::Ranger, a.name + " dives into the rift at " + where + " and comes back with a " + relicName(relic) + ".");
				} else {
					a.credits += 300 * (rift.grade + 2) + riftCache(rift.grade).credits;
					w.say(NewsKind::Ranger, a.name + " clears the rift at " + where + " and sells the cache.");
				}
			} else {
				a.hull = std::max(1, a.hull - a.maxHull / 2);
				w.say(NewsKind::Ranger, a.name + " dives into the rift at " + where + " and comes back in pieces.");
			}
			break;
		}
	}
	// new ones open
	if (w.rifts.size() < 2 && w.rng.chance(0.15f)) {
		std::vector<int> open;
		for (int s = 0; s < int(w.subnets.size()); ++s) {
			const Subnet& sn = w.subnets[size_t(s)];
			if (!sn.deep && !sn.quarantined && riftIn(w, s) < 0) open.push_back(s);
		}
		if (!open.empty()) {
			const int s = open[size_t(w.rng.below(int(open.size())))];
			// around the player's rating: most near it, some below, a few well above
			const float roll = w.rng.uniform();
			const int offset = roll < 0.1f ? -2 : roll < 0.3f ? -1 : roll < 0.6f ? 0 : roll < 0.8f ? 1 : roll < 0.92f ? 2 : 3;
			const int grade = std::clamp(riftRating(w, w.me()) + offset, 0, kRiftGrades - 1);
			// its kind comes from a stream of its own, so World::rng plays as before Carrier rifts
			Rng pick(w.seed * 0xD1B54A32D192ED03ull ^ (uint64_t(w.cycle) * 0x9E3779B97F4A7C15ull) ^ (uint64_t(s) + 77) * 0xBF58476D1CE4E5B9ull);
			const RiftKind kind = pick.chance(kCarrierOdds) ? RiftKind::Carrier : RiftKind::Standard;
			// it stays open 12 to 20 cycles: time for the rig to cross the net to it
			openRift(w, s, grade, kRiftMapLife * (6 + w.rng.below(5)), kind);
			if (kind == RiftKind::Carrier)
				w.say(NewsKind::Info, std::string("A grade ") + gradeName(grade) + " Carrier rift tears open in " + w.subnets[size_t(s)].name +
						". A Carrier daemon inside, shielded, its bay full of drones and carrier cores.");
			else
				w.say(NewsKind::Info, std::string("A grade ") + gradeName(grade) + " Zero-Day Rift tears open in " + w.subnets[size_t(s)].name +
						". Rogue daemons inside, a cache behind them.");
		}
	}
}

} // namespace cr
