#pragma once

// The HUD over the map: top bar, the selected subnet, the market while
// docked, the Ranger leaderboard, the NetFeed and the End turn button; the
// job board and the console of a text quest (hud_jobs.cpp); inside a
// Zero-Day Rift, its own small HUD (hud_rift.cpp).
// During a battle: the units, the player's rig and its mounts, the combat
// log and the Execute button.
// The title screen, the new-game screen, the Esc menu and the save and load
// screens draw over the map (hud_menu.cpp).
// Immediate mode: draw() lays out, paints and acts on the mouse in one go,
// inside gamegui's On_Draw of the full-window Hud panel.

#include "game/battle_view.h"
#include "game/hud_icons.h"
#include "game/map_view.h"
#include "game/rift_view.h"
#include "sim/contracts.h"
#include "sim/quest.h"
#include "sim/save.h"
#include "sim/sortie.h"
#include "sim/fitting.h"
#include "sim/world.h"

#include <editor/draw2d.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace cr {

/// How a held contract stands: nothing to say, the rig is in its subnet, little time to spare, or lost.
enum class ContractLevel : uint8_t { Fine, Here, Tight, Lost };
/// A held contract's state in a few words: "4 cycles away, 5 to spare", "2 of 3 deleted,
/// 9 cycles left" (hud_jobs.cpp). `o` is its contractOutlook().
std::string contractStatus(const Contract& c, const ContractOutlook& o, ContractLevel& level);
/// What the row leaves out: the load or the target, the due cycle, who posted it and what a miss costs.
std::string contractTip(const World& w, const Contract& c, const ContractOutlook& o);

/// `text` broken at spaces into lines no wider than `width` in the painter's font (hud_jobs.cpp).
std::vector<std::string> wrapLines(const fx::Painter& p, const std::string& text, float width, bool small);

/// The notes under the new-game choices (the second pressure line is empty on Standard).
std::string sizeNote(NetworkSize n);
std::pair<std::string, std::string> pressureNote(Pressure p);

struct UiInput {
	glm::vec2 mouse{ -1.f };
	bool down = false;		///< left button held
	bool pressed = false;	///< went down this frame
	bool released = false;	///< went up this frame
	glm::vec2 pressAt{ -1.f };
	bool blocked = false;	///< drawn under a modal: nothing takes clicks
};

/// A number with its icon, and what it is in a tip (Hud::stats()).
struct HudStat {
	Icon icon;
	std::string text;
	std::string tip;
	bool corrupted = false;		///< corruption cuts it: drawn in ui::corrupt
};

struct Meshes;

class Hud {
public:
	/// The kinds of card the shop lists, as data/gui/shop.xml lays them out.
	enum CardKind { GunCard, CoreCard, LineCard, kCardKinds };
	struct CardShape {
		float height = 0.f;
		fx::Box icon, name, tag, line;
		std::vector<fx::Box> stats, picks;	///< picks: the slots to give up, on a short screen
	};
	/// Where the shop tab's parts sit (shop_screen.cpp).
	struct ShopWindows {
		bool brief = false;		///< a short screen
		fx::Box ship, powerText, powerBar, head, list, core, coreName;
		std::vector<fx::Box> stats, tabs;
		fx::Box rows[3], rowName[3];		///< guns, modules, relics
		std::vector<fx::Box> cells[3];
		CardShape cards[kCardKinds][2];		///< without and with the slots to give up
	} shopWindows;
	/// Whether the shop tab is up, picking the docked panel's tab first.
	bool shopShown();
	/// The rig or the shop here has relics: the header gives them a row.
	bool shopHasRelics() const;
	const Meshes* meshes = nullptr;	///< the ship's picture in the shop

	Hud(World& world, MapView& map) : m_w(world), m_map(map) {}

