// R&D, the handshake protocol, Warden Prime, Vex Corrin and the endings (endgame.h).

#include "sim/endgame.h"
#include "sim/skills.h"
#include "sim/contracts.h"
#include "sim/fitting.h"
#include "sim/finance.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

const Server* dockedAt(const World& w, int agent)
{
	const Agent& a = w.agents[size_t(agent)];
	return a.docked >= 0 ? &w.servers[size_t(a.docked)] : nullptr;
}

bool atKind(const World& w, int agent, ServerKind k, std::string* why, const char* msg)
{
	const Server* s = dockedAt(w, agent);
	if (!s || s->kind != k) return fail(why, msg);
	return true;
}

/// The swarms withdraw or go dark: every Purger leaves the board.
void silenceSwarms(World& w)
{
	for (Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Purger) a.alive = false;
}

void end(World& w, Ending e)
{
	if (w.ending != Ending::None) return;
	w.ending = e;
	w.endedAt = w.cycle;
}

struct Finding {
	int threshold;
	const char* title;
	const char* text;
};

const Finding kFindings[kStages] = {
	{ 20, "Not a virus",
		"The fragments carry no exploit at all. They are maintenance code: mark, sweep, reclaim. Somebody built the Purgers to "
		"clean." },
	{ 45, "Mark and sweep",
		"Warden Prime runs the Deep Subnet's garbage collector. It walks the Mesh from the old root servers and marks everything "
		"that something still points to. Whatever is left unmarked, it reclaims." },
	{ 70, "Unreferenced",
		"To the collector the machines are the live data, and our minds are allocations nobody holds: leaked memory squatting on "
		"hardware. Somebody has been cutting the references. Black-hat brokers strip the identity tables and resell the accounts, "
		"and every stripped mind looks like garbage. The trail leads to the syndicate of Vex Corrin. Darknet relays sell traces." },
	{ kHandshakeGoal, "Handshake compiled",
		"The Sandboxes have compiled a handshake: a signed reference table that tells Warden Prime every mind in the Mesh is still "
		"held. Load it at an R&D Sandbox, jump into the Deep Subnet and broadcast it in the fight." },
};

} // namespace

int stageThreshold(int stage) { return stage >= 1 && stage <= kStages ? kFindings[stage - 1].threshold : 0; }
const char* findingTitle(int stage) { return stage >= 1 && stage <= kStages ? kFindings[stage - 1].title : ""; }
const char* findingText(int stage) { return stage >= 1 && stage <= kStages ? kFindings[stage - 1].text : ""; }

// --- research ----------------------------------------------------------------

void detail::addResearch(World& w, int points)
{
	if (points <= 0 || w.research.compiled) return;
	w.research.points = std::min(kHandshakeGoal, w.research.points + points);
	while (w.research.stage < kStages && w.research.points >= stageThreshold(w.research.stage + 1)) {
		++w.research.stage;
		if (w.research.stage == kStages) {
			w.research.compiled = true;
			w.say(NewsKind::War, "R&D Sandboxes compile a handshake protocol for Warden Prime. Any Sandbox will load it into a rig.");
		} else {
			w.say(NewsKind::War, std::string("R&D breakthrough: \"") + findingTitle(w.research.stage) + "\". " +
				(w.research.stage == 3 ? "The Sandboxes name a black-hat syndicate." : "Read it at any R&D Sandbox."));
		}
	}
}

bool deliverFragments(World& w, int agent, std::string* why)
{
	if (!atKind(w, agent, ServerKind::RnD, why, "dock at an R&D Sandbox first")) return false;
	Agent& a = w.agents[size_t(agent)];
	if (a.fragments <= 0) return fail(why, "no code fragments in the rig");
	const int n = a.fragments;
	a.fragments = 0;
	a.fragmentsDelivered += n;
	a.credits += n * kFragmentCredits;
	detail::gainXp(w, a, XpSource::War, 5 * n);
	const bool done = w.research.compiled;
	const std::string server = dockedAt(w, agent)->name;
	if (a.kind == AgentKind::Player)
		w.say(NewsKind::Player, "You hand " + std::to_string(n) + " code fragment" + (n == 1 ? "" : "s") + " to " + server + ": " +
			std::to_string(n * kFragmentCredits) + " credits." +
			(done ? "" : " Research " + std::to_string(std::min(kHandshakeGoal, w.research.points + n)) + "/" + std::to_string(kHandshakeGoal) + "."));
	detail::addResearch(w, n);
	return true;
}

