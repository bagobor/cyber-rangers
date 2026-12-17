#include "game/game_app.h"
#include "game/hud_style.h"

#include "sim/contracts.h"
#include "sim/save.h"
#include "sim/skills.h"
#include "sim/finance.h"
#include "sim/fitting.h"
#include "sim/wing.h"
#include "sim/salvage.h"
#include "sim/strain.h"
#include "sim/prototypes.h"

#include <cctype>

#include <core/video.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef __EMSCRIPTEN__
#include "backend.h"

#include <GLFW/emscripten_glfw3.h>
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <tuple>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <random>
#include <sstream>

namespace cr {

namespace {

constexpr float kPanSlop = 6.f;		///< window units the mouse moves before a press turns into a drag
constexpr float kPanSpeed = 0.6f;	///< held keys: camera distances a second

} // namespace

namespace {

#ifdef __EMSCRIPTEN__
GameApp* g_webApp = nullptr;	///< the page's keyboard and touches reach the game through it

/// The page's touches, in window units, to GameApp::touchDown/Move/Up.
EM_BOOL onWebTouch(int type, const EmscriptenTouchEvent* e, void* user)
{
	GameApp& app = *static_cast<GameApp*>(user);
	// fingers that land on the page's own controls (the cloud-save panel) belong to the page:
	// the game leaves them alone and lets the browser turn them into clicks
	static std::vector<int> pageTouches;
	std::vector<int> skip;	// this event's page fingers, kept from the game below
	bool ours = false;
	for (int i = 0; i < e->numTouches; ++i) {
		const EmscriptenTouchPoint& t = e->touches[i];
		if (!t.isChanged) continue;
		const int id = int(t.identifier);
		const auto it = std::find(pageTouches.begin(), pageTouches.end(), id);
		bool page = it != pageTouches.end();
		if (type == EMSCRIPTEN_EVENT_TOUCHSTART && !page
			&& EM_ASM_INT({ const el = document.elementFromPoint($0, $1); return el && el.closest('#account') ? 1 : 0; },
				t.clientX, t.clientY)) {
			pageTouches.push_back(id);
			page = true;
		}
		if (page && (type == EMSCRIPTEN_EVENT_TOUCHEND || type == EMSCRIPTEN_EVENT_TOUCHCANCEL))
			pageTouches.erase(std::find(pageTouches.begin(), pageTouches.end(), id));
		if (page) skip.push_back(id);
		else ours = true;
	}
	if (!ours) return EM_FALSE;
	app.noteTouch();
	for (int i = 0; i < e->numTouches; ++i) {
		const EmscriptenTouchPoint& t = e->touches[i];
		if (!t.isChanged || std::find(skip.begin(), skip.end(), int(t.identifier)) != skip.end()) continue;
		// the canvas fills the page from its corner, so page and canvas coordinates agree
		const glm::vec2 p = glm::vec2(float(t.clientX), float(t.clientY)) / app.uiScale();
		const int id = int(t.identifier);
		if (type == EMSCRIPTEN_EVENT_TOUCHSTART) app.touchDown(id, p);
		else if (type == EMSCRIPTEN_EVENT_TOUCHMOVE) app.touchMove(id, p);
		else app.touchUp(id, p);
	}
	return EM_TRUE;	// no scrolling, zooming or mouse events from the browser
}

/// The page goes out of sight, perhaps for good: keep the last order.
EM_BOOL onWebVisibility(int, const EmscriptenVisibilityChangeEvent* e, void* user)
{
	if (e->hidden) static_cast<GameApp*>(user)->autosaveIfChanged();
	return EM_FALSE;
}
#endif

GameApp* appOf(GLFWwindow* w) { return static_cast<GameApp*>(glfwGetWindowUserPointer(w)); }

int keyByName(const std::string& n)
{
	if (n == "space") return GLFW_KEY_SPACE;
	if (n == "escape" || n == "esc") return GLFW_KEY_ESCAPE;
	if (n == "enter" || n == "return") return GLFW_KEY_ENTER;
	if (n == "left") return GLFW_KEY_LEFT;
	if (n == "right") return GLFW_KEY_RIGHT;
	if (n == "up") return GLFW_KEY_UP;
	if (n == "down") return GLFW_KEY_DOWN;
	if (n == "backspace") return GLFW_KEY_BACKSPACE;
	if (n == "tab") return GLFW_KEY_TAB;
	if (n == "f5") return GLFW_KEY_F5;
	if (n == "f9") return GLFW_KEY_F9;
	if (n.size() == 1 && n[0] >= 'a' && n[0] <= 'z') return GLFW_KEY_A + (n[0] - 'a');
	if (n.size() == 1 && n[0] >= '0' && n[0] <= '9') return GLFW_KEY_0 + (n[0] - '0');
	return -1;
}

/// The save slots, in the load screen's order.
const std::pair<const char*, const char*> kSlots[] = { { "autosave", "Autosave" }, { "quicksave", "Quick save" },
	{ "slot1", "Slot 1" }, { "slot2", "Slot 2" }, { "slot3", "Slot 3" } };

int64_t now() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

} // namespace

std::string defaultSaveDir()
{
	namespace fs = std::filesystem;
	auto env = [](const char* name) -> std::string {
		const char* v = std::getenv(name);
		return v ? v : "";
	};
#if defined(__EMSCRIPTEN__)
	(void)env;
	return "/saves";	// IndexedDB, mounted by web/pre.js
#elif defined(_WIN32)
	const std::string base = env("APPDATA");
	return (fs::path(base.empty() ? "." : base) / "Cyber Rangers" / "saves").string();
#elif defined(__APPLE__)
	const std::string home = env("HOME");
	return (fs::path(home.empty() ? "." : home) / "Library" / "Application Support" / "Cyber Rangers" / "saves").string();
#else
	const std::string xdg = env("XDG_DATA_HOME"), home = env("HOME");
	const fs::path base = !xdg.empty() ? fs::path(xdg) : fs::path(home.empty() ? "." : home) / ".local" / "share";
	return (base / "cyber-rangers" / "saves").string();
#endif
}

GameApp::GameApp() = default;
GameApp::~GameApp() = default;

bool GameApp::init(const GameOptions& o, std::string& error)
{
#ifndef __EMSCRIPTEN__
	glfwInitVulkanLoader(vkGetInstanceProcAddr);
	if (o.headless) glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
#endif
	if (!glfwInit()) {
		error = "GLFW could not start";
		return false;
	}
	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	m_liveInput = o.frames <= 0;
	m_antialias = o.antialias;
	if (!m_liveInput) {
		glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
		glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
	}
#ifdef __EMSCRIPTEN__
	// the canvas at the browser's pixel density
	glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
#endif
	m_window = glfwCreateWindow(o.width, o.height, "Cyber Rangers", nullptr, nullptr);
	if (!m_window) {
		error = "could not open a window";
		return false;
	}
#ifdef __EMSCRIPTEN__
	// the canvas fills the page and follows its size
	emscripten_glfw_make_canvas_resizable(m_window, "window", nullptr);
#endif
	glfwSetWindowUserPointer(m_window, this);
	glfwSetCursorPosCallback(m_window, [](GLFWwindow* w, double x, double y) {
		GameApp& app = *appOf(w);
		if (app.m_liveInput && !app.mouseFromTouch()) app.onCursor(x / app.m_uiScale, y / app.m_uiScale);
	});
	glfwSetMouseButtonCallback(m_window, [](GLFWwindow* w, int b, int a, int mods) {
		GameApp& app = *appOf(w);
		if (!app.m_liveInput || app.mouseFromTouch()) return;
		// Control-click is a Mac's right click, for a touchpad with secondary click turned off;
		// the release goes to the button the press went to
		if (b == GLFW_MOUSE_BUTTON_LEFT) {
			if (a == GLFW_PRESS) app.m_ctrlClick = (mods & GLFW_MOD_CONTROL) != 0;
			if (app.m_ctrlClick) b = GLFW_MOUSE_BUTTON_RIGHT;
			if (a == GLFW_RELEASE) app.m_ctrlClick = false;
		}
		app.onButton(b, a == GLFW_PRESS);
	});
	glfwSetScrollCallback(m_window, [](GLFWwindow* w, double, double dy) {
		if (appOf(w)->m_liveInput && !appOf(w)->mouseFromTouch()) appOf(w)->onScroll(dy);
	});
	glfwSetKeyCallback(m_window, [](GLFWwindow* w, int k, int, int a, int) {
		if (!appOf(w)->m_liveInput) return;
		// held backspace repeats in a text field; other keys act once
		if (a != GLFW_REPEAT || k == GLFW_KEY_BACKSPACE) appOf(w)->onKey(k, a != GLFW_RELEASE);
	});
	glfwSetCharCallback(m_window, [](GLFWwindow* w, unsigned c) {
		if (appOf(w)->m_liveInput) appOf(w)->onChar(c);
	});

#ifdef __EMSCRIPTEN__
	m_web = web::createBackend(error);
	if (!m_web) return false;
	// a phone draws the desktop layout smaller, so all of it fits on the screen
	m_uiScale = float(EM_ASM_DOUBLE({
		return Math.min(1, Math.max(screen.width, screen.height) / 1240, Math.min(screen.width, screen.height) / 572);
	}));
	m_hud.touch = EM_ASM_INT({ return matchMedia('(pointer: coarse)').matches ? 1 : 0; }) != 0;
	windowSize(m_width, m_height);
	int fbw = 0, fbh = 0;
	glfwGetFramebufferSize(m_window, &fbw, &fbh);
	m_pixelScale = m_width > 0 ? float(fbw) / float(m_width) : 1.f;
	const auto makeDevice = [this](std::shared_ptr<gui::filesystem> fs) { return m_web->createGuiDevice(std::move(fs)); };
	if (!m_gui.init(makeDevice, { CR_DATA_DIR, FXFORGE_DATA_DIR, GAMEGUI_DATA_DIR }, m_width, m_height, m_pixelScale, error))
		return false;
	g_webApp = this;
	// GLFW turns one finger into a mouse of its own; these run first, in the capture
	// phase, and the mouse callbacks drop what GLFW makes of a touch (mouseFromTouch())
	emscripten_set_touchstart_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, onWebTouch);
	emscripten_set_touchmove_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, onWebTouch);
	emscripten_set_touchend_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, onWebTouch);
	emscripten_set_touchcancel_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, onWebTouch);
	emscripten_set_visibilitychange_callback(this, EM_TRUE, onWebVisibility);
#else
	const float scale = std::clamp(o.scale, 0.25f, 4.f);
	if (o.headless) {
		if (!m_ctx.initOffscreen(uint32_t(std::lround(float(o.width) * scale)), uint32_t(std::lround(float(o.height) * scale)),
				o.validation, error))
			return false;
	} else if (!m_ctx.init(m_window, o.frames == 0, o.validation, error)) {
		return false;
	}
	m_renderer = fx::createViewportRenderer(o.renderer, error);
	if (!m_renderer) return false;
	if (!m_renderer->init(m_ctx, error)) {
		if (std::string(m_renderer->name()) == "classic") return false;
		std::cerr << "cyber_rangers: " << m_renderer->name() << " renderer unavailable (" << error << "), using classic\n";
		m_renderer->shutdown();
		error.clear();
		m_renderer = fx::createViewportRenderer("classic", error);
		if (!m_renderer || !m_renderer->init(m_ctx, error)) return false;
	}

	glfwGetWindowSize(m_window, &m_width, &m_height);
	int fbw = 0, fbh = 0;
	glfwGetFramebufferSize(m_window, &fbw, &fbh);
	m_pixelScale = m_width > 0 ? float(fbw) / float(m_width) : 1.f;
	if (o.headless) m_pixelScale = m_width > 0 ? float(m_ctx.extent().width) / float(m_width) : 1.f;

	if (!m_gui.init(m_ctx, { CR_DATA_DIR, FXFORGE_DATA_DIR, GAMEGUI_DATA_DIR }, m_width, m_height, m_pixelScale, error))
		return false;
