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
#include "sim/sortie.h"
#include "sim/salvage.h"
#include "sim/standing.h"
#include "sim/strain.h"
#include "sim/tech.h"

#include <guilib/guilib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <tuple>

namespace cr {

namespace {

constexpr int kServerRows = 6;		///< rows Servers has in subnet.xml
constexpr int kScanRows = 24;		///< and Scanner
constexpr int kContractRows = 3;	///< and Contracts
constexpr int kHaulCells = 4;		///< cells Packets.Haul has: K0..K3

static_assert(kContractRows >= kMaxContracts, "subnet.xml needs a row for every contract the player can hold");
static_assert(kHaulCells >= kSalvage, "subnet.xml needs a haul cell for every kind of salvage");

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

/// Whether the server takes a dock: a market, a clinic, a sandbox, a Ranger node or an exchange.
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
	text("Status.Head.Name", s.name);
	tint("Status.Head.Name", s.deep ? ui::bad : glm::vec4(1.f));
	text("Status.Head.Owner", s.deep ? "Purger territory" : factionName(s.owner));
	tint("Status.Head.Owner", s.deep ? ui::bad : factionColor(s.owner));

	show("Status.Infection", !s.deep);
	if (!s.deep) {
		// the word says the state and the meter how much (its tip has the number)
		const Hud::Infection inf = Hud::infectionOf(s);
		text("Status.Infection.State", s.quarantined ? "Quarantined" : s.infection > 0.f ? "Infected" : "Clean");
		tint("Status.Infection.State", inf.color);
		show("Status.Infection.Bar", s.quarantined || s.infection > 0.f);
	}
	// swarms left alone dig in (strain.h)
	const bool swarms = !s.deep && w.countIn(sel, AgentKind::Purger) > 0;
	show("Status.DugIn", swarms);
	if (swarms) {
		// the mark the swarms here have dug in to, then what comes next; the scanner names
		// them, and marks only a swarm whose own mark differs
		const int next = digInIn(w, sel);
		text("Status.DugIn.Mark", tierName(1 + s.dug));
		tint("Status.DugIn.Mark", s.dug > 0 ? ui::bad : ui::dim);
		std::string line;
		if (next > 0) line = "next mark in " + count(next, "cycle", "cycles");
		else if (s.dug < kDigMax && detail::defended(w, sel)) line = "held back by defenders";
		else if (s.dug >= kDigMax) line = "the top mark";
		text("Status.DugIn.Text", line);
		tint("Status.DugIn.Text", next == 1 ? ui::warn : ui::dim);
	}
	// hostiles beside an undocked rig fight it when the cycle ends. The line stands in this
	// block, which no fit cuts: the scanner that names them is the first thing a small screen drops
	const Engage engage = here ? engageRisk(w) : Engage::None;
	show("Status.Engage", engage != Engage::None);
	text("Status.Engage.Text", engage == Engage::Sure ? "Hostiles will engage" : "Black-hats may engage");
	tint("Status.Engage.Text", ui::warn);

