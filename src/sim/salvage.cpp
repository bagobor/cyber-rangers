// Lost packets: fields, recovery, selling and analysis (salvage.h).

#include "sim/salvage.h"
#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/skills.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

/// A stream of its own for every (cycle, place, what) so salvage never moves World::rng.
Rng streamFor(const World& w, uint64_t cycle, uint64_t place, uint64_t what)
{
	return Rng(w.seed * 0xA24BAED4963EE407ull ^ (cycle * 0x9E3779B97F4A7C15ull) ^ (place * 0xBF58476D1CE4E5B9ull) ^
		(what * 0x94D049BB133111EBull) ^ 0x5A1A6E5A1A6Eull);
}

/// Jumps from the Deep Subnet to every subnet (-1 when cut off).
std::vector<int> hopsFromDeep(const World& w)
{
	std::vector<int> d(w.subnets.size(), -1);
	if (w.deepSubnet < 0) return d;
	std::deque<int> q{ w.deepSubnet };
	d[size_t(w.deepSubnet)] = 0;
	while (!q.empty()) {
		const int s = q.front();
		q.pop_front();
		for (int l : w.subnets[size_t(s)].links)
			if (d[size_t(l)] < 0) {
				d[size_t(l)] = d[size_t(s)] + 1;
				q.push_back(l);
			}
	}
	return d;
}

/// What a field next to the Deep Subnet holds against one far away: near = 1 at
/// the front, 0 at the far rim.
std::array<float, kSalvage> mixFor(float near)
{
	return { 1.f + 5.f * (1.f - near), 2.f, 2.f + 2.f * near, 0.3f + 2.5f * near };
}

float nearness(const std::vector<int>& hops, int subnet)
{
	int far = 1;
	for (int h : hops) far = std::max(far, h);
	const int h = hops[size_t(subnet)];
	if (h < 0) return 0.f;
	return far <= 1 ? 1.f : std::clamp(1.f - float(h - 1) / float(far - 1), 0.f, 1.f);
}

void fill(PacketField& f, Rng& r, int units, const std::array<float, kSalvage>& mix)
{
	for (int i = 0; i < units; ++i) ++f.units[size_t(detail::pickSalvage(r, mix))];
}

/// The field here, made when there is none.
PacketField& fieldAt(World& w, int subnet, int cycles)
{
	if (PacketField* f = fieldIn(w, subnet)) {
		if (f->cycles >= 0) f->cycles = std::max(f->cycles, cycles);
		return *f;
	}
	PacketField f;
	f.subnet = subnet;
	f.cycles = cycles;
	w.fields.push_back(f);
	return w.fields.back();
}

std::string listing(const SalvageArray& got)
{
	// news wording: one firmware shard, two firmware shards
	const char* one[kSalvage] = { "header scrap", "orphan key", "firmware shard", "ghost frame" };
	const char* many[kSalvage] = { "header scrap", "orphan keys", "firmware shards", "ghost frames" };
	std::string s;
	for (int k = 0; k < kSalvage; ++k) {
		if (got[size_t(k)] <= 0) continue;
		if (!s.empty()) s += ", ";
		s += std::to_string(got[size_t(k)]) + " " + (got[size_t(k)] == 1 ? one[k] : many[k]);
	}
	return s;
}

bool mayRecover(const World& w, const Agent& a, std::string* why, bool fromDock = false)
{
	if (!a.alive) return fail(why, "rig offline");
	if (a.downTurns > 0) return fail(why, "rig still patching up");
	if (a.travelling()) return fail(why, "in transit");
	if (a.docked >= 0 && !fromDock) return fail(why, "undock first");
	if (w.pendingBattle == a.subnet && (a.kind == AgentKind::Player || a.kind == AgentKind::Wingman))
		return fail(why, "hostiles engage");
	const PacketField* f = fieldIn(w, a.subnet);
	if (!f || f->total() <= 0) return fail(why, "no lost packets here");
	if (a.cargoUsed() >= a.capacity) return fail(why, "the hold is full");
	return true;
}

} // namespace

