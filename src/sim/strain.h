#pragma once

// Purger strains: the kinds of swarm the Deep Subnet compiles. The war
// starts with plain swarms and leeches; tougher strains join as it goes on.
//
//   Swarm     the plain one: purge spikes at close range
//   Leech     frail and quick, infects a subnet twice as fast: kill it first
//   Husk      slow, armoured, a firewall of its own; soaks fire for the rest
//   Lancer    a purge lance from far off; fragile up close
//   Hex       hex spikes strip firewalls and leave thick corruption
//   Brood     compiles a mite every eighth round of a battle; spawns more
//             swarms where it holds fallen ground
//   Cruiser   a missile cruiser: homing salvos from past a rig's reach;
//             slow, it turns like a rig and fires only ahead
//   Bombarder lobs purge shells that land a round later in a wide blast;
//             a purge spike for what is too close to shell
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
	float turn;				///< how far it turns in a full-speed round, radians (battle.h)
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
constexpr int kMiteEvery = 8;		///< a Brood compiles one every this many rounds
constexpr int kMitesPerBrood = 2;	///< at most this many of its mites alive at once
constexpr float kMiteDamage = 0.5f;	///< a mite's purge spike hits for this share
/// Rigs, wingmen and daemons count a mite as this much farther off than it is, so they
/// shoot the Brood that compiles them when it is about as near.
constexpr float kMiteShun = 6.f;
/// The same for a Husk, so they delete softer Purgers first when the armour is about as near.
constexpr float kHuskShun = 2.f;
/// A hex spike hit strips this much more firewall, and corrupts more.
constexpr int kHexStrip = 12;
constexpr float kHexCorruption = 0.06f;

/// A strain for a swarm spawning now: the war's later strains join in turn.
Strain pickStrain(Rng& rng, int cycle);

// Digging in: Purgers left alone in a subnet (no player, AI Ranger, wingman or
// security daemon there) grow stronger and more numerous. Every kDigEvery
// cycles of it every swarm there goes up a mark, to Mk IV at most; every
// kGrowEvery cycles one more swarm compiles there, at the subnet's mark, up to
// kGrowCap plus kGrowPerMark a mark. A Coalition rig or daemon in the subnet
// stops the clock; the marks stay on the swarms that earned them.
constexpr int kDigEvery = 12;
constexpr int kGrowEvery = 10;
constexpr int kDigMax = 3;			///< marks above Mk I
constexpr int kGrowCap = 3;
constexpr int kGrowPerMark = 1;
/// Each mark a swarm digs in: its hull and off-screen attack grow by these, its
/// firewall by this much; its weapon's tier rises too (10 to 30% more damage a mark, WeaponSpec::perMark).
constexpr float kMarkHull = 1.15f;
constexpr float kMarkAttack = 1.1f;
constexpr int kMarkFirewall = 5;
/// A swarm's mark: its weapon's tier (1 = Mk I).
int purgerMark(const Agent& a);
/// Credits for deleting the swarm: its strain's bounty, half again for each mark above Mk I.
int purgerBounty(const Agent& a);
/// Cycles until the subnet's swarms dig in another mark, or -1 (held, nobody there, or Mk IV).
int digInIn(const World& w, int subnet);

namespace detail {
/// Makes `a` a Purger of `strain` for the cycle: name, hull, attack, weapon.
void makePurger(World& w, Agent& a, Strain strain);
/// Raises a swarm to `mark` (kMarkHull, kMarkAttack, kMarkFirewall and a weapon tier a mark).
void raisePurger(Agent& a, int mark);
/// Whether a Coalition rig or security daemon is in the subnet.
bool defended(const World& w, int subnet);
/// A cycle of digging in, network-wide (endTurn calls it).
void digIn(World& w);
} // namespace detail

} // namespace cr
