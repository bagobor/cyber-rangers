// Sorties on the screen: flying in, the frame step, and the cycle a flight ends with.

#include "game/game_app.h"

#include "game/hud_style.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace cr {

// ---------------------------------------------------------------------------
// what a rift and a sortie share
// ---------------------------------------------------------------------------

void GameApp::leaveFight()
{
	if (m_sortie) leaveSortie();
	else leaveRift();
}

void GameApp::fightEffects(const RiftRun& r, const RiftView::Shown& shown)
{
	int sparks = 0, flares = 0, hullHits = 0;
	// a Carrier's shield layers ripple like a battle firewall: the honeycomb shows
	// where the shot met the layer and runs out from there (the effect's shell is
	// kFlareShell across at scale 1); the inner layer in its own colour
	constexpr float kFlareShell = 0.55f;
	auto shell = [&](const RiftEvent& e) {
		const RiftEnemy* c = nullptr;
		for (const RiftEnemy& o : r.enemies)
			if (o.alive && o.kind == e.foe && glm::length(o.pos - e.pos) < 0.5f) c = &o;
		RiftEnemy probe;
		probe.radius = c ? c->radius : 2.6f;
		const glm::vec2 d = e.from - e.pos;
		const float yaw = Effects::facing(glm::vec3(d.x, 0.f, d.y));
		// the effect's cyan shell, turned to ui::shieldLayer[1] for the inner layer
		const glm::vec4 tint = e.layer == 0 ? glm::vec4(1.f) : glm::vec4(1.55f, 0.59f, 1.f, 1.f);
		return std::tuple(RiftView::shieldRadius(probe, e.layer) / kFlareShell, yaw, tint);
	};
	for (const RiftEvent& e : r.events) {
		if (shown && !shown(e.pos)) continue;
		switch (e.type) {
		case RiftEvent::Type::ShieldHit:
			if (flares++ < 3) {
				const auto [scale, yaw, tint] = shell(e);
				m_effects.spawn("shield_flare", RiftView::toWorld(e.pos), 0.f, tint, scale, yaw);
			}
			break;
		case RiftEvent::Type::Hit:
			if (sparks++ < 4) m_effects.spawn("hit_spark", RiftView::toWorld(e.pos));
			break;
		case RiftEvent::Type::Kill: m_effects.spawn("purge_burst", RiftView::toWorld(e.pos)); break;
		case RiftEvent::Type::PlayerHit:	// a spark, and a hull hit behind it once the firewall is down
			m_effects.spawn("hit_spark", RiftView::toWorld(e.pos));
			if (r.firewall <= 0.f && hullHits++ < 2) m_effects.spawn("hull_hit", RiftView::toWorld(e.pos), 0.f, glm::vec4(1.f), 0.8f);
			break;
		case RiftEvent::Type::ExitOpen: m_effects.spawn("liberation", RiftView::toWorld(e.pos, 0.f)); break;
		case RiftEvent::Type::ShieldBreak: {
			const auto [scale, yaw, tint] = shell(e);
			m_effects.spawn("firewall_break", RiftView::toWorld(e.pos), 0.f, tint, scale, yaw);
			break;
		}
		case RiftEvent::Type::Launch: m_effects.spawn("muzzle_flash", RiftView::toWorld(e.pos, 0.2f), 0.f, glm::vec4(1.f), 1.6f); break;
		case RiftEvent::Type::Radial: m_effects.spawn("purge_burst", RiftView::toWorld(e.pos, 0.2f), 0.f, ui::shock, 1.2f); break;
		case RiftEvent::Type::Shock: m_effects.spawn("logic_blast", RiftView::toWorld(e.pos, 0.1f), 0.f, ui::shock, 2.2f); break;
		case RiftEvent::Type::Rockets: m_effects.spawn("muzzle_flash", RiftView::toWorld(e.pos, 0.2f), 0.f, ui::shock, 1.2f); break;
		case RiftEvent::Type::RocketDown: m_effects.spawn("frag_burst", RiftView::toWorld(e.pos), 0.f, ui::shock, 0.5f); break;
		case RiftEvent::Type::Fury:	// the fury rises: a blast that grows with it
			m_effects.spawn("logic_blast", RiftView::toWorld(e.pos, 0.2f), 0.f, glm::mix(ui::shock, ui::bad, float(e.layer) / float(kCarrierFury)),
				1.6f + 0.35f * float(e.layer));
			break;
		case RiftEvent::Type::Bomb: m_effects.spawn("muzzle_flash", RiftView::toWorld(e.pos, 0.2f), 0.f, weaponColor(Weapon::LogicBomb), 1.f); break;
		case RiftEvent::Type::Blast: m_effects.spawn("logic_blast", RiftView::toWorld(e.pos, 0.1f), 0.f, glm::vec4(1.f), 1.f); break;
		default: break;
		}
	}
	if (r.outcome == RiftOutcome::Crashed && !r.finished) m_effects.spawn("rig_crash", RiftView::toWorld(r.pos));
}

