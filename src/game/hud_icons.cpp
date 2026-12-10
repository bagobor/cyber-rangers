#include "game/hud_icons.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cr {

namespace {

constexpr float kPi = 3.14159265f;

/// Points around a circle (or an arc from a0 to a1 radians), y down.
std::vector<glm::vec2> arc(glm::vec2 c, float r, float a0, float a1, int n)
{
	std::vector<glm::vec2> pts;
	for (int i = 0; i <= n; ++i) {
		const float a = a0 + (a1 - a0) * float(i) / float(n);
		pts.push_back(c + r * glm::vec2(std::cos(a), std::sin(a)));
	}
	return pts;
}

/// A regular polygon, closed: `k` corners, the first at angle `a0`.
std::vector<glm::vec2> poly(glm::vec2 c, float r, int k, float a0)
{
	return arc(c, r, a0, a0 + 2.f * kPi, k);
}

} // namespace

void ring(fx::Painter& p, glm::vec2 c, float r, const glm::vec4& color, float width)
{
	p.polyline(arc(c, r, 0.f, 2.f * kPi, std::clamp(int(r * 1.6f), 12, 40)), color, width);
}

void drawIcon(fx::Painter& p, Icon icon, glm::vec2 c, float size, const glm::vec4& col)
{
	const float u = size / 16.f;
	const float w = std::max(1.2f, size / 11.f);
	auto P = [&](float x, float y) { return c + u * glm::vec2(x, y); };
	auto L = [&](float x0, float y0, float x1, float y1) { p.line(P(x0, y0), P(x1, y1), col, w); };
	auto PL = [&](std::initializer_list<glm::vec2> pts) {
		std::vector<glm::vec2> v;
		for (glm::vec2 q : pts) v.push_back(P(q.x, q.y));
		p.polyline(v, col, w);
	};
	auto T = [&](float ax, float ay, float bx, float by, float cx, float cy) { p.triangle(P(ax, ay), P(bx, by), P(cx, cy), col); };
	auto R = [&](float x, float y, float r) { ring(p, P(x, y), r * u, col, w); };
	auto D = [&](float x, float y, float r) { p.circle(P(x, y), r * u, col); };
	auto F = [&](float x0, float y0, float x1, float y1) { p.rect({ c.x + x0 * u, c.y + y0 * u, c.x + x1 * u, c.y + y1 * u }, col); };
	auto POLY = [&](float x, float y, float r, int k, float a0) { p.polyline(poly(P(x, y), r * u, k, a0), col, w); };
	// a Ranger's rig seen from above: an arrowhead with a notch
	auto rig = [&](float x, float y, float s) {
		T(x, y - 7.f * s, x + 6.f * s, y + 6.f * s, x, y + 3.f * s);
		T(x, y - 7.f * s, x, y + 3.f * s, x - 6.f * s, y + 6.f * s);
	};
	auto lock = [&](bool open) {
		F(-5.5f, -1.f, 5.5f, 7.f);
		const std::vector<glm::vec2> shackle = arc(P(open ? 3.5f : 0.f, -2.f), 3.5f * u, kPi, 2.f * kPi, 10);
		p.polyline(shackle, col, w);
		L(open ? 7.f : 3.5f, -2.f, open ? 7.f : 3.5f, -1.f);
		if (!open) L(-3.5f, -2.f, -3.5f, -1.f);
	};

	switch (icon) {
	case Icon::Cycle:	// a clock
		R(0, 0, 6.5f);
		L(0, 0, 0, -4.f);
		L(0, 0, 3.f, 1.5f);
		break;
	case Icon::Credits:	// a data crystal
		PL({ { 0, -7 }, { 6, 0 }, { 0, 7 }, { -6, 0 }, { 0, -7 } });
		p.diamond(c, 3.f * u, col);
		break;
	case Icon::Hull:	// a shield
		PL({ { -6, -6 }, { 0, -7.5f }, { 6, -6 }, { 6, 0 }, { 0, 7 }, { -6, 0 }, { -6, -6 } });
		break;
	case Icon::Hold:	// a crate
		PL({ { -6, -4 }, { 6, -4 }, { 6, 6 }, { -6, 6 }, { -6, -4 } });
		L(-6, -1, 6, -1);
		L(-2, -1, -2, 2);
		L(2, -1, 2, 2);
		L(-2, 2, 2, 2);
		break;
	case Icon::Wing:	// three rigs in a vee
		rig(0, -2, 0.55f);
		rig(-5, 4, 0.45f);
		rig(5, 4, 0.45f);
		break;
	case Icon::Rank:	// two chevrons
		PL({ { -6, 0 }, { 0, -5 }, { 6, 0 } });
		PL({ { -6, 6 }, { 0, 1 }, { 6, 6 } });
		break;
	case Icon::Score:	// a star
	{
		std::vector<glm::vec2> s;
		for (int k = 0; k <= 10; ++k) {
			const float a = -kPi * 0.5f + kPi * 0.2f * float(k);
			s.push_back(c + u * (k % 2 ? 3.f : 7.5f) * glm::vec2(std::cos(a), std::sin(a)));
		}
		p.polyline(s, col, w);
		break;
	}
	case Icon::Research:
	case Icon::RnD:	// a flask
		PL({ { -2, -7 }, { -2, -2 }, { -6.5f, 6 }, { 6.5f, 6 }, { 2, -2 }, { 2, -7 } });
		L(-3.5f, -7, 3.5f, -7);
		T(-4.8f, 3, 4.8f, 3, 6.5f, 6);
		T(-4.8f, 3, 6.5f, 6, -6.5f, 6);
		break;
	case Icon::Debt:	// a coin with a minus
		R(0, 0, 6.5f);
		L(-3.5f, 0, 3.5f, 0);
		break;
	case Icon::Fragment:	// a jagged shard
		T(-1, -7, 5, 1, -2, 7);
		T(-1, -7, -2, 7, -5, -1);
		break;
	case Icon::Level:	// an up chevron over a bar
		PL({ { -6, 1 }, { 0, -5 }, { 6, 1 } });
		L(-6, 6, 6, 6);
		break;
	case Icon::Menu:	// three lines
		L(-6, -4.5f, 6, -4.5f);
		L(-6, 0, 6, 0);
		L(-6, 4.5f, 6, 4.5f);
		break;
	case Icon::Daemon:	// a security eye
		PL({ { -7, 0 }, { -3.5f, -4 }, { 3.5f, -4 }, { 7, 0 }, { 3.5f, 4 }, { -3.5f, 4 }, { -7, 0 } });
		D(0, 0, 2.2f);
		break;
	case Icon::Ranger:
	case Icon::Rig:
		rig(0, 0, 1.f);
		break;
	case Icon::Player:	// your rig, ringed
		rig(0, 0.5f, 0.7f);
		R(0, 0, 7.5f);
		break;
	case Icon::Swarm:	// a cluster of spores
		D(-3.2f, -2.2f, 2.8f);
		D(3.2f, -2.2f, 2.8f);
		D(0, 3.4f, 2.8f);
		L(-6.5f, -5, -4.5f, -3.5f);
		L(6.5f, -5, 4.5f, -3.5f);
		L(0, 7.5f, 0, 5.5f);
		break;
	case Icon::BlackHat:	// a hat
		F(-7, 2.5f, 7, 4.5f);
		T(-4.5f, -4, 4.5f, -4, 4.5f, 2.5f);
		T(-4.5f, -4, 4.5f, 2.5f, -4.5f, 2.5f);
		break;
	case Icon::Hub:	// the subnet hex with its core
		POLY(0, 0, 7, 6, kPi / 6.f);
		D(0, 0, 2.2f);
		break;
	case Icon::Darknet:	// a hex with a slash
		POLY(0, 0, 7, 6, kPi / 6.f);
		L(-3.5f, 3.5f, 3.5f, -3.5f);
		break;
	case Icon::Clinic:	// a cross
		F(-1.8f, -6.5f, 1.8f, 6.5f);
		F(-6.5f, -1.8f, 6.5f, 1.8f);
		break;
	case Icon::RangerNode:	// a rig on a pad
		rig(0, -1, 0.7f);
		L(-6.5f, 6, 6.5f, 6);
		break;
	case Icon::Exchange:	// arrows both ways
		L(-6, -2.5f, 6, -2.5f);
		PL({ { 3, -5.5f }, { 6, -2.5f }, { 3, 0.5f } });
		L(-6, 2.5f, 6, 2.5f);
		PL({ { -3, -0.5f }, { -6, 2.5f }, { -3, 5.5f } });
		break;
	case Icon::Market:	// rising bars
		F(-6, 1, -3, 6.5f);
		F(-1.5f, -2.5f, 1.5f, 6.5f);
		F(3, -6.5f, 6, 6.5f);
		break;
	case Icon::Shop:	// a gear
		R(0, 0, 4.f);
		for (int k = 0; k < 6; ++k) {
			const float a = kPi / 3.f * float(k);
			const glm::vec2 d{ std::cos(a), std::sin(a) };
			p.line(c + d * (4.f * u), c + d * (7.f * u), col, w * 1.5f);
		}
		break;
	case Icon::Jobs:	// a contract sheet
		PL({ { -5, -7 }, { 3, -7 }, { 5, -5 }, { 5, 7 }, { -5, 7 }, { -5, -7 } });
		L(-2.5f, -3, 2.5f, -3);
		L(-2.5f, 0, 2.5f, 0);
		L(-2.5f, 3, 1, 3);
		break;
	case Icon::Trace:
	case Icon::Range:	// cross hairs
		R(0, 0, 5);
		L(0, -7.5f, 0, -3);
		L(0, 3, 0, 7.5f);
		L(-7.5f, 0, -3, 0);
		L(3, 0, 7.5f, 0);
		break;
	case Icon::Bank:	// columns under a roof
		T(-7, -3, 0, -7.5f, 7, -3);
		F(-5.5f, -2, -3.5f, 4.5f);
		F(-1, -2, 1, 4.5f);
		F(3.5f, -2, 5.5f, 4.5f);
		F(-7, 5.5f, 7, 7);
		break;
	case Icon::Tokens:	// a coin on a coin
		R(-1.5f, 1.5f, 5);
		R(1.5f, -1.5f, 5);
		break;
	case Icon::Laser:	// a beam from a muzzle
		F(-7, -1, 1, 1);
		D(4, 0, 2.5f);
		L(4, -6, 4, -4);
		L(4, 4, 4, 6);
		L(7, 0, 7.5f, 0);
		break;
	case Icon::Frag:
	case Icon::Splash:	// a burst
		for (int k = 0; k < 8; ++k) {
			const float a = kPi / 4.f * float(k);
			const glm::vec2 d{ std::cos(a), std::sin(a) };
			p.line(c + d * (2.5f * u), c + d * ((k % 2 ? 5.f : 7.5f) * u), col, w);
		}
		break;
	case Icon::Bomb:	// a bomb with a fuse
		D(-1, 1.5f, 5);
		PL({ { 2.5f, -2.5f }, { 4.5f, -5.5f }, { 7, -6 } });
		break;
	case Icon::Module:
	case Icon::Slots:	// a chip with pins
		PL({ { -4.5f, -4.5f }, { 4.5f, -4.5f }, { 4.5f, 4.5f }, { -4.5f, 4.5f }, { -4.5f, -4.5f } });
		F(-2, -2, 2, 2);
		for (float t : { -2.5f, 0.f, 2.5f }) {
			L(t, -7, t, -4.5f);
			L(t, 4.5f, t, 7);
			L(-7, t, -4.5f, t);
			L(4.5f, t, 7, t);
		}
		break;
	case Icon::Relic:	// a cut gem
		PL({ { -6, -2 }, { -3, -6 }, { 3, -6 }, { 6, -2 }, { 0, 7 }, { -6, -2 } });
		L(-6, -2, 6, -2);
		L(-3, -6, -1.5f, -2);
		L(3, -6, 1.5f, -2);
		L(-1.5f, -2, 0, 7);
		L(1.5f, -2, 0, 7);
		break;
	case Icon::Chassis:	// a hull outline from above
		PL({ { 0, -7.5f }, { 4, -1 }, { 7, 5 }, { 0, 3 }, { -7, 5 }, { -4, -1 }, { 0, -7.5f } });
		break;
	case Icon::Damage:	// a bolt
		T(1.5f, -8, -4.5f, 1, 0.5f, 1);
		T(-0.5f, -1, 4.5f, -1, -1.5f, 8);
		break;
	case Icon::Accuracy:	// a target
		R(0, 0, 6.5f);
		R(0, 0, 3.2f);
		D(0, 0, 1.2f);
		break;
	case Icon::Speed:	// a double chevron
		PL({ { -6, -5 }, { -1, 0 }, { -6, 5 } });
		PL({ { 0, -5 }, { 5, 0 }, { 0, 5 } });
		break;
	case Icon::Firewall:	// bricks
		PL({ { -7, -5 }, { 7, -5 }, { 7, 5 }, { -7, 5 }, { -7, -5 } });
		L(-7, 0, 7, 0);
		L(-1, -5, -1, 0);
		L(3, 0, 3, 5);
		L(-4.5f, 0, -4.5f, 5);
		break;
	case Icon::Mounts:	// a gun pylon
		F(-1.2f, -7, 1.2f, 2);
		F(-5, 2, 5, 6);
		break;
	case Icon::Homing:	// a curved arrow
	{
		p.polyline(arc(P(0, 2), 5.5f * u, kPi, 1.9f * kPi, 10), col, w);
		const glm::vec2 tip = P(0, 2) + 5.5f * u * glm::vec2(std::cos(1.9f * kPi), std::sin(1.9f * kPi));
		p.line(tip, tip + u * glm::vec2(-3.5f, -0.5f), col, w);
		p.line(tip, tip + u * glm::vec2(0.5f, 3.5f), col, w);
		break;
	}
	case Icon::Wear:	// a wrench
		L(-5, 5, 2, -2);
		p.polyline(arc(P(3.5f, -3.5f), 3.2f * u, kPi * 0.25f, kPi * 1.75f, 10), col, w);
		break;
	case Icon::Energy:	// a charged cell
		PL({ { -6, -4 }, { 5, -4 }, { 5, 4 }, { -6, 4 }, { -6, -4 } });
		F(5, -1.8f, 7, 1.8f);
		F(-4, -2, -2, 2);
		F(-1, -2, 1, 2);
		break;
	case Icon::Core:	// a reactor: a hex shell round a glowing heart
		POLY(0, 0, 7.f, 6, kPi / 6.f);
		POLY(0, 0, 3.2f, 12, 0.f);
		F(-1.2f, -1.2f, 1.2f, 1.2f);
		break;
	case Icon::Turn: {	// a curved arrow, most of the way round
		std::vector<glm::vec2> pts;
		for (int k = 0; k <= 10; ++k) {
			const float a = -0.5f * kPi + 1.5f * kPi * float(k) / 10.f;
			pts.push_back(P(5.5f * std::cos(a), 5.5f * std::sin(a)));
		}
		p.polyline(pts, col, w);
		T(-5.5f, -3.f, -8.5f, 1.5f, -2.5f, 1.5f);
		break;
	}
	case Icon::Arc: {	// a gun's firing arc: a wedge out from the rig
		L(0, 6, -6, -3);
		L(0, 6, 6, -3);
		std::vector<glm::vec2> pts;
		for (int k = 0; k <= 8; ++k) {
			const float a = -0.5f * kPi - 0.59f + 1.18f * float(k) / 8.f;
			pts.push_back(P(10.8f * std::cos(a), 6.f + 10.8f * std::sin(a)));
		}
		p.polyline(pts, col, w);
		D(0, 6, 1.4f);
		break;
	}
	case Icon::Clean:
	case Icon::Liberated:	// a tick
		PL({ { -6, 0 }, { -2, 5 }, { 6, -5 } });
		break;
	case Icon::Infected:	// a virus
		D(0, 0, 3.5f);
		for (int k = 0; k < 6; ++k) {
			const float a = kPi / 3.f * float(k) + kPi / 6.f;
			const glm::vec2 d{ std::cos(a), std::sin(a) };
			p.line(c + d * (3.f * u), c + d * (6.f * u), col, w);
			p.circle(c + d * (6.5f * u), 1.2f * u, col);
		}
		break;
	case Icon::Quarantined:
		lock(false);
		break;
	case Icon::Kill:	// crossed blades
		L(-6, -6, 6, 6);
		L(6, -6, -6, 6);
		L(-6, 2.5f, -2.5f, 6);
		L(6, 2.5f, 2.5f, 6);
		break;
	case Icon::Route:	// dots along a path
		D(-6, 4, 1.8f);
		D(0, -1, 1.8f);
		D(6, -5, 1.8f);
		L(-6, 4, 0, -1);
		L(0, -1, 6, -5);
		break;
	case Icon::Jump:	// an arrow out of a hex
		L(-6, 6, 4, -4);
		PL({ { -1, -5 }, { 5, -5 }, { 5, 1 } });
		break;
	case Icon::Rift:	// stacked rings
		p.polyline(arc(P(0, -4), 6.f * u, 0.f, 2.f * kPi, 18), col, w);
		p.polyline(arc(P(0, 0), 4.5f * u, 0.f, 2.f * kPi, 16), col, w);
		D(0, 3.5f, 1.6f);
		break;
	case Icon::Warden:	// a crowned eye
		PL({ { -7, 2 }, { -3.5f, -1.5f }, { 3.5f, -1.5f }, { 7, 2 }, { 3.5f, 5.5f }, { -3.5f, 5.5f }, { -7, 2 } });
		D(0, 2, 1.8f);
		PL({ { -5, -3.5f }, { -5, -7 }, { -2, -4.5f }, { 0, -7.5f }, { 2, -4.5f }, { 5, -7 }, { 5, -3.5f } });
		break;
	case Icon::Info:	// an i
		R(0, 0, 6.5f);
		D(0, -3.2f, 1.1f);
		L(0, -0.5f, 0, 3.8f);
		break;
	case Icon::Undock:	// out of the box
		PL({ { -2, -6 }, { -6, -6 }, { -6, 6 }, { -2, 6 } });
		L(-2, 0, 6.5f, 0);
		PL({ { 3.5f, -3 }, { 6.5f, 0 }, { 3.5f, 3 } });
		break;
	case Icon::Dock:	// into the box
		PL({ { 2, -6 }, { 6, -6 }, { 6, 6 }, { 2, 6 } });
		L(-6.5f, 0, 2.5f, 0);
		PL({ { -0.5f, -3 }, { 2.5f, 0 }, { -0.5f, 3 } });
		break;
	case Icon::Packets:	// three data cubes adrift
		for (glm::vec2 q : { glm::vec2(-3.5f, -3.f), glm::vec2(3.5f, -4.5f), glm::vec2(0.5f, 3.5f) }) {
			PL({ { q.x - 2.6f, q.y - 2.6f }, { q.x + 2.6f, q.y - 2.6f }, { q.x + 2.6f, q.y + 2.6f }, { q.x - 2.6f, q.y + 2.6f },
				{ q.x - 2.6f, q.y - 2.6f } });
			D(q.x, q.y, 0.9f);
		}
		break;
	case Icon::Carrier:	// a mothership from above: a long hull, a bay mouth, a shield arc
		PL({ { -7, -2.5f }, { 4, -2.5f }, { 7, 0 }, { 4, 2.5f }, { -7, 2.5f }, { -7, -2.5f } });
		L(-7, 0, -3, 0);
		p.polyline(arc(P(0, 0), 8.f * u, -0.8f * kPi, -0.2f * kPi, 10), col, w);
		break;
	case Icon::CarrierCore:	// a cut crystal with a lit heart
		PL({ { 0, -7.5f }, { 5, -2.5f }, { 3, 6.5f }, { -3, 6.5f }, { -5, -2.5f }, { 0, -7.5f } });
		L(-5, -2.5f, 5, -2.5f);
		D(0, 1.5f, 1.8f);
		break;
	case Icon::Blueprint:	// a sheet with a drawn part
		PL({ { -5.5f, -7 }, { 3, -7 }, { 5.5f, -4.5f }, { 5.5f, 7 }, { -5.5f, 7 }, { -5.5f, -7 } });
		POLY(0, 1, 3.f, 6, 0.f);
		D(0, 1, 0.9f);
		break;
	case Icon::Corruption:	// a rig's square breaking into stray pixels
		PL({ { -1, -6.5f }, { -6.5f, -6.5f }, { -6.5f, 6.5f }, { 1, 6.5f } });
		PL({ { -6.5f, -1 }, { 0.5f, -1 }, { 0.5f, 6.5f } });
		p.rect({ c.x + 2.f * u, c.y - 7.f * u, c.x + 4.5f * u, c.y - 4.5f * u }, col);
		p.rect({ c.x + 4.5f * u, c.y - 2.f * u, c.x + 7.f * u, c.y + 0.5f * u }, col);
		p.rect({ c.x + 3.f * u, c.y + 3.f * u, c.x + 5.f * u, c.y + 5.f * u }, col);
		p.rect({ c.x - 4.5f * u, c.y - 4.5f * u, c.x - 2.5f * u, c.y - 2.5f * u }, col);
		break;
	case Icon::Count:
		break;
	}
}

