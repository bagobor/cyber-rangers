#include "sim/fitting.h"
#include "sim/strain.h"
#include "sim/battle.h"
#include "sim/internal.h"
#include "sim/save.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <set>
#include <sstream>
#include <tuple>

using namespace cr;

namespace {

/// The player alone and undocked in the home subnet with one Purger of `strain`; everyone else is gone.
World arena(Strain strain, int cycle = 0)
{
	World w = generate(1);
	w.cycle = cycle;
	const int s = w.me().subnet;
	w.me().docked = -1;
	bool placed = false;
	for (Agent& a : w.agents) {
		if (a.kind == AgentKind::Player) continue;
		if (a.kind == AgentKind::Purger && !placed && a.id != w.wardenPrime) {
			a.subnet = s;
			a.destination = -1;
			detail::makePurger(w, a, strain);
			placed = true;
		} else {
			a.alive = false;
		}
	}
	REQUIRE(placed);
	w.subnets[size_t(s)].fleet = 0;
	return w;
}

int purgerUnit(const Battle& b)
{
	for (int u = 0; u < int(b.units.size()); ++u)
		if (b.units[size_t(u)].side == BattleSide::Purger && !b.units[size_t(u)].mite()) return u;
	return -1;
}

} // namespace

TEST_CASE("early in the war only swarms and leeches spawn; the tougher strains join later")
{
	Rng rng(7);
	std::set<Strain> early, late;
	for (int k = 0; k < 400; ++k) {
		early.insert(pickStrain(rng, 0));
		late.insert(pickStrain(rng, 200));
	}
	CHECK(early == std::set<Strain>{ Strain::Swarm, Strain::Leech });
	CHECK(int(late.size()) == kStrains);
	for (int k = 0; k < kStrains; ++k) {
		const StrainSpec& s = strainSpec(Strain(k));
		CHECK(s.name != nullptr);
		CHECK(s.role != nullptr);
		CHECK(s.weight > 0);
		CHECK(s.bounty > 0);
		for (int c = 0; c < s.from; c += 10) CHECK(pickStrain(rng, c) != Strain(k));
	}
}

TEST_CASE("a strain sets the swarm's name, hull, weapon and bounty")
{
	World w = generate(1);
	w.cycle = 60;
	Agent swarm, husk, leech, lancer;
	detail::makePurger(w, swarm, Strain::Swarm);
	detail::makePurger(w, husk, Strain::Husk);
	detail::makePurger(w, leech, Strain::Leech);
	detail::makePurger(w, lancer, Strain::Lancer);
	CHECK(swarm.name.rfind("Swarm #", 0) == 0);
	CHECK(husk.name.rfind("Husk #", 0) == 0);
	CHECK(swarm.maxHull == 120);
	CHECK(husk.maxHull > swarm.maxHull * 5 / 4);
	CHECK(leech.maxHull < swarm.maxHull);
	CHECK(leech.speed > swarm.speed);
	CHECK(husk.maxFirewall > 0);
	CHECK(lancer.mounts.at(0).weapon == Weapon::PurgeLance);
	CHECK(weaponSpec(Weapon::PurgeLance).range > weaponSpec(Weapon::PurgeSpike).range);
	CHECK(strainSpec(Strain::Brood).bounty > strainSpec(Strain::Leech).bounty);
}

TEST_CASE("deleting a tougher strain pays its own bounty")
{
	World w = arena(Strain::Husk);
	Agent& t = *std::find_if(w.agents.begin(), w.agents.end(), [](const Agent& a) { return a.alive && a.kind == AgentKind::Purger; });
	const int before = w.me().credits;
	detail::deleted(w, t, &w.me(), t.subnet);
	CHECK(w.me().credits == before + strainSpec(Strain::Husk).bounty);
	const bool told = std::any_of(w.news.begin(), w.news.end(), [](const NewsItem& n) {
		return n.text.find("Bounty: " + std::to_string(strainSpec(Strain::Husk).bounty) + " credits.") != std::string::npos;
	});
	CHECK(told);
}

