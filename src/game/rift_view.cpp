#include "game/rift_view.h"
#include "game/battle_view.h"
#include "game/corruption_fx.h"
#include "game/hud_style.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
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


const glm::vec4 kCollapse{ 1.f, 0.15f, 0.2f, 1.f };	///< the floor as the rift falls apart
const glm::vec4 kCalm{ 0.3f, 1.f, 1.f, 1.f };		///< the floor once the exit opens

uint32_t mix32(uint32_t x)
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}

/// 0..1 from two keys, the same every frame.
float hash01(uint32_t a, uint32_t b) { return float(mix32(a * 0x9e3779b9u + mix32(b)) >> 8) / 16777216.f; }

/// What the rift is doing, as the floor shows it.
struct Mood {
	float decay = 0.f;	///< 0..1 across the last half of the collapse clock
	float calm = 0.f;	///< 0..1 in the two seconds after the last wave falls
	float wave = 0.f;	///< since the current wave came in, in seconds
	float lull = -1.f;	///< 0..1 across the pause before the next wave, -1 outside it
	bool boss = false;	///< the last wave, the boss's, is on
};

Mood moodOf(const RiftRun& r)
{
	Mood m;
	m.calm = r.won ? std::clamp((r.time - r.wonAt) / 2.f, 0.f, 1.f) : 0.f;
	const float t = r.won ? r.wonAt : r.time;	// the clock stops once the rift is won
	m.decay = std::clamp(1.f - (r.collapseAt - t) / (0.5f * r.collapseAt), 0.f, 1.f) * (1.f - m.calm);
	m.wave = r.time - r.waveAt;
	const bool clear = std::none_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.alive; });
	if (clear && !r.exitOpen && r.wave < r.waves) m.lull = std::clamp(1.f - r.waveDelay / 2.f, 0.f, 1.f);
	m.boss = r.wave >= r.waves && !r.won;
	return m;
}

/// The floor's data speed, in metres a second.
float flowRate(const Mood& m) { return 1.6f * (1.f + 3.f * m.decay) * (1.f - 0.6f * m.calm) * (1.f + 2.f * std::exp(-2.f * m.wave)); }

/// An axis-aligned rectangle in the floor plane.
void rect(std::vector<fx::LineVertex>& lines, glm::vec2 h, float y, glm::vec4 col, bool dashed = false)
{
	const glm::vec3 c[4] = { { -h.x, y, -h.y }, { h.x, y, -h.y }, { h.x, y, h.y }, { -h.x, y, h.y } };
	for (int i = 0; i < 4; ++i) {
		if (!dashed) {
			segment(lines, c[i], c[(i + 1) % 4], col, col);
			continue;
		}
		const glm::vec3 a = c[i], b = c[(i + 1) % 4];
		const int n = std::max(2, int(glm::length(b - a) / 0.6f));
		for (int k = 0; k < n; k += 2) segment(lines, glm::mix(a, b, float(k) / float(n)), glm::mix(a, b, float(k + 1) / float(n)), col, col);
	}
}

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

void RiftView::update(float dt, const RiftRun* r)
{
	m_time += dt;
	if (r) m_flow += dt * flowRate(moodOf(*r));
}

