#pragma once

// Sorties: the player flies the rig into the subnet it is in. Lost packets lie
// about a walled floor; the rig tows them to the gate while the alert rises and
// packs of rogue daemons come in from the edge. The fight is a rift's (flight.h).

#include "sim/rift.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cr {

// ---------------------------------------------------------------------------
// the sector (sortie_sector.cpp)
// ---------------------------------------------------------------------------

constexpr glm::vec2 kSectorHalf{ 60.f, 40.f };
constexpr float kFogReach = 14.f;		///< the rig uncovers the floor this far round it
constexpr float kSectorCell = 2.f;		///< the grid of the fog and of the ways round walls
constexpr int kSectorCols = int(2.f * kSectorHalf.x / kSectorCell), kSectorRows = int(2.f * kSectorHalf.y / kSectorCell);
constexpr float kGateRadius = 3.f;
constexpr int kFieldUnits = 20;			///< the most of a subnet's packet field on the floor at grade 0
constexpr int kFieldUnitsGrade = 2;		///< and more of it for each grade
constexpr int kFloorUnits = 12;			///< loose salvage tops the floor up to this

/// A few lost packets drifting together.
struct SortieCluster {
	enum class State : uint8_t { Floor, Towed, Banked };
	glm::vec2 pos{ 0.f };
	SalvageArray units{};
	bool loose = false;		///< not from the subnet's field: gone when left behind
	bool guarded = false;	///< a turret stands at `guard`
	glm::vec2 guard{ 0.f };
	State state = State::Floor;
	float hookIn = 0.f;		///< seconds until the rig can hook it again
	int count() const { return units[0] + units[1] + units[2] + units[3]; }
};

/// Where a server of the subnet stands.
struct SortieLandmark {
	int server = -1;
	glm::vec2 pos{ 0.f };
};

struct Sector {
	glm::vec2 gate{ 0.f };
	std::vector<SortieLandmark> landmarks;
	std::vector<SortieCluster> clusters;
	std::vector<FlightWall> walls;
	std::optional<glm::vec2> foundry;	///< Iron-Nodes only
};

/// The floor of a subnet this cycle. It draws from a stream of its own.
Sector makeSector(const World& w, int subnet);
/// The grid cell of a point, and its centre.
int sectorCell(glm::vec2 p);
glm::vec2 cellCentre(int cell);
/// Steps from each cell to `to`, -1 where walls close it off.
std::vector<int> sectorDistances(const std::vector<FlightWall>& walls, glm::vec2 to);
/// The next point on the way down `dist` from `from`.
glm::vec2 downhill(const std::vector<int>& dist, glm::vec2 from);

// ---------------------------------------------------------------------------
// the flight (sortie.cpp)
// ---------------------------------------------------------------------------

constexpr int kTowMax = 3;
constexpr float kTowDrag = 0.12f;		///< of the rig's speed, for each cluster in tow
constexpr float kHookReach = 1.6f;		///< how close the rig hooks a cluster
constexpr float kDropWait = 1.f;		///< seconds before a cluster shaken loose can be hooked again
constexpr float kGateHold = 1.5f;		///< seconds in the gate to leave
constexpr int kSortieRefill = 8;		///< cycles before a subnet can be flown again
constexpr int kAlertMax = 5;
constexpr float kAlertEvery = 30.f;		///< seconds between alert levels
constexpr float kPackEvery = 20.f;		///< and between packs at the top level
constexpr int kFoesMax = 24;			///< living daemons on the floor at once

// Iron-Nodes: the foundry
constexpr float kFoundryTime = 45.f;	///< seconds of work
constexpr float kFoundryReach = 12.f;	///< it works only with the rig this close
constexpr float kFoundryPad = 2.f;		///< how close the rig docks to start it
constexpr float kFoundryHull = 300.f;	///< at grade 0; grows as the daemons' hits do, and by half for each grade
constexpr float kFoundryCleans = 0.05f;	///< infection it takes off the subnet
constexpr int kPartUnits = 12;			///< the part's worth to a hub's project
constexpr int kPartStanding = 3;		///< with the owner of the subnet it came from
constexpr float kPartHull = 0.25f;		///< of the rig's hull, when the part goes into the rig

