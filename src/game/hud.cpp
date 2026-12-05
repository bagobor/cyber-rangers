#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/finance.h"
#include "sim/wing.h"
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
	if (!enabled) fill = glm::vec4(0.035f, 0.055f, 0.075f, 1.f);
	if (held) fill *= glm::vec4(0.8f, 0.8f, 0.8f, 1.f);
	const glm::vec4 edge = !enabled ? glm::vec4(0.1f, 0.15f, 0.19f, 1.f) : hot ? ui::plateHot : accent ? ui::withAlpha(ui::cyan, 0.55f) : ui::plate;
	p.roundRect(b, fill, 2.f, edge, 1.f);
	p.text(b, label, enabled ? ui::text : ui::dim, fx::Align::Center, b.h() < 22.f);
	return enabled && m_in->released && b.contains(m_in->mouse) && b.contains(m_in->pressAt);
}

void Hud::panel(fx::Painter& p, const fx::Box& b, const char* title)
{
	m_panels.push_back(b);
	// a plate with its top-left corner cut
	const float c = 12.f;
	p.rect({ b.x0, b.y0 + c, b.x1, b.y1 }, ui::panel);
	p.rect({ b.x0 + c, b.y0, b.x1, b.y0 + c }, ui::panel);
	p.triangle({ b.x0, b.y0 + c }, { b.x0 + c, b.y0 }, { b.x0 + c, b.y0 + c }, ui::panel);
	p.polyline({ { b.x0 + c, b.y0 }, { b.x1, b.y0 }, { b.x1, b.y1 }, { b.x0, b.y1 }, { b.x0, b.y0 + c }, { b.x0 + c, b.y0 } }, ui::plate, 1.f);
	// the bracket on the cut: the one bright mark on a plate
	p.line({ b.x0, b.y0 + c + 10.f }, { b.x0, b.y0 + c }, ui::plateHot, 2.f);
	p.line({ b.x0, b.y0 + c }, { b.x0 + c, b.y0 }, ui::plateHot, 2.f);
	p.line({ b.x0 + c, b.y0 }, { b.x0 + c + 10.f, b.y0 }, ui::plateHot, 2.f);
	if (title) {
		// the title sits in a tab hung from the top edge
		const float w = p.textWidth(title, true) + 22.f;
		const fx::Box t{ b.x0 + c + 4.f, b.y0, b.x0 + c + 4.f + w, b.y0 + 20.f };
		p.rect({ t.x0, t.y0, t.x1 - 8.f, t.y1 }, ui::head);
		p.triangle({ t.x1 - 8.f, t.y0 }, { t.x1, t.y0 }, { t.x1 - 8.f, t.y1 }, ui::head);
		p.line({ t.x0, t.y1 }, { t.x1 - 8.f, t.y1 }, ui::plate, 1.f);
		p.line({ t.x1 - 8.f, t.y1 }, { t.x1, t.y0 }, ui::plate, 1.f);
		p.text({ t.x0 + 8.f, t.y0, t.x1, t.y1 }, title, ui::label, fx::Align::Left, true);
	}
}

