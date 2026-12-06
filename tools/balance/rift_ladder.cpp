// Autopilot clears by grade for rigs from the start to a maxed Mk IV Leviathan:
// the table in docs/DESIGN.md, "the steep top grades". Build and run from the repo root
// after `ninja -C build/sim`:
//   c++ -std=c++20 -O2 -Isrc -Ibuild/sim/_deps/glm-src tools/balance/rift_ladder.cpp build/sim/libcrsim.a -o build/rift_ladder
//   ./build/rift_ladder 30        (WHY=1 prints how S and higher runs end: C clear, X crash, T collapse)
#include "sim/fitting.h"
#include "sim/rift.h"
#include "sim/world.h"
#include <cstdio>
#include <cstdlib>
using namespace cr;
void fit(Agent& a, int chassis, int mark, bool maxed = false)
{
	if (maxed) {
		a.skills[size_t(Skill::Targeting)] = 5;
		a.skills[size_t(Skill::Evasion)] = 5;
		a.relics = { Relic::PayloadAmp, Relic::GhostHandshake, Relic::FirewallSnap };
	}
	a.chassis = chassis;
	const ChassisSpec& c = chassisSpec(chassis);
	a.core = std::min(mark, c.core);
	a.mounts.clear();
	const Weapon ws[3] = { Weapon::Icebreaker, Weapon::FragPacket, Weapon::LogicBomb };
	for (int i = 0; i < c.mounts; ++i) a.mounts.push_back({ ws[i % 3], mark });
	a.modules.clear();
	const ModuleKind ms[5] = { ModuleKind::FirewallGen, ModuleKind::AutoPatcher, ModuleKind::Router, ModuleKind::PingRadar, ModuleKind::DataSiphon };
	for (int i = 0; i < c.slots; ++i) a.modules.push_back({ ms[i], mark });
	refit(a);
	a.hull = a.maxHull;
}
int main(int argc, char** argv)
{
	const int N = argc > 1 ? std::atoi(argv[1]) : 30;
	struct Rig { const char* name; int chassis, mark; bool maxed = false; };
	const Rig rigs[] = { { "start", -1, 0 }, { "Mk II Bulwark", 3, 2 }, { "Mk III Arbiter", 5, 3 }, { "Mk IV Leviathan", 6, 4 }, { "maxed Leviathan", 6, 4, true } };
	for (const Rig& rig : rigs) {
		World w0 = generate(1);
		if (rig.chassis >= 0) fit(w0.me(), rig.chassis, rig.mark, rig.maxed);
		std::printf("%-16s power %.2f skill %s:", rig.name, riftPower(w0.me()), gradeName(riftSkill(w0.me())));
		for (int g = 2; g <= 8; ++g) {
			int clears = 0;
			for (int s = 1; s <= N; ++s) {
				World w = generate(uint64_t(s));
				if (rig.chassis >= 0) fit(w.me(), rig.chassis, rig.mark, rig.maxed);
				w.rifts.clear();
				openRift(w, w.me().subnet, g, 8);
				RiftRun r = startRift(w);
				for (int i = 0; i < 400 * 60 && !r.over(); ++i) riftStep(r, riftAutopilot(r));
				clears += r.outcome == RiftOutcome::Cleared;
				if (std::getenv("WHY") && g >= 6) std::printf("[%c%d %.0fs]", r.outcome == RiftOutcome::Collapsed ? 'T' : r.outcome == RiftOutcome::Crashed ? 'X' : 'C', r.wave, r.time);
			}
			std::printf("  %s %2d", gradeName(g), clears);
		}
		std::printf("\n");
		std::fflush(stdout);
	}
}
