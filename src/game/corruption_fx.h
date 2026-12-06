#pragma once
// Corruption on the player's rig, the same in every view: the trim slips
// toward magenta in short glitches, a magenta ghost of the trim tears off to
// one side, and stray pixels jitter round the hull. All three grow with the
// corruption level, so a rig at 40% looks sick at a glance.

#include "game/hud_style.h"

#include <render/line_vertex.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cr::corruptfx {

inline float hash(uint32_t a, uint32_t b)
{
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	return float(h & 0xFFFFFFu) / float(0x1000000u);
}

/// The glitch frame at `time`: 0 between glitches, else 0..1 how far into one.
/// Glitches come more often as `corruption` rises; none below 5%.
inline bool glitching(float corruption, float time, float* strength = nullptr)
{
	if (corruption < 0.05f) return false;
	const uint32_t frame = uint32_t(std::max(0.f, time) * 14.f);	// ~70 ms slices
	const float roll = hash(frame, 7u);
	const float rate = 0.02f + 0.22f * corruption;
	if (strength) *strength = roll / rate;
	return roll < rate;
}

/// The trim colour with corruption folded in: a steady magenta cast, and
/// full magenta in a glitch frame (with `glow` raised).
inline glm::vec4 trim(glm::vec4 base, float corruption, float time, float& glow)
{
	if (corruption <= 0.f) return base;
	glm::vec4 c = glm::mix(base, ui::corrupt, 0.35f * corruption);
	if (glitching(corruption, time)) {
		c = ui::corrupt;
		glow += 1.5f;
	}
	c.a = base.a;
	return c;
}

/// Where the trim's ghost sits in a glitch frame, as a sideways offset in
/// world units (`size` is the rig's draw scale); returns false when there is none.
inline bool ghost(float corruption, float time, float size, glm::vec3& offset)
{
	float s = 0.f;
	if (corruption < 0.1f || !glitching(corruption, time, &s)) return false;
	const uint32_t frame = uint32_t(std::max(0.f, time) * 14.f);
	const float side = hash(frame, 11u) < 0.5f ? -1.f : 1.f;
	offset = glm::vec3(side * size * (0.05f + 0.07f * corruption), 0.f, size * 0.03f * (hash(frame, 12u) - 0.5f));
	return true;
}

/// Stray pixels round `centre` in the ground plane: small squares that hop
/// to new spots several times a second. `radius` is the rig's size in world units.
inline void pixels(std::vector<fx::LineVertex>& lines, glm::vec3 centre, float radius, float corruption, float time)
{
	if (corruption <= 0.f) return;
	const int n = 2 + int(corruption * 16.f);
	for (int i = 0; i < n; ++i) {
		const float rate = 3.f + 5.f * hash(uint32_t(i), 1u);
		const uint32_t slot = uint32_t(std::max(0.f, time) * rate + hash(uint32_t(i), 2u) * 10.f);
		const float a = 6.2831853f * hash(uint32_t(i), slot);
		const float d = radius * (0.45f + 0.9f * hash(slot, uint32_t(i) + 50u));
		const glm::vec3 p = centre + glm::vec3(std::cos(a) * d, 0.f, std::sin(a) * d);
		const float h = radius * (0.07f + 0.08f * hash(slot, uint32_t(i) + 90u));
		const float alpha = 0.45f + 0.55f * hash(slot, uint32_t(i) + 130u);
		const glm::vec4 c = ui::withAlpha(hash(slot, uint32_t(i) + 170u) < 0.25f ? ui::cyan : ui::corrupt, alpha);
		// a filled square: rows of short lines
		for (int r = -3; r <= 3; ++r) {
			const float z = h * float(r) / 3.f;
			lines.push_back({ p + glm::vec3(-h, 0.f, z), c });
			lines.push_back({ p + glm::vec3(h, 0.f, z), c });
		}
	}
	// now and then a scan-line tear across the rig
	if (glitching(corruption, time)) {
		const uint32_t frame = uint32_t(std::max(0.f, time) * 14.f);
		const float z = radius * (hash(frame, 21u) - 0.5f) * 1.2f;
		const float w = radius * (0.8f + 0.8f * corruption);
		const float shift = radius * 0.3f * (hash(frame, 22u) - 0.5f);
		lines.push_back({ centre + glm::vec3(-w + shift, 0.f, z), ui::withAlpha(ui::corrupt, 0.f) });
		lines.push_back({ centre + glm::vec3(w + shift, 0.f, z), ui::withAlpha(ui::corrupt, 0.9f) });
	}
}

} // namespace cr::corruptfx
