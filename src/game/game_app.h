#pragma once

// The game's window: GLFW, fxforge's Vulkan context and viewport renderer,
// gamegui through fxforge's GuiHost, and the frame loop. Timed runs
// (--frames, --input, --headless) step a fixed clock and ignore the real
// mouse and keyboard, so a script or an agent can play and take pictures.
//
// The browser build (__EMSCRIPTEN__, web/) swaps the Vulkan context and
// renderer for web/src's backend (WebGPU, or WebGL 2 where the browser has
// no WebGPU): a scene renderer and a gamegui device. The browser calls the
// frame loop (step()) once a display frame.

#include "game/battle_view.h"
#include "game/effects.h"
#include "game/hud.h"
#include "game/map_view.h"
#include "game/meshes.h"
#include "game/rift_view.h"
#include "game/sortie_view.h"
#include "sim/battle.h"
#include "sim/endgame.h"
#include "sim/quest.h"
#include "sim/rift.h"
#include "sim/world.h"

#include <core/assets.h>
#include <core/player.h>
#include <editor/gui_host.h>
#ifndef __EMSCRIPTEN__
#include <render/viewport_renderer.h>
#include <render/vk_context.h>
#endif

#include <memory>
#include <optional>
#include <string>
#include <vector>

struct GLFWwindow;

namespace cr {

namespace web {
class Backend;
}

struct GameOptions {
	uint64_t seed = 1;
	int turns = 0;				///< end this many turns before the first frame
	int width = 1440, height = 900;
	bool headless = false;
	float scale = 1.f;			///< headless pixels per window unit
	int frames = 0;				///< quit after N frames (0 = run until closed)
	std::string screenshot;		///< save the last frame
	std::vector<std::string> input;	///< scripted steps, one a frame
	bool validation = false;
	std::string renderer;		///< "vsd" (default) or "classic"
	bool antialias = true;		///< FXAA over the 3D picture (vsd renderer)
	std::string saveDir;		///< where the save slots live
	bool title = false;			///< start on the title screen
};

/// The save folder of a normal run: Application Support on macOS, %APPDATA%
/// on Windows, $XDG_DATA_HOME (or ~/.local/share) elsewhere.
std::string defaultSaveDir();

class GameApp {
public:
	GameApp();
	~GameApp();
	/// Runs the game until it ends and returns the exit code. In the browser
	/// it returns once the game is running and the browser drives the frames.
	int run(const GameOptions& o);

private:
	bool init(const GameOptions& o, std::string& error);
	/// One pass of the frame loop: input steps, a frame, screenshots. False
	/// when the run is over (m_exitCode says how).
	bool step();
	/// After the last step: autosaves and closes. The exit code.
	int finish();
	void shutdown();
	void frame(float dt, bool capture);
	void layout();
	void frameMap(bool glide = false, bool onPlayer = false);
	void draw(const std::string& panel, const fx::Box& area);
	/// The subnet panel's windows (subnet_screen.cpp): filled, fitted and read into Hud::subnetWindows.
	void syncSubnet();
	void subnetCommand(const std::string& name, const std::vector<std::string>& args);
	// the docked panel's market (market_screen.cpp)
	void syncMarket();
	void syncShop();
	void marketCommand(const std::string& name, int row, int count);
	// the menus' windows (menu_screens.cpp)
	bool loadMenus();
	bool newGameShown() const;
	void syncMenus();
	void fillTitle(std::vector<std::string>& buttons);
	void fillNewGame(bool opened);
	void fillPause(std::vector<std::string>& buttons);
	void fillSlots(bool saving, std::vector<std::string>& buttons);
	std::vector<const Hud::Slot*> listedSlots(bool saving) const;
	void readNewGame();
	void command(const std::string& name, const std::vector<std::string>& args);
	void endTurnAnimated();
	/// Orders a jump or a route there; false (with a toast) when the rig cannot go.
	/// `fly`: the caller ends the turns itself, so the toast says so.
	bool jump(int subnet, bool fly = false);
	/// A double click on a subnet: orders the way there and ends turns until the rig
	/// lands. On the subnet the rig is already bound for, it flies on.
	void flyTo(int subnet);
	/// Ends the flight's turns here, with a toast while the rig is still in transit.
	void stopFlight();
	/// Ends the next turn of a flight once the last has played out.
	void flightTick();
	void openBattle();
	void frameBattle();
	void executeRound();
	void leaveBattle();
	void startQuestConsole(int contract);
	void closeQuestConsole();
	void diveRift();
	/// Jacks out of a running rift (its summary stays up), or closes a finished one.
	void leaveRift();
	void frameRift();
	/// A rift run or a sortie: the player flies the rig.
	bool flying() const { return m_rift || m_sortie; }
	RiftRun* fight() { return m_rift ? &*m_rift : m_sortie ? &m_sortie->fight : nullptr; }
	/// Fresh keys, sticks and aim as a flight starts.
	void takeControls();
	void leaveFight();
	/// The bursts of one frame of a fight, where `shown` lets them be seen.
	void fightEffects(const RiftRun& r, const RiftView::Shown& shown = {});
	/// Flies into the subnet the rig is in.
	void flySortie();
	/// Jacks out of a running sortie (its summary stays up), or closes a finished one.
	void leaveSortie();
	/// Puts the summary away; the cycle the flight took ends.
	void closeSortieReport();
	void givePart(PartUse use);
	/// Ends the cycle a sortie took once nothing stands in the way.
	void sortieEndTick();
	/// One frame of the sortie; returns the aim.
	glm::vec2 sortieTick(float dt);
	void frameSortie();
	bool debugSortie(int subnet);
	/// The player's controls this frame, or the autopilot's.
	RiftInput riftInput();
	/// A fresh network from `seed`, the screens reset.
	void newGame(uint64_t seed, const GenOptions& options = {});
	/// Closes any battle, rift or console quest without settling it.
	void resetScreens();
	/// The new-game screen, filled in from the campaign on the map.
	void openNewGame(uint64_t seed);
	void startCampaign(const GenOptions& options, uint64_t seed);
	std::string slotPath(const std::string& slot) const;
	/// Only on the map: not in a battle, a rift or a console quest.
	bool canSave() const { return !m_battle && !flying() && !m_quest; }
	/// `quiet`: no toast when it works (autosaves).
	bool saveSlot(const std::string& slot, bool quiet);
	bool loadSlot(const std::string& slot);
	void refreshSlots();
	/// Only while a campaign is in play: never the title screen's backdrop.
	void autosave()
	{
		if (m_playing && canSave() && saveSlot("autosave", true)) m_autosaved = snapshot();
	}
	/// The campaign as a save would hold it, to tell whether anything changed.
	std::string snapshot() const;
	void onChar(unsigned codepoint);
	void handshake();
	void endWarNow(bool terminate);
	/// The war is over, or waits on the choice after the handshake: the map takes no orders.
	bool campaignHeld() const
	{
		return m_world.ending != Ending::None || m_world.handshakeSent || m_hud.rangerOpen || m_hud.menu != Hud::Menu::None;
	}
	fx::Box view() const { return { 0.f, 0.f, float(m_width), float(m_height) }; }
	bool inputStep(const std::string& step, int& wait, std::string& shot);

