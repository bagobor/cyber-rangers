#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/skills.h"
#include "sim/rift.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cr {

namespace {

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
	if (rift) {
		drawRift(p, area);
		m_lastPanels = m_panels;
		return;
	}
	// the title and new-game screens show the map alone behind them
	if (menu == Menu::Title || menu == Menu::NewGame || (menu != Menu::None && m_menuFrom == Menu::Title)) {
		drawMenu(p, area);
		m_lastPanels = m_panels;
		return;
	}
	if (selected < 0) selected = m_w.me().travelling() ? m_w.me().destination : m_w.me().subnet;
	// under an open console or a modal the panels draw but take no clicks
	const UiInput blocked;
	const bool ended = m_w.ending != Ending::None;
	const bool deciding = !ended && m_w.handshakeSent;
	if (quest || ended || deciding || rangerOpen || menu != Menu::None) m_in = &blocked;

	labels(p, area);
	jobMarkers(p, area);
	topBar(p, area);

	const float top = area.y0 + 52.f;
	const float feedH = 178.f;
	const float bottom = area.y1 - feedH - 22.f;
	subnetPanel(p, { area.x0 + 12.f, top, area.x0 + 322.f, bottom });
	if (m_w.me().docked >= 0)
		dockPanel(p, { area.x1 - 484.f, top, area.x1 - 12.f, bottom });
	else
		leaderPanel(p, { area.x1 - 292.f, top, area.x1 - 12.f, std::min(bottom, top + 300.f) });
	feedPanel(p, { area.x0 + 12.f, area.y1 - feedH - 12.f, area.x1 - 262.f, area.y1 - 12.f });
	turnPanel(p, { area.x1 - 250.f, area.y1 - feedH - 12.f, area.x1 - 12.f, area.y1 - 12.f });
	if (quest) {
		m_in = &in;
		consolePanel(p, area);
	}
	if (menu != Menu::None) {
		m_in = &in;
		drawMenu(p, area);
	} else if (ended || deciding) {
		m_in = &in;
		if (ended) endingPanel(p, area);
		else decisionPanel(p, area);
	} else if (rangerOpen && !quest) {
		m_in = &in;
		rangerPanel(p, area);
	}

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
			// a quarantined subnet's infection shows in the subnet panel; the short label keeps neighbours apart
			if (s.quarantined) std::snprintf(buf, sizeof buf, "quarantined");
			else std::snprintf(buf, sizeof buf, "infected %d%%", int(s.infection * 100.f + 0.5f));
			p.text({ at.x - 80.f, at.y + 14.f, at.x + 80.f, at.y + 30.f }, buf, ui::warn, fx::Align::Center, true, true);
		}
		if (s.deep && m_w.wardenPrime >= 0 && m_w.agents[size_t(m_w.wardenPrime)].alive)
			p.text({ at.x - 80.f, at.y + 14.f, at.x + 80.f, at.y + 30.f }, "WARDEN PRIME", ui::bad, fx::Align::Center, true, true);
		if (m_w.vexCorrin >= 0 && m_w.agents[size_t(m_w.vexCorrin)].alive && m_w.agents[size_t(m_w.vexCorrin)].subnet == i &&
			!m_w.agents[size_t(m_w.vexCorrin)].travelling()) {
			const float y = at.y + (swarms > 0 || s.infection > 0.f ? 28.f : 14.f);
			p.text({ at.x - 80.f, y, at.x + 80.f, y + 16.f }, "VEX CORRIN", ui::warn, fx::Align::Center, true, true);
		}
		const int rift = riftIn(m_w, i);
		if (rift >= 0) {
			const bool second = (swarms > 0 || s.infection > 0.f) && !s.deep;
			const float y = at.y + (second ? 28.f : 14.f);
			p.text({ at.x - 80.f, y, at.x + 80.f, y + 16.f }, std::string("rift ") + tierName(m_w.rifts[size_t(rift)].tier),
				glm::vec4(0.8f, 0.45f, 1.f, 1.f), fx::Align::Center, true, true);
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
	if (m_w.research.compiled)
		item("R&D", m_w.handshakeSent ? "handshake sent" : me.handshake ? "handshake loaded" : "handshake ready", ui::good);
	else item("R&D", std::to_string(m_w.research.points) + " / " + std::to_string(kHandshakeGoal), ui::text);
	if (me.fragments > 0) item("FRAGMENTS", std::to_string(me.fragments), ui::bad);
	{
		const int points = skillPoints(me);
		const std::string label = "LEVEL " + std::to_string(level(me)) + (points > 0 ? "  +" + std::to_string(points) : "") + "  [K]";
		const float w = p.textWidth(label, true) + 20.f;
		if (!battle && button(p, { x, bar.y0 + 8.f, x + w, bar.y1 - 8.f }, label, true, points > 0)) rangerOpen = !rangerOpen;
		x += w + 10.f;
	}
	if (!battle) {
		const float w = p.textWidth("MENU  [Esc]", true) + 20.f;
		if (button(p, { x, bar.y0 + 8.f, x + w, bar.y1 - 8.f }, "MENU  [Esc]") && !quest) openMenu(Menu::Pause);
		x += w + 16.f;
	}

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

	y = riftBox(p, in, y);

	// servers
	if (!s.servers.empty()) {
		p.text(row(in, y, 16.f), "SERVERS", ui::cyan, fx::Align::Left, true);
		y += 20.f;
		for (int sv : s.servers) {
			if (y + 26.f > in.y1) break;
			const Server& server = m_w.servers[size_t(sv)];
			const fx::Box r = row(in, y, 28.f);
			p.text({ r.x0, r.y0, r.x1 - 70.f, r.y0 + 14.f }, server.name, ui::text, fx::Align::Left, true);
			const char* what = "services come later";
			switch (server.kind) {
			case ServerKind::Hub: what = "market, shop, jobs"; break;
			case ServerKind::Darknet: what = "black market, jobs"; break;
			case ServerKind::Clinic: what = "patch bay, stims, recompiling"; break;
			case ServerKind::RnD: what = "research, overclocking"; break;
			default: break;
			}
			const bool dockable = server.trades || server.kind == ServerKind::Clinic || server.kind == ServerKind::RnD;
			p.text({ r.x0, r.y0 + 14.f, r.x1 - 70.f, r.y1 }, what, ui::dim, fx::Align::Left, true);
			if (here && dockable) {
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

	// who is here, above the player's contracts
	const float limit = contractsBox(p, in);
	y += 6.f;
	if (y + 40.f < limit) {
		p.text(row(in, y, 16.f), "ON SCANNER", ui::cyan, fx::Align::Left, true);
		y += 18.f;
		for (int id : m_w.agentsIn(selected)) {
			if (y + 16.f > limit) break;
			const Agent& a = m_w.agents[size_t(id)];
			glm::vec4 c = a.kind == AgentKind::Purger ? ui::bad : a.kind == AgentKind::Pirate ? ui::warn : a.kind == AgentKind::Player ? ui::cyan : ui::good;
			std::string what = a.kind == AgentKind::Player ? "your rig" : a.kind == AgentKind::Ranger ? "Ranger" : a.kind == AgentKind::Pirate ? "black-hat" : "Purger";
			std::snprintf(buf, sizeof buf, "%s  (%s, hull %d)", a.name.c_str(), what.c_str(), std::max(0, a.hull));
			p.text(row(in, y, 16.f), buf, c, fx::Align::Left, true);
			y += 16.f;
		}
	}
}

bool Hud::openTab(const std::string& name)
{
	const Agent& me = m_w.me();
	if (me.docked < 0) return false;
	const ServerKind k = m_w.servers[size_t(me.docked)].kind;
	const bool ok = name == "rig" || (name == "market" && m_w.servers[size_t(me.docked)].trades) ||
		((name == "shop" || name == "jobs") && (k == ServerKind::Hub || k == ServerKind::Darknet)) ||
		(name == "clinic" && k == ServerKind::Clinic) || (name == "rnd" && k == ServerKind::RnD) ||
		(name == "trace" && k == ServerKind::Darknet && m_w.research.stage >= 3);
	if (!ok) return false;
	m_tab = name;
	m_tabServer = me.docked;
	m_scroll = 0.f;
	return true;
}

void Hud::dockPanel(fx::Painter& p, const fx::Box& b)
{
	const Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	// the tabs this server has
	std::vector<std::pair<std::string, std::string>> tabs;	// id, label
	if (s.trades) tabs.push_back({ "market", "MARKET" });
	if (s.kind == ServerKind::Hub) tabs.push_back({ "shop", "SHOP" });
	if (s.kind == ServerKind::Darknet) tabs.push_back({ "shop", "BLACK MARKET" });
	if (s.kind == ServerKind::Clinic) tabs.push_back({ "clinic", "CLINIC" });
	if (s.kind == ServerKind::RnD) tabs.push_back({ "rnd", "R&D SANDBOX" });
	if (s.kind == ServerKind::Hub || s.kind == ServerKind::Darknet) tabs.push_back({ "jobs", "JOBS" });
	if (s.kind == ServerKind::Darknet && m_w.research.stage >= 3) tabs.push_back({ "trace", "TRACE" });
	tabs.push_back({ "rig", tabs.size() >= 4 ? "RIG" : "YOUR RIG" });
	if (m_tabServer != me.docked || std::none_of(tabs.begin(), tabs.end(), [&](const auto& t) { return t.first == m_tab; })) {
		m_tab = tabs.front().first;
		m_tabServer = me.docked;
		m_scroll = 0.f;
	}

	panel(p, b, s.name.c_str());
	const fx::Box in = b.inset(10.f);
	float x = in.x0;
	const float ty = b.y0 + 30.f;
	for (const auto& [id, label] : tabs) {
		const float w = p.textWidth(label, true) + 16.f;
		const fx::Box t{ x, ty, x + w, ty + 22.f };
		const bool on = id == m_tab;
		if (on) p.roundRect(t, ui::accent, 3.f, ui::edge, 1.f);
		else if (button(p, t, label)) {
			m_tab = id;
			m_scroll = 0.f;
		}
		if (on) p.text(t, label, ui::text, fx::Align::Center, true);
		x += w + 4.f;
	}
	if (button(p, { in.x1 - 70.f, ty, in.x1, ty + 22.f }, "Undock", !busy)) {
		orderUndock(m_w, m_w.player);
		return;
	}
	const fx::Box body{ in.x0, ty + 30.f, in.x1, in.y1 };
	p.pushClip(body);
	if (m_tab == "market") marketTab(p, body, body.y0);
	else if (m_tab == "shop") shopTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "clinic") clinicTab(p, body, body.y0);
	else if (m_tab == "jobs") jobsTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "rnd") rndTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "trace") traceTab(p, body, body.y0);
	else rigTab(p, body, body.y0 - m_scroll);
	p.popClip();
}

