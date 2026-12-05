// Ranger skills and experience (skills.h).

#include "sim/skills.h"
#include "sim/fitting.h"

#include <algorithm>
#include <cstdio>
#include <numeric>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

const char* const kNames[kSkills] = { "Targeting", "Evasion", "Systems Engineering", "Market-Ops", "Social Engineering", "Botnet Command" };
const char* const kKeys[kSkills] = { "targeting", "evasion", "systems", "market", "social", "botnet" };
const char* const kTitles[kXpSources] = { "Net-Enforcer", "Data-Broker", "Fixer", "Black-Hat", "Rift Diver", "Frontline Ranger" };
const char* const kSources[kXpSources] = { "combat", "trade", "contracts", "darknet", "rifts", "the war" };

int pct(float f) { return int(f * 100.f + 0.5f); }

} // namespace

const char* skillName(Skill s) { return kNames[size_t(s)]; }
const char* skillKey(Skill s) { return kKeys[size_t(s)]; }
const char* xpSourceName(XpSource s) { return kSources[size_t(s)]; }

bool skillByKey(const std::string& key, Skill& out)
{
	for (int i = 0; i < kSkills; ++i)
		if (key == kKeys[i]) {
			out = Skill(i);
			return true;
		}
	return false;
}

std::string skillEffect(Skill s, int n)
{
	char buf[120];
	switch (s) {
	case Skill::Targeting: std::snprintf(buf, sizeof buf, "+%d%% hit chance, +%d%% damage", 3 * n, 4 * n); break;
	case Skill::Evasion: std::snprintf(buf, sizeof buf, "+%d%% evasion, -%d%% rift damage", pct(0.025f * float(n)), 4 * n); break;
	case Skill::Systems: std::snprintf(buf, sizeof buf, "-%d%% wear, -%d%% patch bills", 10 * n, 8 * n); break;
	case Skill::MarketOps: std::snprintf(buf, sizeof buf, "buy %d%% cheaper, sell %d%% dearer", n, n); break;
	case Skill::Social: std::snprintf(buf, sizeof buf, "+%d%% contract and quest pay", 6 * n); break;
	case Skill::Botnet: {
		const int d = (n + 1) / 2;
		if (d == 0) std::snprintf(buf, sizeof buf, "no botnet drones");
		else std::snprintf(buf, sizeof buf, "%d botnet drone%s in battles, Mk %s", d, d == 1 ? "" : "s", n >= 4 ? "III" : n >= 2 ? "II" : "I");
		break;
	}
	}
	return buf;
}

int xpForLevel(int level) { return level <= 1 ? 0 : 50 * level * (level - 1); }

int levelOf(int xp)
{
	int l = 1;
	while (xpForLevel(l + 1) <= xp) ++l;
	return l;
}

int skillPoints(const Agent& a)
{
	return level(a) - 1 - std::accumulate(a.skills.begin(), a.skills.end(), 0);
}

bool learnSkill(World& w, int agent, Skill s, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (skillPoints(a) <= 0) return fail(why, "no skill points to spend");
	int& n = a.skills[size_t(s)];
	if (n >= kMaxSkill) return fail(why, "skill already at its peak");
	++n;
	refit(a);	// evasion
	return true;
}

const char* specialization(const Agent& a)
{
	if (a.xp < 100) return "Rookie";
	const auto best = std::max_element(a.xpFrom.begin(), a.xpFrom.end());
	return kTitles[size_t(best - a.xpFrom.begin())];
}

float skillAccuracy(const Agent& a) { return 0.03f * float(skillLevel(a, Skill::Targeting)); }
float skillDamage(const Agent& a) { return 1.f + 0.04f * float(skillLevel(a, Skill::Targeting)); }
float skillEvasion(const Agent& a) { return 0.025f * float(skillLevel(a, Skill::Evasion)); }
float wearFactor(const Agent& a) { return 1.f - 0.1f * float(skillLevel(a, Skill::Systems)); }
float patchFactor(const Agent& a) { return 1.f - 0.08f * float(skillLevel(a, Skill::Systems)); }
float buyFactor(const Agent& a) { return 1.f - 0.01f * float(skillLevel(a, Skill::MarketOps)); }
float sellFactor(const Agent& a) { return 1.f + 0.01f * float(skillLevel(a, Skill::MarketOps)); }
float rewardFactor(const Agent& a) { return 1.f + 0.06f * float(skillLevel(a, Skill::Social)); }
float riftDamageTaken(const Agent& a) { return 1.f - 0.04f * float(skillLevel(a, Skill::Evasion)); }
int botnetDrones(const Agent& a) { return (skillLevel(a, Skill::Botnet) + 1) / 2; }

void detail::gainXp(World& w, Agent& a, XpSource from, int xp)
{
	if (xp <= 0) return;
	const int before = level(a);
	a.xp += xp;
	a.xpFrom[size_t(from)] += xp;
	const int after = level(a);
	if (after > before && a.kind == AgentKind::Player) {
		const int points = skillPoints(a);
		w.say(NewsKind::Player, "Ranger level " + std::to_string(after) + ". " + std::to_string(points) + " skill point" +
			(points == 1 ? "" : "s") + " to spend [K].");
	}
}

} // namespace cr
