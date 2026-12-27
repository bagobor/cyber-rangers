#pragma once

// Contracts: the jobs hubs and darknet relays post.
//
//   Delivery  carry sealed packages to a server by a deadline (hubs);
//   Smuggle   the same with contraband: Coalition security may scan the hold
//             in any subnet it guards, and a scan costs the package and a fine
//             (darknet relays);
//   Bounty    delete swarms, anywhere or in one subnet, by a deadline (hubs);
//   Quest     a console text quest, run at once at the server (quest.h).
//
// The player and AI Rangers take them off the same boards, so a job you leave
// may be gone the next time you dock. Boards repost every 15 cycles, with the
// shops. Up to kMaxContracts at a time; a held package takes hold space.

#include "sim/world.h"

#include <string>
#include <vector>

namespace cr {

constexpr int kMaxContracts = 3;
/// Experience for a finished contract (a smuggling run counts as Darknet).
constexpr int kContractXp = 100;
constexpr int kSmuggleXp = 130;
/// The chance that Coalition security scans a smuggler's hold in a subnet it guards: this much
/// for each daemon there, up to the limit. The rig faces it once in a subnet it flies through
/// and each cycle it stays in one, unless it sits docked at a relay.
constexpr float kScanPerDaemon = 0.04f;
constexpr float kScanLimit = 0.12f;

const char* contractKindName(ContractKind k);

/// Cycles from one subnet to another along the fastest route, the Deep Subnet
/// and quarantined subnets avoided; -1 when there is no way. `rig` speeds it up.
int travelCycles(const World& w, int from, int to, const Agent* rig = nullptr);

/// Posts a fresh board at a hub or darknet relay, dropping its old offers.
void postContracts(World& w, Rng& rng, int server);
/// Sets the quests servers may post and puts a few on boards now.
void setQuestCatalogue(World& w, std::vector<QuestOffer> quests);
const QuestOffer* questOffer(const World& w, const std::string& id);

/// Index into World::contracts of the contract with this id, or -1.
int findContract(const World& w, int id);
/// Indices of the offers on a server's board.
std::vector<int> offersAt(const World& w, int server);
/// Indices of the contracts an agent holds.
std::vector<int> contractsOf(const World& w, int agent);

/// "Delivery to Lumvex Hub"
std::string contractTitle(const World& w, const Contract& c);
/// What to do and how far along it is: "Carry 8 sealed units to Lumvex Hub in Lumvex, 4 cycles
/// away. Due C014." The trip is contractOutlook()'s.
std::string contractLine(const World& w, const Contract& c);

/// The subnet a contract leads to: a delivery's or smuggling run's server's, a bounty's own
/// when it names one; -1 for a bounty anywhere and for a quest.
int contractSubnet(const World& w, const Contract& c);
/// How a contract stands for its holder, from where the rig is now (for an offer: for the
/// player, from the server that posts it). The player's trip is the one PLOT ROUTE flies
/// (findRoute: charted subnets, around swarms), the route under way when it leads there, or
/// the one jump JUMP HERE flies when the subnet is linked to where the rig is or lands.
/// An offer's trip and an AI's are the network's shortest way (travelCycles).
struct ContractOutlook {
	int subnet = -1;	///< contractSubnet()
	int away = -1;		///< cycles to get there, a leg being flown included: 0 there, -1 with no way in or nowhere to go
	bool charted = true;	///< false: the player holds it and has no charted route there; `away` is then the network's shortest way
	bool timed = true;	///< false for a quest, which has no deadline
	int left = 0;		///< cycles until the deadline; its own cycle still counts, so 0 is the last chance
	int spare = 0;		///< cycles left over once the trip is made; negative: the rig cannot make it
};
ContractOutlook contractOutlook(const World& w, const Contract& c);

/// Takes an offer from the board of the server the agent is docked at. A
/// delivery loads its sealed packages; a quest contract waits for the console
/// (startQuest in quest.h).
bool acceptContract(World& w, int agent, int id, std::string* why = nullptr);
/// Drops a held contract; its packages are lost.
bool abandonContract(World& w, int agent, int id, std::string* why = nullptr);

/// Deliveries done by docking at the target, bounties met, deadlines missed and
/// security scans of smuggled packages. endTurn runs it; docking and battles
/// pay out at once. The player's payouts and failures go to World::settled
/// for the screen.
void checkContracts(World& w);

} // namespace cr
