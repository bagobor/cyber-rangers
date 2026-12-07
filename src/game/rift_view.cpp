#include "game/rift_view.h"
#include "game/battle_view.h"
#include "game/corruption_fx.h"
#include "game/hud_style.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

constexpr float kPi = 3.14159265358979f;

void segment(std::vector<fx::LineVertex>& lines, glm::vec3 a, glm::vec3 b, glm::vec4 ca, glm::vec4 cb)
{
	lines.push_back({ a, ca });
	lines.push_back({ b, cb });
}

void circle(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, glm::vec4 col, int segments = 48, float turn = 0.f,
	bool dashed = false)
{
	for (int i = 0; i < segments; ++i) {
		if (dashed && i % 2) continue;
		const float a0 = turn + 2.f * kPi * float(i) / float(segments), a1 = turn + 2.f * kPi * float(i + 1) / float(segments);
		lines.push_back({ c + glm::vec3(std::cos(a0), 0.f, std::sin(a0)) * r, col });
		lines.push_back({ c + glm::vec3(std::cos(a1), 0.f, std::sin(a1)) * r, col });
	}
}

/// An arc in the ground plane from angle a0 to a1 (arena angles: x along x, y along z).
void arc(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, float a0, float a1, glm::vec4 col, int segments = 12)
{
	for (int i = 0; i < segments; ++i) {
		const float b0 = a0 + (a1 - a0) * float(i) / float(segments), b1 = a0 + (a1 - a0) * float(i + 1) / float(segments);
		lines.push_back({ c + glm::vec3(std::cos(b0), 0.f, std::sin(b0)) * r, col });
		lines.push_back({ c + glm::vec3(std::cos(b1), 0.f, std::sin(b1)) * r, col });
	}
}

/// A shockwave's ring with its kShockGaps gaps left open.
void gappedRing(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, float gapAt, glm::vec4 col)
{
	const float step = 2.f * kPi / float(kShockGaps);
	for (int k = 0; k < kShockGaps; ++k) {
		const float g = gapAt + step * float(k);
		arc(lines, c, r, g + 0.5f * kShockGapWidth, g + step - 0.5f * kShockGapWidth, col, 20);
	}
}

void diamond(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, glm::vec4 col)
{
	const glm::vec3 n{ 0, 0, -r }, e{ r, 0, 0 }, s{ 0, 0, r }, w{ -r, 0, 0 }, up{ 0, r * 1.4f, 0 };
	segment(lines, c + n, c + e, col, col);
	segment(lines, c + e, c + s, col, col);
	segment(lines, c + s, c + w, col, col);
	segment(lines, c + w, c + n, col, col);
	segment(lines, c + up, c - up, col, col * glm::vec4(1, 1, 1, 0.3f));
}

const glm::vec4 kViolet{ 0.75f, 0.25f, 1.f, 1.f };
const glm::vec4 kHostileShot{ 1.f, 0.35f, 0.2f, 1.f };
const glm::vec4 kShard{ 0.7f, 1.f, 0.35f, 1.f };
const glm::vec4 kHoard{ 1.f, 0.8f, 0.25f, 1.f };	///< the boss's share
const glm::vec4 kCache{ 0.35f, 1.f, 1.f, 1.f };
const glm::vec4 kCores{ 1.f, 0.5f, 0.85f, 1.f };	///< a Carrier's cache: carrier cores

} // namespace

glm::vec4 foeColor(RiftFoe f)
{
	switch (f) {
	case RiftFoe::Drone: return { 1.f, 0.25f, 0.45f, 1.f };
	case RiftFoe::Turret: return { 1.f, 0.55f, 0.15f, 1.f };
	case RiftFoe::Sentinel: return { 1.f, 0.2f, 0.85f, 1.f };
	case RiftFoe::Warden: return { 1.f, 0.12f, 0.2f, 1.f };
	case RiftFoe::Carrier: return { 1.f, 0.42f, 0.12f, 1.f };
	}
	return glm::vec4(1.f);
}

void RiftView::frame(const RiftRun& r, const fx::Box& vp, const fx::Box& free)
{
	camera.yaw = 0.f;
	camera.pitch = 66.f;
	camera.fov = 36.f;
	camera.farZ = 200.f;
	const glm::vec2 h = r.half * kScale;
	fitCamera(camera, glm::vec3(-h.x, 0.f, -h.y), glm::vec3(h.x, 0.f, h.y), vp, free);
}

