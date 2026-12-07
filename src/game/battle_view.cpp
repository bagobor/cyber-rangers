#include "game/battle_view.h"
#include "game/corruption_fx.h"
#include "game/hud_style.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

constexpr float kPi = 3.14159265358979f;

float smooth(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }

void circle(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, glm::vec4 col, int segments = 64, bool dashed = false)
{
	for (int i = 0; i < segments; ++i) {
		if (dashed && i % 2) continue;
		const float a0 = 2.f * kPi * float(i) / float(segments), a1 = 2.f * kPi * float(i + 1) / float(segments);
		lines.push_back({ c + glm::vec3(std::cos(a0), 0.f, std::sin(a0)) * r, col });
		lines.push_back({ c + glm::vec3(std::cos(a1), 0.f, std::sin(a1)) * r, col });
	}
}

void segment(std::vector<fx::LineVertex>& lines, glm::vec3 a, glm::vec3 b, glm::vec4 ca, glm::vec4 cb)
{
	lines.push_back({ a, ca });
	lines.push_back({ b, cb });
}

/// A gun's firing arc on the ground: `half` either side of `facing` (radians, the battle
/// plane's angle), `r` out, with its two edges drawn in from `inner`.
void wedge(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, float facing, float half, glm::vec4 col, bool dashed = false,
	float inner = 0.35f)
{
	const int segments = std::max(6, int(48.f * half / kPi));
	for (int i = 0; i < segments; ++i) {
		if (dashed && i % 2) continue;
		const float a0 = facing - half + 2.f * half * float(i) / float(segments), a1 = facing - half + 2.f * half * float(i + 1) / float(segments);
		lines.push_back({ c + glm::vec3(std::cos(a0), 0.f, std::sin(a0)) * r, col });
		lines.push_back({ c + glm::vec3(std::cos(a1), 0.f, std::sin(a1)) * r, col });
	}
	for (float a : { facing - half, facing + half }) {
		const glm::vec3 d(std::cos(a), 0.f, std::sin(a));
		segment(lines, c + d * inner, c + d * r, col * glm::vec4(1, 1, 1, 0.2f), col);
	}
}

void cross(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, glm::vec4 col)
{
	segment(lines, c - glm::vec3(r, 0, r), c + glm::vec3(r, 0, r), col, col);
	segment(lines, c - glm::vec3(r, 0, -r), c + glm::vec3(r, 0, -r), col, col);
}

glm::vec4 unitColor(const Combatant& c, Faction owner)
{
	if (c.agent < 0 && c.side == BattleSide::Coalition) return factionColor(owner);
	switch (c.kind) {
	case AgentKind::Player: return { 0.2f, 0.95f, 1.f, 1.f };
	case AgentKind::Ranger: return { 0.35f, 1.f, 0.45f, 1.f };
	case AgentKind::Wingman: return { 0.62f, 0.72f, 1.f, 1.f };
	case AgentKind::Pirate: return { 1.f, 0.55f, 0.1f, 1.f };
	case AgentKind::Purger: return c.boss ? glm::vec4(1.f, 0.12f, 0.2f, 1.f) : ui::strainColor(int(c.strain));
	}
	return glm::vec4(1.f);
}

} // namespace

glm::vec4 weaponColor(Weapon w)
{
	switch (w) {
	case Weapon::Icebreaker: return { 0.3f, 0.95f, 1.f, 1.f };
	case Weapon::FragPacket: return { 1.f, 0.7f, 0.2f, 1.f };
	case Weapon::LogicBomb: return { 0.8f, 0.45f, 1.f, 1.f };
	case Weapon::PurgeSpike: return { 1.f, 0.15f, 0.25f, 1.f };
	case Weapon::PurgeLance: return { 1.f, 0.42f, 0.12f, 1.f };
	case Weapon::HexSpike: return { 0.55f, 1.f, 0.2f, 1.f };
	case Weapon::PurgeMissile: return { 1.f, 0.8f, 0.18f, 1.f };
	case Weapon::PurgeShell: return { 0.55f, 0.45f, 1.f, 1.f };
	}
	return glm::vec4(1.f);
}

float BattleView::flightTime(Weapon w)
{
	switch (w) {
	case Weapon::Icebreaker: return 0.06f;	// light: there at once
	case Weapon::FragPacket: return 0.32f;
	case Weapon::LogicBomb: return 0.5f;
	case Weapon::PurgeSpike: return 0.1f;
	case Weapon::PurgeLance: return 0.22f;
	case Weapon::HexSpike: return 0.12f;
	case Weapon::PurgeMissile: return 0.5f;		// a barrage that weaves in
	case Weapon::PurgeShell: return 0.4f;		// falling from high up
	}
	return 0.2f;
}

glm::vec3 BattleView::shotEnd(const Shot& s, size_t i)
{
	const glm::vec3 a = toWorld(s.fromPos);
	glm::vec3 z = toWorld(s.toPos);
	if (!s.hit && s.weapon != Weapon::PurgeShell) {	// a shell falls on its mark, hit or not
		const glm::vec3 d = glm::normalize(z - a + glm::vec3(1e-4f));
		z += glm::vec3(-d.z, 0.f, d.x) * (i % 2 ? 0.5f : -0.5f) + d * 0.8f;
	}
	return z;
}

void BattleView::frame(const Battle& b, const fx::Box& vp, const fx::Box& free)
{
	camera.yaw = 0.f;
	camera.pitch = 62.f;
	camera.fov = 38.f;
	camera.farZ = 200.f;
	const float r = b.radius * kScale + 0.3f;
	fitCamera(camera, glm::vec3(-r, 0.f, -r), glm::vec3(r, 0.f, r), vp, free);
}

void BattleView::reset()
{
	m_aliveBefore.clear();
	m_yaw.clear();
	m_bank.clear();
	m_anim = kMove + kFire;
}

void BattleView::beforeRound(const Battle& b)
{
	m_aliveBefore.assign(b.units.size(), false);
	for (size_t u = 0; u < b.units.size(); ++u) m_aliveBefore[u] = b.units[u].active();
	m_anim = 0.f;
}

void BattleView::update(float dt)
{
	m_time += dt;
	m_anim = std::min(kMove + kFire, m_anim + dt);
}

glm::vec2 BattleView::pathAt(const Combatant& c, float t)
{
	const glm::vec2 d = c.pos - c.from;
	const float len = glm::length(d);
	if (len < 1e-4f) return c.pos;
	t = std::clamp(t, 0.f, 1.f);
	// backing off on its thrusters (the nose kept forward): straight back
	if (glm::dot(d, c.heading) < 0.f) return c.from + d * t;
	// cubic Hermite: out along last round's course, in along this one's
	const glm::vec2 m0 = glm::length(c.lastMove) > 0.05f ? glm::normalize(c.lastMove) * len : d;
	const glm::vec2 m1 = d;
	const float t2 = t * t, t3 = t2 * t;
	return (2.f * t3 - 3.f * t2 + 1.f) * c.from + (t3 - 2.f * t2 + t) * m0 + (-2.f * t3 + 3.f * t2) * c.pos + (t3 - t2) * m1;
}

glm::vec2 BattleView::unitPos(const Battle& b, int u) const
{
	const Combatant& c = b.units[size_t(u)];
	if (!animating()) return c.pos;
	return pathAt(c, smooth(m_anim / kMove));
}

