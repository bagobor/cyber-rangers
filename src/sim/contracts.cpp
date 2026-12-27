#include "sim/contracts.h"
#include "sim/skills.h"
#include "sim/standing.h"
#include "sim/internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <queue>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

std::string cycleName(int c)
{
	char buf[16];
	std::snprintf(buf, sizeof buf, "C%03d", c);
	return buf;
}

std::string serverWhere(const World& w, int server)
{
	const Server& s = w.servers[size_t(server)];
	return s.name + " in " + w.subnets[size_t(s.subnet)].name;
}

/// Where the agent will be when it can act: its destination while it travels.
int whereNow(const Agent& a) { return a.travelling() ? a.destination : a.subnet; }

bool open(const World& w, int subnet)
{
	const Subnet& s = w.subnets[size_t(subnet)];
	return !s.deep && !s.quarantined;
}

void addOffer(World& w, Contract c)
{
	c.id = w.nextContract++;
	w.contracts.push_back(std::move(c));
}

/// Contract pay grows with the posting server's tech tier, a gentler step
/// than the shops' (fitting.cpp, kTierPrice), so late jobs keep up with prices.
float tierPay(const World& w, int server)
{
	constexpr float kTierPay[3] = { 1.f, 1.6f, 2.5f };
	return kTierPay[std::clamp(w.servers[size_t(server)].tech, 1, 3) - 1];
}

int roundPay(float credits) { return int(credits) / 10 * 10; }

/// Pays a finished contract and takes it off the list.
void complete(World& w, size_t index)
{
	Contract c = w.contracts[index];
	w.contracts.erase(w.contracts.begin() + std::ptrdiff_t(index));
	Agent& a = w.agents[size_t(c.holder)];
	const int reward = int(std::lround(float(jobPay(w, a, c)) * rewardFactor(a)));
	a.credits += reward;
	++a.contractsDone;
	const int xp = c.kind == ContractKind::Smuggle ? kSmuggleXp : kContractXp;
	detail::gainXp(w, a, c.kind == ContractKind::Smuggle ? XpSource::Darknet : XpSource::Contracts, xp);
	if (c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle) a.sealed = std::max(0, a.sealed - c.amount);
	const std::string pay = std::to_string(reward) + " credits";
	if (a.kind == AgentKind::Player) {
		w.say(NewsKind::Player, "Contract done: " + contractTitle(w, c) + ". " + pay + " paid.");
		// the issuer thanks you; a smuggling run is a mark against the hub that took the goods
		const int at = c.kind == ContractKind::Smuggle ? c.target : c.issuer;
		const int delta = c.kind == ContractKind::Smuggle ? kStandSmuggled : c.kind == ContractKind::Bounty ? kStandBounty : kStandDelivery;
		const Faction f = serverFaction(w, at);
		w.settled.push_back({ contractTitle(w, c), c.kind, reward, xp, a.docked, f, f == Faction::None ? 0 : delta });
		detail::shiftStandingAt(w, at, delta);
	}
	else
		w.say(NewsKind::Ranger, a.name + " completes a " + contractKindName(c.kind) + " contract for " + pay + ".");
}

/// Ends a held contract unpaid; its packages are lost. The player's screen
/// hears of it unless they dropped it themselves (`tell`). `caught` is who
/// else thinks less of them for it, by `caughtDelta`.
void failContract(World& w, size_t index, const std::string& reason, bool tell = true, Faction caught = Faction::None,
	int caughtDelta = 0)
{
	Contract c = w.contracts[index];
	w.contracts.erase(w.contracts.begin() + std::ptrdiff_t(index));
	Agent& a = w.agents[size_t(c.holder)];
	if (c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle) a.sealed = std::max(0, a.sealed - c.amount);
	if (a.kind == AgentKind::Player) {
		w.say(NewsKind::Player, "Contract failed: " + contractTitle(w, c) + ". " + reason);
		const Faction f = serverFaction(w, c.issuer);
		const int delta = f == Faction::None ? 0 : kStandFailed;
		if (tell)
			w.settled.push_back({ contractTitle(w, c), c.kind, 0, 0, a.docked, caught != Faction::None ? caught : f,
				caught != Faction::None ? caughtDelta : delta, reason });
		detail::shiftStandingAt(w, c.issuer, kStandFailed);
	}
}