	std::function<void()> onEndTurn;
	std::function<void(int subnet)> onJump;
	std::function<void()> onExecute;		///< battle: leave it once it is over
	std::function<void()> onAutopilot;		///< battle: the AI flies the player's rig, or stops
	std::function<void()> onPause;			///< battle: pause the clock, or resume it
	std::function<void()> onStep;			///< battle: play one round while paused
	std::function<void()> onSpeed;			///< battle: 1x or 2x
	std::function<void()> onHold;			///< battle: drop the move order
	std::function<void(int contract)> onStartQuest;	///< opens the console for a quest contract
	std::function<void()> onCloseQuest;		///< settles the quest and closes the console
	std::function<void()> onDive;			///< dives into the rift in the player's subnet
	std::function<void()> onFly;			///< flies a sortie into the player's subnet
	std::function<void()> onLeaveRift;		///< jacks out of a running rift or sortie, or closes a finished one
	std::function<void(PartUse)> onUsePart;	///< a finished foundry's part goes to a hub or into the rig
	std::function<void()> onCloseSortie;	///< the sortie summary is read: the cycle ends
	std::function<void()> onHandshake;		///< battle: broadcast the handshake to Warden Prime
	std::function<void(bool terminate)> onEndWar;	///< after the handshake: reroute home or delete
	std::function<void()> onNewGame;		///< the war is over: a new network

	// menus (hud_menu.cpp) -------------------------------------------------
	enum class Menu : uint8_t { None, Title, NewGame, Pause, Save, Load };
	/// Over the map; anything but None takes the mouse and the keys.
	Menu menu = Menu::None;
	/// A save slot as the save and load screens list it.
	struct Slot {
		std::string name;		///< file name without .crsave: "autosave", "quicksave", "slot1"...
		std::string label;		///< "Autosave", "Slot 1"...
		bool exists = false;
		SaveInfo info;
		std::string error;		///< a file that does not load: why
	};
	std::vector<Slot> slots;	///< filled by onRefreshSlots
	/// Where the market tab's windows sit (market_screen.cpp), for the art under them.
	struct MarketWindows {
		struct Row {
			int good = 0;
			bool selling = false;
			fx::Box row, line, icon;	///< row: the line and, when selected, what opens under it
		};
		fx::Box title, badge, standing, cargo;
		float scroll = 0.f, overflow = 0.f;	///< how far it is scrolled, and can be
		std::vector<Row> rows;
		std::vector<fx::Box> rules, buttons;	///< rules: the lines beside the section names
	} marketWindows;
	/// What the player has picked on the market tab.
	struct Market {
		int server = -1;
		int good = -1;			///< the selected row's, or -1
		bool selling = false;	///< and its section
		bool sellTab = true;	///< short screens show one section
		int buyChip = 1, sellChip = 2;	///< 1, 10, Max
		bool reveal = false;	///< scroll to the selected row
	} market;
	/// Units a chip stands for.
	/// A market row's id: a good, or kGoods + a kind of salvage.
	/// How a market row's price is coloured: +1 green (a buy at 85% of the usual price or
	/// less, a sale above what the units cost), -1 red (a sale below cost), 0 plain.
	static int priceMark(const Agent& me, const Server& s, int good, bool sale);
	static bool isSalvage(int id) { return id >= kGoods; }
	static int chipUnits(int chip) { return chip == 0 ? 1 : chip == 1 ? 10 : 1000000; }
	void setScroll(float v) { m_scroll = v; }
	/// The panel's scroll, held to `most`.
	float scrollWithin(float most) { return m_scroll = std::min(m_scroll, most); }
	static fx::Box dockBox(const fx::Box& area);
	static fx::Box dockBody(const fx::Box& dock);	///< under the tabs
	/// Whether the market tab is up, picking the docked panel's tab first.
	bool marketShown();
	/// A console, popup or menu is over the panels.
	bool panelsBlocked() const;
	/// What lies over the panels' windows; after draw(), in the same frame.
	void drawOver(fx::Painter& p, const fx::Box& area);
	std::string buildersLine(int server, size_t most = 3) const;
	std::string saveDir;		///< shown at the foot of the load screen
	/// The new-game screen's fields.
	struct NewGameForm {
		std::string handle;
		std::string seed;
		NetworkSize network = NetworkSize::Standard;
		Pressure pressure = Pressure::Standard;
	} form;
	std::function<void()> onRefreshSlots;
	std::function<void(const std::string& slot)> onSave;
	std::function<void(const std::string& slot)> onLoad;
	std::function<void(const GenOptions& options, uint64_t seed)> onStart;
	std::function<void()> onQuit;			///< the title screen's Quit: close the game
	std::function<void()> onQuitToTitle;	///< the menu's Quit to title: autosave, then the title
	/// Opens a menu; the save and load screens refresh their slots.
	void openMenu(Menu m);
	/// Esc in a menu: one screen back.
	void menuBack();
	/// The newest save that loads, or null.
	const Slot* newestSlot() const;
	/// The new-game screen's choices as generate() wants them.
	GenOptions formOptions() const;
	uint64_t formSeed() const;