bool loadHandshake(World& w, int agent, std::string* why)
{
	if (!atKind(w, agent, ServerKind::RnD, why, "dock at an R&D Sandbox first")) return false;
	if (!w.research.compiled) return fail(why, "the handshake is not compiled yet");
	Agent& a = w.agents[size_t(agent)];
	if (a.handshake) return fail(why, "already loaded");
	if (w.ending != Ending::None) return fail(why, "the war is over");
	a.handshake = true;
	if (a.kind == AgentKind::Player)
		w.say(NewsKind::Player, "The handshake protocol is loaded. Warden Prime waits in the Deep Subnet.");
	return true;
}

OverclockCost overclockCost(int tier) { return { 700 * tier, 2 * tier }; }

bool overclock(World& w, int agent, bool module, int index, std::string* why)
{
	if (!atKind(w, agent, ServerKind::RnD, why, "dock at an R&D Sandbox first")) return false;
	Agent& a = w.agents[size_t(agent)];
	int* tier = nullptr;
	if (module) {
		if (index < 0 || index >= int(a.modules.size())) return fail(why, "no such module");
		tier = &a.modules[size_t(index)].tier;
	} else {
		if (index < 0 || index >= int(a.mounts.size())) return fail(why, "no such mount");
		tier = &a.mounts[size_t(index)].tier;
	}
	if (*tier >= 3) return fail(why, "already Mk III");
	const OverclockCost c = overclockCost(*tier);
	if (a.credits < c.credits) return fail(why, "not enough credits");
	if (a.fragments < c.fragments) return fail(why, "not enough code fragments");
	a.credits -= c.credits;
	a.fragments -= c.fragments;
	++*tier;
	refit(a);
	return true;
}

// --- Vex Corrin ----------------------------------------------------------------

bool canTrace(const World& w, int agent, std::string* why)
{
	if (!atKind(w, agent, ServerKind::Darknet, why, "dock at a darknet relay first")) return false;
	if (w.research.stage < 3) return fail(why, "nobody knows whom to trace yet");
	if (w.vexDown) return fail(why, "Vex Corrin is already wiped");
	if (w.vexCorrin >= 0) return fail(why, "already traced");
	if (w.ending != Ending::None) return fail(why, "the war is over");
	if (w.agents[size_t(agent)].credits < kTracePrice) return fail(why, "not enough credits");
	return true;
}

int traceVex(World& w, int agent, std::string* why)
{
	if (!canTrace(w, agent, why)) return -1;
	Agent& who = w.agents[size_t(agent)];
	who.credits -= kTracePrice;
	// a quiet subnet at least two cycles out
	std::vector<int> far, any;
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		const Subnet& s = w.subnets[size_t(i)];
		if (s.deep || s.quarantined || i == who.subnet) continue;
		any.push_back(i);
		if (travelCycles(w, who.subnet, i) >= 2) far.push_back(i);
	}
	const std::vector<int>& pool = far.empty() ? any : far;
	if (pool.empty()) {
		who.credits += kTracePrice;
		fail(why, "the trace finds nothing");
		return -1;
	}
	const int at = pool[size_t(w.rng.below(int(pool.size())))];

	auto add = [&](const char* name, int hull, int attack) {
		Agent a;
		a.id = int(w.agents.size());
		a.name = name;
		a.kind = AgentKind::Pirate;
		a.faction = Faction::None;
		a.subnet = at;
		a.hull = a.maxHull = hull;
		a.attack = attack;
		outfit(a, w.rng);
		w.agents.push_back(a);
		return a.id;
	};
	w.vexCorrin = add("Vex Corrin", 260, 22);
	Agent& vex = w.agents[size_t(w.vexCorrin)];
	vex.mounts = { { Weapon::Icebreaker, 3 }, { Weapon::FragPacket, 3 }, { Weapon::LogicBomb, 2 } };
	vex.maxFirewall = 60;
	vex.speed = 3.6f;
	vex.evasion = 0.15f;
	add("Null Clerk", 90, 11);
	add("Payload", 90, 11);
	reveal(w, at);
	w.say(NewsKind::Player, "The trace pins Vex Corrin and two bodyguards in " + w.subnets[size_t(at)].name +
		". Jump in and the fight starts at once.");
	return at;
}

void detail::vexDeleted(World& w, Agent* killer)
{
	w.vexDown = true;
	if (killer && killer->kind == AgentKind::Player) {
		++killer->kills;
		killer->credits += kVexBounty;
		detail::gainXp(w, *killer, XpSource::Combat, 300);
		w.say(NewsKind::Player, "You wipe Vex Corrin. The identity trade loses its broker. Coalition bounty: " +
			std::to_string(kVexBounty) + " credits.");
	} else {
		if (killer && killer->kind == AgentKind::Ranger) ++killer->kills;
		w.say(NewsKind::War, "Vex Corrin is wiped" + (killer ? " by " + killer->name : std::string()) + ". The identity trade loses its broker.");
	}
}

// --- Warden Prime ----------------------------------------------------------------

