// The rules: names, prices, orders, and one turn of the whole network.

#include "sim/world.h"
#include "sim/salvage.h"
#include "sim/tech.h"
#include "sim/offensive.h"
#include "sim/strain.h"
#include "sim/skills.h"
#include "sim/contracts.h"
#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/internal.h"
#include "sim/rift.h"
#include "sim/wing.h"
#include "sim/finance.h"
#include "sim/standing.h"
#include "sim/prototypes.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>

namespace cr {

// ---------------------------------------------------------------------------
// names and static data
// ---------------------------------------------------------------------------

const char* factionName(Faction f)
{
	switch (f) {
	case Faction::IronNodes: return "Iron-Nodes";
	case Faction::ProxyGuild: return "Proxy-Guild";
	case Faction::StandardOS: return "Standard-OS";
	case Faction::NeuralWeavers: return "Neural-Weavers";
	case Faction::CoreArchitects: return "Core-Architects";
	case Faction::None: break;
	}
	return "Unclaimed";
}

const char* serverKindName(ServerKind k)
{
	switch (k) {
	case ServerKind::Hub: return "Hub";
	case ServerKind::RangerNode: return "Ranger Node";
	case ServerKind::RnD: return "R&D Sandbox";
	case ServerKind::Exchange: return "Crypto-Exchange";
	case ServerKind::Clinic: return "Cyber-Clinic";
	case ServerKind::Darknet: return "Darknet Relay";
	}
	return "Server";
}

const char* goodBlurb(Good g)
{
	switch (g) {
	case Good::Bandwidth: return "Spare line capacity, sealed. A cut-off mind goes quiet.";
	case Good::MedAlgos: return "Repair routines for minds frayed by Purger hits.";
	case Good::Blueprints: return "Master plans for rebuilding what the Purgers wipe.";
	case Good::LuxurySims: return "Rented sunsets for users who never saw a real one.";
	case Good::Compute: return "Claims on cycles no processor has run yet.";
	case Good::Firmware: return "Fresh boot code. Old rigs pay well to keep running.";
	case Good::ZeroDays: return "Holes nobody has patched. Owning one is a crime.";
	case Good::NeuralStims: return "Overclocks your own mind. The crash comes later.";
	}
	return "?";
}

const char* goodName(Good g)
{
	switch (g) {
	case Good::Bandwidth: return "Bandwidth packs";
	case Good::MedAlgos: return "Medical algorithms";
	case Good::Blueprints: return "Industrial blueprints";
	case Good::LuxurySims: return "Luxury sims";
	case Good::Compute: return "Compute futures";
	case Good::Firmware: return "Firmware";
	case Good::ZeroDays: return "Zero-day exploits";
	case Good::NeuralStims: return "Neural-stims";
	}
	return "?";
}

int goodBasePrice(Good g)
{
	static const int base[kGoods] = { 18, 64, 52, 90, 40, 34, 210, 150 };
	return base[int(g)];
}

bool goodContraband(Good g) { return g == Good::ZeroDays || g == Good::NeuralStims; }

const WeaponSpec& weaponSpec(Weapon w)
{
	// The Cruiser's missile salvo and the Bombarder's purge shell outrange every
	// rig gun; a shell lands a round after it is fired, in a kShellBlast blast
	// (battle.h), and cannot be lobbed at anything nearer than its minimum range.
	// Arc: how far off the nose a mount fires. The icebreaker is a forward beam, the
	// frag packet a broadside launcher, the logic-bomb goes up and homes in from any side;
	// the purge lance and the missile pods point along the spine, so the Lancer and the
	// Cruiser aim with their whole body; the Bombarder's barrel swings a quarter turn either way.
	// Pace: the Cruiser reloads its salvo 35% faster than a one-round rest, so it fires
	// after one round or two, 1.48 rounds apart on average.
	// Per mark: the special Purger guns gain less than the purge spike and the rigs' guns, the
	// salvo least, or a dug-in mix of strains deletes a rig before it closes in.
	//                          name               range dmg  acc  homing splash reload wear energy min range arc pace per mark
	static const WeaponSpec specs[kWeapons] = {
		{ "Laser-icebreaker", 9.f, 10, 0.85f, false, 0.f, 0, 0.015f, 2, 0.f, 1.6f },
		{ "Fragmentation packet", 5.f, 13, 0.7f, false, 2.f, 0, 0.02f, 3, 0.f, 2.6f },
		{ "Homing logic-bomb", 12.f, 18, 0.9f, true, 0.f, 2, 0.04f, 4, 0.f, kAllRound },
		{ "Purge spike", 4.5f, 10, 0.85f, false, 0.f, 0, 0.f, 0, 0.f, kAllRound },
		{ "Purge lance", 9.f, 20, 0.8f, false, 0.f, 1, 0.f, 0, 0.f, 0.45f, 1.f, 0.2f },
		{ "Hex spike", 5.f, 9, 0.85f, false, 0.f, 0, 0.f, 0, 0.f, kAllRound, 1.f, 0.2f },
		{ "Missile salvo", 14.f, 10, 0.7f, true, 0.f, 1, 0.f, 0, 0.f, 0.45f, 1.35f, 0.1f },
		{ "Purge shell", 16.f, 14, 1.f, false, 0.f, 2, 0.f, 0, 4.f, 1.6f, 1.f, 0.2f },
	};
	return specs[int(w)];
}

void outfit(Agent& a, Rng& rng)
{
	a.mounts.clear();
	a.modules.clear();
	a.relics.clear();
	a.core = 0;
	switch (a.kind) {
	case AgentKind::Player:
		a.chassis = kPathfinder;
		a.core = 1;
		a.mounts = { { Weapon::Icebreaker }, { Weapon::FragPacket }, { Weapon::LogicBomb } };
		a.modules = { { ModuleKind::FirewallGen } };
		break;
	case AgentKind::Ranger:
	case AgentKind::Wingman:
		// traders fly Couriers, the rest Pathfinders
		a.chassis = a.aggression < 0.3f ? 0 : kPathfinder;
		a.core = 1;
		a.mounts = { { Weapon::Icebreaker }, { Weapon::FragPacket } };
		if (a.aggression > 0.6f) a.mounts.push_back({ Weapon::LogicBomb });
		a.modules = { { ModuleKind::FirewallGen } };
		if (rng.chance(0.3f)) a.modules.push_back({ ModuleKind::Router });
		break;
	case AgentKind::Pirate:
		a.mounts = { { Weapon::Icebreaker }, { Weapon::FragPacket } };
		a.maxFirewall = 5;
		a.speed = 3.4f;
		a.evasion = 0.1f;
		break;
	case AgentKind::Purger:
		a.mounts = { { Weapon::PurgeSpike } };
		a.maxFirewall = 0;
		a.speed = 4.f;	// swarms outrun rigs: no kiting them forever
		a.evasion = 0.f;
		break;
	}
	if (a.chassis >= 0) {
		refit(a);
		a.hull = a.maxHull;
	}
}

int Agent::cargoUsed() const
{
	int n = sealed;
	for (int c : cargo) n += c;
	for (int c : salvage) n += c;
	return n;
}

bool World::linked(int a, int b) const
{
	const auto& l = subnets[size_t(a)].links;
	return std::find(l.begin(), l.end(), b) != l.end();
}

std::vector<int> World::agentsIn(int subnet) const
{
	std::vector<int> out;
	for (const Agent& a : agents)
		if (a.alive && !a.travelling() && a.subnet == subnet) out.push_back(a.id);
	return out;
}

int World::countIn(int subnet, AgentKind kind) const
{
	int n = 0;
	for (const Agent& a : agents)
		if (a.alive && !a.travelling() && a.subnet == subnet && a.kind == kind) ++n;
	return n;
}

// ---------------------------------------------------------------------------
// prices
// ---------------------------------------------------------------------------

int jumpTurns(const World& w, int from, int to, const Agent* rig)
{
	const float d = glm::distance(w.subnets[size_t(from)].pos, w.subnets[size_t(to)].pos);
	float speed = kJumpSpeed;
	int less = 0;
	if (rig) {
		speed *= 1.f + 0.15f * moduleStrength(*rig, ModuleKind::Router);
		less = hasRelic(*rig, Relic::JumpLattice) ? 1 : 0;
	}
	return std::max(1, int(std::ceil(d / speed)) - less);
}

int marketPrice(const Server& s, Good g)
{
	const int eq = s.equilibrium[size_t(g)];
	if (!s.trades || eq <= 0) return 0;
	const float k = std::clamp(2.f * float(eq) / float(s.stock[size_t(g)] + eq), 0.35f, 2.6f);
	return std::max(1, int(std::lround(float(goodBasePrice(g)) * k)));
}

namespace {

/// Whether the server's own flow makes the good: a hub's tier caps what it can make.
bool makesOwn(const Server& s, Good g)
{
	return s.trades && s.equilibrium[size_t(g)] > 0 && s.flow[size_t(g)] >= kMakesFlow &&
		(s.kind != ServerKind::Hub || goodTech(g) <= s.tech);
}

} // namespace

bool produces(const Server& s, Good g)
{
	if (makesOwn(s, g)) return true;
	// a hub left with nothing runs off the basic good it is least short of
	if (!s.trades || s.kind != ServerKind::Hub) return false;
	const Good basic = s.flow[size_t(Good::Firmware)] > s.flow[size_t(Good::Bandwidth)] ? Good::Firmware : Good::Bandwidth;
	if (g != basic) return false;
	for (int k = 0; k < kGoods; ++k)
		if (makesOwn(s, Good(k))) return false;
	return true;
}

float stockFlow(const Server& s, Good g)
{
	const float f = s.flow[size_t(g)];
	if (produces(s, g)) return std::max(f, kMakesFlow);
	// what it is too low a tier to make does not pile up by itself
	return s.kind == ServerKind::Hub && goodTech(g) > s.tech ? std::min(f, 0.f) : f;
}

int buyPrice(const Server& s, Good g)
{
	const int m = produces(s, g) ? marketPrice(s, g) : 0;
	return m > 0 ? int(std::ceil(float(m) * 1.06f)) : 0;
}

int sellPrice(const Server& s, Good g)
{
	const int m = produces(s, g) ? 0 : marketPrice(s, g);
	return m > 0 ? int(std::floor(float(m) * 0.94f)) : 0;
}

// ---------------------------------------------------------------------------
// orders
// ---------------------------------------------------------------------------

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

} // namespace

