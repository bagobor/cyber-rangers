// Network generation: subnets, links, faction territory, servers and their
// markets, and the agents a campaign starts with.

#include "sim/salvage.h"
#include "sim/tech.h"
#include "sim/standing.h"
#include "sim/world.h"
#include "sim/endgame.h"
#include "sim/contracts.h"
#include "sim/fitting.h"
#include "sim/rift.h"
#include "sim/wing.h"
#include "sim/finance.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <queue>

namespace cr {

namespace {

const char* kSyllables[] = { "ar", "bel", "cor", "dax", "eon", "fyr", "gal", "hex", "ion", "jet", "kai", "lum",
	"mox", "nyx", "orb", "pax", "qua", "ryn", "syl", "tor", "umb", "vex", "wyr", "xen", "yor", "zed" };

const char* kRangerHandles[] = { "Kestrel", "Nullbyte", "Mara Vey", "Ostrander", "Glitchmoth", "Iona Sharpe",
	"Patchwork", "Rook-9", "Sable Quill", "Tamsin Okoro", "Vantablack", "Wirefox", "Yuki Lattice", "Zero Cool Jr.",
	"Halcyon", "Brutus.exe" };

const char* kPirateHandles[] = { "Grin", "Lockjaw", "Mirrorshade", "Static Pete", "The Lien", "Smokescreen" };

// the player's random handles (randomHandle()): a word from each list, now and then a tag
const char* kHandleFirst[] = { "Cipher", "Ghost", "Vector", "Echo", "Shard", "Lumen", "Flux", "Nova", "Raster", "Sigil",
	"Tracer", "Kernel", "Proxy", "Cobalt", "Neon", "Quartz", "Relay", "Socket", "Vesper", "Mercury", "Jinx", "Ember",
	"Onyx", "Pixel" };
const char* kHandleLast[] = { "Wren", "Fox", "Runner", "Kite", "Lark", "Drake", "Vale", "Jackal", "Heron", "Moth",
	"Viper", "Hollow", "Spark", "Reed", "Marlow", "Quill", "Rider", "Shrike", "Talon", "Cross", "Locke", "Wolfe" };

std::string capitalised(std::string s)
{
	if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 'a' + 'A');
	return s;
}

std::string subnetName(Rng& rng, std::vector<std::string>& used)
{
	for (int attempt = 0; attempt < 100; ++attempt) {
		std::string n = kSyllables[rng.below(26)];
		n += kSyllables[rng.below(26)];
		n = capitalised(n);
		if (rng.chance(0.35f)) n += "-" + std::to_string(rng.below(9) + 1);
		if (std::find(used.begin(), used.end(), n) == used.end()) {
			used.push_back(n);
			return n;
		}
	}
	used.push_back("Subnet-" + std::to_string(used.size()));
	return used.back();
}

/// What each faction's hubs make (+) and want (-).
struct Profile {
	Good makes[2];
	Good wants[2];
};
const Profile kProfiles[kFactions] = {
	{ { Good::Firmware, Good::Blueprints }, { Good::LuxurySims, Good::MedAlgos } },		// Iron-Nodes
	{ { Good::Firmware, Good::LuxurySims }, { Good::Compute, Good::Bandwidth } },		// Proxy-Guild
	{ { Good::MedAlgos, Good::Bandwidth }, { Good::Blueprints, Good::Firmware } },		// Standard-OS
	{ { Good::Blueprints, Good::LuxurySims }, { Good::Compute, Good::Bandwidth } },		// Neural-Weavers
	{ { Good::Compute, Good::Firmware }, { Good::LuxurySims, Good::Blueprints } },		// Core-Architects
};

void setupMarket(Rng& rng, Server& s, Faction owner)
{
	for (int g = 0; g < kGoods; ++g) {
		s.equilibrium[size_t(g)] = 60;
		s.stock[size_t(g)] = 40 + rng.below(30);
		s.flow[size_t(g)] = rng.range(-0.6f, 0.6f);
	}
	if (s.kind == ServerKind::Darknet) {
		for (Good g : { Good::ZeroDays, Good::NeuralStims }) {
			s.flow[size_t(g)] = rng.range(1.5f, 3.f);
			s.stock[size_t(g)] = 70 + rng.below(30);
		}
		for (Good g : { Good::Firmware, Good::Compute }) s.flow[size_t(g)] = -rng.range(1.f, 2.5f);
		return;
	}
	const bool contrabandOk = owner == Faction::ProxyGuild;
	for (Good g : { Good::ZeroDays, Good::NeuralStims }) {
		// Legal space has no contraband market, except for what the
		// Proxy-Guild looks away from: it buys and never makes.
		s.stock[size_t(g)] = 0;
		s.flow[size_t(g)] = contrabandOk ? -rng.range(1.f, 2.f) : 0.f;
		s.equilibrium[size_t(g)] = contrabandOk ? 40 : 0;
	}
	if (owner == Faction::None) return;
	const Profile& p = kProfiles[int(owner)];
	for (Good g : p.makes) {
		s.flow[size_t(g)] = rng.range(2.45f, 4.f);	// still 1 or more after a tier's penalty (tech.cpp)
		s.stock[size_t(g)] = 80 + rng.below(40);
	}
	for (Good g : p.wants) {
		s.flow[size_t(g)] = -rng.range(1.5f, 4.f);
		s.stock[size_t(g)] = 10 + rng.below(20);
	}
}

} // namespace

