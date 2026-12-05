// The Crypto-Exchange: the Bank tab (deposit and loan) and the Tokens tab.

#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/finance.h"
#include "sim/skills.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cr {

namespace {

const glm::vec4 kTokenColor[kTokens] = { { 0.4f, 1.f, 0.55f, 1.f }, { 1.f, 0.45f, 0.85f, 1.f }, { 1.f, 0.35f, 0.35f, 1.f } };

std::string credits(int v) { return thousands(v) + " cr"; }

} // namespace

void Hud::bankTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	std::string why;
	char buf[200];
	auto act = [&](bool ok) {
		if (!ok) toast(why, true);
	};
	// a row of amount buttons
	auto amounts = [&](float yy, const char* verb, int most, auto&& order) {
		float x = in.x0;
		const int steps[] = { 500, 2000 };
		for (int s : steps) {
			const std::string label = std::string(verb) + " " + thousands(s);
			const float w = p.textWidth(label) + 16.f;
			if (button(p, { x, yy, x + w, yy + 22.f }, label, !busy && most >= s)) act(order(s));
			x += w + 6.f;
		}
		const std::string all = std::string(verb) + " all";
		if (button(p, { x, yy, x + p.textWidth(all) + 16.f, yy + 22.f }, all, !busy && most > 0)) act(order(most));
	};

	y = section(p, in, y, "Deposit", "0.5% a cycle, safe when your rig crashes");
	p.text(row(in, y, 22.f), credits(me.deposit), me.deposit > 0 ? ui::warn : ui::dim);
	std::snprintf(buf, sizeof buf, "+%d cr next cycle", int(std::lround(float(me.deposit) * kDepositRate)));
	p.text(row(in, y, 22.f), buf, ui::dim, fx::Align::Right, true);
	y += 26.f;
	amounts(y, "Deposit", me.credits, [&](int n) { return depositCredits(m_w, m_w.player, n, &why); });
	y += 28.f;
	amounts(y, "Withdraw", me.deposit, [&](int n) { return withdrawCredits(m_w, m_w.player, n, &why); });
	y += 38.f;

	const bool late = overdue(m_w, me);
	std::snprintf(buf, sizeof buf, "%.1f%% a cycle, due %d cycles after you borrow", loanRate(m_w, me) * 100.f / (late ? 2.f : 1.f), kLoanTerm);
	y = section(p, in, y, "Loan", buf);
	p.text(row(in, y, 22.f), me.debt > 0 ? credits(me.debt) + " owed" : "No loan", me.debt > 0 ? (late ? ui::bad : ui::warn) : ui::dim);
	if (me.debt > 0) {
		if (late) std::snprintf(buf, sizeof buf, "overdue since cycle %d: %.1f%% a cycle", me.debtDue + 1, loanRate(m_w, me) * 100.f);
		else std::snprintf(buf, sizeof buf, "due at cycle %d, in %d", me.debtDue, me.debtDue - m_w.cycle);
		p.text(row(in, y, 22.f), buf, late ? ui::bad : ui::dim, fx::Align::Right, true);
	}
	y += 22.f;
	std::snprintf(buf, sizeof buf, "Credit limit %s at level %d; %s left to borrow", credits(creditLimit(me)).c_str(), level(me),
		credits(loanRoom(m_w, me)).c_str());
	p.text(row(in, y, 16.f), buf, ui::dim, fx::Align::Left, true);
	y += 22.f;
	amounts(y, "Borrow", loanRoom(m_w, me), [&](int n) { return borrow(m_w, m_w.player, n, &why); });
	y += 28.f;
	amounts(y, "Repay", std::min(me.debt, me.credits), [&](int n) { return repay(m_w, m_w.player, n, &why); });
	y += 30.f;
	if (late) {
		p.text(row(in, y, 16.f), "Every server you dock at takes what it can toward an overdue loan.", ui::bad, fx::Align::Left, true);
		y += 18.f;
	}
	y += 10.f;

	y = section(p, in, y, "Net worth", "what the score counts");
	auto line = [&](const char* label, int v, glm::vec4 c) {
		p.text(row(in, y, 16.f), label, ui::dim, fx::Align::Left, true);
		p.text(row(in, y, 16.f), (v < 0 ? "-" : "") + credits(std::abs(v)), c, fx::Align::Right, true);
		y += 16.f;
	};
	line("Credits on hand", me.credits, ui::text);
	line("Deposit", me.deposit, ui::text);
	line("Tokens at today's prices", tokenValue(m_w, me), ui::text);
	if (me.debt > 0) line("Loan", -me.debt, ui::bad);
	p.rect({ in.x0, y + 2.f, in.x1, y + 3.f }, ui::withAlpha(ui::plate, 0.6f));
	y += 6.f;
	p.text(row(in, y, 20.f), "Net worth", ui::label);
	p.text(row(in, y, 20.f), credits(netWorth(m_w, me)), ui::warn, fx::Align::Right);
}

