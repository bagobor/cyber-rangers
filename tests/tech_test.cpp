#include "sim/tech.h"
#include "sim/fitting.h"
#include "sim/save.h"
#include "sim/internal.h"

#include <doctest/doctest.h>

#include <sstream>
#include <string>
#include <vector>

using namespace cr;

namespace {

std::string text(const World& w)
{
	std::ostringstream out;
	writeSave(w, out, 0);
	return out.str();
}

} // namespace

TEST_CASE("every server runs at tier 1 to 3, near its faction's own level")
{
	int differ = 0, hubs = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed) {
		const World w = generate(seed);
		for (const Server& s : w.servers) {
			CHECK(s.tech >= 1);
			CHECK(s.tech <= 3);
			const int base = techTier(w.subnets[size_t(s.subnet)].owner);
			if (s.kind == ServerKind::RnD) CHECK(s.tech == 3);
			if (s.kind == ServerKind::Hub) {
				CHECK(std::abs(s.tech - base) <= 1);
				++hubs;
				differ += s.tech != base;
			}
		}
	}
	// most hubs follow their faction, a fair share do not
	CHECK(differ > hubs / 10);
	CHECK(differ < hubs / 2);
}

TEST_CASE("hub shops sell marks up to the hub's own tier")
{
	for (uint64_t seed : { 1ull, 2ull, 3ull, 4ull }) {
		const World w = generate(seed);
		for (const Server& s : w.servers) {
			if (s.kind != ServerKind::Hub) continue;
			for (const ShopItem& it : s.shop) {
				CHECK(it.tier <= s.tech);
				if (it.kind == ShopItem::Kind::Chassis) CHECK(chassisSpec(it.id).tier <= s.tech);
			}
		}
	}
}

TEST_CASE("low tiers make plain goods and want advanced ones; high tiers the other way")
{
	// summed over many hubs: how much each tier makes of plain and advanced goods
	float plain[4] = {}, advanced[4] = {};
	int count[4] = {};
	for (uint64_t seed = 1; seed <= 30; ++seed) {
		const World w = generate(seed);
		for (const Server& s : w.servers) {
			if (s.kind != ServerKind::Hub) continue;
			++count[s.tech];
			for (int g = 0; g < kGoods; ++g) {
				if (goodContraband(Good(g))) continue;
				(goodTech(Good(g)) == 1 ? plain : goodTech(Good(g)) == 3 ? advanced : plain)[s.tech] +=
					goodTech(Good(g)) == 2 ? 0.f : s.flow[size_t(g)];
			}
		}
	}
	REQUIRE(count[1] > 0);
	REQUIRE(count[3] > 0);
	CHECK(plain[1] / float(count[1]) > plain[3] / float(count[3]) + 1.f);
	CHECK(advanced[3] / float(count[3]) > advanced[1] / float(count[1]) + 1.f);
}

namespace {

/// The first open hub, with its project set to `project` and nothing done yet.
int hubWith(World& w, int project)
{
	for (int i = 0; i < int(w.servers.size()); ++i) {
		Server& s = w.servers[size_t(i)];
		const Subnet& sn = w.subnets[size_t(s.subnet)];
		if (s.kind != ServerKind::Hub || sn.quarantined || sn.infection > 0.f) continue;
		s.tech = projectSpec(project).tier;
		s.project = project;
		s.progress = s.starved = s.playerFed = 0;
		return i;
	}
	FAIL("no open hub");
	return -1;
}

int projectNamed(const char* name)
{
	for (int k = 0; k < projectCount(); ++k)
		if (std::string(projectSpec(k).name) == name) return k;
	FAIL("no such project");
	return -1;
}

} // namespace

TEST_CASE("every tier has projects, and the tree climbs from outpost to core")
{
	int perTier[4] = {}, climbs[4] = {};
	for (int k = 0; k < projectCount(); ++k) {
		const ProjectSpec& p = projectSpec(k);
		REQUIRE(p.tier >= 1);
		REQUIRE(p.tier <= 3);
		++perTier[p.tier];
		if (p.tierChange > 0) ++climbs[p.tier];
		CHECK(p.needs[0] != p.needs[1]);
		CHECK(p.goal > 0);
	}
	for (int t = 1; t <= 3; ++t) CHECK(perTier[t] >= 2);
	CHECK(climbs[1] == 1);
	CHECK(climbs[2] == 1);
	CHECK(climbs[3] == 0);
}

TEST_CASE("a hub feeds its project from stock, wants its goods, and moves up a tier when it is done")
{
	World w = generate(1);
	const int up = projectNamed("Backbone uplink");
	const int i = hubWith(w, up);
	Server& s = w.servers[size_t(i)];
	const ProjectSpec& p = projectSpec(up);
	for (Good g : p.needs) CHECK(marketTrend(s, g) == -1);
	// a full store: the most a cycle
	for (Good g : p.needs) s.stock[size_t(g)] = 100;
	detail::develop(w);
	CHECK(s.progress == 2 * kProjectFeed);
	CHECK(s.stock[size_t(p.needs[0])] == 100 - kProjectFeed);
	// an empty store: nothing, and the hub goes hungry
	for (Good g : p.needs) s.stock[size_t(g)] = 0;
	detail::develop(w);
	CHECK(s.progress == 2 * kProjectFeed);
	CHECK(s.starved == 1);
	// done: tier 2, the plain goods' flow falls, a new project for a town
	const float bandwidth = s.flow[size_t(Good::Bandwidth)];
	for (Good g : p.needs) s.stock[size_t(g)] = 100;
	s.progress = p.goal - 1;
	detail::develop(w);
	CHECK(s.tech == 2);
	CHECK(s.flow[size_t(Good::Bandwidth)] < bandwidth);
	CHECK(projectSpec(s.project).tier == 2);
	CHECK(s.progress == 0);
	for (const ShopItem& it : s.shop) CHECK(it.tier <= 2);
}

