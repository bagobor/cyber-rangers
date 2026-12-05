#pragma once

// Colours and small layout helpers shared by the HUD's source files.

#include <editor/draw2d.h>

#include <glm/glm.hpp>

#include <cstdlib>
#include <string>

namespace cr {

namespace ui {
inline const glm::vec4 panel{ 0.015f, 0.025f, 0.045f, 0.94f };
inline const glm::vec4 edge{ 0.1f, 0.75f, 0.9f, 0.55f };
inline const glm::vec4 head{ 0.05f, 0.14f, 0.2f, 0.95f };
inline const glm::vec4 text{ 0.82f, 0.93f, 0.97f, 1.f };
inline const glm::vec4 dim{ 0.45f, 0.6f, 0.68f, 1.f };
inline const glm::vec4 cyan{ 0.25f, 0.95f, 1.f, 1.f };
inline const glm::vec4 good{ 0.4f, 1.f, 0.55f, 1.f };
inline const glm::vec4 warn{ 1.f, 0.75f, 0.25f, 1.f };
inline const glm::vec4 bad{ 1.f, 0.3f, 0.35f, 1.f };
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

inline fx::Box row(const fx::Box& b, float y, float h) { return { b.x0, y, b.x1, y + h }; }

} // namespace cr
