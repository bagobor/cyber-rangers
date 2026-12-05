#pragma once

// The end of the war: R&D, the handshake protocol, Warden Prime, Vex Corrin,
// the endings and the final score.
//
//   Code fragments   every Purger swarm deleted in a battle the player sees
//                    through drops 1 to 3 fragments into the rig (no hold
//                    space). AI Rangers hand in one per swarm they delete.
//   R&D Sandboxes    buy fragments (kFragmentCredits each) and analyse them.
//                    The research publishes four findings on the way to
//                    kHandshakeGoal points, the last one the handshake
//                    protocol itself. They also overclock a weapon or a
//                    module one mark up, for credits and fragments.
//   Warden Prime     the Purger hive kernel sits in the Deep Subnet and never
//                    leaves. Deleting it in battle ends the war by force.
//                    A rig carrying the handshake can broadcast it in that
//                    battle instead; then the player decides: reroute the
//                    swarms home, or delete the kernel while its ports are open.
//   Vex Corrin       once the third finding names the black-hat syndicate, a
//                    darknet relay sells a trace. The trace pins Vex Corrin
//                    and two escorts to one subnet; wiping Vex there decides
//                    the best ending.
//   The Mesh falls   when the Purgers quarantine kFallenShare of the subnets.
//
// Once World::ending is set endTurn stops; finalScore() says what it was worth.

#include "sim/battle.h"
#include "sim/world.h"

#include <string>
#include <vector>

namespace cr {

constexpr int kHandshakeGoal = 100;		///< research points to compile the handshake
constexpr int kStages = 4;				///< findings, the last one the handshake
constexpr int kFragmentCredits = 80;	///< an R&D Sandbox pays this per fragment
constexpr int kTracePrice = 2500;		///< a darknet relay's trace on Vex Corrin
constexpr int kVexBounty = 3000;
constexpr float kFallenShare = 0.85f;	///< of the subnets quarantined: the Mesh falls
constexpr int kPrimeRepair = 40;		///< hull Warden Prime mends a cycle, so lost fights do not wear it down

/// Research points at which finding `stage` (1..kStages) is published.
int stageThreshold(int stage);
const char* findingTitle(int stage);
const char* findingText(int stage);

/// The player's (or an AI's) rig, docked at an R&D Sandbox, hands in every
/// fragment it carries: credits, research, maybe a finding.
bool deliverFragments(World& w, int agent, std::string* why = nullptr);
/// Loads the compiled handshake into a rig docked at an R&D Sandbox.
bool loadHandshake(World& w, int agent, std::string* why = nullptr);

/// Overclocking at an R&D Sandbox: a weapon or module one mark up, to Mk III.
struct OverclockCost {
	int credits = 0;
	int fragments = 0;
};
OverclockCost overclockCost(int tier);
/// `module`: index into Agent::modules, else into Agent::mounts.
bool overclock(World& w, int agent, bool module, int index, std::string* why = nullptr);

/// Whether a darknet relay will sell the trace now (the rig docked at one).
bool canTrace(const World& w, int agent, std::string* why = nullptr);
/// Pins Vex Corrin and two escorts to a subnet; returns it, or -1.
int traceVex(World& w, int agent, std::string* why = nullptr);

/// The battle's unit for Warden Prime, or -1 if it is not in this fight.
int primeUnit(const Battle& b, const World& w);
/// Whether the player can broadcast the handshake in this battle now.
bool canHandshake(const World& w, const Battle& b, std::string* why = nullptr);
/// Broadcasts it: the fight stops (BattleOutcome::Handshake) and the
/// player must choose with endWar.
bool sendHandshake(World& w, Battle& b, std::string* why = nullptr);
/// After the handshake: reroute the swarms home, or delete the open kernel.
void endWar(World& w, bool terminate);

const char* endingTitle(Ending e);
/// The epilogue, with the player's part in it.
std::string epilogue(const World& w);
bool victory(Ending e);

struct ScoreLine {
	std::string label;
	int points = 0;
};
struct FinalScore {
	std::vector<ScoreLine> lines;
	int subtotal = 0;
	float multiplier = 1.f;		///< faster victories count more; a fallen Mesh counts half
	int total = 0;
	int rank = 0;				///< the player's place on the Ranger leaderboard, from 1
};
FinalScore finalScore(const World& w);

namespace detail {
/// Generation: Warden Prime in the Deep Subnet.
void spawnPrime(World& w);
/// Research from an AI Ranger's kill, or the player's delivery; publishes findings.
void addResearch(World& w, int points);
/// Warden Prime deleted: the war ends by force.
void primeDeleted(World& w, Agent* killer);
/// Vex Corrin wiped.
void vexDeleted(World& w, Agent* killer);
/// Code fragments for the player from the swarms deleted in a battle.
void battleFragments(World& w, const Battle& b);
/// End of turn: has the Mesh fallen?
void updateEndgame(World& w);
} // namespace detail

} // namespace cr
