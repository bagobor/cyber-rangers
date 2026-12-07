#pragma once

// fxforge effects on the map: one EffectPlayer per burst, placed at a
// subnet and dropped when it ends. The effects are .fxeffect files in
// data/effects, made with fxtool or the fxforge editor.

#include <core/assets.h>
#include <core/effect.h>
#include <core/player.h>

#include <glm/glm.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace cr {

class Effects {
public:
	/// Loads every effect this game plays; false with `error` if one is missing.
	bool load(const std::string& dir, fx::AssetCache& assets, std::string& error);
	/// Plays effect `name` at `pos` after `delay` seconds, its colours times
	/// `tint`, its size times `scale`, turned `yaw` radians about the up axis
	/// (yaw 0 keeps the effect's +X; facing() turns it towards a point).
	void spawn(const std::string& name, glm::vec3 pos, float delay = 0.f, glm::vec4 tint = glm::vec4(1.f), float scale = 1.f,
		float yaw = 0.f);
	/// The yaw that turns an effect's +X towards world direction `dir` (its y ignored).
	static float facing(glm::vec3 dir);

	/// A playing effect the caller moves; 0 = none.
	using Handle = uint32_t;
	/// Plays effect `name` for something the caller moves every frame, such as
	/// a shot in flight (tools/effects/projectiles.py). It sits at the world
	/// origin: drive() places its tracks in world space. 0 when it cannot play.
	Handle spawnDriven(const std::string& name, glm::vec4 tint = glm::vec4(1.f));
	/// Puts the effect's track `track` (and the tracks named after it) at
	/// world transform `m`. Call after update() and before collect(); false
	/// once the effect is gone.
	bool drive(Handle h, const std::string& track, const glm::mat4& m);
	/// The shot landed: the effect leaves its looping flight for its last
	/// stage, and ends when that has played.
	void land(Handle h);
	void update(float dt);
	void collect(fx::RenderList& list);
	size_t active() const { return m_live.size(); }

private:
	struct Live {
		std::unique_ptr<fx::EffectPlayer> player;
		const fx::Effect* effect = nullptr;
		glm::vec3 pos{ 0.f };
		float delay = 0.f;
		glm::vec4 tint{ 1.f };
		float scale = 1.f;
		float yaw = 0.f;
		Handle handle = 0;	///< driven effects only
	};
	Live* find(Handle h);
	Handle m_nextHandle = 1;
	fx::AssetCache* m_assets = nullptr;
	std::map<std::string, std::unique_ptr<fx::Effect>> m_effects;
	std::vector<Live> m_live;
};

} // namespace cr