void BattleView::steerYaws(const Battle& b, float dt)
{
	const size_t n = b.units.size();
	if (m_yaw.size() != n) {
		const size_t old = m_yaw.size();
		m_yaw.resize(n);
		m_bank.resize(n, 0.f);
		for (size_t u = old; u < n; ++u) m_yaw[u] = std::atan2(-b.units[u].heading.y, b.units[u].heading.x);
	}
	if (dt <= 0.f) return;
	for (int u = 0; u < int(n); ++u) {
		const Combatant& c = b.units[size_t(u)];
		// along the path while it flies forward, else the way the battle says it faces
		// (a unit that holds turns on the spot at its turn rate, one backing off keeps its nose)
		glm::vec2 dir = c.heading;
		const float t = smooth(m_anim / kMove);
		if (animating() && m_anim < kMove && glm::distance(c.from, c.pos) > 0.05f && glm::dot(c.pos - c.from, c.heading) > 0.f)
			dir = pathAt(c, std::min(1.f, t + 0.04f)) - pathAt(c, std::max(0.f, t - 0.04f));
		float& yaw = m_yaw[size_t(u)];
		float turn = 0.f;
		if (glm::length(dir) > 1e-3f) {
			float delta = std::atan2(-dir.y, dir.x) - yaw;
			while (delta > kPi) delta -= 2.f * kPi;
			while (delta < -kPi) delta += 2.f * kPi;
			const float step = std::clamp(delta, -5.f * dt, 5.f * dt);	// at most 5 rad a second
			yaw += step;
			turn = step / dt;
		}
		// lean into the turn, and level out after it
		float& bank = m_bank[size_t(u)];
		bank += (std::clamp(turn * 0.12f, -0.45f, 0.45f) - bank) * std::min(1.f, dt * 6.f);
	}
}

bool BattleView::visible(const Battle& b, int u) const
{
	const Combatant& c = b.units[size_t(u)];
	if (c.active()) return true;
	if (!animating() || size_t(u) >= m_aliveBefore.size() || !m_aliveBefore[size_t(u)]) return false;
	// fallen this round: gone once the shots land; broken off: gone after the move
	if (c.escaped) return m_anim < kMove;
	// the hit that deleted it lands, then it goes
	for (const Impact& imp : b.impacts)
		if (imp.to == u && imp.killed && imp.shot >= 0 && size_t(imp.shot) < b.shots.size())
			return m_anim < shotLand(b.shots[size_t(imp.shot)], size_t(imp.shot)) + 0.06f;
	return m_anim < kMove + kFire * 0.55f;
}

float BattleView::hitFlash(const Battle& b, int u) const
{
	if (!animating()) return 0.f;
	float f = 0.f;
	for (const Impact& imp : b.impacts) {
		if (imp.to != u || imp.hull <= 0 || imp.shot < 0 || size_t(imp.shot) >= b.shots.size()) continue;
		const float since = m_anim - shotLand(b.shots[size_t(imp.shot)], size_t(imp.shot));
		if (since >= 0.f && since < 0.3f) f = std::max(f, 1.f - since / 0.3f);
	}
	return f;
}

namespace {

/// A cheap repeatable hash to 0..1, for the spike's jitter.
float hash01(uint32_t x)
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return float(x & 0xffffffu) / float(0x1000000u);
}

glm::vec3 bezier(glm::vec3 a, glm::vec3 c, glm::vec3 z, float t)
{
	const float u = 1.f - t;
	return u * u * a + 2.f * u * t * c + t * t * z;
}

} // namespace

