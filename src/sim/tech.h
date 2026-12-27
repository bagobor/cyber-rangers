#pragma once

// Tech tiers and how hubs develop.
//
// Every server runs at tier 1, 2 or 3, near its faction's own level
// (fitting.h, techTier). On a hub the tier shapes the market and the shop:
//
//   tier 1   makes the plain goods (bandwidth, firmware) and wants the
//            advanced ones (blueprints, compute)
//   tier 2   the faction's own profile, unchanged
//   tier 3   makes the advanced goods and wants the plain ones
//
// and the shop sells marks up to the tier.
//
// Development: a hub always works on one project from the development tree
// (projectSpec). A project needs two goods. Each cycle the hub feeds it from
// its stock of them, more the fuller the stock, so a project's goods are what
// the hub wants most and pays well for. Whoever sells them there (the
// player, AI traders chasing the price) speeds it up; infection over 30%
// stalls the work. A finished project raises the
// tier or specialises the market (it makes more of one good); then the hub
// picks its next project for its tier. Hunger builds each cycle a project
// gets nothing (a core: under kCoreUpkeep units) and ebbs when it is fed; at
// kStarveCycles the hub loses half its progress, and a core drops to tier 2.
// Whoever supplied a quarter of a finished project's goods (the player or an
// AI Ranger, counted by buildBase) gets a bonus for that share and a project
// to their name. AI Rangers plan trades
// with projectAppeal(): a project's goods count above the posted price.
//
// The player keeps a price log: standing in a subnet notes what each market
// there asks and pays, so the map can show prices from the last visit.

#include "sim/world.h"

namespace cr {

constexpr int kStarveCycles = 12;	///< cycles a project can go hungry before the hub slips back
constexpr int kProjectFeed = 4;		///< most units of each needed good a project takes a cycle
constexpr int kFullStore = 48 * kMarketDepth;		///< stock of a needed good at which the project takes kProjectFeed a cycle
constexpr int kCoreUpkeep = 3;		///< units a cycle a tier-3 core's project must get, or it goes hungry
constexpr int kBuildBonus = 6;		///< credits for each unit of a project's goal a builder's share stands for

/// How advanced a good is, 1..3: which tier makes it best.
int goodTech(Good g);
const char* tierTitle(int tier);	///< "outpost", "town", "core"

struct ProjectSpec {
	const char* name;
	int tier;				///< the tier that takes it on
	Good needs[2];
	int goal;				///< units of the needed goods it takes
	int tierChange;			///< +1: the hub moves up a tier when it is done
	Good boost;				///< otherwise the hub makes more of this good
	const char* blurb;
};
int projectCount();
const ProjectSpec& projectSpec(int index);
/// Whether the server's current project needs `g`.
bool projectNeeds(const Server& s, Good g);
/// The goods the server's current project asks traders for, in the project's
/// order: one it makes itself feeds the work from its own stock, and no sale
/// of it counts toward the project.
std::vector<Good> projectWants(const Server& s);

/// +1 the server makes the good, -1 it wants it (its own consumption or its
/// project), 0 neither.
int marketTrend(const Server& s, Good g);
/// What an AI Ranger reckons a unit sold to the server is worth against its
/// posted price: above 1 for goods its project needs (traders and Rangers of
/// the hub's faction most), else 1, and 1 while the work stalls (infection)
/// or the store already holds kFullStore.
float projectAppeal(const World& w, const Agent& a, int server, Good g);
/// Who has supplied the current project, the player first: agent and units, most first.
std::vector<Feeder> builders(const World& w, int server);
/// What builders' shares are counted against: the project's goal, or all the
/// units sold to it when that is more. A builder with a quarter of it earns
/// kBuildBonus for each unit of the goal its share stands for.
int buildBase(const World& w, int server);
/// Cycles since the player last saw the server's prices, -1 for never.
int pricesAge(const World& w, int server);

namespace detail {
/// Gives every server its tier and every hub its first project, from random
/// streams of their own. With `shapeMarkets` (a new network) it also bends
/// the hubs' flows and restocks their shops for the tier; an older save gets
/// tiers and projects with its markets as they were.
void assignTech(World& w, bool shapeMarkets);
/// Multiplies every market's stock and price level by kMarketDepth: a new network, and
/// a save from before version 19.
void deepenMarkets(World& w);
/// Gives each hub of a new network a good to sell next door: a hub whose goods the hubs one
/// jump away all make takes up another that none of them does.
void addSpecialties(World& w);
/// Once a cycle: hubs feed their projects, finish them, starve, change tier.
void develop(World& w);
/// `a` sold `qty` of `g` at the server: counts toward the project it needs.
void noteSale(World& w, Agent& a, int server, Good g, int qty);
/// The player stands in `subnet`: note what its markets ask and pay.
void notePrices(World& w, int subnet);
} // namespace detail

} // namespace cr