TEST_CASE("a leech infects a subnet faster than a plain swarm")
{
	auto infectionAfter = [](Strain s) {
		World w = arena(s);
		w.me().alive = false;	// nobody fights it
		const int at = std::find_if(w.agents.begin(), w.agents.end(), [](const Agent& a) { return a.alive && a.kind == AgentKind::Purger; })->subnet;
		w.subnets[size_t(at)].infection = 0.f;
		w.subnets[size_t(at)].patched = 0;
		endTurn(w);
		return w.subnets[size_t(at)].infection;
	};
	const float swarm = infectionAfter(Strain::Swarm);
	CHECK(swarm > 0.f);
	CHECK(infectionAfter(Strain::Leech) > 1.8f * swarm);
	CHECK(infectionAfter(Strain::Husk) < swarm);
}

TEST_CASE("a Brood compiles mites in battle, two of its own at most")
{
	World w = arena(Strain::Brood, 110);
	w.me().hull = w.me().maxHull = 100000;
	Battle b = startBattle(w, w.me().subnet);
	for (Mount& m : b.units[size_t(b.player)].mounts) m.armed = false;	// the player holds fire
	const int brood = purgerUnit(b);
	REQUIRE(brood >= 0);
	CHECK(b.units[size_t(brood)].strain == Strain::Brood);
	for (int r = 0; r < kMiteEvery * 6 && !b.over(); ++r) battleRound(b);
	int mites = 0;
	for (const Combatant& c : b.units) {
		if (!c.mite()) continue;
		++mites;
		CHECK(c.parent == brood);
		CHECK(c.side == BattleSide::Purger);
		CHECK(c.agent == -1);
		CHECK(c.cooldown.size() == c.mounts.size());
	}
	CHECK(mites >= 1);
	const std::string told = b.units[size_t(brood)].name + " compiles a mite.";
	CHECK(std::any_of(b.log.begin(), b.log.end(), [&](const std::string& l) { return l.find(told) != std::string::npos; }));
	CHECK(mites <= kMitesPerBrood);
	// mites never count as fallen Coalition daemons
	const int fleet = w.subnets[size_t(b.subnet)].fleet;
	for (Combatant& c : b.units)
		if (c.mite()) c.alive = false;
	b.units[size_t(brood)].alive = false;
	b.outcome = BattleOutcome::Won;
	finishBattle(w, b);
	CHECK(w.subnets[size_t(b.subnet)].fleet == fleet);
}

enum class Rig { Bulwark, Arbiter, Leviathan };

// The rig on autopilot against a pack, the first `forced` of it of `strain`: its wins in 100
// fights (the setup of tools/balance/strain_fight.cpp). A Mk II Bulwark meets six Mk I Purgers of
// cycle 150 (1 6 1 150 100 STRAIN K), a Mk III Arbiter six Mk III of cycle 200 (2 6 3 200 100
// STRAIN K), a Mk IV Leviathan eight Mk IV of cycle 250 (3 8 4 250 100 STRAIN K). Without `dodge` it never steers clear of a purge shell's mark.
static int packWins(Rig rig, Strain strain, int forced, bool dodge = true)
{
	const bool leviathan = rig == Rig::Leviathan, big = rig != Rig::Bulwark;
	const int t = leviathan ? 4 : big ? 3 : 2, cycle = leviathan ? 250 : big ? 200 : 150;
	int won = 0;
	for (int i = 0; i < 100; ++i) {
		World w = generate(uint64_t(500 + i));
		Agent& me = w.me();
		const int s = me.subnet;
		me.docked = -1;
		for (Agent& a : w.agents)
			if (a.kind != AgentKind::Player) a.alive = false;
		w.subnets[size_t(s)].fleet = 0;
		w.cycle = cycle;
		me.chassis = leviathan ? 6 : big ? 5 : 3;
		me.core = t;
		me.mounts = { { Weapon::Icebreaker, t }, { Weapon::FragPacket, t }, { Weapon::LogicBomb, t }, { Weapon::LogicBomb, t } };
		me.modules = { { ModuleKind::FirewallGen, t }, { ModuleKind::AutoPatcher, t }, { ModuleKind::PingRadar, t } };
		if (big) {
			me.mounts.push_back({ Weapon::Icebreaker, t });
			me.modules.push_back({ ModuleKind::Router, t });
			me.modules.push_back({ ModuleKind::FirewallGen, t });
		}
		if (leviathan) me.mounts.push_back({ Weapon::FragPacket, t });
		refit(me);
		me.hull = me.maxHull;
		for (int k = 0; k < (leviathan ? 8 : 6); ++k) {
			Agent a;
			a.id = int(w.agents.size());
			a.subnet = s;
			detail::makePurger(w, a, k < forced ? strain : pickStrain(w.rng, cycle));
			if (big) detail::raisePurger(a, t);
			w.agents.push_back(a);	// `me` dangles from here on
		}
		Battle b = startBattle(w, s);
		for (int r = 0; r < 200 && !b.over(); ++r) {
			const std::vector<Strike> marks = b.strikes;
			if (!dodge) b.strikes.clear();
			aiPlot(b, b.player);
			b.strikes = marks;
			battleRound(b);
		}
		won += b.outcome == BattleOutcome::Won;
	}
	return won;
}

