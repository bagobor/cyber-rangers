// Tech tiers, hub development and the player's price log (tech.h).

#include "sim/tech.h"
#include "sim/fitting.h"
#include "sim/skills.h"
#include "sim/standing.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace cr {

namespace {

// The development tree. Tier 1 outposts build toward towns, towns toward
// cores; each tier also has projects that specialise the market instead. A climb
// asks for a town's goods: only cores make tier 3 ones, so if climbing needed
// those, a network that lost its cores could never raise another.
const ProjectSpec kProjects[] = {
	{ "Backbone uplink", 1, { Good::MedAlgos, Good::LuxurySims }, 160, +1, Good::Bandwidth,
		"Real fibre to the core: the outpost grows into a town." },
	{ "Bandwidth farm", 1, { Good::Firmware, Good::MedAlgos }, 70, 0, Good::Bandwidth,
		"Racks of cheap relays: more bandwidth packs for sale." },
	{ "Patch depot", 1, { Good::Bandwidth, Good::Compute }, 70, 0, Good::Firmware,
		"A depot that flashes firmware for the whole sector." },
	{ "Fab lab", 2, { Good::MedAlgos, Good::LuxurySims }, 220, +1, Good::Compute,
		"Fabrication for the advanced trades: the town becomes a core." },
	{ "Sim parlours", 2, { Good::Bandwidth, Good::Compute }, 90, 0, Good::LuxurySims,
		"Parlours that render luxury sims on site." },
	{ "Clinic wing", 2, { Good::Firmware, Good::Blueprints }, 90, 0, Good::MedAlgos,
		"A wing that compiles medical algorithms." },
	{ "Research grid", 3, { Good::Firmware, Good::LuxurySims }, 130, 0, Good::Blueprints,
		"A grid of design labs: more industrial blueprints." },
	{ "Compute spire", 3, { Good::Bandwidth, Good::MedAlgos }, 130, 0, Good::Compute,
		"A spire of processors leasing compute futures." },
};
constexpr int kProjectCount = int(sizeof kProjects / sizeof kProjects[0]);

/// The flow a tier adds to a good on top of the faction's profile.
float tierFlow(int tier, Good g)
{
	if (goodContraband(g)) return 0.f;
	const int gt = goodTech(g);
	if (tier == 1) return gt == 1 ? 1.2f : gt == 3 ? -1.4f : 0.f;
	if (tier == 3) return gt == 3 ? 1.f : gt == 1 ? -1.2f : 0.f;
	return 0.f;
}

/// A stream of its own for server `i`; `what` and `cycle` pick a fresh one.
Rng streamFor(const World& w, size_t i, uint64_t what, uint64_t cycle = 0)
{
	return Rng(w.seed * 0x2545F4914F6CDD1Dull ^ (uint64_t(i + 1) * 0x9E3779B97F4A7C15ull) ^ (what * 0xBF58476D1CE4E5B9ull) ^
		(cycle * 0x94D049BB133111EBull) ^ 13u);
}

/// A project for the hub's tier, not the one it just finished when there is a choice.
int pickProject(Rng& r, int tier, int last)
{
	std::vector<int> options;
	for (int k = 0; k < kProjectCount; ++k)
		if (kProjects[k].tier == tier && k != last) options.push_back(k);
	if (options.empty())
		for (int k = 0; k < kProjectCount; ++k)
			if (kProjects[k].tier == tier) options.push_back(k);
	return options.empty() ? -1 : options[size_t(r.below(int(options.size())))];
}

void setTier(Server& s, int tier)
{
	tier = std::clamp(tier, 1, 3);
	for (int g = 0; g < kGoods; ++g) s.flow[size_t(g)] += tierFlow(tier, Good(g)) - tierFlow(s.tech, Good(g));
	s.tech = tier;
}

} // namespace

int goodTech(Good g)
{
	switch (g) {
	case Good::Bandwidth:
	case Good::Firmware: return 1;
	case Good::MedAlgos:
	case Good::LuxurySims:
	case Good::NeuralStims: return 2;
	case Good::Blueprints:
	case Good::Compute:
	case Good::ZeroDays: return 3;
	}
	return 2;
}

