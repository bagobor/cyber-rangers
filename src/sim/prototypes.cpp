// The prototype lab at R&D Sandboxes (prototypes.h).

#include "sim/prototypes.h"
#include "sim/fitting.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cr {

namespace {

bool fail(std::string* why, const char* msg)
{
	if (why) *why = msg;
	return false;
}

const BlueprintSpec kSpecs[kBlueprints] = {
	// name                          blurb                                                       cores credits needs cycles
	{ "Mk IV laser-icebreaker", "Carrier point-defence code: faster, harder bolts", 2, 3000, -1, 4 },
	{ "Mk IV fragmentation packet", "A bay's flak routines folded into a wider, deadlier spread", 2, 3500, -1, 4 },
	{ "Mk IV logic-bomb", "Shield-cracking payloads from the Carrier's own overload code", 3, 5000, -1, 5 },
	{ "Mk IV energy core", "A Carrier's reactor kernel, cut down to fit a rig", 3, 4000, -1, 5 },
	{ "Mk IV core modules", "Every module kind rebuilt on carrier silicon", 5, 7000, -1, 6 },
	{ "Leviathan chassis", "A Carrier's frame: six mounts and a Mk IV core bay", 6, 10000, int(Blueprint::Core), 8 },
};

bool atSandbox(const World& w, const Agent& a, std::string* why)
{
	if (a.docked < 0 || w.servers[size_t(a.docked)].kind != ServerKind::RnD) return fail(why, "dock at an R&D Sandbox first");
	return true;
}

bool labFree(const Agent& a, std::string* why)
{
	if (a.labProject < 0) return true;
	if (why) *why = "the lab is busy with the " + labProjectName(a) + ": one project at a time";
	return false;
}

void startProject(Agent& a, int project)
{
	a.labProject = project;
	a.labDone = 0.f;
	a.labBoosts = 0;
}

constexpr float kScrubBonus[kScrubTiers + 1] = { 0.f, 0.05f, 0.10f, 0.25f, 0.50f, 0.80f };
constexpr int kScrubPrice[kScrubTiers + 1] = { 0, 1500, 4000, 10000, 25000, 60000 };
constexpr int kScrubCycles[kScrubTiers + 1] = { 0, 2, 3, 5, 8, 12 };
const char* const kScrubNames[kScrubTiers + 1] = { "", "Scrubber I", "Scrubber II", "Scrubber III", "Scrubber IV", "Scrubber V" };

} // namespace

const BlueprintSpec& blueprintSpec(Blueprint b) { return kSpecs[std::clamp(int(b), 0, kBlueprints - 1)]; }

bool knows(const Agent& a, Blueprint b) { return (a.blueprints >> unsigned(b)) & 1u; }

bool canResearch(const World& w, int agent, Blueprint b, std::string* why)
{
	const Agent& a = w.agents[size_t(agent)];
	if (!atSandbox(w, a, why)) return false;
	const BlueprintSpec& s = blueprintSpec(b);
	if (knows(a, b)) return fail(why, "already researched");
	if (a.labProject == int(b)) return fail(why, "in the lab now");
	if (!labFree(a, why)) return false;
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
	startProject(a, int(b));
	if (a.kind == AgentKind::Player)
		w.say(NewsKind::Player, std::string("The prototype lab at ") + w.servers[size_t(a.docked)].name + " starts on the " + s.name +
			" blueprint: " + std::to_string(s.cycles) + " cycles.");
	return true;
}

float scrubBonus(int tier) { return kScrubBonus[std::clamp(tier, 0, kScrubTiers)]; }
int scrubPrice(int tier) { return kScrubPrice[std::clamp(tier, 0, kScrubTiers)]; }
int scrubCycles(int tier) { return kScrubCycles[std::clamp(tier, 0, kScrubTiers)]; }