void BattleView::shots(const Battle& b, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const
{
	// the battle camera sits far back, so shots draw larger than their units' scale
	constexpr float kShotScale = 1.7f;
	std::vector<fx::ParticleVisual> glow;
	uint32_t id = 0;
	auto sprite = [&](glm::vec3 p, float size, glm::vec4 c) {
		fx::ParticleVisual v;
		v.pos = p;
		v.size = size * kShotScale;
		v.color = c;
		v.id = ++id;
		glow.push_back(v);
	};
	const glm::vec3 up{ 0.f, 1.f, 0.f };
	const glm::vec4 white{ 1.f, 1.f, 1.f, 1.f };
	for (size_t i = 0; i < b.shots.size(); ++i) {
		const Shot& s = b.shots[i];
		const float t = m_anim - shotStart(i);
		if (t < 0.f) continue;
		const float fly = flightTime(s.weapon);
		const glm::vec3 a = toWorld(s.fromPos), z = shotEnd(s, i);
		const glm::vec4 col = weaponColor(s.weapon);
		switch (s.weapon) {
		case Weapon::Icebreaker: {
			// a beam that strikes at once, holds, flickers and fades: a white-hot core in a
			// wide cyan sheath, pulses running down it, a flare at the muzzle and a burn
			// with sparks where it lands
			const float life = 0.34f;
			if (t > life) break;
			const float reach = std::min(1.f, t / fly);
			const float fade = 1.f - smooth((t - fly) / (life - fly));
			const float flick = 0.8f + 0.2f * std::sin(m_time * 90.f + float(i) * 1.7f);
			const glm::vec3 end = glm::mix(a, z, reach);
			const float len = glm::length(end - a);
			const int n = std::max(2, int(len / 0.04f));
			for (int k = 0; k <= n; ++k) {
				const float q = float(k) / float(n);
				const glm::vec3 p = glm::mix(a, end, q);
				// pulses: bright knots that run from the muzzle to the target
				const float knot = 0.5f + 0.5f * std::cos(2.f * kPi * (q * 4.f - t * 9.f));
				sprite(p, (0.3f + 0.1f * knot) * flick, col * glm::vec4(0.9f, 0.9f, 0.9f, (0.4f + 0.25f * knot) * fade));
				sprite(p, 0.09f, white * glm::vec4(1.f, 1.f, 1.f, 0.95f * fade));
			}
			segment(lines, a, end, white * glm::vec4(1, 1, 1, fade), white * glm::vec4(1, 1, 1, fade));
			sprite(a, 0.5f * flick, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.9f * fade));
			sprite(a, 0.18f, white * glm::vec4(1.f, 1.f, 1.f, fade));
			if (reach >= 1.f) {
				sprite(end, 0.7f * flick, col * glm::vec4(1.3f, 1.3f, 1.3f, fade));
				sprite(end, 0.24f * flick, white * glm::vec4(1.f, 1.f, 1.f, fade));
				// sparks spraying back off the burn
				const glm::vec3 d = glm::normalize(a - z + glm::vec3(1e-4f));
				const float e = (t - fly) / (life - fly);
				for (int k = 0; k < 6; ++k) {
					const uint32_t seed = uint32_t(i) * 97u + uint32_t(k) * 13u;
					const float ang = (hash01(seed) - 0.5f) * 2.4f;
					const glm::vec3 dir = glm::vec3(d.x * std::cos(ang) - d.z * std::sin(ang), 0.f, d.x * std::sin(ang) + d.z * std::cos(ang));
					const glm::vec3 sp = end + dir * (0.1f + 0.5f * hash01(seed + 5u)) * smooth(e) + up * 0.25f * std::sin(kPi * e);
					sprite(sp, 0.07f, white * glm::vec4(0.8f, 1.f, 1.f, 1.f - e));
				}
			}
			break;
		}
		case Weapon::FragPacket: {
			// three hot packets lobbed in a spread: a burning core in an amber glow, each
			// with a trail of embers that cool to red behind it
			const glm::vec3 d = glm::normalize(z - a + glm::vec3(1e-4f));
			const glm::vec3 side{ -d.z, 0.f, d.x };
			const float len = glm::length(z - a);
			if (t < 0.08f) {	// the launch: one flash at the tube
				const float m = 1.f - t / 0.08f;
				sprite(a, 0.6f * m, col * glm::vec4(1.3f, 1.2f, 1.f, 0.9f));
				sprite(a, 0.22f * m, white);
			}
			for (int k = 0; k < 3; ++k) {
				const float lag = 0.03f * float(k);
				const glm::vec3 to = z + side * (float(k) - 1.f) * 0.18f;
				for (int j = 0; j < 14; ++j) {
					const float q = (t - lag - 0.012f * float(j)) / fly;
					if (q < 0.f || q > 1.f) continue;
					const glm::vec3 p = glm::mix(a, to, q) + up * std::sin(kPi * q) * std::min(0.6f, 0.12f * len);
					const float fadeTrail = 1.f - float(j) / 14.f;
					const glm::vec4 ember = glm::mix(glm::vec4(1.f, 0.25f, 0.1f, 1.f), col * glm::vec4(1.3f, 1.2f, 1.1f, 1.f), fadeTrail);
					sprite(p, 0.2f * fadeTrail + 0.05f, ember * glm::vec4(1.f, 1.f, 1.f, 0.85f * fadeTrail));
					if (j == 0) {
						const float flick = 0.85f + 0.15f * std::sin(m_time * 70.f + float(k) * 2.f);
						sprite(p, 0.34f * flick, col * glm::vec4(1.3f, 1.2f, 1.1f, 0.9f));
						sprite(p, 0.1f, white);
					}
				}
			}
			break;
		}
		case Weapon::LogicBomb: {
			// a slow orb that swings wide and curves in, with a long trail
			if (t > fly) break;
			const glm::vec3 d = glm::normalize(z - a + glm::vec3(1e-4f));
			const glm::vec3 side{ -d.z, 0.f, d.x };
			const float len = glm::length(z - a);
			const glm::vec3 c = (a + z) * 0.5f + side * (i % 2 ? 1.f : -1.f) * len * 0.35f + up * 0.5f;
			for (int j = 0; j < 28; ++j) {
				const float q = std::clamp((t - 0.009f * float(j)) / fly, 0.f, 1.f);
				if (j > 0 && q <= 0.f) break;
				const float fadeTrail = 1.f - float(j) / 28.f;
				sprite(bezier(a, c, z, smooth(q)), 0.08f + 0.2f * fadeTrail, col * glm::vec4(1.1f, 1.1f, 1.1f, 0.7f * fadeTrail));
			}
			const float pulse = 0.85f + 0.15f * std::sin(m_time * 40.f);
			const glm::vec3 head = bezier(a, c, z, smooth(t / fly));
			sprite(head, 0.5f * pulse, col * glm::vec4(1.3f, 1.3f, 1.3f, 1.f));
			sprite(head, 0.16f, white);
			// three sparks circling the orb, and a flash as it leaves
			for (int k = 0; k < 3; ++k) {
				const float ang = m_time * 16.f + float(k) * 2.f * kPi / 3.f;
				sprite(head + glm::vec3(std::cos(ang) * 0.16f, 0.08f * std::sin(ang * 0.5f), std::sin(ang) * 0.16f), 0.07f, white);
			}
			if (t < 0.1f) {
				const float m = 1.f - t / 0.1f;
				sprite(a, 0.7f * m, col * glm::vec4(1.3f, 1.3f, 1.3f, 0.9f));
				sprite(a, 0.25f * m, white);
			}
			break;
		}
		case Weapon::PurgeLance: {
			// a long red spear thrown from far off: a glint as it charges, a white-hot core in a
			// red sheath, a tapering streak behind it; it lands in a flash, a shock ring and sparks
			constexpr float kAfter = 0.3f;
			if (t > fly + kAfter) break;
			const float q = std::min(1.f, t / fly);
			const float fade = 1.f - smooth((t - fly) / kAfter);
			const glm::vec3 d = glm::normalize(z - a + glm::vec3(1e-4f));
			const glm::vec3 side{ -d.z, 0.f, d.x };
			if (q < 0.35f) {	// the charge: a star at the muzzle, flaring then gone
				const float c = 1.f - q / 0.35f;
				const float flick = 0.8f + 0.2f * std::sin(m_time * 80.f + float(i));
				sprite(a, 0.5f * c * flick, col * glm::vec4(1.4f, 1.3f, 1.2f, c));
				sprite(a, 0.18f * c, white * glm::vec4(1, 1, 1, c));
				segment(lines, a - side * 0.35f * c, a + side * 0.35f * c, white * glm::vec4(1, 1, 1, 0.f), white * glm::vec4(1, 1, 1, c));
			}
			const glm::vec3 head = glm::mix(a, z, smooth(q));
			const glm::vec3 tail = glm::mix(a, z, std::max(0.f, smooth(q) - 0.6f));
			for (int j = 0; j <= 24; ++j) {
				const float k = float(j) / 24.f;
				const glm::vec3 p = glm::mix(tail, head, k);
				sprite(p, 0.08f + 0.26f * k, col * glm::vec4(1.2f, 1.1f, 1.f, 0.6f * k * fade));
				if (j % 2 == 0) sprite(p, 0.03f + 0.07f * k, white * glm::vec4(1, 1, 1, 0.8f * k * fade));
			}
			segment(lines, tail, head, col * glm::vec4(0.6f, 0.6f, 0.6f, 0.f), white * glm::vec4(1, 1, 1, fade));
			if (q < 1.f) {
				sprite(head, 0.5f, col * glm::vec4(1.4f, 1.3f, 1.2f, 1.f));
				sprite(head, 0.24f, white);
			} else {
				const float e = (t - fly) / kAfter;
				sprite(z, 0.7f + 0.6f * smooth(e), col * glm::vec4(1.5f, 1.3f, 1.2f, fade));
				if (e < 0.4f) sprite(z, 0.45f, white * glm::vec4(1, 1, 1, 1.f - e / 0.4f));
				circle(lines, z + up * 0.04f, 0.15f + 0.9f * smooth(e), col * glm::vec4(1.4f, 1.3f, 1.2f, fade), 24);
				for (int k = 0; k < 8; ++k) {	// sparks thrown on along the spear's line
					const uint32_t h = uint32_t(i) * 613u + uint32_t(k) * 7919u;
					const float ang = (hash01(h) - 0.5f) * 2.2f;
					const glm::vec3 dir = d * std::cos(ang) + side * std::sin(ang) + up * (0.3f + 0.6f * hash01(h + 1u));
					sprite(z + dir * (0.2f + 0.9f * hash01(h + 2u)) * smooth(e), 0.06f, col * glm::vec4(1.6f, 1.4f, 1.2f, fade));
				}
			}
			break;
		}
		case Weapon::PurgeMissile: {
			// a barrage of twelve from two launch banks: each pops out of the hull, climbs
			// wide, weaves and dives in on a smoke trail; the hits ripple over the target
			constexpr int kMissiles = 12;
			const glm::vec3 d = glm::normalize(z - a + glm::vec3(1e-4f));
			const glm::vec3 side{ -d.z, 0.f, d.x };
			const float len = glm::length(z - a);
			if (t < 0.32f) {	// the launch banks flare while they fire
				const float flare = 1.f - t / 0.32f;
				const float flick = 0.7f + 0.3f * std::sin(m_time * 70.f + float(i));
				for (float bank : { -1.f, 1.f })
					sprite(a + side * bank * 0.32f + up * 0.15f, 0.32f * flare * flick, col * glm::vec4(1.4f, 1.3f, 1.2f, flare));
			}
			for (int k = 0; k < kMissiles; ++k) {
				const float lag = 0.02f * float(k);
				const float life = fly + 0.22f;
				if (t < lag || t > lag + life) continue;
				const float bank = k % 2 ? 1.f : -1.f;
				const uint32_t h = uint32_t(i) * 7919u + uint32_t(k) * 104729u;
				const float spread = bank * (0.25f + 0.75f * hash01(h));		// how wide it swings
				const glm::vec3 land = z + side * (hash01(h + 1u) - 0.5f) * 0.9f + d * (hash01(h + 2u) - 0.5f) * 0.7f;
				const glm::vec3 out = a + side * bank * 0.32f + up * 0.15f;
				const glm::vec3 c1 = out + side * bank * (0.5f + spread * len * 0.25f) + d * len * 0.2f + up * (0.7f + 0.5f * hash01(h + 3u));
				const glm::vec3 c2 = land - d * len * 0.3f + side * spread * len * 0.1f + up * 0.5f;
				const float phase = hash01(h + 4u) * 6.2832f;
				auto at = [&](float q) {
					const float u = 1.f - q;
					const glm::vec3 p = u * u * u * out + 3.f * u * u * q * c1 + 3.f * u * q * q * c2 + q * q * q * land;
					return p + side * std::sin(q * 18.f + phase) * 0.12f * q * (1.f - q) * 4.f;	// the weave
				};
				const float q = std::min(1.f, (t - lag) / fly);
				const float fade = 1.f - smooth((t - lag - fly) / 0.22f);
				for (int j = 1; j < 18; ++j) {	// the smoke, greying and spreading as it thins
					const float qj = q - 0.02f * float(j);
					if (qj <= 0.f) break;
					const float thin = 1.f - float(j) / 18.f;
					const glm::vec4 smoke = j < 3 ? col * glm::vec4(1.3f, 1.1f, 0.9f, 0.7f * fade) : glm::vec4(0.75f, 0.62f, 0.5f, 0.42f * thin * fade);
					sprite(at(qj), 0.04f + 0.09f * (1.f - thin), smoke);
				}
				if (q < 1.f) {
					sprite(at(q), 0.16f, col * glm::vec4(1.5f, 1.4f, 1.3f, 1.f));
					sprite(at(q), 0.06f, white);
				} else {
					// it bursts where it lands: a flash that swells and fades, a ring on a hit
					const float e = (t - lag - fly) / 0.22f;
					const float size = (s.hit ? 0.35f : 0.18f) + (s.hit ? 0.45f : 0.2f) * smooth(e);
					sprite(land, size, col * glm::vec4(1.5f, 1.3f, 1.1f, fade));
					if (e < 0.35f) sprite(land, size * 0.45f, white * glm::vec4(1, 1, 1, 1.f - e / 0.35f));
					if (s.hit && k % 3 == 0) circle(lines, land + up * 0.05f, 0.2f + 0.55f * smooth(e), col * glm::vec4(1.3f, 1.2f, 1.1f, fade), 12);
				}
			}
			break;
		}
		case Weapon::PurgeShell: {
			// a shell dropping out of the sky onto its mark, a bright streak above it
			if (t > fly + 0.1f) break;
			const float q = std::min(1.f, t / fly);
			const glm::vec3 top = z + up * 5.f + glm::normalize(a - z + glm::vec3(1e-4f)) * 1.2f;
			const glm::vec3 head = glm::mix(top, z, q * q);
			const glm::vec3 tail = glm::mix(top, z, std::max(0.f, q * q - 0.25f));
			for (int j = 0; j <= 10; ++j) {
				const float k = float(j) / 10.f;
				sprite(glm::mix(tail, head, k), 0.06f + 0.18f * k, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.7f * k));
			}
			sprite(head, 0.3f, white);
			if (q >= 1.f) sprite(z, 1.4f, col * glm::vec4(1.4f, 1.4f, 1.4f, 1.f - (t - fly) / 0.1f));
			break;
		}
		case Weapon::HexSpike:
		case Weapon::PurgeSpike: {
			// a crackling arc that jumps to the target and redraws itself: it charges at the
			// muzzle, forks as it crawls across, and bursts in sparks where it bites; a hex
			// spike leaves a turning hexagon of green glyph-light
			const float life = 0.42f;
			if (t > life) break;
			const bool hex = s.weapon == Weapon::HexSpike;
			const float reach = std::min(1.f, t / fly);
			const float fade = 1.f - smooth((t - fly) / (life - fly));
			const glm::vec3 end = glm::mix(a, z, reach);
			const glm::vec3 d = glm::normalize(end - a + glm::vec3(1e-4f));
			const glm::vec3 side{ -d.z, 0.f, d.x };
			const uint32_t frame = uint32_t(m_time * 30.f);
			const glm::vec4 hot = col * glm::vec4(1.6f, 1.6f, 1.6f, fade);
			const float flick = 0.75f + 0.25f * std::sin(m_time * 95.f + float(i) * 2.3f);
			sprite(a, 0.32f * flick * (0.4f + 0.6f * fade), col * glm::vec4(1.3f, 1.3f, 1.3f, fade));	// the muzzle
			const int n = 12;
			glm::vec3 pts[n + 1];
			pts[0] = a;
			for (int k = 1; k <= n; ++k) {
				const float q = float(k) / float(n);
				glm::vec3 p = glm::mix(a, end, q);
				if (k < n) {
					const uint32_t h = uint32_t(i) * 977u + uint32_t(k) * 131u + frame * 7919u;
					p += side * (hash01(h) - 0.5f) * 0.4f + up * (hash01(h + 1u) - 0.5f) * 0.24f;
				}
				pts[k] = p;
			}
			for (int k = 1; k <= n; ++k) {
				segment(lines, pts[k - 1], pts[k], hot, hot);
				segment(lines, pts[k - 1] + up * 0.02f, pts[k] + up * 0.02f, white * glm::vec4(1, 1, 1, 0.7f * fade), white * glm::vec4(1, 1, 1, 0.7f * fade));
				for (int m = 0; m < 3; ++m) {	// the glow along each link
					const glm::vec3 p = glm::mix(pts[k - 1], pts[k], (float(m) + 0.5f) / 3.f);
					sprite(p, 0.17f * flick, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.55f * fade));
					sprite(p, 0.05f, white * glm::vec4(1, 1, 1, 0.75f * fade));
				}
			}
			for (int f = 0; f < 2; ++f) {	// two forks that branch off and die
				const uint32_t h = uint32_t(i) * 389u + uint32_t(f) * 104729u + frame * 31u;
				const int from = 2 + int(hash01(h) * float(n - 4));
				glm::vec3 p = pts[from];
				const float sgn = hash01(h + 1u) < 0.5f ? -1.f : 1.f;
				for (int k = 0; k < 3; ++k) {
					const glm::vec3 q = p + d * 0.14f + side * sgn * (0.1f + 0.12f * hash01(h + 2u + uint32_t(k))) + up * (hash01(h + 5u + uint32_t(k)) - 0.5f) * 0.1f;
					const float a2 = 0.8f * fade * (1.f - float(k) / 3.f);
					segment(lines, p, q, col * glm::vec4(1.4f, 1.4f, 1.4f, a2), col * glm::vec4(1.4f, 1.4f, 1.4f, a2 * 0.5f));
					sprite(q, 0.08f, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.4f * a2));
					p = q;
				}
			}
			if (reach >= 1.f) {
				const float e = (t - fly) / (life - fly);
				sprite(end, (0.45f + 0.35f * smooth(e)) * flick, col * glm::vec4(1.4f, 1.4f, 1.4f, fade));
				if (e < 0.3f) sprite(end, 0.3f, white * glm::vec4(1, 1, 1, 1.f - e / 0.3f));
				for (int k = 0; k < 7; ++k) {	// sparks scatter off the bite
					const uint32_t h = uint32_t(i) * 2731u + uint32_t(k) * 6151u;
					const float ang = hash01(h) * 6.2832f;
					const glm::vec3 dir = glm::vec3(std::cos(ang), 0.4f + 0.8f * hash01(h + 1u), std::sin(ang));
					sprite(end + dir * (0.15f + 0.45f * hash01(h + 2u)) * smooth(e) - up * 0.3f * e * e, 0.05f, col * glm::vec4(1.6f, 1.6f, 1.6f, fade));
				}
				// hex code: a hexagon of green glyph-light where it lands, turning as it grows
				if (hex && s.hit) {
					auto hexagon = [&](glm::vec3 c, float r, float turn, glm::vec4 hc) {
						for (int k = 0; k < 6; ++k) {
							const float a0 = turn + 1.0472f * float(k), a1 = a0 + 1.0472f;
							segment(lines, c + glm::vec3(std::cos(a0), 0.f, std::sin(a0)) * r, c + glm::vec3(std::cos(a1), 0.f, std::sin(a1)) * r, hc, hc);
						}
					};
					hexagon(end + up * 0.05f, 0.35f + 0.35f * smooth(e), 1.2f * e, col * glm::vec4(1.4f, 1.4f, 1.4f, fade));
					hexagon(end + up * 0.08f, 0.2f + 0.2f * smooth(e), -1.8f * e, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.6f * fade));
				}
			}
			break;
		}
		}
	}
	if (glow.empty()) return;
	fx::ParticleBatch batch;
	batch.trackId = kShotsId;
	batch.texture = "glow";
	batch.blend = fx::BlendMode::Additive;
	batch.orient = fx::ParticleOrient::Camera;
	batch.first = list.particles.size();
	batch.count = glow.size();
	list.particles.insert(list.particles.end(), glow.begin(), glow.end());
	list.batches.push_back(std::move(batch));
}

