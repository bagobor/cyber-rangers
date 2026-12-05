#include "sim/finance.h"

#include "sim/skills.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

bool atExchange(const World& w, const Agent& a, std::string* why)
{
	if (a.docked >= 0 && w.servers[size_t(a.docked)].kind == ServerKind::Exchange) return true;
	return fail(why, "dock at a Crypto-Exchange");
}

/// The share of the network the Purgers hold, 0..1.
float fallen(const World& w)
{
	int n = 0, q = 0;
	for (const Subnet& s : w.subnets) {
		if (s.deep) continue;
		++n;
		q += s.quarantined;
	}
	return n ? float(q) / float(n) : 0.f;
}

float spread(const Agent& a) { return kTokenSpread * spreadFactor(a); }

std::string percent(float f) { return std::to_string(int(std::lround(std::fabs(f) * 100.f))) + "%"; }

} // namespace

const char* tokenName(Token t)
{
	switch (t) {
	case Token::MeshBond: return "MeshBond";
	case Token::HypeCoin: return "HypeCoin";
	case Token::QFutures: return "Q-Futures";
	}
	return "";
}

const char* tokenBlurb(Token t)
{
	switch (t) {
	case Token::MeshBond: return "Coalition war bonds: quarantines sink them, liberations lift them";
	case Token::HypeCoin: return "Backed by nothing; pumps and dumps on rumours";
	case Token::QFutures: return "Bets on the quarantine line: they pay as subnets fall";
	}
	return "";
}

bool tokenFromKey(const std::string& key, Token& out)
{
	if (key == "mesh" || key == "meshbond") out = Token::MeshBond;
	else if (key == "hype" || key == "hypecoin") out = Token::HypeCoin;
	else if (key == "q" || key == "qfutures") out = Token::QFutures;
	else return false;
	return true;
}

int creditLimit(const Agent& a) { return std::min(12000, 2000 + 1000 * (level(a) - 1)); }

bool overdue(const World& w, const Agent& a) { return a.debt > 0 && a.debtDue >= 0 && w.cycle > a.debtDue; }

int loanRoom(const World& w, const Agent& a) { return overdue(w, a) ? 0 : std::max(0, creditLimit(a) - a.debt); }

float loanRate(const World& w, const Agent& a) { return kLoanRate * loanRateFactor(a) * (overdue(w, a) ? 2.f : 1.f); }

int tokenBuyCost(const World& w, const Agent& a, Token t, int qty)
{
	return int(std::ceil(double(qty) * double(w.tokenPrice[size_t(t)]) * (1.0 + double(spread(a)))));
}

int tokenSellValue(const World& w, const Agent& a, Token t, int qty)
{
	return int(std::floor(double(qty) * double(w.tokenPrice[size_t(t)]) * (1.0 - double(spread(a)))));
}

int tokenValue(const World& w, const Agent& a)
{
	int v = 0;
	for (int t = 0; t < kTokens; ++t) v += tokenSellValue(w, a, Token(t), a.tokens[size_t(t)]);
	return v;
}

int netWorth(const World& w, const Agent& a) { return a.credits + a.deposit + tokenValue(w, a) - a.debt; }

float tokenChange(const World& w, Token t)
{
	if (w.tokenHistory.size() < 2) return 0.f;
	const float before = w.tokenHistory[w.tokenHistory.size() - 2][size_t(t)];
	return before > 0.f ? w.tokenPrice[size_t(t)] / before - 1.f : 0.f;
}

bool depositCredits(World& w, int agent, int amount, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (!atExchange(w, a, why)) return false;
	if (amount <= 0) return fail(why, "nothing to deposit");
	if (amount > a.credits) return fail(why, "not enough credits");
	a.credits -= amount;
	a.deposit += amount;
	return true;
}

bool withdrawCredits(World& w, int agent, int amount, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (!atExchange(w, a, why)) return false;
	if (amount <= 0 || a.deposit <= 0) return fail(why, "nothing on deposit");
	amount = std::min(amount, a.deposit);
	a.deposit -= amount;
	a.credits += amount;
	return true;
}

bool borrow(World& w, int agent, int amount, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (!atExchange(w, a, why)) return false;
	if (overdue(w, a)) return fail(why, "your loan is overdue: repay it first");
	if (amount <= 0) return fail(why, "nothing to borrow");
	if (amount > loanRoom(w, a)) return fail(why, "over your credit limit");
	if (a.debt == 0) a.debtDue = w.cycle + kLoanTerm;
	a.debt += amount;
	a.credits += amount;
	return true;
}

bool repay(World& w, int agent, int amount, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (!atExchange(w, a, why)) return false;
	if (a.debt <= 0) return fail(why, "no loan to repay");
	amount = std::min({ amount, a.debt, a.credits });
	if (amount <= 0) return fail(why, "not enough credits");
	a.credits -= amount;
	a.debt -= amount;
	if (a.debt == 0) {
		a.debtDue = -1;
		if (a.kind == AgentKind::Player) w.say(NewsKind::Player, "Your loan is paid off. The exchanges think well of you.");
	}
	return true;
}

