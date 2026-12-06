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
	w.nextOffensive = std::max(w.nextOffensive, w.cycle + offensiveLull(w));
}

} // namespace

int offensiveSlots(const World& w)
{
	int n = 1 + (w.cycle >= 30 ? 1 : 0);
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

int hostSize(const World& w)
{
	// a small network holds smaller hosts: a third of its subnets, six at least
	const int most = std::clamp(int(w.subnets.size()) / 3, 6, kMaxHost);
	return std::min(most, 3 + w.cycle / 35);
}
int offensiveLull(const World& w) { return kOffensiveLull + hostSize(w); }
int rushedDaemons(int host) { return std::max(0, (host - 4) / 2); }
int musterRange(const World& w) { return w.cycle >= kWideMusterFrom ? 2 : 1; }
int musterCycles(const World& w) { return musterRange(w) > 1 ? kWideMusterCycles : kMusterCycles; }

bool detail::mustering(const World& w, const Agent& a)
{
	return offensiveFrom(w, a.subnet) != nullptr;
}

namespace {
/// Whether the offensive mustering in `from` still wants swarms: those there and on the way count.
bool wantsSwarms(const World& w, int from)
{
	const Offensive* o = offensiveFrom(w, from);
	if (!o) return false;
	int n = 0;
	for (const Agent& a : w.agents)
		if (a.alive && a.kind == AgentKind::Purger && (a.travelling() ? a.destination == from : a.subnet == from)) ++n;
	return n < o->size;
}
} // namespace

int detail::musterPoint(const World& w, const Agent& a)
{
	const Subnet& here = w.subnets[size_t(a.subnet)];
	for (int l : here.links)
		if (wantsSwarms(w, l)) return l;
	if (musterRange(w) < 2) return -1;
	// two jumps away: through a fallen subnet next door
	for (int l : here.links) {
		if (!fallen(w.subnets[size_t(l)])) continue;
		for (int m : w.subnets[size_t(l)].links)
			if (m != a.subnet && wantsSwarms(w, m)) return l;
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
			std::vector<int> near{ f };
			for (int ring = 0, from = 0; ring < musterRange(w); ++ring) {
				const int to = int(near.size());
				for (int k = from; k < to; ++k)
					for (int g : w.subnets[size_t(near[size_t(k)])].links)
						if (g != t && w.subnets[size_t(g)].quarantined && std::find(near.begin(), near.end(), g) == near.end()) {
							near.push_back(g);
							c += int(idleSwarms(w, g).size());
						}
				from = to;
			}
			// the most swarms against the weakest defence, with some chance in it
			const float score = float(std::min(c, hostSize(w))) - 0.6f * float(ts.fleet) - (ts.patched > 0 ? 3.f : 0.f) + 2.f * w.rng.uniform();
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
	o.strikeAt = w.cycle + musterCycles(w);
	o.size = std::clamp(hostSize(w), 1, bestCount);
	w.offensives.push_back(o);
	w.nextOffensive = w.cycle + 2 + hostSize(w) / 4;	// stagger them: bigger hosts take longer to plan
	Subnet& target = w.subnets[size_t(bestTarget)];
	const int answer = std::min(rushedDaemons(o.size), kMaxFleet - target.fleet);
	if (answer > 0) target.fleet += answer;
	if (w.charted(bestTarget) || w.charted(bestFrom)) {
		w.say(NewsKind::War, "Purger swarms mass in " + w.subnets[size_t(bestFrom)].name + ". A host of " + std::to_string(o.size) +
			" will strike " + target.name + " in " + std::to_string(musterCycles(w)) + " cycles.");
		if (answer > 0)
			w.say(NewsKind::War, "The Coalition rushes " + std::to_string(answer) + " security daemon" + (answer == 1 ? "" : "s") + " to " + target.name + ".");
	}
}

} // namespace cr
