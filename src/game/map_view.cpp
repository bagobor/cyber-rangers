#include "game/map_view.h"
#include "game/corruption_fx.h"
#include "game/hud_icons.h"
#include "game/hud_style.h"
#include "sim/salvage.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

constexpr float kPi = 3.14159265358979f;
/// Map units to world metres; the map is centred on the origin.
constexpr float kScale = 0.18f;

/// The map's middle at the origin, whatever the network's size.
glm::vec3 toWorld(glm::vec2 p, glm::vec2 size) { return glm::vec3((p.x - size.x * 0.5f) * kScale, 0.f, (p.y - size.y * 0.5f) * kScale); }

float smooth(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }

/// A repeatable number in [0, 1) per object and purpose, so each rig and
/// swarm moves to its own rhythm instead of all in step.
float hash01(int id, uint32_t salt)
{
	uint32_t x = uint32_t(id) * 747796405u + salt * 2891336453u + 0x9e3779b9u;
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return float(x & 0xffffffu) / float(0x1000000);
}

glm::vec4 agentColor(const Agent& a)
{
	switch (a.kind) {
	case AgentKind::Player: return { 0.2f, 0.95f, 1.f, 1.f };
	case AgentKind::Ranger: return { 0.35f, 1.f, 0.45f, 1.f };
	case AgentKind::Wingman: return { 0.62f, 0.72f, 1.f, 1.f };
	case AgentKind::Pirate: return { 1.f, 0.55f, 0.1f, 1.f };
	case AgentKind::Purger: return ui::strainColor(int(a.strain));	// as in a battle
	}
	return glm::vec4(1.f);
}

/// A run of floor circuitry: right-angled and diagonal steps from a start,
/// ending in a pad. Laid once, the same for every network.
struct Trace {
	std::vector<glm::vec3> points;
	float length = 0.f;
	float phase = 0.f;	///< where its pulse starts, in [0, 1)
	float speed = 0.f;	///< pulses per second
};

const std::vector<Trace>& floorTraces()
{
	static const std::vector<Trace> traces = [] {
		std::vector<Trace> out;
		const float y = -0.105f;
		for (int i = 0; i < 640; ++i) {
			Trace t;
			glm::vec2 p{ std::floor((hash01(i, 40) - 0.5f) * 64.f * 2.f) * 0.5f, std::floor((hash01(i, 41) - 0.5f) * 44.f * 2.f) * 0.5f };
			t.points.push_back({ p.x, y, p.y });
			int dir = int(hash01(i, 42) * 8.f);
			const int steps = 2 + int(hash01(i, 43) * 4.f);
			for (int k = 0; k < steps; ++k) {
				// turn by 45 degrees left or right, or keep going
				const float r = hash01(i * 16 + k, 44);
				dir = (dir + (r < 0.3f ? 1 : r < 0.6f ? 7 : 0)) % 8;
				const glm::vec2 d{ std::cos(float(dir) * kPi * 0.25f), std::sin(float(dir) * kPi * 0.25f) };
				const float len = 0.5f + std::floor(hash01(i * 16 + k, 45) * 5.f) * 0.5f;
				p += d * len;
				t.points.push_back({ p.x, y, p.y });
				t.length += len;
			}
			t.phase = hash01(i, 46);
			t.speed = 0.08f + 0.12f * hash01(i, 47);
			out.push_back(std::move(t));
		}
		return out;
	}();
	return traces;
}

glm::vec3 alongTrace(const Trace& t, float d)
{
	for (size_t k = 1; k < t.points.size(); ++k) {
		const float seg = glm::distance(t.points[k - 1], t.points[k]);
		if (d <= seg) return glm::mix(t.points[k - 1], t.points[k], seg > 0.f ? d / seg : 0.f);
		d -= seg;
	}
	return t.points.back();
}

void addLine(std::vector<fx::LineVertex>& lines, glm::vec3 a, glm::vec3 b, glm::vec4 c)
{
	lines.push_back({ a, c });
	lines.push_back({ b, c });
}

/// Infection soaking into the floor round a subnet: its reach grows with the
/// infection and its edge crawls unevenly.
struct Blot {
	glm::vec2 c;
	float reach;
	float strength;	///< 0..1, how far the floor under it has turned
	uint32_t seed;
};

const glm::vec3 kSick{ 1.f, 0.12f, 0.16f };

/// The infection beats: a wave runs out of each infected node every 1 / kWaveRate seconds.
constexpr float kNodeRadius = 0.66f;	///< a subnet platform's rim
constexpr float kWaveRate = 0.2f;
constexpr float kWaveLength = 6.f;		///< from one crest to the next: a patch holds one wave
/// A crest is a bell about a node radius wide (down to a tenth of its height),
/// three times steeper ahead of the peak than behind it.
constexpr float kWaveFront = kNodeRadius / 8.6f;
constexpr float kWaveBack = 3.f * kWaveFront;

/// The wave's height, 0..1, `dist` from a node.
float waveAt(float dist, uint32_t seed, float time)
{
	float x = std::fmod(dist - kWaveRate * kWaveLength * time + 0.31f * float(seed % 29u), kWaveLength);
	if (x < 0.f) x += kWaveLength;
	// x past the crest just gone by, which is behind the next one
	const float ahead = x / kWaveFront, behind = (kWaveLength - x) / kWaveBack;
	return std::max(std::exp(-0.5f * ahead * ahead), std::exp(-0.5f * behind * behind));
}

struct Taint {
	float t = 0.f;		///< how infected, 0..1
	float wave = 0.f;	///< the wave passing, 0..1
};

/// How far one node's infection has the floor, `dist` away at angle `a`, 0..1.
float soaked(const Blot& b, float dist, float a, float time)
{
	const float s = float(b.seed);
	const float edge = b.reach * (1.f + 0.18f * std::sin(a * 3.f + s + time * 0.3f) + 0.12f * std::sin(a * 7.f - s * 2.f - time * 0.5f));
	const float f = std::clamp((edge - dist) / (b.reach * 0.55f), 0.f, 1.f);
	return b.strength * f * f * (3.f - 2.f * f);
}

/// How infected the floor is at `p`.
Taint taint(const std::vector<Blot>& blots, glm::vec3 p, float time)
{
	Taint out;
	for (const Blot& b : blots) {
		const glm::vec2 d{ p.x - b.c.x, p.z - b.c.y };
		const float dist = glm::length(d);
		if (dist > b.reach * 1.35f) continue;
		const float t = soaked(b, dist, std::atan2(d.y, d.x), time);
		if (t > out.t) out = { t, waveAt(dist, b.seed, time) };
	}
	return out;
}

