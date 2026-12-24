// Rig fitting, shops and the Cyber-Clinic (fitting.h).

#include "sim/fitting.h"
#include "sim/skills.h"
#include "sim/internal.h"
#include "sim/standing.h"
#include "sim/strain.h"

#include <algorithm>
#include <limits>
#include <cmath>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

const ChassisSpec kChassis[kChassisCount] = {
	// name        hull cargo mounts slots speed evasion turn core price  tier maker
	{ "Courier", 90, 60, 2, 2, 3.6f, 0.14f, 1.8f, 1, 2500, 1, Faction::None, "Cheap and quick, a big hold, thin skin" },
	{ "Pathfinder", 120, 40, 3, 3, 3.5f, 0.12f, 1.5f, 2, 4000, 1, Faction::StandardOS, "The Ranger standard: good at everything" },
	{ "Hauler", 140, 110, 2, 3, 3.0f, 0.06f, 1.0f, 2, 8500, 2, Faction::ProxyGuild, "A smuggler's hold with an engine" },
	{ "Bulwark", 230, 50, 4, 3, 2.9f, 0.04f, 1.0f, 3, 11000, 2, Faction::IronNodes, "Iron-Nodes armour: slow, and hard to kill" },
	{ "Wraith", 110, 35, 3, 4, 4.4f, 0.22f, 2.0f, 2, 24000, 3, Faction::NeuralWeavers, "Light, fast and hard to hit" },
	{ "Arbiter", 180, 60, 5, 5, 3.8f, 0.15f, 1.3f, 3, 32000, 3, Faction::CoreArchitects, "Core-Architect flagship: five mounts" },
	// tier 4: no hub makes it; an R&D Sandbox's prototype bay builds it from a blueprint (prototypes.h)
	{ "Leviathan", 280, 70, 6, 5, 3.6f, 0.10f, 1.1f, 4, 52000, 4, Faction::None, "A Carrier's frame rebuilt for a Ranger: six mounts, a Mk IV core bay" },
};

// energy cores: Mk I just feeds the starting Pathfinder's three guns, so a
// fourth gun, or a second frag, wants a bigger core. Higher marks of gun and
// module draw more (weaponEnergy, moduleDraw): a core keeps up with gear of its
// own mark, and gear above it starves the guns.
const CoreSpec kCores[kTopMark] = {
	// output store firewall
	{ 7, 14, 15 },
	{ 11, 22, 30 },
	{ 17, 34, 45 },
	{ 24, 48, 60 },	// Mk IV: prototype lab only
};
constexpr int kCoreBase = 1200;

// each mark costs 2.5 times the last: prices climb on a log scale, like the power
constexpr float kTierPrice[kTopMark] = { 1.f, 2.5f, 6.25f, 15.6f };
constexpr int kWeaponBase[kWeapons] = { 600, 700, 1100, 0, 0, 0 };
constexpr int kModuleBase[kModuleKinds] = { 800, 900, 1000, 700, 750 };
constexpr int kRelicPrice[kRelics] = { 4000, 4500, 3500, 3000 };
constexpr float kDarknetMarkup = 1.35f;
constexpr float kFactionDiscount = 0.85f;
constexpr float kTradeIn = 0.6f;

int tierIndex(int tier) { return std::clamp(tier, 1, kTopMark) - 1; }

/// A faction's own line: always on its shelves at the top mark.
bool specialty(Faction f, ShopItem::Kind kind, int id)
{
	switch (f) {
	case Faction::IronNodes: return kind == ShopItem::Kind::Weapon && Weapon(id) == Weapon::FragPacket;
	case Faction::ProxyGuild: return kind == ShopItem::Kind::Module && ModuleKind(id) == ModuleKind::DataSiphon;
	case Faction::NeuralWeavers:
		return kind == ShopItem::Kind::Module && (ModuleKind(id) == ModuleKind::FirewallGen || ModuleKind(id) == ModuleKind::PingRadar);
	case Faction::CoreArchitects: return true;
	case Faction::StandardOS:
	case Faction::None: break;
	}
	return false;
}