	/// Set while a battle is on screen.
	Battle* battle = nullptr;
	/// The battle clock (GameApp): paused, how fast, and whether the AI flies the rig.
	bool battlePaused = true;
	int battleSpeed = 1;
	bool battleAuto = false;
	const BattleView* battleView = nullptr;
	/// Set while the console of a text quest is open: it takes the mouse.
	QuestRun* quest = nullptr;
	/// Set while the player is inside a Zero-Day Rift.
	RiftRun* rift = nullptr;
	/// Set while the player flies a sortie. The two share the rig's panels, keys and sticks.
	Sortie* sortie = nullptr;
	float sortieAlertAge = 99.f;			///< seconds since the alert last climbed
	bool flying() const { return rift || sortie; }
	const RiftRun* fight() const { return rift ? rift : sortie ? &sortie->fight : nullptr; }
	const RiftView* riftView = nullptr;
	bool riftAutopilot = false;
	std::function<void()> onRiftAutopilot;	///< touch: the rift's autopilot button
	std::function<void()> onRiftBomb;		///< touch: the rift's logic-bomb button
	/// Set once a finger touches the screen: the rift shows touch controls and its thumb sticks.
	bool touch = false;
	/// A virtual thumb stick in the rift: its base sits where the thumb came down.
	struct Stick {
		bool on = false;
		glm::vec2 from{ 0.f }, at{ 0.f };
	};
	Stick moveStick;	///< left half of the screen: flies the rig
	Stick aimStick;		///< right half: turns the guns, fires past kFireDeflect
	static constexpr float kStickReach = 56.f;	///< window units from the base to full deflection
	static constexpr float kFireDeflect = 0.3f;	///< aim stick deflection that pulls the trigger

	int selected = -1;
	/// The subnet under the cursor last frame, or -1.
	int hovered = -1;
	bool busy = false;	///< a turn is animating: no orders
	bool rangerOpen = false;	///< the Ranger panel (level, skills) is up over the map

