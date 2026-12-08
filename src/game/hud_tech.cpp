// Tech tiers and hub development in the HUD: tier badges, the project line
// under a hub in the subnet panel, the price card from the player's price
// log, and the makes/wants rows of the map's hover card.

#include "game/hud.h"
#include "game/hud_icons.h"
#include "game/hud_style.h"

#include "sim/tech.h"

#include <algorithm>
#include <cstdio>

namespace cr {

namespace {

const glm::vec4 kMakes{ 0.4f, 1.f, 0.55f, 1.f };	///< cheap here: the market makes it
const glm::vec4 kWants{ 1.f, 0.7f, 0.3f, 1.f };		///< pays well here: the market wants it

glm::vec4 tierColor(int tier)
{
	switch (tier) {
	case 1: return { 0.62f, 0.7f, 0.76f, 1.f };
	case 3: return { 0.78f, 0.55f, 1.f, 1.f };
	default: return { 0.35f, 0.8f, 1.f, 1.f };
	}
}

void arrow(fx::Painter& p, glm::vec2 c, float s, bool up, const glm::vec4& col)
{
	if (up) p.triangle({ c.x, c.y - s }, { c.x + s, c.y + s * 0.7f }, { c.x - s, c.y + s * 0.7f }, col);
	else p.triangle({ c.x - s, c.y - s * 0.7f }, { c.x + s, c.y - s * 0.7f }, { c.x, c.y + s }, col);
}

} // namespace

float Hud::tierBadge(fx::Painter& p, float x, float y, int tier)
{
	const std::string t = "T" + std::to_string(tier);
	const float w = p.textWidth(t, true) + 10.f;
	const glm::vec4 c = tierColor(tier);
	p.roundRect({ x, y, x + w, y + 16.f }, glm::vec4(glm::vec3(c) * 0.18f, 0.95f), 3.f, ui::withAlpha(c, 0.8f), 1.f);
	p.text({ x, y, x + w, y + 16.f }, t, c, fx::Align::Center, true);
	return x + w;
}

float Hud::trendRow(fx::Painter& p, float x, float y, const Server& s, float tile)
{
	// what the market makes (cheap to buy), then what it wants (sells well)
	for (int dir : { 1, -1 }) {
		bool any = false;
		for (int g = 0; g < kGoods; ++g) {
			if (marketTrend(s, Good(g)) != dir) continue;
			if (!any) {
				arrow(p, { x + 5.f, y + tile * 0.5f }, 4.f, dir > 0, dir > 0 ? kMakes : kWants);
				x += 12.f;
				any = true;
			}
			drawGood(p, Good(g), { x + tile * 0.5f, y + tile * 0.5f }, tile);
			if (projectNeeds(s, Good(g))) p.rect({ x, y + tile + 1.f, x + tile, y + tile + 2.5f }, kWants);
			x += tile + 2.f;
		}
		if (any) x += 8.f;
	}
	return x;
}

float Hud::hubDevLine(fx::Painter& p, const fx::Box& r, const Server& s)
{
	if (s.project < 0) return r.y0;
	const ProjectSpec& pr = projectSpec(s.project);
	const float frac = std::clamp(float(s.progress) / float(pr.goal), 0.f, 1.f);
	char buf[96];
	std::snprintf(buf, sizeof buf, "%s %d%%", pr.name, int(frac * 100.f));
	const glm::vec4 c = s.starved >= kStarveCycles / 2 ? ui::warn : ui::dim;
	p.text({ r.x0, r.y0, r.x1 - 50.f, r.y0 + 16.f }, buf, c, fx::Align::Left, true);
	float x = r.x1 - 44.f;
	for (Good g : pr.needs) {
		drawGood(p, g, { x + 9.f, r.y0 + 8.f }, 16.f);
		x += 22.f;
	}
	bar(p, { r.x0, r.y0 + 17.f, r.x1 - 50.f, r.y0 + 19.f }, frac, pr.tierChange > 0 ? tierColor(s.tech + 1) : ui::cyan);
	std::string t = std::string(pr.blurb) + " Needs " + goodName(pr.needs[0]) + " and " + goodName(pr.needs[1]) + ".";
	if (s.starved >= kStarveCycles / 2) t += " Going short.";
	tip({ r.x0, r.y0, r.x1, r.y0 + 20.f }, t);
	return r.y0 + 22.f;
}

std::string Hud::buildersLine(int server, size_t most) const
{
	const std::vector<Feeder> list = builders(m_w, server);
	const int whole = buildBase(m_w, server);
	std::string out;
	for (size_t k = 0; k < list.size() && k < most; ++k) {
		const Agent& a = m_w.agents[size_t(list[k].agent)];
		if (k > 0) out += ", ";
		out += (a.kind == AgentKind::Player ? std::string("you") : a.name) + " " + std::to_string(list[k].units * 100 / whole) + "%";
	}
	if (list.size() > most) out += " and " + std::to_string(list.size() - most) + " more";
	return out;
}

void Hud::priceCard(fx::Painter& p, const fx::Box& area)
{
	const int sv = m_priceServer;
	m_priceServer = -1;
	if (sv < 0 || sv >= int(m_w.servers.size())) return;
	const Server& s = m_w.servers[size_t(sv)];
	const Agent& me = m_w.me();
	const bool live = !me.travelling() && me.subnet == s.subnet;
	const int age = pricesAge(m_w, sv);

	std::vector<int> goods;
	for (int g = 0; g < kGoods; ++g)
		if (s.equilibrium[size_t(g)] > 0) goods.push_back(g);
	const float rowH = 20.f;
	const float w = 300.f;
	const bool dev = s.project >= 0;
	const std::string who = dev ? buildersLine(sv) : std::string();
	const float h = 60.f + (dev ? 44.f : 0.f) + (who.empty() ? 0.f : 18.f) + (age < 0 && !live ? 20.f : 18.f + rowH * float(goods.size()));
	fx::Box b{ m_priceAt.x, m_priceAt.y, m_priceAt.x + w, m_priceAt.y + h };
	if (b.y1 > area.y1 - 8.f) { b.y0 -= b.y1 - (area.y1 - 8.f); b.y1 = area.y1 - 8.f; }
	p.roundRect(b, ui::withAlpha(ui::panel, 0.97f), 2.f, ui::plate, 1.f);
	p.rect({ b.x0, b.y0, b.x0 + 2.f, b.y1 }, tierColor(s.tech));
	const fx::Box in{ b.x0 + 12.f, b.y0 + 8.f, b.x1 - 12.f, b.y1 - 8.f };
	float y = in.y0;
	p.text(row(in, y, 18.f), s.name, ui::text);
	tierBadge(p, in.x1 - 26.f, y + 1.f, s.tech);
	y += 20.f;
	const std::string kind = s.kind == ServerKind::Hub ? std::string("Tier ") + std::to_string(s.tech) + " " + tierTitle(s.tech)
		: std::string("Darknet relay, tier ") + std::to_string(s.tech) + " stock";
	p.text(row(in, y, 16.f), kind, tierColor(s.tech), fx::Align::Left, true);
	y += 22.f;
	if (dev) {
		const ProjectSpec& pr = projectSpec(s.project);
		const int pct = std::clamp(s.progress * 100 / std::max(1, pr.goal), 0, 100);
		p.text(row(in, y, 16.f), std::string("Building ") + pr.name + ": " + std::to_string(pct) + "%", ui::text, fx::Align::Left, true);
		y += 18.f;
		if (!who.empty()) {
			p.text(row(in, y, 16.f), "Supplied by " + who, ui::dim, fx::Align::Left, true);
			y += 18.f;
		}
		p.text(row(in, y, 16.f), pr.tierChange > 0 ? "Done, it grows a tier." : std::string("Done, more ") + goodName(pr.boost) + ".", ui::dim,
			fx::Align::Left, true);
		y += 26.f;
	}
	if (age < 0 && !live) {
		p.text(row(in, y, 16.f), "No prices yet: fly here to read its market.", ui::dim, fx::Align::Left, true);
		return;
	}
	const float cBuy = in.x1 - 96.f, cSell = in.x1 - 48.f;
	p.text({ in.x0, y, cBuy, y + 14.f }, live ? "Prices now" : age == 0 ? "Prices this cycle" :
		"Prices " + std::to_string(age) + (age == 1 ? " cycle ago" : " cycles ago"), live || age < 5 ? ui::label : ui::warn,
		fx::Align::Left, true);
	p.text({ cBuy, y, cSell, y + 14.f }, "Buy", ui::label, fx::Align::Right, true);
	p.text({ cSell, y, in.x1, y + 14.f }, "Sell", ui::label, fx::Align::Right, true);
	y += 18.f;
	for (int g : goods) {
		const Good good = Good(g);
		drawGood(p, good, { in.x0 + 8.f, y + rowH * 0.5f }, 16.f);
		const int trend = marketTrend(s, good);
		if (trend != 0) arrow(p, { in.x0 + 24.f, y + rowH * 0.5f }, 3.5f, trend > 0, trend > 0 ? kMakes : kWants);
		p.text({ in.x0 + 32.f, y, cBuy - 8.f, y + rowH }, goodName(good), projectNeeds(s, good) ? kWants : ui::text, fx::Align::Left, true);
		const int buy = live ? buyPrice(s, good) : s.seenBuy[size_t(g)];
		const int sell = live ? sellPrice(s, good) : s.seenSell[size_t(g)];
		p.text({ cBuy, y, cSell, y + rowH }, buy > 0 ? std::to_string(buy) : std::string("-"), buy > 0 ? ui::text : ui::dim,
			fx::Align::Right, true);
		p.text({ cSell, y, in.x1, y + rowH }, sell > 0 ? std::to_string(sell) : std::string("-"), sell > 0 ? ui::text : ui::dim,
			fx::Align::Right, true);
		y += rowH;
	}
}

} // namespace cr