/// A floor colour where the infection has reached it.
glm::vec4 sicken(glm::vec4 c, Taint k)
{
	if (k.t <= 0.f) return c;
	const float swell = k.t * k.wave;
	return { glm::mix(glm::vec3(c), kSick, std::min(1.f, k.t * 1.15f)) * (1.f + 0.45f * swell),
		std::min(1.f, c.a * (1.f + 0.35f * k.t + 2.6f * swell)) };
}

} // namespace

glm::vec4 factionColor(Faction f)
{
	switch (f) {
	case Faction::IronNodes: return { 1.f, 0.42f, 0.18f, 1.f };
	case Faction::ProxyGuild: return { 0.75f, 0.35f, 1.f, 1.f };
	case Faction::StandardOS: return { 0.2f, 0.65f, 1.f, 1.f };
	case Faction::NeuralWeavers: return { 0.25f, 1.f, 0.75f, 1.f };
	case Faction::CoreArchitects: return { 1.f, 0.85f, 0.3f, 1.f };
	case Faction::None: break;
	}
	return { 0.5f, 0.5f, 0.5f, 1.f };
}

void fitCamera(fx::OrbitCamera& camera, glm::vec3 mn, glm::vec3 mx, const fx::Box& vp, const fx::Box& free)
{
	camera.target = (mn + mx) * 0.5f;
	camera.distance = std::max(mx.x - mn.x, mx.z - mn.z) * 1.2f;
	// fit the box's screen rectangle to `free`: scale by distance, move by panning
	const glm::vec3 corners[4] = { { mn.x, 0.f, mn.z }, { mx.x, 0.f, mn.z }, { mn.x, 0.f, mx.z }, { mx.x, 0.f, mx.z } };
	for (int it = 0; it < 12; ++it) {
		glm::vec2 lo(1e9f), hi(-1e9f);
		for (const glm::vec3& c : corners) {
			glm::vec2 s;
			if (!projectPoint(camera, c, vp, s)) continue;
			lo = glm::min(lo, s);
			hi = glm::max(hi, s);
		}
		const float k = std::max((hi.x - lo.x) / free.w(), (hi.y - lo.y) / free.h());
		camera.distance *= std::clamp(k, 0.5f, 2.f);
		const glm::vec2 c = (lo + hi) * 0.5f, want{ (free.x0 + free.x1) * 0.5f, (free.y0 + free.y1) * 0.5f };
		const glm::vec2 d = want - c;
		// pan keeps the target on the floor: move it along the ground
		const glm::mat4 v = camera.view();
		glm::vec3 right(v[0][0], v[1][0], v[2][0]);
		glm::vec3 fwd(-v[0][2], 0.f, -v[2][2]);
		right.y = 0.f;
		right = glm::normalize(right);
		fwd = glm::normalize(fwd);
		const float perPixel = 2.f * camera.distance * std::tan(glm::radians(camera.fov) * 0.5f) / std::max(vp.h(), 1.f);
		camera.target += (-d.x * right + d.y * fwd * 1.15f) * perPixel;
	}
}

bool projectPoint(const fx::OrbitCamera& camera, glm::vec3 p, const fx::Box& vp, glm::vec2& out)
{
	const float aspect = vp.w() / std::max(vp.h(), 1.f);
	const glm::vec4 clip = camera.projection(aspect) * camera.view() * glm::vec4(p, 1.f);
	if (clip.w <= 1e-4f) return false;
	const glm::vec2 ndc = glm::vec2(clip) / clip.w;	// y down already (Vulkan)
	out = { vp.x0 + (ndc.x * 0.5f + 0.5f) * vp.w(), vp.y0 + (ndc.y * 0.5f + 0.5f) * vp.h() };
	return true;
}

bool groundPoint(const fx::OrbitCamera& camera, glm::vec2 mouse, const fx::Box& vp, float height, glm::vec3& out)
{
	const float aspect = vp.w() / std::max(vp.h(), 1.f);
	const glm::mat4 inv = glm::inverse(camera.projection(aspect) * camera.view());
	const glm::vec2 ndc{ (mouse.x - vp.x0) / std::max(vp.w(), 1.f) * 2.f - 1.f, (mouse.y - vp.y0) / std::max(vp.h(), 1.f) * 2.f - 1.f };
	glm::vec4 a = inv * glm::vec4(ndc, 0.2f, 1.f), b = inv * glm::vec4(ndc, 0.8f, 1.f);
	if (std::abs(a.w) < 1e-6f || std::abs(b.w) < 1e-6f) return false;
	const glm::vec3 p0 = glm::vec3(a) / a.w, p1 = glm::vec3(b) / b.w;
	const glm::vec3 d = p1 - p0;
	if (std::abs(d.y) < 1e-6f) return false;
	const float t = (height - p0.y) / d.y;
	if (t < 0.f) return false;
	out = p0 + d * t;
	return true;
}

void MapView::frame(const World& w, const fx::Box& vp, const fx::Box& free, bool glide, bool onPlayer)
{
	// the charted subnets, at least a fair stretch of the network around them
	glm::vec3 mn(1e9f), mx(-1e9f);
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		// the Deep Subnet is always on the charts; it pulls the view in only once visited
		if (!w.charted(i) || (w.subnets[size_t(i)].deep && w.chart(i) != Chart::Visited)) continue;
		mn = glm::min(mn, subnetPos(w, i));
		mx = glm::max(mx, subnetPos(w, i));
	}
	if (mn.x > mx.x) mn = mx = subnetPos(w, w.me().subnet);
	const glm::vec3 least{ 11.f, 0.f, 6.5f };
	glm::vec3 c = (mn + mx) * 0.5f, half = glm::max((mx - mn) * 0.5f, least * 0.5f);
	const glm::vec3 rig = agentPos(w, w.player);
	if (onPlayer) {
		// reach the farthest chart from the rig, up to a stretch that keeps labels readable
		c = { rig.x, 0.f, rig.z };
		half = glm::clamp(glm::max(mx - c, c - mn), least * 0.5f, glm::vec3(11.f, 0.f, 7.f));
	}
	mn = c - half;
	mx = c + half;
	// room for the platforms and their labels
	mn -= glm::vec3(1.f, 0.f, 0.9f);
	mx += glm::vec3(1.f, 0.f, 1.3f);
	fx::OrbitCamera goal = camera;
	goal.yaw = 0.f;
	goal.pitch = 60.f;
	goal.fov = 38.f;
	goal.farZ = 200.f;
	fitCamera(goal, mn, mx, vp, free);
	// perspective leaves the box's middle a little off the area's: slide the rig onto it
	glm::vec3 under;
	if (onPlayer && groundPoint(goal, { (free.x0 + free.x1) * 0.5f, (free.y0 + free.y1) * 0.5f }, vp, rig.y, under))
		goal.target += glm::vec3(rig.x - under.x, 0.f, rig.z - under.z);
	if (!glide) {
		camera = goal;
		m_glide = 1.f;
		return;
	}
	m_glideFrom = camera;
	m_glideTo = goal;
	m_glide = 0.f;
}