	void draw(fx::Painter& p, const fx::Box& area, const UiInput& in);
	/// Whether a point is over a panel drawn last frame (the map ignores it).
	bool overPanel(glm::vec2 p) const;
	/// Touch: the centre of the button drawn last frame nearest to `p`, if one lies within
	/// `reach` and `p` is on none, so a finger that lands beside a small button still hits it.
	bool nearButton(glm::vec2 p, float reach, glm::vec2& out) const;
	/// Where the open menu's windows sit (menu_screens.cpp): the HUD paints the
	/// plate and art under them and counts their buttons among its own, for touch.
	struct MenuWindows {
		fx::Box box;
		fx::Box mark, name;				///< the title screen's art
		std::vector<fx::Box> rows;		///< the save slots' backgrounds
		std::vector<fx::Box> buttons;
	} menuWindows;
	/// What a cleared rift pays, in the order the subnet panel shows it.
	enum class RiftPay : uint8_t { Credits, Xp, Relic, Module, Cores };
	/// Where the subnet panel's windows sit (subnet_screen.cpp), for the art under them.
	/// A box left empty is a part the panel does not show.
	struct SubnetWindows {
		struct ServerRow {
			int server = -1;
			int row = -1;	///< S0..S5 in the layout
			fx::Box line, icon, badge;
			fx::Box dev, goods, meter, next;	///< a hub's project line: the goods it needs, its meter, the tier it leads to
			fx::Box act;	///< the Dock or Undock button
			bool actOn = false;
		};
		float bottom = 0.f;	///< where the column ends: the plate stops just under it
		struct ScanRow {
			std::vector<int> agents;	///< one rig, or every swarm of a strain and mark
			fx::Box row, icon, hull;
		};
		fx::Box engage, engageIcon;	///< the status line "Hostiles will engage": they fight the rig when the cycle ends
		struct HaulCell {
			int kind = 0;	///< a Salvage
			fx::Box cell, icon;
		};
		bool shown = false;
		fx::Box infection, infectionIcon, infectionBar, dugIn, dugIcon;
		fx::Box daemons, daemonsIcon;			///< the subnet's security daemons, a scanner row under the hostiles
		Icon go = Icon::Jump;					///< the travel button's icon
		bool goOn = false, recoverOn = false;	///< whether those buttons take a click
		fx::Box rift, riftTop;					///< the rift's box, and its name line
		fx::Box riftCache;						///< the capsule round the cache's chips
		struct PayCell {
			RiftPay kind = RiftPay::Credits;
			fx::Box cell, icon;
		};
		std::vector<PayCell> pays;				///< what a clear pays, a chip each
		fx::Box riftRisk, riftLadder;			///< the risk row, and the grades drawn in it
		fx::Box packets, packetsIcon, recover, packetsNote;	///< recover: the button, or the status line while it runs
		fx::Box packetsWorth, packetsWorthIcon;				///< what the field is worth
		fx::Box packetsTop;									///< the title line
		int packetsAway = 0;								///< the cycles the rig needs to reach the field, -1 when nothing says
		bool recoverUndocks = false;						///< the recover button leaves the dock first
		Engage recoverEngage = Engage::None;				///< what the hostiles here do to a rig that undocks to capture
		std::vector<HaulCell> haul;
		std::vector<ServerRow> servers;
		std::vector<ScanRow> scan;
		struct ContractRow {
			int contract = -1;	///< Contract::id
			fx::Box row, pay, payIcon;
			ContractOutlook outlook;	///< how it stands, as the row's status reads it
		};
		std::vector<ContractRow> contracts;
		std::vector<fx::Box> rules, buttons;	///< rules: the lines beside the section names
	} subnetWindows;
	/// Whether the subnet panel is up: the map, with no battle, rift or title screen over it.
	/// Picks a subnet first when none is selected.
	bool subnetShown();
	static fx::Box subnetBox(const fx::Box& area);
	static fx::Box subnetBody(const fx::Box& box);	///< under the title tab, inside the plate's margin
	/// The icon on a subnet panel button, from that icon window's On_Draw.
	void subnetIcon(fx::Painter& p, const std::string& window, const fx::Box& area);
	/// A subnet's infection as an icon and a colour.
	struct Infection {
		Icon icon;
		glm::vec4 color;
	};
	static Infection infectionOf(const Subnet& s);
	/// The colour of a rift's risk to a rig of grade `skill`: easy green, fair white, hard amber, deadly red.
	static glm::vec4 riskColor(int grade, int skill);
	/// An agent as the scanner shows it: its icon, its colour and what it is.
	struct Contact {
		Icon icon;
		glm::vec4 color;
		std::string what;
	};
	Contact contactOf(const Agent& a) const;
	/// Whether a point is on a button drawn last frame.
	bool overButton(glm::vec2 p) const;
	/// The part of the window the panels leave for the map.
	static fx::Box mapArea(const fx::Box& area);
	void toast(const std::string& msg, bool error = false);
	/// Mouse wheel over a panel: scrolls a long shop or rig list.
	void scroll(float dy) { m_scroll = std::max(0.f, m_scroll - dy * 30.f); }
	/// Docked tabs, by name: "market", "shop", "jobs", "rig", "clinic", "rnd", "trace" (scripts use it).
	bool openTab(const std::string& name);
	void tick(float dt)
	{
		m_toastTime = std::max(0.f, m_toastTime - dt);
		tickShop(dt);
		m_restoreAge = m_w.restore.pending ? m_restoreAge + dt : 0.f;
		m_settledAge = m_w.settled.empty() ? 0.f : m_settledAge + dt;
		m_riftReportAge = m_w.riftReport.pending ? m_riftReportAge + dt : 0.f;
		m_sortieReportAge = m_w.sortieReport.pending ? m_sortieReportAge + dt : 0.f;
		sortieAlertAge += dt;
	}
	/// The restore alert is up: the player has not dismissed it yet.
	bool restoreOpen() const { return m_w.restore.pending; }
	/// Dismisses the restore alert.
	void closeRestore() { m_w.restore.pending = false; }
	/// The rift summary waits on the map after the rig leaves a rift.
	bool riftReportOpen() const { return m_w.riftReport.pending && !rift && !m_w.restore.pending; }
	/// Dismisses it.
	void closeRiftReport() { m_w.riftReport.pending = false; }
	/// The sortie summary waits on the map after the flight. Closing it ends the cycle.
	bool sortieReportOpen() const { return m_w.sortieReport.pending && !sortie && !m_w.restore.pending; }
	void closeSortieReport() { m_w.sortieReport.pending = false; }
	/// Finished contracts wait for the player to confirm them.
	bool settledOpen() const { return !m_w.settled.empty() && !m_w.restore.pending && !riftReportOpen() && !sortieReportOpen(); }
	/// Confirms them: the panel closes.
	void closeSettled() { m_w.settled.clear(); }

private:
	bool button(fx::Painter& p, const fx::Box& b, const std::string& label, bool enabled = true, bool accent = false);
	/// A button with an icon before its label (or the icon alone, for an empty label).
	bool button(fx::Painter& p, const fx::Box& b, Icon icon, const std::string& label, bool enabled = true, bool accent = false);
	/// A hover tip: when the mouse is over `b`, `text` shows by the cursor at the end of the frame.
	void tip(const fx::Box& b, const std::string& text);
	void drawTip(fx::Painter& p, const fx::Box& area);
	/// A row of icon-and-number chips, each with its own tip, from (x, y) up to maxX; returns the x after them.
	using Stat = HudStat;
	float stats(fx::Painter& p, float x, float y, float maxX, const std::vector<Stat>& list);
	void panel(fx::Painter& p, const fx::Box& b, const char* title = nullptr);
	/// A section label with a hairline to the right edge of `in`; returns the y below it.
	float section(fx::Painter& p, const fx::Box& in, float y, const std::string& label, const std::string& note = {});
	void topBar(fx::Painter& p, const fx::Box& area);
	void labels(fx::Painter& p, const fx::Box& area);
	/// A tag over the player's rig; at the edge of the map, pointing to it, when the rig is out of view.
	void youTag(fx::Painter& p, const fx::Box& area);
	/// A small card by the cursor for the subnet under it: who holds it, what is there, how far it is.
	void hoverCard(fx::Painter& p, const fx::Box& area);
	/// The subnet panel's plate and the art under its windows (subnetWindows).
	void subnetPanel(fx::Painter& p, fx::Box b);
	void dockPanel(fx::Painter& p, const fx::Box& b);
	void marketArt(fx::Painter& p, const fx::Box& body);
	std::vector<std::pair<std::string, std::string>> dockTabs();	///< id, label
	void drawOverScreens(fx::Painter& p, const fx::Box& area, const UiInput& in);
	static constexpr float kFeedHeight = 178.f;
	static constexpr float kTipWidth = 300.f;	///< a hover tip's widest line; a longer tip wraps
	const UiInput* m_frameIn = nullptr;
	UiInput m_blocked;
	bool m_over = false, m_ended = false, m_deciding = false, m_restoring = false, m_reporting = false, m_confirming = false;
	// hud_shop.cpp
	void shopArt(fx::Painter& p, const fx::Box& body);
	enum class ShopCat : uint8_t { Guns, Modules, Relics, Core, Ship };
	struct Shop {
		ShopCat cat = ShopCat::Guns;
		int server = -1;
		int item = -1;					///< the selected entry of the server's shop
		std::vector<Fitted> giveUp;		///< the slots picked to sell for it
		std::vector<float> grow;		///< per entry: 0 a price tag, 1 a button
		bool reveal = false;			///< scroll the selected card into sight
	} m_shop;
	std::vector<Fitted> shopGiveUp(ShopItem::Kind kind) const;
	void shopPick(ShopCat cat, ShopItem::Kind kind, int index);
	void shopHeader(fx::Painter& p, const Agent& after, bool preview, ShopItem::Kind kind);
	void shopCard(fx::Painter& p, int index, float y, const fx::Box& list);
	void shipPicture(fx::Painter& p, const fx::Box& b, int chassis);
	void tickShop(float dt);
	void rigTab(fx::Painter& p, const fx::Box& in, float y);
	void clinicTab(fx::Painter& p, const fx::Box& in, float y);
	void jobsTab(fx::Painter& p, const fx::Box& in, float y);
	/// Diamonds on the map where held contracts lead.
	void jobMarkers(fx::Painter& p, const fx::Box& area);
	void consolePanel(fx::Painter& p, const fx::Box& area);
	/// Draws text wrapped to the box's width from `y`; returns the y below it.
	float paragraph(fx::Painter& p, const fx::Box& b, float y, const std::string& text, glm::vec4 color, bool small, float lineH);
	void leaderPanel(fx::Painter& p, const fx::Box& b);
	void feedPanel(fx::Painter& p, const fx::Box& b);
	void turnPanel(fx::Painter& p, const fx::Box& b);