struct Foundry {
	enum class State : uint8_t { Idle, Working, Done, Lost } state = State::Idle;
	float done = 0.f;				///< seconds worked
	float hull = kFoundryHull;
};

struct SortieEvent {
	enum class Type : uint8_t { Hook, Drop, Bank, Alert, FoundryStart, FoundryDone, FoundryLost } type = Type::Hook;
	glm::vec2 pos{ 0.f };
};

struct Sortie {
	RiftRun fight;					///< the rig, the daemons, the shots and the outcome
	Sector sector;
	std::vector<int> tow;			///< cluster indices, the first hooked first
	SalvageArray banked{};			///< loaded into the hold at the gate
	SalvageArray bankedField{};		///< of them, from the subnet's field
	int holdFree = 0;
	float hook = kHookReach;		///< a Data Siphon reaches further
	bool leftGate = false;
	float gateTime = 0.f;			///< seconds in the gate since the rig came back to it
	float baseSpeed = 0.f;			///< with nothing in tow
	Foundry foundry;				///< at Sector::foundry, where there is one
	int alert = 0;
	float nextPack = kAlertEvery;	///< seconds until the alert climbs or, at the top, a pack comes
	std::vector<uint8_t> seen;		///< the cells the rig has uncovered
	std::vector<SortieEvent> events;	///< of the last sortieAdvance()
	bool finished = false;			///< written back to the World
	bool over() const { return fight.over(); }
};

/// Whether the player can fly in now; `why` gets the reason when not.
bool canSortie(const World& w, std::string* why = nullptr);
/// Cycles until the subnet can be flown again, 0 when it can.
int sortieReadyIn(const World& w, int subnet);
constexpr int kFrontGrades = 3;			///< grades a sector next to the Deep Subnet has over one far away
/// How hard its daemons are, 0 to 8, on the rift's scale: infection, dug-in Purgers, the war's
/// age and how near the Deep Subnet is, where the salvage is worth most. The rig does not count.
int sortieGrade(const World& w, int subnet);
/// Flies in: the rig leaves its dock. World::rng stays as it was.
Sortie startSortie(World& w);
/// One fixed step.
void sortieStep(Sortie& s, const RiftInput& in);
/// Steps as many fixed steps as `dt` holds (events gather across them).
void sortieAdvance(Sortie& s, const RiftInput& in, float dt);
/// Out from anywhere: the clusters in tow are lost and the hull takes a tenth.
void jackOutSortie(Sortie& s);
/// Ends the flight and writes its results to the World, once. A flight still running
/// counts as jacked out. A crash restores the rig and leaves the field as it was.
/// Afterwards World::sortieEnd says the cycle is due.
void finishSortie(World& w, Sortie& s);
/// Flies the rig for tests and measurements. It knows only the cells the rig uncovered.
/// With `foundry` it runs the foundry before its last trip to the gate.
RiftInput sortieAutopilot(const Sortie& s, bool foundry = false);

/// Where the part of a finished foundry goes.
enum class PartUse : uint8_t { Hub, Rig };
/// The hub the part would go to: the nearest one with a project, by jumps from `subnet`. -1: none.
int partHub(const World& w, int subnet);
/// Gives out the part World::sortieEnd owes the player. False, and still owed, when it cannot.
bool usePart(World& w, PartUse use, std::string* why = nullptr);
/// The daemons a pack brings, by RiftFoe: as the alert reaches a level, or `later` at the top.
/// A higher grade sends more of them; a foundry at work keeps some of the sentinels off.
std::array<int, kRiftFoes> packFor(int alert, bool later, int grade = 0, bool foundryWorks = false);

} // namespace cr