#endif
	m_gui.showCursor(!m_liveInput);
	m_gui.setDrawHandler([this](const std::string& panel, const fx::Box& area) { draw(panel, area); });
	m_gui.setCommandHandler([this](const std::string& name, const std::vector<std::string>& args) { command(name, args); });
	m_gui.exec("gui:loadStyles(\"gui/cr.styles\", \"app\")", "styles");
	if (!m_gui.loadLayout("gui/layout.xml") || !m_gui.find("Hud") || !loadMenus()) {
		error = "gui/layout.xml did not load";
		return false;
	}
	layout();

	m_meshes.load(m_assets, std::string(CR_DATA_DIR) + "/models");
	m_hud.meshes = &m_meshes;
	m_assets.addSearchPath(std::string(CR_DATA_DIR) + "/effects");	// particle textures: textures/fx_*.png
	if (!m_effects.load(std::string(CR_DATA_DIR) + "/effects", m_assets, error)) return false;
	m_bview.setEffects(&m_effects);

	// the campaign
	std::vector<std::string> questErrors;
	m_quests = loadQuests(std::string(CR_DATA_DIR) + "/quests", &questErrors);
	for (const std::string& e : questErrors) std::cerr << "cyber_rangers: quest " << e << "\n";
	m_saveDir = o.saveDir;
	m_timed = o.frames > 0;
	newGame(o.seed);
	for (int t = 0; t < o.turns; ++t) endTurn(m_world);
	m_autosaved = snapshot();
	frameMap(false, true);
	m_hud.saveDir = m_saveDir;
	m_hud.onRefreshSlots = [this] { refreshSlots(); };
	m_hud.onSave = [this](const std::string& slot) {
		saveSlot(slot, false);
		refreshSlots();
	};
	m_hud.onLoad = [this](const std::string& slot) { loadSlot(slot); };
	m_hud.onStart = [this](const GenOptions& opt, uint64_t seed) { startCampaign(opt, seed); };
#ifdef __EMSCRIPTEN__
	m_hud.onQuit = [] {};	// a page has nothing to quit to
#else
	m_hud.onQuit = [this] { glfwSetWindowShouldClose(m_window, GLFW_TRUE); };
#endif
	m_hud.onQuitToTitle = [this] {
		autosave();
		m_playing = false;
		m_hud.openMenu(Hud::Menu::Title);
	};
	m_playing = !o.title;
	if (o.title) {
		openNewGame(o.seed);	// fills the form for NEW CAMPAIGN
		m_hud.openMenu(Hud::Menu::Title);
		m_map.frame(m_world, view(), view());	// the backdrop fills the window
	}
	m_hud.onEndTurn = [this] { endTurnAnimated(); };
	m_hud.onJump = [this](int s) { jump(s); };
	m_hud.onExecute = [this] { executeRound(); };
	m_hud.onStartQuest = [this](int contract) { startQuestConsole(contract); };
	m_hud.onCloseQuest = [this] { closeQuestConsole(); };
	m_hud.onDive = [this] { diveRift(); };
	m_hud.onLeaveRift = [this] { leaveRift(); };
	m_hud.onRiftBomb = [this] { m_keys.bombTap = 0.3f; };
	m_hud.onRiftAutopilot = [this] { m_hud.riftAutopilot = m_keys.autopilot = !m_keys.autopilot; };
	m_hud.onHandshake = [this] { handshake(); };
	m_hud.onEndWar = [this](bool terminate) { endWarNow(terminate); };
	m_hud.onNewGame = [this] { openNewGame(m_seed + 1); };
	m_hud.onAutopilot = [this] {
		if (!m_battle || m_battle->over()) return;
		m_battleAuto = !m_battleAuto;
		if (m_battleAuto) holdPosition(*m_battle, m_battle->player);	// the AI plots from here on
		if (m_battleAuto && !m_bview.animating()) aiPlot(*m_battle, m_battle->player);
		syncBattleHud();
	};
	m_hud.onPause = [this] {
		if (!m_battle || m_battle->over()) return;
		m_battlePaused = !m_battlePaused;
		syncBattleHud();
	};
	m_hud.onStep = [this] {
		if (!m_battle || m_battle->over() || !m_battlePaused || m_bview.animating()) return;
		if (m_battleAuto) aiPlot(*m_battle, m_battle->player);
		executeRound();
		m_stepping = m_bview.animating();
	};
	m_hud.onSpeed = [this] {
		m_battleSpeed = m_battleSpeed == 1 ? 2 : 1;
		syncBattleHud();
	};
	m_hud.onHold = [this] {
		if (m_battle && !m_battle->over()) holdPosition(*m_battle, m_battle->player);
	};
	return true;
}

void GameApp::shutdown()
{
#ifdef __EMSCRIPTEN__
	m_gui.shutdown();
	m_web.reset();
#else
	m_ctx.waitIdle();
	m_gui.shutdown();
	if (m_renderer) m_renderer->shutdown();
	m_renderer.reset();
	m_ctx.shutdown();
#endif
	if (m_window) glfwDestroyWindow(m_window);
	m_window = nullptr;
	glfwTerminate();
}

void GameApp::frameMap(bool glide, bool onPlayer)
{
	const fx::Box vp{ 0.f, 0.f, float(m_width), float(m_height) };
	m_map.frame(m_world, vp, m_hud.mapArea(vp), glide, onPlayer);
}

void GameApp::layout()
{
	m_gui.setArea("Hud", { 0.f, 0.f, float(m_width), float(m_height) });
	m_gui.setArea("Over", { 0.f, 0.f, float(m_width), float(m_height) });
}

void GameApp::draw(const std::string& panel, const fx::Box& area)
{
	if (panel == "Over") {
		fx::Painter p = m_gui.painter(area);
		m_hud.drawOver(p, area);
	}
	if (panel.rfind("Subnet.", 0) == 0) {	// an icon on one of the subnet panel's buttons, cut where the panel ends
		const fx::Box body = m_gui.area("Subnet");
		const fx::Box clip{ std::max(area.x0, body.x0), std::max(area.y0, body.y0), std::min(area.x1, body.x1), std::min(area.y1, body.y1) };
		if (clip.w() <= 0.f || clip.h() <= 0.f) return;
		fx::Painter p = m_gui.painter(clip);
		m_hud.subnetIcon(p, panel, area);
		return;
	}
	if (panel != "Hud") return;
	fx::Painter p = m_gui.painter(area);
	m_hud.draw(p, area, m_ui);
}

void GameApp::resetScreens()
{
	m_battle.reset();
	m_quest.reset();
	m_rift.reset();
	m_hud.battle = nullptr;
	m_hud.battleView = nullptr;
	m_hud.quest = nullptr;
	m_hud.rift = nullptr;
	m_hud.riftView = nullptr;
	m_hud.rangerOpen = false;
	m_reframe = false;
	m_flying = false;
	m_clicked = -1;
	m_map.finishAnimation();
}

void GameApp::newGame(uint64_t seed, const GenOptions& options)
{
	m_seed = seed;
	resetScreens();
	m_world = generate(seed, options);
	std::vector<QuestOffer> offers;
	for (const QuestDef& q : m_quests) offers.push_back(q.offer());
	setQuestCatalogue(m_world, std::move(offers));
	m_hud.selected = m_world.me().subnet;
	frameMap(false, true);
}

void GameApp::openNewGame(uint64_t seed)
{
	Hud::NewGameForm& f = m_hud.form;
	const GenOptions& o = m_world.options;
	f.handle = o.handle;
	f.network = o.network;
	f.pressure = o.difficulty;
	if (!m_timed) {
		std::random_device rd;
		seed = (uint64_t(rd()) << 20 ^ rd()) % 1000000000ull;
	}
	f.seed = std::to_string(seed);
	m_hud.openMenu(Hud::Menu::NewGame);
}

void GameApp::startCampaign(const GenOptions& options, uint64_t seed)
{
	newGame(seed, options);
	m_playing = true;
	m_hud.menu = Hud::Menu::None;
	m_hud.toast("Campaign started, seed " + std::to_string(seed) + ". Good luck, Ranger.");
	autosave();
}

std::string GameApp::slotPath(const std::string& slot) const
{
	return (std::filesystem::path(m_saveDir) / (slot + ".crsave")).string();
}

bool GameApp::saveSlot(const std::string& slot, bool quiet)
{
	if (!canSave()) {
		if (!quiet) m_hud.toast("Finish the battle, rift or console job first", true);
		return false;
	}
	std::string why;
	if (!saveToFile(m_world, slotPath(slot), now(), &why)) {
		m_hud.toast("Could not save: " + why, true);
		return false;
	}
#ifdef __EMSCRIPTEN__
	// from the page's memory to IndexedDB, so the save outlives the tab
	EM_ASM({ FS.syncfs(false, function(e) { if (e) console.warn('saves:', e); }); });
	// and to the player's cloud copy when they signed in (web/cloud.js)
	EM_ASM({ if (Module.cloudSaved) Module.cloudSaved(); });
#endif
	if (!quiet) {
		const auto s = std::find_if(std::begin(kSlots), std::end(kSlots), [&](const auto& k) { return slot == k.first; });
		m_hud.toast(std::string("Saved to ") + (s != std::end(kSlots) ? s->second : slot.c_str()) + ", cycle " + std::to_string(m_world.cycle));
	}
	return true;
}

bool GameApp::loadSlot(const std::string& slot)
{
	if (m_battle || m_rift || m_quest) return false;
	World w;
	std::string why;
	if (!loadFromFile(slotPath(slot), w, &why)) {
		m_hud.toast("Could not load: " + why, true);
		return false;
	}
	resetScreens();
	m_world = std::move(w);
	m_autosaved = snapshot();
	m_seed = m_world.seed;
	m_playing = true;
	m_hud.selected = m_world.me().travelling() ? m_world.me().destination : m_world.me().subnet;
	m_hud.menu = Hud::Menu::None;
	frameMap(false, true);
	m_hud.toast("Loaded " + m_world.me().name + ", cycle " + std::to_string(m_world.cycle));
	return true;
}

void GameApp::refreshSlots()
{
	m_hud.slots.clear();
	for (const auto& [name, label] : kSlots) {
		Hud::Slot s;
		s.name = name;
		s.label = label;
		const std::string path = slotPath(name);
		std::error_code ec;
		s.exists = std::filesystem::exists(path, ec);
		if (s.exists && !readSaveInfoFile(path, s.info, &s.error) && s.error.empty()) s.error = "damaged save";
		m_hud.slots.push_back(std::move(s));
	}
}

void GameApp::onChar(unsigned codepoint)
{
	// the seed box takes digits only by itself
	if (newGameShown() && handleChar(codepoint)) m_gui.character(codepoint);
}

void GameApp::handshake()
{
	if (!m_battle || m_bview.animating()) return;
	std::string why;
	if (!sendHandshake(m_world, *m_battle, &why)) {
		m_hud.toast(why, true);
		return;
	}
	finishBattle(m_world, *m_battle);
	m_hud.toast("Handshake broadcast");
}