void BattleView::put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
	glm::vec4 bodyTint) const
{
	if (s.body) {
		fx::MeshDraw d;
		d.trackId = id * 2;
		d.model = s.body;
		d.nodes.push_back({ 0, 0, m, -1, 0 });
		d.tint = bodyTint;
		list.meshes.push_back(std::move(d));
	}
	if (s.trim && glow > 0.f) {
		fx::MeshDraw d;
		d.trackId = id * 2 + 1;
		d.model = s.trim;
		d.nodes.push_back({ 0, 0, m, -1, 0 });
		d.tint = trimColor;
		d.emissive = glow;
		d.unlit = true;
		list.meshes.push_back(std::move(d));
	}
}

void BattleView::build(const World& w, const Battle& b, glm::vec2 hover, bool hovering, fx::RenderList& list,
	std::vector<fx::LineVertex>& lines) const
{
	const float pulse = 0.5f + 0.5f * std::sin(m_time * 3.f);
	const Subnet& sn = w.subnets[size_t(b.subnet)];
	const float R = b.radius * kScale;

	// floor, grid inside the arena, the break-off ring
	put(list, kGroundId, m_meshes.ground, glm::mat4(1.f), glm::vec4(0.f), 0.f);
	const int n = int(std::ceil(R));
	for (int k = -n; k <= n; ++k) {
		const float a = float(k);
		const float half = std::sqrt(std::max(0.f, R * R - a * a));
		const glm::vec4 c = k == 0 ? glm::vec4(0.05f, 0.3f, 0.38f, 0.4f) : glm::vec4(0.04f, 0.18f, 0.24f, 0.28f);
		segment(lines, { a, -0.1f, -half }, { a, -0.1f, half }, c, c);
		segment(lines, { -half, -0.1f, a }, { half, -0.1f, a }, c, c);
	}
	circle(lines, { 0.f, -0.08f, 0.f }, R, glm::vec4(1.f, 0.25f, 0.3f, 0.55f + 0.3f * pulse), 96);
	circle(lines, { 0.f, -0.08f, 0.f }, R + 0.12f, glm::vec4(1.f, 0.25f, 0.3f, 0.25f), 96, true);

	// the subnet as scenery under the fight
	const glm::vec4 trim = sn.deep ? glm::vec4(1.f, 0.1f, 0.15f, 1.f) : factionColor(sn.owner);
	const glm::mat4 base = glm::scale(glm::translate(glm::mat4(1.f), glm::vec3(0.f, -0.1f, 0.f)), glm::vec3(2.6f));
	if (sn.deep) {
		put(list, kPlatformId, m_meshes.deep, glm::rotate(base, m_time * 0.15f, glm::vec3(0, 1, 0)), trim, 1.2f + pulse);
	} else {
		put(list, kPlatformId, m_meshes.platform, base, trim, 1.f, sn.quarantined ? glm::vec4(0.5f, 0.3f, 0.3f, 1.f) : glm::vec4(1.f));
		const int ns = int(sn.servers.size());
		for (int k = 0; k < ns; ++k) {
			const Server& server = w.servers[size_t(sn.servers[size_t(k)])];
			const Shape* shape = &m_meshes.hub;
			switch (server.kind) {
			case ServerKind::Hub: shape = &m_meshes.hub; break;
			case ServerKind::RangerNode: shape = &m_meshes.rangerNode; break;
			case ServerKind::RnD: shape = &m_meshes.rnd; break;
			case ServerKind::Exchange: shape = &m_meshes.exchange; break;
			case ServerKind::Clinic: shape = &m_meshes.clinic; break;
			case ServerKind::Darknet: shape = &m_meshes.darknet; break;
			}
			const float a = 2.f * kPi * float(k) / float(std::max(1, ns)) + kPi * 0.25f;
			const glm::vec3 at = ns <= 1 ? glm::vec3(0.f) : glm::vec3(std::cos(a), 0.f, std::sin(a)) * 0.7f;
			const glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.f), at + glm::vec3(0.f, -0.1f, 0.f)), glm::vec3(2.6f));
			put(list, serverId(k), *shape, m, trim * glm::vec4(0.7f, 0.7f, 0.7f, 1.f), 0.8f);
		}
	}

	// units
	for (int u = 0; u < int(b.units.size()); ++u) {
		if (!visible(b, u)) continue;
		const Combatant& c = b.units[size_t(u)];
		const glm::vec2 p2 = unitPos(b, u);
		glm::vec2 dir = c.pos - c.from;
		if (glm::length(dir) < 1e-3f && c.target >= 0) dir = b.units[size_t(c.target)].pos - c.pos;
		if (glm::length(dir) < 1e-3f) dir = c.side == BattleSide::Coalition ? glm::vec2(1.f, 0.f) : glm::vec2(-1.f, 0.f);
		float yaw = std::atan2(-dir.y, dir.x);
		float bank = 0.f;
		if (size_t(u) < m_yaw.size()) {
			yaw = m_yaw[size_t(u)];
			bank = m_bank[size_t(u)];
		}
		glm::mat4 m = glm::translate(glm::mat4(1.f), toWorld(p2) + glm::vec3(0.f, std::sin(m_time * 2.f + float(u)) * 0.04f, 0.f));
		glm::vec4 col = unitColor(c, sn.owner);
		// a hull hit flares its neon white-hot for a moment
		if (const float flash = hitFlash(b, u); flash > 0.f) col = glm::mix(col, glm::vec4(2.6f, 2.1f, 1.7f, 1.f), flash);
		const bool hurt = !c.alive;
		// its firewall: a ring under it, brighter the fuller it is
		if (c.active() && c.maxFirewall > 0 && c.firewall > 0) {
			const float full = float(c.firewall) / float(c.maxFirewall);
			const float r = c.boss ? 1.5f : c.kind == AgentKind::Purger ? 0.55f : 0.5f;
			circle(lines, toWorld(p2, 0.05f), r, glm::vec4(0.3f, 0.9f, 1.f, 0.12f + 0.3f * full), 40, full < 0.5f);
		}
		switch (c.kind) {
		case AgentKind::Purger:
			if (c.boss) {	// Warden Prime turns slowly and stands tall
				m = glm::rotate(m, m_time * 0.4f, glm::vec3(0, 1, 0));
				put(list, unitId(u), m_meshes.wardenPrime, glm::scale(m, glm::vec3(7.f)), col, hurt ? 0.6f : 3.f + pulse);
				break;
			}
			{
				// each strain its own shape (Meshes::purgerShape), size and motion: the plain
				// swarm tumbles, leeches, lancers and mites face where they go or aim (the
				// leech and the mite twitching), husks, hexes and broods turn about the
				// vertical so the overhead camera keeps their outline: the hex fast as a saw
				float size = 3.2f, spin = 0.f, twitch = 0.f;
				bool tumble = false;
				if (c.mite()) {
					size = 2.2f;
					twitch = 0.25f;
				} else {
					switch (c.strain) {
					case Strain::Swarm: spin = 1.3f; tumble = true; break;
					case Strain::Leech: size = 2.5f; twitch = 0.15f; break;
					case Strain::Husk: size = 3.4f; spin = 0.4f; break;
					case Strain::Lancer: size = 2.8f; break;
					case Strain::Hex: size = 3.f; spin = 1.8f; break;
					case Strain::Brood: size = 4.f; spin = 0.5f; break;
					case Strain::Cruiser: size = 4.2f; break;		// long and heavy: it faces its heading
					case Strain::Bombarder: size = 3.8f; break;
					}
				}
				if (tumble) m = glm::rotate(m, m_time * spin + float(u), glm::normalize(glm::vec3(0.3f, 1.f, 0.2f)));
				else if (spin > 0.f) m = glm::rotate(m, m_time * spin + float(u), glm::vec3(0, 1, 0));
				else m = glm::rotate(m, yaw + twitch * std::sin(m_time * 9.f + 1.7f * float(u)), glm::vec3(0, 1, 0));
				const float beat = c.strain == Strain::Brood && !c.mite() ? 1.f + 0.08f * std::sin(m_time * 3.f + float(u)) : 1.f;
				put(list, unitId(u), m_meshes.purgerShape(int(c.strain), c.mite()), glm::scale(m, glm::vec3(size * beat)), col,
					hurt ? 0.6f : 2.5f + pulse);
			}
			break;
		case AgentKind::Pirate:
			put(list, unitId(u), m_meshes.pirate, glm::scale(glm::rotate(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), bank, glm::vec3(1, 0, 0)), glm::vec3(c.boss ? 3.4f : 2.4f)), col,
				c.boss ? 3.2f : 2.5f);
			break;
		case AgentKind::Player: {
			float glow = 3.f + pulse;
			const glm::vec4 trim = hurt ? col : corruptfx::trim(col, c.corruption, m_time, glow);
			const glm::mat4 rig = glm::scale(glm::rotate(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), bank, glm::vec3(1, 0, 0)), glm::vec3(2.8f));
			put(list, unitId(u), m_meshes.rigShape(c.chassis), rig, trim, glow);
			glm::vec3 off;
			if (corruptfx::ghost(c.corruption, m_time, 2.8f, off))
				put(list, kGhostId, { nullptr, m_meshes.rigShape(c.chassis).trim }, glm::translate(glm::mat4(1.f), off) * rig, ui::corrupt, 2.f);
			corruptfx::pixels(lines, glm::vec3(rig[3]), 0.4f, c.corruption, m_time);
			break;
		}
		case AgentKind::Ranger:
			put(list, unitId(u), m_meshes.rigShape(c.chassis), glm::scale(glm::rotate(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), bank, glm::vec3(1, 0, 0)), glm::vec3(c.agent < 0 ? 1.8f : 2.3f)),
				col, 2.f);
			break;
		case AgentKind::Wingman:
			put(list, unitId(u), m_meshes.rigShape(c.chassis), glm::scale(glm::rotate(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), bank, glm::vec3(1, 0, 0)), glm::vec3(2.5f)), col, 2.5f);
			break;
		}
	}

	// shots, once the moves are done
	if (animating() && m_anim >= kMove) shots(b, list, lines);
	strikes(b, lines);

	if (b.over()) return;
	hostileRanges(b, lines);
	threats(b, lines);
	const Combatant& me = b.units[size_t(b.player)];
	if (!me.active()) return;
	ranges(b, lines);
	trajectories(b, lines);
	const glm::vec4 cyan{ 0.3f, 1.f, 1.f, 1.f };
	if (!animating()) {
		// while the clock waits: the speed ring, and where this round's move really ends
		const glm::vec3 at = toWorld(me.pos, 0.02f);
		circle(lines, at, me.speed * kScale, cyan * glm::vec4(1, 1, 1, 0.3f), 48, true);
		const glm::vec2 end = steer(b, b.player, me.plot);
		if (glm::distance(me.pos, end) > 0.05f) cross(lines, toWorld(end, 0.02f), 0.14f, cyan);
		if (glm::length(me.plot) > b.radius) circle(lines, toWorld(end, 0.02f), 0.3f + 0.1f * pulse, glm::vec4(1.f, 0.3f, 0.3f, 1.f), 24);
		if (hovering) {
			// a click here: the stretch this round would fly, turn limit and all
			const glm::vec2 h = steer(b, b.player, hover);
			segment(lines, at, toWorld(h, 0.02f), cyan * glm::vec4(1, 1, 1, 0.1f), cyan * glm::vec4(1, 1, 1, 0.35f));
			circle(lines, toWorld(h, 0.02f), 0.12f, cyan * glm::vec4(1, 1, 1, 0.5f), 16);
		}
	}
	// the lock
	if (me.target >= 0 && b.units[size_t(me.target)].active()) {
		const glm::vec4 red{ 1.f, 0.35f, 0.3f, animating() ? 0.6f : 1.f };
		const glm::vec3 a = toWorld(unitPos(b, b.player)), z = toWorld(unitPos(b, me.target));
		const int dashes = 14;
		for (int i = 0; i < dashes; i += 2)
			segment(lines, glm::mix(a, z, float(i) / float(dashes)), glm::mix(a, z, float(i + 1) / float(dashes)), red, red);
		const glm::mat4 ring = glm::scale(
			glm::rotate(glm::translate(glm::mat4(1.f), toWorld(unitPos(b, me.target), 0.05f)), m_time, glm::vec3(0, 1, 0)), glm::vec3(1.2f));
		put(list, kTargetRingId, m_meshes.ring, ring, red, 1.5f + pulse);
	}
}

