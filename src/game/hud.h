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
#include "sim/quest.h"
#include "sim/save.h"
#include "sim/world.h"

#include <editor/draw2d.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace cr {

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

class Hud {
public:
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
	std::function<void()> onLeaveRift;		///< jacks out of a running rift, or closes a finished one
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
	std::string saveDir;		///< shown at the foot of the load screen
	/// The new-game screen's fields.
	struct NewGameForm {
		std::string handle;
		std::string seed;
		NetworkSize network = NetworkSize::Standard;
		Pressure pressure = Pressure::Standard;
		int focus = 0;			///< 0 handle, 1 seed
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
	/// A typed character, for the new-game screen's fields.
	void typeChar(unsigned codepoint);
	void backspace();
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
	/// Whether a point is on a text field drawn last frame (touch opens the keyboard there).
	bool overField(glm::vec2 p) const;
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
		m_restoreAge = m_w.restore.pending ? m_restoreAge + dt : 0.f;
		m_paidAge = m_w.paid.empty() ? 0.f : m_paidAge + dt;
		m_riftReportAge = m_w.riftReport.pending ? m_riftReportAge + dt : 0.f;
	}
	/// The restore alert is up: the player has not dismissed it yet.
	bool restoreOpen() const { return m_w.restore.pending; }
	/// Dismisses the restore alert.
	void closeRestore() { m_w.restore.pending = false; }
	/// The rift summary waits on the map after the rig leaves a rift.
	bool riftReportOpen() const { return m_w.riftReport.pending && !rift && !m_w.restore.pending; }
	/// Dismisses it.
	void closeRiftReport() { m_w.riftReport.pending = false; }
	/// Finished contracts wait for the player to confirm them.
	bool paidOpen() const { return !m_w.paid.empty() && !m_w.restore.pending && !riftReportOpen(); }
	/// Confirms them: the panel closes.
	void closePaid() { m_w.paid.clear(); }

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
	void subnetPanel(fx::Painter& p, const fx::Box& b);
	void dockPanel(fx::Painter& p, const fx::Box& b);
	void marketTab(fx::Painter& p, const fx::Box& in, float y);
	void shopTab(fx::Painter& p, const fx::Box& in, float y);
	void rigTab(fx::Painter& p, const fx::Box& in, float y);
	void clinicTab(fx::Painter& p, const fx::Box& in, float y);
	void jobsTab(fx::Painter& p, const fx::Box& in, float y);
	/// The contracts the player holds, at the foot of the subnet panel; returns its top.
	float contractsBox(fx::Painter& p, const fx::Box& in);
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
	void bar(fx::Painter& p, const fx::Box& b, float frac, glm::vec4 color);
	/// The rig's corruption as a bar with a tick at every step of corruptionPenalty.
	void corruptionBar(fx::Painter& p, const fx::Box& b, float corruption);

	// tech tiers and development (hud_tech.cpp)
	/// A small "T2" badge from (x, y), 16 high; returns the x after it.
	float tierBadge(fx::Painter& p, float x, float y, int tier);
	/// Arrows and goods: what the market makes, then what it wants; returns the x after them.
	float trendRow(fx::Painter& p, float x, float y, const Server& s, float tile);
	/// A hub's project, its progress and the goods it needs, under its row; returns the y below.
	float hubDevLine(fx::Painter& p, const fx::Box& r, const Server& s);
	/// "Kestrel 30%, you 12% and 2 more": who has supplied the server's project, "" for nobody.
	std::string buildersLine(int server, size_t most = 3) const;
	/// The card for the market under the cursor in the subnet panel (set m_priceServer and m_priceAt).
	void priceCard(fx::Painter& p, const fx::Box& area);

	// hud_menu.cpp
	void drawMenu(fx::Painter& p, const fx::Box& area);
	void titleScreen(fx::Painter& p, const fx::Box& area);
	void newGameScreen(fx::Painter& p, const fx::Box& area);
	void pauseMenu(fx::Painter& p, const fx::Box& area);
	void slotsScreen(fx::Painter& p, const fx::Box& area, bool saving);
	/// A text field; a click focuses it.
	void field(fx::Painter& p, const fx::Box& b, const std::string& value, const std::string& placeholder, bool focused, int index);
	/// A row of buttons, one lit: returns the one clicked, or -1.
	int choice(fx::Painter& p, const fx::Box& b, const std::vector<std::string>& labels, int lit);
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
	/// The rift in the selected subnet, in the subnet panel; returns the y below it.
	float riftBox(fx::Painter& p, const fx::Box& in, float y);
	/// The lost-packet field in the selected subnet, with RECOVER (hud_salvage.cpp).
	float packetsBox(fx::Painter& p, const fx::Box& in, float y);

	World& m_w;
	MapView& m_map;
	const UiInput* m_in = nullptr;
	std::vector<fx::Box> m_panels, m_lastPanels;
	std::vector<fx::Box> m_buttons, m_lastButtons;	///< live buttons, for touch
	std::vector<fx::Box> m_fields, m_lastFields;	///< text fields, for touch
	std::string m_tip;
	int m_priceServer = -1;		///< the market whose price card shows this frame
	glm::vec2 m_priceAt{ 0.f };
	std::string m_toast;
	bool m_toastError = false;
	bool m_toastBanner = false;	///< the toast did not fit the top bar this frame
	float m_toastTime = 0.f;
	float m_restoreAge = 0.f;	///< seconds the restore alert has been up
	float m_riftReportAge = 0.f;	///< seconds the rift summary has been up
	float m_paidAge = 0.f;		///< seconds the contract confirmation has been up
	std::string m_tab;			///< the docked panel's tab
	int m_tabServer = -1;		///< the server the tab belongs to
	float m_scroll = 0.f;
};

} // namespace cr
