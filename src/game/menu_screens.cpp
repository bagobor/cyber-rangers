// The menus (title, new campaign, Esc menu, save, load): gamegui windows in
// rows and columns, from the layouts in data/gui. This file shows the one that
// is open, fills it in and handles its buttons. The HUD paints under them.

#include "game/game_app.h"
#include "game/hud_style.h"

#include <guilib/guilib.h>

#include <algorithm>
#include <ctime>
#include <random>

namespace cr {

namespace {

// gamegui finds a window by its path from the root
#define NG "NewGame."
const std::string kHandle = NG "HandleGroup.HandleRow.Handle";
const std::string kSeed = NG "SeedGroup.SeedRow.Seed";
const std::string kSizes = NG "SizeGroup.SizeRow.Size";
const std::string kPressures = NG "PressureGroup.PressureRow.Pressure";
const std::string kSizeNote = NG "SizeGroup.SizeNote";
const std::string kPressureNote = NG "PressureGroup.PressureNote";
const std::string kCampaignNote = NG "PressureGroup.CampaignNote";
const std::string kNewGameButtons[] = { NG "HandleGroup.HandleRow.Random", NG "SeedGroup.SeedRow.Reroll", kSizes + "0", kSizes + "1",
	kSizes + "2", kPressures + "0", kPressures + "1", kPressures + "2", NG "Footer.Back", NG "Footer.Start" };
#undef NG

std::string textOf(const fx::GuiHost& gui, const std::string& name)
{
	const auto* w = static_cast<const gui::Label*>(gui.find(name));
	return w ? w->getText() : std::string();
}

gui::Color colorOf(const glm::vec4& c) { return gui::Color(c.r, c.g, c.b, c.a); }

/// The root window of a menu's layout, or "" with no menu open.
const char* screenOf(Hud::Menu m)
{
	switch (m) {
	case Hud::Menu::None: break;
	case Hud::Menu::Title: return "Title";
	case Hud::Menu::NewGame: return "NewGame";
	case Hud::Menu::Pause: return "Pause";
	case Hud::Menu::Save:
	case Hud::Menu::Load: return "Slots";
	}
	return "";
}

std::string when(int64_t t)
{
	if (t <= 0) return "";
	const std::time_t tt = std::time_t(t);
	char buf[32];
	std::tm tm{};
#ifdef _WIN32
	localtime_s(&tm, &tt);
#else
	localtime_r(&tt, &tm);
#endif
	std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
	return buf;
}

} // namespace

bool GameApp::loadMenus()
{
	// in the order they stack: the panels' windows, what the HUD paints over them, the menus
	for (const char* file : { "gui/subnet.xml", "gui/market.xml", "gui/shop.xml", "gui/over.xml", "gui/title.xml", "gui/newgame.xml", "gui/pause.xml", "gui/slots.xml" })
		if (!m_gui.loadLayout(file)) return false;
	return m_gui.find(kHandle) != nullptr;
}

bool GameApp::newGameShown() const { return m_hud.menu == Hud::Menu::NewGame; }

void GameApp::readNewGame()
{
	if (m_menuShown != Hud::Menu::NewGame) return;
	m_hud.form.handle = textOf(m_gui, kHandle);
	m_hud.form.seed = textOf(m_gui, kSeed);
}

void GameApp::syncMenus()
{
	const Hud::Menu menu = m_hud.menu;
	const bool opened = menu != m_menuShown;
	if (opened) {
		for (const char* name : { "Title", "NewGame", "Pause", "Slots" })
			if (gui::WindowBase* w = m_gui.find(name)) w->setVisible(std::strcmp(name, screenOf(menu)) == 0);
		m_menuShown = menu;
	}
	Hud::MenuWindows& out = m_hud.menuWindows;
	out = {};
	gui::WindowBase* screen = menu == Hud::Menu::None ? nullptr : m_gui.find(screenOf(menu));
	if (!screen) return;

	std::vector<std::string> buttons;
	switch (menu) {
	case Hud::Menu::None: break;
	case Hud::Menu::Title: fillTitle(buttons); break;
	case Hud::Menu::NewGame:
		fillNewGame(opened);
		buttons.assign(std::begin(kNewGameButtons), std::end(kNewGameButtons));
		break;
	case Hud::Menu::Pause: fillPause(buttons); break;
	case Hud::Menu::Save:
	case Hud::Menu::Load: fillSlots(menu == Hud::Menu::Save, buttons); break;
	}

	// the slot rows carry long lines: as wide as that takes, or as the window allows
	if (menu == Hud::Menu::Save || menu == Hud::Menu::Load) {
		const float w = std::min(860.f, float(m_width) - 16.f);
		m_gui.setArea("Slots", { 0.f, 0.f, w, m_gui.area("Slots").h() });
	}
	// centred; the layouts that fit their content have their height after a solve
	screen->updateLayout();
	const fx::Box size = m_gui.area(screenOf(menu));
	const float x = std::floor((float(m_width) - size.w()) * 0.5f), y = std::floor((float(m_height) - size.h()) * 0.5f);
	out.box = { x, y, x + size.w(), y + size.h() };
	m_gui.setArea(screenOf(menu), out.box);
	screen->updateLayout();

	for (const std::string& name : buttons) {
		const gui::WindowBase* w = m_gui.find(name);
		if (w && w->getVisible() && w->getEnabled()) out.buttons.push_back(m_gui.area(name));
	}
	if (menu == Hud::Menu::Title) {
		out.mark = m_gui.area("Title.Mark");
		out.name = m_gui.area("Title.Name");
	}
	if (menu == Hud::Menu::Save || menu == Hud::Menu::Load)
		for (int i = 0; i < 5; ++i) {
			const std::string row = "Slots.Rows.Row" + std::to_string(i);
			if (m_gui.find(row)->getVisible()) out.rows.push_back(m_gui.area(row));
		}
}

void GameApp::fillTitle(std::vector<std::string>& buttons)
{
	const Hud::Slot* last = m_hud.newestSlot();
	bool any = false;
	for (const Hud::Slot& s : m_hud.slots) any |= s.exists;
	const std::string b = "Title.Buttons.";
	m_gui.find(b + "Continue")->setVisible(last != nullptr);
	if (last) {
		// a long handle needs the button to itself (counted in characters, not UTF-8 bytes)
		const std::string& h = last->info.handle;
		const bool wide = std::count_if(h.begin(), h.end(), [](char c) { return (c & 0xC0) != 0x80; }) > 14;
		m_gui.setText(b + "Continue", "CONTINUE:  " + h + (wide ? std::string() : ", cycle " + std::to_string(last->info.cycle)));
	}
	m_gui.find(b + "Continue")->setStateBits(gui::State::User1, true);
	m_gui.find(b + "New")->setStateBits(gui::State::User1, last == nullptr);
	m_gui.find(b + "Load")->setEnabled(any);
#ifdef __EMSCRIPTEN__
	m_gui.find(b + "Quit")->setVisible(false);	// a browser tab closes itself
#endif
	m_gui.setText("Title.Hint", m_hud.touch ? "Drag to pan, pinch to zoom, hold a subnet to fly there."
		: "In the game, Esc opens the menu. F5 saves, F9 loads the quick save.");
	buttons = { b + "Continue", b + "New", b + "Load", b + "Quit" };
}

void GameApp::fillPause(std::vector<std::string>& buttons)
{
	m_gui.setText("Pause.Who", m_world.me().name + ", cycle " + std::to_string(m_world.cycle) + ", " +
		networkSizeName(m_world.options.network) + " network, " + pressureName(m_world.options.difficulty) + " pressure");
	for (const char* name : { "Resume", "Save", "Load", "New", "Quit" }) buttons.push_back(std::string("Pause.Buttons.") + name);
}

/// The slots a screen lists: the game writes the automatic two itself.
std::vector<const Hud::Slot*> GameApp::listedSlots(bool saving) const
{
	std::vector<const Hud::Slot*> shown;
	for (const Hud::Slot& s : m_hud.slots)
		if (!saving || (s.name != "autosave" && s.name != "quicksave")) shown.push_back(&s);
	return shown;
}

void GameApp::fillSlots(bool saving, std::vector<std::string>& buttons)
{
	const std::vector<const Hud::Slot*> shown = listedSlots(saving);
	for (int i = 0; i < 5; ++i) {
		const std::string row = "Slots.Rows.Row" + std::to_string(i);
		const bool used = i < int(shown.size());
		m_gui.find(row)->setVisible(used);
		if (!used) continue;
		const Hud::Slot& s = *shown[size_t(i)];
		std::string line = "empty", sub = " ";
		glm::vec4 color = ui::dim;
		if (s.exists && !s.error.empty()) {
			line = "does not load";
			sub = s.error;
			color = ui::warn;
		} else if (s.exists) {
			const SaveInfo& n = s.info;
			line = n.handle + ",  level " + std::to_string(n.level) + ",  cycle " + std::to_string(n.cycle) + ",  " +
				thousands(n.score) + " pts" + (n.ending != Ending::None ? ",  war over" : "");
			sub = std::string(networkSizeName(n.network)) + " network, " + pressureName(n.difficulty) + " pressure, seed " +
				std::to_string(n.seed) + (n.savedAt > 0 ? ".  Saved " + when(n.savedAt) : std::string());
			color = ui::text;
		}
		m_gui.setText(row + ".Slot.Name", s.label);
		m_gui.setText(row + ".Text.Line", line);
		m_gui.setText(row + ".Text.Sub", sub);
		m_gui.find(row + ".Text.Line")->setForeColor(colorOf(color));
		gui::WindowBase* act = m_gui.find(row + ".Act");
		m_gui.setText(row + ".Act", saving ? (s.exists ? "OVERWRITE" : "SAVE") : "LOAD");
		const bool usable = saving || (s.exists && s.error.empty());
		act->setStateBits(gui::State::User1, saving ? !s.exists : usable);	// lit: the accent look
		act->setEnabled(usable);
		buttons.push_back(row + ".Act");
	}
	const bool dir = !saving && !m_hud.saveDir.empty();
	m_gui.find("Slots.Dir")->setVisible(dir);
	if (dir) m_gui.setText("Slots.Dir", "Saves live in " + m_hud.saveDir);
	buttons.push_back("Slots.Back");
}

void GameApp::fillNewGame(bool opened)
{
	if (opened) {
		m_gui.setText(kHandle, m_hud.form.handle);
		m_gui.setText(kSeed, m_hud.form.seed);
		m_gui.find(kHandle)->setInputFocus(true);
	}
	readNewGame();
	for (int i = 0; i < 3; ++i) {
		m_gui.find(kSizes + std::to_string(i))->setStateBits(gui::State::User1, i == int(m_hud.form.network));
		m_gui.find(kPressures + std::to_string(i))->setStateBits(gui::State::User1, i == int(m_hud.form.pressure));
	}
	const auto [start, campaign] = pressureNote(m_hud.form.pressure);
	m_gui.setText(kSizeNote, sizeNote(m_hud.form.network));
	m_gui.setText(kPressureNote, start);
	m_gui.setText(kCampaignNote, campaign.empty() ? " " : campaign);
}

void GameApp::command(const std::string& name, const std::vector<std::string>& args)
{
	// a finger that dragged (to scroll) lifts without a click, though the window saw one
	if (m_ui.pressAt.x < -1e3f) return;
	if (name.rfind("market.", 0) == 0) {
		m_ui.pressAt = glm::vec2(-1.f);
		if (args.size() == 2) marketCommand(name, std::atoi(args[0].c_str()), std::atoi(args[1].c_str()));
		return;
	}
	if (name.rfind("subnet.", 0) == 0) {
		m_ui.pressAt = glm::vec2(-1.f);
		subnetCommand(name, args);
		return;
	}
	if (m_hud.menu == Hud::Menu::None) return;
	// the window took this click: the HUD must not see it again on the screen that follows
	m_ui.pressAt = glm::vec2(-1.f);
	readNewGame();
	Hud::NewGameForm& f = m_hud.form;
	const int pick = args.empty() ? 0 : std::max(0, std::atoi(args[0].c_str()));
	std::random_device rd;
	if (name == "menu.back") {
		m_hud.menuBack();
	} else if (name == "menu.newgame") {
		m_hud.openMenu(Hud::Menu::NewGame);
	} else if (name == "menu.save") {
		m_hud.openMenu(Hud::Menu::Save);
	} else if (name == "menu.load") {
		m_hud.openMenu(Hud::Menu::Load);
	} else if (name == "title.continue") {
		if (const Hud::Slot* last = m_hud.newestSlot(); last && m_hud.onLoad) m_hud.onLoad(std::string(last->name));
	} else if (name == "title.quit") {
		if (m_hud.onQuit) m_hud.onQuit();
	} else if (name == "pause.resume") {
		m_hud.menu = Hud::Menu::None;
	} else if (name == "pause.quit") {
		if (m_hud.onQuitToTitle) m_hud.onQuitToTitle();
		else m_hud.openMenu(Hud::Menu::Title);
	} else if (name == "slots.act") {
		const bool saving = m_hud.menu == Hud::Menu::Save;
		const std::vector<const Hud::Slot*> shown = listedSlots(saving);
		if (pick >= int(shown.size())) return;
		// a copy: saving and loading read the slots again
		const std::string slot = shown[size_t(pick)]->name;
		const auto& act = saving ? m_hud.onSave : m_hud.onLoad;
		if (act) act(slot);
	} else if (name == "newgame.random") {
		Rng rng(uint64_t(rd()) << 32 ^ rd());
		f.handle = randomHandle(rng);
		m_gui.setText(kHandle, f.handle);
		m_gui.find(kHandle)->setInputFocus(true);	// ready to edit what it drew
	} else if (name == "newgame.reroll") {
		f.seed = std::to_string((uint64_t(rd()) << 20 ^ rd()) % 1000000000ull);
		m_gui.setText(kSeed, f.seed);
		m_gui.find(kSeed)->setInputFocus(true);
	} else if (name == "newgame.size") {
		f.network = NetworkSize(std::min(pick, 2));
	} else if (name == "newgame.pressure") {
		f.pressure = Pressure(std::min(pick, 2));
	} else if (name == "newgame.start") {
		startCampaign(m_hud.formOptions(), m_hud.formSeed());
	}
}

} // namespace cr