int basePrice(ShopItem::Kind kind, int id, int tier)
{
	switch (kind) {
	case ShopItem::Kind::Chassis: return kChassis[id].price;
	case ShopItem::Kind::Weapon: return weaponPrice(Weapon(id), tier);
	case ShopItem::Kind::Module: return modulePrice(ModuleKind(id), tier);
	case ShopItem::Kind::Relic: return relicPrice(Relic(id));
	case ShopItem::Kind::Core: return corePrice(tier);
	}
	return 0;
}

Server* dockedAt(World& w, Agent& a, std::string* why, std::initializer_list<ServerKind> kinds, const char* where)
{
	if (a.docked < 0) return fail(why, where), nullptr;
	Server& s = w.servers[size_t(a.docked)];
	for (ServerKind k : kinds)
		if (s.kind == k) return &s;
	return fail(why, where), nullptr;
}

} // namespace

// ---------------------------------------------------------------------------
// the catalogue
// ---------------------------------------------------------------------------

const ChassisSpec& chassisSpec(int c) { return kChassis[std::clamp(c, 0, kChassisCount - 1)]; }

const char* tierName(int tier)
{
	static const char* names[kTopMark] = { "Mk I", "Mk II", "Mk III", "Mk IV" };
	return names[tierIndex(tier)];
}

const char* moduleName(ModuleKind k)
{
	switch (k) {
	case ModuleKind::Router: return "Overclock Router";
	case ModuleKind::FirewallGen: return "Firewall Generator";
	case ModuleKind::AutoPatcher: return "Auto-Patcher";
	case ModuleKind::DataSiphon: return "Data-Siphon";
	case ModuleKind::PingRadar: return "Ping-Radar";
	}
	return "?";
}

std::string moduleEffect(ModuleKind k, int tier)
{
	const int t = std::clamp(tier, 1, kTopMark);
	switch (k) {
	case ModuleKind::Router: return "+" + std::to_string(4 * t) + "/10 speed, jumps " + std::to_string(15 * t) + "% faster";
	case ModuleKind::FirewallGen: return "+" + std::to_string(15 * t) + " firewall";
	case ModuleKind::AutoPatcher: return "+" + std::to_string(2 * t) + " hull a round, +" + std::to_string(4 * t) + " a cycle";
	case ModuleKind::DataSiphon: return std::to_string(40 * t) + " cr salvage a kill, finds relics";
	case ModuleKind::PingRadar: return "+" + std::to_string(4 * t) + "% to hit";
	}
	return "";
}

const char* relicName(Relic r)
{
	switch (r) {
	case Relic::JumpLattice: return "Jump Lattice";
	case Relic::PayloadAmp: return "Payload Amplifier";
	case Relic::FirewallSnap: return "Firewall Snapback";
	case Relic::GhostHandshake: return "Ghost Handshake";
	}
	return "?";
}

const char* relicEffect(Relic r)
{
	switch (r) {
	case Relic::JumpLattice: return "every jump takes a cycle less";
	case Relic::PayloadAmp: return "+20% damage";
	case Relic::FirewallSnap: return "firewall refills once a battle";
	case Relic::GhostHandshake: return "+8% evasion";
	}
	return "";
}

int weaponPrice(Weapon w, int tier) { return int(std::lround(float(kWeaponBase[int(w)]) * kTierPrice[tierIndex(tier)])); }
int modulePrice(ModuleKind k, int tier) { return int(std::lround(float(kModuleBase[int(k)]) * kTierPrice[tierIndex(tier)])); }
int relicPrice(Relic r) { return kRelicPrice[int(r)]; }

const CoreSpec& coreSpec(int mark) { return kCores[tierIndex(mark)]; }
int corePrice(int mark) { return int(std::lround(float(kCoreBase) * kTierPrice[tierIndex(mark)])); }

std::string coreEffect(int mark)
{
	const CoreSpec& c = coreSpec(mark);
	return std::to_string(c.output) + " energy a round, stores " + std::to_string(c.store) + ", powers " + std::to_string(c.firewall) +
		" firewall";
}

