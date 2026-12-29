#pragma once

// The simulated Hypernet: subnets joined by jump links, servers with markets,
// and every agent (the player, AI Rangers, Purger swarms, black-hat pirates).
// No GPU and no UI. A World is deterministic: the same seed and the same
// orders give the same game.

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cr {

// ---------------------------------------------------------------------------
// random numbers
// ---------------------------------------------------------------------------

/// splitmix64: small, fast and the same on every platform.
class Rng {
public:
	explicit Rng(uint64_t seed = 1) : m_state(seed) {}
	/// The whole state, for save games (save.h).
	uint64_t state() const { return m_state; }
	void setState(uint64_t s) { m_state = s; }
	uint64_t next()
	{
		uint64_t z = (m_state += 0x9E3779B97F4A7C15ull);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return z ^ (z >> 31);
	}
	/// [0, 1)
	float uniform() { return float(next() >> 40) / float(1ull << 24); }
	float range(float lo, float hi) { return lo + (hi - lo) * uniform(); }
	/// [0, n)
	int below(int n) { return n <= 0 ? 0 : int(next() % uint64_t(n)); }
	bool chance(float p) { return uniform() < p; }

private:
	uint64_t m_state;
};

// ---------------------------------------------------------------------------
// static data
// ---------------------------------------------------------------------------

enum class Faction : uint8_t { IronNodes, ProxyGuild, StandardOS, NeuralWeavers, CoreArchitects, None };
constexpr int kFactions = 5;
const char* factionName(Faction f);

enum class ServerKind : uint8_t { Hub, RangerNode, RnD, Exchange, Clinic, Darknet };
constexpr int kServerKinds = 6;
const char* serverKindName(ServerKind k);

enum class Good : uint8_t { Bandwidth, MedAlgos, Blueprints, LuxurySims, Compute, Firmware, ZeroDays, NeuralStims };
constexpr int kGoods = 8;
const char* goodName(Good g);
const char* goodBlurb(Good g);	///< a line of lore, short enough for the market
int goodBasePrice(Good g);
bool goodContraband(Good g);

using GoodArray = std::array<int, kGoods>;

/// Attack suites. Purger spikes are the swarms' own and never fitted to a rig.
enum class Weapon : uint8_t { Icebreaker, FragPacket, LogicBomb, PurgeSpike, PurgeLance, HexSpike, PurgeMissile, PurgeShell };
constexpr int kWeapons = 8;

/// The kinds of Purger swarm (strain.h).
enum class Strain : uint8_t { Swarm, Leech, Husk, Lancer, Hex, Brood, Cruiser, Bombarder };
constexpr int kStrains = 8;

struct WeaponSpec {
	const char* name;
	float range;		///< battle units
	int damage;
	float accuracy;		///< hit chance at point-blank range
	bool homing;		///< no accuracy lost with range
	float splash;		///< radius: hostiles near the target take half damage
	int reload;			///< rounds it rests after a shot
	float wearPerShot;
	int energy;			///< drawn from the rig's energy store for each shot (fitting.h, energy cores)
	float minRange;		///< it cannot fire at anything closer (a lobbed purge shell)
	float arc;			///< how far off the nose it can fire, either way, radians (3.1416: all round)
	float pace = 1.f;	///< shots per `reload + 1` rounds, times this (the missile salvo: 1.35)
	float perMark = 0.3f;	///< damage each mark past the first adds, as a share of `damage` (special Purger guns: less)
};
/// A WeaponSpec::arc that fires in every direction.
constexpr float kAllRound = 3.1416f;
const WeaponSpec& weaponSpec(Weapon w);
/// Rounds from one shot to the next, on average (a fraction when `pace` is not 1).
inline float shotInterval(const WeaponSpec& s) { return float(s.reload + 1) / s.pace; }

/// A weapon on a rig. Wear lowers accuracy and damage; at 1 the mount is broken.
struct Mount {
	Weapon weapon = Weapon::Icebreaker;
	int tier = 1;		///< Mk I .. Mk III
	float wear = 0.f;
	bool armed = true;	///< the player can switch a mount off to spare it
	bool broken() const { return wear >= 1.f; }
};

/// Core modules (fitting.h has what each does).
enum class ModuleKind : uint8_t { Router, FirewallGen, AutoPatcher, DataSiphon, PingRadar };
constexpr int kModuleKinds = 5;

struct Module {
	ModuleKind kind = ModuleKind::FirewallGen;
	int tier = 1;
	float wear = 0.f;	///< weakens the module; at 1 it does nothing
	bool broken() const { return wear >= 1.f; }
};

/// Zero-Day Relics: rare, found not bought (fitting.h).
enum class Relic : uint8_t { JumpLattice, PayloadAmp, FirewallSnap, GhostHandshake };
constexpr int kRelics = 4;
constexpr int kRelicSlots = 4;

/// Ranger skills (skills.h): experience buys a point a level, up to kMaxSkill in each.
enum class Skill : uint8_t { Targeting, Evasion, Systems, MarketOps, Social, Botnet };
constexpr int kSkills = 6;
/// Where experience came from: the largest share names the Ranger's specialization.
enum class XpSource : uint8_t { Combat, Trade, Contracts, Darknet, Rifts, War };
constexpr int kXpSources = 6;

/// Tokens traded at Crypto-Exchanges (finance.h): MeshBond follows the war,
/// HypeCoin follows nothing at all, Q-Futures pay off as subnets fall.
enum class Token : uint8_t { MeshBond, HypeCoin, QFutures };
constexpr int kTokens = 3;

/// Something a server sells: a chassis (id = chassis index), a weapon, a
/// module, a relic or an energy core (id 0, its mark in `tier`).
struct ShopItem {
	enum class Kind : uint8_t { Chassis, Weapon, Module, Relic, Core };
	Kind kind = Kind::Weapon;
	int id = 0;			///< chassis index, Weapon, ModuleKind, Relic, or 0 for a core
	int tier = 1;
	int price = 0;		///< before the faction discount
};

/// Server-admin and black-hat jobs (contracts.h).
enum class ContractKind : uint8_t { Delivery, Smuggle, Bounty, Quest };

struct Contract {
	int id = 0;
	ContractKind kind = ContractKind::Delivery;
	int issuer = -1;		///< the server that posted it
	int target = -1;		///< Delivery, Smuggle: the server to dock at; Bounty: the subnet, or -1 for anywhere
	int amount = 0;			///< sealed units to carry, or swarms to delete
	int reward = 0;
	int deadline = 0;		///< the last cycle it can be done in
	std::string quest;		///< Quest: the console quest's id (quest.h)
	int holder = -1;		///< the agent who took it; -1 while it is on offer
	int progress = 0;		///< Bounty: swarms deleted so far
};

/// What the network needs to know of a console quest to post it (quest.h has the rest).
struct QuestOffer {
	std::string id;
	std::string title;
	std::string blurb;
	ServerKind where = ServerKind::Hub;
	int reward = 0;
};

/// Raw salvage recovered from lost packets (salvage.h).
enum class Salvage : uint8_t { HeaderScrap, OrphanKeys, FirmwareShards, GhostFrames };
constexpr int kSalvage = 4;
using SalvageArray = std::array<int, kSalvage>;

/// Lost packets adrift in a subnet, waiting to be recovered (salvage.h).
struct PacketField {
	int subnet = -1;
	SalvageArray units{};	///< what is left of each salvage
	int cycles = -1;		///< cycles until it disperses; -1 = it lasts
	int total() const { return units[0] + units[1] + units[2] + units[3]; }
};

/// What waits inside a rift (rift.h): rogue daemons and a cache, or a Carrier
/// daemon whose bay holds carrier cores for the R&D Sandboxes' prototype lab.
enum class RiftKind : uint8_t { Standard, Carrier };
constexpr int kRiftKinds = 2;

/// A Zero-Day Rift open in a subnet (rift.h).
struct Rift {
	int subnet = -1;
	int grade = 0;			///< 0..8, F..SSS (rift.h): tougher daemons, better caches
	int cyclesLeft = 8;		///< it collapses when this runs out
	RiftKind kind = RiftKind::Standard;
};

// ---------------------------------------------------------------------------
// the network
// ---------------------------------------------------------------------------

struct Agent;

/// Units an agent sold a hub toward its current project (tech.h).
struct Feeder {
	int agent = -1;
	int units = 0;
};

struct Server {
	std::string name;
	ServerKind kind = ServerKind::Hub;
	int subnet = -1;
	GoodArray stock{};
	/// Per turn: positive produces, negative consumes.
	std::array<float, kGoods> flow{};
	/// Fractional part of the flow carried to the next turn.
	std::array<float, kGoods> carry{};
	/// The stock at which a good sells at its base price.
	GoodArray equilibrium{};
	bool trades = true;	///< has a market
	int tech = 2;		///< tech tier 1..3 (tech.h): what the market makes and wants, how far the shop goes
	/// A hub's development (tech.h): its project in the tree (-1 none), units
	/// fed into it, cycles it has gone hungry, and the player's share.
	int project = -1;
	int progress = 0;
	int starved = 0;
	int playerFed = 0;
	std::vector<Feeder> feeders;	///< AI Rangers' shares of the project
	std::vector<ShopItem> shop;	///< hubs and darknet relays; restocked now and then
	/// Ranger Nodes: Rangers for hire as wingmen (wing.h), id -1 until hired.
	std::vector<Agent> recruits;
	/// The player's price log (tech.h): what the market asked and paid when
	/// the player last stood in its subnet. seenAt = -1: never seen.
	int seenAt = -1;
	GoodArray seenBuy{}, seenSell{};
};

struct Subnet {
	std::string name;
	glm::vec2 pos{ 0.f };	///< map units
	Faction owner = Faction::None;
	std::vector<int> links;
	std::vector<int> servers;
	float infection = 0.f;	///< 0 clean .. 1 quarantined
	bool quarantined = false;
	bool deep = false;		///< the Deep Subnet the Purgers come from
	int fleet = 0;			///< Coalition security strength stationed here
	int patched = 0;		///< cycles left in which infection cannot rise here (after a liberation)
	int heldFor = 0;		///< cycles its Purgers have held it with no Coalition rig or daemon there (strain.h)
	int dug = 0;			///< marks its swarms have dug in, 0..kDigMax (strain.h)
	int flownAt = -1;		///< the cycle the player last flew a sortie here (sortie.h); -1: never
};

/// A Purger offensive (offensive.h): swarms mass in a fallen subnet, then strike a clean neighbour.
struct Offensive {
	int from = -1;			///< the fallen subnet (or the Deep Subnet) it musters in
	int target = -1;		///< the clean subnet it strikes
	int strikeAt = 0;		///< the cycle the host jumps
	int size = 0;			///< swarms it means to send
	bool launched = false;
	std::vector<int> host;	///< the swarms it sent, once launched
};

// ---------------------------------------------------------------------------
// agents
// ---------------------------------------------------------------------------

/// Wingman: a Ranger the player hired (wing.h); it flies and fights with the player.
enum class AgentKind : uint8_t { Player, Ranger, Purger, Pirate, Wingman };

struct Agent {
	int id = -1;
	std::string name;
	AgentKind kind = AgentKind::Ranger;
	Faction faction = Faction::StandardOS;
	bool alive = true;

	int subnet = -1;			///< where it is, or where it left from while travelling
	int destination = -1;		///< travelling to this subnet; -1 = here
	int travelTotal = 0;		///< turns the jump takes
	int travelLeft = 0;			///< turns until arrival
	int docked = -1;			///< server index while docked
	/// The player's plotted route: the subnets still to jump to after the
	/// current jump, in order (orderRoute). Empty without one.
	std::vector<int> route;

	int hull = 100, maxHull = 100;
	int attack = 10;			///< strength in fights the player does not join
	/// The rig: chassis index (fitting.h), or -1 for swarms and black-hats,
	/// whose stats are set directly. For a rig, refit() derives maxHull,
	/// capacity, maxFirewall, speed and evasion from the fitting.
	int chassis = -1;
	std::vector<Mount> mounts;	///< attack suites, for battles
	std::vector<Module> modules;
	std::vector<Relic> relics;
	/// The energy core's mark, 1..3 (fitting.h): it powers the firewall and
	/// charges the energy every shot draws. 0: no core (swarms, black-hats).
	int core = 0;
	int maxFirewall = 0;		///< absorbs damage first; full at the start of a battle
	float speed = 3.f;			///< battle units per round
	float evasion = 0.f;		///< taken off every hit chance against it
	float corruption = 0.f;		///< Purger code in the rig, 0..1: wears every system down in steps (corruptionPenalty); a clinic purges it
	int stimCycles = 0;			///< a clinic's combat stim still works this many cycles
	int credits = 0;
	GoodArray cargo{};
	int sealed = 0;				///< hold taken by contract packages, which cannot be sold
	int capacity = 40;
	/// What the cargo of each good cost, to count trade profit.
	GoodArray costBasis{};

	// AI
	float aggression = 0.5f;	///< 0 trader .. 1 Purger hunter
	int goalServer = -1;		///< AI trader: where it means to sell

	// record
	int kills = 0;
	int liberations = 0;
	int tradeProfit = 0;
	int contractsDone = 0;
	int questsWon = 0;
	int riftsCleared = 0;
	int fragments = 0;			///< Purger code fragments in the hold (no hold space)
	int cores = 0;				///< carrier cores from Carrier rifts, for the prototype lab (prototypes.h; no hold space)
	uint32_t blueprints = 0;	///< prototype blueprints researched, one bit each (prototypes.h)
	int scrubTier = 0;			///< quarantine scrubbing researched, 0..kScrubTiers (prototypes.h)
	int labProject = -1;		///< what the R&D lab works on for it: a Blueprint, kScrubProject, or -1
	float labDone = 0.f;		///< cycles of work done on labProject
	int labBoosts = 0;			///< boosts bought for labProject: each adds 10% to the pace
	Strain strain = Strain::Swarm;	///< a Purger's kind (strain.h)
	int fragmentsDelivered = 0;	///< to R&D Sandbox Servers
	int projectsBuilt = 0;		///< hub projects it supplied a quarter of (tech.h)
	bool handshake = false;		///< carries the compiled handshake protocol (endgame.h)
	int xp = 0;					///< experience (skills.h)
	std::array<int, kSkills> skills{};			///< points spent in each skill
	std::array<int, kXpSources> xpFrom{};		///< experience by where it came from
	int retreats = 0;
	int downTurns = 0;			///< turns left patching up after a retreat

	// a wingman (wing.h)
	int leader = -1;			///< the agent it flies for
	int wage = 0;				///< credits a cycle, paid by the leader; a recruit's asking wage
	int unpaid = 0;				///< cycles in a row the leader could not pay

	// the Crypto-Exchanges' ledger (finance.h)
	int deposit = 0;			///< credits on deposit, earning interest; safe when the rig crashes
	int debt = 0;				///< what a loan stands at, interest included
	int debtDue = -1;			///< the cycle the loan falls due; -1 without one
	std::array<int, kTokens> tokens{};		///< tokens held, kept at the exchanges
	std::array<int, kTokens> tokenCost{};	///< what they cost, to show the profit

	// lost packets (salvage.h)
	SalvageArray salvage{};		///< raw salvage in the hold (takes hold space)
	bool recovering = false;	///< pulling packets in from the subnet's field

	bool travelling() const { return destination >= 0; }
	int cargoUsed() const;
	bool hostileToCoalition() const { return kind == AgentKind::Purger || kind == AgentKind::Pirate; }
	int rankPoints() const { return kills * 10 + liberations * 50 + tradeProfit / 100 + contractsDone * 15 + questsWon * 30 + riftsCleared * 40 +
		fragmentsDelivered * 2 + projectsBuilt * 20; }
};

// ---------------------------------------------------------------------------
// news
// ---------------------------------------------------------------------------

enum class NewsKind : uint8_t { Info, War, Market, Ranger, Player };

struct NewsItem {
	int cycle = 0;
	NewsKind kind = NewsKind::Info;
	std::string text;
};

/// What happened where during the last turn, for the screen to show.
struct SimEvent {
	enum class Type : uint8_t { SwarmDeleted, RigCrashed, Liberated, Quarantined };
	Type type = Type::SwarmDeleted;
	int subnet = -1;
	int agent = -1;
};

/// The player's rig as it left a dock (World::snapshots). When the rig
/// crashes the player is restored from the newest snapshot whose subnet is
/// still clean: rig and credits as they were, docked where they were; the
/// whole hold (cargo, salvage, packages, code fragments) and the progress
/// toward the next level are lost (crashPlayer()).
struct DockSnapshot {
	int server = -1;			///< the server it left; -1: no snapshot yet
	int chassis = -1;
	int core = 0;
	std::vector<Mount> mounts;
	std::vector<Module> modules;
	std::vector<Relic> relics;
	int hull = 0;
	int credits = 0;
	float corruption = 0.f;
};

/// A contract the player just finished, for the screen's confirmation. Not saved.
struct ContractNotice {
	std::string title;			///< "Delivery to Lumvex Hub"
	ContractKind kind = ContractKind::Delivery;
	int credits = 0;			///< paid, skills included
	int xp = 0;
	int server = -1;			///< where it was paid: the dock, or -1 out in a subnet
	Faction faction = Faction::None;	///< whose standing it moved
	int standing = 0;			///< by how much
	std::string failed;			///< why it failed; empty for a payout
};

/// The rift the player just left, for the screen's summary. Not saved.
struct RiftReport {
	bool pending = false;		///< the player has not read it yet
	int grade = 0;
	int subnet = -1;
	uint8_t outcome = 0;		///< a RiftOutcome (rift.h)
	bool won = false;			///< the last wave fell
	float seconds = 0.f;
	uint8_t kind = 0;			///< a RiftKind
	std::array<int, 5> kills{};	///< by RiftFoe
	int cores = 0;				///< carrier cores the rig brought out: drones, turrets, sentinels, Wardens
	int shardCredits = 0;		///< every shard the rig picked up
	int bossCredits = 0;		///< of them, from the boss's hoard
	int leftBehind = 0;			///< what the run could have paid and did not
	std::vector<std::string> cache;	///< what the cache held, one line each
	int keys = 0;				///< credits of keys in the cache
	int xp = 0;
	int hullLost = 0;
};

/// What the end of a sortie still owes the player. Saved, so a reload cannot skip it.
struct SortieEnd {
	bool cycleDue = false;		///< the flight took a cycle: end it once the summary is read
	bool partDue = false;		///< the player has a foundry part to give out
	int subnet = -1;			///< where the player flew
};

/// The sortie the player just flew, for the screen's summary. Not saved.
struct SortieReport {
	bool pending = false;		///< the player has not read it yet
	int subnet = -1;
	uint8_t outcome = 0;		///< a RiftOutcome (rift.h): Cleared means out by the gate
	float seconds = 0.f;
	int alert = 0;
	SalvageArray banked{};		///< in the hold now
	int left = 0;				///< units still on the floor
	int towLost = 0, bankLost = 0;	///< units in tow at a jack out, banked before a crash
	int hullLost = 0;
	int xp = 0;
	int kills = 0;
	bool foundryDone = false, foundryLost = false;
	int cleaned = 0;			///< points of infection the foundry took off
};

/// What the last restore cost, for the screen's alert. Not saved.
struct RestoreNotice {
	bool pending = false;		///< the player has not read it yet
	std::string by;				///< what crashed the rig
	int server = -1;			///< where the player came back
	int corrupted = 0;			///< newer snapshots lost: their subnets were infected or had fallen
	bool fallback = false;		///< no clean snapshot left: the rig as it was, at the nearest safe hub
	int cargoLost = 0;			///< units in the hold, salvage and sealed packages included
	int fragmentsLost = 0;		///< Purger code fragments the hold carried
	int coresLost = 0;			///< carrier cores the hold carried
	int xpLost = 0;				///< progress toward the next level
	int nextLevel = 0;
	int creditsBefore = 0;		///< credits at the crash
	int creditsAfter = 0;		///< as in the snapshot
};

// ---------------------------------------------------------------------------
// the world
// ---------------------------------------------------------------------------

/// How the war ended (endgame.h). None while the campaign runs.
enum class Ending : uint8_t { None, Deleted, Rerouted, Complete, Ruthless, Fallen };

/// The R&D Sandboxes' work on the Purger code, network-wide.
struct Research {
	int points = 0;			///< fragments analysed, the player's and the AI Rangers'
	int stage = 0;			///< findings published, 0..4 (endgame.h)
	bool compiled = false;	///< the handshake protocol is ready to load
};

/// How much of a subnet the player has charted (the map's fog of war).
/// Seen: the map shows it and its owner. Visited: its servers too.
enum class Chart : uint8_t { Hidden, Seen, Visited };

/// The new-game screen's two choices (campaignOptions() turns them into numbers).
enum class NetworkSize : uint8_t { Small, Standard, Large };
enum class Pressure : uint8_t { Low, Standard, High };
const char* networkSizeName(NetworkSize n);
const char* pressureName(Pressure p);

struct GenOptions {
	int subnets = 18;				///< at most: the ones that do not fit are dropped
	int rangers = 10;
	int pirates = 3;
	int startSwarms = 3;
	glm::vec2 size{ 100.f, 60.f };	///< map units
	/// Scales how fast new swarms spawn and how many the network can hold.
	float pressure = 1.f;
	/// The player's Ranger handle; empty = "You".
	std::string handle;
	NetworkSize network = NetworkSize::Standard;	///< what the numbers came from, for the screen
	Pressure difficulty = Pressure::Standard;
};

/// A campaign's numbers from the new-game screen's choices. Every network
/// size is bigger than the defaults above, which tests and debug runs use.
GenOptions campaignOptions(NetworkSize n, Pressure p, const std::string& handle = {});
/// A random handle for the player, at most 20 characters (the new-game form's
/// limit) and never one of the AI Rangers' or black-hat crews' handles.
std::string randomHandle(Rng& rng);
/// Whether a typed character may go into a handle: one the game's font draws.
bool handleChar(unsigned codepoint);

struct World {
	uint64_t seed = 0;
	GenOptions options;			///< what generate() was given
	int cycle = 0;
	Rng rng;
	std::vector<Subnet> subnets;
	std::vector<Server> servers;
	std::vector<Agent> agents;
	std::vector<NewsItem> news;
	std::vector<SimEvent> events;	///< of the last turn only
	int player = -1;
	int deepSubnet = -1;
	int swarmsDeleted = 0;
	int subnetsLiberated = 0;
	int nextSwarmNumber = 1;
	/// Set by endTurn when hostiles engage the player: the subnet where the
	/// player must fight a Battle (battle.h) before the next turn. -1 = none.
	int pendingBattle = -1;
	/// Every contract on offer or taken; finished ones are removed.
	std::vector<Contract> contracts;
	int nextContract = 1;
	/// The console quests servers may post (the game loads them, quest.h).
	std::vector<QuestOffer> questCatalogue;
	/// Quests the player has finished, won or lost: each runs once.
	std::vector<std::string> questsDone;
	/// The player's standing with each faction, -100..100 (standing.h).
	std::array<int, kFactions> standing{};
	std::vector<Rift> rifts;
	Research research;
	int wardenPrime = -1;		///< the Purger hive kernel, in the Deep Subnet
	int vexCorrin = -1;			///< the black-hat leader, once traced (-1 before)
	bool vexDown = false;		///< Vex Corrin has been wiped
	bool handshakeSent = false;	///< the player broadcast the handshake to Warden Prime
	Ending ending = Ending::None;
	int endedAt = -1;			///< the cycle the war ended
	/// Token prices in credits now, and once a cycle for the last kTokenHistory cycles (finance.h).
	std::array<float, kTokens> tokenPrice{};
	std::vector<std::array<float, kTokens>> tokenHistory;
	/// The player's charts, one per subnet. Empty = all charted (saves before version 5).
	std::vector<Chart> charts;
	/// Lost-packet fields, at most one per subnet (salvage.h).
	std::vector<PacketField> fields;
	/// Purger offensives mustering or under way, and the first cycle a new one may muster.
	std::vector<Offensive> offensives;
	int nextOffensive = 0;
	/// The player's rig each time it left a dock, oldest first, the last
	/// kMaxSnapshots of them: a crash restores the newest clean one.
	std::vector<DockSnapshot> snapshots;
	/// The last restore, until the player reads the alert.
	RestoreNotice restore;
	/// Contracts the player finished that the screen has not confirmed yet.
	std::vector<ContractNotice> settled;
	/// The last rift the player left, until the summary is read.
	RiftReport riftReport;
	/// The last sortie: what is still due, and its summary (sortie.h).
	SortieEnd sortieEnd;
	SortieReport sortieReport;

	Agent& me() { return agents[size_t(player)]; }
	const Agent& me() const { return agents[size_t(player)]; }
	void say(NewsKind kind, std::string text) { news.push_back({ cycle, kind, std::move(text) }); }
	bool linked(int a, int b) const;
	/// Agents in a subnet (not travelling), alive.
	std::vector<int> agentsIn(int subnet) const;
	int countIn(int subnet, AgentKind kind) const;
	Chart chart(int subnet) const
	{
		return charts.empty() ? Chart::Visited : charts[size_t(subnet)];
	}
	bool charted(int subnet) const { return chart(subnet) != Chart::Hidden; }
};

World generate(uint64_t seed, const GenOptions& o = {});

// ---------------------------------------------------------------------------
// rules
// ---------------------------------------------------------------------------

/// Map units a rig covers per turn.
constexpr float kJumpSpeed = 14.f;
/// Turns a jump takes; a rig's Overclock Router and relics shorten it.
int jumpTurns(const World& w, int from, int to, const Agent* rig = nullptr);

/// A server makes a good when its flow reaches this (less is a trickle) and, at a
/// hub, its tier covers the good. A hub left with nothing makes bandwidth or firmware.
constexpr float kMakesFlow = 1.f;
bool produces(const Server& s, Good g);
/// Units of a good a server's store gains (or loses) a cycle.
float stockFlow(const Server& s, Good g);

/// What a server pays for one unit (sellPrice) and what it asks (buyPrice).
/// It sells only what it produces and buys only what it does not: the other
/// price is 0.
int marketPrice(const Server& s, Good g);
/// How many times deeper every market is than its first-rolled stock (deepenMarkets): the
/// stock and the level it is priced against grow together, so prices hold and a big load
/// moves them less.
constexpr int kMarketDepth = 2;
int buyPrice(const Server& s, Good g);
int sellPrice(const Server& s, Good g);
/// The same for one rig: its Market-Ops skill moves both (skills.h).
int buyPriceFor(const Agent& a, const Server& s, Good g);
int sellPriceFor(const Agent& a, const Server& s, Good g);

/// The player reached `subnet`: it is charted as visited and its neighbours
/// as seen (two links out with a working Ping-Radar). The Deep Subnet always shows.
void explore(World& w, int subnet);
/// Charts a subnet as seen, when it is not charted already: a contract's
/// destination, a rift's signal.
void reveal(World& w, int subnet);
/// Charts the whole network as visited (debug, tests).
void chartAll(World& w);

/// Player and AI orders. False (with `why`) when the order is not possible now.
bool orderJump(World& w, int agent, int subnet, std::string* why = nullptr);
/// The quickest way from the agent's subnet to `subnet`, in cycles: the hops
/// in order, the first one linked to where it is. It goes around quarantined
/// subnets and the Deep Subnet (either may be the end) and pays 4 cycles
/// extra for a subnet with Purgers on the way. The player's routes keep to
/// charted subnets. Empty when there is none. `from` starts it in another
/// subnet than the agent's own: where the leg it is flying ends.
std::vector<int> findRoute(const World& w, int agent, int subnet, int from = -1);
/// Cycles a route takes, jump by jump, for this rig; `from` as in findRoute().
int routeTurns(const World& w, int agent, const std::vector<int>& route, int from = -1);
/// Orders the first jump of findRoute() and keeps the rest in Agent::route:
/// each arrival orders the next jump, unless hostiles are on the scanner or
/// the next subnet has fallen, which halts the route.
bool orderRoute(World& w, int agent, int subnet, std::string* why = nullptr);
bool orderDock(World& w, int agent, int server, std::string* why = nullptr);
void orderUndock(World& w, int agent);
/// Dock snapshots the player keeps (World::snapshots).
constexpr int kMaxSnapshots = 8;
/// A snapshot survives while its subnet is clean (as the map says): no
/// infection, no quarantine. Swarms passing through do not corrupt it; the
/// infection they leave does.
bool snapshotIntact(const World& w, const DockSnapshot& s);
/// The player's rig crashes (under `by`). Snapshots in subnets that are no
/// longer clean are lost; the player is restored from the newest one left,
/// docked where it was taken, with the hold wiped and the progress toward the
/// next level lost. With none left, the rig as it is comes back at the
/// nearest safe hub. Sets World::restore for the alert. AI Rangers retreat
/// instead.
void crashPlayer(World& w, const std::string& by);
bool buy(World& w, int agent, Good g, int qty, std::string* why = nullptr);
bool sell(World& w, int agent, Good g, int qty, std::string* why = nullptr);
/// What buy() or sell() of up to `qty` would move: units, and the credits for
/// them, each unit at the price it has by then. Zeros when it cannot happen.
struct Quote {
	int qty = 0, credits = 0;
};
Quote quoteBuy(const World& w, int agent, Good g, int qty);
Quote quoteSell(const World& w, int agent, Good g, int qty);

/// An ordinary black-hat's hull (docs/DESIGN.md, "Two black-hats").
constexpr int kBlackHatHull = 70;
/// Gives an agent the rig (or the stats) of its kind.
void outfit(Agent& a, Rng& rng);
/// Derives a rig's maxHull, capacity, maxFirewall, speed and evasion from its
/// chassis, modules, relics, stims and corruption. No-op without a chassis.
void refit(Agent& a);

/// Patching a docked rig: kHullPatchCost credits a hull point and kPartPatchCost a fully
/// worn mount or module on the starting rig, times repairScale() (fitting.h) on any other.
/// Docked AI Rangers and wingmen patch their hull at the same rate. (40% under the first
/// 2 and 120.)
constexpr float kHullPatchCost = 1.2f;
constexpr float kPartPatchCost = 72.f;
int patchCost(const Agent& a);
/// The same at the server where the rig is docked: the player's standing there takes its share off (standing.h).
int patchCost(const World& w, const Agent& a);
bool patch(World& w, int agent, std::string* why = nullptr);

/// What the hostiles in the player's subnet would do if the turn ended now: Purgers and
/// Vex Corrin engage an undocked rig (Sure), black-hats alone at kHatEngageChance (Maybe). A
/// docked, travelling or patching rig is left alone. endTurn asks this once everyone has moved.
/// `ifUndocked` answers for a docked rig as if it had left the dock: what an order that
/// undocks first (packet capture) walks into.
enum class Engage : uint8_t { None, Maybe, Sure };
constexpr float kHatEngageChance = 0.6f;
Engage engageRisk(const World& w, bool ifUndocked = false);
/// One cycle for the whole network. Does nothing once the war has ended.
void endTurn(World& w);

/// Rangers and the player by rank points, best first.
std::vector<int> leaderboard(const World& w);

/// The campaign score so far: kills, liberations, code fragments, credits, trade, contracts, console quests and
/// rifts. finalScore (endgame.h) adds the ending and the speed multiplier.
int score(const World& w);

} // namespace cr
