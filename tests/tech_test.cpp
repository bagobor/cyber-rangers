#include "sim/tech.h"
#include "sim/standing.h"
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
		s.feeders.clear();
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
	s.flow[size_t(other)] = 0.f;	// bought here, not made
	me.cargo[size_t(other)] = 5;
	REQUIRE(sell(w, w.player, other, 5));
	CHECK(s.playerFed == 30);
	const int credits = me.credits;
	s.progress = p.goal - 1;
	detail::develop(w);
	CHECK(me.credits == credits + 30 * 6);
	CHECK(s.playerFed == 0);
}

namespace {

/// Two AI Rangers of the network, docked at server `i` with nothing in the hold.
std::vector<int> rangersAt(World& w, int i)
{
	std::vector<int> out;
	for (Agent& a : w.agents) {
		if (a.kind != AgentKind::Ranger || !a.alive || out.size() == 2) continue;
		a.subnet = w.servers[size_t(i)].subnet;
		a.destination = -1;
		a.docked = i;
		a.cargo = {};
		a.costBasis = {};
		out.push_back(a.id);
	}
	REQUIRE(out.size() == 2);
	return out;
}

} // namespace

TEST_CASE("AI Rangers' sales feed a project; everyone who supplied a quarter gets a bonus and the credit")
{
	World w = generate(1);
	const int k = projectNamed("Patch depot");
	const int i = hubWith(w, k);
	Server& s = w.servers[size_t(i)];
	const ProjectSpec& p = projectSpec(k);
	const Good need = p.needs[0];
	const std::vector<int> r = rangersAt(w, i);
	Agent& big = w.agents[size_t(r[0])];
	Agent& small = w.agents[size_t(r[1])];
	big.cargo[size_t(need)] = 20;
	REQUIRE(sell(w, big.id, need, 12));
	REQUIRE(sell(w, big.id, need, 8));
	small.cargo[size_t(need)] = 5;
	REQUIRE(sell(w, small.id, need, 5));
	REQUIRE(s.feeders.size() == 2);
	CHECK(s.feeders[0].agent == big.id);
	CHECK(s.feeders[0].units == 20);
	// the player too, and the builders list puts them first
	Agent& me = w.me();
	me.subnet = s.subnet;
	me.destination = -1;
	REQUIRE(orderDock(w, w.player, i));
	me.cargo[size_t(need)] = 18;
	REQUIRE(sell(w, w.player, need, 18));
	const std::vector<Feeder> list = builders(w, i);
	REQUIRE(list.size() == 3);
	CHECK(list[0].agent == w.player);
	CHECK(list[1].agent == big.id);
	CHECK(list[2].units == 5);

	const int bigCredits = big.credits, smallCredits = small.credits, mine = me.credits;
	REQUIRE(20 * 4 >= p.goal);
	REQUIRE(5 * 4 < p.goal);
	s.progress = p.goal - 1;
	detail::develop(w);
	CHECK(big.credits == bigCredits + 20 * kBuildBonus);
	CHECK(big.projectsBuilt == 1);
	CHECK(small.credits == smallCredits);	// five units is not a quarter
	CHECK(small.projectsBuilt == 0);
	CHECK(me.credits == mine + 18 * kBuildBonus);
	CHECK(me.projectsBuilt == 1);
	CHECK(s.feeders.empty());
	CHECK(builders(w, i).empty());

	// a flood of sales: shares of the whole, and no more than the goal paid out
	s.project = k;
	s.progress = p.goal - 1;
	s.feeders = { { big.id, 3 * p.goal }, { small.id, p.goal } };
	REQUIRE(buildBase(w, i) == 4 * p.goal);
	const int bigBefore = big.credits, smallBefore = small.credits;
	detail::develop(w);
	CHECK(big.credits == bigBefore + (3 * p.goal / 4) * kBuildBonus);
	CHECK(small.credits == smallBefore + (p.goal / 4) * kBuildBonus);
	CHECK(big.projectsBuilt == 2);
}

