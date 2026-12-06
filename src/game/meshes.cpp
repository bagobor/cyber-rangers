#include "game/meshes.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <filesystem>
#include <iostream>
#include <vector>

namespace cr {

namespace {

constexpr float kPi = 3.14159265358979f;

/// Flat-shaded triangles under a transform.
struct Builder {
	std::vector<fx::ModelVertex> v;
	std::vector<uint32_t> i;
	glm::mat4 xf{ 1.f };

	void tri(glm::vec3 a, glm::vec3 b, glm::vec3 c)
	{
		a = glm::vec3(xf * glm::vec4(a, 1.f));
		b = glm::vec3(xf * glm::vec4(b, 1.f));
		c = glm::vec3(xf * glm::vec4(c, 1.f));
		glm::vec3 n = glm::cross(b - a, c - a);
		const float len = glm::length(n);
		if (len < 1e-9f) return;
		n /= len;
		const uint32_t base = uint32_t(v.size());
		for (const glm::vec3& p : { a, b, c }) {
			fx::ModelVertex mv;
			mv.pos = p;
			mv.normal = n;
			v.push_back(mv);
		}
		i.insert(i.end(), { base, base + 1, base + 2 });
	}
	void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
	{
		tri(a, b, c);
		tri(a, c, d);
	}