void GameApp::endWarNow(bool terminate)
{
	if (!m_world.handshakeSent || m_world.ending != Ending::None) return;
	endWar(m_world, terminate);
	const glm::vec3 deep = m_map.subnetPos(m_world, m_world.deepSubnet);
	m_effects.spawn(terminate ? "purge_burst" : "liberation", deep + glm::vec3(0.f, 0.2f, 0.f));
	// the quarantined subnets light up as the swarms leave
	if (!terminate)
		for (int i = 0; i < int(m_world.subnets.size()); ++i)
			if (m_world.subnets[size_t(i)].quarantined) m_effects.spawn("liberation", m_map.subnetPos(m_world, i), 0.3f + 0.08f * float(i));
}

void GameApp::endTurnAnimated()
{
	if (m_map.animating() || m_battle || m_quest || m_rift || m_world.pendingBattle >= 0 || campaignHeld()) return;
	m_map.beforeTurn(m_world);
	const auto charted = [&] { return std::count_if(m_world.charts.begin(), m_world.charts.end(), [](Chart c) { return c != Chart::Hidden; }); };
	const auto before = charted();
	endTurn(m_world);
	// new subnets on the charts: the camera widens to take them in once the rigs land
	if (charted() > before) m_reframe = true;
	autosave();
	// bursts where things happened, as the rigs get there
	for (const SimEvent& e : m_world.events) {
		if (e.subnet < 0 || !m_world.charted(e.subnet)) continue;	// out of the scanner's reach
		const glm::vec3 at = m_map.subnetPos(m_world, e.subnet);
		const float delay = MapView::kTurnAnim * 0.75f + 0.1f * float(m_effects.active() % 4);
		switch (e.type) {
		case SimEvent::Type::SwarmDeleted: m_effects.spawn("purge_burst", at + glm::vec3(0.f, 0.2f, 0.f), delay); break;
		case SimEvent::Type::RigCrashed: m_effects.spawn("rig_crash", at + glm::vec3(0.f, 0.15f, 0.f), delay); break;
		case SimEvent::Type::Liberated: m_effects.spawn("liberation", at, delay); break;
		case SimEvent::Type::Quarantined: m_effects.spawn("purge_burst", at, delay); break;
		}
	}
	const Agent& me = m_world.me();
	if (!me.travelling() && m_hud.selected == -1) m_hud.selected = me.subnet;
}

void GameApp::openBattle()
{
	const int s = m_world.pendingBattle;
	if (s < 0) return;
	m_battle = startBattle(m_world, s);
	m_bview.reset();
	// it opens paused: a look at the field and the first orders, then Space
	m_battlePaused = true;
	m_battleAuto = false;
	syncBattleHud();
	m_hud.battle = &*m_battle;
	m_hud.battleView = &m_bview;
	frameBattle();
	m_hud.toast(m_battle->raid ? "Black-hats engage you!" : "Purgers engage you!", true);
}

void GameApp::syncBattleHud()
{
	m_hud.battlePaused = m_battlePaused;
	m_hud.battleSpeed = m_battleSpeed;
	m_hud.battleAuto = m_battleAuto;
}

void GameApp::frameBattle()
{
	if (m_battle) m_bview.frame(*m_battle, view(), m_hud.mapArea(view()));
}

namespace {

/// What a hull hit looks like, by the weapon that dealt it.
const char* hullHitEffect(Weapon w)
{
	switch (w) {
	case Weapon::Icebreaker: return "breach_hit";
	case Weapon::FragPacket: return "hull_hit";
	case Weapon::LogicBomb: return "logic_hit";
	case Weapon::PurgeSpike: return "corrupt_hit";
	case Weapon::PurgeLance: return "lance_hit";
	case Weapon::HexSpike: return "hex_hit";
	case Weapon::PurgeMissile: return "logic_hit";
	case Weapon::PurgeShell: return "corrupt_hit";
	}
	return "hull_hit";
}

} // namespace

void GameApp::executeRound()
{
	if (!m_battle || m_bview.animating()) return;
	if (m_battle->over()) {
		leaveBattle();
		return;
	}
	Battle& b = *m_battle;
	m_bview.beforeRound(b);
	battleRound(b);
	// a flash at each muzzle as its shot leaves, then what each hit does where
	// it lands: the firewall flares (and shatters when it gives way, or crawls
	// green where hex code eats it), the hull shows the weapon that hit it, a
	// worn weapon or module shorts out, a packet or a bomb bursts, a unit falls
	for (size_t i = 0; i < b.shots.size(); ++i) {
		const Shot& s = b.shots[i];
		const Combatant& from = b.units[size_t(s.from)];
		// a purge shell was fired last round: it only falls now
		if (s.weapon != Weapon::PurgeShell)
			m_effects.spawn("muzzle_flash", BattleView::toWorld(s.fromPos), BattleView::shotStart(i), weaponColor(s.weapon),
				from.boss ? 1.6f : 0.8f);
		const float land = BattleView::shotLand(s, i);
		const glm::vec3 end = BattleView::shotEnd(s, i);
		// a packet or a bomb that misses still goes off where it lands, weaker
		const float strength = s.hit ? 1.f : 0.55f;
		if (s.weapon == Weapon::FragPacket) m_effects.spawn("frag_burst", end, land, glm::vec4(1.f, 1.f, 1.f, strength), strength);
		if (s.weapon == Weapon::LogicBomb) m_effects.spawn("logic_blast", end, land, glm::vec4(1.f, 1.f, 1.f, strength), strength);
		if (s.weapon == Weapon::PurgeShell) {	// the whole blast goes off, hit or not
			m_effects.spawn("logic_blast", end, land, weaponColor(s.weapon), 1.8f);
			m_effects.spawn("frag_burst", end, land + 0.04f, glm::vec4(1.f, 0.4f, 0.4f, 1.f), 1.2f);
		}
	}
	// a Bombarder's launch: a flash as each new shell goes up
	for (const Strike& st : b.strikes)
		if (st.round == b.round) m_effects.spawn("muzzle_flash", BattleView::toWorld(st.fromPos), BattleView::kMove, weaponColor(Weapon::PurgeShell), 1.4f);
	for (const Impact& imp : b.impacts) {
		if (imp.shot < 0 || size_t(imp.shot) >= b.shots.size()) continue;
		const Shot& s = b.shots[size_t(imp.shot)];
		const Combatant& c = b.units[size_t(imp.to)];
		const float land = BattleView::shotLand(s, size_t(imp.shot)) + (imp.splash ? 0.05f : 0.f);
		const glm::vec3 at = BattleView::toWorld(c.pos);
		const float body = c.boss ? 2.2f : 1.f;	// the firewall shell fits the unit
		const float size = body * (imp.splash ? 0.75f : 1.f);
		// the firewall's honeycomb shows only where the shot met it, rippling
		// out from there: the effects' +X turns towards the shooter
		const glm::vec2 from = s.fromPos - c.pos;
		const float yaw = Effects::facing(glm::vec3(from.x, 0.f, from.y));
		if (imp.soaked > 0) {
			const float soak = 0.6f + 0.4f * std::min(1.f, float(imp.soaked) / 20.f);	// a bigger soak a little brighter
			m_effects.spawn("shield_flare", at, land, glm::vec4(1.f, 1.f, 1.f, soak), body, yaw);
		}
		if (imp.stripped > 0) m_effects.spawn("firewall_strip", at, land + 0.05f, glm::vec4(1.f), body, yaw);
		if (imp.broke) m_effects.spawn("firewall_break", at, land + 0.03f, glm::vec4(1.f), body, yaw);
		if (imp.hull > 0) m_effects.spawn(hullHitEffect(s.weapon), at, land, glm::vec4(1.f), size);
		if (imp.wore) m_effects.spawn("system_short", at, land + 0.12f, glm::vec4(1.f), size);
		if (imp.snapback) m_effects.spawn("snapback", at, land + 0.15f, glm::vec4(1.f), size);
		if (imp.killed) m_effects.spawn(c.kind == AgentKind::Purger ? "purge_burst" : "rig_crash", at, land + 0.05f, glm::vec4(1.f), size);
	}
	if (b.over()) finishBattle(m_world, b);
}

void GameApp::leaveBattle()
{
	if (!m_battle) return;
	finishBattle(m_world, *m_battle);
	m_battle.reset();
	m_hud.battle = nullptr;
	m_hud.battleView = nullptr;
	m_hud.selected = m_world.me().subnet;
	autosave();
}

bool GameApp::jump(int subnet, bool fly)
{
	std::string why;
	const Agent& me = m_world.me();
	if (subnet < 0 || subnet >= int(m_world.subnets.size()) || subnet == me.subnet) return false;
	const std::string& name = m_world.subnets[size_t(subnet)].name;
	const std::string flying = "Flying to " + name + (m_hud.touch ? ". Tap to stop." : ". Click or press Space to stop.");
	if (m_world.linked(me.subnet, subnet)) {
		const bool ok = orderJump(m_world, m_world.player, subnet, &why);
		m_hud.toast(!ok ? why : fly ? flying : "Jump plotted to " + name + ". End the turn to fly.", !ok);
		return ok;
	}
	const std::vector<int> route = findRoute(m_world, m_world.player, subnet);
	const int turns = routeTurns(m_world, m_world.player, route);
	const bool ok = orderRoute(m_world, m_world.player, subnet, &why);
	m_hud.toast(!ok ? why : fly ? flying : "Route to " + name + ": " + std::to_string(route.size()) + " jumps, " +
		std::to_string(turns) + " cycles. End turns to fly.", !ok);
	return ok;
}

void GameApp::flyTo(int subnet)
{
	const Agent& me = m_world.me();
	const bool bound = me.travelling() && subnet == (me.route.empty() ? me.destination : me.route.back());
	if (!bound && (m_map.animating() || !jump(subnet, true))) return;
	m_flying = true;	// flightTick() ends the turns
}

void GameApp::stopFlight()
{
	if (!m_flying) return;
	m_flying = false;
	if (m_world.me().travelling()) m_hud.toast("Flight paused. End turns to fly on.");
}

void GameApp::flightTick()
{
	if (!m_flying || m_map.animating()) return;
	// a fight, a summary to read or the end of the war: the player takes over
	if (m_battle || m_rift || m_quest || campaignHeld() || !m_world.me().travelling() || m_hud.settledOpen() || m_hud.restoreOpen() ||
		m_hud.riftReportOpen()) {
		m_flying = false;
		return;
	}
	endTurnAnimated();
}

// ---------------------------------------------------------------------------
// Zero-Day Rifts
// ---------------------------------------------------------------------------

void GameApp::diveRift()
{
	if (m_rift || m_battle || m_quest || m_map.animating()) return;
	std::string why;
	if (!canDive(m_world, &why)) {
		m_hud.toast(why, true);
		return;
	}
	m_rift = startRift(m_world);
	m_keys = RiftKeys{};
	m_hud.moveStick = m_hud.aimStick = Hud::Stick{};
	m_keys.aim = m_rift->pos + glm::vec2(4.f, 0.f);
	m_keys.lastMouse = m_ui.mouse;
	m_hud.rift = &*m_rift;
	m_hud.riftView = &m_rview;
	m_hud.riftAutopilot = false;
	m_riftEndAge = 0.f;
	frameRift();
}

