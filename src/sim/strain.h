#pragma once

// Purger strains: the kinds of swarm the Deep Subnet compiles. The war
// starts with plain swarms and leeches; tougher strains join as it goes on.
//
//   Swarm     the plain one: purge spikes at close range
//   Leech     frail and quick, infects a subnet twice as fast: kill it first
//   Husk      slow, armoured, a firewall of its own; soaks fire for the rest
//   Lancer    a purge lance from far off; fragile up close
//   Hex       hex spikes strip firewalls and leave thick corruption
//   Brood     compiles a mite every fourth round of a battle; spawns more
//             swarms where it holds fallen ground
//
// A strain scales the swarm's hull (which grows with the war) and its attack
// in off-screen fights, and sets its speed, evasion, firewall, weapon, how fast
// it infects, its bounty, and from which cycle it can spawn.

#include "sim/world.h"

namespace cr {

struct StrainSpec {
	const char* name;
	const char* role;		///< one line for tips
	float hull;				///< times the swarm hull of the cycle
	float attack;			///< times the swarm attack, in off-screen fights
	float speed;
	float evasion;
	int firewall;
	Weapon weapon;
	float infect;			///< infection it spreads, times a plain swarm's
	int bounty;				///< credits to the Ranger who deletes it
	int from;				///< the first cycle it spawns
	int weight;				///< how often it spawns, once it can
};
const StrainSpec& strainSpec(Strain s);
const char* strainName(Strain s);

/// A battle mite: what a Brood compiles.
constexpr int kMiteHull = 16;
constexpr int kMiteEvery = 4;		///< a Brood compiles one every this many rounds
constexpr int kMitesPerBrood = 2;	///< at most this many of its mites alive at once
constexpr float kMiteDamage = 0.5f;	///< a mite's purge spike hits for this share
/// A hex spike hit strips this much more firewall, and corrupts more.
constexpr int kHexStrip = 12;
constexpr float kHexCorruption = 0.06f;

/// A strain for a swarm spawning now: the war's later strains join in turn.
Strain pickStrain(Rng& rng, int cycle);

namespace detail {
/// Makes `a` a Purger of `strain` for the cycle: name, hull, attack, weapon.
void makePurger(World& w, Agent& a, Strain strain);
} // namespace detail

} // namespace cr