	void drawBattle(fx::Painter& p, const fx::Box& area);
	void battleLabels(fx::Painter& p, const fx::Box& area);
	void unitsPanel(fx::Painter& p, const fx::Box& b);
	void rigPanel(fx::Painter& p, const fx::Box& b);
	void logPanel(fx::Painter& p, const fx::Box& b);
	void executePanel(fx::Painter& p, const fx::Box& b);
	/// A won fight's result over the arena: what the rig came out with.
	void victoryPanel(fx::Painter& p, const fx::Box& area);
	void bar(fx::Painter& p, const fx::Box& b, float frac, glm::vec4 color);
	/// The rig's corruption as a bar with a tick at every step of corruptionPenalty.
	void corruptionBar(fx::Painter& p, const fx::Box& b, float corruption);

	// tech tiers and development (hud_tech.cpp)
	/// A small "T2" badge from (x, y), 16 high; returns the x after it.
	float tierBadge(fx::Painter& p, float x, float y, int tier);
	/// Arrows and goods: what the market makes, then what it wants; returns the x after them.
	float trendRow(fx::Painter& p, float x, float y, const Server& s, float tile);
	/// The card for the market under the cursor in the subnet panel (set m_priceServer and m_priceAt).
	void priceCard(fx::Painter& p, const fx::Box& area);

