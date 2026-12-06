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
//   - kills drop data shards (credits); clearing every wave opens the exit,
//     and the cache behind it holds a Zero-Day Relic or a high-mark module;
//   - the rift collapses on a timer: still inside, the rig is thrown out
//     hurt and without the cache. Hull at zero crashes the rig as usual.
//
// The run steps at a fixed 60 Hz, so the same seed and inputs replay the same
// run. riftAutopilot() plays it for tests and headless runs.

#include "sim/world.h"

#include <string>
#include <vector>

namespace cr {

// ---------------------------------------------------------------------------
// rifts on the map
// ---------------------------------------------------------------------------

constexpr int kRiftGrades = 9;
/// "F", "E", "D", "C", "B", "A", "S", "SS", "SSS".
const char* gradeName(int grade);
/// A grade from its name or number ("B", "b", "4"); -1 if none.
int parseGrade(const std::string& s);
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

/// A rift in a subnet, for some cycles more.
int riftIn(const World& w, int subnet);
/// Whether the player can dive into the rift where it is now.
bool canDive(const World& w, std::string* why = nullptr);
/// Opens a rift of `grade` in `subnet` (for scripts and tests); returns its index.
int openRift(World& w, int subnet, int grade, int cycles = 8);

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

enum class RiftFoe : uint8_t { Drone, Turret, Sentinel, Warden };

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
	bool active() const { return alive && spawnIn <= 0.f; }
};

struct RiftBullet {
	glm::vec2 pos{ 0.f }, vel{ 0.f };
	float damage = 0.f;
	float life = 1.f;
	float radius = 0.2f;
	float splash = 0.f;
	bool hostile = false;
	bool homing = false;
	Weapon weapon = Weapon::Icebreaker;
	int target = -1;		///< homing: enemy id
};

struct RiftShard {
	glm::vec2 pos{ 0.f };
	int value = 0;
	float life = 10.f;
};

/// Things that happened in the last step, for the screen's effects.
struct RiftEvent {
	enum class Type : uint8_t { Hit, Kill, PlayerHit, Shard, Wave, ExitOpen, Bomb } type = Type::Hit;
	glm::vec2 pos{ 0.f };
	RiftFoe foe = RiftFoe::Drone;
};

enum class RiftOutcome : uint8_t { Running, Cleared, Collapsed, Crashed, JackedOut };

struct RiftRun {
	int subnet = -1;
	int grade = 0;
	glm::vec2 half{ 20.f, 12.f };	///< the arena: [-half, half]
	float time = 0.f;
	float collapseAt = 90.f;		///< seconds

	// the rig
	int chassis = -1;				///< for its look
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
	float reloadMul = 1.f;			///< stretches every gun's reload when the energy core cannot keep up (fireRate())
	std::vector<RiftGun> guns;

	std::vector<RiftEnemy> enemies;
	std::vector<RiftBullet> bullets;
	std::vector<RiftShard> shards;
	std::vector<RiftEvent> events;	///< of the last step
	int wave = 0, waves = 3;
	float waveDelay = 1.5f;			///< until the next wave comes in
	float waveAt = -10.f;			///< when the current wave came in
	bool exitOpen = false;
	int kills = 0;
	int shardCredits = 0;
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
void jackOutRift(RiftRun& r);
/// What a good pilot would do now.
RiftInput riftAutopilot(const RiftRun& r);
/// Writes hull, wear, shards, the cache and news back to the World. Once.
void finishRift(World& w, RiftRun& r);

const char* foeName(RiftFoe f);

namespace detail {
/// Rifts open, age and collapse; AI Rangers dive into some (endTurn).
void updateRifts(World& w);
}

} // namespace cr
