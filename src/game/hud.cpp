#include "game/hud.h"
#include "game/hud_items.h"
#include "game/hud_style.h"

#include "sim/endgame.h"
#include "sim/fitting.h"
#include "sim/finance.h"
#include "sim/wing.h"
#include "sim/skills.h"
#include "sim/standing.h"
#include "sim/offensive.h"
#include "sim/rift.h"
#include "sim/prototypes.h"
#include "sim/salvage.h"
#include "sim/strain.h"
#include "sim/tech.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cr {

namespace {

/// "Corruption 34%: ship systems -8%, -10% at 35%".
std::string corruptionText(const Agent& a)
{
	const int pct = int(a.corruption * 100.f + 1e-3f);
	const int cut = int(std::lround(corruptionPenalty(a.corruption) * 100.f));
	std::string s = "Corruption " + std::to_string(pct) + "%: ";
	s += cut > 0 ? "ship systems -" + std::to_string(cut) + "%" : "no effect yet";
	if (const int next = nextCorruptionStep(a.corruption); next <= 100)
		s += ", -" + std::to_string(int(std::lround(corruptionPenalty(float(next) / 100.f) * 100.f))) + "% at " + std::to_string(next) + "%";
	return s;
}

/// The tougher strains among the swarms in a subnet, for its map label: "Brood, 2 Lancers".
std::string strainMix(const World& w, int subnet)
{
	int n[kStrains] = {};
	for (int id : w.agentsIn(subnet)) {
		const Agent& a = w.agents[size_t(id)];
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime) ++n[int(a.strain)];
	}
	std::string out;
	int shown = 0;
	for (int k = kStrains - 1; k > 0; --k) {	// the rarer strains first; plain swarms go without saying
		if (n[k] == 0) continue;
		if (shown == 2) return out + " +";
		if (!out.empty()) out += ", ";
		std::string name = strainName(Strain(k));
		if (n[k] > 1) {
			const bool es = name.back() == 'x' || name.back() == 'h';	// leeches, hexes
			name = std::to_string(n[k]) + " " + name + (es ? "es" : "s");
		}
		out += name;
		++shown;
	}
	return out;
}

Icon newsIcon(NewsKind k)
{
	switch (k) {
	case NewsKind::War: return Icon::Swarm;
	case NewsKind::Market: return Icon::Market;
	case NewsKind::Ranger: return Icon::Ranger;
	case NewsKind::Player: return Icon::Player;
	case NewsKind::Info: break;
	}
	return Icon::Info;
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
	if (enabled && !m_in->blocked) m_buttons.push_back(b);
	glm::vec4 fill = accent ? (hot ? ui::accentHot : ui::accent) : (hot ? ui::buttonHot : ui::button);
	if (!enabled) fill = glm::vec4(0.035f, 0.055f, 0.075f, 1.f);
	if (held) fill *= glm::vec4(0.8f, 0.8f, 0.8f, 1.f);
	const glm::vec4 edge = !enabled ? glm::vec4(0.1f, 0.15f, 0.19f, 1.f) : hot ? ui::plateHot : accent ? ui::withAlpha(ui::cyan, 0.55f) : ui::plate;
	p.roundRect(b, fill, 2.f, edge, 1.f);
	p.text(b, label, enabled ? ui::text : ui::dim, fx::Align::Center, b.h() < 22.f);
	return enabled && m_in->released && b.contains(m_in->mouse) && b.contains(m_in->pressAt);
}

bool Hud::button(fx::Painter& p, const fx::Box& b, Icon icon, const std::string& label, bool enabled, bool accent)
{
	const bool clicked = button(p, b, std::string(), enabled, accent);
	const bool small = b.h() < 26.f;
	const float s = small ? 13.f : 16.f;
	const float w = s + (label.empty() ? 0.f : 7.f + p.textWidth(label, small));
	const float x = b.x0 + (b.w() - w) * 0.5f;
	const glm::vec4 c = enabled ? ui::text : ui::dim;
	drawIcon(p, icon, { x + s * 0.5f, (b.y0 + b.y1) * 0.5f }, s, c);
	if (!label.empty()) p.text({ x + s + 7.f, b.y0, b.x1, b.y1 }, label, c, fx::Align::Left, small);
	return clicked;
}

void Hud::tip(const fx::Box& b, const std::string& text)
{
	if (!text.empty() && b.contains(m_in->mouse)) m_tip = text;
}

void Hud::drawTip(fx::Painter& p, const fx::Box& area)
{
	if (m_tip.empty() || !m_in) return;
	const glm::vec2 m = m_in->mouse;
	// a long tip wraps at kTipWidth (or the screen's width, if that is less)
	const float most = std::min(kTipWidth, area.w() - 28.f);
	const std::vector<std::string> lines = wrapLines(p, m_tip, most, true);
	float wide = 0.f;
	for (const std::string& line : lines) wide = std::max(wide, p.textWidth(line, true));
	const float lineH = 16.f;
	const float w = wide + 16.f, h = float(lines.size()) * lineH + 6.f;
	fx::Box b{ m.x + 14.f, m.y + 18.f, m.x + 14.f + w, m.y + 18.f + h };
	if (b.x1 > area.x1 - 6.f) { b.x0 = std::max(area.x0 + 6.f, area.x1 - 6.f - w); b.x1 = b.x0 + w; }
	if (b.y1 > area.y1 - 6.f) { b.y0 = m.y - 10.f - h; b.y1 = m.y - 10.f; }
	p.roundRect(b, glm::vec4(0.01f, 0.03f, 0.05f, 0.97f), 2.f, ui::plateHot, 1.f);
	float y = b.y0 + 3.f;
	for (const std::string& line : lines) {
		p.text({ b.x0 + 8.f, y, b.x1 - 8.f, y + lineH }, line, ui::text, fx::Align::Left, true);
		y += lineH;
	}
	m_tip.clear();
}

float Hud::stats(fx::Painter& p, float x, float y, float maxX, const std::vector<Stat>& list)
{
	for (const Stat& st : list) {
		if (x + chipWidth(p, 16.f, st.text) > maxX) break;
		const float x1 = chip(p, x, y, 16.f, st.icon, st.text, st.corrupted ? ui::corrupt : ui::label, st.corrupted ? ui::corrupt : ui::dim);
		tip({ x - 2.f, y, x1 + 2.f, y + 16.f }, st.tip);
		x = x1 + 12.f;
	}
	return x;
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
	m_buttons.clear();
	m_toastBanner = false;
	m_over = false;
	m_frameIn = &in;
	m_blocked = {};
	m_blocked.blocked = true;
	drawScreens(p, area, in);
}

void Hud::drawOver(fx::Painter& p, const fx::Box& area)
{
	if (!m_frameIn) return;
	if (m_over) drawOverScreens(p, area, *m_frameIn);
	if (m_toastBanner) {
		const float w = p.textWidth(m_toast) + 28.f;
		const fx::Box map = mapArea(area);
		const float cx = std::clamp((map.x0 + map.x1) * 0.5f, area.x0 + w * 0.5f, area.x1 - w * 0.5f);
		const fx::Box b{ cx - w * 0.5f, area.y0 + 46.f, cx + w * 0.5f, area.y0 + 74.f };
		p.roundRect(b, glm::vec4(0.01f, 0.03f, 0.05f, 0.94f), 3.f, m_toastError ? ui::bad : ui::withAlpha(ui::cyan, 0.6f), 1.f);
		p.text(b, m_toast, m_toastError ? ui::bad : ui::cyan, fx::Align::Center);
	}
	m_lastButtons.swap(m_buttons);
}