int weaponEnergy(const Mount& m) { return weaponSpec(m.weapon).energy + std::max(0, m.tier - 1); }

int moduleDraw(const Agent& a)
{
	int halves = 0;
	for (const Module& m : a.modules)
		if (!m.broken()) halves += std::max(0, m.tier - 1);
	return halves / 2;
}

namespace {

/// Energy the armed, working weapons take a round, each firing as often as it reloads.
float gunDemand(const Agent& a)
{
	float d = 0.f;
	for (const Mount& m : a.mounts) {
		if (!m.armed || m.broken()) continue;
		d += float(weaponEnergy(m)) / shotInterval(weaponSpec(m.weapon));
	}
	return d;
}

} // namespace

float energyDemand(const Agent& a) { return float(moduleDraw(a)) + gunDemand(a); }

float fireRate(const Agent& a)
{
	const float d = gunDemand(a);
	if (a.core <= 0 || d <= 0.f) return 1.f;
	return std::clamp((float(coreSpec(a.core).output) * systemsFactor(a) - float(moduleDraw(a))) / d, 0.f, 1.f);
}

float corruptionPenalty(float corruption)
{
	const int pct = int(std::floor(std::clamp(corruption, 0.f, 1.f) * 100.f + 1e-3f));
	if (pct < 10) return 0.f;
	if (pct < 20) return 0.01f;
	if (pct < 30) return 0.04f;
	return 0.08f + 0.02f * float((pct - 30) / 5);
}

int nextCorruptionStep(float corruption)
{
	const int pct = int(std::floor(std::clamp(corruption, 0.f, 1.f) * 100.f + 1e-3f));
	if (pct < 10) return 10;
	if (pct < 20) return 20;
	if (pct < 30) return 30;
	const int next = 30 + 5 * ((pct - 30) / 5 + 1);
	return next > 100 ? 101 : next;
}

float systemsFactor(const Agent& a) { return 1.f - corruptionPenalty(a.corruption); }

int weaponDamage(const Mount& m)
{
	const WeaponSpec& s = weaponSpec(m.weapon);
	return int(std::lround(float(s.damage) * (1.f + s.perMark * float(tierIndex(m.tier)))));
}

float weaponAccuracy(const Mount& m) { return weaponSpec(m.weapon).accuracy + 0.04f * float(tierIndex(m.tier)); }

float moduleStrength(const Module& m) { return m.broken() ? 0.f : float(std::clamp(m.tier, 1, kTopMark)) * (1.f - 0.6f * m.wear); }

float moduleStrength(const Agent& a, ModuleKind k)
{
	float best = 0.f;
	for (const Module& m : a.modules)
		if (m.kind == k) best = std::max(best, moduleStrength(m));
	return best;
}

bool hasRelic(const Agent& a, Relic r) { return std::find(a.relics.begin(), a.relics.end(), r) != a.relics.end(); }

RigBonus rigBonus(const Agent& a)
{
	RigBonus b;
	const float systems = systemsFactor(a);
	b.accuracy = 0.04f * moduleStrength(a, ModuleKind::PingRadar) + skillAccuracy(a);
	b.targeting = systems;
	b.damage = (hasRelic(a, Relic::PayloadAmp) ? 1.2f : 1.f) * (a.stimCycles > 0 ? 1.15f : 1.f) * skillDamage(a) * systems;
	b.patchPerRound = int(std::lround(2.f * moduleStrength(a, ModuleKind::AutoPatcher) * systems));
	b.firewallSnap = hasRelic(a, Relic::FirewallSnap);
	const float siphon = moduleStrength(a, ModuleKind::DataSiphon);
	b.salvage = int(std::lround(40.f * siphon));
	b.relicChance = 0.03f + 0.03f * siphon;
	return b;
}

