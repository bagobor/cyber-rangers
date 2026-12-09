// The job board (JOBS tab), the contracts the player holds, their markers on
// the map, and the console where text quests play.

#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/contracts.h"
#include "sim/standing.h"

#include <algorithm>
#include <cstdio>

namespace cr {

namespace {

const glm::vec4 consoleText{ 0.55f, 1.f, 0.62f, 1.f };
const glm::vec4 consoleDim{ 0.3f, 0.62f, 0.38f, 1.f };

std::string cycleName(int c)
{
	char buf[16];
	std::snprintf(buf, sizeof buf, "C%03d", c);
	return buf;
}

} // namespace

/// Lines of `text` no wider than `width`; a newline starts a new paragraph.
std::vector<std::string> wrapLines(const fx::Painter& p, const std::string& text, float width, bool small)
{
	std::vector<std::string> out;
	size_t start = 0;
	while (start <= text.size()) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos) end = text.size();
		const std::string para = text.substr(start, end - start);
		std::string line, word;
		auto flush = [&] {
			if (word.empty()) return;
			const std::string next = line.empty() ? word : line + " " + word;
			if (!line.empty() && p.textWidth(next, small) > width) {
				out.push_back(line);
				line = word;
			} else line = next;
			word.clear();
		};
		for (char ch : para) {
			if (ch == ' ') flush();
			else word += ch;
		}
		flush();
		out.push_back(line);	// an empty paragraph keeps the blank line
		start = end + 1;
	}
	return out;
}

std::string contractStatus(const Contract& c, const ContractOutlook& o, ContractLevel& level)
{
	level = ContractLevel::Fine;
	if (!o.timed) return "console open";
	const std::string left = o.left <= 0 ? std::string("this cycle is the last") : count(o.left, "cycle", "cycles") + " left";
	const bool carry = c.kind == ContractKind::Delivery || c.kind == ContractKind::Smuggle;
	if (!carry) {	// a bounty: the count, and the clock; its fights take time, so it presses a cycle sooner
		level = o.spare < 0 ? ContractLevel::Lost : o.spare <= 2 ? ContractLevel::Tight : ContractLevel::Fine;
		return std::to_string(c.progress) + " of " + std::to_string(c.amount) + " deleted, " + left;
	}
	if (o.away == 0) {
		level = ContractLevel::Here;
		return "dock to deliver, " + left;
	}
	if (o.away < 0) {
		level = ContractLevel::Tight;
		return "no route open, " + left;
	}
	if (o.spare < 0) {
		level = ContractLevel::Lost;
		return count(o.away, "cycle", "cycles") + " away, only " + std::to_string(std::max(0, o.left)) + " left";
	}
	level = o.spare <= 1 ? ContractLevel::Tight : ContractLevel::Fine;
	// with no charted route PLOT ROUTE cannot fly there yet: the row keeps what is to spare by
	// the network's shortest way, and the tip gives that way's length
	return (o.charted ? count(o.away, "cycle", "cycles") + " away, " : std::string("uncharted way, ")) +
		(o.spare == 0 ? std::string("none") : std::to_string(o.spare)) + " to spare";
}

std::string contractTip(const World& w, const Contract& c, const ContractOutlook& o)
{
	std::string t;
	const std::string due = " by " + cycleName(c.deadline) + ".";
	switch (c.kind) {
	case ContractKind::Delivery:
		t = count(c.amount, "sealed unit", "sealed units") + " in your hold, due at " + w.servers[size_t(c.target)].name + due;
		break;
	case ContractKind::Smuggle:
		t = count(c.amount, "unit", "units") + " of contraband in your hold, due at " + w.servers[size_t(c.target)].name + due +
			" Coalition security may scan the hold in any subnet it guards.";
		break;
	case ContractKind::Bounty:
		t = "Delete " + count(c.amount, "Purger swarm", "Purger swarms") + (c.target >= 0 ? " in " + w.subnets[size_t(c.target)].name : std::string(" anywhere")) + due;
		if (c.target >= 0)
			t += o.away == 0 ? std::string(" Your rig is there.") : o.away < 0 ? std::string(" No route there is open.")
				: " It is " + count(o.away, "cycle", "cycles") + (o.charted ? " away." : " away, across subnets you have yet to chart.");
		break;
	case ContractKind::Quest: {
		const QuestOffer* q = questOffer(w, c.quest);
		return q ? q->blurb : std::string();
	}
	}
	// the row says "uncharted way": the tip gives its length
	if (c.kind != ContractKind::Bounty && !o.charted && o.away > 0)
		t += " The shortest way is " + count(o.away, "cycle", "cycles") + ", across subnets you have yet to chart.";
	const Faction f = serverFaction(w, c.issuer);
	t += " Posted by " + w.servers[size_t(c.issuer)].name;
	t += f == Faction::None ? std::string(".") : std::string(": a miss costs standing with ") + factionName(f) + ".";
	return t;
}