const char* salvageName(Salvage s)
{
	switch (s) {
	case Salvage::HeaderScrap: return "Header scrap";
	case Salvage::OrphanKeys: return "Orphan keys";
	case Salvage::FirmwareShards: return "Firmware shards";
	case Salvage::GhostFrames: return "Ghost frames";
	}
	return "?";
}

int salvageBasePrice(Salvage s)
{
	constexpr int kBase[kSalvage] = { 8, 34, 20, 70 };
	return kBase[size_t(s)];
}

const PacketField* fieldIn(const World& w, int subnet)
{
	for (const PacketField& f : w.fields)
		if (f.subnet == subnet) return &f;
	return nullptr;
}

PacketField* fieldIn(World& w, int subnet)
{
	for (PacketField& f : w.fields)
		if (f.subnet == subnet) return &f;
	return nullptr;
}

int recoveryRate(const Agent& a) { return 4 + int(std::lround(1.5f * moduleStrength(a, ModuleKind::DataSiphon))); }

int fieldValue(const PacketField& f)
{
	int v = 0;
	for (int k = 0; k < kSalvage; ++k) v += f.units[size_t(k)] * salvageBasePrice(Salvage(k));
	return v;
}

RecoveryPlan recoveryPlan(const Agent& a, const PacketField& f, int after)
{
	const int rate = std::max(1, recoveryRate(a));
	RecoveryPlan p;
	p.units = std::max(0, std::min(f.total(), a.capacity - a.cargoUsed()));
	p.cycles = (p.units + rate - 1) / rate;
	const int left = f.cycles < 0 ? p.cycles : std::max(0, f.cycles - std::max(0, after));
	if (p.cycles > left) {	// the field disperses first
		p.cycles = left;
		p.units = std::min(p.units, rate * p.cycles);
	}
	if (f.total() > 0) p.worth = int(int64_t(fieldValue(f)) * p.units / f.total());
	return p;
}

bool canRecover(const World& w, int agent, std::string* why) { return mayRecover(w, w.agents[size_t(agent)], why); }

bool recoverNeedsUndock(const World& w, int agent, std::string* why)
{
	const Agent& a = w.agents[size_t(agent)];
	return a.docked >= 0 && mayRecover(w, a, why, true);
}

bool toggleRecover(World& w, int agent, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (a.recovering) {
		a.recovering = false;
		return true;
	}
	if (!mayRecover(w, a, why)) return false;
	a.recovering = true;
	return true;
}

namespace {

// percent of the base price each kind of server pays; 0 = it does not buy
constexpr int kPercent[kServerKinds][kSalvage] = {
	{ 100, 80, 100, 70 },	// Hub
	{ 0, 0, 0, 0 },			// RangerNode
	{ 0, 0, 130, 150 },		// RnD
	{ 0, 140, 0, 0 },		// Exchange
	{ 0, 0, 0, 120 },		// Clinic: it restores the frames it can
	{ 110, 110, 110, 130 },	// Darknet
};

} // namespace

int salvagePrice(const Server& s, Salvage k) { return kPercent[size_t(s.kind)][size_t(k)] * salvageBasePrice(k) / 100; }

ServerKind bestBuyer(Salvage k)
{
	int best = 0;
	for (int kind = 1; kind < kServerKinds; ++kind)
		if (kPercent[kind][size_t(k)] > kPercent[best][size_t(k)]) best = kind;
	return ServerKind(best);
}

int salvagePriceFor(const Agent& a, const Server& s, Salvage k)
{
	const int p = salvagePrice(s, k);
	return p <= 0 ? 0 : std::max(1, int(std::lround(float(p) * sellFactor(a))));
}

bool salvageBought(const Server& s)
{
	for (int k = 0; k < kSalvage; ++k)
		if (salvagePrice(s, Salvage(k)) > 0) return true;
	return false;
}

Quote quoteSalvage(const World& w, int agent, Salvage k, int qty)
{
	const Agent& a = w.agents[size_t(agent)];
	if (a.docked < 0) return {};
	const int p = salvagePriceFor(a, w.servers[size_t(a.docked)], k);
	qty = std::min(qty, a.salvage[size_t(k)]);
	return p > 0 && qty > 0 ? Quote{ qty, p * qty } : Quote{};
}

