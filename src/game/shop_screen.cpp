// The shop tab's geometry: data/gui/shop.xml laid out in the docked panel and read
// into Hud::ShopWindows, for hud_shop.cpp to paint and to hit test.

#include "game/game_app.h"

#include <guilib/guilib.h>

namespace cr {

void GameApp::syncShop()
{
	gui::WindowBase* screen = m_gui.find("Shop");
	if (!screen) return;
	const bool shown = m_hud.shopShown();
	screen->setVisible(shown);
	Hud::ShopWindows& out = m_hud.shopWindows;
	out = {};
	if (!shown) return;

	const fx::Box body = Hud::dockBody(Hud::dockBox({ 0.f, 0.f, float(m_width), float(m_height) }));
	m_gui.setArea("Shop", body);
	// a short screen has no room for the ship's header: tabs and a strip stand in
	out.brief = body.h() < 330.f;
	const std::string head = out.brief ? "Shop.Short" : "Shop.Wide";
	m_gui.find("Shop.Wide")->setVisible(!out.brief);
	m_gui.find("Shop.Short")->setVisible(out.brief);
	if (!out.brief) m_gui.find("Shop.Wide.Relics")->setVisible(m_hud.shopHasRelics());
	m_gui.setArea(head, { 0.f, 0.f, body.w(), 400.f });	// within Shop; the height fits itself
	screen->updateLayout();

	auto at = [&](const std::string& name) { return m_gui.area(name); };
	out.ship = at(head + (out.brief ? ".Strip.Ship" : ".ShipRow.Ship"));
	const std::string stats = head + (out.brief ? ".Strip.Stats.Row" : ".ShipRow.Stats.Row");
	const int perRow = out.brief ? 3 : 2;
	for (int i = 0; i < (out.brief ? 6 : 8); ++i) out.stats.push_back(at(stats + std::to_string(i / perRow) + ".S" + std::to_string(i)));
	out.powerBar = at(head + ".PowerBar");
	out.head = at(head + ".Head");
	if (out.brief) {
		for (int i = 0; i < 5; ++i) out.tabs.push_back(at(head + ".Tabs.T" + std::to_string(i)));
	} else {
		out.powerText = at(head + ".PowerText");
		const char* rows[] = { "Guns", "Mods", "Relics" };
		const int count[] = { 6, 5, 4 };
		for (int r = 0; r < 3; ++r) {
			if (r == 2 && !m_hud.shopHasRelics()) continue;
			const std::string row = head + "." + rows[r];
			out.rows[r] = at(row);
			out.rowName[r] = at(row + ".Name");
			for (int i = 0; i < count[r]; ++i) out.cells[r].push_back(at(row + ".C" + std::to_string(i)));
		}
		out.coreName = at(head + ".Mods.CoreName");
		out.core = at(head + ".Mods.Core");
	}
	const fx::Box whole = at(head);
	out.list = { body.x0, whole.y1, body.x1, body.y1 };

	// one card of each kind, measured from its own corner
	gui::WindowBase* card = m_gui.find("Shop.Card");
	card->setVisible(true);
	for (int kind = 0; kind < Hud::kCardKinds; ++kind) {
		for (int pick = 0; pick < 2; ++pick) {
			m_gui.find("Shop.Card.Stats")->setVisible(kind == Hud::GunCard);
			m_gui.find("Shop.Card.One")->setVisible(kind == Hud::CoreCard);
			m_gui.find("Shop.Card.Line")->setVisible(kind == Hud::LineCard);
			m_gui.find("Shop.Card.Pick")->setVisible(pick == 1);
			m_gui.setArea("Shop.Card", { 0.f, 0.f, body.w(), 200.f });
			card->updateLayout();
			const fx::Box c = at("Shop.Card");
			auto in = [&](const std::string& name) {
				const fx::Box b = at("Shop.Card." + name);
				return fx::Box{ b.x0 - c.x0, b.y0 - c.y0, b.x1 - c.x0, b.y1 - c.y0 };
			};
			Hud::CardShape& s = out.cards[kind][pick];
			s.height = c.h();
			s.icon = in("Top.Icon");
			s.name = in("Top.Name");
			s.tag = in("Top.Tag");
			if (kind == Hud::GunCard)
				for (int i = 0; i < 6; ++i) s.stats.push_back(in("Stats.Row" + std::to_string(i / 3) + ".S" + std::to_string(i)));
			if (kind == Hud::CoreCard)
				for (int i = 0; i < 3; ++i) s.stats.push_back(in("One.Row.S" + std::to_string(i)));
			if (kind == Hud::LineCard) s.line = in("Line.Text");
			if (pick)
				for (int i = 0; i < 11; ++i) s.picks.push_back(in("Pick.Row.C" + std::to_string(i)));
		}
	}
	card->setVisible(false);
}

} // namespace cr
