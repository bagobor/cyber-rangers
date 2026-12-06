#pragma once

// The prototype lab: R&D Sandboxes turn carrier cores (from Carrier rifts,
// rift.h) into blueprints for gear no hub makes.
//
//   Blueprints   each costs carrier cores and credits, once per campaign:
//                Mk IV laser-icebreakers, fragmentation packets and
//                logic-bombs, the Mk IV energy core, Mk IV core modules
//                (all five kinds), and the Leviathan chassis, which needs the
//                Mk IV core first.
//   The bay      any R&D Sandbox then builds what the blueprints cover, at
//                the shops' prices for the mark. Hubs keep selling up to Mk
//                III; faction standing does not gate the bay.
//
// Carrier cores ride in the rig without taking hold space, and a crash loses
// them with the hold, as it does code fragments.

#include "sim/world.h"

#include <string>
#include <vector>

namespace cr {

enum class Blueprint : uint8_t { Icebreaker, FragPacket, LogicBomb, Core, Modules, Leviathan };
constexpr int kBlueprints = 6;

struct BlueprintSpec {
	const char* name;
	const char* blurb;
	int cores;			///< carrier cores it takes
	int credits;
	int needs;			///< a Blueprint researched first, or -1
	int cycles;			///< how long the lab works on it
};
const BlueprintSpec& blueprintSpec(Blueprint b);
bool knows(const Agent& a, Blueprint b);

/// Whether the rig, docked at an R&D Sandbox, can start researching the blueprint now.
bool canResearch(const World& w, int agent, Blueprint b, std::string* why = nullptr);
/// Pays for the blueprint and puts the lab on it; it is known blueprintSpec().cycles later.
bool researchBlueprint(World& w, int agent, Blueprint b, std::string* why = nullptr);

// Quarantine scrubbing: five tiers, researched in order. Where the player's rig
// helps scrub a subnet, the whole subnet scrubs faster by scrubBonus().
constexpr int kScrubTiers = 5;
/// Faster scrubbing at a tier: 0 (none), 5%, 10%, 25%, 50%, 80%.
float scrubBonus(int tier);
/// What tier `tier` (1..kScrubTiers) costs, and how long the lab takes.
int scrubPrice(int tier);
int scrubCycles(int tier);
bool canResearchScrub(const World& w, int agent, std::string* why = nullptr);
/// Pays for the next scrubbing tier and puts the lab on it.
bool researchScrub(World& w, int agent, std::string* why = nullptr);

// The lab works on one project at a time, a cycle of work each turn. A boost
// costs half the project's credit price and adds 10% to the pace; boosts stack.
constexpr int kScrubProject = kBlueprints;	///< Agent::labProject for the next scrubbing tier
constexpr float kBoostPace = 0.1f;
constexpr float kBoostShare = 0.5f;			///< of the project's credit price
std::string labProjectName(const Agent& a);
int labCredits(const Agent& a);				///< what the current project cost in credits
int labCycles(const Agent& a);				///< its length in cycles of work
float labPace(const Agent& a);				///< cycles of work a turn: 1 + 10% a boost
int labCyclesLeft(const Agent& a);			///< turns until it is done, at the current pace
int boostPrice(const Agent& a);
bool canBoostLab(const World& w, int agent, std::string* why = nullptr);
bool boostLab(World& w, int agent, std::string* why = nullptr);
/// A turn of lab work for every rig with a project; finished ones take effect.
void advanceLab(World& w);

/// What the prototype bay builds for this rig: one item per known blueprint
/// (every module kind for the module blueprint), at Mk IV.
std::vector<ShopItem> prototypeBay(const Agent& a);
/// What the rig pays: the shop price, the old chassis or core counted in as at a hub.
int prototypePrice(const Agent& a, const ShopItem& item);
/// Builds and fits item `index` of prototypeBay(), docked at an R&D Sandbox.
bool buyPrototype(World& w, int agent, int index, std::string* why = nullptr);

} // namespace cr