bool orderJump(World& w, int id, int subnet, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (!a.alive) return fail(why, "rig offline");
	if (a.downTurns > 0) return fail(why, "rig still patching up");
	if (a.travelling()) return fail(why, "already in transit");
	if (subnet < 0 || subnet >= int(w.subnets.size()) || subnet == a.subnet) return fail(why, "no such route");
	if (!w.linked(a.subnet, subnet)) return fail(why, "no jump link to that subnet");
	detail::leaveDock(w, a);
	a.destination = subnet;
	a.travelTotal = a.travelLeft = jumpTurns(w, a.subnet, subnet, &a);
	a.route.clear();	// a jump by hand ends a plotted route
	a.recovering = false;
	if (a.kind == AgentKind::Player) detail::syncWing(w);
	return true;
}

void explore(World& w, int subnet)
{
	const int n = int(w.subnets.size());
	if (subnet < 0 || subnet >= n) return;
	detail::notePrices(w, subnet);
	if (w.charts.size() != size_t(n)) return;	// an old save: all charted
	w.charts[size_t(subnet)] = Chart::Visited;
	const Agent& me = w.me();
	const int reach = moduleStrength(me, ModuleKind::PingRadar) > 0.f ? 2 : 1;
	std::vector<int> ring{ subnet };
	for (int step = 0; step < reach; ++step) {
		std::vector<int> next;
		for (int s : ring)
			for (int l : w.subnets[size_t(s)].links)
				if (w.charts[size_t(l)] == Chart::Hidden) {
					w.charts[size_t(l)] = Chart::Seen;
					next.push_back(l);
				} else if (step + 1 < reach) {
					next.push_back(l);
				}
		ring = std::move(next);
	}
	if (w.deepSubnet >= 0) reveal(w, w.deepSubnet);
}

void reveal(World& w, int subnet)
{
	if (subnet < 0 || size_t(subnet) >= w.charts.size()) return;
	if (w.charts[size_t(subnet)] == Chart::Hidden) w.charts[size_t(subnet)] = Chart::Seen;
}

void chartAll(World& w) { w.charts.assign(w.subnets.size(), Chart::Visited); }

std::vector<int> findRoute(const World& w, int id, int target, int from)
{
	const Agent& a = w.agents[size_t(id)];
	const int n = int(w.subnets.size());
	if (from < 0) from = a.subnet;
	if (target < 0 || target >= n || target == from) return {};
	const bool charts = a.kind == AgentKind::Player;	// the player knows only what it has charted
	if (charts && !w.charted(target)) return {};
	std::vector<int> cost(size_t(n), INT32_MAX), prev(size_t(n), -1);
	std::vector<bool> done(size_t(n), false);
	cost[size_t(from)] = 0;
	for (;;) {
		int u = -1;
		for (int i = 0; i < n; ++i)
			if (!done[size_t(i)] && cost[size_t(i)] != INT32_MAX && (u < 0 || cost[size_t(i)] < cost[size_t(u)])) u = i;
		if (u < 0 || u == target) break;
		done[size_t(u)] = true;
		for (int v : w.subnets[size_t(u)].links) {
			const Subnet& s = w.subnets[size_t(v)];
			if (v != target && (s.quarantined || s.deep)) continue;	// only as the end of the route
			if (charts && !w.charted(v)) continue;
			const int extra = v != target && w.countIn(v, AgentKind::Purger) > 0 ? 4 : 0;
			const int c = cost[size_t(u)] + jumpTurns(w, u, v, &a) + extra;
			if (c < cost[size_t(v)]) {
				cost[size_t(v)] = c;
				prev[size_t(v)] = u;
			}
		}
	}
	if (prev[size_t(target)] < 0) return {};
	std::vector<int> route;
	for (int v = target; v != from; v = prev[size_t(v)]) route.push_back(v);
	std::reverse(route.begin(), route.end());
	return route;
}

int routeTurns(const World& w, int id, const std::vector<int>& route, int from)
{
	const Agent& a = w.agents[size_t(id)];
	if (from < 0) from = a.subnet;
	int turns = 0;
	for (int s : route) {
		turns += jumpTurns(w, from, s, &a);
		from = s;
	}
	return turns;
}

bool orderRoute(World& w, int id, int subnet, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (a.travelling()) return fail(why, "already in transit");
	if (subnet < 0 || subnet >= int(w.subnets.size()) || subnet == a.subnet) return fail(why, "no such route");
	std::vector<int> route = findRoute(w, id, subnet);
	if (route.empty())
		return fail(why, a.kind == AgentKind::Player && !w.charted(subnet) ? "uncharted: explore toward it first"
			: a.kind == AgentKind::Player ? "no charted route: quarantined or uncharted subnets in the way"
			: "no open route: quarantined subnets in the way");
	if (!orderJump(w, id, route.front(), why)) return false;
	route.erase(route.begin());
	a.route = std::move(route);
	return true;
}

