#include "game/sortie_view.h"

#include "game/ground_lines.h"
#include "game/hud_icons.h"
#include "game/hud_style.h"
#include "game/map_view.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

constexpr uint32_t kFloorId = 620000u;
constexpr uint32_t kWallId = 620100u;
constexpr uint32_t kServerId = 620200u;
constexpr uint32_t kPacketId = 620300u;
constexpr float kWallHeight = 0.45f;	///< metres
constexpr glm::vec4 kGate{ 0.3f, 1.f, 1.f, 1.f };

bool seenAt(const Sortie& s, glm::vec2 p)
{
	return std::abs(p.x) < kSectorHalf.x && std::abs(p.y) < kSectorHalf.y && s.seen[size_t(sectorCell(p))] != 0;
}

const Shape& serverShape(const Meshes& m, ServerKind k)
{
	switch (k) {
	case ServerKind::RangerNode: return m.rangerNode;
	case ServerKind::RnD: return m.rnd;
	case ServerKind::Exchange: return m.exchange;
	case ServerKind::Clinic: return m.clinic;
	case ServerKind::Darknet: return m.darknet;
	case ServerKind::Hub: break;
	}
	return m.hub;
}

} // namespace

glm::vec4 landmarkColor(const World& w, int server)
{
	const Server& s = w.servers[size_t(server)];
	switch (s.kind) {
	case ServerKind::RangerNode: return { 0.4f, 1.f, 0.5f, 1.f };
	case ServerKind::RnD: return { 0.55f, 0.6f, 1.f, 1.f };
	case ServerKind::Exchange: return { 1.f, 0.85f, 0.25f, 1.f };
	case ServerKind::Clinic: return { 1.f, 0.35f, 0.5f, 1.f };
	case ServerKind::Darknet: return { 0.7f, 0.2f, 1.f, 1.f };
	case ServerKind::Hub: break;
	}
	return factionColor(w.subnets[size_t(s.subnet)].owner);
}

void SortieView::frame(const Sortie& s, const fx::Box& vp, const fx::Box& free)
{
	const glm::vec2 room = kSectorHalf - kShown;
	m_centre = glm::clamp(s.fight.pos, -room, room);
	m_rview.frame(m_centre, kShown, vp, free);
}

