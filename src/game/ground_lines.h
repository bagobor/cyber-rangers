#pragma once

// Neon line work on the ground plane, shared by the rift's and the sector's views.

#include <render/line_vertex.h>

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace cr {

constexpr float kPi = 3.14159265358979f;

inline void segment(std::vector<fx::LineVertex>& lines, glm::vec3 a, glm::vec3 b, glm::vec4 ca, glm::vec4 cb)
{
	lines.push_back({ a, ca });
	lines.push_back({ b, cb });
}

inline void circle(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, glm::vec4 col, int segments = 48, float turn = 0.f,
	bool dashed = false)
{
	for (int i = 0; i < segments; ++i) {
		if (dashed && i % 2) continue;
		const float a0 = turn + 2.f * kPi * float(i) / float(segments), a1 = turn + 2.f * kPi * float(i + 1) / float(segments);
		lines.push_back({ c + glm::vec3(std::cos(a0), 0.f, std::sin(a0)) * r, col });
		lines.push_back({ c + glm::vec3(std::cos(a1), 0.f, std::sin(a1)) * r, col });
	}
}

/// An arc in the ground plane from angle a0 to a1 (arena angles: x along x, y along z).
inline void arc(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, float a0, float a1, glm::vec4 col, int segments = 12)
{
	for (int i = 0; i < segments; ++i) {
		const float b0 = a0 + (a1 - a0) * float(i) / float(segments), b1 = a0 + (a1 - a0) * float(i + 1) / float(segments);
		lines.push_back({ c + glm::vec3(std::cos(b0), 0.f, std::sin(b0)) * r, col });
		lines.push_back({ c + glm::vec3(std::cos(b1), 0.f, std::sin(b1)) * r, col });
	}
}

inline void diamond(std::vector<fx::LineVertex>& lines, glm::vec3 c, float r, glm::vec4 col)
{
	const glm::vec3 n{ 0, 0, -r }, e{ r, 0, 0 }, s{ 0, 0, r }, w{ -r, 0, 0 }, up{ 0, r * 1.4f, 0 };
	segment(lines, c + n, c + e, col, col);
	segment(lines, c + e, c + s, col, col);
	segment(lines, c + s, c + w, col, col);
	segment(lines, c + w, c + n, col, col);
	segment(lines, c + up, c - up, col, col * glm::vec4(1, 1, 1, 0.3f));
}

} // namespace cr
