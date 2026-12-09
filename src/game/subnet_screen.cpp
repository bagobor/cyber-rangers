// The subnet panel on the map's left: gamegui windows in a column
// (data/gui/subnet.xml). The HUD paints the plate round them and the art under
// them (Hud::subnetPanel: icons, bars, the rift and packet boxes, tier badges,
// tips); this file fills them in, fits them to the panel and handles their
// buttons.

#include "game/game_app.h"
#include "game/hud_style.h"
#include "sim/contracts.h"
#include "sim/fitting.h"
#include "sim/rift.h"
#include "sim/salvage.h"
#include "sim/strain.h"
#include "sim/tech.h"

#include <guilib/guilib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace cr {

namespace {

constexpr int kServerRows = 6;		///< rows Servers has in subnet.xml
constexpr int kScanRows = 24;		///< and Scanner
constexpr int kContractRows = 3;	///< and Contracts

static_assert(kContractRows >= kMaxContracts, "subnet.xml needs a row for every contract the player can hold");

const std::string kContent = "Subnet.Content.";
const std::string kContracts = "Subnet.Contracts.";

void colour(gui::WindowBase* w, const glm::vec4& c) { w->setForeColor(gui::Color(c.r, c.g, c.b, c.a)); }

/// Shown, and so are the windows round it.
bool onScreen(const gui::WindowBase* w)
{
	for (; w; w = w->getParent())
		if (!w->getVisible()) return false;
	return true;
}

std::string cyclesLeft(int n) { return std::to_string(n) + (n == 1 ? " cycle left" : " cycles left"); }

/// "Cache: relic 40%, else a Mk II module, 300 credits"
std::string cacheLine(const Rift& rift)
{
	const RiftCache cache = riftCache(rift.grade);
	char buf[160];
	if (rift.kind == RiftKind::Carrier)
		std::snprintf(buf, sizeof buf, "Cache: %d carrier cores, half the shards", riftCores(rift.grade));
	else if (cache.both)
		std::snprintf(buf, sizeof buf, "Cache: a relic and a Mk %s module, %d credits", cache.moduleMark >= 3 ? "III" : "II", cache.credits);
	else
		std::snprintf(buf, sizeof buf, "Cache: relic %d%%, else a Mk %s module%s", int(cache.relicOdds * 100.f + 0.5f),
			cache.moduleMark >= 3 ? "III" : "II", cache.credits > 0 ? (", " + std::to_string(cache.credits) + " credits").c_str() : "");
	return buf;
}

bool dockable(const Server& s)
{
	return s.trades || s.kind == ServerKind::Clinic || s.kind == ServerKind::RnD || s.kind == ServerKind::RangerNode ||
		s.kind == ServerKind::Exchange;
}

} // namespace