TEST_CASE("a finished specialisation makes the hub make more of its good")
{
	World w = generate(1);
	const int k = projectNamed("Sim parlours");
	const int i = hubWith(w, k);
	Server& s = w.servers[size_t(i)];
	const float before = s.flow[size_t(Good::LuxurySims)];
	for (Good g : projectSpec(k).needs) s.stock[size_t(g)] = 100;
	s.progress = projectSpec(k).goal - 1;
	detail::develop(w);
	CHECK(s.tech == 2);
	CHECK(s.flow[size_t(Good::LuxurySims)] == doctest::Approx(std::min(5.f, before + 1.f)));
	CHECK(s.project != k);
}

TEST_CASE("a core that goes hungry falls back to a town")
{
	World w = generate(1);
	const int k = projectNamed("Compute spire");
	const int i = hubWith(w, k);
	Server& s = w.servers[size_t(i)];
	for (int c = 0; c < kStarveCycles; ++c) {
		for (Good g : projectSpec(k).needs) s.stock[size_t(g)] = 0;
		detail::develop(w);
	}
	CHECK(s.tech == 2);
	CHECK(projectSpec(s.project).tier == 2);
}

TEST_CASE("the player's sales feed a project and earn a bonus when it is done")
{
	World w = generate(1);
	const int k = projectNamed("Patch depot");
	const int i = hubWith(w, k);
	Server& s = w.servers[size_t(i)];
	const ProjectSpec& p = projectSpec(k);
	Agent& me = w.me();
	me.subnet = s.subnet;
	me.destination = -1;
	REQUIRE(orderDock(w, w.player, i));
	const Good need = p.needs[0];
	me.cargo[size_t(need)] = 30;
	REQUIRE(sell(w, w.player, need, 30));
	CHECK(s.playerFed == 30);
	// another good does not count
	const Good other = Good::LuxurySims;
	REQUIRE_FALSE(projectNeeds(s, other));
	me.cargo[size_t(other)] = 5;
	REQUIRE(sell(w, w.player, other, 5));
	CHECK(s.playerFed == 30);
	const int credits = me.credits;
	s.progress = p.goal - 1;
	detail::develop(w);
	CHECK(me.credits == credits + 30 * 6);
	CHECK(s.playerFed == 0);
}

TEST_CASE("over a long war hubs climb and slip back, and the tiers stay mixed")
{
	World w = generate(4, campaignOptions(NetworkSize::Standard, Pressure::Standard));
	int ups = 0, downs = 0;
	for (int c = 0; c < 200 && w.ending == Ending::None; ++c) {
		std::vector<int> before;
		for (const Server& s : w.servers) before.push_back(s.tech);
		endTurn(w);
		for (size_t i = 0; i < w.servers.size(); ++i) {
			ups += w.servers[i].tech > before[i];
			downs += w.servers[i].tech < before[i];
		}
	}
	int tiers[4] = {};
	for (const Server& s : w.servers)
		if (s.kind == ServerKind::Hub) ++tiers[s.tech];
	MESSAGE("200 cycles: ", ups, " up, ", downs, " down; tiers now ", tiers[1], "/", tiers[2], "/", tiers[3]);
	CHECK(ups > 0);
	CHECK(downs > 0);
	CHECK(tiers[2] > 0);
	CHECK(tiers[3] > 0);
}

TEST_CASE("a market's trend follows its flow")
{
	Server s;
	s.trades = true;
	s.equilibrium.fill(60);
	s.flow[0] = 2.f;
	s.flow[1] = -1.5f;
	s.flow[2] = 0.3f;
	s.project = -1;
	CHECK(marketTrend(s, Good(0)) == 1);
	CHECK(marketTrend(s, Good(1)) == -1);
	CHECK(marketTrend(s, Good(2)) == 0);
	s.trades = false;
	CHECK(marketTrend(s, Good(0)) == 0);
}

TEST_CASE("the price log notes a subnet's markets when the player stands there")
{
	World w = generate(1);
	const int home = w.me().subnet;
	for (int sv = 0; sv < int(w.servers.size()); ++sv) {
		const Server& s = w.servers[size_t(sv)];
		const bool noted = s.subnet == home && s.trades;
		CHECK((pricesAge(w, sv) == 0) == noted);
		if (!noted) CHECK(pricesAge(w, sv) == -1);
		if (noted) CHECK(s.seenBuy[0] == buyPrice(s, Good(0)));
	}
	// a cycle later the log is still current at home, since the rig stays
	endTurn(w);
	for (int sv : w.subnets[size_t(home)].servers)
		if (w.servers[size_t(sv)].trades && w.me().subnet == home && !w.me().travelling()) CHECK(pricesAge(w, sv) == 0);
}

TEST_CASE("tiers and the price log save; an older save gets tiers and keeps its markets")
{
	World w = generate(2);
	{
		std::istringstream in(text(w));
		World back;
		REQUIRE(readSave(in, back));
		CHECK(text(back) == text(w));
	}
	{
		std::ostringstream out;
		detail::writeSaveVersion(w, out, 6);
		std::istringstream in(out.str());
		World back;
		std::string why;
		REQUIRE_MESSAGE(readSave(in, back, &why), why);
		for (size_t i = 0; i < w.servers.size(); ++i) {
			CHECK(back.servers[i].tech == w.servers[i].tech);
			CHECK(back.servers[i].flow == w.servers[i].flow);
			CHECK(back.servers[i].seenAt == -1);
		}
	}
}
