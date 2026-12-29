#pragma once

// Zero-Day Rifts: unstable pockets that tear open in subnets for a few
// cycles. Each has a grade, F (0) to SSS (8): higher grades hold tougher
// daemons, more waves and a longer clock, and pay more shards and a richer
// cache. A new rift's grade is rolled around the player's rift rating
// (riftRating: the grade the rig can handle, riftSkill, plus how far the war
// has gone), most near it, some below and a few well above. A rig that dives in leaves the turn-based network for a real-time
// top-down arena full of rogue security daemons:
//
//   - waves of drones, turrets and sentinels; a Warden guards the last wave
//     of a Mk II or Mk III rift;
//   - the rig's own attack suites fire: laser-icebreakers as fast bolts,
//     fragmentation packets as a spread, logic-bombs as homing missiles on
//     a separate trigger;
//   - kills drop data shards (credits). The final boss (the last wave's
//     Warden, or its Sentinel where no Warden comes) carries 80% of the
//     rift's shards and the cache, a Zero-Day Relic or a high-mark module;
//     every other daemon shares the other 20%;
//   - clearing the last wave wins the rift: every shard and the cache fly to
//     the rig, the clock stops, and the exit opens at the centre;
//   - the rift collapses on a timer: still inside before the win, the rig is
//     thrown out hurt and without the boss's share. Hull at zero crashes the
//     rig as usual.
//
// Carrier rifts (RiftKind::Carrier) hold a Carrier daemon: a mothership behind
// two shield layers (an outer deflector and an inner barrier) that soak every
// hit and regrow when left alone. It runs an attack cycle: its bay launches a
// wave of drones, then it fires a ring of shots, sends out a shockwave and
// looses homing rockets, and launches again. Escort waves come first. A Carrier
// rift pays half the shards of a standard one and no relic or module; its
// cache is carrier cores (riftCores), which the R&D Sandboxes' prototype lab
// turns into Mk IV blueprints and the Leviathan chassis (prototypes.h).
//
// The run steps at a fixed 60 Hz, so the same seed and inputs replay the same
// run. riftAutopilot() plays it for tests and headless runs.

#include "sim/world.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace cr {

// ---------------------------------------------------------------------------
// rifts on the map
// ---------------------------------------------------------------------------

