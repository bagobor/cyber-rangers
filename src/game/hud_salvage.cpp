// Lost packets in the HUD: the field box in the subnet panel and the docked
// Salvage tab (selling, and analysis at R&D Sandboxes).

#include "game/hud.h"
#include "game/hud_icons.h"
#include "game/hud_style.h"

#include "sim/salvage.h"

#include <algorithm>
#include <cstdio>

namespace cr {

namespace {

const glm::vec4 kData{ 0.45f, 0.88f, 0.92f, 1.f };	///< lost packets in labels and boxes

} // namespace

float Hud::packetsBox(fx::Painter& p, const fx::Box& in, float y)
{
	const PacketField* f = fieldIn(m_w, selected);
	if (!f || f->total() <= 0) return y;
	const Agent& me = m_w.me();
	const bool here = !me.travelling() && me.subnet == selected;
	const fx::Box box{ in.x0, y, in.x1, y + (here ? 84.f : 78.f) };
	p.roundRect(box, glm::vec4(0.02f, 0.1f, 0.12f, 0.9f), 4.f, ui::withAlpha(kData, 0.6f), 1.f);
	const fx::Box t = box.inset(8.f);
	chip(p, t.x0, t.y0 - 1.f, 18.f, Icon::Packets, "Lost packets  " + std::to_string(f->total()), kData, kData);
	if (f->cycles >= 0)
		p.text({ t.x0, t.y0, t.x1, t.y0 + 16.f }, std::to_string(f->cycles) + (f->cycles == 1 ? " cycle left" : " cycles left"), ui::dim,
			fx::Align::Right, true);
	// what the field holds
	float x = t.x0;
	for (int k = 0; k < kSalvage; ++k) {
		if (f->units[size_t(k)] <= 0) continue;
		const Salvage s = Salvage(k);
		drawSalvage(p, s, { x + 10.f, t.y0 + 31.f }, 20.f);
		const std::string n = std::to_string(f->units[size_t(k)]);
		p.text({ x + 24.f, t.y0 + 22.f, x + 60.f, t.y0 + 40.f }, n, ui::text, fx::Align::Left, true);
		tip({ x, t.y0 + 20.f, x + 24.f + p.textWidth(n, true), t.y0 + 42.f }, salvageName(s));
		x += 34.f + p.textWidth(n, true);
	}
	const fx::Box action{ t.x0, t.y1 - 24.f, t.x1, t.y1 };
	if (here) {
		std::string why;
		if (me.recovering) {
			p.text({ t.x0, action.y0, t.x1 - 80.f, action.y1 }, "Recovering " + std::to_string(recoveryRate(me)) + " a cycle", kData,
				fx::Align::Left, true);
			if (button(p, { t.x1 - 72.f, action.y0, t.x1, action.y1 }, "STOP", !busy)) m_w.me().recovering = false;
		} else {
			const bool can = canRecover(m_w, m_w.player, &why) && !busy;
			const std::string label = can ? "RECOVER  " + std::to_string(recoveryRate(me)) + " a cycle" : "RECOVER  (" + why + ")";
			if (button(p, action, Icon::Packets, label, can, true) && !toggleRecover(m_w, m_w.player, &why)) toast(why, true);
			tip(action, "Pull packets into the hold each cycle you stay. A Data Siphon pulls more.");
		}
	} else {
		const fx::Box line{ t.x0, t.y1 - 18.f, t.x1, t.y1 };
		p.text(line, "Fly here to recover them.", ui::dim, fx::Align::Left, true);
		tip(line, "Raw salvage, to sell or analyse.");
	}
	return box.y1 + 10.f;
}

void Hud::salvageTab(fx::Painter& p, const fx::Box& in, float y)
{
	const Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	std::string why;
	char buf[160];

	y = section(p, in, y, "Salvage in your hold");
	bool any = false;
	for (int k = 0; k < kSalvage; ++k) {
		const Salvage kind = Salvage(k);
		const int held = me.salvage[size_t(k)];
		const int price = salvagePriceFor(me, s, kind);
		const fx::Box r = row(in, y, 26.f);
		drawSalvage(p, kind, { r.x0 + 12.f, r.y0 + 13.f }, 22.f, held == 0);
		p.text({ r.x0 + 30.f, r.y0, r.x1 - 230.f, r.y1 }, salvageName(kind), held ? ui::text : ui::dim, fx::Align::Left, true);
		p.text({ r.x1 - 226.f, r.y0, r.x1 - 186.f, r.y1 }, std::to_string(held), held ? ui::text : ui::dim, fx::Align::Right, true);
		if (price > 0) {
			std::snprintf(buf, sizeof buf, "%d cr", price);
			p.text({ r.x1 - 180.f, r.y0, r.x1 - 130.f, r.y1 }, buf, ui::text, fx::Align::Right, true);
			if (button(p, { r.x1 - 122.f, r.y0 + 2.f, r.x1 - 82.f, r.y1 - 2.f }, "-1", !busy && held > 0) &&
				!sellSalvage(m_w, m_w.player, kind, 1, &why))
				toast(why, true);
			std::snprintf(buf, sizeof buf, "all  %s", held > 0 ? thousands(held * price).c_str() : "");
			if (button(p, { r.x1 - 76.f, r.y0 + 2.f, r.x1, r.y1 - 2.f }, held > 0 ? buf : "all", !busy && held > 0) &&
				!sellSalvage(m_w, m_w.player, kind, held, &why))
				toast(why, true);
		} else {
			p.text({ r.x1 - 180.f, r.y0, r.x1, r.y1 }, "not bought here", ui::withAlpha(ui::dim, 0.7f), fx::Align::Right, true);
		}
		any = any || held > 0;
		y += 30.f;
	}
	if (!any) {
		y = paragraph(p, in, y + 2.f, "Recover lost packets drifting round a subnet: undock there and press RECOVER in the subnet panel.",
			ui::dim, true, 15.f) + 6.f;
	}

	if (s.kind == ServerKind::RnD) {
		y = section(p, in, y + 6.f, "Analysis");
		const int points = analysablePoints(me);
		std::snprintf(buf, sizeof buf, "%d firmware shards or %d ghost frames make a research point, and the Sandbox pays %d credits for it.",
			kShardsPerPoint, kGhostsPerPoint, kAnalyseCredits);
		y = paragraph(p, in, y, buf, ui::dim, true, 15.f) + 4.f;
		const std::string label = points > 0 ? "ANALYSE  +" + std::to_string(points) + " research" : "ANALYSE";
		if (button(p, row(in, y, 26.f), Icon::Research, label, !busy && points > 0, true) && !analyseSalvage(m_w, m_w.player, &why))
			toast(why, true);
		y += 34.f;
	} else {
		y = section(p, in, y + 6.f, "Who buys what");
		y = paragraph(p, in, y,
			"Hubs take scrap and shards. Crypto-Exchanges pay best for orphan keys. Clinics restore ghost frames. Darknet relays buy it all. "
			"R&D Sandboxes pay most for shards and ghost frames, or analyse them into research.",
			ui::dim, true, 15.f);
	}
}

} // namespace cr
