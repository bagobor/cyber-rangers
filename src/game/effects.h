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
	};
	fx::AssetCache* m_assets = nullptr;
	std::map<std::string, std::unique_ptr<fx::Effect>> m_effects;
	std::vector<Live> m_live;
};

} // namespace cr