void GameApp::syncSubnet()
{
	gui::WindowBase* screen = m_gui.find("Subnet");
	if (!screen) return;
	const bool shown = m_hud.subnetShown();
	screen->setVisible(shown);
	Hud::SubnetWindows& out = m_hud.subnetWindows;
	out = {};
	if (!shown) return;
	out.shown = true;

	const World& w = m_world;
	const int sel = m_hud.selected;
	const Subnet& s = w.subnets[size_t(sel)];
	const Agent& me = w.me();
	const bool busy = m_hud.busy;
	const bool here = !me.travelling() && me.subnet == sel;

	auto find = [&](const std::string& name) { return m_gui.find(kContent + name); };
	auto show = [&](const std::string& name, bool on) { find(name)->setVisible(on); };
	auto text = [&](const std::string& name, const std::string& t) { m_gui.setText(kContent + name, t.empty() ? std::string(" ") : t); };
	auto tint = [&](const std::string& name, const glm::vec4& c) { colour(find(name), c); };

	// who holds it
	text("Head.Name", s.name);
	tint("Head.Name", s.deep ? ui::bad : glm::vec4(1.f));
	text("Head.Owner", s.deep ? "Purger territory" : factionName(s.owner));
	tint("Head.Owner", s.deep ? ui::bad : factionColor(s.owner));

	show("Infection", !s.deep);
	if (!s.deep) {
		const Hud::Infection inf = Hud::infectionOf(s);
		text("Infection.State", inf.text);
		tint("Infection.State", inf.color);
	}
	// swarms left alone dig in (strain.h)
	const bool swarms = !s.deep && w.countIn(sel, AgentKind::Purger) > 0;
	show("DugIn", swarms);
	if (swarms) {
		const int next = digInIn(w, sel);
		std::string line = s.dug > 0 ? std::string("Dug in: ") + tierName(1 + s.dug) : std::string("Not dug in");
		if (next > 0) line += ", next mark in " + count(next, "cycle", "cycles");
		else if (s.dug < kDigMax && detail::defended(w, sel)) line += ", held back while defenders are here";
		text("DugIn", line);
		tint("DugIn", s.dug > 0 ? ui::bad : ui::dim);
	}
	const int counts[4] = { s.fleet, w.countIn(sel, AgentKind::Ranger), w.countIn(sel, AgentKind::Purger), w.countIn(sel, AgentKind::Pirate) };
	for (int i = 0; i < 4; ++i) {
		const std::string cell = "Counts.C" + std::to_string(i) + ".N";
		text(cell, std::to_string(counts[i]));
		tint(cell, counts[i] ? ui::text : ui::dim);
	}

	// where the player can go
	std::string go, note;
	out.go = Icon::Jump;
	if (!here) {
		if (me.travelling()) {
			note = "Rig in transit";
		} else if (w.linked(me.subnet, sel)) {
			go = "JUMP HERE  " + count(jumpTurns(w, me.subnet, sel, &me), "cycle", "cycles");
		} else if (const std::vector<int> route = findRoute(w, w.player, sel); !route.empty()) {
			go = "PLOT ROUTE  " + count(int(route.size()), "jump", "jumps") + ", " + count(routeTurns(w, w.player, route), "cycle", "cycles");
			out.go = Icon::Route;
		} else {
			note = "No charted route: explore toward it";
		}
	}
	show("Go", !go.empty());
	if (!go.empty()) {
		m_gui.setText(kContent + "Go.Face.Text", go);
		out.goOn = !busy && me.downTurns == 0;
		find("Go.Button")->setEnabled(out.goOn);
		tint("Go.Face.Text", out.goOn ? ui::text : ui::dim);
	}
	show("Travel", !note.empty());
	text("Travel", note);
	const bool routing = me.travelling() && !me.route.empty() && (sel == me.destination || sel == me.route.back());
	show("Route", routing);
	if (routing) {
		text("Route.Line", "Route to " + w.subnets[size_t(me.route.back())].name + ": " + count(int(me.route.size()), "jump", "jumps") + " after this");
		find("Route.Cancel")->setEnabled(!busy);
	}

	// a rift: how it measures up against the rig, and what it pays
	const int riftIndex = riftIn(w, sel);
	show("Rift", riftIndex >= 0);
	if (riftIndex >= 0) {
		const Rift& rift = w.rifts[size_t(riftIndex)];
		const bool carrier = rift.kind == RiftKind::Carrier;
		text("Rift.Top.Title", std::string(carrier ? "CARRIER RIFT  grade " : "ZERO-DAY RIFT  grade ") + gradeName(rift.grade));
		tint("Rift.Top.Title", ui::gradeColor(rift.grade));
		text("Rift.Top.Left", cyclesLeft(rift.cyclesLeft));
		const int skill = riftSkill(me);
		const std::string risk = riskName(rift.grade, skill);
		text("Rift.Risk", "Risk: " + risk + " for your rig (rig grade " + gradeName(skill) + ")");
		tint("Rift.Risk", risk == "easy" ? ui::good : risk == "fair" ? ui::text : risk == "hard" ? ui::warn : ui::bad);
		text("Rift.Cache", cacheLine(rift));
		tint("Rift.Cache", carrier ? ui::carrierCore : ui::dim);
		show("Rift.Dive", here);
		show("Rift.Note", !here);
		if (here) {
			std::string why;
			const bool can = canDive(w, &why);
			m_gui.setText(kContent + "Rift.Dive", can ? "DIVE INTO THE RIFT" : "DIVE  (" + why + ")");
			find("Rift.Dive")->setEnabled(can && !busy);
		}
	}

	// lost packets
	const PacketField* field = fieldIn(w, sel);
	const bool packets = field && field->total() > 0;
	show("Packets", packets);
	if (packets) {
		text("Packets.Top.Title", "Lost packets  " + std::to_string(field->total()));
		tint("Packets.Top.Title", ui::data);
		show("Packets.Top.Left", field->cycles >= 0);
		if (field->cycles >= 0) text("Packets.Top.Left", cyclesLeft(field->cycles));
		for (int k = 0; k < kSalvage; ++k) {
			const std::string cell = "Packets.Haul.K" + std::to_string(k);
			show(cell, field->units[size_t(k)] > 0);
			text(cell + ".N", std::to_string(field->units[size_t(k)]));
		}
		const bool recovering = here && me.recovering;
		show("Packets.Act", recovering);
		show("Packets.Recover", here && !me.recovering);
		show("Packets.Note", !here);
		if (recovering) {
			text("Packets.Act.Status", "Recovering " + std::to_string(recoveryRate(me)) + " a cycle");
			tint("Packets.Act.Status", ui::data);
			find("Packets.Act.Stop")->setEnabled(!busy);
		} else if (here) {
			std::string why;
			const bool can = canRecover(w, w.player, &why);
			m_gui.setText(kContent + "Packets.Recover.Face.Text", can ? "RECOVER  " + std::to_string(recoveryRate(me)) + " a cycle" : "RECOVER  (" + why + ")");
			out.recoverOn = can && !busy;
			find("Packets.Recover.Button")->setEnabled(out.recoverOn);
		tint("Packets.Recover.Face.Text", out.recoverOn ? ui::text : ui::dim);
		}
	}

	// servers: known once the rig has been here
	const bool charted = s.deep || w.chart(sel) == Chart::Visited;
	const int servers = charted ? std::min(int(s.servers.size()), kServerRows) : 0;
	show("Servers", !charted || servers > 0 || s.deep);
	show("Servers.Head", !charted || servers > 0);
	show("Servers.Note", !charted || (s.deep && servers == 0));
	text("Servers.Note", !charted ? "Uncharted. Fly here to map its servers." : "No servers. Something vast answers instead.");
	tint("Servers.Note", charted ? ui::bad : ui::dim);
	for (int i = 0; i < kServerRows; ++i) {
		const std::string row = "Servers.S" + std::to_string(i);
		show(row, i < servers);
		if (i >= servers) continue;
		const Server& server = w.servers[size_t(s.servers[size_t(i)])];
		const bool docked = me.docked == s.servers[size_t(i)];
		text(row + ".Line.Name", server.name);
		tint(row + ".Line.Name", docked ? ui::cyan : ui::text);
		show(row + ".Line.Badge", server.trades);
		show(row + ".Line.Act", here && dockable(server));	// an icon: the HUD draws Dock or Undock on it
		find(row + ".Line.Act")->setEnabled(!busy && (docked || !s.quarantined));
		const bool project = server.kind == ServerKind::Hub && server.project >= 0;
		show(row + ".Line.Goods", project);
		show(row + ".Dev", project);
		if (project) {
			const ProjectSpec& pr = projectSpec(server.project);
			char buf[96];
			std::snprintf(buf, sizeof buf, "%s %d%%", pr.name, int(std::clamp(float(server.progress) / float(pr.goal), 0.f, 1.f) * 100.f));
			text(row + ".Dev.Text", buf);
			tint(row + ".Dev.Text", server.starved >= kStarveCycles / 2 ? ui::warn : ui::dim);
		}
	}

	// who is here
	const std::vector<int> agents = w.agentsIn(sel);
	const int contacts = std::min(int(agents.size()), kScanRows);
	show("Scanner", contacts > 0);
	for (int i = 0; i < kScanRows; ++i) {
		const std::string row = "Scanner.R" + std::to_string(i);
		show(row, i < contacts);
		if (i >= contacts) continue;
		const Agent& a = w.agents[size_t(agents[size_t(i)])];
		text(row + ".Name", a.name);
		tint(row + ".Name", m_hud.contactOf(a).color);
	}

	// the player's contracts, at the foot
	const std::vector<int> held = contractsOf(w, w.player);
	const int contracts = std::min(int(held.size()), kContractRows);
	m_gui.find("Subnet.Contracts")->setVisible(contracts > 0);
	for (int i = 0; i < kContractRows; ++i) {
		const std::string row = kContracts + "C" + std::to_string(i);
		m_gui.find(row)->setVisible(i < contracts);
		if (i >= contracts) continue;
		const Contract& c = w.contracts[size_t(held[size_t(i)])];
		const bool urgent = c.kind != ContractKind::Quest && c.deadline - w.cycle <= 2;
		m_gui.setText(row + ".Title", contractTitle(w, c));
		m_gui.setText(row + ".Status", shortStatus(w, c));
		colour(m_gui.find(row + ".Status"), urgent ? ui::warn : ui::dim);
	}

	// fit the column to the panel: servers first, then the contracts below them,
	// then as much of the scanner as the space between them holds
	const fx::Box box = Hud::subnetBox({ 0.f, 0.f, float(m_width), float(m_height) });
	const fx::Box body = Hud::subnetBody(box);
	m_gui.setArea("Subnet", body);
	m_gui.setArea("Subnet.Content", { 0.f, 0.f, body.w(), body.h() });
	m_gui.setArea("Subnet.Contracts", { 0.f, 0.f, body.w(), body.h() });
	gui::WindowBase* content = m_gui.find("Subnet.Content");
	gui::WindowBase* foot = m_gui.find("Subnet.Contracts");
	content->updateLayout();
	foot->updateLayout();
	auto bottom = [&](const std::string& name) { return m_gui.area(kContent + name).y1; };
	// a box that runs past the foot goes whole, and what lies below moves up into its place
	for (const char* name : { "Go", "Travel", "Route", "Rift", "Packets" }) {
		if (!find(name)->getVisible() || bottom(name) <= body.y1) continue;
		show(name, false);
		content->updateLayout();
	}
	bool trimmed = false;	// servers ran past the foot: nothing below them fits
	for (int i = servers - 1; i >= 0; --i) {
		const std::string row = "Servers.S" + std::to_string(i);
		if (bottom(row) <= body.y1) break;
		trimmed = true;
		// a hub's project line goes before its row does
		if (find(row + ".Dev")->getVisible() && bottom(row + ".Line") <= body.y1) find(row + ".Dev")->setVisible(false);
		else show(row, false);
		content->updateLayout();
	}
	if (servers > 0 && !find("Servers.S0")->getVisible()) {	// no row left: no heading either
		show("Servers", false);
		content->updateLayout();
	}
	float limit = body.y1;
	if (contracts > 0) {
		const float top = body.y1 - m_gui.area("Subnet.Contracts").h();
		float above = m_gui.area("Subnet.Content").y0;	// the foot of the lowest section above the scanner
		for (const char* name : { "Head", "Infection", "DugIn", "Counts", "Go", "Travel", "Route", "Rift", "Packets", "Servers" })
			if (find(name)->getVisible()) above = std::max(above, bottom(name));
		if (top < above + 6.f) foot->setVisible(false);	// no room: the servers and their Dock buttons come first
		else limit = top - 12.f;
	}
	if (contacts > 0) {
		int fit = trimmed ? 0 : contacts;
		while (fit > 0 && bottom("Scanner.R" + std::to_string(fit - 1)) > limit) --fit;
		for (int i = fit; i < contacts; ++i) show("Scanner.R" + std::to_string(i), false);
		show("Scanner", fit > 0);
		content->updateLayout();
	}
	if (foot->getVisible()) {
		const float h = m_gui.area("Subnet.Contracts").h();
		m_gui.setArea("Subnet.Contracts", { 0.f, body.h() - h, body.w(), body.h() });
		foot->updateLayout();
	}

	// a button with an icon: the button, and its icon and label laid over it
	for (const char* name : { "Go", "Packets.Recover" }) {
		const std::string b = name;
		if (!onScreen(find(b))) continue;
		const fx::Box whole = m_gui.area(kContent + b);
		m_gui.setArea(kContent + b + ".Button", { 0.f, 0.f, whole.w(), whole.h() });
		m_gui.setArea(kContent + b + ".Face", { 0.f, 0.f, whole.w(), whole.h() });
		find(b + ".Face")->updateLayout();
	}

	// where the HUD paints, and what a finger can hit
	auto at = [&](const std::string& name) { return m_gui.area(kContent + name); };
	auto visible = [&](const std::string& name) { return find(name)->getVisible(); };
	auto button = [&](const std::string& name) {
		const gui::WindowBase* b = find(name);
		const fx::Box area = at(name);
		if (onScreen(b) && b->getEnabled() && area.y0 >= body.y0 && area.y1 <= body.y1) out.buttons.push_back(area);
	};
	if (visible("Infection")) {
		out.infection = at("Infection");
		out.infectionIcon = at("Infection.Icon");
		out.infectionBar = at("Infection.Bar");
	}
	if (visible("DugIn")) out.dugIn = at("DugIn");
	for (int i = 0; i < 4; ++i) {
		const std::string cell = "Counts.C" + std::to_string(i);
		out.counts[i] = at(cell);
		out.countIcons[i] = at(cell + ".Icon");
	}
	if (visible("Go")) button("Go.Button");
	if (visible("Route")) button("Route.Cancel");
	if (visible("Rift")) {
		out.rift = at("Rift");
		const fx::Box risk = at("Rift.Risk"), cache = at("Rift.Cache");
		out.riftOdds = { risk.x0, risk.y0, risk.x1, cache.y1 };
		button("Rift.Dive");
	}
	if (visible("Packets")) {
		out.packets = at("Packets");
		out.packetsIcon = at("Packets.Top.Icon");
		for (int k = 0; k < kSalvage; ++k) {
			const std::string cell = "Packets.Haul.K" + std::to_string(k);
			if (visible(cell)) out.haul.push_back({ k, at(cell), at(cell + ".Icon") });
		}
		if (visible("Packets.Recover")) out.recover = at("Packets.Recover");
		if (visible("Packets.Note")) out.packetsNote = at("Packets.Note");
		button("Packets.Act.Stop");
		button("Packets.Recover.Button");
	}
	if (visible("Servers") && visible("Servers.Head")) out.rules.push_back(at("Servers.Head.Rule"));
	for (int i = 0; i < servers; ++i) {
		const std::string row = "Servers.S" + std::to_string(i);
		if (!visible(row)) continue;
		Hud::SubnetWindows::ServerRow r;
		r.server = s.servers[size_t(i)];
		r.row = i;
		r.line = at(row + ".Line");
		r.icon = at(row + ".Line.Icon");
		r.badge = at(row + ".Line.Badge");
		if (visible(row + ".Dev")) {
			r.dev = at(row + ".Dev");
			r.devText = at(row + ".Dev.Text");
		}
		if (visible(row + ".Line.Goods")) r.goods = at(row + ".Line.Goods");
		if (visible(row + ".Line.Act")) {
			r.act = at(row + ".Line.Act");
			r.actOn = find(row + ".Line.Act")->getEnabled();
		}
		out.servers.push_back(r);
		button(row + ".Line.Act");
	}
	if (visible("Scanner")) {
		out.rules.push_back(at("Scanner.Head.Rule"));
		for (int i = 0; i < contacts; ++i) {
			const std::string row = "Scanner.R" + std::to_string(i);
			if (visible(row)) out.scan.push_back({ agents[size_t(i)], at(row), at(row + ".Icon"), at(row + ".Hull") });
		}
	}
	if (foot->getVisible()) {
		out.rules.push_back(m_gui.area(kContracts + "Head.Rule"));
		for (int i = 0; i < contracts; ++i) out.contracts.push_back(m_gui.area(kContracts + "C" + std::to_string(i)));
	}
}

