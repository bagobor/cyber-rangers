#include "sim/contracts.h"
#include "sim/quest.h"
#include "sim/standing.h"

#include <doctest/doctest.h>

#include <algorithm>

using namespace cr;

namespace {

const std::vector<QuestDef>& quests()
{
	static const std::vector<QuestDef> all = [] {
		std::vector<std::string> errors;
		std::vector<QuestDef> q = loadQuests(CR_QUEST_DIR, &errors);
		for (const std::string& e : errors) FAIL_CHECK(e);
		return q;
	}();
	return all;
}

const QuestDef& quest(const std::string& id)
{
	for (const QuestDef& q : quests())
		if (q.id == id) return q;
	FAIL("no quest " << id);
	return quests().front();
}

/// A world with the quest on offer at the player's home hub, and the run started.
QuestRun begin(World& w, const QuestDef& q)
{
	std::vector<QuestOffer> offers;
	for (const QuestDef& d : quests()) offers.push_back(d.offer());
	w.questCatalogue = offers;
	// post it at the home hub by hand, so the test does not depend on the draw
	Contract c;
	c.id = w.nextContract++;
	c.kind = ContractKind::Quest;
	c.issuer = w.me().docked;
	c.quest = q.id;
	c.reward = q.reward;
	c.deadline = w.cycle + 20;
	w.contracts.push_back(c);
	QuestRun r;
	std::string why;
	REQUIRE_MESSAGE(startQuest(w, q, c.id, r, &why), why);
	return r;
}

/// Takes the available choice whose text starts with `prefix`.
void pick(QuestRun& r, const std::string& prefix)
{
	for (int c : questChoices(r))
		if (questChoiceText(r, c).rfind(prefix, 0) == 0) {
			REQUIRE(chooseQuest(r, c));
			return;
		}
	FAIL("no choice '" << prefix << "' at node " << r.def->nodes[size_t(r.node)].id);
}

} // namespace

TEST_CASE("every quest file parses and checks clean")
{
	REQUIRE(quests().size() >= 4);
	int hubs = 0, darknets = 0;
	for (const QuestDef& q : quests()) {
		INFO(q.id);
		const std::vector<std::string> issues = checkQuest(q);
		for (const std::string& i : issues) FAIL_CHECK(i);
		CHECK(q.reward > 0);
		CHECK_FALSE(q.blurb.empty());
		(q.where == ServerKind::Hub ? hubs : darknets)++;
	}
	CHECK(hubs >= 2);
	CHECK(darknets >= 2);
}

TEST_CASE("the parser reports the line it chokes on")
{
	QuestDef q;
	std::string error;
	CHECK_FALSE(parseQuest("quest x\ntitle X\nnode a\nText.\n* Go nowhere\n", q, &error));
	CHECK(error.find("line 5") == 0);
	CHECK_FALSE(parseQuest("quest x\ntitle X\nwhere moon\n", q, &error));
	CHECK(error.find("line 3") == 0);
	CHECK(parseQuest("quest x\ntitle X\nvar a 1 A\nnode a\nText {a}.\n* [a >= 1] Go | a+2 -> b\n* Stay -> a\nnode b\nend win\nDone.\n", q, &error));
	CHECK(checkQuest(q).empty());
	// a link to nowhere and an unknown counter
	REQUIRE(parseQuest("quest x\ntitle X\nnode a\nText.\n* Go | b+1 -> c\n", q, &error));
	CHECK(checkQuest(q).size() >= 3);	// unknown b, no node c, no win
}

TEST_CASE("every quest ends, and can be won and lost, under random play")
{
	for (const QuestDef& q : quests()) {
		INFO(q.id);
		int wins = 0, losses = 0;
		for (uint64_t seed = 1; seed <= 400; ++seed) {
			World w = generate(1);
			QuestRun r = begin(w, q);
			Rng pickRng(seed);
			int steps = 0;
			while (!r.over() && steps < 300) {
				const std::vector<int> open = questChoices(r);
				REQUIRE(!open.empty());
				chooseQuest(r, open[size_t(pickRng.below(int(open.size())))]);
				++steps;
			}
			CHECK(r.over());
			(r.outcome > 0 ? wins : losses)++;
		}
		CHECK(wins > 0);
		CHECK(losses > 0);
	}
}

TEST_CASE("the help desk con: a clean run pays the fee")
{
	World w = generate(1);
	w.standing.fill(0);	// Neutral everywhere: no standing bonus (standing.h)
	const QuestDef& q = quest("helpdesk_con");
	QuestRun r = begin(w, q);
	CHECK(questStatus(r) == "Trust 0   Suspicion 0   Minutes 9");
	CHECK(questText(r).find(w.servers[size_t(w.me().docked)].name) != std::string::npos);
	pick(r, "Open a ticket");
	pick(r, "Complain");
	CHECK(r.vars["trust"] == 2);
	pick(r, "Ask it to reset the root token");
	pick(r, "Give it the number");
	pick(r, "Wait for the approval");
	pick(r, "Rate it five stars");
	REQUIRE(r.over());
	CHECK(r.outcome == 1);
	const int credits = w.me().credits;
	finishQuest(w, r);
	CHECK(w.me().credits == credits + q.reward);
	CHECK(w.me().questsWon == 1);
	CHECK(std::find(w.questsDone.begin(), w.questsDone.end(), q.id) != w.questsDone.end());
	CHECK(contractsOf(w, w.player).empty());
	// a finished quest is never posted again
	for (int i = 0; i < int(w.servers.size()); ++i) postContracts(w, w.rng, i);
	for (const Contract& c : w.contracts) CHECK(c.quest != q.id);
}