bool Hud::nearButton(glm::vec2 p, float reach, glm::vec2& out) const
{
	if (overButton(p)) return false;	// first: a button listed earlier must not move the point
	float best = reach;
	bool found = false;
	for (const fx::Box& b : m_lastButtons) {
		const glm::vec2 q{ std::clamp(p.x, b.x0, b.x1), std::clamp(p.y, b.y0, b.y1) };
		const float d = glm::length(q - p);
		if (d < best) {
			best = d;
			out = { (b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f };
			found = true;
		}
	}
	return found;
}

bool Hud::overButton(glm::vec2 p) const
{
	for (const fx::Box& b : m_lastButtons)
		if (b.contains(p)) return true;
	return false;
}

void Hud::drawScreens(fx::Painter& p, const fx::Box& area, const UiInput& in)
{
	m_in = &in;
	m_panels.clear();
	if (battle) {
		drawBattle(p, area);
		drawTip(p, area);
		m_lastPanels = m_panels;
		return;
	}
	if (flying()) {
		if (rift) drawRift(p, area);
		else drawSortie(p, area);
		drawSticks(p, area);
		drawTip(p, area);
		m_lastPanels = m_panels;
		return;
	}
	// the title and new-game screens show the map alone behind them
	if (menu == Menu::Title || menu == Menu::NewGame || (menu != Menu::None && m_menuFrom == Menu::Title)) {
		drawMenu(p, area);
		drawTip(p, area);
		m_lastPanels = m_panels;
		return;
	}
	if (selected < 0) selected = m_w.me().travelling() ? m_w.me().destination : m_w.me().subnet;
	// under an open console or a modal the panels draw but take no clicks
	m_ended = m_w.ending != Ending::None;
	m_deciding = !m_ended && m_w.handshakeSent;
	m_restoring = m_w.restore.pending && !quest && !m_ended && !m_deciding;
	m_reporting = m_w.riftReport.pending && !quest && !m_ended && !m_deciding && !m_restoring;
	m_sortieReporting = m_w.sortieReport.pending && !quest && !m_ended && !m_deciding && !m_restoring && !m_reporting;
	m_confirming = !m_w.settled.empty() && !quest && !m_ended && !m_deciding && !m_restoring && !m_reporting && !m_sortieReporting;
	if (quest || m_ended || m_deciding || rangerOpen || m_restoring || m_reporting || m_sortieReporting || m_confirming || menu != Menu::None) m_in = &m_blocked;

	labels(p, area);
	youTag(p, area);
	jobMarkers(p, area);
	topBar(p, area);

	const float top = area.y0 + 52.f;
	const float feedH = kFeedHeight;
	const float bottom = area.y1 - feedH - 22.f;
	subnetPanel(p, subnetBox(area));
	if (m_w.me().docked >= 0)
		dockPanel(p, dockBox(area));
	else {
		// the top five, and a row for you below them when you are not among them
		const std::vector<int> board = leaderboard(m_w);
		const size_t mine = size_t(std::find(board.begin(), board.end(), m_w.player) - board.begin());
		const size_t rows = std::min<size_t>(board.size(), 5) + (mine >= 5 && mine < board.size() ? 1 : 0);
		leaderPanel(p, { area.x1 - 272.f, top, area.x1 - 12.f, std::min(bottom, top + 42.f + 24.f * float(rows)) });
	}
	feedPanel(p, { area.x0 + 12.f, area.y1 - feedH - 12.f, area.x1 - 262.f, area.y1 - 12.f });
	turnPanel(p, { area.x1 - 250.f, area.y1 - feedH - 12.f, area.x1 - 12.f, area.y1 - 12.f });
	m_over = true;	// the rest lies over the panels' windows: drawOver()
}

void Hud::drawOverScreens(fx::Painter& p, const fx::Box& area, const UiInput& in)
{
	hovered = -1;
	if (m_in != &m_blocked) hoverCard(p, area);
	if (quest) {
		m_in = &in;
		consolePanel(p, area);
	}
	if (menu != Menu::None) {
		m_in = &in;
		drawMenu(p, area);
	} else if (m_ended || m_deciding) {
		m_in = &in;
		if (m_ended) endingPanel(p, area);
		else decisionPanel(p, area);
	} else if (m_restoring) {
		m_in = &in;
		restorePanel(p, area);
	} else if (m_reporting) {
		m_in = &in;
		riftReportPanel(p, area);
	} else if (m_sortieReporting) {
		m_in = &in;
		sortieReportPanel(p, area);
	} else if (m_confirming) {
		m_in = &in;
		paidPanel(p, area);
	} else if (rangerOpen && !quest) {
		m_in = &in;
		rangerPanel(p, area);
	}

	priceCard(p, area);
	drawTip(p, area);
	m_lastPanels = m_panels;
}

void Hud::labels(fx::Painter& p, const fx::Box& area)
{
	// A block of lines under each subnet: its name, then what is going on there.
	// Zoomed out, a block keeps only its most pressing line, then only its name
	// (in that line's colour), and gives way altogether where it would collide.
	// The pointed-at and selected subnets always show everything.
	struct Label {
		int subnet = 0;
		std::vector<std::pair<std::string, glm::vec4>> lines;
		int key = -1;		///< the line that stays longest, or -1
		int rank = 0;		///< lower is placed first
		bool selected = false, forced = false, deep = false;
		glm::vec2 below{ 0.f }, above{ 0.f };
	};
	std::vector<Label> all;
	const float lineH = 14.f;
	// window units per metre of floor: how far out the camera is
	float scale = 100.f;
	{
		glm::vec2 a, b;
		const glm::vec3 t = m_map.camera.target;
		if (m_map.project(t, area, a) && m_map.project(t + glm::vec3(1.f, 0.f, 0.f), area, b)) scale = glm::distance(a, b);
	}
	const int detail = scale >= 55.f ? 3 : scale >= 30.f ? 2 : 1;	// a game starts at 31 to 45
	std::vector<std::pair<int, fx::Box>> nodes;	// the platforms on screen, which labels keep off
	for (int i = 0; i < int(m_w.subnets.size()); ++i) {
		const Subnet& s = m_w.subnets[size_t(i)];
		if (!m_w.charted(i)) continue;
		Label l;
		const glm::vec3 pos = m_map.subnetPos(m_w, i);
		if (!m_map.project(pos + glm::vec3(0.f, 0.f, 0.8f), area, l.below) ||
			!m_map.project(pos + glm::vec3(0.f, 0.f, s.deep ? -1.3f : -0.9f), area, l.above))
			continue;
		glm::vec2 c0, c1;
		if (m_map.project(pos, area, c0) && m_map.project(pos + glm::vec3(0.55f, 0.f, 0.f), area, c1)) {
			const float r = glm::distance(c0, c1);
			nodes.push_back({ i, { c0.x - r, c0.y - r * 0.8f, c0.x + r, c0.y + r * 0.8f } });
		}
		l.subnet = i;
		l.deep = s.deep;
		l.selected = i == selected;
		l.forced = l.selected || i == hovered;
		const bool visited = m_w.chart(i) == Chart::Visited || s.deep;
		const glm::vec4 nameColor = s.deep || s.quarantined ? ui::bad
			: l.selected ? glm::vec4(1.f, 0.95f, 0.65f, 1.f) : visited ? ui::text : ui::withAlpha(ui::dim, 0.9f);
		l.lines.push_back({ s.name, nameColor });
		if (!visited) l.lines.push_back({ "uncharted", ui::withAlpha(ui::dim, 0.75f) });
		const int swarms = m_w.countIn(i, AgentKind::Purger);
		if (s.deep) {
			if (m_w.wardenPrime >= 0 && m_w.agents[size_t(m_w.wardenPrime)].alive) l.lines.push_back({ "Warden Prime", ui::bad });
		} else if (swarms > 0) {
			int mark = 1;
			for (int id : m_w.agentsIn(i))
				if (m_w.agents[size_t(id)].kind == AgentKind::Purger) mark = std::max(mark, purgerMark(m_w.agents[size_t(id)]));
			l.lines.push_back({ std::to_string(swarms) + (swarms > 1 ? " swarms" : " swarm") + (mark > 1 ? std::string(", ") + tierName(mark) : ""),
				ui::bad });
			if (const std::string mix = strainMix(m_w, i); !mix.empty()) l.lines.push_back({ mix, ui::withAlpha(ui::bad, 0.8f) });
		} else if (s.quarantined) {
			l.lines.push_back({ "quarantined", ui::warn });
		} else if (s.infection > 0.f) {
			l.lines.push_back({ "infected " + std::to_string(int(s.infection * 100.f + 0.5f)) + "%", ui::warn });
		}
		if (const Offensive* o = offensiveOn(m_w, i)) {
			const int in = o->strikeAt - m_w.cycle;
			l.lines.push_back({ o->launched ? std::string("offensive under way") : in <= 0 ? std::string("strike now")
				: "strike in " + std::to_string(in) + (in == 1 ? " cycle" : " cycles"), glm::vec4(1.f, 0.35f, 0.2f, 1.f) });
		}
		if (const Offensive* o = offensiveFrom(m_w, i))
			l.lines.push_back({ std::to_string(o->size) + (o->size == 1 ? " swarm compiling" : " swarms compiling"),
				glm::vec4(1.f, 0.35f, 0.2f, 1.f) });
		if (s.patched > 0 && !s.quarantined)
			l.lines.push_back({ "patched " + std::to_string(s.patched), ui::good });
		if (m_w.vexCorrin >= 0 && m_w.agents[size_t(m_w.vexCorrin)].alive && m_w.agents[size_t(m_w.vexCorrin)].subnet == i &&
			!m_w.agents[size_t(m_w.vexCorrin)].travelling())
			l.lines.push_back({ "Vex Corrin", ui::warn });
		const int rift = riftIn(m_w, i);
		if (rift >= 0) {
			const int g = m_w.rifts[size_t(rift)].grade;
			const bool carrier = m_w.rifts[size_t(rift)].kind == RiftKind::Carrier;
			l.lines.push_back({ std::string(carrier ? "carrier rift " : "rift ") + gradeName(g) + ", " + riskName(g, riftSkill(m_w.me())),
				ui::gradeColor(g) });
		}
		if (const PacketField* f = fieldIn(m_w, i); f && f->total() > 0)
			l.lines.push_back({ "packets " + std::to_string(f->total()), glm::vec4(0.45f, 0.88f, 0.92f, 1.f) });
		// the most pressing thing here, and how early the label gets its place
		auto find = [&](const char* word) {
			for (size_t k = 1; k < l.lines.size(); ++k)
				if (l.lines[k].first.find(word) != std::string::npos) return int(k);
			return -1;
		};
		int urgency = 9;
		const char* const words[] = { "offensive", "strike", "swarm", "quarantined", "Warden", "Vex", "infected", "rift", "patched" };
		for (int k = 0; k < 9 && l.key < 0; ++k)
			if ((l.key = find(words[k])) >= 0) urgency = k;
		l.rank = i == hovered ? -3 : l.selected ? -2 : i == m_w.me().subnet ? -1 : s.deep ? 0 : 1 + urgency + (visited ? 0 : 1);
		all.push_back(std::move(l));
	}
	std::stable_sort(all.begin(), all.end(), [](const Label& a, const Label& b) { return a.rank < b.rank; });

	std::vector<fx::Box> taken;
	{
		// the "You" plate over the rig
		glm::vec2 at;
		if (m_w.me().alive && m_map.project(m_map.agentPos(m_w, m_w.me().id) + glm::vec3(0.f, 0.55f, 0.f), area, at)) {
			const float w = p.textWidth(m_w.options.handle.empty() ? "You" : m_w.options.handle, true) + 16.f;
			taken.push_back({ at.x - w * 0.5f, at.y - 26.f, at.x + w * 0.5f, at.y - 4.f });
		}
	}
	const auto hits = [](const fx::Box& a, const fx::Box& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; };
	struct Placed {
		fx::Box box;
		std::vector<std::pair<std::string, glm::vec4>> lines;
		bool selected, forced;
	};
	std::vector<Placed> placed;
	for (const Label& l : all) {
		const bool must = l.forced;
		for (int level = must ? 3 : detail; level >= 1; --level) {
			std::vector<std::pair<std::string, glm::vec4>> lines;
			if (level == 3) lines = l.lines;
			else {
				lines.push_back(l.lines[0]);
				if (l.key >= 0 && level == 2) lines.push_back(l.lines[size_t(l.key)]);
				else if (l.key >= 0) lines[0].second = l.lines[size_t(l.key)].second;
			}
			float w = 0.f;
			for (const auto& [t, c] : lines) w = std::max(w, p.textWidth(t, true));
			w += 10.f;
			const float h = lineH * float(lines.size()) + 4.f;
			const fx::Box under{ l.below.x - w * 0.5f, l.below.y, l.below.x + w * 0.5f, l.below.y + h };
			const fx::Box over{ l.above.x - w * 0.5f, l.above.y - h, l.above.x + w * 0.5f, l.above.y };
			const fx::Box* spot = nullptr;
			if (must) spot = l.deep ? &over : &under;
			else
				for (const fx::Box* b : { l.deep ? &over : &under, l.deep ? &under : &over }) {
					const bool clear = std::none_of(taken.begin(), taken.end(), [&](const fx::Box& t) { return hits(*b, t); }) &&
						std::none_of(nodes.begin(), nodes.end(), [&](const auto& n) { return n.first != l.subnet && hits(*b, n.second); });
					if (clear) {
						spot = b;
						break;
					}
				}
			if (!spot) continue;
			taken.push_back(*spot);
			placed.push_back({ *spot, std::move(lines), l.selected, l.forced });
			break;
		}
	}
	// the forced ones were placed first and are drawn last, on top
	for (auto it = placed.rbegin(); it != placed.rend(); ++it) {
		const Placed& l = *it;
		p.roundRect(l.box, glm::vec4(0.005f, 0.012f, 0.022f, l.forced ? 0.85f : 0.6f), 2.f);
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

	// the Ranger's numbers from the left edge; the game's name lives on the start screen
	float x = bar.x0 + 16.f;

	auto divider = [&] {
		p.rect({ x - 10.f, bar.y0 + 9.f, x - 9.f, bar.y1 - 9.f }, ui::plate);
		x += 6.f;
	};
	// an icon and its number; the name of the number is in the tip
	auto item = [&](Icon icon, const std::string& label, const std::string& value, glm::vec4 c, float fill = -1.f) {
		const float s = 17.f;
		drawIcon(p, icon, { x + s * 0.5f, bar.y0 + 20.f }, s, c == ui::text ? ui::label : ui::withAlpha(c, 0.85f));
		const float tx = x + s + 7.f;
		p.text({ tx, bar.y0, tx + 300.f, bar.y1 }, value, c);
		const float vw = p.textWidth(value);
		if (fill >= 0.f) {
			p.rect({ tx, bar.y1 - 7.f, tx + vw, bar.y1 - 5.f }, glm::vec4(0.1f, 0.14f, 0.18f, 1.f));
			p.rect({ tx, bar.y1 - 7.f, tx + vw * std::clamp(fill, 0.f, 1.f), bar.y1 - 5.f }, c);
		}
		tip({ x - 6.f, bar.y0, tx + vw + 6.f, bar.y1 }, label);
		x = tx + vw + 24.f;
	};
	item(Icon::Cycle, "Cycle", std::to_string(m_w.cycle), ui::text);
	item(Icon::Credits, "Credits", thousands(me.credits), ui::warn);
	const float hp = float(me.hull) / float(std::max(1, me.maxHull));
	item(Icon::Hull, "Hull", std::to_string(me.hull) + "/" + std::to_string(me.maxHull), hp > 0.6f ? ui::good : hp > 0.3f ? ui::warn : ui::bad, hp);
	item(Icon::Hold, "Hold: cargo you carry and room for it", std::to_string(me.cargoUsed()) + "/" + std::to_string(me.capacity), ui::text,
		float(me.cargoUsed()) / float(std::max(1, me.capacity)));
	if (me.corruption > 0.f) {
		const int cut = int(std::lround(corruptionPenalty(me.corruption) * 100.f));
		item(Icon::Corruption, corruptionText(me) + ". Weapons, targeting, firewall, engines, evasion, the core and the Auto-Patcher all lose it. A clinic purges it.",
			std::to_string(int(me.corruption * 100.f + 1e-3f)) + "%" + (cut > 0 ? "  -" + std::to_string(cut) + "%" : ""),
			cut > 0 ? ui::corrupt : ui::withAlpha(ui::corrupt, 0.7f), me.corruption);
	}
	if (const int wing = int(wingOf(m_w, m_w.player).size()); wing > 0)
		item(Icon::Wing, "Wingmen, and how many you can lead", std::to_string(wing) + "/" + std::to_string(wingCap(me)), ui::wing);
	divider();
	const std::vector<int> board = leaderboard(m_w);
	const int rank = int(std::find(board.begin(), board.end(), m_w.player) - board.begin()) + 1;
	item(Icon::Rank, "Your place among " + std::to_string(board.size()) + " Rangers", "#" + std::to_string(rank), ui::text);
	item(Icon::Score, "Score", thousands(score(m_w)), ui::cyan);
	if (m_w.research.compiled)
		item(Icon::Research, "R&D: the handshake for Warden Prime",
			m_w.handshakeSent ? "sent" : me.handshake ? "loaded" : "ready", ui::good);
	else item(Icon::Research, "R&D: research toward the handshake for Warden Prime",
		std::to_string(m_w.research.points) + "/" + std::to_string(kHandshakeGoal), ui::text, float(m_w.research.points) / float(kHandshakeGoal));
	if (me.debt > 0) item(Icon::Debt, overdue(m_w, me) ? "Debt, overdue" : "Debt", thousands(me.debt), overdue(m_w, me) ? ui::bad : ui::warn);
	if (me.fragments > 0) item(Icon::Fragment, "Purger code fragments: R&D Sandboxes buy them", std::to_string(me.fragments), ui::bad);
	if (me.cores > 0)
		item(Icon::CarrierCore, "Carrier cores: an R&D Sandbox's prototype lab turns them into Mk IV blueprints", std::to_string(me.cores), ui::carrierCore);

	// the Ranger and the menu, at the right end
	float right = bar.x1 - 10.f;
	if (!battle) {
		const fx::Box mb{ right - 34.f, bar.y0 + 7.f, right, bar.y1 - 7.f };
		if (button(p, mb, Icon::Menu, "") && !quest) openMenu(Menu::Pause);
		tip(mb, "Menu: save, load, quit  (Esc)");
		right -= 34.f + 8.f;
		const int points = skillPoints(me);
		const std::string label = std::to_string(level(me)) + (points > 0 ? "  +" + std::to_string(points) : "");
		const float lw = p.textWidth(label, true) + 44.f;
		const fx::Box lb{ right - lw, bar.y0 + 7.f, right, bar.y1 - 7.f };
		if (button(p, lb, Icon::Level, label, true, points > 0)) rangerOpen = !rangerOpen;
		tip(lb, points > 0 ? "Level " + std::to_string(level(me)) + ": skill points to spend  (K)" : "Level " + std::to_string(level(me)) + ": your skills  (K)");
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
	// a toast too long for the bar (narrow windows, phones) drops below it, as a banner
	m_toastBanner = m_toastTime > 0.f && p.textWidth(m_toast) > st.w() - 8.f;
	if (m_toastTime > 0.f && !m_toastBanner) p.text(st, m_toast, m_toastError ? ui::bad : ui::cyan, fx::Align::Right);
	else p.text(st, status, ui::dim, fx::Align::Right);
	p.popClip();
}

void Hud::youTag(fx::Painter& p, const fx::Box& area)
{
	const Agent& me = m_w.me();
	if (!me.alive) return;
	glm::vec2 at;
	if (!m_map.project(m_map.agentPos(m_w, me.id) + glm::vec3(0.f, 0.55f, 0.f), area, at)) return;
	const std::string name = m_w.options.handle.empty() ? "You" : m_w.options.handle;
	const float t = m_map.time();
	const fx::Box view = mapArea(area).inset(18.f);
	const glm::vec4 c = ui::cyan;
	const float w = p.textWidth(name, true) + 16.f, h = 18.f;
	if (view.contains(at)) {
		// a plate over the rig with a pointer down to it, bobbing a little
		const float bob = 3.f * std::sin(t * 2.4f);
		const glm::vec2 tip{ at.x, at.y - 4.f + bob };
		const fx::Box b{ tip.x - w * 0.5f, tip.y - 8.f - h, tip.x + w * 0.5f, tip.y - 8.f };
		p.triangle({ tip.x - 6.f, b.y1 }, { tip.x + 6.f, b.y1 }, tip, c);
		p.roundRect(b, ui::withAlpha(ui::panel, 0.92f), 2.f, c, 1.5f);
		p.text(b, name, c, fx::Align::Center, true);
		return;
	}
	// out of view: a marker on the map's edge, its arrow toward the rig
	const glm::vec2 centre{ (view.x0 + view.x1) * 0.5f, (view.y0 + view.y1) * 0.5f };
	glm::vec2 d = at - centre;
	const float k = std::min(std::abs(d.x) > 1e-3f ? view.w() * 0.5f / std::abs(d.x) : 1e9f,
		std::abs(d.y) > 1e-3f ? view.h() * 0.5f / std::abs(d.y) : 1e9f);
	const glm::vec2 edge = centre + d * std::min(k, 1.f);
	d = glm::normalize(d);
	const glm::vec2 side{ -d.y, d.x };
	const glm::vec2 tip = edge + d * 2.f, back = edge - d * 14.f;
	p.triangle(tip, back + side * 9.f, back - side * 9.f, c);
	const glm::vec2 lc = back - d * (h * 0.5f + 8.f + std::abs(d.x) * w * 0.5f);
	const fx::Box b{ lc.x - w * 0.5f, lc.y - h * 0.5f, lc.x + w * 0.5f, lc.y + h * 0.5f };
	p.roundRect(b, ui::withAlpha(ui::panel, 0.92f), 2.f, c, 1.5f);
	p.text(b, name, c, fx::Align::Center, true);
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
		if (m_w.chart(i) == Chart::Seen) lines.push_back({ "Uncharted: fly here to map its servers", ui::dim });
		if (const PacketField* f = fieldIn(m_w, i); f && f->total() > 0)
			lines.push_back({ "Lost packets: " + std::to_string(f->total()) + " adrift" + (f->cycles >= 0 ? ", dispersing" : ""),
				glm::vec4(0.45f, 0.88f, 0.92f, 1.f) });
	}
	const int swarms = m_w.countIn(i, AgentKind::Purger), rangers = m_w.countIn(i, AgentKind::Ranger) - (me.subnet == i && !me.travelling());
	const int pirates = m_w.countIn(i, AgentKind::Pirate);
	// who is there: icons and counts, on a row of their own
	std::vector<std::pair<Icon, std::pair<int, glm::vec4>>> who;
	if (swarms) who.push_back({ Icon::Swarm, { swarms, ui::bad } });
	if (rangers > 0) who.push_back({ Icon::Ranger, { rangers, ui::good } });
	if (pirates) who.push_back({ Icon::BlackHat, { pirates, ui::warn } });
	if (s.fleet) who.push_back({ Icon::Daemon, { s.fleet, ui::good } });

	// how far: from where the rig is, or from where its jump lands
	std::string how, hint;
	glm::vec4 howColor = ui::cyan;
	if (!me.travelling() && me.subnet == i) how = me.docked >= 0 ? "You are docked here" : "You are here";
	else if (me.travelling()) {
		how = "Rig in transit";
		howColor = ui::dim;
		if (i == (me.route.empty() ? me.destination : me.route.back())) hint = touch ? "Double-tap to fly on" : "Double-click to fly on";
	}
	else if (m_w.linked(me.subnet, i)) {
		how = "One jump, " + count(jumpTurns(m_w, me.subnet, i, &me), "cycle", "cycles");
		hint = touch ? "Double-tap to fly, hold to plot" : "Double-click to fly, right-click to plot";
	} else if (const std::vector<int> route = findRoute(m_w, m_w.player, i); !route.empty()) {
		how = count(int(route.size()), "jump", "jumps") + ", " + count(routeTurns(m_w, m_w.player, route), "cycle", "cycles");
		hint = touch ? "Double-tap to fly, hold to plot" : "Double-click to fly, right-click to plot";
	} else { how = "No charted route: explore toward it"; howColor = ui::bad; }
	lines.push_back({ how, howColor });

	// its markets, once visited: tier, what each makes and wants
	std::vector<int> markets;
	if (m_w.chart(i) == Chart::Visited)
		for (int sv : s.servers)
			if (m_w.servers[size_t(sv)].trades) markets.push_back(sv);
	float w = p.textWidth(s.name) + 24.f;
	for (int sv : markets) {
		int n = 0;
		for (int g = 0; g < kGoods; ++g) n += marketTrend(m_w.servers[size_t(sv)], Good(g)) != 0;
		w = std::max(w, 24.f + 72.f + 18.f * float(n) + 30.f);
	}
	for (const auto& [t, c] : lines) w = std::max(w, p.textWidth(t, true) + 24.f);
	if (!hint.empty()) w = std::max(w, p.textWidth(hint, true) + 24.f);
	const float h = 30.f + 16.f * float(lines.size()) + (who.empty() ? 0.f : 22.f) + (hint.empty() ? 6.f : 28.f) +
		(markets.empty() ? 0.f : 6.f + 22.f * float(markets.size()));
	fx::Box b{ mouse.x + 18.f, mouse.y + 14.f, mouse.x + 18.f + w, mouse.y + 14.f + h };
	if (b.x1 > area.x1 - 8.f) { b.x0 -= w + 30.f; b.x1 -= w + 30.f; }
	if (b.y1 > area.y1 - 8.f) { b.y0 -= h + 24.f; b.y1 -= h + 24.f; }

	p.roundRect(b, ui::withAlpha(ui::panel, 0.96f), 2.f, ui::plate, 1.f);
	p.rect({ b.x0, b.y0, b.x0 + 2.f, b.y1 }, s.deep ? ui::bad : s.quarantined ? ui::bad : ui::plateHot);
	const fx::Box in{ b.x0 + 12.f, b.y0 + 8.f, b.x1 - 12.f, b.y1 - 8.f };
	float y = in.y0;
	p.text(row(in, y, 20.f), s.name, s.deep ? ui::bad : ui::text);
	y += 22.f;
	for (size_t k = 0; k < lines.size(); ++k) {
		// the counts go in before the last line, how far it is
		if (k + 1 == lines.size() && !who.empty()) {
			float x = in.x0;
			for (const auto& [icon, n] : who) x = chip(p, x, y + 1.f, 18.f, icon, std::to_string(n.first), n.second, ui::text) + 14.f;
			y += 22.f;
		}
		p.text(row(in, y, 16.f), lines[k].first, lines[k].second, fx::Align::Left, true);
		y += 16.f;
	}
	if (!markets.empty()) {
		y += 6.f;
		for (int sv : markets) {
			const Server& m = m_w.servers[size_t(sv)];
			const float x = tierBadge(p, in.x0, y + 1.f, m.tech);
			p.text({ x + 6.f, y, x + 64.f, y + 18.f }, m.kind == ServerKind::Darknet ? "darknet" : tierTitle(m.tech), ui::dim, fx::Align::Left,
				true);
			trendRow(p, in.x0 + 72.f, y + 1.f, m, 16.f);
			y += 22.f;
		}
	}
	if (!hint.empty()) {
		p.rect({ in.x0, y + 5.f, in.x1, y + 6.f }, ui::withAlpha(ui::plate, 0.6f));
		p.text(row(in, y + 8.f, 16.f), hint, ui::dim, fx::Align::Left, true);
	}
}

fx::Box Hud::subnetBox(const fx::Box& area)
{
	return { area.x0 + 12.f, area.y0 + 52.f, area.x0 + 322.f, area.y1 - kFeedHeight - 22.f };
}

fx::Box Hud::subnetBody(const fx::Box& box)
{
	return { box.x0 + 10.f, box.y0 + 30.f, box.x1 - 10.f, box.y1 - 10.f };
}

bool Hud::subnetShown()
{
	if (battle || flying()) return false;
	if (menu == Menu::Title || menu == Menu::NewGame || (menu != Menu::None && m_menuFrom == Menu::Title)) return false;
	if (selected < 0) selected = m_w.me().travelling() ? m_w.me().destination : m_w.me().subnet;
	return selected >= 0 && selected < int(m_w.subnets.size());
}

Hud::Infection Hud::infectionOf(const Subnet& s)
{
	if (s.quarantined) return { Icon::Quarantined, ui::bad };
	if (s.infection > 0.f) return { Icon::Infected, ui::warn };
	return { Icon::Clean, ui::good };
}

glm::vec4 Hud::riskColor(int grade, int skill)
{
	const std::string r = riskName(grade, skill);
	return r == "easy" ? ui::good : r == "fair" ? ui::text : r == "hard" ? ui::warn : ui::bad;
}

Hud::Contact Hud::contactOf(const Agent& a) const
{
	switch (a.kind) {
	case AgentKind::Player: return { Icon::Player, ui::cyan, "Your rig" };
	case AgentKind::Ranger: return { Icon::Ranger, ui::good, "Ranger" };
	case AgentKind::Pirate: return { Icon::BlackHat, ui::warn, "Black-hat" };
	case AgentKind::Wingman: return { Icon::Wing, ui::wing, "Your wingman" };
	case AgentKind::Purger: break;
	}
	return { Icon::Swarm, ui::bad, a.id == m_w.wardenPrime ? std::string("Warden Prime") : std::string(strainSpec(a.strain).role) };
}

namespace {

Icon serverIcon(ServerKind k)
{
	switch (k) {
	case ServerKind::Hub: return Icon::Hub;
	case ServerKind::Darknet: return Icon::Darknet;
	case ServerKind::Clinic: return Icon::Clinic;
	case ServerKind::RnD: return Icon::RnD;
	case ServerKind::RangerNode: return Icon::RangerNode;
	case ServerKind::Exchange: return Icon::Exchange;
	}
	return Icon::Hub;
}

const char* serverServices(ServerKind k)
{
	switch (k) {
	case ServerKind::Hub: return "Market, shop and jobs.";
	case ServerKind::Darknet: return "Black market and jobs.";
	case ServerKind::Clinic: return "Patch bay, stims and recompiling.";
	case ServerKind::RnD: return "Research and overclocking.";
	case ServerKind::RangerNode: return "Wingmen for hire.";
	case ServerKind::Exchange: return "Bank, loans and tokens.";
	}
	return "Services come later.";
}

float midY(const fx::Box& b) { return (b.y0 + b.y1) * 0.5f; }
bool shows(const fx::Box& b) { return b.w() > 0.f; }

/// The grades F to SSS as cells cut like the infection meter's: the rift's filled in
/// its risk colour, the rig's outlined in cyan with a caret under it, and the cells
/// between the two tinted, so the gap reads as a distance.
void gradeLadder(fx::Painter& p, const fx::Box& b, int grade, int skill, const glm::vec4& color)
{
	constexpr int kGrades = kRiftGrades;
	grade = std::clamp(grade, 0, kGrades - 1);
	skill = std::clamp(skill, 0, kGrades - 1);
	const float gap = 2.f, slant = 3.f, h = 16.f;
	const float y0 = b.y0 + 1.f, y1 = y0 + h;
	// each cell as wide as its letters, plus an equal share of the room left
	float widths[kGrades], xs[kGrades], used = slant + gap * float(kGrades - 1);
	for (int i = 0; i < kGrades; ++i) used += widths[i] = p.textWidth(gradeName(i), true) + 5.f;
	const float extra = std::max(0.f, (b.w() - used) / float(kGrades));
	float at = b.x0;
	for (int i = 0; i < kGrades; ++i) {
		widths[i] += extra;
		xs[i] = std::round(at);
		at += widths[i] + gap;
	}
	const int lo = std::min(grade, skill), hi = std::max(grade, skill);
	for (int i = 0; i < kGrades; ++i) {
		const float x = xs[i], w = widths[i];
		const glm::vec2 bl{ x, y1 }, br{ x + w, y1 }, tr{ x + w + slant, y0 }, tl{ x + slant, y0 };
		const bool rift = i == grade, rig = i == skill, between = i > lo && i < hi;
		if (rift || between) {
			const glm::vec4 c = rift ? color : ui::withAlpha(color, 0.22f);
			p.triangle(bl, br, tr, c);
			p.triangle(bl, tr, tl, c);
		}
		if (rig) p.polyline({ bl, br, tr, tl, bl }, ui::cyan, 1.5f);
		else if (!rift) p.polyline({ bl, br, tr, tl, bl }, ui::withAlpha(ui::plate, 0.9f), 1.f);
		const glm::vec4 tc = rift ? glm::vec4(0.02f, 0.04f, 0.07f, 1.f) : rig ? ui::cyan : between ? ui::text : ui::withAlpha(ui::dim, 0.7f);
		p.text({ x + slant * 0.5f, y0, x + w + slant * 0.5f, y1 }, gradeName(i), tc, fx::Align::Center, true);
	}
	const float cx = xs[skill] + widths[skill] * 0.5f + slant * 0.5f;
	p.triangle({ cx, y1 + 2.f }, { cx + 3.5f, y1 + 6.5f }, { cx - 3.5f, y1 + 6.5f }, ui::cyan);
}

/// How much of a subnet the Purgers hold: ten cells, one a tenth, leaning like a
/// plate's cut corner. Empty cells are outlines in the plate's tone. A hub project's
/// meter draws the same way with fewer cells.
void infectionCells(fx::Painter& p, const fx::Box& b, float frac, const glm::vec4& color, int kCells = 10)
{
	const float gap = 3.f, slant = 3.f, h = 8.f;
	const float y0 = std::round(midY(b) - h * 0.5f), y1 = y0 + h;
	const float w = (b.w() - slant - gap * float(kCells - 1)) / float(kCells);
	const glm::vec4 empty = ui::withAlpha(ui::plate, 0.9f);
	for (int i = 0; i < kCells; ++i) {
		const float x = b.x0 + float(i) * (w + gap);
		const float fill = std::clamp(frac * float(kCells) - float(i), 0.f, 1.f);
		const glm::vec2 bl{ x, y1 }, tl{ x + slant, y0 };
		if (fill > 0.f) {
			const glm::vec2 br{ x + w * fill, y1 }, tr{ x + slant + w * fill, y0 };
			p.triangle(bl, br, tr, color);
			p.triangle(bl, tr, tl, color);
		}
		if (fill < 1.f) p.polyline({ bl, { x + w, y1 }, { x + slant + w, y0 }, tl, bl }, empty, 1.f);
	}
}

} // namespace

void Hud::subnetIcon(fx::Painter& p, const std::string& window, const fx::Box& area)
{
	const SubnetWindows& w = subnetWindows;
	// a server row's Dock or Undock button: Subnet.Content.Servers.S<i>.Line.Act
	const size_t at = window.find(".Servers.S");
	if (at != std::string::npos) {
		const int row = std::atoi(window.c_str() + at + 10);
		for (const SubnetWindows::ServerRow& r : w.servers) {
			if (r.row != row) continue;
			const bool docked = m_w.me().docked == r.server;
			drawIcon(p, docked ? Icon::Undock : Icon::Dock, { (area.x0 + area.x1) * 0.5f, midY(area) }, 16.f, r.actOn ? ui::text : ui::dim);
		}
		return;
	}
	const bool recover = window.find(".Recover.") != std::string::npos;
	const bool on = recover ? w.recoverOn : w.goOn;
	// sized as Hud::button sizes an icon: smaller on a short button
	drawIcon(p, recover ? Icon::Packets : w.go, { (area.x0 + area.x1) * 0.5f, midY(area) }, recover ? 13.f : 16.f, on ? ui::text : ui::dim);
}

// under the panel's windows (subnet_screen.cpp): the icons, bars and boxes, and the tips
void Hud::subnetPanel(fx::Painter& p, fx::Box b)
{
	const SubnetWindows& w = subnetWindows;
	if (!w.shown || selected < 0 || selected >= int(m_w.subnets.size())) return;
	const Subnet& s = m_w.subnets[size_t(selected)];
	const Agent& me = m_w.me();
	// the plate is as tall as the column: the map shows below it
	if (w.bottom > b.y0) b.y1 = std::min(b.y1, w.bottom + 10.f);
	panel(p, b, "Subnet");
	// the windows stop at the plate's inside edge, and so does the art under them;
	// what lies past it shows no tips
	const fx::Box body = subnetBody(b);
	p.pushClip(body);
	const UiInput* in = m_in;
	if (!body.contains(m_in->mouse)) m_in = &m_blocked;

	if (shows(w.infection)) {
		const Infection inf = infectionOf(s);
		drawIcon(p, inf.icon, { w.infectionIcon.x0 + 8.f, midY(w.infectionIcon) }, 14.f, inf.color);
		if (shows(w.infectionBar)) {
			infectionCells(p, w.infectionBar, s.infection, inf.color);
			// a quarantine lasts until the meter is empty (detail::spreadAndHeal)
			const std::string pct = std::to_string(int(s.infection * 100.f + 0.5f)) + "%";
			tip(w.infection, s.quarantined ? "Quarantined, " + pct + " infected. Its servers stay offline until Rangers and security daemons clear the meter."
										   : "Infected " + pct + ". A full meter puts the subnet in quarantine.");
		}
	}
	// swarms left alone dig in (strain.h)
	const std::string digTip = "Swarms left alone dig in: every " + std::to_string(kDigEvery) + " cycles with no Ranger, wingman or security daemon here, every "
		"swarm goes up a mark (to Mk IV), and more compile here. The marks stay on the swarms that earned them.";
	if (shows(w.dugIn)) {
		drawIcon(p, Icon::Swarm, { w.dugIcon.x0 + 7.f, midY(w.dugIcon) }, 14.f, ui::bad);
		tip(w.dugIn, "Swarms here: the mark they have dug in to. " + digTip);
	}
	if (shows(w.engage)) {	// the fight the cycle's end would bring (engageRisk)
		drawIcon(p, Icon::Kill, { w.engageIcon.x0 + 8.f, midY(w.engageIcon) }, 14.f, ui::warn);
		std::string t = engageRisk(m_w) == Engage::Sure
			? std::string("The hostiles here fight a rig that ends a cycle undocked beside them. Dock, or jump away, to stay out of it.")
			: "The black-hats here raid a rig that ends a cycle undocked beside them: a " + std::to_string(int(kHatEngageChance * 100.f + 0.5f))
				+ "% chance each cycle. Dock, or jump away, to stay out of it.";
		// the status rows a small screen's fit left out hand their facts to this tip
		if (!shows(w.infection) && !s.deep) {
			const std::string pct = std::to_string(int(s.infection * 100.f + 0.5f)) + "%";
			t += s.quarantined ? " The subnet is quarantined, " + pct + " infected." : s.infection > 0.f ? " The subnet is " + pct + " infected." : " The subnet is clean.";
		}
		if (!shows(w.dugIn) && !s.deep && m_w.countIn(selected, AgentKind::Purger) > 0)
			t += " The swarms here are at " + std::string(tierName(1 + s.dug)) + ".";
		tip(w.engage, t);
	}

	if (const int index = riftIn(m_w, selected); shows(w.rift) && index >= 0) {
		const Rift& rift = m_w.rifts[size_t(index)];
		const glm::vec4 gc = ui::gradeColor(rift.grade);
		p.roundRect(w.rift, glm::vec4(0.12f, 0.03f, 0.18f, 0.9f), 4.f, ui::withAlpha(gc, 0.7f), 1.f);
		// the risk: a word, and the grades with the rift's and the rig's marked
		const int skill = riftSkill(me);
		if (shows(w.riftLadder)) gradeLadder(p, w.riftLadder, rift.grade, skill, riskColor(rift.grade, skill));
		if (shows(w.riftRisk)) {
			const int d = rift.grade - skill;
			std::string t = std::string("Your rig is grade ") + gradeName(skill) + " (the cyan mark): it clears a rift of its own grade about four "
				"times in five. ";
			t += d > 0 ? "This one is " + count(d, "grade", "grades") + " above it." : d < 0 ? "This one is " + count(-d, "grade", "grades") + " below it."
														   : std::string("This one is the same grade.");
			tip(w.riftRisk, t + " Your rig grade comes from your guns, hull and firewall.");
		}
		// what a clear pays: the rift summary's icons, and a tip each with the detail
		const bool carrier = rift.kind == RiftKind::Carrier;
		const RiftCache cache = riftCache(rift.grade);
		const std::string bossShare = std::to_string(int(kRiftBossShare * 100.f + 0.5f)) + "%";
		// the cache is one box with one draw in it: brackets hold its chips together, and
		// stay clear of looking like a button
		if (shows(w.riftCache)) {
			const fx::Box& c = w.riftCache;
			const glm::vec4 edge = ui::withAlpha(carrier ? ui::carrierCore : ui::label, 0.75f);
			const float y0 = c.y0 + 1.5f, y1 = c.y1 - 1.5f, lip = 4.f;
			p.polyline({ { c.x0 + lip, y0 }, { c.x0 + 0.5f, y0 }, { c.x0 + 0.5f, y1 }, { c.x0 + lip, y1 } }, edge, 1.f);
			p.polyline({ { c.x1 - lip, y0 }, { c.x1 - 0.5f, y0 }, { c.x1 - 0.5f, y1 }, { c.x1 - lip, y1 } }, edge, 1.f);
		}
		const bool relicFits = cacheRelicFits(me), moduleFits = cacheModuleFits(me);
		const std::string sold = " sells on the spot for half its price.";
		for (const SubnetWindows::PayCell& c : w.pays) {
			const glm::vec2 at{ c.icon.x0 + 8.f, midY(c.icon) };
			switch (c.kind) {
			case RiftPay::Credits: {
				const int shards = riftShardTotal(rift.grade, rift.kind), keys = carrier ? 0 : cache.credits;
				drawIcon(p, Icon::Credits, at, 15.f, ui::warn);
				std::string t = "Up to " + thousands(shards + keys) + " credits";
				if (keys > 0) t += ": " + thousands(shards) + " in data shards and " + thousands(keys) + " in keys from the cache. ";
				else t += carrier ? " in data shards, half a standard rift's. " : " in data shards. ";
				tip(c.cell, t + (carrier ? "The Carrier" : "The boss") + " carries " + bossShare + (keys > 0 ? " of the shards." : " of them."));
				break;
			}
			case RiftPay::Xp:
				drawIcon(p, Icon::Level, at, 15.f, ui::label);
				tip(c.cell, std::to_string(riftXp(rift.grade)) + " experience for a clear.");
				break;
			case RiftPay::Relic:
				drawIcon(p, Icon::Relic, at, 15.f, relicFits ? ui::text : ui::warn);
				tip(c.cell, (cache.both ? std::string("The cache holds a Zero-Day Relic.")
										: std::to_string(int(cache.relicOdds * 100.f + 0.5f)) + "% chance that the cache holds a Zero-Day Relic. Otherwise it holds a module.") +
								(relicFits ? "" : " Your rig has no free relic slot, so the relic" + sold));
				break;
			case RiftPay::Module:
				drawIcon(p, Icon::Module, at, 15.f, moduleFits ? ui::text : ui::warn);
				tip(c.cell, std::string(cache.both ? "The cache also holds a " : "With no relic, the cache holds a ") + tierName(cache.moduleMark) + " module." +
								(moduleFits ? " It fits itself into a free slot." : " Your rig has no free module slot, so the module" + sold));
				break;
			case RiftPay::Cores:
				drawIcon(p, Icon::CarrierCore, at, 15.f, ui::carrierCore);
				tip(c.cell, count(riftCores(rift.grade), "carrier core", "carrier cores") + " from the Carrier's bay. An R&D Sandbox's prototype lab turns "
								"them into Mk IV blueprints and the Leviathan chassis.");
				break;
			}
		}
		if (shows(w.riftTop))
			tip(w.riftTop, carrier ? "A Carrier daemon waits behind its escorts: a mothership behind two shield layers that reboot after a break. In turn "
									 "it launches drones, fires a ring of shots, sends out a shockwave with gaps in it and looses homing rockets. "
									 "Logic-bombs hit its shields twice as hard."
								   : "Rogue security daemons come in waves, and a boss guards the last one. Higher grades hold tougher daemons and "
									 "more waves, and pay more. New rifts open near your rig grade, and the war pushes them up over time.");
	}

	if (shows(w.packets)) {
		p.roundRect(w.packets, glm::vec4(0.02f, 0.1f, 0.12f, 0.9f), 4.f, ui::withAlpha(ui::data, 0.6f), 1.f);
		if (shows(w.packetsIcon)) drawIcon(p, Icon::Packets, { w.packetsIcon.x0 + 8.f, midY(w.packetsIcon) }, 14.f, ui::data);
		const PacketField* field = fieldIn(m_w, selected);
		for (const SubnetWindows::HaulCell& h : w.haul) {
			// the kind, who pays most for it, and what else it is good for
			const Salvage k = Salvage(h.kind);
			drawSalvage(p, k, { h.icon.x0 + 10.f, midY(h.icon) }, 20.f);
			Server buyer;
			buyer.kind = bestBuyer(k);
			std::string who = serverKindName(buyer.kind);
			who += who.back() == 'x' ? "es" : "s";
			std::string t = std::string(salvageName(k)) + ". " + who + " pay most: " + count(salvagePrice(buyer, k), "credit", "credits") + " each.";
			if (k == Salvage::FirmwareShards) t += " An R&D Sandbox analyses " + std::to_string(kShardsPerPoint) + " into a research point.";
			if (k == Salvage::GhostFrames) t += " An R&D Sandbox analyses " + std::to_string(kGhostsPerPoint) + " into a research point.";
			tip(h.cell, t);
		}
		// the same plan the panel's lines came from: the hold, the field's time, the trip here
		const RecoveryPlan plan = field ? recoveryPlan(me, *field, std::max(0, w.packetsAway)) : RecoveryPlan{};
		const bool some = field && plan.units > 0 && plan.units < field->total();
		// which of the two limits cut the plan short
		const std::string limit = !some ? std::string()
			: plan.units == me.capacity - me.cargoUsed() ? " Your hold has room for " + std::to_string(plan.units) + " of these " + std::to_string(field->total()) + "."
			: " The field disperses before you could take more than " + std::to_string(plan.units) + ".";
		// a row the small screen's fit left out hands its number to the tip above or below it
		if (shows(w.packetsTop) && field)
			tip(w.packetsTop, std::string(field->cycles < 0 ? "Raw salvage, to sell or analyse. This field stays until someone captures it."
															: "Raw salvage, to sell or analyse. Debris and crashed transfers disperse: capture them before the count runs out.") +
				(shows(w.packetsWorth) ? std::string() : " Worth about " + thousands(fieldValue(*field)) + " credits at base prices."));
		if (shows(w.packetsWorth) && field) {
			drawIcon(p, Icon::Credits, { w.packetsWorthIcon.x0 + 8.f, midY(w.packetsWorthIcon) }, 15.f, ui::warn);
			tip(w.packetsWorth, "Worth about " + thousands(fieldValue(*field)) + " credits at base prices" +
				(some ? "; your take, about " + thousands(plan.worth) : std::string()) + ". Some servers pay more for one kind.");
		}
		if (shows(w.recover) && field)
			tip(w.recover, "Pulls " + std::to_string(recoveryRate(me)) + " packets a cycle into the hold while you stay. A Data Siphon pulls more." + limit +
				(w.recoverEngage == Engage::Sure ? " The rig undocks first, and the hostiles here will engage it: the fight stops the capture."
				 : w.recoverEngage == Engage::Maybe ? " The rig undocks first, and the black-hats here may raid it: a fight stops the capture."
				 : w.recoverUndocks ? " The rig undocks first." : "") +
				(shows(w.packetsTop) || field->cycles < 0 ? std::string() : " The field disperses in " + count(field->cycles, "cycle", "cycles") + "."));
		// from afar the note's own words carry a flag; the tip explains a plan
		if (shows(w.packetsNote) && w.packetsAway >= 0 && plan.units > 0)
			tip(w.packetsNote, "Once there, the rig pulls " + std::to_string(recoveryRate(me)) + " packets a cycle into the hold. A Data Siphon pulls more." + limit);
	}

	for (const fx::Box& r : w.rules) p.rect({ r.x0, midY(r), r.x1, midY(r) + 1.f }, ui::withAlpha(ui::plate, 0.6f));

	for (const SubnetWindows::ServerRow& r : w.servers) {
		const Server& server = m_w.servers[size_t(r.server)];
		const bool docked = me.docked == r.server;
		drawIcon(p, serverIcon(server.kind), { r.icon.x0 + 10.f, midY(r.icon) }, 17.f, docked ? ui::cyan : ui::label);
		if (server.trades) tierBadge(p, r.badge.x0 + 6.f, r.badge.y0, server.tech);
		// a hub's project, on its own line: the goods it asks for, how far along it is, and the
		// tier it leads to. The price card says the rest (the percent, what a finished one makes).
		bool onNeeds = false;
		if (server.project >= 0 && shows(r.dev)) {
			const ProjectSpec& pr = projectSpec(server.project);
			const glm::vec4 col = pr.tierChange > 0 ? ui::tierColor(server.tech + 1) : ui::cyan;
			// a good the hub makes feeds the work from its own stock: the hub sells it, so the
			// line and the tip leave it out of what to bring (projectWants)
			std::string asked, made, carried;
			for (Good g : pr.needs) {
				std::string& to = projectNeeds(server, g) ? asked : made;
				to += std::string(to.empty() ? "" : " and ") + goodName(g);
			}
			float x = r.goods.x0 + 10.f;
			for (Good g : projectWants(server)) {
				drawGood(p, g, { x, r.goods.y0 + 8.f }, 16.f);
				// the cyan mark, as on the rift's ladder: the rig carries some of what the hub asks for
				if (const int have = me.cargo[size_t(g)]; have > 0) {
					p.triangle({ x, r.goods.y0 + 17.f }, { x + 3.5f, r.goods.y0 + 21.f }, { x - 3.5f, r.goods.y0 + 21.f }, ui::cyan);
					carried += std::string(carried.empty() ? " You carry " : " and ") + std::to_string(have) + " " + goodName(g);
				}
				x += 22.f;
			}
			if (!carried.empty()) carried += ".";
			onNeeds = r.goods.contains(m_in->mouse);
			const std::string pay = " to build it: the builders share a payout when it is done.";
			tip(r.goods, (made.empty() ? "Needs " + asked + ". Sell them here" + pay
				: asked.empty() ? "The hub makes the " + made + " this takes itself: it builds without deliveries."
				: "Needs " + asked + "; the hub makes the " + made + " itself. Sell some here" + pay) +
				(server.starved >= kStarveCycles / 2 ? " It is going short." : "") + carried);
			infectionCells(p, r.meter, std::clamp(float(server.progress) / float(pr.goal), 0.f, 1.f), col, 6);
			if (shows(r.next)) {	// flush with the row's right edge, where the Dock button ends
				const float bw = p.textWidth("T" + std::to_string(server.tech + 1), true) + 10.f;
				tierBadge(p, r.next.x1 - bw - 1.f, r.next.y0, server.tech + 1);
			}
		}
		if (shows(r.act)) tip(r.act, docked ? "Undock" : s.quarantined ? "Quarantined: no docking" : "Dock at " + server.name);
		// a market: its price card on hover, over the name and the project line (the needed
		// goods and the button have tips of their own). Other servers: what they offer.
		const float cardEnd = shows(r.act) ? r.act.x0 - 4.f : r.line.x1;
		const bool onLine = fx::Box{ r.line.x0, r.line.y0, cardEnd, r.line.y1 }.contains(m_in->mouse);
		const bool onDev = shows(r.dev) && r.dev.contains(m_in->mouse) && !onNeeds;
		if (server.trades && (onLine || onDev)) {
			m_priceServer = r.server;
			m_priceAt = { b.x1 + 8.f, r.line.y0 };
		} else if (!server.trades) {
			tip({ r.line.x0, r.line.y0, cardEnd, r.line.y1 }, serverServices(server.kind));
		}
	}

	if (shows(w.daemons)) {
		drawIcon(p, Icon::Daemon, { w.daemonsIcon.x0 + 8.f, midY(w.daemonsIcon) }, 14.f, ui::good);
		tip(w.daemons, "Coalition security daemons guard this subnet. While any defender is here, swarms cannot dig in further.");
	}
	for (const SubnetWindows::ScanRow& r : w.scan) {
		// one rig, or every swarm of a strain and mark: their hulls as one bar
		int hull = 0, maxHull = 0;
		const Agent* first = nullptr;
		for (int id : r.agents) {
			if (id < 0 || id >= int(m_w.agents.size())) continue;
			const Agent& a = m_w.agents[size_t(id)];
			if (!first) first = &a;
			hull += std::max(0, a.hull);
			maxHull += a.maxHull;
		}
		if (!first) continue;
		const Agent& a = *first;
		const Contact c = contactOf(a);
		// a swarm's icon takes its strain's neon, as its dot on the map and its units in a battle do
		const bool strain = a.kind == AgentKind::Purger && a.id != m_w.wardenPrime;
		drawIcon(p, c.icon, { r.icon.x0 + 8.f, midY(r.icon) }, 14.f, strain ? ui::strainColor(int(a.strain)) : c.color);
		// a whole hull stays quiet; a hurt one lights up
		const float hp = float(hull) / float(std::max(1, maxHull));
		const glm::vec4 hc = hp >= 0.999f ? ui::withAlpha(ui::good, 0.3f) : hp > 0.6f ? ui::good : hp > 0.3f ? ui::warn : ui::bad;
		bar(p, { r.hull.x0, r.hull.y0 + 8.f, r.hull.x1, r.hull.y0 + 11.f }, hp, hc);
		const bool many = r.agents.size() > 1;
		// a swarm's tip opens with its mark, which the row shows only when it differs from the subnet's
		std::string t = a.kind != AgentKind::Purger ? c.what + "." : std::string(tierName(purgerMark(a))) + ". " + (a.id != m_w.wardenPrime ? c.what : c.what + ".");
		t += " Hull " + std::to_string(hull) + " of " + std::to_string(maxHull) + (many ? " between them." : ".");
		// what deleting a swarm pays (strain.h)
		if (a.kind == AgentKind::Purger && a.id != m_w.wardenPrime)
			t += std::string(" Deleting ") + (many ? "each" : "it") + " pays " + count(purgerBounty(a), "credit", "credits") + ".";
		tip(r.row, t);
	}

	for (const SubnetWindows::ContractRow& r : w.contracts) {
		const int index = findContract(m_w, r.contract);
		if (index < 0) continue;
		const Contract& c = m_w.contracts[size_t(index)];
		const ContractOutlook& o = r.outlook;
		// a contract that leads to the subnet in view stays lit; another lights under the
		// cursor, and a click selects where it leads
		const fx::Box lit{ r.row.x0 - 4.f, r.row.y0, r.row.x1 + 4.f, r.row.y1 };
		const bool there = o.subnet >= 0 && o.subnet == selected;
		const bool hot = o.subnet >= 0 && !there && !m_in->blocked && r.row.contains(m_in->mouse);
		if (there) p.rect(lit, glm::vec4(0.1f, 0.35f, 0.4f, 0.4f));
		else if (hot) p.rect(lit, ui::withAlpha(ui::cyan, m_in->down && r.row.contains(m_in->pressAt) ? 0.16f : 0.1f));
		p.diamond({ r.row.x0 + 4.f, r.row.y0 + 12.f }, 4.f, ui::cyan);	// the mark its subnet wears on the map, beside the title
		drawIcon(p, Icon::Credits, { r.payIcon.x0 + 8.f, midY(r.payIcon) }, 14.f, ui::warn);
		std::string t = contractTip(m_w, c, o);
		if (o.subnet >= 0 && !there) t += " Click to select " + m_w.subnets[size_t(o.subnet)].name + ".";
		tip(r.row, t);
		const int pay = jobPay(m_w, m_w.me(), c);
		tip(r.pay, "Pays " + thousands(pay) + " credits when done." +
			(pay != c.reward ? " Posted at " + thousands(c.reward) + "; your standing with the poster makes it " + thousands(pay) + "." : std::string()));
		if (hot && m_in->released && r.row.contains(m_in->pressAt)) selected = o.subnet;
	}
	p.popClip();
	m_in = in;

	if (!m_in->blocked) m_buttons.insert(m_buttons.end(), w.buttons.begin(), w.buttons.end());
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
		((name == "bank" || name == "tokens") && k == ServerKind::Exchange) || name == "salvage";
	if (!ok) return false;
	m_tab = name;
	m_tabServer = me.docked;
	m_scroll = 0.f;
	return true;
}

fx::Box Hud::dockBox(const fx::Box& area)
{
	return { area.x1 - 484.f, area.y0 + 52.f, area.x1 - 12.f, area.y1 - kFeedHeight - 22.f };
}

fx::Box Hud::dockBody(const fx::Box& dock)
{
	const fx::Box in = dock.inset(10.f);
	return { in.x0, dock.y0 + 66.f, in.x1, in.y1 };	// under the tabs
}

std::vector<std::pair<std::string, std::string>> Hud::dockTabs()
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
	if (salvageBought(s) || std::any_of(me.salvage.begin(), me.salvage.end(), [](int n) { return n > 0; }))
		tabs.push_back({ "salvage", "Salvage" });
	tabs.push_back({ "rig", tabs.size() >= 4 ? "Rig" : "Your rig" });
	if (m_tabServer != me.docked || std::none_of(tabs.begin(), tabs.end(), [&](const auto& t) { return t.first == m_tab; })) {
		m_tab = tabs.front().first;
		m_tabServer = me.docked;
		m_scroll = 0.f;
	}

	return tabs;
}

bool Hud::marketShown()
{
	if (battle || flying() || m_w.me().docked < 0) return false;
	if (menu == Menu::Title || menu == Menu::NewGame || (menu != Menu::None && m_menuFrom == Menu::Title)) return false;
	dockTabs();
	return m_tab == "market";
}

bool Hud::shopShown()
{
	if (battle || flying() || m_w.me().docked < 0) return false;
	if (menu == Menu::Title || menu == Menu::NewGame || (menu != Menu::None && m_menuFrom == Menu::Title)) return false;
	dockTabs();
	return m_tab == "shop";
}

bool Hud::panelsBlocked() const
{
	return quest || rangerOpen || menu != Menu::None || m_w.ending != Ending::None || m_w.handshakeSent || m_w.restore.pending ||
		m_w.riftReport.pending || m_w.sortieReport.pending || !m_w.settled.empty();
}

void Hud::dockPanel(fx::Painter& p, const fx::Box& b)
{
	const Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	const auto tabs = dockTabs();

	panel(p, b, s.name.c_str());
	const fx::Box in = b.inset(10.f);
	float x = in.x0;
	const float ty = b.y0 + 30.f;
	auto tabIcon = [](const std::string& id) {
		if (id == "market") return Icon::Market;
		if (id == "shop") return Icon::Shop;
		if (id == "clinic") return Icon::Clinic;
		if (id == "rnd") return Icon::RnD;
		if (id == "wing") return Icon::Wing;
		if (id == "bank") return Icon::Bank;
		if (id == "tokens") return Icon::Tokens;
		if (id == "jobs") return Icon::Jobs;
		if (id == "trace") return Icon::Trace;
		if (id == "salvage") return Icon::Packets;
		return Icon::Rig;
	};
	for (const auto& [id, label] : tabs) {
		const bool on = id == m_tab;
		const float w = on ? p.textWidth(label, true) + 44.f : 34.f;
		const fx::Box t{ x, ty, x + w, ty + 26.f };
		if (on) {
			p.roundRect(t, ui::accent, 3.f, ui::edge, 1.f);
			drawIcon(p, tabIcon(id), { t.x0 + 17.f, t.y0 + 13.f }, 15.f, ui::text);
			p.text({ t.x0 + 30.f, t.y0, t.x1, t.y1 }, label, ui::text, fx::Align::Left, true);
		} else {
			if (button(p, t, tabIcon(id), "")) {
				m_tab = id;
				m_scroll = 0.f;
			}
			tip(t, label);
		}
		x += w + 5.f;
	}
	if (button(p, { in.x1 - 96.f, ty, in.x1, ty + 26.f }, Icon::Undock, "Undock", !busy)) {
		orderUndock(m_w, m_w.player);
		return;
	}
	const fx::Box body = dockBody(b);
	p.pushClip(body);
	if (m_tab == "market") marketArt(p, body);
	else if (m_tab == "shop") shopArt(p, body);
	else if (m_tab == "clinic") clinicTab(p, body, body.y0);
	else if (m_tab == "jobs") jobsTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "rnd") rndTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "trace") traceTab(p, body, body.y0);
	else if (m_tab == "wing") wingTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "bank") bankTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "tokens") tokensTab(p, body, body.y0 - m_scroll);
	else if (m_tab == "salvage") salvageTab(p, body, body.y0 - m_scroll);
	else rigTab(p, body, body.y0 - m_scroll);
	p.popClip();
}