glm::vec4 goodColor(Good g)
{
	switch (g) {
	case Good::Bandwidth: return { 0.35f, 0.85f, 1.f, 1.f };
	case Good::MedAlgos: return { 0.4f, 1.f, 0.6f, 1.f };
	case Good::Blueprints: return { 0.45f, 0.62f, 1.f, 1.f };
	case Good::LuxurySims: return { 1.f, 0.52f, 0.85f, 1.f };
	case Good::Compute: return { 1.f, 0.66f, 0.3f, 1.f };
	case Good::Firmware: return { 0.76f, 0.82f, 0.9f, 1.f };
	case Good::ZeroDays: return { 1.f, 0.35f, 0.3f, 1.f };
	case Good::NeuralStims: return { 0.78f, 0.5f, 1.f, 1.f };
	}
	return { 1.f, 1.f, 1.f, 1.f };
}

void drawGood(fx::Painter& p, Good g, glm::vec2 c, float size, bool dim)
{
	glm::vec4 col = goodColor(g);
	if (dim) col = glm::mix(col, glm::vec4(0.4f, 0.48f, 0.55f, 1.f), 0.6f);
	const float h = size * 0.5f;
	p.roundRect({ c.x - h, c.y - h, c.x + h, c.y + h }, glm::vec4(glm::vec3(col) * 0.16f, 0.95f), size * 0.18f,
		glm::vec4(glm::vec3(col) * 0.7f, 0.9f), 1.f);

	// the glyph, on the usual 16-unit square, a little inside the tile
	const float u = size * 0.68f / 16.f;
	const float w = std::max(1.2f, size / 14.f);
	auto P = [&](float x, float y) { return c + u * glm::vec2(x, y); };
	auto L = [&](float x0, float y0, float x1, float y1) { p.line(P(x0, y0), P(x1, y1), col, w); };
	auto PL = [&](std::initializer_list<glm::vec2> pts) {
		std::vector<glm::vec2> v;
		for (glm::vec2 q : pts) v.push_back(P(q.x, q.y));
		p.polyline(v, col, w);
	};
	auto D = [&](float x, float y, float r) { p.circle(P(x, y), r * u, col); };
	switch (g) {
	case Good::Bandwidth:	// a signal
		for (float r : { 3.f, 6.2f, 9.4f }) p.polyline(arc(P(0, 5.5f), r * u, -kPi * 0.78f, -kPi * 0.22f, 12), col, w);
		D(0, 5.5f, 1.7f);
		break;
	case Good::MedAlgos:	// a double helix
	{
		std::vector<glm::vec2> a, b;
		for (int k = 0; k <= 16; ++k) {
			const float y = -7.f + 14.f * float(k) / 16.f;
			const float x = 4.2f * std::sin(y * 0.5f);
			a.push_back(P(x, y));
			b.push_back(P(-x, y));
		}
		p.polyline(a, col, w);
		p.polyline(b, col, w);
		for (float y : { -5.6f, -1.8f, 1.8f, 5.6f }) {
			const float x = 4.2f * std::sin(y * 0.5f);
			p.line(P(x, y), P(-x, y), glm::vec4(glm::vec3(col), 0.6f), w);
		}
		break;
	}
	case Good::Blueprints:	// a drawing on a grid
		PL({ { -7, -6 }, { 7, -6 }, { 7, 6 }, { -7, 6 }, { -7, -6 } });
		for (float t : { -2.3f, 2.3f }) {
			p.line(P(t, -6), P(t, 6), glm::vec4(glm::vec3(col), 0.35f), 1.f);
			p.line(P(-7, t), P(7, t), glm::vec4(glm::vec3(col), 0.35f), 1.f);
		}
		PL({ { -4.5f, 3.5f }, { -4.5f, -1 }, { 0, -3.5f }, { 4.5f, -3.5f } });
		ring(p, P(2.5f, 1.5f), 2.f * u, col, w);
		break;
	case Good::LuxurySims:	// a sim headset
		PL({ { -7.5f, -3.5f }, { 7.5f, -3.5f }, { 7.5f, 3.5f }, { 2, 3.5f }, { 0, 1.5f }, { -2, 3.5f }, { -7.5f, 3.5f }, { -7.5f, -3.5f } });
		D(-3.8f, 0, 1.9f);
		D(3.8f, 0, 1.9f);
		L(-5, -6.5f, 5, -6.5f);
		L(-5, -6.5f, -6.5f, -3.5f);
		L(5, -6.5f, 6.5f, -3.5f);
		break;
	case Good::Compute:	// a rack of servers
		for (float y : { -7.f, -1.75f, 3.5f }) {
			PL({ { -6.5f, y }, { 6.5f, y }, { 6.5f, y + 3.5f }, { -6.5f, y + 3.5f }, { -6.5f, y } });
			D(3.8f, y + 1.75f, 0.9f);
			L(-4.5f, y + 1.75f, 0.5f, y + 1.75f);
		}
		break;
	case Good::Firmware:	// a ROM chip
		PL({ { -4.5f, -7 }, { -1.5f, -7 } });
		p.polyline(arc(P(0, -7), 1.5f * u, 0.f, kPi, 8), col, w);
		PL({ { 1.5f, -7 }, { 4.5f, -7 }, { 4.5f, 7 }, { -4.5f, 7 }, { -4.5f, -7 } });
		for (float y : { -4.2f, -1.4f, 1.4f, 4.2f }) {
			L(-7.5f, y, -4.5f, y);
			L(4.5f, y, 7.5f, y);
		}
		break;
	case Good::ZeroDays:	// a bug
		D(0, 1.8f, 3.9f);
		D(0, -3.8f, 2.3f);
		for (float y : { -0.5f, 2.f, 4.5f }) {
			L(-3.5f, y, -7, y - 1.5f);
			L(3.5f, y, 7, y - 1.5f);
		}
		L(-1, -5.5f, -3.5f, -8);
		L(1, -5.5f, 3.5f, -8);
		break;
	case Good::NeuralStims:	// a neuron
		D(0, 0, 2.6f);
		for (int k = 0; k < 5; ++k) {
			const float a = -kPi * 0.5f + 2.f * kPi / 5.f * float(k);
			const glm::vec2 d{ std::cos(a), std::sin(a) };
			const glm::vec2 e = P(0, 0) + d * (6.f * u);
			p.line(P(0, 0) + d * (2.f * u), e, col, w);
			for (float s : { -0.6f, 0.6f }) {
				const glm::vec2 f{ std::cos(a + s), std::sin(a + s) };
				p.line(e, e + f * (2.4f * u), col, w);
			}
		}
		break;
	}
}