/// A quest from the catalogue that fits this kind of server and is free to post.
const QuestOffer* freeQuest(const World& w, Rng& rng, ServerKind where)
{
	std::vector<const QuestOffer*> pool;
	for (const QuestOffer& q : w.questCatalogue) {
		if (q.where != where) continue;
		if (std::find(w.questsDone.begin(), w.questsDone.end(), q.id) != w.questsDone.end()) continue;
		if (std::any_of(w.contracts.begin(), w.contracts.end(), [&](const Contract& c) { return c.quest == q.id; })) continue;
		pool.push_back(&q);
	}
	return pool.empty() ? nullptr : pool[size_t(rng.below(int(pool.size())))];
}

void postQuest(World& w, Rng& rng, int server)
{
	const QuestOffer* q = freeQuest(w, rng, w.servers[size_t(server)].kind);
	if (!q) return;
	Contract c;
	c.kind = ContractKind::Quest;
	c.issuer = server;
	c.quest = q->id;
	c.reward = q->reward;
	c.deadline = w.cycle + 20;
	addOffer(w, c);
}

/// Delivery or smuggling run from `server` to a server 2..8 cycles away.
void postRun(World& w, Rng& rng, int server, bool smuggle)
{
	const int from = w.servers[size_t(server)].subnet;
	std::vector<std::pair<int, int>> targets;	// server, cycles
	for (int i = 0; i < int(w.servers.size()); ++i) {
		const Server& t = w.servers[size_t(i)];
		if (t.subnet == from || !open(w, t.subnet)) continue;
		if (smuggle ? t.kind != ServerKind::Hub : t.kind == ServerKind::Darknet) continue;
		const int cycles = travelCycles(w, from, t.subnet);
		if (cycles >= 2 && cycles <= 8) targets.push_back({ i, cycles });
	}
	if (targets.empty()) return;
	const auto [target, cycles] = targets[size_t(rng.below(int(targets.size())))];
	Contract c;
	c.kind = smuggle ? ContractKind::Smuggle : ContractKind::Delivery;
	c.issuer = server;
	c.target = target;
	c.amount = smuggle ? 3 + rng.below(6) : 4 + rng.below(9);
	float pay = float(200 + 180 * cycles + 20 * c.amount);
	if (smuggle) pay = pay * 2.f + 400.f;
	c.reward = roundPay(pay * tierPay(w, server));
	c.deadline = w.cycle + cycles * 2 + 5;
	addOffer(w, c);
}

void postBounty(World& w, Rng& rng, int server)
{
	const int from = w.servers[size_t(server)].subnet;
	// a subnet nearby with swarms in it, if there is one
	std::vector<int> hot;
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		if (!open(w, i) || w.countIn(i, AgentKind::Purger) == 0) continue;
		const int cycles = travelCycles(w, from, i);
		if (cycles >= 0 && cycles <= 6) hot.push_back(i);
	}
	Contract c;
	c.kind = ContractKind::Bounty;
	c.issuer = server;
	if (!hot.empty() && rng.chance(0.6f)) {
		c.target = hot[size_t(rng.below(int(hot.size())))];
		c.amount = 1 + rng.below(2);
		c.reward = roundPay(1000.f * float(c.amount) * tierPay(w, server));
		c.deadline = w.cycle + 12;
	} else {
		c.amount = 2 + rng.below(3);
		c.reward = roundPay(600.f * float(c.amount) * tierPay(w, server));
		c.deadline = w.cycle + 25;
	}
	addOffer(w, c);
}

} // namespace

const char* contractKindName(ContractKind k)
{
	switch (k) {
	case ContractKind::Delivery: return "delivery";
	case ContractKind::Smuggle: return "smuggling";
	case ContractKind::Bounty: return "bounty";
	case ContractKind::Quest: return "console";
	}
	return "?";
}

int travelCycles(const World& w, int from, int to, const Agent* rig)
{
	if (from == to) return 0;
	const int n = int(w.subnets.size());
	std::vector<int> best(size_t(n), 1 << 30);
	using Item = std::pair<int, int>;	// cycles, subnet
	std::priority_queue<Item, std::vector<Item>, std::greater<>> q;
	best[size_t(from)] = 0;
	q.push({ 0, from });
	while (!q.empty()) {
		const auto [d, s] = q.top();
		q.pop();
		if (d > best[size_t(s)]) continue;
		if (s == to) return d;
		for (int l : w.subnets[size_t(s)].links) {
			if (l != to && !open(w, l)) continue;
			const int nd = d + jumpTurns(w, s, l, rig);
			if (nd < best[size_t(l)]) {
				best[size_t(l)] = nd;
				q.push({ nd, l });
			}
		}
	}
	return -1;
}

