// The title screen, the new-game screen, the Esc menu and the save and load screens.

#include "game/hud.h"
#include "game/hud_style.h"

#include <cmath>

namespace cr {

// the notes under the new-game choices, read from the numbers campaignOptions() uses
std::string sizeNote(NetworkSize n)
{
	const GenOptions o = campaignOptions(n, Pressure::Standard);
	std::string s = "Up to " + std::to_string(o.subnets) + " subnets, " + std::to_string(o.rangers) + " AI Rangers, " +
		std::to_string(o.pirates) + " black-hat crews.";
	if (n == NetworkSize::Small) s += " A short war.";
	if (n == NetworkSize::Large) s += " A long war.";
	return s;
}

/// Two lines: the start, then what changes over the campaign (empty on Standard).
std::pair<std::string, std::string> pressureNote(Pressure p)
{
	const GenOptions o = campaignOptions(NetworkSize::Standard, p);
	const std::string start = std::to_string(o.startSwarms) + " swarms at the start.";
	const int pct = int(std::lround(std::abs(o.pressure - 1.f) * 100.f));
	if (pct == 0) return { start, "" };
	const std::string n = std::to_string(pct);
	if (o.pressure < 1.f) return { start, "Swarms spawn " + n + "% slower and the swarm cap drops " + n + "%." };
	return { start, "Swarms spawn " + n + "% faster, the swarm cap rises " + n + "%, one more offensive at a time." };
}

// state ----------------------------------------------------------------------

void Hud::openMenu(Menu m)
{
	// the save, load and new-game screens go back where they came from
	if (m == Menu::Title || m == Menu::Pause) m_menuFrom = m;
	else if (menu == Menu::Title || menu == Menu::Pause) m_menuFrom = menu;
	else if (menu == Menu::None) m_menuFrom = Menu::Pause;
	menu = m;
	if ((m == Menu::Title || m == Menu::Save || m == Menu::Load) && onRefreshSlots) onRefreshSlots();
}

void Hud::menuBack()
{
	switch (menu) {
	case Menu::None:
	case Menu::Title: break;
	case Menu::Pause: menu = Menu::None; break;
	case Menu::NewGame:
	case Menu::Save:
	case Menu::Load: openMenu(m_menuFrom == Menu::Title ? Menu::Title : Menu::Pause); break;
	}
}

const Hud::Slot* Hud::newestSlot() const
{
	const Slot* best = nullptr;
	for (const Slot& s : slots)
		if (s.exists && s.error.empty() && (!best || s.info.savedAt > best->info.savedAt)) best = &s;
	return best;
}

GenOptions Hud::formOptions() const
{
	std::string handle = form.handle;
	while (!handle.empty() && handle.back() == ' ') handle.pop_back();
	while (!handle.empty() && handle.front() == ' ') handle.erase(handle.begin());
	return campaignOptions(form.network, form.pressure, handle);
}

uint64_t Hud::formSeed() const { return form.seed.empty() ? 1 : std::strtoull(form.seed.c_str(), nullptr, 10); }

// screens --------------------------------------------------------------------

void Hud::drawMenu(fx::Painter& p, const fx::Box& area)
{
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, menu == Menu::Title ? 0.35f : 0.5f));
	m_panels.push_back(area);	// the map behind takes no clicks
	// the plate and the art; the menu's windows draw over them (menu_screens.cpp)
	const fx::Box& b = menuWindows.box;
	if (menu != Menu::None && b.w() > 0.f) {
		p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
		const char* title = menu == Menu::NewGame ? "New campaign" : menu == Menu::Pause ? "Menu"
			: menu == Menu::Save ? "Save campaign" : menu == Menu::Load ? "Load campaign" : nullptr;
		panel(p, b, title);
		if (menu == Menu::Title) titleArt(p);
		for (const fx::Box& r : menuWindows.rows) p.roundRect(r, glm::vec4(0.03f, 0.06f, 0.09f, 1.f), 4.f);
		m_buttons.insert(m_buttons.end(), menuWindows.buttons.begin(), menuWindows.buttons.end());
	}
	// over the map the top bar shows the toast; the title and new-game screens hide the bar
	const bool bar = !(menu == Menu::Title || menu == Menu::NewGame || m_menuFrom == Menu::Title);
	if (!bar && m_toastTime > 0.f && !m_toast.empty()) {
		const float w = p.textWidth(m_toast) + 40.f;
		const fx::Box t{ (area.x0 + area.x1 - w) * 0.5f, area.y1 - 70.f, (area.x0 + area.x1 + w) * 0.5f, area.y1 - 38.f };
		p.roundRect(t, ui::panel, 4.f, m_toastError ? ui::bad : ui::edge, 1.f);
		p.text(t, m_toast, m_toastError ? ui::bad : ui::text, fx::Align::Center);
	}
}

void Hud::titleArt(fx::Painter& p)
{
	const fx::Box& b = menuWindows.box;
	const float cx = (b.x0 + b.x1) * 0.5f;
	// the Rangers' mark: a hexagon, a subnet, with a live core
	const glm::vec2 m{ cx, menuWindows.mark.y0 + 20.f };
	for (float r : { 22.f, 15.f }) {
		std::vector<glm::vec2> hex;
		for (int k = 0; k <= 6; ++k) {
			const float a = 3.14159265f / 3.f * float(k) + 3.14159265f / 6.f;
			hex.push_back(m + r * glm::vec2(std::cos(a), std::sin(a)));
		}
		p.polyline(hex, r > 20.f ? ui::cyan : ui::withAlpha(ui::cyan, 0.45f), r > 20.f ? 2.f : 1.f);
	}
	p.circle(m, 4.f, ui::cyan);
	const float y = menuWindows.name.y0;
	const float tw = p.textWidth("C Y B E R   R A N G E R S");
	p.text({ b.x0, y, b.x1, y + 30.f }, "C Y B E R   R A N G E R S", ui::cyan, fx::Align::Center);
	p.rect({ b.x0 + 30.f, y + 15.f, cx - tw * 0.5f - 16.f, y + 16.f }, ui::edge);
	p.rect({ cx + tw * 0.5f + 16.f, y + 15.f, b.x1 - 30.f, y + 16.f }, ui::edge);
}

} // namespace cr