const char* tierTitle(int tier)
{
	switch (tier) {
	case 1: return "outpost";
	case 3: return "core";
	default: return "town";
	}
}

int projectCount() { return kProjectCount; }
const ProjectSpec& projectSpec(int index) { return kProjects[std::clamp(index, 0, kProjectCount - 1)]; }

bool projectNeeds(const Server& s, Good g)
{
	if (s.project < 0) return false;
	const ProjectSpec& p = projectSpec(s.project);
	return (p.needs[0] == g || p.needs[1] == g) && !produces(s, g);	// its own output it does not ask for
}

std::vector<Good> projectWants(const Server& s)
{
	std::vector<Good> out;
	if (s.project < 0) return out;
	for (Good g : projectSpec(s.project).needs)
		if (projectNeeds(s, g)) out.push_back(g);
	return out;
}

int marketTrend(const Server& s, Good g)
{
	if (!s.trades || s.equilibrium[size_t(g)] <= 0) return 0;
	if (projectNeeds(s, g)) return -1;
	const float f = s.flow[size_t(g)];
	return produces(s, g) ? 1 : f <= -kMakesFlow ? -1 : 0;
}

float projectAppeal(const World& w, const Agent& a, int server, Good g)
{
	const Server& s = w.servers[size_t(server)];
	if (s.kind != ServerKind::Hub || !projectNeeds(s, g)) return 1.f;
	// no bonus worth chasing while the work stalls or the store already feeds it in full
	const Subnet& sn = w.subnets[size_t(s.subnet)];
	if (sn.quarantined || sn.infection > 0.3f || s.stock[size_t(g)] >= kFullStore) return 1.f;
	const bool home = w.subnets[size_t(s.subnet)].owner == a.faction;
	return 1.15f + 0.35f * (1.f - std::clamp(a.aggression, 0.f, 1.f)) + (home ? 0.15f : 0.f);
}

std::vector<Feeder> builders(const World& w, int server)
{
	const Server& s = w.servers[size_t(server)];
	std::vector<Feeder> out = s.feeders;
	std::stable_sort(out.begin(), out.end(), [](const Feeder& x, const Feeder& y) { return x.units > y.units; });
	if (s.playerFed > 0) out.insert(out.begin(), { w.player, s.playerFed });
	return out;
}

int buildBase(const World& w, int server)
{
	const Server& s = w.servers[size_t(server)];
	int total = s.playerFed;
	for (const Feeder& f : s.feeders) total += f.units;
	return std::max(total, s.project < 0 ? 1 : projectSpec(s.project).goal);
}

int pricesAge(const World& w, int server)
{
	const Server& s = w.servers[size_t(server)];
	return s.seenAt < 0 ? -1 : w.cycle - s.seenAt;
}

void detail::addSpecialties(World& w)
{
	for (size_t i = 0; i < w.servers.size(); ++i) {
		Server& s = w.servers[i];
		if (s.kind != ServerKind::Hub) continue;
		std::array<bool, kGoods> nearby{};	// made one jump away
		for (int l : w.subnets[size_t(s.subnet)].links)
			for (int k : w.subnets[size_t(l)].servers)
				for (int g = 0; g < kGoods; ++g)
					nearby[size_t(g)] |= w.servers[size_t(k)].kind == ServerKind::Hub && produces(w.servers[size_t(k)], Good(g));
		bool own = false;
		std::vector<int> open;
		const int cap = goodsCap(w, int(i));	// a good a newcomer may buy
		for (int g = 0; g < kGoods; ++g) {
			if (goodContraband(Good(g)) || nearby[size_t(g)]) continue;
			if (produces(s, Good(g))) own = true;
			else if (goodTech(Good(g)) <= cap) open.push_back(g);
		}
		if (own || open.empty()) continue;
		Rng r = streamFor(w, i, 5);
		const size_t g = size_t(open[size_t(r.below(int(open.size())))]);
		s.flow[g] = r.range(2.45f, 4.f);	// as much as a faction's own goods (generate.cpp)
		s.stock[g] = 80 + r.below(40);
	}
}