void postContracts(World& w, Rng& rng, int server)
{
	w.contracts.erase(std::remove_if(w.contracts.begin(), w.contracts.end(),
						  [&](const Contract& c) { return c.issuer == server && c.holder < 0; }),
		w.contracts.end());
	const Server& s = w.servers[size_t(server)];
	if (!open(w, s.subnet)) return;
	if (s.kind == ServerKind::Hub) {
		const int runs = 1 + rng.below(2);
		for (int i = 0; i < runs; ++i) postRun(w, rng, server, false);
		if (rng.chance(0.6f)) postBounty(w, rng, server);
		if (rng.chance(0.35f)) postQuest(w, rng, server);
	} else if (s.kind == ServerKind::Darknet) {
		postRun(w, rng, server, true);
		if (rng.chance(0.5f)) postQuest(w, rng, server);
	}
}

void setQuestCatalogue(World& w, std::vector<QuestOffer> quests)
{
	w.questCatalogue = std::move(quests);
	Rng rng(w.seed * 0x9E3779B97F4A7C15ull + 17u + uint64_t(w.cycle));
	// the home hub always has one, so a new Ranger finds the console
	const Agent& me = w.me();
	if (me.docked >= 0 && w.servers[size_t(me.docked)].kind == ServerKind::Hub) postQuest(w, rng, me.docked);
	for (int i = 0; i < int(w.servers.size()); ++i) {
		const Server& s = w.servers[size_t(i)];
		if (i == me.docked || !open(w, s.subnet)) continue;
		if (s.kind == ServerKind::Hub && rng.chance(0.3f)) postQuest(w, rng, i);
		if (s.kind == ServerKind::Darknet && rng.chance(0.6f)) postQuest(w, rng, i);
	}
}

const QuestOffer* questOffer(const World& w, const std::string& id)
{
	for (const QuestOffer& q : w.questCatalogue)
		if (q.id == id) return &q;
	return nullptr;
}

int findContract(const World& w, int id)
{
	for (int i = 0; i < int(w.contracts.size()); ++i)
		if (w.contracts[size_t(i)].id == id) return i;
	return -1;
}

std::vector<int> offersAt(const World& w, int server)
{
	std::vector<int> out;
	for (int i = 0; i < int(w.contracts.size()); ++i)
		if (w.contracts[size_t(i)].issuer == server && w.contracts[size_t(i)].holder < 0) out.push_back(i);
	return out;
}

std::vector<int> contractsOf(const World& w, int agent)
{
	std::vector<int> out;
	for (int i = 0; i < int(w.contracts.size()); ++i)
		if (w.contracts[size_t(i)].holder == agent) out.push_back(i);
	return out;
}

std::string contractTitle(const World& w, const Contract& c)
{
	switch (c.kind) {
	case ContractKind::Delivery: return "Delivery to " + w.servers[size_t(c.target)].name;
	case ContractKind::Smuggle: return "Smuggling run to " + w.servers[size_t(c.target)].name;
	case ContractKind::Bounty:
		return c.target >= 0 ? "Purge " + w.subnets[size_t(c.target)].name : "Bounty on " + std::to_string(c.amount) + " swarms";
	case ContractKind::Quest: {
		const QuestOffer* q = questOffer(w, c.quest);
		return q ? q->title : c.quest;
	}
	}
	return "?";
}

