// The HUD on a sortie: a flight through the subnet's own sector.

#include "game/hud.h"
#include "game/hud_style.h"
#include "game/sortie_view.h"

#include "sim/flight.h"
#include "sim/salvage.h"
#include "sim/standing.h"
#include "sim/tech.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace cr {

namespace {

const glm::vec4 kGateColor{ 0.3f, 1.f, 1.f, 1.f };

glm::vec4 alertColor(int alert) { return alert >= 4 ? ui::bad : alert >= 2 ? ui::warn : ui::text; }

int units(const SalvageArray& a) { return std::accumulate(a.begin(), a.end(), 0); }

} // namespace

/// The sector from above: where the rig has been, and what it found there.
void Hud::sortieMap(fx::Painter& p, const fx::Box& b)
{
	const Sortie& s = *sortie;
	p.roundRect(b, glm::vec4(0.01f, 0.02f, 0.035f, 0.88f), 4.f, ui::withAlpha(ui::edge, 0.8f), 1.f);
	const fx::Box in = b.inset(4.f);
	const auto at = [&](glm::vec2 q) {
		return glm::vec2(in.x0 + (q.x / kSectorHalf.x * 0.5f + 0.5f) * in.w(), in.y0 + (q.y / kSectorHalf.y * 0.5f + 0.5f) * in.h());
	};
	const auto seen = [&](glm::vec2 q) { return s.seen[size_t(sectorCell(q))] != 0; };
	// the lit floor, a row's run of cells at a time
	for (int r = 0; r < kSectorRows; ++r)
		for (int c = 0; c < kSectorCols; ++c) {
			if (!s.seen[size_t(r * kSectorCols + c)]) continue;
			int e = c;
			while (e + 1 < kSectorCols && s.seen[size_t(r * kSectorCols + e + 1)]) ++e;
			const glm::vec2 a = at(cellCentre(r * kSectorCols + c) - glm::vec2(kSectorCell * 0.5f)), z = at(cellCentre(r * kSectorCols + e) + glm::vec2(kSectorCell * 0.5f));
			p.rect({ a.x, std::min(a.y, z.y), z.x, std::max(a.y, z.y) }, glm::vec4(0.1f, 0.2f, 0.28f, 0.9f));
			c = e;
		}
	for (const FlightWall& w : s.sector.walls) {
		if (!seen((w.lo + w.hi) * 0.5f) && !seen(w.lo + 0.1f) && !seen(w.hi - 0.1f)) continue;
		const glm::vec2 a = at(w.lo), z = at(w.hi);
		p.rect({ a.x, a.y, z.x, z.y }, glm::vec4(0.35f, 0.5f, 0.6f, 1.f));
	}
	for (const SortieLandmark& l : s.sector.landmarks)
		if (seen(l.pos)) p.diamond(at(l.pos), 4.f, landmarkColor(m_w, l.server));
	for (const SortieCluster& c : s.sector.clusters)
		if (c.state == SortieCluster::State::Floor && seen(c.pos)) p.circle(at(c.pos), 2.f, ui::data);
	if (s.sector.foundry && seen(*s.sector.foundry)) p.diamond(at(*s.sector.foundry), 4.f, ui::warn);
	for (const RiftEnemy& e : s.fight.enemies)
		if (e.active() && seen(e.pos)) p.circle(at(e.pos), 1.5f, ui::bad);
	ring(p, at(s.sector.gate), 4.f, kGateColor, 1.5f);
	p.circle(at(s.fight.pos), 2.5f, glm::vec4(1.f));
}

