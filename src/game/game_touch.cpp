// Touch input for phones and tablets: the browser build forwards the page's
// touch events here, and headless runs drive them with `touch` and `tap`
// steps. Everything turns into the mouse calls the game already takes.

#include "game/game_app.h"

#include <GLFW/glfw3.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

constexpr float kDragSlop = 10.f;		///< CSS pixels a finger moves before a tap turns into a drag
constexpr float kButtonReach = 14.f;	///< CSS pixels around a button that still hit it
constexpr float kLongPress = 0.5f;		///< seconds a resting finger takes to act as the right button

/// The page's keyboard follows the new-game screen's text fields (index.html).
void showKeyboard([[maybe_unused]] bool on)
{
#ifdef __EMSCRIPTEN__
	EM_ASM({ if (Module.showKeyboard) Module.showKeyboard($0); }, on ? 1 : 0);
#endif
}

} // namespace

void GameApp::noteTouch() { m_lastTouch = glfwGetTime(); }

bool GameApp::mouseFromTouch() const { return m_lastTouch >= 0.0 && glfwGetTime() - m_lastTouch < 1.0; }

void GameApp::touchDown(int id, glm::vec2 p)
{
	m_hud.touch = true;
	TouchState& t = m_touch;
	Finger f;
	f.id = id;
	f.start = f.at = p;

	if (flying()) {
		const auto has = [&](Finger::Role r) {
			return std::any_of(t.fingers.begin(), t.fingers.end(), [&](const Finger& g) { return g.role == r; });
		};
		if (m_hud.overPanel(p)) {
			f.role = Finger::Role::Panel;
			glm::vec2 at = p;
			m_hud.nearButton(p, kButtonReach / m_uiScale, at);
			f.tapAt = at;
			onCursor(at.x, at.y);
			onButton(0, true);
		} else if (p.x < float(m_width) * 0.5f && !has(Finger::Role::MoveStick)) {
			// two sticks whose base sits where the thumb lands: the left half flies the rig,
			// the right half aims the guns and fires
			f.role = Finger::Role::MoveStick;
			m_hud.moveStick = { true, p, p };
		} else if (p.x >= float(m_width) * 0.5f && !has(Finger::Role::AimStick)) {
			f.role = Finger::Role::AimStick;
			m_hud.aimStick = { true, p, p };
		} else {
			f.role = Finger::Role::Second;
		}
		t.fingers.push_back(f);
		return;
	}

	if (t.fingers.empty()) {
		f.role = Finger::Role::Main;
		t.fingers.push_back(f);
		t.held = 0.f;
		if (m_hud.overPanel(p) || m_quest || m_hud.menu != Hud::Menu::None) {
			// over a panel the button shows pressed at once; a drag scrolls instead
			t.mode = TouchState::Mode::Panel;
			t.scrolled = 0.f;
			glm::vec2 at = p;
			m_hud.nearButton(p, kButtonReach / m_uiScale, at);
			t.fingers.back().tapAt = at;
			onCursor(at.x, at.y);
			onButton(0, true);
		} else {
			// on the map or the arena wait: a tap, a drag, a pinch or a long press
			t.mode = TouchState::Mode::Pending;
			onCursor(p.x, p.y);
		}
		return;
	}
	if (t.fingers.size() >= 2) return;
	f.role = Finger::Role::Second;
	t.fingers.push_back(f);
	if (t.mode == TouchState::Mode::Panel) {
		m_ui.pressAt = glm::vec2(-1e4f);	// no click when it lifts
		onButton(0, false);
	}
	const glm::vec2 a = t.fingers[0].at, b = t.fingers[1].at;
	t.mode = TouchState::Mode::Pinch;
	t.spread = glm::length(a - b);
	t.mid = (a + b) * 0.5f;
}