TEST_CASE("a Mk II Bulwark on autopilot has a chance against six Purgers, two of them Husks")
{
	CHECK(packWins(Rig::Bulwark, Strain::Husk, 2) >= 27);
}

TEST_CASE("a Husk is still the toughest of the close fighters")
{
	for (Strain s : { Strain::Swarm, Strain::Leech, Strain::Hex, Strain::Brood }) {
		CHECK(strainSpec(Strain::Husk).hull > strainSpec(s).hull);
		CHECK(strainSpec(Strain::Husk).speed < strainSpec(s).speed);
	}
}

TEST_CASE("a Mk II Bulwark on autopilot has a chance against six Purgers, two of them Broods")
{
	CHECK(packWins(Rig::Bulwark, Strain::Brood, 2) >= 27);
}

TEST_CASE("a Mk III Arbiter on autopilot has a chance against six Mk III Purgers, four of them Cruisers")
{
	CHECK(packWins(Rig::Arbiter, Strain::Cruiser, 4) >= 25);
}

TEST_CASE("a Cruiser aims its salvo with its whole body: it cannot fire at its flank")
{
	World w = arena(Strain::Cruiser, 160);
	Battle b = startBattle(w, w.me().subnet);
	const int u = purgerUnit(b);
	REQUIRE(u >= 0);
	Combatant& c = b.units[size_t(u)];
	c.heading = { 1.f, 0.f };
	b.units[size_t(b.player)].pos = c.pos + glm::vec2(6.f, 0.f);
	CHECK(fireTarget(b, u, 0) == b.player);
	b.units[size_t(b.player)].pos = c.pos + glm::vec2(0.f, 6.f);
	CHECK(fireTarget(b, u, 0) == -1);
}

TEST_CASE("a Mk IV Leviathan on autopilot has a chance against eight Mk IV Purgers, whatever the strains")
{
	CHECK(packWins(Rig::Leviathan, Strain::Swarm, 0) >= 38);	// the cycle's usual mix
	CHECK(packWins(Rig::Leviathan, Strain::Lancer, 2) >= 33);
	CHECK(packWins(Rig::Leviathan, Strain::Cruiser, 2) >= 33);
}

TEST_CASE("a mark adds less to the special Purger guns than to a purge spike")
{
	auto grown = [](Weapon w) { return weaponDamage({ w, 4 }); };
	CHECK(grown(Weapon::PurgeSpike) == 19);
	CHECK(grown(Weapon::PurgeLance) == 32);
	CHECK(grown(Weapon::HexSpike) == 14);
	CHECK(grown(Weapon::PurgeShell) == 22);
	CHECK(grown(Weapon::PurgeMissile) == 13);
	CHECK(weaponDamage({ Weapon::PurgeMissile, 1 }) == 10);	// Mk I as before
	CHECK(grown(Weapon::LogicBomb) == 34);	// a rig's own guns too
}

TEST_CASE("dodging a Bombarder's shells pays, and a rig that never does still has a chance")
{
	const int dodging = packWins(Rig::Bulwark, Strain::Bombarder, 2), standing = packWins(Rig::Bulwark, Strain::Bombarder, 2, false);
	CHECK(standing >= 25);
	CHECK(dodging >= standing + 15);
}

