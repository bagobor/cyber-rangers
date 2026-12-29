#pragma once

// Colours and small layout helpers shared by the HUD's source files.

#include <editor/draw2d.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace cr {

namespace ui {
// A Ranger's console: plates of dark ink around the holo-table, dim plate
// edges, and colour only where it means something: cyan is you and what you
// can act on, amber is money, red is the Purgers, green the Coalition.
inline const glm::vec4 panel{ 0.012f, 0.022f, 0.038f, 0.94f };
inline const glm::vec4 plate{ 0.13f, 0.28f, 0.35f, 0.9f };		///< plate edges and hairlines
inline const glm::vec4 plateHot{ 0.25f, 0.8f, 0.9f, 0.9f };	///< the bracket on a plate's cut corner
inline const glm::vec4 label{ 0.42f, 0.72f, 0.8f, 1.f };		///< section labels
inline const glm::vec4 edge{ 0.1f, 0.75f, 0.9f, 0.55f };
inline const glm::vec4 head{ 0.05f, 0.14f, 0.2f, 0.95f };
inline const glm::vec4 text{ 0.82f, 0.93f, 0.97f, 1.f };
inline const glm::vec4 dim{ 0.45f, 0.6f, 0.68f, 1.f };
inline const glm::vec4 cyan{ 0.25f, 0.95f, 1.f, 1.f };
inline const glm::vec4 good{ 0.4f, 1.f, 0.55f, 1.f };
inline const glm::vec4 wing{ 0.62f, 0.72f, 1.f, 1.f };	///< the player's wingmen
inline const glm::vec4 warn{ 1.f, 0.75f, 0.25f, 1.f };
inline const glm::vec4 energy{ 0.92f, 1.f, 0.45f, 1.f };	///< the energy core and its store
inline const glm::vec4 bad{ 1.f, 0.3f, 0.35f, 1.f };
inline const glm::vec4 carrierCore{ 1.f, 0.5f, 0.85f, 1.f };	///< carrier cores and the prototype lab
inline const glm::vec4 data{ 0.45f, 0.88f, 0.92f, 1.f };	///< lost packets in labels and boxes
/// The Carrier's shield layers, on its bars and in the arena: the outer deflector, the inner barrier.
inline const glm::vec4 shieldLayer[2]{ { 0.3f, 0.85f, 1.f, 1.f }, { 0.62f, 0.5f, 1.f, 1.f } };
inline const glm::vec4 corrupt{ 1.f, 0.2f, 0.62f, 1.f };	///< Purger corruption in the player's rig
inline const glm::vec4 shock{ 1.f, 0.55f, 0.15f, 1.f };	///< the Carrier's shockwave

/// A rift grade's colour, F (grey) through the violets to SSS (gold).
inline glm::vec4 gradeColor(int grade)
{
	static const glm::vec4 c[9] = { { 0.62f, 0.68f, 0.74f, 1.f }, { 0.55f, 0.85f, 0.7f, 1.f }, { 0.45f, 0.95f, 0.6f, 1.f },
		{ 0.35f, 0.85f, 1.f, 1.f }, { 0.55f, 0.6f, 1.f, 1.f }, { 0.8f, 0.45f, 1.f, 1.f }, { 1.f, 0.4f, 0.85f, 1.f },
		{ 1.f, 0.55f, 0.3f, 1.f }, { 1.f, 0.85f, 0.3f, 1.f } };
	return c[grade < 0 ? 0 : grade > 8 ? 8 : grade];
}
/// A Purger strain's neon (Strain in world.h, by number): Swarm, Leech, Husk, Lancer, Hex, Brood.
inline glm::vec4 strainColor(int strain)
{
	static const glm::vec4 c[8] = { { 1.f, 0.12f, 0.2f, 1.f }, { 1.f, 0.3f, 0.75f, 1.f }, { 0.75f, 0.1f, 0.12f, 1.f },
		{ 1.f, 0.45f, 0.1f, 1.f }, { 0.55f, 1.f, 0.2f, 1.f }, { 0.75f, 0.25f, 1.f, 1.f }, { 1.f, 0.8f, 0.18f, 1.f },
		{ 0.45f, 0.42f, 1.f, 1.f } };
	return c[strain < 0 ? 0 : strain > 7 ? 7 : strain];
}
/// A hub's tech tier: grey T1, blue T2, violet T3.
inline glm::vec4 tierColor(int tier)
{
	switch (tier) {
	case 1: return { 0.62f, 0.7f, 0.76f, 1.f };
	case 3: return { 0.78f, 0.55f, 1.f, 1.f };
	default: return { 0.35f, 0.8f, 1.f, 1.f };
	}
}
inline const glm::vec4 button{ 0.06f, 0.2f, 0.27f, 1.f };
inline const glm::vec4 buttonHot{ 0.1f, 0.33f, 0.43f, 1.f };
inline const glm::vec4 accent{ 0.05f, 0.45f, 0.5f, 1.f };
inline const glm::vec4 accentHot{ 0.08f, 0.62f, 0.68f, 1.f };
inline glm::vec4 withAlpha(glm::vec4 c, float a) { c.a = a; return c; }
} // namespace ui

/// 12,345
inline std::string thousands(int v)
{
	std::string s = std::to_string(std::abs(v));
	for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
	return (v < 0 ? "-" : "") + s;
}

/// "1 cycle", "3 cycles"
inline std::string count(int n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

inline glm::vec2 centre(const fx::Box& b) { return { (b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f }; }

/// Seconds as 1:05, rounded up.
inline std::string clock(float seconds)
{
	const int s = int(std::ceil(std::max(0.f, seconds)));
	return std::to_string(s / 60) + (s % 60 < 10 ? ":0" : ":") + std::to_string(s % 60);
}

inline fx::Box row(const fx::Box& b, float y, float h) { return { b.x0, y, b.x1, y + h }; }

} // namespace cr
