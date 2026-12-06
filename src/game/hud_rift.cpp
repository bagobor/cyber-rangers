// The HUD inside a Zero-Day Rift, and the rift box in the subnet panel.

#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/fitting.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cr {

namespace {

const glm::vec4 kViolet{ 0.8f, 0.45f, 1.f, 1.f };

std::string clock(float seconds)
{
	const int s = int(std::ceil(std::max(0.f, seconds)));
	char buf[16];
	std::snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
	return buf;
}

glm::vec2 centre(const fx::Box& b) { return { (b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f }; }

} // namespace

float Hud::riftBox(fx::Painter& p, const fx::Box& in, float y)
{
	const int index = riftIn(m_w, selected);
	if (index < 0) return y;
	const Rift& rift = m_w.rifts[size_t(index)];
	const Agent& me = m_w.me();
	const fx::Box box{ in.x0, y, in.x1, y + 98.f };
	const glm::vec4 gc = ui::gradeColor(rift.grade);
	p.roundRect(box, glm::vec4(0.12f, 0.03f, 0.18f, 0.9f), 4.f, ui::withAlpha(gc, 0.7f), 1.f);
	const fx::Box t = box.inset(8.f);
	p.text({ t.x0, t.y0, t.x1, t.y0 + 16.f }, std::string("ZERO-DAY RIFT  grade ") + gradeName(rift.grade), gc, fx::Align::Left, true);
	p.text({ t.x0, t.y0, t.x1, t.y0 + 16.f }, std::to_string(rift.cyclesLeft) + (rift.cyclesLeft == 1 ? " cycle left" : " cycles left"),
		ui::dim, fx::Align::Right, true);
	// how it measures up against the rig, and what it pays
	const int skill = riftSkill(me);
	const std::string risk = riskName(rift.grade, skill);
	const glm::vec4 rc = risk == std::string("easy") ? ui::good : risk == std::string("fair") ? ui::text : risk == std::string("hard") ? ui::warn : ui::bad;
	p.text({ t.x0, t.y0 + 18.f, t.x1, t.y0 + 34.f }, "Risk: " + risk + " for your rig (rig grade " + gradeName(skill) + ")", rc, fx::Align::Left, true);
	const RiftCache cache = riftCache(rift.grade);
	char buf[160];
	if (cache.both)
		std::snprintf(buf, sizeof buf, "Cache: a relic and a Mk %s module, %d credits", cache.moduleMark >= 3 ? "III" : "II", cache.credits);
	else
		std::snprintf(buf, sizeof buf, "Cache: relic %d%%, else a Mk %s module%s", int(cache.relicOdds * 100.f + 0.5f),
			cache.moduleMark >= 3 ? "III" : "II", cache.credits > 0 ? (", " + std::to_string(cache.credits) + " credits").c_str() : "");
	p.text({ t.x0, t.y0 + 34.f, t.x1, t.y0 + 50.f }, buf, ui::dim, fx::Align::Left, true);
	tip({ t.x0, t.y0 + 18.f, t.x1, t.y0 + 50.f },
		"Grades run F to SSS. Higher grades hold tougher daemons and more waves, and pay more shards and a richer cache. "
		"Your rig grade comes from your guns, hull and firewall; new rifts open near it, and the war pushes them up over time.");
	const fx::Box action{ t.x0, t.y1 - 26.f, t.x1, t.y1 };
	const bool here = !me.travelling() && me.subnet == selected;
	if (here) {
		std::string why;
		const bool can = canDive(m_w, &why) && !busy;
		if (button(p, action, can ? "DIVE INTO THE RIFT" : "DIVE  (" + why + ")", can, true) && onDive) onDive();
	} else {
		p.text(action, "Jump here to dive in.", ui::dim, fx::Align::Left, true);
	}
	return box.y1 + 10.f;
}

void Hud::drawStick(fx::Painter& p)
{
	if (!stickOn) return;
	// the base where the thumb came down, the knob where it is now
	ring(p, stickFrom, kStickReach, ui::withAlpha(ui::cyan, 0.35f), 1.5f);
	p.circle(stickFrom, 6.f, ui::withAlpha(ui::cyan, 0.25f));
	glm::vec2 d = stickAt - stickFrom;
	if (glm::length(d) > kStickReach) d *= kStickReach / glm::length(d);
	p.circle(stickFrom + d, 18.f, ui::withAlpha(ui::cyan, 0.3f));
	ring(p, stickFrom + d, 18.f, ui::withAlpha(ui::cyan, 0.8f), 1.5f);
}

void Hud::drawRift(fx::Painter& p, const fx::Box& area)
{
	const RiftRun& r = *rift;
	char buf[160];

	// labels over the big daemons
	if (riftView) {
		for (const RiftEnemy& e : r.enemies) {
			if (!e.active() || e.kind != RiftFoe::Sentinel) continue;
			glm::vec2 at;
			if (!riftView->project(RiftView::toWorld(e.pos + glm::vec2(0.f, -e.radius - 0.6f)), area, at)) continue;
			const float w = 46.f;
			bar(p, { at.x - w * 0.5f, at.y, at.x + w * 0.5f, at.y + 4.f }, e.hp / e.maxHp, foeColor(e.kind));
		}
	}

	// top bar
	const fx::Box top{ area.x0, area.y0, area.x1, area.y0 + 40.f };
	m_panels.push_back(top);
	p.rect(top, glm::vec4(0.03f, 0.01f, 0.05f, 0.92f));
	p.rect({ top.x0, top.y1 - 1.f, top.x1, top.y1 }, ui::withAlpha(kViolet, 0.7f));
	float x = top.x0 + 16.f;
	auto item = [&](const std::string& label, const std::string& value, glm::vec4 c) {
		p.text({ x, top.y0 + 4.f, x + 200.f, top.y0 + 18.f }, label, ui::dim, fx::Align::Left, true);
		p.text({ x, top.y0 + 17.f, x + 200.f, top.y1 - 3.f }, value, c);
		x += std::max(p.textWidth(value), p.textWidth(label, true)) + 28.f;
	};
	const std::string title = std::string("ZERO-DAY RIFT  ") + gradeName(r.grade);
	p.text({ x, top.y0, x + 300.f, top.y1 }, title, ui::gradeColor(r.grade));
	x += p.textWidth(title) + 32.f;
	item("Subnet", m_w.subnets[size_t(r.subnet)].name, ui::text);
	item("Wave", r.exitOpen ? "clear" : r.wave == 0 ? "incoming" : std::to_string(r.wave) + " / " + std::to_string(r.waves), ui::text);
	const int left = int(std::count_if(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.alive; }));
	item("Daemons", std::to_string(left), left ? ui::bad : ui::good);
	item("Shards", thousands(r.shardCredits) + " cr", ui::warn);
	item("Collapse in", clock(r.timeLeft()), r.timeLeft() < 15.f ? ui::bad : ui::text);
	if (riftAutopilot) p.text({ x, top.y0, top.x1 - 16.f, top.y1 }, "AUTOPILOT", ui::cyan, fx::Align::Right);