// ---------------------------------------------------------------------------
// sorties
// ---------------------------------------------------------------------------

void GameApp::flySortie()
{
	if (flying() || m_battle || m_quest || m_map.animating() || campaignHeld()) return;
	std::string why;
	if (!canSortie(m_world, &why)) {
		m_hud.toast(why, true);
		return;
	}
	m_flying = false;
	m_sortie = startSortie(m_world);
	m_hud.sortie = &*m_sortie;
	takeControls();
	frameSortie();
}

void GameApp::leaveSortie()
{
	if (!m_sortie) return;
	if (!m_sortie->over()) {
		jackOutSortie(*m_sortie);	// the rig drops out a moment later, to the summary
		return;
	}
	if (!m_sortie->finished) finishSortie(m_world, *m_sortie);
	m_sortie.reset();
	m_hud.sortie = nullptr;
	m_hud.riftView = nullptr;
	m_hud.selected = m_world.me().subnet;
	autosave();
}

void GameApp::closeSortieReport()
{
	if (m_world.sortieEnd.partDue) return;	// the part goes somewhere first
	m_hud.closeSortieReport();
	sortieEndTick();
}

void GameApp::givePart(PartUse use)
{
	std::string why;
	if (usePart(m_world, use, &why)) autosave();	// a reload does not offer it again
	else m_hud.toast(why, true);
}

void GameApp::sortieEndTick()
{
	if (!m_world.sortieEnd.cycleDue || flying() || m_world.sortieReport.pending || m_hud.restoreOpen() || m_hud.settledOpen()) return;
	endTurnAnimated();	// it waits while the map moves or a menu is up
}

glm::vec2 GameApp::sortieTick(float dt)
{
	Sortie& s = *m_sortie;
	const RiftInput in = riftInput();
	sortieAdvance(s, in, dt);
	fightEffects(s.fight, [&s](glm::vec2 p) { return s.seen[size_t(sectorCell(p))] != 0; });
	for (const SortieEvent& e : s.events) {
		switch (e.type) {
		case SortieEvent::Type::Hook: m_effects.spawn("shield_flare", RiftView::toWorld(e.pos), 0.f, ui::good, 1.2f); break;
		case SortieEvent::Type::Drop: m_effects.spawn("snapback", RiftView::toWorld(e.pos)); break;
		case SortieEvent::Type::Bank: m_effects.spawn("liberation", RiftView::toWorld(e.pos, 0.f)); break;
		case SortieEvent::Type::FoundryStart: m_effects.spawn("shield_flare", RiftView::toWorld(e.pos), 0.f, ui::warn, 2.5f); break;
		case SortieEvent::Type::FoundryDone: m_effects.spawn("liberation", RiftView::toWorld(e.pos, 0.f)); break;
		case SortieEvent::Type::FoundryLost: m_effects.spawn("rig_crash", RiftView::toWorld(e.pos)); break;
		case SortieEvent::Type::Alert: m_hud.sortieAlertAge = 0.f; break;
		default: break;
		}
	}
	if (s.over() && !s.finished) finishSortie(m_world, s);
	frameSortie();
	if (s.over() && (m_riftEndAge += dt) > kRiftEndHold) leaveSortie();
	return in.aim;
}

void GameApp::frameSortie()
{
	const fx::Box vp = view();
	m_sview.frame(*m_sortie, vp, { vp.x0 + 8.f, vp.y0 + 48.f, vp.x1 - 8.f, vp.y1 - 8.f });
}

bool GameApp::debugSortie(int subnet)
{
	if (m_battle || flying() || m_quest || subnet < 0 || subnet >= int(m_world.subnets.size())) return false;
	Agent& me = m_world.me();
	me.subnet = subnet;
	me.docked = -1;
	me.downTurns = 0;
	m_world.pendingBattle = -1;
	m_world.subnets[size_t(subnet)].flownAt = -1;
	flySortie();
	return m_sortie.has_value();
}

} // namespace cr
