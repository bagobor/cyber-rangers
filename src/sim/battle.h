#pragma once

// Round-based combat inside one subnet. When hostiles engage the player,
// endTurn sets World::pendingBattle and the network clock waits while the
// player plays rounds. The game plays them on a clock, one after another,
// and the player pauses it to give orders (a standing move order, a target
// lock, mounts on or off) or to step one round at a time. A round:
//
//   1. everyone plots: the player a move (up to its speed) and a target
//      lock, the AI the same for its units;
//   2. all units move at once, each turning its nose as far as its turn rate
//      lets it; one that holds still turns to face its target instead;
//   3. every armed mount fires at once, at the locked target when it is in
//      range and the mount's arc, else at the nearest hostile in range and arc;
//   4. damage lands: firewall first, then hull; firewalls recharge a little,
//      and each rig's energy core charges its store.
//
// A rig's shots draw energy from that store (fitting.h, energy cores); a
// mount that finds it short waits, and fires first the next round.
//
// Firing wears a mount, and hull hits can wear a random one; wear costs
// accuracy and damage and a mount at full wear stops working. Modules and
// relics add accuracy, damage, repairs and a firewall snapback; Purger
// hits leave corruption in the rig. A unit that
// ends a move outside the arena's ring has broken off. finishBattle writes
// hull, wear, kills and bounties back to the World.

#include "sim/world.h"
#include "sim/wing.h"

#include <string>
#include <vector>

namespace cr {

enum class BattleSide : uint8_t { Coalition, Purger, Pirate };

/// Turning (steer()): a unit's turn rate (Combatant::turn: a rig's hull type and
/// engines, a Purger's strain; fitting.h turnRate()) is how far a full-speed move
/// turns its nose. A slower move turns further, up to kPivot times that for a unit
/// that holds still and only turns, and every turn costs way: a move loses
/// kTurnDrag of its length for a half turn. A unit that holds turns to face its
/// target, since most guns fire only ahead (WeaponSpec::arc). A short hop more than
/// kBackArc off the nose, no longer than kReverse of its speed, backs it off on its
/// thrusters with its nose kept on the enemy.
constexpr float kMaxTurn = 1.5f;		///< the default turn rate (a Pathfinder's)
constexpr float kPivot = 2.f;
constexpr float kTurnDrag = 0.35f;
constexpr float kReverse = 0.55f;
constexpr float kBackArc = 2.2f;
/// A Brood's mites are the nimblest things in a fight.
constexpr float kMiteTurn = 2.8f;

struct Combatant {
	std::string name;
	int agent = -1;				///< -1: a Coalition security daemon, or a Brood's mite
	AgentKind kind = AgentKind::Ranger;
	Strain strain = Strain::Swarm;	///< a Purger's
	int chassis = -1;			///< a rig's (fitting.h), for its look
	int parent = -1;			///< a mite: the Brood unit that compiled it
	BattleSide side = BattleSide::Coalition;
	glm::vec2 pos{ 0.f };		///< battle units, the arena centred on 0
	glm::vec2 from{ 0.f };		///< where the last round started (for animation)
	glm::vec2 plot{ 0.f };		///< where this round's move goes
	glm::vec2 goal{ 0.f };		///< a standing move order (orderMove), followed round by round
	glm::vec2 heading{ 1.f, 0.f };	///< the way it faces and flies: a move turns it at most `turn` (steer())
	float turn = kMaxTurn;		///< its turn rate: how far a full-speed move turns it, radians (steer())
	glm::vec2 lastMove{ 0.f };	///< the move before this round's (pos - from of the round before), for smooth paths
	bool hasGoal = false;
	int target = -1;			///< locked unit, or -1 for the nearest
	int hull = 0, maxHull = 0;
	int firewall = 0, maxFirewall = 0;
	float speed = 3.f;
	float evasion = 0.f;
	std::vector<Mount> mounts;
	std::vector<Module> modules;	///< worn by hits, written back afterwards
	float accuracy = 0.f;		///< fitting: added to every hit chance
	float targeting = 1.f;		///< corruption: multiplies every hit chance
	float damage = 1.f;			///< fitting and stims: multiplies every hit
	int patchPerRound = 0;		///< Auto-Patcher
	bool snap = false;			///< Firewall Snapback still unused
	float corruption = 0.f;		///< Purger hits on the hull raise it
	std::vector<int> cooldown;	///< rounds each mount still rests (0 = ready)
	std::vector<float> reloadCarry;	///< the fraction of a round each mount's next rest still owes (shotInterval())
	/// The energy core (fitting.h): the store each shot draws on, its size and
	/// what it gains a round. charge 0: no core, the unit fires freely.
	int energy = 0, maxEnergy = 0, charge = 0;
	float chargeMul = 1.f;		///< corruption: the share of `charge` the core still delivers
	float chargeCarry = 0.f;	///< the fraction of a point still to come
	int starved = -1;			///< the first mount that went without energy last round: it fires first
	bool alive = true;
	bool escaped = false;
	int downedBy = -1;			///< unit that dealt the last blow
	bool boss = false;			///< Warden Prime or Vex Corrin: drawn larger
	bool botnet = false;		///< one of the player's botnet drones (Botnet Command)
	glm::vec2 escort{ 0.f };	///< a botnet drone keeps this offset from the player's rig
	float wearMul = 1.f;		///< Systems Engineering: multiplies wear
	Temper temper = Temper::Steady;	///< a wingman's: how close it fights, whether it breaks off hurt

