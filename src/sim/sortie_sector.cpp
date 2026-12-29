#include "sim/sortie.h"
#include "sim/flight.h"
#include "sim/salvage.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>

namespace cr {

using detail::len;

namespace {

constexpr float kClearance = 1.f;	///< a way needs this much room on each side

/// A stream of its own for every (cycle, subnet), so a flight never moves World::rng.
Rng sectorStream(const World& w, int subnet)
{
	return Rng(w.seed * 0xD6E8FEB86659FD93ull ^ (uint64_t(w.cycle) * 0x9E3779B97F4A7C15ull) ^
		((uint64_t(subnet) + 1) * 0xBF58476D1CE4E5B9ull) ^ 0x50F71E50F71Eull);
}

/// A point `inset` units inside the edges that `fits`, or the one that came nearest to it:
/// `fits` returns 0 or more when the point will do.
glm::vec2 place(Rng& r, float inset, const std::function<float(glm::vec2)>& fits)
{
	glm::vec2 best{ 0.f };
	float bestScore = -1e9f;
	for (int i = 0; i < 400; ++i) {
		const glm::vec2 p{ r.range(-kSectorHalf.x + inset, kSectorHalf.x - inset), r.range(-kSectorHalf.y + inset, kSectorHalf.y - inset) };
		const float score = fits(p);
		if (score >= 0.f) return p;
		if (score > bestScore) { bestScore = score; best = p; }
	}
	return best;
}

/// The units of a pool dealt out to clusters of 4 to 6 (fewer when the pool is that small).
void dealClusters(Sector& s, Rng& r, SalvageArray pool, int n, bool loose)
{
	if (n <= 0) return;
	const int count = std::max((n + 5) / 6, n / 4);
	for (int i = 0; i < count; ++i) {
		SortieCluster c;
		c.loose = loose;
		for (int k = n / count + (i < n % count ? 1 : 0); k > 0; --k) {
			std::array<float, kSalvage> left{};
			for (int j = 0; j < kSalvage; ++j) left[size_t(j)] = float(pool[size_t(j)]);
			const int kind = detail::pickSalvage(r, left);
			--pool[size_t(kind)];
			++c.units[size_t(kind)];
		}
		s.clusters.push_back(c);
	}
}

float gap(const FlightWall& w, glm::vec2 p) { return len(p - glm::clamp(p, w.lo, w.hi)); }
float gap(const FlightWall& a, const FlightWall& b)
{
	return len(glm::max(glm::vec2(0.f), glm::max(a.lo - b.hi, b.lo - a.hi)));
}

} // namespace

int sectorCell(glm::vec2 p)
{
	const int x = std::clamp(int(std::floor((p.x + kSectorHalf.x) / kSectorCell)), 0, kSectorCols - 1);
	const int y = std::clamp(int(std::floor((p.y + kSectorHalf.y) / kSectorCell)), 0, kSectorRows - 1);
	return y * kSectorCols + x;
}

glm::vec2 cellCentre(int cell)
{
	return glm::vec2(float(cell % kSectorCols) + 0.5f, float(cell / kSectorCols) + 0.5f) * kSectorCell - kSectorHalf;
}

std::vector<int> sectorDistances(const std::vector<FlightWall>& walls, glm::vec2 to)
{
	const int n = kSectorCols * kSectorRows;
	std::vector<uint8_t> open(size_t(n), 1);
	for (const FlightWall& w : walls) {	// only the cells round each wall
		const int a = sectorCell(w.lo - glm::vec2(kClearance)), b = sectorCell(w.hi + glm::vec2(kClearance));
		for (int y = a / kSectorCols; y <= b / kSectorCols; ++y)
			for (int x = a % kSectorCols; x <= b % kSectorCols; ++x) {
				const glm::vec2 c = cellCentre(y * kSectorCols + x), off = c - glm::clamp(c, w.lo, w.hi);
				if (off.x * off.x + off.y * off.y <= kClearance * kClearance) open[size_t(y * kSectorCols + x)] = 0;
			}
	}

	std::vector<int> d(size_t(n), -1);
	std::deque<int> q;
	const auto start = [&](int cell) {
		d[size_t(cell)] = 0;
		q.push_back(cell);
	};
	if (const int c = sectorCell(to); open[size_t(c)]) start(c);
	else
		// it hugs a wall: from the open cells next to it that see it
		for (int i = 0; i < n; ++i)
			if (open[size_t(i)] && len(cellCentre(i) - to) < 2.f * kSectorCell && detail::clearLine(walls, cellCentre(i), to)) start(i);

	while (!q.empty()) {
		const int c = q.front();
		q.pop_front();
		const int x = c % kSectorCols, y = c / kSectorCols;
		const auto free = [&](int ax, int ay) {
			return ax >= 0 && ay >= 0 && ax < kSectorCols && ay < kSectorRows && open[size_t(ay * kSectorCols + ax)];
		};
		for (int dy = -1; dy <= 1; ++dy)
			for (int dx = -1; dx <= 1; ++dx) {
				// no cutting corners
				if ((!dx && !dy) || !free(x + dx, y + dy) || !free(x + dx, y) || !free(x, y + dy)) continue;
				const int next = (y + dy) * kSectorCols + x + dx;
				if (d[size_t(next)] >= 0) continue;
				d[size_t(next)] = d[size_t(c)] + 1;
				q.push_back(next);
			}
	}
	return d;
}

glm::vec2 downhill(const std::vector<int>& dist, glm::vec2 from)
{
	const int c = sectorCell(from), x = c % kSectorCols, y = c / kSectorCols;
	const auto at = [&](int ax, int ay) {
		return ax < 0 || ay < 0 || ax >= kSectorCols || ay >= kSectorRows ? -1 : dist[size_t(ay * kSectorCols + ax)];
	};
	// off the ways (against a wall): back to the nearest open cell
	const bool lost = at(x, y) < 0;
	int best = c;
	float bestScore = lost ? 1e9f : float(at(x, y));
	const int reach = lost ? 2 : 1;
	for (int dy = -reach; dy <= reach; ++dy)
		for (int dx = -reach; dx <= reach; ++dx) {
			const int d = at(x + dx, y + dy);
			if (d < 0) continue;
			if (!lost && (at(x + dx, y) < 0 || at(x, y + dy) < 0)) continue;
			const int cell = (y + dy) * kSectorCols + x + dx;
			// straight steps win ties, or the way zigzags
			const float score = lost ? len(cellCentre(cell) - from) : float(d) + 0.1f * float(dx * dx + dy * dy);
			if (score < bestScore) { bestScore = score; best = cell; }
		}
	return cellCentre(best);
}

Sector makeSector(const World& w, int subnet)
{
	const Subnet& sub = w.subnets[size_t(subnet)];
	Rng r = sectorStream(w, subnet);
	Sector s;
	const int grade = sortieGrade(w, subnet);

	// the gate, 8 units inside an edge
	const int edge = r.below(4);
	const glm::vec2 in = kSectorHalf - glm::vec2(8.f);
	s.gate = edge < 2 ? glm::vec2(edge ? in.x : -in.x, r.range(-in.y, in.y)) : glm::vec2(r.range(-in.x, in.x), edge == 2 ? in.y : -in.y);

	std::vector<glm::vec2> taken;
	const auto apart = [&](glm::vec2 p, float room) {
		float least = 1e9f;
		for (const glm::vec2& t : taken) least = std::min(least, len(p - t) - room);
		return least;
	};
	if (sub.owner == Faction::IronNodes) {
		s.foundry = place(r, 8.f, [&](glm::vec2 p) { return len(p - s.gate) - 60.f; });
		taken.push_back(*s.foundry);
	}
	for (const int server : sub.servers) {
		const glm::vec2 p = place(r, 8.f, [&](glm::vec2 q) { return std::min(len(q - s.gate) - 14.f, apart(q, 14.f)); });
		s.landmarks.push_back({ server, p });
		taken.push_back(p);
	}

	// the lost packets: the subnet's own field, topped up with loose salvage
	SalvageArray field{};
	int fromField = 0;
	if (const PacketField* f = fieldIn(w, subnet)) {
		field = f->units;
		fromField = std::min(f->total(), kFieldUnits + kFieldUnitsGrade * grade);
	}
	dealClusters(s, r, field, fromField, false);
	const int extra = std::max(0, kFloorUnits - fromField);
	SalvageArray loose{};
	// the common kinds wherever it lies, so an empty front subnet pays no more than a far one
	const std::array<float, kSalvage> mix{ 6.f, 2.f, 2.f, 0.3f };
	for (int i = 0; i < extra; ++i) ++loose[size_t(detail::pickSalvage(r, mix))];
	dealClusters(s, r, loose, extra, true);
	for (size_t i = 0; i < s.clusters.size(); ++i) {
		s.clusters[i].pos = place(r, 5.f, [&](glm::vec2 p) { return std::min(len(p - s.gate) - 30.f, apart(p, 8.f)); });
		taken.push_back(s.clusters[i].pos);
	}

	// half of them guarded, picked at random, and one more every second grade
	std::vector<size_t> order(s.clusters.size());
	for (size_t i = 0; i < order.size(); ++i) order[i] = i;
	for (size_t i = order.size(); i > 1; --i) std::swap(order[i - 1], order[size_t(r.below(int(i)))]);
	std::vector<glm::vec2> guards;
	for (size_t i = 0; i < std::min(order.size(), order.size() / 2 + size_t(grade / 2)); ++i) {
		SortieCluster& c = s.clusters[order[i]];
		const float a = r.range(0.f, 6.2832f);
		c.guarded = true;
		c.guard = glm::clamp(c.pos + 4.f * glm::vec2(std::cos(a), std::sin(a)), -kSectorHalf + glm::vec2(1.5f), kSectorHalf - glm::vec2(1.5f));
		guards.push_back(c.guard);
	}

	// walls, clear of all that; one that would cut something off is left out
	const int walls = 14 + r.below(5);
	for (int i = 0; i < walls; ++i)
		for (int tries = 0; tries < 30; ++tries) {
			glm::vec2 size{ r.range(2.f, 4.f), r.range(6.f, 14.f) };
			if (r.chance(0.5f)) std::swap(size.x, size.y);
			const glm::vec2 lo{ r.range(-kSectorHalf.x + 3.f, kSectorHalf.x - 3.f - size.x), r.range(-kSectorHalf.y + 3.f, kSectorHalf.y - 3.f - size.y) };
			const FlightWall wall{ lo, lo + size };
			const auto near = [&](float room) { return [&wall, room](glm::vec2 p) { return gap(wall, p) < room; }; };
			if (gap(wall, s.gate) < kGateRadius + 4.f || std::any_of(taken.begin(), taken.end(), near(4.f)) ||
				std::any_of(guards.begin(), guards.end(), near(2.f)) ||
				std::any_of(s.walls.begin(), s.walls.end(), [&](const FlightWall& o) { return gap(wall, o) < 4.f; }))
				continue;
			s.walls.push_back(wall);
			const std::vector<int> d = sectorDistances(s.walls, s.gate);
			if (std::any_of(taken.begin(), taken.end(), [&](glm::vec2 p) { return d[size_t(sectorCell(p))] < 0; })) s.walls.pop_back();
			break;
		}
	return s;
}

} // namespace cr