// under the market's windows (market_screen.cpp): the badge, the standing line,
// the goods' icons and trends, the padlocks and the tips
int Hud::priceMark(const Agent& me, const Server& s, int good, bool sale)
{
	if (isSalvage(good)) return 0;
	const Good g = Good(good);
	if (!sale) return float(buyPriceFor(me, s, g)) <= 0.85f * float(goodBasePrice(g)) ? 1 : 0;
	const int have = me.cargo[size_t(good)], paid = have > 0 ? me.costBasis[size_t(good)] / have : 0;
	const int price = sellPriceFor(me, s, g);
	return paid <= 0 || price == paid ? 0 : price > paid ? 1 : -1;
}

void Hud::marketArt(fx::Painter& p, const fx::Box& body)
{
	// tips and clicks only for what shows: scrolled-out rows lie under the tabs
	const UiInput* in = m_in;
	if (!body.contains(m_in->mouse)) m_in = &m_blocked;
	const MarketWindows& w = marketWindows;
	const Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	if (w.badge.w() > 0.f) {
		tierBadge(p, w.badge.x0, w.badge.y0, s.tech);
		if (s.project >= 0) {
			const ProjectSpec& pr = projectSpec(s.project);
			std::string wanted;	// what the hub cannot make for the work itself
			for (Good g : projectWants(s)) wanted += (wanted.empty() ? "" : " and ") + std::string(goodName(g));
			tip(w.title, std::string(pr.blurb) + (wanted.empty() ? std::string()
				: " Sell it " + wanted + ": whoever supplies a quarter of the work, you or an AI Ranger, earns a bonus."));
		}
	}
	if (w.standing.w() > 0.f) standingLine(p, w.standing, w.standing.y0);

	for (const fx::Box& r : w.rules) p.rect({ r.x0, (r.y0 + r.y1) * 0.5f, r.x1, (r.y0 + r.y1) * 0.5f + 1.f }, glm::vec4(0.13f, 0.28f, 0.35f, 1.f));

	// the cargo in sections, framed in their own colour (amber when full); what the
	// selected row would add or take is faint
	if (w.cargo.w() > 0.f && me.capacity > 0) {
		const fx::Box& b = w.cargo;
		int moving = 0;
		if (market.good >= 0) {
			const int units = chipUnits(market.selling ? market.sellChip : market.buyChip);
			if (isSalvage(market.good)) moving = quoteSalvage(m_w, m_w.player, Salvage(market.good - kGoods), units).qty;
			else moving = (market.selling ? quoteSell(m_w, m_w.player, Good(market.good), units)
				: quoteBuy(m_w, m_w.player, Good(market.good), units)).qty;
		}
		const glm::vec4 col = me.cargoUsed() >= me.capacity ? ui::warn : ui::cyan;
		const fx::Box frame{ b.x0, b.y0 - 2.f, b.x1, b.y1 + 2.f };
		p.roundRect(frame, glm::vec4(0.022f, 0.05f, 0.075f, 1.f), 1.f, col, 1.f);
		const int sections = std::min(me.capacity, 40);	// a unit each, until a big hold needs them shared
		auto count = [&](int units) { return units <= 0 ? 0 : std::max(1, std::min(units, me.capacity) * sections / me.capacity); };
		const int used = me.cargoUsed();
		const int kept = count(market.selling ? used - moving : used), all = count(market.selling ? used : used + moving);
		const float x0 = frame.x0 + 2.f, step = (frame.w() - 3.f) / float(sections);
		for (int i = 0; i < all; ++i)
			p.rect({ x0 + float(i) * step, frame.y0 + 2.f, x0 + float(i + 1) * step - 1.f, frame.y1 - 2.f }, i < kept ? col : ui::withAlpha(col, 0.35f));
		if (m_in->pressAt.x > -1e3f) tip({ b.x0, b.y0 - 4.f, b.x1, b.y1 + 4.f }, "Cargo " + std::to_string(me.cargoUsed()) + " of " + std::to_string(me.capacity));
	}

	for (const MarketWindows::Row& r : w.rows) {
		const bool salvage = isSalvage(r.good);
		const Good g = Good(salvage ? 0 : r.good);
		const bool picked = market.good == r.good && market.selling == r.selling;
		if (picked) p.roundRect(r.row, glm::vec4(0.04f, 0.1f, 0.14f, 1.f), 2.f, ui::cyan, 1.f);
		else if (r.line.contains(m_in->mouse)) p.rect(r.line, glm::vec4(0.1f, 0.25f, 0.3f, 0.35f));
		const float mid = (r.line.y0 + r.line.y1) * 0.5f;
		if (salvage) drawSalvage(p, Salvage(r.good - kGoods), { r.icon.x0 + 16.f, mid }, 32.f);
		else drawGood(p, g, { r.icon.x0 + 16.f, mid }, 32.f);
		const int trend = salvage ? 0 : marketTrend(s, g);
		if (trend != 0) {
			const glm::vec2 c{ r.icon.x1 + 8.f + p.textWidth(goodName(g), true) + 10.f, mid };
			const glm::vec4 col = trend > 0 ? glm::vec4(0.4f, 1.f, 0.55f, 1.f) : glm::vec4(1.f, 0.7f, 0.3f, 1.f);
			if (trend > 0) p.triangle({ c.x, c.y - 4.f }, { c.x + 4.f, c.y + 3.f }, { c.x - 4.f, c.y + 3.f }, col);
			else p.triangle({ c.x - 4.f, c.y - 3.f }, { c.x + 4.f, c.y - 3.f }, { c.x, c.y + 4.f }, col);
		}
		// no tip over an open row's buttons, or where a drag came to rest
		if (picked || m_in->pressAt.x < -1e3f) {
		} else if (salvage) {	// the two a Sandbox wants: say so before they go
			if (Salvage(r.good - kGoods) == Salvage::FirmwareShards || Salvage(r.good - kGoods) == Salvage::GhostFrames)
				tip(r.line, "R&D Sandboxes pay more, or turn it into research");
		} else if (goodContraband(g)) tip(r.line, "Contraband: only darknet relays and Proxy-Guild hubs trade it");
		else {
			// the row's own words, then what the price's colour says (priceMark)
			std::string t = projectNeeds(s, g) ? "Its project needs this: it pays well, and your sales count toward the work."
				: trend > 0 ? "Made here: stock grows each cycle." : trend < 0 ? "Wanted here: stock runs down each cycle." : "";
			if (const int mark = priceMark(me, s, r.good, r.selling); mark != 0) {
				const int have = me.cargo[size_t(r.good)];
				t += std::string(t.empty() ? "" : " ") + (!r.selling ? "Green price: a bargain, well under the usual " + std::to_string(goodBasePrice(g)) + "."
					: std::string(mark > 0 ? "Green price: above" : "Red price: below") + " the " + std::to_string(me.costBasis[size_t(r.good)] / have) + " a unit you paid.");
			}
			if (!t.empty()) tip(r.line, t);
		}
		if (!m_in->blocked && mid > body.y0 && mid < body.y1) {
			m_buttons.push_back(r.line);
			if (m_in->released && r.line.contains(m_in->mouse) && r.line.contains(m_in->pressAt)) {
				market.good = picked ? -1 : r.good;
				market.selling = r.selling;
				market.reveal = !picked;
			}
		}
	}
	m_in = in;
	if (!m_in->blocked) m_buttons.insert(m_buttons.end(), w.buttons.begin(), w.buttons.end());
	if (w.overflow > 0.f) {	// there is more: where this view sits in it
		p.popClip();	// the mark sits in the panel's margin, beside the body
		const float whole = body.h() + w.overflow;
		const float y0 = body.y0 + body.h() * w.scroll / whole;
		p.rect({ body.x1 + 4.f, body.y0, body.x1 + 6.f, body.y1 }, ui::withAlpha(ui::plate, 0.4f));
		p.rect({ body.x1 + 4.f, y0, body.x1 + 6.f, y0 + body.h() * body.h() / whole }, ui::plateHot);
		p.pushClip(body);
	}
}

