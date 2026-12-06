// Purger offensives (offensive.h).

#include "sim/offensive.h"

#include <algorithm>

namespace cr {

namespace {

bool fallen(const Subnet& s) { return s.quarantined || s.deep; }

/// Swarms in `subnet` that could join an offensive: there, not on the move, not the hive kernel.
std::vector<int> idleSwarms(const World& w, int subnet)
{
	std::vector<int> out;
	for (const Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Purger && a.subnet == subnet && !a.travelling() && a.id != w.wardenPrime) out.push_back(a.id);
	return out;
}

void endOffensive(World& w, size_t k)
{
	w.offensives.erase(w.offensives.begin() + std::ptrdiff_t(k));
	w.nextOffensive = std::max(w.nextOffensive, w.cycle + kOffensiveLull);
}

} // namespace

int offensiveSlots(const World& w)
{
	int n = 1 + (w.cycle >= 30 ? 1 : 0) + (w.cycle >= 140 ? 1 : 0);
	if (w.options.pressure > 1.2f) ++n;
	if (w.subnets.size() > 36) ++n;
	return n;
}

const Offensive* offensiveOn(const World& w, int subnet)
{
	for (const Offensive& o : w.offensives)
		if (o.target == subnet) return &o;
	return nullptr;
}

const Offensive* offensiveFrom(const World& w, int subnet)
{
	for (const Offensive& o : w.offensives)
		if (o.from == subnet && !o.launched) return &o;
	return nullptr;
}

float infectionRate(const Subnet& s)
{
	if (s.patched > 0) return 0.f;
	return 0.07f * (1.f - kFleetDamp * float(std::clamp(s.fleet, 0, 4)));
}

int hostSize(const World& w) { return std::min(6, 3 + w.cycle / 50); }

bool detail::mustering(const World& w, const Agent& a)
{
	return offensiveFrom(w, a.subnet) != nullptr;
}

int detail::musterPoint(const World& w, const Agent& a)
{
	for (int l : w.subnets[size_t(a.subnet)].links) {
		const Offensive* o = offensiveFrom(w, l);
		if (o && int(idleSwarms(w, l).size()) < o->size) return l;
	}
	return -1;
}

void detail::runOffensives(World& w)
{
	// offensives that are over: the target fell, the host is gone, the staging ground was lost
	for (size_t k = w.offensives.size(); k-- > 0;) {
		const Offensive& o = w.offensives[k];
		const Subnet& t = w.subnets[size_t(o.target)];
		const bool seen = w.charted(o.target);
		if (t.quarantined) {
			endOffensive(w, k);
			continue;
		}
		if (!o.launched) {
			if (!fallen(w.subnets[size_t(o.from)])) {
				if (seen) w.say(NewsKind::War, "The Purgers massing against " + t.name + " lose their staging ground and scatter.");
				endOffensive(w, k);
			}
			continue;
		}
		const bool left = std::any_of(o.host.begin(), o.host.end(), [&](int id) {
			const Agent& a = w.agents[size_t(id)];
			return a.alive && a.kind == AgentKind::Purger && (a.subnet == o.target || a.destination == o.target);
		});
		if (!left) {
			if (seen) w.say(NewsKind::War, "The Purger offensive on " + t.name + " is broken.");
			endOffensive(w, k);
		}
	}

	// offensives whose muster is done strike
	for (size_t k = w.offensives.size(); k-- > 0;) {
		Offensive& o = w.offensives[k];
		if (o.launched || w.cycle < o.strikeAt) continue;
		std::vector<int> swarms = idleSwarms(w, o.from);
		if (swarms.empty()) {
			endOffensive(w, k);
			continue;
		}
		if (int(swarms.size()) > o.size) swarms.resize(size_t(o.size));
		for (int id : swarms) orderJump(w, id, o.target);
		o.host = swarms;
		o.launched = true;
		if (w.charted(o.target))
			w.say(NewsKind::War, "The Purger host strikes " + w.subnets[size_t(o.target)].name + ": " + std::to_string(swarms.size()) +
				(swarms.size() == 1 ? " swarm" : " swarms") + " on the way.");
	}

	// new offensives while there are free slots, one a cycle
	if (int(w.offensives.size()) >= offensiveSlots(w) || w.cycle < w.nextOffensive) return;
	int bestFrom = -1, bestTarget = -1, bestCount = 0;
	float best = -1e9f;
	for (int t = 0; t < int(w.subnets.size()); ++t) {
		const Subnet& ts = w.subnets[size_t(t)];
		if (fallen(ts) || offensiveOn(w, t)) continue;
		for (int f : ts.links) {
			if (!fallen(w.subnets[size_t(f)]) || offensiveFrom(w, f)) continue;
			// the swarms there and in the fallen subnets around it, which can gather in time
			int c = int(idleSwarms(w, f).size());
			if (c == 0) continue;
			for (int g : w.subnets[size_t(f)].links)
				if (w.subnets[size_t(g)].quarantined && g != t) c += int(idleSwarms(w, g).size());
			// the most swarms against the weakest defence, with some chance in it
			const float score = float(std::min(c, 6)) - 0.6f * float(ts.fleet) - (ts.patched > 0 ? 3.f : 0.f) + 2.f * w.rng.uniform();
			if (score > best) {
				best = score;
				bestFrom = f;
				bestTarget = t;
				bestCount = c;
			}
		}
	}
	if (bestTarget < 0) return;
	Offensive o;
	o.from = bestFrom;
	o.target = bestTarget;
	o.strikeAt = w.cycle + kMusterCycles;
	o.size = std::clamp(hostSize(w), 1, bestCount);
	w.offensives.push_back(o);
	w.nextOffensive = w.cycle + 2;	// stagger them
	if (w.charted(bestTarget) || w.charted(bestFrom))
		w.say(NewsKind::War, "Purger swarms mass in " + w.subnets[size_t(bestFrom)].name + ". A host of " + std::to_string(o.size) +
			" will strike " + w.subnets[size_t(bestTarget)].name + " in " + std::to_string(kMusterCycles) + " cycles.");
}

} // namespace cr