void Hud::marketTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	Server& s = m_w.servers[size_t(me.docked)];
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
	y += 10.f;
	if (me.tradeProfit != 0)
		p.text({ in.x0, y, in.x1, y + 16.f }, "Trade profit so far: " + thousands(me.tradeProfit) + " cr",
			me.tradeProfit > 0 ? ui::good : ui::bad, fx::Align::Left, true);
}

namespace {

std::string itemName(const ShopItem& it)
{
	switch (it.kind) {
	case ShopItem::Kind::Chassis: return std::string(chassisSpec(it.id).name) + " chassis";
	case ShopItem::Kind::Weapon: return std::string(weaponSpec(Weapon(it.id)).name) + " " + tierName(it.tier);
	case ShopItem::Kind::Module: return std::string(moduleName(ModuleKind(it.id))) + " " + tierName(it.tier);
	case ShopItem::Kind::Relic: return std::string(relicName(Relic(it.id))) + " (relic)";
	}
	return "?";
}

std::string chassisLine(const ChassisSpec& c)
{
	char buf[160];
	std::snprintf(buf, sizeof buf, "hull %d  hold %d  %d mounts  %d slots  speed %.1f  fw %d", c.hull, c.capacity, c.mounts, c.slots,
		c.speed, c.firewall);
	return buf;
}

std::string weaponLine(Weapon w, int tier)
{
	const WeaponSpec& s = weaponSpec(w);
	const Mount m{ w, tier };
	char buf[160];
	std::snprintf(buf, sizeof buf, "dmg %d  range %.0f  %d%% acc%s%s", weaponDamage(m), s.range, int(weaponAccuracy(m) * 100.f + 0.5f),
		s.splash > 0.f ? "  splash" : "", s.homing ? "  homing  1 shot/3 rounds" : "");
	return buf;
}

std::string itemLine(const ShopItem& it)
{
	switch (it.kind) {
	case ShopItem::Kind::Chassis: return chassisLine(chassisSpec(it.id));
	case ShopItem::Kind::Weapon: return weaponLine(Weapon(it.id), it.tier);
	case ShopItem::Kind::Module: return moduleEffect(ModuleKind(it.id), it.tier);
	case ShopItem::Kind::Relic: return relicEffect(Relic(it.id));
	}
	return "";
}

} // namespace