namespace {

} // namespace

std::string itemName(const ShopItem& it)
{
	switch (it.kind) {
	case ShopItem::Kind::Chassis: return std::string(chassisSpec(it.id).name) + " chassis";
	case ShopItem::Kind::Weapon: return std::string(weaponSpec(Weapon(it.id)).name) + " " + tierName(it.tier);
	case ShopItem::Kind::Module: return std::string(moduleName(ModuleKind(it.id))) + " " + tierName(it.tier);
	case ShopItem::Kind::Relic: return std::string(relicName(Relic(it.id))) + " (relic)";
	case ShopItem::Kind::Core: return std::string("Energy core ") + tierName(it.tier);
	}
	return "?";
}

namespace {

/// An angle in whole degrees, for the turn rates and firing arcs.
int degrees(float radians) { return int(std::lround(radians * 57.2958f)); }

std::string chassisLine(const ChassisSpec& c)
{
	char buf[180];
	std::snprintf(buf, sizeof buf, "hull %d  hold %d  %d mounts  %d slots  speed %.1f  turn %d  core up to %s", c.hull, c.capacity,
		c.mounts, c.slots, c.speed, degrees(c.turn), tierName(c.core));
	return buf;
}

std::string weaponLine(Weapon w, int tier)
{
	const WeaponSpec& s = weaponSpec(w);
	const Mount m{ w, tier };
	char buf[160];
	std::snprintf(buf, sizeof buf, "dmg %d  range %.0f  %d%% acc  %d energy%s%s", weaponDamage(m), s.range,
		int(weaponAccuracy(m) * 100.f + 0.5f), weaponEnergy(m), s.splash > 0.f ? "  splash" : "", s.homing ? "  homing  1 shot/3 rounds" : "");
	return buf;
}

} // namespace

