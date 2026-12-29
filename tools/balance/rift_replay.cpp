// Replays riftAutopilot runs and prints a hash of each, to show that a change to the
// fight's code left rifts as they were: save the output before, compare after.
//   c++ -std=c++20 -O2 -Isrc -Ibuild/sim/_deps/glm-src tools/balance/rift_replay.cpp build/sim/libcrsim.a -o build/rift_replay

#include "sim/rift.h"

#include <bit>
#include <cstdint>
#include <cstdio>

using namespace cr;

namespace {
struct Hash {
	uint64_t h = 1469598103934665603ull;
	void add(uint32_t v) { h = (h ^ v) * 1099511628211ull; }
	void add(float v) { add(std::bit_cast<uint32_t>(v)); }
	void add(glm::vec2 v) { add(v.x); add(v.y); }
};
}

int main()
{
	for (int kind = 0; kind < 2; ++kind)
		for (int grade = 0; grade < kRiftGrades; ++grade)
			for (int seed = 1; seed <= 10; ++seed) {
				World w = generate(uint64_t(seed));
				w.rifts.clear();
				openRift(w, w.me().subnet, grade, 8, RiftKind(kind));
				RiftRun r = startRift(w);
				Hash h;
				for (int i = 0; i < 400 * 60 && !r.over(); ++i) {
					r.events.clear();
					riftStep(r, riftAutopilot(r));
					if (i % 60) continue;
					for (const RiftEnemy& e : r.enemies) h.add(e.pos), h.add(e.hp);
					for (const RiftBullet& b : r.bullets) h.add(b.pos);
				}
				h.add(r.time), h.add(r.pos), h.add(r.hull);
				h.add(uint32_t(r.kills)), h.add(uint32_t(r.shardCredits)), h.add(uint32_t(r.outcome));
				std::printf("%s %s seed %d: %016llx\n", riftKindName(RiftKind(kind)), gradeName(grade), seed, (unsigned long long)h.h);
			}
}