const char* salvageBlurb(Salvage k)
{
	static const char* const lines[kSalvage] = {
		"Junk routing headers, still addressed to nowhere.",
		"Crypto keys nobody holds. The doors may still exist.",
		"Broken update images. A Sandbox can learn from them.",
		"Half-erased mind frames. Someone was in there.",
	};
	return lines[size_t(k)];
}

bool sellSalvage(World& w, int agent, Salvage k, int qty, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (a.docked < 0) return fail(why, "not docked");
	const Server& s = w.servers[size_t(a.docked)];
	const int p = salvagePriceFor(a, s, k);
	if (p <= 0) return fail(why, "this server does not buy it");
	qty = std::min(qty, a.salvage[size_t(k)]);
	if (qty <= 0) return fail(why, "none in the hold");
	a.salvage[size_t(k)] -= qty;
	a.credits += p * qty;
	a.tradeProfit += p * qty;
	detail::gainXp(w, a, XpSource::Trade, p * qty / 25);
	return true;
}

int analysablePoints(const Agent& a)
{
	return a.salvage[size_t(Salvage::FirmwareShards)] / kShardsPerPoint + a.salvage[size_t(Salvage::GhostFrames)] / kGhostsPerPoint;
}

bool analyseSalvage(World& w, int agent, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (a.docked < 0 || w.servers[size_t(a.docked)].kind != ServerKind::RnD) return fail(why, "dock at an R&D Sandbox first");
	const int shardPts = a.salvage[size_t(Salvage::FirmwareShards)] / kShardsPerPoint;
	const int ghostPts = a.salvage[size_t(Salvage::GhostFrames)] / kGhostsPerPoint;
	const int points = shardPts + ghostPts;
	if (points <= 0) return fail(why, "analysis needs 10 firmware shards or 3 ghost frames");
	a.salvage[size_t(Salvage::FirmwareShards)] -= shardPts * kShardsPerPoint;
	a.salvage[size_t(Salvage::GhostFrames)] -= ghostPts * kGhostsPerPoint;
	a.credits += points * kAnalyseCredits;
	detail::gainXp(w, a, XpSource::War, 5 * points);
	if (a.kind == AgentKind::Player) {
		const bool done = w.research.compiled;
		w.say(NewsKind::Player, w.servers[size_t(a.docked)].name + " analyses your salvage: " + std::to_string(points) + " research point" +
			(points == 1 ? "" : "s") + ", " + std::to_string(points * kAnalyseCredits) + " credits." +
			(done ? "" : " Research " + std::to_string(std::min(kHandshakeGoal, w.research.points + points)) + "/" + std::to_string(kHandshakeGoal) + "."));
	}
	detail::addResearch(w, points);
	return true;
}

// --- the network's fields ------------------------------------------------------

int detail::pickSalvage(Rng& r, const std::array<float, kSalvage>& weights)
{
	float sum = 0.f;
	for (float x : weights) sum += x;
	float at = r.uniform() * sum;
	for (int k = 0; k < kSalvage; ++k) {
		at -= weights[size_t(k)];
		if (at < 0.f) return k;
	}
	return kSalvage - 1;
}

std::array<float, kSalvage> detail::salvageMix(const World& w, int subnet)
{
	return mixFor(nearDeep(w, subnet));
}

float detail::nearDeep(const World& w, int subnet) { return nearness(hopsFromDeep(w), subnet); }

void detail::seedPackets(World& w)
{
	w.fields.clear();
	const std::vector<int> hops = hopsFromDeep(w);
	Rng r = streamFor(w, 0, 0, 1);
	for (int i = 0; i < int(w.subnets.size()); ++i) {
		if (w.subnets[size_t(i)].deep || !r.chance(0.3f)) continue;
		PacketField& f = fieldAt(w, i, -1);
		fill(f, r, 20 + r.below(41), mixFor(nearness(hops, i)));
	}
	// a new pilot finds one at home or one jump out
	const int home = w.me().subnet;
	bool near = fieldIn(w, home) != nullptr;
	for (int l : w.subnets[size_t(home)].links) near = near || fieldIn(w, l) != nullptr;
	if (!near) {
		PacketField& f = fieldAt(w, home, -1);
		fill(f, r, 18, mixFor(nearness(hops, home)));
	}
}