float Hud::section(fx::Painter& p, const fx::Box& in, float y, const std::string& label, const std::string& note)
{
	const float w = p.textWidth(label, true);
	p.text({ in.x0, y, in.x1, y + 16.f }, label, ui::label, fx::Align::Left, true);
	float x = in.x0 + w + 8.f;
	if (!note.empty()) {
		p.text({ x, y, in.x1, y + 16.f }, note, ui::dim, fx::Align::Left, true);
		x += p.textWidth(note, true) + 8.f;
	}
	if (x < in.x1) p.rect({ x, y + 8.f, in.x1, y + 9.f }, ui::withAlpha(ui::plate, 0.6f));
	return y + 20.f;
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
		leaderPanel(p, { area.x1 - 292.f, top, area.x1 - 12.f,
			std::min(bottom, top + 48.f + 21.f * float(leaderboard(m_w).size())) });
	feedPanel(p, { area.x0 + 12.f, area.y1 - feedH - 12.f, area.x1 - 262.f, area.y1 - 12.f });
	turnPanel(p, { area.x1 - 250.f, area.y1 - feedH - 12.f, area.x1 - 12.f, area.y1 - 12.f });
	hovered = -1;
	if (m_in != &blocked) hoverCard(p, area);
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
	// a block of lines under each subnet: its name, then what is going on there
	struct Label {
		fx::Box box;
		std::vector<std::pair<std::string, glm::vec4>> lines;
		bool selected = false;
	};
	std::vector<Label> all;
	const float lineH = 14.f;
	for (int i = 0; i < int(m_w.subnets.size()); ++i) {
		const Subnet& s = m_w.subnets[size_t(i)];
		glm::vec2 at;
		// the Deep Subnet's ring is wide and has neighbours below: its label sits above it
		if (!m_map.project(m_map.subnetPos(m_w, i) + glm::vec3(0.f, 0.f, s.deep ? -1.3f : 0.8f), area, at)) continue;
		Label l;
		l.selected = i == selected;
		const glm::vec4 nameColor = s.deep || s.quarantined ? ui::bad : (l.selected ? glm::vec4(1.f, 0.95f, 0.65f, 1.f) : ui::text);
		l.lines.push_back({ s.name, nameColor });
		const int swarms = m_w.countIn(i, AgentKind::Purger);
		if (s.deep) {
			if (m_w.wardenPrime >= 0 && m_w.agents[size_t(m_w.wardenPrime)].alive) l.lines.push_back({ "Warden Prime", ui::bad });
		} else if (swarms > 0) {
			l.lines.push_back({ std::to_string(swarms) + (swarms > 1 ? " swarms" : " swarm"), ui::bad });
		} else if (s.quarantined) {
			l.lines.push_back({ "quarantined", ui::warn });
		} else if (s.infection > 0.f) {
			l.lines.push_back({ "infected " + std::to_string(int(s.infection * 100.f + 0.5f)) + "%", ui::warn });
		}
		if (m_w.vexCorrin >= 0 && m_w.agents[size_t(m_w.vexCorrin)].alive && m_w.agents[size_t(m_w.vexCorrin)].subnet == i &&
			!m_w.agents[size_t(m_w.vexCorrin)].travelling())
			l.lines.push_back({ "Vex Corrin", ui::warn });
		const int rift = riftIn(m_w, i);
		if (rift >= 0) l.lines.push_back({ std::string("rift ") + tierName(m_w.rifts[size_t(rift)].tier), glm::vec4(0.8f, 0.45f, 1.f, 1.f) });
		float w = 0.f;
		for (const auto& [t, c] : l.lines) w = std::max(w, p.textWidth(t, true));
		w += 10.f;
		const float h = lineH * float(l.lines.size()) + 4.f;
		l.box = s.deep ? fx::Box{ at.x - w * 0.5f, at.y - h, at.x + w * 0.5f, at.y } : fx::Box{ at.x - w * 0.5f, at.y, at.x + w * 0.5f, at.y + h };
		all.push_back(std::move(l));
	}
	// nudge overlapping blocks down, top to bottom
	std::sort(all.begin(), all.end(), [](const Label& a, const Label& b) { return a.box.y0 < b.box.y0; });
	for (size_t i = 0; i < all.size(); ++i)
		for (size_t j = 0; j < i; ++j) {
			const fx::Box& o = all[j].box;
			fx::Box& me = all[i].box;
			if (me.x0 < o.x1 && o.x0 < me.x1 && me.y0 < o.y1 && o.y0 < me.y1) {
				const float dy = o.y1 + 1.f - me.y0;
				me.y0 += dy;
				me.y1 += dy;
			}
		}
	for (const Label& l : all) {
		p.roundRect(l.box, glm::vec4(0.005f, 0.012f, 0.022f, l.selected ? 0.8f : 0.6f), 2.f);
		if (l.selected) p.rect({ l.box.x0, l.box.y0, l.box.x1, l.box.y0 + 1.f }, glm::vec4(1.f, 0.95f, 0.65f, 0.8f));
		float y = l.box.y0 + 2.f;
		for (const auto& [t, c] : l.lines) {
			p.text({ l.box.x0, y, l.box.x1, y + lineH }, t, c, fx::Align::Center, true);
			y += lineH;
		}
	}
}