glm::vec3 MapView::subnetPos(const World& w, int s) const { return toWorld(w.subnets[size_t(s)].pos, w.options.size); }

glm::vec3 MapView::serverPos(const World& w, int server) const
{
	const Server& sv = w.servers[size_t(server)];
	const Subnet& sn = w.subnets[size_t(sv.subnet)];
	const int n = int(sn.servers.size());
	const int k = int(std::find(sn.servers.begin(), sn.servers.end(), server) - sn.servers.begin());
	glm::vec3 c = subnetPos(w, sv.subnet);
	if (n <= 1) return c;
	const float a = 2.f * kPi * float(k) / float(n) + kPi * 0.25f;
	return c + glm::vec3(std::cos(a), 0.f, std::sin(a)) * 0.27f;
}

glm::vec3 MapView::restingPos(const World& w, int id, float time) const
{
	const Agent& a = w.agents[size_t(id)];
	// a wingman flies in formation behind and beside its leader
	if (a.kind == AgentKind::Wingman && a.leader >= 0 && w.agents[size_t(a.leader)].alive) {
		int k = 0;
		for (const Agent& o : w.agents)
			if (o.id < id && o.alive && o.kind == AgentKind::Wingman && o.leader == a.leader) ++k;
		const glm::vec3 lead = restingPos(w, a.leader, time);
		const glm::vec3 centre = a.travelling() ? subnetPos(w, a.destination) : subnetPos(w, a.subnet);
		glm::vec3 back = lead - centre;
		back.y = 0.f;
		back = glm::length(back) > 1e-3f ? glm::normalize(back) : glm::vec3(1.f, 0.f, 0.f);
		const glm::vec3 side = glm::cross(glm::vec3(0.f, 1.f, 0.f), back);
		const float s = (k % 2 == 0 ? 1.f : -1.f) * (0.32f + 0.18f * float(k / 2));
		return lead + back * (0.22f + 0.12f * float(k / 2)) + side * s;
	}
	if (a.travelling()) {
		const float t = 1.f - float(a.travelLeft) / float(std::max(1, a.travelTotal));
		return glm::mix(subnetPos(w, a.subnet), subnetPos(w, a.destination), t) + glm::vec3(0.f, 0.35f, 0.f);
	}
	// rigs in a subnet orbit it: docked ones close in, the rest further out
	std::vector<int> ring;
	for (const Agent& o : w.agents)
		if (o.alive && !o.travelling() && o.subnet == a.subnet && (o.docked >= 0) == (a.docked >= 0) && o.kind != AgentKind::Wingman)
			ring.push_back(o.id);
	const int k = int(std::find(ring.begin(), ring.end(), id) - ring.begin());
	const float slot = 2.f * kPi * float(k) / float(std::max<size_t>(1, ring.size())) + float(a.subnet) * 0.7f;
	if (a.docked >= 0) return subnetPos(w, a.subnet) + glm::vec3(std::cos(slot) * 0.5f, 0.42f, std::sin(slot) * 0.5f);
	// Each subnet's ring turns at its own pace; each rig in it drifts ahead
	// and back of its slot, and flies its own radius and height. The drift
	// is slower than the ring, so a rig never turns round.
	const float ringSpeed = 0.072f + 0.1f * hash01(a.subnet, 1);
	const float drift = 0.08f * std::sin(time * (0.35f + 0.3f * hash01(id, 2)) + 2.f * kPi * hash01(id, 3));
	const float ang = slot + time * ringSpeed + drift;
	const float r = 1.f + 0.16f * (hash01(id, 4) - 0.5f);
	const float h = 0.3f + 0.1f * (hash01(id, 5) - 0.5f);
	return subnetPos(w, a.subnet) + glm::vec3(std::cos(ang) * r, h, std::sin(ang) * r);
}

glm::vec3 MapView::agentPos(const World& w, int id) const { return agentPosAt(w, id, m_time, m_anim); }

glm::vec3 MapView::agentPosAt(const World& w, int id, float t, float anim) const
{
	const glm::vec3 to = restingPos(w, id, t);
	if (anim >= 1.f) return to;
	const auto it = m_from.find(id);
	if (it == m_from.end()) return to;
	return glm::mix(it->second, to, smooth(anim));
}

glm::vec3 MapView::heading(const World& w, int id) const
{
	const Agent& a = w.agents[size_t(id)];
	// the motion over a short step ahead, turn animation included
	const float h = 0.05f;
	glm::vec3 v = agentPosAt(w, id, m_time + h, m_anim < 1.f ? std::min(1.f, m_anim + h / kTurnAnim) : 1.f) - agentPosAt(w, id, m_time, m_anim);
	v.y = 0.f;
	if (glm::length(v) > 2e-4f) return v;
	// at rest: along the route, else along the orbit (the way the ring turns)
	if (a.kind == AgentKind::Wingman && a.leader >= 0 && w.agents[size_t(a.leader)].alive) return heading(w, a.leader);
	glm::vec3 d = a.travelling() ? subnetPos(w, a.destination) - subnetPos(w, a.subnet)
								 : glm::cross(agentPos(w, id) - subnetPos(w, a.subnet), glm::vec3(0, 1, 0));
	d.y = 0.f;
	return d;
}

void MapView::beforeTurn(const World& w)
{
	m_from.clear();
	for (const Agent& a : w.agents)
		if (a.alive) m_from[a.id] = agentPos(w, a.id);
	m_anim = 0.f;
}

void MapView::update(float dt)
{
	m_time += dt;
	if (m_glide < 1.f) {
		m_glide = std::min(1.f, m_glide + dt / 0.9f);
		const float k = smooth(m_glide);
		camera.target = glm::mix(m_glideFrom.target, m_glideTo.target, k);
		camera.distance = glm::mix(m_glideFrom.distance, m_glideTo.distance, k);
		camera.yaw = glm::mix(m_glideFrom.yaw, m_glideTo.yaw, k);
		camera.pitch = glm::mix(m_glideFrom.pitch, m_glideTo.pitch, k);
	}
	if (m_anim < 1.f) m_anim = std::min(1.f, m_anim + dt / kTurnAnim);
}

void MapView::put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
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