void detail::dropDebris(World& w, int subnet, const Agent& victim)
{
	if (subnet < 0 || subnet >= int(w.subnets.size())) return;
	Rng r = streamFor(w, uint64_t(w.cycle), uint64_t(subnet) + 1, uint64_t(victim.id) + 2);
	PacketField& f = fieldAt(w, subnet, kDebrisCycles);
	SalvageArray add{};
	if (victim.kind == AgentKind::Purger) {
		add = { 1 + r.below(3), 0, 2 + r.below(3), 1 + r.below(2) };
		if (victim.id == w.wardenPrime) add = { 6, 4, 12, 10 };
	} else {
		add = { 2 + r.below(4), 1 + r.below(3), r.below(2), 0 };
	}
	for (int k = 0; k < kSalvage; ++k) f.units[size_t(k)] += add[size_t(k)];
}

void detail::updatePackets(World& w)
{
	// recovering rigs pull units in, a kind at a time in proportion to what is left
	for (Agent& a : w.agents) {
		if (!a.recovering) continue;
		std::string why;
		if (!mayRecover(w, a, &why)) {
			a.recovering = false;
			if (a.kind == AgentKind::Player && why != "in transit" && why != "undock first")
				w.say(NewsKind::Player, "Packet capture stops: " + why + ".");
			continue;
		}
		PacketField& f = *fieldIn(w, a.subnet);
		const int n = std::min({ recoveryRate(a), f.total(), a.capacity - a.cargoUsed() });
		Rng r = streamFor(w, uint64_t(w.cycle), uint64_t(a.subnet) + 1, uint64_t(a.id) + 1000);
		SalvageArray got{};
		for (int i = 0; i < n; ++i) {
			std::array<float, kSalvage> left{};
			for (int k = 0; k < kSalvage; ++k) left[size_t(k)] = float(f.units[size_t(k)]);
			const int k = detail::pickSalvage(r, left);
			--f.units[size_t(k)];
			++got[size_t(k)];
			++a.salvage[size_t(k)];
		}
		detail::gainXp(w, a, XpSource::Trade, n);
		if (a.kind == AgentKind::Player) {
			std::string msg = "You capture " + std::to_string(n) + " lost packet" + (n == 1 ? "" : "s") + ": " + listing(got) + ".";
			if (f.total() <= 0) {
				msg += " The field is empty.";
				a.recovering = false;
			} else if (a.cargoUsed() >= a.capacity) {
				msg += " The hold is full.";
				a.recovering = false;
			} else {
				msg += " " + std::to_string(f.total()) + " left.";
			}
			w.say(NewsKind::Player, msg);
		}
	}
	// debris and drifts disperse; emptied fields go
	for (PacketField& f : w.fields)
		if (f.cycles > 0) --f.cycles;
	w.fields.erase(std::remove_if(w.fields.begin(), w.fields.end(), [](const PacketField& f) { return f.cycles == 0 || f.total() <= 0; }),
		w.fields.end());
	// now and then a fresh drift from a crashed transfer
	Rng r = streamFor(w, uint64_t(w.cycle), 0, 3);
	if (r.chance(0.12f) && int(w.fields.size()) < int(w.subnets.size()) / 2) {
		const int s = r.below(int(w.subnets.size()));
		if (!w.subnets[size_t(s)].deep && !w.subnets[size_t(s)].quarantined && !fieldIn(w, s)) {
			const std::vector<int> hops = hopsFromDeep(w);
			PacketField& f = fieldAt(w, s, kDebrisCycles);
			fill(f, r, 12 + r.below(19), mixFor(nearness(hops, s)));
			if (w.charted(s)) w.say(NewsKind::Info, "A crashed transfer leaves lost packets adrift in " + w.subnets[size_t(s)].name + ".");
		}
	}
}

} // namespace cr
