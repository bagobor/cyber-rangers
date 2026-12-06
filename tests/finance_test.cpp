#include "sim/finance.h"
#include "sim/battle.h"
#include "sim/endgame.h"
#include "sim/save.h"
#include "sim/skills.h"
#include "sim/internal.h"

#include <doctest/doctest.h>

#include <sstream>

using namespace cr;

namespace {

/// Docks the player at the first open Crypto-Exchange; returns the server.
int dockAtExchange(World& w)
{
	for (int i = 0; i < int(w.servers.size()); ++i) {
		const Server& s = w.servers[size_t(i)];
		if (s.kind != ServerKind::Exchange || w.subnets[size_t(s.subnet)].quarantined) continue;
		Agent& me = w.me();
		me.subnet = s.subnet;
		me.destination = -1;
		REQUIRE(orderDock(w, w.player, i));
		return i;
	}
	FAIL("no Crypto-Exchange");
	return -1;
}

std::string text(const World& w)
{
	std::ostringstream out;
	writeSave(w, out, 0);
	return out.str();
}

} // namespace

TEST_CASE("orders work only at a Crypto-Exchange")
{
	World w = generate(1);
	std::string why;
	CHECK_FALSE(depositCredits(w, w.player, 100, &why));
	CHECK(why.find("Crypto-Exchange") != std::string::npos);
	CHECK_FALSE(borrow(w, w.player, 100, &why));
	CHECK_FALSE(buyToken(w, w.player, Token::HypeCoin, 1, &why));
	dockAtExchange(w);
	CHECK(depositCredits(w, w.player, 100, &why));
}

TEST_CASE("a deposit earns interest and survives a crash")
{
	World w = generate(2);
	dockAtExchange(w);
	Agent& me = w.me();
	me.credits = 3000;
	REQUIRE(depositCredits(w, w.player, 2000));
	CHECK_FALSE(depositCredits(w, w.player, 5000));
	const int before = netWorth(w, me);
	for (int t = 0; t < 10; ++t) endTurn(w);
	CHECK(w.me().deposit > 2000);
	CHECK(w.me().deposit < 2200);
	CHECK(netWorth(w, w.me()) > before - 500);	// docked: nothing else moves the credits much
	// a crash restores the credits carried from the snapshot and leaves the bank alone
	orderUndock(w, w.player);	// the snapshot
	const int deposit = w.me().deposit, credits = w.me().credits;
	w.me().credits += 900;		// earned after the dock: lost
	detail::retreat(w, w.me(), "a test");
	CHECK(w.me().deposit == deposit);
	CHECK(w.me().credits == credits);
	dockAtExchange(w);
	REQUIRE(withdrawCredits(w, w.player, 1 << 30));
	CHECK(w.me().deposit == 0);
	CHECK(w.me().credits >= deposit);
}

TEST_CASE("a loan: the limit, the interest, repaying it")
{
	World w = generate(3);
	dockAtExchange(w);
	Agent& me = w.me();
	me.credits = 0;
	std::string why;
	CHECK(creditLimit(me) == 2000);
	CHECK_FALSE(borrow(w, w.player, 2500, &why));
	REQUIRE(borrow(w, w.player, 1500, &why));
	CHECK(me.credits == 1500);
	CHECK(me.debtDue == w.cycle + kLoanTerm);
	CHECK(loanRoom(w, me) == 500);
	endTurn(w);
	CHECK(w.me().debt == 1500 + int(std::lround(1500.f * kLoanRate)));
	// more experience, more credit
	detail::gainXp(w, w.me(), XpSource::Combat, xpForLevel(4));
	CHECK(creditLimit(w.me()) == 5000);
	// Social Engineering talks the rate down
	const float rate = loanRate(w, w.me());
	w.me().skills[size_t(Skill::Social)] = 2;
	CHECK(loanRate(w, w.me()) < rate);
	w.me().credits = 5000;
	REQUIRE(repay(w, w.player, 1 << 30, &why));
	CHECK(w.me().debt == 0);
	CHECK(w.me().debtDue == -1);
	CHECK_FALSE(repay(w, w.player, 10, &why));
}