void refit(Agent& a)
{
	if (a.chassis < 0) return;
	const ChassisSpec& c = chassisSpec(a.chassis);
	a.maxHull = c.hull;
	a.hull = std::min(a.hull, a.maxHull);
	a.capacity = c.capacity;
	a.core = std::clamp(a.core, 1, c.core);	// every rig has a core, no larger than its bay
	// corruption wears every system down by the same share (systemsFactor)
	const float systems = systemsFactor(a);
	a.maxFirewall = int(std::lround(float(coreSpec(a.core).firewall + int(std::lround(15.f * moduleStrength(a, ModuleKind::FirewallGen)))) * systems));
	a.speed = (c.speed + 0.4f * moduleStrength(a, ModuleKind::Router) + (a.stimCycles > 0 ? 0.5f : 0.f)) * systems;
	const float evasion = c.evasion + (hasRelic(a, Relic::GhostHandshake) ? 0.08f : 0.f);
	a.evasion = (evasion + skillEvasion(a)) * systems;
}

int techTier(Faction f)
{
	switch (f) {
	case Faction::NeuralWeavers:
	case Faction::CoreArchitects: return 3;
	case Faction::IronNodes:
	case Faction::ProxyGuild:
	case Faction::StandardOS: return 2;
	case Faction::None: break;
	}
	return 1;
}

// ---------------------------------------------------------------------------
// shops
// ---------------------------------------------------------------------------

void stockShop(Rng& rng, Server& s, Faction owner)
{
	s.shop.clear();
	auto add = [&](ShopItem::Kind kind, int id, int tier, float markup) {
		s.shop.push_back({ kind, id, tier, int(std::lround(float(basePrice(kind, id, tier)) * markup)) });
	};
	if (s.kind == ServerKind::Hub) {
		const int top = std::clamp(s.tech, 1, 3);
		for (int c = 0; c < kChassisCount; ++c) {
			const ChassisSpec& spec = kChassis[c];
			if (spec.tier > top) continue;
			if (spec.maker == Faction::None || spec.maker == owner || rng.chance(0.25f)) add(ShopItem::Kind::Chassis, c, 1, 1.f);
		}
		for (int t = 1; t <= top; ++t) add(ShopItem::Kind::Core, 0, t, 1.f);	// every mark the hub's tech makes, no draw
		for (int wpn = 0; wpn < int(Weapon::PurgeSpike); ++wpn)
			for (int t = 1; t <= top; ++t)
				if (t == 1 || rng.chance(0.55f) || (t == top && specialty(owner, ShopItem::Kind::Weapon, wpn)))
					add(ShopItem::Kind::Weapon, wpn, t, 1.f);
		for (int k = 0; k < kModuleKinds; ++k)
			for (int t = 1; t <= top; ++t)
				if (rng.chance(t == 1 ? 0.8f : 0.45f) || (t == top && specialty(owner, ShopItem::Kind::Module, k)))
					add(ShopItem::Kind::Module, k, t, 1.f);
	} else if (s.kind == ServerKind::Darknet) {
		// the black market: any mark, anyone's tech, a markup, now and then a relic
		for (int i = 0; i < 5; ++i) {
			const int t = 1 + rng.below(3);
			const bool weapon = rng.chance(0.5f);
			const ShopItem::Kind kind = weapon ? ShopItem::Kind::Weapon : ShopItem::Kind::Module;
			const int id = weapon ? rng.below(int(Weapon::PurgeSpike)) : rng.below(kModuleKinds);
			const bool dup = std::any_of(s.shop.begin(), s.shop.end(),
				[&](const ShopItem& it) { return it.kind == kind && it.id == id && it.tier == t; });
			if (!dup) add(kind, id, t, kDarknetMarkup);	// a repeat leaves the shelf one item short
		}
		if (rng.chance(0.4f)) add(ShopItem::Kind::Relic, rng.below(kRelics), 1, 1.f);
		std::stable_sort(s.shop.begin(), s.shop.end(), [](const ShopItem& a, const ShopItem& b) {
			return std::make_tuple(int(a.kind), a.id, a.tier) < std::make_tuple(int(b.kind), b.id, b.tier);
		});
	}
}