TEST_CASE("a Bombarder's purge spike reaches what its shells cannot")
{
	World w = arena(Strain::Bombarder, 160);
	Battle b = startBattle(w, w.me().subnet);
	const int u = purgerUnit(b);
	REQUIRE(u >= 0);
	REQUIRE(b.units[size_t(u)].mounts.size() == 2);
	CHECK(b.units[size_t(u)].mounts[1].weapon == Weapon::PurgeSpike);
	b.units[size_t(b.player)].pos = b.units[size_t(u)].pos - glm::vec2(weaponSpec(Weapon::PurgeShell).minRange * 0.5f, 0.f);
	CHECK(fireTarget(b, u, 0) == -1);
	CHECK(fireTarget(b, u, 1) == b.player);
}

TEST_CASE("a rig goes for the Brood past its mites, unless the Brood is far off")
{
	World w = arena(Strain::Brood, 110);
	w.me().hull = w.me().maxHull = 100000;
	Battle b = startBattle(w, w.me().subnet);
	for (Mount& m : b.units[size_t(b.player)].mounts) m.armed = false;
	const int brood = purgerUnit(b);
	REQUIRE(brood >= 0);
	for (int r = 0; r < kMiteEvery; ++r) battleRound(b);
	int mite = -1;
	for (int u = 0; u < int(b.units.size()); ++u)
		if (b.units[size_t(u)].mite() && b.units[size_t(u)].active()) mite = u;
	REQUIRE(mite >= 0);
	const glm::vec2 at = b.units[size_t(b.player)].pos;
	b.units[size_t(mite)].pos = at + glm::vec2(1.f, 0.f);
	b.units[size_t(brood)].pos = at + glm::vec2(1.f + kMiteShun * 0.8f, 0.f);
	CHECK(aiTarget(b, b.player) == brood);
	b.units[size_t(brood)].pos = at + glm::vec2(1.f + kMiteShun * 1.2f, 0.f);
	CHECK(aiTarget(b, b.player) == mite);
}

TEST_CASE("a rig shoots a softer Purger before a Husk about as near")
{
	World w = arena(Strain::Husk, 100);
	Battle b = startBattle(w, w.me().subnet);
	const int husk = purgerUnit(b);
	REQUIRE(husk >= 0);
	Combatant soft = b.units[size_t(husk)];
	soft.strain = Strain::Swarm;
	b.units.push_back(soft);
	const int swarm = int(b.units.size()) - 1;
	const glm::vec2 at = b.units[size_t(b.player)].pos;
	b.units[size_t(husk)].pos = at + glm::vec2(3.f, 0.f);
	b.units[size_t(swarm)].pos = at + glm::vec2(3.f + kHuskShun * 0.8f, 0.f);
	CHECK(aiTarget(b, b.player) == swarm);
	b.units[size_t(swarm)].pos = at + glm::vec2(3.f + kHuskShun * 1.2f, 0.f);
	CHECK(aiTarget(b, b.player) == husk);
}

TEST_CASE("a hex spike strips the firewall behind its hit and corrupts more")
{
	auto after = [](Strain s) {
		World w = arena(s, 100);
		w.me().hull = w.me().maxHull = 100000;
		Battle b = startBattle(w, w.me().subnet);
		Combatant& me = b.units[size_t(b.player)];
		for (Mount& m : me.mounts) m.armed = false;
		me.firewall = me.maxFirewall = 60;
		const int u = purgerUnit(b);
		b.units[size_t(u)].pos = me.pos + glm::vec2(1.f, 0.f);	// point blank
		float firewallLost = 0.f;
		int stripped = 0, broke = 0;
		for (int r = 0; r < 12; ++r) {
			const int before = b.units[size_t(b.player)].firewall;
			battleRound(b);
			firewallLost += float(before - b.units[size_t(b.player)].firewall);
			for (const Impact& im : b.impacts) {
				stripped += im.stripped;
				broke += im.broke;
			}
		}
		return std::tuple(firewallLost, b.units[size_t(b.player)].corruption, stripped, broke);
	};
	const auto [spikeFw, spikeCorruption, spikeStripped, spikeBroke] = after(Strain::Swarm);
	const auto [hexFw, hexCorruption, hexStripped, hexBroke] = after(Strain::Hex);
	CHECK(hexFw > spikeFw);
	CHECK(hexCorruption >= spikeCorruption);
	// the battle view shows the strip and the firewall giving way
	CHECK(spikeStripped == 0);
	CHECK(hexStripped > 0);
	CHECK(hexBroke > 0);
}