void GameApp::touchMove(int id, glm::vec2 p)
{
	TouchState& t = m_touch;
	const auto it = std::find_if(t.fingers.begin(), t.fingers.end(), [&](const Finger& f) { return f.id == id; });
	if (it == t.fingers.end()) return;
	const glm::vec2 last = it->at;
	it->at = p;

	if (flying()) {
		switch (it->role) {
		case Finger::Role::MoveStick:
		case Finger::Role::AimStick: {
			const bool aim = it->role == Finger::Role::AimStick;
			Hud::Stick& s = aim ? m_hud.aimStick : m_hud.moveStick;
			// the base follows a thumb that slides past full deflection
			const float reach = Hud::kStickReach;
			glm::vec2 d = p - s.from;
			const float len = glm::length(d);
			if (len > reach) {
				s.from += d * ((len - reach) / len);
				d = p - s.from;
			}
			s.at = p;
			const glm::vec2 v = d / reach;
			if (!aim) {
				m_keys.stick = glm::length(v) < 0.15f ? glm::vec2(0.f) : v;
			} else {
				// a small push turns the guns, a firm one fires them
				if (glm::length(v) >= 0.15f) m_keys.aimStick = v;
				m_keys.stickFire = glm::length(v) >= Hud::kFireDeflect;
			}
			break;
		}
		case Finger::Role::Panel: onCursor(p.x, p.y); break;
		default: break;
		}
		return;
	}

	fx::OrbitCamera& camera = m_battle ? m_bview.camera : m_map.camera;
	if (!m_battle && (t.mode == TouchState::Mode::Pinch || t.mode == TouchState::Mode::Pan || t.mode == TouchState::Mode::Pending)) m_map.stopGlide();
	switch (t.mode) {
	case TouchState::Mode::Pinch: {
		if (t.fingers.size() < 2) return;
		const glm::vec2 a = t.fingers[0].at, b = t.fingers[1].at;
		const float spread = glm::length(a - b);
		const glm::vec2 mid = (a + b) * 0.5f;
		if (t.spread > 1.f && spread > 1.f) camera.zoom(std::log(spread / t.spread) / -std::log(0.88f));
		camera.pan(mid.x - t.mid.x, mid.y - t.mid.y, float(m_height));
		clampPan();
		t.spread = spread;
		t.mid = mid;
		return;
	}
	case TouchState::Mode::Pending:
		if (it->role != Finger::Role::Main) return;
		if (glm::length(p - it->start) * m_uiScale < kDragSlop) return;
		t.mode = TouchState::Mode::Pan;
		camera.pan(p.x - it->start.x, p.y - it->start.y, float(m_height));
		clampPan();
		onCursor(p.x, p.y);
		return;
	case TouchState::Mode::Pan:
		if (it->role != Finger::Role::Main) return;
		camera.pan(p.x - last.x, p.y - last.y, float(m_height));
		clampPan();
		onCursor(p.x, p.y);
		return;
	case TouchState::Mode::Panel:
		if (it->role != Finger::Role::Main) return;
		onCursor(p.x, p.y);
		if (glm::length(p - it->start) * m_uiScale >= kDragSlop) m_ui.pressAt = glm::vec2(-1e4f);	// a drag, not a tap
		if (m_ui.pressAt.x < -1e3f) onScroll((p.y - last.y) / 30.f);	// Hud::scroll moves 30 units a step
		return;
	default: return;
	}
}

void GameApp::touchUp(int id, glm::vec2 p)
{
	TouchState& t = m_touch;
	const auto it = std::find_if(t.fingers.begin(), t.fingers.end(), [&](const Finger& f) { return f.id == id; });
	if (it == t.fingers.end()) return;
	const Finger f = *it;
	t.fingers.erase(it);

	if (flying()) {
		switch (f.role) {
		case Finger::Role::MoveStick:
			m_keys.stick = glm::vec2(0.f);
			m_hud.moveStick.on = false;
			break;
		case Finger::Role::AimStick:
			// the guns keep their last direction (m_keys.aimDir) and stop firing
			m_keys.aimStick = glm::vec2(0.f);
			m_keys.stickFire = false;
			m_hud.aimStick.on = false;
			break;
		case Finger::Role::Panel:
			if (glm::length(p - f.start) * m_uiScale < kDragSlop) p = f.tapAt;	// the button it snapped to
			onCursor(p.x, p.y);
			onButton(0, false);
			break;
		default: break;
		}
		return;
	}

	if (f.role != Finger::Role::Main) {
		// the second finger lifted: the pinch ends, the first finger does nothing more
		if (t.mode == TouchState::Mode::Pinch) t.mode = TouchState::Mode::Held;
		return;
	}
	switch (t.mode) {
	case TouchState::Mode::Pending: {
		// a tap: press now, release in two frames, so the HUD sees both
		glm::vec2 at = p;
		m_hud.nearButton(p, kButtonReach / m_uiScale, at);
		onCursor(at.x, at.y);
		onButton(0, true);
		t.release = 2;
		if (m_hud.overButton(at)) t.park = 3;
		break;
	}
	case TouchState::Mode::Panel: {
		const bool tap = m_ui.pressAt.x > -1e3f;
		if (tap) p = f.tapAt;
		onCursor(p.x, p.y);
		onButton(0, false);
		if (tap && m_hud.overButton(p)) t.park = 2;
		// the browser opens its keyboard only inside the touch's own event
		if (tap) {
			const std::string under = m_gui.windowAt(p.x, p.y);
			showKeyboard(newGameShown() && (under == "Handle" || under == "Seed"));
		}
		break;
	}
	default: break;
	}
	if (t.fingers.empty()) t.mode = TouchState::Mode::None;
	else t.mode = TouchState::Mode::Held;	// what is left of a pinch does nothing
}

void GameApp::touchTick(float dt)
{
	TouchState& t = m_touch;
	if (t.release > 0 && --t.release == 0) onButton(0, false);
	if (t.park > 0 && --t.park == 0 && t.fingers.empty()) onCursor(-1e4, -1e4);
	m_keys.bombTap = std::max(0.f, m_keys.bombTap - dt);
	m_keys.fireTap = std::max(0.f, m_keys.fireTap - dt);
	if (flying() || t.mode != TouchState::Mode::Pending || t.fingers.size() != 1) return;
	t.held += dt;
	if (t.held < kLongPress) return;
	// a long press: the right button (jump to a subnet, plot a move)
	t.mode = TouchState::Mode::Held;
	const glm::vec2 p = t.fingers[0].at;
	onCursor(p.x, p.y);
	onButton(1, true);
	onButton(1, false);
}

} // namespace cr
