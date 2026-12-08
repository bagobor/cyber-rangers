// The docked panel's shop. data/gui/shop.xml says where things sit
// (shop_screen.cpp reads it); this file paints them and takes the clicks.
//
// On top: the ship, its stats, the power its guns draw and its slots. Below: one
// kind of gear at a time, a card each. A click selects a card and its price tag
// grows into the button; picking one of your slots compares the two and shows
// what the ship becomes (sim/fitting.h, tradeItem).

#include "game/hud.h"
#include "game/hud_items.h"
#include "game/hud_style.h"
#include "game/meshes.h"

#include "sim/standing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cr {

namespace {

constexpr float kGrowSeconds = 0.22f;
constexpr float kCardGap = 3.f;

const glm::vec4 kCard{ 0.04f, 0.1f, 0.14f, 1.f };
const glm::vec4 kCardEdge{ 0.13f, 0.28f, 0.35f, 1.f };
const glm::vec4 kLit{ 0.06f, 0.19f, 0.23f, 1.f };
const glm::vec4 kBack{ 0.022f, 0.05f, 0.075f, 1.f };	///< inside an unlit frame: roundRect needs a fill under its edge

glm::vec4 mix(const glm::vec4& a, const glm::vec4& b, float t) { return a + (b - a) * t; }
float ease(float t) { return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }
int degrees(float radians) { return int(std::lround(radians * 57.2958f)); }

/// The outline of an empty slot.
void dashes(fx::Painter& p, const fx::Box& b, const glm::vec4& c)
{
	for (float x = b.x0 + 1.f; x < b.x1 - 1.f; x += 7.f) {
		p.rect({ x, b.y0, std::min(x + 4.f, b.x1), b.y0 + 1.f }, c);
		p.rect({ x, b.y1 - 1.f, std::min(x + 4.f, b.x1), b.y1 }, c);
	}
	for (float y = b.y0 + 1.f; y < b.y1 - 1.f; y += 7.f) {
		p.rect({ b.x0, y, b.x0 + 1.f, std::min(y + 4.f, b.y1) }, c);
		p.rect({ b.x1 - 1.f, y, b.x1, std::min(y + 4.f, b.y1) }, c);
	}
}

fx::Box moved(const fx::Box& b, glm::vec2 by) { return { b.x0 + by.x, b.y0 + by.y, b.x1 + by.x, b.y1 + by.y }; }

std::string num(float v, int places)
{
	char buf[32];
	std::snprintf(buf, sizeof buf, "%.*f", places, v);
	return buf;
}

/// "label ........ value +delta", the delta green when it helps.
void statLine(fx::Painter& p, const fx::Box& b, const std::string& label, const std::string& value, float delta = 0.f, int places = 0,
	bool lessIsBetter = false, float fade = 1.f)
{
	const bool changed = std::abs(delta) >= (places ? 0.05f : 0.5f);
	float x = b.x1 - 3.f;
	if (changed && fade > 0.f) {
		const std::string d = (delta > 0.f ? "+" : "") + num(delta, places);
		const bool good = (delta > 0.f) != lessIsBetter;
		const float w = p.textWidth(d, true);
		p.text({ x - w, b.y0, x, b.y1 }, d, ui::withAlpha(good ? ui::good : ui::bad, fade), fx::Align::Left, true);
		x -= w + 4.f;
	}
	p.text({ b.x0 + 3.f, b.y0, x, b.y1 }, label, ui::dim, fx::Align::Left, true);
	p.text({ b.x0, b.y0, x, b.y1 }, value, ui::text, fx::Align::Right, true);
}

/// The rig's numbers as the header lists them.
struct Ship {
	float hull, firewall, speed, turn, evasion, hold, power;
};

Ship measure(const Agent& a)
{
	return { float(a.maxHull), float(a.maxFirewall), a.speed, float(degrees(turnRate(a))), std::round(a.evasion * 100.f),
		float(a.capacity), firepower(a) };
}

float coreOutput(const Agent& a) { return float(coreSpec(a.core).output) * systemsFactor(a); }

/// The modules, then one segment a gun, to scale; past the white line the core cannot feed them.
void powerBar(fx::Painter& p, const fx::Box& b, const Agent& a, int added)
{
	const float out = coreOutput(a);
	const float full = std::max(energyDemand(a), out) * 1.04f;
	auto x = [&](float v) { return b.x0 + b.w() * std::min(v / full, 1.f); };
	p.rect(b, glm::vec4(0.045f, 0.09f, 0.12f, 1.f));
	// the modules take theirs first, then one segment a gun
	float at = float(moduleDraw(a));
	if (at > 0.f) p.rect({ x(0.f), b.y0, x(std::min(at, out)) - 1.f, b.y1 }, glm::vec4(0.45f, 0.5f, 0.75f, 1.f));
	for (int i = 0; i < int(a.mounts.size()); ++i) {
		const Mount& m = a.mounts[size_t(i)];
		if (!m.armed || m.broken()) continue;
		const float v = float(weaponEnergy(m)) / float(shotInterval(weaponSpec(m.weapon)));
		const float end = at + v;
		if (at < out) p.rect({ x(at), b.y0, x(std::min(end, out)) - 1.f, b.y1 }, i == added ? ui::energy : glm::vec4(0.19f, 0.72f, 0.78f, 1.f));
		if (end > out) p.rect({ x(std::max(at, out)), b.y0, x(end) - 1.f, b.y1 }, ui::bad);
		at = end;
	}
	p.rect({ x(out) - 1.f, b.y0 - 2.f, x(out) + 1.f, b.y1 + 2.f }, ui::text);
}

std::vector<int> listed(const Server& s, ShopItem::Kind kind)
{
	std::vector<int> out;
	for (int i = 0; i < int(s.shop.size()); ++i)
		if (s.shop[size_t(i)].kind == kind) out.push_back(i);
	return out;
}

} // namespace

