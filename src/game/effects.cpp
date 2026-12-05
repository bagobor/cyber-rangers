#include "game/effects.h"

#include <core/serialize.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

namespace cr {

bool Effects::load(const std::string& dir, fx::AssetCache& assets, std::string& error)
{
	m_assets = &assets;
	for (const char* name : { "purge_burst", "rig_crash", "liberation", "hit_spark" }) {
		auto e = std::make_unique<fx::Effect>();
		if (!fx::loadEffect(dir + "/" + name + ".fxeffect", *e, error)) {
			error = std::string(name) + ".fxeffect: " + error;
			return false;
		}
		m_effects[name] = std::move(e);
	}
	return true;
}

void Effects::spawn(const std::string& name, glm::vec3 pos, float delay)
{
	const auto it = m_effects.find(name);
	if (it == m_effects.end() || m_live.size() > 64) return;
	Live l;
	l.player = std::make_unique<fx::EffectPlayer>();
	l.player->bind(it->second.get(), m_assets);
	l.effect = it->second.get();
	l.pos = pos;
	l.delay = delay;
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
	for (Live& l : m_live)
		if (l.delay <= 0.f) l.player->collect(list, glm::translate(glm::mat4(1.f), l.pos));
}

} // namespace cr