bool canResearchScrub(const World& w, int agent, std::string* why)
{
	const Agent& a = w.agents[size_t(agent)];
	if (!atSandbox(w, a, why)) return false;
	if (a.scrubTier >= kScrubTiers) return fail(why, "every tier researched");
	if (a.labProject == kScrubProject) return fail(why, "in the lab now");
	if (!labFree(a, why)) return false;
	if (a.credits < scrubPrice(a.scrubTier + 1)) return fail(why, "not enough credits");
	return true;
}

bool researchScrub(World& w, int agent, std::string* why)
{
	if (!canResearchScrub(w, agent, why)) return false;
	Agent& a = w.agents[size_t(agent)];
	const int tier = a.scrubTier + 1;
	a.credits -= scrubPrice(tier);
	startProject(a, kScrubProject);
	if (a.kind == AgentKind::Player)
		w.say(NewsKind::Player, std::string("The lab at ") + w.servers[size_t(a.docked)].name + " starts on " + kScrubNames[tier] + ": " +
			std::to_string(scrubCycles(tier)) + " cycles.");
	return true;
}

std::string labProjectName(const Agent& a)
{
	if (a.labProject == kScrubProject) return kScrubNames[std::clamp(a.scrubTier + 1, 1, kScrubTiers)];
	if (a.labProject >= 0 && a.labProject < kBlueprints) return std::string(blueprintSpec(Blueprint(a.labProject)).name) + " blueprint";
	return {};
}

int labCredits(const Agent& a)
{
	if (a.labProject == kScrubProject) return scrubPrice(a.scrubTier + 1);
	if (a.labProject >= 0 && a.labProject < kBlueprints) return blueprintSpec(Blueprint(a.labProject)).credits;
	return 0;
}

int labCycles(const Agent& a)
{
	if (a.labProject == kScrubProject) return scrubCycles(a.scrubTier + 1);
	if (a.labProject >= 0 && a.labProject < kBlueprints) return blueprintSpec(Blueprint(a.labProject)).cycles;
	return 0;
}

float labPace(const Agent& a) { return 1.f + kBoostPace * float(a.labBoosts); }

int labCyclesLeft(const Agent& a)
{
	if (a.labProject < 0) return 0;
	const float left = std::max(0.f, float(labCycles(a)) - a.labDone);
	return std::max(1, int(std::ceil(left / labPace(a) - 1e-4f)));
}

int boostPrice(const Agent& a) { return int(std::lround(float(labCredits(a)) * kBoostShare)); }

bool canBoostLab(const World& w, int agent, std::string* why)
{
	const Agent& a = w.agents[size_t(agent)];
	if (!atSandbox(w, a, why)) return false;
	if (a.labProject < 0) return fail(why, "the lab has no project to boost");
	if (labCyclesLeft(a) <= 1) return fail(why, "it finishes next cycle anyway");
	if (a.credits < boostPrice(a)) return fail(why, "not enough credits");
	return true;
}

bool boostLab(World& w, int agent, std::string* why)
{
	if (!canBoostLab(w, agent, why)) return false;
	Agent& a = w.agents[size_t(agent)];
	a.credits -= boostPrice(a);
	++a.labBoosts;
	return true;
}

void advanceLab(World& w)
{
	for (Agent& a : w.agents) {
		if (!a.alive || a.labProject < 0) continue;
		a.labDone += labPace(a);
		if (a.labDone + 1e-4f < float(labCycles(a))) continue;
		const std::string name = labProjectName(a);
		if (a.labProject == kScrubProject) {
			a.scrubTier = std::min(kScrubTiers, a.scrubTier + 1);
			if (a.kind == AgentKind::Player) {
				char pct[16];
				std::snprintf(pct, sizeof pct, "%d%%", int(std::lround(scrubBonus(a.scrubTier) * 100.f)));
				w.say(NewsKind::Player, "R&D finishes " + name + ": subnets you help scrub clean " + pct + " faster.");
			}
		} else {
			a.blueprints |= 1u << unsigned(a.labProject);
			if (a.kind == AgentKind::Player)
				w.say(NewsKind::Player, "R&D finishes the " + name + ". Any R&D Sandbox can build it now.");
		}
		a.labProject = -1;
		a.labDone = 0.f;
		a.labBoosts = 0;
	}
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