bool Hud::shopHasRelics() const
{
	const Agent& me = m_w.me();
	if (me.docked < 0) return false;
	return !me.relics.empty() || !listed(m_w.servers[size_t(me.docked)], ShopItem::Kind::Relic).empty();
}

void Hud::tickShop(float dt)
{
	for (int i = 0; i < int(m_shop.grow.size()); ++i) {
		float& g = m_shop.grow[size_t(i)];
		const float to = i == m_shop.item ? 1.f : 0.f;
		g = to > g ? std::min(to, g + dt / kGrowSeconds) : std::max(to, g - dt / kGrowSeconds);
	}
}

/// The picked slots that count for an item of `kind`.
std::vector<Fitted> Hud::shopGiveUp(ShopItem::Kind kind) const
{
	std::vector<Fitted> out;
	for (const Fitted& f : m_shop.giveUp)
		if (f.kind == kind || (kind == ShopItem::Kind::Chassis && f.kind != ShopItem::Kind::Relic)) out.push_back(f);
	return out;
}

/// A click on a slot: show its kind of gear and pick it (index -1: an empty one).
/// With a chassis in view several slots can be picked at once; otherwise one.
void Hud::shopPick(ShopCat cat, ShopItem::Kind kind, int index)
{
	const bool forShip = m_shop.cat == ShopCat::Ship && kind != ShopItem::Kind::Relic && index >= 0;
	if (!forShip && m_shop.cat != cat) {
		m_shop.cat = cat;
		m_shop.item = -1;
		m_shop.giveUp.clear();
		m_scroll = 0.f;
	}
	auto same = [&](const Fitted& f) { return f.kind == kind && f.index == index; };
	const bool had = std::any_of(m_shop.giveUp.begin(), m_shop.giveUp.end(), same);
	if (!forShip) m_shop.giveUp.clear();
	if (had) m_shop.giveUp.erase(std::remove_if(m_shop.giveUp.begin(), m_shop.giveUp.end(), same), m_shop.giveUp.end());
	else if (index >= 0) m_shop.giveUp.push_back({ kind, index });
}

/// The ship from its model: flat shaded, far triangles first.
void Hud::shipPicture(fx::Painter& p, const fx::Box& b, int chassis)
{
	if (!meshes) return;
	const Shape& shape = meshes->rigShape(chassis);
	const float yaw = 0.61f, pitch = 0.56f;
	const glm::mat3 turn = glm::mat3({ 1.f, 0.f, 0.f }, { 0.f, std::cos(pitch), std::sin(pitch) }, { 0.f, -std::sin(pitch), std::cos(pitch) }) *
		glm::mat3({ std::cos(yaw), 0.f, -std::sin(yaw) }, { 0.f, 1.f, 0.f }, { std::sin(yaw), 0.f, std::cos(yaw) });
	struct Tri {
		glm::vec3 v[3];
		float depth;
		glm::vec4 color;
	};
	std::vector<Tri> tris;
	glm::vec3 lo(1e9f), hi(-1e9f);
	for (const fx::Model* model : { shape.body.get(), shape.trim.get() }) {
		if (!model) continue;
		const bool trim = model == shape.trim.get();
		std::vector<glm::mat4> world;
		model->globals(model->restPose(), world);
		auto add = [&](const fx::ModelPrimitive& prim, const glm::mat4& m) {
			for (uint32_t i = 0; i + 2 < prim.indexCount; i += 3) {
				Tri t;
				for (int k = 0; k < 3; ++k) {
					const fx::ModelVertex& v = model->vertices[size_t(int(model->indices[prim.firstIndex + i + uint32_t(k)]) + prim.vertexOffset)];
					t.v[k] = turn * glm::vec3(m * glm::vec4(v.pos, 1.f));
					lo = glm::min(lo, t.v[k]);
					hi = glm::max(hi, t.v[k]);
				}
				const glm::vec3 n = glm::cross(t.v[1] - t.v[0], t.v[2] - t.v[0]);
				const float len = glm::length(n);
				if (len < 1e-9f) continue;
				const float lit = std::min(1.f, std::abs(glm::dot(n / len, glm::normalize(glm::vec3(-0.4f, 0.7f, 0.6f)))));
				t.color = trim ? ui::cyan : glm::vec4(glm::vec3(0.09f, 0.2f, 0.26f) + glm::vec3(0.34f, 0.44f, 0.48f) * lit, 1.f);
				t.depth = (t.v[0].z + t.v[1].z + t.v[2].z) / 3.f + (trim ? 0.002f : 0.f);
				tris.push_back(t);
			}
		};
		for (size_t n = 0; n < model->nodes.size(); ++n)
			if (model->nodes[n].mesh >= 0)
				for (const fx::ModelPrimitive& prim : model->meshes[size_t(model->nodes[n].mesh)].primitives) add(prim, world[n]);
	}
	if (tris.empty()) return;
	std::sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& c) { return a.depth < c.depth; });
	const glm::vec3 size = glm::max(hi - lo, glm::vec3(1e-3f)), mid = (lo + hi) * 0.5f;
	const float scale = std::min(b.w() * 0.86f / size.x, b.h() * 0.86f / size.y);
	const glm::vec2 c{ (b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f };
	auto at = [&](const glm::vec3& v) { return c + glm::vec2(v.x - mid.x, mid.y - v.y) * scale; };
	for (const Tri& t : tris) p.triangle(at(t.v[0]), at(t.v[1]), at(t.v[2]), t.color);
}