float Hud::paragraph(fx::Painter& p, const fx::Box& b, float y, const std::string& text, glm::vec4 color, bool small, float lineH)
{
	for (const std::string& line : wrapLines(p, text, b.w(), small)) {
		if (!line.empty()) p.text({ b.x0, y, b.x1, y + lineH }, line, color, fx::Align::Left, small);
		y += line.empty() ? lineH * 0.5f : lineH;
	}
	return y;
}

void Hud::jobsTab(fx::Painter& p, const fx::Box& in, float y)
{
	Agent& me = m_w.me();
	std::string why;
	const int server = me.docked;
	y = standingLine(p, in, y);
	const bool hires = standingPerks(standingWith(m_w, serverFaction(m_w, server))).jobs;
	y = section(p, in, y, "On the board", hires ? std::string() : std::string("they will not hire you"));
	const std::vector<int> offers = offersAt(m_w, server);
	if (offers.empty()) {
		p.text(row(in, y, 16.f), "Nothing posted. Boards repost every 15 cycles.", ui::dim, fx::Align::Left, true);
		y += 20.f;
	}
	for (int index : offers) {
		const Contract c = m_w.contracts[size_t(index)];
		const bool console = c.kind == ContractKind::Quest;
		p.text({ in.x0 + 4.f, y, in.x1 - 170.f, y + 18.f }, contractTitle(m_w, c), console ? consoleText : ui::text, fx::Align::Left, false);
		const int pay = jobPay(m_w, me, c);
		p.text({ in.x1 - 170.f, y, in.x1 - 92.f, y + 18.f }, thousands(pay) + " cr", ui::warn, fx::Align::Right, true);
		if (pay != c.reward)
			tip({ in.x1 - 170.f, y, in.x1 - 92.f, y + 18.f }, "Posted at " + thousands(c.reward) + " cr; your standing here makes it " + thousands(pay) +
				" (console jobs add their own pay on a win)");
		const fx::Box btn{ in.x1 - 84.f, y, in.x1, y + 22.f };
		if (button(p, btn, console ? "RUN" : "ACCEPT", !busy && hires, true)) {
			if (console) {
				if (onStartQuest) onStartQuest(c.id);
				return;
			}
			if (acceptContract(m_w, m_w.player, c.id, &why)) toast("Contract taken: " + contractTitle(m_w, c));
			else toast(why, true);
			return;
		}
		y = paragraph(p, { in.x0 + 4.f, 0.f, in.x1 - 92.f, 0.f }, y + 20.f, contractLine(m_w, c), ui::dim, true, 15.f);
		y += 8.f;
	}

	y += 6.f;
	const std::vector<int> held = contractsOf(m_w, m_w.player);
	char buf[64];
	std::snprintf(buf, sizeof buf, "YOUR CONTRACTS  %d / %d", int(held.size()), kMaxContracts);
	p.text(row(in, y, 16.f), buf, ui::cyan, fx::Align::Left, true);
	y += 20.f;
	if (held.empty()) {
		p.text(row(in, y, 16.f), "None. Take a job here or at any hub or darknet relay.", ui::dim, fx::Align::Left, true);
		y += 20.f;
	}
	for (int index : held) {
		const Contract c = m_w.contracts[size_t(index)];
		p.text({ in.x0 + 4.f, y, in.x1 - 170.f, y + 18.f }, contractTitle(m_w, c), ui::text, fx::Align::Left, false);
		p.text({ in.x1 - 170.f, y, in.x1 - 92.f, y + 18.f }, thousands(jobPay(m_w, me, c)) + " cr", ui::warn, fx::Align::Right, true);
		if (c.kind == ContractKind::Quest) {
			if (button(p, { in.x1 - 84.f, y, in.x1, y + 22.f }, "RUN", !busy, true) && onStartQuest) {
				onStartQuest(c.id);
				return;
			}
		} else if (button(p, { in.x1 - 84.f, y, in.x1, y + 22.f }, "DROP", !busy)) {
			abandonContract(m_w, m_w.player, c.id);
			toast("Contract dropped");
			return;
		}
		y = paragraph(p, { in.x0 + 4.f, 0.f, in.x1 - 92.f, 0.f }, y + 20.f, contractLine(m_w, c), ui::dim, true, 15.f);
		y += 8.f;
	}
	if (m_w.servers[size_t(server)].kind == ServerKind::Darknet) {
		y += 6.f;
		paragraph(p, in, y, "Smuggled cargo is contraband: Coalition security may scan your hold in any subnet it guards, unless you sit docked at a relay.",
			ui::warn, true, 15.f);
	}
}

void Hud::jobMarkers(fx::Painter& p, const fx::Box& area)
{
	for (int index : contractsOf(m_w, m_w.player)) {
		const int subnet = contractSubnet(m_w, m_w.contracts[size_t(index)]);
		if (subnet < 0) continue;
		glm::vec2 at;
		if (!m_map.project(m_map.subnetPos(m_w, subnet) + glm::vec3(0.f, 0.f, 0.75f), area, at)) continue;
		const float half = p.textWidth(m_w.subnets[size_t(subnet)].name, true) * 0.5f;
		p.diamond({ at.x - half - 10.f, at.y + 8.f }, 5.f, ui::cyan);
	}
}