void detail::deepenMarkets(World& w)
{
	for (Server& s : w.servers)
		for (int g = 0; g < kGoods; ++g) {
			s.equilibrium[size_t(g)] *= kMarketDepth;
			s.stock[size_t(g)] *= kMarketDepth;
		}
}

void detail::assignTech(World& w, bool shapeMarkets)
{
	for (size_t i = 0; i < w.servers.size(); ++i) {
		Server& s = w.servers[i];
		Rng r = streamFor(w, i, 1);
		const Faction owner = w.subnets[size_t(s.subnet)].owner;
		const float roll = r.uniform();
		int tier = techTier(owner) + (roll < 0.2f ? -1 : roll >= 0.8f ? 1 : 0);
		if (s.kind == ServerKind::RnD) tier = 3;
		if (s.kind == ServerKind::Darknet) tier = 1 + r.below(3);	// whatever the relay could steal
		s.tech = std::clamp(tier, 1, 3);
		s.project = -1;
		s.progress = s.starved = s.playerFed = 0;
		s.feeders.clear();
		if (s.kind != ServerKind::Hub) continue;
		s.project = pickProject(r, s.tech, -1);
		s.progress = r.below(projectSpec(s.project).goal / 3);	// hubs are mid-way through things
		if (!shapeMarkets) continue;
		for (int g = 0; g < kGoods; ++g) {
			const float d = tierFlow(s.tech, Good(g));
			s.flow[size_t(g)] += d;
			const int cap = std::max(1, s.equilibrium[size_t(g)]) * 3;
			s.stock[size_t(g)] = std::clamp(s.stock[size_t(g)] + int(d * 15.f), 0, cap);
		}
		if (s.tech != techTier(owner)) stockShop(r, s, owner);
	}
	if (!shapeMarkets) return;
	// a new network has a maker for each legal good: a hub that would make it, raised to its tier
	for (int k = 0; k < kGoods; ++k) {
		const Good g = Good(k);
		if (goodContraband(g)) continue;
		if (std::any_of(w.servers.begin(), w.servers.end(), [&](const Server& s) { return produces(s, g); })) continue;
		for (size_t i = 0; i < w.servers.size(); ++i) {
			Server& s = w.servers[i];
			if (s.kind != ServerKind::Hub || s.flow[size_t(g)] < kMakesFlow || s.tech >= goodTech(g)) continue;
			Rng r = streamFor(w, i, 4);
			setTier(s, goodTech(g));
			s.project = pickProject(r, s.tech, -1);
			s.progress = r.below(projectSpec(s.project).goal / 3);
			stockShop(r, s, w.subnets[size_t(s.subnet)].owner);
			break;
		}
	}
}