	// hud_menu.cpp
	void titleArt(fx::Painter& p);
	void drawMenu(fx::Painter& p, const fx::Box& area);
	Menu m_menuFrom = Menu::None;	///< where the save, load and new-game screens go back to

	/// Level, experience and the six skills. Modal. (hud_ranger.cpp)
	void rangerPanel(fx::Painter& p, const fx::Box& area);

	// faction standing (hud_standing.cpp)
	/// A -100..100 bar with the tier floors as ticks.
	void standingBar(fx::Painter& p, const fx::Box& b, int value);
	/// Every faction's standing with its perks, for the Ranger panel; returns the y below.
	float standingColumn(fx::Painter& p, const fx::Box& in, float y);
	/// "Iron-Nodes count you Friendly" at a docked hub; returns the y below (unchanged where standing does nothing).
	float standingLine(fx::Painter& p, const fx::Box& in, float y);
	/// A padlock and the tier that opens a shop or market row, with a tip naming `need` (standing.h, unlockNeed).
	void lockChip(fx::Painter& p, const fx::Box& b, const std::string& need);

	// hud_endgame.cpp
	void rndTab(fx::Painter& p, const fx::Box& in, float y);
	/// The R&D Sandbox's prototype lab and bay (prototypes.h); returns where it ends.
	float prototypeLab(fx::Painter& p, const fx::Box& in, float y);
	float labProject(fx::Painter& p, const fx::Box& in, float y);
	float scrubResearch(fx::Painter& p, const fx::Box& in, float y);
	void traceTab(fx::Painter& p, const fx::Box& in, float y);
	/// hud_wing.cpp: the Ranger Node's board, and the wing the player flies with.
	void wingTab(fx::Painter& p, const fx::Box& in, float y);
	float wingRoster(fx::Painter& p, const fx::Box& in, float y);
	/// hud_exchange.cpp: the Crypto-Exchange's deposit and loan, and its tokens.
	void bankTab(fx::Painter& p, const fx::Box& in, float y);
	void tokensTab(fx::Painter& p, const fx::Box& in, float y);
	void salvageTab(fx::Painter& p, const fx::Box& in, float y);
	/// After the handshake: reroute or terminate. Modal.
	void decisionPanel(fx::Painter& p, const fx::Box& area);
	/// The war is over: the epilogue and the final score. Modal.
	void endingPanel(fx::Painter& p, const fx::Box& area);
	/// The rig crashed and came back from a snapshot: what it cost. Modal.
	void restorePanel(fx::Painter& p, const fx::Box& area);
	void paidPanel(fx::Painter& p, const fx::Box& area);
	void riftReportPanel(fx::Painter& p, const fx::Box& area);