void Hud::consolePanel(fx::Painter& p, const fx::Box& area)
{
	QuestRun& r = *quest;
	// the console takes the whole screen's mouse
	m_panels.push_back(area);
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.55f));
	const float w = std::min(820.f, area.w() - 80.f), h = std::min(640.f, area.h() - 80.f);
	const fx::Box b{ area.x0 + (area.w() - w) * 0.5f, area.y0 + (area.h() - h) * 0.5f, area.x0 + (area.w() + w) * 0.5f,
		area.y0 + (area.h() + h) * 0.5f };
	p.roundRect(b, glm::vec4(0.01f, 0.03f, 0.02f, 0.98f), 6.f);
	p.frame(b, ui::withAlpha(consoleText, 0.6f), 1.f);
	const fx::Box head{ b.x0 + 1.f, b.y0 + 1.f, b.x1 - 1.f, b.y0 + 28.f };
	p.rect(head, glm::vec4(0.03f, 0.12f, 0.06f, 1.f));
	p.text({ head.x0 + 10.f, head.y0, head.x1 - 10.f, head.y1 }, "CONSOLE  //  " + r.def->title, consoleText, fx::Align::Left, false);
	const fx::Box in{ b.x0 + 18.f, b.y0 + 38.f, b.x1 - 18.f, b.y1 - 14.f };
	float y = in.y0;
	const std::string status = questStatus(r);
	if (!status.empty()) {
		p.text(row(in, y, 18.f), status, ui::cyan, fx::Align::Left, true);
		y += 24.f;
	}
	if (!r.echo.empty()) {
		y = paragraph(p, in, y, "> " + r.echo, consoleDim, true, 16.f);
		y += 6.f;
	}
	y = paragraph(p, in, y, questText(r), consoleText, false, 20.f);
	y += 14.f;

	if (r.over()) {
		const bool won = r.outcome > 0;
		const int credits = questCredits(m_w, r);
		std::string result = won ? "JOB DONE.  +" + thousands(credits) + " credits" : "JOB FAILED." + (credits < 0 ? "  -" + thousands(-credits) + " credits" : std::string());
		p.text(row(in, y, 20.f), result, won ? ui::good : ui::bad, fx::Align::Left, false);
		// what the faction makes of it, the same numbers finishQuest() applies
		if (const QuestStanding st = questStanding(m_w, r); st.faction != Faction::None && st.delta != 0) {
			const int after = std::clamp(standingValue(m_w, st.faction) + st.delta, kStandingMin, kStandingMax);
			const fx::Box sb{ in.x0, y + 26.f, in.x1, y + 44.f };
			p.text(sb, std::string(factionName(st.faction)) + (st.delta > 0 ? " +" : " ") + std::to_string(st.delta) + " standing, now " +
				standingName(standingTier(after)), st.delta > 0 ? ui::good : ui::bad, fx::Align::Left, true);
			tip(sb, r.def->where == ServerKind::Darknet ? std::string("The relay answers to nobody, but ") + factionName(st.faction) +
				" own this subnet and hear what you did here." : std::string("The hub's faction remembers how the job went and what you chose on the way."));
		}
		if (button(p, { in.x1 - 230.f, in.y1 - 30.f, in.x1, in.y1 }, "CLOSE CONSOLE  [Enter]", true, true) && onCloseQuest) onCloseQuest();
		return;
	}
	// the choices, numbered for the keyboard
	const std::vector<int> open = questChoices(r);
	for (int k = 0; k < int(open.size()); ++k) {
		const std::string label = std::to_string(k + 1) + ".  " + questChoiceText(r, open[size_t(k)]);
		const std::vector<std::string> lines = wrapLines(p, label, in.w() - 16.f, false);
		const fx::Box rowBox{ in.x0, y, in.x1, y + 6.f + 20.f * float(lines.size()) };
		const bool hot = rowBox.contains(m_in->mouse);
		if (hot) p.roundRect(rowBox, glm::vec4(0.05f, 0.2f, 0.1f, 1.f), 3.f);
		float ly = y + 3.f;
		for (const std::string& line : lines) {
			p.text({ in.x0 + 8.f, ly, in.x1 - 8.f, ly + 20.f }, line, hot ? glm::vec4(1.f) : consoleText, fx::Align::Left, false);
			ly += 20.f;
		}
		if (hot && m_in->released && rowBox.contains(m_in->pressAt)) {
			chooseQuest(r, open[size_t(k)]);
			return;
		}
		y = rowBox.y1 + 4.f;
	}
	if (button(p, { in.x1 - 150.f, in.y1 - 28.f, in.x1, in.y1 }, "JACK OUT  [Esc]")) jackOut(r);
}

} // namespace cr