std::string contractLine(const World& w, const Contract& c)
{
	std::string line;
	switch (c.kind) {
	case ContractKind::Delivery:
	case ContractKind::Smuggle: {
		const ContractOutlook o = contractOutlook(w, c);	// the trip the subnet panel's row counts
		line = "Carry " + std::to_string(c.amount) + (c.kind == ContractKind::Smuggle ? " units of contraband to " : " sealed units to ") +
			serverWhere(w, c.target);
		line += o.away == 0 ? ", here." : o.away < 0 ? ", no route open."
			: ", " + std::to_string(o.away) + " cycle" + (o.away == 1 ? "" : "s") + (o.charted ? " away." : " away across uncharted subnets.");
		break;
	}
	case ContractKind::Bounty:
		line = "Delete " + std::to_string(c.amount) + " Purger swarm" + (c.amount == 1 ? "" : "s") +
			(c.target >= 0 ? " in " + w.subnets[size_t(c.target)].name : " anywhere");
		if (c.holder >= 0) line += " (" + std::to_string(c.progress) + " of " + std::to_string(c.amount) + ")";
		line += ".";
		break;
	case ContractKind::Quest: {
		const QuestOffer* q = questOffer(w, c.quest);
		return q ? q->blurb : std::string();
	}
	}
	return line + " Due " + cycleName(c.deadline) + ".";
}

int contractSubnet(const World& w, const Contract& c)
{
	if (c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle) return w.servers[size_t(c.target)].subnet;
	if (c.kind == ContractKind::Bounty) return c.target;
	return -1;
}

ContractOutlook contractOutlook(const World& w, const Contract& c)
{
	ContractOutlook o;
	o.subnet = contractSubnet(w, c);
	o.timed = c.kind != ContractKind::Quest;
	o.left = o.timed ? c.deadline - w.cycle : 0;
	if (o.subnet >= 0) {
		const Agent& rig = c.holder >= 0 ? w.agents[size_t(c.holder)] : w.me();
		const int from = c.holder >= 0 ? whereNow(rig) : w.servers[size_t(c.issuer)].subnet;
		int trip = -1;
		// the player's rig flies what its planner plots: charted subnets only, around swarms
		// (findRoute). An offer and an AI's contract count the network's shortest way.
		const bool plots = c.holder >= 0 && rig.kind == AgentKind::Player;
		if (plots && from == o.subnet) trip = 0;
		else if (plots) {
			// a route under way that leads there is the one the rig flies; a linked subnet is one
			// jump, as JUMP HERE flies it (with a Jump Lattice the planner may chain two shorter ones)
			const auto stop = std::find(rig.route.begin(), rig.route.end(), o.subnet);
			const std::vector<int> route = stop != rig.route.end() ? std::vector<int>(rig.route.begin(), stop + 1)
				: w.linked(from, o.subnet) && w.charted(o.subnet) ? std::vector<int>{ o.subnet }
				: findRoute(w, rig.id, o.subnet, from);
			if (!route.empty()) trip = routeTurns(w, rig.id, route, from);
		}
		if (trip < 0) {
			trip = travelCycles(w, from, o.subnet, &rig);
			o.charted = !plots || trip < 0;	// a way the charts do not show
		}
		if (trip >= 0) o.away = trip + (c.holder >= 0 && rig.travelling() ? rig.travelLeft : 0);
	}
	o.spare = o.left - std::max(0, o.away);
	return o;
}

bool acceptContract(World& w, int agent, int id, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	const int index = findContract(w, id);
	if (index < 0) return fail(why, "that job is gone");
	Contract& c = w.contracts[size_t(index)];
	if (c.holder >= 0) return fail(why, "someone took that job");
	if (a.docked != c.issuer) return fail(why, "dock where the job is posted");
	if (int(contractsOf(w, agent).size()) >= kMaxContracts) return fail(why, "three contracts already: finish one first");
	if (c.deadline < w.cycle) return fail(why, "that job has expired");
	if (c.kind == ContractKind::Quest && a.kind != AgentKind::Player) return fail(why, "console quests are for the player");
	if (a.kind == AgentKind::Player && !standingPerks(standingWith(w, serverFaction(w, c.issuer))).jobs)
		return fail(why, "they do not hire Rangers they count Hostile");
	if ((c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle) && a.capacity - a.cargoUsed() < c.amount)
		return fail(why, "not enough free hold for the packages");
	c.holder = agent;
	if (c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle) a.sealed += c.amount;
	if (a.kind == AgentKind::Player) {
		// the job's destination goes on the player's charts
		if (c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle) reveal(w, w.servers[size_t(c.target)].subnet);
		else if (c.kind == ContractKind::Bounty) reveal(w, c.target);
	}
	if (a.kind == AgentKind::Player && c.kind != ContractKind::Quest)
		w.say(NewsKind::Player, "You take the job: " + contractTitle(w, c) + " for " + std::to_string(c.reward) + " credits, due " +
				cycleName(c.deadline) + ".");
	return true;
}