	void drawScreens(fx::Painter& p, const fx::Box& area, const UiInput& in);
	void drawRift(fx::Painter& p, const fx::Box& area);	// hud_rift.cpp
	void drawSticks(fx::Painter& p, const fx::Box& area);
	void flightBars(fx::Painter& p, const fx::Box& area, const RiftView::Shown& shown = {});
	void flightRig(fx::Painter& p, const fx::Box& area);
	void flightControls(fx::Painter& p, const fx::Box& area, const std::string& leave, bool hot);
	void drawSortie(fx::Painter& p, const fx::Box& area);	// hud_sortie.cpp
	void sortieMap(fx::Painter& p, const fx::Box& b);
	void sortieReportPanel(fx::Painter& p, const fx::Box& area);

	World& m_w;
	MapView& m_map;
	const UiInput* m_in = nullptr;
	std::vector<fx::Box> m_panels, m_lastPanels;
	std::vector<fx::Box> m_buttons, m_lastButtons;	///< live buttons, for touch
	std::string m_tip;
	int m_priceServer = -1;		///< the market whose price card shows this frame
	glm::vec2 m_priceAt{ 0.f };
	std::string m_toast;
	bool m_toastError = false;
	bool m_toastBanner = false;	///< the toast did not fit the top bar this frame
	float m_toastTime = 0.f;
	float m_restoreAge = 0.f;	///< seconds the restore alert has been up
	float m_sortieReportAge = 0.f;	///< and the sortie's
	bool m_sortieReporting = false;
	float m_riftReportAge = 0.f;	///< seconds the rift summary has been up
	float m_settledAge = 0.f;		///< seconds the contract confirmation has been up
	std::string m_tab;			///< the docked panel's tab
	int m_tabServer = -1;		///< the server the tab belongs to
	float m_scroll = 0.f;
};

} // namespace cr