void Hud::tokensTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	std::string why;
	char buf[200];
	std::snprintf(buf, sizeof buf, "%.1f%% spread a trade", kTokenSpread * 100.f * spreadFactor(me));
	y = section(p, in, y, "Tokens", buf);
	for (int i = 0; i < kTokens; ++i) {
		const Token t = Token(i);
		const glm::vec4 col = kTokenColor[i];
		const float price = m_w.tokenPrice[size_t(i)];
		const float change = tokenChange(m_w, t);
		const fx::Box r = row(in, y, 128.f);
		p.rect({ r.x0, r.y0 + 2.f, r.x0 + 3.f, r.y1 - 8.f }, col);
		const fx::Box c{ r.x0 + 10.f, r.y0, r.x1, r.y1 };
		p.text({ c.x0, c.y0, c.x1, c.y0 + 20.f }, tokenName(t), ui::text);
		std::snprintf(buf, sizeof buf, "%.2f cr", price);
		p.text({ c.x0, c.y0, c.x1 - 70.f, c.y0 + 20.f }, buf, ui::warn, fx::Align::Right);
		std::snprintf(buf, sizeof buf, "%s%.1f%%", change >= 0.f ? "+" : "-", std::fabs(change) * 100.f);
		p.text({ c.x1 - 64.f, c.y0, c.x1, c.y0 + 20.f }, buf, change >= 0.f ? ui::good : ui::bad, fx::Align::Right, true);
		p.text({ c.x0, c.y0 + 20.f, c.x1, c.y0 + 35.f }, tokenBlurb(t), ui::dim, fx::Align::Left, true);

		// the price over the last cycles
		const fx::Box chart{ c.x0, c.y0 + 40.f, c.x1 - 200.f, c.y0 + 100.f };
		p.rect(chart, glm::vec4(0.02f, 0.05f, 0.08f, 0.8f));
		const auto& h = m_w.tokenHistory;
		if (h.size() >= 2) {
			float lo = 1e9f, hi = -1e9f;
			for (const auto& e : h) {
				lo = std::min(lo, e[size_t(i)]);
				hi = std::max(hi, e[size_t(i)]);
			}
			if (hi - lo < 1e-3f) hi = lo + 1.f;
			std::vector<glm::vec2> pts;
			for (size_t k = 0; k < h.size(); ++k) {
				const float fx = float(k) / float(kTokenHistory - 1);
				const float fy = (h[k][size_t(i)] - lo) / (hi - lo);
				pts.push_back({ chart.x0 + 4.f + fx * (chart.w() - 8.f), chart.y1 - 4.f - fy * (chart.h() - 8.f) });
			}
			p.polyline(pts, col, 1.5f);
			p.circle(pts.back(), 2.5f, col);
			std::snprintf(buf, sizeof buf, "%.0f", hi);
			p.text({ chart.x0 + 4.f, chart.y0, chart.x1 - 4.f, chart.y0 + 13.f }, buf, ui::dim, fx::Align::Right, true);
			std::snprintf(buf, sizeof buf, "%.0f", lo);
			p.text({ chart.x0 + 4.f, chart.y1 - 14.f, chart.x1 - 4.f, chart.y1 }, buf, ui::dim, fx::Align::Right, true);
		}

		// holdings and trades, beside the chart
		const fx::Box side{ chart.x1 + 10.f, chart.y0, c.x1, chart.y1 };
		const int held = me.tokens[size_t(i)];
		const int value = tokenSellValue(m_w, me, t, held);
		const int gain = value - me.tokenCost[size_t(i)];
		if (held) std::snprintf(buf, sizeof buf, "Held %d, worth %s", held, credits(value).c_str());
		else std::snprintf(buf, sizeof buf, "None held");
		p.text({ side.x0, side.y0, side.x1, side.y0 + 15.f }, buf, held ? ui::text : ui::dim, fx::Align::Left, true);
		if (held) {
			std::snprintf(buf, sizeof buf, "%s%s on what you paid", gain >= 0 ? "+" : "-", credits(std::abs(gain)).c_str());
			p.text({ side.x0, side.y0 + 14.f, side.x1, side.y0 + 29.f }, buf, gain >= 0 ? ui::good : ui::bad, fx::Align::Left, true);
		}
		float x = side.x0;
		auto trade = [&](const std::string& label, bool ok, auto&& order) {
			const float w = p.textWidth(label) + 12.f;
			if (button(p, { x, side.y1 - 18.f, x + w, side.y1 + 2.f }, label, !busy && ok) && !order()) toast(why, true);
			x += w + 4.f;
		};
		trade("+1", me.credits >= tokenBuyCost(m_w, me, t, 1), [&] { return buyToken(m_w, m_w.player, t, 1, &why); });
		trade("+10", me.credits >= tokenBuyCost(m_w, me, t, 10), [&] { return buyToken(m_w, m_w.player, t, 10, &why); });
		trade("-1", held > 0, [&] { return sellToken(m_w, m_w.player, t, 1, &why); });
		trade("Sell all", held > 0, [&] { return sellToken(m_w, m_w.player, t, held, &why); });
		y += 138.f;
	}
}

} // namespace cr