constexpr int kRiftGrades = 9;
enum class RiftFoe : uint8_t { Drone, Turret, Sentinel, Warden, Carrier };
constexpr int kRiftFoes = 5;
/// The share of a run's shard credits the final boss drops.
constexpr float kRiftBossShare = 0.8f;
/// How many times longer a new rift stays open on the map than its base 6 to 10 cycles.
constexpr int kRiftMapLife = 2;
/// A Carrier rift's shards against a standard rift's of the same grade.
constexpr float kCarrierPay = 0.5f;
/// The share of new rifts that open as Carrier rifts (never the first one near home).
constexpr float kCarrierOdds = 0.3f;
/// The Carrier's shield layers: 0 the outer deflector, 1 the inner barrier.
/// A hit lands on the outermost layer still up.
constexpr int kShieldLayers = 2;
/// Each layer: seconds it stays down once broken, the share it reboots with
/// then, and how long the Carrier must go unhit before it regrows.
constexpr float kShieldDown = 6.f, kShieldReboot = 0.4f, kShieldQuiet = 2.5f;
/// The share of a Carrier's shield layer that regrows a second once nothing has hit it for kShieldQuiet.
constexpr float kShieldRegen = 0.1275f;
/// A standard rift's boss (its Warden, or its Sentinel in F and E rifts) carries one
/// shield layer, layer 0, worth this share of its hull. It breaks, reboots and regrows
/// as a Carrier's layers do, but raises no fury.
constexpr float kBossShield = 0.4f;
/// Each shield layer the rig breaks raises the Carrier's fury by one, up to
/// kCarrierFury. Every level hits back at once with a ring of shots and steps up
/// the attack cycle: a shorter gap between attacks, denser rings, more rockets
/// and drones, harder shockwaves, and from level 3 a second shockwave after each.
constexpr int kCarrierFury = 4;
/// The Carrier's attack cycle, in order; it starts with a launch.
enum class CarrierMove : uint8_t { Launch, Radial, Shockwave, Rockets };
constexpr int kCarrierMoves = 4;
/// The shockwave: seconds of warning, how fast its ring grows, how far it
/// reaches, and its gaps: kShockGaps openings, each kShockGapWidth radians across.
constexpr float kShockCharge = 1.f, kShockSpeed = 11.f, kShockReach = 14.f;
constexpr int kShockGaps = 3;
constexpr float kShockGapWidth = 0.6f;
/// "F", "E", "D", "C", "B", "A", "S", "SS", "SSS".
const char* gradeName(int grade);
/// A grade from its name or number ("B", "b", "4"); -1 if none.
int parseGrade(const std::string& s);
/// How fast a rig's guns fire in a rift, 0 to 1. A core too small for its rig costs a
/// quarter of what it costs in battle (fireRate()); corruption's cut counts in full.
float riftFireRate(const Agent& a);
/// How a rig's guns and hull compare with a new pilot's: 1 for the starting rig.
float riftPower(const Agent& a);
/// The grade a rig clears about four times in five, from riftPower.
int riftSkill(const Agent& a);
/// Where new rifts' grades centre: the player's skill plus a grade every 150 cycles of war.
int riftRating(const World& w, const Agent& a);
/// How a grade compares with a rig's skill: "easy", "fair", "hard" or "deadly".
const char* riskName(int grade, int skill);
/// What clearing a grade pays: the chance of a relic, the module mark, bonus credits.
struct RiftCache {
	float relicOdds = 0.f;
	int moduleMark = 2;
	int credits = 0;
	bool both = false;		///< a relic and a module
};
RiftCache riftCache(int grade);
/// The shard credits a whole run of the grade drops, boss included.
int riftShardTotal(int grade, RiftKind kind = RiftKind::Standard);
/// The daemon that carries the boss's share in the grade's last wave.
RiftFoe riftBossKind(int grade, RiftKind kind = RiftKind::Standard);
/// The waves a run of the grade and kind holds.
int riftWaves(int grade, RiftKind kind = RiftKind::Standard);
/// Carrier cores a cleared Carrier rift of the grade gives: 2, plus one every two grades.
int riftCores(int grade);
/// The experience a cleared rift of the grade gives.
int riftXp(int grade);
/// Whether a cache's relic, or its module, finds a free slot in the rig. With none it
/// sells on the spot for half its price.
bool cacheRelicFits(const Agent& a);
bool cacheModuleFits(const Agent& a);
/// "Zero-Day Rift" or "Carrier rift".
const char* riftKindName(RiftKind k);

/// A rift in a subnet, for some cycles more.
int riftIn(const World& w, int subnet);
/// Whether the player can dive into the rift where it is now.
bool canDive(const World& w, std::string* why = nullptr);
/// Opens a rift of `grade` in `subnet` (for scripts and tests); returns its index.
int openRift(World& w, int subnet, int grade, int cycles = 8, RiftKind kind = RiftKind::Standard);

// ---------------------------------------------------------------------------
// the arcade run
// ---------------------------------------------------------------------------

constexpr float kRiftStep = 1.f / 60.f;

struct RiftInput {
	glm::vec2 move{ 0.f };	///< -1..1 on each axis
	glm::vec2 aim{ 0.f };	///< arena point the guns point at
	bool fire = false;		///< icebreakers and fragmentation packets
	bool bomb = false;		///< logic-bombs
};

struct RiftGun {
	Weapon weapon = Weapon::Icebreaker;
	int tier = 1;
	int mount = -1;			///< index into the rig's mounts, for wear
	float cooldown = 0.f;
	int shots = 0;
};

