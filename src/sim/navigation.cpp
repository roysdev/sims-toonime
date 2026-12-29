#include "rules.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <queue>

namespace toon {
namespace detail {
float separation(Cell a, Cell b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

bool inWater(const House& house, Cell p) {
    if (house.poolAt({std::floor(p.x), std::floor(p.z)})) return true;
    return std::any_of(house.regions.begin(), house.regions.end(),
                       [&](const auto& r) { return r.type == Tool::Pool && contains(r, p); });
}

bool vacant(const House& house, Cell p) {
    if (inWater(house, p)) return false;
    for (const auto& o : house.objects)
        if (contains(o, p)) return false;
    return true;
}

bool clearLine(const House& house, Cell a, Cell b) {
    return std::none_of(house.walls.begin(), house.walls.end(),
                        [&](const Wall& w) { return obstructs(w, a, b); });
}

// Check an entire motion segment against the physical extents of objects and water.
// This also protects diagonals introduced by removing unnecessary walking waypoints.
bool clearWalk(const House& house, Cell a, Cell b) {
    if (!clearLine(house, a, b)) return false;
    for (const auto& obj : house.objects)
        if (obstructs(obj, a, b)) return false;
    for (const auto& r : house.regions)
        if (r.type == Tool::Pool && obstructs(r, a, b)) return false;
    for (const auto& s : house.surfaces)
        if (s.type == Tool::Pool && obstructs(Region{s.at, 1, 1, s.type, s.finish}, a, b)) return false;
    return true;
}

float approachDistance(Cell here, const Object& item) {
    const Cell local = toObjectLocal(item, here);
    const auto dim = objectSize(item.type);
    const Cell closest{std::clamp(local.x, -dim.x * .5f, dim.x * .5f),
                       std::clamp(local.z, -dim.z * .5f, dim.z * .5f)};
    return std::max(0.f, separation(local, closest) - .62f);
}

bool inReach(const House& house, Cell here, const Object& item) {
    return approachDistance(here, item) == 0 && clearLine(house, here, centerOf(item));
}

bool canTalk(const House& house, const Resident& a, const Resident& b) {
    return separation({a.x, a.z}, {b.x, b.z}) <= 1.45f && clearLine(house, {a.x, a.z}, {b.x, b.z});
}
} // namespace detail
using namespace detail;

bool Game::occupied(Cell c) const {
    for (int i = 0; i < count(); ++i)
        if (member(i).cell() == c) return true;
    return false;
}

std::optional<Cell> Game::arrivalPoint() const {
    for (int z = size() - 1; z >= 0; --z)
        for (int x = 0; x < size(); ++x) {
            Cell tile{x, z}, point{x + .5, z + .5};
            if (!occupied(tile) && vacant(house, point)) return point;
        }
    return {};
}

std::optional<Cell> Game::groundTarget(Cell point) const {
    if (!inside(point, size())) return std::nullopt;
    const Cell tile{std::floor(point.x), std::floor(point.z)};
    // Keep a click on one side of a diagonal wall on that side. A partially
    // occupied tile may still have a usable quarter-tile walking cell.
    auto usable = [&](Cell p) { return vacant(house, p) && clearWalk(house, point, p); };
    const Cell center{tile.x + .5f, tile.z + .5f};
    if (usable(center)) return center;
    std::optional<Cell> nearest;
    float best = 2.f;
    for (int dz = 0; dz < 4; ++dz)
        for (int dx = 0; dx < 4; ++dx) {
            const Cell p{tile.x + (dx + .5f) * .25f, tile.z + (dz + .5f) * .25f};
            const float d = separation(point, p);
            if (d < best && usable(p)) {
                best = d;
                nearest = p;
            }
        }
    return nearest;
}

namespace {
std::array<int, 8> walkSteps(int width) {
    return {-width, 1, width, -1, -width - 1, -width + 1, width - 1, width + 1};
}

Cell walkPoint(int index, int width) {
    return {(index % width + .5f) * .25f, (index / width + .5f) * .25f};
}
} // namespace

void Game::mapWalks() {
    const int width = size() * 4, cells = width * width;
    const auto steps = walkSteps(width);
    walkMap = {width, std::vector<unsigned char>(cells, 0xff), std::vector<int>(cells)};
    auto neighbor = [&](int from, int direction) {
        const int to = from + steps[direction];
        return to >= 0 && to < cells && std::abs(to % width - from % width) <= 1 ? to : -1;
    };
    for (int i = 0; i < cells; ++i)
        for (int k = 0; k < 8; ++k)
            if (neighbor(i, k) < 0) walkMap.links[i] &= ~(1 << k);
    // An obstacle can only cut links within one cell of its bounds.
    auto block = [&](Cell low, Cell high, const auto& obstacle) {
        const auto first = [&](float v) { return std::clamp(int(std::floor(v * 4)) - 1, 0, width - 1); };
        const auto last = [&](float v) { return std::clamp(int(std::floor(v * 4)) + 1, 0, width - 1); };
        for (int z = first(low.z); z <= last(high.z); ++z)
            for (int x = first(low.x); x <= last(high.x); ++x) {
                const int i = z * width + x;
                for (int k = 0; k < 8; ++k)
                    if (walkMap.links[i] & (1 << k) &&
                        obstructs(obstacle, walkPoint(i, width), walkPoint(neighbor(i, k), width)))
                        walkMap.links[i] &= ~(1 << k);
            }
    };
    for (const auto& w : house.walls) {
        const Cell a = w.at, b = wallEnd(w);
        constexpr float margin = .05f; // A link running along a wall is blocked just beside it.
        block({std::min(a.x, b.x) - margin, std::min(a.z, b.z) - margin},
              {std::max(a.x, b.x) + margin, std::max(a.z, b.z) + margin}, w);
    }
    for (const auto& item : house.objects) {
        const auto c = centerOf(item);
        const auto dim = objectSize(item.type);
        const float radius = std::hypot(dim.x, dim.z) * .5f;
        block({c.x - radius, c.z - radius}, {c.x + radius, c.z + radius}, item);
    }
    auto pool = [&](const Region& r) { block(r.at, {r.at.x + r.width, r.at.z + r.depth}, r); };
    for (const auto& r : house.regions)
        if (r.type == Tool::Pool) pool(r);
    for (const auto& s : house.surfaces)
        if (s.type == Tool::Pool) pool({s.at, 1, 1, s.type, s.finish});

    auto& area = walkMap.area;
    std::iota(area.begin(), area.end(), 0);
    auto root = [&](int i) {
        while (area[i] != i)
            i = area[i] = area[area[i]];
        return i;
    };
    for (int i = 0; i < cells; ++i)
        for (int k = 0; k < 8; ++k)
            if (walkMap.links[i] & (1 << k)) area[root(i)] = root(neighbor(i, k));
    for (int i = 0; i < cells; ++i)
        area[i] = root(i);
}

// A* to a destination or reachable interaction position.
bool Game::findRoute(Resident& actor, Cell goal, const Object* item, int partnerIndex) {
    // Four walking cells per tile along each axis. Keep the exact origin for
    // interrupted walks, and exact endpoints for queued orders in existing saves.
    const int width = size() * 4;
    const Cell origin{actor.x, actor.z};
    const int first = int(actor.z * 4) * width + int(actor.x * 4);
    auto point = [&](int index) -> Cell { return index == first ? origin : walkPoint(index, width); };
    const auto available = [&](Cell p) {
        for (int i = 0; i < count(); ++i)
            if (member(i).id != actor.id) {
                const auto& other = member(i);
                Cell stop{other.x, other.z};
                // A housemate called over by the player stops where they are.
                if (i != partnerIndex && other.moving())
                    stop = {other.route.back().x + .5f, other.route.back().z + .5f};
                if (separation(p, stop) < .42f) return false;
            }
        return true;
    };
    const bool walk = !item && partnerIndex < 0;
    if (walk && (!inside(goal, size()) || !available(goal) || !vacant(house, goal))) return false;
    if (walk && clearWalk(house, origin, goal)) {
        actor.interrupt();
        if (separation(origin, goal) > .00001f) actor.route.push_back({goal.x - .5f, goal.z - .5f});
        return true;
    }
    const float reach = walk ? .38f : 1.45f;
    const auto heuristic = [&](Cell p) {
        if (item) return approachDistance(p, *item);
        return std::max(0.f, separation(p, goal) - reach);
    };
    const auto arrived = [&](Cell here) {
        if (walk) return separation(here, goal) < reach && clearWalk(house, here, goal);
        return available(here) && (item ? inReach(house, here, *item)
                                        : separation(here, goal) <= reach && clearLine(house, here, goal));
    };
    if (walkMap.width != width) mapWalks();
    const auto steps = walkSteps(width);
    // The first point is the exact actor position, so its links are unique to this search.
    unsigned exits = 0;
    for (int k = 0; k < 8; ++k) {
        const int next = first + steps[k];
        if (next >= 0 && next < width * width && std::abs(next % width - first % width) <= 1 &&
            clearWalk(house, origin, point(next)))
            exits |= 1 << k;
    }
    // Reject a target that is walled off or crowded out before searching the whole lot for it.
    if (!arrived(origin)) {
        const auto connected = [&](int index) {
            for (int k = 0; k < 8; ++k)
                if (exits & (1 << k) && walkMap.area[first + steps[k]] == walkMap.area[index]) return true;
            return false;
        };
        const auto middle = item ? centerOf(*item) : goal;
        const auto dim = item ? objectSize(item->type) : Dimensions{};
        const float radius = item ? std::hypot(dim.x, dim.z) * .5f + .62f : reach;
        const auto clampCell = [&](float v) { return std::clamp(int(std::floor(v * 4)), 0, width - 1); };
        bool possible = false;
        for (int z = clampCell(middle.z - radius); z <= clampCell(middle.z + radius) && !possible; ++z)
            for (int x = clampCell(middle.x - radius); x <= clampCell(middle.x + radius) && !possible; ++x) {
                const int i = z * width + x;
                possible = i != first && connected(i) && arrived(point(i));
            }
        if (!possible) return false;
    }
    std::vector<int> previous(width * width, -1);
    std::vector<float> cost(width * width, std::numeric_limits<float>::infinity());
    std::vector<bool> closed(width * width);
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    previous[first] = first;
    cost[first] = 0;
    open.emplace(heuristic(origin), first);
    int destination = -1;
    while (!open.empty()) {
        const int current = open.top().second;
        open.pop();
        if (closed[current]) continue;
        closed[current] = true;
        const Cell here = point(current);
        if (arrived(here)) {
            destination = current;
            break;
        }
        const unsigned links = current == first ? exits : walkMap.links[current];
        for (int k = 0; k < 8; ++k) {
            if (!(links & (1 << k))) continue;
            const int next = current + steps[k];
            if (closed[next]) continue;
            const Cell there = point(next);
            const float distance = cost[current] + separation(here, there);
            if (distance >= cost[next]) continue;
            cost[next] = distance;
            previous[next] = current;
            open.emplace(distance + heuristic(there), next);
        }
    }
    if (destination < 0) return false;
    actor.interrupt();
    std::vector<Cell> path;
    if (walk && separation(goal, point(destination)) > .00001f) path.push_back(goal);
    for (int step = destination; step != first; step = previous[step])
        path.push_back(point(step));
    // Walk along free sightlines rather than imitating the sampled search lattice.
    Cell from = origin;
    while (!path.empty()) {
        Cell next = path.back();
        path.pop_back();
        while (!path.empty() && clearWalk(house, from, path.back())) {
            next = path.back();
            path.pop_back();
        }
        actor.route.push_back({next.x - .5f, next.z - .5f});
        from = next;
    }
    return true;
}
} // namespace toon