std::string itemLine(const ShopItem& it)
{
	switch (it.kind) {
	case ShopItem::Kind::Chassis: return chassisLine(chassisSpec(it.id));
	case ShopItem::Kind::Weapon: return weaponLine(Weapon(it.id), it.tier);
	case ShopItem::Kind::Module: return moduleEffect(ModuleKind(it.id), it.tier);
	case ShopItem::Kind::Relic: return relicEffect(Relic(it.id));
	case ShopItem::Kind::Core: return coreEffect(it.tier);
	}
	return "";
}

namespace {

Icon weaponIcon(Weapon w)
{
	switch (w) {
	case Weapon::Icebreaker: return Icon::Laser;
	case Weapon::FragPacket: return Icon::Frag;
	case Weapon::LogicBomb: return Icon::Bomb;
	case Weapon::PurgeSpike:
	case Weapon::PurgeLance:
	case Weapon::HexSpike:
	case Weapon::PurgeMissile:
	case Weapon::PurgeShell: return Icon::Infected;
	}
	return Icon::Laser;
}

} // namespace

Icon itemIcon(const ShopItem& it)
{
	switch (it.kind) {
	case ShopItem::Kind::Chassis: return Icon::Chassis;
	case ShopItem::Kind::Weapon: return weaponIcon(Weapon(it.id));
	case ShopItem::Kind::Module: return Icon::Module;
	case ShopItem::Kind::Relic: return Icon::Relic;
	case ShopItem::Kind::Core: return Icon::Core;
	}
	return Icon::Module;
}

namespace {

/// A suite's numbers; `systems` below 1 (a corrupted rig) shows its damage and
/// accuracy as corruption leaves them, with the loss.
std::vector<HudStat> weaponStats(Weapon w, int tier, float systems = 1.f)
{
	const WeaponSpec& s = weaponSpec(w);
	const Mount m{ w, tier };
	char buf[32];
	std::vector<HudStat> out;
	const bool hit = systems < 1.f;
	const int dmg = weaponDamage(m), dmgNow = int(std::lround(float(dmg) * systems));
	const int acc = int(weaponAccuracy(m) * 100.f + 0.5f), accNow = int(weaponAccuracy(m) * systems * 100.f + 0.5f);
	auto lost = [](int clean, int now, const char* unit) {
		return clean > now ? "  -" + std::to_string(clean - now) + unit : std::string();
	};
	out.push_back({ Icon::Damage, std::to_string(dmgNow) + lost(dmg, dmgNow, ""),
		hit ? "Damage per hit: " + std::to_string(dmg) + " clean, corruption cuts it" : std::string("Damage per hit"), hit });
	std::snprintf(buf, sizeof buf, "%.0f", s.range);
	out.push_back({ Icon::Range, buf, "Range" });
	out.push_back({ Icon::Accuracy, std::to_string(accNow) + "%" + lost(acc, accNow, ""),
		hit ? "Accuracy: " + std::to_string(acc) + "% clean, corruption's targeting loss cuts it" : std::string("Accuracy"), hit });
	if (s.arc >= kAllRound) out.push_back({ Icon::Arc, "all", "Fires all round, whichever way the rig faces" });
	else
		out.push_back({ Icon::Arc, std::to_string(5 * int(std::lround(float(degrees(2.f * s.arc)) / 5.f))),
			"Firing arc: " + std::to_string(degrees(s.arc)) + " degrees either side of the nose. Turn the rig to bring it to bear" });
	if (s.splash > 0.f) out.push_back({ Icon::Splash, "", "Splash: hits everything near the target" });
	if (s.homing) out.push_back({ Icon::Homing, "1/3", "Homing: one shot every three rounds" });
	out.push_back({ Icon::Energy, std::to_string(weaponEnergy(m)), "Energy a shot, from the rig's energy core" });
	return out;
}

std::vector<HudStat> chassisStats(const ChassisSpec& c)
{
	char buf[32];
	std::snprintf(buf, sizeof buf, "%.1f", c.speed);
	return { { Icon::Hull, std::to_string(c.hull), "Hull" }, { Icon::Hold, std::to_string(c.capacity), "Hold" },
		{ Icon::Mounts, std::to_string(c.mounts), "Mounts for attack suites" }, { Icon::Slots, std::to_string(c.slots), "Core module slots" },
		{ Icon::Speed, buf, "Speed" },
		{ Icon::Turn, std::to_string(degrees(c.turn)), "Turn: degrees the nose swings in a full-speed battle round" },
		{ Icon::Core, tierName(c.core), "The largest energy core its bay takes" } };
}

std::vector<HudStat> coreStats(int mark)
{
	const CoreSpec& c = coreSpec(mark);
	char tipText[96];
	std::snprintf(tipText, sizeof tipText, "Energy: %d a round into a store of %d; every shot draws on it", c.output, c.store);
	return { { Icon::Energy, "+" + std::to_string(c.output), tipText }, { Icon::Firewall, std::to_string(c.firewall), "Firewall it powers" } };
}

} // namespace

float Hud::labProject(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	std::string why;
	char buf[160];
	y = section(p, in, y, "Lab project", "one at a time, a cycle of work a turn") - 2.f;
	if (me.labProject < 0) {
		p.text(row(in, y, 18.f), "The lab is idle. Start a scrubbing tier or a blueprint below.", ui::dim, fx::Align::Left, true);
		return y + 22.f;
	}
	const int total = labCycles(me);
	const int left = labCyclesLeft(me);
	drawIcon(p, Icon::Research, { in.x0 + 9.f, y + 10.f }, 16.f, ui::cyan);
	p.text({ in.x0 + 24.f, y, in.x1 - 150.f, y + 20.f }, labProjectName(me), ui::text, fx::Align::Left, true);
	std::snprintf(buf, sizeof buf, "%d cycle%s left", left, left == 1 ? "" : "s");
	p.text({ in.x1 - 150.f, y, in.x1, y + 20.f }, buf, ui::cyan, fx::Align::Right, true);
	y += 22.f;
	bar(p, { in.x0, y + 2.f, in.x1, y + 8.f }, std::clamp(me.labDone / float(std::max(1, total)), 0.f, 1.f), ui::cyan);
	y += 14.f;
	// a boost: half the project's price for 10% more pace, as often as you pay
	const int price = boostPrice(me);
	const bool can = canBoostLab(m_w, m_w.player, &why);
	std::snprintf(buf, sizeof buf, "pace x%.1f, %d boost%s", labPace(me), me.labBoosts, me.labBoosts == 1 ? "" : "s");
	p.text({ in.x0, y, in.x1 - 230.f, y + 24.f }, buf, me.labBoosts > 0 ? ui::warn : ui::dim, fx::Align::Left, true);
	const fx::Box bb{ in.x1 - 220.f, y, in.x1, y + 24.f };
	if (button(p, bb, "BOOST +10%  (" + thousands(price) + " cr)", !busy && can)) {
		if (boostLab(m_w, m_w.player, &why)) {
			char pace[48];
			std::snprintf(pace, sizeof pace, "Lab boosted: pace x%.1f", labPace(me));
			toast(pace);
		}
		else toast(why, true);
	}
	tip(bb, "Pay half the project's price, " + thousands(price) + " cr, to add 10% to the lab's pace. Boosts stack. " +
				(can ? std::string("The project has ") + std::to_string(total) + " cycles of work." : "Not now: " + why));
	return y + 30.f;
}

float Hud::scrubResearch(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	std::string why;
	char buf[160];
	std::snprintf(buf, sizeof buf, "now %d%% faster", int(std::lround(scrubBonus(me.scrubTier) * 100.f)));
	y = section(p, in, y, "Quarantine scrubbing", buf) - 2.f;
	const bool can = canResearchScrub(m_w, m_w.player, &why);
	for (int t = 1; t <= kScrubTiers; ++t) {
		const fx::Box r{ in.x0, y, in.x1, y + 26.f };
		const bool done = me.scrubTier >= t;
		const bool next = me.scrubTier + 1 == t;
		const bool inLab = next && me.labProject == kScrubProject;
		const glm::vec4 col = done ? ui::good : next ? ui::text : ui::withAlpha(ui::dim, 0.7f);
		if (r.contains(m_in->mouse)) p.rect(r, glm::vec4(0.1f, 0.25f, 0.3f, 0.3f));
		drawIcon(p, Icon::Liberated, { r.x0 + 9.f, r.y0 + 13.f }, 16.f, done ? ui::good : ui::withAlpha(ui::cyan, next ? 0.9f : 0.4f));
		std::snprintf(buf, sizeof buf, "Scrubber %s: +%d%%", t == 1 ? "I" : t == 2 ? "II" : t == 3 ? "III" : t == 4 ? "IV" : "V",
			int(std::lround(scrubBonus(t) * 100.f)));
		p.text({ r.x0 + 24.f, r.y0 + 3.f, r.x1 - 240.f, r.y0 + 23.f }, buf, col, fx::Align::Left, true);
		const std::string info =
			"Where your rig helps scrub a subnet, the whole strike group cleans it " + std::to_string(int(std::lround(scrubBonus(t) * 100.f))) +
			"% faster, quarantines included. Tiers go in order; each replaces the last.";
		if (done) {
			p.text({ r.x1 - 150.f, r.y0 + 3.f, r.x1, r.y0 + 23.f }, "researched", ui::good, fx::Align::Right, true);
			tip(r, info);
		} else if (inLab) {
			std::snprintf(buf, sizeof buf, "in the lab, %d cycle%s", labCyclesLeft(me), labCyclesLeft(me) == 1 ? "" : "s");
			p.text({ r.x1 - 200.f, r.y0 + 3.f, r.x1, r.y0 + 23.f }, buf, ui::cyan, fx::Align::Right, true);
			tip(r, info);
		} else {
			std::snprintf(buf, sizeof buf, "%s cr, %d cycles", thousands(scrubPrice(t)).c_str(), scrubCycles(t));
			p.text({ r.x1 - 240.f, r.y0 + 3.f, r.x1 - 92.f, r.y0 + 23.f }, buf, next && can ? ui::warn : ui::dim, fx::Align::Right, true);
			if (next) {
				tip(r, can ? info : info + " Not now: " + why);
				if (button(p, { r.x1 - 86.f, r.y0 + 2.f, r.x1, r.y0 + 24.f }, "RESEARCH", !busy && can)) {
					if (researchScrub(m_w, m_w.player, &why)) toast("In the lab: " + labProjectName(me));
					else toast(why, true);
				}
			} else {
				tip(r, info + " Needs the tier before it first.");
			}
		}
		y += 28.f;
	}
	return y;
}