void Hud::drawSortie(fx::Painter& p, const fx::Box& area)
{
	const Sortie& s = *sortie;
	const RiftRun& r = s.fight;
	const auto seen = [&s](glm::vec2 q) { return s.seen[size_t(sectorCell(q))] != 0; };
	flightBars(p, area, seen);

	// the servers' names, on the floor below them
	const fx::Box open{ area.x0 + 8.f, area.y0 + 44.f, area.x1 - 8.f, area.y1 - 8.f };
	if (riftView)
		for (const SortieLandmark& l : s.sector.landmarks) {
			glm::vec2 at;
			if (!seen(l.pos) || !riftView->project(RiftView::toWorld(l.pos + glm::vec2(0.f, 2.6f), 0.f), area, at)) continue;
			if (at.x > open.x0 && at.x < open.x1 && at.y > open.y0 && at.y < open.y1)
				p.text({ at.x - 120.f, at.y - 8.f, at.x + 120.f, at.y + 8.f }, m_w.servers[size_t(l.server)].name, landmarkColor(m_w, l.server), fx::Align::Center, true);
		}

	// the foundry: its name until it works, then its hull and the time it still needs
	bool foundryInView = false;
	if (glm::vec2 at; s.sector.foundry && riftView && seen(*s.sector.foundry) && riftView->project(RiftView::toWorld(*s.sector.foundry - glm::vec2(0.f, 2.6f), 0.5f), area, at)) {
		foundryInView = at.x > open.x0 && at.x < open.x1 && at.y > open.y0 + 24.f && at.y < open.y1;
		if (foundryInView) {
			const bool working = s.foundry.state == Foundry::State::Working;
			std::string name = "Foundry";
			if (working) name += "  " + clock(kFoundryTime - s.foundry.done);
			if (s.foundry.state == Foundry::State::Done) name += " done";
			if (s.foundry.state == Foundry::State::Lost) name += " lost";
			const glm::vec4 c = s.foundry.state == Foundry::State::Lost ? ui::bad : s.foundry.state == Foundry::State::Done ? ui::good : ui::warn;
			p.text({ at.x - 100.f, at.y - 26.f, at.x + 100.f, at.y - 10.f }, name, c, fx::Align::Center, true);
			if (working) {
				const float frac = s.foundry.hull / (kFoundryHull * detail::hitScale(r.grade));
				bar(p, { at.x - 45.f, at.y - 8.f, at.x + 45.f, at.y - 2.f }, frac, frac < 0.35f ? ui::bad : ui::good);
			}
		}
	}

	// the way back to the gate, at the screen's edge once it is out of sight
	if (glm::vec2 at, me; riftView && !r.over() && riftView->project(RiftView::toWorld(s.sector.gate), area, at) &&
		riftView->project(RiftView::toWorld(r.pos), area, me)) {
		const fx::Box edge{ area.x0 + 36.f, area.y0 + 76.f, area.x1 - 36.f, area.y1 - 36.f };
		if (at.x < edge.x0 || at.x > edge.x1 || at.y < edge.y0 || at.y > edge.y1) {
			const glm::vec2 d = at - me;
			float k = 1.f;
			if (d.x > 0.f) k = std::min(k, (edge.x1 - me.x) / d.x);
			if (d.x < 0.f) k = std::min(k, (edge.x0 - me.x) / d.x);
			if (d.y > 0.f) k = std::min(k, (edge.y1 - me.y) / d.y);
			if (d.y < 0.f) k = std::min(k, (edge.y0 - me.y) / d.y);
			// an arrow closer to the rig than its panels: they cover the corners
			k = std::min(k, 190.f / std::max(1.f, glm::length(d)));
			const glm::vec2 tip = me + d * k, u = glm::normalize(d), n{ -u.y, u.x };
			const float a = s.tow.empty() ? 0.6f : 0.75f + 0.25f * std::sin(r.time * 5.f);
			p.triangle(tip, tip - u * 16.f + n * 8.f, tip - u * 16.f - n * 8.f, ui::withAlpha(kGateColor, a));
			const glm::vec2 t = tip - u * 32.f;
			p.text({ t.x - 40.f, t.y - 8.f, t.x + 40.f, t.y + 8.f }, "GATE", ui::withAlpha(kGateColor, a), fx::Align::Center, true);
		}
	}

	// top bar
	const fx::Box top{ area.x0, area.y0, area.x1, area.y0 + 40.f };
	m_panels.push_back(top);
	p.rect(top, glm::vec4(0.01f, 0.03f, 0.05f, 0.92f));
	p.rect({ top.x0, top.y1 - 1.f, top.x1, top.y1 }, ui::withAlpha(ui::cyan, 0.6f));
	float x = top.x0 + 16.f;
	auto item = [&](const std::string& label, const std::string& value, glm::vec4 c, const std::string& note = {}) {
		p.text({ x, top.y0 + 4.f, x + 200.f, top.y0 + 18.f }, label, ui::dim, fx::Align::Left, true);
		p.text({ x, top.y0 + 17.f, x + 200.f, top.y1 - 3.f }, value, c);
		const float w = std::max(p.textWidth(value), p.textWidth(label, true));
		if (!note.empty()) tip({ x - 6.f, top.y0, x + w + 6.f, top.y1 }, note);
		x += w + 28.f;
	};
	item("Sector", m_w.subnets[size_t(r.subnet)].name, ui::text);
	item("Alert", std::to_string(s.alert) + " / " + std::to_string(kAlertMax), alertColor(s.alert),
		"The defense climbs a level every " + std::to_string(int(kAlertEvery)) + " seconds and sends a stronger pack each time. At " + std::to_string(kAlertMax) +
			" a pack comes every " + std::to_string(int(kPackEvery)) + " seconds.");
	item("Next pack", clock(s.nextPack), s.nextPack < 5.f ? ui::bad : ui::text);
	item("In tow", std::to_string(s.tow.size()) + " / " + std::to_string(kTowMax), s.tow.empty() ? ui::dim : ui::data,
		"Fly over a cluster to hook it. Each one slows the rig by " + std::to_string(int(kTowDrag * 100.f + 0.5f)) + "%. A hit on the hull shakes the last one loose.");
	item("Banked", std::to_string(units(s.banked)), units(s.banked) ? ui::good : ui::dim,
		"Packets you brought through the gate. They go to the hold when you leave.");
	item("Hold free", std::to_string(s.holdFree), s.holdFree > 0 ? ui::text : ui::bad);
	if (riftAutopilot) p.text({ x, top.y0, top.x1 - 16.f, top.y1 }, "AUTOPILOT", ui::cyan, fx::Align::Right);

	flightRig(p, area);
	flightControls(p, area, "JACK OUT", false);

	const float mw = area.h() < 560.f ? 150.f : 210.f;
	const fx::Box map{ area.x1 - 12.f - mw, top.y1 + 10.f, area.x1 - 12.f, top.y1 + 10.f + mw * kSectorHalf.y / kSectorHalf.x };
	m_panels.push_back(map);
	sortieMap(p, map);

	// one line under the bar: what matters now
	const fx::Box mid{ area.x0, area.y0 + 56.f, area.x1, area.y0 + 84.f };
	const float blink = 0.7f + 0.3f * std::sin(r.time * 6.f);
	if (!r.over()) {
		if (sortieAlertAge < 2.f)
			p.text(mid, s.alert >= kAlertMax ? "ALERT AT ITS HEIGHT" : "ALERT " + std::to_string(s.alert), ui::withAlpha(alertColor(s.alert), std::min(1.f, 2.f - sortieAlertAge)), fx::Align::Center);
		else if (s.gateTime > 0.f)
			p.text(mid, "HOLD HERE TO LEAVE", ui::withAlpha(kGateColor, blink), fx::Align::Center);
		else if (s.foundry.state == Foundry::State::Working && glm::length(r.pos - *s.sector.foundry) > kFoundryReach)
			p.text(mid, "THE FOUNDRY STOPPED: FLY BACK INTO ITS RING", ui::withAlpha(ui::bad, blink), fx::Align::Center);
		else if (s.foundry.state == Foundry::State::Idle && foundryInView)
			p.text(mid, "DOCK AT THE FOUNDRY TO START IT, THEN GUARD IT", ui::withAlpha(ui::warn, blink), fx::Align::Center);
		else if (!s.tow.empty() && s.holdFree == 0)
			p.text(mid, "HOLD FULL: THE GATE TAKES NO MORE", ui::withAlpha(ui::warn, blink), fx::Align::Center);
		else if (int(s.tow.size()) == kTowMax)
			p.text(mid, "TOW FULL: BANK IT AT THE GATE", ui::withAlpha(ui::data, blink), fx::Align::Center);
		else if (r.time < 5.f)
			p.text(mid, "FIND LOST PACKETS, TOW THEM TO THE GATE", ui::withAlpha(ui::text, std::min(1.f, 5.f - r.time)), fx::Align::Center);
	} else {
		const char* what = "";
		glm::vec4 c = ui::text;
		switch (r.outcome) {
		case RiftOutcome::Cleared: what = "OUT BY THE GATE"; c = ui::good; break;
		case RiftOutcome::Crashed: what = "RIG CRASHED"; c = ui::bad; break;
		case RiftOutcome::JackedOut: what = "JACKED OUT"; c = ui::warn; break;
		case RiftOutcome::Collapsed:
		case RiftOutcome::Running: break;
		}
		p.text({ area.x0, centre(area).y - 20.f, area.x1, centre(area).y + 20.f }, what, c, fx::Align::Center);
	}
}

