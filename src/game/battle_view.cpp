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
	}
	return 0.2f;
}

glm::vec3 BattleView::shotEnd(const Shot& s, size_t i)
{
	const glm::vec3 a = toWorld(s.fromPos);
	glm::vec3 z = toWorld(s.toPos);
	if (!s.hit) {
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

glm::vec2 BattleView::unitPos(const Battle& b, int u) const
{
	const Combatant& c = b.units[size_t(u)];
	if (!animating()) return c.pos;
	return glm::mix(c.from, c.pos, smooth(m_anim / kMove));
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
			// a beam that strikes at once, holds, flickers and fades
			const float life = 0.3f;
			if (t > life) break;
			const float reach = std::min(1.f, t / fly);
			const float fade = 1.f - smooth((t - fly) / (life - fly));
			const float flick = 0.8f + 0.2f * std::sin(m_time * 90.f + float(i) * 1.7f);
			const glm::vec3 end = glm::mix(a, z, reach);
			const float len = glm::length(end - a);
			const int n = std::max(2, int(len / 0.04f));
			for (int k = 0; k <= n; ++k) {
				const glm::vec3 p = glm::mix(a, end, float(k) / float(n));
				sprite(p, 0.2f * flick, col * glm::vec4(0.9f, 0.9f, 0.9f, 0.55f * fade));
				sprite(p, 0.07f, white * glm::vec4(1.f, 1.f, 1.f, 0.9f * fade));
			}
			segment(lines, a, end, white * glm::vec4(1, 1, 1, fade), white * glm::vec4(1, 1, 1, fade));
			if (reach >= 1.f) sprite(end, 0.45f * flick, col * glm::vec4(1.2f, 1.2f, 1.2f, fade));
			break;
		}
		case Weapon::FragPacket: {
			// three packets lobbed in a spread, each with a short trail
			const glm::vec3 d = glm::normalize(z - a + glm::vec3(1e-4f));
			const glm::vec3 side{ -d.z, 0.f, d.x };
			const float len = glm::length(z - a);
			for (int k = 0; k < 3; ++k) {
				const float lag = 0.03f * float(k);
				const glm::vec3 to = z + side * (float(k) - 1.f) * 0.18f;
				for (int j = 0; j < 10; ++j) {
					const float q = (t - lag - 0.012f * float(j)) / fly;
					if (q < 0.f || q > 1.f) continue;
					const glm::vec3 p = glm::mix(a, to, q) + up * std::sin(kPi * q) * std::min(0.6f, 0.12f * len);
					const float fadeTrail = 1.f - float(j) / 10.f;
					sprite(p, 0.16f * fadeTrail + 0.04f, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.85f * fadeTrail));
					if (j == 0) sprite(p, 0.06f, white);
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
			sprite(head, 0.34f * pulse, col * glm::vec4(1.3f, 1.3f, 1.3f, 1.f));
			sprite(head, 0.11f, white);
			break;
		}
		case Weapon::PurgeLance: {
			// a long red spear thrown from far off: a bright head and a tapering streak
			if (t > fly + 0.12f) break;
			const float q = std::min(1.f, t / fly);
			const float fade = 1.f - smooth((t - fly) / 0.12f);
			const glm::vec3 head = glm::mix(a, z, smooth(q));
			const glm::vec3 tail = glm::mix(a, z, std::max(0.f, smooth(q) - 0.45f));
			for (int j = 0; j <= 12; ++j) {
				const float k = float(j) / 12.f;
				sprite(glm::mix(tail, head, k), 0.05f + 0.16f * k, col * glm::vec4(1.2f, 1.2f, 1.2f, 0.75f * k * fade));
			}
			segment(lines, tail, head, col * glm::vec4(0.6f, 0.6f, 0.6f, 0.f), white * glm::vec4(1, 1, 1, fade));
			sprite(head, 0.22f, white * glm::vec4(1, 1, 1, fade));
			if (q >= 1.f) sprite(z, 0.55f, col * glm::vec4(1.3f, 1.3f, 1.3f, fade));
			break;
		}
		case Weapon::HexSpike:
		case Weapon::PurgeSpike: {
			// a crackling arc that jumps to the target and redraws itself
			const float life = 0.26f;
			if (t > life) break;
			const float reach = std::min(1.f, t / fly);
			const float fade = 1.f - smooth((t - fly) / (life - fly));
			const glm::vec3 end = glm::mix(a, z, reach);
			const glm::vec3 d = glm::normalize(end - a + glm::vec3(1e-4f));
			const glm::vec3 side{ -d.z, 0.f, d.x };
			const uint32_t frame = uint32_t(m_time * 30.f);
			const int n = 9;
			glm::vec3 prev = a;
			for (int k = 1; k <= n; ++k) {
				const float q = float(k) / float(n);
				glm::vec3 p = glm::mix(a, end, q);
				if (k < n) {
					const uint32_t h = uint32_t(i) * 977u + uint32_t(k) * 131u + frame * 7919u;
					p += side * (hash01(h) - 0.5f) * 0.32f + up * (hash01(h + 1u) - 0.5f) * 0.2f;
				}
				segment(lines, prev, p, col * glm::vec4(1.4f, 1.4f, 1.4f, fade), col * glm::vec4(1.4f, 1.4f, 1.4f, fade));
				sprite(p, 0.14f, col * glm::vec4(1.1f, 1.1f, 1.1f, 0.6f * fade));
				prev = p;
			}
			if (reach >= 1.f) sprite(end, 0.4f, col * glm::vec4(1.2f, 1.2f, 1.2f, fade));
			// hex code: a hexagon of green glyph-light where it lands
			if (s.weapon == Weapon::HexSpike && reach >= 1.f && s.hit)
				circle(lines, end + up * 0.05f, 0.35f + 0.25f * (1.f - fade), col * glm::vec4(1.3f, 1.3f, 1.3f, fade), 6);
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
		const float yaw = std::atan2(-dir.y, dir.x);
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
			put(list, unitId(u), m_meshes.pirate, glm::scale(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), glm::vec3(c.boss ? 3.4f : 2.4f)), col,
				c.boss ? 3.2f : 2.5f);
			break;
		case AgentKind::Player: {
			float glow = 3.f + pulse;
			const glm::vec4 trim = hurt ? col : corruptfx::trim(col, c.corruption, m_time, glow);
			const glm::mat4 rig = glm::scale(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), glm::vec3(2.8f));
			put(list, unitId(u), m_meshes.rigShape(c.chassis), rig, trim, glow);
			glm::vec3 off;
			if (corruptfx::ghost(c.corruption, m_time, 2.8f, off))
				put(list, kGhostId, { nullptr, m_meshes.rigShape(c.chassis).trim }, glm::translate(glm::mat4(1.f), off) * rig, ui::corrupt, 2.f);
			corruptfx::pixels(lines, glm::vec3(rig[3]), 0.4f, c.corruption, m_time);
			break;
		}
		case AgentKind::Ranger:
			put(list, unitId(u), m_meshes.rigShape(c.chassis), glm::scale(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), glm::vec3(c.agent < 0 ? 1.8f : 2.3f)),
				col, 2.f);
			break;
		case AgentKind::Wingman:
			put(list, unitId(u), m_meshes.rigShape(c.chassis), glm::scale(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), glm::vec3(2.5f)), col, 2.5f);
			break;
		}
	}

	// shots, once the moves are done
	if (animating() && m_anim >= kMove) shots(b, list, lines);

	// the player's orders: the standing move (dashed, to where it goes) at
	// any time; this round's stretch and the speed ring while the clock waits
	if (b.over()) return;
	const Combatant& me = b.units[size_t(b.player)];
	if (!me.active()) return;
	const glm::vec4 cyan{ 0.3f, 1.f, 1.f, 1.f };
	if (me.hasGoal) {
		const glm::vec3 a = toWorld(unitPos(b, b.player), 0.03f), z = toWorld(me.goal, 0.03f);
		const int dashes = std::max(2, int(glm::distance(a, z) / 0.12f)) | 1;
		for (int i = 0; i < dashes; i += 2)
			segment(lines, glm::mix(a, z, float(i) / float(dashes)), glm::mix(a, z, float(i + 1) / float(dashes)),
				cyan * glm::vec4(1, 1, 1, 0.5f), cyan * glm::vec4(1, 1, 1, 0.5f));
		circle(lines, z, 0.16f + 0.04f * pulse, cyan, 20);
		cross(lines, z, 0.1f, cyan);
	}
	if (animating()) {
		// the lock, from where the rig is now
		if (me.target >= 0 && b.units[size_t(me.target)].active()) {
			const glm::vec4 red{ 1.f, 0.35f, 0.3f, 0.6f };
			const glm::vec3 a = toWorld(unitPos(b, b.player)), z = toWorld(unitPos(b, me.target));
			for (int i = 0; i < 14; i += 2) segment(lines, glm::mix(a, z, float(i) / 14.f), glm::mix(a, z, float(i + 1) / 14.f), red, red);
		}
		return;
	}
	const glm::vec3 at = toWorld(me.pos, 0.02f), to = toWorld(me.plot, 0.02f);
	circle(lines, at, me.speed * kScale, cyan * glm::vec4(1, 1, 1, 0.45f), 48, true);
	if (glm::distance(me.pos, me.plot) > 0.05f) {
		segment(lines, at, to, cyan * glm::vec4(1, 1, 1, 0.4f), cyan);
		segment(lines, toWorld(me.pos), toWorld(me.plot), cyan * glm::vec4(1, 1, 1, 0.15f), cyan * glm::vec4(1, 1, 1, 0.6f));
	}
	cross(lines, to, 0.14f, cyan);
	if (glm::length(me.plot) > b.radius) circle(lines, to, 0.3f + 0.1f * pulse, glm::vec4(1.f, 0.3f, 0.3f, 1.f), 24);
	// weapon ranges from where the move ends
	for (const Mount& m : me.mounts) {
		if (!m.armed || m.broken()) continue;
		const glm::vec4 c = weaponColor(m.weapon);
		circle(lines, glm::vec3(to.x, 0.f, to.z), weaponSpec(m.weapon).range * kScale, c * glm::vec4(1, 1, 1, 0.35f), 72);
	}
	if (hovering) {
		Battle probe;	// clampMove only reads the unit
		probe.units = { me };
		const glm::vec2 h = clampMove(probe, 0, hover);
		segment(lines, at, toWorld(h, 0.02f), cyan * glm::vec4(1, 1, 1, 0.1f), cyan * glm::vec4(1, 1, 1, 0.35f));
		circle(lines, toWorld(h, 0.02f), 0.12f, cyan * glm::vec4(1, 1, 1, 0.5f), 16);
	}
	// the lock
	if (me.target >= 0 && b.units[size_t(me.target)].active()) {
		const glm::vec2 tp = b.units[size_t(me.target)].pos;
		const glm::vec4 red{ 1.f, 0.35f, 0.3f, 1.f };
		const glm::vec3 a = toWorld(me.plot), z = toWorld(tp);
		const int dashes = 14;
		for (int i = 0; i < dashes; i += 2)
			segment(lines, glm::mix(a, z, float(i) / float(dashes)), glm::mix(a, z, float(i + 1) / float(dashes)), red, red);
		const glm::mat4 ring = glm::scale(glm::rotate(glm::translate(glm::mat4(1.f), toWorld(tp, 0.05f)), m_time, glm::vec3(0, 1, 0)),
			glm::vec3(1.2f));
		put(list, kTargetRingId, m_meshes.ring, ring, red, 1.5f + pulse);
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