struct RiftEnemy {
	RiftFoe kind = RiftFoe::Drone;
	glm::vec2 pos{ 0.f }, vel{ 0.f };
	float hp = 1.f, maxHp = 1.f;
	float radius = 0.6f;
	float cooldown = 1.f;
	float spawnIn = 1.f;	///< materialising: harmless and untouchable until 0
	float phase = 0.f;
	float flash = 0.f;		///< seconds left of the hit flash
	int id = 0;
	bool alive = true;
	bool boss = false;		///< carries the boss's share and the cache
	bool summoned = false;	///< called in by a Warden or launched by a Carrier: drops nothing
	// a Carrier's shield layers and attack cycle
	std::array<float, kShieldLayers> shield{}, maxShield{};
	std::array<float, kShieldLayers> shieldDown{};	///< seconds until a broken layer reboots
	float sinceHit = 10.f;
	CarrierMove move = CarrierMove::Launch;	///< the next attack, when `cooldown` runs out
	float charge = 0.f;		///< seconds left of a shockwave's warning
	float gapAt = 0.f;		///< the charging shockwave's gaps (RiftShock::gapAt)
	int fury = 0;			///< 0..kCarrierFury: one level for each shield layer broken
	float furyAt = -10.f;	///< RiftRun::time the fury last rose, for the banner
	bool lashOut = false;	///< a layer just broke: fire the retaliation ring this step
	bool echo = false;		///< the charging shockwave is the second of a pair
	std::optional<glm::vec2> goal;	///< the way round a wall; unset: straight for its target
	bool active() const { return alive && spawnIn <= 0.f; }
	bool shielded() const { return maxShield[0] > 0.f; }
	/// The layer a hit lands on: the outermost one up, or -1 with the hull open.
	int shieldLayer() const
	{
		for (int i = 0; i < kShieldLayers; ++i)
			if (shield[size_t(i)] > 0.f) return i;
		return -1;
	}
};

struct RiftBullet {
	glm::vec2 pos{ 0.f }, vel{ 0.f };
	float damage = 0.f;
	float life = 1.f;
	float radius = 0.2f;
	float splash = 0.f;
	bool hostile = false;
	bool homing = false;	///< a logic-bomb after a daemon, or a Carrier's rocket after the rig
	Weapon weapon = Weapon::Icebreaker;
	int target = -1;		///< homing: enemy id
	/// A Carrier's rocket: the bearing off the rig's nose it swings round to strike from
	/// (pi: dead astern, pi/2: the left side), and whether it has swung round and dives in.
	float approach = 0.f;
	bool diving = false;
};
/// A Carrier's rockets: cruising speed (units a second), how far off the rig they swing
/// round to their bearing before they dive in, and the hit (before the grade's hitScale).
constexpr float kRocketSpeed = 10.78f, kRocketSwing = 4.5f, kRocketDamage = 16.8f;

/// A Carrier's shockwave: a ring that grows from where it went off and hits
/// the rig once as it passes, unless the rig sits in one of its gaps or out of
/// its reach. The gaps show while it charges (RiftEnemy::gapAt).
struct RiftShock {
	glm::vec2 pos{ 0.f };
	float radius = 0.f;
	float damage = 0.f;
	float gapAt = 0.f;		///< the angle of the first gap; the others share the circle evenly
	bool hitRig = false;
};
/// Whether direction `dir` from a shockwave's centre runs through one of its gaps.
bool inShockGap(float gapAt, glm::vec2 dir);
/// The angle of the gap nearest direction `dir`.
float nearestShockGap(float gapAt, glm::vec2 dir);

struct RiftShard {
	glm::vec2 pos{ 0.f };
	glm::vec2 vel{ 0.f };	///< a boss's hoard bursts out, then slows
	int value = 0;
	float life = 10.f;
	bool boss = false;		///< part of the boss's share: never fades
	bool cache = false;		///< the cache itself, worth no credits
};

/// Things that happened in the last step, for the screen's effects.
struct RiftEvent {
	enum class Type : uint8_t {
		Hit, Kill, PlayerHit, Shard, Wave, ExitOpen, Bomb, ShieldHit, ShieldBreak, Launch, Radial, ShockCharge, Shock, Rockets, RocketDown,
		Fury,	///< a broken layer raised the Carrier's fury: `layer` holds the new level
		Blast	///< one of the rig's logic-bombs went off
	} type = Type::Hit;
	glm::vec2 pos{ 0.f };
	RiftFoe foe = RiftFoe::Drone;
	glm::vec2 from{ 0.f };	///< ShieldHit, ShieldBreak: where the shot met the shield
	int layer = 0;			///< ShieldHit, ShieldBreak: which shield layer
};

enum class RiftOutcome : uint8_t { Running, Cleared, Collapsed, Crashed, JackedOut };

/// A solid block on a sortie's floor: it stops rigs, daemons and shots.
struct FlightWall {
	glm::vec2 lo{ 0.f }, hi{ 0.f };
};
/// Something daemons go for instead of the rig (a sortie's foundry).
struct FlightLure {
	glm::vec2 pos{ 0.f };
	float radius = 0.f;
	float hull = 0.f;
};

