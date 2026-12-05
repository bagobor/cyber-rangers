#pragma once

// A battle in 3D: the subnet's platform as scenery in the middle of a
// round arena, the units on it, and the player's plot drawn over it (move
// range, plotted move, weapon ranges, target lock). After each round it
// animates: the moves first, then the shots.

#include "game/map_view.h"
#include "game/meshes.h"
#include "sim/battle.h"

#include <render/camera.h>

#include <vector>

namespace cr {

class BattleView {
public:
	explicit BattleView(const Meshes& meshes) : m_meshes(meshes) {}

	fx::OrbitCamera camera;

	/// Battle units to metres.
	static constexpr float kScale = 0.5f;
	/// Units fly this high above the floor.
	static constexpr float kHeight = 0.7f;
	static glm::vec3 toWorld(glm::vec2 p, float h = kHeight) { return { p.x * kScale, h, p.y * kScale }; }

	/// Seconds of the round animation: moves, then shots.
	static constexpr float kMove = 0.7f, kFire = 0.7f;

	/// Frames the arena inside `free` (window units) of the view `vp`.
	void frame(const Battle& b, const fx::Box& vp, const fx::Box& free);
	/// Call before battleRound: remembers who was alive, to animate from.
	void beforeRound(const Battle& b);
	/// Call when a new battle opens.
	void reset();
	bool animating() const { return m_anim < kMove + kFire; }
	void update(float dt);
	float time() const { return m_time; }

	/// A unit's place now, mid-animation included.
	glm::vec2 unitPos(const Battle& b, int u) const;
	/// Whether to draw a unit now (it fell this round and the shots have not landed yet).
	bool visible(const Battle& b, int u) const;

	/// `hover`: the ground under the mouse (battle units), when `hovering`.
	void build(const World& w, const Battle& b, glm::vec2 hover, bool hovering, fx::RenderList& list,
		std::vector<fx::LineVertex>& lines) const;

	bool project(glm::vec3 p, const fx::Box& vp, glm::vec2& out) const { return projectPoint(camera, p, vp, out); }
	/// The ground under a point in window units, in battle units.
	bool ground(glm::vec2 mouse, const fx::Box& vp, glm::vec2& out) const;
	/// The unit under a point in window units, or -1.
	int pick(const Battle& b, glm::vec2 mouse, const fx::Box& vp) const;

private:
	void put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
		glm::vec4 bodyTint = glm::vec4(1.f)) const;

	static constexpr uint32_t kGroundId = 500001u;
	static constexpr uint32_t kPlatformId = 500002u;
	static constexpr uint32_t kTargetRingId = 500003u;
	static uint32_t serverId(int k) { return 500010u + uint32_t(k); }
	static uint32_t unitId(int u) { return 510000u + uint32_t(u); }

	const Meshes& m_meshes;
	std::vector<bool> m_aliveBefore;
	float m_anim = kMove + kFire;
	float m_time = 0.f;
};

/// The colour a weapon's range ring and shots are drawn in.
glm::vec4 weaponColor(Weapon w);

} // namespace cr