	/// An n-sided prism around +Y from y0 to y1 (r0 at the bottom, r1 at the top: a frustum).
	void prism(int n, float r0, float r1, float y0, float y1, float phase = 0.f)
	{
		for (int k = 0; k < n; ++k) {
			const float a0 = phase + 2.f * kPi * float(k) / float(n), a1 = phase + 2.f * kPi * float(k + 1) / float(n);
			const glm::vec3 b0(std::cos(a0) * r0, y0, std::sin(a0) * r0), b1(std::cos(a1) * r0, y0, std::sin(a1) * r0);
			const glm::vec3 t0(std::cos(a0) * r1, y1, std::sin(a0) * r1), t1(std::cos(a1) * r1, y1, std::sin(a1) * r1);
			if (r0 > 0.f || r1 > 0.f) quad(b0, t0, t1, b1);
			if (r1 > 0.f) tri(glm::vec3(0, y1, 0), t1, t0);
			if (r0 > 0.f) tri(glm::vec3(0, y0, 0), b0, b1);
		}
	}
	/// A flat ring (annulus prism) around +Y.
	void ring(int n, float rIn, float rOut, float y0, float y1, float phase = 0.f)
	{
		for (int k = 0; k < n; ++k) {
			const float a0 = phase + 2.f * kPi * float(k) / float(n), a1 = phase + 2.f * kPi * float(k + 1) / float(n);
			auto p = [&](float a, float r, float y) { return glm::vec3(std::cos(a) * r, y, std::sin(a) * r); };
			quad(p(a0, rIn, y1), p(a1, rIn, y1), p(a1, rOut, y1), p(a0, rOut, y1));	// top
			quad(p(a0, rOut, y0), p(a0, rOut, y1), p(a1, rOut, y1), p(a1, rOut, y0));	// outside
			quad(p(a0, rIn, y0), p(a1, rIn, y0), p(a1, rIn, y1), p(a0, rIn, y1));		// inside
			quad(p(a0, rIn, y0), p(a0, rOut, y0), p(a1, rOut, y0), p(a1, rIn, y0));	// bottom
		}
	}
	void octahedron(float r, float h)
	{
		const glm::vec3 top(0, h, 0), bot(0, -h, 0);
		const glm::vec3 e[4] = { { r, 0, 0 }, { 0, 0, r }, { -r, 0, 0 }, { 0, 0, -r } };
		for (int k = 0; k < 4; ++k) {
			tri(top, e[(k + 1) % 4], e[k]);
			tri(bot, e[k], e[(k + 1) % 4]);
		}
	}
	void box(glm::vec3 mn, glm::vec3 mx)
	{
		const glm::vec3 c[8] = { { mn.x, mn.y, mn.z }, { mx.x, mn.y, mn.z }, { mx.x, mn.y, mx.z }, { mn.x, mn.y, mx.z },
			{ mn.x, mx.y, mn.z }, { mx.x, mx.y, mn.z }, { mx.x, mx.y, mx.z }, { mn.x, mx.y, mx.z } };
		quad(c[0], c[1], c[2], c[3]);
		quad(c[4], c[7], c[6], c[5]);
		quad(c[0], c[4], c[5], c[1]);
		quad(c[1], c[5], c[6], c[2]);
		quad(c[2], c[6], c[7], c[3]);
		quad(c[3], c[7], c[4], c[0]);
	}
	/// A spiky ball: an icosahedron with each face raised to a point.
	void spikes(float r, float spike)
	{
		const float t = (1.f + std::sqrt(5.f)) / 2.f;
		std::vector<glm::vec3> p = { { -1, t, 0 }, { 1, t, 0 }, { -1, -t, 0 }, { 1, -t, 0 }, { 0, -1, t }, { 0, 1, t },
			{ 0, -1, -t }, { 0, 1, -t }, { t, 0, -1 }, { t, 0, 1 }, { -t, 0, -1 }, { -t, 0, 1 } };
		for (glm::vec3& q : p) q = glm::normalize(q) * r;
		const int f[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 },
			{ 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
			{ 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
		for (const auto& tr : f) {
			const glm::vec3 a = p[size_t(tr[0])], b = p[size_t(tr[1])], c = p[size_t(tr[2])];
			const glm::vec3 tip = glm::normalize(a + b + c) * (r + spike);
			tri(a, b, tip);
			tri(b, c, tip);
			tri(c, a, tip);
		}
	}

	std::shared_ptr<const fx::Model> model(const std::string& name, glm::vec4 base, glm::vec3 emissive = glm::vec3(0.f)) const
	{
		auto m = std::make_shared<fx::Model>();
		m->path = "builtin:" + name;
		m->vertices = v;
		m->indices = i;
		fx::ModelMaterial mat;
		mat.name = name;
		mat.baseColor = base;
		mat.emissive = emissive;
		m->materials.push_back(mat);
		fx::ModelPrimitive prim;
		prim.indexCount = uint32_t(i.size());
		prim.material = 0;
		fx::ModelMesh mesh;
		mesh.name = name;
		mesh.primitives.push_back(prim);
		m->meshes.push_back(mesh);
		fx::ModelNode node;
		node.name = name;
		node.mesh = 0;
		m->nodes.push_back(node);
		m->roots.push_back(0);
		m->boundsMin = glm::vec3(1e9f);
		m->boundsMax = glm::vec3(-1e9f);
		for (const fx::ModelVertex& mv : v) {
			m->boundsMin = glm::min(m->boundsMin, mv.pos);
			m->boundsMax = glm::max(m->boundsMax, mv.pos);
		}
		return m;
	}
};

const glm::vec4 kHull{ 0.16f, 0.17f, 0.2f, 1.f };	// dark gunmetal

} // namespace

void Meshes::load(fx::AssetCache& assets, const std::string& modelDir)
{
	// trims are white: the map tints them per object
	{
		Builder b, t;
		b.prism(6, 0.62f, 0.56f, -0.1f, 0.0f, kPi / 6.f);
		t.ring(6, 0.6f, 0.66f, -0.06f, 0.005f, kPi / 6.f);
		platform = { b.model("platform", kHull), t.model("platform_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.spikes(0.55f, 0.35f);
		b.prism(8, 0.9f, 0.7f, -0.1f, 0.0f);
		t.ring(16, 0.95f, 1.02f, -0.05f, 0.01f);
		t.ring(16, 1.25f, 1.29f, -0.05f, 0.01f);
		deep = { b.model("deep", glm::vec4(0.08f, 0.05f, 0.06f, 1.f)), t.model("deep_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.prism(4, 0.13f, 0.09f, 0.f, 0.32f, kPi / 4.f);
		b.xf = glm::translate(glm::mat4(1.f), { 0, 0.44f, 0 });
		b.octahedron(0.11f, 0.13f);
		t.ring(4, 0.135f, 0.16f, 0.27f, 0.3f, kPi / 4.f);
		hub = { b.model("hub", glm::vec4(0.55f, 0.58f, 0.64f, 1.f)), t.model("hub_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.prism(8, 0.08f, 0.08f, 0.f, 0.26f);
		t.ring(12, 0.11f, 0.15f, 0.2f, 0.23f);
		rangerNode = { b.model("ranger_node", glm::vec4(0.5f, 0.52f, 0.58f, 1.f)), t.model("ranger_node_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.box({ -0.08f, 0.f, -0.08f }, { 0.08f, 0.16f, 0.08f });
		t.box({ -0.05f, 0.16f, -0.05f }, { 0.05f, 0.2f, 0.05f });
		rnd = { b.model("rnd", glm::vec4(0.6f, 0.6f, 0.62f, 1.f)), t.model("rnd_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.prism(10, 0.1f, 0.1f, 0.f, 0.05f);
		b.xf = glm::translate(glm::mat4(1.f), { 0, 0.05f, 0 });
		b.prism(10, 0.07f, 0.07f, 0.f, 0.05f);
		t.ring(10, 0.07f, 0.105f, 0.045f, 0.06f);
		exchange = { b.model("exchange", glm::vec4(0.62f, 0.55f, 0.3f, 1.f)), t.model("exchange_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.box({ -0.03f, 0.f, -0.1f }, { 0.03f, 0.12f, 0.1f });
		b.box({ -0.1f, 0.f, -0.03f }, { 0.1f, 0.12f, 0.03f });
		t.box({ -0.02f, 0.12f, -0.07f }, { 0.02f, 0.14f, 0.07f });
		t.box({ -0.07f, 0.12f, -0.02f }, { 0.07f, 0.14f, 0.02f });
		clinic = { b.model("clinic", glm::vec4(0.7f, 0.72f, 0.75f, 1.f)), t.model("clinic_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.prism(3, 0.12f, 0.f, 0.f, 0.24f);
		t.ring(3, 0.12f, 0.15f, 0.f, 0.02f);
		darknet = { b.model("darknet", glm::vec4(0.08f, 0.07f, 0.1f, 1.f)), t.model("darknet_trim", glm::vec4(1.f)) };
	}
	{
		// an arrowhead, nose along +X
		Builder b, t;
		const glm::vec3 nose(0.2f, 0, 0), l(-0.12f, 0, -0.11f), r(-0.12f, 0, 0.11f), tail(-0.06f, 0, 0), up(-0.03f, 0.06f, 0),
			dn(-0.03f, -0.03f, 0);
		b.tri(nose, l, up);
		b.tri(nose, up, r);
		b.tri(l, tail, up);
		b.tri(tail, r, up);
		b.tri(nose, dn, l);
		b.tri(nose, r, dn);
		b.tri(l, dn, tail);
		b.tri(tail, dn, r);
		t.box({ -0.14f, -0.02f, -0.035f }, { -0.1f, 0.03f, 0.035f });	// engine glow
		rig = { b.model("rig", glm::vec4(0.75f, 0.78f, 0.82f, 1.f)), t.model("rig_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		const glm::vec3 nose(0.18f, 0, 0), l(-0.12f, 0, -0.14f), r(-0.12f, 0, 0.14f), up(-0.04f, 0.05f, 0), dn(-0.04f, -0.04f, 0);
		b.tri(nose, l, up);
		b.tri(nose, up, r);
		b.tri(l, r, up);
		b.tri(nose, dn, l);
		b.tri(nose, r, dn);
		b.tri(l, dn, r);
		t.box({ -0.13f, -0.02f, -0.05f }, { -0.1f, 0.02f, 0.05f });
		pirate = { b.model("pirate", glm::vec4(0.2f, 0.16f, 0.14f, 1.f)), t.model("pirate_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.spikes(0.1f, 0.08f);
		t.spikes(0.06f, 0.f);
		swarm = { b.model("swarm", glm::vec4(0.12f, 0.03f, 0.04f, 1.f)), t.model("swarm_trim", glm::vec4(1.f)) };
	}
	// rift daemons
	{
		Builder b, t;
		b.octahedron(0.1f, 0.07f);
		t.ring(4, 0.11f, 0.14f, -0.01f, 0.01f, kPi / 4.f);
		riftDrone = { b.model("rift_drone", glm::vec4(0.16f, 0.04f, 0.08f, 1.f)), t.model("rift_drone_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.prism(6, 0.12f, 0.1f, -0.04f, 0.04f);
		b.box({ 0.f, 0.02f, -0.02f }, { 0.17f, 0.06f, 0.02f });	// barrel along +X
		t.ring(6, 0.12f, 0.14f, 0.03f, 0.045f);
		t.box({ 0.15f, 0.025f, -0.025f }, { 0.18f, 0.055f, 0.025f });
		riftTurret = { b.model("rift_turret", glm::vec4(0.2f, 0.12f, 0.06f, 1.f)), t.model("rift_turret_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.octahedron(0.08f, 0.12f);
		t.ring(3, 0.11f, 0.13f, -0.01f, 0.01f);
		t.ring(3, 0.11f, 0.13f, -0.01f, 0.01f, kPi / 3.f);
		riftSentinel = { b.model("rift_sentinel", glm::vec4(0.14f, 0.05f, 0.14f, 1.f)), t.model("rift_sentinel_trim", glm::vec4(1.f)) };
	}
	{
		Builder b, t;
		b.spikes(0.09f, 0.05f);
		b.prism(8, 0.12f, 0.1f, -0.03f, 0.02f);
		t.ring(16, 0.12f, 0.135f, 0.0f, 0.03f);
		t.ring(16, 0.15f, 0.16f, -0.02f, 0.0f);
		riftWarden = { b.model("rift_warden", glm::vec4(0.1f, 0.03f, 0.04f, 1.f)), t.model("rift_warden_trim", glm::vec4(1.f)) };
	}
	{
		// the Carrier: a long hull with a bay pod down each side, the bay mouth astern
		Builder b, t;
		b.box({ -0.17f, -0.03f, -0.06f }, { 0.12f, 0.03f, 0.06f });
		b.box({ 0.12f, -0.02f, -0.04f }, { 0.18f, 0.02f, 0.04f });
		for (const float s : { 1.f, -1.f }) {
			b.box({ -0.15f, -0.025f, s > 0.f ? 0.06f : -0.11f }, { 0.05f, 0.02f, s > 0.f ? 0.11f : -0.06f });
			t.box({ -0.13f, 0.02f, s > 0.f ? 0.095f : -0.1f }, { 0.03f, 0.028f, s > 0.f ? 0.1f : -0.095f });
		}
		t.box({ -0.18f, -0.01f, -0.04f }, { -0.165f, 0.025f, 0.04f });
		t.box({ -0.12f, 0.03f, -0.01f }, { 0.1f, 0.04f, 0.01f });
		riftCarrier = { b.model("rift_carrier", glm::vec4(0.12f, 0.05f, 0.03f, 1.f)), t.model("rift_carrier_trim", glm::vec4(1.f)) };
	}
	{
		// a data cube: a dark core inside a glowing wire frame
		Builder b, t;
		constexpr float h = 0.045f, e = 0.008f;
		b.box(glm::vec3(-h * 0.8f), glm::vec3(h * 0.8f));
		for (int axis = 0; axis < 3; ++axis)
			for (int k = 0; k < 4; ++k) {
				glm::vec3 lo(0.f), hi(0.f);
				const float u = (k & 1) ? h : -h, v = (k & 2) ? h : -h;
				const int a1 = (axis + 1) % 3, a2 = (axis + 2) % 3;
				lo[axis] = -h - e;
				hi[axis] = h + e;
				lo[a1] = u - e;
				hi[a1] = u + e;
				lo[a2] = v - e;
				hi[a2] = v + e;
				t.box(lo, hi);
			}
		datablock = { b.model("datablock", glm::vec4(0.06f, 0.07f, 0.09f, 1.f)), t.model("datablock_trim", glm::vec4(1.f)) };
	}
	{
		Builder t;
		t.ring(32, 0.78f, 0.84f, 0.f, 0.02f);
		ring = { nullptr, t.model("ring", glm::vec4(1.f)) };
	}

	{
		Builder b;
		b.box({ -30.f, -0.16f, -30.f }, { 30.f, -0.12f, 30.f });
		ground = { b.model("ground", glm::vec4(0.025f, 0.03f, 0.04f, 1.f)), nullptr };
	}

	// Blender models: data/models/<name>.glb for the body, <name>_trim.glb
	// for the neon parts
	namespace fs = std::filesystem;
	auto replace = [&](Shape& s, const char* name) {
		for (int part = 0; part < 2; ++part) {
			const fs::path p = fs::path(modelDir) / (std::string(name) + (part ? "_trim.glb" : ".glb"));
			if (!fs::exists(p)) continue;
			std::string error;
			auto m = assets.model(p.string(), &error);
			if (!m) {
				std::cerr << "cyber_rangers: " << p.string() << ": " << error << "\n";
				continue;
			}
			(part ? s.trim : s.body) = m;
		}
	};
	replace(platform, "platform");
	replace(deep, "deep");
	replace(hub, "hub");
	replace(rangerNode, "ranger_node");
	replace(rnd, "rnd");
	replace(exchange, "exchange");
	replace(clinic, "clinic");
	replace(darknet, "darknet");
	replace(rig, "rig");
	static const char* chassisModels[kChassisShapes] = { "rig_courier", "rig", "rig_hauler", "rig_bulwark", "rig_wraith", "rig_arbiter",
		"rig_leviathan" };
	for (int k = 0; k < kChassisShapes; ++k) {
		chassis[k] = k == kChassisShapes - 1 ? chassis[5] : rig;	// the Leviathan wears the Arbiter until its own model loads
		replace(chassis[k], chassisModels[k]);
	}
	replace(pirate, "pirate");
	replace(swarm, "swarm");
	static const char* strainModels[kStrainShapes] = { nullptr, "purger_leech", "purger_husk", "purger_lancer", "purger_hex", "purger_brood",
		"purger_cruiser", "purger_bombarder" };
	for (int k = 0; k < kStrainShapes; ++k) {
		strains[k] = swarm;
		if (strainModels[k]) replace(strains[k], strainModels[k]);
	}
	mite = swarm;
	replace(mite, "purger_mite");
	replace(datablock, "datablock");
	replace(riftDrone, "rift_drone");
	replace(riftTurret, "rift_turret");
	replace(riftSentinel, "rift_sentinel");
	replace(riftWarden, "rift_warden");
	replace(riftCarrier, "rift_carrier");
	wardenPrime = riftWarden;
	replace(wardenPrime, "warden_prime");
}

} // namespace cr
