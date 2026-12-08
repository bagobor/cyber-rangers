#pragma once

// Rig fitting: chassis, attack suites in three marks, core modules and
// Zero-Day Relics; the shops at hubs and darknet relays; the Cyber-Clinic.
//
// A chassis sets hull, cargo, weapon mounts, module slots, speed, evasion
// and the largest energy core its bay takes. The energy core powers the
// rest: its mark sets the base firewall and how much energy it charges each
// round, and every shot draws energy, so a small core in a big rig cannot
// keep all its guns firing. Modules and relics add to that (refit() works
// it out). Wear weakens weapons and modules alike, and a clinic purges the
// corruption a rig picks up fighting Purgers.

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
	float turn;			///< how far it turns its nose in a round at full speed, radians (battle.h, steer())
	int core;			///< the largest energy core (mark 1..4) its bay takes
	int price;
	int tier;			///< tech level a hub needs to sell it
	Faction maker;		///< None: every hub sells it
	const char* blurb;
};
constexpr int kChassisCount = 7;
/// The highest mark: Mk IV comes only from the prototype lab (prototypes.h);
/// shops sell up to Mk III.
constexpr int kTopMark = 4;
/// The prototype chassis (tier 4).
constexpr int kLeviathan = 6;
const ChassisSpec& chassisSpec(int chassis);
/// The chassis every rig starts on.
constexpr int kCourier = 0;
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

/// An energy core, by mark. In a battle the rig's energy store starts full,
/// gains `output` each round and holds `store`; a shot fires only when the
/// store has its weapon's energy (WeaponSpec::energy).
struct CoreSpec {
	int output;			///< energy charged each round
	int store;			///< the most it holds
	int firewall;		///< the firewall it powers, before any Firewall Generator
};
const CoreSpec& coreSpec(int mark);
int corePrice(int mark);
/// What a core of this mark does, in a few words.
std::string coreEffect(int mark);
/// Energy one shot takes: the weapon's own, and one more a mark above Mk I.
int weaponEnergy(const Mount& m);
/// What the working core modules take off the core's output each round: half a
/// point a mark above Mk I, rounded down over the rig.
int moduleDraw(const Agent& a);
/// Energy the rig draws a round: its modules, and its armed, working weapons
/// when each fires as often as its reload lets it.
float energyDemand(const Agent& a);
/// The share of that rate of fire the core keeps up once the modules are fed,
/// 0..1 (1 without weapons or a core).
float fireRate(const Agent& a);

/// A mount's damage and accuracy with its mark and wear.
int weaponDamage(const Mount& m);
float weaponAccuracy(const Mount& m);
/// A module's strength: its mark, less its wear (0 when broken).
float moduleStrength(const Module& m);
/// The strength of the best module of a kind on the rig (0 if none).
float moduleStrength(const Agent& a, ModuleKind k);
bool hasRelic(const Agent& a, Relic r);

/// Corruption wears down every ship system, in steps: under 10% nothing,
/// from 10% 1%, from 20% 4%, from 30% 8%, then 2% more for every 5% past 30
/// (36% at full corruption). Returns that share, 0..1.
float corruptionPenalty(float corruption);
/// The corruption level, in whole percent, where the next step starts (101 past the last).
int nextCorruptionStep(float corruption);
/// 1 less the rig's corruption penalty: weapons damage, targeting (hit
/// chance), firewall, engines (speed), evasion, the energy core's output and
/// the Auto-Patcher all work at this share. Hull and hold do not shrink.
float systemsFactor(const Agent& a);

/// What a rig's fitting adds in a battle.
struct RigBonus {
	float accuracy = 0.f;		///< added to every hit chance
	float targeting = 1.f;		///< multiplies every hit chance (corruption)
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
/// How advanced an item is for faction standing (standing.h): a chassis's
/// tech tier, a weapon's, module's or core's mark; relics count as 1.
int shopItemTier(const ShopItem& item);
/// What `rig` pays for item `index` of `server`'s shop: 15% off at its own
/// faction's servers, and a chassis counts the old one in at 60%.
int shopPrice(const World& w, const Agent& rig, int server, int index);
/// Buys item `index` of the shop where the rig is docked. Weapons and
/// modules need a free mount or slot; a chassis must carry what is fitted.
bool buyItem(World& w, int agent, int index, std::string* why = nullptr);
/// Pays `price` and fits the item: a free mount or slot for weapons and
/// modules, a core the chassis's bay takes, a chassis that carries what is
/// fitted. Shops and the prototype bay (prototypes.h) both use it.
bool fitItem(Agent& a, const ShopItem& item, int price, std::string* why = nullptr);
/// What a fitted weapon, module or relic sells for (half its price, less wear).
int sellValue(const Agent& a, ShopItem::Kind kind, int index);
/// What the rig is worth at list price: chassis, energy core, attack suites and core
/// modules, new. Relics count for nothing here: they never wear or need a patch.
int rigValue(const Agent& a);
/// The starting rig's worth (a Pathfinder, a Mk I core, three Mk I suites, a Mk I Firewall Generator).
constexpr int kStartRigValue = 8500;
/// How patching scales with the rig: rigValue over kStartRigValue, so a rig worth ten
/// times the starting one pays ten times as much for every hull point and every worn part.
float repairScale(const Agent& a);
/// How far the rig turns its nose in a full-speed round of a battle, radians: its hull
/// type's turn, 10% more a mark of Router (the engines, which add speed too), 10% more
/// on stims, all of it times systemsFactor(). A Purger: its strain's; a black-hat 1.6.
float turnRate(const Agent& a);
/// Sells a fitted item at a hub or relay (relics only at darknet relays).
bool sellFitted(World& w, int agent, ShopItem::Kind kind, int index, std::string* why = nullptr);

/// A fitted weapon, module or relic that a swap sells on the way to buying.
struct Fitted {
	ShopItem::Kind kind = ShopItem::Kind::Weapon;
	int index = 0;
};
/// What buying item `index` of the docked shop would do, after selling `giveUp`.
struct Trade {
	Agent after;		///< the rig with the item fitted (as now if it does not fit)
	int cost = 0;		///< the price less what the given up parts fetch; below 0 it pays you
	bool fits = false;	///< the rig can take the item, money aside
	bool ok = false;	///< fits, is unlocked and is paid for
	std::string why;	///< when not ok
};
Trade tradeItem(const World& w, int agent, int index, const std::vector<Fitted>& giveUp);
/// Sells `giveUp` and buys the item in one step; changes nothing unless all of it works.
bool swapItem(World& w, int agent, int index, const std::vector<Fitted>& giveUp, std::string* why = nullptr);
/// Damage the rig's suites land on an average round: damage times the chance to hit,
/// spread over each suite's reload, cut when the core cannot feed them all. Range and
/// firing arc are left out.
float firepower(const Agent& a);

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