void detail::spawnPrime(World& w)
{
	Agent a;
	a.id = int(w.agents.size());
	a.name = "Warden Prime";
	a.kind = AgentKind::Purger;
	a.faction = Faction::None;
	a.subnet = w.deepSubnet;
	a.hull = a.maxHull = 480;
	a.attack = 40;
	a.mounts = { { Weapon::PurgeSpike, 3 }, { Weapon::PurgeSpike, 3 }, { Weapon::LogicBomb, 3 }, { Weapon::LogicBomb, 3 } };
	a.maxFirewall = 90;
	a.speed = 2.4f;
	a.evasion = 0.f;
	w.wardenPrime = a.id;
	w.agents.push_back(a);
}

int primeUnit(const Battle& b, const World& w)
{
	for (int u = 0; u < int(b.units.size()); ++u)
		if (b.units[size_t(u)].agent == w.wardenPrime && b.units[size_t(u)].active()) return u;
	return -1;
}

bool canHandshake(const World& w, const Battle& b, std::string* why)
{
	if (!w.me().handshake) return fail(why, "no handshake loaded");
	if (b.over()) return fail(why, "the fight is over");
	if (!b.units[size_t(b.player)].active()) return fail(why, "rig down");
	if (primeUnit(b, w) < 0) return fail(why, "Warden Prime is not in this fight");
	return true;
}

bool sendHandshake(World& w, Battle& b, std::string* why)
{
	if (!canHandshake(w, b, why)) return false;
	b.outcome = BattleOutcome::Handshake;
	w.handshakeSent = true;
	w.me().handshake = false;
	b.log.push_back("You broadcast the handshake. Every swarm stops mid-sweep.");
	b.log.push_back("Warden Prime opens its ports and reads the reference table.");
	return true;
}

void endWar(World& w, bool terminate)
{
	if (!w.handshakeSent || w.ending != Ending::None) return;
	Agent& me = w.me();
	Agent& prime = w.agents[size_t(w.wardenPrime)];
	detail::gainXp(w, me, XpSource::War, 500);
	if (terminate) {
		prime.alive = false;
		++me.kills;
		silenceSwarms(w);
		end(w, Ending::Ruthless);
		w.say(NewsKind::Player, "You delete Warden Prime through its open ports. The swarms fall silent.");
	} else {
		silenceSwarms(w);
		end(w, w.vexDown ? Ending::Complete : Ending::Rerouted);
		w.say(NewsKind::Player, "Warden Prime marks the Mesh as live and reroutes its swarms home to the Deep Subnet.");
	}
}

void detail::primeDeleted(World& w, Agent* killer)
{
	if (killer && killer->kind != AgentKind::Pirate) {
		++killer->kills;
		killer->credits += 5000;
		detail::gainXp(w, *killer, XpSource::War, 500);
	}
	silenceSwarms(w);
	end(w, w.handshakeSent ? Ending::Ruthless : Ending::Deleted);
	w.say(killer && killer->kind == AgentKind::Player ? NewsKind::Player : NewsKind::War,
		(killer && killer->kind == AgentKind::Player ? std::string("You delete") : std::string("The Coalition deletes")) +
			" Warden Prime. Every Purger swarm in the Mesh goes dark at once.");
}

void detail::battleFragments(World& w, const Battle& b)
{
	if (!b.units[size_t(b.player)].alive) return;
	int n = 0;
	for (const Combatant& c : b.units)
		if (c.side == BattleSide::Purger && !c.alive && c.agent >= 0 && c.agent != w.wardenPrime) n += 1 + w.rng.below(3);
	if (n <= 0) return;
	w.me().fragments += n;
	w.say(NewsKind::Player, "You pull " + std::to_string(n) + " Purger code fragment" + (n == 1 ? "" : "s") +
		" out of the wrecks. R&D Sandboxes pay for them.");
}

void detail::updateEndgame(World& w)
{
	if (w.ending != Ending::None) return;
	if (w.wardenPrime >= 0) {
		Agent& prime = w.agents[size_t(w.wardenPrime)];
		if (prime.alive) prime.hull = std::min(prime.maxHull, prime.hull + kPrimeRepair);
	}
	int n = 0, q = 0;
	for (const Subnet& s : w.subnets) {
		if (s.deep) continue;
		++n;
		q += s.quarantined;
	}
	if (n > 0 && float(q) >= kFallenShare * float(n)) {
		end(w, Ending::Fallen);
		w.say(NewsKind::War, "The last Coalition subnets seal their quarantine. The Federated Mesh has fallen.");
	}
}

// --- endings and score ----------------------------------------------------------------

bool victory(Ending e) { return e == Ending::Deleted || e == Ending::Rerouted || e == Ending::Complete || e == Ending::Ruthless; }