void Hud::topBar(fx::Painter& p, const fx::Box& area)
{
	const fx::Box bar{ area.x0, area.y0, area.x1, area.y0 + 40.f };
	m_panels.push_back(bar);
	p.rect(bar, glm::vec4(0.008f, 0.016f, 0.03f, 0.95f));
	p.rect({ bar.x0, bar.y1 - 1.f, bar.x1, bar.y1 }, ui::plate);
	const Agent& me = m_w.me();

	// the mark: a subnet hex, and the name
	{
		const glm::vec2 c{ bar.x0 + 24.f, bar.y0 + 20.f };
		std::vector<glm::vec2> hex;
		for (int k = 0; k <= 6; ++k) {
			const float a = 3.14159265f / 3.f * float(k) + 3.14159265f / 6.f;
			hex.push_back(c + 10.f * glm::vec2(std::cos(a), std::sin(a)));
		}
		p.polyline(hex, ui::cyan, 2.f);
		p.circle(c, 3.f, ui::cyan);
	}
	float x = bar.x0 + 42.f;
	p.text({ x, bar.y0, x + 200.f, bar.y1 }, "Cyber Rangers", ui::cyan);
	x += p.textWidth("Cyber Rangers") + 18.f;
	p.rect({ bar.x0, bar.y1 - 2.f, x - 8.f, bar.y1 }, ui::cyan);	// the brand's underline

	auto divider = [&] {
		p.rect({ x - 10.f, bar.y0 + 9.f, x - 9.f, bar.y1 - 9.f }, ui::plate);
		x += 6.f;
	};
	auto item = [&](const std::string& label, const std::string& value, glm::vec4 c, float fill = -1.f) {
		p.text({ x, bar.y0 + 3.f, x + 200.f, bar.y0 + 17.f }, label, ui::dim, fx::Align::Left, true);
		p.text({ x, bar.y0 + 16.f, x + 200.f, bar.y1 - 4.f }, value, c);
		const float w = std::max(p.textWidth(value), p.textWidth(label, true));
		if (fill >= 0.f) {
			p.rect({ x, bar.y1 - 5.f, x + w, bar.y1 - 3.f }, glm::vec4(0.1f, 0.14f, 0.18f, 1.f));
			p.rect({ x, bar.y1 - 5.f, x + w * std::clamp(fill, 0.f, 1.f), bar.y1 - 3.f }, c);
		}
		x += w + 22.f;
	};
	divider();
	item("Cycle", std::to_string(m_w.cycle), ui::text);
	divider();
	item("Credits", thousands(me.credits), ui::warn);
	const float hp = float(me.hull) / float(std::max(1, me.maxHull));
	item("Hull", std::to_string(me.hull) + " / " + std::to_string(me.maxHull), hp > 0.6f ? ui::good : hp > 0.3f ? ui::warn : ui::bad, hp);
	item("Hold", std::to_string(me.cargoUsed()) + " / " + std::to_string(me.capacity), ui::text,
		float(me.cargoUsed()) / float(std::max(1, me.capacity)));
	if (const int wing = int(wingOf(m_w, m_w.player).size()); wing > 0)
		item("Wing", std::to_string(wing) + " of " + std::to_string(wingCap(me)), ui::wing);
	divider();
	const std::vector<int> board = leaderboard(m_w);
	const int rank = int(std::find(board.begin(), board.end(), m_w.player) - board.begin()) + 1;
	item("Rank", "#" + std::to_string(rank) + " of " + std::to_string(board.size()), ui::text);
	item("Score", thousands(score(m_w)), ui::cyan);
	if (m_w.research.compiled)
		item("R&D", m_w.handshakeSent ? "handshake sent" : me.handshake ? "handshake loaded" : "handshake ready", ui::good);
	else item("R&D", std::to_string(m_w.research.points) + " / " + std::to_string(kHandshakeGoal), ui::text,
		float(m_w.research.points) / float(kHandshakeGoal));
	if (me.debt > 0) item("Debt", thousands(me.debt), overdue(m_w, me) ? ui::bad : ui::warn);
	if (me.fragments > 0) item("Fragments", std::to_string(me.fragments), ui::bad);

	// the Ranger and the menu, at the right end
	float right = bar.x1 - 10.f;
	if (!battle) {
		const std::string menuLabel = "MENU  Esc";
		const float w = p.textWidth(menuLabel, true) + 20.f;
		if (button(p, { right - w, bar.y0 + 8.f, right, bar.y1 - 8.f }, menuLabel) && !quest) openMenu(Menu::Pause);
		right -= w + 8.f;
		const int points = skillPoints(me);
		const std::string label = "LEVEL " + std::to_string(level(me)) + (points > 0 ? "  +" + std::to_string(points) : "") + "  K";
		const float lw = p.textWidth(label, true) + 20.f;
		if (button(p, { right - lw, bar.y0 + 8.f, right, bar.y1 - 8.f }, label, true, points > 0)) rangerOpen = !rangerOpen;
		right -= lw + 16.f;
	}

	std::string status;
	if (battle)
		status = "Battle at " + m_w.subnets[size_t(battle->subnet)].name;
	else if (me.downTurns > 0) status = "Rebooting: " + count(me.downTurns, "cycle", "cycles");
	else if (me.travelling()) {
		status = "To " + m_w.subnets[size_t(me.destination)].name + ", " + count(me.travelLeft, "cycle", "cycles");
		if (!me.route.empty()) status += ", then " + count(int(me.route.size()), "more jump", "more jumps");
	} else if (me.docked >= 0) status = "Docked at " + m_w.servers[size_t(me.docked)].name;
	else status = "Holding at " + m_w.subnets[size_t(me.subnet)].name;
	const fx::Box st{ x, bar.y0, right, bar.y1 };
	p.pushClip(st);
	if (m_toastTime > 0.f) p.text(st, m_toast, m_toastError ? ui::bad : ui::cyan, fx::Align::Right);
	else p.text(st, status, ui::dim, fx::Align::Right);
	p.popClip();
}