bool RiftView::ground(glm::vec2 mouse, const fx::Box& vp, glm::vec2& out) const
{
	glm::vec3 p;
	if (!groundPoint(camera, mouse, vp, kHeight, p)) return false;
	out = { p.x / kScale, p.z / kScale };
	return true;
}

void RiftView::put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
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

void RiftView::build(const RiftRun& r, glm::vec2 aim, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const
{
	const float pulse = 0.5f + 0.5f * std::sin(m_time * 3.f);
	const glm::vec2 H = r.half * kScale;
	// the last fifteen seconds: the walls go red and the grid shakes
	const float urgency = r.over() ? 0.f : std::clamp(1.f - r.timeLeft() / 15.f, 0.f, 1.f);
	const glm::vec4 wall = glm::mix(kViolet, glm::vec4(1.f, 0.15f, 0.2f, 1.f), urgency);

	put(list, kGroundId, m_meshes.ground, glm::mat4(1.f), glm::vec4(0.f), 0.f, glm::vec4(0.6f, 0.4f, 0.8f, 1.f));

	// grid, rippling out from the centre
	const float step = 1.f;
	for (float x = -H.x; x <= H.x + 1e-3f; x += step) {
		const float wob = urgency * 0.05f * std::sin(m_time * 20.f + x);
		const float k = 0.5f + 0.5f * std::sin(x * 0.6f - m_time * 2.f);
		const glm::vec4 c = glm::vec4(0.3f, 0.1f, 0.5f, 0.18f + 0.12f * k);
		segment(lines, { x + wob, -0.1f, -H.y }, { x + wob, -0.1f, H.y }, c, c);
	}
	for (float z = -H.y; z <= H.y + 1e-3f; z += step) {
		const float k = 0.5f + 0.5f * std::sin(z * 0.6f - m_time * 2.f);
		const glm::vec4 c = glm::vec4(0.3f, 0.1f, 0.5f, 0.18f + 0.12f * k);
		segment(lines, { -H.x, -0.1f, z }, { H.x, -0.1f, z }, c, c);
	}
	// walls: a double frame, the inner one pulsing
	for (int ring = 0; ring < 2; ++ring) {
		const float o = ring * 0.12f;
		const glm::vec4 c = wall * glm::vec4(1, 1, 1, ring ? 0.3f : 0.6f + 0.35f * pulse);
		for (float h : { -0.08f, 0.25f }) {
			const glm::vec3 a{ -H.x - o, h, -H.y - o }, b{ H.x + o, h, -H.y - o }, cc{ H.x + o, h, H.y + o }, d{ -H.x - o, h, H.y + o };
			segment(lines, a, b, c, c);
			segment(lines, b, cc, c, c);
			segment(lines, cc, d, c, c);
			segment(lines, d, a, c, c);
		}
	}
	for (float sx : { -1.f, 1.f })
		for (float sz : { -1.f, 1.f }) segment(lines, { sx * H.x, -0.08f, sz * H.y }, { sx * H.x, 0.25f, sz * H.y }, wall, wall);

	// the exit
	if (r.exitOpen) {
		const glm::vec3 c{ 0.f, 0.f, 0.f };
		const glm::vec4 cyan{ 0.3f, 1.f, 1.f, 1.f };
		for (int k = 0; k < 3; ++k) {
			const float rr = 0.25f + 0.25f * float(k) + 0.1f * std::fmod(m_time * 1.5f + float(k) * 0.33f, 1.f);
			circle(lines, c + glm::vec3(0.f, 0.02f + 0.1f * float(k), 0.f), rr, cyan * glm::vec4(1, 1, 1, 0.9f - 0.25f * float(k)), 40,
				m_time * (k % 2 ? -1.f : 1.f), k == 2);
		}
		for (int k = 0; k < 8; ++k) {
			const float a = m_time + float(k) * kPi / 4.f;
			const glm::vec3 p = c + glm::vec3(std::cos(a), 0.f, std::sin(a)) * 0.6f;
			segment(lines, p, p + glm::vec3(0.f, 1.2f + 0.3f * pulse, 0.f), cyan, cyan * glm::vec4(1, 1, 1, 0.f));
		}
		put(list, kExitId, m_meshes.ring, glm::scale(glm::translate(glm::mat4(1.f), c), glm::vec3(0.9f + 0.1f * pulse)), cyan,
			2.f + pulse);
	}

	// shards: green from the daemons, gold from the boss's hoard, the cache as
	// a big cyan crystal. Once the rift is won a tether pulls each to the rig.
	for (const RiftShard& s : r.shards) {
		const float blink = !s.boss && !s.cache && s.life < 2.f && std::fmod(m_time * 8.f, 1.f) < 0.5f ? 0.3f : 1.f;
		const glm::vec3 at = toWorld(s.pos, 0.25f + 0.05f * std::sin(m_time * 4.f + s.pos.x));
		const glm::vec4 col = s.cache ? (r.kind == RiftKind::Carrier ? kCores : kCache) : s.boss ? kHoard : kShard;
		if (s.cache && r.kind == RiftKind::Carrier) {
			// the carrier cores: a cluster of crystals turning round each other
			for (int k = 0; k < 3; ++k) {
				const float a = m_time * 1.5f + 2.094f * float(k);
				diamond(lines, at + glm::vec3(0.18f * std::cos(a), 0.1f + 0.05f * float(k), 0.18f * std::sin(a)), 0.18f, col);
			}
			circle(lines, glm::vec3(at.x, 0.02f, at.z), 0.5f + 0.05f * std::sin(m_time * 6.f), col * glm::vec4(1, 1, 1, 0.7f), 24, m_time * 2.f);
		} else if (s.cache) {
			diamond(lines, at + glm::vec3(0.f, 0.1f, 0.f), 0.3f, col);
			circle(lines, glm::vec3(at.x, 0.02f, at.z), 0.45f + 0.05f * std::sin(m_time * 6.f), col * glm::vec4(1, 1, 1, 0.7f), 24, m_time * 2.f);
		} else {
			diamond(lines, at, s.boss ? 0.17f : 0.12f, col * glm::vec4(1, 1, 1, blink));
		}
		if (r.won) segment(lines, at, toWorld(r.pos, 0.25f), col * glm::vec4(1, 1, 1, 0.55f), col * glm::vec4(1, 1, 1, 0.f));
	}

	// daemons
	for (const RiftEnemy& e : r.enemies) {
		if (!e.alive) continue;
		const glm::vec3 at = toWorld(e.pos);
		const glm::vec4 col = foeColor(e.kind);
		if (e.spawnIn > 0.f) {
			// materialising: a closing ring
			const float k = std::clamp(e.spawnIn / 0.9f, 0.f, 1.f);
			circle(lines, glm::vec3(at.x, 0.f, at.z), e.radius * kScale * (1.f + 2.f * k), col * glm::vec4(1, 1, 1, 1.f - k), 24,
				m_time * 4.f);
			continue;
		}
		const Shape* shape = &m_meshes.riftDrone;
		float spin = 0.f, size = e.radius * kScale / 0.12f;
		switch (e.kind) {
		case RiftFoe::Drone: shape = &m_meshes.riftDrone; spin = m_time * 6.f + e.phase; break;
		case RiftFoe::Turret: shape = &m_meshes.riftTurret; spin = std::atan2(-(r.pos.y - e.pos.y), r.pos.x - e.pos.x); break;
		case RiftFoe::Sentinel: shape = &m_meshes.riftSentinel; spin = m_time * 1.5f; break;
		case RiftFoe::Warden: shape = &m_meshes.riftWarden; spin = m_time * 0.6f; break;
		case RiftFoe::Carrier: shape = &m_meshes.riftCarrier; spin = std::atan2(-(r.pos.y - e.pos.y), r.pos.x - e.pos.x); size *= 0.62f; break;
		}
		glm::mat4 m = glm::translate(glm::mat4(1.f), at + glm::vec3(0.f, 0.05f * std::sin(m_time * 3.f + e.phase), 0.f));
		m = glm::scale(glm::rotate(m, spin, glm::vec3(0, 1, 0)), glm::vec3(size));
		// a Carrier's fury runs hot: its trim reddens, glows harder and throbs faster
		const float fury = float(e.fury) / float(kCarrierFury);
		const float throb = e.fury > 0 ? 0.5f + 0.5f * std::sin(m_time * (4.f + 8.f * fury)) : 0.f;
		const glm::vec4 hot = e.fury > 0 ? glm::mix(col, ui::bad, 0.6f * fury) : col;
		const glm::vec4 trim = e.flash > 0.f ? glm::vec4(1.f) : hot;
		const float glow = e.flash > 0.f ? 4.f : e.kind == RiftFoe::Warden ? 1.2f + 0.6f * pulse : 2.f + pulse + fury * (1.f + 1.5f * throb);
		put(list, enemyId(e.id), *shape, m, trim, glow, e.flash > 0.f ? glm::vec4(2.f) : glm::vec4(1.f));
		if (e.kind == RiftFoe::Warden || e.kind == RiftFoe::Sentinel)
			circle(lines, glm::vec3(at.x, -0.05f, at.z), e.radius * kScale * 1.3f, col * glm::vec4(1, 1, 1, 0.4f), 32, -m_time, true);
		if (e.shielded()) {
			// the Carrier's two shield layers: a faint shell of rings each while up (the
			// battles' firewall ripple shows where a shot meets one); a broken layer
			// leaves a dashed ring that fills in as it reboots
			const int up = e.shieldLayer();
			for (int l = 0; l < kShieldLayers; ++l) {
				const glm::vec4 c = ui::shieldLayer[l];
				const float rad = shieldRadius(e, l);
				const float sh = e.shield[size_t(l)], top = e.maxShield[size_t(l)];
				if (sh > 0.f) {
					const float struck = l == up && e.sinceHit < 0.12f ? 1.f : 0.f;
					const float a = (l == up ? 0.12f + 0.3f * sh / top : 0.08f) * (1.f + 1.5f * struck);
					for (int i = 0; i < 3; ++i) {
						const float hgt = 0.05f + 0.3f * float(i) * rad / 1.75f;
						const float rr = rad * std::sqrt(std::max(0.f, 1.f - (hgt / (rad * 1.1f)) * (hgt / (rad * 1.1f))));
						circle(lines, glm::vec3(at.x, hgt, at.z), rr, c * glm::vec4(1, 1, 1, a), 40, m_time * (i % 2 ? -0.7f : 0.7f) * (l ? -1.f : 1.f));
					}
				} else {
					const float back = 1.f - e.shieldDown[size_t(l)] / kShieldDown;	// the reboot, filling in
					circle(lines, glm::vec3(at.x, 0.1f, at.z), rad, c * glm::vec4(1, 1, 1, 0.12f), 40, m_time * 3.f, true);
					arc(lines, glm::vec3(at.x, 0.1f, at.z), rad, -0.5f * kPi, -0.5f * kPi + 2.f * kPi * back, c * glm::vec4(1, 1, 1, 0.45f), 32);
				}
			}
		}
		// a shockwave charging: its reach and its gaps, closing in as it builds
		if (e.charge > 0.f) {
			const float k = 1.f - e.charge / kShockCharge;
			const glm::vec3 c{ at.x, 0.05f, at.z };
			gappedRing(lines, c, kShockReach * kScale, e.gapAt, ui::shock * glm::vec4(1, 1, 1, 0.2f + 0.3f * k));
			gappedRing(lines, c, e.radius * kScale * (1.f + 2.f * (1.f - k)), e.gapAt, ui::shock * glm::vec4(1, 1, 1, 0.5f + 0.5f * pulse));
			const float step = 2.f * kPi / float(kShockGaps);
			for (int g = 0; g < kShockGaps; ++g)	// a lane out through each gap
				for (const float side : { -0.5f, 0.5f }) {
					const float a = e.gapAt + step * float(g) + side * kShockGapWidth;
					const glm::vec3 dir{ std::cos(a), 0.f, std::sin(a) };
					segment(lines, c + dir * (e.radius * kScale * 1.2f), c + dir * (kShockReach * kScale), ui::shock * glm::vec4(1, 1, 1, 0.5f * k),
						ui::shock * glm::vec4(1, 1, 1, 0.f));
				}
		}
		// the boss: a gold ring, its hoard
		if (e.boss)
			circle(lines, glm::vec3(at.x, -0.04f, at.z), e.radius * kScale * 1.6f, kHoard * glm::vec4(1, 1, 1, 0.55f + 0.25f * pulse), 40, m_time * 0.8f,
				true);
	}

	// the hostile fire glows: additive sprites over the line work (orbs, exhaust, the shockwave's rim)
	std::vector<fx::ParticleVisual> glow;
	auto sprite = [&](glm::vec3 p, float size, glm::vec4 c) {
		fx::ParticleVisual v;
		v.pos = p;
		v.size = size;
		v.color = c;
		v.id = uint32_t(glow.size()) + 1u;
		glow.push_back(v);
	};

	// shockwaves on their way out, fading as they near their reach
	for (const RiftShock& s : r.shocks) {
		const float fade = 1.f - std::clamp(s.radius / kShockReach, 0.f, 1.f);
		const glm::vec3 c = toWorld(s.pos, 0.08f);
		// a burning rim: glow beads round each arc between the gaps, brightest while young
		const float step = 2.f * kPi / float(kShockGaps), rad = s.radius * kScale;
		const int beads = std::clamp(int(rad * 6.f), 6, 48);
		for (int k = 0; k < kShockGaps; ++k) {
			const float g0 = s.gapAt + step * float(k) + 0.5f * kShockGapWidth, g1 = s.gapAt + step * float(k + 1) - 0.5f * kShockGapWidth;
			for (int j = 0; j <= beads; ++j) {
				const float a = g0 + (g1 - g0) * float(j) / float(beads);
				const glm::vec3 p = c + glm::vec3(std::cos(a), 0.f, std::sin(a)) * rad;
				sprite(p, 0.6f, ui::shock * glm::vec4(1.3f, 1.2f, 1.1f, 0.5f * fade));
				if (j % 2 == 0) sprite(p, 0.18f, glm::vec4(1.f, 0.95f, 0.85f, 0.75f * fade));
			}
		}
		gappedRing(lines, c, s.radius * kScale, s.gapAt, ui::shock * glm::vec4(1.4f, 1.4f, 1.4f, 0.3f + 0.7f * fade));
		gappedRing(lines, c, std::max(0.f, s.radius - 0.5f) * kScale, s.gapAt, ui::shock * glm::vec4(1, 1, 1, 0.35f * fade));
		gappedRing(lines, c + glm::vec3(0.f, 0.15f, 0.f), s.radius * kScale, s.gapAt, ui::shock * glm::vec4(1, 1, 1, 0.25f * fade));
	}

	// shots
	for (const RiftBullet& b : r.bullets) {
		const glm::vec3 p = toWorld(b.pos);
		if (b.hostile && b.homing) {
			// a Carrier's rocket: a small arrowhead and a long exhaust trail
			constexpr float kSize = 0.75f, kTrail = 1.3f;	// the drawing only: the hit radius stays b.radius
			const float speed = glm::length(b.vel);
			const glm::vec2 f = speed > 0.f ? b.vel / speed : glm::vec2(1.f, 0.f);
			const glm::vec2 side{ -f.y, f.x }, back = b.pos - f * (0.4f * kSize);
			const glm::vec4 c = ui::shock * glm::vec4(1.4f, 1.4f, 1.4f, 1.f);
			const glm::vec3 nose = toWorld(b.pos + f * (0.7f * kSize)), l = toWorld(back + side * (0.42f * kSize)),
							rr = toWorld(back - side * (0.42f * kSize));
			segment(lines, nose, l, c, c);
			segment(lines, l, rr, c, c);
			segment(lines, rr, nose, c, c);
			const float trail = kTrail * std::max(0.f, 0.25f * speed - 0.4f);	// a quarter second of flight
			segment(lines, toWorld(back), toWorld(back - f * trail), c * glm::vec4(1, 1, 1, 0.8f), c * glm::vec4(1, 1, 1, 0.f));
			circle(lines, p, 0.38f * kSize, c * glm::vec4(1, 1, 1, 0.45f + 0.35f * std::sin(m_time * 20.f)), 10);
			// the motor's glow and its exhaust: hot at the nozzle, cooling and spreading behind
			const float flick = 0.8f + 0.2f * std::sin(m_time * 60.f + b.pos.x * 7.f);
			sprite(toWorld(b.pos), 0.8f * kSize * flick, ui::shock * glm::vec4(1.4f, 1.3f, 1.1f, 0.85f));
			sprite(toWorld(back), 0.4f * flick, glm::vec4(1.f, 0.95f, 0.8f, 1.f));
			for (int j = 1; j <= 14; ++j) {
				const float k = float(j) / 14.f;
				const glm::vec4 smoke = j < 6 ? ui::shock * glm::vec4(1.4f, 1.15f, 0.9f, 0.85f * (1.f - k)) : glm::vec4(0.75f, 0.6f, 0.65f, 0.4f * (1.f - k));
				sprite(toWorld(back - f * trail * k), 0.18f + 0.36f * k, smoke);
			}
		} else if (b.hostile) {
			const glm::vec3 tail = toWorld(b.pos - b.vel * 0.035f);
			segment(lines, tail, p, kHostileShot * glm::vec4(1, 1, 1, 0.2f), kHostileShot);
			circle(lines, p, b.radius * kScale, kHostileShot, 8, m_time * 5.f);
			// a hot orb: a white core in a red halo, a short glowing wake
			const float flick = 0.85f + 0.15f * std::sin(m_time * 40.f + b.pos.y * 5.f);
			sprite(p, b.radius * kScale * 5.f * flick, kHostileShot * glm::vec4(1.4f, 1.2f, 1.1f, 0.85f));
			sprite(p, b.radius * kScale * 1.4f, glm::vec4(1.f, 0.92f, 0.85f, 1.f));
			for (int j = 1; j <= 5; ++j) {
				const float k = float(j) / 5.f;
				sprite(toWorld(b.pos - b.vel * 0.03f * k), b.radius * kScale * (2.6f - 1.4f * k), kHostileShot * glm::vec4(1.2f, 1.1f, 1.f, 0.45f * (1.f - k)));
			}
		} else {
			const glm::vec4 col = weaponColor(b.weapon);
			const glm::vec3 tail = toWorld(b.pos - b.vel * (b.homing ? 0.08f : 0.025f));
			segment(lines, tail, p, col * glm::vec4(1, 1, 1, 0.1f), col);
			if (b.homing) circle(lines, p, 0.12f, col, 6, m_time * 8.f);
			// the rig's fire glows too: a flash at the muzzle as it leaves, then each
			// weapon its own way (a laser bolt, a hot pellet, a crackling orb)
			const float speed = glm::length(b.vel);
			const glm::vec2 f = speed > 0.f ? b.vel / speed : glm::vec2(1.f, 0.f);
			const float flick = 0.85f + 0.15f * std::sin(m_time * 50.f + b.pos.x * 3.f + b.pos.y * 5.f);
			const float born = b.weapon == Weapon::Icebreaker ? 0.75f : b.weapon == Weapon::FragPacket ? 0.32f : 3.f;
			const float age = born - b.life;
			if (age < 0.06f) {	// the muzzle: where the shot left the rig
				const float m = 1.f - age / 0.06f;
				const glm::vec3 at = toWorld(b.pos - b.vel * age);
				const float share = b.weapon == Weapon::FragPacket ? 0.35f : 1.f;	// six pellets leave at once
				sprite(at, 0.9f * m, col * glm::vec4(1.3f, 1.3f, 1.3f, 0.8f * share));
				sprite(at, 0.35f * m, glm::vec4(1.f, 1.f, 1.f, share));
			}
			if (b.weapon == Weapon::Icebreaker) {
				// a laser bolt: a long white-hot core in a cyan sheath
				const float len = std::min(speed * 0.04f, speed * age);
				for (int j = 0; j <= 16; ++j) {
					const float k = float(j) / 16.f;
					const glm::vec3 q = toWorld(b.pos - f * len * k);
					sprite(q, (0.42f - 0.2f * k) * flick, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.75f * (1.f - 0.7f * k)));
					sprite(q, 0.13f - 0.06f * k, glm::vec4(1.f, 1.f, 1.f, 0.95f * (1.f - k)));
				}
				segment(lines, toWorld(b.pos - f * len), p, glm::vec4(1.f, 1.f, 1.f, 0.f), glm::vec4(1.f));
			} else if (b.weapon == Weapon::FragPacket) {
				// a hot pellet with a short spark trail
				sprite(p, 0.5f * flick, col * glm::vec4(1.3f, 1.2f, 1.1f, 0.85f));
				sprite(p, 0.16f, glm::vec4(1.f, 0.97f, 0.85f, 1.f));
				for (int j = 1; j <= 5; ++j) {
					const float k = float(j) / 5.f;
					sprite(toWorld(b.pos - b.vel * 0.02f * k), 0.3f * (1.f - 0.6f * k), col * glm::vec4(1.2f, 1.f, 0.8f, 0.6f * (1.f - k)));
				}
			} else if (b.weapon == Weapon::LogicBomb) {
				// a crackling orb: a pulsing halo, two sparks circling it, a long smoky trail
				const float pulse = 0.8f + 0.2f * std::sin(m_time * 18.f);
				sprite(p, 1.1f * pulse, col * glm::vec4(1.2f, 1.2f, 1.3f, 0.7f));
				sprite(p, 0.32f, glm::vec4(1.f, 0.95f, 1.f, 1.f));
				for (int k = 0; k < 2; ++k) {
					const float a = m_time * 14.f + float(k) * kPi;
					sprite(p + glm::vec3(std::cos(a), 0.f, std::sin(a)) * 0.28f, 0.14f, glm::vec4(1.f, 0.9f, 1.f, 0.95f));
				}
				for (int j = 1; j <= 12; ++j) {
					const float k = float(j) / 12.f;
					sprite(toWorld(b.pos - b.vel * 0.09f * k), 0.5f * (1.f - 0.5f * k), col * glm::vec4(1.1f, 1.f, 1.2f, 0.5f * (1.f - k)));
				}
			}
		}
	}
	if (!glow.empty()) {
		fx::ParticleBatch batch;
		batch.trackId = kGlowId;
		batch.texture = "glow";
		batch.blend = fx::BlendMode::Additive;
		batch.orient = fx::ParticleOrient::Camera;
		batch.first = list.particles.size();
		batch.count = glow.size();
		list.particles.insert(list.particles.end(), glow.begin(), glow.end());
		list.batches.push_back(std::move(batch));
	}

	// the rig and its aim
	if (r.outcome != RiftOutcome::Crashed) {
		const float yaw = std::atan2(-r.facing.y, r.facing.x);
		const bool blink = r.invulnerable > 0.f && std::fmod(m_time * 30.f, 1.f) < 0.5f;
		const glm::vec4 cyan{ 0.2f, 0.95f, 1.f, 1.f };
		glm::mat4 m = glm::translate(glm::mat4(1.f), toWorld(r.pos));
		m = glm::scale(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), glm::vec3(1.7f));
		float glow = blink ? 5.f : 3.f + pulse;
		const glm::vec4 trim = blink ? glm::vec4(1.f) : corruptfx::trim(cyan, r.corruption, m_time, glow);
		put(list, kShipId, m_meshes.rigShape(r.chassis), m, trim, glow);
		glm::vec3 off;
		if (!blink && corruptfx::ghost(r.corruption, m_time, 1.7f, off))
			put(list, kGhostId, { nullptr, m_meshes.rigShape(r.chassis).trim }, glm::translate(glm::mat4(1.f), off) * m, ui::corrupt, 2.f);
		corruptfx::pixels(lines, toWorld(r.pos, 0.1f), 0.32f, r.corruption, m_time);
		// the firewall as a ring round the rig
		if (r.maxFirewall > 0.f && r.firewall > 0.f)
			circle(lines, toWorld(r.pos, 0.2f), 0.5f, cyan * glm::vec4(1, 1, 1, 0.15f + 0.5f * r.firewall / r.maxFirewall), 24, m_time);
		if (!r.over()) {
			const glm::vec3 a = toWorld(r.pos, 0.05f), z = toWorld(aim, 0.05f);
			segment(lines, a, z, cyan * glm::vec4(1, 1, 1, 0.f), cyan * glm::vec4(1, 1, 1, 0.25f));
			const glm::vec4 c = cyan * glm::vec4(1, 1, 1, 0.8f);
			circle(lines, z, 0.22f, c, 16);
			segment(lines, z - glm::vec3(0.35f, 0, 0), z - glm::vec3(0.15f, 0, 0), c, c);
			segment(lines, z + glm::vec3(0.35f, 0, 0), z + glm::vec3(0.15f, 0, 0), c, c);
			segment(lines, z - glm::vec3(0, 0, 0.35f), z - glm::vec3(0, 0, 0.15f), c, c);
			segment(lines, z + glm::vec3(0, 0, 0.35f), z + glm::vec3(0, 0, 0.15f), c, c);
		}
	}
}

} // namespace cr