void detail::develop(World& w)
{
	for (size_t i = 0; i < w.servers.size(); ++i) {
		Server& s = w.servers[i];
		if (s.kind != ServerKind::Hub || s.project < 0) continue;
		const Subnet& sn = w.subnets[size_t(s.subnet)];
		const bool known = w.chart(s.subnet) == Chart::Visited;
		if (sn.quarantined || sn.infection > 0.3f) {
			// Purger code in the subnet: the work stalls, and rots once it holds it
			if (sn.quarantined) s.progress = std::max(0, s.progress - 2);
			continue;
		}
		const ProjectSpec& p = projectSpec(s.project);
		int fed = 0;
		for (Good g : p.needs) {
			// a full store feeds the project fast; a thin one barely at all
			int& stock = s.stock[size_t(g)];
			const int take = std::min({ stock, kProjectFeed, stock * kProjectFeed / kFullStore + (stock > 0 ? 1 : 0) });
			stock -= take;
			fed += take;
		}
		s.progress += fed;
		// hunger builds while the project goes short and ebbs while it is fed; a
		// core runs hot and counts as short below kCoreUpkeep units a cycle
		const bool hungry = s.tech == 3 ? fed < kCoreUpkeep : fed == 0;
		s.starved = hungry ? s.starved + 1 : std::max(0, s.starved - 1);
		if (s.progress >= p.goal) {
			const int done = s.project;
			const std::string where = s.name;
			if (p.tierChange != 0) {
				setTier(s, s.tech + p.tierChange);
				if (w.charted(s.subnet))
					w.say(NewsKind::Market, where + " finishes its " + p.name + " and grows into a tier " + std::to_string(s.tech) + " " +
						tierTitle(s.tech) + ".");
			} else {
				float& f = s.flow[size_t(p.boost)];
				f = std::min(5.f, f + 1.f);
				if (known)
					w.say(NewsKind::Market, where + " opens its " + p.name + ": more " + std::string(goodName(p.boost)) + " for sale.");
			}
			// the builders: a bonus for real help, the player's and the AI Rangers'
			std::vector<std::string> named;
			const int whole = buildBase(w, int(i));
			for (const Feeder& f : builders(w, int(i))) {
				Agent& b = w.agents[size_t(f.agent)];
				if (f.units * 4 < whole || !b.alive) continue;
				const int share = f.units * p.goal / whole;	// units of the goal this builder stands for
				const int bonus = share * kBuildBonus;
				b.credits += bonus;
				++b.projectsBuilt;
				detail::gainXp(w, b, XpSource::Trade, share / 2);
				if (b.kind == AgentKind::Player) {
					w.say(NewsKind::Player, "Your deliveries built " + std::to_string(f.units * 100 / whole) + "% of the " + p.name + " at " + where +
						". The admins send " + std::to_string(bonus) + " credits.");
					detail::shiftStandingAt(w, int(i), kStandProject);
				}
				else
					named.push_back(b.name);
			}
			if (!named.empty() && w.charted(s.subnet)) {
				std::string who = named[0];
				for (size_t k = 1; k < named.size(); ++k) who += (k + 1 == named.size() ? " and " : ", ") + named[k];
				w.say(NewsKind::Ranger, who + " supplied the " + p.name + " at " + where + ".");
			}
			s.feeders.clear();
			Rng r = streamFor(w, i, 2, uint64_t(w.cycle));
			s.project = pickProject(r, s.tech, done);
			s.progress = 0;
			s.playerFed = 0;
			s.starved = 0;
			if (s.tech != techTier(sn.owner) || p.tierChange != 0) stockShop(r, s, sn.owner);
		} else if (s.starved >= kStarveCycles) {
			// a project that goes hungry falls apart; a core that cannot keep up slips back
			s.starved = 0;
			s.progress = s.progress / 2;
			if (s.tech == 3) {
				setTier(s, 2);
				Rng r = streamFor(w, i, 3, uint64_t(w.cycle));
				s.project = pickProject(r, 2, -1);
				s.progress = 0;
				s.playerFed = 0;
				s.feeders.clear();
				stockShop(r, s, sn.owner);
				if (known) w.say(NewsKind::Market, s.name + " cannot feed its " + p.name + " and falls back to a tier 2 town.");
			}
		}
	}
}

void detail::noteSale(World& w, Agent& a, int server, Good g, int qty)
{
	Server& s = w.servers[size_t(server)];
	if (qty <= 0 || !projectNeeds(s, g)) return;
	if (a.kind == AgentKind::Player) {
		s.playerFed += qty;
	} else if (a.kind == AgentKind::Ranger) {
		const auto it = std::find_if(s.feeders.begin(), s.feeders.end(), [&](const Feeder& f) { return f.agent == a.id; });
		if (it != s.feeders.end()) it->units += qty;
		else s.feeders.push_back({ a.id, qty });
	}
}

void detail::notePrices(World& w, int subnet)
{
	for (int sv : w.subnets[size_t(subnet)].servers) {
		Server& s = w.servers[size_t(sv)];
		if (!s.trades) continue;
		for (int g = 0; g < kGoods; ++g) {
			s.seenBuy[size_t(g)] = buyPrice(s, Good(g));
			s.seenSell[size_t(g)] = sellPrice(s, Good(g));
		}
		s.seenAt = w.cycle;
	}
}

} // namespace cr