bool orderDock(World& w, int id, int server, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (a.travelling()) return fail(why, "in transit");
	if (server < 0 || server >= int(w.servers.size())) return fail(why, "no such server");
	const Server& s = w.servers[size_t(server)];
	if (s.subnet != a.subnet) return fail(why, "server is in another subnet");
	if (w.subnets[size_t(s.subnet)].quarantined) return fail(why, "subnet quarantined: servers offline");
	a.docked = server;
	a.route.clear();
	a.recovering = false;
	detail::docked(w, a);
	detail::collectDebt(w, a);
	if (a.kind == AgentKind::Player) detail::syncWing(w);
	return true;
}

void orderUndock(World& w, int id)
{
	detail::leaveDock(w, w.agents[size_t(id)]);
	if (id == w.player) detail::syncWing(w);
}

void detail::leaveDock(World& w, Agent& a)
{
	if (a.docked >= 0 && a.kind == AgentKind::Player) {
		DockSnapshot s;
		s.server = a.docked;
		s.chassis = a.chassis;
		s.core = a.core;
		s.mounts = a.mounts;
		s.modules = a.modules;
		s.relics = a.relics;
		s.hull = a.hull;
		s.credits = a.credits;
		s.corruption = a.corruption;
		w.snapshots.push_back(std::move(s));
		if (int(w.snapshots.size()) > kMaxSnapshots) w.snapshots.erase(w.snapshots.begin());
	}
	a.docked = -1;
}

bool snapshotIntact(const World& w, const DockSnapshot& s)
{
	if (s.server < 0 || s.server >= int(w.servers.size())) return false;
	const int sn = w.servers[size_t(s.server)].subnet;
	const Subnet& sub = w.subnets[size_t(sn)];
	return !sub.quarantined && sub.infection <= 0.f;	// what the map calls Clean
}

int buyPriceFor(const Agent& a, const Server& s, Good g)
{
	const int p = buyPrice(s, g);
	return p > 0 ? std::max(1, int(std::lround(float(p) * buyFactor(a)))) : 0;
}

int sellPriceFor(const Agent& a, const Server& s, Good g)
{
	const int p = sellPrice(s, g);
	return p > 0 ? int(std::floor(float(p) * sellFactor(a))) : 0;
}

bool buy(World& w, int id, Good g, int qty, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (a.docked < 0) return fail(why, "not docked");
	Server& s = w.servers[size_t(a.docked)];
	const int price = buyPriceFor(a, s, g);
	if (price <= 0) return fail(why, marketPrice(s, g) > 0 ? "not made here" : "not traded here");
	if (a.kind == AgentKind::Player && goodTech(g) > goodsCap(w, a.docked)) {
		if (why) *why = "needs " + unlockNeed(w, a.docked, goodTech(g), true);
		return false;
	}
	qty = std::min({ qty, s.stock[size_t(g)], a.capacity - a.cargoUsed(), price > 0 ? a.credits / price : 0 });
	if (qty <= 0) {
		if (s.stock[size_t(g)] <= 0) return fail(why, "out of stock");
		if (a.cargoUsed() >= a.capacity) return fail(why, "cargo full");
		return fail(why, "not enough credits");
	}
	// each unit at the price it has when bought: big buys move the market
	for (int i = 0; i < qty; ++i) {
		const int p = buyPriceFor(a, s, g);
		if (a.credits < p) { qty = i; break; }
		a.credits -= p;
		a.costBasis[size_t(g)] += p;
		--s.stock[size_t(g)];
		++a.cargo[size_t(g)];
	}
	return qty > 0 || fail(why, "not enough credits");
}

bool sell(World& w, int id, Good g, int qty, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (a.docked < 0) return fail(why, "not docked");
	Server& s = w.servers[size_t(a.docked)];
	if (sellPrice(s, g) <= 0) return fail(why, produces(s, g) ? "made here: sell it elsewhere" : "not traded here");
	qty = std::min(qty, a.cargo[size_t(g)]);
	if (qty <= 0) return fail(why, "none in the hold");
	int profit = 0;
	for (int i = 0; i < qty; ++i) {
		const int p = sellPriceFor(a, s, g);
		const int held = a.cargo[size_t(g)];
		const int cost = held > 0 ? a.costBasis[size_t(g)] / held : 0;
		a.credits += p;
		a.tradeProfit += p - cost;
		profit += p - cost;
		a.costBasis[size_t(g)] -= cost;
		--a.cargo[size_t(g)];
		++s.stock[size_t(g)];
	}
	detail::noteSale(w, a, a.docked, g, qty);
	detail::gainXp(w, a, XpSource::Trade, profit / 25);
	return true;
}

Quote quoteBuy(const World& w, int id, Good g, int qty)
{
	const Agent& a = w.agents[size_t(id)];
	if (a.docked < 0) return {};
	if (a.kind == AgentKind::Player && goodTech(g) > goodsCap(w, a.docked)) return {};
	Server s = w.servers[size_t(a.docked)];	// its stock falls as the units go
	qty = std::min({ qty, s.stock[size_t(g)], a.capacity - a.cargoUsed() });
	Quote q;
	while (q.qty < qty) {
		const int p = buyPriceFor(a, s, g);
		if (p <= 0 || a.credits - q.credits < p) break;
		q.credits += p;
		++q.qty;
		--s.stock[size_t(g)];
	}
	return q;
}

Quote quoteSell(const World& w, int id, Good g, int qty)
{
	const Agent& a = w.agents[size_t(id)];
	if (a.docked < 0) return {};
	Server s = w.servers[size_t(a.docked)];
	if (sellPrice(s, g) <= 0) return {};
	qty = std::min(qty, a.cargo[size_t(g)]);
	Quote q;
	while (q.qty < qty) {
		q.credits += sellPriceFor(a, s, g);
		++q.qty;
		++s.stock[size_t(g)];
	}
	return q;
}

// ---------------------------------------------------------------------------
// the turn
// ---------------------------------------------------------------------------

namespace {

int hubOf(const World& w, int subnet)
{
	for (int sv : w.subnets[size_t(subnet)].servers)
		if (w.servers[size_t(sv)].kind == ServerKind::Hub) return sv;
	return -1;
}

int purgerCount(const World& w)
{
	int n = 0;
	for (const Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Purger) ++n;
	return n;
}

/// The nearest clean subnet with a hub, by distance.
int safeHarbour(const World& w, glm::vec2 from)
{
	int best = -1;
	float bestD = 1e9f;
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		const Subnet& s = w.subnets[size_t(i)];
		if (s.quarantined || s.deep || hubOf(w, i) < 0 || w.countIn(i, AgentKind::Purger) > 0) continue;
		const float d = glm::distance(s.pos, from);
		if (d < bestD) { bestD = d; best = i; }
	}
	return best;
}

// --- AI -------------------------------------------------------------------

void sellEverything(World& w, Agent& a)
{
	for (int g = 0; g < kGoods; ++g)
		if (a.cargo[size_t(g)] > 0) sell(w, a.id, Good(g), a.cargo[size_t(g)]);
}

/// What an AI Ranger wants to make on a cargo, as a share of its price. At a few credits a unit
/// they traded each gap between neighbours shut and left the player none (docs/DESIGN.md, "Short hops").
constexpr float kRangerMargin = 0.5f;