float Hud::prototypeLab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	std::string why;
	char buf[160];
	y = section(p, in, y, "Prototype lab", "carrier cores from Carrier rifts") - 2.f;
	drawIcon(p, Icon::CarrierCore, { in.x0 + 9.f, y + 10.f }, 16.f, ui::carrierCore);
	std::snprintf(buf, sizeof buf, "Carrier cores in your rig: %d", me.cores);
	p.text({ in.x0 + 24.f, y, in.x1, y + 20.f }, buf, me.cores > 0 ? ui::carrierCore : ui::dim, fx::Align::Left, true);
	tip({ in.x0, y, in.x1, y + 20.f },
		"Carrier rifts hold a shielded Carrier daemon; clearing one brings out its cores. Each blueprint here is researched once, "
		"and then every R&D Sandbox's bay builds that gear. Hubs sell up to Mk III; only the bay builds Mk IV and the Leviathan.");
	y += 24.f;
	for (int b = 0; b < kBlueprints; ++b) {
		const Blueprint bp = Blueprint(b);
		const BlueprintSpec& s = blueprintSpec(bp);
		const fx::Box r{ in.x0, y, in.x1, y + 38.f };
		const bool known = knows(me, bp);
		if (r.contains(m_in->mouse)) p.rect(r, glm::vec4(0.25f, 0.1f, 0.25f, 0.3f));
		drawIcon(p, Icon::Blueprint, { r.x0 + 13.f, r.y0 + 19.f }, 20.f, known ? ui::good : ui::withAlpha(ui::carrierCore, 0.8f));
		const float textEnd = known ? r.x1 - 100.f : r.x1 - 238.f;	// clear of the price and the button
		p.text({ r.x0 + 32.f, r.y0 + 1.f, textEnd, r.y0 + 18.f }, s.name, known ? ui::good : ui::text, fx::Align::Left, true);
		p.text({ r.x0 + 32.f, r.y0 + 19.f, textEnd, r.y0 + 35.f }, s.blurb, ui::dim, fx::Align::Left, true);
		if (known) {
			tip(r, s.blurb);
			p.text({ r.x1 - 150.f, r.y0 + 10.f, r.x1, r.y0 + 28.f }, "researched", ui::good, fx::Align::Right, true);
		} else if (me.labProject == b) {
			tip(r, s.blurb);
			std::snprintf(buf, sizeof buf, "in the lab, %d cycle%s", labCyclesLeft(me), labCyclesLeft(me) == 1 ? "" : "s");
			p.text({ r.x1 - 230.f, r.y0 + 10.f, r.x1, r.y0 + 28.f }, buf, ui::cyan, fx::Align::Right, true);
		} else {
			std::snprintf(buf, sizeof buf, "%d cores, %s cr", s.cores, thousands(s.credits).c_str());
			const bool can = canResearch(m_w, m_w.player, bp, &why);
			p.text({ r.x1 - 230.f, r.y0 + 1.f, r.x1 - 92.f, r.y0 + 18.f }, buf, can ? ui::carrierCore : ui::dim, fx::Align::Right, true);
			std::snprintf(buf, sizeof buf, "%d cycles", s.cycles);
			p.text({ r.x1 - 230.f, r.y0 + 19.f, r.x1 - 92.f, r.y0 + 35.f }, buf, ui::dim, fx::Align::Right, true);
			tip(r, can ? std::string(s.blurb) + "." : std::string(s.blurb) + ". Needs: " + why);
			if (button(p, { r.x1 - 86.f, r.y0 + 8.f, r.x1, r.y0 + 30.f }, "RESEARCH", !busy && can)) {
				if (researchBlueprint(m_w, m_w.player, bp, &why)) toast("In the lab: " + labProjectName(me));
				else toast(why, true);
			}
		}
		y += 42.f;
	}

	// what the blueprints let the bay build
	const std::vector<ShopItem> bay = prototypeBay(me);
	if (bay.empty()) return y;
	const ChassisSpec& c = chassisSpec(me.chassis);
	y = section(p, in, y + 4.f, "Prototype bay", "Mk IV, built to order") - 2.f;
	for (int i = 0; i < int(bay.size()); ++i) {
		const ShopItem& it = bay[size_t(i)];
		const fx::Box r{ in.x0, y, in.x1, y + 38.f };
		const bool mine = (it.kind == ShopItem::Kind::Chassis && it.id == me.chassis) || (it.kind == ShopItem::Kind::Core && it.tier == me.core);
		if (r.contains(m_in->mouse)) p.rect(r, glm::vec4(0.1f, 0.25f, 0.3f, 0.35f));
		drawIcon(p, itemIcon(it), { r.x0 + 13.f, r.y0 + 19.f }, 20.f, ui::withAlpha(ui::carrierCore, 0.85f));
		p.text({ r.x0 + 32.f, r.y0 + 1.f, r.x1 - 150.f, r.y0 + 18.f }, itemName(it), ui::text, fx::Align::Left, true);
		if (it.kind == ShopItem::Kind::Weapon) stats(p, r.x0 + 32.f, r.y0 + 19.f, r.x1 - 60.f, weaponStats(Weapon(it.id), it.tier));
		else if (it.kind == ShopItem::Kind::Chassis) stats(p, r.x0 + 32.f, r.y0 + 19.f, r.x1 - 60.f, chassisStats(chassisSpec(it.id)));
		else if (it.kind == ShopItem::Kind::Core) stats(p, r.x0 + 32.f, r.y0 + 19.f, r.x1 - 60.f, coreStats(it.tier));
		else p.text({ r.x0 + 32.f, r.y0 + 19.f, r.x1 - 60.f, r.y0 + 35.f }, itemLine(it), ui::dim, fx::Align::Left, true);
		const int price = prototypePrice(me, it);
		const bool tooBig = it.kind == ShopItem::Kind::Core && it.tier > c.core;
		p.text({ r.x1 - 150.f, r.y0 + 10.f, r.x1 - 62.f, r.y0 + 28.f },
			mine ? "fitted" : tooBig ? std::string("bay too small") : thousands(price) + " cr", tooBig ? ui::dim : price > me.credits ? ui::bad : ui::warn,
			fx::Align::Right, true);
		if (tooBig) tip(r, std::string("Your ") + c.name + "'s core bay takes up to " + tierName(c.core) + ": the Leviathan takes a Mk IV core");
		else if (!mine && button(p, { r.x1 - 56.f, r.y0 + 8.f, r.x1, r.y0 + 30.f }, "BUILD", !busy && price <= me.credits)) {
			if (buyPrototype(m_w, m_w.player, i, &why)) toast("Fitted: " + itemName(it));
			else toast(why, true);
		}
		y += 42.f;
	}
	return y;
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
	// what corruption takes: the same rig, clean, beside it
	const float systems = systemsFactor(me);
	Agent clean = me;
	clean.corruption = 0.f;
	refit(clean);
	{
		const bool hit = systems < 1.f;
		char sp[32], tp[96];
		std::snprintf(sp, sizeof sp, hit ? "%.1f  -%.1f" : "%.1f", me.speed, clean.speed - me.speed);
		auto cut = [&](const char* name, int now, int was, const char* unit) {
			std::snprintf(tp, sizeof tp, "%s: %d%s clean, corruption takes %d%s", name, was, unit, was - now, unit);
			return std::string(hit ? tp : name);
		};
		const int ev = int(me.evasion * 100.f + 0.5f), evClean = int(clean.evasion * 100.f + 0.5f);
		std::vector<Stat> row{ { Icon::Hull, std::to_string(me.hull) + "/" + std::to_string(me.maxHull), "Hull" },
			{ Icon::Firewall, std::to_string(me.maxFirewall) + (hit ? "  -" + std::to_string(clean.maxFirewall - me.maxFirewall) : ""),
				cut("Firewall", me.maxFirewall, clean.maxFirewall, ""), hit },
			{ Icon::Hold, std::to_string(me.capacity), "Hold" } };
		std::snprintf(tp, sizeof tp, "Speed: %.1f clean, corruption takes %.1f", clean.speed, clean.speed - me.speed);
		row.push_back({ Icon::Speed, sp, hit ? tp : "Speed", hit });
		const int turn = degrees(turnRate(me)), turnClean = degrees(turnRate(clean));
		row.push_back({ Icon::Turn, std::to_string(turn) + (hit && turnClean > turn ? "  -" + std::to_string(turnClean - turn) : ""),
			hit ? cut("Turn", turn, turnClean, " degrees") : std::string("Turn: degrees the nose swings in a full-speed round. The hull type sets it, the Router adds to it"),
			hit });
		row.push_back({ Icon::Daemon, std::to_string(ev) + "%" + (hit && evClean > ev ? "  -" + std::to_string(evClean - ev) : ""),
			cut("Evasion", ev, evClean, "%"), hit });
		stats(p, in.x0, y + 2.f, in.x1, row);
	}
	y += 24.f;
	if (me.corruption > 0.f) {
		drawIcon(p, Icon::Corruption, { in.x0 + 7.f, y + 8.f }, 14.f, ui::corrupt);
		p.text({ in.x0 + 20.f, y, in.x1, y + 16.f }, corruptionText(me), ui::corrupt, fx::Align::Left, true);
		y += 18.f;
		corruptionBar(p, { in.x0 + 20.f, y + 1.f, in.x1, y + 5.f }, me.corruption);
		y += 12.f;
	}
	if (me.stimCycles > 0) {
		p.text({ in.x0, y, in.x1, y + 16.f }, "Stim: " + std::to_string(me.stimCycles) + " cycles", ui::good, fx::Align::Left, true);
		y += 18.f;
	}
	const int cost = patchCost(m_w, me);
	const fx::Box patchBox{ in.x0, y + 2.f, in.x0 + 250.f, y + 26.f };
	if (button(p, patchBox, cost > 0 ? "PATCH HULL AND WEAR  (" + thousands(cost) + " cr)" : "Rig intact", !busy && cost > 0) &&
		!patch(m_w, m_w.player, &why))
		toast(why, true);
	{
		// repairs cost in step with what the rig is worth
		const float scale = repairScale(me);
		char rate[32];
		std::snprintf(rate, sizeof rate, "repairs x%.1f", scale);
		const fx::Box rb{ patchBox.x1 + 10.f, y + 2.f, in.x1, y + 26.f };
		p.text(rb, rate, scale > 1.05f ? ui::warn : ui::dim, fx::Align::Left, true);
		const std::string why = "Patching scales with your rig: worth " + thousands(rigValue(me)) + " cr at list price, against " +
								thousands(kStartRigValue) + " for the starting rig. Every hull point and worn part costs " + rate + ".";
		tip(rb, why);
		tip(patchBox, why);
	}
	y += 34.f;

	// what the hold carries: each good's picture and how many
	std::snprintf(buf, sizeof buf, "%d of %d", me.cargoUsed(), me.capacity);
	y = section(p, in, y, "Cargo", buf);
	{
		float x = in.x0;
		bool any = false;
		for (int gi = 0; gi < kGoods; ++gi) {
			const int n = me.cargo[size_t(gi)];
			if (n <= 0) continue;
			any = true;
			const std::string t = std::to_string(n);
			const float w = 30.f + p.textWidth(t, true) + 14.f;
			if (x + w > in.x1) break;
			drawGood(p, Good(gi), { x + 13.f, y + 13.f }, 26.f);
			p.text({ x + 30.f, y, x + w, y + 26.f }, t, ui::text, fx::Align::Left, true);
			tip({ x, y, x + w, y + 26.f }, std::string(goodName(Good(gi))) + ": " + t);
			x += w;
		}
		if (!any) p.text({ in.x0, y, in.x1, y + 26.f }, "The hold is empty. Buy goods at a hub's market.", ui::dim, fx::Align::Left, true);
	}
	y += 36.f;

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

	// the energy core: what it powers, and whether it keeps the guns fed
	y = section(p, in, y, "Energy core", std::string("bay takes up to ") + tierName(c.core)) - 2.f;
	{
		drawIcon(p, Icon::Core, { in.x0 + 13.f, y + 17.f }, 20.f, ui::withAlpha(ui::energy, 0.85f));
		p.text({ in.x0 + 32.f, y, in.x1 - 170.f, y + 16.f }, std::string("Energy core ") + tierName(me.core), ui::text, fx::Align::Left, true);
		const float rate = fireRate(me);
		const int pct = int(rate * 100.f + 0.5f);
		std::snprintf(buf, sizeof buf, "guns at %d%%", pct);
		const bool sick = rate < fireRate(clean);	// corruption starves the guns
		p.text({ in.x1 - 170.f, y, in.x1, y + 16.f }, buf, sick ? ui::corrupt : rate < 1.f ? ui::warn : ui::good, fx::Align::Right, true);
		std::snprintf(buf, sizeof buf, "Your rig draws %.1f energy a round at full rate; the core makes %.1f%s", energyDemand(me),
			float(coreSpec(me.core).output) * systems, sick ? " after corruption's cut" : "");
		if (rate < 1.f) {	// a rift asks less of the core
			const size_t used = std::strlen(buf);
			std::snprintf(buf + used, sizeof buf - used, ". In a rift the guns fire at %d%%", int(riftFireRate(me) * 100.f + 0.5f));
		}
		tip({ in.x1 - 170.f, y, in.x1, y + 16.f }, buf);
		if (systems < 1.f) {
			const CoreSpec& cs = coreSpec(me.core);
			std::snprintf(buf, sizeof buf, "%.1f energy a round  -%.1f, stores %d, powers %d firewall  -%d", float(cs.output) * systems,
				float(cs.output) * (1.f - systems), cs.store, int(std::lround(float(cs.firewall) * systems)),
				cs.firewall - int(std::lround(float(cs.firewall) * systems)));
			p.text({ in.x0 + 32.f, y + 17.f, in.x1, y + 33.f }, buf, ui::corrupt, fx::Align::Left, true);
			std::snprintf(buf, sizeof buf, "Clean: %s. Corruption cuts the core's output and the firewall it powers by %d%%", coreEffect(me.core).c_str(),
				int(std::lround((1.f - systems) * 100.f)));
			tip({ in.x0 + 32.f, y + 17.f, in.x1, y + 33.f }, buf);
		} else p.text({ in.x0 + 32.f, y + 17.f, in.x1, y + 33.f }, coreEffect(me.core), ui::dim, fx::Align::Left, true);
		y += 38.f;
	}
	y += 6.f;
	std::snprintf(buf, sizeof buf, "%d of %d mounts", int(me.mounts.size()), c.mounts);
	y = section(p, in, y, "Attack suites", buf) - 2.f;
	for (int i = 0; i < int(me.mounts.size()); ++i) {
		const Mount& m = me.mounts[size_t(i)];
		drawIcon(p, weaponIcon(m.weapon), { in.x0 + 13.f, y + 17.f }, 20.f, ui::label);
		p.text({ in.x0 + 32.f, y, in.x1 - 170.f, y + 16.f }, std::string(weaponSpec(m.weapon).name) + " " + tierName(m.tier), ui::text, fx::Align::Left, true);
		wearText(m.wear, { in.x1 - 170.f, y, in.x1 - 102.f, y + 16.f });
		if (canSell && sellButton(ShopItem::Kind::Weapon, i, true)) return;
		stats(p, in.x0 + 32.f, y + 17.f, in.x1, weaponStats(m.weapon, m.tier, systems));
		y += 38.f;
	}
	y += 6.f;
	std::snprintf(buf, sizeof buf, "%d of %d slots", int(me.modules.size()), c.slots);
	y = section(p, in, y, "Core modules", buf) - 2.f;
	for (int i = 0; i < int(me.modules.size()); ++i) {
		const Module& m = me.modules[size_t(i)];
		drawIcon(p, Icon::Module, { in.x0 + 13.f, y + 17.f }, 20.f, ui::label);
		p.text({ in.x0 + 32.f, y, in.x1 - 170.f, y + 16.f }, std::string(moduleName(m.kind)) + " " + tierName(m.tier), ui::text, fx::Align::Left, true);
		wearText(m.wear, { in.x1 - 170.f, y, in.x1 - 102.f, y + 16.f });
		if (canSell && sellButton(ShopItem::Kind::Module, i, true)) return;
		const std::string effect = moduleEffect(m.kind, m.tier);
		p.text({ in.x0 + 32.f, y + 17.f, in.x1, y + 33.f }, effect, ui::dim, fx::Align::Left, true);
		if (systems < 1.f && m.kind != ModuleKind::DataSiphon) {	// every module but the siphon drives a system
			const float ex = in.x0 + 32.f + p.textWidth(effect, true) + 8.f;
			std::snprintf(buf, sizeof buf, "-%d%% corrupted", int(std::lround((1.f - systems) * 100.f)));
			p.text({ ex, y + 17.f, in.x1, y + 33.f }, buf, ui::corrupt, fx::Align::Left, true);
			tip({ in.x0 + 32.f, y + 17.f, in.x1, y + 33.f }, "Corruption cuts what this module drives by the same share as every other system");
		}
		y += 38.f;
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
		drawIcon(p, Icon::Relic, { in.x0 + 13.f, y + 17.f }, 20.f, ui::withAlpha(ui::warn, 0.8f));
		p.text({ in.x0 + 32.f, y, in.x1 - 102.f, y + 16.f }, relicName(r), ui::warn, fx::Align::Left, true);
		if (canSell && sellButton(ShopItem::Kind::Relic, i, s.kind == ServerKind::Darknet)) return;
		p.text({ in.x0 + 32.f, y + 17.f, in.x1, y + 33.f }, relicEffect(r), ui::dim, fx::Align::Left, true);
		if (systems < 1.f && (r == Relic::PayloadAmp || r == Relic::GhostHandshake)) {	// damage and evasion
			const float ex = in.x0 + 32.f + p.textWidth(relicEffect(r), true) + 8.f;
			std::snprintf(buf, sizeof buf, "-%d%% corrupted", int(std::lround((1.f - systems) * 100.f)));
			p.text({ ex, y + 17.f, in.x1, y + 33.f }, buf, ui::corrupt, fx::Align::Left, true);
		}
		y += 38.f;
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
	para("Purger hits leave code in the rig. From 10% it wears every ship system down: 1%, then 4% at 20%,", ui::dim);
	para("8% at 30% and 2% more for each 5% past that.", ui::dim);
	y += 4.f;
	std::snprintf(buf, sizeof buf, "Corruption %d%%", int(me.corruption * 100.f + 1e-3f));
	p.text({ in.x0, y, in.x0 + 140.f, y + 18.f }, buf, me.corruption > 0.f ? ui::corrupt : ui::good, fx::Align::Left, true);
	corruptionBar(p, { in.x0 + 140.f, y + 6.f, in.x1 - 170.f, y + 12.f }, me.corruption);
	if (me.corruption > 0.f) {
		p.text({ in.x0 + 140.f, y + 14.f, in.x1 - 170.f, y + 30.f }, corruptionText(me).substr(corruptionText(me).find(':') + 2), ui::dim, fx::Align::Left, true);
		y += 12.f;
	}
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
	panel(p, b, "Leaderboard");
	const fx::Box in = b.inset(10.f);
	float y = b.y0 + 30.f;
	// the top five, then you if you are not among them
	const std::vector<int> board = leaderboard(m_w);
	const int mine = int(std::find(board.begin(), board.end(), m_w.player) - board.begin());
	std::vector<int> shown;
	for (int k = 0; k < int(board.size()) && k < 5; ++k) shown.push_back(k);
	if (mine >= 5 && mine < int(board.size())) shown.push_back(mine);
	for (int k : shown) {
		if (y + 22.f > in.y1) break;
		const Agent& a = m_w.agents[size_t(board[size_t(k)])];
		const bool me = a.kind == AgentKind::Player;
		const glm::vec4 c = me ? ui::cyan : a.downTurns > 0 ? ui::dim : ui::text;
		if (me && k >= 5) p.rect({ in.x0 + 10.f, y - 3.f, in.x1 - 10.f, y - 2.f }, ui::withAlpha(ui::plate, 0.5f));
		const fx::Box r{ in.x0, y, in.x1, y + 22.f };
		if (me) p.rect({ r.x0 - 4.f, r.y0, r.x1 + 4.f, r.y1 }, glm::vec4(0.1f, 0.35f, 0.4f, 0.4f));
		p.text({ r.x0, r.y0, r.x0 + 20.f, r.y1 }, std::to_string(k + 1), ui::dim, fx::Align::Right, true);
		p.text({ r.x0 + 30.f, r.y0, r.x1 - 110.f, r.y1 }, me ? "You" : a.name, c, fx::Align::Left, true);
		if (a.kills > 0) {
			const float kx = r.x1 - 42.f;
			chip(p, kx, r.y0 + 2.f, 18.f, Icon::Kill, std::to_string(a.kills), ui::bad, ui::bad);
		}
		p.text({ r.x1 - 110.f, r.y0, r.x1 - 56.f, r.y1 }, std::to_string(a.rankPoints()), c, fx::Align::Right, true);
		char buf[96];
		std::snprintf(buf, sizeof buf, "Level %d, %d points, %d %s", level(a), a.rankPoints(), a.kills, a.kills == 1 ? "kill" : "kills");
		std::string t = buf;
		if (a.projectsBuilt > 0) t += ", " + std::to_string(a.projectsBuilt) + (a.projectsBuilt == 1 ? " project built" : " projects built");
		tip(r, t);
		y += 24.f;
	}
}