	bool active() const { return alive && !escaped; }
	bool mite() const { return parent >= 0; }
};

struct Shot {
	int from = -1, to = -1;
	int mount = -1;
	Weapon weapon = Weapon::Icebreaker;
	bool hit = false;
	int damage = 0;				///< to the target, before splash
	glm::vec2 fromPos{ 0.f }, toPos{ 0.f };
};

/// What one hit did, so the battle view can show it: the firewall soaked
/// part, the hull took the rest. A splash hit shares its shot's index.
struct Impact {
	int shot = -1;				///< into Battle::shots
	int to = -1;
	int soaked = 0;				///< by the firewall
	int hull = 0;				///< to the hull
	bool splash = false;		///< caught in the blast around the target
	bool killed = false;		///< this hit deleted it
	bool snapback = false;		///< the Firewall Snapback relic refilled its firewall
	bool broke = false;			///< this hit took the last of its firewall
	int stripped = 0;			///< firewall a hex spike ate behind the hit
	bool wore = false;			///< the hit wore one of its weapons or modules
};

/// A purge shell in the air (a Bombarder's, strain.h): fired at a spot where
/// its target would be, it lands there after the next round's moves and hits
/// every hostile of its shooter within kShellBlast. The battle view marks the spot.
constexpr float kShellBlast = 2.8f;
struct Strike {
	int from = -1;				///< the unit that fired it (it lands even if that one is gone)
	int mount = -1;
	glm::vec2 at{ 0.f };		///< where it lands
	glm::vec2 fromPos{ 0.f };	///< where it was fired from
	int damage = 0;				///< rolled as it is fired
	int round = 0;				///< the round it was fired; it lands in the next
};

/// Handshake: the player broadcast the handshake to Warden Prime (endgame.h).
enum class BattleOutcome : uint8_t { Running, Won, Lost, Escaped, Handshake };

/// What the player came out of a fight with, filled in by finishBattle for the
/// screen. Not saved.
struct BattleReport {
	int swarms = 0;				///< Purger swarms you, your wing or your botnet deleted
	int blackhats = 0;			///< black-hats, the same
	int allies = 0;				///< hostiles others deleted: no bounty
	int bounty = 0;				///< credits for the kills
	int siphon = 0;				///< credits the Data-Siphon pulled, spare relics' sale included
	std::vector<std::string> relics;	///< relics that went into the rig
	int fragments = 0;			///< Purger code fragments
	int xp = 0;
	Faction faction = Faction::None;	///< who holds the subnet
	int standing = 0;			///< what the kills did to your standing there
	int packets = 0;			///< lost packets left adrift in the subnet, yours to recover
};

struct Battle {
	int subnet = -1;
	int round = 0;
	float radius = 12.f;		///< the arena ring: past it, a unit breaks off
	int player = 0;				///< the player's unit
	bool raid = false;			///< black-hats attack the Coalition (no Purgers here)
	Rng rng;
	std::vector<Combatant> units;
	std::vector<Shot> shots;	///< of the last round
	std::vector<Impact> impacts;	///< of the last round, in the order they landed
	std::vector<Strike> strikes;	///< purge shells in the air, landing next round
	std::vector<std::string> log;
	BattleOutcome outcome = BattleOutcome::Running;
	bool finished = false;		///< written back to the World
	BattleReport report;

