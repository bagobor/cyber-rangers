// Lost packets in the HUD: the docked Salvage tab (selling, and analysis at R&D
// Sandboxes). A field's box in the subnet panel is subnet_screen.cpp's windows over
// Hud::subnetPanel's art.

#include "game/hud.h"
#include "game/hud_icons.h"
#include "game/hud_style.h"

#include "sim/salvage.h"

#include <algorithm>
#include <cstdio>

namespace cr {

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