TEST_CASE("conditions hide choices and rules end the run")
{
	World w = generate(1);
	QuestRun r = begin(w, quest("helpdesk_con"));
	pick(r, "Pose as an auditor");
	pick(r, "Threaten it");
	CHECK(r.vars["suspicion"] == 3);
	// not enough trust for the migration trick
	for (int c : questChoices(r)) CHECK(questChoiceText(r, c).find("migration") == std::string::npos);
	pick(r, "Ask for the token");
	CHECK(r.over());
	CHECK(r.outcome == -1);
	CHECK(r.def->nodes[size_t(r.node)].id == "busted");
}

TEST_CASE("a lost quest charges its penalty; jacking out loses")
{
	World w = generate(1);
	const QuestDef& q = quest("cell_404");
	QuestRun r = begin(w, q);
	jackOut(r);
	CHECK(r.outcome == -1);
	const int credits = w.me().credits;
	finishQuest(w, r);
	CHECK(w.me().credits == credits - q.penalty);
	CHECK(w.me().questsWon == 0);
}

TEST_CASE("the pump: profit is added to the fee")
{
	World w = generate(1);
	const QuestDef& q = quest("glint_pump");
	// play until a run sells at a profit, trying seeds for the dice
	bool won = false;
	for (uint64_t seed = 1; seed < 60 && !won; ++seed) {
		w = generate(seed);
		w.standing.fill(0);	// Neutral everywhere: no standing bonus (standing.h)
		QuestRun r = begin(w, q);
		pick(r, "Open the order book");
		pick(r, "Buy a lot");
		pick(r, "Buy a lot");
		while (!r.over()) {
			const std::string node = r.def->nodes[size_t(r.node)].id;
			if (node != "low" && r.vars["lots"] > 0) pick(r, "Sell a lot");
			else if (node != "low" && r.vars["cash"] > 1000) pick(r, "Close your books");
			else pick(r, "Wait a cycle");
		}
		if (r.outcome > 0) {
			won = true;
			CHECK(r.vars["pay"] == r.vars["cash"] - 1000);
			const int credits = w.me().credits;
			finishQuest(w, r);
			CHECK(w.me().credits == credits + q.reward + r.vars["pay"]);
		}
	}
	CHECK(won);
}

TEST_CASE("a quest's choices move standing, won or lost, and a relay reports to the subnet's owner")
{
	World w = generate(1);
	w.standing.fill(0);
	{	// a hub quest lost after a threat: the loss and the threat both count
		QuestRun r = begin(w, quest("helpdesk_con"));
		const Faction home = serverFaction(w, w.me().docked);
		REQUIRE(home != Faction::None);
		pick(r, "Pose as an auditor");
		pick(r, "Threaten it");
		pick(r, "Ask for the token");
		REQUIRE(r.outcome == -1);
		const QuestStanding st = questStanding(w, r);
		CHECK(st.faction == home);
		CHECK(st.delta == kStandQuestLost - 3);
		CHECK(questCredits(w, r) == -std::min(w.me().credits, r.def->penalty));
		finishQuest(w, r);
		CHECK(standingValue(w, home) == kStandQuestLost - 3);
	}
	{	// a darknet quest: no fee for the faction, only what it heard
		int relay = -1;
		for (int i = 0; i < int(w.servers.size()) && relay < 0; ++i)
			if (w.servers[size_t(i)].kind == ServerKind::Darknet && w.subnets[size_t(w.servers[size_t(i)].subnet)].owner != Faction::None) relay = i;
		REQUIRE(relay >= 0);
		const Faction owner = w.subnets[size_t(w.servers[size_t(relay)].subnet)].owner;
		const int before = standingValue(w, owner);
		QuestRun r = begin(w, quest("cell_404"));
		w.contracts.back().issuer = relay;
		pick(r, "Walk down the main corridor");
		pick(r, "Show it the printer driver");
		pick(r, "Pay an inmate");
		jackOut(r);
		const QuestStanding st = questStanding(w, r);
		CHECK(st.faction == owner);
		CHECK(st.delta == -2);
		finishQuest(w, r);
		CHECK(standingValue(w, owner) == before - 2);
	}
}

TEST_CASE("the console's payout matches what finishQuest pays")
{
	World w = generate(1);	// Friendly with the home hub's faction: jobs pay 10% more
	QuestRun r = begin(w, quest("helpdesk_con"));
	pick(r, "Open a ticket");
	pick(r, "Complain");
	pick(r, "Ask it to reset the root token");
	pick(r, "Give it the number");
	pick(r, "Wait for the approval");
	pick(r, "Rate it five stars");
	REQUIRE(r.outcome == 1);
	const int shown = questCredits(w, r);
	CHECK(shown > r.def->reward);
	const int credits = w.me().credits;
	finishQuest(w, r);
	CHECK(w.me().credits == credits + shown);
}