void RiftView::backdrop(const RiftRun& r, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const
{
	const Mood m = moodOf(r);
	const glm::vec2 H = r.half * kScale;
	const bool carrier = r.kind == RiftKind::Carrier;
	const uint32_t seed = mix32(uint32_t(r.subnet + 2) * 7919u + uint32_t(r.grade) * 131u + uint32_t(r.kind));
	const float flash = m.wave >= 0.f ? std::exp(-1.5f * m.wave) : 0.f;	// 1 as a wave comes in
	const float alarm = m.boss ? 0.5f + 0.5f * std::sin(m_time * 2.5f) : 0.f;
	const float y = -0.1f;
	// the kind's colours, pulled to red as the rift falls apart and to cyan once it is won
	auto tone = [&](glm::vec4 c) {
		c = glm::mix(c, kHostileShot, 0.3f * alarm);
		c = glm::mix(c, kCollapse, 0.75f * m.decay);
		c = glm::mix(c, kCalm, 0.7f * m.calm);
		c.a = 1.f;
		return c;
	};
	auto with = [](glm::vec4 c, float a) { return glm::vec4(glm::vec3(c), a); };
	// heavy daemons sit in the floor like weights on a rubber sheet: the lines round them bend in
	struct Well {
		glm::vec2 c;
		float r, k;
	};
	std::array<Well, 8> wells{};
	int nWells = 0;
	for (const RiftEnemy& e : r.enemies) {
		if (!e.alive || nWells == int(wells.size())) continue;
		float w = e.kind == RiftFoe::Carrier ? 1.f : e.kind == RiftFoe::Warden ? 0.7f : e.kind == RiftFoe::Sentinel ? 0.35f : 0.f;
		if (e.boss) w = std::min(1.f, w + 0.3f);
		w *= 1.f - std::clamp(e.spawnIn / 0.9f, 0.f, 1.f);	// it settles in as it materialises
		if (w > 0.f) wells[size_t(nWells++)] = { e.pos * kScale, e.radius * kScale * 4.f, 0.35f * w };
	}
	auto warp = [&](glm::vec2 p) {
		const float pin = std::clamp(std::min(H.x - std::abs(p.x), H.y - std::abs(p.y)), 0.f, 1.f);	// the walls hold the sheet
		glm::vec2 q = p;
		for (int i = 0; i < nWells; ++i) {
			const glm::vec2 d = p - wells[size_t(i)].c;
			q -= d * (pin * wells[size_t(i)].k * std::exp(-glm::dot(d, d) / (wells[size_t(i)].r * wells[size_t(i)].r)));
		}
		return q;
	};
	// how hard the sheet is stretched at a point: stretched lines catch more light
	auto stretch = [&](glm::vec2 p) {
		float f = 0.f;
		for (int i = 0; i < nWells; ++i) {
			const glm::vec2 d = p - wells[size_t(i)].c;
			f += wells[size_t(i)].k * std::exp(-glm::dot(d, d) / (wells[size_t(i)].r * wells[size_t(i)].r));
		}
		return f;
	};
	auto at = [&](glm::vec2 p, float h) {
		const glm::vec2 q = warp(p);
		return glm::vec3(q.x, h, q.y);
	};
	// a straight floor line, cut fine only where it passes a well so it can bend there
	auto bent = [&](glm::vec2 a, glm::vec2 b, float h, glm::vec4 ca, glm::vec4 cb) {
		const float len = glm::length(b - a);
		float s = 0.f;
		glm::vec3 prev = at(a, h);
		auto lit = [&](glm::vec4 c, glm::vec2 p) { return glm::vec4(glm::vec3(c), std::min(1.f, c.a * (1.f + 2.5f * stretch(p)))); };
		glm::vec4 cPrev = lit(ca, a);
		while (s < len - 1e-4f) {
			const glm::vec2 p = glm::mix(a, b, s / len);
			float step = len - s;
			for (int i = 0; i < nWells; ++i)
				step = std::min(step, std::max(0.2f, glm::length(p - wells[size_t(i)].c) - 2.2f * wells[size_t(i)].r));
			s = std::min(len, s + step);
			const glm::vec2 p2 = glm::mix(a, b, s / len);
			const glm::vec3 q = at(p2, h);
			const glm::vec4 cq = lit(glm::mix(ca, cb, s / len), p2);
			segment(lines, prev, q, cPrev, cq);
			prev = q;
			cPrev = cq;
		}
	};

	glm::vec4 floorTint = carrier ? glm::vec4(0.35f, 0.55f, 0.75f, 1.f) : glm::vec4(0.6f, 0.4f, 0.8f, 1.f);
	floorTint = glm::mix(floorTint, glm::vec4(0.95f, 0.3f, 0.35f, 1.f), 0.6f * m.decay);
	floorTint = glm::mix(floorTint, glm::vec4(0.4f, 0.8f, 0.9f, 1.f), 0.5f * m.calm) * (1.f + 0.5f * flash);
	floorTint.a = 1.f;
	put(list, kGroundId, m_meshes.ground, glm::mat4(1.f), glm::vec4(0.f), 0.f, floorTint);

	// a torn line: near collapse a few grid lines jump sideways for a tenth of a second
	const uint32_t tick = uint32_t(m_time * 10.f);
	auto tear = [&](uint32_t line) {
		return hash01(seed + line, tick) < 0.35f * m.decay * m.decay ? (hash01(seed + line, tick + 7777u) - 0.5f) * 0.6f : 0.f;
	};

	if (!carrier) {
		// a Zero-Day rift: a square grid with circuit traces on it, data packets running along them
		const glm::vec4 grid = tone({ 0.3f, 0.1f, 0.5f, 1.f });
		uint32_t n = 0;
		for (float x = -H.x; x <= H.x + 1e-3f; x += 1.f, ++n) {
			const float k = 0.5f + 0.5f * std::sin(x * 0.6f - m_time * 2.f);
			const float o = std::abs(x) < H.x - 0.5f ? tear(n) : 0.f;
			const glm::vec4 c = o != 0.f ? with(kCollapse, 0.45f) : with(grid, 0.16f + 0.1f * k + 0.2f * flash);
			bent({ x + o, -H.y }, { x + o, H.y }, y, c, c);
		}
		for (float z = -H.y; z <= H.y + 1e-3f; z += 1.f, ++n) {
			const float k = 0.5f + 0.5f * std::sin(z * 0.6f - m_time * 2.f);
			const float o = std::abs(z) < H.y - 0.5f ? tear(n) : 0.f;
			const glm::vec4 c = o != 0.f ? with(kCollapse, 0.45f) : with(grid, 0.16f + 0.1f * k + 0.2f * flash);
			bent({ -H.x, z + o }, { H.x, z + o }, y, c, c);
		}

		constexpr uint32_t kTraces = 18;
		const glm::vec4 trace = tone({ 0.55f, 0.2f, 1.f, 1.f }), packet = tone({ 0.9f, 0.75f, 1.f, 1.f });
		for (uint32_t t = 0; t < kTraces; ++t) {
			const uint32_t key = seed + t * 101u;
			glm::vec2 pts[8];
			int n = 1;
			pts[0] = glm::round(glm::vec2(glm::mix(-H.x + 1.f, H.x - 1.f, hash01(key, 0)), glm::mix(-H.y + 1.f, H.y - 1.f, hash01(key, 1))));
			bool alongX = hash01(key, 2) < 0.5f;
			const int legs = 3 + int(hash01(key, 3) * 4.f);
			float len = 0.f;
			for (int k = 0; k < legs; ++k) {
				const float d = (1.f + std::floor(hash01(key, 10 + k) * 4.f)) * (hash01(key, 20 + k) < 0.5f ? -1.f : 1.f);
				const glm::vec2 q = glm::clamp(pts[n - 1] + (alongX ? glm::vec2(d, 0.f) : glm::vec2(0.f, d)), -H + 0.5f, H - 0.5f);
				alongX = !alongX;
				if (q == pts[n - 1]) continue;
				len += glm::length(q - pts[n - 1]);
				pts[n++] = q;
			}
			if (n < 2) continue;
			const float glow = 0.12f + 0.3f * flash;
			for (int k = 1; k < n; ++k) bent(pts[k - 1], pts[k], y + 0.005f, with(trace, glow), with(trace, glow));
			circle(lines, at(pts[0], y + 0.005f), 0.1f, with(trace, glow + 0.2f), 6);
			circle(lines, at(pts[n - 1], y + 0.005f), 0.1f, with(trace, glow + 0.2f), 6);
			// the point `d` metres along the trace
			auto along = [&](float d) {
				for (int k = 1; k < n; ++k) {
					const float l = glm::length(pts[k] - pts[k - 1]);
					if (d <= l) return glm::mix(pts[k - 1], pts[k], d / l);
					d -= l;
				}
				return pts[n - 1];
			};
			for (uint32_t j = 0; j < 2; ++j) {
				const float u = std::fmod(m_flow * (0.7f + 0.6f * hash01(key, 40 + j)) + hash01(key, 30 + j) * len, len);
				const glm::vec2 a = along(std::max(0.f, u - 0.5f)), b = along(std::max(0.f, u - 0.25f)), c = along(u);
				segment(lines, at(a, y + 0.01f), at(b, y + 0.01f), with(packet, 0.f), with(packet, 0.5f));
				segment(lines, at(b, y + 0.01f), at(c, y + 0.01f), with(packet, 0.5f), with(packet, 0.95f));
			}
		}
	} else {
		// a Carrier rift: a hangar deck of hex plates, some lit, and two launch lanes of chevrons
		constexpr float R = 0.8f;
		const float rowH = std::sqrt(3.f) * R;
		const glm::vec4 plate = tone({ 0.12f, 0.45f, 0.6f, 1.f }), lit = tone({ 0.3f, 0.8f, 1.f, 1.f });
		const uint32_t blink = uint32_t(m_time * 1.5f);
		uint32_t cell = 0;
		for (int col = -int(H.x / (1.5f * R)); col <= int(H.x / (1.5f * R)); ++col)
			for (int row = -int(H.y / rowH) - 1; row <= int(H.y / rowH) + 1; ++row, ++cell) {
				const glm::vec2 c{ float(col) * 1.5f * R, (float(row) + (col & 1 ? 0.5f : 0.f)) * rowH };
				if (std::abs(c.x) + R > H.x + 1e-3f || std::abs(c.y) + 0.5f * rowH > H.y + 1e-3f) continue;
				const float k = 0.5f + 0.5f * std::sin(glm::length(c) * 0.8f - m_time * 2.f);
				const float o = tear(cell);
				const glm::vec4 edge = o != 0.f ? with(kCollapse, 0.45f) : with(plate, 0.13f + 0.08f * k + 0.25f * flash);
				const glm::vec2 cc = c + glm::vec2(o, 0.f);
				for (int e = 0; e < 6; ++e) {
					const float a0 = kPi / 3.f * float(e), a1 = kPi / 3.f * float(e + 1);
					bent(cc + R * glm::vec2(std::cos(a0), std::sin(a0)), cc + R * glm::vec2(std::cos(a1), std::sin(a1)), y, edge, edge);
				}
				// a lit plate: a few at a time, more of them breached red as the rift falls apart
				if (hash01(seed + cell, blink) < 0.05f + 0.2f * m.decay) {
					const glm::vec4 in = with(glm::mix(lit, kCollapse, m.decay), 0.3f + 0.2f * std::sin(m_time * 6.f + float(cell)));
					for (int e = 0; e < 6; ++e) {
						const float a0 = kPi / 3.f * float(e), a1 = kPi / 3.f * float(e + 1);
						segment(lines, at(cc + 0.6f * R * glm::vec2(std::cos(a0), std::sin(a0)), y + 0.005f),
							at(cc + 0.6f * R * glm::vec2(std::cos(a1), std::sin(a1)), y + 0.005f), in, in);
					}
				}
			}
		const glm::vec4 lane = tone({ 1.f, 0.6f, 0.2f, 1.f });
		for (const float side : { -1.f, 1.f }) {
			const float z = side * H.y * 0.55f;
			const float span = 2.f * H.x - 1.f;
			for (float s = 0.f; s < span; s += 1.2f) {
				const float x = -H.x + 0.5f + std::fmod(s + m_flow * side + 100.f * span, span);
				const float edgeFade = std::clamp(std::min(x + H.x, H.x - x) - 0.5f, 0.f, 1.f);
				const glm::vec4 c = with(lane, (0.24f + 0.3f * flash) * edgeFade);
				const glm::vec3 tip = at({ x + side * 0.2f, z }, y + 0.005f);
				segment(lines, tip, at({ x - side * 0.15f, z - 0.3f }, y + 0.005f), c, c);
				segment(lines, tip, at({ x - side * 0.15f, z + 0.3f }, y + 0.005f), c, c);
			}
		}
	}

	// cracks creeping in from the walls as the collapse clock runs down
	if (m.decay > 0.f) {
		constexpr uint32_t kCracks = 8;
		for (uint32_t c = 0; c < kCracks; ++c) {
			const uint32_t key = seed * 3u + c * 977u;
			const int side = int(hash01(key, 0) * 4.f);
			const float along = hash01(key, 1) * 1.6f - 0.8f;
			glm::vec2 p = side == 0 ? glm::vec2(-H.x, along * H.y) : side == 1 ? glm::vec2(H.x, along * H.y) :
					  side == 2 ? glm::vec2(along * H.x, -H.y) : glm::vec2(along * H.x, H.y);
			const glm::vec2 in = side == 0 ? glm::vec2(1, 0) : side == 1 ? glm::vec2(-1, 0) : side == 2 ? glm::vec2(0, 1) : glm::vec2(0, -1);
			const float reach = std::pow(m.decay, 1.3f) * (2.f + 4.f * hash01(key, 2));
			const glm::vec4 col = with(glm::mix(kCollapse, glm::vec4(1.f), 0.25f), 0.45f + 0.3f * hash01(key, tick));
			for (float d = 0.f; d < reach; d += 0.4f) {
				const glm::vec2 q = p + in * std::min(0.4f, reach - d) + glm::vec2(in.y, in.x) * (hash01(key, 100u + uint32_t(d * 10.f)) - 0.5f) * 0.35f;
				segment(lines, at(p, y + 0.01f), at(q, y + 0.01f), col, col);
				p = q;
			}
		}
		// dead pixels: blocks of the floor dropping out, more of them every second
		const int blocks = int(m.decay * m.decay * 16.f);
		const uint32_t fast = uint32_t(m_time * 8.f);
		for (int b = 0; b < blocks; ++b) {
			const glm::vec2 c{ glm::mix(-H.x + 0.5f, H.x - 0.5f, hash01(seed + uint32_t(b), fast)),
				glm::mix(-H.y + 0.5f, H.y - 0.5f, hash01(seed + uint32_t(b), fast + 999u)) };
			const float s = 0.12f + 0.18f * hash01(uint32_t(b), fast + 3u);
			const glm::vec4 col = with(kCollapse, 0.35f + 0.3f * hash01(uint32_t(b), fast + 5u));
			for (float dz = -s; dz <= s + 1e-3f; dz += 0.1f) segment(lines, { c.x - s, y + 0.012f, c.y + dz }, { c.x + s, y + 0.012f, c.y + dz }, col, col);
		}
	}

	// a wave coming in sweeps out from the centre; the boss's comes in twice, red
	const glm::vec4 front = m.boss ? kHostileShot : carrier ? glm::vec4(1.f, 0.6f, 0.2f, 1.f) : glm::vec4(0.8f, 0.55f, 1.f, 1.f);
	for (int pass = 0; pass < (m.boss ? 2 : 1); ++pass) {
		const float t = m.wave - 0.35f * float(pass);
		if (t < 0.f || t > 1.4f) continue;
		const float s = std::min(1.f, t / 1.2f), a = 1.f - t / 1.4f;
		rect(lines, H * s, y + 0.02f, with(front, 0.8f * a));
		rect(lines, H * std::max(0.f, s - 0.04f), y + 0.02f, with(front, 0.35f * a));
	}
	// the pause before the next wave: a dashed frame closing in from the walls
	if (m.lull >= 0.f) {
		const glm::vec4 next = r.wave + 1 >= r.waves ? kHostileShot : front;
		rect(lines, H * (1.f - 0.9f * m.lull), y + 0.02f, with(next, 0.2f + 0.4f * m.lull), true);
	}
}

void RiftView::build(const RiftRun& r, glm::vec2 aim, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const
{
	const float pulse = 0.5f + 0.5f * std::sin(m_time * 3.f);
	const glm::vec2 H = r.half * kScale;
	// the last fifteen seconds: the walls go red and the grid shakes
	const float urgency = r.over() ? 0.f : std::clamp(1.f - r.timeLeft() / 15.f, 0.f, 1.f);
	const glm::vec4 wall = glm::mix(r.kind == RiftKind::Carrier ? glm::vec4(0.2f, 0.55f, 1.f, 1.f) : kViolet, kCollapse, urgency);

	backdrop(r, list, lines);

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

	// the fire over the line work: flat cyberspace shapes from data/effects/textures, one
	// additive batch each (square pixels, thin hexagons, diamonds)
	enum Tex { Square, Hex, Diamond, kTexCount };
	static const char* const kTexName[kTexCount] = { "textures/fx_square.png", "textures/fx_hex2.png", "textures/fx_diamond_s.png" };
	std::vector<fx::ParticleVisual> flat[kTexCount];
	auto shape = [&](glm::vec3 p, float size, glm::vec4 c, Tex tex, float turn = 0.f) {
		fx::ParticleVisual v;
		v.pos = p;
		v.size = size;
		v.color = c;
		v.rotation = turn;
		v.id = uint32_t(flat[tex].size()) + 1u;
		flat[tex].push_back(v);
	};
	auto bands = [](float f) { return f > 0.66f ? 1.f : f > 0.33f ? 0.6f : f > 0.02f ? 0.3f : 0.f; };

	// shockwaves on their way out, fading as they near their reach
	for (const RiftShock& s : r.shocks) {
		const float fade = 1.f - std::clamp(s.radius / kShockReach, 0.f, 1.f);
		const glm::vec3 c = toWorld(s.pos, 0.08f);
		// a rim of small squares round each arc between the gaps, stepping down as it spreads
		const float step = 2.f * kPi / float(kShockGaps), rad = s.radius * kScale;
		const int beads = std::clamp(int(rad * 6.f), 6, 48);
		for (int k = 0; k < kShockGaps; ++k) {
			const float g0 = s.gapAt + step * float(k) + 0.5f * kShockGapWidth, g1 = s.gapAt + step * float(k + 1) - 0.5f * kShockGapWidth;
			for (int j = 0; j <= beads; ++j) {
				const float a = g0 + (g1 - g0) * float(j) / float(beads);
				const glm::vec3 p = c + glm::vec3(std::cos(a), 0.f, std::sin(a)) * rad;
				if (j % 2 == 0) shape(p, 0.14f, ui::shock * glm::vec4(1.f, 1.f, 1.f, 0.8f * bands(fade)), Square);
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
			// a thin hexagon on the motor, a white pixel at the nozzle, a dotted trail that greys
			const glm::vec4 smoke{ 0.75f, 0.6f, 0.65f, 1.f };
			shape(toWorld(b.pos), 0.6f, ui::shock, Hex);
			shape(toWorld(back), 0.16f, glm::vec4(1.f), Square);
			for (int j = 1; j <= 6; ++j) {
				const float k = float(j) / 6.f;
				shape(toWorld(back - f * trail * k), 0.09f, (j < 3 ? ui::shock : smoke) * glm::vec4(1, 1, 1, 0.85f * (1.f - 0.7f * k)), Square);
			}
		} else if (b.hostile) {
			const glm::vec3 tail = toWorld(b.pos - b.vel * 0.035f);
			segment(lines, tail, p, kHostileShot * glm::vec4(1, 1, 1, 0.2f), kHostileShot);
			circle(lines, p, b.radius * kScale, kHostileShot, 8, m_time * 5.f);
			// a turning red diamond round a white pixel, a dotted wake
			const float rad = b.radius * kScale;
			shape(p, rad * 4.5f, kHostileShot, Diamond, m_time * 240.f);
			shape(p, rad * 1.2f, glm::vec4(1.f), Square);
			for (int j = 1; j <= 4; ++j)
				shape(toWorld(b.pos - b.vel * 0.04f * float(j)), rad * 0.7f, kHostileShot * glm::vec4(1, 1, 1, 0.8f - 0.15f * float(j)), Square);
		} else {
			// the rig's fire, flat: a square flashing at the muzzle as it leaves, then an
			// Icebreaker bolt as a hard line with a white pixel at its tip, frag pellets as
			// small squares dropping pixels that cool to red, a logic bomb as a violet hexagon
			// round a white pixel on a dotted trail
			const glm::vec4 col = weaponColor(b.weapon), white{ 1.f };
			const float speed = glm::length(b.vel);
			const glm::vec2 f = speed > 0.f ? b.vel / speed : glm::vec2(1.f, 0.f);
			const float born = b.weapon == Weapon::Icebreaker ? 0.75f : b.weapon == Weapon::FragPacket ? 0.32f : 3.f;
			const float age = born - b.life;
			const glm::vec3 tail = toWorld(b.pos - b.vel * (b.homing ? 0.08f : 0.025f));
			segment(lines, tail, p, col * glm::vec4(1, 1, 1, 0.1f), col);
			if (age < 0.06f) {	// the muzzle: a square stepping out
				const float m = bands(1.f - age / 0.06f);
				const glm::vec3 at = toWorld(b.pos - b.vel * age);
				const float share = b.weapon == Weapon::FragPacket ? 0.4f : 1.f;	// six pellets leave at once
				shape(at, age < 0.03f ? 0.22f : 0.3f, col * glm::vec4(1, 1, 1, 0.8f * m * share), Square);
				shape(at, 0.14f, white * glm::vec4(1, 1, 1, m * share), Square);
			}
			if (b.weapon == Weapon::Icebreaker) {
				const float len = std::min(speed * 0.04f, speed * age);
				segment(lines, toWorld(b.pos - f * len), p, col * glm::vec4(1, 1, 1, 0.3f), white);
				shape(p, 0.2f, col * glm::vec4(1, 1, 1, 0.8f), Square);
				shape(p, 0.12f, white, Square);
			} else if (b.weapon == Weapon::FragPacket) {
				const glm::vec4 orange{ 1.f, 0.45f, 0.12f, 1.f }, red{ 0.9f, 0.18f, 0.08f, 1.f };
				shape(p, 0.2f, col, Square);
				shape(p, 0.1f, white, Square);
				for (int j = 1; j <= 3; ++j) {
					const float k = float(j) / 3.f;
					shape(toWorld(b.pos - b.vel * 0.028f * float(j)), 0.07f, (k < 0.4f ? col : k < 0.75f ? orange : red) * glm::vec4(1, 1, 1, 0.85f - 0.4f * k),
						Square);
				}
			} else if (b.weapon == Weapon::LogicBomb) {
				const glm::vec4 purple{ 0.6f, 0.3f, 1.f, 1.f }, indigo{ 0.35f, 0.2f, 0.85f, 1.f };
				if (b.homing) circle(lines, p, 0.12f, col, 6, m_time * 8.f);
				shape(p, 0.6f, col, Hex);
				shape(p, 0.16f, white, Square);
				for (int j = 1; j <= 6; ++j) {
					const float k = float(j) / 6.f;
					shape(toWorld(b.pos - b.vel * 0.09f * k), 0.08f, (k < 0.35f ? col : k < 0.7f ? purple : indigo) * glm::vec4(1, 1, 1, 0.8f - 0.4f * k), Square);
				}
			}
		}
	}
	for (int k = 0; k < kTexCount; ++k) {
		if (flat[k].empty()) continue;
		fx::ParticleBatch batch;
		batch.trackId = kFlatId + uint32_t(k);
		batch.texture = kTexName[k];
		batch.blend = fx::BlendMode::Additive;
		batch.orient = fx::ParticleOrient::Camera;
		batch.softEdge = 0.f;
		batch.first = list.particles.size();
		batch.count = flat[k].size();
		list.particles.insert(list.particles.end(), flat[k].begin(), flat[k].end());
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