/// Best buy here, sold at a server one jump away: (good, target server, profit per unit).
struct TradePlan { int good = -1, server = -1, perUnit = 0; };

TradePlan bestTrade(const World& w, const Agent& a)
{
	TradePlan best;
	const Server& here = w.servers[size_t(a.docked)];
	for (int g = 0; g < kGoods; ++g) {
		if (here.stock[size_t(g)] < 5) continue;
		const int cost = buyPrice(here, Good(g));
		if (cost <= 0) continue;
		for (int l : w.subnets[size_t(a.subnet)].links) {
			const Subnet& s = w.subnets[size_t(l)];
			if (s.quarantined) continue;
			for (int sv : s.servers) {
				// a hub's project counts its goods above the posted price: the admins pay builders a bonus
				const float worth = float(sellPrice(w.servers[size_t(sv)], Good(g))) * projectAppeal(w, a, sv, Good(g));
				const int gain = int(worth) - cost;
				if (gain > best.perUnit && float(gain) >= kRangerMargin * float(cost)) best = { g, sv, gain };
			}
		}
	}
	return best;
}

void thinkRanger(World& w, Agent& a)
{
	const Subnet& here = w.subnets[size_t(a.subnet)];
	const int purgersHere = w.countIn(a.subnet, AgentKind::Purger);
	const float health = float(a.hull) / float(a.maxHull);

	// hurt: get to a hub and patch up
	if (health < 0.4f) {
		if (a.docked >= 0) return;	// repaired while docked
		const int hub = hubOf(w, a.subnet);
		if (hub >= 0 && !here.quarantined && purgersHere == 0) { orderDock(w, a.id, hub); return; }
		const int safe = safeHarbour(w, here.pos);
		for (int l : here.links)
			if (l == safe || (!w.subnets[size_t(l)].quarantined && w.countIn(l, AgentKind::Purger) == 0)) {
				orderJump(w, a.id, l);
				return;
			}
	}

	// Purgers here: hunters stay and fight, traders leave
	if (purgersHere > 0) {
		if (a.aggression > 0.35f && health > 0.5f) { orderUndock(w, a.id); return; }
		if (a.docked >= 0) return;	// sit it out behind the server's firewall
	}

	// hunters answer an announced offensive here or next door
	if (a.aggression > 0.5f && health > 0.6f)
		for (const Offensive& o : w.offensives) {
			if (o.target == a.subnet) {
				orderUndock(w, a.id);
				return;
			}
			if (w.linked(a.subnet, o.target) && !w.subnets[size_t(o.target)].quarantined) {
				orderJump(w, a.id, o.target);
				return;
			}
		}

	// hunters go looking for swarms next door
	if (a.aggression > 0.6f && health > 0.7f && w.rng.chance(0.6f)) {
		int target = -1, most = 0;
		for (int l : here.links) {
			const int c = w.countIn(l, AgentKind::Purger);
			if (c > most && !w.subnets[size_t(l)].deep) { most = c; target = l; }
		}
		if (target >= 0) { orderJump(w, a.id, target); return; }
	}

	// trade
	if (a.docked < 0) {
		const int hub = hubOf(w, a.subnet);
		if (a.goalServer >= 0 && w.servers[size_t(a.goalServer)].subnet == a.subnet && orderDock(w, a.id, a.goalServer)) {
		} else if (hub >= 0 && !orderDock(w, a.id, hub)) {
			// quarantined: move on
		}
		if (a.docked < 0) {
			if (!here.links.empty()) orderJump(w, a.id, here.links[size_t(w.rng.below(int(here.links.size())))]);
			return;
		}
	}
	sellEverything(w, a);
	detail::aiShop(w, a);
	if (detail::aiContract(w, a)) return;
	a.goalServer = -1;
	const TradePlan plan = bestTrade(w, a);
	if (plan.good >= 0 && plan.perUnit >= 4) {
		buy(w, a.id, Good(plan.good), a.capacity);
		a.goalServer = plan.server;
		orderJump(w, a.id, w.servers[size_t(plan.server)].subnet);
		return;
	}
	// nothing worth carrying: wander now and then
	if (w.rng.chance(0.3f) && !here.links.empty()) {
		const int l = here.links[size_t(w.rng.below(int(here.links.size())))];
		if (!w.subnets[size_t(l)].quarantined) orderJump(w, a.id, l);
	}
}

void thinkPirate(World& w, Agent& a)
{
	if (a.id == w.vexCorrin) return;	// traced: holed up where the trace found him
	const Subnet& here = w.subnets[size_t(a.subnet)];
	// stay where there is prey, else roam (away from Purgers and fleets)
	bool prey = false;
	for (int id : w.agentsIn(a.subnet)) {
		const Agent& o = w.agents[size_t(id)];
		if ((o.kind == AgentKind::Ranger || o.kind == AgentKind::Player) && o.docked < 0 && o.cargoUsed() > 0) prey = true;
	}
	if (prey && w.countIn(a.subnet, AgentKind::Purger) == 0) return;
	if (!w.rng.chance(0.5f) || here.links.empty()) return;
	const int l = here.links[size_t(w.rng.below(int(here.links.size())))];
	if (!w.subnets[size_t(l)].quarantined && w.subnets[size_t(l)].fleet < 2) orderJump(w, a.id, l);
}

void thinkPurger(World& w, Agent& a)
{
	if (a.id == w.wardenPrime) return;	// the kernel stays home
	const Subnet& here = w.subnets[size_t(a.subnet)];
	// in a clean subnet: infect it until it falls
	if (!here.quarantined && !here.deep) return;
	// fallen ground: hold it, muster for an offensive (offensive.h), now and
	// then slip across the border alone, else drift about the fallen subnets
	if (detail::mustering(w, a)) return;
	if (const int gather = detail::musterPoint(w, a); gather >= 0) {
		orderJump(w, a.id, gather);
		return;
	}
	std::vector<int> clean, held;
	for (int l : here.links) {
		const Subnet& n = w.subnets[size_t(l)];
		if (!n.quarantined && !n.deep) clean.push_back(l);
		else if (n.quarantined) held.push_back(l);
	}
	if (!clean.empty() && w.rng.chance(kRaidChance * w.options.pressure)) {
		orderJump(w, a.id, clean[size_t(w.rng.below(int(clean.size())))]);
		return;
	}
	if (held.empty() || !w.rng.chance(here.deep ? 0.25f : 0.15f)) return;
	orderJump(w, a.id, held[size_t(w.rng.below(int(held.size())))]);
}

// --- combat ---------------------------------------------------------------

enum class Side { Coalition, Purger, Pirate };

Side sideOf(const Agent& a)
{
	if (a.kind == AgentKind::Purger) return Side::Purger;
	if (a.kind == AgentKind::Pirate) return Side::Pirate;
	return Side::Coalition;
}

} // namespace

void detail::retreat(World& w, Agent& a, const std::string& by)
{
	if (a.kind == AgentKind::Player) {
		crashPlayer(w, by);
		return;
	}
	w.events.push_back({ SimEvent::Type::RigCrashed, a.subnet, a.id });
	const glm::vec2 at = w.subnets[size_t(a.subnet)].pos;
	a.route.clear();
	const int lost = a.credits / 5;
	a.credits -= lost;
	a.cargo = {};
	a.salvage = {};
	a.recovering = false;
	detail::lostCargo(w, a);
	a.costBasis = {};
	a.hull = a.maxHull / 2;
	a.downTurns = 2;
	++a.retreats;
	a.goalServer = -1;
	const int harbour = safeHarbour(w, at);
	if (harbour >= 0) {
		a.subnet = harbour;
		a.docked = hubOf(w, harbour);
	}
	w.say(NewsKind::Ranger, a.name + " was knocked offline by " + by + " and limps back to " + w.subnets[size_t(a.subnet)].name + ".");
}