void Hud::shopTab(fx::Painter& p, const fx::Box& in, float y)
{
	const Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	const bool own = s.kind == ServerKind::Hub && m_w.subnets[size_t(s.subnet)].owner == me.faction;
	const ChassisSpec& c = chassisSpec(me.chassis);
	char buf[160];
	std::snprintf(buf, sizeof buf, "Free: %d of %d mounts, %d of %d module slots%s", c.mounts - int(me.mounts.size()), c.mounts,
		c.slots - int(me.modules.size()), c.slots, own ? ".  15% off: your faction" : "");
	p.text({ in.x0, y, in.x1, y + 16.f }, buf, own ? ui::good : ui::dim, fx::Align::Left, true);
	y += 22.f;
	ShopItem::Kind last = ShopItem::Kind(255);
	std::string why;
	for (int i = 0; i < int(s.shop.size()); ++i) {
		const ShopItem& it = s.shop[size_t(i)];
		if (it.kind != last) {
			static const char* heads[] = { "CHASSIS  (your old one counts in at 60%)", "ATTACK SUITES", "CORE MODULES", "ZERO-DAY RELICS" };
			p.text({ in.x0, y, in.x1, y + 16.f }, heads[int(it.kind)], ui::cyan, fx::Align::Left, true);
			y += 18.f;
			last = it.kind;
		}
		const fx::Box r{ in.x0, y, in.x1, y + 32.f };
		const bool mine = it.kind == ShopItem::Kind::Chassis && it.id == me.chassis;
		if (r.contains(m_in->mouse)) p.rect(r, glm::vec4(0.1f, 0.25f, 0.3f, 0.35f));
		p.text({ r.x0 + 4.f, r.y0, r.x1 - 150.f, r.y0 + 16.f }, itemName(it), it.kind == ShopItem::Kind::Relic ? ui::warn : ui::text, fx::Align::Left,
			true);
		p.text({ r.x0 + 4.f, r.y0 + 15.f, r.x1 - 60.f, r.y0 + 30.f }, itemLine(it), ui::dim, fx::Align::Left, true);
		const int price = shopPrice(m_w, me, me.docked, i);
		p.text({ r.x1 - 150.f, r.y0, r.x1 - 62.f, r.y0 + 16.f }, mine ? "fitted" : price == 0 ? std::string("free swap") : thousands(price) + " cr",
			price > me.credits ? ui::bad : ui::warn, fx::Align::Right, true);
		if (!mine && button(p, { r.x1 - 56.f, r.y0 + 2.f, r.x1, r.y0 + 22.f }, "BUY", !busy && price <= me.credits)) {
			if (buyItem(m_w, m_w.player, i, &why)) toast("Fitted: " + itemName(it));
			else toast(why, true);
		}
		y += 34.f;
	}
}