void Hud::hoverCard(fx::Painter& p, const fx::Box& area)
{
	const glm::vec2 mouse = m_in->mouse;
	if (!area.contains(mouse) || overPanel(mouse) || m_map.animating()) return;
	const int i = m_map.pick(m_w, mouse, area);
	hovered = i;
	if (i < 0) return;
	const Subnet& s = m_w.subnets[size_t(i)];
	const Agent& me = m_w.me();

	std::vector<std::pair<std::string, glm::vec4>> lines;
	if (s.deep) lines.push_back({ "Purger territory. Warden Prime runs here.", ui::bad });
	else {
		lines.push_back({ factionName(s.owner), factionColor(s.owner) });
		if (s.quarantined) lines.push_back({ "Quarantined: Purger code holds it", ui::bad });
		else if (s.infection > 0.f) lines.push_back({ "Infected " + std::to_string(int(s.infection * 100.f + 0.5f)) + "%", ui::warn });
		else lines.push_back({ "Clean", ui::good });
	}
	const int swarms = m_w.countIn(i, AgentKind::Purger), rangers = m_w.countIn(i, AgentKind::Ranger) - (me.subnet == i && !me.travelling());
	const int pirates = m_w.countIn(i, AgentKind::Pirate);
	std::string who = count(swarms, "swarm", "swarms") + ", " + count(std::max(0, rangers), "Ranger", "Rangers");
	if (pirates) who += ", " + count(pirates, "black-hat", "black-hats");
	lines.push_back({ who, swarms ? ui::bad : ui::dim });

	// how far: from where the rig is, or from where its jump lands
	std::string how, hint;
	glm::vec4 howColor = ui::cyan;
	if (!me.travelling() && me.subnet == i) how = me.docked >= 0 ? "You are docked here" : "You are here";
	else if (me.travelling()) { how = "Rig in transit"; howColor = ui::dim; }
	else if (m_w.linked(me.subnet, i)) {
		how = "One jump, " + count(jumpTurns(m_w, me.subnet, i, &me), "cycle", "cycles");
		hint = "Right-click to jump";
	} else if (const std::vector<int> route = findRoute(m_w, m_w.player, i); !route.empty()) {
		how = count(int(route.size()), "jump", "jumps") + ", " + count(routeTurns(m_w, m_w.player, route), "cycle", "cycles");
		hint = "Right-click to plot the route";
	} else { how = "No open route"; howColor = ui::bad; }
	lines.push_back({ how, howColor });

	float w = p.textWidth(s.name) + 24.f;
	for (const auto& [t, c] : lines) w = std::max(w, p.textWidth(t, true) + 24.f);
	if (!hint.empty()) w = std::max(w, p.textWidth(hint, true) + 24.f);
	const float h = 30.f + 16.f * float(lines.size()) + (hint.empty() ? 6.f : 28.f);
	fx::Box b{ mouse.x + 18.f, mouse.y + 14.f, mouse.x + 18.f + w, mouse.y + 14.f + h };
	if (b.x1 > area.x1 - 8.f) { b.x0 -= w + 30.f; b.x1 -= w + 30.f; }
	if (b.y1 > area.y1 - 8.f) { b.y0 -= h + 24.f; b.y1 -= h + 24.f; }

	p.roundRect(b, ui::withAlpha(ui::panel, 0.96f), 2.f, ui::plate, 1.f);
	p.rect({ b.x0, b.y0, b.x0 + 2.f, b.y1 }, s.deep ? ui::bad : s.quarantined ? ui::bad : ui::plateHot);
	const fx::Box in{ b.x0 + 12.f, b.y0 + 8.f, b.x1 - 12.f, b.y1 - 8.f };
	float y = in.y0;
	p.text(row(in, y, 20.f), s.name, s.deep ? ui::bad : ui::text);
	y += 22.f;
	for (const auto& [t, c] : lines) {
		p.text(row(in, y, 16.f), t, c, fx::Align::Left, true);
		y += 16.f;
	}
	if (!hint.empty()) {
		p.rect({ in.x0, y + 5.f, in.x1, y + 6.f }, ui::withAlpha(ui::plate, 0.6f));
		p.text(row(in, y + 8.f, 16.f), hint, ui::dim, fx::Align::Left, true);
	}
}