void crashPlayer(World& w, const std::string& by)
{
	Agent& a = w.me();
	w.events.push_back({ SimEvent::Type::RigCrashed, a.subnet, a.id });
	// snapshots in subnets that are no longer clean are lost; the newest clean one stays
	int corrupted = 0;
	while (!w.snapshots.empty() && !snapshotIntact(w, w.snapshots.back())) {
		w.snapshots.pop_back();
		++corrupted;
	}
	// none left: the rig as it is, at the nearest safe hub
	const bool fallback = w.snapshots.empty();
	DockSnapshot s = fallback ? DockSnapshot{} : w.snapshots.back();
	if (fallback) {
		s.chassis = a.chassis;
		s.core = a.core;
		s.mounts = a.mounts;
		s.modules = a.modules;
		s.relics = a.relics;
		s.hull = a.hull;
		s.credits = a.credits;
		s.corruption = a.corruption;
	}
	int server = s.server;
	if (server < 0) {
		// the nearest clean hub the player has charted, as a snapshot would need;
		// then any clean hub; else the nearest safe one
		const glm::vec2 at = w.subnets[size_t(a.subnet)].pos;
		for (int pass = 0; pass < 2 && server < 0; ++pass) {
			float best = 1e9f;
			for (int i = 0; i < int(w.subnets.size()); ++i) {
				const Subnet& sub = w.subnets[size_t(i)];
				const int hub = hubOf(w, i);
				if (sub.deep || sub.quarantined || sub.infection > 0.f || hub < 0 || (pass == 0 && !w.charted(i))) continue;
				const float d = glm::distance(sub.pos, at);
				if (d < best) {
					best = d;
					server = hub;
				}
			}
		}
		if (server < 0) {
			const int harbour = safeHarbour(w, at);
			server = harbour >= 0 ? hubOf(w, harbour) : -1;
		}
	}
	RestoreNotice n;
	n.pending = true;
	n.by = by;
	n.server = server;
	n.corrupted = corrupted;
	n.fallback = fallback;
	n.cargoLost = a.cargoUsed();
	n.fragmentsLost = a.fragments;
	n.coresLost = a.cores;
	n.creditsBefore = a.credits;
	n.creditsAfter = s.credits;
	// the progress toward the next level is lost; levels already reached stay
	const int lvl = level(a);
	n.nextLevel = lvl + 1;
	n.xpLost = a.xp - xpForLevel(lvl);
	a.xp = xpForLevel(lvl);
	// the hold, code fragments included
	a.cargo = {};
	a.salvage = {};
	a.fragments = 0;
	a.cores = 0;
	a.recovering = false;
	detail::lostCargo(w, a);
	a.costBasis = {};
	// the rig as it left the dock
	a.chassis = s.chassis;
	a.core = s.core;
	a.mounts = s.mounts;
	a.modules = s.modules;
	a.relics = s.relics;
	a.corruption = s.corruption;
	a.credits = s.credits;
	refit(a);
	a.hull = std::clamp(s.hull, 1, a.maxHull);
	a.route.clear();
	a.destination = -1;
	a.travelTotal = a.travelLeft = 0;
	a.goalServer = -1;
	a.downTurns = 2;
	++a.retreats;
	if (server >= 0) {
		a.subnet = w.servers[size_t(server)].subnet;
		a.docked = server;
		explore(w, a.subnet);	// a reboot somewhere new charts it
	}
	detail::syncWing(w);
	w.restore = n;
	const std::string where = server >= 0 ? w.servers[size_t(server)].name : w.subnets[size_t(a.subnet)].name;
	const std::string lost = corrupted > 0 ? " " + std::to_string(corrupted) + (corrupted == 1 ? " snapshot" : " snapshots") + " corrupted."
										   : std::string();
	std::string gone;
	if (n.cargoLost > 0 || n.fragmentsLost > 0 || n.coresLost > 0) gone += "the hold";
	if (n.xpLost > 0) gone += (gone.empty() ? "" : " and ") + std::to_string(n.xpLost) + " experience";
	if (!gone.empty()) gone[0] = char(std::toupper(static_cast<unsigned char>(gone[0])));
	w.say(NewsKind::Player, "Your rig crashed under " + by + ". Data integrity compromised:" + lost +
		(fallback ? " Emergency reboot at " + where + "." : " Restored at " + where + ".") +
		(gone.empty() ? std::string() : " " + gone + " lost."));
}

void detail::deleted(World& w, Agent& t, Agent* killer, int subnet)
{
	const Subnet& sn = w.subnets[size_t(subnet)];
	// a wingman fights for its leader: the bounty and the contract count go
	// there, the kill and the experience stay with the wingman
	if (killer && killer->kind == AgentKind::Wingman && killer->leader >= 0 && t.kind != AgentKind::Wingman) {
		Agent& lead = detail::payee(w, *killer);
		if (t.id == w.wardenPrime || t.id == w.vexCorrin) {
			++killer->kills;
			detail::deleted(w, t, &lead, subnet);
			return;
		}
		const bool swarm = t.kind == AgentKind::Purger;
		const int bounty = swarm ? purgerBounty(t) : 200;
		t.alive = false;
		detail::dropDebris(w, subnet, t);
		w.events.push_back({ swarm ? SimEvent::Type::SwarmDeleted : SimEvent::Type::RigCrashed, subnet, t.id });
		if (swarm) ++w.swarmsDeleted;
		++killer->kills;
		detail::gainXp(w, *killer, XpSource::Combat, kKillXp);
		lead.credits += bounty;
		if (lead.kind == AgentKind::Player) detail::shiftStanding(w, sn.owner, kStandKill);
		if (swarm) detail::contractKill(w, lead, subnet);
		w.say(NewsKind::Player, killer->name + " (your wing) " + (swarm ? "deletes " : "wipes black-hat ") + t.name + " in " + sn.name +
			". Bounty: " + std::to_string(bounty) + " credits to you.");
		return;
	}
	if (t.kind == AgentKind::Purger) {
		t.alive = false;
		detail::dropDebris(w, subnet, t);
		w.events.push_back({ SimEvent::Type::SwarmDeleted, subnet, t.id });
		if (t.id == w.wardenPrime) {
			detail::primeDeleted(w, killer);
			return;
		}
		++w.swarmsDeleted;
		// AI Rangers hand their fragments in to the Sandboxes
		if (killer && killer->kind == AgentKind::Ranger) detail::addResearch(w, 1);
		if (killer && killer->kind != AgentKind::Pirate) {
			++killer->kills;
			killer->credits += purgerBounty(t);
			detail::gainXp(w, *killer, XpSource::Combat, kKillXp);
			if (killer->kind == AgentKind::Player) detail::shiftStanding(w, sn.owner, kStandKill);
		}
		if (killer && killer->kind != AgentKind::Pirate) detail::contractKill(w, *killer, subnet);
		const std::string who = killer && killer->kind != AgentKind::Purger ? killer->name : std::string("Coalition security");
		w.say(killer && killer->kind == AgentKind::Player ? NewsKind::Player : NewsKind::War,
			(killer && killer->kind == AgentKind::Player ? std::string("You delete ") : who + " deletes ") + t.name + " in " + sn.name +
				(killer && killer->kind != AgentKind::Pirate ? ". Bounty: " + std::to_string(strainSpec(t.strain).bounty) + " credits." : std::string(".")));
	} else if (t.kind == AgentKind::Pirate) {
		t.alive = false;
		detail::dropDebris(w, subnet, t);
		w.events.push_back({ SimEvent::Type::RigCrashed, subnet, t.id });
		if (t.id == w.vexCorrin) {
			detail::vexDeleted(w, killer);
			return;
		}
		if (killer && killer->kind != AgentKind::Purger) {
			++killer->kills;
			killer->credits += 200;
			detail::gainXp(w, *killer, XpSource::Combat, kKillXp);
			if (killer->kind == AgentKind::Player) detail::shiftStanding(w, sn.owner, kStandKill);
		}
		w.say(killer && killer->kind == AgentKind::Player ? NewsKind::Player : NewsKind::War,
			(killer && killer->kind == AgentKind::Player ? std::string("You wipe black-hat ") : "Black-hat ") + t.name +
				(killer && killer->kind == AgentKind::Player ? " in " + sn.name + ". Bounty: 200 credits." : " is wiped in " + sn.name + "."));
	}
}