void BattleView::threats(const Battle& b, std::vector<fx::LineVertex>& lines) const
{
	// every hostile's target: ticks flowing from it to whom it is after
	int onMe = 0;
	const float phase = std::fmod(m_time * 2.2f, 1.f);
	for (int u = 0; u < int(b.units.size()); ++u) {
		const Combatant& c = b.units[size_t(u)];
		if (!c.active() || c.side == BattleSide::Coalition || !visible(b, u)) continue;
		int t = c.target;
		if (t < 0 || !b.units[size_t(t)].active() || !b.hostile(u, t)) t = aiTarget(b, u);
		if (t < 0) continue;
		const bool mine = t == b.player;
		onMe += mine;
		const glm::vec4 col = c.side == BattleSide::Purger ? glm::vec4(1.f, 0.22f, 0.4f, 1.f) : glm::vec4(1.f, 0.6f, 0.15f, 1.f);
		const float alpha = mine ? 0.85f : 0.4f;
		const glm::vec2 a = unitPos(b, u), z = unitPos(b, t);
		const float len = glm::distance(a, z);
		if (len < 1.2f) continue;
		const glm::vec2 dir = (z - a) / len;
		const glm::vec2 a2 = a + dir * 0.5f, z2 = z - dir * 0.6f;
		const float run = glm::distance(a2, z2);
		constexpr float kDash = 0.7f;
		for (float k = phase - 1.f; k * kDash < run; k += 1.f) {
			const float s0 = std::max(0.f, k * kDash), s1 = std::min(run, (k + 0.5f) * kDash);
			if (s1 <= s0) continue;
			// brighter toward the target
			const glm::vec4 c0 = col * glm::vec4(1, 1, 1, alpha * (0.35f + 0.65f * s0 / run));
			const glm::vec4 c1 = col * glm::vec4(1, 1, 1, alpha * (0.35f + 0.65f * s1 / run));
			segment(lines, toWorld(a2 + dir * s0, 0.06f), toWorld(a2 + dir * s1, 0.06f), c0, c1);
		}
		// the arrowhead at the target
		const glm::vec2 side{ -dir.y, dir.x };
		const glm::vec4 head = col * glm::vec4(1, 1, 1, alpha);
		segment(lines, toWorld(z2, 0.06f), toWorld(z2 - dir * 0.35f + side * 0.2f, 0.06f), head, head);
		segment(lines, toWorld(z2, 0.06f), toWorld(z2 - dir * 0.35f - side * 0.2f, 0.06f), head, head);
	}
	// a ring on the rig, redder the more of them are after it
	if (onMe > 0 && b.units[size_t(b.player)].active()) {
		const float heat = std::min(1.f, 0.25f + 0.15f * float(onMe));
		circle(lines, toWorld(unitPos(b, b.player), 0.06f), 0.85f + 0.05f * std::sin(m_time * 6.f),
			glm::vec4(1.f, 0.25f, 0.3f, heat), 32, true);
	}
}