void Hud::rigTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	const bool canSell = s.kind == ServerKind::Hub || s.kind == ServerKind::Darknet;
	const ChassisSpec& c = chassisSpec(me.chassis);
	char buf[200];
	std::string why;
	p.text({ in.x0, y, in.x1, y + 20.f }, std::string(c.name) + " chassis", glm::vec4(1.f));
	y += 20.f;
	p.text({ in.x0, y, in.x1, y + 16.f }, c.blurb, ui::dim, fx::Align::Left, true);
	y += 18.f;
	std::snprintf(buf, sizeof buf, "Hull %d/%d   Firewall %d   Hold %d   Speed %.1f   Evasion %d%%", me.hull, me.maxHull, me.maxFirewall,
		me.capacity, me.speed, int(me.evasion * 100.f + 0.5f));
	p.text({ in.x0, y, in.x1, y + 16.f }, buf, ui::text, fx::Align::Left, true);
	y += 18.f;
	if (me.corruption > 0.f || me.stimCycles > 0) {
		std::string st;
		if (me.corruption > 0.f) st += "Corruption " + std::to_string(int(me.corruption * 100.f + 0.5f)) + "% (a clinic purges it)   ";
		if (me.stimCycles > 0) st += "Stim: " + std::to_string(me.stimCycles) + " cycles";
		p.text({ in.x0, y, in.x1, y + 16.f }, st, me.corruption > 0.f ? ui::bad : ui::good, fx::Align::Left, true);
		y += 18.f;
	}
	const int cost = patchCost(me);
	if (button(p, { in.x0, y + 2.f, in.x0 + 220.f, y + 26.f }, cost > 0 ? "PATCH HULL AND WEAR  (" + thousands(cost) + " cr)" : "Rig intact",
			!busy && cost > 0) &&
		!patch(m_w, m_w.player, &why))
		toast(why, true);
	y += 34.f;

	auto sellButton = [&](ShopItem::Kind kind, int index, bool allowed) {
		const int value = sellValue(me, kind, index);
		const fx::Box btn{ in.x1 - 96.f, y - 1.f, in.x1, y + 15.f };
		if (button(p, btn, "SELL " + thousands(value), !busy && allowed)) {
			if (sellFitted(m_w, m_w.player, kind, index, &why)) toast("Sold for " + thousands(value) + " cr");
			else toast(why, true);
			return true;
		}
		return false;
	};
	auto wearText = [&](float wear, const fx::Box& r) {
		std::snprintf(buf, sizeof buf, wear >= 1.f ? "BROKEN" : "wear %d%%", int(std::min(wear, 1.f) * 100.f + 0.5f));
		p.text(r, buf, wear >= 1.f ? ui::bad : wear > 0.6f ? ui::warn : ui::dim, fx::Align::Right, true);
	};

	std::snprintf(buf, sizeof buf, "ATTACK SUITES  %d / %d", int(me.mounts.size()), c.mounts);
	p.text({ in.x0, y, in.x1, y + 16.f }, buf, ui::cyan, fx::Align::Left, true);
	y += 18.f;
	for (int i = 0; i < int(me.mounts.size()); ++i) {
		const Mount& m = me.mounts[size_t(i)];
		p.text({ in.x0 + 4.f, y, in.x1 - 170.f, y + 16.f }, std::string(weaponSpec(m.weapon).name) + " " + tierName(m.tier), ui::text, fx::Align::Left, true);
		wearText(m.wear, { in.x1 - 170.f, y, in.x1 - 102.f, y + 16.f });
		if (canSell && sellButton(ShopItem::Kind::Weapon, i, true)) return;
		p.text({ in.x0 + 4.f, y + 15.f, in.x1, y + 30.f }, weaponLine(m.weapon, m.tier), ui::dim, fx::Align::Left, true);
		y += 32.f;
	}
	y += 6.f;
	std::snprintf(buf, sizeof buf, "CORE MODULES  %d / %d", int(me.modules.size()), c.slots);
	p.text({ in.x0, y, in.x1, y + 16.f }, buf, ui::cyan, fx::Align::Left, true);
	y += 18.f;
	for (int i = 0; i < int(me.modules.size()); ++i) {
		const Module& m = me.modules[size_t(i)];
		p.text({ in.x0 + 4.f, y, in.x1 - 170.f, y + 16.f }, std::string(moduleName(m.kind)) + " " + tierName(m.tier), ui::text, fx::Align::Left, true);
		wearText(m.wear, { in.x1 - 170.f, y, in.x1 - 102.f, y + 16.f });
		if (canSell && sellButton(ShopItem::Kind::Module, i, true)) return;
		p.text({ in.x0 + 4.f, y + 15.f, in.x1, y + 30.f }, moduleEffect(m.kind, m.tier), ui::dim, fx::Align::Left, true);
		y += 32.f;
	}
	y += 6.f;
	std::snprintf(buf, sizeof buf, "ZERO-DAY RELICS  %d / %d", int(me.relics.size()), kRelicSlots);
	p.text({ in.x0, y, in.x1, y + 16.f }, buf, ui::cyan, fx::Align::Left, true);
	y += 18.f;
	if (me.relics.empty()) {
		p.text({ in.x0 + 4.f, y, in.x1, y + 16.f }, "None yet. A Data-Siphon digs them out of the wrecks you leave.", ui::dim, fx::Align::Left, true);
		y += 18.f;
	}
	for (int i = 0; i < int(me.relics.size()); ++i) {
		const Relic r = me.relics[size_t(i)];
		p.text({ in.x0 + 4.f, y, in.x1 - 102.f, y + 16.f }, relicName(r), ui::warn, fx::Align::Left, true);
		if (canSell && sellButton(ShopItem::Kind::Relic, i, s.kind == ServerKind::Darknet)) return;
		p.text({ in.x0 + 4.f, y + 15.f, in.x1, y + 30.f }, relicEffect(r), ui::dim, fx::Align::Left, true);
		y += 32.f;
	}
	if (!canSell) {
		y += 6.f;
		p.text({ in.x0, y, in.x1, y + 16.f }, "Sell fittings at a hub or a darknet relay.", ui::dim, fx::Align::Left, true);
	}
}