int shopItemTier(const ShopItem& item)
{
	switch (item.kind) {
	case ShopItem::Kind::Chassis: return chassisSpec(item.id).tier;
	case ShopItem::Kind::Relic: return 1;
	default: return item.tier;
	}
}

int shopPrice(const World& w, const Agent& rig, int server, int index)
{
	const Server& s = w.servers[size_t(server)];
	const ShopItem& item = s.shop[size_t(index)];
	float price = float(item.price);
	if (s.kind == ServerKind::Hub && w.subnets[size_t(s.subnet)].owner == rig.faction) price *= kFactionDiscount;
	if (item.kind == ShopItem::Kind::Chassis && rig.chassis >= 0) price -= float(chassisSpec(rig.chassis).price) * kTradeIn;
	if (item.kind == ShopItem::Kind::Core) price -= float(sellValue(rig, ShopItem::Kind::Core, 0));	// the old core goes back
	return std::max(0, int(std::lround(price)));
}

bool buyItem(World& w, int id, int index, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	Server* s = dockedAt(w, a, why, { ServerKind::Hub, ServerKind::Darknet }, "dock at a hub or a darknet relay to shop");
	if (!s) return false;
	if (a.chassis < 0) return fail(why, "no rig to fit");
	if (index < 0 || index >= int(s->shop.size())) return fail(why, "not for sale here");
	const ShopItem item = s->shop[size_t(index)];
	if (a.kind == AgentKind::Player && shopItemTier(item) > gearCap(w, a.docked)) {
		if (why) *why = "needs " + unlockNeed(w, a.docked, shopItemTier(item), false);
		return false;
	}
	if (!fitItem(a, item, shopPrice(w, a, a.docked, index), why)) return false;
	if (item.kind == ShopItem::Kind::Relic) s->shop.erase(s->shop.begin() + index);	// one of a kind
	return true;
}

bool fitItem(Agent& a, const ShopItem& item, int price, std::string* why)
{
	if (a.chassis < 0) return fail(why, "no rig to fit");
	if (a.credits < price) return fail(why, "not enough credits");
	const ChassisSpec& now = chassisSpec(a.chassis);
	switch (item.kind) {
	case ShopItem::Kind::Weapon:
		if (int(a.mounts.size()) >= now.mounts) return fail(why, "every mount is taken: sell a weapon first");
		a.mounts.push_back({ Weapon(item.id), item.tier });
		break;
	case ShopItem::Kind::Module:
		if (int(a.modules.size()) >= now.slots) return fail(why, "every module slot is taken: sell a module first");
		a.modules.push_back({ ModuleKind(item.id), item.tier });
		break;
	case ShopItem::Kind::Core:
		if (item.tier == a.core) return fail(why, "that core is fitted already");
		if (item.tier > now.core) return fail(why, "too big for this chassis's core bay");
		a.core = item.tier;	// the old one went back in the price
		break;
	case ShopItem::Kind::Relic:
		if (int(a.relics.size()) >= kRelicSlots) return fail(why, "four relics already fitted");
		a.relics.push_back(Relic(item.id));
		break;
	case ShopItem::Kind::Chassis: {
		if (item.id == a.chassis) return fail(why, "you fly one already");
		const ChassisSpec& next = chassisSpec(item.id);
		if (int(a.mounts.size()) > next.mounts) return fail(why, "too many weapons for that chassis: sell some first");
		if (int(a.modules.size()) > next.slots) return fail(why, "too many modules for that chassis: sell some first");
		if (a.cargoUsed() > next.capacity) return fail(why, "your cargo does not fit its hold");
		if (a.core > next.core) return fail(why, "your energy core is too big for its bay: fit a smaller one first");
		a.chassis = item.id;
		break;
	}
	}
	a.credits -= price;
	refit(a);
	if (item.kind == ShopItem::Kind::Chassis) a.hull = a.maxHull;	// a new frame
	return true;
}

int rigValue(const Agent& a)
{
	int v = a.chassis >= 0 ? chassisSpec(a.chassis).price : 0;
	if (a.core > 0) v += corePrice(a.core);
	for (const Mount& m : a.mounts) v += weaponPrice(m.weapon, m.tier);
	for (const Module& m : a.modules) v += modulePrice(m.kind, m.tier);
	return v;
}

