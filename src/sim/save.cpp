// Save games (save.h).
//
// One io() function per struct serves both directions: Out writes each value
// as a token, In reads them back in the same order. Floats go as their bit
// patterns so a loaded game is bit-for-bit the saved one.

#include "sim/standing.h"
#include "sim/save.h"
#include "sim/strain.h"
#include "sim/salvage.h"
#include "sim/tech.h"
#include "sim/fitting.h"
#include "sim/prototypes.h"
#include "sim/skills.h"
#include "sim/wing.h"
#include "sim/finance.h"

#include <algorithm>
#include <bit>
#include <filesystem>
#include <fstream>
#include <istream>
#include <ostream>
#include <sstream>
#include <type_traits>

namespace cr {

namespace {

constexpr const char* kMagic = "cyber-rangers-save";
constexpr int64_t kMaxCount = 1 << 22;	///< no list or string in a sane save is longer

class Out {
public:
	static constexpr bool reading = false;
	explicit Out(std::ostream& s, int v = kSaveVersion) : version(v), m_s(s) {}
	const int version;	///< the format being written
	void u64(uint64_t& v) { m_s << v << ' '; }
	void i64(int64_t& v) { m_s << v << ' '; }
	void str(std::string& v)
	{
		m_s << v.size() << ':';
		m_s.write(v.data(), std::streamsize(v.size()));
		m_s << ' ';
	}
	bool count(int64_t& n) { i64(n); return true; }
	void line() { m_s << '\n'; }
	bool ok() const { return bool(m_s); }

private:
	std::ostream& m_s;
};

class In {
public:
	static constexpr bool reading = true;
	explicit In(std::istream& s, int v) : version(v), m_s(s) {}
	const int version;	///< the format being read
	void u64(uint64_t& v)
	{
		if (m_ok && !(m_s >> v)) m_ok = false;
	}
	void i64(int64_t& v)
	{
		if (m_ok && !(m_s >> v)) m_ok = false;
	}
	void str(std::string& v)
	{
		int64_t n = 0;
		i64(n);
		if (!m_ok || n < 0 || n > kMaxCount || m_s.get() != ':') {
			m_ok = false;
			return;
		}
		v.resize(size_t(n));
		m_s.read(v.data(), std::streamsize(n));
		if (!m_s) m_ok = false;
	}
	/// A list's length; false when it cannot be one.
	bool count(int64_t& n)
	{
		i64(n);
		if (n < 0 || n > kMaxCount) m_ok = false;
		return m_ok;
	}
	void line() {}
	bool ok() const { return m_ok; }

private:
	std::istream& m_s;
	bool m_ok = true;
};

// values -------------------------------------------------------------------

template <class A, class T> void v(A& a, T& x);

template <class A> void io(A& a, glm::vec2& x)
{
	v(a, x.x);
	v(a, x.y);
}

template <class A, class T, size_t N> void v(A& a, std::array<T, N>& x)
{
	for (T& e : x) v(a, e);
}

template <class A, class T> void v(A& a, std::vector<T>& x)
{
	int64_t n = int64_t(x.size());
	if (!a.count(n)) return;
	if constexpr (A::reading) x.assign(size_t(n), T{});
	for (T& e : x) v(a, e);
}

template <class A, class T> void v(A& a, T& x)
{
	if constexpr (std::is_same_v<T, bool>) {
		int64_t t = x ? 1 : 0;
		a.i64(t);
		x = t != 0;
	} else if constexpr (std::is_enum_v<T>) {
		int64_t t = int64_t(x);
		a.i64(t);
		x = T(t);
	} else if constexpr (std::is_same_v<T, uint64_t>) {
		a.u64(x);
	} else if constexpr (std::is_integral_v<T>) {
		int64_t t = int64_t(x);
		a.i64(t);
		x = T(t);
	} else if constexpr (std::is_same_v<T, float>) {
		uint64_t t = std::bit_cast<uint32_t>(x);
		a.u64(t);
		x = std::bit_cast<float>(uint32_t(t));
	} else if constexpr (std::is_same_v<T, std::string>) {
		a.str(x);
	} else {
		io(a, x);
	}
}

// structs, every field in declaration order ---------------------------------

template <class A> void io(A& a, Mount& x)
{
	v(a, x.weapon);
	v(a, x.tier);
	v(a, x.wear);
	v(a, x.armed);
}

template <class A> void io(A& a, Module& x)
{
	v(a, x.kind);
	v(a, x.tier);
	v(a, x.wear);
}

template <class A> void io(A& a, DockSnapshot& x)
{
	v(a, x.server);
	v(a, x.chassis);
	v(a, x.core);
	v(a, x.mounts);
	v(a, x.modules);
	v(a, x.relics);
	v(a, x.hull);
	v(a, x.credits);
	v(a, x.corruption);
	if (a.version == 13) {	// 13 kept code fragments; a crash now loses them with the hold
		int fragments = 0;
		v(a, fragments);
	}
}

template <class A> void io(A& a, ShopItem& x)
{
	v(a, x.kind);
	v(a, x.id);
	v(a, x.tier);
	v(a, x.price);
}

template <class A> void io(A& a, Contract& x)
{
	v(a, x.id);
	v(a, x.kind);
	v(a, x.issuer);
	v(a, x.target);
	v(a, x.amount);
	v(a, x.reward);
	v(a, x.deadline);
	v(a, x.quest);
	v(a, x.holder);
	v(a, x.progress);
	a.line();
}

template <class A> void io(A& a, QuestOffer& x)
{
	v(a, x.id);
	v(a, x.title);
	v(a, x.blurb);
	v(a, x.where);
	v(a, x.reward);
	a.line();
}

template <class A> void io(A& a, Feeder& x)
{
	v(a, x.agent);
	v(a, x.units);
}

template <class A> void io(A& a, PacketField& x)
{
	v(a, x.subnet);
	v(a, x.units);
	v(a, x.cycles);
}

template <class A> void io(A& a, Rift& x)
{
	v(a, x.subnet);
	if (a.version >= 10) {
		v(a, x.grade);
	} else {
		// marks I..III before grades: F, D and B
		int tier = std::clamp(x.grade / 2 + 1, 1, 3);
		v(a, tier);
		if constexpr (A::reading) x.grade = (std::clamp(tier, 1, 3) - 1) * 2;
	}
	v(a, x.cyclesLeft);
	if (a.version >= 16) v(a, x.kind);
}

template <class A> void io(A& a, Agent& x)
{
	v(a, x.id);
	v(a, x.name);
	v(a, x.kind);
	v(a, x.faction);
	v(a, x.alive);
	v(a, x.subnet);
	v(a, x.destination);
	v(a, x.travelTotal);
	v(a, x.travelLeft);
	v(a, x.docked);
	if (a.version >= 2) v(a, x.route);
	v(a, x.hull);
	v(a, x.maxHull);
	v(a, x.attack);
	v(a, x.chassis);
	v(a, x.mounts);
	v(a, x.modules);
	v(a, x.relics);
	if (a.version >= 12) v(a, x.core);
	v(a, x.maxFirewall);
	v(a, x.speed);
	v(a, x.evasion);
	v(a, x.corruption);
	v(a, x.stimCycles);
	v(a, x.credits);
	v(a, x.cargo);
	v(a, x.sealed);
	v(a, x.capacity);
	v(a, x.costBasis);
	v(a, x.aggression);
	v(a, x.goalServer);
	v(a, x.kills);
	v(a, x.liberations);
	v(a, x.tradeProfit);
	v(a, x.contractsDone);
	v(a, x.questsWon);
	v(a, x.riftsCleared);
	v(a, x.fragments);
	v(a, x.fragmentsDelivered);
	if (a.version >= 16) {
		v(a, x.cores);
		v(a, x.blueprints);
	}
	if (a.version >= 17) {
		v(a, x.scrubTier);
		v(a, x.labProject);
		v(a, x.labDone);
		v(a, x.labBoosts);
	}
	v(a, x.handshake);
	v(a, x.xp);
	v(a, x.skills);
	v(a, x.xpFrom);
	v(a, x.retreats);
	v(a, x.downTurns);
	if (a.version >= 3) {
		v(a, x.leader);
		v(a, x.wage);
		v(a, x.unpaid);
	}
	if (a.version >= 4) {
		v(a, x.deposit);
		v(a, x.debt);
		v(a, x.debtDue);
		v(a, x.tokens);
		v(a, x.tokenCost);
	}
	if (a.version >= 6) {
		v(a, x.salvage);
		v(a, x.recovering);
	}
	if (a.version >= 8) v(a, x.projectsBuilt);
	if (a.version >= 11) v(a, x.strain);
	a.line();
}

template <class A> void io(A& a, Server& x)
{
	v(a, x.name);
	v(a, x.kind);
	v(a, x.subnet);
	v(a, x.stock);
	v(a, x.flow);
	v(a, x.carry);
	v(a, x.equilibrium);
	v(a, x.trades);
	v(a, x.shop);
	if (a.version >= 3) v(a, x.recruits);
	if (a.version >= 7) {
		v(a, x.tech);
		v(a, x.project);
		v(a, x.progress);
		v(a, x.starved);
		v(a, x.playerFed);
		v(a, x.seenAt);
		v(a, x.seenBuy);
		v(a, x.seenSell);
	}
	if (a.version >= 8) v(a, x.feeders);
	a.line();
}

template <class A> void io(A& a, Subnet& x)
{
	v(a, x.name);
	v(a, x.pos);
	v(a, x.owner);
	v(a, x.links);
	v(a, x.servers);
	v(a, x.infection);
	v(a, x.quarantined);
	v(a, x.deep);
	v(a, x.fleet);
	if (a.version >= 9) v(a, x.patched);
	if (a.version >= 18) {
		v(a, x.heldFor);
		v(a, x.dug);
	}
	if (a.version >= 20) v(a, x.flownAt);
	a.line();
}

template <class A> void io(A& a, Offensive& x)
{
	v(a, x.from);
	v(a, x.target);
	v(a, x.strikeAt);
	v(a, x.size);
	v(a, x.launched);
	v(a, x.host);
}

template <class A> void io(A& a, NewsItem& x)
{
	v(a, x.cycle);
	v(a, x.kind);
	v(a, x.text);
	a.line();
}

template <class A> void io(A& a, SimEvent& x)
{
	v(a, x.type);
	v(a, x.subnet);
	v(a, x.agent);
}

template <class A> void io(A& a, Research& x)
{
	v(a, x.points);
	v(a, x.stage);
	v(a, x.compiled);
}

template <class A> void io(A& a, GenOptions& x)
{
	v(a, x.subnets);
	v(a, x.rangers);
	v(a, x.pirates);
	v(a, x.startSwarms);
	v(a, x.size);
	v(a, x.pressure);
	v(a, x.handle);
	v(a, x.network);
	v(a, x.difficulty);
}

template <class A> void io(A& a, World& w)
{
	v(a, w.seed);
	v(a, w.options);
	v(a, w.cycle);
	uint64_t rng = w.rng.state();
	v(a, rng);
	w.rng.setState(rng);
	a.line();
	v(a, w.subnets);
	v(a, w.servers);
	v(a, w.agents);
	v(a, w.news);
	v(a, w.events);
	a.line();
	v(a, w.player);
	v(a, w.deepSubnet);
	v(a, w.swarmsDeleted);
	v(a, w.subnetsLiberated);
	v(a, w.nextSwarmNumber);
	v(a, w.pendingBattle);
	a.line();
	v(a, w.contracts);
	v(a, w.nextContract);
	v(a, w.questCatalogue);
	v(a, w.questsDone);
	v(a, w.rifts);
	v(a, w.research);
	v(a, w.wardenPrime);
	v(a, w.vexCorrin);
	v(a, w.vexDown);
	v(a, w.handshakeSent);
	v(a, w.ending);
	v(a, w.endedAt);
	a.line();
	if (a.version >= 4) {
		v(a, w.tokenPrice);
		v(a, w.tokenHistory);
		a.line();
	}
	if (a.version >= 5) {
		v(a, w.charts);
		a.line();
	}
	if (a.version >= 6) {
		v(a, w.fields);
		a.line();
	}
	if (a.version >= 9) {
		v(a, w.offensives);
		v(a, w.nextOffensive);
		a.line();
	}
	if (a.version >= 13) {
		v(a, w.snapshots);
		a.line();
	}
	if (a.version >= 15) {
		v(a, w.standing);
		a.line();
	} else if constexpr (A::reading) {
		w.standing.fill(0);	// readSave() sets an older save's start values once sane() has passed
	}
	if (a.version >= 20) {
		v(a, w.sortieEnd.cycleDue);
		v(a, w.sortieEnd.partDue);
		v(a, w.sortieEnd.subnet);
		a.line();
	}
}

template <class A> void io(A& a, SaveInfo& x)
{
	v(a, x.handle);
	v(a, x.cycle);
	v(a, x.seed);
	v(a, x.level);
	v(a, x.score);
	v(a, x.network);
	v(a, x.difficulty);
	v(a, x.ending);
	v(a, x.savedAt);
	a.line();
}

// checks -------------------------------------------------------------------

bool fail(std::string* why, const std::string& msg)
{
	if (why) *why = msg;
	return false;
}

template <class E> bool enumOk(E e, int count) { return int(e) >= 0 && int(e) < count; }

/// Every index a rule follows points inside its list, and every enum is one
/// of its values, so a damaged file cannot crash the game.
bool sane(const World& w, std::string* why)
{
	const int subnets = int(w.subnets.size()), servers = int(w.servers.size()), agents = int(w.agents.size());
	auto in = [](int i, int n, bool none) { return (none && i == -1) || (i >= 0 && i < n); };
	if (subnets == 0 || !in(w.player, agents, false) || w.agents[size_t(w.player)].kind != AgentKind::Player)
		return fail(why, "no network or no player");
	if (!in(w.deepSubnet, subnets, false) || !in(w.pendingBattle, subnets, true))
		return fail(why, "bad subnet index");
	if (!in(w.wardenPrime, agents, true) || !in(w.vexCorrin, agents, true)) return fail(why, "bad agent index");
	if (!enumOk(w.ending, 6) || !enumOk(w.options.network, 3) || !enumOk(w.options.difficulty, 3)) return fail(why, "bad enum");
	for (const Subnet& s : w.subnets) {
		if (!enumOk(s.owner, kFactions + 1)) return fail(why, "bad faction");
		for (int l : s.links)
			if (!in(l, subnets, false)) return fail(why, "bad link");
		for (int sv : s.servers)
			if (!in(sv, servers, false)) return fail(why, "bad server index");
	}
	// what any agent must hold to be read back: a recruit too, before it has an id
	auto agentOk = [&](const Agent& a) {
		if (!enumOk(a.kind, 5) || !enumOk(a.faction, kFactions + 1) || !enumOk(a.strain, kStrains)) return false;
		if (!in(a.subnet, subnets, false) || !in(a.destination, subnets, true) || !in(a.docked, servers, true) ||
			!in(a.goalServer, servers, true) || !in(a.leader, agents, true))
			return false;
		if (a.chassis < -1 || a.chassis >= kChassisCount || a.core < 0 || a.core > kTopMark) return false;
		if (a.cores < 0 || a.cores > kMaxCount || (a.blueprints >> kBlueprints) != 0) return false;
		if (a.scrubTier < 0 || a.scrubTier > kScrubTiers || a.labProject < -1 || a.labProject > kScrubProject) return false;
		if (!(a.labDone >= 0.f && a.labDone <= 1000.f) || a.labBoosts < 0 || a.labBoosts > kMaxCount) return false;
		for (int r : a.route)
			if (!in(r, subnets, false)) return false;
		for (const Mount& m : a.mounts)
			if (!enumOk(m.weapon, kWeapons)) return false;
		for (const Module& m : a.modules)
			if (!enumOk(m.kind, kModuleKinds)) return false;
		for (Relic r : a.relics)
			if (!enumOk(r, kRelics)) return false;
		for (int s : a.skills)
			if (s < 0 || s > kMaxSkill) return false;
		for (int s : a.salvage)
			if (s < 0 || s > kMaxCount) return false;
		return true;
	};
	for (const Server& s : w.servers) {
		if (!in(s.subnet, subnets, false) || !enumOk(s.kind, kServerKinds) || s.tech < 1 || s.tech > 3 || s.seenAt < -1 ||
			s.project < -1 || s.project >= projectCount() || s.progress < 0)
			return fail(why, "bad server");
		for (const Feeder& f : s.feeders)
			if (!in(f.agent, agents, false) || f.units < 0) return fail(why, "bad builder");
		for (const Agent& r : s.recruits)
			if (!agentOk(r)) return fail(why, "bad recruit");
		for (const ShopItem& i : s.shop) {
			const int ids[] = { kChassisCount, kWeapons, kModuleKinds, kRelics, 1 };
			if (!enumOk(i.kind, 5) || i.id < 0 || i.id >= ids[int(i.kind)]) return fail(why, "bad shop item");
		}
	}
	for (int i = 0; i < agents; ++i) {
		const Agent& a = w.agents[size_t(i)];
		if (a.id != i || !agentOk(a)) return fail(why, "bad agent");
	}
	for (const Contract& c : w.contracts) {
		if (!enumOk(c.kind, 4) || !in(c.issuer, servers, false) || !in(c.holder, agents, true)) return fail(why, "bad contract");
		const bool docks = c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle;
		if (docks ? !in(c.target, servers, false) : c.kind == ContractKind::Bounty && !in(c.target, subnets, true))
			return fail(why, "bad contract target");
	}
	for (const Rift& r : w.rifts)
		if (!in(r.subnet, subnets, false) || !enumOk(r.kind, kRiftKinds)) return fail(why, "bad rift");
	for (const SimEvent& e : w.events)
		if (!in(e.subnet, subnets, true) || !in(e.agent, agents, true)) return fail(why, "bad event");
	for (const NewsItem& n : w.news)
		if (!enumOk(n.kind, 5)) return fail(why, "bad news");
	if (!w.charts.empty() && w.charts.size() != w.subnets.size()) return fail(why, "bad charts");
	for (Chart c : w.charts)
		if (!enumOk(c, 3)) return fail(why, "bad chart");
	for (const Subnet& s : w.subnets)
		if (s.patched < 0 || s.heldFor < 0 || s.dug < 0 || s.dug > kDigMax || s.flownAt < -1 || s.flownAt > w.cycle) return fail(why, "bad subnet");
	// a part comes with the flight's cycle, and both with the subnet flown
	if (!in(w.sortieEnd.subnet, subnets, !w.sortieEnd.cycleDue) || (w.sortieEnd.partDue && !w.sortieEnd.cycleDue)) return fail(why, "bad sortie");
	for (const Offensive& o : w.offensives) {
		if (!in(o.from, subnets, false) || !in(o.target, subnets, false) || o.size < 0) return fail(why, "bad offensive");
		for (int id : o.host)
			if (!in(id, agents, false)) return fail(why, "bad offensive");
	}
	if (int(w.snapshots.size()) > kMaxSnapshots) return fail(why, "too many snapshots");
	for (int s : w.standing)
		if (s < kStandingMin || s > kStandingMax) return fail(why, "bad standing");
	for (const DockSnapshot& d : w.snapshots) {
		bool ok = in(d.server, servers, false) && d.chassis >= 0 && d.chassis < kChassisCount && d.core >= 1 && d.core <= kTopMark;
		for (const Mount& m : d.mounts) ok = ok && enumOk(m.weapon, kWeapons);
		for (const Module& m : d.modules) ok = ok && enumOk(m.kind, kModuleKinds);
		for (Relic r : d.relics) ok = ok && enumOk(r, kRelics);
		if (!ok) return fail(why, "bad snapshot");
	}
	for (const PacketField& f : w.fields) {
		if (!in(f.subnet, subnets, false) || f.cycles < -1) return fail(why, "bad packet field");
		for (int u : f.units)
			if (u < 0 || u > kMaxCount) return fail(why, "bad packet field");
	}
	return true;
}

bool readHeader(std::istream& in, SaveInfo& info, std::string* why)
{
	std::string magic;
	if (!(in >> magic) || magic != kMagic) return fail(why, "not a Cyber Rangers save");
	if (!(in >> info.version)) return fail(why, "damaged save");
	if (info.version < 1 || info.version > kSaveVersion)
		return fail(why, "save from version " + std::to_string(info.version) + ", this game reads versions 1 to " + std::to_string(kSaveVersion));
	in.get();	// the space after the version
	In a(in, info.version);
	io(a, info);
	if (!a.ok()) return fail(why, "damaged save");
	return true;
}

} // namespace

SaveInfo saveInfo(const World& w, int64_t savedAt)
{
	SaveInfo s;
	s.version = kSaveVersion;
	s.handle = w.me().name;
	s.cycle = w.cycle;
	s.seed = w.seed;
	s.level = level(w.me());
	s.score = score(w);
	s.network = w.options.network;
	s.difficulty = w.options.difficulty;
	s.ending = w.ending;
	s.savedAt = savedAt;
	return s;
}

void detail::writeSaveVersion(const World& w, std::ostream& out, int version)
{
	out << kMagic << ' ' << version << ' ';
	Out a(out, version);
	SaveInfo info = saveInfo(w, 0);
	io(a, info);
	World copy = w;
	io(a, copy);
}

void writeSave(const World& w, std::ostream& out, int64_t savedAt)
{
	out << kMagic << ' ' << kSaveVersion << ' ';
	Out a(out);
	SaveInfo info = saveInfo(w, savedAt);
	io(a, info);
	World copy = w;	// io() takes a mutable World for reading; writing leaves it as it was
	io(a, copy);
}

bool readSave(std::istream& in, World& w, std::string* why)
{
	SaveInfo info;
	if (!readHeader(in, info, why)) return false;
	World loaded;
	In a(in, info.version);
	io(a, loaded);
	if (!a.ok()) return fail(why, "damaged save");
	if (!sane(loaded, why)) return false;
	// saves from before wingmen: the Ranger Nodes post their boards now
	if (info.version < 3)
		for (int i = 0; i < int(loaded.servers.size()); ++i) detail::stockRecruits(loaded, i);
	// and from before the exchanges: opening prices
	if (info.version < 4) detail::initFinance(loaded);
	// and lost packets drift where a new network would hold them
	if (info.version < 6) detail::seedPackets(loaded);
	// and the servers get their tech tiers, the markets as they were
	if (info.version < 7) detail::assignTech(loaded, false);
	// and from before energy cores: every rig gets a Mk I, every hub sells them
	if (info.version < 12) {
		auto core = [](Agent& a) {
			if (a.chassis < 0) return;
			const int hull = a.hull;
			refit(a);	// fits the Mk I and moves the firewall to it
			a.hull = hull;
		};
		for (Agent& a : loaded.agents) core(a);
		for (Server& s : loaded.servers) {
			for (Agent& r : s.recruits) core(r);
			const bool has = std::any_of(s.shop.begin(), s.shop.end(), [](const ShopItem& i) { return i.kind == ShopItem::Kind::Core; });
			if (s.kind != ServerKind::Hub || has) continue;
			// after the chassis, where a new shop lists them
			auto at = std::find_if(s.shop.begin(), s.shop.end(), [](const ShopItem& i) { return i.kind != ShopItem::Kind::Chassis; });
			for (int t = std::clamp(s.tech, 1, 3); t >= 1; --t) at = s.shop.insert(at, { ShopItem::Kind::Core, 0, t, corePrice(t) });
		}
	}
	// and from before faction standing: the OS faction Friendly, the rest Neutral
	if (info.version < 15) detail::initStanding(loaded);
	// and from before deeper markets: twice the stock at the same prices
	if (info.version < 19) detail::deepenMarkets(loaded);
	w = std::move(loaded);
	return true;
}

bool readSaveInfo(std::istream& in, SaveInfo& info, std::string* why) { return readHeader(in, info, why); }

bool saveToFile(const World& w, const std::string& path, int64_t savedAt, std::string* why)
{
	namespace fs = std::filesystem;
	std::error_code ec;
	const fs::path target(path);
	if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
	// write beside it, then swap in: a crash mid-write leaves the old save whole
	const fs::path tmp = target.string() + ".tmp";
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		if (!out) return fail(why, "cannot write " + tmp.string());
		writeSave(w, out, savedAt);
		out.flush();
		if (!out) return fail(why, "cannot write " + tmp.string());
	}
	fs::rename(tmp, target, ec);
	if (ec) return fail(why, "cannot write " + path + ": " + ec.message());
	return true;
}

bool loadFromFile(const std::string& path, World& w, std::string* why)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) return fail(why, "no save at " + path);
	return readSave(in, w, why);
}

bool readSaveInfoFile(const std::string& path, SaveInfo& info, std::string* why)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) return fail(why, "no save at " + path);
	return readSaveInfo(in, info, why);
}

} // namespace cr