TEST_CASE("lancers keep their distance, husks close in")
{
	// where each settles against a player who stands still and holds fire
	auto settles = [](Strain s) {
		World w = arena(s, 100);
		w.me().hull = w.me().maxHull = 100000;
		Battle b = startBattle(w, w.me().subnet);
		for (Mount& m : b.units[size_t(b.player)].mounts) m.armed = false;
		const int u = purgerUnit(b);
		for (int r = 0; r < 10 && !b.over(); ++r) {
			Combatant& me = b.units[size_t(b.player)];
			me.plot = me.pos;
			battleRound(b);
		}
		return glm::distance(b.units[size_t(u)].pos, b.units[size_t(b.player)].pos);
	};
	const float lancer = settles(Strain::Lancer), husk = settles(Strain::Husk);
	CHECK(lancer > husk + 2.f);
	CHECK(lancer <= weaponSpec(Weapon::PurgeLance).range);
}

TEST_CASE("strains save; a version-10 save loads its swarms as plain swarms")
{
	World w = generate(1);
	Agent* swarm = nullptr;
	for (Agent& a : w.agents)
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime && !swarm) swarm = &a;
	REQUIRE(swarm);
	detail::makePurger(w, *swarm, Strain::Hex);
	{
		std::ostringstream out;
		writeSave(w, out, 0);
		std::istringstream in(out.str());
		World back;
		REQUIRE(readSave(in, back));
		CHECK(back.agents[size_t(swarm->id)].strain == Strain::Hex);
	}
	{
		std::ostringstream out;
		detail::writeSaveVersion(w, out, 10);
		std::istringstream in(out.str());
		World back;
		std::string why;
		REQUIRE_MESSAGE(readSave(in, back, &why), why);
		CHECK(back.agents[size_t(swarm->id)].strain == Strain::Swarm);
	}
}

TEST_CASE("a swarm raised a mark gains hull, attack, firewall and a weapon tier, and pays more")
{
	World w = arena(Strain::Swarm, 50);
	Agent& a = *std::find_if(w.agents.begin(), w.agents.end(), [&](const Agent& x) { return x.alive && x.kind == AgentKind::Purger; });
	const Agent before = a;
	CHECK(purgerMark(a) == 1);
	CHECK(purgerBounty(a) == strainSpec(a.strain).bounty);
	detail::raisePurger(a, 3);
	CHECK(purgerMark(a) == 3);
	CHECK(a.maxHull == doctest::Approx(float(before.maxHull) * kMarkHull * kMarkHull).epsilon(0.02));
	CHECK(a.hull == a.maxHull);
	CHECK(a.attack > before.attack);
	CHECK(a.maxFirewall == before.maxFirewall + 2 * kMarkFirewall);
	CHECK(purgerBounty(a) == strainSpec(a.strain).bounty * 2);
	detail::raisePurger(a, 2);	// never down
	CHECK(purgerMark(a) == 3);
	detail::raisePurger(a, 9);	// Mk IV at most
	CHECK(purgerMark(a) == 1 + kDigMax);
}

TEST_CASE("swarms left alone dig in a mark at a time and grow in number; a defender stops the clock")
{
	World w = arena(Strain::Swarm, 50);
	Agent& me = w.me();
	const int home = me.subnet;
	// the rig leaves: the subnet is the swarm's alone
	int away = -1;
	for (int l : w.subnets[size_t(home)].links)
		if (!w.subnets[size_t(l)].deep) away = l;
	REQUIRE(away >= 0);
	me.subnet = away;
	const Subnet& s = w.subnets[size_t(home)];
	CHECK(digInIn(w, home) == kDigEvery);
	for (int c = 0; c < kDigEvery; ++c) detail::digIn(w);
	CHECK(s.dug == 1);
	for (int id : w.agentsIn(home))
		if (w.agents[size_t(id)].kind == AgentKind::Purger) CHECK(purgerMark(w.agents[size_t(id)]) == 2);
	// one more swarm compiled there every kGrowEvery cycles, at the subnet's mark
	CHECK(w.countIn(home, AgentKind::Purger) == 1 + kDigEvery / kGrowEvery);
	// a defender holds it back
	me.subnet = home;
	const int held = s.heldFor;
	for (int c = 0; c < 3 * kDigEvery; ++c) detail::digIn(w);
	CHECK(s.dug == 1);
	CHECK(s.heldFor == 0);
	CHECK(held > 0);
	CHECK(digInIn(w, home) == -1);
	// left alone again, it reaches Mk IV and stops there, up to its cap of swarms
	me.subnet = away;
	for (int c = 0; c < 10 * kDigEvery; ++c) detail::digIn(w);
	CHECK(s.dug == kDigMax);
	CHECK(w.countIn(home, AgentKind::Purger) <= kGrowCap + kGrowPerMark * kDigMax);
	CHECK(digInIn(w, home) == -1);
	// cleared out, the ground forgets
	for (int id : w.agentsIn(home))
		if (w.agents[size_t(id)].kind == AgentKind::Purger) w.agents[size_t(id)].alive = false;
	detail::digIn(w);
	CHECK(s.dug == 0);
	CHECK(s.heldFor == 0);
}