void MapView::build(const World& w, int selected, int preview, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const
{
	const float pulse = 0.5f + 0.5f * std::sin(m_time * 3.f);
	const Agent& me = w.me();

	// the floor: a faint grid, circuitry with pulses running along it, and
	// motes of data rising out of it. No slab under them: the frame's clear
	// colour (kFloorClear) is the plate, which keeps it still on screen. A lit
	// slab would move with the map and take vsd's light, and fxforge draws an
	// unlit one over the lines.
	// Infected subnets turn the floor round them red, with veins creeping out.
	std::vector<Blot> blots;
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		const Subnet& s = w.subnets[size_t(i)];
		const float k = s.quarantined ? 1.f : s.infection;
		if (!w.charted(i) || k <= 0.02f) continue;
		const glm::vec3 at = subnetPos(w, i);
		blots.push_back({ { at.x, at.z }, 1.6f + 3.4f * k, std::min(1.f, 0.45f + 0.6f * k), uint32_t(i) * 131u + 7u });
	}
	// a floor line, coloured end by end by what has reached it
	// Where a wave can pass, lines are cut finer than its steep front.
	auto floorLine = [&](glm::vec3 a, glm::vec3 b, glm::vec4 c) {
		const glm::vec2 a2{ a.x, a.z }, ab{ b.x - a.x, b.z - a.z };
		int pieces = 1;
		for (const Blot& k : blots) {
			const float u = std::clamp(glm::dot(k.c - a2, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.f, 1.f);
			if (glm::distance(a2 + ab * u, k.c) < k.reach * 1.3f) {
				pieces = std::max(1, int(std::ceil(glm::length(ab) / (1.3f * kWaveFront))));
				break;
			}
		}
		glm::vec3 p = a;
		glm::vec4 cp = sicken(c, taint(blots, a, m_time));
		for (int i = 1; i <= pieces; ++i) {
			const glm::vec3 q = glm::mix(a, b, float(i) / float(pieces));
			const glm::vec4 cq = sicken(c, taint(blots, q, m_time));
			lines.push_back({ p, cp });
			lines.push_back({ q, cq });
			p = q;
			cp = cq;
		}
	};
	for (int k = -30; k <= 30; ++k) {
		const float a = float(k);
		const glm::vec4 c = k % 5 == 0 ? glm::vec4(0.05f, 0.25f, 0.32f, 0.35f) : glm::vec4(0.04f, 0.16f, 0.22f, 0.2f);
		// in unit pieces, so a colour change stays where it is
		for (int j = -30; j < 30; ++j) {
			floorLine({ a, -0.11f, float(j) }, { a, -0.11f, float(j + 1) }, c);
			floorLine({ float(j), -0.11f, a }, { float(j + 1), -0.11f, a }, c);
		}
	}
	for (const Trace& t : floorTraces()) {
		const glm::vec4 c{ 0.08f, 0.42f, 0.52f, 0.5f };
		for (size_t k = 1; k < t.points.size(); ++k) floorLine(t.points[k - 1], t.points[k], c);
		// a pad at the end
		const glm::vec3 e = t.points.back();
		const float r = 0.09f;
		floorLine(e + glm::vec3(-r, 0, -r), e + glm::vec3(r, 0, -r), c);
		floorLine(e + glm::vec3(r, 0, -r), e + glm::vec3(r, 0, r), c);
		floorLine(e + glm::vec3(r, 0, r), e + glm::vec3(-r, 0, r), c);
		floorLine(e + glm::vec3(-r, 0, r), e + glm::vec3(-r, 0, -r), c);
		// the pulse runs the trace, then rests before the next
		const float u = std::fmod(m_time * t.speed + t.phase, 1.f) * 1.6f;
		if (u < 1.f) {
			const float d = u * t.length;
			floorLine(alongTrace(t, std::max(0.f, d - 0.35f)), alongTrace(t, d), glm::vec4(0.3f, 0.95f, 1.f, 0.85f));
		}
	}
	// chips: outlined blocks with pins down their long sides
	for (int i = 0; i < 90; ++i) {
		const glm::vec3 c{ std::floor((hash01(i, 80) - 0.5f) * 64.f) + 0.25f, -0.104f, std::floor((hash01(i, 81) - 0.5f) * 44.f) + 0.25f };
		const float hw = 0.3f + 0.5f * hash01(i, 82), hd = 0.2f + 0.3f * hash01(i, 83);
		const glm::vec4 col{ 0.1f, 0.4f, 0.5f, 0.45f };
		floorLine(c + glm::vec3(-hw, 0, -hd), c + glm::vec3(hw, 0, -hd), col);
		floorLine(c + glm::vec3(hw, 0, -hd), c + glm::vec3(hw, 0, hd), col);
		floorLine(c + glm::vec3(hw, 0, hd), c + glm::vec3(-hw, 0, hd), col);
		floorLine(c + glm::vec3(-hw, 0, hd), c + glm::vec3(-hw, 0, -hd), col);
		const int pins = int(hw / 0.12f);
		for (int k = 0; k <= pins; ++k) {
			const float x = -hw + 2.f * hw * float(k) / float(std::max(pins, 1));
			floorLine(c + glm::vec3(x, 0, -hd), c + glm::vec3(x, 0, -hd - 0.1f), col);
			floorLine(c + glm::vec3(x, 0, hd), c + glm::vec3(x, 0, hd + 0.1f), col);
		}
		// a status light that blinks now and then
		if (std::fmod(m_time * (0.3f + 0.5f * hash01(i, 84)) + hash01(i, 85), 1.f) < 0.15f)
			floorLine(c + glm::vec3(-hw * 0.5f, 0, 0), c + glm::vec3(hw * 0.5f, 0, 0), glm::vec4(0.4f, 1.f, 1.f, 0.8f));
	}
	for (int i = 0; i < 320; ++i) {
		const float x = (hash01(i, 60) - 0.5f) * 64.f, z = (hash01(i, 61) - 0.5f) * 44.f;
		const float life = std::fmod(m_time * (0.05f + 0.06f * hash01(i, 62)) + hash01(i, 63), 1.f);
		const float h = -0.1f + life * 2.2f;
		const float a = std::sin(life * kPi) * 0.55f;
		floorLine({ x, h, z }, { x, h + 0.12f, z }, glm::vec4(0.25f, 0.8f, 1.f, a));
	}

	// the wave itself, a faint glow across the gaps between the floor's lines:
	// close circles, each as bright as the bell is there
	constexpr int kArcs = 48;
	constexpr float kRingStep = 0.04f;
	for (const Blot& b : blots)
		for (float r = kNodeRadius; r < b.reach * 1.2f; r += kRingStep) {
			const float w = waveAt(r, b.seed, m_time);
			if (w < 0.08f) continue;
			glm::vec3 p{};
			float pa = 0.f;
			for (int i = 0; i <= kArcs; ++i) {
				const float a = 2.f * kPi * float(i) / float(kArcs);
				const float dir = std::atan2(std::sin(a), std::cos(a));	// as taint() measures it
				const glm::vec3 q{ b.c.x + std::cos(a) * r, -0.108f, b.c.y + std::sin(a) * r };
				const float qa = 0.2f * w * soaked(b, r, dir, m_time);
				if (i > 0 && (pa > 0.004f || qa > 0.004f)) {
					lines.push_back({ p, glm::vec4(kSick, pa) });
					lines.push_back({ q, glm::vec4(kSick, qa) });
				}
				p = q;
				pa = qa;
			}
		}
	// veins: crooked branches out of each infected subnet, a beat running along them
	for (const Blot& b : blots) {
		const int branches = 5 + int(b.strength * 5.f);
		for (int i = 0; i < branches; ++i) {
			const uint32_t key = b.seed * 64u + uint32_t(i);
			float heading = 2.f * kPi * (float(i) + 0.7f * hash01(key, 1)) / float(branches);
			glm::vec3 p{ b.c.x + std::cos(heading) * 0.55f, -0.102f, b.c.y + std::sin(heading) * 0.55f };
			const float length = b.reach * (0.55f + 0.45f * hash01(key, 2));
			for (float d = 0.f; d < length; d += 0.3f) {
				const uint32_t step = key * 97u + uint32_t(d / 0.3f);
				heading += (hash01(step, 3) - 0.5f) * 1.3f;
				const glm::vec3 q = p + glm::vec3(std::cos(heading), 0.f, std::sin(heading)) * 0.3f;
				const float a = b.strength * (1.f - 0.75f * d / length);
				auto beat = [&](glm::vec3 v) {
					const float w = waveAt(glm::distance(glm::vec2(v.x, v.z), b.c), b.seed, m_time);
					return glm::vec4(kSick * (1.f + 0.45f * w), a * (0.35f + 0.65f * w));
				};
				for (int j = 0; j < 3; ++j) {
					const glm::vec3 u = glm::mix(p, q, float(j) / 3.f), v = glm::mix(p, q, float(j + 1) / 3.f);
					lines.push_back({ u, beat(u) });
					lines.push_back({ v, beat(v) });
				}
				// a side shoot now and then
				if (hash01(step, 4) < 0.22f) {
					const float side = heading + (hash01(step, 5) < 0.5f ? 1.f : -1.f);
					addLine(lines, q, q + glm::vec3(std::cos(side), 0.f, std::sin(side)) * 0.35f, beat(q) * glm::vec4(1.f, 1.f, 1.f, 0.7f));
				}
				p = q;
			}
		}
	}

	// links: both ends charted; a charted subnet's links into the unknown fade out
	auto linkColor = [&](const Subnet& s) {
		return s.quarantined ? glm::vec4(0.9f, 0.1f, 0.15f, 0.6f) : factionColor(s.owner) * glm::vec4(0.6f, 0.6f, 0.6f, 0.5f);
	};
	for (int a = 0; a < int(w.subnets.size()); ++a)
		for (int b : w.subnets[size_t(a)].links) {
			const bool ka = w.charted(a), kb = w.charted(b);
			if (!ka && !kb) continue;
			const glm::vec3 up(0, 0.02f, 0);
			if (!ka || !kb) {
				const int from = ka ? a : b, to = ka ? b : a;
				const glm::vec3 pa = subnetPos(w, from) + up, pb = subnetPos(w, to) + up;
				const glm::vec4 c = linkColor(w.subnets[size_t(from)]);
				for (int k = 0; k < 6; k += 2)
					addLine(lines, glm::mix(pa, pb, 0.06f * float(k)), glm::mix(pa, pb, 0.06f * float(k + 1)),
						glm::vec4(glm::vec3(c), c.a * (1.f - float(k) / 6.f)));
				continue;
			}
			if (b < a) continue;
			const Subnet& sa = w.subnets[size_t(a)];
			const Subnet& sb = w.subnets[size_t(b)];
			glm::vec4 ca = linkColor(sa), cb = linkColor(sb);
			const bool mine = !me.travelling() && ((a == me.subnet && b == selected) || (b == me.subnet && a == selected));
			if (mine) ca = cb = glm::vec4(1.f, 1.f, 0.6f, 0.6f + 0.4f * pulse);
			const glm::vec3 pa = subnetPos(w, a) + up, pb = subnetPos(w, b) + up;
			lines.push_back({ pa, ca });
			lines.push_back({ pb, cb });
			// packets on the wire, each link at its own pace
			if (!sa.quarantined && !sb.quarantined) {
				const float len = glm::distance(pa, pb);
				const int seed = a * 64 + b;
				for (int k = 0; k < 2; ++k) {
					float u = std::fmod(m_time * (0.25f + 0.2f * hash01(seed, 70 + uint32_t(k))) / std::max(len, 0.5f) * 2.f + hash01(seed, 72 + uint32_t(k)), 1.f);
					if (k == 1) u = 1.f - u;	// one each way
					const float du = std::min(0.5f, 0.12f / std::max(len, 0.1f));
					const glm::vec4 c = glm::mix(k ? cb : ca, glm::vec4(1.f), 0.5f) * glm::vec4(1, 1, 1, 0) + glm::vec4(0, 0, 0, 0.9f);
					addLine(lines, glm::mix(pa, pb, u) + up, glm::mix(pa, pb, std::clamp(u + (k ? -du : du), 0.f, 1.f)) + up, c);
				}
			}
		}
	// the player's jump in progress
	if (me.travelling()) {
		const glm::vec3 p = agentPos(w, me.id);
		lines.push_back({ p, glm::vec4(0.3f, 1.f, 1.f, 1.f) });
		lines.push_back({ subnetPos(w, me.destination) + glm::vec3(0, 0.35f, 0), glm::vec4(0.3f, 1.f, 1.f, 0.2f) });
	}
	// a route: plotted (solid), or the one a far hovered or selected subnet would take (dashed)
	auto routeLine = [&](int from, const std::vector<int>& route, bool dashed) {
		const glm::vec3 up(0.f, 0.05f, 0.f);
		for (int s : route) {
			const glm::vec3 a = subnetPos(w, from) + up, b = subnetPos(w, s) + up;
			const int pieces = dashed ? 9 : 1;
			for (int k = 0; k < pieces; k += dashed ? 2 : 1) {
				const float t0 = float(k) / float(pieces), t1 = float(k + 1) / float(pieces);
				const glm::vec4 c = dashed ? glm::vec4(1.f, 1.f, 0.6f, 0.65f + 0.3f * pulse) : glm::vec4(0.3f, 1.f, 1.f, 0.75f);
				lines.push_back({ glm::mix(a, b, t0), c });
				lines.push_back({ glm::mix(a, b, t1), c });
			}
			from = s;
		}
	};
	if (me.travelling() && !me.route.empty()) routeLine(me.destination, me.route, false);
	else if (!me.travelling() && preview >= 0 && preview != me.subnet && !w.linked(me.subnet, preview))
		routeLine(me.subnet, findRoute(w, me.id, preview), true);

	// Purger offensives: a red arrow from the staging ground to the target, its
	// chevrons crawling while the host musters and racing once it strikes
	for (const Offensive& o : w.offensives) {
		if (!w.charted(o.target) && !w.charted(o.from)) continue;
		const glm::vec3 up(0.f, 0.12f, 0.f);
		const glm::vec3 a = subnetPos(w, o.from) + up, b = subnetPos(w, o.target) + up;
		const glm::vec3 d = b - a;
		const float len = glm::length(d);
		if (len < 0.01f) continue;
		const glm::vec3 dir = d / len, side(-dir.z, 0.f, dir.x);
		const glm::vec4 c = o.launched ? glm::vec4(1.f, 0.12f, 0.16f, 0.95f) : glm::vec4(1.f, 0.35f, 0.2f, 0.75f + 0.25f * pulse);
		// keep clear of the subnet rings at both ends
		const float t0 = std::min(0.45f, 0.9f / len), t1 = std::max(0.55f, 1.f - 1.0f / len);
		addLine(lines, a + d * t0, a + d * t1, glm::vec4(glm::vec3(c), 0.35f));
		const float speed = o.launched ? 1.2f : 0.35f;
		const int marks = std::max(2, int(len / 0.9f));
		for (int k = 0; k < marks; ++k) {
			const float u = t0 + (t1 - t0) * std::fmod(float(k) / float(marks) + m_time * speed / len, 1.f);
			const glm::vec3 tip = a + d * u;
			const float sz = 0.22f;
			addLine(lines, tip - dir * sz + side * sz, tip, c);
			addLine(lines, tip - dir * sz - side * sz, tip, c);
		}
		// the arrowhead at the target
		const glm::vec3 head = a + d * t1;
		addLine(lines, head - dir * 0.45f + side * 0.35f, head, c);
		addLine(lines, head - dir * 0.45f - side * 0.35f, head, c);
	}

	// subnets and servers
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		const Subnet& s = w.subnets[size_t(i)];
		if (!w.charted(i)) continue;
		const glm::mat4 at = glm::translate(glm::mat4(1.f), subnetPos(w, i));
		if (i == selected) {
			const glm::mat4 m = glm::rotate(at, m_time * 0.8f, glm::vec3(0, 1, 0));
			put(list, kRingId, m_meshes.ring, m, glm::vec4(1.f, 1.f, 0.7f, 1.f), 1.2f + pulse);
		}
		if (s.deep) {
			const glm::mat4 m = glm::rotate(at, m_time * 0.3f, glm::vec3(0, 1, 0));
			put(list, subnetId(i), m_meshes.deep, m, glm::vec4(1.f, 0.1f, 0.15f, 1.f), 1.5f + 1.5f * pulse);
			continue;
		}
		// a subnet an offensive is aimed at: a red ring turning against the selection's way
		bool aimed = false;
		for (const Offensive& o : w.offensives) aimed = aimed || o.target == i;
		if (aimed) {
			const glm::mat4 m = glm::scale(glm::rotate(at, -m_time * 1.4f, glm::vec3(0, 1, 0)), glm::vec3(1.18f, 1.f, 1.18f));
			put(list, subnetId(i), m_meshes.ring, m, glm::vec4(1.f, 0.2f, 0.12f, 1.f), 1.4f + 1.6f * pulse);
		}
		glm::vec4 trim = factionColor(s.owner);
		float glow = 1.6f;
		if (s.infection > 0.f) trim = glm::mix(trim, glm::vec4(1.f, 0.08f, 0.12f, 1.f), std::min(1.f, s.infection * 1.4f));
		if (s.quarantined) glow = 1.f + 2.f * pulse;
		// a subnet seen but never visited: a dim outline, its servers unknown
		const bool visited = w.chart(i) == Chart::Visited;
		if (!visited) {
			glow *= 0.45f;
			trim = glm::mix(trim, glm::vec4(0.5f, 0.6f, 0.7f, 1.f), 0.4f);
		}
		put(list, subnetId(i), m_meshes.platform, at, trim, glow,
			s.quarantined ? glm::vec4(0.5f, 0.3f, 0.3f, 1.f) : visited ? glm::vec4(1.f) : glm::vec4(0.35f, 0.4f, 0.48f, 1.f));
		if (!visited) continue;
		for (int sv : s.servers) {
			const Server& server = w.servers[size_t(sv)];
			const Shape* shape = &m_meshes.hub;
			glm::vec4 c{ 0.6f, 0.9f, 1.f, 1.f };
			switch (server.kind) {
			case ServerKind::Hub: shape = &m_meshes.hub; c = factionColor(s.owner); break;
			case ServerKind::RangerNode: shape = &m_meshes.rangerNode; c = { 0.4f, 1.f, 0.5f, 1.f }; break;
			case ServerKind::RnD: shape = &m_meshes.rnd; c = { 0.55f, 0.6f, 1.f, 1.f }; break;
			case ServerKind::Exchange: shape = &m_meshes.exchange; c = { 1.f, 0.85f, 0.25f, 1.f }; break;
			case ServerKind::Clinic: shape = &m_meshes.clinic; c = { 1.f, 0.35f, 0.5f, 1.f }; break;
			case ServerKind::Darknet: shape = &m_meshes.darknet; c = { 0.7f, 0.2f, 1.f, 1.f }; break;
			}
			const glm::mat4 m = glm::translate(glm::mat4(1.f), serverPos(w, sv));
			put(list, serverId(sv), *shape, m, s.quarantined ? glm::vec4(0.4f, 0.05f, 0.05f, 1.f) : c, s.quarantined ? 0.4f : 2.f);
		}
	}

	// the player's beacon: a radar sweep turning over the floor round the rig
	// (a beam with a fading trail over faint range rings), and a column of
	// light over the rig, so the eye finds it without shouting
	{
		const glm::vec3 p = agentPos(w, me.id);
		const glm::vec3 base = me.travelling() ? p - glm::vec3(0.f, 0.3f, 0.f) : subnetPos(w, me.subnet) + glm::vec3(0.f, 0.08f, 0.f);
		constexpr float kReach = 2.1f, kInner = 0.75f;
		const glm::vec3 col{ 0.3f, 0.95f, 1.f };
		auto ring = [&](float r, float alpha) {
			constexpr int kSegs = 72;
			for (int i = 0; i < kSegs; ++i) {
				const float a0 = 2.f * kPi * float(i) / kSegs, a1 = 2.f * kPi * float(i + 1) / kSegs;
				addLine(lines, base + glm::vec3(std::cos(a0) * r, 0.f, std::sin(a0) * r), base + glm::vec3(std::cos(a1) * r, 0.f, std::sin(a1) * r),
					glm::vec4(col, alpha));
			}
		};
		ring(kReach, 0.14f);
		ring((kInner + kReach) * 0.5f, 0.06f);
		// ticks on the outer ring every 30 degrees
		for (int k = 0; k < 12; ++k) {
			const float a = float(k) * kPi / 6.f;
			const glm::vec3 d{ std::cos(a), 0.f, std::sin(a) };
			addLine(lines, base + d * (kReach - 0.1f), base + d * kReach, glm::vec4(col, 0.2f));
		}
		// the beam and its afterglow: spokes behind it, fading
		const float sweep = m_time * 1.3f;
		constexpr int kTrail = 28;
		constexpr float kTrailArc = 1.1f;
		for (int i = 0; i <= kTrail; ++i) {
			const float t = float(i) / float(kTrail);
			const float a = sweep - t * kTrailArc;
			const glm::vec3 d{ std::cos(a), 0.f, std::sin(a) };
			const float alpha = i == 0 ? 0.55f : 0.2f * (1.f - t) * (1.f - t);
			addLine(lines, base + d * kInner, base + d * kReach, glm::vec4(col, alpha));
		}
		// a beam: a fan of lines a little apart, so it reads from far out
		const glm::vec3 top = base + glm::vec3(0.f, 3.2f, 0.f);
		for (int k = 0; k < 10; ++k) {
			const float a = float(k) / 10.f * 2.f * kPi + m_time * 0.6f;
			const float r = k % 2 ? 0.12f : 0.06f;
			const glm::vec3 o{ std::cos(a) * r, 0.f, std::sin(a) * r };
			lines.push_back({ base + glm::vec3(0.f, 0.3f, 0.f) + o, glm::vec4(0.3f, 1.f, 1.f, 0.9f) });
			lines.push_back({ top + o * 0.4f, glm::vec4(0.3f, 1.f, 1.f, 0.f) });
		}
		// a chevron above the rig, bobbing, pointing down at it
		const float bob = 0.12f * std::sin(m_time * 2.4f);
		const glm::vec3 tip = p + glm::vec3(0.f, 0.75f + bob, 0.f);
		const glm::vec4 cc{ 0.5f, 1.f, 1.f, 0.6f + 0.4f * pulse };
		for (int k = 0; k < 4; ++k) {
			const float a = float(k) * kPi * 0.5f + m_time * 0.9f;
			const glm::vec3 arm{ std::cos(a) * 0.22f, 0.3f, std::sin(a) * 0.22f };
			addLine(lines, tip, tip + arm, cc);
		}
	}

	// Zero-Day Rifts: rings spinning over the platform in the grade's colour,
	// one more every three grades (meshes, since lines draw under the platforms)
	for (const Rift& rift : w.rifts) {
		if (!w.charted(rift.subnet)) continue;
		const glm::vec3 c = subnetPos(w, rift.subnet) + glm::vec3(0.f, 0.62f, 0.f);
		const glm::vec4 col = ui::gradeColor(rift.grade);
		for (int k = 0; k < 2 + rift.grade / 3; ++k) {
			const float spin = (m_time * (1.4f + 0.5f * float(k)) + 2.f * kPi * hash01(rift.subnet, 20 + uint32_t(k))) * (k % 2 ? -1.f : 1.f);
			glm::mat4 m = glm::translate(glm::mat4(1.f), c + glm::vec3(0.f, 0.06f * float(k), 0.f));
			m = glm::rotate(m, spin, glm::vec3(0, 1, 0));
			m = glm::rotate(m, 0.35f + 0.45f * float(k), glm::vec3(1, 0, 0));
			const float size = 0.42f - 0.08f * float(k) + 0.03f * pulse;
			put(list, riftId(rift.subnet, k), m_meshes.ring, glm::scale(m, glm::vec3(size)), col, 2.2f + 1.2f * pulse);
		}
	}

	// lost packets: a cloud of data cubes adrift beside a subnet, one per six
	// units, coloured by what they hold; a rig recovering them pulls one in
	// on a beam
	for (const PacketField& f : w.fields) {
		if (!w.charted(f.subnet)) continue;
		const int total = f.total();
		if (total <= 0) continue;
		const int n = std::clamp((total + 5) / 6, 1, 12);
		const float side = 2.f * kPi * hash01(f.subnet, 34);
		const glm::vec3 centre = subnetPos(w, f.subnet) + glm::vec3(std::cos(side) * 1.3f, 0.32f, std::sin(side) * 1.3f);
		const bool pulling = me.recovering && !me.travelling() && me.subnet == f.subnet;
		// debris about to disperse flickers
		const float fade = f.cycles >= 0 && f.cycles <= 5 ? 0.55f + 0.45f * std::sin(m_time * 9.f) : 1.f;
		for (int k = 0; k < n; ++k) {
			// the kind: the block's share of the field, kind by kind
			const int at = (2 * k + 1) * total / (2 * n);
			int kind = 0;
			for (int sum = f.units[0]; kind < kSalvage - 1 && at >= sum; sum += f.units[size_t(++kind)]) {}
			const int seed = f.subnet * 16 + k;
			const float h1 = hash01(seed, 30), h2 = hash01(seed, 31), h3 = hash01(seed, 32);
			// each block circles the cloud's centre on its own tilted orbit
			const float ang = 2.f * kPi * (float(k) + 0.5f * h1) / float(n) + m_time * (0.12f + 0.1f * h2) * (k % 2 ? 1.f : -1.f);
			const float r = 0.12f + 0.26f * std::sqrt(h2);
			glm::vec3 pos = centre + glm::vec3(std::cos(ang) * r, (h3 - 0.5f) * 0.3f + 0.04f * std::sin(m_time * (0.9f + h1) + 6.f * h2),
				std::sin(ang) * r);
			const glm::vec4 col = salvageColor(Salvage(kind));
			if (pulling && k == 0) {
				// the block on the beam drifts in towards the rig and starts over
				const glm::vec3 rig = agentPos(w, me.id);
				const float t = std::fmod(m_time * 0.45f, 1.f);
				pos = glm::mix(pos, rig, t * t * 0.85f);
				// a fan of lines a little apart, so the beam reads from far out
				const glm::vec4 beam = glm::mix(col, glm::vec4(1.f), 0.35f);
				const glm::vec3 d = pos - rig;
				glm::vec3 across = glm::cross(d, glm::vec3(0.f, 1.f, 0.f));
				across = glm::length(across) > 1e-4f ? glm::normalize(across) : glm::vec3(1.f, 0.f, 0.f);
				for (int j = -2; j <= 2; ++j) {
					const glm::vec3 o = across * (0.012f * float(j)) + glm::vec3(0.f, 0.01f * float(j % 2), 0.f);
					const float a = j == 0 ? 1.f : 0.55f;
					lines.push_back({ rig + o * 0.4f, glm::vec4(glm::vec3(beam), 0.95f * a) });
					lines.push_back({ pos + o, glm::vec4(glm::vec3(beam), (0.35f + 0.3f * pulse) * a) });
				}
			}
			glm::mat4 m = glm::translate(glm::mat4(1.f), pos);
			m = glm::rotate(m, m_time * (0.5f + 0.8f * h2) + 6.f * h1, glm::normalize(glm::vec3(h1 - 0.5f, 1.f, h3 - 0.5f)));
			m = glm::scale(m, glm::vec3(1.5f + 0.7f * h3));
			put(list, packetId(f.subnet, k), m_meshes.datablock, m, col, (2.2f + 0.6f * pulse) * fade);
		}
	}

	// rigs and swarms
	for (const Agent& a : w.agents) {
		if (!a.alive) continue;
		// the player's scanner sees only charted subnets and the links between them
		if (a.kind != AgentKind::Player && !w.charted(a.subnet) && !(a.travelling() && w.charted(a.destination))) continue;
		const glm::vec3 p = agentPos(w, a.id);
		// nose (+X) along the motion
		const glm::vec3 dir = heading(w, a.id);
		const float yaw = glm::length(dir) > 1e-6f ? std::atan2(-dir.z, dir.x) : 0.f;
		glm::mat4 m = glm::translate(glm::mat4(1.f), p);
		const float bob = std::sin(m_time * (1.3f + 1.4f * hash01(a.id, 6)) + 2.f * kPi * hash01(a.id, 7)) * (0.012f + 0.014f * hash01(a.id, 8));
		m = glm::translate(m, glm::vec3(0, bob, 0));
		// A rig circling a subnet leans into the turn: its up tilts towards
		// the centre. The roll is about its nose, after the yaw.
		auto banked = [&](float scale) {
			glm::mat4 r = glm::rotate(m, yaw, glm::vec3(0, 1, 0));
			if (!a.travelling() && a.docked < 0 && !animating() && a.kind != AgentKind::Wingman) {
				const glm::vec3 side = glm::vec3(r[2]);	// the rig's +Z in the world
				const glm::vec3 toCentre = subnetPos(w, a.subnet) - p;
				const float lean = 0.3f + 0.12f * std::sin(m_time * 0.7f + 2.f * kPi * hash01(a.id, 9));
				r = glm::rotate(r, glm::dot(side, toCentre) > 0.f ? lean : -lean, glm::vec3(1, 0, 0));
			}
			return glm::scale(r, glm::vec3(scale));
		};
		const glm::vec4 c = agentColor(a);
		switch (a.kind) {
		case AgentKind::Purger:
			if (a.id == w.wardenPrime) {	// the kernel sits in the maw
				m = glm::rotate(glm::translate(glm::mat4(1.f), subnetPos(w, a.subnet) + glm::vec3(0.f, 0.15f, 0.f)), m_time * 0.4f,
					glm::vec3(0, 1, 0));
				put(list, agentId(a.id), m_meshes.wardenPrime, glm::scale(m, glm::vec3(1.5f)), c, 3.f + pulse);
				break;
			}
			// each strain in its own shape: a plain swarm tumbles at its own rate about its
			// own axis, leeches and lancers face where they go, the rest turn about the vertical
			if (a.strain == Strain::Swarm)
				m = glm::rotate(m, m_time * (0.8f + 1.f * hash01(a.id, 10)) + 2.f * kPi * hash01(a.id, 11),
					glm::normalize(glm::vec3(hash01(a.id, 12) - 0.5f, 1.f, hash01(a.id, 13) - 0.5f)));
			else if (a.strain == Strain::Leech || a.strain == Strain::Lancer || a.strain == Strain::Cruiser || a.strain == Strain::Bombarder)
				m = glm::scale(glm::rotate(m, yaw, glm::vec3(0, 1, 0)), glm::vec3(a.strain == Strain::Lancer || a.strain == Strain::Cruiser ? 0.8f : 0.9f));
			else
				m = glm::rotate(m, m_time * (0.4f + 0.6f * hash01(a.id, 10)) + 2.f * kPi * hash01(a.id, 11), glm::vec3(0, 1, 0));
			put(list, agentId(a.id), m_meshes.purgerShape(int(a.strain), false), m, c, 2.5f + pulse);
			break;
		case AgentKind::Pirate:
			put(list, agentId(a.id), m_meshes.pirate, banked(1.f), c, 2.5f);
			break;
		case AgentKind::Player: {
			float glow = 3.f + pulse;
			const glm::vec4 trim = corruptfx::trim(c, a.corruption, m_time, glow);
			const glm::mat4 rig = banked(1.6f);
			put(list, agentId(a.id), m_meshes.rigShape(a.chassis), rig, trim, glow);
			glm::vec3 off;
			if (corruptfx::ghost(a.corruption, m_time, 1.6f, off))
				put(list, kGhostId, { nullptr, m_meshes.rigShape(a.chassis).trim }, glm::translate(glm::mat4(1.f), off) * rig, ui::corrupt, 2.f);
			corruptfx::pixels(lines, glm::vec3(rig[3]), 0.22f, a.corruption, m_time);
			break;
		}
		case AgentKind::Ranger:
			put(list, agentId(a.id), m_meshes.rigShape(a.chassis), banked(1.15f), a.downTurns > 0 ? glm::vec4(0.4f, 0.4f, 0.4f, 1.f) : c, 2.f);
			break;
		case AgentKind::Wingman:
			put(list, agentId(a.id), m_meshes.rigShape(a.chassis), banked(1.2f), c, 2.5f);
			break;
		}
	}
}

bool MapView::project(glm::vec3 p, const fx::Box& vp, glm::vec2& out) const { return projectPoint(camera, p, vp, out); }

int MapView::pick(const World& w, glm::vec2 mouse, const fx::Box& vp) const
{
	int best = -1;
	float bestD = 34.f;
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		if (!w.charted(i)) continue;
		glm::vec2 s;
		if (!project(subnetPos(w, i), vp, s)) continue;
		const float d = glm::distance(s, mouse);
		if (d < bestD) { bestD = d; best = i; }
	}
	return best;
}

} // namespace cr
