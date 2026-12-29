#pragma once

// The parts of a real-time fight that Zero-Day Rifts (rift.h) and sorties
// (sortie.h) share: the rig, the daemons and the shots, all in a RiftRun.
// The order of these calls and of the run's random draws decides a replay,
// so a change here must leave tools/balance/rift_replay.cpp's output as it was.

#include "sim/rift.h"

#include <cmath>

namespace cr::detail {

constexpr float kRigRadius = 0.6f;

inline float len(glm::vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline glm::vec2 norm(glm::vec2 v)
{
	const float l = len(v);
	return l > 1e-5f ? v / l : glm::vec2(0.f);
}

/// The rig's hull, firewall, speed, guns and skills into the run.
void fitRig(RiftRun& r, const World& w);
/// The run's shots wear the rig's guns, as in battles.
void applyWear(World& w, const RiftRun& r);

/// One step of the clocks, the rig's move, its patches and firewall, and its guns.
void stepRig(RiftRun& r, const RiftInput& in);
/// One step of the daemons: moves, attacks, contact, call-ins, launches and shockwaves.
void stepDaemons(RiftRun& r);
/// One step of every shot in flight.
void stepShots(RiftRun& r);
/// A daemon of the run's grade; it stays harmless for `spawnIn` seconds.
RiftEnemy& spawnDaemon(RiftRun& r, RiftFoe kind, glm::vec2 pos, float spawnIn);
int livingDaemons(const RiftRun& r);
/// How much harder daemons hit at a grade.
float hitScale(int grade);

/// Whether nothing solid stands between two points.
bool clearLine(const std::vector<FlightWall>& walls, glm::vec2 a, glm::vec2 b);
/// Whether a circle overlaps a wall.
bool inWall(const std::vector<FlightWall>& walls, glm::vec2 p, float radius);
/// `p` moved out of every wall a circle of `radius` there overlaps.
glm::vec2 pushOut(const std::vector<FlightWall>& walls, glm::vec2 p, float radius);

/// Adds to `move` how the autopilot steps away from close drones and hostile shots.
void dodge(const RiftRun& r, glm::vec2& move);

} // namespace cr::detail
