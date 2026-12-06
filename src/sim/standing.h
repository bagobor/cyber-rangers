#pragma once

// Faction standing: what each Coalition faction thinks of the player.
//
// Every faction keeps a number for the player, -100..100 (World::standing),
// read in five tiers. The faction that owns a hub's subnet applies its tier
// there:
//
//   tier       gear and goods   job pay   patching
//   Hostile    Mk I, tier 1     x0.8      full price; no jobs for you
//   Wary       Mk I, tier 1     x0.9      full price
//   Neutral    Mk II, tier 2    x1.0      full price
//   Friendly   Mk III, tier 3   x1.1      10% off
//   Trusted    Mk III, tier 3   x1.25     20% off
//
// Gear is what the shop sells (a chassis counts by its tech tier, a core by
// its mark), goods are the market goods the player may buy (tech.h,
// goodTech). Neither goes above the hub's own tier, whatever the standing.
// Selling is never held back. Darknet relays and unowned subnets answer to no
// faction: standing does nothing there.
//
// What moves it, most first: console quests (won or lost, and a quest's own
// `standing` counter), contracts done or failed, smuggling into a faction's
// space, liberating its subnets, helping finish its hubs' projects, deleting
// swarms and black-hats in its space, and recompiling the rig's OS. The
// player's OS faction starts Friendly, the others Neutral. AI Rangers keep no
// standing.

#include "sim/world.h"

#include <string>

namespace cr {

enum class StandingTier : uint8_t { Hostile, Wary, Neutral, Friendly, Trusted };
constexpr int kStandingTiers = 5;
constexpr int kStandingMin = -100;
constexpr int kStandingMax = 100;
/// Where the player starts with their OS faction; the others start at 0.
constexpr int kStandingOwnOS = 30;

// what moves it
constexpr int kStandQuestWon = 10;		///< plus the quest's `standing` counter
constexpr int kStandQuestLost = -4;
constexpr int kStandDelivery = 3;
constexpr int kStandBounty = 4;
constexpr int kStandFailed = -3;		///< a contract missed, dropped or lost with the hold
constexpr int kStandSmuggled = -3;		///< to the faction whose hub took the contraband
constexpr int kStandCaught = -6;		///< to the faction whose security scanned it
constexpr int kStandLiberation = 8;
constexpr int kStandProject = 5;		///< a builder's share of a finished hub project
constexpr int kStandKill = 1;			///< a swarm or black-hat deleted in the faction's space
constexpr int kStandRecompileTo = 15;
constexpr int kStandRecompileFrom = -10;

const char* standingName(StandingTier t);
StandingTier standingTier(int value);
/// The lowest value that reads as `t`.
int standingFloor(StandingTier t);

struct StandingPerks {
	int gear;			///< the highest mark (or chassis tier) the player may buy
	int goods;			///< the highest good tier the player may buy
	float pay;			///< job pay
	float patch;		///< taken off patching
	bool jobs;			///< the faction hires the player
};
const StandingPerks& standingPerks(StandingTier t);

int standingValue(const World& w, Faction f);
StandingTier standingWith(const World& w, Faction f);
/// The faction whose rules apply at a server: the owner of its subnet for a
/// hub, else None.
Faction serverFaction(const World& w, int server);

/// The highest mark the player may buy at the server: the hub's tier, capped
/// by standing; 3 where standing does nothing.
int gearCap(const World& w, int server);
/// The highest good tier the player may buy at the server, the same way.
int goodsCap(const World& w, int server);
/// Why the player may not buy something of `tier` here: "Friendly standing
/// with Iron-Nodes", "a tier 3 port"; empty when nothing stands in the way.
std::string unlockNeed(const World& w, int server, int tier, bool goods);
/// Job pay at the server for the player (1 where standing does nothing).
float jobPayFactor(const World& w, int server);
/// What a contract pays `a` before its skills: the posted reward, times the
/// standing factor of the issuer for the player.
int jobPay(const World& w, const Agent& a, const Contract& c);
/// The share taken off patching at the server for the player, 0..0.2.
float patchDiscount(const World& w, int server);

namespace detail {
/// Sets every faction's standing for a new campaign (or an older save).
void initStanding(World& w);
/// Moves the player's standing with `f` by `delta`, within -100..100. A new
/// tier goes to the NetFeed with what it changes.
void shiftStanding(World& w, Faction f, int delta);
/// The same for the faction behind a server (nothing at darknet relays).
void shiftStandingAt(World& w, int server, int delta);
} // namespace detail

} // namespace cr