	// the rig, bottom left
	const fx::Box rb{ area.x0 + 12.f, area.y1 - 140.f, area.x0 + 332.f, area.y1 - 12.f };
	panel(p, rb, "Rig");
	{
		const fx::Box in = rb.inset(10.f);
		float y = rb.y0 + 32.f;
		std::snprintf(buf, sizeof buf, "Hull %d / %d", int(std::ceil(r.hull)), int(r.maxHull));
		const float hp = r.hull / r.maxHull;
		p.text(row(in, y, 14.f), buf, hp > 0.6f ? ui::good : hp > 0.3f ? ui::warn : ui::bad, fx::Align::Left, true);
		bar(p, { in.x0 + 120.f, y + 3.f, in.x1, y + 11.f }, hp, hp > 0.6f ? ui::good : hp > 0.3f ? ui::warn : ui::bad);
		y += 18.f;
		std::snprintf(buf, sizeof buf, "Firewall %d", int(r.firewall));
		p.text(row(in, y, 14.f), buf, ui::cyan, fx::Align::Left, true);
		bar(p, { in.x0 + 120.f, y + 3.f, in.x1, y + 11.f }, r.maxFirewall > 0.f ? r.firewall / r.maxFirewall : 0.f, ui::cyan);
		y += 22.f;
		for (const RiftGun& g : r.guns) {
			if (y + 14.f > in.y1) break;
			const char* key = g.weapon == Weapon::LogicBomb ? "RMB" : "LMB";
			std::snprintf(buf, sizeof buf, "%s %s", weaponSpec(g.weapon).name, tierName(g.tier));
			p.text({ in.x0, y, in.x1 - 120.f, y + 14.f }, buf, ui::text, fx::Align::Left, true);
			p.text({ in.x1 - 116.f, y, in.x1 - 84.f, y + 14.f }, key, ui::dim, fx::Align::Left, true);
			const float reload = (g.weapon == Weapon::LogicBomb ? 2.2f : g.weapon == Weapon::FragPacket ? 0.7f : 0.18f) * r.reloadMul;
			bar(p, { in.x1 - 80.f, y + 4.f, in.x1, y + 10.f }, 1.f - std::max(0.f, g.cooldown) / reload, weaponColor(g.weapon));
			y += 16.f;
		}
	}

