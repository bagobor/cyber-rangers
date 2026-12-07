// The new-campaign screen: the windows of gui/layout.xml, laid out in rows and
// columns by gamegui. This file keeps them and Hud::NewGameForm in step.

#include "game/game_app.h"

#include <guilib/guilib.h>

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
const std::string kButtons[] = { NG "HandleGroup.HandleRow.Random", NG "SeedGroup.SeedRow.Reroll", kSizes + "0", kSizes + "1",
	kSizes + "2", kPressures + "0", kPressures + "1", kPressures + "2", NG "Footer.Back", NG "Footer.Start" };
#undef NG

std::string textOf(const fx::GuiHost& gui, const std::string& name)
{
	const auto* w = static_cast<const gui::Label*>(gui.find(name));
	return w ? w->getText() : std::string();
}

} // namespace

bool GameApp::newGameShown() const { return m_hud.menu == Hud::Menu::NewGame; }

void GameApp::readNewGame()
{
	if (!m_newGameOpen) return;
	m_hud.form.handle = textOf(m_gui, kHandle);
	m_hud.form.seed = textOf(m_gui, kSeed);
}

void GameApp::syncNewGame()
{
	gui::WindowBase* screen = m_gui.find("NewGame");
	if (!screen || !m_gui.find(kHandle)) return;
	const bool shown = newGameShown();
	if (shown != m_newGameOpen) {
		m_newGameOpen = shown;
		screen->setVisible(shown);
		if (shown) {
			m_gui.setText(kHandle, m_hud.form.handle);
			m_gui.setText(kSeed, m_hud.form.seed);
			m_gui.find(kHandle)->setInputFocus(true);
		}
	}
	if (!shown) return;
	readNewGame();
	const float w = 640.f, h = 460.f;
	const float x = std::floor((float(m_width) - w) * 0.5f), y = std::floor((float(m_height) - h) * 0.5f);
	m_hud.newGameWindows.box = { x, y, x + w, y + h };
	m_gui.setArea("NewGame", m_hud.newGameWindows.box);
	m_hud.newGameWindows.buttons.clear();
	for (const std::string& name : kButtons) m_hud.newGameWindows.buttons.push_back(m_gui.area(name));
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
	if (!newGameShown()) return;
	// the window took this click: the HUD must not see it again on the screen that follows
	m_ui.pressAt = glm::vec2(-1.f);
	readNewGame();
	Hud::NewGameForm& f = m_hud.form;
	const int pick = args.empty() ? 0 : std::clamp(std::atoi(args[0].c_str()), 0, 2);
	std::random_device rd;
	if (name == "newgame.random") {
		Rng rng(uint64_t(rd()) << 32 ^ rd());
		f.handle = randomHandle(rng);
		m_gui.setText(kHandle, f.handle);
		m_gui.find(kHandle)->setInputFocus(true);	// ready to edit what it drew
	} else if (name == "newgame.reroll") {
		f.seed = std::to_string((uint64_t(rd()) << 20 ^ rd()) % 1000000000ull);
		m_gui.setText(kSeed, f.seed);
		m_gui.find(kSeed)->setInputFocus(true);
	} else if (name == "newgame.size") {
		f.network = NetworkSize(pick);
	} else if (name == "newgame.pressure") {
		f.pressure = Pressure(pick);
	} else if (name == "newgame.back") {
		m_hud.menuBack();
	} else if (name == "newgame.start") {
		startCampaign(m_hud.formOptions(), m_hud.formSeed());
	}
}

} // namespace cr
