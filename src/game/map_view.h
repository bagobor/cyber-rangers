#pragma once

// The network map in 3D: subnets as platforms on the grid, servers on them,
// rigs orbiting or flying along the jump links. Turns into an fx::RenderList
// and a list of lines for fxforge's renderer, and maps the mouse back to
// subnets.

#include "game/meshes.h"
#include "sim/world.h"

#include <editor/draw2d.h>
#include <core/player.h>
#include <render/camera.h>
#include <render/line_vertex.h>

#include <map>
#include <vector>

namespace cr {

glm::vec4 factionColor(Faction f);

/// Points the camera so the ground box [mn, mx] fills `free` (window units)
/// of the view `vp`, keeping its yaw, pitch and fov.
void fitCamera(fx::OrbitCamera& camera, glm::vec3 mn, glm::vec3 mx, const fx::Box& vp, const fx::Box& free);
/// World to window units inside `vp`; false when behind the camera.
bool projectPoint(const fx::OrbitCamera& camera, glm::vec3 p, const fx::Box& vp, glm::vec2& out);
/// Where the ray under a point in window units meets the plane y = `height`.
bool groundPoint(const fx::OrbitCamera& camera, glm::vec2 mouse, const fx::Box& vp, float height, glm::vec3& out);

class MapView {
public:
	explicit MapView(const Meshes& meshes) : m_meshes(meshes) {}

	fx::OrbitCamera camera;
	/// The frame's clear colour under the map, which stands in for the floor
	/// plate: on screen sRGB 14, 16, 20, 40% of the lit plate's median before
	/// 2026-12-06. The page clears to it as it is; vsd tonemaps it as the sky,
	/// which darkens it, so the native value is measured from screenshots.
#ifdef __EMSCRIPTEN__
	static constexpr glm::vec3 kFloorClear{ 14.f / 255.f, 16.f / 255.f, 20.f / 255.f };
#else
	static constexpr glm::vec3 kFloorClear{ 0.085f, 0.0925f, 0.103f };
#endif

	/// Frames the charted network inside `free` (window units) of the view
	/// `vp`; with `glide` the camera flies there instead of cutting.
	void frame(const World& w, const fx::Box& vp, const fx::Box& free, bool glide = false);
	/// Stops a glide, when the player takes the camera.
	void stopGlide() { m_glide = 1.f; }
	/// Call before endTurn: remembers where everything is, to animate from.
	void beforeTurn(const World& w);
	/// Seconds the move animation after a turn takes.
	static constexpr float kTurnAnim = 0.9f;
	bool animating() const { return m_anim < 1.f; }
	/// Skips the move animation (headless runs that step many turns).
	void finishAnimation() { m_anim = 1.f; }
	void update(float dt);

	/// `preview`: the subnet whose route to draw dashed (the hovered one, else the selected one), or -1.
	void build(const World& w, int selected, int preview, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const;

	glm::vec3 subnetPos(const World& w, int subnet) const;
	glm::vec3 agentPos(const World& w, int agent) const;	///< animated

	/// World to window units inside `vp`; false when behind the camera.
	bool project(glm::vec3 p, const fx::Box& vp, glm::vec2& out) const;
	/// The subnet under a point in window units, or -1.
	int pick(const World& w, glm::vec2 mouse, const fx::Box& vp) const;

	float time() const { return m_time; }

private:
	/// Where an agent sits at map time `t` once the turn's move is over.
	glm::vec3 restingPos(const World& w, int agent, float t) const;
	/// Where an agent is at map time `t`, `anim` into the turn's move.
	glm::vec3 agentPosAt(const World& w, int agent, float t, float anim) const;
	/// Which way an agent flies (y = 0, not normalized): along its motion
	/// right now, else along its route or its orbit.
	glm::vec3 heading(const World& w, int agent) const;
	glm::vec3 serverPos(const World& w, int server) const;
	void put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
		glm::vec4 bodyTint = glm::vec4(1.f)) const;

	/// Stable ids per object: the vsd backend keeps one scene object per id.
	static uint32_t subnetId(int i) { return 1000u + uint32_t(i); }
	static uint32_t serverId(int i) { return 100000u + uint32_t(i); }
	static uint32_t agentId(int i) { return 200000u + uint32_t(i); }
	static constexpr uint32_t kRingId = 300000u;
	/// The camera distance at which the floor sits at its own size: nearer or
	/// farther, it scales with the camera so it never moves on screen.
	static constexpr float kFloorDistance = 28.f;	// about where a new campaign opens
	/// The floor's grid and circuitry, against their colours before 2026-12-06.
	static constexpr float kFloorBrightness = 0.4f;
	static uint32_t riftId(int subnet, int k) { return 300100u + uint32_t(subnet) * 4u + uint32_t(k); }
	static uint32_t packetId(int subnet, int k) { return 310000u + uint32_t(subnet) * 16u + uint32_t(k); }

	const Meshes& m_meshes;
	std::map<int, glm::vec3> m_from;	///< agent -> where it was before the turn
	float m_anim = 1.f;
	float m_time = 0.f;
	fx::OrbitCamera m_glideFrom, m_glideTo;
	float m_glide = 1.f;
};

} // namespace cr
