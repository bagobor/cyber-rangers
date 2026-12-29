#include "sim/save.h"
#include "sim/tech.h"
#include "sim/battle.h"
#include "sim/skills.h"
#include "sim/rift.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <queue>
#include <set>
#include <sstream>

using namespace cr;

namespace {

std::string text(const World& w)
{
	std::ostringstream out;
	writeSave(w, out, 1234);
	return out.str();
}

World reload(const World& w)
{
	std::istringstream in(text(w));
	World back;
	std::string why;
	REQUIRE_MESSAGE(readSave(in, back, &why), why);
	return back;
}

/// The campaign rolls on: AI turns, and the player's battles fought on autopilot.
void play(World& w, int turns)
{
	for (int t = 0; t < turns && w.ending == Ending::None; ++t) {
		if (w.pendingBattle >= 0) {
			Battle b = startBattle(w, w.pendingBattle);
			for (int r = 0; r < 120 && !b.over(); ++r) {
				aiPlot(b, b.player);
				battleRound(b);
			}
			if (!b.over()) b.outcome = BattleOutcome::Escaped;
			finishBattle(w, b);
		}
		endTurn(w);
	}
}

bool connected(const World& w)
{
	std::vector<bool> seen(w.subnets.size());
	std::queue<int> q;
	q.push(0);
	seen[0] = true;
	int n = 1;
	while (!q.empty()) {
		const int s = q.front();
		q.pop();
		for (int l : w.subnets[size_t(s)].links)
			if (!seen[size_t(l)]) {
				seen[size_t(l)] = true;
				++n;
				q.push(l);
			}
	}
	return n == int(w.subnets.size());
}

} // namespace

TEST_CASE("a saved campaign loads back exactly")
{
	World w = generate(4);
	play(w, 40);
	detail::gainXp(w, w.me(), XpSource::Combat, 500);
	REQUIRE(learnSkill(w, w.player, Skill::Evasion));
	const World back = reload(w);
	CHECK(text(back) == text(w));
	CHECK(back.rng.state() == w.rng.state());
	CHECK(back.me().skills == w.me().skills);
	CHECK(back.me().evasion == w.me().evasion);
	CHECK(back.news.size() == w.news.size());
}

TEST_CASE("a loaded campaign plays on as the saved one would have")
{
	for (uint64_t seed : { 2ull, 7ull }) {
		World a = generate(seed);
		play(a, 50);
		World b = reload(a);
		play(a, 60);
		play(b, 60);
		CHECK(a.cycle == b.cycle);
		CHECK(text(a) == text(b));
	}
}

TEST_CASE("the summary line names the Ranger, the cycle and the campaign")
{
	World w = generate(3, campaignOptions(NetworkSize::Large, Pressure::High, "Ada Lovelace"));
	play(w, 12);
	std::istringstream in(text(w));
	SaveInfo info;
	REQUIRE(readSaveInfo(in, info));
	CHECK(info.version == kSaveVersion);
	CHECK(info.handle == "Ada Lovelace");
	CHECK(info.cycle == w.cycle);
	CHECK(info.seed == 3);
	CHECK(info.network == NetworkSize::Large);
	CHECK(info.difficulty == Pressure::High);
	CHECK(info.savedAt == 1234);
	CHECK(info.score == score(w));
}

TEST_CASE("a damaged save or one from another version does not load and leaves the game alone")
{
	World w = generate(1);
	play(w, 5);
	const std::string good = text(w);
	World target = generate(9);
	const std::string before = text(target);
	std::string why;

	auto fails = [&](const std::string& file) {
		std::istringstream in(file);
		why.clear();
		const bool ok = readSave(in, target, &why);
		CHECK_FALSE(ok);
		CHECK_FALSE(why.empty());
		CHECK(text(target) == before);
	};
	fails("");
	fails("hello world");
	fails(good.substr(0, good.size() / 2));	// cut short
	{
		std::string other = good;
		const std::string ver = " " + std::to_string(kSaveVersion) + " ";
		other.replace(other.find(ver), ver.size(), " 99 ");
		fails(other);
		CHECK(why.find("version 99") != std::string::npos);
	}
	auto broken = [&](auto&& damage) {
		World copy = w;
		damage(copy);
		std::ostringstream out;
		writeSave(copy, out, 0);
		fails(out.str());
	};
	// indices that point at the wrong thing or past the end
	broken([](World& c) { c.player = c.player == 0 ? 1 : 0; });
	broken([](World& c) { c.agents[3].subnet = int(c.subnets.size()); });
	broken([](World& c) { c.subnets[0].links.push_back(-4); });
	broken([](World& c) { c.agents[2].mounts.push_back({ Weapon(42), 1 }); });
	broken([](World& c) { c.me().skills[0] = 9; });
}

