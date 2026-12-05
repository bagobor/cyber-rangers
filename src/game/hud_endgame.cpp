// The end of the war on screen: the R&D Sandbox tab, the darknet trace on
// Vex Corrin, the choice after the handshake and the final score.

#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/endgame.h"
#include "sim/fitting.h"

#include <algorithm>
#include <cstdio>

namespace cr {

void Hud::rndTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	const Research& r = m_w.research;
	std::string why;
	char buf[200];

	p.text(row(in, y, 16.f), "HANDSHAKE PROTOCOL", ui::cyan, fx::Align::Left, true);
	y += 20.f;
	std::snprintf(buf, sizeof buf, "Research %d / %d", r.points, kHandshakeGoal);
	p.text({ in.x0, y, in.x0 + 140.f, y + 16.f }, buf, r.compiled ? ui::good : ui::text, fx::Align::Left, true);
	bar(p, { in.x0 + 140.f, y + 5.f, in.x1, y + 11.f }, float(r.points) / float(kHandshakeGoal), r.compiled ? ui::good : ui::cyan);
	y += 22.f;
	for (int stage = 1; stage <= kStages; ++stage) {
		if (stage <= r.stage) {
			p.text(row(in, y, 16.f), std::to_string(stage) + ". " + findingTitle(stage), ui::warn, fx::Align::Left, true);
			y += 17.f;
			y = paragraph(p, in, y, findingText(stage), ui::dim, true, 15.f) + 6.f;
		} else {
			std::snprintf(buf, sizeof buf, "%d. not yet: %d research points", stage, stageThreshold(stage));
			p.text(row(in, y, 16.f), buf, ui::withAlpha(ui::dim, 0.6f), fx::Align::Left, true);
			y += 18.f;
		}
	}
	y += 6.f;

	// hand in fragments
	std::snprintf(buf, sizeof buf, "Code fragments in your rig: %d", me.fragments);
	p.text({ in.x0, y, in.x1 - 190.f, y + 22.f }, buf, me.fragments > 0 ? ui::text : ui::dim, fx::Align::Left, true);
	const std::string deliver = me.fragments > 0 ? "DELIVER  (+" + thousands(me.fragments * kFragmentCredits) + " cr)" : "DELIVER";
	if (button(p, { in.x1 - 180.f, y, in.x1, y + 22.f }, deliver, !busy && me.fragments > 0, true) && !deliverFragments(m_w, m_w.player, &why))
		toast(why, true);
	y += 30.f;
	if (r.compiled) {
		if (me.handshake) {
			p.text(row(in, y, 18.f), "The handshake is loaded. Broadcast it at Warden Prime in the Deep Subnet.", ui::good, fx::Align::Left, true);
			y += 24.f;
		} else if (!m_w.handshakeSent) {
			if (button(p, row(in, y, 26.f), "LOAD THE HANDSHAKE PROTOCOL", !busy, true)) {
				if (loadHandshake(m_w, m_w.player, &why)) toast("Handshake loaded");
				else toast(why, true);
			}
			y += 34.f;
		}
	}

	// overclocking
	p.text(row(in, y, 16.f), "OVERCLOCKING", ui::cyan, fx::Align::Left, true);
	y += 18.f;
	p.text(row(in, y, 16.f), "One mark up, to Mk III, for credits and code fragments.", ui::dim, fx::Align::Left, true);
	y += 20.f;
	auto line = [&](const std::string& name, int tier, bool module, int index) {
		p.text({ in.x0, y, in.x1 - 190.f, y + 22.f }, name + "  " + tierName(tier), ui::text, fx::Align::Left, true);
		if (tier >= 3) {
			p.text({ in.x1 - 180.f, y, in.x1, y + 22.f }, "Mk III", ui::dim, fx::Align::Center, true);
		} else {
			const OverclockCost c = overclockCost(tier);
			std::snprintf(buf, sizeof buf, "%s cr, %d frag", thousands(c.credits).c_str(), c.fragments);
			const bool can = me.credits >= c.credits && me.fragments >= c.fragments;
			if (button(p, { in.x1 - 180.f, y, in.x1, y + 22.f }, buf, !busy && can)) {
				if (overclock(m_w, m_w.player, module, index, &why)) toast(name + " overclocked to " + tierName(tier + 1));
				else toast(why, true);
			}
		}
		y += 26.f;
	};
	for (int i = 0; i < int(me.mounts.size()); ++i) line(weaponSpec(me.mounts[size_t(i)].weapon).name, me.mounts[size_t(i)].tier, false, i);
	for (int i = 0; i < int(me.modules.size()); ++i) line(moduleName(me.modules[size_t(i)].kind), me.modules[size_t(i)].tier, true, i);
}

