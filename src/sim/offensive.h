#pragma once

// Purger offensives: how the swarms take new ground.
//
// Swarms hold the subnets that have fallen and the Deep Subnet. They do not
// drift into clean subnets on their own (a rare lone raider aside); they mass
// in a fallen subnet (swarms in the fallen subnets around it gather there) and
// strike one clean neighbour together, announced kMusterCycles ahead. Only offensiveSlots() offensives run at once: one at
// first, two later in the war, one more at High pressure or on a Large
// network. An offensive ends when its target falls or every swarm it sent is
// gone; the next one musters after a short lull.
//
// A liberated subnet is patched for kPatchCycles: infection cannot rise
// there, and the Coalition stations a daemon in it. Each Coalition daemon in a
// subnet slows infection by kFleetDamp, so the fleets and the AI Rangers can
// hold off a lone raider while the player meets the offensives.

#include "sim/world.h"

namespace cr {

constexpr int kMusterCycles = 3;	///< cycles between the warning and the strike
constexpr int kPatchCycles = 12;	///< cycles a liberated subnet cannot be infected
constexpr int kOffensiveLull = 3;	///< cycles after an offensive ends before the next musters
constexpr float kFleetDamp = 0.12f;	///< share of infection each Coalition daemon stops (up to 4)
constexpr float kRaidChance = 0.01f;	///< a swarm on the border slips across alone, a cycle

/// How many offensives may run at once now, and how many swarms each sends.
int hostSize(const World& w);
int offensiveSlots(const World& w);
/// The offensive aimed at `subnet`, or null.
const Offensive* offensiveOn(const World& w, int subnet);
/// The offensive mustering in or striking from `subnet`, or null.
const Offensive* offensiveFrom(const World& w, int subnet);
/// How fast a subnet's infection grows for each swarm in it, after patches and fleets.
float infectionRate(const Subnet& s);

namespace detail {
/// Once a cycle, after spawning: ends offensives that are over, launches the
/// ones whose muster is done, and plans new ones while there are free slots.
void runOffensives(World& w);
/// Whether a Purger should stay put this cycle: it musters for an offensive.
bool mustering(const World& w, const Agent& a);
/// A linked subnet mustering an offensive that still needs swarms, or -1.
int musterPoint(const World& w, const Agent& a);
} // namespace detail

} // namespace cr