TEST_CASE("AI Rangers count a project's goods above the posted price, traders and locals most")
{
	World w = generate(1);
	const int k = projectNamed("Patch depot");
	const int i = hubWith(w, k);
	const Server& s = w.servers[size_t(i)];
	const std::vector<int> r = rangersAt(w, i);
	Agent& a = w.agents[size_t(r[0])];
	const Good need = projectSpec(k).needs[0];
	REQUIRE_FALSE(projectNeeds(s, Good::LuxurySims));
	CHECK(projectAppeal(w, a, i, Good::LuxurySims) == 1.f);
	a.aggression = 1.f;
	a.faction = w.subnets[size_t(s.subnet)].owner == Faction::IronNodes ? Faction::ProxyGuild : Faction::IronNodes;
	const float hunter = projectAppeal(w, a, i, need);
	a.aggression = 0.f;
	const float trader = projectAppeal(w, a, i, need);
	a.faction = w.subnets[size_t(s.subnet)].owner;
	const float local = projectAppeal(w, a, i, need);
	CHECK(hunter > 1.f);
	CHECK(trader > hunter);
	CHECK(local > trader);
	// only hubs build
	for (int sv = 0; sv < int(w.servers.size()); ++sv)
		if (w.servers[size_t(sv)].kind != ServerKind::Hub) CHECK(projectAppeal(w, a, sv, need) == 1.f);
}

TEST_CASE("AI Rangers finish projects over a long war")
{
	World w = generate(4, campaignOptions(NetworkSize::Standard, Pressure::Standard));
	for (int c = 0; c < 200 && w.ending == Ending::None; ++c) endTurn(w);
	int built = 0;
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger) built += a.projectsBuilt;
	MESSAGE("200 cycles: AI Rangers credited with ", built, " projects");
	CHECK(built > 0);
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