TEST_CASE("a dug-in mark carries into battle: the name, the weapon tier, the hull")
{
	World w = arena(Strain::Swarm, 50);
	Agent& a = *std::find_if(w.agents.begin(), w.agents.end(), [&](const Agent& x) { return x.alive && x.kind == AgentKind::Purger; });
	detail::raisePurger(a, 2);
	const Battle b = startBattle(w, w.me().subnet);
	const Combatant& c = *std::find_if(b.units.begin(), b.units.end(), [](const Combatant& u) { return u.side == BattleSide::Purger; });
	CHECK(c.name.find("Mk II") != std::string::npos);
	CHECK(c.mounts.front().tier == 2);
	CHECK(c.maxHull == a.maxHull);
}

TEST_CASE("a Cruiser's missiles and a Bombarder's shells outrange every rig gun")
{
	const float rigBest = std::max({ weaponSpec(Weapon::Icebreaker).range, weaponSpec(Weapon::FragPacket).range,
		weaponSpec(Weapon::LogicBomb).range });
	CHECK(weaponSpec(Weapon::PurgeMissile).range > rigBest);
	CHECK(weaponSpec(Weapon::PurgeShell).range > rigBest);
	CHECK(weaponSpec(Weapon::PurgeMissile).homing);
	CHECK(weaponSpec(Weapon::PurgeShell).minRange > 0.f);
	World w = generate(1);
	w.cycle = 160;
	Agent cruiser, bombarder;
	detail::makePurger(w, cruiser, Strain::Cruiser);
	detail::makePurger(w, bombarder, Strain::Bombarder);
	CHECK(cruiser.name.rfind("Cruiser #", 0) == 0);
	CHECK(cruiser.mounts.at(0).weapon == Weapon::PurgeMissile);
	CHECK(bombarder.mounts.at(0).weapon == Weapon::PurgeShell);
	CHECK(cruiser.speed < strainSpec(Strain::Swarm).speed);
	// both join late in the war
	Rng rng(3);
	for (int k = 0; k < 300; ++k) {
		const Strain s = pickStrain(rng, 100);
		CHECK(s != Strain::Cruiser);
		CHECK(s != Strain::Bombarder);
	}
}

TEST_CASE("a Cruiser stands off past the rig's icebreakers and its salvos still land")
{
	World w = arena(Strain::Cruiser, 160);
	w.me().hull = w.me().maxHull = 100000;
	Battle b = startBattle(w, w.me().subnet);
	for (Mount& m : b.units[size_t(b.player)].mounts) m.armed = false;	// the player holds fire
	const int u = purgerUnit(b);
	REQUIRE(u >= 0);
	CHECK(b.units[size_t(u)].turn == doctest::Approx(strainSpec(Strain::Cruiser).turn));	// heavy: slower to turn than a rig
	CHECK(b.units[size_t(u)].turn < b.units[size_t(b.player)].turn);
	int salvos = 0, hits = 0;
	for (int r = 0; r < 12 && !b.over(); ++r) {
		Combatant& me = b.units[size_t(b.player)];
		me.plot = me.pos;
		battleRound(b);
		for (const Shot& s : b.shots)
			if (s.from == u) {
				CHECK(s.weapon == Weapon::PurgeMissile);
				++salvos;
				hits += s.hit;
			}
	}
	const float d = glm::distance(b.units[size_t(u)].pos, b.units[size_t(b.player)].pos);
	CHECK(d > weaponSpec(Weapon::Icebreaker).range);
	CHECK(d <= weaponSpec(Weapon::PurgeMissile).range);
	CHECK(salvos >= 4);
	CHECK(hits >= 2);
}