void Hud::sortieReportPanel(fx::Painter& p, const fx::Box& area)
{
	const SortieReport& rep = m_w.sortieReport;
	const RiftOutcome out = RiftOutcome(rep.outcome);
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.45f));
	m_panels.push_back(area);	// the map behind takes no clicks
	const glm::vec2 c = centre(area);
	const bool crashed = out == RiftOutcome::Crashed, loaded = out == RiftOutcome::Running;
	const int kinds = int(std::count_if(rep.banked.begin(), rep.banked.end(), [](int n) { return n > 0; }));
	const float rows = loaded ? 0.f : float(std::max(1, kinds)) + (rep.left > 0 ? 1.f : 0.f) + 1.f + (rep.xp > 0 ? 1.f : 0.f) + (crashed ? 0.f : 1.f) + (rep.foundryDone || rep.foundryLost ? 1.f : 0.f);
	const bool choose = m_w.sortieEnd.partDue;
	const float foot = choose ? 98.f : 52.f;	// the buttons, and what the choices do
	const float half = std::min(0.5f * (area.h() - 16.f), 0.5f * (92.f + foot + 26.f * rows));
	// a low screen packs the rows closer
	const float step = rows > 0.f ? std::min(26.f, (2.f * half - 92.f - foot) / rows) : 26.f;
	const fx::Box b{ c.x - 290.f, c.y - half, c.x + 290.f, c.y + half };
	p.roundRect(b, glm::vec4(0.01f, 0.02f, 0.035f, 1.f), 6.f, ui::withAlpha(ui::cyan, 0.5f), 1.f);
	panel(p, b, "Sortie summary");
	const fx::Box in = b.inset(18.f);
	float y = b.y0 + 36.f;

	const std::string where = rep.subnet >= 0 ? m_w.subnets[size_t(rep.subnet)].name : std::string("?");
	p.text(row(in, y, 22.f), "Sortie at " + where, ui::cyan);
	y += 26.f;
	std::string verdict;
	glm::vec4 vc = ui::text;
	switch (out) {
	case RiftOutcome::Cleared: verdict = "Out by the gate after " + clock(rep.seconds) + ", alert " + std::to_string(rep.alert); vc = ui::good; break;
	case RiftOutcome::JackedOut: verdict = "Jacked out after " + clock(rep.seconds) + ", alert " + std::to_string(rep.alert) + (rep.towLost > 0 ? ": " + std::to_string(rep.towLost) + " in tow stay behind" : std::string()); vc = ui::warn; break;
	case RiftOutcome::Crashed: verdict = "Your rig crashed after " + clock(rep.seconds) + (rep.bankLost > 0 ? ": " + std::to_string(rep.bankLost) + " banked went down with it" : std::string()); vc = ui::bad; break;
	case RiftOutcome::Collapsed:
	case RiftOutcome::Running: verdict = "You are back from the sector. The flight still costs its cycle."; break;
	}
	p.text(row(in, y, 16.f), verdict, vc, fx::Align::Left, true);
	y += 26.f;

	if (!loaded) {
		const float t = std::clamp(m_sortieReportAge / 0.8f, 0.f, 1.f), shown = 1.f - (1.f - t) * (1.f - t);
		auto tally = [&](int v) { return std::to_string(int(std::lround(float(v) * shown))); };
		auto line = [&](const std::string& label, const std::string& value, glm::vec4 vcol) {
			p.text({ in.x0 + 26.f, y, in.x1 - 150.f, y + 20.f }, label, ui::text);
			p.text({ in.x1 - 150.f, y, in.x1, y + 20.f }, value, vcol, fx::Align::Right);
			y += step;
		};
		const auto icon = [&](Icon i, glm::vec4 col) { drawIcon(p, i, { in.x0 + 9.f, y + 10.f }, 15.f, col); };
		for (int k = 0; k < kSalvage; ++k) {
			if (rep.banked[size_t(k)] == 0) continue;
			drawSalvage(p, Salvage(k), { in.x0 + 9.f, y + 10.f }, 15.f);
			line(salvageName(Salvage(k)), "+" + tally(rep.banked[size_t(k)]), salvageColor(Salvage(k)));
		}
		if (kinds == 0) {
			icon(Icon::Packets, ui::dim);
			line("Packets banked", "none", ui::dim);
		}
		if (rep.left > 0) {
			icon(Icon::Packets, ui::dim);
			line("Left in the sector", std::to_string(rep.left), ui::dim);
		}
		icon(Icon::Kill, ui::bad);
		line("Daemons deleted", std::to_string(rep.kills), ui::text);
		if (rep.xp > 0) {
			icon(Icon::Level, ui::cyan);
			line("Experience", "+" + tally(rep.xp), ui::cyan);
		}
		if (!crashed) {
			const glm::vec4 hc = rep.hullLost > 0 ? ui::bad : ui::good;
			icon(Icon::Hull, hc);
			line("Hull lost", rep.hullLost > 0 ? "-" + std::to_string(rep.hullLost) : std::string("none"), hc);
		}
		if (rep.foundryDone) {
			icon(Icon::Clean, ui::good);
			line(crashed ? "Foundry finished, part lost in the crash" : "Foundry finished", rep.cleaned > 0 ? "infection -" + std::to_string(rep.cleaned) + "%" : std::string("part built"), ui::good);
		} else if (rep.foundryLost) {
			icon(Icon::Infected, ui::bad);
			line("Foundry destroyed", "no part", ui::bad);
		}
	}

	if (choose) {
		const int hub = partHub(m_w, m_w.sortieEnd.subnet);
		const Agent& me = m_w.me();
		const float mid = centre(b).x, gap = 6.f, top = b.y1 - foot + 2.f;
		const fx::Box left{ in.x0, top, mid - gap, b.y1 - 18.f }, right{ mid + gap, top, in.x1, b.y1 - 18.f };
		const auto option = [&](const fx::Box& o, const std::string& label, const std::string& does, const std::string& also, bool on, PartUse use) {
			p.text({ o.x0, o.y0, o.x1, o.y0 + 16.f }, does, on ? ui::text : ui::dim, fx::Align::Center, true);
			p.text({ o.x0, o.y0 + 18.f, o.x1, o.y0 + 34.f }, also, ui::dim, fx::Align::Center, true);
			if (button(p, { o.x0, o.y1 - 34.f, o.x1, o.y1 }, label, on, on) && onUsePart) onUsePart(use);
		};
		const Faction owner = m_w.subnets[size_t(m_w.sortieEnd.subnet)].owner;
		if (hub >= 0) {
			const Server& s = m_w.servers[size_t(hub)];
			option(left, std::string("PART TO THE HUB") + (touch ? "" : "  [1]"), s.name,
				std::string(projectSpec(s.project).name) + " +" + std::to_string(kPartUnits) +
					(owner == Faction::None ? std::string() : ", standing +" + std::to_string(kPartStanding)), true, PartUse::Hub);
		} else {
			option(left, "PART TO THE HUB", "No hub has a project", "", false, PartUse::Hub);
		}
		const int patch = std::min(me.maxHull - me.hull, int(std::lround(kPartHull * float(me.maxHull))));
		option(right, std::string("PART TO THE RIG") + (touch ? "" : "  [2]"), "Renews its most worn part", patch > 0 ? "Hull +" + std::to_string(patch) : std::string("Hull is full"), true, PartUse::Rig);
		return;
	}
	const fx::Box btn{ c.x - 110.f, b.y1 - 52.f, c.x + 110.f, b.y1 - 18.f };
	if (button(p, btn, touch ? "END CYCLE" : "END CYCLE  [Enter]", true, true) && onCloseSortie) onCloseSortie();
}

} // namespace cr