	// where the player can go
	std::string go, note;
	int away = here ? 0 : -1;	// the cycles the rig needs to get here; -1 when nothing says
	out.go = Icon::Jump;
	if (!here) {
		if (me.travelling()) {
			note = "Rig in transit";
		} else if (w.linked(me.subnet, sel)) {
			away = jumpTurns(w, me.subnet, sel, &me);
			go = "JUMP HERE  " + count(away, "cycle", "cycles");
		} else if (const std::vector<int> route = findRoute(w, w.player, sel); !route.empty()) {
			away = routeTurns(w, w.player, route);
			go = "PLOT ROUTE  " + count(int(route.size()), "jump", "jumps") + ", " + count(away, "cycle", "cycles");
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

	// the live flight through the subnet's own sector: how hard it is, or what stands in the way
	show("Fly", here);
	show("Fly.Note", true);
	if (here) {
		std::string why;
		const bool can = canSortie(w, &why);
		find("Fly.Button")->setEnabled(can && !busy);
		std::string note = why;
		glm::vec4 tone = ui::dim;
		if (can) {
			const int grade = sortieGrade(w, sel), skill = riftSkill(me);
			note = riskName(grade, skill);
			tone = Hud::riskColor(grade, skill);
			if (me.cargoUsed() >= me.capacity && !fieldIn(w, sel)) {	// with a field here CAPTURE says so
				note = "Hold full: nothing to bank";
				tone = ui::warn;
			}
		}
		note[0] = char(std::toupper(static_cast<unsigned char>(note[0])));
		text("Fly.Note", note);
		tint("Fly.Note", tone);
	}

	// a rift: how it measures up against the rig, and what it pays
	const int riftIndex = riftIn(w, sel);
	show("Rift", riftIndex >= 0);
	if (riftIndex >= 0) {
		const Rift& rift = w.rifts[size_t(riftIndex)];
		const bool carrier = rift.kind == RiftKind::Carrier;
		show("Rift.Risk", true);	// the fit below may shed these two rows
		show("Rift.Pays", true);
		text("Rift.Top.Title", riftKindName(rift.kind));	// the grade is the ladder's filled cell
		tint("Rift.Top.Title", ui::gradeColor(rift.grade));
		text("Rift.Top.Left", cyclesLeft(rift.cyclesLeft));
		// the verdict in a word; the HUD draws the grades beside it
		std::string risk = riskName(rift.grade, riftSkill(me));
		risk[0] = char(std::toupper(static_cast<unsigned char>(risk[0])));
		text("Rift.Risk.Word", risk);
		tint("Rift.Risk.Word", Hud::riskColor(rift.grade, riftSkill(me)));
		// what a clear pays, an icon and a number each: the sure things, then the cache
		const RiftCache cache = riftCache(rift.grade);
		text("Rift.Pays.Credits.N", thousands(riftShardTotal(rift.grade, rift.kind) + (carrier ? 0 : cache.credits)));
		text("Rift.Pays.Xp.N", std::to_string(riftXp(rift.grade)));
		show("Rift.Pays.Cache.Relic", !carrier);
		show("Rift.Pays.Cache.Or", !carrier && !cache.both);	// one or the other, below grade S
		show("Rift.Pays.Cache.Module", !carrier);
		show("Rift.Pays.Cache.Cores", carrier);
		if (carrier) {
			text("Rift.Pays.Cache.Cores.N", std::to_string(riftCores(rift.grade)));
		} else {
			// amber where the rig has no slot for it: it would sell on the spot
			text("Rift.Pays.Cache.Relic.N", std::to_string(cache.both ? 100 : int(cache.relicOdds * 100.f + 0.5f)) + "%");
			tint("Rift.Pays.Cache.Relic.N", cacheRelicFits(me) ? ui::text : ui::warn);
			text("Rift.Pays.Cache.Module.N", tierName(cache.moduleMark));
			tint("Rift.Pays.Cache.Module.N", cacheModuleFits(me) ? ui::text : ui::warn);
		}
		show("Rift.Dive", here);
		show("Rift.Note", !here);
		if (here) {
			std::string why;
			const bool can = canDive(w, &why);
			m_gui.setText(kContent + "Rift.Dive", can ? "JACK IN" : "JACK IN  (" + why + ")");
			find("Rift.Dive")->setEnabled(can && !busy);
		}
	}

	// lost packets
	const PacketField* field = fieldIn(w, sel);
	const bool packets = field && field->total() > 0;
	show("Packets", packets);
	std::string captureCounted;	// the CAPTURE label with the field's count, for a box the fit leaves no title
	if (packets) {
		show("Packets.Top", true);	// the fit below may shed these two rows
		show("Packets.Haul", true);
		text("Packets.Top.Title", "Lost packets");	// the haul below counts them
		tint("Packets.Top.Title", ui::data);
		// what the rig would pull out if it stayed: its hold and the field's time bound it,
		// and a field that disperses loses the cycles the trip here takes
		const RecoveryPlan plan = recoveryPlan(me, *field, std::max(0, away));
		const int room = me.capacity - me.cargoUsed();
		out.packetsAway = away;
		show("Packets.Top.Left", field->cycles >= 0);
		if (field->cycles >= 0) {
			text("Packets.Top.Left", cyclesLeft(field->cycles));
			// amber when the field disperses before the rig could take what its hold has room for
			tint("Packets.Top.Left", plan.units < std::min(field->total(), room) ? ui::warn : ui::dim);
		}
		text("Packets.Haul.Worth.N", thousands(fieldValue(*field)));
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
			text("Packets.Act.Status", "Capturing, " + count(plan.cycles, "cycle", "cycles") + " to go");
			tint("Packets.Act.Status", ui::data);
			find("Packets.Act.Stop")->setEnabled(!busy);
		} else if (here) {
			// from a dock the button undocks first: leaving costs no cycle, but hostiles here
			// engage a rig that ends the cycle outside, and the label and its tip say so
			// (a docked rig that still could not names the obstacle undocking leaves)
			std::string why;
			const bool docked = me.docked >= 0;
			out.recoverUndocks = docked && recoverNeedsUndock(w, w.player, &why);
			out.recoverEngage = out.recoverUndocks ? engageRisk(w, true) : Engage::None;
			const bool can = out.recoverUndocks || (!docked && canRecover(w, w.player, &why));
			// the time it takes, as on the jump button; "12 of 18" when the rig cannot take them all
			const std::string some = plan.units < field->total() ? std::to_string(plan.units) + " of " + std::to_string(field->total()) + ", " : std::string();
			m_gui.setText(kContent + "Packets.Recover.Face.Text", can ? "CAPTURE  " + some + count(plan.cycles, "cycle", "cycles") : "CAPTURE  (" + why + ")");
			if (can && some.empty()) captureCounted = "CAPTURE  " + count(field->total(), "packet", "packets") + ", " + count(plan.cycles, "cycle", "cycles");
			out.recoverOn = can && !busy;
			find("Packets.Recover.Button")->setEnabled(out.recoverOn);
			tint("Packets.Recover.Face.Text", !out.recoverOn ? ui::dim : out.recoverEngage != Engage::None ? ui::warn : ui::text);
		} else {
			// from afar: what the trip would bring, or the flag that says it brings nothing
			std::string line = "Fly here to capture them.";
			bool flag = false;
			if (away >= 0 && room <= 0) {
				line = "No room in your hold for them.";
				flag = true;
			} else if (away >= 0 && plan.units <= 0) {
				line = "They disperse before you could arrive.";
				flag = true;
			} else if (away >= 0) {
				line = "Fly here to capture " + (plan.units < field->total() ? std::to_string(plan.units) + " of " + std::to_string(field->total()) : std::string("them")) +
					" in " + count(plan.cycles, "cycle", "cycles") + ".";
			}
			text("Packets.Note", line);
			tint("Packets.Note", flag ? ui::warn : ui::dim);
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
		text(row + ".Line.Name", serverKindName(server.kind));	// the panel's title names the subnet
		tint(row + ".Line.Name", docked ? ui::cyan : ui::text);
		show(row + ".Line.Badge", server.trades);
		show(row + ".Line.Act", here && dockable(server));	// an icon: the HUD draws Dock or Undock on it
		find(row + ".Line.Act")->setEnabled(!busy && (docked || !s.quarantined));
		const bool project = server.kind == ServerKind::Hub && server.project >= 0;
		show(row + ".Dev", project);
		if (project) {
			// one line: its name, the goods it needs, a meter and, for a project that lifts the hub, the next tier
			const ProjectSpec& pr = projectSpec(server.project);
			text(row + ".Dev.Text", pr.name);
			show(row + ".Dev.Next", pr.tierChange > 0);
			tint(row + ".Dev.Text", server.starved >= kStarveCycles / 2 ? ui::warn : ui::dim);
		}
	}

	// who is here, threats first: Warden Prime, the swarms (one row for every swarm of a strain
	// and mark: their numbers say nothing), black-hats; then who defends: the security
	// daemons, wingmen, Rangers. The player's own rig stays out (the top bar has it).
	struct ScanEntry {
		bool daemons = false;
		std::vector<int> ids;
	};
	std::vector<ScanEntry> entries;
	{
		std::vector<int> purgers, hats, wing, rangers;
		for (int id : w.agentsIn(sel)) {
			if (id == w.player) continue;
			const Agent& a = w.agents[size_t(id)];
			(a.kind == AgentKind::Purger ? purgers : a.kind == AgentKind::Pirate ? hats : a.kind == AgentKind::Wingman ? wing : rangers).push_back(id);
		}
		// the Warden, then the highest marks
		auto rank = [&](int id) {
			const Agent& a = w.agents[size_t(id)];
			return std::make_tuple(id != w.wardenPrime, -purgerMark(a), int(a.strain));
		};
		std::stable_sort(purgers.begin(), purgers.end(), [&](int a, int b) { return rank(a) < rank(b); });
		for (int id : purgers) {
			const int last = entries.empty() ? -1 : entries.back().ids[0];
			if (last >= 0 && last != w.wardenPrime && id != w.wardenPrime && rank(last) == rank(id)) entries.back().ids.push_back(id);
			else entries.push_back({ false, { id } });
		}
		for (int id : hats) entries.push_back({ false, { id } });
		if (!s.deep && s.fleet > 0) entries.push_back({ true, {} });
		for (int id : wing) entries.push_back({ false, { id } });
		for (int id : rangers) entries.push_back({ false, { id } });
	}
	const int contacts = std::min(int(entries.size()), kScanRows);
	m_gui.setText(kContent + "Scanner.Head.Label", "On the scanner");
	show("Scanner", contacts > 0);
	for (int i = 0; i < kScanRows; ++i) {
		const std::string row = "Scanner.R" + std::to_string(i);
		show(row, i < contacts);
		if (i >= contacts) continue;
		const ScanEntry& e = entries[size_t(i)];
		show(row + ".Mark", false);
		show(row + ".Pad", false);
		if (e.daemons) {
			text(row + ".Name", count(s.fleet, "security daemon", "security daemons"));
			tint(row + ".Name", ui::good);
			continue;
		}
		const Agent& a = w.agents[size_t(e.ids[0])];
		std::string name = a.name;
		if (a.kind == AgentKind::Purger && a.id != w.wardenPrime) {
			// "Lancer", "3 Lancers", "2 Hexes": the strain, and how many
			name = strainName(a.strain);
			if (e.ids.size() > 1) name = std::to_string(e.ids.size()) + " " + name + (name.back() == 'x' || name.back() == 'h' ? "es" : "s");
		}
		text(row + ".Name", name);
		tint(row + ".Name", m_hud.contactOf(a).color);
		// a swarm keeps the mark it earned, wherever it goes: the row says so when it is not
		// the mark the status line gives for the swarms here
		if (const int mark = a.kind == AgentKind::Purger ? purgerMark(a) : 0; mark > 0 && mark != (swarms ? 1 + s.dug : 0)) {
			show(row + ".Mark", true);
			show(row + ".Pad", true);
			text(row + ".Mark", tierName(mark));
			tint(row + ".Mark", mark > 1 ? ui::bad : ui::dim);
		}
	}

	// the player's contracts, at the foot: the one with the least time to spare first, so a
	// cut list keeps what presses; a console quest has no clock and comes last
	// one outlook each (it plots a route): the sort, the row and the HUD's tip read the same one
	struct Held {
		int index;
		ContractOutlook outlook;
	};
	std::vector<Held> held;
	for (int i : contractsOf(w, w.player)) held.push_back({ i, contractOutlook(w, w.contracts[size_t(i)]) });
	std::stable_sort(held.begin(), held.end(), [](const Held& a, const Held& b) {
		const ContractOutlook& x = a.outlook;
		const ContractOutlook& y = b.outlook;
		return x.timed != y.timed ? x.timed : x.timed && x.spare < y.spare;
	});
	const int contracts = std::min(int(held.size()), kContractRows);
	m_gui.find("Subnet.Contracts")->setVisible(contracts > 0);
	m_gui.setText(kContracts + "Head.Label", "Your contracts");
	for (int i = 0; i < kContractRows; ++i) {
		const std::string row = kContracts + "C" + std::to_string(i);
		m_gui.find(row)->setVisible(i < contracts);
		if (i >= contracts) continue;
		const Contract& c = w.contracts[size_t(held[size_t(i)].index)];
		ContractLevel level = ContractLevel::Fine;
		m_gui.setText(row + ".Title", contractTitle(w, c));
		m_gui.setText(row + ".Line.Status", contractStatus(c, held[size_t(i)].outlook, level));
		colour(m_gui.find(row + ".Line.Status"),
			level == ContractLevel::Lost ? ui::bad : level == ContractLevel::Tight ? ui::warn : level == ContractLevel::Here ? ui::cyan : ui::dim);
		m_gui.setText(row + ".Line.Pay.N", thousands(jobPay(w, me, c)));
		colour(m_gui.find(row + ".Line.Pay.N"), ui::warn);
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
	// rows that only inform give way before a button drops: a hub's project line (for the
	// servers under it), the packets' haul row, the rift's risk row, then its pay row. The
	// haul and risk rows go before the pay row because a title keeps their headline. Last
	// go the "Servers" heading and the packets' title, whose count moves onto CAPTURE: with
	// those a 572 px screen holds a rift, a field and three servers, the most a subnet has.
	// With the rig here the rift and packets boxes hold JACK IN and CAPTURE and a server row
	// its Dock button; top down, each sheds what brings it inside the foot. Seen from another
	// subnet those boxes hold no button, and the column fits as before.
	bool jackUp = false, captureUp = false;	// their buttons sit beside FLY IN, their boxes are gone
	if (here) {
		std::vector<std::string> keep;
		const bool canFly = find("Fly.Button")->isEnabled();
		for (const char* name : { "Fly", "Rift", "Packets" })
			if (find(name)->getVisible() && (canFly || std::string(name) != "Fly")) keep.push_back(name);
		if (find("Servers")->getVisible())
			for (int i = 0; i < servers; ++i) {
				// a quarantined subnet's servers are offline: only the one the rig sits in has a live button
				const int id = s.servers[size_t(i)];
				if (dockable(w.servers[size_t(id)]) && (!s.quarantined || me.docked == id)) keep.push_back("Servers.S" + std::to_string(i) + ".Line");
			}
		std::vector<std::string> spare;
		for (int i = servers - 1; i >= 0; --i) spare.push_back("Servers.S" + std::to_string(i) + ".Dev");
		spare.insert(spare.end(), { "Packets.Haul", "Rift.Risk", "Rift.Pays", "Servers.Head", "Packets.Top" });
		// a flight that cannot start only says why: that row goes first
		if (!canFly) spare.insert(spare.begin(), "Fly");
		// the two status rows go last of all: the map says the infection too, and with
		// swarms about the engage line's tip keeps what both said
		spare.insert(spare.end(), { "Status.DugIn", "Status.Infection" });
		std::vector<std::string> rows;	// the spare ones in view: a second try starts from them all
		for (const std::string& row : spare)
			if (find(row)->getVisible()) rows.push_back(row);
		// the first item that no shedding brings inside the foot, or ""
		const auto shed = [&]() -> std::string {
			for (const std::string& item : keep) {
				std::vector<std::string> gone;
				for (const std::string& row : spare) {
					const float before = bottom(item);
					if (before <= body.y1) break;
					if (!onScreen(find(row))) continue;
					show(row, false);
					content->updateLayout();
					if (bottom(item) < before) gone.push_back(row);
					else show(row, true);	// it lies below the item: no room gained
				}
				content->updateLayout();
				if (bottom(item) <= body.y1) continue;
				// nothing brings it in: its rows come back, and what lies below has no chance
				for (const std::string& row : gone) show(row, true);
				content->updateLayout();
				return item;
			}
			return {};
		};
		// a server with no room for its Dock button: CAPTURE moves up beside FLY IN and its box
		// goes, then the rift's the same way
		std::string lost = shed();
		for (const auto& [box, button, moved] : { std::tuple{ "Packets", me.recovering ? "Packets.Act.Stop" : "Packets.Recover.Button", &captureUp },
				 std::tuple{ "Rift", "Rift.Dive", &jackUp } }) {
			if (!canFly || lost.rfind("Servers", 0) != 0) break;
			if (!find(box)->getVisible() || !onScreen(find(button))) continue;
			*moved = true;
			show(box, false);
			keep.erase(std::remove(keep.begin(), keep.end(), std::string(box)), keep.end());
			for (const std::string& row : rows) show(row, true);
			content->updateLayout();
			lost = shed();
		}
		// a title takes over what its shed row said, in the map label's words
		if (riftIndex >= 0 && find("Rift")->getVisible() && !find("Rift.Risk")->getVisible()) {
			const Rift& rift = w.rifts[size_t(riftIndex)];
			text("Rift.Top.Title", std::string(riftKindName(rift.kind)) + " " + gradeName(rift.grade) + ", " + riskName(rift.grade, riftSkill(me)));
		}
		if (packets && find("Packets")->getVisible() && !find("Packets.Haul")->getVisible())
			text("Packets.Top.Title", count(field->total(), "lost packet", "lost packets"));
		if (!captureCounted.empty() && !find("Packets.Top")->getVisible()) m_gui.setText(kContent + "Packets.Recover.Face.Text", captureCounted);
		content->updateLayout();
	}
	// where the rift or the packets box has no room, its button moves up beside FLY IN
	show("Fly.Jack", jackUp);
	show("Fly.Capture", captureUp);
	if (jackUp) find("Fly.Jack")->setEnabled(find("Rift.Dive")->isEnabled());
	if (captureUp) find("Fly.Capture")->setEnabled(find(me.recovering ? "Packets.Act.Stop" : "Packets.Recover.Button")->isEnabled());
	if (jackUp || captureUp) show("Fly.Note", false);
	if (here && find("Fly")->getVisible()) {
		const auto beside = [&](const char* box, const char* button, const char* as) {
			if (find(as)->getVisible() || !onScreen(find(button)) || bottom(box) <= body.y1) return;
			show(as, true);
			find(as)->setEnabled(find(button)->isEnabled());
			show("Fly.Note", false);
		};
		beside("Rift", "Rift.Dive", "Fly.Jack");
		beside("Packets", me.recovering ? "Packets.Act.Stop" : "Packets.Recover.Button", "Fly.Capture");
		m_gui.setText(kContent + "Fly.Capture", me.recovering ? "STOP" : "CAPTURE");	// its command does either
		content->updateLayout();
	}
	// a box that still runs past the foot goes whole, and what lies below moves up into its place
	for (const char* name : { "Go", "Travel", "Route", "Fly", "Rift", "Packets" }) {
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
	int contractsShown = contracts;
	if (contracts > 0) {
		float above = m_gui.area("Subnet.Content").y0;	// the foot of the lowest section above the scanner
		for (const char* name : { "Status", "Go", "Travel", "Route", "Fly", "Rift", "Packets", "Servers" })
			if (find(name)->getVisible()) above = std::max(above, bottom(name));
		// the servers and their Dock buttons come first, and the scanner keeps its heading and
		// first row: it tells of the subnet in view. The contracts take what is left, the
		// last of them going first, and the scanner then fills the room that remains.
		float floor = above + 6.f;
		if (!trimmed && contacts > 0 && find("Scanner")->getVisible()) floor = std::max(floor, bottom("Scanner.R0") + 12.f);
		float top = 0.f;
		for (; contractsShown > 0; --contractsShown) {
			for (int i = 0; i < contracts; ++i) m_gui.find(kContracts + "C" + std::to_string(i))->setVisible(i < contractsShown);
			foot->updateLayout();
			top = body.y1 - m_gui.area("Subnet.Contracts").h();
			if (top >= floor) break;
		}
		if (contractsShown == 0) {
			foot->setVisible(false);
		} else {
			limit = top - 12.f;
			// with rows cut, the heading keeps the count
			if (contractsShown < contracts)
				m_gui.setText(kContracts + "Head.Label", "Your contracts, " + std::to_string(contractsShown) + " of " + std::to_string(contracts));
		}
	}
	if (find("Scanner")->getVisible()) {
		int fit = trimmed ? 0 : contacts;
		while (fit > 0 && bottom("Scanner.R" + std::to_string(fit - 1)) > limit) --fit;
		for (int i = fit; i < contacts; ++i) show("Scanner.R" + std::to_string(i), false);
		show("Scanner", !trimmed && fit > 0);
		// with rows cut, the heading keeps the count
		if (fit < int(entries.size()) && fit > 0)
			m_gui.setText(kContent + "Scanner.Head.Label", "On the scanner, " + std::to_string(fit) + " of " + std::to_string(entries.size()));
		content->updateLayout();
	}
	// the contracts follow the column, and the plate ends with whichever comes last
	float end = m_gui.area("Subnet.Content").y0;
	for (const char* name : { "Status", "Go", "Travel", "Route", "Fly", "Rift", "Packets", "Servers", "Scanner" })
		if (find(name)->getVisible()) end = std::max(end, bottom(name));
	if (foot->getVisible()) {
		const float h = m_gui.area("Subnet.Contracts").h();
		const float top = std::min(end + 12.f, body.y1 - h) - body.y0;
		m_gui.setArea("Subnet.Contracts", { 0.f, top, body.w(), top + h });
		foot->updateLayout();
		end = m_gui.area("Subnet.Contracts").y1;
	}
	out.bottom = std::min(end, body.y1);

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
	if (visible("Status.Infection")) {
		out.infection = at("Status.Infection");
		out.infectionIcon = at("Status.Infection.Icon");
		if (visible("Status.Infection.Bar")) out.infectionBar = at("Status.Infection.Bar");
	}
	if (visible("Status.DugIn")) {
		out.dugIn = at("Status.DugIn");
		out.dugIcon = at("Status.DugIn.Icon");
	}
	if (visible("Status.Engage")) {
		out.engage = at("Status.Engage");
		out.engageIcon = at("Status.Engage.Icon");
	}
	if (visible("Go")) button("Go.Button");
	if (visible("Route")) button("Route.Cancel");
	if (visible("Fly")) {
		button("Fly.Button");
		button("Fly.Jack");
		button("Fly.Capture");
	}
	if (visible("Rift")) {
		out.rift = at("Rift");
		out.riftTop = at("Rift.Top");
		if (visible("Rift.Risk")) {
			out.riftRisk = at("Rift.Risk");
			out.riftLadder = at("Rift.Risk.Ladder");
		}
		if (visible("Rift.Pays")) {
			out.riftCache = at("Rift.Pays.Cache");
			const char* const pays[] = { "Credits", "Xp", "Cache.Relic", "Cache.Module", "Cache.Cores" };	// as Hud::RiftPay
			for (int k = 0; k < 5; ++k) {
				const std::string cell = std::string("Rift.Pays.") + pays[k];
				if (visible(cell)) out.pays.push_back({ Hud::RiftPay(k), at(cell), at(cell + ".Icon") });
			}
		}
		button("Rift.Dive");
	}
	if (visible("Packets")) {
		out.packets = at("Packets");
		if (visible("Packets.Top")) {
			out.packetsIcon = at("Packets.Top.Icon");
			out.packetsTop = at("Packets.Top");
		}
		if (visible("Packets.Haul")) {
			for (int k = 0; k < kSalvage; ++k) {
				const std::string cell = "Packets.Haul.K" + std::to_string(k);
				if (visible(cell)) out.haul.push_back({ k, at(cell), at(cell + ".Icon") });
			}
			out.packetsWorth = at("Packets.Haul.Worth");
			out.packetsWorthIcon = at("Packets.Haul.Worth.Icon");
		}
		if (visible("Packets.Act")) out.recover = at("Packets.Act.Status");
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
			r.goods = at(row + ".Dev.Goods");
			r.meter = at(row + ".Dev.Meter");
			if (visible(row + ".Dev.Next")) r.next = at(row + ".Dev.Next");
		}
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
			if (!visible(row)) continue;
			if (entries[size_t(i)].daemons) {
				out.daemons = at(row);
				out.daemonsIcon = at(row + ".Icon");
			} else {
				out.scan.push_back({ entries[size_t(i)].ids, at(row), at(row + ".Icon"), at(row + ".Hull") });
			}
		}
	}
	if (foot->getVisible()) {
		out.rules.push_back(m_gui.area(kContracts + "Head.Rule"));
		for (int i = 0; i < contractsShown; ++i) {
			const std::string row = kContracts + "C" + std::to_string(i);
			out.contracts.push_back({ w.contracts[size_t(held[size_t(i)].index)].id, m_gui.area(row), m_gui.area(row + ".Line.Pay"),
				m_gui.area(row + ".Line.Pay.Icon"), held[size_t(i)].outlook });
		}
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
	} else if (name == "subnet.fly") {
		if (here && canSortie(w, &why) && m_hud.onFly) m_hud.onFly();
	} else if (name == "subnet.recover") {
		if (!here) return;
		if (recoverNeedsUndock(w, w.player)) orderUndock(w, w.player);	// the button says so in its tip
		if (!toggleRecover(w, w.player, &why)) m_hud.toast(why, true);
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
