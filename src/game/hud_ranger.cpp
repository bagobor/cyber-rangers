// The Ranger panel: level, experience, specialization and the six skills.

#include "game/hud.h"
#include "game/hud_style.h"

#include "sim/skills.h"
#include "sim/standing.h"

#include <algorithm>
#include <cstdio>

namespace cr {

void Hud::rangerPanel(fx::Painter& p, const fx::Box& area)
{
	Agent& me = m_w.me();
	p.rect(area, glm::vec4(0.f, 0.f, 0.f, 0.45f));
	const glm::vec2 c{ (area.x0 + area.x1) * 0.5f, (area.y0 + area.y1) * 0.5f };
	const fx::Box b{ c.x - 470.f, c.y - 250.f, c.x + 470.f, c.y + 250.f };
	panel(p, b, "Ranger");
	const fx::Box all = b.inset(18.f);
	// skills on the left, faction standing on the right
	const fx::Box in{ all.x0, all.y0, all.x0 + 570.f, all.y1 };
	standingColumn(p, { in.x1 + 28.f, all.y0, all.x1, all.y1 }, b.y0 + 38.f);
	float y = b.y0 + 38.f;
	char buf[160];

	const int lv = level(me);
	const int points = skillPoints(me);
	std::snprintf(buf, sizeof buf, "Level %d", lv);
	p.text(row(in, y, 26.f), buf, ui::text);
	p.text(row(in, y, 26.f), specialization(me), ui::cyan, fx::Align::Right);
	y += 30.f;
	const int from = xpForLevel(lv), to = xpForLevel(lv + 1);
	std::snprintf(buf, sizeof buf, "Experience %s / %s", thousands(me.xp).c_str(), thousands(to).c_str());
	p.text({ in.x0, y, in.x0 + 220.f, y + 16.f }, buf, ui::dim, fx::Align::Left, true);
	bar(p, { in.x0 + 220.f, y + 5.f, in.x1, y + 11.f }, float(me.xp - from) / float(std::max(1, to - from)), ui::cyan);
	y += 20.f;
	std::string sources;
	for (int s = 0; s < kXpSources; ++s) {
		if (me.xpFrom[size_t(s)] <= 0) continue;
		sources += (sources.empty() ? "" : ",  ") + std::string(xpSourceName(XpSource(s))) + " " + thousands(me.xpFrom[size_t(s)]);
	}
	p.text(row(in, y, 16.f), sources.empty() ? "No experience yet: fight, trade, take jobs, jack into rifts." : "From " + sources,
		ui::dim, fx::Align::Left, true);
	y += 26.f;
	if (points > 0) {
		p.text(row(in, y, 18.f), count(points, "skill point", "skill points") + " to spend", ui::warn, fx::Align::Left, true);
		y += 26.f;
	} else {
		y = section(p, in, y, "Skills", "a point every level") + 6.f;
	}

	for (int k = 0; k < kSkills; ++k) {
		const Skill s = Skill(k);
		const int n = skillLevel(me, s);
		p.text({ in.x0, y, in.x0 + 200.f, y + 18.f }, skillName(s), ui::text, fx::Align::Left, true);
		// pips
		for (int i = 0; i < kMaxSkill; ++i) {
			const fx::Box pip{ in.x0 + 200.f + float(i) * 16.f, y + 4.f, in.x0 + 211.f + float(i) * 16.f, y + 15.f };
			p.roundRect(pip, i < n ? ui::cyan : glm::vec4(0.1f, 0.14f, 0.18f, 1.f), 2.f);
		}
		if (n < kMaxSkill &&
			button(p, { in.x1 - 34.f, y, in.x1, y + 22.f }, "+", points > 0, points > 0)) {
			std::string why;
			if (!learnSkill(m_w, m_w.player, s, &why)) toast(why, true);
		}
		y += 20.f;
		const std::string now = n > 0 ? skillEffect(s, n) : "untrained";
		const std::string next = n < kMaxSkill ? "   next: " + skillEffect(s, n + 1) : std::string();
		p.text({ in.x0 + 12.f, y, in.x1 - 40.f, y + 16.f }, now + next, ui::dim, fx::Align::Left, true);
		y += 26.f;
	}
	if (button(p, { c.x - 90.f, in.y1 - 30.f, c.x + 90.f, in.y1 }, "CLOSE  [K]")) rangerOpen = false;
}

} // namespace cr