TEST_CASE("a hub asks for the goods its project takes, less the ones it makes itself")
{
	Server s;
	s.kind = ServerKind::Hub;
	s.trades = true;
	s.tech = 2;
	s.equilibrium.fill(60);
	s.flow.fill(0.f);
	s.flow[size_t(Good::MedAlgos)] = 2.f;	// something of its own to sell, so no fallback good
	s.project = projectNamed("Clinic wing");
	REQUIRE(s.project >= 0);
	// it makes neither: both, in the project's order
	CHECK(projectWants(s) == std::vector<Good>{ Good::Firmware, Good::Blueprints });
	// it makes firmware: the work runs on its own, and it asks for the blueprints alone
	s.flow[size_t(Good::Firmware)] = 2.f;
	REQUIRE(produces(s, Good::Firmware));
	CHECK(projectWants(s) == std::vector<Good>{ Good::Blueprints });
	for (Good g : projectWants(s)) CHECK(projectNeeds(s, g));
	// a core that makes both asks for nothing
	s.tech = 3;
	s.flow[size_t(Good::Blueprints)] = 2.f;
	CHECK(projectWants(s).empty());
	s.project = -1;
	CHECK(projectWants(s).empty());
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
		// builders' shares and credits save; a version-7 save has none
		World b = w;
		const int i = hubWith(b, projectNamed("Patch depot"));
		const std::vector<int> r = rangersAt(b, i);
		b.servers[size_t(i)].feeders = { { r[0], 7 }, { r[1], 3 } };
		b.agents[size_t(r[0])].projectsBuilt = 2;
		std::istringstream in(text(b));
		World back;
		REQUIRE(readSave(in, back));
		CHECK(back.servers[size_t(i)].feeders.size() == 2);
		CHECK(back.agents[size_t(r[0])].projectsBuilt == 2);
		CHECK(text(back) == text(b));
		std::ostringstream old;
		detail::writeSaveVersion(b, old, 7);
		std::istringstream oin(old.str());
		World seven;
		std::string why;
		REQUIRE_MESSAGE(readSave(oin, seven, &why), why);
		CHECK(seven.servers[size_t(i)].feeders.empty());
		CHECK(seven.agents[size_t(r[0])].projectsBuilt == 0);
		CHECK(seven.servers[size_t(i)].project == b.servers[size_t(i)].project);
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

namespace {

/// The most one load of up to `hold` units earns between two hubs of the network.
int bestHaul(const World& w, int hold)
{
	int best = 0;
	for (const Server& from : w.servers)
		for (const Server& to : w.servers) {
			if (from.kind != ServerKind::Hub || to.kind != ServerKind::Hub || from.subnet == to.subnet) continue;
			for (int g = 0; g < kGoods; ++g) {
				Server a = from, b = to;
				int gain = 0;
				for (int i = 0; i < hold && a.stock[size_t(g)] > 0; ++i) {
					const int cost = buyPrice(a, Good(g)), pay = sellPrice(b, Good(g));
					if (cost <= 0 || pay <= cost) break;
					gain += pay - cost;
					--a.stock[size_t(g)];
					++b.stock[size_t(g)];
				}
				best = std::max(best, gain);
			}
		}
	return best;
}

} // namespace

TEST_CASE("markets are deep enough that a Hauler's hold earns more than a Pathfinder's")
{
	int small = 0, big = 0;
	for (uint64_t seed = 1; seed <= 6; ++seed) {
		const World w = generate(seed);
		small += bestHaul(w, chassisSpec(1).capacity);
		big += bestHaul(w, chassisSpec(2).capacity);
	}
	CHECK(float(big) > 1.3f * float(small));	// 1.1 times in the shallow markets before
}

TEST_CASE("a version-18 save loads with deeper markets at the same prices")
{
	World w = generate(3);
	std::stringstream old;
	detail::writeSaveVersion(w, old, 18);
	World back;
	REQUIRE(readSave(old, back));
	REQUIRE(back.servers.size() == w.servers.size());
	for (size_t i = 0; i < w.servers.size(); ++i)
		for (int g = 0; g < kGoods; ++g) {
			CHECK(back.servers[i].equilibrium[size_t(g)] == w.servers[i].equilibrium[size_t(g)] * kMarketDepth);
			CHECK(marketPrice(back.servers[i], Good(g)) == marketPrice(w.servers[i], Good(g)));
		}
	std::stringstream now;
	writeSave(w, now);
	REQUIRE(readSave(now, back));
	CHECK(back.servers[0].equilibrium == w.servers[0].equilibrium);
}

namespace {

bool linkedHubMakes(const World& w, const Server& s, Good g)
{
	for (int l : w.subnets[size_t(s.subnet)].links)
		for (int k : w.subnets[size_t(l)].servers) {
			const Server& t = w.servers[size_t(k)];
			if (t.kind == ServerKind::Hub && produces(t, g)) return true;
		}
	return false;
}

/// Whether a trader Ranger docked at a hub takes its luxury sims to a neighbour that holds
/// `stock` units of them against a normal 100. The hub asks 96 credits.
bool rangerHauls(int stock)
{
	World w = generate(1);
	w.contracts.clear();
	Agent* r = nullptr;
	for (Agent& a : w.agents) {
		if (a.kind == AgentKind::Player) continue;
		if (a.kind == AgentKind::Ranger && !r) r = &a;
		else a.alive = false;
	}
	REQUIRE(r);
	r->docked = w.me().docked;
	r->subnet = w.me().subnet;
	r->aggression = 0.f;
	r->credits = 5000;
	r->cargo = {};
	const size_t lux = size_t(Good::LuxurySims);
	for (Server& s : w.servers) {
		if (s.kind != ServerKind::Hub) continue;
		const bool here = &s == &w.servers[size_t(r->docked)];
		s.project = -1;
		s.tech = 2;
		for (int g = 0; g < kGoods; ++g) {
			s.flow[size_t(g)] = -2.f;
			s.stock[size_t(g)] = 0;
			s.equilibrium[size_t(g)] = 100;
		}
		s.flow[lux] = here ? 3.f : -2.f;
		s.stock[lux] = here ? 100 : stock;
	}
	REQUIRE(buyPrice(w.servers[size_t(r->docked)], Good::LuxurySims) == 96);
	endTurn(w);
	return r->cargo[lux] > 0;
}

} // namespace

TEST_CASE("a hub makes a good that no hub one jump away makes, if there is one it can sell")
{
	int hubs = 0, own = 0;
	for (uint64_t seed = 1; seed <= 30; ++seed) {
		const World w = generate(seed);
		for (int i = 0; i < int(w.servers.size()); ++i) {
			const Server& s = w.servers[size_t(i)];
			if (s.kind != ServerKind::Hub) continue;
			CAPTURE(seed);
			CAPTURE(s.name);
			bool has = false, could = false;
			for (int g = 0; g < kGoods; ++g) {
				if (goodContraband(Good(g)) || linkedHubMakes(w, s, Good(g))) continue;
				has |= produces(s, Good(g));
				could |= goodTech(Good(g)) <= goodsCap(w, i);
			}
			CHECK((has || !could));
			++hubs;
			own += has;
		}
	}
	CHECK(own * 100 >= hubs * 75);
}

TEST_CASE("AI Rangers leave a thin trade to others")
{
	CHECK(rangerHauls(10));	// sells for about 153: over half the price again
	CHECK_FALSE(rangerHauls(60));	// about 105: not worth the trip
}