void Hud::subnetPanel(fx::Painter& p, const fx::Box& b)
{
	if (selected < 0 || selected >= int(m_w.subnets.size())) return;
	const Subnet& s = m_w.subnets[size_t(selected)];
	const Agent& me = m_w.me();
	panel(p, b, "Subnet");
	float y = b.y0 + 30.f;
	const fx::Box in = b.inset(10.f);
	p.text(row(in, y, 22.f), s.name, s.deep ? ui::bad : glm::vec4(1.f));
	y += 22.f;
	p.text(row(in, y, 16.f), s.deep ? "Purger territory" : factionName(s.owner), s.deep ? ui::bad : factionColor(s.owner), fx::Align::Left, true);
	y += 22.f;

	// infection bar
	if (!s.deep) {
		p.text(row(in, y, 16.f), s.quarantined ? "Quarantined" : s.infection > 0.f ? "Infection" : "Clean",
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
			const int turns = jumpTurns(m_w, me.subnet, selected, &me);
			const std::string label = "JUMP HERE  (" + std::to_string(turns) + (turns == 1 ? " cycle)" : " cycles)");
			if (button(p, row(in, y, 28.f), label, !busy && me.downTurns == 0, true) && onJump) onJump(selected);
			y += 6.f;
		} else if (const std::vector<int> route = findRoute(m_w, m_w.player, selected); !route.empty()) {
			const int turns = routeTurns(m_w, m_w.player, route);
			const std::string label = "PLOT ROUTE  (" + std::to_string(route.size()) + " jumps, " + std::to_string(turns) + " cycles)";
			if (button(p, row(in, y, 28.f), label, !busy && me.downTurns == 0, true) && onJump) onJump(selected);
			y += 6.f;
		} else {
			p.text(row(in, y, 18.f), "No open route: quarantined subnets in the way", ui::dim, fx::Align::Left, true);
		}
		y += 30.f;
	}
	if (me.travelling() && !me.route.empty() && (selected == me.destination || selected == me.route.back())) {
		const std::string where = m_w.subnets[size_t(me.route.back())].name;
		p.text(row(in, y, 16.f), "Route to " + where + ": " + count(int(me.route.size()), "jump", "jumps") + " after this",
			ui::cyan, fx::Align::Left, true);
		y += 20.f;
		if (button(p, row(in, y, 24.f), "CANCEL ROUTE", !busy)) {
			m_w.me().route.clear();
			toast("Route cancelled. The jump in progress still lands.");
		}
		y += 32.f;
	}

	y = riftBox(p, in, y);

	// servers
	if (!s.servers.empty()) {
		y = section(p, in, y, "Servers");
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
			case ServerKind::RangerNode: what = "wingmen for hire"; break;
			case ServerKind::Exchange: what = "bank, loans, tokens"; break;
			default: break;
			}
			const bool dockable = server.trades || server.kind == ServerKind::Clinic || server.kind == ServerKind::RnD ||
				server.kind == ServerKind::RangerNode || server.kind == ServerKind::Exchange;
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
		p.text(row(in, y, 16.f), "No servers. Something vast answers instead.", ui::bad, fx::Align::Left, true);
		y += 20.f;
	}

	// who is here, above the player's contracts
	const float limit = contractsBox(p, in);
	y += 6.f;
	if (y + 40.f < limit) {
		y = section(p, in, y, "On the scanner");
		for (int id : m_w.agentsIn(selected)) {
			if (y + 16.f > limit) break;
			const Agent& a = m_w.agents[size_t(id)];
			glm::vec4 c = a.kind == AgentKind::Purger ? ui::bad : a.kind == AgentKind::Pirate ? ui::warn : a.kind == AgentKind::Player ? ui::cyan :
				a.kind == AgentKind::Wingman ? ui::wing : ui::good;
			std::string what = a.kind == AgentKind::Player ? "your rig" : a.kind == AgentKind::Ranger ? "Ranger" : a.kind == AgentKind::Pirate ? "black-hat" :
				a.kind == AgentKind::Wingman ? "your wing" : "Purger";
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
		(name == "trace" && k == ServerKind::Darknet && m_w.research.stage >= 3) || (name == "wing" && k == ServerKind::RangerNode) ||
		((name == "bank" || name == "tokens") && k == ServerKind::Exchange);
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
	if (s.trades) tabs.push_back({ "market", "Market" });
	if (s.kind == ServerKind::Hub) tabs.push_back({ "shop", "Shop" });
	if (s.kind == ServerKind::Darknet) tabs.push_back({ "shop", "Black market" });
	if (s.kind == ServerKind::Clinic) tabs.push_back({ "clinic", "Clinic" });
	if (s.kind == ServerKind::RnD) tabs.push_back({ "rnd", "R&D Sandbox" });
	if (s.kind == ServerKind::RangerNode) tabs.push_back({ "wing", "Wing" });
	if (s.kind == ServerKind::Exchange) {
		tabs.push_back({ "bank", "Bank" });
		tabs.push_back({ "tokens", "Tokens" });
	}
	if (s.kind == ServerKind::Hub || s.kind == ServerKind::Darknet) tabs.push_back({ "jobs", "Jobs" });
	if (s.kind == ServerKind::Darknet && m_w.research.stage >= 3) tabs.push_back({ "trace", "Trace" });
	tabs.push_back({ "rig", tabs.size() >= 4 ? "Rig" : "Your rig" });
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
	else if (m_tab == "wing") wingTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "bank") bankTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "tokens") tokensTab(p, body, body.y0 - m_scroll);
	else rigTab(p, body, body.y0 - m_scroll);
	p.popClip();
}

