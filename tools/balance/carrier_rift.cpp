// Carrier rifts on autopilot, the starting rig, by grade: clears, and what the Carrier's
// rockets do. Build and run from the repo root after `ninja -C build/sim`:
//   c++ -std=c++20 -O2 -Isrc -Ibuild/sim/_deps/glm-src tools/balance/carrier_rift.cpp build/sim/libcrsim.a -o build/carrier_rift
//   ./build/carrier_rift 60
// Per grade: clears, rockets fired a run and the share the autopilot shoots down (its guns
// aim all round and take any rocket within 7 units first, which a person will not).
// FOCUS=1: the autopilot keeps its guns on the Carrier, rockets or not, as a player might.
// docs/DESIGN.md ("the Carrier's rockets") has results.
#include "sim/rift.h"
#include "sim/world.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace cr;

int main(int argc, char** argv)
{
	const int N = argc > 1 ? std::atoi(argv[1]) : 60;
	const bool focus = std::getenv("FOCUS") != nullptr;
	for (int g = 0; g <= 5; ++g) {
		int clears = 0;
		long fired = 0, downed = 0;
		double rocketHull = 0;
		for (int s = 1; s <= N; ++s) {
			World w = generate(uint64_t(s));
			w.rifts.clear();
			openRift(w, w.me().subnet, g, 8, RiftKind::Carrier);
			RiftRun r = startRift(w);
			for (int i = 0; i < 400 * 60 && !r.over(); ++i) {
				auto rockets = [&] {
					long n = 0;
					for (const RiftBullet& b : r.bullets) n += b.hostile && b.homing && b.life > 0.f;
					return n;
				};
				const long flying = rockets();
				const float hull0 = r.hull;
				std::vector<glm::vec2> close;	// rockets about to touch the rig
				for (const RiftBullet& b : r.bullets)
					if (b.hostile && b.homing && b.life > 0.f && glm::length(b.pos - r.pos) < 1.2f) close.push_back(b.pos);
				const size_t seen = r.events.size();	// count only this step's events
				RiftInput in = riftAutopilot(r);
				if (focus)	// a player who keeps the guns on the Carrier and lets rockets come
					for (const RiftEnemy& e : r.enemies)
						if (e.active() && e.kind == RiftFoe::Carrier) in.aim = e.pos;
				riftStep(r, in);
				for (size_t k = seen; k < r.events.size(); ++k) {
					const RiftEvent& e = r.events[k];
					if (e.type == RiftEvent::Type::RocketDown) ++downed;
					if (e.type == RiftEvent::Type::Rockets) fired += std::max(0L, rockets() - flying);
				}
				if (!close.empty() && r.hull < hull0) rocketHull += hull0 - r.hull;	// mostly the rockets' (firewall soaks the rest)
			}
			clears += r.outcome == RiftOutcome::Cleared;
		}
		std::printf("%s clears %2d/%d | rockets %5.1f a run, %3.0f%% shot down | rig hull lost to rockets %4.0f a run\n", gradeName(g),
			clears, N, double(fired) / N, 100.0 * double(downed) / double(std::max(1L, fired)), rocketHull / N);
		std::fflush(stdout);
	}
}