	bool hostile(int a, int b) const;
	bool over() const { return outcome != BattleOutcome::Running; }
};

/// Sets up the fight in `subnet`: the player, Rangers and security daemons
/// against the Purgers (and black-hats) there. Uses the World's rng once.
Battle startBattle(World& w, int subnet);

/// Where a move toward `to` ends: no further than the unit's speed.
glm::vec2 clampMove(const Battle& b, int unit, glm::vec2 to);
/// Where a move toward `to` really ends this round: along a heading turned at most
/// the move's turn limit from the unit's, shortened by the turn (kTurnDrag), no
/// further than clampMove allows; never out through the ring unless `to` lies past
/// it. A short hop well behind the nose backs the unit off instead (kReverse). Sets
/// `nose` to the way it faces after the move. The view draws paths with it.
glm::vec2 steer(const Battle& b, int unit, glm::vec2 to, glm::vec2* nose = nullptr);
/// steer() for a unit at `pos` facing `heading`, with `speed` (for predicting paths).
glm::vec2 steerFrom(glm::vec2 pos, glm::vec2 heading, float speed, float radius, glm::vec2 to, float turn = kMaxTurn, glm::vec2* nose = nullptr);
/// Turns `heading` toward `dir` by at most `limit` radians.
glm::vec2 turnToward(glm::vec2 heading, glm::vec2 dir, float limit);
/// The narrowest arc among the unit's working mounts (kAllRound when every one fires all round).
float narrowestArc(const Combatant& c);
/// Whether `mount` of the unit can bear on a point: it lies within the weapon's arc
/// either side of the unit's heading (WeaponSpec::arc).
bool inArc(const Combatant& c, int mount, glm::vec2 at);
/// Whether a purge shell in the air lands within its blast of `at`, and hurts `unit` there.
bool underStrike(const Battle& b, int unit, glm::vec2 at);
/// The longest reach of the unit's working weapons (battle units).
float maxReach(const Combatant& c);
/// Whom the AI would go after now: what aiPlot() locks. -1 when no hostile is left.
int aiTarget(const Battle& b, int unit);
void plotMove(Battle& b, int unit, glm::vec2 to);
/// A standing move order: the unit heads for `to` round after round, up to
/// its speed each round, until it gets there. The real-time battle's clicks.
void orderMove(Battle& b, int unit, glm::vec2 to);
/// Drops a standing move order: the unit holds where it is.
void holdPosition(Battle& b, int unit);
/// Locks a hostile; false if `target` is not one.
bool plotTarget(Battle& b, int unit, int target);
void toggleMount(Battle& b, int unit, int mount);
/// The AI's plot for a unit (the player's autopilot too).
void aiPlot(Battle& b, int unit);

/// Chance that `mount` of unit `from` hits `to` from where they stand now.
float hitChance(const Battle& b, int from, int to, int mount);
/// Whom `mount` of `from` would fire at now, or -1. The shot also needs
/// energy in the store: powered().
int fireTarget(const Battle& b, int from, int mount);
/// Whether the unit's energy store holds a shot of `mount` now.
bool powered(const Battle& b, int unit, int mount);

/// Broods in the fight compile their mites (battleRound calls it).
void compileMites(Battle& b);
/// Plays one round (the AI plots its units first).
void battleRound(Battle& b);

/// Writes the result back to the World: hull, wear, corruption, deaths,
/// bounties, the player's Data-Siphon salvage and relic finds, news; a lost
/// battle reboots the player at a safe hub. Once.
void finishBattle(World& w, Battle& b);

} // namespace cr
