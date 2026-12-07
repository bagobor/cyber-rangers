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
	const bool carrier = rift.kind == RiftKind::Carrier;
	p.text({ t.x0, t.y0, t.x1, t.y0 + 16.f }, std::string(carrier ? "CARRIER RIFT  grade " : "ZERO-DAY RIFT  grade ") + gradeName(rift.grade), gc,
		fx::Align::Left, true);
	p.text({ t.x0, t.y0, t.x1, t.y0 + 16.f }, std::to_string(rift.cyclesLeft) + (rift.cyclesLeft == 1 ? " cycle left" : " cycles left"),
		ui::dim, fx::Align::Right, true);
	// how it measures up against the rig, and what it pays
	const int skill = riftSkill(me);
	const std::string risk = riskName(rift.grade, skill);
	const glm::vec4 rc = risk == std::string("easy") ? ui::good : risk == std::string("fair") ? ui::text : risk == std::string("hard") ? ui::warn : ui::bad;
	p.text({ t.x0, t.y0 + 18.f, t.x1, t.y0 + 34.f }, "Risk: " + risk + " for your rig (rig grade " + gradeName(skill) + ")", rc, fx::Align::Left, true);
	const RiftCache cache = riftCache(rift.grade);
	char buf[160];
	if (carrier)
		std::snprintf(buf, sizeof buf, "Cache: %d carrier cores, half the shards", riftCores(rift.grade));
	else if (cache.both)
		std::snprintf(buf, sizeof buf, "Cache: a relic and a Mk %s module, %d credits", cache.moduleMark >= 3 ? "III" : "II", cache.credits);
	else
		std::snprintf(buf, sizeof buf, "Cache: relic %d%%, else a Mk %s module%s", int(cache.relicOdds * 100.f + 0.5f),
			cache.moduleMark >= 3 ? "III" : "II", cache.credits > 0 ? (", " + std::to_string(cache.credits) + " credits").c_str() : "");
	p.text({ t.x0, t.y0 + 34.f, t.x1, t.y0 + 50.f }, buf, carrier ? ui::carrierCore : ui::dim, fx::Align::Left, true);
	if (carrier)
		tip({ t.x0, t.y0 + 18.f, t.x1, t.y0 + 50.f },
			"A Carrier daemon waits behind its escorts: a mothership behind two shield layers that reboot after a break. In turn "
			"it launches drones, fires a ring of shots, sends out a shockwave with gaps in it and looses homing rockets. Logic-bombs "
			"hit its shields twice as hard. It pays half the shards of a standard rift, and its bay holds carrier cores for an R&D "
			"Sandbox's prototype lab.");
	else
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