TEST_CASE("saves go to files and back")
{
	namespace fs = std::filesystem;
	const fs::path dir = fs::temp_directory_path() / "cyber-rangers-save-test";
	fs::remove_all(dir);
	const std::string path = (dir / "slots" / "slot1.crsave").string();
	World w = generate(5);
	play(w, 20);
	std::string why;
	REQUIRE_MESSAGE(saveToFile(w, path, 77, &why), why);
	CHECK_FALSE(fs::exists(path + ".tmp"));
	SaveInfo info;
	REQUIRE(readSaveInfoFile(path, info, &why));
	CHECK(info.cycle == w.cycle);
	World back;
	REQUIRE_MESSAGE(loadFromFile(path, back, &why), why);
	CHECK(text(back) == text(w));
	// saving again replaces it
	play(w, 3);
	REQUIRE(saveToFile(w, path, 78, &why));
	REQUIRE(loadFromFile(path, back, &why));
	CHECK(back.cycle == w.cycle);
	CHECK_FALSE(loadFromFile((dir / "missing.crsave").string(), back, &why));
	fs::remove_all(dir);
}

TEST_CASE("the Purger pressure choice reaches the generated network")
{
	const Pressure pressures[] = { Pressure::Low, Pressure::Standard, Pressure::High };
	const int swarms[] = { 2, 3, 5 };
	const float scale[] = { 0.7f, 1.f, 1.35f };
	for (int k = 0; k < 3; ++k) {
		World w = generate(7, campaignOptions(NetworkSize::Standard, pressures[k]));
		CAPTURE(std::string(pressureName(pressures[k])));
		CHECK(w.options.difficulty == pressures[k]);
		CHECK(w.options.pressure == doctest::Approx(scale[k]));
		int start = 0;
		for (const Agent& a : w.agents) start += a.kind == AgentKind::Purger && a.name.rfind("Swarm #", 0) == 0;
		CHECK(start == swarms[k]);
	}
	// and it survives a save
	World w = generate(7, campaignOptions(NetworkSize::Small, Pressure::Low));
	std::stringstream ss;
	writeSave(w, ss);
	std::string why;
	World back;
	REQUIRE(readSave(ss, back, &why));
	CHECK(back.options.difficulty == Pressure::Low);
	CHECK(back.options.pressure == doctest::Approx(0.7f));
	CHECK(back.options.startSwarms == 2);
}

TEST_CASE("random handles fit the form and never take an AI Ranger's or a crew's name")
{
	World w = generate(1, campaignOptions(NetworkSize::Large, Pressure::Standard));
	std::set<std::string> ai;
	for (const Agent& a : w.agents)
		if (a.kind == AgentKind::Ranger || a.kind == AgentKind::Pirate) ai.insert(a.name);
	Rng rng(99);
	std::set<std::string> seen;
	for (int i = 0; i < 2000; ++i) {
		const std::string h = randomHandle(rng);
		CAPTURE(h);
		CHECK(!h.empty());
		CHECK(h.size() <= 20);
		CHECK(ai.count(h) == 0);
		seen.insert(h);
	}
	CHECK(seen.size() > 300);	// plenty of variety
	// a random handle becomes the player's name
	CHECK(generate(1, campaignOptions(NetworkSize::Small, Pressure::Standard, "Proxy-42")).me().name == "Proxy-42");
}

TEST_CASE("every network size and Purger pressure makes a whole, playable network")
{
	const NetworkSize sizes[] = { NetworkSize::Small, NetworkSize::Standard, NetworkSize::Large };
	const Pressure pressures[] = { Pressure::Low, Pressure::Standard, Pressure::High };
	for (NetworkSize n : sizes)
		for (Pressure p : pressures)
			for (uint64_t seed = 1; seed <= 4; ++seed) {
				const GenOptions o = campaignOptions(n, p);
				World w = generate(seed, o);
				CAPTURE(std::string(networkSizeName(n)));
				CAPTURE(std::string(pressureName(p)));
				CAPTURE(seed);
				// rejection sampling places up to o.subnets; a few may not fit
				CHECK(int(w.subnets.size()) <= o.subnets);
				CHECK(int(w.subnets.size()) >= o.subnets - 4);
				CHECK(connected(w));
				CHECK(w.me().name == "You");
				play(w, 30);
				CHECK(w.cycle > 0);
			}
	// the played networks grow with the choice, and all are bigger than the test default
	CHECK(campaignOptions(NetworkSize::Small, Pressure::Standard).subnets > GenOptions{}.subnets);
	CHECK(campaignOptions(NetworkSize::Standard, Pressure::Standard).subnets > campaignOptions(NetworkSize::Small, Pressure::Standard).subnets);
	CHECK(campaignOptions(NetworkSize::Large, Pressure::Standard).subnets > campaignOptions(NetworkSize::Standard, Pressure::Standard).subnets);
}

