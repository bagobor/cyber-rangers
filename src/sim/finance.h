#pragma once

// The Crypto-Exchanges (GDD: "loans, interest deposits, credit transfers,
// financial services"), all on the Net Credit ledger every server shares.
//
// - A deposit earns kDepositRate a cycle and stays put when the rig
//   crashes, which restores the credits carried from the last dock's snapshot.
// - A loan: up to creditLimit(), at kLoanRate a cycle (Social Engineering
//   talks it down), due kLoanTerm cycles after the first credit drawn.
//   Past that the rate doubles and every server the rig docks at collects
//   what it can from the credits on hand.
// - Tokens: MeshBond tracks the war (quarantines sink it, liberations lift
//   it), Q-Futures rise as subnets fall, HypeCoin jumps about and now and
//   then pumps or dumps on a rumour. The exchange takes a spread on every
//   trade (Market-Ops narrows it).
//
// Deposits, debt and tokens all count in netWorth(), which the score uses.
// Prices move with random numbers of their own, so the war plays out the
// same whatever the player does at an exchange. Credit transfers have no
// one to go to in a one-player game and are left out.

#include "sim/world.h"

#include <string>

namespace cr {

constexpr float kDepositRate = 0.005f;
constexpr float kLoanRate = 0.015f;
constexpr int kLoanTerm = 30;
constexpr float kTokenSpread = 0.04f;
constexpr int kTokenHistory = 48;

const char* tokenName(Token t);
/// What moves it, in a few words.
const char* tokenBlurb(Token t);
/// "mesh", "hype", "qfutures": for input steps.
bool tokenFromKey(const std::string& key, Token& out);

/// How much the exchanges lend this Ranger in all: more as it levels.
int creditLimit(const Agent& a);
/// What it can still borrow now (nothing while a loan is overdue).
int loanRoom(const World& w, const Agent& a);
bool overdue(const World& w, const Agent& a);
/// The loan's rate a cycle for this Ranger, doubled when overdue.
float loanRate(const World& w, const Agent& a);
/// Credits a trade of `qty` tokens costs, or brings in, with the spread.
int tokenBuyCost(const World& w, const Agent& a, Token t, int qty);
int tokenSellValue(const World& w, const Agent& a, Token t, int qty);
/// What all its tokens would sell for now.
int tokenValue(const World& w, const Agent& a);
/// Credits, deposit and tokens, less the debt.
int netWorth(const World& w, const Agent& a);
/// The price change over the last cycle, as a fraction.
float tokenChange(const World& w, Token t);

/// Exchange orders: the agent must be docked at a Crypto-Exchange.
bool depositCredits(World& w, int agent, int amount, std::string* why = nullptr);
bool withdrawCredits(World& w, int agent, int amount, std::string* why = nullptr);
bool borrow(World& w, int agent, int amount, std::string* why = nullptr);
bool repay(World& w, int agent, int amount, std::string* why = nullptr);
bool buyToken(World& w, int agent, Token t, int qty, std::string* why = nullptr);
bool sellToken(World& w, int agent, Token t, int qty, std::string* why = nullptr);

namespace detail {
/// Opening prices (generation, and saves from before the exchanges).
void initFinance(World& w);
/// The end of a cycle: interest on deposits and loans, a loan falling due, prices.
void updateFinance(World& w);
/// An overdue debtor docked: the server takes what it can toward the debt.
void collectDebt(World& w, Agent& a);
} // namespace detail

} // namespace cr