void Hud::clinicTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	std::string why;
	char buf[200];
	auto para = [&](const std::string& t, glm::vec4 c) {
		p.text({ in.x0, y, in.x1, y + 16.f }, t, c, fx::Align::Left, true);
		y += 16.f;
	};
	para("PURGE CORRUPTION", ui::cyan);
	para("Purger hits leave code in the rig. It costs accuracy and evasion.", ui::dim);
	y += 4.f;
	std::snprintf(buf, sizeof buf, "Corruption %d%%", int(me.corruption * 100.f + 0.5f));
	p.text({ in.x0, y, in.x0 + 140.f, y + 18.f }, buf, me.corruption > 0.f ? ui::bad : ui::good, fx::Align::Left, true);
	bar(p, { in.x0 + 140.f, y + 6.f, in.x1 - 170.f, y + 12.f }, me.corruption, ui::bad);
	const int cost = purgeCost(me);
	if (button(p, { in.x1 - 160.f, y, in.x1, y + 22.f }, cost > 0 ? "PURGE  (" + thousands(cost) + " cr)" : "Rig clean", !busy && cost > 0) &&
		!purgeCorruption(m_w, m_w.player, &why))
		toast(why, true);
	y += 34.f;

	para("COMBAT STIM", ui::cyan);
	std::snprintf(buf, sizeof buf, "+15%% damage and +0.5 speed in battles for %d cycles.", kStimCycles);
	para(buf, ui::dim);
	y += 4.f;
	if (me.stimCycles > 0) p.text({ in.x0, y, in.x1 - 170.f, y + 18.f }, "Active: " + std::to_string(me.stimCycles) + " cycles left", ui::good, fx::Align::Left, true);
	if (button(p, { in.x1 - 160.f, y, in.x1, y + 22.f }, "STIM  (" + thousands(kStimPrice) + " cr)", !busy && me.credits >= kStimPrice)) {
		if (buyStim(m_w, m_w.player, &why)) toast("Stim running");
		else toast(why, true);
	}
	y += 34.f;

	para("OS RECOMPILATION", ui::cyan);
	const Faction to = recompileTarget(m_w, m_w.player);
	para(std::string("Your core OS runs ") + factionName(me.faction) + ".", ui::dim);
	para(std::string("This clinic compiles ") + factionName(to) + ". Hubs of your own", ui::dim);
	para("faction sell to you at 15% off.", ui::dim);
	y += 4.f;
	if (button(p, { in.x0, y, in.x1, y + 26.f }, "RECOMPILE TO " + std::string(factionName(to)) + "  (" + thousands(kRecompilePrice) + " cr)",
			!busy && to != me.faction && to != Faction::None && me.credits >= kRecompilePrice, true)) {
		if (!recompileOS(m_w, m_w.player, &why)) toast(why, true);
	}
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
		std::snprintf(buf, sizeof buf, "L%d", level(a));
		p.text({ in.x0 + 28.f, y, in.x0 + 54.f, y + 20.f }, buf, ui::dim, fx::Align::Left, true);
		p.text({ in.x0 + 56.f, y, in.x1 - 116.f, y + 20.f }, a.name, c, fx::Align::Left, true);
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
		p.text({ r.x0 + 10.f, r.y0, r.x1 - 60.f, r.y0 + 15.f }, std::string(s.name) + " " + tierName(mount.tier),
			mount.armed && !mount.broken() ? ui::text : ui::dim, fx::Align::Left, true);
		std::snprintf(buf, sizeof buf, "range %.0f  dmg %d%s%s", s.range, int(std::lround(float(weaponDamage(mount)) * me.damage)),
			s.splash > 0.f ? "  splash" : "", s.homing ? "  homing" : "");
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
		case BattleOutcome::Handshake: what = "HANDSHAKE SENT"; c = ui::cyan; break;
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
	y += 30.f;
	if (m_w.me().handshake && primeUnit(bt, m_w) >= 0 &&
		button(p, row(in, y, 24.f), "HANDSHAKE  [H]", !busy && canHandshake(m_w, bt), true) && onHandshake)
		onHandshake();
	const fx::Box btn{ in.x0, in.y1 - 52.f, in.x1, in.y1 };
	if (button(p, btn, busy ? "..." : "EXECUTE ROUND  [Space]", !busy, true) && onExecute) onExecute();
}

} // namespace cr