const char* networkSizeName(NetworkSize n)
{
	switch (n) {
	case NetworkSize::Small: return "Small";
	case NetworkSize::Standard: return "Standard";
	case NetworkSize::Large: return "Large";
	}
	return "?";
}

const char* pressureName(Pressure p)
{
	switch (p) {
	case Pressure::Low: return "Low";
	case Pressure::Standard: return "Standard";
	case Pressure::High: return "High";
	}
	return "?";
}

bool handleChar(unsigned c)
{
	// DejaVu Sans's left-to-right alphabets: Latin, Greek, Cyrillic, Armenian,
	// Georgian. The HUD lays out no right-to-left text.
	constexpr std::pair<unsigned, unsigned> kRanges[] = { { 0x20, 0x7E }, { 0xA0, 0xAC }, { 0xAE, 0x24F }, { 0x370, 0x3FF },
		{ 0x400, 0x52F }, { 0x531, 0x58A }, { 0x10A0, 0x10FF }, { 0x1E00, 0x1FFF } };
	return std::any_of(std::begin(kRanges), std::end(kRanges), [c](const auto& r) { return c >= r.first && c <= r.second; });
}

std::string randomHandle(Rng& rng)
{
	for (;;) {
		std::string h = kHandleFirst[size_t(rng.below(int(std::size(kHandleFirst))))];
		const int style = rng.below(4);
		if (style == 3)	// a one-word handle with a number tag, like "Proxy-42"
			h += "-" + std::to_string(2 + rng.below(98));
		else
			h += std::string(" ") + kHandleLast[size_t(rng.below(int(std::size(kHandleLast))))];
		// never an AI Ranger's or a crew's handle
		bool taken = false;
		for (const char* n : kRangerHandles) taken = taken || h == n;
		for (const char* n : kPirateHandles) taken = taken || h == n;
		if (!taken) return h;
	}
}

GenOptions campaignOptions(NetworkSize n, Pressure p, const std::string& handle)
{
	GenOptions o;
	o.network = n;
	o.difficulty = p;
	o.handle = handle;
	// the played networks: bigger than the defaults, which tests and debug runs keep
	switch (n) {
	case NetworkSize::Small:
		o.subnets = 22;
		o.rangers = 10;
		o.pirates = 3;
		o.size = { 110.f, 66.f };
		break;
	case NetworkSize::Standard:
		o.subnets = 32;
		o.rangers = 16;
		o.pirates = 5;
		o.size = { 140.f, 84.f };
		break;
	case NetworkSize::Large:
		o.subnets = 46;
		o.rangers = 22;
		o.pirates = 7;
		o.size = { 170.f, 102.f };
		break;
	}
	switch (p) {
	case Pressure::Low:
		o.startSwarms = 2;
		o.pressure = 0.7f;
		break;
	case Pressure::Standard: break;
	case Pressure::High:
		o.startSwarms = 5;
		o.pressure = 1.35f;
		break;
	}
	return o;
}