namespace {

void fight(World& w, int subnet)
{
	Subnet& sn = w.subnets[size_t(subnet)];
	std::vector<int> present;
	for (int id : w.agentsIn(subnet)) {
		const Agent& a = w.agents[size_t(id)];
		// docked rigs sit behind the server's firewall; rebooting rigs are out;
		// the player fights only in a Battle
		if (a.docked >= 0 || a.downTurns > 0 || a.kind == AgentKind::Player || a.kind == AgentKind::Wingman) continue;
		present.push_back(id);
	}
	const bool purgers = std::any_of(present.begin(), present.end(), [&](int id) { return sideOf(w.agents[size_t(id)]) == Side::Purger; });
	// pirates raid rigs that carry something, unless Purgers are around
	bool raid = false;
	if (!purgers)
		for (int id : present)
			if (sideOf(w.agents[size_t(id)]) == Side::Pirate) raid = w.rng.chance(0.6f);

	auto hostile = [&](const Agent& x, const Agent& y) {
		const Side a = sideOf(x), b = sideOf(y);
		if (a == b) return false;
		if (a == Side::Purger || b == Side::Purger) return true;
		if (!raid) return false;
		const Agent& victim = a == Side::Pirate ? y : x;
		return victim.cargoUsed() > 0 || victim.kind == AgentKind::Player;
	};

	std::map<int, int> damage;	// target -> damage
	std::map<int, int> lastHit;	// target -> attacker id
	for (int id : present) {
		const Agent& a = w.agents[size_t(id)];
		std::vector<int> foes;
		for (int o : present)
			if (o != id && hostile(a, w.agents[size_t(o)])) foes.push_back(o);
		if (foes.empty() || w.rng.chance(0.2f - skillAccuracy(a))) continue;	// miss
		const int t = foes[size_t(w.rng.below(int(foes.size())))];
		// Targeting hits harder, Evasion takes the edge off what comes in
		const float hit = float(a.attack) * w.rng.range(0.6f, 1.4f) * skillDamage(a) * (1.f - skillEvasion(w.agents[size_t(t)]));
		damage[t] += int(std::lround(hit));
		lastHit[t] = id;
	}
	// the Coalition's fleet fires at Purgers
	if (sn.fleet > 0 && purgers) {
		for (int f = 0; f < sn.fleet; ++f) {
			std::vector<int> foes;
			for (int o : present)
				if (sideOf(w.agents[size_t(o)]) == Side::Purger) foes.push_back(o);
			const int t = foes[size_t(w.rng.below(int(foes.size())))];
			damage[t] += 8;
		}
		int purgersHere = 0;
		for (int o : present) purgersHere += sideOf(w.agents[size_t(o)]) == Side::Purger;
		for (int i = 0; i < purgersHere && sn.fleet > 0; ++i)
			if (w.rng.chance(0.12f)) {
				--sn.fleet;
				w.say(NewsKind::War, "A Coalition security daemon fell defending " + sn.name + ".");
			}
	}

	for (const auto& [id, dmg] : damage) {
		Agent& t = w.agents[size_t(id)];
		t.hull -= dmg;
		if (t.hull > 0) continue;
		const auto hitBy = lastHit.find(id);
		Agent* killer = hitBy != lastHit.end() ? &w.agents[size_t(hitBy->second)] : nullptr;
		if (t.kind == AgentKind::Purger || t.kind == AgentKind::Pirate)
			detail::deleted(w, t, killer, subnet);
		else
			detail::retreat(w, t, killer ? killer->name : std::string("hostile code"));
	}
}

// --- infection and the front ----------------------------------------------

} // namespace

int detail::purgerCount(const World& w) { return cr::purgerCount(w); }

int detail::swarmCap(const World& w)
{
	// a bigger network holds more swarms: the cap's numbers are for 18 subnets
	const float room = w.options.pressure * std::max(1.f, float(w.subnets.size()) / 18.f);
	return std::min(int(24.f * room), int(float(5 + w.cycle / 8) * room));
}

void detail::spreadAndHeal(World& w)
{
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		Subnet& s = w.subnets[size_t(i)];
		if (s.deep) continue;
		const int purgers = w.countIn(i, AgentKind::Purger);
		const float rate = infectionRate(s);	// patches and Coalition daemons slow it
		if (s.patched > 0) --s.patched;
		if (purgers > 0) {
			// each strain spreads at its own pace: leeches fast, husks slow
			float spread = 0.f;
			for (int id : w.agentsIn(i))
				if (w.agents[size_t(id)].kind == AgentKind::Purger) spread += strainSpec(w.agents[size_t(id)].strain).infect;
			s.infection = std::min(1.f, s.infection + rate * spread);
			if (s.infection >= 1.f && !s.quarantined) {
				s.quarantined = true;
				w.events.push_back({ SimEvent::Type::Quarantined, i, -1 });
				for (Agent& a : w.agents)
					if (a.docked >= 0 && w.servers[size_t(a.docked)].subnet == i) detail::leaveDock(w, a);
				w.say(NewsKind::War, s.name + " (" + factionName(s.owner) + ") falls to the Purgers. Quarantine sealed.");
			}
			continue;
		}
		if (s.infection <= 0.f) continue;
		// defenders scrub the infection out
		std::vector<int> defenders;
		for (int id : w.agentsIn(i)) {
			const Agent& a = w.agents[size_t(id)];
			if ((a.kind == AgentKind::Ranger || a.kind == AgentKind::Player) && a.docked < 0 && a.downTurns == 0) defenders.push_back(id);
		}
		float heal = (s.quarantined ? 0.f : 0.03f) + 0.05f * float(defenders.size()) + 0.03f * float(s.fleet);
		// the player's researched scrubbing speeds up the whole strike group (prototypes.h)
		if (std::find(defenders.begin(), defenders.end(), w.player) != defenders.end()) heal *= 1.f + scrubBonus(w.me().scrubTier);
		s.infection = std::max(0.f, s.infection - heal);
		if (s.quarantined && s.infection <= 0.f) {
			s.quarantined = false;
			s.patched = kPatchCycles;			// freshly patched: the swarms cannot take it straight back
			s.fleet = std::min(4, s.fleet + 1);	// and the Coalition stations a daemon there
			++w.subnetsLiberated;
			w.events.push_back({ SimEvent::Type::Liberated, i, -1 });
			for (int id : defenders) {
				Agent& a = w.agents[size_t(id)];
				++a.liberations;
				detail::gainXp(w, a, XpSource::War, 150);
				a.credits += 500;
			}
			const bool mine = std::any_of(defenders.begin(), defenders.end(), [&](int id) { return id == w.player; });
			if (mine) detail::shiftStanding(w, s.owner, kStandLiberation);
			w.say(mine ? NewsKind::Player : NewsKind::War,
				s.name + " is liberated" + (mine ? ", with you in the strike group. Reward: 500 credits." : "."));
		}
	}
}