struct RiftRun {
	int subnet = -1;
	int grade = 0;
	RiftKind kind = RiftKind::Standard;
	glm::vec2 half{ 20.f, 12.f };	///< the arena: [-half, half]
	float time = 0.f;
	float collapseAt = 90.f;		///< seconds

	// the rig
	int chassis = -1;				///< for its look
	float corruption = 0.f;			///< for its look: the rig's penalty is already in its numbers
	glm::vec2 pos{ 0.f }, vel{ 0.f }, facing{ 1.f, 0.f };
	float hull = 100.f, maxHull = 100.f;
	float firewall = 0.f, maxFirewall = 0.f;
	float speed = 14.f;
	float sinceHit = 10.f;
	float invulnerable = 0.f;		///< after a hit
	float magnet = 4.f;				///< shards fly to the rig from this far
	float damageMul = 1.f;
	float takenMul = 1.f;			///< the rig's Evasion skill
	float patchRate = 0.f;			///< hull per second from an Auto-Patcher
	float reloadMul = 1.f;			///< stretches every gun's reload when the energy core cannot keep up (riftFireRate())
	std::vector<RiftGun> guns;

	// what only sorties set (sortie.h); a rift keeps these defaults
	std::vector<FlightWall> walls;
	float sight = 1e9f;				///< daemons shoot no further than this
	bool drops = true;				///< kills drop shards
	glm::vec2 anchor{ 0.f };		///< the Warden drifts toward it
	std::optional<FlightLure> lure;
	int maxDaemons = 1 << 20;		///< a Warden calls no more in past this many alive
	int hullHits = 0;				///< hits that went through the firewall

	std::vector<RiftEnemy> enemies;
	std::vector<glm::vec2> callIns;	///< where Wardens called drones in this step
	std::vector<glm::vec2> launches;	///< where Carriers launched drones this step
	std::vector<RiftBullet> bullets;
	std::vector<RiftShock> shocks;
	std::vector<RiftShard> shards;
	std::vector<RiftEvent> events;	///< of the last step
	int wave = 0, waves = 3;
	float waveDelay = 1.5f;			///< until the next wave comes in
	float waveAt = -10.f;			///< when the current wave came in
	bool exitOpen = false;
	bool won = false;				///< the last wave fell: the shards fly in, the clock stops
	float wonAt = 0.f;
	int kills = 0;
	std::array<int, kRiftFoes> killsBy{};
	int shardCredits = 0;
	int bossCredits = 0;			///< of shardCredits, from the boss's hoard
	int shardTotal = 0;				///< riftShardTotal(grade)
	float shardScale = 1.f;			///< on every other daemon's shards: they share the rest
	int bossShare = 0;				///< credits each boss drops
	RiftFoe bossKind = RiftFoe::Sentinel;
	bool cacheTaken = false;
	int faded = 0;	///< credits in shards that faded before the rig reached them
	float hullAtStart = 0.f;
	RiftOutcome outcome = RiftOutcome::Running;
	bool finished = false;			///< written back to the World

	Rng rng{ 1 };
	int nextId = 1;
	float carry = 0.f;				///< unstepped time

	bool over() const { return outcome != RiftOutcome::Running; }
	float timeLeft() const { return std::max(0.f, collapseAt - time); }
};

/// Dives into the rift in the player's subnet: the rift closes behind the
/// rig. Uses the World's rng once.
RiftRun startRift(World& w);
/// One fixed step.
void riftStep(RiftRun& r, const RiftInput& in);
/// Steps as many fixed steps as `dt` holds (events gather across them).
void riftAdvance(RiftRun& r, const RiftInput& in, float dt);
/// Gives up: out of the rift with the shards so far and a tenth of the hull.
/// After the win it leaves with everything, like the exit.
void jackOutRift(RiftRun& r);
/// What a good pilot would do now.
RiftInput riftAutopilot(const RiftRun& r);
/// Writes hull, wear, shards, the cache and news back to the World, and the
/// run's summary to World::riftReport. Once.
void finishRift(World& w, RiftRun& r);

const char* foeName(RiftFoe f);

namespace detail {
/// Rifts open, age and collapse; AI Rangers dive into some (endTurn).
void updateRifts(World& w);
}

} // namespace cr
