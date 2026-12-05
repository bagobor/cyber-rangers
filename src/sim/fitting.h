#pragma once

// Rig fitting: chassis, attack suites in three marks, core modules and
// Zero-Day Relics; the shops at hubs and darknet relays; the Cyber-Clinic.
//
// A chassis sets hull, cargo, weapon mounts, module slots, speed, evasion
// and the base firewall. Modules and relics add to that (refit() in
// world.h works it out). Wear weakens weapons and modules alike, and a
// clinic purges the corruption a rig picks up fighting Purgers.

#include "sim/world.h"

#include <string>

namespace cr {

// ---------------------------------------------------------------------------
// the catalogue
// ---------------------------------------------------------------------------

struct ChassisSpec {
	const char* name;
	int hull;
	int capacity;
	int mounts;			///< attack suites it carries
	int slots;			///< core modules it carries
	float speed;		///< battle units per round
	float evasion;
	int firewall;		///< firewall armour before any generator
	int price;
	int tier;			///< tech level a hub needs to sell it
	Faction maker;		///< None: every hub sells it
	const char* blurb;
};
constexpr int kChassisCount = 6;
const ChassisSpec& chassisSpec(int chassis);
/// The chassis every rig starts on.
constexpr int kPathfinder = 1;

const char* tierName(int tier);				///< "Mk I"
const char* moduleName(ModuleKind k);
/// What a module of this mark does, in a few words.
std::string moduleEffect(ModuleKind k, int tier);
const char* relicName(Relic r);
const char* relicEffect(Relic r);

int weaponPrice(Weapon w, int tier);
int modulePrice(ModuleKind k, int tier);
int relicPrice(Relic r);

/// A mount's damage and accuracy with its mark and wear.
int weaponDamage(const Mount& m);
float weaponAccuracy(const Mount& m);
/// A module's strength: its mark, less its wear (0 when broken).
float moduleStrength(const Module& m);
/// The strength of the best module of a kind on the rig (0 if none).
float moduleStrength(const Agent& a, ModuleKind k);
bool hasRelic(const Agent& a, Relic r);

/// What a rig's fitting adds in a battle.
struct RigBonus {
	float accuracy = 0.f;		///< added to every hit chance
	float damage = 1.f;			///< multiplies every hit
	int patchPerRound = 0;		///< hull the Auto-Patcher restores each round
	bool firewallSnap = false;	///< refills the firewall once when it hits zero
	int salvage = 0;			///< credits the Data-Siphon pulls from each kill
	float relicChance = 0.f;	///< per kill
};
RigBonus rigBonus(const Agent& a);

/// Faction tech level, 1..3: the best mark its hubs sell.
int techTier(Faction f);

// ---------------------------------------------------------------------------
// shops
// ---------------------------------------------------------------------------

/// Fills a hub's or darknet relay's shop for the faction that owns it.
void stockShop(Rng& rng, Server& s, Faction owner);
/// What `rig` pays for item `index` of `server`'s shop: 15% off at its own
/// faction's servers, and a chassis counts the old one in at 60%.
int shopPrice(const World& w, const Agent& rig, int server, int index);
/// Buys item `index` of the shop where the rig is docked. Weapons and
/// modules need a free mount or slot; a chassis must carry what is fitted.
bool buyItem(World& w, int agent, int index, std::string* why = nullptr);
/// What a fitted weapon, module or relic sells for (half its price, less wear).
int sellValue(const Agent& a, ShopItem::Kind kind, int index);
/// Sells a fitted item at a hub or relay (relics only at darknet relays).
bool sellFitted(World& w, int agent, ShopItem::Kind kind, int index, std::string* why = nullptr);

// ---------------------------------------------------------------------------
// the Cyber-Clinic (dock there first)
// ---------------------------------------------------------------------------

int purgeCost(const Agent& a);
bool purgeCorruption(World& w, int agent, std::string* why = nullptr);
constexpr int kStimPrice = 300;
constexpr int kStimCycles = 12;
/// +15% damage and +0.5 speed in battles for kStimCycles cycles.
bool buyStim(World& w, int agent, std::string* why = nullptr);
constexpr int kRecompilePrice = 2500;
/// The faction a clinic would recompile the rig's OS into (its subnet's owner).
Faction recompileTarget(const World& w, int agent);
bool recompileOS(World& w, int agent, std::string* why = nullptr);

} // namespace cr
