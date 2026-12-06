#pragma once

// Purger offensives: how the swarms take new ground.
//
// Swarms hold the subnets that have fallen and the Deep Subnet. They do not
// drift into clean subnets on their own (a rare lone raider aside); they mass
// in a fallen subnet (swarms in the fallen subnets around it gather there) and
// strike one clean neighbour together, announced musterCycles() ahead. Only
// offensiveSlots() offensives run at once: one at first, two from cycle 30,
// one more at High pressure or on a Large network. An offensive ends when its
// target falls or every swarm it sent is gone; the next one musters after a
// lull that grows with the hosts (offensiveLull).
//
// Hosts grow with the war (hostSize: 3 swarms at first, up to kMaxHost). From
// cycle kWideMusterFrom swarms gather from two jumps away through fallen
// ground, and the muster takes longer: the late hosts are big, and they leave
// thin garrisons behind them. The Coalition answers a big host's warning by
// rushing daemons to its target (rushedDaemons).
//
// A liberated subnet is patched for kPatchCycles: infection cannot rise
// there, and the Coalition stations a daemon in it. Each Coalition daemon in a
// subnet slows infection by kFleetDamp, so the fleets and the AI Rangers can
// hold off a lone raider while the player meets the offensives.

#include "sim/world.h"

namespace cr {

constexpr int kMusterCycles = 3;	///< cycles between the warning and the strike, early in the war
constexpr int kWideMusterFrom = 120;	///< from this cycle swarms gather from two jumps away
constexpr int kWideMusterCycles = 5;	///< and the muster takes this long
constexpr int kMaxHost = 12;		///< the most swarms one offensive sends
constexpr int kMaxFleet = 6;		///< the most Coalition daemons a rush leaves in one subnet
constexpr int kPatchCycles = 12;	///< cycles a liberated subnet cannot be infected
constexpr int kOffensiveLull = 3;	///< cycles after an offensive ends before the next musters
constexpr float kFleetDamp = 0.12f;	///< share of infection each Coalition daemon stops (up to 4)
constexpr float kRaidChance = 0.01f;	///< a swarm on the border slips across alone, a cycle

/// How many offensives may run at once now, how many swarms each sends at
/// most, how many jumps away its swarms gather from, and how long the muster takes.
int hostSize(const World& w);
int offensiveSlots(const World& w);
int musterRange(const World& w);
/// Daemons the Coalition rushes to the target of a host this big, when the offensive is announced.
int rushedDaemons(int host);
/// Cycles after an offensive ends before the next musters: longer for bigger hosts.
int offensiveLull(const World& w);
int musterCycles(const World& w);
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
