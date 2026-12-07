#pragma once

// A battle in 3D: the subnet's platform as scenery in the middle of a
// round arena, the units on it, and the player's plot drawn over it (move
// range, plotted move, weapon ranges, target lock). After each round it
// animates: the moves first, then the shots, each weapon in its own way:
// an icebreaker's beam, a spread of fragmentation packets, a logic-bomb that
// curves in on its target, a Purger spike's crackling arc. Impacts and
// muzzle flashes are effects (game_app.cpp spawns them at shotStart() and
// shotLand()); a firewall shows as a faint ring under the unit.

#include "game/effects.h"
#include "game/map_view.h"
#include "game/meshes.h"
#include "sim/battle.h"

#include <render/camera.h>

#include <vector>

namespace cr {

class BattleView {
public:
	explicit BattleView(const Meshes& meshes) : m_meshes(meshes) {}

	/// Where shots in flight that are fxforge effects play (frag packets...):
	/// build() drives them, so update `fx` before build() and collect it after.
	void setEffects(Effects* fx) { m_fx = fx; }

	fx::OrbitCamera camera;

	/// Battle units to metres.
	static constexpr float kScale = 0.5f;
	/// Units fly this high above the floor.
	static constexpr float kHeight = 0.7f;
	static glm::vec3 toWorld(glm::vec2 p, float h = kHeight) { return { p.x * kScale, h, p.y * kScale }; }

	/// Seconds of the round animation: moves, then shots.
	static constexpr float kMove = 0.7f, kFire = 1.2f;
	/// Seconds from the round's start until shot `i` leaves its mount: the
	/// volley ripples instead of firing in one frame.
	static float shotStart(size_t i) { return kMove + float(i % 6) * 0.07f + float(i / 6 % 3) * 0.025f; }
	/// How long a weapon's shot takes to reach its target.
	static float flightTime(Weapon w);
	/// Seconds from the round's start until shot `i` lands.
	static float shotLand(const Shot& s, size_t i) { return shotStart(i) + flightTime(s.weapon); }
	/// Where shot `i` ends: on its target, or past it when it missed.
	static glm::vec3 shotEnd(const Shot& s, size_t i);

	/// Frames the arena inside `free` (window units) of the view `vp`.
	void frame(const Battle& b, const fx::Box& vp, const fx::Box& free);
	/// Call before battleRound: remembers who was alive, to animate from.
	void beforeRound(const Battle& b);
	/// Call when a new battle opens.
	void reset();
	bool animating() const { return m_anim < kMove + kFire; }
	void update(float dt);
	/// Turns each unit's drawn heading toward where it flies or aims, at a capped
	/// rate, and banks it into the turn. Call once a frame, after update().
	void steerYaws(const Battle& b, float dt);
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
	/// Where unit `u` is at `t` (0..1) of this round's move: a curve that leaves
	/// along last round's course and arrives along this one, so paths never kink.
	static glm::vec2 pathAt(const Combatant& c, float t);
	/// The overlays: whom each hostile is after, the rig's weapon ranges and what
	/// they reach, and where the player's ships are headed.
	void threats(const Battle& b, std::vector<fx::LineVertex>& lines) const;
	void ranges(const Battle& b, std::vector<fx::LineVertex>& lines) const;
	void trajectories(const Battle& b, std::vector<fx::LineVertex>& lines) const;
	/// How far each hostile's guns reach: a faint ring, brighter while the player's
	/// rig is inside it; a Bombarder's dead zone dashed within.
	void hostileRanges(const Battle& b, std::vector<fx::LineVertex>& lines) const;
	/// Purge shells: one rising from its Bombarder, then the blast's mark on the
	/// ground until it falls there (battle.h, Strike).
	void strikes(const Battle& b, std::vector<fx::LineVertex>& lines) const;
	/// The shots in flight at this moment of the round.
	void shots(const Battle& b, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const;
	/// 0..1: how hard unit `u` flashes from a hull hit just now.
	float hitFlash(const Battle& b, int u) const;
	void put(fx::RenderList& list, uint32_t id, const Shape& s, const glm::mat4& m, glm::vec4 trimColor, float glow,
		glm::vec4 bodyTint = glm::vec4(1.f)) const;

	static constexpr uint32_t kGroundId = 500001u;
	static constexpr uint32_t kPlatformId = 500002u;
	static constexpr uint32_t kTargetRingId = 500003u;
	static constexpr uint32_t kShotsId = 500004u;	///< soft glow sprites; 500005..500006 the flat ones
	static uint32_t serverId(int k) { return 500010u + uint32_t(k); }
	static uint32_t unitId(int u) { return 510000u + uint32_t(u); }
	static constexpr uint32_t kGhostId = 519999u;	///< the corrupted rig's glitch ghost

	const Meshes& m_meshes;
	Effects* m_fx = nullptr;
	/// The driven effects of this round's shots, by shot index * 16 + part; 0 once landed.
	mutable std::map<size_t, Effects::Handle> m_flying;
	/// Drives a shot part's effect to `at`, spawning it the first time; lands it when `landed`.
	void flyShot(size_t key, const char* effect, const char* track, const glm::mat4& at, bool landed) const;
	/// Lands whatever this round left in the air.
	void groundAll() const;
	std::vector<bool> m_aliveBefore;
	std::vector<float> m_yaw, m_bank;	///< each unit's drawn heading and roll (steerYaws)
	float m_anim = kMove + kFire;
	float m_time = 0.f;
};

/// The colour a weapon's range ring and shots are drawn in.
glm::vec4 weaponColor(Weapon w);

} // namespace cr
