#pragma once

// The game's window: GLFW, fxforge's Vulkan context and viewport renderer,
// gamegui through fxforge's GuiHost, and the frame loop. Timed runs
// (--frames, --input, --headless) step a fixed clock and ignore the real
// mouse and keyboard, so a script or an agent can play and take pictures.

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
#include <render/viewport_renderer.h>
#include <render/vk_context.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

struct GLFWwindow;

namespace cr {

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
};

class GameApp {
public:
	GameApp();
	~GameApp();
	int run(const GameOptions& o);

private:
	bool init(const GameOptions& o, std::string& error);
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
	void newGame(uint64_t seed);
	void handshake();
	void endWarNow(bool terminate);
	/// The war is over, or waits on the choice after the handshake: the map takes no orders.
	bool campaignHeld() const { return m_world.ending != Ending::None || m_world.handshakeSent || m_hud.rangerOpen; }
	fx::Box view() const { return { 0.f, 0.f, float(m_width), float(m_height) }; }
	bool inputStep(const std::string& step, int& wait, std::string& shot);

	void onCursor(double x, double y);
	void onButton(int button, bool down);
	void onScroll(double dy);
	void onKey(int key, bool down);

	GLFWwindow* m_window = nullptr;
	fx::vk::Context m_ctx;
	std::unique_ptr<fx::ViewportRenderer> m_renderer;
	fx::GuiHost m_gui;
	fx::AssetCache m_assets;
	int m_width = 0, m_height = 0;
	float m_pixelScale = 1.f;
	bool m_liveInput = true;

	World m_world;
	uint64_t m_seed = 1;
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