void Hud::feedPanel(fx::Painter& p, const fx::Box& b)
{
	panel(p, b, "NetFeed");
	const fx::Box in = b.inset(10.f);
	p.pushClip(in);
	// newest at the foot; a cycle's number on its first line only
	const float lineH = 20.f;
	float y = in.y1 - lineH;
	for (auto it = m_w.news.rbegin(); it != m_w.news.rend() && y >= b.y0 + 26.f; ++it, y -= lineH) {
		const auto older = std::next(it);
		if (older == m_w.news.rend() || older->cycle != it->cycle || y - lineH < b.y0 + 26.f)
			p.text({ in.x0, y, in.x0 + 70.f, y + lineH }, "Cycle " + std::to_string(it->cycle), ui::dim, fx::Align::Left, true);
		const glm::vec4 c = newsColor(it->kind);
		drawIcon(p, newsIcon(it->kind), { in.x0 + 84.f, y + lineH * 0.5f }, 13.f, ui::withAlpha(c, 0.8f));
		p.text({ in.x0 + 98.f, y, in.x1, y + lineH }, it->text, it->kind == NewsKind::Info ? ui::dim : ui::withAlpha(c, 0.92f), fx::Align::Left, true);
	}
	p.popClip();
}

void Hud::turnPanel(fx::Painter& p, const fx::Box& b)
{
	panel(p, b, "The war");
	const fx::Box in = b.inset(12.f);
	const Agent& me = m_w.me();
	const float y = b.y0 + 30.f;
	int fallen = 0;
	for (const Subnet& s : m_w.subnets) fallen += s.quarantined && !s.deep;
	// four numbers in a grid, each named in its tip
	auto cell = [&](int cx, int cy, Icon icon, int value, glm::vec4 c, const std::string& what) {
		const float w = in.w() * 0.5f;
		const fx::Box r{ in.x0 + w * float(cx), y + 30.f * float(cy), in.x0 + w * float(cx + 1), y + 30.f * float(cy) + 26.f };
		drawIcon(p, icon, { r.x0 + 11.f, r.y0 + 13.f }, 20.f, value ? c : ui::withAlpha(ui::dim, 0.6f));
		p.text({ r.x0 + 30.f, r.y0, r.x1, r.y1 }, std::to_string(value), value ? c : ui::dim);
		tip(r, what);
	};
	cell(0, 0, Icon::Quarantined, fallen, ui::bad, "Subnets the Purgers hold");
	cell(1, 0, Icon::Liberated, m_w.subnetsLiberated, ui::good, "Subnets liberated");
	cell(0, 1, Icon::Swarm, m_w.swarmsDeleted, ui::text, "Swarms deleted by all Rangers");
	cell(1, 1, Icon::Player, me.kills + me.liberations, ui::cyan, "Your kills and liberations");
	// the next offensive to strike
	{
		const Offensive* next = nullptr;
		for (const Offensive& o : m_w.offensives)
			if ((m_w.charted(o.target) || m_w.charted(o.from)) && (!next || o.launched < next->launched ||
				(o.launched == next->launched && o.strikeAt < next->strikeAt)))
				next = &o;
		const fx::Box r{ in.x0, y + 62.f, in.x1, y + 80.f };
		std::string t = "No offensive in sight";
		glm::vec4 c = ui::dim;
		if (next) {
			const int left = next->strikeAt - m_w.cycle;
			t = next->launched ? "Offensive on " + m_w.subnets[size_t(next->target)].name
				: "Strike on " + m_w.subnets[size_t(next->target)].name + (left <= 0 ? " now" : " in " + std::to_string(left));
			c = glm::vec4(1.f, 0.35f, 0.2f, 1.f);
		}
		p.text(r, t, c, fx::Align::Left, true);
		tip(r, "Purger offensives: swarms mass in a fallen subnet, then strike a clean neighbour together. " + std::to_string(m_w.offensives.size()) +
			" under way, at most " + std::to_string(offensiveSlots(m_w)) + " at once now.");
	}
	const fx::Box btn{ in.x0, in.y1 - 44.f, in.x1, in.y1 };
	if (button(p, btn, busy ? Icon::Cycle : Icon::Speed, busy ? "THE NETWORK MOVES" : "END TURN   Space", !busy, true) && onEndTurn) onEndTurn();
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

void Hud::corruptionBar(fx::Painter& p, const fx::Box& b, float corruption)
{
	bar(p, b, corruption, ui::corrupt);
	for (int pct = 10; pct < 100; pct += pct < 30 ? 10 : 5) {
		const float x = b.x0 + b.w() * float(pct) / 100.f;
		const bool passed = corruption * 100.f + 1e-3f >= float(pct);
		p.rect({ x - 0.5f, b.y0 - 2.f, x + 0.5f, b.y1 + 2.f }, passed ? ui::withAlpha(ui::panel, 1.f) : ui::withAlpha(ui::dim, 0.7f));
	}
}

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
	const float feedH = kFeedHeight;
	const float bottom = area.y1 - feedH - 22.f;
	unitsPanel(p, { area.x0 + 12.f, top, area.x0 + 322.f, bottom });
	rigPanel(p, { area.x1 - 340.f, top, area.x1 - 12.f, bottom });
	logPanel(p, { area.x0 + 12.f, area.y1 - feedH - 12.f, area.x1 - 262.f, area.y1 - 12.f });
	executePanel(p, { area.x1 - 250.f, area.y1 - feedH - 12.f, area.x1 - 12.f, area.y1 - 12.f });
	// while paused, a plate over the arena says so and what to do
	if (battlePaused && !battle->over()) {
		const fx::Box map = mapArea(area);
		const std::string head = battle->round == 0 ? "Hostiles on the scanner. The clock waits for you." : "Paused";
		const std::string how = touch ? "Tap to fly there, tap a hostile to lock it, Resume to fight."
			: "Click to fly there, click a hostile to lock it, Space to fight.";
		const float w = std::max(p.textWidth(head), p.textWidth(how, true)) + 36.f;
		const float cx = (map.x0 + map.x1) * 0.5f;
		const fx::Box b{ cx - w * 0.5f, map.y0 + 8.f, cx + w * 0.5f, map.y0 + 54.f };
		p.roundRect(b, ui::withAlpha(ui::panel, 0.9f), 2.f, ui::warn, 1.f);
		p.text({ b.x0, b.y0 + 4.f, b.x1, b.y0 + 24.f }, head, ui::warn, fx::Align::Center);
		p.text({ b.x0, b.y0 + 26.f, b.x1, b.y1 - 4.f }, how, ui::dim, fx::Align::Center, true);
	}
	// once the last shots have landed; breaking off after a kill pays too
	const BattleReport& rep = battle->report;
	if (!busy && (battle->outcome == BattleOutcome::Won ||
					 (battle->outcome == BattleOutcome::Escaped && rep.swarms + rep.blackhats > 0)))
		victoryPanel(p, area);
}