/// The ship, its numbers, its power and its slots; `after` is the rig as the
/// selected card would leave it (`preview`), or as it is.
void Hud::shopHeader(fx::Painter& p, const Agent& after, bool preview, ShopItem::Kind kind)
{
	const ShopWindows& w = shopWindows;
	const Agent& me = m_w.me();
	const Ship now = measure(me), next = measure(after);
	const int chassis = preview ? after.chassis : me.chassis;

	struct Line {
		const char* label;
		float Ship::*value;
		int places;
		const char* unit;
		const char* tip;
	};
	static const Line kWide[] = { { "Hull", &Ship::hull, 0, "", "" }, { "Firewall", &Ship::firewall, 0, "", "" },
		{ "Speed", &Ship::speed, 1, "", "" }, { "Turn", &Ship::turn, 0, "", "Degrees the nose swings in a full-speed battle round" },
		{ "Evasion", &Ship::evasion, 0, "%", "" }, { "Hold", &Ship::hold, 0, "", "" },
		{ "Firepower", &Ship::power, 1, "", "Damage landed in an average round, range and arc aside" } };
	static const Line kShort[] = { kWide[0], kWide[2], kWide[6], kWide[1], kWide[5] };
	const Line* lines = w.brief ? kShort : kWide;
	const int count = w.brief ? 5 : 7;
	for (int i = 0; i < count && i < int(w.stats.size()); ++i) {
		const Line& l = lines[i];
		const float d = next.*l.value - now.*l.value;
		const bool changed = std::abs(d) >= (l.places ? 0.05f : 0.5f);
		if (changed) p.rect(w.stats[size_t(i)], kLit);
		statLine(p, w.stats[size_t(i)], l.label, num(next.*l.value, l.places) + l.unit, changed ? d : 0.f, l.places);
		if (m_in->pressAt.x > -1e3f) tip(w.stats[size_t(i)], l.tip);	// not where a drag came to rest
	}

	// power ------------------------------------------------------------
	const float out = coreOutput(after), draw = energyDemand(after), before = energyDemand(me);
	const int added = preview && kind == ShopItem::Kind::Weapon ? int(after.mounts.size()) - 1 : -1;
	const bool short_ = draw > out + 1e-3f;
	const bool changed = std::abs(draw - before) > 0.05f || std::abs(out - coreOutput(me)) > 0.05f;
	auto round1 = [](float v) { return std::abs(v - std::round(v)) < 0.05f ? num(v, 0) : num(v, 1); };
	const bool swaps = !m_shop.giveUp.empty() || kind == ShopItem::Kind::Core || kind == ShopItem::Kind::Chassis;
	std::string text = std::string(!changed ? "" : swaps ? "after swap " : "after buying ") + round1(draw) + " of " + round1(out);
	if (short_) text += ": guns fire at " + num(fireRate(after) * 100.f, 0) + "%";
	if (changed) text += " (now " + round1(before) + ")";
	else if (!short_) text += " a round";
	if (w.brief) {
		const fx::Box& cell = w.stats[5];
		if (changed) p.rect(cell, kLit);
		statLine(p, cell, "Power", round1(draw) + "/" + round1(out), changed ? draw - before : 0.f, 1, true);
	} else {
		p.text(w.powerText, "Power", ui::label, fx::Align::Left, true);
		p.text(w.powerText, text, short_ ? ui::bad : ui::good, fx::Align::Right, true);
	}
	powerBar(p, w.powerBar, after, added);
	tip(w.powerBar, "What the guns draw each round against what the energy core makes");

	// the picture is the chassis's slot --------------------------------
	const auto clicked = [&](const fx::Box& b) {
		if (!m_in->blocked) m_buttons.push_back(b);
		return m_in->released && b.contains(m_in->mouse) && b.contains(m_in->pressAt);
	};
	if (!w.brief) {
		const bool on = m_shop.cat == ShopCat::Ship;
		p.roundRect(w.ship, on ? kLit : kBack, 2.f, w.ship.contains(m_in->mouse) || on ? ui::plateHot : kCardEdge, 1.f);
		shipPicture(p, { w.ship.x0, w.ship.y0, w.ship.x1, w.ship.y1 - 16.f }, chassis);
		p.text({ w.ship.x0, w.ship.y1 - 18.f, w.ship.x1, w.ship.y1 - 2.f }, chassisSpec(chassis).name, ui::text, fx::Align::Center, true);
		if (clicked(w.ship)) shopPick(ShopCat::Ship, ShopItem::Kind::Chassis, -1);
	} else {
		shipPicture(p, w.ship, chassis);
	}

	const bool relics = shopHasRelics();
	const int mounts = chassisSpec(me.chassis).mounts, slots = chassisSpec(me.chassis).slots;
	auto picked = [&](ShopItem::Kind k, int i) {
		return std::any_of(m_shop.giveUp.begin(), m_shop.giveUp.end(), [&](const Fitted& f) { return f.kind == k && f.index == i; });
	};
	if (w.brief) {
		// a tab a kind, with a pip a slot
		struct Tab {
			ShopCat cat;
			std::string label;
			Icon icon;
			int used, all;
		};
		std::vector<Tab> tabs{ { ShopCat::Guns, "Guns", Icon::Laser, int(me.mounts.size()), mounts },
			{ ShopCat::Modules, "Mods", Icon::Module, int(me.modules.size()), slots } };
		if (relics) tabs.push_back({ ShopCat::Relics, "Relics", Icon::Relic, int(me.relics.size()), kRelicSlots });
		tabs.push_back({ ShopCat::Core, std::string("Core ") + tierName(me.core), Icon::Core, 0, 0 });
		tabs.push_back({ ShopCat::Ship, "Ship", Icon::Chassis, 0, 0 });
		const float x0 = w.tabs.front().x0, each = (w.tabs.back().x1 - x0 - 4.f * float(tabs.size() - 1)) / float(tabs.size());
		for (size_t i = 0; i < tabs.size(); ++i) {
			const Tab& t = tabs[i];
			const float x = x0 + float(i) * (each + 4.f);
			const fx::Box b{ x, w.tabs.front().y0, x + each, w.tabs.front().y1 };
			const bool on = m_shop.cat == t.cat;
			p.roundRect(b, on ? kLit : kBack, 2.f, on ? ui::cyan : kCardEdge, 1.f);
			const float pips = float(t.all) * 6.f;
			const float wide = 18.f + p.textWidth(t.label, true) + (t.all ? 5.f + pips : 0.f);
			float tx = b.x0 + std::max(3.f, (b.w() - wide) * 0.5f);
			drawIcon(p, t.icon, { tx + 6.f, (b.y0 + b.y1) * 0.5f }, 13.f, ui::label);
			tx += 18.f;
			p.text({ tx, b.y0, b.x1, b.y1 }, t.label, ui::text, fx::Align::Left, true);
			tx += p.textWidth(t.label, true) + 5.f;
			for (int k = 0; k < t.all; ++k) {
				const fx::Box pip{ tx + float(k) * 6.f, b.y0 + 9.f, tx + float(k) * 6.f + 4.f, b.y1 - 9.f };
				p.roundRect(pip, k < t.used ? ui::label : kBack, 0.f, ui::label, 1.f);
			}
			if (clicked(b)) shopPick(t.cat, ShopItem::Kind::Chassis, -1);
		}
		return;
	}

	auto cell = [&](const fx::Box& b, bool filled, Icon icon, int tier, bool on, bool ghost) {
		const glm::vec4 edge = on || ghost ? ui::cyan : b.contains(m_in->mouse) ? ui::plateHot : kCardEdge;
		if (ghost || !filled) {
			if (on) p.rect(b, kLit);
			dashes(p, b, edge);
			if (!ghost) return;
		} else {
			p.roundRect(b, on ? kLit : kBack, 2.f, edge, on ? 2.f : 1.f);
		}
		drawIcon(p, icon, { (b.x0 + b.x1) * 0.5f - 1.f, (b.y0 + b.y1) * 0.5f - 1.f }, 17.f, ghost ? ui::cyan : ui::label);
		if (tier > 0) p.text({ b.x0, b.y1 - 12.f, b.x1 - 2.f, b.y1 }, tierName(tier) + 3, ui::dim, fx::Align::Right, true);
	};
	const char* names[] = { "Guns", "Modules", "Relics" };
	const ShopCat cats[] = { ShopCat::Guns, ShopCat::Modules, ShopCat::Relics };
	const ShopItem::Kind kinds[] = { ShopItem::Kind::Weapon, ShopItem::Kind::Module, ShopItem::Kind::Relic };
	const int have[] = { int(me.mounts.size()), int(me.modules.size()), int(me.relics.size()) };
	const int room[] = { mounts, slots, kRelicSlots };
	const Server& s = m_w.servers[size_t(me.docked)];
	for (int r = 0; r < 3; ++r) {
		if (r == 2 && !relics) continue;
		if (m_shop.cat == cats[r]) p.rect(w.rows[r], ui::withAlpha(kLit, 0.45f));
		p.text({ w.rowName[r].x0, w.rowName[r].y0, w.rowName[r].x1, w.rowName[r].y1 - 2.f }, names[r], ui::label, fx::Align::Left, true);
		if (clicked(w.rowName[r])) shopPick(cats[r], kinds[r], -1);
		// where the selected card would go, when it needs no slot given up
		const bool goes = preview && m_shop.item >= 0 && m_shop.item < int(s.shop.size()) && s.shop[size_t(m_shop.item)].kind == kinds[r] &&
			shopGiveUp(kinds[r]).empty();
		for (int i = 0; i < room[r] && i < int(w.cells[r].size()); ++i) {
			const fx::Box& b = w.cells[r][size_t(i)];
			const bool filled = i < have[r];
			int tier = 0;
			Icon icon = Icon::Module;
			std::string name = "Empty";
			if (filled) {
				const ShopItem it = r == 0 ? ShopItem{ kinds[r], int(me.mounts[size_t(i)].weapon), me.mounts[size_t(i)].tier, 0 }
					: r == 1 ? ShopItem{ kinds[r], int(me.modules[size_t(i)].kind), me.modules[size_t(i)].tier, 0 }
					: ShopItem{ kinds[r], int(me.relics[size_t(i)]), 1, 0 };
				icon = itemIcon(it);
				tier = r < 2 ? it.tier : 0;
				name = itemName(it);
			}
			const bool ghost = goes && i == have[r];
			if (ghost) {
				icon = itemIcon(s.shop[size_t(m_shop.item)]);
				tier = r < 2 ? s.shop[size_t(m_shop.item)].tier : 0;
			}
			cell(b, filled, icon, tier, picked(kinds[r], i), ghost);
			tip(b, name);
			if (clicked(b)) shopPick(cats[r], kinds[r], filled ? i : -1);
		}
	}
	p.text({ w.coreName.x0, w.coreName.y0, w.coreName.x1, w.coreName.y1 }, "Core", ui::label, fx::Align::Left, true);
	cell(w.core, true, Icon::Core, me.core, m_shop.cat == ShopCat::Core, false);
	tip(w.core, std::string("Energy core ") + tierName(me.core));
	if (clicked(w.core)) shopPick(ShopCat::Core, ShopItem::Kind::Core, -1);
}