void Hud::marketTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	Server& s = m_w.servers[size_t(me.docked)];
	const float cName = in.x0, cStock = in.x0 + 150.f, cBuy = in.x0 + 198.f, cSell = in.x0 + 240.f, cHold = in.x0 + 282.f,
				cBtn = in.x0 + 316.f;
	auto header = [&](float x, const char* t) { p.text({ x, y, x + 60.f, y + 14.f }, t, ui::label, fx::Align::Left, true); };
	header(cName, "Good");
	header(cStock, "Stock");
	header(cBuy, "Buy");
	header(cSell, "Sell");
	header(cHold, "Hold");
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
			static const char* heads[] = { "Chassis", "Attack suites", "Core modules", "Zero-day relics" };
			y = section(p, in, y, heads[int(it.kind)], it.kind == ShopItem::Kind::Chassis ? "your old one counts in at 60%" : "") - 2.f;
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

	std::snprintf(buf, sizeof buf, "%d of %d mounts", int(me.mounts.size()), c.mounts);
	y = section(p, in, y, "Attack suites", buf) - 2.f;
	for (int i = 0; i < int(me.mounts.size()); ++i) {
		const Mount& m = me.mounts[size_t(i)];
		p.text({ in.x0 + 4.f, y, in.x1 - 170.f, y + 16.f }, std::string(weaponSpec(m.weapon).name) + " " + tierName(m.tier), ui::text, fx::Align::Left, true);
		wearText(m.wear, { in.x1 - 170.f, y, in.x1 - 102.f, y + 16.f });
		if (canSell && sellButton(ShopItem::Kind::Weapon, i, true)) return;
		p.text({ in.x0 + 4.f, y + 15.f, in.x1, y + 30.f }, weaponLine(m.weapon, m.tier), ui::dim, fx::Align::Left, true);
		y += 32.f;
	}
	y += 6.f;
	std::snprintf(buf, sizeof buf, "%d of %d slots", int(me.modules.size()), c.slots);
	y = section(p, in, y, "Core modules", buf) - 2.f;
	for (int i = 0; i < int(me.modules.size()); ++i) {
		const Module& m = me.modules[size_t(i)];
		p.text({ in.x0 + 4.f, y, in.x1 - 170.f, y + 16.f }, std::string(moduleName(m.kind)) + " " + tierName(m.tier), ui::text, fx::Align::Left, true);
		wearText(m.wear, { in.x1 - 170.f, y, in.x1 - 102.f, y + 16.f });
		if (canSell && sellButton(ShopItem::Kind::Module, i, true)) return;
		p.text({ in.x0 + 4.f, y + 15.f, in.x1, y + 30.f }, moduleEffect(m.kind, m.tier), ui::dim, fx::Align::Left, true);
		y += 32.f;
	}
	y += 6.f;
	std::snprintf(buf, sizeof buf, "%d of %d", int(me.relics.size()), kRelicSlots);
	y = section(p, in, y, "Zero-day relics", buf) - 2.f;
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
		y += 22.f;
	}
	if (!wingOf(m_w, m_w.player).empty()) wingRoster(p, in, y + 8.f);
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
	y = section(p, in, y, "Purge corruption") - 4.f;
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

	y = section(p, in, y, "Combat stim") - 4.f;
	std::snprintf(buf, sizeof buf, "+15%% damage and +0.5 speed in battles for %d cycles.", kStimCycles);
	para(buf, ui::dim);
	y += 4.f;
	if (me.stimCycles > 0) p.text({ in.x0, y, in.x1 - 170.f, y + 18.f }, "Active: " + std::to_string(me.stimCycles) + " cycles left", ui::good, fx::Align::Left, true);
	if (button(p, { in.x1 - 160.f, y, in.x1, y + 22.f }, "STIM  (" + thousands(kStimPrice) + " cr)", !busy && me.credits >= kStimPrice)) {
		if (buyStim(m_w, m_w.player, &why)) toast("Stim running");
		else toast(why, true);
	}
	y += 34.f;

	y = section(p, in, y, "OS recompilation") - 4.f;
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
	panel(p, b, "Ranger leaderboard");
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
	panel(p, b, "NetFeed");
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
	panel(p, b, "The war");
	const fx::Box in = b.inset(12.f);
	const Agent& me = m_w.me();
	float y = b.y0 + 30.f;
	int fallen = 0;
	for (const Subnet& s : m_w.subnets) fallen += s.quarantined && !s.deep;
	auto line = [&](const std::string& label, int value, glm::vec4 c) {
		p.text(row(in, y, 16.f), label, ui::dim, fx::Align::Left, true);
		p.text(row(in, y, 16.f), std::to_string(value), c, fx::Align::Right, true);
		y += 17.f;
	};
	line("Subnets quarantined", fallen, fallen ? ui::bad : ui::dim);
	line("Subnets liberated", m_w.subnetsLiberated, m_w.subnetsLiberated ? ui::good : ui::dim);
	line("Swarms deleted, all Rangers", m_w.swarmsDeleted, ui::text);
	line("Your kills and liberations", me.kills + me.liberations, me.kills + me.liberations ? ui::cyan : ui::dim);
	const fx::Box btn{ in.x0, in.y1 - 46.f, in.x1, in.y1 };
	if (button(p, btn, busy ? "THE NETWORK MOVES" : "END TURN   Space", !busy, true) && onEndTurn) onEndTurn();
}

