#include "game/hud.h"

#include <algorithm>
#include <cstdio>

namespace cr {

namespace {

namespace ui {
const glm::vec4 panel{ 0.015f, 0.025f, 0.045f, 0.94f };
const glm::vec4 edge{ 0.1f, 0.75f, 0.9f, 0.55f };
const glm::vec4 head{ 0.05f, 0.14f, 0.2f, 0.95f };
const glm::vec4 text{ 0.82f, 0.93f, 0.97f, 1.f };
const glm::vec4 dim{ 0.45f, 0.6f, 0.68f, 1.f };
const glm::vec4 cyan{ 0.25f, 0.95f, 1.f, 1.f };
const glm::vec4 good{ 0.4f, 1.f, 0.55f, 1.f };
const glm::vec4 warn{ 1.f, 0.75f, 0.25f, 1.f };
const glm::vec4 bad{ 1.f, 0.3f, 0.35f, 1.f };
const glm::vec4 button{ 0.06f, 0.2f, 0.27f, 1.f };
const glm::vec4 buttonHot{ 0.1f, 0.33f, 0.43f, 1.f };
const glm::vec4 accent{ 0.05f, 0.45f, 0.5f, 1.f };
const glm::vec4 accentHot{ 0.08f, 0.62f, 0.68f, 1.f };
} // namespace ui

std::string thousands(int v)
{
	std::string s = std::to_string(std::abs(v));
	for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
	return (v < 0 ? "-" : "") + s;
}

glm::vec4 newsColor(NewsKind k)
{
	switch (k) {
	case NewsKind::War: return ui::bad;
	case NewsKind::Market: return ui::warn;
	case NewsKind::Ranger: return ui::good;
	case NewsKind::Player: return ui::cyan;
	case NewsKind::Info: break;
	}
	return ui::dim;
}

fx::Box row(const fx::Box& b, float y, float h) { return { b.x0, y, b.x1, y + h }; }

} // namespace

fx::Box Hud::mapArea(const fx::Box& area)
{
	return { area.x0 + 334.f, area.y0 + 50.f, area.x1 - 494.f, area.y1 - 204.f };
}

void Hud::toast(const std::string& msg, bool error)
{
	m_toast = msg;
	m_toastError = error;
	m_toastTime = 3.5f;
}

bool Hud::overPanel(glm::vec2 p) const
{
	for (const fx::Box& b : m_lastPanels)
		if (b.contains(p)) return true;
	return false;
}

bool Hud::button(fx::Painter& p, const fx::Box& b, const std::string& label, bool enabled, bool accent)
{
	const bool hot = enabled && b.contains(m_in->mouse);
	const bool held = hot && m_in->down && b.contains(m_in->pressAt);
	glm::vec4 fill = accent ? (hot ? ui::accentHot : ui::accent) : (hot ? ui::buttonHot : ui::button);
	if (!enabled) fill = glm::vec4(0.05f, 0.08f, 0.1f, 1.f);
	if (held) fill *= glm::vec4(0.8f, 0.8f, 0.8f, 1.f);
	p.roundRect(b, fill, 3.f, enabled ? ui::edge : glm::vec4(0.15f, 0.2f, 0.25f, 1.f), 1.f);
	p.text(b, label, enabled ? ui::text : ui::dim, fx::Align::Center, b.h() < 22.f);
	return enabled && m_in->released && b.contains(m_in->mouse) && b.contains(m_in->pressAt);
}

void Hud::panel(fx::Painter& p, const fx::Box& b, const char* title)
{
	m_panels.push_back(b);
	p.roundRect(b, ui::panel, 6.f);
	p.frame(b, ui::edge, 1.f);
	if (title) {
		const fx::Box h{ b.x0 + 1, b.y0 + 1, b.x1 - 1, b.y0 + 24 };
		p.rect(h, ui::head);
		p.text({ h.x0 + 8.f, h.y0, h.x1 - 8.f, h.y1 }, title, ui::cyan, fx::Align::Left, true);
	}
}

void Hud::draw(fx::Painter& p, const fx::Box& area, const UiInput& in)
{
	m_in = &in;
	m_panels.clear();
	if (battle) {
		drawBattle(p, area);
		m_lastPanels = m_panels;
		return;
	}
	if (selected < 0) selected = m_w.me().travelling() ? m_w.me().destination : m_w.me().subnet;

	labels(p, area);
	topBar(p, area);

	const float top = area.y0 + 52.f;
	const float feedH = 178.f;
	const float bottom = area.y1 - feedH - 22.f;
	subnetPanel(p, { area.x0 + 12.f, top, area.x0 + 322.f, bottom });
	if (m_w.me().docked >= 0)
		marketPanel(p, { area.x1 - 484.f, top, area.x1 - 12.f, std::min(bottom, top + 330.f) });
	else
		leaderPanel(p, { area.x1 - 292.f, top, area.x1 - 12.f, std::min(bottom, top + 300.f) });
	feedPanel(p, { area.x0 + 12.f, area.y1 - feedH - 12.f, area.x1 - 262.f, area.y1 - 12.f });
	turnPanel(p, { area.x1 - 250.f, area.y1 - feedH - 12.f, area.x1 - 12.f, area.y1 - 12.f });

	m_lastPanels = m_panels;
}

void Hud::labels(fx::Painter& p, const fx::Box& area)
{
	for (int i = 0; i < int(m_w.subnets.size()); ++i) {
		const Subnet& s = m_w.subnets[size_t(i)];
		glm::vec2 at;
		if (!m_map.project(m_map.subnetPos(m_w, i) + glm::vec3(0.f, 0.f, 0.75f), area, at)) continue;
		const glm::vec4 c = s.deep || s.quarantined ? ui::bad : (i == selected ? glm::vec4(1.f, 1.f, 0.7f, 1.f) : ui::text);
		p.text({ at.x - 80.f, at.y, at.x + 80.f, at.y + 16.f }, s.name, c, fx::Align::Center, true, true);
		const int swarms = m_w.countIn(i, AgentKind::Purger);
		if (swarms > 0 && !s.deep) {
			char buf[32];
			std::snprintf(buf, sizeof buf, "%d swarm%s", swarms, swarms > 1 ? "s" : "");
			p.text({ at.x - 80.f, at.y + 14.f, at.x + 80.f, at.y + 30.f }, buf, ui::bad, fx::Align::Center, true, true);
		} else if (s.infection > 0.f && !s.deep) {
			char buf[32];
			std::snprintf(buf, sizeof buf, "%s %d%%", s.quarantined ? "quarantined" : "infected", int(s.infection * 100.f + 0.5f));
			p.text({ at.x - 80.f, at.y + 14.f, at.x + 80.f, at.y + 30.f }, buf, ui::warn, fx::Align::Center, true, true);
		}
	}
}

void Hud::topBar(fx::Painter& p, const fx::Box& area)
{
	const fx::Box bar{ area.x0, area.y0, area.x1, area.y0 + 40.f };
	m_panels.push_back(bar);
	p.rect(bar, glm::vec4(0.01f, 0.02f, 0.04f, 0.92f));
	p.rect({ bar.x0, bar.y1 - 1.f, bar.x1, bar.y1 }, ui::edge);
	const Agent& me = m_w.me();
	float x = bar.x0 + 16.f;
	auto item = [&](const std::string& label, const std::string& value, glm::vec4 c) {
		p.text({ x, bar.y0 + 4.f, x + 200.f, bar.y0 + 18.f }, label, ui::dim, fx::Align::Left, true);
		p.text({ x, bar.y0 + 17.f, x + 200.f, bar.y1 - 3.f }, value, c);
		x += std::max(p.textWidth(value), p.textWidth(label, true)) + 28.f;
	};
	p.text({ x, bar.y0, x + 200.f, bar.y1 }, "CYBER RANGERS", ui::cyan);
	x += p.textWidth("CYBER RANGERS") + 32.f;
	item("CYCLE", std::to_string(m_w.cycle), ui::text);
	item("NET CREDITS", thousands(me.credits), ui::warn);
	const float hp = float(me.hull) / float(me.maxHull);
	item("HULL", std::to_string(me.hull) + " / " + std::to_string(me.maxHull), hp > 0.6f ? ui::good : hp > 0.3f ? ui::warn : ui::bad);
	item("HOLD", std::to_string(me.cargoUsed()) + " / " + std::to_string(me.capacity), ui::text);
	const std::vector<int> board = leaderboard(m_w);
	const int rank = int(std::find(board.begin(), board.end(), m_w.player) - board.begin()) + 1;
	item("RANK", "#" + std::to_string(rank) + " of " + std::to_string(board.size()), ui::text);
	item("SCORE", thousands(score(m_w)), ui::cyan);

	std::string status;
	if (battle)
		status = "Battle at " + m_w.subnets[size_t(battle->subnet)].name;
	else if (me.downTurns > 0) status = "Rebooting: " + std::to_string(me.downTurns) + " cycle(s)";
	else if (me.travelling())
		status = "In transit to " + m_w.subnets[size_t(me.destination)].name + ", " + std::to_string(me.travelLeft) + " cycle(s)";
	else if (me.docked >= 0) status = "Docked at " + m_w.servers[size_t(me.docked)].name;
	else status = "Holding at " + m_w.subnets[size_t(me.subnet)].name;
	if (m_toastTime > 0.f) {
		p.text({ x, bar.y0, bar.x1 - 16.f, bar.y1 }, m_toast, m_toastError ? ui::bad : ui::cyan, fx::Align::Right);
	} else {
		p.text({ x, bar.y0, bar.x1 - 16.f, bar.y1 }, status, ui::dim, fx::Align::Right);
	}
}

void Hud::subnetPanel(fx::Painter& p, const fx::Box& b)
{
	if (selected < 0 || selected >= int(m_w.subnets.size())) return;
	const Subnet& s = m_w.subnets[size_t(selected)];
	const Agent& me = m_w.me();
	panel(p, b, "SUBNET");
	float y = b.y0 + 30.f;
	const fx::Box in = b.inset(10.f);
	p.text(row(in, y, 22.f), s.name, s.deep ? ui::bad : glm::vec4(1.f));
	y += 22.f;
	p.text(row(in, y, 16.f), s.deep ? "Purger territory" : factionName(s.owner), s.deep ? ui::bad : factionColor(s.owner), fx::Align::Left, true);
	y += 22.f;

	// infection bar
	if (!s.deep) {
		p.text(row(in, y, 16.f), s.quarantined ? "QUARANTINED" : s.infection > 0.f ? "Infection" : "Clean",
			s.quarantined ? ui::bad : s.infection > 0.f ? ui::warn : ui::good, fx::Align::Left, true);
		const fx::Box bar{ in.x0 + 100.f, y + 4.f, in.x1, y + 12.f };
		p.roundRect(bar, glm::vec4(0.1f, 0.12f, 0.15f, 1.f), 3.f);
		if (s.infection > 0.f)
			p.roundRect({ bar.x0, bar.y0, bar.x0 + bar.w() * s.infection, bar.y1 }, s.quarantined ? ui::bad : ui::warn, 3.f);
		y += 22.f;
	}
	char buf[160];
	std::snprintf(buf, sizeof buf, "Security daemons %d    Rangers %d", s.fleet, m_w.countIn(selected, AgentKind::Ranger));
	p.text(row(in, y, 16.f), buf, ui::dim, fx::Align::Left, true);
	y += 16.f;
	std::snprintf(buf, sizeof buf, "Purger swarms %d    Black-hats %d", m_w.countIn(selected, AgentKind::Purger),
		m_w.countIn(selected, AgentKind::Pirate));
	p.text(row(in, y, 16.f), buf, m_w.countIn(selected, AgentKind::Purger) ? ui::bad : ui::dim, fx::Align::Left, true);
	y += 26.f;

	// where the player can go
	const bool here = !me.travelling() && me.subnet == selected;
	if (!here) {
		if (me.travelling()) {
			p.text(row(in, y, 18.f), "Rig in transit", ui::dim, fx::Align::Left, true);
		} else if (m_w.linked(me.subnet, selected)) {
			const int turns = jumpTurns(m_w, me.subnet, selected);
			const std::string label = "JUMP HERE  (" + std::to_string(turns) + (turns == 1 ? " cycle)" : " cycles)");
			if (button(p, row(in, y, 28.f), label, !busy && me.downTurns == 0, true) && onJump) onJump(selected);
			y += 6.f;
		} else {
			p.text(row(in, y, 18.f), "No direct jump link from " + m_w.subnets[size_t(me.subnet)].name, ui::dim, fx::Align::Left, true);
		}
		y += 30.f;
	}

	// servers
	if (!s.servers.empty()) {
		p.text(row(in, y, 16.f), "SERVERS", ui::cyan, fx::Align::Left, true);
		y += 20.f;
		for (int sv : s.servers) {
			if (y + 26.f > in.y1) break;
			const Server& server = m_w.servers[size_t(sv)];
			const fx::Box r = row(in, y, 28.f);
			p.text({ r.x0, r.y0, r.x1 - 70.f, r.y0 + 14.f }, server.name, ui::text, fx::Align::Left, true);
			p.text({ r.x0, r.y0 + 14.f, r.x1 - 70.f, r.y1 }, server.trades ? "market" : "services come in milestone 3", ui::dim, fx::Align::Left, true);
			if (here && server.trades) {
				if (me.docked == sv) {
					if (button(p, { r.x1 - 64.f, r.y0, r.x1, r.y1 }, "Undock", !busy)) orderUndock(m_w, m_w.player);
				} else {
					std::string why;
					if (button(p, { r.x1 - 64.f, r.y0, r.x1, r.y1 }, "Dock", !busy && !s.quarantined) && !orderDock(m_w, m_w.player, sv, &why))
						toast(why, true);
				}
			}
			y += 34.f;
		}
	} else if (s.deep) {
		p.text(row(in, y, 16.f), "No servers answer. Something vast answers instead.", ui::bad, fx::Align::Left, true);
		y += 20.f;
	}

	// who is here
	y += 6.f;
	if (y + 40.f < in.y1) {
		p.text(row(in, y, 16.f), "ON SCANNER", ui::cyan, fx::Align::Left, true);
		y += 18.f;
		for (int id : m_w.agentsIn(selected)) {
			if (y + 16.f > in.y1) break;
			const Agent& a = m_w.agents[size_t(id)];
			glm::vec4 c = a.kind == AgentKind::Purger ? ui::bad : a.kind == AgentKind::Pirate ? ui::warn : a.kind == AgentKind::Player ? ui::cyan : ui::good;
			std::string what = a.kind == AgentKind::Player ? "your rig" : a.kind == AgentKind::Ranger ? "Ranger" : a.kind == AgentKind::Pirate ? "black-hat" : "Purger";
			std::snprintf(buf, sizeof buf, "%s  (%s, hull %d)", a.name.c_str(), what.c_str(), std::max(0, a.hull));
			p.text(row(in, y, 16.f), buf, c, fx::Align::Left, true);
			y += 16.f;
		}
	}
}

void Hud::marketPanel(fx::Painter& p, const fx::Box& b)
{
	Agent& me = m_w.me();
	Server& s = m_w.servers[size_t(me.docked)];
	panel(p, b, ("MARKET  " + s.name).c_str());
	const fx::Box in = b.inset(10.f);
	float y = b.y0 + 32.f;
	const float cName = in.x0, cStock = in.x0 + 150.f, cBuy = in.x0 + 198.f, cSell = in.x0 + 240.f, cHold = in.x0 + 282.f,
				cBtn = in.x0 + 316.f;
	auto header = [&](float x, const char* t) { p.text({ x, y, x + 60.f, y + 14.f }, t, ui::dim, fx::Align::Left, true); };
	header(cName, "GOOD");
	header(cStock, "STOCK");
	header(cBuy, "BUY");
	header(cSell, "SELL");
	header(cHold, "HOLD");
	y += 18.f;
	std::string why;
	for (int gi = 0; gi < kGoods; ++gi) {
		const Good g = Good(gi);
		if (!s.trades || marketPrice(s, g) <= 0) continue;
		const fx::Box r{ in.x0, y, in.x1, y + 22.f };
		if (r.contains(m_in->mouse)) p.rect(r, glm::vec4(0.1f, 0.25f, 0.3f, 0.35f));
		p.text({ cName, y, cStock - 4.f, y + 22.f }, goodName(g), goodContraband(g) ? ui::warn : ui::text, fx::Align::Left, true);
		p.text({ cStock, y, cBuy - 4.f, y + 22.f }, std::to_string(s.stock[size_t(gi)]), ui::dim, fx::Align::Left, true);
		p.text({ cBuy, y, cSell - 4.f, y + 22.f }, std::to_string(buyPrice(s, g)), ui::text, fx::Align::Left, true);
		p.text({ cSell, y, cHold - 4.f, y + 22.f }, std::to_string(sellPrice(s, g)), ui::text, fx::Align::Left, true);
		p.text({ cHold, y, cBtn - 4.f, y + 22.f }, std::to_string(me.cargo[size_t(gi)]), me.cargo[size_t(gi)] ? ui::cyan : ui::dim,
			fx::Align::Left, true);
		const float bw = 30.f;
		if (button(p, { cBtn, y + 2.f, cBtn + bw, y + 20.f }, "+1", !busy) && !buy(m_w, m_w.player, g, 1, &why)) toast(why, true);
		if (button(p, { cBtn + bw + 3.f, y + 2.f, cBtn + 2.f * bw + 3.f, y + 20.f }, "+10", !busy) && !buy(m_w, m_w.player, g, 10, &why))
			toast(why, true);
		if (button(p, { cBtn + 2.f * (bw + 3.f), y + 2.f, cBtn + 3.f * bw + 6.f, y + 20.f }, "-1", !busy && me.cargo[size_t(gi)] > 0))
			sell(m_w, m_w.player, g, 1);
		if (button(p, { cBtn + 3.f * (bw + 3.f), y + 2.f, in.x1, y + 20.f }, "all", !busy && me.cargo[size_t(gi)] > 0))
			sell(m_w, m_w.player, g, me.cargo[size_t(gi)]);
		y += 24.f;
	}
	y += 8.f;
	const int cost = patchCost(me);
	const std::string label = cost > 0 ? "PATCH RIG  (" + thousands(cost) + " cr)" : "Rig intact";
	if (button(p, { in.x0, y, in.x0 + 200.f, y + 26.f }, label, !busy && cost > 0) && !patch(m_w, m_w.player, &why)) toast(why, true);
	if (button(p, { in.x1 - 100.f, y, in.x1, y + 26.f }, "Undock", !busy)) orderUndock(m_w, m_w.player);
	y += 34.f;
	if (me.tradeProfit != 0)
		p.text({ in.x0, y, in.x1, y + 16.f }, "Trade profit so far: " + thousands(me.tradeProfit) + " cr",
			me.tradeProfit > 0 ? ui::good : ui::bad, fx::Align::Left, true);
}

void Hud::leaderPanel(fx::Painter& p, const fx::Box& b)
{
	panel(p, b, "RANGER LEADERBOARD");
	const fx::Box in = b.inset(10.f);
	float y = b.y0 + 32.f;
	int n = 0;
	for (int id : leaderboard(m_w)) {
		if (y + 20.f > in.y1) break;
		const Agent& a = m_w.agents[size_t(id)];
		const glm::vec4 c = a.kind == AgentKind::Player ? ui::cyan : a.downTurns > 0 ? ui::dim : ui::text;
		if (a.kind == AgentKind::Player) p.rect({ in.x0 - 4.f, y, in.x1 + 4.f, y + 20.f }, glm::vec4(0.1f, 0.35f, 0.4f, 0.4f));
		char buf[64];
		std::snprintf(buf, sizeof buf, "%2d", ++n);
		p.text({ in.x0, y, in.x0 + 22.f, y + 20.f }, buf, ui::dim, fx::Align::Right, true);
		p.text({ in.x0 + 30.f, y, in.x1 - 116.f, y + 20.f }, a.name, c, fx::Align::Left, true);
		std::snprintf(buf, sizeof buf, "%d pts", a.rankPoints());
		p.text({ in.x1 - 116.f, y, in.x1 - 50.f, y + 20.f }, buf, c, fx::Align::Right, true);
		std::snprintf(buf, sizeof buf, "%d kill%s", a.kills, a.kills == 1 ? "" : "s");
		p.text({ in.x1 - 48.f, y, in.x1, y + 20.f }, buf, a.kills ? ui::bad : ui::dim, fx::Align::Right, true);
		y += 21.f;
	}
}

void Hud::feedPanel(fx::Painter& p, const fx::Box& b)
{
	panel(p, b, "NETFEED");
	const fx::Box in = b.inset(10.f);
	p.pushClip(in);
	const float lineH = 16.f;
	float y = in.y1 - lineH;
	for (auto it = m_w.news.rbegin(); it != m_w.news.rend() && y >= b.y0 + 26.f; ++it, y -= lineH) {
		char cyc[16];
		std::snprintf(cyc, sizeof cyc, "C%03d", it->cycle);
		p.text({ in.x0, y, in.x0 + 40.f, y + lineH }, cyc, ui::dim, fx::Align::Left, true);
		p.text({ in.x0 + 44.f, y, in.x1, y + lineH }, it->text, newsColor(it->kind), fx::Align::Left, true);
	}
	p.popClip();
}

void Hud::turnPanel(fx::Painter& p, const fx::Box& b)
{
	panel(p, b);
	const fx::Box in = b.inset(12.f);
	const Agent& me = m_w.me();
	float y = in.y0;
	p.text(row(in, y, 16.f), "SWARMS DELETED  " + std::to_string(m_w.swarmsDeleted), ui::dim, fx::Align::Left, true);
	y += 16.f;
	p.text(row(in, y, 16.f), "SUBNETS LIBERATED  " + std::to_string(m_w.subnetsLiberated), ui::dim, fx::Align::Left, true);
	y += 16.f;
	int fallen = 0;
	for (const Subnet& s : m_w.subnets) fallen += s.quarantined && !s.deep;
	p.text(row(in, y, 16.f), "SUBNETS QUARANTINED  " + std::to_string(fallen), fallen ? ui::bad : ui::dim, fx::Align::Left, true);
	y += 16.f;
	p.text(row(in, y, 16.f), "YOUR KILLS  " + std::to_string(me.kills) + "    LIBERATIONS  " + std::to_string(me.liberations), ui::dim,
		fx::Align::Left, true);
	const fx::Box btn{ in.x0, in.y1 - 52.f, in.x1, in.y1 };
	if (button(p, btn, busy ? "..." : "END TURN   [Space]", !busy, true) && onEndTurn) onEndTurn();
}

// ---------------------------------------------------------------------------
// battle
// ---------------------------------------------------------------------------

namespace {

glm::vec4 sideColor(const Combatant& c)
{
	if (c.kind == AgentKind::Player) return ui::cyan;
	switch (c.side) {
	case BattleSide::Coalition: return ui::good;
	case BattleSide::Purger: return ui::bad;
	case BattleSide::Pirate: return ui::warn;
	}
	return ui::text;
}

} // namespace

void Hud::bar(fx::Painter& p, const fx::Box& b, float frac, glm::vec4 color)
{
	p.rect(b, glm::vec4(0.08f, 0.1f, 0.13f, 0.9f));
	frac = std::clamp(frac, 0.f, 1.f);
	if (frac > 0.f) p.rect({ b.x0, b.y0, b.x0 + b.w() * frac, b.y1 }, color);
}

void Hud::drawBattle(fx::Painter& p, const fx::Box& area)
{
	battleLabels(p, area);
	topBar(p, area);
	const float top = area.y0 + 52.f;
	const float feedH = 178.f;
	const float bottom = area.y1 - feedH - 22.f;
	unitsPanel(p, { area.x0 + 12.f, top, area.x0 + 322.f, bottom });
	rigPanel(p, { area.x1 - 340.f, top, area.x1 - 12.f, bottom });
	logPanel(p, { area.x0 + 12.f, area.y1 - feedH - 12.f, area.x1 - 262.f, area.y1 - 12.f });
	executePanel(p, { area.x1 - 250.f, area.y1 - feedH - 12.f, area.x1 - 12.f, area.y1 - 12.f });
}

void Hud::battleLabels(fx::Painter& p, const fx::Box& area)
{
	const Battle& b = *battle;
	// names only for you, the lock and the unit under the mouse; bars for all
	const int hover = battleView->pick(b, m_in->mouse, area);
	for (int u = 0; u < int(b.units.size()); ++u) {
		if (!battleView->visible(b, u)) continue;
		const Combatant& c = b.units[size_t(u)];
		glm::vec2 at;
		if (!battleView->project(BattleView::toWorld(battleView->unitPos(b, u)), area, at)) continue;
		at.y += 22.f;
		const float w = 44.f;
		const bool locked = b.units[size_t(b.player)].target == u;
		if (u == b.player || locked || u == hover)
			p.text({ at.x - 90.f, at.y - 2.f, at.x + 90.f, at.y + 12.f }, c.name, locked ? glm::vec4(1.f, 0.85f, 0.4f, 1.f) : sideColor(c),
				fx::Align::Center, true, true);
		at.y -= 2.f;
		bar(p, { at.x - w * 0.5f, at.y + 15.f, at.x + w * 0.5f, at.y + 19.f }, float(c.hull) / float(std::max(1, c.maxHull)),
			b.hostile(b.player, u) ? ui::bad : c.side == BattleSide::Pirate ? ui::warn : ui::good);
		if (c.maxFirewall > 0)
			bar(p, { at.x - w * 0.5f, at.y + 20.f, at.x + w * 0.5f, at.y + 22.f }, float(c.firewall) / float(c.maxFirewall), ui::cyan);
	}
}

void Hud::unitsPanel(fx::Painter& p, const fx::Box& b)
{
	Battle& bt = *battle;
	const Subnet& sn = m_w.subnets[size_t(bt.subnet)];
	panel(p, b, "BATTLE");
	const fx::Box in = b.inset(10.f);
	float y = b.y0 + 30.f;
	p.text(row(in, y, 22.f), sn.name, sn.deep ? ui::bad : glm::vec4(1.f));
	y += 22.f;
	p.text(row(in, y, 16.f), bt.raid ? "Black-hat raid" : "Purger incursion", bt.raid ? ui::warn : ui::bad, fx::Align::Left, true);
	y += 24.f;
	auto list = [&](const char* title, bool hostiles) {
		p.text(row(in, y, 16.f), title, ui::cyan, fx::Align::Left, true);
		y += 18.f;
		for (int u = 0; u < int(bt.units.size()); ++u) {
			const Combatant& c = bt.units[size_t(u)];
			if (bt.hostile(bt.player, u) != hostiles || (hostiles == false && c.side != BattleSide::Coalition)) continue;
			if (y + 30.f > in.y1) return;
			const fx::Box r = row(in, y, 30.f);
			const bool locked = bt.units[size_t(bt.player)].target == u;
			if (locked) p.rect({ r.x0 - 4.f, r.y0, r.x1 + 4.f, r.y1 }, glm::vec4(0.4f, 0.25f, 0.05f, 0.45f));
			else if (hostiles && c.active() && r.contains(m_in->mouse)) p.rect({ r.x0 - 4.f, r.y0, r.x1 + 4.f, r.y1 }, glm::vec4(0.1f, 0.25f, 0.3f, 0.35f));
			const glm::vec4 col = c.active() ? sideColor(c) : ui::dim;
			std::string state;
			if (c.escaped) state = "broke off";
			else if (!c.alive) state = "deleted";
			else state = std::to_string(c.hull) + "/" + std::to_string(c.maxHull) + (c.maxFirewall ? "  fw " + std::to_string(c.firewall) : "");
			p.text({ r.x0, r.y0, r.x1 - 110.f, r.y0 + 15.f }, (locked ? "> " : "") + c.name, col, fx::Align::Left, true);
			p.text({ r.x1 - 110.f, r.y0, r.x1, r.y0 + 15.f }, state, c.active() ? ui::dim : ui::dim, fx::Align::Right, true);
			if (c.active()) {
				bar(p, { r.x0, r.y0 + 18.f, r.x1, r.y0 + 22.f }, float(c.hull) / float(std::max(1, c.maxHull)), hostiles ? ui::bad : ui::good);
				if (c.maxFirewall > 0) bar(p, { r.x0, r.y0 + 23.f, r.x1, r.y0 + 25.f }, float(c.firewall) / float(c.maxFirewall), ui::cyan);
			}
			if (hostiles && c.active() && !busy && !bt.over() && m_in->released && r.contains(m_in->mouse) && r.contains(m_in->pressAt))
				plotTarget(bt, bt.player, u);
			y += 32.f;
		}
	};
	list("YOUR SIDE", false);
	y += 8.f;
	list("HOSTILES  (click to lock)", true);
	// third parties (black-hats while Purgers are here)
	bool others = false;
	for (int u = 0; u < int(bt.units.size()); ++u)
		others = others || (bt.units[size_t(u)].side == BattleSide::Pirate && !bt.hostile(bt.player, u));
	if (others && y + 40.f < in.y1) {
		y += 8.f;
		p.text(row(in, y, 16.f), "BLACK-HATS  (fighting the swarms, not you)", ui::warn, fx::Align::Left, true);
		y += 18.f;
		for (const Combatant& c : bt.units)
			if (c.side == BattleSide::Pirate && y + 16.f < in.y1) {
				p.text(row(in, y, 16.f), c.name + (c.active() ? "" : "  (deleted)"), c.active() ? ui::warn : ui::dim, fx::Align::Left, true);
				y += 16.f;
			}
	}
}

void Hud::rigPanel(fx::Painter& p, const fx::Box& b)
{
	Battle& bt = *battle;
	Combatant& me = bt.units[size_t(bt.player)];
	panel(p, b, "YOUR RIG");
	const fx::Box in = b.inset(10.f);
	float y = b.y0 + 32.f;
	char buf[160];
	std::snprintf(buf, sizeof buf, "Hull %d / %d", std::max(0, me.hull), me.maxHull);
	p.text(row(in, y, 16.f), buf, me.hull * 3 > me.maxHull ? ui::good : ui::bad, fx::Align::Left, true);
	bar(p, { in.x0 + 130.f, y + 5.f, in.x1, y + 11.f }, float(me.hull) / float(me.maxHull), me.hull * 3 > me.maxHull ? ui::good : ui::bad);
	y += 18.f;
	std::snprintf(buf, sizeof buf, "Firewall %d / %d", me.firewall, me.maxFirewall);
	p.text(row(in, y, 16.f), buf, ui::cyan, fx::Align::Left, true);
	bar(p, { in.x0 + 130.f, y + 5.f, in.x1, y + 11.f }, me.maxFirewall ? float(me.firewall) / float(me.maxFirewall) : 0.f, ui::cyan);
	y += 18.f;
	std::snprintf(buf, sizeof buf, "Speed %.1f    Evasion %d%%", me.speed, int(me.evasion * 100.f + 0.5f));
	p.text(row(in, y, 16.f), buf, ui::dim, fx::Align::Left, true);
	y += 24.f;

	const bool targetOk = me.target >= 0 && bt.units[size_t(me.target)].active();
	p.text(row(in, y, 16.f), "TARGET", ui::cyan, fx::Align::Left, true);
	p.text({ in.x0 + 60.f, y, in.x1, y + 16.f }, targetOk ? bt.units[size_t(me.target)].name : "nearest in range",
		targetOk ? glm::vec4(1.f, 0.85f, 0.4f, 1.f) : ui::dim, fx::Align::Left, true);
	y += 24.f;

	p.text(row(in, y, 16.f), "ATTACK SUITES", ui::cyan, fx::Align::Left, true);
	y += 20.f;
	for (int m = 0; m < int(me.mounts.size()); ++m) {
		if (y + 50.f > in.y1) break;
		Mount& mount = me.mounts[size_t(m)];
		const WeaponSpec& s = weaponSpec(mount.weapon);
		const fx::Box r = row(in, y, 48.f);
		p.rect({ r.x0, r.y0 + 2.f, r.x0 + 3.f, r.y1 - 4.f }, weaponColor(mount.weapon));
		p.text({ r.x0 + 10.f, r.y0, r.x1 - 60.f, r.y0 + 15.f }, s.name, mount.armed && !mount.broken() ? ui::text : ui::dim, fx::Align::Left, true);
		std::snprintf(buf, sizeof buf, "range %.0f  dmg %d%s%s", s.range, s.damage, s.splash > 0.f ? "  splash" : "", s.homing ? "  homing" : "");
		p.text({ r.x0 + 10.f, r.y0 + 15.f, r.x1 - 60.f, r.y0 + 30.f }, buf, ui::dim, fx::Align::Left, true);
		// what it will do this round
		std::string status;
		glm::vec4 sc = ui::dim;
		if (mount.broken()) { status = "BROKEN: patch at a server"; sc = ui::bad; }
		else if (!mount.armed) status = "switched off";
		else if (me.cooldown[size_t(m)] > 0) status = "reloading, " + std::to_string(me.cooldown[size_t(m)]) + " round(s)";
		else {
			// as it stands: from the plotted spot, at the target or the nearest
			const glm::vec2 keep = me.pos;
			me.pos = me.plot;
			const int t = fireTarget(bt, bt.player, m);
			if (t >= 0) {
				std::snprintf(buf, sizeof buf, "%s: %d%% to hit", bt.units[size_t(t)].name.c_str(), int(hitChance(bt, bt.player, t, m) * 100.f + 0.5f));
				status = buf;
				sc = ui::good;
			} else {
				status = "nothing in range";
			}
			me.pos = keep;
		}
		p.text({ r.x0 + 10.f, r.y0 + 30.f, r.x1 - 60.f, r.y0 + 45.f }, status, sc, fx::Align::Left, true);
		std::snprintf(buf, sizeof buf, "wear %d%%", int(std::min(mount.wear, 1.f) * 100.f + 0.5f));
		p.text({ r.x1 - 58.f, r.y0 + 15.f, r.x1, r.y0 + 30.f }, buf, mount.wear > 0.6f ? ui::warn : ui::dim, fx::Align::Right, true);
		if (button(p, { r.x1 - 50.f, r.y0, r.x1, r.y0 + 16.f }, mount.armed ? "ON" : "OFF", !busy && !bt.over() && !mount.broken()))
			toggleMount(bt, bt.player, m);
		y += 52.f;
	}
	y += 4.f;
	for (const char* line : { "Click the arena to plot a move,", "a hostile to lock it.", "Cross the red ring to break off.",
			 "Wear costs credits to patch." }) {
		if (y + 16.f > in.y1) break;
		p.text(row(in, y, 15.f), line, ui::dim, fx::Align::Left, true);
		y += 15.f;
	}
}

void Hud::logPanel(fx::Painter& p, const fx::Box& b)
{
	panel(p, b, "COMBAT LOG");
	const fx::Box in = b.inset(10.f);
	p.pushClip(in);
	const float lineH = 16.f;
	float y = in.y1 - lineH;
	const std::vector<std::string>& log = battle->log;
	for (auto it = log.rbegin(); it != log.rend() && y >= b.y0 + 26.f; ++it, y -= lineH) {
		glm::vec4 c = ui::text;
		if (it->find("crashes your rig") != std::string::npos) c = ui::bad;
		else if (it->find("you delete") != std::string::npos) c = ui::good;
		else if (it->find("deletes") != std::string::npos) c = ui::warn;
		else if (it->find(": you deal") != std::string::npos) c = ui::dim;
		p.text({ in.x0, y, in.x1, y + lineH }, *it, c, fx::Align::Left, true);
	}
	p.popClip();
}

void Hud::executePanel(fx::Painter& p, const fx::Box& b)
{
	panel(p, b);
	const Battle& bt = *battle;
	const fx::Box in = b.inset(12.f);
	float y = in.y0;
	if (bt.over() && !busy) {
		const char* what = "";
		glm::vec4 c = ui::text;
		switch (bt.outcome) {
		case BattleOutcome::Won: what = "VICTORY"; c = ui::good; break;
		case BattleOutcome::Lost: what = "RIG CRASHED"; c = ui::bad; break;
		case BattleOutcome::Escaped: what = "BROKE OFF"; c = ui::warn; break;
		case BattleOutcome::Running: break;
		}
		p.text(row(in, y, 26.f), what, c);
		y += 28.f;
		p.text(row(in, y, 16.f), "after " + std::to_string(bt.round) + " round(s)", ui::dim, fx::Align::Left, true);
		const fx::Box btn{ in.x0, in.y1 - 52.f, in.x1, in.y1 };
		if (button(p, btn, busy ? "..." : "BACK TO THE NET  [Space]", !busy, true) && onExecute) onExecute();
		return;
	}
	p.text(row(in, y, 16.f), "ROUND " + std::to_string(bt.round + (busy ? 0 : 1)), ui::cyan, fx::Align::Left, true);
	y += 18.f;
	p.text(row(in, y, 16.f), "All units act at once.", ui::dim, fx::Align::Left, true);
	y += 22.f;
	if (button(p, row(in, y, 24.f), "AUTOPILOT PLOT  [A]", !busy && !bt.over()) && onAutopilot) onAutopilot();
	const fx::Box btn{ in.x0, in.y1 - 52.f, in.x1, in.y1 };
	if (button(p, btn, busy ? "..." : "EXECUTE ROUND  [Space]", !busy, true) && onExecute) onExecute();
}

} // namespace cr