World generate(uint64_t seed, const GenOptions& o)
{
	World w;
	w.seed = seed;
	w.options = o;
	w.rng = Rng(seed);
	Rng& rng = w.rng;

	// --- subnets: rejection sampling, the rightmost one is the Deep Subnet
	const float margin = 6.f;
	const float minDist = std::min(o.size.x, o.size.y) / std::sqrt(float(o.subnets)) * 1.05f;
	std::vector<std::string> names;
	for (int tries = 0; int(w.subnets.size()) < o.subnets && tries < 20000; ++tries) {
		glm::vec2 p{ rng.range(margin, o.size.x - margin), rng.range(margin, o.size.y - margin) };
		bool ok = true;
		for (const Subnet& s : w.subnets)
			if (glm::distance(s.pos, p) < minDist) { ok = false; break; }
		if (!ok) continue;
		Subnet s;
		s.pos = p;
		w.subnets.push_back(s);
	}
	const int n = int(w.subnets.size());
	for (Subnet& s : w.subnets) s.name = subnetName(rng, names);

	// --- links: a minimum spanning tree, then each subnet's two nearest
	// neighbours when they are close
	struct Edge { float d; int a, b; };
	std::vector<Edge> edges;
	for (int a = 0; a < n; ++a)
		for (int b = a + 1; b < n; ++b) edges.push_back({ glm::distance(w.subnets[size_t(a)].pos, w.subnets[size_t(b)].pos), a, b });
	std::sort(edges.begin(), edges.end(), [](const Edge& x, const Edge& y) { return x.d < y.d; });
	std::vector<int> parent(static_cast<size_t>(n));
	std::iota(parent.begin(), parent.end(), 0);
	auto root = [&](int x) { while (parent[size_t(x)] != x) x = parent[size_t(x)] = parent[size_t(parent[size_t(x)])]; return x; };
	auto link = [&](int a, int b) {
		if (w.linked(a, b)) return;
		w.subnets[size_t(a)].links.push_back(b);
		w.subnets[size_t(b)].links.push_back(a);
	};
	for (const Edge& e : edges) {
		const int ra = root(e.a), rb = root(e.b);
		if (ra == rb) continue;
		parent[size_t(ra)] = rb;
		link(e.a, e.b);
	}
	for (int a = 0; a < n; ++a) {
		std::vector<std::pair<float, int>> near;
		for (int b = 0; b < n; ++b)
			if (b != a) near.push_back({ glm::distance(w.subnets[size_t(a)].pos, w.subnets[size_t(b)].pos), b });
		std::sort(near.begin(), near.end());
		for (size_t i = 0; i < 2 && i < near.size(); ++i)
			if (near[i].first < minDist * 1.8f) link(a, near[i].second);
	}

	// --- the Deep Subnet: the one furthest right
	w.deepSubnet = 0;
	for (int i = 1; i < n; ++i)
		if (w.subnets[size_t(i)].pos.x > w.subnets[size_t(w.deepSubnet)].pos.x) w.deepSubnet = i;
	{
		Subnet& d = w.subnets[size_t(w.deepSubnet)];
		d.deep = true;
		d.name = "Deep Subnet";
		d.infection = 1.f;
		d.quarantined = true;
	}

	// --- faction territory: five capitals far apart (from the far left),
	// then a breadth-first flood over the links
	std::vector<int> capitals;
	{
		int first = 0;
		for (int i = 1; i < n; ++i)
			if (w.subnets[size_t(i)].pos.x < w.subnets[size_t(first)].pos.x) first = i;
		capitals.push_back(first);
		while (int(capitals.size()) < kFactions && int(capitals.size()) < n - 1) {
			int best = -1;
			float bestD = -1.f;
			for (int i = 0; i < n; ++i) {
				if (i == w.deepSubnet || std::find(capitals.begin(), capitals.end(), i) != capitals.end()) continue;
				float d = std::numeric_limits<float>::max();
				for (int c : capitals) d = std::min(d, glm::distance(w.subnets[size_t(i)].pos, w.subnets[size_t(c)].pos));
				if (d > bestD) { bestD = d; best = i; }
			}
			capitals.push_back(best);
		}
		// shuffle which faction gets which capital
		std::vector<int> order(capitals.size());
		std::iota(order.begin(), order.end(), 0);
		for (size_t i = order.size(); i > 1; --i) std::swap(order[i - 1], order[size_t(rng.below(int(i)))]);
		std::queue<int> q;
		for (size_t i = 0; i < capitals.size(); ++i) {
			w.subnets[size_t(capitals[i])].owner = Faction(order[i]);
			q.push(capitals[i]);
		}
		while (!q.empty()) {
			const int s = q.front();
			q.pop();
			for (int l : w.subnets[size_t(s)].links) {
				Subnet& t = w.subnets[size_t(l)];
				if (t.owner != Faction::None || t.deep) continue;
				t.owner = w.subnets[size_t(s)].owner;
				q.push(l);
			}
		}
	}

	// --- servers: a hub in every subnet, services spread around
	auto addServer = [&](int subnet, ServerKind kind) {
		Server s;
		s.kind = kind;
		s.subnet = subnet;
		s.name = w.subnets[size_t(subnet)].name + " " + serverKindName(kind);
		s.trades = kind == ServerKind::Hub || kind == ServerKind::Darknet;
		s.tech = techTier(w.subnets[size_t(subnet)].owner);	// assignTech() sets the real one below
		setupMarket(rng, s, w.subnets[size_t(subnet)].owner);
		stockShop(rng, s, w.subnets[size_t(subnet)].owner);
		w.subnets[size_t(subnet)].servers.push_back(int(w.servers.size()));
		w.servers.push_back(std::move(s));
	};
	std::vector<int> open;
	for (int i = 0; i < n; ++i) {
		if (i == w.deepSubnet) continue;
		addServer(i, ServerKind::Hub);
		open.push_back(i);
	}
	const ServerKind services[] = { ServerKind::RangerNode, ServerKind::RangerNode, ServerKind::RnD, ServerKind::RnD,
		ServerKind::Exchange, ServerKind::Exchange, ServerKind::Clinic, ServerKind::Clinic, ServerKind::Darknet,
		ServerKind::Darknet, ServerKind::Clinic, ServerKind::Exchange };
	for (ServerKind k : services) {
		// at most three servers a subnet
		std::vector<int> room;
		for (int s : open)
			if (w.subnets[size_t(s)].servers.size() < 3) room.push_back(s);
		if (room.empty()) break;
		addServer(room[size_t(rng.below(int(room.size())))], k);
	}

	// --- Coalition fleets: Iron-Nodes keep more
	for (Subnet& s : w.subnets) {
		if (s.deep) continue;
		s.fleet = rng.below(2) + (s.owner == Faction::IronNodes ? 1 : 0);
	}

	// --- agents
	auto hubOf = [&](int subnet) {
		for (int sv : w.subnets[size_t(subnet)].servers)
			if (w.servers[size_t(sv)].kind == ServerKind::Hub) return sv;
		return -1;
	};
	auto addAgent = [&](Agent a) {
		a.id = int(w.agents.size());
		w.agents.push_back(std::move(a));
		return int(w.agents.size()) - 1;
	};

	// the player: a Standard-OS hub, far from the front if there is a choice
	{
		int home = open.front();
		float far = -1.f;
		for (int s : open) {
			const float d = glm::distance(w.subnets[size_t(s)].pos, w.subnets[size_t(w.deepSubnet)].pos);
			const float pref = d + (w.subnets[size_t(s)].owner == Faction::StandardOS ? 1000.f : 0.f);
			if (pref > far) { far = pref; home = s; }
		}
		Agent p;
		p.name = o.handle.empty() ? "You" : o.handle;
		p.kind = AgentKind::Player;
		p.faction = Faction::StandardOS;
		p.subnet = home;
		p.docked = hubOf(home);
		p.credits = 1500;
		p.hull = p.maxHull = 120;
		p.attack = 12;
		p.capacity = 40;
		outfit(p, rng);
		w.player = addAgent(p);
		detail::initStanding(w);
	}

	for (int i = 0; i < o.rangers; ++i) {
		Agent a;
		a.name = kRangerHandles[size_t(i) % std::size(kRangerHandles)];
		a.kind = AgentKind::Ranger;
		a.subnet = open[size_t(rng.below(int(open.size())))];
		a.faction = w.subnets[size_t(a.subnet)].owner;
		a.credits = 800 + rng.below(1200);
		a.hull = a.maxHull = 90 + rng.below(50);
		a.attack = 8 + rng.below(7);
		a.capacity = 30 + rng.below(30);
		a.aggression = rng.uniform();
		outfit(a, rng);
		addAgent(a);
	}
	for (int i = 0; i < o.pirates; ++i) {
		Agent a;
		a.name = kPirateHandles[size_t(i) % std::size(kPirateHandles)];
		a.kind = AgentKind::Pirate;
		a.faction = Faction::None;
		a.subnet = open[size_t(rng.below(int(open.size())))];
		a.hull = a.maxHull = kBlackHatHull;
		a.attack = 9;
		a.credits = 300;
		outfit(a, rng);
		addAgent(a);
	}
	for (int i = 0; i < o.startSwarms; ++i) {
		Agent a;
		a.name = "Swarm #" + std::to_string(w.nextSwarmNumber++);
		a.kind = AgentKind::Purger;
		a.faction = Faction::None;
		a.subnet = w.deepSubnet;
		a.hull = a.maxHull = 70;
		a.attack = 11;
		outfit(a, rng);
		addAgent(a);
	}
	detail::spawnPrime(w);
	// tech tiers, from their own stream so the rest of the network stays as it was
	detail::assignTech(w, true);
	detail::addSpecialties(w);
	detail::deepenMarkets(w);
	// the player's charts: home and its neighbours, and the Deep Subnet
	w.charts.assign(size_t(n), Chart::Hidden);
	explore(w, w.me().subnet);
	// the front already burns next to the Deep Subnet
	for (int l : w.subnets[size_t(w.deepSubnet)].links) w.subnets[size_t(l)].infection = 0.25f;

	// job boards, from their own stream so the rest of the network stays as it was
	{
		Rng boards(seed * 0xD1B54A32D192ED03ull + 5u);
		for (int i = 0; i < int(w.servers.size()); ++i) postContracts(w, boards, i);
		for (int i = 0; i < int(w.servers.size()); ++i) detail::stockRecruits(w, i);
		// a first rift, one jump from home, so a new pilot sees one early
		std::vector<int> near;
		for (int l : w.subnets[size_t(w.me().subnet)].links)
			if (!w.subnets[size_t(l)].deep) near.push_back(l);
		if (!near.empty()) openRift(w, near[size_t(boards.below(int(near.size())))], 0, 10);	// grade F
	}
	detail::seedPackets(w);

	w.say(NewsKind::War, "Purger swarms pour out of the Deep Subnet. The Federated Mesh calls for Rangers.");
	w.say(NewsKind::Player, "Your rig boots at " + w.subnets[size_t(w.me().subnet)].name + ". 1500 credits, one empty hold.");
	if (!w.rifts.empty())
		w.say(NewsKind::Info, "A grade F Zero-Day Rift flickers in " + w.subnets[size_t(w.rifts[0].subnet)].name +
				", one jump away. Rogue daemons inside, a cache behind them.");
	detail::initFinance(w);
	return w;
}

} // namespace cr
