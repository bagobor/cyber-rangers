#pragma once

// A Zero-Day Rift in 3D, seen from above: a violet arena grid inside
// pulsing walls, the player's rig, the rogue daemons, every shot as a neon
// streak, data shards and, once the last wave falls, the exit at the centre.

#include "game/map_view.h"
#include "game/meshes.h"
#include "sim/rift.h"

#include <render/camera.h>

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

	/// Frames the arena inside `free` (window units) of the view `vp`.
	void frame(const RiftRun& r, const fx::Box& vp, const fx::Box& free);
	void update(float dt) { m_time += dt; }

	/// `aim`: the arena point the guns point at.
	void build(const RiftRun& r, glm::vec2 aim, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const;

	bool project(glm::vec3 p, const fx::Box& vp, glm::vec2& out) const { return projectPoint(camera, p, vp, out); }
	/// The arena point under a point in window units.
	bool ground(glm::vec2 mouse, const fx::Box& vp, glm::vec2& out) const;

private:
	void put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
		glm::vec4 bodyTint = glm::vec4(1.f)) const;

	static constexpr uint32_t kGroundId = 600000u;
	static constexpr uint32_t kShipId = 600001u;
	static constexpr uint32_t kGhostId = 600900u;	///< the corrupted rig's glitch ghost
	static constexpr uint32_t kExitId = 600002u;
	static constexpr uint32_t kFlatId = 600004u;	///< 600004..600006: the fire's flat sprites (square pixels, thin hexagons, diamonds)
	static uint32_t enemyId(int id) { return 610000u + uint32_t(id); }

	const Meshes& m_meshes;
	float m_time = 0.f;
};

/// The colour a daemon's neon is drawn in.
glm::vec4 foeColor(RiftFoe f);

} // namespace cr