void Hud::drawSticks(fx::Painter& p, const fx::Box& area)
{
	if (!touch || !rift || rift->over()) return;
	auto draw = [&](const Stick& s, glm::vec2 rest, glm::vec4 c, bool firing) {
		if (!s.on) {
			// where the thumb goes: a faint base in its half of the screen
			ring(p, rest, kStickReach, ui::withAlpha(c, 0.12f), 1.f);
			ring(p, rest, 18.f, ui::withAlpha(c, 0.18f), 1.f);
			return;
		}
		// the base where the thumb came down, the knob where it is now
		ring(p, s.from, kStickReach, ui::withAlpha(c, firing ? 0.6f : 0.35f), 1.5f);
		p.circle(s.from, 6.f, ui::withAlpha(c, 0.25f));
		glm::vec2 d = s.at - s.from;
		if (glm::length(d) > kStickReach) d *= kStickReach / glm::length(d);
		p.circle(s.from + d, 18.f, ui::withAlpha(c, firing ? 0.55f : 0.3f));
		ring(p, s.from + d, 18.f, ui::withAlpha(c, 0.8f), 1.5f);
	};
	// the bottom panels sit in the corners; the resting bases go above them
	const float y = area.y1 - 150.f - kStickReach - 20.f;
	draw(moveStick, { area.x0 + 150.f, y }, ui::cyan, false);
	const float aimed = glm::length(aimStick.at - aimStick.from) / kStickReach;
	draw(aimStick, { area.x1 - 150.f, y }, ui::warn, aimStick.on && aimed >= kFireDeflect);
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
	const std::string title = std::string(r.kind == RiftKind::Carrier ? "CARRIER RIFT  " : "ZERO-DAY RIFT  ") + gradeName(r.grade);
	p.text({ x, top.y0, x + 300.f, top.y1 }, title, ui::gradeColor(r.grade));
	x += p.textWidth(title) + 32.f;
	item("Subnet", m_w.subnets[size_t(r.subnet)].name, ui::text);
	item("Wave", r.exitOpen ? "clear" : r.wave == 0 ? "incoming" : std::to_string(r.wave) + " / " + std::to_string(r.waves), ui::text);
	const int left = int(std::count_if(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.alive; }));
	item("Daemons", std::to_string(left), left ? ui::bad : ui::good);
	item("Shards", thousands(r.shardCredits) + " cr", ui::warn);
	if (r.won) item("Rift", "won, stable", ui::good);
	else item("Collapse in", clock(r.timeLeft()), r.timeLeft() < 15.f ? ui::bad : ui::text);
	if (riftAutopilot) p.text({ x, top.y0, top.x1 - 16.f, top.y1 }, "AUTOPILOT", ui::cyan, fx::Align::Right);

	// the rig, bottom left
	const fx::Box rb{ area.x0 + 12.f, area.y1 - 140.f, area.x0 + 332.f, area.y1 - 12.f };
	panel(p, rb, "Rig");
	if (const Agent& me = m_w.me(); me.corruption > 0.f) {
		// the rig flies with its corruption: the penalty in the panel's head
		const int cut = int(std::lround(corruptionPenalty(me.corruption) * 100.f));
		std::snprintf(buf, sizeof buf, "corrupted %d%%%s", int(me.corruption * 100.f + 1e-3f), cut > 0 ? ("  systems -" + std::to_string(cut) + "%").c_str() : "");
		const float tw = p.textWidth(buf, true);
		p.text({ rb.x1 - 12.f - tw, rb.y0 + 4.f, rb.x1 - 12.f, rb.y0 + 22.f }, buf, ui::corrupt, fx::Align::Right, true);
		drawIcon(p, Icon::Corruption, { rb.x1 - 24.f - tw, rb.y0 + 13.f }, 12.f, ui::corrupt);
	}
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
			for (const char* line : { "Left thumb  move", "Right thumb  aim, push to fire" }) {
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
		const std::string leave = r.won ? "LEAVE THE RIFT" : "JACK OUT";
		if (!r.over() && button(p, { in.x0, in.y1 - 24.f, in.x1, in.y1 }, touch ? leave : leave + "  [Esc]", true, r.won) && onLeaveRift) onLeaveRift();
	}

	// banners
	// below the boss bars; a Carrier's stack (two shields, hull, fury) runs deeper
	const float midY = area.y0 + (r.kind == RiftKind::Carrier && r.wave >= r.waves ? 112.f : 96.f);
	const fx::Box mid{ area.x0, midY, area.x1, midY + 36.f };
	if (!r.over()) {
		if (r.won && !r.shards.empty())
			p.text(mid, "RIFT WON: PULLING IN THE HOARD", ui::withAlpha(ui::warn, 0.7f + 0.3f * std::sin(r.time * 6.f)), fx::Align::Center);
		else if (r.exitOpen)
			p.text(mid, touch ? "EXIT OPEN: reach the centre" : "EXIT OPEN: reach the centre, or Esc", glm::vec4(0.3f, 1.f, 1.f, 0.6f + 0.4f * std::sin(r.time * 6.f)),
				fx::Align::Center);
		else if (r.time - r.waveAt < 1.6f) {
			const bool last = r.wave >= r.waves;
			const char* what = last ? (r.kind == RiftKind::Carrier ? ": THE CARRIER" : ": THE BOSS AND ITS HOARD") : r.wave == 4 ? ": THE WARDEN" : "";
			p.text(mid, "WAVE " + std::to_string(r.wave) + what, ui::withAlpha(kViolet, 1.f - (r.time - r.waveAt) / 1.6f), fx::Align::Center);
		} else if (!r.shocks.empty() || std::any_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.active() && e.charge > 0.f; }))
			p.text(mid, "SHOCKWAVE: FLY INTO A GAP", ui::withAlpha(ui::shock, 0.85f + 0.15f * std::sin(r.time * 14.f)), fx::Align::Center);
		else if (const auto fury = std::find_if(r.enemies.begin(), r.enemies.end(),
					 [&](const RiftEnemy& e) { return e.active() && e.fury > 0 && r.time - e.furyAt < 1.8f; });
				 fury != r.enemies.end()) {
			static const char* const what[kCarrierFury + 1] = { "", "ITS ATTACKS QUICKEN", "DOUBLE RINGS", "TWIN SHOCKWAVES", "FULL FURY" };
			const float t = (r.time - fury->furyAt) / 1.8f;
			p.text(mid, "CARRIER FURY " + std::to_string(fury->fury) + ": " + what[fury->fury],
				ui::withAlpha(glm::mix(ui::shock, ui::bad, float(fury->fury) / float(kCarrierFury)), (1.f - t) * (0.75f + 0.25f * std::sin(r.time * 20.f))),
				fx::Align::Center);
		} else if (std::any_of(r.enemies.begin(), r.enemies.end(), [](const RiftEnemy& e) { return e.active() && e.shielded() && e.shieldLayer() < 0; }))
			p.text(mid, "SHIELDS DOWN: HIT THE HULL", ui::withAlpha(ui::cyan, 0.65f + 0.35f * std::sin(r.time * 10.f)), fx::Align::Center);
		else if (r.timeLeft() < 15.f)
			p.text(mid, "THE RIFT IS COLLAPSING", ui::withAlpha(ui::bad, 0.6f + 0.4f * std::sin(r.time * 8.f)), fx::Align::Center);
	}
	// the Warden's bar, and the boss's (a Sentinel in F and E rifts); a shielded daemon
	// shows its shield layers over its hull, each on a bar of its own: the Carrier two,
	// a standard rift's boss one
	float by = area.y0 + 50.f;
	for (const RiftEnemy& e : r.enemies) {
		if (!(e.kind == RiftFoe::Warden || e.boss) || !e.active()) continue;
		const bool carrier = e.kind == RiftFoe::Carrier, shielded = e.shielded();
		if (shielded) {
			by -= 4.f;
			const float x0 = centre(area).x - 220.f, x1 = centre(area).x + 220.f;
			static const char* const layerNames[kShieldLayers] = { "Outer shield", "Inner shield" };
			for (int l = 0; l < kShieldLayers; ++l) {
				if (e.maxShield[size_t(l)] <= 0.f) continue;
				const fx::Box sb{ x0, by, x1, by + 6.f };
				const float sh = e.shield[size_t(l)], top = e.maxShield[size_t(l)];
				const glm::vec4 c = ui::shieldLayer[l];
				const bool down = sh <= 0.f;
				// down: a dim bar filling as the layer reboots
				bar(p, sb, down ? 1.f - e.shieldDown[size_t(l)] / kShieldDown : sh / top, down ? ui::withAlpha(c, 0.3f) : c);
				p.text({ x0 - 120.f, by - 5.f, x0 - 8.f, by + 11.f }, carrier ? layerNames[l] : "Shield", down ? ui::dim : c, fx::Align::Right, true);
				p.text({ x1 + 8.f, by - 5.f, x1 + 120.f, by + 11.f }, down ? std::string("rebooting") : std::to_string(int(std::ceil(sh))),
					down ? ui::dim : c, fx::Align::Left, true);
				by += 15.f;
			}
		}
		const fx::Box wb{ centre(area).x - 220.f, by, centre(area).x + 220.f, by + 7.f };
		bar(p, wb, e.hp / e.maxHp, e.boss ? ui::warn : foeColor(e.kind));
		if (shielded) {
			const glm::vec4 hc = e.shieldLayer() < 0 ? ui::warn : ui::withAlpha(ui::warn, 0.7f);
			p.text({ wb.x0 - 120.f, wb.y0 - 4.f, wb.x0 - 8.f, wb.y0 + 12.f }, "Hull", hc, fx::Align::Right, true);
			p.text({ wb.x1 + 8.f, wb.y0 - 4.f, wb.x1 + 120.f, wb.y0 + 12.f }, std::to_string(int(std::ceil(e.hp))), hc, fx::Align::Left, true);
		}
		const std::string name = carrier ? "CARRIER DAEMON" : e.kind == RiftFoe::Warden ? "WARDEN DAEMON" : "SENTINEL DAEMON";
		const std::string holds = carrier ? ": HOLDS THE HOARD AND THE CORES" : ": HOLDS THE HOARD AND THE CACHE";
		p.text({ wb.x0, wb.y1 + 2.f, wb.x1, wb.y1 + 16.f }, e.boss ? name + holds : name, e.boss ? ui::warn : foeColor(e.kind), fx::Align::Center, true);
		if (carrier) {
			// fury: a pip for each level, lit as broken layers raise it
			const float pw = 26.f, gapW = 5.f, py = wb.y1 + 20.f;
			const float total = float(kCarrierFury) * pw + float(kCarrierFury - 1) * gapW;
			const float px = centre(area).x - total * 0.5f;
			const glm::vec4 hot = glm::mix(ui::shock, ui::bad, float(e.fury) / float(kCarrierFury));
			const float flare = std::max(0.f, 1.f - (r.time - e.furyAt) / 0.6f);
			p.text({ px - 120.f, py - 5.f, px - 8.f, py + 11.f }, "Fury", e.fury > 0 ? hot : ui::dim, fx::Align::Right, true);
			for (int k = 0; k < kCarrierFury; ++k) {
				const fx::Box pb{ px + float(k) * (pw + gapW), py, px + float(k) * (pw + gapW) + pw, py + 5.f };
				const bool lit = k < e.fury;
				p.rect(pb, lit ? ui::withAlpha(hot, 0.85f + 0.15f * (k == e.fury - 1 ? flare : 0.f)) : glm::vec4(0.08f, 0.1f, 0.13f, 0.9f));
				if (lit && k == e.fury - 1 && flare > 0.f)
					p.rect({ pb.x0 - 3.f * flare, pb.y0 - 3.f * flare, pb.x1 + 3.f * flare, pb.y1 + 3.f * flare }, ui::withAlpha(glm::vec4(1.f), 0.5f * flare));
			}
			std::snprintf(buf, sizeof buf, "%d / %d", e.fury, kCarrierFury);
			p.text({ px + total + 8.f, py - 5.f, px + total + 120.f, py + 11.f }, buf, e.fury > 0 ? hot : ui::dim, fx::Align::Left, true);
			by += 16.f;
		}
		if (carrier)
			tip({ wb.x0 - 120.f, area.y0 + 38.f, wb.x1 + 120.f, wb.y1 + 30.f },
				"Two shield layers guard the Carrier: shots land on the outer one first, then the inner one, then the hull. A broken "
				"layer stays down " + std::to_string(int(kShieldDown)) + " seconds, and both regrow when you stop hitting it; "
				"logic-bombs hit shields twice as hard. It launches drones, fires a ring of shots, sends out a shockwave (fly into a "
				"gap) and looses rockets you can shoot down. Each layer you break raises its fury, up to " + std::to_string(kCarrierFury) +
				": it hits back with a ring of shots at once, attacks sooner, fires denser rings and more rockets, and from fury 3 "
				"sends its shockwaves in pairs. It carries " + std::to_string(int(kRiftBossShare * 100.f + 0.5f)) +
					"% of this rift's shards and its carrier cores.");
		else if (e.boss)
			tip({ wb.x0 - 120.f, wb.y0 - 19.f, wb.x1 + 120.f, wb.y1 + 16.f }, "The boss carries " + std::to_string(int(kRiftBossShare * 100.f + 0.5f)) +
				"% of this rift's data shards and its cache. Delete it and win the rift: every shard flies to your rig. A shield "
				"soaks your shots until it breaks; then it stays down " + std::to_string(int(kShieldDown)) +
				" seconds and regrows when you stop hitting it. Logic-bombs hit it twice as hard.");
		by += 30.f;
	}

	// the end: a word while the rig drops out to the net, where the summary waits
	if (r.over()) {
		const char* what = "";
		glm::vec4 c = ui::text;
		switch (r.outcome) {
		case RiftOutcome::Cleared: what = "RIFT CLEARED"; c = ui::good; break;
		case RiftOutcome::Collapsed: what = "THE RIFT COLLAPSED"; c = ui::warn; break;
		case RiftOutcome::Crashed: what = "RIG CRASHED"; c = ui::bad; break;
		case RiftOutcome::JackedOut: what = "JACKED OUT"; c = ui::warn; break;
		case RiftOutcome::Running: break;
		}
		p.text({ area.x0, centre(area).y - 20.f, area.x1, centre(area).y + 20.f }, what, c, fx::Align::Center);
	}
}

