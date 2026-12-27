#pragma once

// Save games: the whole World as text, between turns.
//
// A save holds everything a World holds, the random number generator's state
// included, so a loaded game plays on exactly as the saved one would have.
// Battles, rifts and console quests in progress are not saved: the game saves
// only on the map. A pending battle is saved and opens again after loading.
//
// The file starts with "cyber-rangers-save VERSION" and a one-line summary
// (readSaveInfo) that the load screen reads without parsing the rest. Older
// versions still load (a field they lack keeps its default); a newer one does
// not. When a struct in world.h gains a field, add it to save.cpp behind
// `a.version >= N` and raise kSaveVersion to N.
//
// Versions: 1 the first; 2 adds Agent::route; 3 adds wingmen (Agent::leader,
// wage and unpaid, Server::recruits); 4 adds the exchanges (Agent::deposit,
// debt, debtDue, tokens and tokenCost, World::tokenPrice and tokenHistory);
// 5 adds the player's charts (World::charts); 6 adds lost packets
// (Agent::salvage and recovering, World::fields); 7 adds tech tiers, hub
// development and the price log (Server::tech, project, progress, starved,
// playerFed, seenAt, seenBuy and seenSell); 8 adds the AI Rangers' shares of
// hub projects (Server::feeders, Agent::projectsBuilt); 9 adds Purger
// offensives and patched subnets (World::offensives, nextOffensive,
// Subnet::patched); 10 grades rifts F..SSS (Rift::grade in place of its mark:
// Mk I, II and III load as F, D and B); 11 adds Purger strains
// (Agent::strain; older swarms load as plain swarms); 12 adds energy cores
// (Agent::core; older rigs load with a Mk I, older hubs start selling them);
// 13 adds the dock snapshots a crash restores (World::snapshots; older saves
// start without any, and a crash before the next undock reboots the rig as it
// is at the nearest safe hub); 14 drops the snapshot's code fragments (a
// crash loses them with the rest of the hold); 15 adds faction standing
// (World::standing; older saves start the OS faction Friendly, the rest
// Neutral); 16 adds Carrier rifts and the prototype lab (Rift::kind,
// Agent::cores and blueprints; older rifts load as standard ones);
// 19 doubles the depth of every market (older ones double on load).

#include "sim/world.h"

#include <iosfwd>
#include <string>

namespace cr {

constexpr int kSaveVersion = 19;

/// What the load screen shows of a save.
struct SaveInfo {
	int version = 0;
	std::string handle;
	int cycle = 0;
	uint64_t seed = 0;
	int level = 1;
	int score = 0;
	NetworkSize network = NetworkSize::Standard;
	Pressure difficulty = Pressure::Standard;
	Ending ending = Ending::None;
	int64_t savedAt = 0;	///< seconds since 1970, from the caller
};

SaveInfo saveInfo(const World& w, int64_t savedAt = 0);

void writeSave(const World& w, std::ostream& out, int64_t savedAt = 0);
/// False (with `why`) on a damaged file or another version; `w` is untouched then.
bool readSave(std::istream& in, World& w, std::string* why = nullptr);
/// The summary line only.
bool readSaveInfo(std::istream& in, SaveInfo& info, std::string* why = nullptr);

bool saveToFile(const World& w, const std::string& path, int64_t savedAt = 0, std::string* why = nullptr);
bool loadFromFile(const std::string& path, World& w, std::string* why = nullptr);
bool readSaveInfoFile(const std::string& path, SaveInfo& info, std::string* why = nullptr);

namespace detail {
/// writeSave as an older version would have written it (tests).
void writeSaveVersion(const World& w, std::ostream& out, int version);
} // namespace detail

} // namespace cr