float repairScale(const Agent& a) { return float(rigValue(a)) / float(kStartRigValue); }

float turnRate(const Agent& a)
{
	if (a.kind == AgentKind::Purger) return strainSpec(a.strain).turn;
	if (a.chassis < 0) return 1.6f;
	const float engines = 1.f + 0.1f * moduleStrength(a, ModuleKind::Router) + (a.stimCycles > 0 ? 0.1f : 0.f);
	return chassisSpec(a.chassis).turn * engines * systemsFactor(a);
}

int sellValue(const Agent& a, ShopItem::Kind kind, int index)
{
	switch (kind) {
	case ShopItem::Kind::Weapon: {
		const Mount& m = a.mounts[size_t(index)];
		return int(std::lround(float(weaponPrice(m.weapon, m.tier)) * 0.5f * (1.f - 0.5f * std::min(m.wear, 1.f))));
	}
	case ShopItem::Kind::Module: {
		const Module& m = a.modules[size_t(index)];
		return int(std::lround(float(modulePrice(m.kind, m.tier)) * 0.5f * (1.f - 0.5f * std::min(m.wear, 1.f))));
	}
	case ShopItem::Kind::Relic: return relicPrice(a.relics[size_t(index)]) / 2;
	case ShopItem::Kind::Core: return a.core > 0 ? corePrice(a.core) / 2 : 0;
	case ShopItem::Kind::Chassis: break;
	}
	return 0;
}

bool sellFitted(World& w, int id, ShopItem::Kind kind, int index, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	Server* s = dockedAt(w, a, why, { ServerKind::Hub, ServerKind::Darknet }, "dock at a hub or a darknet relay to sell");
	if (!s) return false;
	const int value = [&] {
		switch (kind) {
		case ShopItem::Kind::Weapon: return index >= 0 && index < int(a.mounts.size()) ? sellValue(a, kind, index) : -1;
		case ShopItem::Kind::Module: return index >= 0 && index < int(a.modules.size()) ? sellValue(a, kind, index) : -1;
		case ShopItem::Kind::Relic: return index >= 0 && index < int(a.relics.size()) ? sellValue(a, kind, index) : -1;
		case ShopItem::Kind::Chassis:
		case ShopItem::Kind::Core: break;	// a rig keeps its frame and its core: swap them in the shop
		}
		return -1;
	}();
	if (value < 0) return fail(why, "nothing to sell there");
	if (kind == ShopItem::Kind::Relic && s->kind != ServerKind::Darknet) return fail(why, "only darknet relays buy relics");
	switch (kind) {
	case ShopItem::Kind::Weapon: a.mounts.erase(a.mounts.begin() + index); break;
	case ShopItem::Kind::Module: a.modules.erase(a.modules.begin() + index); break;
	case ShopItem::Kind::Relic: a.relics.erase(a.relics.begin() + index); break;
	case ShopItem::Kind::Chassis:
	case ShopItem::Kind::Core: break;
	}
	a.credits += value;
	refit(a);
	return true;
}