void BattleView::hostileRanges(const Battle& b, std::vector<fx::LineVertex>& lines) const
{
	const Combatant& me = b.units[size_t(b.player)];
	const glm::vec2 mine = unitPos(b, b.player);
	for (int u = 0; u < int(b.units.size()); ++u) {
		const Combatant& c = b.units[size_t(u)];
		if (!c.active() || !b.hostile(b.player, u) || !visible(b, u) || c.mounts.empty()) continue;
		const glm::vec2 at = unitPos(b, u);
		const float reach = maxReach(c);
		if (reach <= 0.f) continue;
		const glm::vec4 col = c.side == BattleSide::Purger ? weaponColor(c.mounts.front().weapon) : glm::vec4(1.f, 0.6f, 0.15f, 1.f);
		const float d = glm::distance(at, mine);
		const bool inside = me.active() && d <= reach;
		// the edge of its reach, while the rig is near that edge: inside it solid, outside dashed
		// (a long gun's ring spans most of the arena, so it shows only where it helps)
		// a gun that fires only ahead: its arc, the way the unit faces
		const float arc = narrowestArc(c);
		const float facing = size_t(u) < m_yaw.size() ? -m_yaw[size_t(u)] : std::atan2(c.heading.y, c.heading.x);
		if (std::abs(d - reach) < 4.f || (arc < kAllRound && d < reach + 6.f)) {
			const glm::vec4 edge = col * glm::vec4(1, 1, 1, inside ? 0.3f : 0.12f);
			if (arc < kAllRound) wedge(lines, toWorld(at, 0.01f), reach * kScale, facing, arc, edge, !inside);
			else circle(lines, toWorld(at, 0.01f), reach * kScale, edge, 72, !inside);
		}
		for (const Mount& m : c.mounts)
			if (const float dead = weaponSpec(m.weapon).minRange; dead > 0.f) {
				const glm::vec4 dc = col * glm::vec4(1, 1, 1, 0.18f);
				if (arc < kAllRound) wedge(lines, toWorld(at, 0.01f), dead * kScale, facing, arc, dc, true);
				else circle(lines, toWorld(at, 0.01f), dead * kScale, dc, 32, true);
			}
	}
}