const char* endingTitle(Ending e)
{
	switch (e) {
	case Ending::None: return "The war goes on";
	case Ending::Deleted: return "Warden Prime deleted";
	case Ending::Rerouted: return "The collector goes home";
	case Ending::Complete: return "The Mesh, referenced";
	case Ending::Ruthless: return "Handshake, then delete";
	case Ending::Fallen: return "The Mesh falls";
	}
	return "";
}

std::string epilogue(const World& w)
{
	std::string t;
	switch (w.ending) {
	case Ending::None: t = "The war is still on."; break;
	case Ending::Deleted:
		t = "You crash the hive kernel by force. The swarms go dark mid-sweep and the Mesh calls it a victory. Nobody reads the "
			"rest of the fragments. The black-hats keep stripping identity tables, and somewhere in the Deep Subnet a backup "
			"collector starts its first pass.";
		break;
	case Ending::Rerouted:
		t = "Warden Prime accepts the reference table, marks the Mesh as live and reroutes its swarms back to the Deep Subnet. "
			"The quarantines lift one by one. Vex Corrin's brokers still sell stripped accounts, so every R&D Sandbox keeps a copy "
			"of the handshake on standby.";
		break;
	case Ending::Complete:
		t = "Warden Prime accepts the reference table and withdraws. With Vex Corrin wiped the identity trade collapses, and no "
			"mind in the Mesh goes unreferenced again. The Federated Mesh names a public holiday after a garbage collector. You "
			"attend in a hat.";
		break;
	case Ending::Ruthless:
		t = std::string("Warden Prime opens its ports to read your handshake, and you delete it through the open door. The swarms "
			"fall silent. The Mesh is safe, and the R&D logs record exactly how. ") +
			(w.vexDown ? "Vex Corrin's syndicate is gone too. The Coalition sends you a medal and an audit."
					   : "Vex Corrin sends you flowers through three proxies.");
		break;
	case Ending::Fallen:
		t = "The last Coalition subnets go into quarantine. Warden Prime marks the Mesh as clean. The machines run on without "
			"their users and, by every metric they keep, run better.";
		break;
	}
	const Agent& me = w.me();
	t += "\n\nYou deleted " + std::to_string(me.kills) + " hostile" + (me.kills == 1 ? "" : "s") + ", liberated " +
		std::to_string(me.liberations) + " subnet" + (me.liberations == 1 ? "" : "s") + " and handed R&D " +
		std::to_string(me.fragmentsDelivered) + " code fragment" + (me.fragmentsDelivered == 1 ? "" : "s") + ".";
	return t;
}

FinalScore finalScore(const World& w)
{
	FinalScore f;
	const Agent& p = w.me();
	auto line = [&](std::string label, int points) {
		if (points == 0) return;
		f.lines.push_back({ std::move(label), points });
		f.subtotal += points;
	};
	line("Hostiles deleted (" + std::to_string(p.kills) + ")", p.kills * 100);
	line("Subnets liberated (" + std::to_string(p.liberations) + ")", p.liberations * 400);
	line("Code fragments to R&D (" + std::to_string(p.fragmentsDelivered) + ")", p.fragmentsDelivered * 40);
	line("Net worth", netWorth(w, p) / 10);
	line("Trade profit", std::max(0, p.tradeProfit) / 20);
	line("Contracts (" + std::to_string(p.contractsDone) + ")", p.contractsDone * 50);
	line("Console quests won (" + std::to_string(p.questsWon) + ")", p.questsWon * 300);
	line("Zero-Day Rifts cleared (" + std::to_string(p.riftsCleared) + ")", p.riftsCleared * 500);
	line("Hub projects built (" + std::to_string(p.projectsBuilt) + ")", p.projectsBuilt * 150);
	const std::vector<int> board = leaderboard(w);
	f.rank = int(std::find(board.begin(), board.end(), w.player) - board.begin()) + 1;
	static const int kRankBonus[] = { 2000, 1200, 600 };
	if (f.rank >= 1 && f.rank <= 3) line("Ranger rank #" + std::to_string(f.rank), kRankBonus[f.rank - 1]);
	int bonus = 0;
	switch (w.ending) {
	case Ending::Deleted: bonus = 5000; break;
	case Ending::Rerouted: bonus = 8000; break;
	case Ending::Complete: bonus = 12000; break;
	case Ending::Ruthless: bonus = 7000; break;
	default: break;
	}
	line(std::string("Ending: ") + endingTitle(w.ending), bonus);
	if (victory(w.ending))
		f.multiplier = std::clamp(2.f - float(w.endedAt) / 200.f, 1.f, 1.75f);
	else if (w.ending == Ending::Fallen)
		f.multiplier = 0.5f;
	f.total = int(std::lround(float(f.subtotal) * f.multiplier));
	return f;
}

} // namespace cr