bool abandonContract(World& w, int agent, int id, std::string* why)
{
	const int index = findContract(w, id);
	if (index < 0 || w.contracts[size_t(index)].holder != agent) return fail(why, "not your contract");
	failContract(w, size_t(index), "You dropped it.", false);
	return true;
}

void checkContracts(World& w)
{
	for (size_t i = w.contracts.size(); i-- > 0;) {
		const Contract& c = w.contracts[i];
		if (c.holder < 0) {
			if (c.deadline < w.cycle) w.contracts.erase(w.contracts.begin() + std::ptrdiff_t(i));	// nobody took it
			continue;
		}
		const Agent& a = w.agents[size_t(c.holder)];
		if (!a.alive) { failContract(w, i, "The rig is gone."); continue; }
		const bool carry = c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle;
		if (carry && a.docked == c.target) complete(w, i);
		else if (c.kind == ContractKind::Bounty && c.progress >= c.amount) complete(w, i);
		else if (c.kind != ContractKind::Quest && c.deadline < w.cycle) failContract(w, i, "The deadline passed.");
	}
}

// --- hooks for rules.cpp and battle.cpp ----------------------------------

void detail::contractKill(World& w, Agent& killer, int subnet)
{
	for (size_t i = w.contracts.size(); i-- > 0;) {
		Contract& c = w.contracts[i];
		if (c.holder != killer.id || c.kind != ContractKind::Bounty) continue;
		if (c.target >= 0 && c.target != subnet) continue;
		if (++c.progress >= c.amount) complete(w, i);
	}
}

void detail::docked(World& w, Agent& a)
{
	for (size_t i = w.contracts.size(); i-- > 0;) {
		const Contract& c = w.contracts[i];
		if (c.holder == a.id && (c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle) && c.target == a.docked) complete(w, i);
	}
}

void detail::lostCargo(World& w, Agent& a)
{
	for (size_t i = w.contracts.size(); i-- > 0;) {
		const Contract& c = w.contracts[i];
		if (c.holder == a.id && (c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle))
			failContract(w, i, "The packages went down with the hold.");
	}
	a.sealed = 0;
}

void detail::scanSmugglers(World& w)
{
	for (size_t i = w.contracts.size(); i-- > 0;) {
		const Contract& c = w.contracts[i];
		if (c.holder < 0 || c.kind != ContractKind::Smuggle) continue;
		Agent& a = w.agents[size_t(c.holder)];
		// in flight nobody can scan it, but a plotted route that has only now ordered its next jump
		// (no cycle of it flown yet) leaves the rig in the subnet it passes through
		if (a.travelling() && a.travelLeft < a.travelTotal) continue;
		if (a.docked >= 0 && w.servers[size_t(a.docked)].kind == ServerKind::Darknet) continue;
		const Subnet& s = w.subnets[size_t(a.subnet)];
		if (s.fleet <= 0 || !w.rng.chance(std::min(kScanLimit, kScanPerDaemon * float(s.fleet)))) continue;
		const int fine = std::min(a.credits, c.reward / 2);
		a.credits -= fine;
		if (a.kind == AgentKind::Player) detail::shiftStanding(w, s.owner, kStandCaught);
		failContract(w, i,
			"Coalition security scans your hold at " + s.name + ", seizes the contraband and fines you " + std::to_string(fine) + " credits.",
			true, s.owner, kStandCaught);
	}
}

bool detail::aiContract(World& w, Agent& a)
{
	if (a.docked < 0 || !contractsOf(w, a.id).empty()) return false;
	for (int index : offersAt(w, a.docked)) {
		const Contract& c = w.contracts[size_t(index)];
		const int id = c.id;
		if (c.kind == ContractKind::Bounty && a.aggression > 0.55f && w.rng.chance(0.4f)) {
			acceptContract(w, a.id, id);
			return false;	// hunters hunt as before
		}
		if (c.kind == ContractKind::Delivery && a.aggression < 0.6f) {
			const int to = w.servers[size_t(c.target)].subnet;
			if (!w.linked(a.subnet, to) || !w.rng.chance(0.5f) || !acceptContract(w, a.id, id)) continue;
			a.goalServer = w.contracts[size_t(findContract(w, id))].target;
			orderJump(w, a.id, to);
			return true;
		}
	}
	return false;
}

} // namespace cr