void SortieView::floor(const Sortie& s, glm::vec4 tone, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const
{
	const glm::mat4 under = glm::translate(glm::mat4(1.f), glm::vec3(m_centre.x * RiftView::kScale, 0.f, m_centre.y * RiftView::kScale));
	m_rview.put(list, kFloorId, m_rview.meshes().ground, under, glm::vec4(0.f), 0.f, glm::vec4(0.75f, 0.85f, 1.f, 1.f));
	// the grid, only where the rig has been; its last line towards the dark glows
	const glm::vec4 faint = tone * glm::vec4(1, 1, 1, 0.16f), rim = tone * glm::vec4(1, 1, 1, 0.5f);
	constexpr float y = -0.1f;
	for (int c = 0; c < int(s.seen.size()); ++c) {
		if (!s.seen[size_t(c)]) continue;
		const glm::vec2 p = cellCentre(c), d = glm::abs(p - m_centre);
		if (d.x > 40.f || d.y > 28.f) continue;
		const float h = kSectorCell * 0.5f;
		const auto edge = [&](glm::vec2 a, glm::vec2 b, glm::vec2 beyond) {
			const bool lit = seenAt(s, p + beyond * kSectorCell);
			// a line between two lit cells is drawn once
			if (lit && (beyond.x < 0.f || beyond.y < 0.f)) return;
			segment(lines, RiftView::toWorld(a, y), RiftView::toWorld(b, y), lit ? faint : rim, lit ? faint : rim);
		};
		edge(p + glm::vec2(h, -h), p + glm::vec2(h, h), { 1.f, 0.f });
		edge(p + glm::vec2(-h, -h), p + glm::vec2(-h, h), { -1.f, 0.f });
		edge(p + glm::vec2(-h, h), p + glm::vec2(h, h), { 0.f, 1.f });
		edge(p + glm::vec2(-h, -h), p + glm::vec2(h, -h), { 0.f, -1.f });
	}
	// the sector's own edge
	const glm::vec2 H = kSectorHalf;
	const glm::vec2 corner[4] = { { -H.x, -H.y }, { H.x, -H.y }, { H.x, H.y }, { -H.x, H.y } };
	for (int i = 0; i < 4; ++i)
		for (float up : { -0.08f, 0.25f }) segment(lines, RiftView::toWorld(corner[i], up), RiftView::toWorld(corner[(i + 1) % 4], up), tone, tone);
}

void SortieView::build(const World& w, const Sortie& s, glm::vec2 aim, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const
{
	const float t = s.fight.time;
	const float pulse = 0.5f + 0.5f * std::sin(t * 3.f);
	const Meshes& m = m_rview.meshes();
	const auto shown = [&s](glm::vec2 p) { return seenAt(s, p); };
	const auto fade = [](glm::vec4 c, float a) { return glm::vec4(glm::vec3(c), a); };
	const auto at = [](glm::vec2 p, float h, float scale) {
		return glm::scale(glm::translate(glm::mat4(1.f), RiftView::toWorld(p, h)), glm::vec3(scale));
	};
	glm::vec4 tone = factionColor(w.subnets[size_t(s.fight.subnet)].owner);
	tone.a = 1.f;
	floor(s, tone, list, lines);

	// walls: a row of blocks, each drawn once the rig has seen its cell
	uint32_t wallId = kWallId;
	const glm::vec4 brick = glm::mix(tone, glm::vec4(0.7f, 0.8f, 0.9f, 1.f), 0.5f);
	for (const FlightWall& wall : s.sector.walls) {
		const uint32_t id = wallId++;
		const glm::vec2 mid = (wall.lo + wall.hi) * 0.5f, size = wall.hi - wall.lo;
		bool any = false;
		const auto side = [&](glm::vec2 a, glm::vec2 b) {
			const int n = std::max(1, int(std::ceil(glm::length(b - a) / kSectorCell)));
			for (int i = 0; i < n; ++i) {
				const glm::vec2 p = glm::mix(a, b, float(i) / float(n)), q = glm::mix(a, b, float(i + 1) / float(n));
				if (!shown((p + q) * 0.5f)) continue;
				any = true;
				segment(lines, RiftView::toWorld(p, kWallHeight), RiftView::toWorld(q, kWallHeight), fade(brick, 0.9f), fade(brick, 0.9f));
				segment(lines, RiftView::toWorld(p, 0.f), RiftView::toWorld(q, 0.f), fade(brick, 0.35f), fade(brick, 0.35f));
			}
		};
		const glm::vec2 a = wall.lo, b{ wall.hi.x, wall.lo.y }, c = wall.hi, d{ wall.lo.x, wall.hi.y };
		side(a, b);
		side(b, c);
		side(c, d);
		side(d, a);
		if (!any) continue;
		for (glm::vec2 p : { a, b, c, d })
			if (shown(p)) segment(lines, RiftView::toWorld(p, 0.f), RiftView::toWorld(p, kWallHeight), fade(brick, 0.6f), fade(brick, 0.6f));
		// the ground's slab is 60 m across and 0.04 m thick: squeezed, it makes the block
		const glm::vec3 scale{ size.x * RiftView::kScale / 60.f, kWallHeight / 0.04f, size.y * RiftView::kScale / 60.f };
		glm::mat4 block = glm::translate(glm::mat4(1.f), RiftView::toWorld(mid, 0.16f * scale.y));
		block = glm::scale(block, scale);
		m_rview.put(list, id, m.ground, block, glm::vec4(0.f), 0.f, glm::vec4(1.6f, 1.9f, 2.2f, 1.f));
	}

	// the gate: rings on the floor and a curtain of light
	{
		const glm::vec3 c = RiftView::toWorld(s.sector.gate, 0.02f);
		const float r = kGateRadius * RiftView::kScale;
		circle(lines, c, r, kGate, 48);
		circle(lines, c, r * (0.55f + 0.1f * pulse), fade(kGate, 0.5f), 40, t, true);
		for (int k = 0; k < 16; ++k) {
			const float a = t * 0.4f + float(k) * kPi / 8.f;
			const glm::vec3 p = c + glm::vec3(std::cos(a), 0.f, std::sin(a)) * r;
			segment(lines, p, p + glm::vec3(0.f, 0.9f + 0.2f * pulse, 0.f), fade(kGate, 0.8f), fade(kGate, 0.f));
		}
		// staying in it opens the way out
		if (s.gateTime > 0.f) arc(lines, c, r * 0.8f, -kPi * 0.5f, -kPi * 0.5f + 2.f * kPi * std::min(1.f, s.gateTime / kGateHold), glm::vec4(1.f), 32);
	}

	for (size_t i = 0; i < s.sector.landmarks.size(); ++i) {
		const SortieLandmark& l = s.sector.landmarks[i];
		if (!shown(l.pos)) continue;
		const glm::vec4 c = landmarkColor(w, l.server);
		m_rview.put(list, kServerId + uint32_t(i), serverShape(m, w.servers[size_t(l.server)].kind), at(l.pos, 0.f, 5.f), c, 2.f);
		circle(lines, RiftView::toWorld(l.pos, 0.01f), 1.1f, fade(c, 0.45f), 32, 0.f, true);
	}

	if (s.sector.foundry && shown(*s.sector.foundry)) {
		const glm::vec3 c = RiftView::toWorld(*s.sector.foundry, 0.02f);
		const glm::vec4 forge{ 1.f, 0.55f, 0.15f, 1.f };
		circle(lines, c, 1.f, forge, 6);
		circle(lines, c + glm::vec3(0.f, 0.5f, 0.f), 0.8f, forge, 6);
		for (int k = 0; k < 6; ++k) {
			const float a = float(k) * kPi / 3.f;
			const glm::vec3 d{ std::cos(a), 0.f, std::sin(a) };
			segment(lines, c + d, c + d * 0.8f + glm::vec3(0.f, 0.5f, 0.f), forge, forge);
		}
		const Foundry::State state = s.foundry.state;
		const bool lost = state == Foundry::State::Lost;
		m_rview.put(list, kServerId + 90u, m.rnd, at(*s.sector.foundry, 0.f, 4.f), lost ? glm::vec4(0.3f, 0.12f, 0.1f, 1.f) : forge, lost ? 0.3f : 1.5f + pulse);
		// the pad to dock at, then how far the rig may stray
		if (state == Foundry::State::Idle) circle(lines, c, kFoundryPad * RiftView::kScale * (0.9f + 0.1f * pulse), fade(forge, 0.8f), 32, t, true);
		if (state == Foundry::State::Working) {
			const bool near = glm::length(s.fight.pos - *s.sector.foundry) <= kFoundryReach;
			circle(lines, c, kFoundryReach * RiftView::kScale, near ? fade(forge, 0.6f) : fade(ui::bad, 0.4f + 0.6f * pulse), 72, t * 0.2f, true);
		}
	}

	// lost packets: boxes in their salvage's colours; a towed cluster hangs on a line
	glm::vec2 hook = s.fight.pos;
	const auto cluster = [&](size_t i, bool towed) {
		const SortieCluster& c = s.sector.clusters[i];
		int n = 0;
		for (int kind = 0; kind < int(c.units.size()); ++kind)
			for (int k = 0; k < c.units[size_t(kind)] && n < 9; ++k, ++n) {
				const float a = float(n) * 2.4f + t * (towed ? 0.9f : 0.35f), r = n == 0 ? 0.f : 0.42f * std::sqrt(float(n));
				const glm::vec2 p = c.pos + glm::vec2(std::cos(a), std::sin(a)) * r;
				m_rview.put(list, kPacketId + uint32_t(i) * 10u + uint32_t(n), m.datablock,
					glm::rotate(at(p, 0.25f + 0.06f * std::sin(t * 2.f + float(n)), 2.f), t + float(n), glm::vec3(0.f, 1.f, 0.f)), salvageColor(Salvage(kind)), 2.f);
			}
		if (!towed) circle(lines, RiftView::toWorld(c.pos, 0.02f), 0.75f + 0.08f * pulse, fade(ui::data, c.hookIn > 0.f ? 0.2f : 0.7f), 28, t * 0.5f, true);
	};
	for (size_t i = 0; i < s.sector.clusters.size(); ++i)
		if (s.sector.clusters[i].state == SortieCluster::State::Floor && shown(s.sector.clusters[i].pos)) cluster(i, false);
	for (int i : s.tow) {
		cluster(size_t(i), true);
		const glm::vec2 p = s.sector.clusters[size_t(i)].pos;
		segment(lines, RiftView::toWorld(hook, 0.25f), RiftView::toWorld(p, 0.25f), fade(ui::data, 0.9f), fade(ui::data, 0.5f));
		hook = p;
	}

	m_rview.actors(s.fight, aim, list, lines, shown);
}

} // namespace cr