	void onCursor(double x, double y);
	/// The camera the player pans now (battle or map), or none (a rift, a console job,
	/// a menu).
	fx::OrbitCamera* panCamera();
	void beginPan(int button, bool pending);
	/// Ends a drag with `button`; true when it moved the camera (the press was no click).
	bool endPan(int button);
	void panTick(float dt);
	/// Keeps the camera over the arena or the network.
	void clampPan();
	void onButton(int button, bool down);
	void onScroll(double dy);
	void onKey(int key, bool down);

	// touch (game_touch.cpp), in window units: a tap clicks, a drag pans the camera or
	// scrolls a panel, two fingers pinch to zoom, a long press is the right button, and in
	// a rift the left thumb steers while another finger aims and fires
public:
	void touchDown(int id, glm::vec2 p);
	void touchMove(int id, glm::vec2 p);
	void touchUp(int id, glm::vec2 p);
	/// The browser's keyboard for a text field: a character, or backspace and enter.
	void webChar(unsigned codepoint) { if (m_liveInput) onChar(codepoint); }
	/// The page replaced save files from the cloud: list them again if a menu shows them.
	void webSavesChanged();
	void webKey(int glfwKey)
	{
		if (!m_liveInput) return;
		onKey(glfwKey, true);
		onKey(glfwKey, false);
		if (glfwKey == 257) m_touch.park = 2;	// GLFW_KEY_ENTER: the form is gone, its field's hover too
	}
	/// Saves if an order since the last autosave changed the campaign. Also for the
	/// page's callback when it is hidden.
	void autosaveIfChanged()
	{
		if (m_playing && canSave() && snapshot() != m_autosaved) autosave();
	}
	/// Window units per CSS pixel on the page: phones draw the desktop layout smaller.
	float uiScale() const { return m_uiScale; }
	/// The page saw a touch now: for a moment the mouse is GLFW's copy of that finger.
	void noteTouch();
	bool mouseFromTouch() const;
private:
	void touchTick(float dt);
	/// The window in window units: CSS pixels over uiScale() in the browser.
	void windowSize(int& w, int& h) const;
	struct Finger {
		int id = -1;
		enum class Role : uint8_t { Main, Second, MoveStick, AimStick, Panel } role = Role::Main;
		glm::vec2 start{ 0.f }, at{ 0.f };
		glm::vec2 tapAt{ 0.f };	///< where a tap clicks: on the button it landed beside
	};
	struct TouchState {
		enum class Mode : uint8_t { None, Pending, Panel, Pan, Pinch, Held } mode = Mode::None;
		std::vector<Finger> fingers;
		float held = 0.f;		///< seconds the main finger has rested
		int release = 0;		///< frames until a tap's button goes up
		int park = 0;			///< frames until the cursor leaves a tapped button, so no hover lingers
		float spread = 0.f;		///< the two fingers' distance at the last move
		glm::vec2 mid{ 0.f };	///< and their midpoint
		float scrolled = 0.f;	///< a panel drag not yet turned into wheel steps
	} m_touch;
	float m_uiScale = 1.f;
	bool m_flying = false;	///< flyTo() ends the turns until the rig lands
	static constexpr float kDoubleClick = 0.4f;	///< seconds between the two clicks of a double click
	int m_clicked = -1;			///< the subnet the last click picked, for a double click
	float m_clickAge = 0.f;		///< seconds since
	bool m_reframe = false;	///< frame the map again once the turn's moves end (new subnets charted)
	double m_lastTouch = -1.0;	///< glfwGetTime() of the page's last touch event