namespace {

const char* foePlural(RiftFoe f, int n)
{
	switch (f) {
	case RiftFoe::Drone: return n == 1 ? "drone" : "drones";
	case RiftFoe::Turret: return n == 1 ? "turret" : "turrets";
	case RiftFoe::Sentinel: return n == 1 ? "sentinel" : "sentinels";
	case RiftFoe::Warden: return n == 1 ? "Warden" : "Wardens";
	case RiftFoe::Carrier: return n == 1 ? "Carrier" : "Carriers";
	}
	return "";
}

} // namespace

void Hud::riftReportPanel(fx::Painter& p, const fx::Box& area)
{
	const RiftReport& rep = m_w.riftReport;
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.45f));
	m_panels.push_back(area);	// the map behind takes no clicks
	const glm::vec2 c = centre(area);
	const bool crashed = RiftOutcome(rep.outcome) == RiftOutcome::Crashed;
	const float rows = 2.f + (rep.cores > 0 ? 1.f : 0.f) + (rep.bossCredits > 0 ? 1.f : 0.f) + (rep.leftBehind > 0 ? 1.f : 0.f) + 1.55f * float(rep.cache.size()) +
					   (rep.keys > 0 ? 1.f : 0.f) + (rep.xp > 0 ? 1.f : 0.f) + (crashed ? 0.f : 1.f);
	const float half = std::min(0.5f * (area.h() - 40.f), 0.5f * (144.f + 26.f * rows));
	const fx::Box b{ c.x - 290.f, c.y - half, c.x + 290.f, c.y + half };
	p.roundRect(b, glm::vec4(0.02f, 0.01f, 0.035f, 1.f), 6.f, ui::withAlpha(kViolet, 0.6f), 1.f);
	panel(p, b, "Rift summary");
	const fx::Box in = b.inset(18.f);
	float y = b.y0 + 36.f;

	// what happened
	const RiftOutcome out = RiftOutcome(rep.outcome);
	const std::string where = rep.subnet >= 0 ? m_w.subnets[size_t(rep.subnet)].name : std::string("?");
	const bool carrier = RiftKind(rep.kind) == RiftKind::Carrier;
	p.text(row(in, y, 22.f), std::string("Grade ") + gradeName(rep.grade) + (carrier ? " Carrier rift at " : " rift at ") + where, ui::gradeColor(rep.grade));
	y += 26.f;
	std::string verdict;
	glm::vec4 vc = ui::text;
	switch (out) {
	case RiftOutcome::Cleared:
		verdict = "Cleared in " + clock(rep.seconds) + (carrier ? ": the Carrier fell and its cores came with you" : ": the boss fell and its hoard came with you");
		vc = ui::good;
		break;
	case RiftOutcome::Collapsed: verdict = "The rift collapsed before the boss fell: its hoard is gone"; vc = ui::warn; break;
	case RiftOutcome::JackedOut: verdict = "You jacked out before the boss fell: its hoard stays behind"; vc = ui::warn; break;
	case RiftOutcome::Crashed: verdict = "Your rig crashed: the shards went down with it"; vc = ui::bad; break;
	case RiftOutcome::Running: break;
	}
	p.text(row(in, y, 16.f), verdict, vc, fx::Align::Left, true);
	y += 26.f;

	// the numbers count up once, then hold
	const float t = std::clamp(m_riftReportAge / 0.8f, 0.f, 1.f);
	const float shown = 1.f - (1.f - t) * (1.f - t);
	auto count = [&](int v) { return int(std::lround(float(v) * shown)); };
	auto line = [&](Icon icon, glm::vec4 ic, const std::string& label, const std::string& value, glm::vec4 vcol, const std::string& note = {}) {
		drawIcon(p, icon, { in.x0 + 9.f, y + 10.f }, 15.f, ic);
		p.text({ in.x0 + 26.f, y, in.x1 - 150.f, y + 20.f }, label, ui::text, fx::Align::Left, false);
		p.text({ in.x1 - 150.f, y, in.x1, y + 20.f }, value, vcol, fx::Align::Right, false);
		if (!note.empty()) tip({ in.x0, y, in.x1, y + 22.f }, note);
		y += 26.f;
	};

	std::string killed;
	int total = 0;
	for (int f = 0; f < kRiftFoes; ++f) {
		const int n = rep.kills[size_t(f)];
		if (n == 0) continue;
		total += n;
		killed += (killed.empty() ? "" : ", ") + std::to_string(n) + " " + foePlural(RiftFoe(f), n);
	}
	line(Icon::Kill, ui::bad, "Daemons deleted", std::to_string(total), ui::text, killed.empty() ? std::string("None.") : killed + ".");
	line(Icon::Credits, ui::warn, "Data shards", "+" + thousands(count(rep.shardCredits)) + " cr", ui::warn,
		"Every shard the rig picked up. Daemons drop the small ones; the boss carries " + std::to_string(int(kRiftBossShare * 100.f + 0.5f)) +
			"% of the rift's shards.");
	if (rep.bossCredits > 0)
		line(Icon::Warden, ui::warn, "  of them, the boss's hoard", thousands(count(rep.bossCredits)) + " cr", ui::dim);
	if (rep.leftBehind > 0)
		line(Icon::Rift, ui::dim, rep.won ? "Shards that faded first" : "Left in the rift", thousands(rep.leftBehind) + " cr", rep.won ? ui::dim : ui::bad,
			rep.won ? "Shards from early kills fade after ten seconds unless you pick them up." : "What the rift still held: the boss's hoard and any shards you missed.");
	if (rep.cores > 0)
		line(Icon::CarrierCore, ui::carrierCore, "Carrier cores", "+" + std::to_string(count(rep.cores)), ui::carrierCore,
			"From the Carrier's bay. An R&D Sandbox's prototype lab turns them into Mk IV blueprints and the Leviathan chassis. "
			"They ride in the rig without taking hold space; a crash loses them with the hold.");
	// the cache: what it held on one line, what became of it below
	for (const std::string& item : rep.cache) {
		const size_t cut = item.find(", ");
		line(item.rfind("Zero-Day", 0) == 0 ? Icon::Relic : Icon::Module, ui::cyan, item.substr(0, cut), "cache", ui::cyan);
		if (cut != std::string::npos) {
			p.text({ in.x0 + 26.f, y - 6.f, in.x1, y + 10.f }, item.substr(cut + 2), ui::dim, fx::Align::Left, true);
			y += 14.f;
		}
	}
	if (rep.keys > 0) line(Icon::Credits, ui::warn, "Keys in the cache", "+" + thousands(count(rep.keys)) + " cr", ui::warn);
	if (rep.xp > 0) line(Icon::Level, ui::cyan, "Experience", "+" + std::to_string(count(rep.xp)), ui::cyan);
	if (!crashed)
		line(Icon::Hull, rep.hullLost > 0 ? ui::bad : ui::good, "Hull lost", rep.hullLost > 0 ? "-" + std::to_string(rep.hullLost) : std::string("none"),
			rep.hullLost > 0 ? ui::bad : ui::good);

	const fx::Box btn{ c.x - 110.f, b.y1 - 52.f, c.x + 110.f, b.y1 - 18.f };
	if (button(p, btn, "OK  [Enter]", true, true)) closeRiftReport();
}

} // namespace cr
