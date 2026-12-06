// The prototype lab at R&D Sandboxes (prototypes.h).

#include "sim/prototypes.h"
#include "sim/fitting.h"

#include <algorithm>
#include <cmath>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

const BlueprintSpec kSpecs[kBlueprints] = {
	// name                          blurb                                                       cores credits needs
	{ "Mk IV laser-icebreaker", "Carrier point-defence code: faster, harder bolts", 2, 3000, -1 },
	{ "Mk IV fragmentation packet", "A bay's flak routines folded into a wider, deadlier spread", 2, 3500, -1 },
	{ "Mk IV logic-bomb", "Shield-cracking payloads from the Carrier's own overload code", 3, 5000, -1 },
	{ "Mk IV energy core", "A Carrier's reactor kernel, cut down to fit a rig", 3, 4000, -1 },
	{ "Mk IV core modules", "Every module kind rebuilt on carrier silicon", 5, 7000, -1 },
	{ "Leviathan chassis", "A Carrier's frame: six mounts and a Mk IV core bay", 6, 10000, int(Blueprint::Core) },
};

bool atSandbox(const World& w, const Agent& a, std::string* why)
{
	if (a.docked < 0 || w.servers[size_t(a.docked)].kind != ServerKind::RnD) return fail(why, "dock at an R&D Sandbox first");
	return true;
}

} // namespace

const BlueprintSpec& blueprintSpec(Blueprint b) { return kSpecs[std::clamp(int(b), 0, kBlueprints - 1)]; }

bool knows(const Agent& a, Blueprint b) { return (a.blueprints >> unsigned(b)) & 1u; }

bool canResearch(const World& w, int agent, Blueprint b, std::string* why)
{
	const Agent& a = w.agents[size_t(agent)];
	if (!atSandbox(w, a, why)) return false;
	const BlueprintSpec& s = blueprintSpec(b);
	if (knows(a, b)) return fail(why, "already researched");
	if (s.needs >= 0 && !knows(a, Blueprint(s.needs))) {
		if (why) *why = std::string("needs the ") + blueprintSpec(Blueprint(s.needs)).name + " blueprint first";
		return false;
	}
	if (a.cores < s.cores) return fail(why, "not enough carrier cores: clear Carrier rifts");
	if (a.credits < s.credits) return fail(why, "not enough credits");
	return true;
}

bool researchBlueprint(World& w, int agent, Blueprint b, std::string* why)
{
	if (!canResearch(w, agent, b, why)) return false;
	Agent& a = w.agents[size_t(agent)];
	const BlueprintSpec& s = blueprintSpec(b);
	a.cores -= s.cores;
	a.credits -= s.credits;
	a.blueprints |= 1u << unsigned(b);
	if (a.kind == AgentKind::Player)
		w.say(NewsKind::Player, std::string("The prototype lab at ") + w.servers[size_t(a.docked)].name + " finishes the " + s.name +
			" blueprint. Any R&D Sandbox can build it now.");
	return true;
}

std::vector<ShopItem> prototypeBay(const Agent& a)
{
	std::vector<ShopItem> bay;
	auto add = [&](ShopItem::Kind kind, int id, int tier) {
		ShopItem it{ kind, id, tier, 0 };
		switch (kind) {
		case ShopItem::Kind::Chassis: it.price = chassisSpec(id).price; break;
		case ShopItem::Kind::Weapon: it.price = weaponPrice(Weapon(id), tier); break;
		case ShopItem::Kind::Module: it.price = modulePrice(ModuleKind(id), tier); break;
		case ShopItem::Kind::Core: it.price = corePrice(tier); break;
		case ShopItem::Kind::Relic: break;
		}
		bay.push_back(it);
	};
	if (knows(a, Blueprint::Leviathan)) add(ShopItem::Kind::Chassis, kLeviathan, 1);
	if (knows(a, Blueprint::Core)) add(ShopItem::Kind::Core, 0, kTopMark);
	if (knows(a, Blueprint::Icebreaker)) add(ShopItem::Kind::Weapon, int(Weapon::Icebreaker), kTopMark);
	if (knows(a, Blueprint::FragPacket)) add(ShopItem::Kind::Weapon, int(Weapon::FragPacket), kTopMark);
	if (knows(a, Blueprint::LogicBomb)) add(ShopItem::Kind::Weapon, int(Weapon::LogicBomb), kTopMark);
	if (knows(a, Blueprint::Modules))
		for (int k = 0; k < kModuleKinds; ++k) add(ShopItem::Kind::Module, k, kTopMark);
	return bay;
}

int prototypePrice(const Agent& a, const ShopItem& item)
{
	float price = float(item.price);
	if (item.kind == ShopItem::Kind::Chassis && a.chassis >= 0) price -= float(chassisSpec(a.chassis).price) * 0.6f;
	if (item.kind == ShopItem::Kind::Core) price -= float(sellValue(a, ShopItem::Kind::Core, 0));
	return std::max(0, int(std::lround(price)));
}

bool buyPrototype(World& w, int agent, int index, std::string* why)
{
	Agent& a = w.agents[size_t(agent)];
	if (!atSandbox(w, a, why)) return false;
	const std::vector<ShopItem> bay = prototypeBay(a);
	if (index < 0 || index >= int(bay.size())) return fail(why, "no such blueprint");
	return fitItem(a, bay[size_t(index)], prototypePrice(a, bay[size_t(index)]), why);
}

} // namespace cr
