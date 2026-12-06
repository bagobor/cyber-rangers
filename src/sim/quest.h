#pragma once

// Console text quests: branching text adventures a server admin hands out as
// a contract. Each one is a plain-text .quest file in data/quests:
//
//   quest lobby_con                  id, once per file
//   title The Auditor Who Wasn't
//   where hub                        hub or darknet: which boards post it
//   reward 1500                      credits for a win (plus the var `pay`, if any)
//                                    the var `standing` adds to the faction standing
//                                    the outcome moves, won or lost; at a darknet
//                                    relay it goes to the subnet's owner (standing.h)
//   penalty 200                      credits lost on a loss (optional)
//   blurb One line for the job board.
//   var trust 0 Trust                a counter shown on the console
//   hidden met_admin 0               one that is not shown
//   rule suspicion >= 4 -> busted    checked after every step, first match wins
//
//   node start                       the first node is where the quest begins
//   do minutes-1                     effects on entering (optional)
//   Text of the node. {trust}, {server}, {subnet}, {player} are filled in.
//   A blank line starts a new paragraph.
//   * Claim to be an auditor | trust+1 minutes-1 -> auditor
//   * [trust >= 2 & minutes > 0] Ask for the token -> token
//   * Brute-force it -> vault 40% alarm     a roll: 40% vault, else alarm
//
//   node busted
//   end lose                         end win or end lose: the quest is over
//   Text of the ending.
//
// Lines starting with # are comments. checkQuest() finds broken links,
// unknown counters and dead ends; tests run it on every file.

#include "sim/world.h"

#include <map>
#include <string>
#include <vector>

namespace cr {

struct QuestCond {
	std::string var;
	enum class Op : uint8_t { Ge, Le, Gt, Lt, Eq, Ne } op = Op::Ge;
	int value = 0;
};

struct QuestEffect {
	std::string var;
	char op = '+';		///< + - =
	int value = 0;
};

struct QuestChoice {
	std::vector<QuestCond> when;
	std::string text;
	std::vector<QuestEffect> effects;
	std::string go;
	int chance = 100;	///< percent to go to `go`, else to `otherwise`
	std::string otherwise;
	int line = 0;
};

struct QuestNode {
	std::string id;
	std::string text;
	std::vector<QuestEffect> enter;
	std::vector<QuestChoice> choices;
	int end = 0;		///< 1 win, -1 lose, 0 not an ending
	int line = 0;
};

struct QuestVar {
	std::string name;
	std::string label;	///< empty: hidden
	int start = 0;
};

struct QuestRule {
	std::vector<QuestCond> when;
	std::string go;
	int line = 0;
};

struct QuestDef {
	std::string id;
	std::string title;
	std::string blurb;
	ServerKind where = ServerKind::Hub;
	int reward = 0;
	int penalty = 0;
	std::vector<QuestVar> vars;
	std::vector<QuestRule> rules;
	std::vector<QuestNode> nodes;

	int node(const std::string& id) const;
	QuestOffer offer() const { return { id, title, blurb, where, reward }; }
};

/// Parses one .quest file. False with "line N: what" in `error`.
bool parseQuest(const std::string& text, QuestDef& out, std::string* error = nullptr);
/// Every .quest file in a folder, sorted by id. Files that fail to parse are
/// skipped and reported in `errors`.
std::vector<QuestDef> loadQuests(const std::string& dir, std::vector<std::string>* errors = nullptr);
/// What is wrong with a quest: links to missing nodes, unknown counters, nodes
/// with no way on, nodes nothing reaches, no winning end. Empty when sound.
std::vector<std::string> checkQuest(const QuestDef& q);

/// A quest being played.
struct QuestRun {
	const QuestDef* def = nullptr;
	int contract = -1;			///< the contract id it pays out
	int node = 0;
	std::map<std::string, int> vars;
	std::map<std::string, std::string> names;	///< server, subnet, player
	Rng rng{ 1 };
	std::string echo;			///< the last choice taken, shown above the text
	int outcome = 0;			///< 1 won, -1 lost
	bool over() const { return outcome != 0; }
};

/// Opens the console for a quest contract the player holds (or takes now,
/// if it is on the board where the player is docked). Uses the World's rng once.
bool startQuest(World& w, const QuestDef& def, int contract, QuestRun& out, std::string* why = nullptr);
/// The current node's text with counters and names filled in.
std::string questText(const QuestRun& r);
/// Indices into the node's choices that can be taken now.
std::vector<int> questChoices(const QuestRun& r);
std::string questChoiceText(const QuestRun& r, int choice);
/// "Trust 2   Suspicion 1   Minutes 7"
std::string questStatus(const QuestRun& r);
/// Takes a choice (an index from questChoices). False if it is not available.
bool chooseQuest(QuestRun& r, int choice);
/// Gives up: the quest is lost.
void jackOut(QuestRun& r);
/// What the run's outcome pays the player in credits, or costs as a negative
/// number (a run not yet over counts as lost).
int questCredits(const World& w, const QuestRun& r);
struct QuestStanding {
	Faction faction = Faction::None;
	int delta = 0;
};
/// How the run's outcome moves the player's standing. At a hub the hub's
/// faction gives kStandQuestWon or kStandQuestLost plus the var `standing`;
/// at a darknet relay the owner of its subnet hears only of the var.
QuestStanding questStanding(const World& w, const QuestRun& r);
/// Pays or charges the outcome, moves standing, records the quest as done and
/// closes the contract.
void finishQuest(World& w, QuestRun& r);

} // namespace cr