bool buyToken(World& w, int agent, Token t, int qty, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (!atExchange(w, a, why)) return false;
	if (qty <= 0) return fail(why, "nothing to buy");
	const int cost = tokenBuyCost(w, a, t, qty);
	if (cost > a.credits) return fail(why, "not enough credits");
	a.credits -= cost;
	a.tokens[size_t(t)] += qty;
	a.tokenCost[size_t(t)] += cost;
	return true;
}

bool sellToken(World& w, int agent, Token t, int qty, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (!atExchange(w, a, why)) return false;
	int& held = a.tokens[size_t(t)];
	if (qty <= 0 || held <= 0) return fail(why, "none held");
	qty = std::min(qty, held);
	const int value = tokenSellValue(w, a, t, qty);
	// the cost basis goes down in proportion
	const int basis = int(std::lround(double(a.tokenCost[size_t(t)]) * double(qty) / double(held)));
	a.tokenCost[size_t(t)] -= basis;
	held -= qty;
	if (held == 0) a.tokenCost[size_t(t)] = 0;
	a.credits += value;
	return true;
}

void detail::initFinance(World& w)
{
	const float q = fallen(w);
	w.tokenPrice = { 100.f * (1.f - 1.3f * q), 20.f, 30.f + 260.f * q };
	w.tokenHistory.assign(1, w.tokenPrice);
}

void detail::updateFinance(World& w)
{
	for (Agent& a : w.agents) {
		if (!a.alive) continue;
		if (a.deposit > 0) a.deposit += int(std::lround(float(a.deposit) * kDepositRate));
		if (a.debt > 0) {
			a.debt += std::max(1, int(std::lround(float(a.debt) * loanRate(w, a))));
			// the due cycle ends: from the next one the loan is overdue
			if (a.kind == AgentKind::Player && w.cycle == a.debtDue)
				w.say(NewsKind::Player, "Your loan is overdue: " + std::to_string(a.debt) + " credits at " + percent(2.f * loanRate(w, a)) +
					" a cycle, and every server you dock at collects what it can.");
		}
	}

	// prices, on random numbers of their own
	Rng r(w.seed * 0xD1B54A32D192ED03ull ^ (uint64_t(w.cycle) * 0x9E3779B97F4A7C15ull) ^ 0x7F4A7C159E3779B9ull);
	r.next();
	const float q = fallen(w);
	auto toward = [&](float& p, float target, float pull, float noise) {
		p += (target - p) * pull;
		p *= 1.f + r.range(-noise, noise);
	};
	float& mesh = w.tokenPrice[size_t(Token::MeshBond)];
	const float meshBefore = mesh;
	toward(mesh, std::max(15.f, 100.f * (1.f - 1.3f * q) + 5.f * float(std::min(w.subnetsLiberated, 10))), 0.15f, 0.025f);
	mesh = std::max(5.f, mesh);
	toward(w.tokenPrice[size_t(Token::QFutures)], 30.f + 260.f * q, 0.2f, 0.03f);
	float& hype = w.tokenPrice[size_t(Token::HypeCoin)];
	toward(hype, 20.f, 0.02f, 0.12f);
	const float roll = r.uniform();
	if (roll < 0.05f) {
		const float k = r.range(1.5f, 2.f);
		hype *= k;
		w.say(NewsKind::Market, "HypeCoin pumps " + percent(k - 1.f) + " on a rumour that Warden Prime holds a wallet.");
	} else if (roll < 0.10f) {
		const float k = r.range(0.4f, 0.6f);
		hype *= k;
		w.say(NewsKind::Market, "HypeCoin dumps " + percent(1.f - k) + ": its founders' wallets move to a darknet relay.");
	}
	hype = std::clamp(hype, 1.f, 400.f);
	if (std::fabs(mesh / meshBefore - 1.f) > 0.08f)
		w.say(NewsKind::Market, std::string("MeshBond ") + (mesh > meshBefore ? "rallies " : "slides ") + percent(mesh / meshBefore - 1.f) +
			(mesh > meshBefore ? " as the front holds." : " as the quarantine line moves."));
	w.tokenHistory.push_back(w.tokenPrice);
	if (int(w.tokenHistory.size()) > kTokenHistory) w.tokenHistory.erase(w.tokenHistory.begin());
}

void detail::collectDebt(World& w, Agent& a)
{
	if (!overdue(w, a) || a.credits <= 0) return;
	const int take = std::min(a.credits, a.debt);
	a.credits -= take;
	a.debt -= take;
	if (a.debt == 0) a.debtDue = -1;
	if (a.kind == AgentKind::Player)
		w.say(NewsKind::Player, w.servers[size_t(a.docked)].name + " collects " + std::to_string(take) + " credits toward your overdue loan" +
			(a.debt > 0 ? ": " + std::to_string(a.debt) + " still owed." : ". Paid off."));
}

} // namespace cr