glm::vec4 salvageColor(Salvage s)
{
	switch (s) {
	case Salvage::HeaderScrap: return { 0.55f, 0.72f, 0.74f, 1.f };
	case Salvage::OrphanKeys: return { 1.f, 0.82f, 0.3f, 1.f };
	case Salvage::FirmwareShards: return { 0.4f, 1.f, 0.55f, 1.f };
	case Salvage::GhostFrames: return { 0.8f, 0.52f, 1.f, 1.f };
	}
	return { 1.f, 1.f, 1.f, 1.f };
}

void drawSalvage(fx::Painter& p, Salvage s, glm::vec2 c, float size, bool dim)
{
	glm::vec4 col = salvageColor(s);
	if (dim) col = glm::mix(col, glm::vec4(0.4f, 0.48f, 0.55f, 1.f), 0.6f);
	const float h = size * 0.5f;
	// salvage sits on a chamfered tile, so it never reads as a market good
	const float k = size * 0.22f;
	const glm::vec4 fill(glm::vec3(col) * 0.14f, 0.95f);
	p.rect({ c.x - h + k, c.y - h, c.x + h, c.y + h - k }, fill);
	p.rect({ c.x - h, c.y - h + k, c.x + h - k, c.y + h }, fill);
	p.triangle({ c.x - h, c.y - h + k }, { c.x - h + k, c.y - h }, { c.x - h + k, c.y - h + k }, fill);
	p.triangle({ c.x + h, c.y + h - k }, { c.x + h - k, c.y + h }, { c.x + h - k, c.y + h - k }, fill);
	const glm::vec4 edge(glm::vec3(col) * 0.7f, 0.9f);
	p.polyline({ { c.x - h + k, c.y - h }, { c.x + h, c.y - h }, { c.x + h, c.y + h - k }, { c.x + h - k, c.y + h }, { c.x - h, c.y + h },
		{ c.x - h, c.y - h + k }, { c.x - h + k, c.y - h } }, edge, 1.f);

	const float u = size * 0.66f / 16.f;
	const float w = std::max(1.2f, size / 14.f);
	auto P = [&](float x, float y) { return c + u * glm::vec2(x, y); };
	auto L = [&](float x0, float y0, float x1, float y1) { p.line(P(x0, y0), P(x1, y1), col, w); };
	auto PL = [&](std::initializer_list<glm::vec2> pts) {
		std::vector<glm::vec2> v;
		for (glm::vec2 q : pts) v.push_back(P(q.x, q.y));
		p.polyline(v, col, w);
	};
	auto D = [&](float x, float y, float r) { p.circle(P(x, y), r * u, col); };
	switch (s) {
	case Salvage::HeaderScrap:	// a header torn off its packet
		PL({ { -7, 1.5f }, { -7, -6 }, { 7, -6 }, { 7, 2 }, { 4.5f, 0 }, { 2, 3 }, { -1, 0.5f }, { -4, 3.5f }, { -7, 1.5f } });
		L(-4.5f, -3.f, 4.5f, -3.f);
		L(-4.5f, 5.5f, -1.f, 5.5f);
		L(1.5f, 6.5f, 4.5f, 6.5f);
		break;
	case Salvage::OrphanKeys:	// a key
		p.polyline(arc(P(-3.5f, 0), 3.5f * u, 0.f, 2.f * kPi, 16), col, w);
		L(0, 0, 7.5f, 0);
		L(5, 0, 5, 3);
		L(7.5f, 0, 7.5f, 3.5f);
		break;
	case Salvage::FirmwareShards:	// a chip broken in two
		PL({ { -6, -6 }, { 0, -6 }, { -1.5f, -2 }, { 1, 1 }, { -1, 6 }, { -6, 6 }, { -6, -6 } });
		PL({ { 2.5f, -6.5f }, { 7, -6.5f }, { 7, 5.5f }, { 1.5f, 5.5f }, { 3.5f, 1 }, { 1, -2.5f }, { 2.5f, -6.5f } });
		for (float y : { -3.f, 0.5f, 3.5f }) L(-8, y, -6, y);
		break;
	case Salvage::GhostFrames:	// a fading head in a frame
		p.polyline(arc(P(0, -1.5f), 4.f * u, kPi, 2.f * kPi, 12), col, w);
		PL({ { -4, -1.5f }, { -4, 6 }, { -2, 4.5f }, { 0, 6 }, { 2, 4.5f }, { 4, 6 }, { 4, -1.5f } });
		D(-1.6f, -1.2f, 0.9f);
		D(1.6f, -1.2f, 0.9f);
		for (float x : { -7.5f, 7.5f }) p.line(P(x, -7), P(x, 7), glm::vec4(glm::vec3(col), 0.4f), 1.f);
		break;
	}
}

float chipWidth(fx::Painter& p, float h, const std::string& text)
{
	const float icon = std::min(h, 16.f);
	return icon + 4.f + (text.empty() ? 0.f : p.textWidth(text, true));
}

float chip(fx::Painter& p, float x, float y, float h, Icon icon, const std::string& text, const glm::vec4& iconColor,
	const glm::vec4& textColor)
{
	const float s = std::min(h, 16.f) - 2.f;
	drawIcon(p, icon, { x + s * 0.5f + 1.f, y + h * 0.5f }, s, iconColor);
	x += s + 6.f;
	if (!text.empty()) {
		p.text({ x, y, x + 400.f, y + h }, text, textColor, fx::Align::Left, true);
		x += p.textWidth(text, true);
	}
	return x;
}

} // namespace cr