TEST_CASE("high Purger pressure brings more swarms than low")
{
	auto swarms = [](Pressure p) {
		int total = 0;
		for (uint64_t seed = 1; seed <= 12; ++seed) {
			World w = generate(seed, campaignOptions(NetworkSize::Standard, p));
			play(w, 80);
			for (const Agent& a : w.agents) total += a.alive && a.kind == AgentKind::Purger;
		}
		return total;
	};
	const int low = swarms(Pressure::Low), high = swarms(Pressure::High);
	CHECK(high > low * 3 / 2);
}

TEST_CASE("a handle takes the letters of other alphabets, not control codes")
{
	for (unsigned c : { unsigned('a'), unsigned('7'), unsigned(' '), 0x00E9u /* é */, 0x00DFu /* ß */, 0x0142u /* ł */,
			 0x03A9u /* Ω */, 0x0416u /* Ж */, 0x0457u /* ї */, 0x0531u /* Armenian */, 0x10D0u /* Georgian */ })
		CHECK_MESSAGE(handleChar(c), c);
	// controls, then what the font cannot draw or the HUD cannot lay out
	for (unsigned c : { 9u, 10u, 127u, 0x0085u, 0x200Bu /* zero width */, 0x202Eu /* right-to-left override */,
			 0x05D0u /* Hebrew: no right-to-left layout */, 0x4E2Du /* CJK: not in the font */, 0xD800u, 0xF700u, 0x1F600u })
		CHECK_MESSAGE(!handleChar(c), c);
}

TEST_CASE("the new-game handle names the player's rig")
{
	World w = generate(1, campaignOptions(NetworkSize::Standard, Pressure::Standard, "Nyx"));
	CHECK(w.me().name == "Nyx");
	const std::vector<int> board = leaderboard(w);
	CHECK(std::find(board.begin(), board.end(), w.player) != board.end());
}

TEST_CASE("a battle that waits for the player survives a save, so it opens again after loading")
{
	World w = generate(1);
	// park the rig next to the front and wait for the Purgers to engage it
	Agent& me = w.me();
	me.docked = -1;
	me.subnet = w.subnets[size_t(w.deepSubnet)].links.front();
	for (int t = 0; t < 60 && w.pendingBattle < 0; ++t) endTurn(w);
	REQUIRE(w.pendingBattle >= 0);
	World back = reload(w);
	CHECK(back.pendingBattle == w.pendingBattle);
	CHECK(startBattle(back, back.pendingBattle).units.size() == startBattle(w, w.pendingBattle).units.size());
}

