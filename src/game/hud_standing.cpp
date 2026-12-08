// Faction standing on screen: the column in the Ranger panel, the line on a
// docked hub, and the locks on shop and market rows (sim/standing.h).

#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/standing.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

const char* markName(int tier) { return tier <= 1 ? "Mk I" : tier == 2 ? "Mk II" : "Mk III"; }

} // namespace

glm::vec4 standingColor(StandingTier t)
{
	switch (t) {
	case StandingTier::Hostile: return ui::bad;
	case StandingTier::Wary: return ui::warn;
	case StandingTier::Neutral: return ui::dim;
	case StandingTier::Friendly: return ui::good;
	case StandingTier::Trusted: return ui::cyan;
	}
	return ui::dim;
}

std::string standingPerksLine(StandingTier t)
{
	const StandingPerks& p = standingPerks(t);
	std::string s = std::string(markName(p.gear)) + ", tier " + std::to_string(p.goods) + " goods";
	const int pay = int(std::lround((p.pay - 1.f) * 100.f));
	if (!p.jobs) s += ", no jobs";
	else if (pay != 0) s += std::string(", pay ") + (pay > 0 ? "+" : "") + std::to_string(pay) + "%";
	if (p.patch > 0.f) s += ", patch -" + std::to_string(int(std::lround(p.patch * 100.f))) + "%";
	return s;
}

void Hud::standingBar(fx::Painter& p, const fx::Box& b, int value)
{
	// -100..100, the tier floors as ticks, a marker where the player stands
	p.rect(b, glm::vec4(0.1f, 0.14f, 0.18f, 1.f));
	auto xAt = [&](int v) { return b.x0 + (b.x1 - b.x0) * float(v - kStandingMin) / float(kStandingMax - kStandingMin); };
	const float zero = xAt(0), at = xAt(value);
	const glm::vec4 col = standingColor(standingTier(value));
	p.rect({ std::min(zero, at), b.y0, std::max(zero, at), b.y1 }, ui::withAlpha(col, 0.75f));
	for (int t = 1; t < kStandingTiers; ++t) {
		const float x = xAt(standingFloor(StandingTier(t)));
		p.rect({ x - 0.5f, b.y0 - 2.f, x + 0.5f, b.y1 + 2.f }, ui::withAlpha(ui::plate, 1.f));
	}
	p.rect({ at - 1.5f, b.y0 - 3.f, at + 1.5f, b.y1 + 3.f }, col);
}

float Hud::standingColumn(fx::Painter& p, const fx::Box& in, float y)
{
	y = section(p, in, y, "Standing", "what the factions think of you") + 6.f;
	for (int fi = 0; fi < kFactions; ++fi) {
		const Faction f = Faction(fi);
		const int v = standingValue(m_w, f);
		const StandingTier t = standingTier(v);
		const fx::Box r{ in.x0, y, in.x1, y + 52.f };
		if (r.contains(m_in->mouse)) p.rect(r, glm::vec4(0.1f, 0.25f, 0.3f, 0.35f));
		const bool own = f == m_w.me().faction;
		p.text({ in.x0, y, in.x1 - 80.f, y + 18.f }, factionName(f), own ? ui::cyan : ui::text, fx::Align::Left, true);
		p.text({ in.x1 - 80.f, y, in.x1, y + 18.f }, standingName(t), standingColor(t), fx::Align::Right, true);
		standingBar(p, { in.x0, y + 22.f, in.x1, y + 26.f }, v);
		p.text({ in.x0, y + 30.f, in.x1, y + 46.f }, standingPerksLine(t), ui::dim, fx::Align::Left, true);
		std::string text = std::string(factionName(f)) + (own ? " (your OS)" : "") + ": " + std::to_string(v) + ", " + standingName(t) + ". At their hubs: " +
			standingPerksLine(t) + ", never above the hub's own tier.";
		if (t < StandingTier::Trusted)
			text += " " + std::to_string(standingFloor(StandingTier(int(t) + 1)) - v) + " more to " + standingName(StandingTier(int(t) + 1)) + ".";
		tip(r, text);
		y += 56.f;
	}
	return paragraph(p, in, y + 2.f,
		"Console jobs move it most, then contracts. Liberating a faction's subnets, finishing its hubs' projects and deleting swarms in its space "
		"raise it; failed jobs and smuggling into its hubs lower it.",
		ui::dim, true, 16.f);
}

float Hud::standingLine(fx::Painter& p, const fx::Box& in, float y)
{
	const int server = m_w.me().docked;
	const Faction f = serverFaction(m_w, server);
	if (f == Faction::None) return y;
	const StandingTier t = standingWith(m_w, f);
	const std::string who = factionName(f);
	p.text({ in.x0, y, in.x1, y + 16.f }, who, ui::text, fx::Align::Left, true);
	float x = in.x0 + p.textWidth(who, true);
	p.text({ x, y, in.x1, y + 16.f }, " / ", ui::dim, fx::Align::Left, true);
	x += p.textWidth(" / ", true);
	p.text({ x, y, in.x1, y + 16.f }, standingName(t), standingColor(t), fx::Align::Left, true);
	const float bx = in.x1 - 90.f;
	standingBar(p, { bx, y + 6.f, in.x1, y + 10.f }, standingValue(m_w, f));
	const int cap = gearCap(m_w, server), goods = goodsCap(m_w, server);
	tip({ in.x0, y, in.x1, y + 16.f }, std::string("Here you may buy up to ") + markName(cap) + " gear and tier " + std::to_string(goods) +
		" goods. " + standingName(t) + " with " + factionName(f) + ": " + standingPerksLine(t) + ". Console jobs and contracts here raise it.");
	return y + 20.f;
}

void Hud::lockChip(fx::Painter& p, const fx::Box& b, const std::string& need)
{
	// a padlock and the tier that opens it, in place of the buy buttons
	const bool port = need.rfind("a tier", 0) == 0;
	const std::string word = port ? "port tier" : need.substr(0, need.find(' '));
	const glm::vec4 col = port ? ui::dim : standingColor(word == "Trusted" ? StandingTier::Trusted
			: word == "Friendly" ? StandingTier::Friendly : word == "Neutral" ? StandingTier::Neutral : StandingTier::Wary);
	p.roundRect(b, glm::vec4(0.04f, 0.07f, 0.1f, 1.f), 3.f);
	// the padlock and the word when both fit, else the word alone, else the padlock alone
	const float wordW = p.textWidth(word, true);
	const float cy = (b.y0 + b.y1) * 0.5f;
	if (wordW + 20.f <= b.w()) {
		const float x0 = (b.x0 + b.x1 - wordW - 15.f) * 0.5f;
		drawIcon(p, Icon::Quarantined, { x0 + 5.f, cy }, 11.f, col);
		p.text({ x0 + 15.f, b.y0, b.x1, b.y1 }, word, col, fx::Align::Left, true);
	} else if (wordW + 4.f <= b.w()) {
		p.text(b, word, col, fx::Align::Center, true);
	} else {
		drawIcon(p, Icon::Quarantined, { (b.x0 + b.x1) * 0.5f, cy }, 12.f, col);
	}
	tip(b, "Needs " + need + (port ? ": no standing sells above the hub's own tier." : ". Console jobs and contracts here raise it."));
}

} // namespace cr
