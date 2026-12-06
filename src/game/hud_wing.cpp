// Wingmen on screen: the Ranger Node's board (the Wing tab) and the roster
// of the wing the player flies with, also shown under the rig.

#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/fitting.h"
#include "sim/skills.h"
#include "sim/wing.h"

#include <cstdio>

namespace cr {

namespace {

const char* shortWeapon(Weapon w)
{
	switch (w) {
	case Weapon::Icebreaker: return "Icebreaker";
	case Weapon::FragPacket: return "Frag packet";
	case Weapon::LogicBomb: return "Logic-bomb";
	case Weapon::PurgeSpike: return "Purge spike";
	case Weapon::PurgeLance: return "Purge lance";
	case Weapon::HexSpike: return "Hex spike";
	case Weapon::PurgeMissile: return "Missile salvo";
	case Weapon::PurgeShell: return "Purge shell";
	}
	return "";
}

std::string guns(const Agent& a)
{
	std::string s;
	for (const Mount& m : a.mounts) s += (s.empty() ? "" : ", ") + std::string(shortWeapon(m.weapon)) + " " + tierName(m.tier);
	return s;
}

std::string trained(const Agent& a)
{
	std::string s;
	for (int k = 0; k < kSkills; ++k)
		if (a.skills[size_t(k)] > 0) s += (s.empty() ? "" : ", ") + std::string(skillName(Skill(k))) + " " + std::to_string(a.skills[size_t(k)]);
	return s.empty() ? "no skills yet" : s;
}

} // namespace

float Hud::wingRoster(fx::Painter& p, const fx::Box& in, float y)
{
	const Agent& me = m_w.me();
	const std::vector<int> wing = wingOf(m_w, m_w.player);
	char buf[160];
	std::snprintf(buf, sizeof buf, "%d of %d, %d cr a cycle", int(wing.size()), wingCap(me), wingWage(m_w, m_w.player));
	y = section(p, in, y, "Your wing", buf);
	if (wing.empty()) {
		p.text(row(in, y, 16.f), "Nobody flies with you. Ranger Nodes post Rangers for hire.", ui::dim, fx::Align::Left, true);
		return y + 24.f;
	}
	for (int id : wing) {
		const Agent& a = m_w.agents[size_t(id)];
		const fx::Box r = row(in, y, 44.f);
		p.rect({ r.x0, r.y0 + 2.f, r.x0 + 3.f, r.y1 - 4.f }, ui::wing);
		p.text({ r.x0 + 10.f, r.y0, r.x1 - 90.f, r.y0 + 16.f }, a.name, ui::wing, fx::Align::Left, true);
		std::snprintf(buf, sizeof buf, "L%d %s, %d kill%s", level(a), temperName(temper(a)), a.kills, a.kills == 1 ? "" : "s");
		p.text({ r.x0 + 10.f + p.textWidth(a.name, true) + 10.f, r.y0, r.x1 - 90.f, r.y0 + 16.f }, buf, ui::dim, fx::Align::Left, true);
		bar(p, { r.x0 + 10.f, r.y0 + 21.f, r.x0 + 150.f, r.y0 + 26.f }, float(a.hull) / float(std::max(1, a.maxHull)), ui::good);
		std::snprintf(buf, sizeof buf, "hull %d/%d", a.hull, a.maxHull);
		p.text({ r.x0 + 158.f, r.y0 + 16.f, r.x1 - 90.f, r.y0 + 31.f }, buf, ui::dim, fx::Align::Left, true);
		if (a.unpaid > 0)
			std::snprintf(buf, sizeof buf, "unpaid %d of %d cycles", a.unpaid, kUnpaidLimit);
		else
			std::snprintf(buf, sizeof buf, "%d cr a cycle", a.wage);
		p.text({ r.x0 + 10.f, r.y0 + 29.f, r.x1 - 90.f, r.y1 }, buf, a.unpaid > 0 ? ui::bad : ui::warn, fx::Align::Left, true);
		std::string why;
		if (button(p, { r.x1 - 80.f, r.y0 + 4.f, r.x1, r.y0 + 26.f }, "Dismiss", !busy)) {
			const std::string name = a.name;
			if (dismissWingman(m_w, id, &why)) toast(name + " leaves your wing");
			else toast(why, true);
			return y + 48.f;
		}
		y += 48.f;
	}
	return y + 4.f;
}

void Hud::wingTab(fx::Painter& p, const fx::Box& in, float y)
{
	const Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	y = wingRoster(p, in, y);
	y = section(p, in, y + 4.f, "For hire", "the board reposts every 15 cycles");
	if (s.recruits.empty()) {
		p.text(row(in, y, 16.f), "The board is empty. Check back in a few cycles.", ui::dim, fx::Align::Left, true);
		return;
	}
	const bool full = int(wingOf(m_w, m_w.player).size()) >= wingCap(me);
	char buf[200];
	for (int i = 0; i < int(s.recruits.size()); ++i) {
		const Agent& a = s.recruits[size_t(i)];
		const fx::Box r = row(in, y, 84.f);
		if (r.contains(m_in->mouse)) p.rect({ r.x0 - 4.f, r.y0 - 2.f, r.x1 + 4.f, r.y1 - 4.f }, glm::vec4(0.1f, 0.25f, 0.3f, 0.25f));
		const Temper t = temper(a);
		p.text({ r.x0, r.y0, r.x1 - 110.f, r.y0 + 18.f }, a.name, ui::text);
		std::snprintf(buf, sizeof buf, "Level %d, %s: %s", level(a), temperName(t), temperBlurb(t));
		p.text({ r.x0, r.y0 + 19.f, r.x1 - 90.f, r.y0 + 34.f }, buf, ui::label, fx::Align::Left, true);
		std::snprintf(buf, sizeof buf, "%s, hull %d, firewall %d", chassisSpec(a.chassis).name, a.maxHull, a.maxFirewall);
		p.text({ r.x0, r.y0 + 34.f, r.x1, r.y0 + 49.f }, buf, ui::dim, fx::Align::Left, true);
		p.text({ r.x0, r.y0 + 49.f, r.x1, r.y0 + 64.f }, guns(a), ui::dim, fx::Align::Left, true);
		p.text({ r.x0, r.y0 + 64.f, r.x1, r.y0 + 79.f }, trained(a), ui::dim, fx::Align::Left, true);
		// terms, on the name's line
		std::snprintf(buf, sizeof buf, "%s cr to sign, then %d a cycle", thousands(signingFee(a)).c_str(), a.wage);
		p.text({ r.x1 - 260.f, r.y0 + 2.f, r.x1, r.y0 + 18.f }, buf, ui::warn, fx::Align::Right, true);
		const bool can = !busy && !full && me.credits >= signingFee(a);
		std::string why;
		if (button(p, { r.x1 - 80.f, r.y0 + 36.f, r.x1, r.y0 + 58.f }, "HIRE", can, can)) {
			const std::string name = a.name;
			if (hireWingman(m_w, i, &why)) toast(name + " joins your wing");
			else toast(why, true);
			return;
		}
		y += 92.f;
	}
	if (full) p.text(row(in, y, 16.f), "Your wing is full. Botnet Command makes room for more.", ui::dim, fx::Align::Left, true);
}

} // namespace cr