TEST_CASE("a version 1 save still loads, without a route")
{
	World w = generate(6);
	play(w, 15);
	std::ostringstream out;
	detail::writeSaveVersion(w, out, 1);
	std::istringstream in(out.str());
	World back;
	std::string why;
	REQUIRE_MESSAGE(readSave(in, back, &why), why);
	CHECK(back.cycle == w.cycle);
	CHECK(back.me().route.empty());
	// the Ranger Nodes post a fresh board of recruits; the rest is the same
	for (const Server& s : back.servers) CHECK((s.kind == ServerKind::RangerNode) == !s.recruits.empty());
	World a = w;
	for (Server& s : a.servers) s.recruits.clear();
	for (Server& s : back.servers) s.recruits.clear();
	// and the exchanges open at fresh prices
	CHECK(back.tokenHistory.size() == 1);
	a.tokenPrice = back.tokenPrice;
	a.tokenHistory = back.tokenHistory;
	// and an old save knows the whole map
	CHECK(back.charts.empty());
	CHECK(back.chart(0) == Chart::Visited);
	a.charts = back.charts;
	// and lost packets drift as in a new network
	CHECK_FALSE(back.fields.empty());
	a.fields = back.fields;
	// and the servers start over on tiers and projects, the price log empty
	for (size_t i = 0; i < a.servers.size(); ++i) {
		CHECK(back.servers[i].seenAt == -1);
		Server& s = a.servers[i];
		const Server& o = back.servers[i];
		s.tech = o.tech;
		s.project = o.project;
		s.progress = o.progress;
		s.starved = o.starved;
		s.playerFed = o.playerFed;
		s.feeders = o.feeders;
		s.seenAt = -1;
		s.seenBuy = s.seenSell = {};
	}
	// and no offensive is under way, nothing patched
	CHECK(back.offensives.empty());
	a.offensives.clear();
	a.nextOffensive = back.nextOffensive;
	for (Subnet& s : a.subnets) s.patched = s.heldFor = s.dug = 0;	// and nothing dug in
	// and nobody has built anything yet
	for (size_t i = 0; i < a.agents.size(); ++i) {
		CHECK(back.agents[i].projectsBuilt == 0);
		a.agents[i].projectsBuilt = 0;
		a.agents[i].strain = back.agents[i].strain;	// strains came with version 11
	}
	// markets got deeper with version 19
	detail::deepenMarkets(a);
	// and every rift loads as a standard one (kinds came with version 16)
	for (const Rift& r : back.rifts) CHECK(r.kind == RiftKind::Standard);
	for (Rift& r : a.rifts) r.kind = RiftKind::Standard;
	CHECK(text(back) == text(a));
}

TEST_CASE("a plotted route is saved")
{
	World w = generate(1);
	chartAll(w);
	Agent& me = w.me();
	int far = -1;
	for (int s = 0; s < int(w.subnets.size()); ++s)
		if (findRoute(w, w.player, s).size() >= 3) far = s;
	REQUIRE(far >= 0);
	REQUIRE(orderRoute(w, w.player, far));
	REQUIRE_FALSE(me.route.empty());
	CHECK(reload(w).me().route == me.route);
}

TEST_CASE("the lab's project, its progress and boosts, and the scrubbing tier are saved")
{
	World w = generate(1);
	Agent& me = w.me();
	me.scrubTier = 2;
	me.labProject = 6;	// kScrubProject
	me.labDone = 1.3f;
	me.labBoosts = 3;
	const Agent back = reload(w).me();
	CHECK(back.scrubTier == 2);
	CHECK(back.labProject == 6);
	CHECK(back.labDone == doctest::Approx(1.3f));
	CHECK(back.labBoosts == 3);
}

TEST_CASE("how long the swarms have held a subnet and how deep they dug in are saved")
{
	World w = generate(1);
	w.subnets[2].heldFor = 13;
	w.subnets[2].dug = 2;
	const World back = reload(w);
	CHECK(back.subnets[2].heldFor == 13);
	CHECK(back.subnets[2].dug == 2);
}

TEST_CASE("a save at a sortie's summary keeps the cycle due and the part choice")
{
	World w = generate(1);
	w.cycle = 12;
	w.subnets[2].flownAt = 12;
	w.sortieEnd = { true, true, 2 };
	const World back = reload(w);
	CHECK(back.subnets[2].flownAt == 12);
	CHECK(back.subnets[3].flownAt == -1);
	CHECK(back.sortieEnd.cycleDue);
	CHECK(back.sortieEnd.partDue);
	CHECK(back.sortieEnd.subnet == 2);
	// nonsense does not load
	const auto loads = [](const World& bad) {
		std::stringstream s;
		writeSave(bad, s, 0);
		World out;
		return readSave(s, out);
	};
	World bad = w;
	bad.subnets[2].flownAt = 13;
	CHECK_FALSE(loads(bad));
	bad = w;
	bad.sortieEnd.subnet = int(w.subnets.size());
	CHECK_FALSE(loads(bad));
	bad.sortieEnd = { true, true, -1 };
	CHECK_FALSE(loads(bad));
	bad.sortieEnd = { false, true, 2 };	// a part comes with the flight's cycle
	CHECK_FALSE(loads(bad));
}

TEST_CASE("a version 19 save loads with every subnet ready to fly")
{
	World w = generate(1);
	w.cycle = 12;
	w.subnets[2].flownAt = 12;
	w.sortieEnd = { true, false, 2 };
	std::stringstream s;
	detail::writeSaveVersion(w, s, 19);
	World back;
	REQUIRE(readSave(s, back));
	for (const Subnet& n : back.subnets) CHECK(n.flownAt == -1);
	CHECK_FALSE(back.sortieEnd.cycleDue);
}
