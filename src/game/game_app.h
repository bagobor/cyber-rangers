#pragma once

// The game's window: GLFW, fxforge's Vulkan context and viewport renderer,
// gamegui through fxforge's GuiHost, and the frame loop. Timed runs
// (--frames, --input, --headless) step a fixed clock and ignore the real
// mouse and keyboard, so a script or an agent can play and take pictures.
//
// The browser build (__EMSCRIPTEN__, web/) swaps the Vulkan context and
// renderer for web/src's WebGPU device, scene renderer and gamegui device,
// and lets the browser call the frame loop (step()) once a display frame.

#include "game/battle_view.h"
#include "game/effects.h"
#include "game/hud.h"
#include "game/map_view.h"
#include "game/meshes.h"
#include "game/rift_view.h"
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
class GuiDevice;
class SceneRenderer;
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
	void frameMap();
	void draw(const std::string& panel, const fx::Box& area);
	void endTurnAnimated();
	void jump(int subnet);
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
	bool canSave() const { return !m_battle && !m_rift && !m_quest; }
	/// `quiet`: no toast when it works (autosaves).
	bool saveSlot(const std::string& slot, bool quiet);
	bool loadSlot(const std::string& slot);
	void refreshSlots();
	/// Only while a campaign is in play: never the title screen's backdrop.
	void autosave()
	{
		if (m_playing && canSave()) saveSlot("autosave", true);
	}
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
	void onButton(int button, bool down);
	void onScroll(double dy);
	void onKey(int key, bool down);

	GLFWwindow* m_window = nullptr;
#ifdef __EMSCRIPTEN__
	std::unique_ptr<web::SceneRenderer> m_scene;
	web::GuiDevice* m_guiDevice = nullptr;	///< owned by m_gui
#else
	fx::vk::Context m_ctx;
	std::unique_ptr<fx::ViewportRenderer> m_renderer;
#endif
	fx::GuiHost m_gui;
	fx::AssetCache m_assets;
	int m_width = 0, m_height = 0;
	float m_pixelScale = 1.f;
	bool m_liveInput = true;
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
	bool m_timed = false;		///< a scripted or headless run: fixed seeds, no random reroll
	bool m_playing = false;		///< a campaign is on (not the title screen's backdrop)
	Meshes m_meshes;
	MapView m_map{ m_meshes };
	Hud m_hud{ m_world, m_map };
	Effects m_effects;
	std::optional<Battle> m_battle;
	std::vector<QuestDef> m_quests;		///< data/quests, loaded once
	std::optional<QuestRun> m_quest;	///< the console, while a text quest runs
	BattleView m_bview{ m_meshes };
	std::optional<RiftRun> m_rift;		///< while the rig is inside a Zero-Day Rift
	RiftView m_rview{ m_meshes };
	struct RiftKeys {
		bool up = false, down = false, left = false, right = false, bomb = false;	///< keyboard, held
		bool fire = false, bombMouse = false;										///< mouse buttons, held
		bool autopilot = false;
		glm::vec2 aim{ 1.f, 0.f };		///< arena point
		glm::vec2 lastMouse{ -1.f };	///< the aim follows the mouse only when it moves
	} m_keys;
	UiInput m_ui;
	bool m_panning = false;
	glm::vec2 m_panFrom{ 0.f };
	fx::RenderList m_list;
	std::vector<fx::LineVertex> m_lines;
};

} // namespace cr
