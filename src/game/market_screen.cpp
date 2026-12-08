// The market tab of the docked panel: gamegui windows in rows and columns
// (data/gui/market.xml). The HUD paints the panel round them and the art under
// them and takes the clicks on rows; this file fills them in and handles their
// buttons.
//
// Two lists: what the node buys from the cargo (goods, then salvage), then what
// it sells. What cannot be traded here is not listed. The selected row opens with 1, 10 and
// Max and one button that says what the trade moves.

#include "game/game_app.h"
#include "game/hud_style.h"
#include "sim/salvage.h"
#include "sim/standing.h"
#include "sim/tech.h"

#include <guilib/guilib.h>

#include <algorithm>

namespace cr {

namespace {

constexpr int kRows = 12;	///< rows a section has in market.xml

static_assert(kGoods + kSalvage <= kRows, "market.xml needs a row for every good and kind of salvage");

const std::string kContent = "Market.Content.";

std::string rowPath(bool selling, int i) { return kContent + (selling ? "Sell" : "Buy") + ".Row" + std::to_string(i); }

/// What a row holds: units in the cargo, and the quote for selling some.
int held(const Agent& a, int id) { return Hud::isSalvage(id) ? a.salvage[size_t(id - kGoods)] : a.cargo[size_t(id)]; }

Quote saleQuote(const World& w, int id, int qty)
{
	return Hud::isSalvage(id) ? quoteSalvage(w, w.player, Salvage(id - kGoods), qty) : quoteSell(w, w.player, Good(id), qty);
}

void sellRow(World& w, int id, int qty)
{
	if (Hud::isSalvage(id)) sellSalvage(w, w.player, Salvage(id - kGoods), qty);
	else sell(w, w.player, Good(id), qty);
}

/// The goods and salvage in the cargo that the server pays for.
std::vector<int> selling(const World& w)
{
	const Agent& me = w.me();
	const Server& s = w.servers[size_t(me.docked)];
	std::vector<int> goods;
	for (int g = 0; g < kGoods; ++g)
		if (me.cargo[size_t(g)] > 0 && sellPrice(s, Good(g)) > 0) goods.push_back(g);
	for (int k = 0; k < kSalvage; ++k)
		if (me.salvage[size_t(k)] > 0 && salvagePrice(s, Salvage(k)) > 0) goods.push_back(kGoods + k);
	return goods;
}

/// What the server makes but this rig's standing does not buy yet, in one line.
std::string lockedLine(const World& w)
{
	const Agent& me = w.me();
	const Server& s = w.servers[size_t(me.docked)];
	std::string goods;
	int tier = 0;
	for (int g = 0; g < kGoods; ++g) {
		if (buyPrice(s, Good(g)) <= 0 || unlockNeed(w, me.docked, goodTech(Good(g)), true).empty()) continue;
		goods += (goods.empty() ? "" : ", ") + std::string(goodName(Good(g)));
		tier = std::max(tier, goodTech(Good(g)));
	}
	if (goods.empty()) return {};
	for (int t = 0; t < kStandingTiers; ++t)
		if (standingPerks(StandingTier(t)).goods >= tier)
			return std::string(standingName(StandingTier(t))) + " standing buys " + goods;
	return {};
}

/// The goods on the shelves that this rig may buy here.
std::vector<int> buying(const World& w)
{
	const Agent& me = w.me();
	const Server& s = w.servers[size_t(me.docked)];
	std::vector<int> goods;
	for (int g = 0; g < kGoods; ++g)
		if (buyPrice(s, Good(g)) > 0 && s.stock[size_t(g)] > 0 && unlockNeed(w, me.docked, goodTech(Good(g)), true).empty())
			goods.push_back(g);
	return goods;
}

int totalSale(const World& w)
{
	int credits = 0;
	for (int id : selling(w)) credits += saleQuote(w, id, held(w.me(), id)).credits;
	return credits;
}

void colour(gui::WindowBase* w, const glm::vec4& c) { w->setForeColor(gui::Color(c.r, c.g, c.b, c.a)); }

} // namespace

void GameApp::syncMarket()
{
	gui::WindowBase* screen = m_gui.find("Market");
	if (!screen) return;
	const bool shown = m_hud.marketShown();
	screen->setVisible(shown);
	Hud::MarketWindows& out = m_hud.marketWindows;
	out = {};
	if (!shown) return;

	const Agent& me = m_world.me();
	const Server& s = m_world.servers[size_t(me.docked)];
	const std::vector<int> sells = selling(m_world), buys = buying(m_world);
	Hud::Market& pick = m_hud.market;
	if (pick.server != me.docked) {
		pick = {};
		pick.server = me.docked;
		pick.sellTab = !sells.empty();
	}
	if (sells.empty()) pick.sellTab = false;	// the tabs go, so the choice goes with them
	const std::vector<int>& from = pick.selling ? sells : buys;
	if (std::find(from.begin(), from.end(), pick.good) == from.end()) pick.good = -1;

	const fx::Box body = Hud::dockBody(Hud::dockBox({ 0.f, 0.f, float(m_width), float(m_height) }));
	// a short screen has no room for both lists: tabs, when there is something to sell
	const bool brief = body.h() < 330.f;
	const bool tabs = brief && !sells.empty();
	const bool showSell = !sells.empty() && (!brief || pick.sellTab);
	const bool showBuy = !buys.empty() && (!tabs || !pick.sellTab);
	if (pick.good >= 0 && !(pick.selling ? showSell : showBuy)) pick.good = -1;

	auto show = [&](const std::string& name, bool on) { m_gui.find(kContent + name)->setVisible(on); };
	show("Head", !brief);
	show("Tabs", tabs);
	show("SellHead", showSell && !brief);
	show("SellCols", showSell);
	show("Sell", showSell);
	show("BuyHead", showBuy && !brief);
	show("BuyCols", showBuy);
	show("Buy", showBuy);
	const std::string locked = lockedLine(m_world);
	show("Locked", !locked.empty() && (!tabs || !pick.sellTab));
	if (!locked.empty()) m_gui.setText(kContent + "Locked", locked);
	show("Nothing", sells.empty() && buys.empty() && locked.empty());
	m_gui.find(kContent + "Tabs.Sell")->setStateBits(gui::State::User1, pick.sellTab);
	m_gui.find(kContent + "Tabs.Buy")->setStateBits(gui::State::User1, !pick.sellTab);

	std::string line = s.kind == ServerKind::Darknet ? std::string("Darknet stock") : std::string(tierTitle(s.tech));
	line[0] = char(std::toupper(static_cast<unsigned char>(line[0])));
	if (s.project >= 0) {
		const ProjectSpec& pr = projectSpec(s.project);
		line += ", building " + std::string(pr.name) + " " +
			std::to_string(std::clamp(s.progress * 100 / std::max(1, pr.goal), 0, 100)) + "%";
	}
	m_gui.setText(kContent + "Head.Title.Line", line);
	const std::string who = s.project >= 0 ? m_hud.buildersLine(me.docked) : std::string();
	show("Head.Who", !who.empty());
	if (!who.empty()) m_gui.setText(kContent + "Head.Who.Line", "Supplied by " + who);
	const bool faction = serverFaction(m_world, me.docked) != Faction::None;
	show("Head.Standing", faction);

	const std::string total = "SELL ALL  +" + thousands(totalSale(m_world)) + " cr";
	for (const char* all : { "SellHead.All", "Cargo.All" }) {
		m_gui.setText(kContent + all, total);
		m_gui.find(kContent + all)->setStateBits(gui::State::User1, true);
		m_gui.find(kContent + all)->setEnabled(!m_hud.busy);
	}
	show("Cargo.All", brief && showSell);

	for (const bool sale : { true, false }) {
		const std::vector<int>& goods = sale ? sells : buys;
		for (int i = 0; i < kRows; ++i) {
			const std::string row = rowPath(sale, i);
			const bool used = i < int(goods.size());
			m_gui.find(row)->setVisible(used);
			if (!used) continue;
			const int gi = goods[size_t(i)];
			const bool salvage = Hud::isSalvage(gi);	// only ever a sale
			const Good g = Good(salvage ? 0 : gi);
			const int have = held(me, gi);
			const int price = salvage ? salvagePriceFor(me, s, Salvage(gi - kGoods)) : sale ? sellPriceFor(me, s, g) : buyPriceFor(me, s, g);
			const int paid = !salvage && have > 0 ? me.costBasis[size_t(gi)] / have : 0;
			const bool picked = pick.good == gi && pick.selling == sale;
			m_gui.find(row + ".Desc")->setVisible(picked);
			m_gui.find(row + ".Open")->setVisible(picked);
			m_gui.find(row + ".Paid")->setVisible(picked && sale && paid > 0);
			m_gui.setText(row + ".Line.Name", salvage ? salvageName(Salvage(gi - kGoods)) : goodName(g));
			colour(m_gui.find(row + ".Line.Name"),
				salvage ? ui::text : goodContraband(g) ? ui::warn : projectNeeds(s, g) ? glm::vec4(1.f, 0.7f, 0.3f, 1.f) : ui::text);
			m_gui.setText(row + ".Line.Qty", std::to_string(sale ? have : s.stock[size_t(gi)]));
			colour(m_gui.find(row + ".Line.Qty"), sale ? ui::cyan : ui::text);
			m_gui.setText(row + ".Line.Price", std::to_string(price));
			// green: a sale above what it cost, or a buy well under the usual price
			const glm::vec4 c = sale ? (paid <= 0 || price == paid ? ui::text : price > paid ? ui::good : ui::bad)
				: float(price) <= 0.85f * float(goodBasePrice(g)) ? ui::good : ui::text;
			colour(m_gui.find(row + ".Line.Price"), c);
		}
	}

	const bool full = me.cargoUsed() >= me.capacity;
	colour(m_gui.find(kContent + "Cargo.Label"), full ? ui::warn : ui::label);

	// the selected row's chips and button
	gui::WindowBase* detail = m_gui.find("Market.Detail");
	const int paid = pick.good >= 0 && !Hud::isSalvage(pick.good) && pick.selling && me.cargo[size_t(pick.good)] > 0
		? me.costBasis[size_t(pick.good)] / me.cargo[size_t(pick.good)] : 0;
	detail->setVisible(pick.good >= 0);
	std::string opened;
	if (pick.good >= 0) {
		const std::vector<int>& list = pick.selling ? sells : buys;
		const int i = int(std::find(list.begin(), list.end(), pick.good) - list.begin());
		opened = rowPath(pick.selling, i);
		m_gui.setText("Market.Detail.Desc.Text",
			Hud::isSalvage(pick.good) ? salvageBlurb(Salvage(pick.good - kGoods)) : goodBlurb(Good(pick.good)));
		m_gui.find("Market.Detail.Paid")->setVisible(paid > 0);
		if (paid > 0) m_gui.setText("Market.Detail.Paid.Text", "You paid " + std::to_string(paid) + " each");
		const int chip = pick.selling ? pick.sellChip : pick.buyChip;
		for (int c = 0; c < 3; ++c) {
			gui::WindowBase* b = m_gui.find("Market.Detail.Ctl.C" + std::to_string(c));
			const bool noRoom = full && !pick.selling;
			b->setStateBits(gui::State::User1, c == chip && !noRoom);
			b->setEnabled(!m_hud.busy && !noRoom);
		}
		const Quote q = pick.selling ? saleQuote(m_world, pick.good, Hud::chipUnits(chip))
			: quoteBuy(m_world, m_world.player, Good(pick.good), Hud::chipUnits(chip));
		std::string act = pick.selling ? "SELL" : "BUY";
		if (full && !pick.selling) act = "CARGO FULL";
		else if (q.qty > 0) act += " " + std::to_string(q.qty) + "   " + (pick.selling ? "+" : "") + thousands(q.credits) + " cr";
		gui::WindowBase* b = m_gui.find("Market.Detail.Ctl.Act");
		m_gui.setText("Market.Detail.Ctl.Act", act);
		b->setStateBits(gui::State::User1, q.qty > 0);	// dark when it cannot: a click says why
		b->setEnabled(!m_hud.busy && !(full && !pick.selling));	// greyed: the button says why itself
	}

	m_gui.setArea("Market", body);
	gui::WindowBase* content = m_gui.find("Market.Content");
	content->updateLayout();
	// scrolled like the other tabs, but no further than its last line
	const float height = m_gui.area("Market.Content").h();
	out.overflow = std::max(0.f, height - body.h());
	if (pick.reveal && !opened.empty()) {
		// the area is where the content sits now: take its own offset out
		const float top = m_gui.area(opened).y0 - m_gui.area("Market.Content").y0;
		const float bottom = top + m_gui.area(opened).h();
		m_hud.setScroll(std::clamp(m_hud.scrollWithin(out.overflow), std::max(0.f, bottom - body.h()), std::max(0.f, top)));
		pick.reveal = false;
	}
	out.scroll = m_hud.scrollWithin(out.overflow);
	m_gui.setArea("Market.Content", { 0.f, -out.scroll, body.w(), height - out.scroll });	// within Market
	content->updateLayout();
	if (!opened.empty()) {
		const fx::Box open = m_gui.area(opened + ".Open");
		const float y0 = m_gui.area(opened + ".Desc").y0 - body.y0;
		m_gui.setArea("Market.Detail", { 0.f, y0, body.w(), open.y1 - body.y0 });
		detail->updateLayout();
	}

	// where the HUD paints, and what a finger can hit: only what the panel does not cut off
	if (!brief) {
		out.badge = m_gui.area(kContent + "Head.Title.Badge");
		out.title = m_gui.area(kContent + "Head.Title");
		if (faction) out.standing = m_gui.area(kContent + "Head.Standing");
	}
	out.cargo = m_gui.area(kContent + "Cargo.Bar");
	if (showSell && !brief) out.rules.push_back(m_gui.area(kContent + "SellHead.Rule"));
	if (showBuy && !brief) out.rules.push_back(m_gui.area(kContent + "BuyHead.Rule"));
	for (const bool sale : { true, false }) {
		if (!(sale ? showSell : showBuy)) continue;
		const std::vector<int>& goods = sale ? sells : buys;
		for (int i = 0; i < int(goods.size()) && i < kRows; ++i) {
			const std::string row = rowPath(sale, i);
			out.rows.push_back({ goods[size_t(i)], sale, m_gui.area(row), m_gui.area(row + ".Line"), m_gui.area(row + ".Line.Icon") });
		}
	}
	auto button = [&](const std::string& name) {
		const gui::WindowBase* w = m_gui.find(name);
		const fx::Box b = m_gui.area(name);
		if (w->getEnabled() && b.y0 >= body.y0 && b.y1 <= body.y1) out.buttons.push_back(b);
	};
	if (tabs) {
		button(kContent + "Tabs.Sell");
		button(kContent + "Tabs.Buy");
	}
	if (showSell) button(kContent + (brief ? "Cargo.All" : "SellHead.All"));
	if (pick.good >= 0)
		for (const char* name : { "C0", "C1", "C2", "Act" }) button(std::string("Market.Detail.Ctl.") + name);
}

void GameApp::marketCommand(const std::string& name, int arg, int)
{
	if (!m_hud.marketShown() || m_hud.panelsBlocked() || m_hud.busy) return;
	Hud::Market& pick = m_hud.market;
	if (name == "market.tab") {
		pick.sellTab = arg == 0;
		pick.good = -1;
		m_hud.setScroll(0.f);
	} else if (name == "market.sellall") {
		for (int id : selling(m_world)) sellRow(m_world, id, held(m_world.me(), id));
	} else if (pick.good < 0) {
		return;
	} else if (name == "market.chip") {
		(pick.selling ? pick.sellChip : pick.buyChip) = std::clamp(arg, 0, 2);
	} else if (name == "market.trade") {
		if (pick.selling) {
			sellRow(m_world, pick.good, Hud::chipUnits(pick.sellChip));
		} else {
			std::string why;
			if (!buy(m_world, m_world.player, Good(pick.good), Hud::chipUnits(pick.buyChip), &why)) m_hud.toast(why, true);
		}
	}
}

} // namespace cr
