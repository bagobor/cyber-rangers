#include "game/effects.h"

#include <core/serialize.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

namespace cr {

bool Effects::load(const std::string& dir, fx::AssetCache& assets, std::string& error)
{
	m_assets = &assets;
	for (const char* name : { "purge_burst", "rig_crash", "liberation", "hit_spark", "muzzle_flash", "shield_flare", "hull_hit", "frag_burst",
			 "logic_blast", "corrupt_hit", "snapback", "breach_hit", "logic_hit", "lance_hit", "hex_hit", "firewall_break",
			 "firewall_strip", "system_short", "shield_spot" }) {
		auto e = std::make_unique<fx::Effect>();
		if (!fx::loadEffect(dir + "/" + name + ".fxeffect", *e, error)) {
			error = std::string(name) + ".fxeffect: " + error;
			return false;
		}
		m_effects[name] = std::move(e);
	}
	return true;
}

void Effects::spawn(const std::string& name, glm::vec3 pos, float delay, glm::vec4 tint, float scale)
{
	const auto it = m_effects.find(name);
	// a big battle round fires a few dozen shots, each with a flash and an impact
	if (it == m_effects.end() || m_live.size() > 240) return;
	Live l;
	l.player = std::make_unique<fx::EffectPlayer>();
	l.player->bind(it->second.get(), m_assets);
	l.effect = it->second.get();
	l.pos = pos;
	l.delay = delay;
	l.tint = tint;
	l.scale = scale;
	if (delay <= 0.f) l.player->play();
	m_live.push_back(std::move(l));
}

void Effects::update(float dt)
{
	for (Live& l : m_live) {
		if (l.delay > 0.f) {
			l.delay -= dt;
			if (l.delay <= 0.f) l.player->play();
			continue;
		}
		l.player->advance(dt);
	}
	m_live.erase(std::remove_if(m_live.begin(), m_live.end(),
					 [](const Live& l) { return l.delay <= 0.f && !l.player->playing(); }),
		m_live.end());
}

void Effects::collect(fx::RenderList& list)
{
	for (Live& l : m_live) {
		if (l.delay > 0.f) continue;
		const size_t batches = list.batches.size(), meshes = list.meshes.size();
		l.player->collect(list, glm::scale(glm::translate(glm::mat4(1.f), l.pos), glm::vec3(l.scale)));
		if (l.tint == glm::vec4(1.f) && l.scale == 1.f) continue;
		for (size_t i = batches; i < list.batches.size(); ++i) {
			fx::ParticleBatch& b = list.batches[i];
			b.tint *= l.tint;
			// world-space particles ignore the transform's scale: size them here
			if (l.scale != 1.f)
				for (size_t k = b.first; k < b.first + b.count; ++k) list.particles[k].size *= l.scale;
		}
		for (size_t i = meshes; i < list.meshes.size(); ++i) list.meshes[i].tint *= l.tint;
	}
}

} // namespace cr
