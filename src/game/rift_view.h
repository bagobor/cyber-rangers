#pragma once

// A Zero-Day Rift in 3D, seen from above: a live floor (see backdrop())
// inside pulsing walls, the player's rig, the rogue daemons, every shot as a neon
// streak, data shards and, once the last wave falls, the exit at the centre.

#include "game/map_view.h"
#include "game/meshes.h"
#include "sim/rift.h"

#include <render/camera.h>

#include <functional>
#include <vector>

namespace cr {

class RiftView {
public:
	explicit RiftView(const Meshes& meshes) : m_meshes(meshes) {}

	fx::OrbitCamera camera;

	/// Rift units to metres.
	static constexpr float kScale = 0.5f;
	static constexpr float kHeight = 0.4f;
	static glm::vec3 toWorld(glm::vec2 p, float h = kHeight) { return { p.x * kScale, h, p.y * kScale }; }
	/// A Carrier's shield layer as a shell round it, in world units: the outer one wide, the inner one close.
	static float shieldRadius(const RiftEnemy& e, int layer) { return e.radius * kScale * (layer == 0 ? 1.35f : 1.08f); }

	/// Frames the floor `half` to each side of `centre` inside `free` (window units) of the view `vp`.
	void frame(glm::vec2 centre, glm::vec2 half, const fx::Box& vp, const fx::Box& free);
	/// `r`: the run on screen, if any; its state sets how fast the floor's data flows.
	void update(float dt, const RiftRun* r = nullptr);

	/// `aim`: the arena point the guns point at.
	void build(const RiftRun& r, glm::vec2 aim, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const;

	/// Whether a point of the floor may be seen; empty when all of it may.
	using Shown = std::function<bool(glm::vec2)>;
	/// The rig with its aim, the daemons and every shot, on whatever floor lies under them.
	void actors(const RiftRun& r, glm::vec2 aim, fx::RenderList& list, std::vector<fx::LineVertex>& lines, const Shown& shown = {}) const;
	/// One mesh: its body, and its neon trim in `trimColor`.
	void put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
		glm::vec4 bodyTint = glm::vec4(1.f)) const;
	const Meshes& meshes() const { return m_meshes; }

	bool project(glm::vec3 p, const fx::Box& vp, glm::vec2& out) const { return projectPoint(camera, p, vp, out); }
	/// The arena point under a point in window units.
	bool ground(glm::vec2 mouse, const fx::Box& vp, glm::vec2& out) const;

private:
	/// The floor under the fight: the ground, its grid and the moving data on it
	/// (circuit traces in a Zero-Day rift, hex plating and launch lanes in a
	/// Carrier rift), which flash when a wave comes in, warn before the next one,
	/// glitch and crack as the collapse clock runs down and calm once the exit opens.
	void backdrop(const RiftRun& r, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const;

	static constexpr uint32_t kGroundId = 600000u;
	static constexpr uint32_t kShipId = 600001u;
	static constexpr uint32_t kGhostId = 600900u;	///< the corrupted rig's glitch ghost
	static constexpr uint32_t kExitId = 600002u;
	static constexpr uint32_t kFlatId = 600004u;	///< 600004..600006: the fire's flat sprites (square pixels, thin hexagons, diamonds)
	static uint32_t enemyId(int id) { return 610000u + uint32_t(id); }

	const Meshes& m_meshes;
	float m_time = 0.f;
	float m_flow = 0.f;	///< the floor's data, in metres travelled
};

/// The colour a daemon's neon is drawn in.
glm::vec4 foeColor(RiftFoe f);

} // namespace cr