void Hud::victoryPanel(fx::Painter& p, const fx::Box& area)
{
	const Battle& bt = *battle;
	const BattleReport& rep = bt.report;
	struct Line {
		Icon icon;
		glm::vec4 color;
		std::string label, value, tip;
	};
	std::vector<Line> lines;
	auto deleted = [&](Icon icon, const char* what, int n) {
		if (n > 0) lines.push_back({ icon, ui::good, what, std::to_string(n), {} });
	};
	deleted(Icon::Swarm, "Swarms deleted", rep.swarms);
	deleted(Icon::BlackHat, "Black-hats wiped", rep.blackhats);
	if (rep.allies > 0)
		lines.push_back({ Icon::Kill, ui::dim, "Taken by your allies", std::to_string(rep.allies),
			"Security daemons and other Rangers keep the bounty for what they delete." });
	if (rep.bounty > 0) lines.push_back({ Icon::Credits, ui::warn, "Bounty", "+" + thousands(rep.bounty) + " cr", {} });
	if (rep.siphon > 0) lines.push_back({ Icon::Credits, ui::warn, "Data-Siphon", "+" + thousands(rep.siphon) + " cr", {} });
	for (const std::string& relic : rep.relics) lines.push_back({ Icon::Relic, ui::cyan, relic, "relic", {} });
	if (rep.fragments > 0)
		lines.push_back({ Icon::Fragment, ui::cyan, "Code fragments", "+" + std::to_string(rep.fragments), "R&D Sandboxes pay for them." });
	if (rep.xp > 0) lines.push_back({ Icon::Level, ui::cyan, "Experience", "+" + std::to_string(rep.xp), {} });
	if (rep.standing != 0)
		lines.push_back({ Icon::Liberated, rep.standing > 0 ? ui::good : ui::bad, std::string(factionName(rep.faction)) + " standing",
			(rep.standing > 0 ? "+" : "") + std::to_string(rep.standing), {} });
	if (rep.packets > 0)
		lines.push_back({ Icon::Packets, ui::dim, "Lost packets adrift", std::to_string(rep.packets),
			"Not in your hold yet: capture them from the subnet panel before they disperse." });

	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.45f));
	m_panels.push_back(area);	// the arena behind takes no clicks
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const float room = area.h() - 24.f;
	const float rowH = std::min(26.f, (room - 128.f) / std::max(1.f, float(lines.size())));
	const float half = std::min(0.5f * room, 0.5f * (128.f + rowH * float(lines.size())));
	const fx::Box b{ c.x - 240.f, c.y - half, c.x + 240.f, c.y + half };
	p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
	const bool won = bt.outcome == BattleOutcome::Won;
	panel(p, b, won ? "Victory" : "Broke off");
	const fx::Box in = b.inset(18.f);
	float y = b.y0 + 34.f;
	p.text(row(in, y, 20.f), (won ? "The field is yours after " : "You got away after ") + std::to_string(bt.round) +
		(bt.round == 1 ? " round" : " rounds"), won ? ui::good : ui::warn);
	y += 28.f;
	for (const Line& l : lines) {
		drawIcon(p, l.icon, { in.x0 + 9.f, y + 10.f }, 15.f, l.color);
		p.text({ in.x0 + 26.f, y, in.x1 - 130.f, y + 20.f }, l.label, ui::text, fx::Align::Left, false);
		p.text({ in.x1 - 130.f, y, in.x1, y + 20.f }, l.value, l.color, fx::Align::Right, false);
		if (!l.tip.empty()) tip({ in.x0, y, in.x1, y + rowH }, l.tip);
		y += rowH;
	}
	const fx::Box btn{ c.x - 130.f, b.y1 - 52.f, c.x + 130.f, b.y1 - 18.f };
	if (button(p, btn, "BACK TO THE NET  [Enter]", true, true) && onExecute) onExecute();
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
	// a big fight (a late host, a Brood's mites) gets compact rows without the
	// deleted, so every live unit stays in the list to lock
	int rows = 0;
	for (int u = 0; u < int(bt.units.size()); ++u) {
		const Combatant& c = bt.units[size_t(u)];
		rows += bt.hostile(bt.player, u) || c.side == BattleSide::Coalition;
	}
	const bool compact = float(rows) * 32.f + 70.f > in.y1 - y;
	const float pitch = compact ? 20.f : 32.f;
	auto list = [&](const char* title, const char* note, bool hostiles) {
		y = section(p, in, y, title, note) - 2.f;
		for (int u = 0; u < int(bt.units.size()); ++u) {
			const Combatant& c = bt.units[size_t(u)];
			if (bt.hostile(bt.player, u) != hostiles || (hostiles == false && c.side != BattleSide::Coalition)) continue;
			if (compact && !c.active() && u != bt.player) continue;
			if (y + pitch - 2.f > in.y1) return;
			const fx::Box r = row(in, y, pitch - 2.f);
			const bool locked = bt.units[size_t(bt.player)].target == u;
			if (locked) p.rect({ r.x0 - 4.f, r.y0, r.x1 + 4.f, r.y1 }, glm::vec4(0.4f, 0.25f, 0.05f, 0.45f));
			else if (hostiles && c.active() && r.contains(m_in->mouse)) p.rect({ r.x0 - 4.f, r.y0, r.x1 + 4.f, r.y1 }, glm::vec4(0.1f, 0.25f, 0.3f, 0.35f));
			const glm::vec4 col = c.active() ? sideColor(c) : ui::dim;
			std::string state;
			if (c.escaped) state = "broke off";
			else if (!c.alive) state = "deleted";
			else state = std::to_string(c.hull);
			const Icon icon = u == bt.player ? Icon::Player : c.boss ? Icon::Warden : c.kind == AgentKind::Purger ? Icon::Swarm :
				c.kind == AgentKind::Pirate ? Icon::BlackHat : c.kind == AgentKind::Wingman ? Icon::Wing : c.agent < 0 ? Icon::Daemon : Icon::Ranger;
			drawIcon(p, locked ? Icon::Accuracy : icon, { r.x0 + 7.f, r.y0 + 8.f }, 14.f, col);
			p.text({ r.x0 + 20.f, r.y0, r.x1 - 60.f, r.y0 + 16.f }, c.name, col, fx::Align::Left, true);
			p.text({ r.x1 - 60.f, r.y0, r.x1, r.y0 + 16.f }, state, ui::dim, fx::Align::Right, true);
			char tipText[96];
			std::snprintf(tipText, sizeof tipText, "Hull %d of %d, firewall %d of %d%s", std::max(0, c.hull), c.maxHull, c.firewall, c.maxFirewall,
				hostiles && c.active() ? ". Click to lock" : "");
			if (c.kind == AgentKind::Purger && !c.boss)
				tip(r, std::string(c.mite() ? "A mite a Brood compiled in the fight." : strainSpec(c.strain).role) + " " + tipText);
			else
				tip(r, tipText);
			if (c.active() && compact) {
				bar(p, { r.x0 + 20.f, r.y0 + 15.f, r.x1, r.y0 + 17.f }, float(c.hull) / float(std::max(1, c.maxHull)), hostiles ? ui::bad : ui::good);
			} else if (c.active()) {
				bar(p, { r.x0, r.y0 + 18.f, r.x1, r.y0 + 22.f }, float(c.hull) / float(std::max(1, c.maxHull)), hostiles ? ui::bad : ui::good);
				if (c.maxFirewall > 0) bar(p, { r.x0, r.y0 + 23.f, r.x1, r.y0 + 25.f }, float(c.firewall) / float(c.maxFirewall), ui::cyan);
			}
			if (hostiles && c.active() && !bt.over() && m_in->released && r.contains(m_in->mouse) && r.contains(m_in->pressAt))
				plotTarget(bt, bt.player, u);
			y += pitch;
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
	const glm::vec4 hullColor = me.hull * 3 > me.maxHull ? ui::good : ui::bad;
	std::snprintf(buf, sizeof buf, "%d/%d", std::max(0, me.hull), me.maxHull);
	chip(p, in.x0, y, 18.f, Icon::Hull, buf, hullColor, hullColor);
	bar(p, { in.x0 + 110.f, y + 7.f, in.x1, y + 11.f }, float(me.hull) / float(me.maxHull), hullColor);
	tip(row(in, y, 18.f), "Hull");
	y += 22.f;
	std::snprintf(buf, sizeof buf, "%d/%d", me.firewall, me.maxFirewall);
	chip(p, in.x0, y, 18.f, Icon::Firewall, buf, ui::cyan, ui::cyan);
	bar(p, { in.x0 + 110.f, y + 7.f, in.x1, y + 11.f }, me.maxFirewall ? float(me.firewall) / float(me.maxFirewall) : 0.f, ui::cyan);
	tip(row(in, y, 18.f), "Firewall: soaks hits before the hull");
	y += 22.f;
	if (me.charge > 0) {
		std::snprintf(buf, sizeof buf, "%d/%d", me.energy, me.maxEnergy);
		chip(p, in.x0, y, 18.f, Icon::Energy, buf, ui::energy, ui::energy);
		bar(p, { in.x0 + 110.f, y + 7.f, in.x1, y + 11.f }, float(me.energy) / float(me.maxEnergy), ui::energy);
		std::snprintf(buf, sizeof buf, "Energy: every shot draws on it; your core adds %d a round", me.charge);
		tip(row(in, y, 18.f), buf);
		y += 22.f;
	}
	y += 2.f;
	{
		char sp[16];
		std::snprintf(sp, sizeof sp, "%.1f", me.speed);
		const bool sick = me.targeting < 1.f;	// corruption has cut both
		stats(p, in.x0, y, in.x1, { { Icon::Speed, sp, sick ? "Speed: how far you move in a round, after corruption's cut" : "Speed: how far you move in a round", sick },
			{ Icon::Turn, std::to_string(degrees(me.turn)),
				std::string("Turn: degrees your nose swings in a full-speed round; a slower move turns further, holding still twice as far") +
					(sick ? ", after corruption's cut" : ""),
				sick },
			{ Icon::Daemon, std::to_string(int(me.evasion * 100.f + 0.5f)) + "%", sick ? "Evasion, after corruption's cut" : "Evasion", sick } });
	}
	y += 26.f;
	if (me.corruption > 0.f) {
		// the penalty set when the battle opened; hits taken now count after it
		const int cut = int(std::lround((1.f - me.targeting) * 100.f));
		const std::string line = "Corrupted " + std::to_string(int(me.corruption * 100.f + 1e-3f)) + "%" + (cut > 0 ? ": systems -" + std::to_string(cut) + "%" : "");
		chip(p, in.x0, y - 4.f, 18.f, Icon::Corruption, line, ui::corrupt, ui::corrupt);
		tip(row(in, y - 4.f, 18.f), "Corruption wears down damage, targeting, firewall, engines, evasion and the core. New corruption counts after the battle.");
		y += 22.f;
	}

	const bool targetOk = me.target >= 0 && bt.units[size_t(me.target)].active();
	chip(p, in.x0, y, 18.f, Icon::Accuracy, targetOk ? bt.units[size_t(me.target)].name : "nearest in range",
		targetOk ? glm::vec4(1.f, 0.85f, 0.4f, 1.f) : ui::dim, targetOk ? glm::vec4(1.f, 0.85f, 0.4f, 1.f) : ui::dim);
	tip(row(in, y, 18.f), "Target: click a hostile to lock it");
	y += 28.f;

	y = section(p, in, y, "Attack suites");
	for (int m = 0; m < int(me.mounts.size()); ++m) {
		if (y + 50.f > in.y1) break;
		Mount& mount = me.mounts[size_t(m)];
		const WeaponSpec& s = weaponSpec(mount.weapon);
		const fx::Box r = row(in, y, 48.f);
		drawIcon(p, weaponIcon(mount.weapon), { r.x0 + 9.f, r.y0 + 17.f }, 18.f, mount.armed && !mount.broken() ? weaponColor(mount.weapon) : ui::dim);
		p.text({ r.x0 + 26.f, r.y0, r.x1 - 60.f, r.y0 + 15.f }, std::string(s.name) + " " + tierName(mount.tier),
			mount.armed && !mount.broken() ? ui::text : ui::dim, fx::Align::Left, true);
		{
			char rg[16];
			std::snprintf(rg, sizeof rg, "%.0f", s.range);
			const bool hit = me.targeting < 1.f;
			std::vector<HudStat> st{ { Icon::Damage, std::to_string(int(std::lround(float(weaponDamage(mount)) * me.damage))),
										 hit ? "Damage per hit, after corruption's cut" : "Damage per hit", hit },
				{ Icon::Range, rg, "Range" } };
			if (s.splash > 0.f) st.push_back({ Icon::Splash, "", "Splash: hits everything near the target" });
			if (s.homing) st.push_back({ Icon::Homing, "", "Homing" });
			if (s.arc < kAllRound)
				st.push_back({ Icon::Arc, std::to_string(5 * int(std::lround(float(degrees(2.f * s.arc)) / 5.f))),
					"Firing arc: " + std::to_string(degrees(s.arc)) + " degrees either side of the nose" });
			if (me.charge > 0) st.push_back({ Icon::Energy, std::to_string(weaponEnergy(mount)), "Energy a shot" });
			st.push_back({ Icon::Wear, std::to_string(int(std::min(mount.wear, 1.f) * 100.f + 0.5f)) + "%", "Wear: costs credits to patch" });
			stats(p, r.x0 + 26.f, r.y0 + 15.f, r.x1 - 4.f, st);
		}
		// what it will do this round
		std::string status;
		glm::vec4 sc = ui::dim;
		if (mount.broken()) { status = "BROKEN: patch at a server"; sc = ui::bad; }
		else if (!mount.armed) status = "switched off";
		else if (me.cooldown[size_t(m)] > 0) status = "reloading, " + std::to_string(me.cooldown[size_t(m)]) + " round(s)";
		else if (!powered(bt, bt.player, m)) {
			status = "waiting for energy (" + std::to_string(weaponEnergy(mount)) + ")";
			sc = ui::energy;
		} else {
			// as it stands: from where the plotted move ends, facing the way it leaves the
			// rig (holding, turned toward the target as far as it can), at the target or the nearest
			const glm::vec2 keep = me.pos, keepNose = me.heading;
			glm::vec2 nose = me.heading;
			const glm::vec2 end = steer(bt, bt.player, me.plot, &nose);
			if (glm::distance(end, me.pos) > 0.05f) me.heading = nose;
			else if (me.target >= 0 && bt.units[size_t(me.target)].active())
				me.heading = turnToward(me.heading, bt.units[size_t(me.target)].pos - me.pos, std::min(kAllRound, me.turn * kPivot));
			me.pos = end;
			const int t = fireTarget(bt, bt.player, m);
			if (t >= 0) {
				std::snprintf(buf, sizeof buf, "%s: %d%% to hit", bt.units[size_t(t)].name.c_str(), int(hitChance(bt, bt.player, t, m) * 100.f + 0.5f));
				status = buf;
				sc = ui::good;
			} else {
				bool reach = false;
				for (int j = 0; j < int(bt.units.size()); ++j) {
					const Combatant& o = bt.units[size_t(j)];
					const float d = glm::distance(me.pos, o.pos);
					reach = reach || (o.active() && bt.hostile(bt.player, j) && d <= s.range && d >= s.minRange);
				}
				status = reach ? "out of its arc: turn toward a target" : "nothing in range";
				if (reach) sc = ui::energy;
			}
			me.pos = keep;
			me.heading = keepNose;
		}
		p.text({ r.x0 + 26.f, r.y0 + 31.f, r.x1 - 4.f, r.y0 + 46.f }, status, sc, fx::Align::Left, true);
		if (button(p, { r.x1 - 50.f, r.y0, r.x1, r.y0 + 16.f }, mount.armed ? "ON" : "OFF", !bt.over() && !mount.broken()))
			toggleMount(bt, bt.player, m);
		y += 52.f;
	}
	y += 4.f;
	for (const char* line : { "Click the arena to fly there.", "Cross the red ring to break off." }) {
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
		if (button(p, btn, Icon::Undock, busy ? "..." : "BACK TO THE NET", !busy, true) && onExecute) onExecute();
		return;
	}
	// the clock: round, paused or running, and how fast
	chip(p, in.x0, y, 18.f, Icon::Cycle, "Round " + std::to_string(std::max(1, bt.round + (busy ? 0 : 1))), ui::label, ui::label);
	tip(row(in, y, 18.f), "Every unit moves and fires at once, round after round");
	p.text({ in.x0 + 100.f, y, in.x1, y + 18.f }, battlePaused ? "Paused" : battleSpeed > 1 ? "Live 2x" : "Live",
		battlePaused ? ui::warn : ui::good, fx::Align::Right, true);
	y += 26.f;
	{
		const float half = (in.w() - 8.f) * 0.5f;
		const fx::Box step{ in.x0, y, in.x0 + half, y + 26.f }, speed{ in.x0 + half + 8.f, y, in.x1, y + 26.f };
		if (button(p, step, Icon::Cycle, "STEP", battlePaused && !busy && !bt.over()) && onStep) onStep();
		tip(step, "Play one round, then wait again (Enter)");
		if (button(p, speed, Icon::Speed, battleSpeed > 1 ? "SPEED 2x" : "SPEED 1x", !bt.over()) && onSpeed) onSpeed();
		tip(speed, "How fast the rounds play (X)");
	}
	y += 32.f;
	{
		const float half = (in.w() - 8.f) * 0.5f;
		const fx::Box ap{ in.x0, y, in.x0 + half, y + 26.f }, hold{ in.x0 + half + 8.f, y, in.x1, y + 26.f };
		if (button(p, ap, Icon::Route, battleAuto ? "AUTO ON" : "AUTO OFF", !bt.over(), battleAuto) && onAutopilot) onAutopilot();
		tip(ap, "The AI flies your rig and picks targets (A); a click in the arena takes it back");
		const bool moving = bt.units[size_t(bt.player)].hasGoal;
		if (button(p, hold, Icon::Firewall, "HOLD", !bt.over() && moving) && onHold) onHold();
		tip(hold, "Drop the move order and hold this spot");
	}
	y += 32.f;
	if (m_w.me().handshake && primeUnit(bt, m_w) >= 0) {
		if (button(p, row(in, y, 26.f), Icon::Warden, "HANDSHAKE  H", !busy && canHandshake(m_w, bt), true) && onHandshake) onHandshake();
		y += 32.f;
	}
	const fx::Box btn{ in.x0, std::max(y, in.y1 - 48.f), in.x1, in.y1 };
	if (button(p, btn, battlePaused ? Icon::Speed : Icon::Cycle, battlePaused ? "RESUME  Space" : "PAUSE  Space", !bt.over(), battlePaused) && onPause)
		onPause();
}

void Hud::restorePanel(fx::Painter& p, const fx::Box& area)
{
	const RestoreNotice& n = m_w.restore;
	selected = m_w.me().subnet;	// the side panel follows the rig to where it came back
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.6f));
	m_panels.push_back(area);	// the map behind takes no clicks
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const int lines = int(n.cargoLost > 0) + int(n.fragmentsLost > 0) + int(n.coresLost > 0) + int(n.xpLost > 0) + int(n.creditsAfter != n.creditsBefore);
	const float half = std::min(0.5f * (area.h() - 40.f), 0.5f * (236.f + (n.corrupted > 0 ? 20.f : 0.f) + 24.f * float(std::max(1, lines))));
	const fx::Box b{ c.x - 300.f, c.y - half, c.x + 300.f, c.y + half };
	p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
	panel(p, b, "Rig crashed");
	const fx::Box in = b.inset(18.f);
	float y = b.y0 + 38.f;

	// the alarm flickers like a bad sector for a moment, then holds
	const float age = m_restoreAge;
	const bool flick = age < 0.6f && int(age * 20.f) % 3 == 0;
	p.text(row(in, y, 28.f), "Data integrity compromised", ui::withAlpha(ui::bad, flick ? 0.35f : 1.f));
	y += 34.f;
	// "restoring", with a bar, then what came back
	constexpr float kRestoreTime = 1.4f;
	const float done = std::clamp(age / kRestoreTime, 0.f, 1.f);
	const std::string where = n.server >= 0 ? m_w.servers[size_t(n.server)].name + ", " + m_w.subnets[size_t(m_w.servers[size_t(n.server)].subnet)].name
											: m_w.subnets[size_t(m_w.me().subnet)].name;
	if (done < 1.f) {
		p.text(row(in, y, 18.f), n.fallback ? "No clean snapshot. Rebooting..." : "Restoring from the last snapshot...", ui::cyan, fx::Align::Left, true);
		bar(p, { in.x0, y + 22.f, in.x1, y + 26.f }, done, ui::cyan);
	} else {
		p.text(row(in, y, 18.f), n.fallback ? "No clean snapshot left: emergency reboot" : "Restored from the last good snapshot", ui::cyan,
			fx::Align::Left, true);
		bar(p, { in.x0, y + 22.f, in.x1, y + 26.f }, 1.f, ui::withAlpha(ui::cyan, 0.4f));
	}
	y += 36.f;
	std::string by = n.by;
	if (!by.empty()) by[0] = char(std::toupper(static_cast<unsigned char>(by[0])));
	const std::string story = by + " crashed your rig. " +
		(n.fallback ? "You reboot at " + where + ", with the rig as it was."
					: "You are back at " + where + ", as you left it: rig and credits.");
	y = paragraph(p, in, y, story, ui::text, true, 16.f) + 4.f;
	if (n.corrupted > 0) {
		const std::string c1 = n.corrupted == 1 ? "1 snapshot was corrupted: Purger code got into its subnet."
												: std::to_string(n.corrupted) + " snapshots were corrupted: Purger code got into their subnets.";
		p.text(row(in, y, 16.f), c1, ui::warn, fx::Align::Left, true);
		y += 20.f;
	}
	y = section(p, in, y + 4.f, "Lost") + 2.f;
	auto lost = [&](Icon icon, const std::string& text) {
		drawIcon(p, icon, { in.x0 + 9.f, y + 9.f }, 16.f, ui::withAlpha(ui::bad, 0.85f));
		p.text({ in.x0 + 26.f, y, in.x1, y + 18.f }, text, ui::text, fx::Align::Left, true);
		y += 24.f;
	};
	if (n.cargoLost > 0) lost(Icon::Hold, "The hold: " + std::to_string(n.cargoLost) + (n.cargoLost == 1 ? " unit" : " units"));
	if (n.fragmentsLost > 0)
		lost(Icon::Fragment, std::to_string(n.fragmentsLost) + (n.fragmentsLost == 1 ? " code fragment" : " code fragments"));
	if (n.coresLost > 0) lost(Icon::CarrierCore, std::to_string(n.coresLost) + (n.coresLost == 1 ? " carrier core" : " carrier cores"));
	if (n.xpLost > 0) lost(Icon::Level, std::to_string(n.xpLost) + " experience toward level " + std::to_string(n.nextLevel));
	if (n.creditsAfter < n.creditsBefore) lost(Icon::Credits, thousands(n.creditsBefore - n.creditsAfter) + " credits earned since the snapshot");
	else if (n.creditsAfter > n.creditsBefore)
		lost(Icon::Credits, "Nothing in credits: back to " + thousands(n.creditsAfter) + " (you had " + thousands(n.creditsBefore) + ")");
	if (lines == 0) lost(Icon::Info, n.fallback ? "Nothing else: the rig came back as it was" : "Nothing else: the snapshot was fresh");
	const fx::Box btn{ c.x - 120.f, b.y1 - 52.f, c.x + 120.f, b.y1 - 18.f };
	if (button(p, btn, "RESUME  [Enter]", done >= 1.f, true)) closeRestore();
}


void Hud::paidPanel(fx::Painter& p, const fx::Box& area)
{
	const std::vector<ContractNotice>& paid = m_w.settled;
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.45f));
	m_panels.push_back(area);	// the map behind takes no clicks
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const int lost = int(std::count_if(paid.begin(), paid.end(), [](const ContractNotice& n) { return !n.failed.empty(); }));
	const int won = int(paid.size()) - lost;
	const bool many = paid.size() > 1;
	const bool total = won > 1;
	// a failed job's reason wraps over the width of the row
	constexpr float kWidth = 540.f, kReason = kWidth - 36.f - 26.f;
	float rows = 0.f;
	for (const ContractNotice& n : paid)
		rows += n.failed.empty() ? 46.f : 28.f + 17.f * std::ceil(p.textWidth(n.failed, true) / (kReason - 30.f));
	const float half = std::min(0.5f * (area.h() - 40.f), 0.5f * (150.f + rows + (total ? 30.f : 0.f)));
	const fx::Box b{ c.x - 270.f, c.y - half, c.x + 270.f, c.y + half };
	p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
	panel(p, b, lost == 0 ? (many ? "Contracts complete" : "Contract complete")
		: won == 0 ? (many ? "Contracts failed" : "Contract failed") : "Contracts settled");
	const fx::Box in = b.inset(18.f);
	float y = b.y0 + 38.f;
	p.text(row(in, y, 26.f), won == 0 ? "No payment" : "Payment received", won == 0 ? ui::bad : ui::good);
	y += 34.f;

	// the payout counts up once, then holds
	const float t = std::clamp(m_settledAge / 0.7f, 0.f, 1.f);
	const float shown = 1.f - (1.f - t) * (1.f - t);
	auto count = [&](int v) { return int(std::lround(float(v) * shown)); };
	auto kindIcon = [](ContractKind k) {
		switch (k) {
		case ContractKind::Delivery: return Icon::Hold;
		case ContractKind::Smuggle: return Icon::Darknet;
		case ContractKind::Bounty: return Icon::Swarm;
		case ContractKind::Quest: return Icon::Jobs;
		}
		return Icon::Jobs;
	};
	int credits = 0, xp = 0;
	for (const ContractNotice& n : paid) {
		auto standing = [&](float x0, float at) {
			if (n.standing == 0) return;
			const fx::Box r{ x0, at, in.x1, at + 18.f };
			p.text(r, std::string(factionName(n.faction)) + (n.standing > 0 ? " +" : " ") + std::to_string(n.standing),
				n.standing > 0 ? ui::good : ui::bad, fx::Align::Right, true);
			tip(r, "Your standing with " + std::string(factionName(n.faction)) + " moves by " + std::to_string(n.standing) +
				": now " + standingName(standingWith(m_w, n.faction)));
		};
		if (!n.failed.empty()) {
			drawIcon(p, kindIcon(n.kind), { in.x0 + 9.f, y + 10.f }, 16.f, ui::bad);
			p.text({ in.x0 + 26.f, y, in.x1 - 150.f, y + 20.f }, n.title, ui::text, fx::Align::Left, false);
			standing(in.x1 - 150.f, y + 1.f);
			y = paragraph(p, { in.x0 + 26.f, 0.f, in.x1, 0.f }, y + 21.f, n.failed, ui::dim, true, 17.f) + 8.f;
			continue;
		}
		credits += n.credits;
		xp += n.xp;
		drawIcon(p, kindIcon(n.kind), { in.x0 + 9.f, y + 10.f }, 16.f, ui::cyan);
		p.text({ in.x0 + 26.f, y, in.x1 - 190.f, y + 20.f }, n.title, ui::text, fx::Align::Left, false);
		drawIcon(p, Icon::Credits, { in.x1 - 176.f, y + 10.f }, 14.f, ui::warn);
		p.text({ in.x1 - 166.f, y, in.x1 - 80.f, y + 20.f }, "+" + thousands(count(n.credits)), ui::warn, fx::Align::Left, false);
		drawIcon(p, Icon::Level, { in.x1 - 70.f, y + 10.f }, 14.f, ui::cyan);
		p.text({ in.x1 - 60.f, y, in.x1, y + 20.f }, "+" + std::to_string(count(n.xp)), ui::cyan, fx::Align::Left, false);
		const std::string where = n.server >= 0 ? "Paid on docking at " + m_w.servers[size_t(n.server)].name
			: n.kind == ContractKind::Bounty ? "Paid when the last swarm went down" : "Paid on the spot";
		p.text({ in.x0 + 26.f, y + 20.f, in.x1, y + 38.f }, where, ui::dim, fx::Align::Left, true);
		standing(in.x1 - 190.f, y + 20.f);
		y += 46.f;
	}
	if (total) {
		p.line({ in.x0, y }, { in.x1, y }, ui::plate, 1.f);
		y += 6.f;
		p.text({ in.x0 + 26.f, y, in.x1 - 190.f, y + 20.f }, "Total", ui::label, fx::Align::Left, false);
		p.text({ in.x1 - 166.f, y, in.x1 - 80.f, y + 20.f }, "+" + thousands(count(credits)), ui::warn, fx::Align::Left, false);
		p.text({ in.x1 - 60.f, y, in.x1, y + 20.f }, "+" + std::to_string(count(xp)), ui::cyan, fx::Align::Left, false);
	}
	const fx::Box btn{ c.x - 110.f, b.y1 - 52.f, c.x + 110.f, b.y1 - 18.f };
	if (button(p, btn, "OK  [Enter]", true, true)) closeSettled();
}

} // namespace cr