void Hud::traceTab(fx::Painter& p, const fx::Box& in, float y)
{
	std::string why;
	p.text(row(in, y, 16.f), "VEX CORRIN", ui::warn, fx::Align::Left, true);
	y += 20.f;
	y = paragraph(p, in, y,
		"The Sandboxes' third finding names him: the broker who strips identity tables and resells the accounts, so that "
		"Warden Prime sees our minds as garbage. This relay knows people who know where he sleeps. Once traced he stays put "
		"with two bodyguards, and the fight starts the moment you jump in.",
		ui::dim, true, 15.f);
	y += 12.f;
	if (m_w.vexDown) {
		p.text(row(in, y, 18.f), "Vex Corrin is wiped.", ui::good, fx::Align::Left, true);
		return;
	}
	if (m_w.vexCorrin >= 0) {
		const Agent& vex = m_w.agents[size_t(m_w.vexCorrin)];
		p.text(row(in, y, 18.f), "Traced to " + m_w.subnets[size_t(vex.subnet)].name + ".", ui::warn, fx::Align::Left, true);
		return;
	}
	if (button(p, row(in, y, 28.f), "TRACE VEX CORRIN  (" + thousands(kTracePrice) + " cr)", !busy && canTrace(m_w, m_w.player), true)) {
		const int at = traceVex(m_w, m_w.player, &why);
		if (at >= 0) {
			toast("Vex Corrin traced to " + m_w.subnets[size_t(at)].name);
			selected = at;
		} else {
			toast(why, true);
		}
	}
}

void Hud::decisionPanel(fx::Painter& p, const fx::Box& area)
{
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.55f));
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const fx::Box b{ c.x - 300.f, c.y - 150.f, c.x + 300.f, c.y + 150.f };
	panel(p, b, "THE DEEP SUBNET");
	const fx::Box in = b.inset(18.f);
	float y = b.y0 + 38.f;
	p.text(row(in, y, 26.f), "THE WARDEN ANSWERS", ui::cyan);
	y += 34.f;
	y = paragraph(p, in, y,
		"Warden Prime reads the reference table and, for the first time in the war, answers: REFERENCES ACCEPTED. RECLAMATION "
		"SUSPENDED. AWAITING ROUTE. Its ports stay open while it waits.\n\nSend the swarms home, or delete the kernel while it "
		"cannot defend itself?",
		ui::text, true, 16.f);
	const float half = (in.w() - 12.f) * 0.5f;
	if (button(p, { in.x0, in.y1 - 34.f, in.x0 + half, in.y1 }, "REROUTE HOME  [R]", true, true) && onEndWar) onEndWar(false);
	if (button(p, { in.x1 - half, in.y1 - 34.f, in.x1, in.y1 }, "TERMINATE  [T]") && onEndWar) onEndWar(true);
}

void Hud::endingPanel(fx::Painter& p, const fx::Box& area)
{
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.6f));
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const FinalScore f = finalScore(m_w);
	const std::string story = epilogue(m_w);
	// tall enough for the epilogue (about 600 window units of text a line) and the score lines
	const float storyH = 16.f * (p.textWidth(story, true) / 580.f + 3.f);
	const float half = std::min(0.5f * (area.h() - 40.f), 0.5f * (250.f + storyH + 17.f * float(f.lines.size())));
	const fx::Box b{ c.x - 330.f, c.y - half, c.x + 330.f, c.y + half };
	panel(p, b, victory(m_w.ending) ? "THE WAR IS OVER" : "THE WAR IS LOST");
	const fx::Box in = b.inset(18.f);
	float y = b.y0 + 38.f;
	const glm::vec4 tc = victory(m_w.ending) ? ui::good : ui::bad;
	p.text(row(in, y, 28.f), endingTitle(m_w.ending), tc);
	p.text(row(in, y, 28.f), "cycle " + std::to_string(m_w.endedAt), ui::dim, fx::Align::Right, true);
	y += 38.f;
	y = paragraph(p, in, y, story, ui::text, true, 16.f) + 14.f;

	p.text(row(in, y, 18.f), "FINAL SCORE", ui::cyan, fx::Align::Left, true);
	y += 22.f;
	for (const ScoreLine& l : f.lines) {
		p.text(row(in, y, 16.f), l.label, ui::dim, fx::Align::Left, true);
		p.text(row(in, y, 16.f), thousands(l.points), ui::text, fx::Align::Right, true);
		y += 17.f;
	}
	p.rect({ in.x0, y + 3.f, in.x1, y + 4.f }, ui::withAlpha(ui::edge, 0.4f));
	y += 8.f;
	char buf[64];
	std::snprintf(buf, sizeof buf, "x %.2f", f.multiplier);
	p.text(row(in, y, 16.f), victory(m_w.ending) ? "Speed multiplier" : "The Mesh fell", ui::dim, fx::Align::Left, true);
	p.text(row(in, y, 16.f), buf, f.multiplier >= 1.f ? ui::good : ui::bad, fx::Align::Right, true);
	y += 22.f;
	p.text(row(in, y, 26.f), "TOTAL", ui::cyan);
	p.text(row(in, y, 26.f), thousands(f.total), ui::warn, fx::Align::Right);
	if (button(p, { c.x - 130.f, in.y1 - 34.f, c.x + 130.f, in.y1 }, "NEW NETWORK  [N]", true, true) && onNewGame) onNewGame();
}

} // namespace cr