TEST_CASE("purge shells land a round after they are fired, on whoever stays in the blast")
{
	auto shelled = [](bool dodge) {
		World w = arena(Strain::Bombarder, 160);
		w.me().hull = w.me().maxHull = 100000;
		w.me().maxFirewall = 0;
		Battle b = startBattle(w, w.me().subnet);
		Combatant& me = b.units[size_t(b.player)];
		for (Mount& m : me.mounts) m.armed = false;
		me.firewall = me.maxFirewall = 0;
		const int u = purgerUnit(b);
		REQUIRE(u >= 0);
		// stand still until a volley is in the air
		for (int r = 0; r < 12 && b.strikes.empty() && !b.over(); ++r) {
			me.plot = me.pos;
			battleRound(b);
		}
		// a bracket of two: where the rig would be holding course, and where it is (or beside)
		REQUIRE(b.strikes.size() == 2);
		for (const Strike& st : b.strikes) {
			CHECK(st.from == u);
			CHECK(st.round == b.round);
		}
		CHECK(glm::distance(b.strikes[0].at, b.strikes[1].at) >= kShellBlast);
		CHECK(underStrike(b, b.player, me.pos));
		for (const Shot& s : b.shots) CHECK(s.from != u);	// nothing lands the round it is fired
		const int before = me.hull;
		// next round: stay put, or let the autopilot steer clear of both marks
		me.hasGoal = false;
		if (dodge) {
			aiPlot(b, b.player);
			CHECK_FALSE(underStrike(b, b.player, steer(b, b.player, me.plot)));
		} else {
			me.plot = me.pos;
		}
		const std::vector<Strike> marks = b.strikes;
		battleRound(b);
		int landed = 0, hit = 0;
		for (const Shot& s : b.shots)
			if (s.from == u && s.weapon == Weapon::PurgeShell) {
				++landed;
				hit += s.hit;
				CHECK(std::any_of(marks.begin(), marks.end(), [&](const Strike& st) { return st.at == s.toPos; }));
			}
		CHECK(landed == 2);
		CHECK(hit == (dodge ? 0 : 1));
		return before - me.hull;
	};
	CHECK(shelled(false) > 0);
	CHECK(shelled(true) == 0);
}

TEST_CASE("a Bombarder cannot shell what is close, and the AI steers out of a shell's mark")
{
	World w = arena(Strain::Bombarder, 160);
	Battle b = startBattle(w, w.me().subnet);
	const int u = purgerUnit(b);
	REQUIRE(u >= 0);
	Combatant& me = b.units[size_t(b.player)];
	// in front of it (it starts facing the Coalition's side, -x)
	me.pos = b.units[size_t(u)].pos - glm::vec2(weaponSpec(Weapon::PurgeShell).minRange * 0.5f, 0.f);
	CHECK(fireTarget(b, u, 0) == -1);
	me.pos = b.units[size_t(u)].pos - glm::vec2(weaponSpec(Weapon::PurgeShell).minRange + 1.f, 0.f);
	CHECK(fireTarget(b, u, 0) == b.player);
	// behind it, out of its barrel's arc
	me.pos = b.units[size_t(u)].pos + glm::vec2(weaponSpec(Weapon::PurgeShell).minRange + 1.f, 0.f);
	CHECK(fireTarget(b, u, 0) == -1);
	// a shell marked on the player: the autopilot's move ends outside the blast
	me.pos = me.from = glm::vec2(-4.f, 0.f);
	Strike st;
	st.from = u;
	st.mount = 0;
	st.at = me.pos;
	st.round = b.round;
	b.strikes.push_back(st);
	aiPlot(b, b.player);
	CHECK_FALSE(underStrike(b, b.player, steer(b, b.player, me.plot)));
	CHECK_FALSE(underStrike(b, u, b.units[size_t(u)].pos));	// its own shell does not threaten it
}

