#pragma once

// The HUD over the map: top bar, the selected subnet, the market while
// docked, the Ranger leaderboard, the NetFeed and the End turn button.
// During a battle: the units, the player's rig and its mounts, the combat
// log and the Execute button.
// Immediate mode: draw() lays out, paints and acts on the mouse in one go,
// inside gamegui's On_Draw of the full-window Hud panel.

#include "game/battle_view.h"
#include "game/map_view.h"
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
};

class Hud {
public:
	Hud(World& world, MapView& map) : m_w(world), m_map(map) {}

	std::function<void()> onEndTurn;
	std::function<void(int subnet)> onJump;
	std::function<void()> onExecute;		///< battle: play the round (or leave when it is over)
	std::function<void()> onAutopilot;		///< battle: let the AI plot the player's round

	/// Set while a battle is on screen.
	Battle* battle = nullptr;
	const BattleView* battleView = nullptr;

	int selected = -1;
	bool busy = false;	///< a turn is animating: no orders

	void draw(fx::Painter& p, const fx::Box& area, const UiInput& in);
	/// Whether a point is over a panel drawn last frame (the map ignores it).
	bool overPanel(glm::vec2 p) const;
	/// The part of the window the panels leave for the map.
	static fx::Box mapArea(const fx::Box& area);
	void toast(const std::string& msg, bool error = false);
	/// Mouse wheel over a panel: scrolls a long shop or rig list.
	void scroll(float dy) { m_scroll = std::max(0.f, m_scroll - dy * 30.f); }
	/// Docked tabs, by name: "market", "shop", "rig", "clinic" (scripts use it).
	bool openTab(const std::string& name);
	void tick(float dt) { m_toastTime = std::max(0.f, m_toastTime - dt); }

private:
	bool button(fx::Painter& p, const fx::Box& b, const std::string& label, bool enabled = true, bool accent = false);
	void panel(fx::Painter& p, const fx::Box& b, const char* title = nullptr);
	void topBar(fx::Painter& p, const fx::Box& area);
	void labels(fx::Painter& p, const fx::Box& area);
	void subnetPanel(fx::Painter& p, const fx::Box& b);
	void dockPanel(fx::Painter& p, const fx::Box& b);
	void marketTab(fx::Painter& p, const fx::Box& in, float y);
	void shopTab(fx::Painter& p, const fx::Box& in, float y);
	void rigTab(fx::Painter& p, const fx::Box& in, float y);
	void clinicTab(fx::Painter& p, const fx::Box& in, float y);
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

	World& m_w;
	MapView& m_map;
	const UiInput* m_in = nullptr;
	std::vector<fx::Box> m_panels, m_lastPanels;
	std::string m_toast;
	bool m_toastError = false;
	float m_toastTime = 0.f;
	std::string m_tab;			///< the docked panel's tab
	int m_tabServer = -1;		///< the server the tab belongs to
	float m_scroll = 0.f;
};

} // namespace cr