TEST_CASE("an overdue loan costs double, blocks new credit and gets collected on docking")
{
	World w = generate(4);
	const int exchange = dockAtExchange(w);
	Agent& me = w.me();
	REQUIRE(borrow(w, w.player, 1000));
	me.credits = 0;
	for (int t = 0; t <= kLoanTerm; ++t) endTurn(w);
	REQUIRE(overdue(w, w.me()));
	CHECK(loanRate(w, w.me()) == doctest::Approx(2.f * kLoanRate));
	std::string why;
	CHECK_FALSE(borrow(w, w.player, 10, &why));
	bool warned = false;
	for (const NewsItem& n : w.news) warned |= n.text.find("overdue") != std::string::npos;
	CHECK(warned);
	// dock anywhere: the server takes what it can
	orderUndock(w, w.player);
	w.me().credits = 300;
	const int debt = w.me().debt;
	REQUIRE(orderDock(w, w.player, exchange));
	CHECK(w.me().credits == 0);
	CHECK(w.me().debt == debt - 300);
}

TEST_CASE("tokens: the spread, Market-Ops, and the cost basis")
{
	World w = generate(5);
	dockAtExchange(w);
	Agent& me = w.me();
	me.credits = 10000;
	const int cost = tokenBuyCost(w, me, Token::MeshBond, 10);
	REQUIRE(buyToken(w, w.player, Token::MeshBond, 10));
	CHECK(me.credits == 10000 - cost);
	CHECK(me.tokens[size_t(Token::MeshBond)] == 10);
	// selling straight back loses the spread
	CHECK(tokenSellValue(w, me, Token::MeshBond, 10) < cost);
	me.skills[size_t(Skill::MarketOps)] = 5;
	CHECK(tokenBuyCost(w, me, Token::MeshBond, 10) < cost);
	REQUIRE(sellToken(w, w.player, Token::MeshBond, 4));
	CHECK(me.tokens[size_t(Token::MeshBond)] == 6);
	CHECK(me.tokenCost[size_t(Token::MeshBond)] == cost - int(std::lround(double(cost) * 4.0 / 10.0)));
	REQUIRE(sellToken(w, w.player, Token::MeshBond, 99));
	CHECK(me.tokens[size_t(Token::MeshBond)] == 0);
	CHECK(me.tokenCost[size_t(Token::MeshBond)] == 0);
	CHECK_FALSE(sellToken(w, w.player, Token::MeshBond, 1));
	CHECK_FALSE(buyToken(w, w.player, Token::HypeCoin, 1 << 20));
}

TEST_CASE("token prices follow the war, stay positive and keep a bounded history")
{
	for (uint64_t seed : { 1ull, 2ull, 3ull }) {
		World w = generate(seed);
		const float mesh0 = w.tokenPrice[size_t(Token::MeshBond)], q0 = w.tokenPrice[size_t(Token::QFutures)];
		// let the Purgers take a third of the network
		int n = 0;
		for (Subnet& s : w.subnets)
			if (!s.deep && n++ % 3 == 0) s.quarantined = true;
		for (int t = 0; t < 40; ++t) {
			endTurn(w);
			for (float p : w.tokenPrice) CHECK(p > 0.f);
			if (w.ending != Ending::None) break;
		}
		CHECK(w.tokenPrice[size_t(Token::MeshBond)] < mesh0);
		CHECK(w.tokenPrice[size_t(Token::QFutures)] > q0);
		CHECK(int(w.tokenHistory.size()) <= kTokenHistory);
	}
	// the exchanges have their own dice: trading leaves the war alone
	World a = generate(7), b = generate(7);
	dockAtExchange(a);	// the same place: the rig's whereabouts move the war
	dockAtExchange(b);
	b.me().credits = 5000;
	REQUIRE(buyToken(b, b.player, Token::HypeCoin, 20));
	REQUIRE(depositCredits(b, b.player, 1000));
	for (int t = 0; t < 30; ++t) {
		endTurn(a);
		endTurn(b);
	}
	CHECK(a.tokenPrice == b.tokenPrice);
	CHECK(a.swarmsDeleted == b.swarmsDeleted);
}

TEST_CASE("net worth counts the bank, the tokens and the debt, and so does the score")
{
	World w = generate(6);
	dockAtExchange(w);
	Agent& me = w.me();
	me.credits = 4000;
	const int s0 = score(w);
	REQUIRE(borrow(w, w.player, 2000));
	CHECK(netWorth(w, me) == 4000);
	CHECK(score(w) == s0);
	REQUIRE(depositCredits(w, w.player, 3000));
	REQUIRE(buyToken(w, w.player, Token::QFutures, 10));
	CHECK(netWorth(w, me) == me.credits + me.deposit + tokenValue(w, me) - me.debt);
	CHECK(score(w) < s0);	// the spread
	// it all survives a save
	std::istringstream in(text(w));
	World back;
	std::string why;
	REQUIRE_MESSAGE(readSave(in, back, &why), why);
	CHECK(text(back) == text(w));
	CHECK(back.me().debt == me.debt);
	CHECK(back.tokenHistory == w.tokenHistory);
}