TEST_CASE("Purgers go for the hurt; hex code goes for a firewall to strip")
{
	World w = arena(Strain::Swarm, 100);
	Battle b = startBattle(w, w.me().subnet);
	const int u = purgerUnit(b);
	REQUIRE(u >= 0);
	// a second hostile for the swarm: a daemon as strong as the rig, as far off the other way
	Combatant d = b.units[size_t(b.player)];
	d.agent = -1;
	d.kind = AgentKind::Ranger;
	b.units.push_back(d);
	const int daemon = int(b.units.size()) - 1;
	Combatant& me = b.units[size_t(b.player)];
	Combatant& other = b.units[size_t(daemon)];
	b.units[size_t(u)].pos = b.units[size_t(u)].from = glm::vec2(0.f);
	me.pos = me.from = glm::vec2(5.f, 0.f);
	other.pos = other.from = glm::vec2(-5.2f, 0.f);	// a little further
	CHECK(aiTarget(b, u) == b.player);
	// hurt, the further one draws the pack
	other.hull = other.maxHull / 5;
	CHECK(aiTarget(b, u) == daemon);
	// hex code wants a firewall to strip: the rig's, over a daemon with none, though it is hurt less
	other.hull = other.maxHull;
	other.firewall = other.maxFirewall = 0;
	me.maxFirewall = std::max(me.maxFirewall, 20);
	me.firewall = me.maxFirewall;
	me.pos = me.from = glm::vec2(5.4f, 0.f);
	b.units[size_t(u)].strain = Strain::Hex;
	CHECK(aiTarget(b, u) == b.player);
}

namespace {

/// The arena with a pack: `strains` in order, after the one arena() places.
World packArena(const std::vector<Strain>& strains, int cycle)
{
	World w = arena(strains.front(), cycle);
	for (size_t k = 1; k < strains.size(); ++k) {
		Agent a;
		a.id = int(w.agents.size());
		a.subnet = w.me().subnet;
		detail::makePurger(w, a, strains[k]);
		w.agents.push_back(a);
	}
	return w;
}

} // namespace

TEST_CASE("a Purger pack spreads round its target past a frag packet's splash")
{
	World w = packArena(std::vector<Strain>(6, Strain::Swarm), 100);
	Battle b = startBattle(w, w.me().subnet);
	Combatant& me = b.units[size_t(b.player)];
	me.hull = me.maxHull = 100000;
	me.mounts.clear();	// it fires nothing, so the whole pack closes in
	me.cooldown.clear();
	me.speed = 0.f;
	for (int r = 0; r < 12; ++r) battleRound(b);
	std::vector<glm::vec2> at;
	for (const Combatant& c : b.units)
		if (c.active() && c.side == BattleSide::Purger && !c.mite()) at.push_back(c.pos);
	REQUIRE(at.size() == 6);
	int bunched = 0;
	for (size_t x = 0; x < at.size(); ++x) {
		CHECK(glm::distance(at[x], me.pos) <= weaponSpec(Weapon::PurgeSpike).range);	// every one in reach
		for (size_t y = x + 1; y < at.size(); ++y) bunched += glm::distance(at[x], at[y]) < weaponSpec(Weapon::FragPacket).splash;
	}
	CHECK(bunched <= 1);
}

TEST_CASE("Purgers deploy with Husks in front and ranged strains behind")
{
	World w = packArena({ Strain::Bombarder, Strain::Swarm, Strain::Husk, Strain::Cruiser, Strain::Swarm }, 160);
	const Battle b = startBattle(w, w.me().subnet);
	std::vector<float> front;
	float husk = 1e9f, back = 1e9f, frontX = -1e9f;
	for (const Combatant& c : b.units) {
		if (c.side != BattleSide::Purger) continue;
		if (c.strain == Strain::Bombarder || c.strain == Strain::Cruiser) {
			back = std::min(back, c.pos.x);
			continue;
		}
		frontX = std::max(frontX, c.pos.x);
		front.push_back(c.pos.y);
		if (c.strain == Strain::Husk) husk = c.pos.y;
	}
	REQUIRE(front.size() == 3);
	CHECK(frontX < back);				// the ranged strains stand behind
	CHECK(husk == doctest::Approx(0.f));	// the Husk at the middle of the front column
}
