#pragma once

// Lost packets: data blocks adrift in a subnet, left by crashed transfers and
// deleted rigs. A rig in the subnet (not docked) can recover them, a few units
// a cycle, into its hold as raw salvage:
//
//   Header scrap      junk routing headers; hubs take them for a little
//   Orphan keys       crypto keys nobody holds any more; exchanges pay best
//   Firmware shards   broken update images; R&D Sandboxes pay for them or
//                     analyse 10 of them into a research point
//   Ghost frames      half-erased mind frames; the darknet and R&D pay well,
//                     and R&D analyses 3 of them into a research point
//
// Fields: some subnets hold a lasting field from the start (more ghost frames
// near the Deep Subnet). Deleting a swarm or a black-hat leaves debris for
// kDebrisCycles; now and then a fresh drift shows up somewhere. Every random
// choice here comes from its own stream (seed, cycle, subnet), so World::rng
// and the rest of the network play as they did before salvage existed.

#include "sim/world.h"

#include <string>

namespace cr {

constexpr int kDebrisCycles = 40;		///< how long debris and drifts stay
constexpr int kShardsPerPoint = 10;	///< firmware shards analysed into one research point
constexpr int kGhostsPerPoint = 3;		///< ghost frames analysed into one research point
constexpr int kAnalyseCredits = 40;		///< an R&D Sandbox pays this per research point

const char* salvageName(Salvage s);
int salvageBasePrice(Salvage s);

/// The field in a subnet, or null.
const PacketField* fieldIn(const World& w, int subnet);
PacketField* fieldIn(World& w, int subnet);
/// Units a rig recovers a cycle: 4, plus 2 (Mk I) to 5 (Mk III) with a Data Siphon.
int recoveryRate(const Agent& a);
/// What a field's packets are worth at base prices.
int fieldValue(const PacketField& f);
/// What a rig would pull out of a field if it stayed: the packets its free hold and the
/// field's remaining cycles allow, the cycles that takes, and about what those packets are
/// worth (the field's worth in proportion: the draw decides the kinds). `after` is the cycles
/// the rig needs to get there; a field that disperses loses them.
struct RecoveryPlan {
	int units = 0;
	int cycles = 0;
	int worth = 0;
};
RecoveryPlan recoveryPlan(const Agent& a, const PacketField& f, int after = 0);
/// Whether the agent can start recovering here now.
bool canRecover(const World& w, int agent, std::string* why = nullptr);
/// Whether the agent is docked and leaving the dock is all it takes to recover here.
/// For a docked agent that still could not, `why` names what else stands in the way.
bool recoverNeedsUndock(const World& w, int agent, std::string* why = nullptr);
/// Starts or stops recovery; the work happens in endTurn.
bool toggleRecover(World& w, int agent, std::string* why = nullptr);

/// What the docked server pays a unit, 0 when it does not buy this salvage.
int salvagePrice(const Server& s, Salvage k);
int salvagePriceFor(const Agent& a, const Server& s, Salvage k);
/// The kind of server that pays most for a salvage.
ServerKind bestBuyer(Salvage k);
/// Whether the server buys any salvage at all.
bool salvageBought(const Server& s);
/// What selling up to `qty` units here would move; nothing when the server does not buy it.
Quote quoteSalvage(const World& w, int agent, Salvage k, int qty);
/// A line of lore for the market's open row.
const char* salvageBlurb(Salvage k);
bool sellSalvage(World& w, int agent, Salvage k, int qty, std::string* why = nullptr);

/// Research points the agent's salvage would give at an R&D Sandbox.
int analysablePoints(const Agent& a);
/// At an R&D Sandbox: firmware shards and ghost frames turn into research.
bool analyseSalvage(World& w, int agent, std::string* why = nullptr);

namespace detail {
/// The starting fields (generate).
void seedPackets(World& w);
/// A swarm or a black-hat deleted in `subnet` leaves debris.
void dropDebris(World& w, int subnet, const Agent& victim);
/// Once a cycle: recovering rigs pull units in, fields decay, drifts appear.
void updatePackets(World& w);
/// How near a subnet lies to the Deep Subnet: 1 next to it, 0 the farthest away or cut off.
float nearDeep(const World& w, int subnet);
/// The mix of salvage a new field in this subnet holds, as weights.
std::array<float, kSalvage> salvageMix(const World& w, int subnet);
/// A kind of salvage drawn by weight.
int pickSalvage(Rng& r, const std::array<float, kSalvage>& weights);
} // namespace detail

} // namespace cr