namespace {

void reinforce(World& w)
{
	if (w.cycle % 6 != 5) return;
	for (int f = 0; f < kFactions; ++f) {
		int best = -1;
		float worst = -1.f;
		for (int i = 0; i < int(w.subnets.size()); ++i) {
			const Subnet& s = w.subnets[size_t(i)];
			if (int(s.owner) != f || s.quarantined || s.fleet >= 4) continue;
			float threat = s.infection + (offensiveOn(w, i) ? 1.5f : 0.f);	// an announced offensive draws the fleets
			for (int l : s.links) threat += w.subnets[size_t(l)].infection;
			if (threat > worst) { worst = threat; best = i; }
		}
		if (best >= 0) ++w.subnets[size_t(best)].fleet;
	}
}

void spawn(World& w)
{
	// new swarms in fallen subnets and the Deep Subnet
	const float pressure = w.options.pressure;
	const int cap = detail::swarmCap(w);
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		const Subnet& s = w.subnets[size_t(i)];
		if (!s.quarantined || purgerCount(w) >= cap) continue;
		// a Brood holding the subnet compiles more
		bool brood = false;
		for (int id : w.agentsIn(i)) brood = brood || (w.agents[size_t(id)].kind == AgentKind::Purger && w.agents[size_t(id)].strain == Strain::Brood);
		if (!w.rng.chance(((s.deep ? 0.35f : 0.08f) + (brood ? 0.1f : 0.f)) * pressure)) continue;
		Agent a;
		a.id = int(w.agents.size());
		a.subnet = i;
		detail::makePurger(w, a, pickStrain(w.rng, w.cycle));
		detail::raisePurger(a, 1 + s.dug);	// joins at the mark the swarms there dug in
		w.agents.push_back(a);
	}
	// black-hats come back
	int pirates = 0;
	for (const Agent& a : w.agents) pirates += a.alive && a.kind == AgentKind::Pirate;
	if (pirates < w.options.pirates && w.rng.chance(0.08f)) {
		std::vector<int> fringe;
		for (int i = 0; i < int(w.subnets.size()); ++i)
			if (!w.subnets[size_t(i)].quarantined && w.subnets[size_t(i)].fleet == 0) fringe.push_back(i);
		if (!fringe.empty()) {
			static const char* handles[] = { "Copperhead", "Ratking", "Hush", "Bitrot", "Vandal", "Ghost Ledger" };
			Agent a;
			a.id = int(w.agents.size());
			a.name = handles[w.rng.below(6)];
			a.kind = AgentKind::Pirate;
			a.faction = Faction::None;
			a.subnet = fringe[size_t(w.rng.below(int(fringe.size())))];
			a.hull = a.maxHull = kBlackHatHull;
			a.attack = 9 + std::min(6, w.cycle / 15);
			outfit(a, w.rng);
			w.agents.push_back(a);
			w.say(NewsKind::Info, "Black-hat chatter spikes near " + w.subnets[size_t(a.subnet)].name + ".");
		}
	}
}

// --- economy --------------------------------------------------------------

void economy(World& w)
{
	for (Server& s : w.servers) {
		if (!s.trades || w.subnets[size_t(s.subnet)].quarantined) continue;
		for (int g = 0; g < kGoods; ++g) {
			float& c = s.carry[size_t(g)];
			c += stockFlow(s, Good(g));
			const int whole = int(c);
			c -= float(whole);
			const int cap = std::max(1, s.equilibrium[size_t(g)]) * 3;
			s.stock[size_t(g)] = std::clamp(s.stock[size_t(g)] + whole, 0, cap);
		}
	}
	// a boom or a crash now and then
	if (w.rng.chance(0.07f)) {
		std::vector<int> markets;
		for (int i = 0; i < int(w.servers.size()); ++i)
			if (w.servers[size_t(i)].kind == ServerKind::Hub && !w.subnets[size_t(w.servers[size_t(i)].subnet)].quarantined)
				markets.push_back(i);
		if (!markets.empty()) {
			Server& s = w.servers[size_t(markets[size_t(w.rng.below(int(markets.size())))])];
			// a shortage hits what the hub imports (a place to sell), a glut what it makes (a place to buy)
			const bool shortage = w.rng.chance(0.5f);
			std::vector<Good> goods;
			for (int k = 0; k < 6; ++k)
				if (produces(s, Good(k)) != shortage) goods.push_back(Good(k));
			if (goods.empty()) return;
			const Good g = goods[size_t(w.rng.below(int(goods.size())))];
			if (shortage) {
				s.stock[size_t(g)] = s.stock[size_t(g)] / 5;
				w.say(NewsKind::Market, std::string(goodName(g)) + " run short at " + s.name + ": prices spike.");
			} else {
				s.stock[size_t(g)] = std::min(s.equilibrium[size_t(g)] * 3, s.stock[size_t(g)] + s.equilibrium[size_t(g)] * 2);
				w.say(NewsKind::Market, std::string(goodName(g)) + " flood " + s.name + ": prices crash.");
			}
		}
	}
}

void repairDocked(World& w)
{
	for (Agent& a : w.agents) {
		const bool wing = a.kind == AgentKind::Wingman && a.leader >= 0;
		if (!a.alive || (a.kind != AgentKind::Ranger && !wing) || a.docked < 0) continue;
		const bool worn = std::any_of(a.mounts.begin(), a.mounts.end(), [](const Mount& m) { return m.wear > 0.f; }) ||
			std::any_of(a.modules.begin(), a.modules.end(), [](const Module& m) { return m.wear > 0.f; });
		if (a.hull >= a.maxHull && !(wing && worn)) continue;
		// a wingman patches up on its leader's credits
		// at the player's rate: kHullPatchCost a hull point on the starting rig, times repairScale()
		Agent& pays = detail::payee(w, a);
		const float rate = kHullPatchCost * repairScale(a);
		const int fix = std::min({ 25, a.maxHull - a.hull, int(float(pays.credits) / rate) });
		a.hull += fix;
		pays.credits -= int(std::lround(float(fix) * rate * patchFactor(a)));
		for (Mount& m : a.mounts) m.wear = std::max(0.f, m.wear - 0.2f);
		for (Module& m : a.modules) m.wear = std::max(0.f, m.wear - 0.2f);
		refit(a);
	}
}

} // namespace

int patchCost(const Agent& a)
{
	// the bill grows with what the rig is worth (repairScale)
	const float s = repairScale(a);
	float cost = float(a.maxHull - a.hull) * kHullPatchCost * s;
	for (const Mount& m : a.mounts) cost += std::min(m.wear, 1.f) * kPartPatchCost * s;
	for (const Module& m : a.modules) cost += std::min(m.wear, 1.f) * kPartPatchCost * s;
	return int(std::lround(cost * patchFactor(a)));
}

int patchCost(const World& w, const Agent& a)
{
	const float off = a.kind == AgentKind::Player && a.docked >= 0 ? patchDiscount(w, a.docked) : 0.f;
	return int(std::lround(float(patchCost(a)) * (1.f - off)));
}