void BattleView::strikes(const Battle& b, std::vector<fx::LineVertex>& lines) const
{
	const glm::vec4 red{ 1.f, 0.45f, 0.15f, 1.f };	// hot orange: apart from the pink of the threat lines
	const glm::vec3 up{ 0.f, 1.f, 0.f };
	// a blast's mark: a turning dashed ring the size of the blast, a ring closing on the
	// centre as it comes due, and cross hairs; `due` 0..1 is how close it is to falling
	auto mark = [&](glm::vec2 p, float due, float alpha) {
		const glm::vec3 c = toWorld(p, 0.03f);
		const float R = kShellBlast * kScale;
		const float pulse = 0.5f + 0.5f * std::sin(m_time * (6.f + 10.f * due));
		std::vector<fx::LineVertex> ring;
		circle(ring, glm::vec3(0.f), R, red * glm::vec4(1, 1, 1, alpha * (0.55f + 0.35f * pulse)), 40, true);
		const float spin = m_time * 0.8f;
		for (fx::LineVertex& v : ring) {
			const glm::vec3 o = v.pos;
			v.pos = c + glm::vec3(o.x * std::cos(spin) - o.z * std::sin(spin), 0.f, o.x * std::sin(spin) + o.z * std::cos(spin));
		}
		lines.insert(lines.end(), ring.begin(), ring.end());
		circle(lines, c, R * 1.04f, red * glm::vec4(1, 1, 1, alpha * (0.35f + 0.4f * pulse)), 40);
		circle(lines, c, R * (1.f - 0.85f * due), red * glm::vec4(1, 1, 1, alpha * 0.8f), 32);
		cross(lines, c, R * 0.25f, red * glm::vec4(1, 1, 1, alpha));
	};
	for (const Strike& st : b.strikes) {
		if (st.round == b.round && animating()) {
			// fired this round: a shell climbing out of sight, then its mark
			const float t = m_anim - kMove;
			if (t < 0.f) continue;
			if (t < 0.5f) {
				const glm::vec3 from = toWorld(st.fromPos);
				const glm::vec3 p = from + up * (t / 0.5f) * 5.f;
				segment(lines, from, p, glm::vec4(0.55f, 0.45f, 1.f, 0.f), glm::vec4(0.8f, 0.7f, 1.f, 1.f - t / 0.5f));
			}
			if (t > 0.3f) mark(st.at, 0.f, std::min(1.f, (t - 0.3f) / 0.3f));
			continue;
		}
		mark(st.at, st.round < b.round ? 0.5f : 0.f, 1.f);
	}
	// shells falling this round: the mark stays until the blast
	if (animating())
		for (size_t i = 0; i < b.shots.size(); ++i) {
			const Shot& s = b.shots[i];
			if (s.weapon != Weapon::PurgeShell) continue;
			const float land = shotLand(s, i);
			if (m_anim < land) mark(s.toPos, std::clamp(0.5f + 0.5f * m_anim / land, 0.f, 1.f), 1.f);
		}
}

