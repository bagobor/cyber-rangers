#include "sim/wing.h"

#include "sim/fitting.h"
#include "sim/skills.h"

#include <algorithm>

namespace cr {

namespace {

const char* kWingHandles[] = { "Juno Rask", "Pixel Moth", "Ada Ferro", "Corvid", "Lattice Jones", "Brass Kettle",
	"Mox Delaine", "Tilde", "Rune Okafor", "Static Blossom", "Hex Varga", "Quill-7", "Nadia Strand", "Sprocket", "Ivo Kade",
	"Zinnia Port", "Lowkey Lou", "Marrow" };
constexpr int kWingHandleCount = int(sizeof kWingHandles / sizeof kWingHandles[0]);

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

bool inWing(const World& w, const Agent& a)
{
	return a.alive && a.kind == AgentKind::Wingman && a.leader == w.player;
}

/// A recruit spends its points before it is hired, so the board can show them:
/// gunnery first, the way a wingman earns its wage.
void spendPoints(Agent& a)
{
	static const int want[kSkills] = { 3, 3, 2, 0, 0, 0 };
	while (skillPoints(a) > 0) {
		int best = -1;
		float lowest = 0.f;
		for (int k = 0; k < kSkills; ++k) {
			if (want[k] == 0 || a.skills[size_t(k)] >= kMaxSkill) continue;
			const float share = float(a.skills[size_t(k)]) / float(want[k]);
			if (best < 0 || share < lowest) { best = k; lowest = share; }
		}
		if (best < 0) return;
		++a.skills[size_t(best)];
	}
}

} // namespace

Temper temper(const Agent& a)
{
	if (a.aggression < 0.35f) return Temper::Cautious;
	if (a.aggression < 0.7f) return Temper::Steady;
	return Temper::Reckless;
}

const char* temperName(Temper t)
{
	switch (t) {
	case Temper::Cautious: return "Cautious";
	case Temper::Steady: return "Steady";
	case Temper::Reckless: return "Reckless";
	}
	return "";
}

const char* temperBlurb(Temper t)
{
	switch (t) {
	case Temper::Cautious: return "stays back, breaks off when hurt";
	case Temper::Steady: return "holds a steady range";
	case Temper::Reckless: return "closes to point-blank range";
	}
	return "";
}

int wingCap(const Agent& leader) { return 1 + skillLevel(leader, Skill::Botnet) / 2; }

std::vector<int> wingOf(const World& w, int leader)
{
	std::vector<int> out;
	for (const Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Wingman && a.leader == leader) out.push_back(a.id);
	return out;
}

int wingWage(const World& w, int leader)
{
	int total = 0;
	for (int id : wingOf(w, leader)) total += w.agents[size_t(id)].wage;
	return total;
}

int signingFee(const Agent& recruit) { return recruit.wage * 5; }

bool hireWingman(World& w, int index, std::string* why)
{
	Agent& me = w.me();
	if (me.docked < 0 || w.servers[size_t(me.docked)].kind != ServerKind::RangerNode)
		return fail(why, "dock at a Ranger Node to hire wingmen");
	Server& s = w.servers[size_t(me.docked)];
	if (index < 0 || index >= int(s.recruits.size())) return fail(why, "no such recruit");
	if (int(wingOf(w, w.player).size()) >= wingCap(me)) return fail(why, "your wing is full: Botnet Command makes room");
	const int fee = signingFee(s.recruits[size_t(index)]);
	if (me.credits < fee) return fail(why, "not enough credits for the signing fee");
	me.credits -= fee;
	Agent a = s.recruits[size_t(index)];
	s.recruits.erase(s.recruits.begin() + index);
	a.id = int(w.agents.size());
	a.kind = AgentKind::Wingman;
	a.leader = w.player;
	a.unpaid = 0;
	a.credits = 0;
	w.agents.push_back(a);
	detail::syncWing(w);
	w.say(NewsKind::Player, a.name + " joins your wing: level " + std::to_string(level(a)) + ", " + temperName(temper(a)) +
		". Wage " + std::to_string(a.wage) + " credits a cycle.");
	return true;
}

bool dismissWingman(World& w, int agent, std::string* why)
{
	if (agent < 0 || agent >= int(w.agents.size()) || !inWing(w, w.agents[size_t(agent)]))
		return fail(why, "not in your wing");
	Agent& a = w.agents[size_t(agent)];
	a.alive = false;
	a.leader = -1;
	w.say(NewsKind::Player, a.name + " leaves your wing.");
	return true;
}

void detail::stockRecruits(World& w, int server)
{
	Server& s = w.servers[size_t(server)];
	s.recruits.clear();
	if (s.kind != ServerKind::RangerNode) return;
	Rng rng(w.seed * 0x9E3779B97F4A7C15ull ^ (uint64_t(w.cycle) << 24) ^ (uint64_t(server) * 0xBF58476D1CE4E5B9ull));
	rng.next();
	// veterans turn up as the war drags on
	const int top = std::min(6, 3 + w.cycle / 20);
	for (int k = 0; k < kRecruitsPerNode; ++k) {
		Agent a;
		a.kind = AgentKind::Ranger;	// outfit() gives it a Ranger's rig
		a.aggression = rng.range(0.1f, 0.95f);
		a.faction = w.subnets[size_t(s.subnet)].owner;
		a.subnet = s.subnet;
		// a handle nobody in the wing or on this board has
		for (int tries = 0; tries < 40; ++tries) {
			const std::string name = kWingHandles[rng.below(kWingHandleCount)];
			const bool taken = std::any_of(w.agents.begin(), w.agents.end(), [&](const Agent& o) { return o.alive && o.name == name; }) ||
				std::any_of(s.recruits.begin(), s.recruits.end(), [&](const Agent& o) { return o.name == name; });
			a.name = name;
			if (!taken) break;
		}
		outfit(a, rng);
		const int lvl = 1 + rng.below(top);
		// veterans fly heavier rigs that suit them: armour for the reckless, speed for the careful
		if (lvl >= 4 && temper(a) == Temper::Reckless) a.chassis = 3;	// Bulwark
		if (lvl >= 4 && temper(a) == Temper::Cautious) a.chassis = 4;	// Wraith
		const Weapon rotation[] = { Weapon::Icebreaker, Weapon::FragPacket, Weapon::LogicBomb };
		const int guns = std::min(chassisSpec(a.chassis).mounts, 2 + int(lvl >= 3) + int(lvl >= 5));
		while (int(a.mounts.size()) < guns) a.mounts.push_back({ rotation[a.mounts.size() % 3] });
		while (int(a.mounts.size()) > chassisSpec(a.chassis).mounts) a.mounts.pop_back();
		a.xp = xpForLevel(lvl) + rng.below(40);
		a.xpFrom[size_t(XpSource::Combat)] = a.xp;
		spendPoints(a);
		// gear grows with experience: a mark up on the guns, a firewall later on
		int marks = 0;
		for (size_t i = 0; i < a.mounts.size(); ++i) {
			a.mounts[i].tier = std::min(3, 1 + int(lvl >= 3 + int(i)) + int(lvl >= 5 + int(i)));
			marks += a.mounts[i].tier - 1;
		}
		if (lvl >= 4 && !a.modules.empty()) a.modules.front().tier = 2;
		if (lvl >= 4) a.core = 2;	// refit() keeps it to the chassis's bay
		refit(a);
		a.hull = a.maxHull;
		a.kind = AgentKind::Wingman;
		a.credits = 0;
		a.wage = 20 + 12 * lvl + 8 * marks + chassisSpec(a.chassis).price / 400;
		s.recruits.push_back(a);
	}
}

void detail::syncWing(World& w)
{
	const Agent& me = w.me();
	// every rule that moves the player calls this, so it charts where the player is
	if (!me.travelling()) explore(w, me.subnet);
	for (Agent& a : w.agents) {
		if (!inWing(w, a)) continue;
		a.subnet = me.subnet;
		a.destination = me.destination;
		a.travelTotal = me.travelTotal;
		a.travelLeft = me.travelLeft;
		a.docked = me.docked;
		a.downTurns = me.downTurns;
		a.route.clear();
	}
}

void detail::payWing(World& w)
{
	Agent& me = w.me();
	for (int id : wingOf(w, w.player)) {
		Agent& a = w.agents[size_t(id)];
		if (me.credits >= a.wage) {
			me.credits -= a.wage;
			a.unpaid = 0;
			continue;
		}
		if (++a.unpaid >= kUnpaidLimit) {
			a.alive = false;
			a.leader = -1;
			w.say(NewsKind::Player, a.name + " quits your wing after " + std::to_string(kUnpaidLimit) + " cycles without pay.");
		} else {
			const int left = kUnpaidLimit - a.unpaid;
			w.say(NewsKind::Player, "You cannot pay " + a.name + "'s wage of " + std::to_string(a.wage) + " credits. " + a.name +
				" quits in " + std::to_string(left) + (left == 1 ? " cycle" : " cycles") + " without pay.");
		}
	}
}

void detail::wingDown(World& w, Agent& a, const std::string& by)
{
	w.events.push_back({ SimEvent::Type::RigCrashed, a.subnet, a.id });
	a.alive = false;
	a.leader = -1;
	w.say(NewsKind::Player, a.name + "'s rig crashes under " + by + ". " + a.name + " bails out of your wing.");
}

Agent& detail::payee(World& w, Agent& a)
{
	if (a.kind == AgentKind::Wingman && a.leader >= 0) return w.agents[size_t(a.leader)];
	return a;
}

} // namespace cr
