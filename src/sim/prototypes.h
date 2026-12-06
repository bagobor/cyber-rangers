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
};
const BlueprintSpec& blueprintSpec(Blueprint b);
bool knows(const Agent& a, Blueprint b);

/// Whether the rig, docked at an R&D Sandbox, can research the blueprint now.
bool canResearch(const World& w, int agent, Blueprint b, std::string* why = nullptr);
bool researchBlueprint(World& w, int agent, Blueprint b, std::string* why = nullptr);

/// What the prototype bay builds for this rig: one item per known blueprint
/// (every module kind for the module blueprint), at Mk IV.
std::vector<ShopItem> prototypeBay(const Agent& a);
/// What the rig pays: the shop price, the old chassis or core counted in as at a hub.
int prototypePrice(const Agent& a, const ShopItem& item);
/// Builds and fits item `index` of prototypeBay(), docked at an R&D Sandbox.
bool buyPrototype(World& w, int agent, int index, std::string* why = nullptr);

} // namespace cr