/// Item `index` of the shop here, as a card from `y` down.
void Hud::shopCard(fx::Painter& p, int index, float y, const fx::Box& list)
{
	const Agent& me = m_w.me();
	const Server& s = m_w.servers[size_t(me.docked)];
	const ShopItem& it = s.shop[size_t(index)];
	const bool on = m_shop.item == index;
	const float g = ease(m_shop.grow[size_t(index)]);
	const std::vector<Fitted> give = on ? shopGiveUp(it.kind) : std::vector<Fitted>{};
	const bool pick = on && shopWindows.brief && it.kind != ShopItem::Kind::Core;
	const CardKind kind = it.kind == ShopItem::Kind::Weapon ? GunCard : it.kind == ShopItem::Kind::Core ? CoreCard : LineCard;
	const CardShape& shape = shopWindows.cards[kind][pick];
	const fx::Box card{ list.x0, y, list.x1, y + shape.height };
	if (card.y1 < list.y0 || card.y0 > list.y1) return;
	const glm::vec2 o{ card.x0, card.y0 };
	const fx::Box tag = moved(shape.tag, o);

	const bool hot = card.contains(m_in->mouse);
	p.roundRect(card, kCard, 2.f, mix(hot ? ui::plateHot : kCardEdge, ui::cyan, g), 1.f + g);
	const fx::Box icon = moved(shape.icon, o), name = moved(shape.name, o);
	drawIcon(p, itemIcon(it), { (icon.x0 + icon.x1) * 0.5f, (icon.y0 + icon.y1) * 0.5f }, 18.f,
		it.kind == ShopItem::Kind::Relic ? ui::warn : ui::label);
	p.text(name, itemName(it), it.kind == ShopItem::Kind::Relic ? ui::warn : ui::text, fx::Align::Left, true);

	// what it is compared with: a gun's picked slot, a core's own bay
	const bool mine = (it.kind == ShopItem::Kind::Chassis && it.id == me.chassis) || (it.kind == ShopItem::Kind::Core && it.tier == me.core);
	const Mount* old = it.kind == ShopItem::Kind::Weapon && !give.empty() ? &me.mounts[size_t(give.front().index)] : nullptr;
	const bool coreCompare = it.kind == ShopItem::Kind::Core && on && !mine;
	if (kind == GunCard) {
		const Mount m{ Weapon(it.id), it.tier };
		const WeaponSpec& spec = weaponSpec(m.weapon);
		auto arc = [](const WeaponSpec& w) { return w.arc >= kAllRound ? 360 : 5 * int(std::lround(float(degrees(2.f * w.arc)) / 5.f)); };
		auto acc = [](const Mount& w) { return int(weaponAccuracy(w) * 100.f + 0.5f); };
		const WeaponSpec* was = old ? &weaponSpec(old->weapon) : nullptr;
		const auto stat = [&](int i) { return moved(shape.stats[size_t(i)], o); };
		statLine(p, stat(0), "Damage", std::to_string(weaponDamage(m)), old ? float(weaponDamage(m) - weaponDamage(*old)) : 0.f, 0, false, g);
		statLine(p, stat(1), "Range", num(spec.range, 0), old ? spec.range - was->range : 0.f, 0, false, g);
		statLine(p, stat(2), "Accuracy", std::to_string(acc(m)) + "%", old ? float(acc(m) - acc(*old)) : 0.f, 0, false, g);
		const bool round = spec.arc >= kAllRound || (was && was->arc >= kAllRound);
		statLine(p, stat(3), "Arc", spec.arc >= kAllRound ? std::string("all round") : std::to_string(arc(spec)),
			old && !round ? float(arc(spec) - arc(*was)) : 0.f, 0, false, g);
		const int every = shotInterval(spec);
		statLine(p, stat(4), "Rate", every <= 1 ? std::string("every round") : "1 in " + std::to_string(every));
		statLine(p, stat(5), "Energy", std::to_string(weaponEnergy(m)), old ? float(weaponEnergy(m) - weaponEnergy(*old)) : 0.f, 0, true, g);
		if (spec.splash > 0.f && list.contains(m_in->mouse)) tip(name, "Splash: hits everything near the target");
	} else if (kind == CoreCard) {
		const CoreSpec &c = coreSpec(it.tier), &had = coreSpec(me.core);
		const auto stat = [&](int i) { return moved(shape.stats[size_t(i)], o); };
		statLine(p, stat(0), "Output", std::to_string(c.output), coreCompare ? float(c.output - had.output) : 0.f, 0, false, g);
		statLine(p, stat(1), "Store", std::to_string(c.store), coreCompare ? float(c.store - had.store) : 0.f, 0, false, g);
		statLine(p, stat(2), "Firewall", std::to_string(c.firewall), coreCompare ? float(c.firewall - had.firewall) : 0.f, 0, false, g);
	} else {
		std::string line = itemLine(it);
		if (it.kind == ShopItem::Kind::Chassis) {
			const ChassisSpec& c = chassisSpec(it.id);
			line = std::to_string(c.mounts) + " gun mounts, " + std::to_string(c.slots) + " module slots, core up to " + tierName(c.core);
		}
		if (it.kind == ShopItem::Kind::Module && it.tier > 1)	// half a point a mark above Mk I
			line += ", draws " + std::to_string((it.tier - 1) / 2) + ((it.tier - 1) % 2 ? ".5" : "") + " power";
		p.text(moved(shape.line, o), line, ui::dim, fx::Align::Left, true);
	}

	// the price tag, which grows into the button -----------------------
	const bool tooBig = it.kind == ShopItem::Kind::Core && it.tier > chassisSpec(me.chassis).core;
	const std::string need = mine || tooBig ? std::string() : unlockNeed(m_w, me.docked, shopItemTier(it), false);
	bool buy = false;
	fx::Box button{ tag.x1, tag.y0, tag.x1, tag.y1 };	// empty until there is one
	if (mine) {
		p.text(tag, "fitted", ui::dim, fx::Align::Right, true);
	} else if (tooBig) {
		p.text(tag, "bay too small", ui::dim, fx::Align::Right, true);
		if (list.contains(m_in->mouse)) tip(tag, std::string("Your ") + chassisSpec(me.chassis).name + "'s core bay takes up to " + tierName(chassisSpec(me.chassis).core) +
			": a bigger chassis fits this core");
	} else if (!need.empty()) {
		lockChip(p, { tag.x1 - 76.f, tag.y0 + 1.f, tag.x1, tag.y1 - 1.f }, need);
	} else {
		const int price = shopPrice(m_w, me, me.docked, index);
		const Trade t = tradeItem(m_w, m_w.player, index, give);
		const int pay = t.fits ? t.cost : price;
		const int shown = int(std::lround(float(price) + float(pay - price) * g));
		const std::string amount = shown == 0 ? std::string("Free") : (shown < 0 ? "+" + thousands(-shown) : thousands(shown)) + " cr";
		const std::string verb = give.empty() ? "BUY" : "SWAP";
		const bool can = on && t.ok && !busy;
		const float word = (p.textWidth(verb, true) + 8.f) * g;
		const float wide = p.textWidth(amount, true) + word + 24.f * g;
		button = { tag.x1 - wide, tag.y0, tag.x1, tag.y1 };
		const bool over = can && button.contains(m_in->mouse);
		const glm::vec4 idle = price > me.credits ? ui::bad : ui::warn;
		if (g > 0.f) {
			const bool live = t.ok || !on;
			const glm::vec4 fill = live ? (over ? ui::accentHot : ui::accent) : glm::vec4(0.045f, 0.085f, 0.115f, 1.f);
			p.roundRect(button, ui::withAlpha(fill, g), 2.f, ui::withAlpha(live ? fill : kCardEdge, g), 1.f);
		}
		const glm::vec4 ink = mix(idle, !on || t.ok ? ui::text : ui::dim, g);
		float x = button.x0 + 12.f * g;
		if (g > 0.f) p.text({ x, button.y0, button.x1, button.y1 }, verb, ui::withAlpha(ink, g * g), fx::Align::Left, true);
		x += word;
		p.text({ x, button.y0, button.x1 + 2.f, button.y1 }, amount, ink, fx::Align::Left, true);
		if (on && g > 0.5f && !m_in->blocked && list.contains(m_in->mouse) && button.contains(m_in->mouse)) {
			if (m_in->released && button.contains(m_in->pressAt)) {
				if (can) buy = true;
				else if (!t.ok) toast(t.why, true);
			}
		}
	}

	std::string versus;
	static const char* const kShort[] = { "Laser", "Frag", "Bomb" };
	if (old) versus = std::string("vs your ") + kShort[int(old->weapon)] + " " + (tierName(old->tier) + 3);
	else if (coreCompare) versus = std::string("vs your ") + tierName(me.core);
	if (!versus.empty()) {
		const float x = name.x0 + p.textWidth(itemName(it), true) + 10.f;
		const float room = button.x0 - 8.f - x;
		if (p.textWidth(versus, true) > room && old) versus = std::string("vs ") + (tierName(old->tier) + 3);
		if (p.textWidth(versus, true) <= room) p.text({ x, name.y0, tag.x1, name.y1 }, versus, ui::withAlpha(ui::dim, g), fx::Align::Left, true);
	}

	// the slots to give up, where the header has no room for them ------
	if (pick) {
		struct Slot {
			Fitted f;
			Icon icon;
			int tier;
		};
		std::vector<Slot> slots;
		if (it.kind == ShopItem::Kind::Weapon || it.kind == ShopItem::Kind::Chassis)
			for (int i = 0; i < int(me.mounts.size()); ++i)
				slots.push_back({ { ShopItem::Kind::Weapon, i },
					itemIcon({ ShopItem::Kind::Weapon, int(me.mounts[size_t(i)].weapon), 1, 0 }), me.mounts[size_t(i)].tier });
		if (it.kind == ShopItem::Kind::Module || it.kind == ShopItem::Kind::Chassis)
			for (int i = 0; i < int(me.modules.size()); ++i)
				slots.push_back({ { ShopItem::Kind::Module, i }, Icon::Module, me.modules[size_t(i)].tier });
		if (it.kind == ShopItem::Kind::Relic)
			for (int i = 0; i < int(me.relics.size()); ++i) slots.push_back({ { ShopItem::Kind::Relic, i }, Icon::Relic, 0 });
		for (size_t i = 0; i < slots.size() && i < shape.picks.size(); ++i) {
			const Slot& sl = slots[i];
			const fx::Box b = moved(shape.picks[i], o);
			const bool picked = std::any_of(give.begin(), give.end(), [&](const Fitted& f) { return f.kind == sl.f.kind && f.index == sl.f.index; });
			p.roundRect(b, picked ? kLit : kBack, 2.f, picked ? ui::cyan : kCardEdge, picked ? 2.f : 1.f);
			drawIcon(p, sl.icon, { (b.x0 + b.x1) * 0.5f - 1.f, (b.y0 + b.y1) * 0.5f }, 15.f, ui::label);
			if (sl.tier > 0) p.text({ b.x0, b.y1 - 11.f, b.x1 - 2.f, b.y1 }, tierName(sl.tier) + 3, ui::dim, fx::Align::Right, true);
			if (!m_in->blocked && list.contains({ (b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f })) {
				m_buttons.push_back(b);
				if (m_in->released && b.contains(m_in->mouse) && b.contains(m_in->pressAt)) {
					shopPick(it.kind == ShopItem::Kind::Weapon ? ShopCat::Guns : it.kind == ShopItem::Kind::Module ? ShopCat::Modules
							: it.kind == ShopItem::Kind::Relic ? ShopCat::Relics : ShopCat::Ship, sl.f.kind, sl.f.index);
					return;
				}
			}
		}
		if (shape.picks.size() > 0 && card.contains(m_in->pressAt) && m_in->pressAt.y >= moved(shape.picks[0], o).y0) return;
	}

	if (buy) {
		std::string why;
		const std::string bought = itemName(it);
		if (swapItem(m_w, m_w.player, index, give, &why)) toast("Fitted: " + bought);
		else toast(why, true);
		m_shop.item = -1;
		m_shop.giveUp.clear();
		return;
	}

	// a click on the rest of the card selects it
	if (!m_in->blocked && list.contains(m_in->mouse)) {
		const fx::Box seen{ card.x0, std::max(card.y0, list.y0), card.x1, std::min(card.y1, list.y1) };
		if (seen.h() > 12.f) m_buttons.push_back(on && g > 0.5f && button.w() > 0.f ? button : seen);
		if (m_in->released && card.contains(m_in->mouse) && card.contains(m_in->pressAt) && !on) {
			m_shop.item = index;
			m_shop.reveal = true;
		}
	}
}

void Hud::shopArt(fx::Painter& p, const fx::Box& body)
{
	const ShopWindows& w = shopWindows;
	if (w.stats.empty()) return;	// the windows are placed from the next frame
	const Agent& me = m_w.me();
	if (me.chassis < 0) return;
	const Server& s = m_w.servers[size_t(me.docked)];
	if (m_shop.server != me.docked) m_shop = Shop{ ShopCat::Guns, me.docked, -1, {}, {}, false };
	if (m_shop.cat == ShopCat::Relics && !shopHasRelics()) m_shop.cat = ShopCat::Guns;
	m_shop.grow.resize(s.shop.size(), 0.f);

	const ShopItem::Kind kinds[] = { ShopItem::Kind::Weapon, ShopItem::Kind::Module, ShopItem::Kind::Relic, ShopItem::Kind::Core,
		ShopItem::Kind::Chassis };
	const ShopItem::Kind kind = kinds[int(m_shop.cat)];
	const std::vector<int> items = listed(s, kind);
	if (std::find(items.begin(), items.end(), m_shop.item) == items.end()) m_shop.item = -1;
	// slots sold since they were picked
	m_shop.giveUp.erase(std::remove_if(m_shop.giveUp.begin(), m_shop.giveUp.end(), [&](const Fitted& f) {
		const size_t have = f.kind == ShopItem::Kind::Weapon ? me.mounts.size() : f.kind == ShopItem::Kind::Module ? me.modules.size() : me.relics.size();
		return f.index >= int(have);
	}), m_shop.giveUp.end());

	// the rig as the selected card would leave it
	Agent after = me;
	bool preview = false;
	if (m_shop.item >= 0) {
		const Trade t = tradeItem(m_w, m_w.player, m_shop.item, shopGiveUp(kind));
		if (t.fits) {
			after = t.after;
			preview = true;
		}
	}
	shopHeader(p, after, preview, kind);

	// "Shop items", the kind, and what a trade-in is worth
	const char* names[] = { "Attack suites", "Core modules", "Zero-day relics", "Energy cores", "Chassis" };
	p.text(w.head, "Shop items", ui::text, fx::Align::Left, w.brief);
	float x = w.head.x0 + p.textWidth("Shop items", w.brief) + 10.f;
	const char* heading = names[int(m_shop.cat)];
	p.text({ x, w.head.y0, w.head.x1, w.head.y1 }, heading, ui::label, fx::Align::Left, true);
	x += p.textWidth(heading, true) + 10.f;
	const std::string note = m_shop.cat == ShopCat::Ship ? "your old one counts in at 60%"
		: m_shop.cat == ShopCat::Core ? "your old one counts in at half" : "";
	const float end = w.head.x1 - (note.empty() ? 0.f : p.textWidth(note, true) + 10.f);
	if (end > x) p.rect({ x, (w.head.y0 + w.head.y1) * 0.5f, end, (w.head.y0 + w.head.y1) * 0.5f + 1.f }, kCardEdge);
	p.text(w.head, note, ui::dim, fx::Align::Right, true);

	// the cards ---------------------------------------------------------
	const fx::Box list = w.list;
	auto heightOf = [&](int index) {
		const ShopItem::Kind k = s.shop[size_t(index)].kind;
		const CardKind c = k == ShopItem::Kind::Weapon ? GunCard : k == ShopItem::Kind::Core ? CoreCard : LineCard;
		return w.cards[c][m_shop.item == index && w.brief && k != ShopItem::Kind::Core].height + kCardGap;
	};
	float whole = 0.f, top = 0.f, bottom = 0.f;
	for (int i : items) {
		if (i == m_shop.item) {
			top = whole;
			bottom = whole + heightOf(i) - kCardGap;
		}
		whole += heightOf(i);
	}
	const float overflow = std::max(0.f, whole - kCardGap - list.h());
	if (m_shop.reveal && m_shop.item >= 0) m_scroll = std::clamp(m_scroll, std::max(0.f, bottom - list.h()), top);
	m_shop.reveal = false;
	const float scroll = scrollWithin(overflow);

	p.pushClip(list);
	float y = list.y0 - scroll;
	for (int i : items) {
		const float h = heightOf(i);
		shopCard(p, i, y, list);
		// a purchase can take an entry off the shelf (a relic): draw the rest next frame
		if (i >= int(s.shop.size()) || s.shop.size() != m_shop.grow.size()) break;
		y += h;
	}
	if (items.empty()) p.text({ list.x0, list.y0, list.x1, list.y0 + 22.f }, "Nothing of that kind on the shelves here", ui::dim, fx::Align::Left, true);
	p.popClip();

	if (overflow > 0.f) {	// there is more: where this view sits in it, in the panel's margin
		p.popClip();
		const float all = list.h() + overflow, y0 = list.y0 + list.h() * scroll / all;
		p.rect({ body.x1 + 4.f, list.y0, body.x1 + 6.f, list.y1 }, ui::withAlpha(ui::plate, 0.4f));
		p.rect({ body.x1 + 4.f, y0, body.x1 + 6.f, y0 + list.h() * list.h() / all }, ui::plateHot);
		p.pushClip(body);
	}
}

} // namespace cr
