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
	CHECK(husk.maxHull > swarm.maxHull * 3 / 2);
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

TEST_CASE("a Brood compiles mites in battle, three of its own at most")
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