// ---------------------------------------------------------------------------
// battle
// ---------------------------------------------------------------------------

namespace {

glm::vec4 sideColor(const Combatant& c)
{
	if (c.kind == AgentKind::Player) return ui::cyan;
	if (c.kind == AgentKind::Wingman) return ui::wing;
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
	panel(p, b, "Battle");
	const fx::Box in = b.inset(10.f);
	float y = b.y0 + 30.f;
	p.text(row(in, y, 22.f), sn.name, sn.deep ? ui::bad : glm::vec4(1.f));
	y += 22.f;
	p.text(row(in, y, 16.f), bt.raid ? "Black-hat raid" : "Purger incursion", bt.raid ? ui::warn : ui::bad, fx::Align::Left, true);
	y += 24.f;
	auto list = [&](const char* title, const char* note, bool hostiles) {
		y = section(p, in, y, title, note) - 2.f;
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
	list("Your side", "", false);
	y += 8.f;
	list("Hostiles", "click to lock", true);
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
	panel(p, b, "Your rig");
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
	p.text(row(in, y, 16.f), "Target", ui::label, fx::Align::Left, true);
	p.text({ in.x0 + 60.f, y, in.x1, y + 16.f }, targetOk ? bt.units[size_t(me.target)].name : "nearest in range",
		targetOk ? glm::vec4(1.f, 0.85f, 0.4f, 1.f) : ui::dim, fx::Align::Left, true);
	y += 24.f;

	y = section(p, in, y, "Attack suites");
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
	panel(p, b, "Combat log");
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
	p.text(row(in, y, 16.f), "Round " + std::to_string(bt.round + (busy ? 0 : 1)), ui::label, fx::Align::Left, true);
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