Trade tradeItem(const World& w, int id, int index, const std::vector<Fitted>& giveUp)
{
	const Agent& now = w.agents[size_t(id)];
	Trade t;
	t.after = now;
	auto no = [&](const std::string& why) {
		t.after = now;
		t.fits = t.ok = false;
		t.why = why;
		return t;
	};
	if (now.docked < 0) return no("dock at a hub or a darknet relay to shop");
	const Server& s = w.servers[size_t(now.docked)];
	if (s.kind != ServerKind::Hub && s.kind != ServerKind::Darknet) return no("dock at a hub or a darknet relay to shop");
	if (now.chassis < 0) return no("no rig to fit");
	if (index < 0 || index >= int(s.shop.size())) return no("not for sale here");
	const ShopItem& item = s.shop[size_t(index)];

	// highest index first, so that taking one out leaves the others where they were
	std::vector<Fitted> out = giveUp;
	std::sort(out.begin(), out.end(), [](const Fitted& a, const Fitted& b) { return std::make_pair(a.kind, a.index) > std::make_pair(b.kind, b.index); });
	int back = 0;
	for (size_t i = 0; i < out.size(); ++i) {
		const Fitted& f = out[i];
		if (i > 0 && f.kind == out[i - 1].kind && f.index == out[i - 1].index) return no("nothing to sell there");
		Agent& a = t.after;
		const int count = f.kind == ShopItem::Kind::Weapon ? int(a.mounts.size())
			: f.kind == ShopItem::Kind::Module ? int(a.modules.size())
			: f.kind == ShopItem::Kind::Relic ? int(a.relics.size()) : 0;
		if (f.index < 0 || f.index >= count) return no("nothing to sell there");
		if (f.kind == ShopItem::Kind::Relic && s.kind != ServerKind::Darknet) return no("only darknet relays buy relics");
		back += sellValue(a, f.kind, f.index);
		if (f.kind == ShopItem::Kind::Weapon) a.mounts.erase(a.mounts.begin() + f.index);
		else if (f.kind == ShopItem::Kind::Module) a.modules.erase(a.modules.begin() + f.index);
		else a.relics.erase(a.relics.begin() + f.index);
	}
	refit(t.after);

	const int price = shopPrice(w, now, now.docked, index);
	t.cost = price - back;
	t.after.credits = std::numeric_limits<int>::max() / 2;	// money is judged below
	std::string why;
	if (!fitItem(t.after, item, 0, &why)) return no(why);
	t.after.credits = now.credits - t.cost;
	t.fits = true;
	if (now.kind == AgentKind::Player && shopItemTier(item) > gearCap(w, now.docked))
		t.why = "needs " + unlockNeed(w, now.docked, shopItemTier(item), false);
	else if (t.after.credits < 0) t.why = "not enough credits";
	else t.ok = true;
	return t;
}

bool swapItem(World& w, int id, int index, const std::vector<Fitted>& giveUp, std::string* why)
{
	Trade t = tradeItem(w, id, index, giveUp);
	if (!t.ok) {
		if (why) *why = t.why;
		return false;
	}
	Server& s = w.servers[size_t(w.agents[size_t(id)].docked)];
	const bool relic = s.shop[size_t(index)].kind == ShopItem::Kind::Relic;
	w.agents[size_t(id)] = std::move(t.after);
	if (relic) s.shop.erase(s.shop.begin() + index);	// one of a kind
	return true;
}

float firepower(const Agent& a)
{
	const RigBonus b = rigBonus(a);
	float sum = 0.f;
	for (const Mount& m : a.mounts) {
		if (!m.armed || m.broken()) continue;
		const float hit = std::clamp((weaponAccuracy(m) + b.accuracy) * b.targeting, 0.f, 1.f);
		sum += float(weaponDamage(m)) * b.damage * hit / float(shotInterval(weaponSpec(m.weapon)));
	}
	return sum * fireRate(a);
}

// ---------------------------------------------------------------------------
// the Cyber-Clinic
// ---------------------------------------------------------------------------

int purgeCost(const Agent& a) { return int(std::lround(std::clamp(a.corruption, 0.f, 1.f) * 600.f)); }

bool purgeCorruption(World& w, int id, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (!dockedAt(w, a, why, { ServerKind::Clinic }, "dock at a cyber-clinic")) return false;
	const int cost = purgeCost(a);
	if (cost <= 0) return fail(why, "no Purger code in the rig");
	if (a.credits < cost) return fail(why, "not enough credits");
	a.credits -= cost;
	a.corruption = 0.f;
	refit(a);
	return true;
}

bool buyStim(World& w, int id, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (!dockedAt(w, a, why, { ServerKind::Clinic }, "dock at a cyber-clinic")) return false;
	if (a.credits < kStimPrice) return fail(why, "not enough credits");
	a.credits -= kStimPrice;
	a.stimCycles = kStimCycles;
	refit(a);
	return true;
}