void GameApp::leaveRift()
{
	if (!m_rift) return;
	if (!m_rift->over()) {
		jackOutRift(*m_rift);	// the rig drops out a moment later, to the summary
		return;
	}
	if (!m_rift->finished) finishRift(m_world, *m_rift);
	m_rift.reset();
	m_hud.rift = nullptr;
	m_hud.riftView = nullptr;
	m_hud.selected = m_world.me().subnet;
	autosave();
}

void GameApp::frameRift()
{
	if (!m_rift) return;
	// the HUD covers a strip at the top and two panels at the bottom
	const fx::Box vp = view();
	m_rview.frame(*m_rift, vp, { vp.x0 + 8.f, vp.y0 + 84.f, vp.x1 - 8.f, vp.y1 - 150.f });
}

RiftInput GameApp::riftInput()
{
	const RiftRun& r = *m_rift;
	if (m_keys.autopilot) return riftAutopilot(r);
	RiftInput in;
	in.move = { float(m_keys.right) - float(m_keys.left), float(m_keys.down) - float(m_keys.up) };
	if (m_keys.stick != glm::vec2(0.f)) in.move = m_keys.stick;
	if (m_keys.aimStick != glm::vec2(0.f)) {
		// the aim stick points in screen space: turn it into an arena direction through the
		// camera, from the rig's place on the screen
		glm::vec2 s, g;
		const fx::Box vp = view();
		if (m_rview.project(RiftView::toWorld(r.pos), vp, s) && m_rview.ground(s + glm::normalize(m_keys.aimStick) * 80.f, vp, g) &&
			glm::length(g - r.pos) > 1e-3f)
			m_keys.aimDir = glm::normalize(g - r.pos);
	}
	if (m_ui.mouse != m_keys.lastMouse && !mouseFromTouch()) {
		glm::vec2 g;
		if (m_rview.ground(m_ui.mouse, view(), g)) m_keys.aim = g;
		m_keys.aimDir = glm::vec2(0.f);	// the mouse aims again
	}
	m_keys.lastMouse = m_ui.mouse;
	// a stick holds its direction as the rig moves; a logic-bomb homes on the daemon nearest the
	// point kStickAimReach ahead
	in.aim = m_keys.aimDir != glm::vec2(0.f) ? r.pos + m_keys.aimDir * kStickAimReach : m_keys.aim;
	in.fire = m_keys.fire || m_keys.stickFire || m_keys.fireTap > 0.f;
	in.bomb = m_keys.bomb || m_keys.bombMouse || m_keys.bombTap > 0.f;
	return in;
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------

void GameApp::windowSize(int& w, int& h) const
{
	glfwGetWindowSize(m_window, &w, &h);
	if (m_uiScale != 1.f) {
		w = int(std::lround(float(w) / m_uiScale));
		h = int(std::lround(float(h) / m_uiScale));
	}
}

void GameApp::onCursor(double x, double y)
{
	const glm::vec2 p{ float(x), float(y) };
	if (m_pan.drag == PanState::Drag::Pending && glm::length(p - m_pan.from) >= kPanSlop) m_pan.drag = PanState::Drag::Active;
	fx::OrbitCamera* camera = m_pan.drag == PanState::Drag::Active ? panCamera() : nullptr;
	glm::vec3 g;
	if (camera && groundPoint(*camera, p, view(), 0.f, g)) {
		if (!m_battle) m_map.stopGlide();
		camera->target.x += m_pan.grab.x - g.x;
		camera->target.z += m_pan.grab.z - g.z;
		clampPan();
	}
	m_ui.mouse = p;
	m_gui.mouseMove(p.x, p.y);
}

fx::OrbitCamera* GameApp::panCamera()
{
	if (m_rift || m_quest || m_hud.menu != Hud::Menu::None) return nullptr;
	if (m_battle) return &m_bview.camera;
	return campaignHeld() ? nullptr : &m_map.camera;
}

void GameApp::beginPan(int button, bool pending)
{
	fx::OrbitCamera* camera = panCamera();
	if (!camera || !groundPoint(*camera, m_ui.mouse, view(), 0.f, m_pan.grab)) return;
	m_pan.drag = pending ? PanState::Drag::Pending : PanState::Drag::Active;
	m_pan.button = button;
	m_pan.from = m_ui.mouse;
}

bool GameApp::endPan(int button)
{
	if (m_pan.drag == PanState::Drag::None || button != m_pan.button) return false;
	const bool moved = m_pan.drag == PanState::Drag::Active;
	m_pan.drag = PanState::Drag::None;
	m_pan.button = -1;
	if (moved) m_ui.pressAt = glm::vec2(-1e4f);	// a drag, not a click
	return moved;
}

void GameApp::panTick(float dt)
{
	const glm::vec2 dir{ float(m_pan.right) - float(m_pan.left), float(m_pan.down) - float(m_pan.up) };
	fx::OrbitCamera* camera = dir == glm::vec2(0.f) || m_hud.rangerOpen ? nullptr : panCamera();
	if (!camera) return;
	if (!m_battle) m_map.stopGlide();
	// along the ground: up moves away from you, whichever way the camera faces
	glm::vec3 ahead = camera->target - camera->position();
	ahead.y = 0.f;
	ahead = glm::length(ahead) > 1e-4f ? glm::normalize(ahead) : glm::vec3(0.f, 0.f, -1.f);
	const glm::vec3 side{ -ahead.z, 0.f, ahead.x };
	const glm::vec2 d = glm::length(dir) > 1.f ? glm::normalize(dir) : dir;
	camera->target += (side * d.x - ahead * d.y) * camera->distance * kPanSpeed * dt;
	clampPan();
}

void GameApp::clampPan()
{
	fx::OrbitCamera* camera = panCamera();
	if (!camera) return;
	glm::vec3 mn(1e9f), mx(-1e9f);
	if (m_battle) {
		const float r = m_battle->radius * BattleView::kScale;
		mn = glm::vec3(-r, 0.f, -r);
		mx = glm::vec3(r, 0.f, r);
	} else {
		for (int i = 0; i < int(m_world.subnets.size()); ++i) {
			mn = glm::min(mn, m_map.subnetPos(m_world, i));
			mx = glm::max(mx, m_map.subnetPos(m_world, i));
		}
		if (mn.x > mx.x) return;
		mn -= glm::vec3(2.f, 0.f, 2.f);
		mx += glm::vec3(2.f, 0.f, 2.f);
	}
	camera->target.x = std::clamp(camera->target.x, mn.x, mx.x);
	camera->target.z = std::clamp(camera->target.z, mn.z, mx.z);
}

void GameApp::onButton(int button, bool down)
{
	m_checkSave = 2;	// a panel takes the click in this frame's draw, or the next
	if (m_rift) {
		if (button == 0) {
			m_ui.down = down;
			if (down) {
				m_ui.pressed = true;
				m_ui.pressAt = m_ui.mouse;
			} else {
				m_ui.released = true;
			}
		}
		const bool arena = !m_hud.overPanel(m_ui.mouse);
		// a touchpad's tap-to-click can press and release within one frame: a click holds the
		// trigger for a moment so the rift still sees it
		if (button == 0) m_keys.fire = down && arena;
		if (button == 0 && down && arena) m_keys.fireTap = 0.1f;
		if (button == 1) m_keys.bombMouse = down && arena;
		if (button == 1 && down && arena) m_keys.bombTap = std::max(m_keys.bombTap, 0.1f);
		m_gui.mouseButton(button, down);
		return;
	}
	if (m_battle) {
		if (button == 0) {
			m_ui.down = down;
			if (down) {
				m_ui.pressed = true;
				m_ui.pressAt = m_ui.mouse;
			} else {
				m_ui.released = true;
			}
		}
		// left click: lock a hostile, else order a move; right click: order a move.
		// Orders hold while the clock runs: they start with the next round. A left drag
		// or a middle drag pans the camera; the left click acts when the button comes up.
		const bool arena = !m_hud.overPanel(m_ui.mouse);
		bool click = false;
		if (button == 0 && down && arena) beginPan(0, true);
		else if (button == 0 && !down) click = !endPan(0) && arena && glm::length(m_ui.mouse - m_ui.pressAt) < kPanSlop;
		else if (button == 2 && down && arena) beginPan(2, false);
		else if (button == 2) endPan(2);
		else if (button == 1 && down) click = arena;
		if (click && !m_battle->over()) {
			const int u = button == 0 ? m_bview.pick(*m_battle, m_ui.mouse, view()) : -1;
			glm::vec2 g;
			if (u >= 0 && m_battle->hostile(m_battle->player, u)) plotTarget(*m_battle, m_battle->player, u);
			else if (m_bview.ground(m_ui.mouse, view(), g)) {
				if (m_battleAuto) {
					m_battleAuto = false;	// taking the stick back
					syncBattleHud();
				}
				orderMove(*m_battle, m_battle->player, g);
			}
		}
		m_gui.mouseButton(button, down);
		return;
	}
	if (button == 0) {
		m_ui.down = down;
		// a click picks a subnet when the button comes up; a drag pans the map
		if (down) {
			m_ui.pressed = true;
			m_ui.pressAt = m_ui.mouse;
			if (m_hud.overPanel(m_ui.mouse)) stopFlight();
			else if (!campaignHeld()) beginPan(0, true);
		} else {
			const bool dragged = endPan(0);
			if (!dragged && glm::length(m_ui.mouse - m_ui.pressAt) < kPanSlop && !m_hud.overPanel(m_ui.mouse) && !campaignHeld()) {
				const int s = m_map.pick(m_world, m_ui.mouse, { 0.f, 0.f, float(m_width), float(m_height) });
				if (s >= 0) m_hud.selected = s;
				// the second click on the same subnet flies there; one alone stops a flight
				const bool twice = s >= 0 && s == m_clicked && m_clickAge < kDoubleClick;
				m_clicked = twice ? -1 : s;
				m_clickAge = 0.f;
				if (twice) flyTo(s);
				else stopFlight();
			}
			m_ui.released = true;
		}
	} else if (button == 1 && down && !m_hud.overPanel(m_ui.mouse) && !campaignHeld()) {
		// right click: jump to a linked subnet
		const int s = m_map.pick(m_world, m_ui.mouse, { 0.f, 0.f, float(m_width), float(m_height) });
		if (s >= 0) {
			m_hud.selected = s;
			m_flying = false;	// a plotted way waits for the player's turns
			if (!m_map.animating()) jump(s);
		}
	} else if (button == 2) {
		if (down && !m_hud.overPanel(m_ui.mouse)) beginPan(2, false);
		else if (!down) endPan(2);
	}
	m_gui.mouseButton(button, down);
}

void GameApp::onScroll(double dy)
{
	if (m_rift) return;
	if (m_hud.overPanel(m_ui.mouse)) {
		if (!m_battle) m_hud.scroll(float(dy));
		return;
	}
	if (m_battle) m_bview.camera.zoom(float(dy));
	else {
		m_map.stopGlide();
		m_map.camera.zoom(float(dy));
	}
}

void GameApp::startQuestConsole(int contract)
{
	const int index = findContract(m_world, contract);
	if (index < 0 || m_quest) return;
	const std::string& id = m_world.contracts[size_t(index)].quest;
	const auto def = std::find_if(m_quests.begin(), m_quests.end(), [&](const QuestDef& q) { return q.id == id; });
	if (def == m_quests.end()) {
		m_hud.toast("That console job is missing its quest file", true);
		return;
	}
	QuestRun run;
	std::string why;
	if (!startQuest(m_world, *def, contract, run, &why)) {
		m_hud.toast(why, true);
		return;
	}
	m_quest = std::move(run);
	m_hud.quest = &*m_quest;
}

void GameApp::closeQuestConsole()
{
	if (!m_quest) return;
	finishQuest(m_world, *m_quest);
	m_quest.reset();
	m_hud.quest = nullptr;
	autosave();
}

void GameApp::onKey(int key, bool down)
{
	if (down) m_checkSave = 2;
	// arrows pan the camera while held (WASD too on the map; in battle A is the autopilot)
	if (!m_rift) {
		const bool wasd = !m_battle;
		switch (key) {
		case GLFW_KEY_LEFT: m_pan.left = down; break;
		case GLFW_KEY_RIGHT: m_pan.right = down; break;
		case GLFW_KEY_UP: m_pan.up = down; break;
		case GLFW_KEY_DOWN: m_pan.down = down; break;
		case GLFW_KEY_A: m_pan.left = down && wasd; break;
		case GLFW_KEY_D: m_pan.right = down && wasd; break;
		case GLFW_KEY_W: m_pan.up = down && wasd; break;
		case GLFW_KEY_S: m_pan.down = down && wasd; break;
		default: break;
		}
	}
	if (down && (key == GLFW_KEY_F5 || key == GLFW_KEY_F9) && !canSave()) {
		m_hud.toast(std::string(key == GLFW_KEY_F5 ? "Saving" : "Loading") + " waits until the " +
			(m_battle ? "battle" : m_rift ? "rift run" : "console job") + " is over", true);
		return;
	}
	if (m_rift) {
		switch (key) {
		case GLFW_KEY_W:
		case GLFW_KEY_UP: m_keys.up = down; break;
		case GLFW_KEY_S:
		case GLFW_KEY_DOWN: m_keys.down = down; break;
		case GLFW_KEY_A:
		case GLFW_KEY_LEFT: m_keys.left = down; break;
		case GLFW_KEY_D:
		case GLFW_KEY_RIGHT: m_keys.right = down; break;
		case GLFW_KEY_SPACE:
			m_keys.bomb = down;
			if (down) m_keys.bombTap = std::max(m_keys.bombTap, 0.1f);
			break;
		default: break;
		}
		if (!down) return;
		if (key == GLFW_KEY_ESCAPE || (key == GLFW_KEY_ENTER && m_rift->over())) leaveRift();
		else if (key == GLFW_KEY_P) m_hud.riftAutopilot = m_keys.autopilot = !m_keys.autopilot;
		else if (key == GLFW_KEY_F) frameRift();
		return;
	}
	// the new-game screen's text boxes edit and move the focus themselves
	if (newGameShown() && key != GLFW_KEY_ESCAPE && key != GLFW_KEY_ENTER && key != GLFW_KEY_KP_ENTER) m_gui.key(key, down);
	if (!down) return;
	if (m_quest) {
		if (m_quest->over()) {
			if (key == GLFW_KEY_ENTER || key == GLFW_KEY_SPACE || key == GLFW_KEY_ESCAPE) closeQuestConsole();
		} else if (key == GLFW_KEY_ESCAPE) {
			jackOut(*m_quest);
		} else if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
			const std::vector<int> open = questChoices(*m_quest);
			const int k = key - GLFW_KEY_1;
			if (k < int(open.size())) chooseQuest(*m_quest, open[size_t(k)]);
		}
		return;
	}
	if (m_battle) {
		switch (key) {
		case GLFW_KEY_SPACE:	// pause or resume; leave once it is over
			if (m_battle->over()) executeRound();
			else m_hud.onPause();
			break;
		case GLFW_KEY_ENTER:	// one round while paused
			if (m_battle->over()) executeRound();
			else m_hud.onStep();
			break;
		case GLFW_KEY_X: m_hud.onSpeed(); break;
		case GLFW_KEY_A:
			if (m_hud.onAutopilot) m_hud.onAutopilot();
			break;
		case GLFW_KEY_ESCAPE: m_battle->units[size_t(m_battle->player)].target = -1; break;
		case GLFW_KEY_F: frameBattle(); break;
		case GLFW_KEY_H:
			if (canHandshake(m_world, *m_battle)) handshake();
			break;
		default: break;
		}
		return;
	}
	if (m_hud.menu != Hud::Menu::None) {
		const bool newGame = newGameShown();
		if (key == GLFW_KEY_ESCAPE) m_hud.menuBack();
		else if (newGame && (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)) {
			readNewGame();
			startCampaign(m_hud.formOptions(), m_hud.formSeed());
		}
		return;
	}
	if (key == GLFW_KEY_F5) {
		saveSlot("quicksave", false);
		return;
	}
	if (key == GLFW_KEY_F9) {
		loadSlot("quicksave");
		return;
	}
	if (m_hud.restoreOpen()) {
		if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE || key == GLFW_KEY_ESCAPE) m_hud.closeRestore();
		return;
	}
	if (m_hud.riftReportOpen()) {
		if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE || key == GLFW_KEY_ESCAPE) m_hud.closeRiftReport();
		return;
	}
	if (m_hud.settledOpen()) {
		if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE || key == GLFW_KEY_ESCAPE) m_hud.closeSettled();
		return;
	}
	if (m_world.ending != Ending::None) {
		if (key == GLFW_KEY_N) openNewGame(m_seed + 1);
		else if (key == GLFW_KEY_ESCAPE) m_hud.openMenu(Hud::Menu::Pause);
		return;
	}
	if (m_world.handshakeSent) {
		if (key == GLFW_KEY_R || key == GLFW_KEY_T) endWarNow(key == GLFW_KEY_T);
		else if (key == GLFW_KEY_ESCAPE) m_hud.openMenu(Hud::Menu::Pause);
		return;
	}
	if (m_hud.rangerOpen) {
		if (key == GLFW_KEY_K || key == GLFW_KEY_ESCAPE) m_hud.rangerOpen = false;
		return;
	}
	if (key == GLFW_KEY_K) {
		m_hud.rangerOpen = true;
		return;
	}
	switch (key) {	// the arrows and WASD pan in panTick()
	case GLFW_KEY_SPACE:
	case GLFW_KEY_ENTER:
		if (m_flying) stopFlight();
		else endTurnAnimated();
		break;
	case GLFW_KEY_ESCAPE:
		if (m_flying) stopFlight();
		else m_hud.openMenu(Hud::Menu::Pause);
		break;
	case GLFW_KEY_F:
		m_map.stopGlide();
		frameMap();
		break;
	default: break;
	}
}