	// the controls, bottom right
	const fx::Box cb{ area.x1 - 262.f, area.y1 - 140.f, area.x1 - 12.f, area.y1 - 12.f };
	panel(p, cb, "Controls");
	{
		const fx::Box in = cb.inset(10.f);
		float y = cb.y0 + 30.f;
		if (touch) {
			// fingers: a thumb stick on the left, aim and fire on the right, buttons for the rest
			for (const char* line : { "Left thumb  move", "Touch the arena  aim and fire" }) {
				p.text(row(in, y, 14.f), line, ui::dim, fx::Align::Left, true);
				y += 14.f;
			}
			const float half = (in.w() - 8.f) * 0.5f;
			const fx::Box bomb{ in.x0, in.y1 - 54.f, in.x0 + half, in.y1 - 30.f };
			const fx::Box auto_{ in.x1 - half, in.y1 - 54.f, in.x1, in.y1 - 30.f };
			if (!r.over() && button(p, bomb, Icon::Bomb, "Bomb") && onRiftBomb) onRiftBomb();
			if (!r.over() && button(p, auto_, Icon::Route, "Autopilot", true, riftAutopilot) && onRiftAutopilot) onRiftAutopilot();
		} else {
			for (const char* line : { "WASD  move,  mouse  aim", "Left button  fire", "Right button / Space  logic-bomb", "P  autopilot" }) {
				p.text(row(in, y, 14.f), line, ui::dim, fx::Align::Left, true);
				y += 14.f;
			}
		}
		if (!r.over() && button(p, { in.x0, in.y1 - 24.f, in.x1, in.y1 }, touch ? "JACK OUT" : "JACK OUT  [Esc]") && onLeaveRift) onLeaveRift();
	}

	// banners
	const fx::Box mid{ area.x0, area.y0 + 96.f, area.x1, area.y0 + 132.f };
	if (!r.over()) {
		if (r.exitOpen)
			p.text(mid, "EXIT OPEN: reach the centre", glm::vec4(0.3f, 1.f, 1.f, 0.6f + 0.4f * std::sin(r.time * 6.f)), fx::Align::Center);
		else if (r.time - r.waveAt < 1.6f)
			p.text(mid, "WAVE " + std::to_string(r.wave) + (r.wave == 4 ? ": THE WARDEN" : ""), ui::withAlpha(kViolet, 1.f - (r.time - r.waveAt) / 1.6f),
				fx::Align::Center);
		else if (r.timeLeft() < 15.f)
			p.text(mid, "THE RIFT IS COLLAPSING", ui::withAlpha(ui::bad, 0.6f + 0.4f * std::sin(r.time * 8.f)), fx::Align::Center);
	}
	// the Warden's bar
	for (const RiftEnemy& e : r.enemies) {
		if (e.kind != RiftFoe::Warden || !e.active()) continue;
		const fx::Box wb{ centre(area).x - 220.f, area.y0 + 50.f, centre(area).x + 220.f, area.y0 + 57.f };
		bar(p, wb, e.hp / e.maxHp, foeColor(e.kind));
		p.text({ wb.x0, wb.y1 + 2.f, wb.x1, wb.y1 + 16.f }, "WARDEN DAEMON", foeColor(e.kind), fx::Align::Center, true);
	}

	// the end
	if (r.over()) {
		const fx::Box eb{ centre(area).x - 260.f, centre(area).y - 110.f, centre(area).x + 260.f, centre(area).y + 110.f };
		panel(p, eb);
		const fx::Box in = eb.inset(16.f);
		const char* what = "";
		glm::vec4 c = ui::text;
		switch (r.outcome) {
		case RiftOutcome::Cleared: what = "RIFT CLEARED"; c = ui::good; break;
		case RiftOutcome::Collapsed: what = "THE RIFT COLLAPSED"; c = ui::warn; break;
		case RiftOutcome::Crashed: what = "RIG CRASHED"; c = ui::bad; break;
		case RiftOutcome::JackedOut: what = "JACKED OUT"; c = ui::warn; break;
		case RiftOutcome::Running: break;
		}
		float y = in.y0;
		p.text(row(in, y, 28.f), what, c, fx::Align::Center);
		y += 34.f;
		std::snprintf(buf, sizeof buf, "%d daemons deleted in %s", r.kills, clock(r.time).c_str());
		p.text(row(in, y, 16.f), buf, ui::dim, fx::Align::Center, true);
		y += 22.f;
		if (!riftSummary.empty()) paragraph(p, in, y, riftSummary, ui::text, true, 16.f);
		if (button(p, { in.x0 + 80.f, in.y1 - 34.f, in.x1 - 80.f, in.y1 }, "BACK TO THE NET  [Enter]", true, true) && onLeaveRift)
			onLeaveRift();
	}
}

} // namespace cr