Faction recompileTarget(const World& w, int id)
{
	const Agent& a = w.agents[size_t(id)];
	if (a.docked < 0) return Faction::None;
	return w.subnets[size_t(w.servers[size_t(a.docked)].subnet)].owner;
}

bool recompileOS(World& w, int id, std::string* why)
{
	Agent& a = w.agents[size_t(id)];
	if (!dockedAt(w, a, why, { ServerKind::Clinic }, "dock at a cyber-clinic")) return false;
	const Faction to = recompileTarget(w, id);
	if (to == Faction::None) return fail(why, "this clinic runs no Coalition OS");
	if (to == a.faction) return fail(why, "your OS already runs that architecture");
	if (a.credits < kRecompilePrice) return fail(why, "not enough credits");
	a.credits -= kRecompilePrice;
	const Faction from = a.faction;
	a.faction = to;
	if (a.kind == AgentKind::Player) {
		w.say(NewsKind::Player, std::string("You recompile your core OS from ") + factionName(from) + " to " + factionName(to) +
			". Their hubs now give you the faction discount.");
		detail::shiftStanding(w, to, kStandRecompileTo);
		detail::shiftStanding(w, from, kStandRecompileFrom);
	}
	return true;
}

// ---------------------------------------------------------------------------
// AI Rangers at the shops
// ---------------------------------------------------------------------------

void detail::aiShop(World& w, Agent& a)
{
	if (a.chassis < 0 || a.docked < 0 || a.credits < 1800) return;
	Server& s = w.servers[size_t(a.docked)];
	if (s.kind != ServerKind::Hub || s.shop.empty()) return;
	const int spare = a.credits - 800;	// keep some for trading
	// a better mark of a weapon already fitted
	for (int i = int(s.shop.size()) - 1; i >= 0; --i) {
		const ShopItem& item = s.shop[size_t(i)];
		if (item.kind != ShopItem::Kind::Weapon) continue;
		for (int m = 0; m < int(a.mounts.size()); ++m) {
			if (int(a.mounts[size_t(m)].weapon) != item.id || a.mounts[size_t(m)].tier >= item.tier) continue;
			if (shopPrice(w, a, a.docked, i) - sellValue(a, ShopItem::Kind::Weapon, m) > spare) continue;
			const Mount old = a.mounts[size_t(m)];
			sellFitted(w, a.id, ShopItem::Kind::Weapon, m);
			if (buyItem(w, a.id, i)) {
				w.say(NewsKind::Ranger, a.name + " refits with a " + std::string(tierName(item.tier)) + " " + weaponSpec(Weapon(item.id)).name + ".");
			} else {
				a.mounts.push_back(old);	// could not afford it after all: keep the old one
				refit(a);
			}
			return;
		}
	}
	// the biggest energy core its bay takes and its credits reach: fighters
	// want the firewall, anyone wants it when the guns go hungry
	const bool wantCore = a.aggression >= 0.5f || fireRate(a) < 1.f;
	for (int i = int(s.shop.size()) - 1; wantCore && i >= 0; --i) {
		const ShopItem& item = s.shop[size_t(i)];
		if (item.kind != ShopItem::Kind::Core || item.tier <= a.core || item.tier > chassisSpec(a.chassis).core) continue;
		if (shopPrice(w, a, a.docked, i) > spare) continue;
		if (buyItem(w, a.id, i)) {
			w.say(NewsKind::Ranger, a.name + " fits a " + std::string(tierName(item.tier)) + " energy core.");
			return;
		}
	}
	// a module it does not have, in a free slot
	if (int(a.modules.size()) >= chassisSpec(a.chassis).slots) return;
	for (int i = 0; i < int(s.shop.size()); ++i) {
		const ShopItem& item = s.shop[size_t(i)];
		if (item.kind != ShopItem::Kind::Module || moduleStrength(a, ModuleKind(item.id)) > 0.f) continue;
		if (shopPrice(w, a, a.docked, i) > spare) continue;
		if (buyItem(w, a.id, i)) return;
	}
}

} // namespace cr