void GameApp::subnetCommand(const std::string& name, const std::vector<std::string>& args)
{
	if (!m_hud.subnetShown() || m_hud.panelsBlocked() || m_hud.busy) return;
	World& w = m_world;
	const int sel = m_hud.selected;
	Agent& me = w.me();
	const bool here = !me.travelling() && me.subnet == sel;
	std::string why;
	if (name == "subnet.go") {
		if (!me.travelling() && me.subnet != sel && me.downTurns == 0 && m_hud.onJump) m_hud.onJump(sel);
	} else if (name == "subnet.cancel") {
		me.route.clear();
		m_hud.toast("Route cancelled. The jump in progress still lands.");
	} else if (name == "subnet.dive") {
		if (here && canDive(w, &why) && m_hud.onDive) m_hud.onDive();
	} else if (name == "subnet.recover") {
		if (here && !toggleRecover(w, w.player, &why)) m_hud.toast(why, true);
	} else if (name == "subnet.stop") {
		me.recovering = false;
	} else if (name == "subnet.dock" && !args.empty() && args[0].size() > 1 && here) {
		// the row's name, "S2": the subnet's third server
		const int row = std::atoi(args[0].c_str() + 1);
		const Subnet& s = w.subnets[size_t(sel)];
		if (row < 0 || row >= int(s.servers.size())) return;
		const int server = s.servers[size_t(row)];
		if (me.docked == server) orderUndock(w, w.player);
		else if (!s.quarantined && !orderDock(w, w.player, server, &why)) m_hud.toast(why, true);
	}
}

} // namespace cr
