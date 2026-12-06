#include "sim/standing.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

constexpr StandingPerks kPerks[kStandingTiers] = {
	{ 1, 1, 0.8f, 0.f, false },	// Hostile
	{ 1, 1, 0.9f, 0.f, true },	// Wary
	{ 2, 2, 1.f, 0.f, true },	// Neutral
	{ 3, 3, 1.1f, 0.1f, true },	// Friendly
	{ 3, 3, 1.25f, 0.2f, true },	// Trusted
};
constexpr int kFloors[kStandingTiers] = { kStandingMin, -49, -14, 20, 55 };

int hubTier(const World& w, int server) { return std::clamp(w.servers[size_t(server)].tech, 1, 3); }

const char* markName(int tier) { return tier <= 1 ? "Mk I" : tier == 2 ? "Mk II" : "Mk III"; }

} // namespace

const char* standingName(StandingTier t)
{
	switch (t) {
	case StandingTier::Hostile: return "Hostile";
	case StandingTier::Wary: return "Wary";
	case StandingTier::Neutral: return "Neutral";
	case StandingTier::Friendly: return "Friendly";
	case StandingTier::Trusted: return "Trusted";
	}
	return "?";
}

StandingTier standingTier(int value)
{
	for (int t = kStandingTiers - 1; t > 0; --t)
		if (value >= kFloors[t]) return StandingTier(t);
	return StandingTier::Hostile;
}

int standingFloor(StandingTier t) { return kFloors[int(t)]; }

const StandingPerks& standingPerks(StandingTier t) { return kPerks[int(t)]; }

int standingValue(const World& w, Faction f) { return f == Faction::None ? 0 : w.standing[size_t(f)]; }

StandingTier standingWith(const World& w, Faction f) { return standingTier(standingValue(w, f)); }

Faction serverFaction(const World& w, int server)
{
	if (server < 0 || server >= int(w.servers.size())) return Faction::None;
	const Server& s = w.servers[size_t(server)];
	return s.kind == ServerKind::Hub ? w.subnets[size_t(s.subnet)].owner : Faction::None;
}

int gearCap(const World& w, int server)
{
	const Faction f = serverFaction(w, server);
	if (f == Faction::None) return 3;
	return std::min(hubTier(w, server), standingPerks(standingWith(w, f)).gear);
}

int goodsCap(const World& w, int server)
{
	const Faction f = serverFaction(w, server);
	if (f == Faction::None) return 3;
	return std::min(hubTier(w, server), standingPerks(standingWith(w, f)).goods);
}

std::string unlockNeed(const World& w, int server, int tier, bool goods)
{
	const Faction f = serverFaction(w, server);
	if (f == Faction::None || tier <= (goods ? goodsCap(w, server) : gearCap(w, server))) return {};
	if (tier > hubTier(w, server)) return "a tier " + std::to_string(tier) + " port";
	for (int t = 0; t < kStandingTiers; ++t) {
		const StandingPerks& p = kPerks[t];
		if ((goods ? p.goods : p.gear) >= tier) return std::string(standingName(StandingTier(t))) + " standing with " + factionName(f);
	}
	return {};
}

float jobPayFactor(const World& w, int server)
{
	const Faction f = serverFaction(w, server);
	return f == Faction::None ? 1.f : standingPerks(standingWith(w, f)).pay;
}

int jobPay(const World& w, const Agent& a, const Contract& c)
{
	if (a.kind != AgentKind::Player) return c.reward;
	return int(std::lround(float(c.reward) * jobPayFactor(w, c.issuer)));
}

float patchDiscount(const World& w, int server)
{
	const Faction f = serverFaction(w, server);
	return f == Faction::None ? 0.f : standingPerks(standingWith(w, f)).patch;
}

void detail::initStanding(World& w)
{
	w.standing.fill(0);
	const Faction own = w.me().faction;
	if (own != Faction::None) w.standing[size_t(own)] = kStandingOwnOS;
}

void detail::shiftStanding(World& w, Faction f, int delta)
{
	if (f == Faction::None || delta == 0) return;
	int& v = w.standing[size_t(f)];
	const StandingTier before = standingTier(v);
	v = std::clamp(v + delta, kStandingMin, kStandingMax);
	const StandingTier after = standingTier(v);
	if (after == before) return;
	const StandingPerks& p = standingPerks(after);
	std::string what = std::string(markName(p.gear)) + " gear and tier " + std::to_string(p.goods) + " goods at their hubs";
	if (p.patch > 0.f) what += ", " + std::to_string(int(std::lround(p.patch * 100.f))) + "% off patching";
	if (!p.jobs) what += ", and no jobs for you";
	else if (p.pay != 1.f) {
		const int pct = int(std::lround((p.pay - 1.f) * 100.f));
		what += ", jobs pay " + std::to_string(std::abs(pct)) + (pct > 0 ? "% more" : "% less");
	}
	w.say(NewsKind::Player, std::string(factionName(f)) + (after > before ? " now count you " : " now count you only ") +
		standingName(after) + ": " + what + ".");
}

void detail::shiftStandingAt(World& w, int server, int delta) { shiftStanding(w, serverFaction(w, server), delta); }

} // namespace cr