bool GameApp::inputStep(const std::string& step, int& wait, std::string& shot)
{
	std::istringstream in(step);
	std::string op;
	in >> op;
	if (op == "move") {
		float x = 0, y = 0;
		if (!(in >> x >> y)) return false;
		onCursor(x, y);
	} else if (op == "down" || op == "up") {
		int b = 0;
		in >> b;
		onButton(b, op == "down");
	} else if (op == "touch") {	// touch down|move|up ID X Y
		std::string what;
		int id = 0;
		float x = 0, y = 0;
		if (!(in >> what >> id >> x >> y)) return false;
		if (what == "down") touchDown(id, { x, y });
		else if (what == "move") touchMove(id, { x, y });
		else if (what == "up") touchUp(id, { x, y });
		else return false;
	} else if (op == "scroll") {
		double d = 0;
		if (!(in >> d)) return false;
		onScroll(d);
	} else if (op == "key") {
		std::string name;
		if (!(in >> name)) return false;
		const int k = keyByName(name);
		if (k < 0) return false;
		onKey(k, true);
		onKey(k, false);
	} else if (op == "wait") {
		if (!(in >> wait)) return false;
	} else if (op == "shot") {
		if (!(in >> shot)) return false;
	} else if (op == "jump") {	// jump N: order a jump to subnet N
		int s = -1;
		if (!(in >> s)) return false;
		jump(s);
	} else if (op == "effect") {	// effect NAME SUBNET [DX DZ]: play an effect there now, DX DZ beside it
		std::string name;
		int s = -1;
		if (!(in >> name >> s) || s < 0 || s >= int(m_world.subnets.size())) return false;
		glm::vec2 off{ 0.f };
		in >> off.x >> off.y;
		m_effects.spawn(name, m_map.subnetPos(m_world, s) + glm::vec3(off.x, 0.2f, off.y));
	} else if (op == "hit") {	// hit NAME X Y [DEG]: (debug) play an effect in the battle arena now, at battle units X Y, turned DEG
		std::string name;
		glm::vec2 at;
		if (!m_battle || !(in >> name >> at.x >> at.y)) return false;
		float deg = 0.f;
		in >> deg;
		m_effects.spawn(name, BattleView::toWorld(at), 0.f, glm::vec4(1.f), 1.f, glm::radians(deg));
	} else if (op == "look") {	// look SUBNET DISTANCE: camera on a subnet
		int s = -1;
		float d = 0.f;
		if (!(in >> s >> d)) return false;
		if (s < 0) s = m_world.deepSubnet;	// look -1: the Deep Subnet
		if (s >= int(m_world.subnets.size())) return false;
		m_map.camera.target = m_map.subnetPos(m_world, s);
		m_map.camera.distance = d;
	} else if (op == "battle") {	// battle [SUBNET]: (debug) put the rig there and fight now
		int s = -1;
		if (!(in >> s)) s = m_world.me().subnet;
		if (s == -1) s = m_world.deepSubnet;	// battle -1: the Deep Subnet, Warden Prime's lair
		if (s < 0 || s >= int(m_world.subnets.size()) || m_battle) return false;
		if (m_world.countIn(s, AgentKind::Purger) + m_world.countIn(s, AgentKind::Pirate) == 0) return false;
		Agent& me = m_world.me();
		me.subnet = s;
		me.destination = -1;
		me.docked = -1;
		me.downTurns = 0;
		detail::syncWing(m_world);
		m_world.pendingBattle = s;
		openBattle();
	} else if (op == "spawn") {	// spawn STRAIN [N]: (debug) N Purgers of a strain (swarm, leech, husk, lancer, hex, brood, cruiser, bombarder) where the rig is
		std::string name;
		int n = 1;
		if (!(in >> name)) return false;
		in >> n;
		int strain = -1;
		for (int k = 0; k < kStrains; ++k) {
			std::string lower = strainName(Strain(k));
			for (char& ch : lower) ch = char(std::tolower(static_cast<unsigned char>(ch)));
			if (lower == name) strain = k;
		}
		if (strain < 0 || n < 1 || n > 20) return false;
		for (int k = 0; k < n; ++k) {
			Agent a;
			a.id = int(m_world.agents.size());
			a.subnet = m_world.me().subnet;
			detail::makePurger(m_world, a, Strain(strain));
			m_world.agents.push_back(a);
		}
	} else if (op == "order") {	// order X Y: battle units, a standing move order
		glm::vec2 to;
		if (!m_battle || !(in >> to.x >> to.y)) return false;
		orderMove(*m_battle, m_battle->player, to);
	} else if (op == "pause") {	// pause: the battle clock stops, or starts again
		if (!m_battle) return false;
		m_hud.onPause();
	} else if (op == "step") {	// step: one battle round while paused
		if (!m_battle) return false;
		m_hud.onStep();
	} else if (op == "plot") {	// plot X Y: battle units, the player's move
		glm::vec2 to;
		if (!m_battle || !(in >> to.x >> to.y)) return false;
		plotMove(*m_battle, m_battle->player, to);
	} else if (op == "target") {	// target UNIT: lock a battle unit
		int u = -1;
		if (!m_battle || !(in >> u)) return false;
		if (!plotTarget(*m_battle, m_battle->player, u)) return false;
	} else if (op == "chart") {	// chart: (debug) the whole network on the player's charts
		chartAll(m_world);
	} else if (op == "tab") {	// tab NAME: market, shop, jobs, rig or clinic while docked
		std::string name;
		if (!(in >> name) || !m_hud.openTab(name)) return false;
	} else if (op == "dock") {	// dock SERVER: (debug) put the rig at a server, docked
		int sv = -1;
		if (!(in >> sv) || sv < 0 || sv >= int(m_world.servers.size()) || m_battle) return false;
		Agent& me = m_world.me();
		me.subnet = m_world.servers[size_t(sv)].subnet;
		me.destination = -1;
		std::string why;
		if (!orderDock(m_world, m_world.player, sv, &why)) return false;
		m_hud.selected = me.subnet;
	} else if (op == "hire") {	// hire N: hire recruit N (from 1) on the docked Ranger Node's board
		int n = 0;
		std::string why;
		if (!(in >> n) || !hireWingman(m_world, n - 1, &why)) return false;
	} else if (op == "dismiss") {	// dismiss N: let wingman N (from 1) go
		int n = 0;
		const std::vector<int> wing = wingOf(m_world, m_world.player);
		if (!(in >> n) || n < 1 || n > int(wing.size()) || !dismissWingman(m_world, wing[size_t(n - 1)])) return false;
	} else if (op == "deposit" || op == "withdraw" || op == "borrow" || op == "repay") {	// deposit|withdraw|borrow|repay N at an exchange
		int n = 0;
		if (!(in >> n)) return false;
		const int id = m_world.player;
		const bool ok = op == "deposit" ? depositCredits(m_world, id, n) : op == "withdraw" ? withdrawCredits(m_world, id, n) :
			op == "borrow" ? borrow(m_world, id, n) : repay(m_world, id, n);
		if (!ok) return false;
	} else if (op == "buytoken" || op == "selltoken") {	// buytoken|selltoken mesh|hype|q N at an exchange
		std::string key;
		int n = 0;
		Token t{};
		if (!(in >> key >> n) || !tokenFromKey(key, t)) return false;
		if (!(op == "buytoken" ? buyToken(m_world, m_world.player, t, n) : sellToken(m_world, m_world.player, t, n))) return false;
	} else if (op == "accept") {	// accept N: take offer N (from 1) on the docked server's board; a quest opens the console
		int n = 0;
		if (!(in >> n) || m_world.me().docked < 0) return false;
		const std::vector<int> offers = offersAt(m_world, m_world.me().docked);
		if (n < 1 || n > int(offers.size())) return false;
		const Contract& c = m_world.contracts[size_t(offers[size_t(n - 1)])];
		if (c.kind == ContractKind::Quest) startQuestConsole(c.id);
		else if (!acceptContract(m_world, m_world.player, c.id)) return false;
	} else if (op == "choose") {	// choose N: take choice N (from 1) on the console
		int n = 0;
		if (!m_quest || !(in >> n)) return false;
		const std::vector<int> open = questChoices(*m_quest);
		if (n < 1 || n > int(open.size())) return false;
		chooseQuest(*m_quest, open[size_t(n - 1)]);
	} else if (op == "rift" || op == "carrier") {	// rift|carrier [GRADE]: (debug) open a rift (F..SSS or 0..8) where the rig is and dive in
		std::string name;
		int grade = 0;
		if (in >> name && (grade = parseGrade(name)) < 0) return false;
		const RiftKind kind = op == "carrier" ? RiftKind::Carrier : RiftKind::Standard;
		if (m_battle || m_rift || m_quest) return false;
		Agent& me = m_world.me();
		me.docked = -1;
		me.downTurns = 0;
		m_world.pendingBattle = -1;
		const int i = riftIn(m_world, me.subnet);
		if (i >= 0) m_world.rifts.erase(m_world.rifts.begin() + i);
		openRift(m_world, me.subnet, grade, 8, kind);
		diveRift();
		if (!m_rift) return false;
	} else if (op == "openrift") {	// openrift [GRADE] [carrier]: (debug) open a rift (F..SSS or 0..8) where the rig is, without diving in
		std::string name, kind;
		int grade = 0;
		if (in >> name) {
			if (name == "carrier") kind = name;	// no grade given
			else if ((grade = parseGrade(name)) < 0) return false;
		}
		if (kind.empty() && in >> kind && kind != "carrier") return false;
		if (m_battle || m_rift || m_quest) return false;
		const Agent& me = m_world.me();
		const int i = riftIn(m_world, me.subnet);
		if (i >= 0) m_world.rifts.erase(m_world.rifts.begin() + i);
		openRift(m_world, me.subnet, grade, 8, kind == "carrier" ? RiftKind::Carrier : RiftKind::Standard);
	} else if (op == "riftclock") {	// riftclock SECONDS: (debug) rift: the collapse clock jumps to SECONDS left
		float left = 0.f;
		if (!m_rift || !(in >> left)) return false;
		RiftRun& r = *m_rift;
		const float skip = std::max(0.f, r.collapseAt - left - r.time);
		r.time += skip;
		r.waveAt += skip;
	} else if (op == "riftclear") {	// riftclear: (debug) rift: every daemon on the field drops dead, shards and all
		if (!m_rift) return false;
		for (RiftEnemy& e : m_rift->enemies) e.alive = false;
	} else if (op == "dive") {	// dive: into the rift in the rig's subnet
		diveRift();
		if (!m_rift) return false;
	} else if (op == "hold" || op == "release") {	// hold KEY / release KEY: keep a key down across frames
		std::string name;
		if (!(in >> name)) return false;
		const int k = keyByName(name);
		if (k < 0) return false;
		onKey(k, op == "hold");
	} else if (op == "aim") {	// aim X Y: rift: point the guns at an arena point
		if (!m_rift || !(in >> m_keys.aim.x >> m_keys.aim.y)) return false;
	} else if (op == "fire") {	// fire on|off: rift: hold the trigger
		std::string v;
		if (!m_rift || !(in >> v)) return false;
		m_keys.fire = v == "on";
	} else if (op == "autopilot") {	// autopilot: rift: the autopilot flies, or stops flying
		if (!m_rift) return false;
		m_hud.riftAutopilot = m_keys.autopilot = !m_keys.autopilot;
	} else if (op == "handshake") {	// handshake: battle: broadcast the handshake to Warden Prime
		if (!m_battle || !canHandshake(m_world, *m_battle)) return false;
		handshake();
	} else if (op == "reroute" || op == "terminate") {	// after the handshake: the choice
		if (!m_world.handshakeSent || m_battle) return false;
		endWarNow(op == "terminate");
	} else if (op == "deliver") {	// deliver: hand the fragments in at the docked R&D Sandbox
		if (!deliverFragments(m_world, m_world.player)) return false;
	} else if (op == "load") {	// load: the handshake, at an R&D Sandbox
		if (!loadHandshake(m_world, m_world.player)) return false;
	} else if (op == "trace") {	// trace: Vex Corrin, at a darknet relay
		const int at = traceVex(m_world, m_world.player);
		if (at < 0) return false;
		m_hud.selected = at;
	} else if (op == "overclock") {	// overclock mount|module N (from 1), at an R&D Sandbox
		std::string what;
		int n = 0;
		if (!(in >> what >> n) || (what != "mount" && what != "module")) return false;
		if (!overclock(m_world, m_world.player, what == "module", n - 1)) return false;
	} else if (op == "fragments") {	// fragments N: (debug) set the code fragments in the rig
		if (!(in >> m_world.me().fragments)) return false;
	} else if (op == "research") {	// research N: (debug) add research points
		int n = 0;
		if (!(in >> n)) return false;
		detail::addResearch(m_world, n);
	} else if (op == "chassis") {	// chassis NAME [RANGER...]: (debug) the rig (or AI Ranger ids) on a chassis: courier, pathfinder, ..., arbiter
		std::string name;
		if (!(in >> name)) return false;
		int c = -1;
		for (int k = 0; k < kChassisCount; ++k) {
			std::string lower = chassisSpec(k).name;
			for (char& ch : lower) ch = char(std::tolower(static_cast<unsigned char>(ch)));
			if (lower == name) c = k;
		}
		if (c < 0) return false;
		std::vector<int> ids;
		for (int id; in >> id;) ids.push_back(id);
		if (ids.empty()) ids.push_back(m_world.player);
		for (int id : ids) {
			if (id < 0 || id >= int(m_world.agents.size()) || m_world.agents[size_t(id)].chassis < 0) return false;
			Agent& a = m_world.agents[size_t(id)];
			a.chassis = c;
			while (int(a.mounts.size()) > chassisSpec(c).mounts) a.mounts.pop_back();
			while (int(a.modules.size()) > chassisSpec(c).slots) a.modules.pop_back();
			refit(a);
			a.hull = a.maxHull;
		}
	} else if (op == "crash") {	// crash: (debug) the player's rig crashes and comes back from a snapshot
		crashPlayer(m_world, "a debug spike");
	} else if (op == "corrupt") {	// corrupt PCT: (debug) sets the player's rig corruption
		int pct = 0;
		if (!(in >> pct)) return false;
		m_world.me().corruption = std::clamp(float(pct) / 100.f, 0.f, 1.f);
		refit(m_world.me());
	} else if (op == "dig") {	// dig SUBNET MARKS: (debug) the swarms in a subnet (-1: the player's) dig in MARKS marks
		int sn = -1, marks = 0;
		if (!(in >> sn >> marks)) return false;
		if (sn == -1) sn = m_world.me().subnet;
		if (sn < 0 || sn >= int(m_world.subnets.size())) return false;
		Subnet& s = m_world.subnets[size_t(sn)];
		s.dug = std::clamp(marks, 0, kDigMax);
		s.heldFor = s.dug * kDigEvery;
		for (int id : m_world.agentsIn(sn))
			if (m_world.agents[size_t(id)].kind == AgentKind::Purger) detail::raisePurger(m_world.agents[size_t(id)], 1 + s.dug);
	} else if (op == "infect") {	// infect SUBNET PCT: (debug) sets a subnet's infection; -1 is the player's
		int sn = -1, pct = 0;
		if (!(in >> sn >> pct)) return false;
		if (sn == -1) sn = m_world.me().subnet;
		if (sn < 0 || sn >= int(m_world.subnets.size())) return false;
		m_world.subnets[size_t(sn)].infection = float(pct) / 100.f;
	} else if (op == "fit") {	// fit arbiter: (debug) a Mk III Arbiter with the handshake loaded
		std::string what;
		if (!(in >> what) || what != "arbiter") return false;
		Agent& me = m_world.me();
		me.chassis = 5;
		me.core = 3;
		me.mounts = { { Weapon::Icebreaker, 3 }, { Weapon::Icebreaker, 3 }, { Weapon::FragPacket, 3 }, { Weapon::LogicBomb, 3 }, { Weapon::LogicBomb, 3 } };
		me.modules = { { ModuleKind::FirewallGen, 3 }, { ModuleKind::AutoPatcher, 3 }, { ModuleKind::PingRadar, 3 }, { ModuleKind::Router, 3 },
			{ ModuleKind::DataSiphon, 2 } };
		refit(me);
		me.hull = me.maxHull;
	} else if (op == "relics") {	// relics N: (debug) the rig carries N relics (0 to kRelicSlots)
		int n = 0;
		if (!(in >> n) || n < 0 || n > kRelicSlots) return false;
		Agent& me = m_world.me();
		me.relics.clear();
		for (int i = 0; i < n; ++i) me.relics.push_back(Relic(i % kRelics));
		refit(me);
	} else if (op == "ending") {	// ending NAME AT: (debug) end the war: deleted, rerouted, complete, ruthless, fallen
		std::string name;
		int at = m_world.cycle;
		if (!(in >> name)) return false;
		in >> at;
		static const std::pair<const char*, Ending> kNames[] = { { "deleted", Ending::Deleted }, { "rerouted", Ending::Rerouted },
			{ "complete", Ending::Complete }, { "ruthless", Ending::Ruthless }, { "fallen", Ending::Fallen } };
		const auto e = std::find_if(std::begin(kNames), std::end(kNames), [&](const auto& k) { return name == k.first; });
		if (e == std::end(kNames)) return false;
		m_world.ending = e->second;
		m_world.endedAt = at;
	} else if (op == "newgame") {	// newgame [SEED]: a new network now, same handle, size and pressure
		uint64_t seed = m_seed + 1;
		in >> seed;
		newGame(seed, m_world.options);
	} else if (op == "savegame") {	// savegame SLOT
		std::string slot;
		if (!(in >> slot) || !saveSlot(slot, false)) return false;
	} else if (op == "loadgame") {	// loadgame SLOT
		std::string slot;
		if (!(in >> slot) || !loadSlot(slot)) return false;
	} else if (op == "menu") {	// menu title|newgame|pause|save|load|none
		std::string name;
		if (!(in >> name)) return false;
		static const std::pair<const char*, Hud::Menu> kMenus[] = { { "none", Hud::Menu::None }, { "title", Hud::Menu::Title },
			{ "newgame", Hud::Menu::NewGame }, { "pause", Hud::Menu::Pause }, { "save", Hud::Menu::Save }, { "load", Hud::Menu::Load } };
		const auto m = std::find_if(std::begin(kMenus), std::end(kMenus), [&](const auto& k) { return name == k.first; });
		if (m == std::end(kMenus)) return false;
		if (m->second == Hud::Menu::NewGame) openNewGame(m_seed + 1);
		else if (m->second == Hud::Menu::None) m_hud.menu = Hud::Menu::None;
		else m_hud.openMenu(m->second);
	} else if (op == "type") {	// type TEXT: characters into the focused field
		std::string rest;
		std::getline(in, rest);
		if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
		// the script is UTF-8: a character may take several bytes
		for (size_t i = 0; i < rest.size();) {
			const uint8_t lead = uint8_t(rest[i++]);
			const int more = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
			unsigned c = more == 3 ? lead & 0x07 : more == 2 ? lead & 0x0F : more == 1 ? lead & 0x1F : lead;
			for (int k = 0; k < more && i < rest.size(); ++k) c = (c << 6) | (uint8_t(rest[i++]) & 0x3F);
			onChar(c);
		}
	} else if (op == "skills") {	// skills: open or close the Ranger panel
		if (m_battle || m_rift || m_quest) return false;
		m_hud.rangerOpen = !m_hud.rangerOpen;
	} else if (op == "learn") {	// learn SKILL: spend a point (targeting, evasion, systems, market, social, botnet)
		std::string key;
		Skill s;
		if (!(in >> key) || !skillByKey(key, s) || !learnSkill(m_world, m_world.player, s)) return false;
	} else if (op == "xp") {	// xp N [SOURCE]: (debug) experience, from combat unless named
		int n = 0;
		std::string from = "combat";
		if (!(in >> n)) return false;
		in >> from;
		int k = 0;
		while (k < kXpSources && from != xpSourceName(XpSource(k)) && !(from == "war" && k == int(XpSource::War))) ++k;
		if (k == kXpSources) return false;
		detail::gainXp(m_world, m_world.me(), XpSource(k), n);
	} else if (op == "undock") {	// undock: leave the server the rig is docked at
		if (m_world.me().docked < 0) return false;
		orderUndock(m_world, m_world.player);
	} else if (op == "recover") {	// recover: start or stop recovering lost packets here
		if (!toggleRecover(m_world, m_world.player)) return false;
	} else if (op == "sellsalvage") {	// sellsalvage scrap|keys|shards|ghost N|all: at the docked server
		std::string what, qty;
		if (!(in >> what >> qty)) return false;
		const char* names[kSalvage] = { "scrap", "keys", "shards", "ghost" };
		int k = 0;
		while (k < kSalvage && what != names[k]) ++k;
		if (k == kSalvage) return false;
		const int n = qty == "all" ? m_world.me().salvage[size_t(k)] : std::atoi(qty.c_str());
		if (!sellSalvage(m_world, m_world.player, Salvage(k), n)) return false;
	} else if (op == "analyse") {	// analyse: salvage into research, at an R&D Sandbox
		if (!analyseSalvage(m_world, m_world.player)) return false;
	} else if (op == "packets") {	// packets SUBNET N [CYCLES]: (debug) a field of N units, a mix of every kind; it lasts, or disperses in CYCLES
		int subnet = -1, n = 0, cycles = -1;
		if (!(in >> subnet >> n) || subnet < 0 || subnet >= int(m_world.subnets.size()) || n <= 0) return false;
		std::string left;
		if (in >> left) {	// CYCLES: a count of 1 or more
			char* end = nullptr;
			const long v = std::strtol(left.c_str(), &end, 10);
			if (end == left.c_str() || *end || v < 1 || v > 9999) return false;
			cycles = int(v);
		}
		PacketField* f = fieldIn(m_world, subnet);
		if (!f) {
			m_world.fields.push_back({ subnet, {}, -1 });
			f = &m_world.fields.back();
		}
		for (int k = 0; k < n; ++k) ++f->units[size_t(k % kSalvage)];
		f->cycles = cycles;
	} else if (op == "holdroom") {	// holdroom N: (debug) header scrap fills the hold until N units stay free
		int n = 0;
		if (!(in >> n) || n < 0) return false;
		Agent& me = m_world.me();
		me.salvage[0] = std::max(0, me.salvage[0] + me.capacity - me.cargoUsed() - n);
	} else if (op == "cargo") {	// cargo GOOD N: (debug) N units of good GOOD (its number, 0 = bandwidth packs) in the hold
		int good = -1, n = 0;
		if (!(in >> good >> n) || good < 0 || good >= kGoods || n < 0) return false;
		m_world.me().cargo[size_t(good)] = n;
	} else if (op == "turns") {	// turns N: (debug) end N turns at once, skipping the player's battles
		int n = 0;
		if (!(in >> n) || n <= 0 || m_battle) return false;
		for (int k = 0; k < n && m_world.ending == Ending::None; ++k) {
			endTurn(m_world);
			m_world.pendingBattle = -1;
		}
	} else if (op == "credits") {	// credits N: (debug) set the player's credits
		if (!(in >> m_world.me().credits)) return false;
	} else if (op == "cores") {	// cores N: (debug) set the player's carrier cores
		if (!(in >> m_world.me().cores)) return false;
	} else if (op == "blueprints") {	// blueprints MASK: (debug) set the player's prototype blueprints
		if (!(in >> m_world.me().blueprints)) return false;
	} else if (op == "lab") {	// lab scrub|BLUEPRINT: start a lab project at a docked R&D Sandbox (BLUEPRINT 0..5)
		std::string what;
		std::string why;
		if (!(in >> what)) return false;
		const bool ok = what == "scrub" ? researchScrub(m_world, m_world.player, &why)
										: researchBlueprint(m_world, m_world.player, Blueprint(std::clamp(std::atoi(what.c_str()), 0, kBlueprints - 1)), &why);
		if (!ok) std::fprintf(stderr, "lab: %s\n", why.c_str());
	} else if (op == "boost") {	// boost [N]: buy N lab boosts (default 1)
		int n = 1;
		in >> n;
		std::string why;
		for (int k = 0; k < n; ++k)
			if (!boostLab(m_world, m_world.player, &why)) {
				std::fprintf(stderr, "boost: %s\n", why.c_str());
				break;
			}
	} else if (op == "scrubtier") {	// scrubtier N: (debug) set the player's quarantine scrubbing tier
		if (!(in >> m_world.me().scrubTier)) return false;
		m_world.me().scrubTier = std::clamp(m_world.me().scrubTier, 0, kScrubTiers);
	} else if (op == "select") {
		if (!(in >> m_hud.selected)) return false;
	} else {
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// the loop
// ---------------------------------------------------------------------------

int GameApp::run(const GameOptions& o)
{
	std::string error;
	if (!init(o, error)) {
		std::cerr << "cyber_rangers: " << error << "\n";
		shutdown();
		return 1;
	}
	m_options = o;

	// a click spans frames (move, press, release), as real input does;
	// gamegui hit-tests right only after a few updates
	m_input.clear();
	if (!o.input.empty()) m_input.push_back("wait 3");
	for (const std::string& step : o.input) {
		std::istringstream in(step);
		std::string op, x, y, b = "0";
		in >> op;
		if (op == "click" && (in >> x >> y)) {
			in >> b;
			m_input.push_back("move " + x + " " + y);
			m_input.push_back("down " + b);
			m_input.push_back("up " + b);
		} else if (op == "tap" && (in >> x >> y)) {	// a finger's tap, over two frames
			m_input.push_back("touch down 90 " + x + " " + y);
			m_input.push_back("touch up 90 " + x + " " + y);
		} else {
			m_input.push_back(step);
		}
	}
	m_inputPos = 0;
	m_inputWait = 0;
	m_last = glfwGetTime();
	m_frameNo = 0;
	m_exitCode = 0;

#ifdef __EMSCRIPTEN__
	emscripten_set_main_loop_arg(
		[](void* p) {
			GameApp* app = static_cast<GameApp*>(p);
			if (!app->step()) {
				emscripten_cancel_main_loop();
				app->finish();
			}
		},
		this, 0, false);
	return 0;
#else
	while (step()) {
	}
	return finish();
#endif
}

bool GameApp::step()
{
	const GameOptions& o = m_options;
	if (glfwWindowShouldClose(m_window)) return false;
	glfwPollEvents();
	const double now = glfwGetTime();
	float dt = std::min(float(now - m_last), 0.1f);
	m_last = now;
	if (o.frames > 0) dt = 1.f / 60.f;
	touchTick(dt);
	panTick(dt);

	std::string stepShot;
	if (m_inputWait > 0) {
		--m_inputWait;
	} else if (m_inputPos < m_input.size()) {
		if (!inputStep(m_input[m_inputPos], m_inputWait, stepShot)) {
			std::cerr << "cyber_rangers: bad input step: " << m_input[m_inputPos] << "\n";
			m_exitCode = 2;
			return false;
		}
		++m_inputPos;
	}
	const bool inputDone = m_inputPos >= m_input.size() && m_inputWait == 0;
	const bool lastFrame = o.frames > 0 && m_frameNo + 1 >= o.frames && inputDone;
	frame(dt, (lastFrame && !o.screenshot.empty()) || !stepShot.empty());
	++m_frameNo;

	auto save = [&](const std::string& file) {
#ifdef __EMSCRIPTEN__
		std::cerr << "cyber_rangers: no screenshots in the browser (" << file << ")\n";
		return false;
#else
		std::vector<uint8_t> rgba;
		uint32_t w = 0, h = 0;
		if (m_ctx.readPixels(rgba, w, h) && fx::writePng(file, rgba, w, h)) {
			std::printf("screenshot %s (%ux%u)\n", file.c_str(), w, h);
			return true;
		}
		std::cerr << "cyber_rangers: could not write " << file << "\n";
		return false;
#endif
	};
	if (!stepShot.empty()) save(stepShot);
	if (lastFrame) {
		if (!o.screenshot.empty() && !save(o.screenshot)) m_exitCode = 1;
		return false;
	}
	return true;
}

int GameApp::finish()
{
	if (m_liveInput) autosave();	// the window closed mid-turn: keep what was done
	shutdown();
	return m_exitCode;
}

void GameApp::frame(float dt, bool capture)
{
	int w = 0, h = 0;
	windowSize(w, h);
	if ((w != m_width || h != m_height) && w > 0 && h > 0) {
		m_width = w;
		m_height = h;
		m_gui.resize(w, h);
		layout();
		frameBattle();
		frameRift();
	}

	// a paused battle stops its clock: rigs, shots and effects hold still,
	// except while a stepped round plays out
	if (!m_battle || !m_battlePaused) m_stepping = false;
	const bool held = m_battlePaused && !m_stepping && !m_battle->over();
	const float battleDt = !m_battle ? dt : held ? 0.f : dt * float(m_battleSpeed);
	m_map.update(dt);
	m_bview.update(battleDt);
	if (m_battle) m_bview.steerYaws(*m_battle, battleDt);
	if (m_stepping && !m_bview.animating()) m_stepping = false;
	m_rview.update(dt, m_rift ? &*m_rift : nullptr);
	m_hud.tick(dt);
	glm::vec2 riftAim{ 0.f };
	if (m_rift) {
		RiftRun& r = *m_rift;
		const RiftInput in = riftInput();
		riftAim = in.aim;
		riftAdvance(r, in, dt);
		int sparks = 0, flares = 0, hullHits = 0;
		// a Carrier's shield layers ripple like a battle firewall: the honeycomb shows
		// where the shot met the layer and runs out from there (the effect's shell is
		// kFlareShell across at scale 1); the inner layer in its own colour
		constexpr float kFlareShell = 0.55f;
		auto shell = [&](const RiftEvent& e) {
			const RiftEnemy* c = nullptr;
			for (const RiftEnemy& o : r.enemies)
				if (o.alive && o.kind == e.foe && glm::length(o.pos - e.pos) < 0.5f) c = &o;
			RiftEnemy probe;
			probe.radius = c ? c->radius : 2.6f;
			const glm::vec2 d = e.from - e.pos;
			const float yaw = Effects::facing(glm::vec3(d.x, 0.f, d.y));
			// the effect's cyan shell, turned to ui::shieldLayer[1] for the inner layer
			const glm::vec4 tint = e.layer == 0 ? glm::vec4(1.f) : glm::vec4(1.55f, 0.59f, 1.f, 1.f);
			return std::tuple(RiftView::shieldRadius(probe, e.layer) / kFlareShell, yaw, tint);
		};
		for (const RiftEvent& e : r.events) {
			switch (e.type) {
			case RiftEvent::Type::ShieldHit:
				if (flares++ < 3) {
					const auto [scale, yaw, tint] = shell(e);
					m_effects.spawn("shield_flare", RiftView::toWorld(e.pos), 0.f, tint, scale, yaw);
				}
				break;
			case RiftEvent::Type::Hit:
				if (sparks++ < 4) m_effects.spawn("hit_spark", RiftView::toWorld(e.pos));
				break;
			case RiftEvent::Type::Kill: m_effects.spawn("purge_burst", RiftView::toWorld(e.pos)); break;
			case RiftEvent::Type::PlayerHit:	// a spark, and a hull hit behind it once the firewall is down
				m_effects.spawn("hit_spark", RiftView::toWorld(e.pos));
				if (r.firewall <= 0.f && hullHits++ < 2) m_effects.spawn("hull_hit", RiftView::toWorld(e.pos), 0.f, glm::vec4(1.f), 0.8f);
				break;
			case RiftEvent::Type::ExitOpen: m_effects.spawn("liberation", RiftView::toWorld(e.pos, 0.f)); break;
			case RiftEvent::Type::ShieldBreak: {
				const auto [scale, yaw, tint] = shell(e);
				m_effects.spawn("firewall_break", RiftView::toWorld(e.pos), 0.f, tint, scale, yaw);
				break;
			}
			case RiftEvent::Type::Launch: m_effects.spawn("muzzle_flash", RiftView::toWorld(e.pos, 0.2f), 0.f, glm::vec4(1.f), 1.6f); break;
			case RiftEvent::Type::Radial: m_effects.spawn("purge_burst", RiftView::toWorld(e.pos, 0.2f), 0.f, ui::shock, 1.2f); break;
			case RiftEvent::Type::Shock: m_effects.spawn("logic_blast", RiftView::toWorld(e.pos, 0.1f), 0.f, ui::shock, 2.2f); break;
			case RiftEvent::Type::Rockets: m_effects.spawn("muzzle_flash", RiftView::toWorld(e.pos, 0.2f), 0.f, ui::shock, 1.2f); break;
			case RiftEvent::Type::RocketDown: m_effects.spawn("frag_burst", RiftView::toWorld(e.pos), 0.f, ui::shock, 0.5f); break;
			case RiftEvent::Type::Fury:	// the fury rises: a blast that grows with it
				m_effects.spawn("logic_blast", RiftView::toWorld(e.pos, 0.2f), 0.f, glm::mix(ui::shock, ui::bad, float(e.layer) / float(kCarrierFury)),
					1.6f + 0.35f * float(e.layer));
				break;
			case RiftEvent::Type::Bomb: m_effects.spawn("muzzle_flash", RiftView::toWorld(e.pos, 0.2f), 0.f, weaponColor(Weapon::LogicBomb), 1.f); break;
			case RiftEvent::Type::Blast: m_effects.spawn("logic_blast", RiftView::toWorld(e.pos, 0.1f), 0.f, glm::vec4(1.f), 1.f); break;
			default: break;
			}
		}
		if (r.outcome == RiftOutcome::Crashed && !r.finished) m_effects.spawn("rig_crash", RiftView::toWorld(r.pos));
		if (r.over() && !r.finished) finishRift(m_world, r);
		// a moment to read the outcome, then back to the net and the rift summary
		if (r.over() && (m_riftEndAge += dt) > kRiftEndHold) leaveRift();
	}
	// hostiles engaged during the turn: fight once the rigs get there
	if (!m_battle && !m_rift && m_world.pendingBattle >= 0 && !m_map.animating()) openBattle();
	// the battle clock: the next round starts as soon as the last has played out
	if (m_battle && !m_battlePaused && !m_battle->over() && !m_bview.animating()) {
		if (m_battleAuto) aiPlot(*m_battle, m_battle->player);
		executeRound();
	}
	m_clickAge += dt;
	flightTick();
	m_hud.busy = m_rift ? false : m_battle ? m_bview.animating() : m_map.animating();
	if (m_reframe && !m_map.animating() && !m_battle && !m_rift) {
		m_reframe = false;
		frameMap(true);
	}
	// before build(): the battle view drives its shots' effects there
	m_effects.update(m_battle ? battleDt : dt);
	m_list.clear();
	m_lines.clear();
	if (m_rift) {
		m_rview.build(*m_rift, riftAim, m_list, m_lines);
	} else if (m_battle) {
		glm::vec2 hover;
		const bool hovering = !m_hud.overPanel(m_ui.mouse) && m_bview.ground(m_ui.mouse, view(), hover);
		m_bview.build(m_world, *m_battle, hover, hovering, m_list, m_lines);
	} else {
		m_map.build(m_world, m_hud.selected, m_hud.hovered >= 0 ? m_hud.hovered : m_hud.selected, m_list, m_lines);
	}
	m_effects.collect(m_list);

	const glm::vec3 background = m_rift || m_battle ? glm::vec3(0.005f, 0.012f, 0.025f) : MapView::kFloorClear;
	const fx::OrbitCamera* camera = m_rift ? &m_rview.camera : m_battle ? &m_bview.camera : &m_map.camera;
#ifdef __EMSCRIPTEN__
	(void)capture;
	int fbw = 0, fbh = 0;
	glfwGetFramebufferSize(m_window, &fbw, &fbh);
	if (!m_web->beginFrame(uint32_t(std::max(fbw, 0)), uint32_t(std::max(fbh, 0)), background)) return;
	web::SceneFrame sf;
	sf.list = &m_list;
	sf.assets = &m_assets;
	sf.camera = camera;
	sf.lines = &m_lines;
	sf.background = background;
	sf.width = m_web->width();
	sf.height = m_web->height();
	m_web->prepareScene(sf);
	syncSubnet();
	syncMarket();
	syncShop();
	syncMenus();
	m_gui.update(dt);
	m_web->drawScene();
	m_gui.render();
	m_web->endFrame();
#else
	if (!m_ctx.beginFrame()) return;
	m_gui.beginFrame(m_ctx.cmd(), m_ctx.frameIndex(), m_ctx.extent());
	fx::ViewportFrame vf;
	vf.list = &m_list;
	vf.assets = &m_assets;
	vf.camera = camera;
	vf.lines = &m_lines;
	vf.grid = false;	// our own floor: vsd's grid draws axis lines across the map
	vf.background = background;
	const VkExtent2D ext = m_ctx.extent();
	vf.rect = VkRect2D{ { 0, 0 }, ext };
	vf.fxaa = m_antialias;
	m_renderer->prepare(vf);
	m_ctx.beginPass(glm::vec4(vf.background, 1.f));
	syncSubnet();
	syncMarket();
	syncShop();
	syncMenus();
	m_gui.update(dt);
	m_renderer->record(m_ctx.cmd());
	m_gui.render();
	m_gui.endFrame();
	m_ctx.endFrame(capture);
#endif

	m_ui.pressed = m_ui.released = false;
	// orders are saved as they are given, so a closed tab or a dropped page keeps them
	if (m_checkSave > 0) {
		--m_checkSave;
		autosaveIfChanged();
	}
#ifdef __EMSCRIPTEN__
	// the page shows the cloud-save sign-in over the title screen only
	const bool title = m_hud.menu == Hud::Menu::Title;
	if (title != m_webTitle) {
		m_webTitle = title;
		EM_ASM({ if (Module.titleShown) Module.titleShown($0); }, title ? 1 : 0);
	}
#endif
}

void GameApp::webSavesChanged()
{
	const auto m = m_hud.menu;
	if (m == Hud::Menu::Title || m == Hud::Menu::Save || m == Hud::Menu::Load) refreshSlots();
}

std::string GameApp::snapshot() const
{
	std::ostringstream out;
	writeSave(m_world, out);
	return out.str();
}

} // namespace cr

#ifdef __EMSCRIPTEN__
// The page's hidden text field (index.html) types into the game with these.
extern "C" {
EMSCRIPTEN_KEEPALIVE void cr_web_char(unsigned codepoint)
{
	if (cr::g_webApp) cr::g_webApp->webChar(codepoint);
}
EMSCRIPTEN_KEEPALIVE void cr_web_key(int glfwKey)
{
	if (cr::g_webApp) cr::g_webApp->webKey(glfwKey);
}
// web/cloud.js wrote a save it fetched from the player's cloud copy
EMSCRIPTEN_KEEPALIVE void cr_web_saves_changed()
{
	if (cr::g_webApp) cr::g_webApp->webSavesChanged();
}
}
#endif