bool patch(World& w, int id, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (a.docked < 0) return fail(why, "dock at a server to patch");
	if (patchCost(a) <= 0) return fail(why, "rig already intact");
	const int before = a.credits;
	// hull first, then the mounts, as far as the credits go, at the rig's rates
	const float s = repairScale(a);
	const float hullRate = kHullPatchCost * s, partRate = kPartPatchCost * s;
	const int points = std::min(a.maxHull - a.hull, int(float(a.credits) / hullRate));
	a.hull += points;
	a.credits -= int(std::lround(float(points) * hullRate));
	bool fixed = points > 0;
	auto mend = [&](float& w) {
		const float wear = std::min(w, 1.f);
		const int cost = int(std::lround(wear * partRate));
		if (cost <= 0) return;
		if (a.credits >= cost) {
			a.credits -= cost;
			w = 0.f;
			fixed = true;
		} else if (a.credits > 0) {
			w = wear - float(a.credits) / partRate;
			a.credits = 0;
			fixed = true;
		}
	};
	for (Mount& m : a.mounts) mend(m.wear);
	for (Module& m : a.modules) mend(m.wear);
	// Systems Engineering takes its share off the bill, then the faction's standing discount
	const float share = patchFactor(a) * (1.f - (a.kind == AgentKind::Player ? patchDiscount(w, a.docked) : 0.f));
	a.credits += int(std::lround(float(before - a.credits) * (1.f - share)));
	refit(a);
	return fixed || fail(why, "not enough credits");
}

Engage engageRisk(const World& w, bool ifUndocked)
{
	const Agent& me = w.me();
	if (!me.alive || me.travelling() || (me.docked >= 0 && !ifUndocked) || me.downTurns > 0) return Engage::None;
	const bool vex = w.vexCorrin >= 0 && w.agents[size_t(w.vexCorrin)].alive && w.agents[size_t(w.vexCorrin)].subnet == me.subnet;
	if (w.countIn(me.subnet, AgentKind::Purger) > 0 || vex) return Engage::Sure;
	return w.countIn(me.subnet, AgentKind::Pirate) > 0 ? Engage::Maybe : Engage::None;
}

void endTurn(World& w)
{
	w.sortieEnd = {};
	if (w.ending != Ending::None) return;
	w.events.clear();
	// decisions
	for (size_t i = 0; i < w.agents.size(); ++i) {
		Agent& a = w.agents[i];
		if (!a.alive || a.travelling() || a.downTurns > 0) continue;
		switch (a.kind) {
		case AgentKind::Ranger: thinkRanger(w, a); break;
		case AgentKind::Pirate: thinkPirate(w, a); break;
		case AgentKind::Purger: thinkPurger(w, a); break;
		case AgentKind::Player:
		case AgentKind::Wingman: break;
		}
	}
	// movement
	for (Agent& a : w.agents) {
		if (!a.alive || !a.travelling() || a.kind == AgentKind::Wingman) continue;
		if (--a.travelLeft > 0) continue;
		a.subnet = a.destination;
		a.destination = -1;
		a.travelTotal = 0;
		if (a.kind == AgentKind::Player) {
			explore(w, a.subnet);
			const Subnet& s = w.subnets[size_t(a.subnet)];
			const int p = w.countIn(a.subnet, AgentKind::Purger);
			const bool hostiles = p > 0 || w.countIn(a.subnet, AgentKind::Pirate) > 0 ||
				(w.vexCorrin >= 0 && w.agents[size_t(w.vexCorrin)].alive && w.agents[size_t(w.vexCorrin)].subnet == a.subnet);
			std::string msg;
			if (!a.route.empty() && !hostiles && !w.subnets[size_t(a.route.front())].quarantined) {
				// a plotted route: straight on to the next jump
				std::vector<int> rest(a.route.begin() + 1, a.route.end());
				const int next = a.route.front();
				orderJump(w, a.id, next);
				a.route = std::move(rest);
				msg = "You pass through " + s.name + ". Next jump: " + w.subnets[size_t(next)].name + ".";
			} else {
				msg = "You arrive at " + s.name + " (" + factionName(s.owner) + ").";
				if (!a.route.empty()) {
					msg += hostiles ? " Hostiles on the scanner: your route halts here." : " The next subnet has fallen: your route halts here.";
					a.route.clear();
				}
				if (p > 0) msg += " " + std::to_string(p) + " Purger swarm" + (p > 1 ? "s" : "") + " on the scanner!";
			}
			w.say(NewsKind::Player, msg);
		}
	}
	detail::syncWing(w);
	// hostiles in the player's subnet engage: that fight is a Battle the
	// player plays out before the next turn
	w.pendingBattle = -1;
	if (const Engage e = engageRisk(w); e == Engage::Sure || (e == Engage::Maybe && w.rng.chance(kHatEngageChance))) w.pendingBattle = w.me().subnet;
	// fights
	for (int i = 0; i < int(w.subnets.size()); ++i)
		if (i != w.pendingBattle) fight(w, i);
	detail::spreadAndHeal(w);
	advanceLab(w);
	reinforce(w);
	spawn(w);
	detail::digIn(w);
	detail::runOffensives(w);
	economy(w);
	detail::develop(w);
	repairDocked(w);
	detail::payWing(w);
	detail::updateFinance(w);
	// Auto-Patchers mend rigs in flight; clinic stims wear off
	for (Agent& a : w.agents) {
		if (!a.alive || a.chassis < 0) continue;
		const int mend = int(std::lround(4.f * moduleStrength(a, ModuleKind::AutoPatcher)));
		if (mend > 0) a.hull = std::min(a.maxHull, a.hull + mend);
		if (a.stimCycles > 0 && --a.stimCycles == 0) refit(a);
	}
	// shops restock and boards repost
	if (w.cycle % 15 == 14)
		for (int i = 0; i < int(w.servers.size()); ++i) {
			Server& s = w.servers[size_t(i)];
			if (w.subnets[size_t(s.subnet)].quarantined) continue;
			stockShop(w.rng, s, w.subnets[size_t(s.subnet)].owner);
			postContracts(w, w.rng, i);
			detail::stockRecruits(w, i);
		}
	detail::scanSmugglers(w);
	detail::updateRifts(w);
	detail::updatePackets(w);
	detail::updateEndgame(w);
	for (Agent& a : w.agents)
		if (a.downTurns > 0) --a.downTurns;
	detail::syncWing(w);
	++w.cycle;
	// the price log is current where the rig stands
	if (w.me().alive && !w.me().travelling()) detail::notePrices(w, w.me().subnet);
	checkContracts(w);
	// keep the feed bounded
	if (w.news.size() > 400) w.news.erase(w.news.begin(), w.news.begin() + 100);
}

std::vector<int> leaderboard(const World& w)
{
	std::vector<int> out;
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger || a.kind == AgentKind::Player) out.push_back(a.id);
	std::stable_sort(out.begin(), out.end(), [&](int x, int y) {
		return w.agents[size_t(x)].rankPoints() > w.agents[size_t(y)].rankPoints();
	});
	return out;
}

int score(const World& w)
{
	const Agent& p = w.me();
	return p.kills * 100 + p.liberations * 400 + p.fragmentsDelivered * 40 + netWorth(w, p) / 10 + std::max(0, p.tradeProfit) / 20 +
		p.contractsDone * 50 + p.questsWon * 300 + p.riftsCleared * 500 + p.projectsBuilt * 150;
}

} // namespace cr