	GLFWwindow* m_window = nullptr;
#ifdef __EMSCRIPTEN__
	std::unique_ptr<web::Backend> m_web;	///< WebGPU, or WebGL 2 without it
#else
	fx::vk::Context m_ctx;
	std::unique_ptr<fx::ViewportRenderer> m_renderer;
#endif
	fx::GuiHost m_gui;
	fx::AssetCache m_assets;
	int m_width = 0, m_height = 0;
	float m_pixelScale = 1.f;
	bool m_liveInput = true;
	bool m_ctrlClick = false;	///< the left button went down with Control: a Mac's right click
	bool m_antialias = true;	///< GameOptions::antialias

	// the frame loop
	GameOptions m_options;
	std::vector<std::string> m_input;	///< the scripted steps, clicks expanded
	size_t m_inputPos = 0;
	int m_inputWait = 0;
	double m_last = 0.0;
	int m_frameNo = 0, m_exitCode = 0;

	World m_world;
	uint64_t m_seed = 1;
	std::string m_saveDir;
	Hud::Menu m_menuShown = Hud::Menu::None;	///< whose windows are up
	bool m_timed = false;		///< a scripted or headless run: fixed seeds, no random reroll
	bool m_playing = false;		///< a campaign is on (not the title screen's backdrop)
	std::string m_autosaved;	///< snapshot() when the autosave was last written or loaded
	bool m_webTitle = false;	///< the title screen showed last frame (the page's sign-in follows it)
	int m_checkSave = 0;		///< frames left to look for a change after a click or a key
	Meshes m_meshes;
	MapView m_map{ m_meshes };
	Hud m_hud{ m_world, m_map };
	Effects m_effects;
	std::optional<Battle> m_battle;
	/// The battle clock: rounds play one after another unless paused.
	bool m_battlePaused = true;
	bool m_stepping = false;	///< a round stepped while paused plays out before the clock holds again
	int m_battleSpeed = 1;
	bool m_battleAuto = false;	///< the AI plots the player's rig every round
	void syncBattleHud();
	std::vector<QuestDef> m_quests;		///< data/quests, loaded once
	std::optional<QuestRun> m_quest;	///< the console, while a text quest runs
	BattleView m_bview{ m_meshes };
	static constexpr float kRiftEndHold = 1.2f;	///< seconds the outcome shows before the rig drops out
	static constexpr float kStickAimReach = 8.f; 	///< arena units ahead of the rig the aim stick points at
	float m_riftEndAge = 0.f;
	std::optional<RiftRun> m_rift;		///< while the rig is inside a Zero-Day Rift
	RiftView m_rview{ m_meshes };
	std::optional<Sortie> m_sortie;		///< while the rig flies in a subnet
	SortieView m_sview{ m_rview };
	struct RiftKeys {
		bool up = false, down = false, left = false, right = false, bomb = false;	///< keyboard, held
		bool fire = false, bombMouse = false;										///< mouse buttons, held
		bool autopilot = false;
		bool mouseAims = false;			///< the mouse moved since the flight began
		bool scriptAims = false;		///< a script's `aim` set the point
		glm::vec2 stick{ 0.f };			///< touch: the move stick, length up to 1
		glm::vec2 aimStick{ 0.f };		///< touch: the aim stick in screen space, length up to 1; 0 when lifted
		glm::vec2 aimDir{ 0.f };		///< touch: the arena direction the aim stick last pointed; 0 = mouse aims
		bool stickFire = false;			///< touch: the aim stick is pushed past Hud::kFireDeflect
		float bombTap = 0.f;			///< seconds the trigger stays held after the Bomb button or a right click
		float fireTap = 0.f;			///< seconds the guns stay firing after a left click
		glm::vec2 aim{ 1.f, 0.f };		///< arena point
		glm::vec2 lastMouse{ -1.f };	///< the aim follows the mouse only when it moves
	} m_keys;
	UiInput m_ui;
	/// Camera panning on the map and in battle (touch pans in game_touch.cpp): a drag holds
	/// the ground point it grabbed under the cursor, held keys glide the camera.
	struct PanState {
		bool left = false, right = false, up = false, down = false;	///< keys, held
		enum class Drag : uint8_t { None, Pending, Active } drag = Drag::None;
		int button = -1;			///< the mouse button that holds the drag
		glm::vec2 from{ 0.f };		///< window units, where the press began
		glm::vec3 grab{ 0.f };		///< the ground point kept under the cursor
	} m_pan;
	fx::RenderList m_list;
	std::vector<fx::LineVertex> m_lines;
};

} // namespace cr