void BattleView::ranges(const Battle& b, std::vector<fx::LineVertex>& lines) const
{
	const Combatant& me = b.units[size_t(b.player)];
	const glm::vec2 now = unitPos(b, b.player);
	glm::vec2 endNose = me.heading;
	const glm::vec2 end = animating() ? now : steer(b, b.player, me.plot, &endNose);
	const bool planned = !animating() && glm::distance(end, me.pos) > 0.05f;
	// the way the rig faces now (as drawn) and after the planned move; holding, it
	// turns on the spot toward its target, as far as its turn rate lets it
	const float yaw = size_t(b.player) < m_yaw.size() ? m_yaw[size_t(b.player)] : std::atan2(-me.heading.y, me.heading.x);
	const float faceNow = -yaw;
	glm::vec2 nose = planned ? endNose : me.heading;
	if (!animating() && !planned && me.target >= 0 && b.units[size_t(me.target)].active())
		nose = turnToward(me.heading, b.units[size_t(me.target)].pos - me.pos, std::min(kAllRound, me.turn * kPivot));
	const float faceEnd = std::atan2(nose.y, nose.x);
	Combatant posed = me;	// the rig where its guns will fire from, for inArc()
	posed.pos = planned ? end : now;
	posed.heading = planned || !animating() ? nose : glm::vec2(std::cos(faceNow), std::sin(faceNow));
	int ring = 0;
	for (int mi = 0; mi < int(me.mounts.size()); ++mi) {
		const Mount& m = me.mounts[size_t(mi)];
		if (!m.armed || m.broken()) continue;
		const glm::vec4 col = weaponColor(m.weapon);
		const float range = weaponSpec(m.weapon).range, arc = weaponSpec(m.weapon).arc;
		// from where the rig is now; dashed when a move will take it elsewhere. A gun
		// that fires only ahead shows its arc, the rest a full ring
		auto reach = [&](glm::vec2 at, float facing, float alpha, bool dashed) {
			if (arc >= kAllRound) circle(lines, toWorld(at, 0.f), range * kScale, col * glm::vec4(1, 1, 1, alpha), 72, dashed);
			else wedge(lines, toWorld(at, 0.f), range * kScale, facing, arc, col * glm::vec4(1, 1, 1, alpha), dashed);
		};
		reach(now, planned || animating() ? faceNow : faceEnd, planned ? 0.14f : 0.3f, planned);
		if (planned) reach(end, faceEnd, 0.35f, false);
		// a tick ring on each hostile this mount reaches and has in its arc from there
		const glm::vec2 from = posed.pos;
		for (int j = 0; j < int(b.units.size()); ++j) {
			if (!b.units[size_t(j)].active() || !b.hostile(b.player, j)) continue;
			const glm::vec2 at = unitPos(b, j);
			if (glm::distance(from, at) > range || !inArc(posed, mi, at)) continue;
			circle(lines, toWorld(at, 0.04f), 0.42f + 0.09f * float(ring), col * glm::vec4(1, 1, 1, 0.75f), 24);
		}
		++ring;
	}
}

void BattleView::trajectories(const Battle& b, std::vector<fx::LineVertex>& lines) const
{
	// a path through the round ends `pts`, curved the way the ships fly it
	auto path = [&](const std::vector<glm::vec2>& pts, glm::vec2 startDir, glm::vec4 col) {
		glm::vec2 prev = startDir;
		for (size_t k = 0; k + 1 < pts.size(); ++k) {
			Combatant leg;
			leg.from = pts[k];
			leg.pos = pts[k + 1];
			leg.lastMove = prev;
			const float fade = 1.f - 0.7f * float(k) / float(std::max<size_t>(1, pts.size() - 1));
			const glm::vec4 c = col * glm::vec4(1, 1, 1, fade);
			glm::vec2 last = pts[k];
			for (int i = 1; i <= 12; ++i) {
				const glm::vec2 p = pathAt(leg, float(i) / 12.f);
				if (i % 2) segment(lines, toWorld(last, 0.03f), toWorld(p, 0.03f), c, c);
				last = p;
			}
			circle(lines, toWorld(pts[k + 1], 0.03f), 0.08f, c, 10);
			prev = pts[k + 1] - pts[k];
		}
	};
	const glm::vec4 cyan{ 0.3f, 1.f, 1.f, 0.75f };
	const Combatant& me = b.units[size_t(b.player)];
	// the rest of this round's move, while it plays
	if (animating() && m_anim < kMove && glm::distance(me.from, me.pos) > 0.05f) {
		glm::vec2 last = unitPos(b, b.player);
		const float t0 = smooth(m_anim / kMove);
		for (int i = 1; i <= 8; ++i) {
			const glm::vec2 p = pathAt(me, t0 + (1.f - t0) * float(i) / 8.f);
			segment(lines, toWorld(last, 0.03f), toWorld(p, 0.03f), cyan * glm::vec4(1, 1, 1, 0.5f), cyan * glm::vec4(1, 1, 1, 0.5f));
			last = p;
		}
	}
	// the rig's course: round by round to its standing order, or this round's plot
	const bool plotted = !animating() && glm::distance(me.plot, me.pos) > 0.05f;
	if (me.hasGoal || plotted) {
		const glm::vec2 goal = me.hasGoal ? me.goal : me.plot;
		std::vector<glm::vec2> pts{ me.pos };
		glm::vec2 pos = me.pos, h = me.heading;
		for (int k = 0; k < 8; ++k) {
			const glm::vec2 next = steerFrom(pos, h, me.speed, b.radius, goal, me.turn);
			if (glm::distance(next, pos) < 0.05f) break;
			pts.push_back(next);
			h = glm::normalize(next - pos);
			pos = next;
			if (!me.hasGoal || glm::distance(pos, goal) < 0.8f) break;
		}
		const glm::vec2 came = me.pos - me.from;
		path(pts, glm::length(came) > 0.05f ? came : me.heading, cyan);
		if (me.hasGoal) {
			const glm::vec3 z = toWorld(me.goal, 0.03f);
			circle(lines, z, 0.16f + 0.04f * std::sin(m_time * 4.f), cyan, 20);
			cross(lines, z, 0.1f, cyan);
		}
	}
	// the wing and the botnet: where each flies next round
	if (animating()) return;
	Battle probe;
	probe.units = b.units;
	probe.player = b.player;
	probe.radius = b.radius;
	probe.raid = b.raid;
	Combatant& pm = probe.units[size_t(b.player)];
	if (pm.hasGoal) pm.plot = clampMove(probe, b.player, pm.goal);
	for (int u = 0; u < int(probe.units.size()); ++u) {
		Combatant& c = probe.units[size_t(u)];
		if (u == b.player || !c.active() || c.side != BattleSide::Coalition || (c.kind != AgentKind::Wingman && !c.botnet)) continue;
		aiPlot(probe, u);
		if (c.botnet) c.plot = clampMove(probe, u, pm.plot + c.escort);
		const glm::vec2 end = steer(probe, u, c.plot);
		if (glm::distance(end, c.pos) < 0.05f) continue;
		const glm::vec2 came = c.pos - c.from;
		path({ c.pos, end }, glm::length(came) > 0.05f ? came : c.heading,
			c.botnet ? glm::vec4(0.5f, 0.9f, 1.f, 0.35f) : glm::vec4(0.4f, 1.f, 0.7f, 0.6f));
	}
}

bool BattleView::ground(glm::vec2 mouse, const fx::Box& vp, glm::vec2& out) const
{
	glm::vec3 p;
	if (!groundPoint(camera, mouse, vp, kHeight, p)) return false;
	out = { p.x / kScale, p.z / kScale };
	return true;
}

int BattleView::pick(const Battle& b, glm::vec2 mouse, const fx::Box& vp) const
{
	int best = -1;
	float bestD = 30.f;
	for (int u = 0; u < int(b.units.size()); ++u) {
		if (!b.units[size_t(u)].active()) continue;
		glm::vec2 s;
		if (!project(toWorld(b.units[size_t(u)].pos), vp, s)) continue;
		const float d = glm::distance(s, mouse);
		if (d < bestD) { bestD = d; best = u; }
	}
	return best;
}

} // namespace cr
