// The title screen, the new-game screen, the Esc menu and the save and load screens.

#include "game/hud.h"
#include "game/hud_style.h"

#include <cmath>
#include <ctime>
#include <random>

namespace cr {

namespace {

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

void Hud::typeChar(unsigned c)
{
	if (menu != Menu::NewGame) return;
	if (form.focus == 0) {
		if (c >= 32 && c < 127 && form.handle.size() < 20) form.handle += char(c);
	} else if (c >= '0' && c <= '9' && form.seed.size() < 18) {
		form.seed += char(c);
	}
}

void Hud::backspace()
{
	if (menu != Menu::NewGame) return;
	std::string& s = form.focus == 0 ? form.handle : form.seed;
	if (!s.empty()) s.pop_back();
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

// widgets --------------------------------------------------------------------

void Hud::field(fx::Painter& p, const fx::Box& b, const std::string& value, const std::string& placeholder, bool focused, int index)
{
	if (m_in->released && b.contains(m_in->mouse) && b.contains(m_in->pressAt)) form.focus = index;
	m_fields.push_back(b);
	p.roundRect(b, glm::vec4(0.01f, 0.03f, 0.05f, 1.f), 3.f, focused ? ui::cyan : ui::edge, 1.f);
	const fx::Box t{ b.x0 + 10.f, b.y0, b.x1 - 10.f, b.y1 };
	if (value.empty() && !focused) p.text(t, placeholder, ui::dim);
	else {
		const bool caret = focused && std::fmod(m_map.time(), 1.f) < 0.6f;
		p.text(t, value + (caret ? "_" : ""), ui::text);
	}
}

int Hud::choice(fx::Painter& p, const fx::Box& b, const std::vector<std::string>& labels, int lit)
{
	const float gap = 8.f;
	const float w = (b.w() - gap * float(labels.size() - 1)) / float(labels.size());
	int clicked = -1;
	for (int i = 0; i < int(labels.size()); ++i) {
		const float x = b.x0 + float(i) * (w + gap);
		if (button(p, { x, b.y0, x + w, b.y1 }, labels[size_t(i)], true, i == lit)) clicked = i;
	}
	return clicked;
}

// screens --------------------------------------------------------------------

void Hud::drawMenu(fx::Painter& p, const fx::Box& area)
{
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, menu == Menu::Title ? 0.35f : 0.5f));
	m_panels.push_back(area);	// the map behind takes no clicks
	switch (menu) {
	case Menu::None: break;
	case Menu::Title: titleScreen(p, area); break;
	case Menu::NewGame: newGameScreen(p, area); break;
	case Menu::Pause: pauseMenu(p, area); break;
	case Menu::Save: slotsScreen(p, area, true); break;
	case Menu::Load: slotsScreen(p, area, false); break;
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

void Hud::titleScreen(fx::Painter& p, const fx::Box& area)
{
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const Slot* last = newestSlot();
#ifdef __EMSCRIPTEN__
	const float buttons = last ? 3.f : 2.f;	// no Quit in a browser
#else
	const float buttons = last ? 4.f : 3.f;
#endif
	const float h = 176.f + 46.f * buttons + 44.f;
	const fx::Box b{ c.x - 290.f, c.y - h * 0.5f, c.x + 290.f, c.y + h * 0.5f };
	p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
	panel(p, b);
	float y = b.y0 + 30.f;
	// the Rangers' mark: a hexagon, a subnet, with a live core
	{
		const glm::vec2 m{ c.x, y + 20.f };
		for (float r : { 22.f, 15.f }) {
			std::vector<glm::vec2> hex;
			for (int k = 0; k <= 6; ++k) {
				const float a = 3.14159265f / 3.f * float(k) + 3.14159265f / 6.f;
				hex.push_back(m + r * glm::vec2(std::cos(a), std::sin(a)));
			}
			p.polyline(hex, r > 20.f ? ui::cyan : ui::withAlpha(ui::cyan, 0.45f), r > 20.f ? 2.f : 1.f);
		}
		p.circle(m, 4.f, ui::cyan);
		y += 48.f;
	}
	const float tw = p.textWidth("C Y B E R   R A N G E R S");
	p.text({ b.x0, y, b.x1, y + 30.f }, "C Y B E R   R A N G E R S", ui::cyan, fx::Align::Center);
	p.rect({ b.x0 + 30.f, y + 15.f, c.x - tw * 0.5f - 16.f, y + 16.f }, ui::edge);
	p.rect({ c.x + tw * 0.5f + 16.f, y + 15.f, b.x1 - 30.f, y + 16.f }, ui::edge);
	y += 40.f;
	p.text({ b.x0, y, b.x1, y + 18.f }, "The Purger swarms are eating the Hypernet one subnet at a time.", ui::dim, fx::Align::Center, true);
	y += 18.f;
	p.text({ b.x0, y, b.x1, y + 18.f }, "The Coalition needs Rangers. Plug in.", ui::dim, fx::Align::Center, true);
	y += 40.f;

	const fx::Box col{ c.x - 170.f, y, c.x + 170.f, b.y1 };
	auto big = [&](const std::string& label, bool enabled, bool accent) {
		const bool hit = button(p, { col.x0, y, col.x1, y + 36.f }, label, enabled, accent);
		y += 46.f;
		return hit;
	};
	if (last) {
		const std::string label = "CONTINUE:  " + last->info.handle + ", cycle " + std::to_string(last->info.cycle);
		if (big(label, true, true) && onLoad) onLoad(last->name);
	}
	if (big("NEW CAMPAIGN", true, !last)) openMenu(Menu::NewGame);
	bool any = false;
	for (const Slot& s : slots) any |= s.exists;
	if (big("LOAD CAMPAIGN", any, false)) openMenu(Menu::Load);
#ifndef __EMSCRIPTEN__
	if (big("QUIT", true, false) && onQuit) onQuit();	// a browser tab closes itself
#endif
	p.text({ b.x0, b.y1 - 30.f, b.x1, b.y1 - 12.f }, touch ? "Drag to pan, pinch to zoom, hold a subnet to fly there."
		      : "In the game, Esc opens the menu. F5 saves, F9 loads the quick save.", ui::dim,
		fx::Align::Center, true);
}

void Hud::newGameScreen(fx::Painter& p, const fx::Box& area)
{
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const fx::Box b{ c.x - 320.f, c.y - 230.f, c.x + 320.f, c.y + 230.f };
	p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
	panel(p, b, "New campaign");
	const fx::Box in = b.inset(24.f);
	float y = b.y0 + 46.f;
	auto label = [&](const char* text) {
		p.text(row(in, y, 18.f), text, ui::label, fx::Align::Left, true);
		y += 22.f;
	};

	label("Ranger handle");
	field(p, { in.x0, y, in.x1 - 130.f, y + 32.f }, form.handle, "You (type a handle)", form.focus == 0, 0);
	if (button(p, { in.x1 - 120.f, y, in.x1, y + 32.f }, "RANDOM")) {
		std::random_device rd;
		Rng rng(uint64_t(rd()) << 32 ^ rd());
		form.handle = randomHandle(rng);
		form.focus = 0;
	}
	y += 46.f;

	label("Network seed");
	field(p, { in.x0, y, in.x1 - 130.f, y + 32.f }, form.seed, "1", form.focus == 1, 1);
	if (button(p, { in.x1 - 120.f, y, in.x1, y + 32.f }, "REROLL")) {
		std::random_device rd;
		form.seed = std::to_string((uint64_t(rd()) << 20 ^ rd()) % 1000000000ull);
		form.focus = 1;
	}
	y += 40.f;
	p.text(row(in, y, 16.f), "The same seed and choices make the same network.", ui::dim, fx::Align::Left, true);
	y += 30.f;

	label("Network size");
	const int n = choice(p, { in.x0, y, in.x1, y + 32.f }, { "SMALL", "STANDARD", "LARGE" }, int(form.network));
	if (n >= 0) form.network = NetworkSize(n);
	y += 38.f;
	p.text(row(in, y, 16.f), sizeNote(form.network), ui::dim, fx::Align::Left, true);
	y += 30.f;

	label("Purger pressure");
	const int pr = choice(p, { in.x0, y, in.x1, y + 32.f }, { "LOW", "STANDARD", "HIGH" }, int(form.pressure));
	if (pr >= 0) form.pressure = Pressure(pr);
	y += 38.f;
	const auto [start, campaign] = pressureNote(form.pressure);
	p.text(row(in, y, 16.f), start, ui::dim, fx::Align::Left, true);
	if (!campaign.empty()) p.text(row(in, y + 17.f, 16.f), campaign, ui::dim, fx::Align::Left, true);

	if (button(p, { in.x0, in.y1 - 36.f, in.x0 + 160.f, in.y1 }, "BACK  [Esc]")) menuBack();
	if (button(p, { in.x1 - 260.f, in.y1 - 36.f, in.x1, in.y1 }, "START CAMPAIGN  [Enter]", true, true) && onStart)
		onStart(formOptions(), formSeed());
}

void Hud::pauseMenu(fx::Painter& p, const fx::Box& area)
{
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const fx::Box b{ c.x - 200.f, c.y - 168.f, c.x + 200.f, c.y + 168.f };
	p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
	panel(p, b, "Menu");
	float y = b.y0 + 44.f;
	const std::string who = m_w.me().name + ", cycle " + std::to_string(m_w.cycle) + ", " + networkSizeName(m_w.options.network) +
		" network, " + pressureName(m_w.options.difficulty) + " pressure";
	p.text({ b.x0, y, b.x1, y + 18.f }, who, ui::dim, fx::Align::Center, true);
	y += 32.f;
	const fx::Box col{ c.x - 140.f, y, c.x + 140.f, b.y1 };
	auto big = [&](const std::string& label, bool accent = false) {
		const bool hit = button(p, { col.x0, y, col.x1, y + 34.f }, label, true, accent);
		y += 44.f;
		return hit;
	};
	if (big("RESUME  [Esc]", true)) menu = Menu::None;
	else if (big("SAVE CAMPAIGN")) openMenu(Menu::Save);
	else if (big("LOAD CAMPAIGN")) openMenu(Menu::Load);
	else if (big("NEW CAMPAIGN")) openMenu(Menu::NewGame);
	else if (big("QUIT TO TITLE")) {
		if (onQuitToTitle) onQuitToTitle();
		else openMenu(Menu::Title);
	}
	p.text({ b.x0, b.y1 - 30.f, b.x1, b.y1 - 12.f }, "Autosaved every cycle. F5 quick save, F9 quick load.", ui::dim, fx::Align::Center,
		true);
}

void Hud::slotsScreen(fx::Painter& p, const fx::Box& area, bool saving)
{
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	std::vector<const Slot*> shown;
	for (const Slot& s : slots)
		if (!saving || (s.name != "autosave" && s.name != "quicksave")) shown.push_back(&s);
	const float rowH = 62.f;
	const float h = 40.f + rowH * float(shown.size()) + (saving ? 62.f : 86.f);
	const fx::Box b{ c.x - 380.f, c.y - h * 0.5f, c.x + 380.f, c.y + h * 0.5f };
	p.roundRect(b, glm::vec4(0.01f, 0.018f, 0.032f, 1.f), 6.f);
	panel(p, b, saving ? "Save campaign" : "Load campaign");
	const fx::Box in = b.inset(20.f);
	float y = b.y0 + 40.f;
	for (const Slot* s : shown) {
		const fx::Box r{ in.x0, y, in.x1, y + rowH - 8.f };
		p.roundRect(r, glm::vec4(0.03f, 0.06f, 0.09f, 1.f), 4.f);
		p.text({ r.x0 + 12.f, r.y0 + 6.f, r.x0 + 130.f, r.y0 + 26.f }, s->label, ui::cyan);
		const fx::Box t{ r.x0 + 140.f, r.y0, r.x1 - 140.f, r.y1 };
		if (!s->exists) {
			p.text({ t.x0, r.y0 + 6.f, t.x1, r.y0 + 26.f }, "empty", ui::dim);
		} else if (!s->error.empty()) {
			p.text({ t.x0, r.y0 + 6.f, t.x1, r.y0 + 26.f }, "does not load", ui::warn);
			p.text({ t.x0, r.y0 + 28.f, t.x1, r.y0 + 46.f }, s->error, ui::dim, fx::Align::Left, true);
		} else {
			const SaveInfo& i = s->info;
			std::string line = i.handle + ",  level " + std::to_string(i.level) + ",  cycle " + std::to_string(i.cycle) + ",  " +
				thousands(i.score) + " pts";
			if (i.ending != Ending::None) line += ",  war over";
			p.text({ t.x0, r.y0 + 6.f, t.x1, r.y0 + 26.f }, line, ui::text);
			const std::string sub = std::string(networkSizeName(i.network)) + " network, " + pressureName(i.difficulty) +
				" pressure, seed " + std::to_string(i.seed) + (i.savedAt > 0 ? ".  Saved " + when(i.savedAt) : std::string());
			p.text({ t.x0, r.y0 + 28.f, t.x1, r.y0 + 46.f }, sub, ui::dim, fx::Align::Left, true);
		}
		const fx::Box btn{ r.x1 - 128.f, r.y0 + 10.f, r.x1 - 10.f, r.y1 - 10.f };
		if (saving) {
			if (button(p, btn, s->exists ? "OVERWRITE" : "SAVE", true, !s->exists) && onSave) onSave(s->name);
		} else if (button(p, btn, "LOAD", s->exists && s->error.empty(), true) && onLoad) {
			onLoad(s->name);
		}
		y += rowH;
	}
	if (!saving && !saveDir.empty())
		p.text({ in.x0, in.y1 - 64.f, in.x1, in.y1 - 46.f }, "Saves live in " + saveDir, ui::dim, fx::Align::Left, true);
	if (button(p, { c.x - 90.f, in.y1 - 36.f, c.x + 90.f, in.y1 }, "BACK  [Esc]")) menuBack();
}

} // namespace cr
