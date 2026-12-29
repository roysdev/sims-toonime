#include "layout.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace toon {
namespace {
constexpr float epsilon = .001f;
constexpr int stepIndex(int rotation) {
    if (rotation < 0 || rotation >= 24) return 0;
    if (rotation < 4) return 6 * rotation;
    return 6 * ((rotation - 4) / 5) + (rotation - 4) % 5 + 1;
}
Cell rightAxis(int rotation) {
    // Cardinal values are exact. Cache the other directions for collision checks.
    static const auto axes = []() {
        std::array<Cell, 24> result{};
        for (int i = 0; i < 24; ++i) {
            const float angle = i * std::numbers::pi_v<float> / 12;
            result[i] = {std::cos(angle), -std::sin(angle)};
        }
        result[0] = {1, 0};
        result[6] = {0, -1};
        result[12] = {-1, 0};
        result[18] = {0, 1};
        return result;
    }();
    if (rotation >= 100) {
        float a = rotationRadians(rotation);
        return {std::cos(a), -std::sin(a)};
    }
    return axes[stepIndex(rotation)];
}
Cell operator+(Cell a, Cell b) {
    return {a.x + b.x, a.z + b.z};
}
Cell operator-(Cell a, Cell b) {
    return {a.x - b.x, a.z - b.z};
}
Cell operator*(Cell v, float f) {
    return {v.x * f, v.z * f};
}
float dot(Cell a, Cell b) {
    return a.x * b.x + a.z * b.z;
}
float cross(Cell a, Cell b) {
    return a.x * b.z - a.z * b.x;
}
float length(Cell v) {
    return std::hypot(v.x, v.z);
}
Cell axis(const Wall& wall) {
    if (wall.angle != 0) return {std::cos(wall.angle), std::sin(wall.angle)};
    return wall.alongX ? Cell{1, 0} : Cell{0, 1};
}
struct Box {
    Cell lo, hi;
};
struct OrientedBox {
    Cell center, right, front, half;
    float radius(Cell axis) const {
        return half.x * std::abs(dot(right, axis)) + half.z * std::abs(dot(front, axis));
    }
    Cell local(Cell point) const {
        Cell v = point - center;
        return {dot(v, right), dot(v, front)};
    }
};
OrientedBox oriented(const Object& o, bool onGrid = false) {
    const Cell right = rightAxis(o.rotation);
    const auto size = objectSize(o.type);
    const Cell span = onGrid ? placementSize(o.type) : Cell{size.x, size.z};
    return {centerOf(o), right, {-right.z, right.x}, span * .5f};
}
OrientedBox oriented(Box b) {
    return {(b.lo + b.hi) * .5f, {1, 0}, {0, 1}, (b.hi - b.lo) * .5f};
}
bool overlaps(const OrientedBox& a, const OrientedBox& b) {
    // Separating axis test in both objects' local bases. Touching edges are legal.
    for (Cell direction : {a.right, a.front, b.right, b.front}) {
        if (std::abs(dot(a.center - b.center, direction)) >=
            a.radius(direction) + b.radius(direction) - epsilon)
            return false;
    }
    return true;
}
bool intersects(const OrientedBox& box, Cell a, Cell b, float inset = 0) {
    Cell start = box.local(a), end = box.local(b);
    float first = 0, last = 1;
    auto clip = [&](float pos, float delta, float half) {
        half -= inset;
        if (std::abs(delta) < 1e-7f) return std::abs(pos) <= half;
        float nearPoint = (-half - pos) / delta, farPoint = (half - pos) / delta;
        if (nearPoint > farPoint) std::swap(nearPoint, farPoint);
        first = std::max(first, nearPoint);
        last = std::min(last, farPoint);
        return first <= last;
    };
    return clip(start.x, end.x - start.x, box.half.x) && clip(start.z, end.z - start.z, box.half.z);
}
Box bounds(const OrientedBox& obj) {
    Cell h{obj.radius({1, 0}), obj.radius({0, 1})};
    return {obj.center - h, obj.center + h};
}
Box bounds(const Region& region) {
    return {region.at, region.at + Cell{region.width, region.depth}};
}
bool inside(Box box, Cell p) {
    return p.x >= box.lo.x && p.x <= box.hi.x && p.z >= box.lo.z && p.z <= box.hi.z;
}
bool overlaps(Box a, Box b) {
    return a.lo.x < b.hi.x - epsilon && b.lo.x < a.hi.x - epsilon && a.lo.z < b.hi.z - epsilon &&
           b.lo.z < a.hi.z - epsilon;
}
bool cuts(Box b, const Wall& wall) {
    return intersects(oriented(b), wall.at, wallEnd(wall), epsilon);
}
bool validPoint(Cell p, int size) {
    return p.x >= -epsilon && p.z >= -epsilon && p.x <= size + epsilon && p.z <= size + epsilon;
}
struct Arc {
    double x, z, radius, begin, sweep;
    Cell point(double a) const { return {x + radius * std::cos(a), z + radius * std::sin(a)}; }
    bool fits(int n) const {
        // The true extremum may lie between two of the generated segments.
        auto a = std::min(begin, begin + sweep), b = std::max(begin, begin + sweep);
        for (int i = -4; i <= 4; ++i) {
            double angle = i * std::numbers::pi / 2;
            if (angle >= a && angle <= b && !validPoint(point(angle), n)) return false;
        }
        return true;
    }
    int segments() const {
        // Choose an even count per quadrant, keeping the maximum chord error below
        // 2 mm. Matching quarter and half circles then share identical breakpoints.
        const double delta = std::acos(std::clamp(1 - .002 / radius, 0., .99999));
        const int quarter = 2 * std::max(4, int(std::ceil(std::numbers::pi / (8 * delta))));
        return std::abs(sweep) > 2 ? quarter * 2 : quarter;
    }
};
Arc makeArc(const Plan& p) {
    const double dx = double(p.end.x) - p.start.x, dz = double(p.end.z) - p.start.z;
    const double side = p.rotation % 2 ? -1. : 1.;
    const double offset = p.rotation < 2 ? side * .5 : 0.;
    const double x = p.start.x + dx * .5 - dz * offset, z = p.start.z + dz * .5 + dx * offset;
    return {x, z, std::hypot(p.start.x - x, p.start.z - z), std::atan2(p.start.z - z, p.start.x - x),
            side * (p.rotation < 2 ? std::numbers::pi / 2 : std::numbers::pi)};
}
Quote invalid(const char* message) {
    return {false, 0, message};
}
bool occupied(const Game& g, Box area) {
    for (int i = 0; i < g.count(); ++i) {
        const auto& r = g.member(i);
        if (inside(area, {r.x, r.z})) return true;
    }
    return false;
}
float distanceTo(Cell point, const Wall& wall) {
    Cell rel = point - wall.at, d = axis(wall);
    return length(rel - d * std::clamp(dot(rel, d), 0.f, wall.length));
}
bool cuts(const Object& item, const Wall& wall) {
    // Trees can overhang a wall. Keep the trunk's half-tile clearance as in the starter cottage.
    if (item.type == Tool::Tree) return distanceTo(centerOf(item), wall) < .5f - epsilon;
    // Ignore the extra space reserved between grid items when checking a wall.
    return intersects(oriented(item), wall.at, wallEnd(wall), epsilon);
}
Quote wallClearance(const Game& game, const House& house, const Wall& wall) {
    for (const auto& obj : house.objects)
        if (cuts(obj, wall)) return {false, 0, std::string("Wall blocked by ") + label(obj.type) + "."};
    for (const auto& r : house.regions)
        if (r.type == Tool::Pool && cuts(bounds(r), wall)) return invalid("Pool in the way.");
    for (const auto& s : house.surfaces)
        if (s.type == Tool::Pool && cuts({s.at, s.at + Cell{1, 1}}, wall)) return invalid("Pool in the way.");
    for (int i = 0; i < game.count(); ++i)
        if (distanceTo({game.member(i).x, game.member(i).z}, wall) < .12f)
            return invalid("Move your resident first.");
    return {true, 0, {}};
}
auto closestWall(House& house, Cell point) {
    auto result = house.walls.end();
    float best = .32f;
    for (auto i = house.walls.begin(); i != house.walls.end(); ++i) {
        float d = distanceTo(point, *i);
        if (d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}
bool poolOverlap(const House& house, Box box) {
    for (auto& r : house.regions)
        if (r.type == Tool::Pool && overlaps(box, bounds(r))) return true;
    for (auto& s : house.surfaces)
        if (s.type == Tool::Pool && overlaps(box, {s.at, s.at + Cell{1, 1}})) return true;
    return false;
}
bool supported(const House& house, Box patch) {
    std::vector<float> xs{patch.lo.x, patch.hi.x};
    std::vector<Box> bases;
    auto add = [&](Box b) {
        if (!overlaps(patch, b)) return;
        bases.push_back(b);
        xs.push_back(std::max(patch.lo.x, b.lo.x));
        xs.push_back(std::min(patch.hi.x, b.hi.x));
    };
    for (Cell c : house.floors)
        add({c, c + Cell{1, 1}});
    for (auto& r : house.regions)
        if (r.type == Tool::Floor || r.type == Tool::Room) add(bounds(r));
    std::sort(xs.begin(), xs.end());
    std::sort(bases.begin(), bases.end(), [](Box a, Box b) { return a.lo.z < b.lo.z; });
    for (size_t i = 1; i < xs.size(); ++i) {
        if (xs[i] - xs[i - 1] <= epsilon) continue;
        float x = (xs[i] + xs[i - 1]) * .5f, z = patch.lo.z;
        for (Box b : bases)
            if (b.lo.x <= x && b.hi.x >= x && b.lo.z <= z + epsilon) z = std::max(z, b.hi.z);
        if (z < patch.hi.z - epsilon) return false;
    }
    return true;
}

// Only the portions of a run not already present in the house are billable.
// Interval subtraction also preserves the openings on a shared wall.
float insertRun(House& house, Wall wall) {
    auto dir = axis(wall);
    std::vector<std::pair<float, float>> gaps{{0.f, wall.length}};
    for (auto& old : house.walls) {
        if (std::abs(cross(dir, axis(old))) > epsilon || std::abs(cross(dir, old.at - wall.at)) > epsilon)
            continue;
        float a = dot(old.at - wall.at, dir), b = dot(wallEnd(old) - wall.at, dir);
        if (a > b) std::swap(a, b);
        std::vector<std::pair<float, float>> remainder;
        for (auto [lo, hi] : gaps) {
            if (b <= lo || a >= hi) {
                remainder.emplace_back(lo, hi);
                continue;
            }
            if (a - lo > epsilon) remainder.emplace_back(lo, a);
            if (hi - b > epsilon) remainder.emplace_back(b, hi);
        }
        gaps.swap(remainder);
        if (gaps.empty()) return 0;
    }
    float added = 0;
    for (auto [lo, hi] : gaps) {
        Wall part = wall;
        part.at = wall.at + dir * lo;
        part.length = hi - lo;
        house.walls.push_back(part);
        added += part.length;
    }
    return added;
}
} // namespace

bool validRotation(int r) {
    return (r >= 0 && r < 24) || (r >= 100 && r < 36100);
}
int rotationFromRadians(float radians) {
    if (!std::isfinite(radians)) return -1;
    const int value = (int(std::round(std::fmod(radians, 2 * std::numbers::pi_v<float>) * 18000 /
                                      std::numbers::pi_v<float>)) +
                       36000) %
                      36000;
    if (value % 1500 == 0) return rotateBy(0, value / 1500);
    return 100 + value;
}
float rotationRadians(int rotation) {
    if (rotation >= 100) return (rotation - 100) * std::numbers::pi_v<float> / 18000;
    return stepIndex(rotation) * std::numbers::pi_v<float> / 12;
}
int rotateBy(int rotation, int steps) {
    if (rotation >= 100)
        return rotationFromRadians(rotationRadians(rotation) + (steps % 24) * std::numbers::pi_v<float> / 12);
    const int index = (stepIndex(rotation) + steps % 24 + 24) % 24;
    return index % 6 == 0 ? index / 6 : 4 + (index / 6) * 5 + index % 6 - 1;
}
int gridRotation(float radians) {
    return rotateBy(0, 3 * int(std::round(radians * 4 / std::numbers::pi_v<float>)));
}

Plan gridPlan(Plan p, int lotSize, bool quarterTiles) {
    p.free = true; // Store corners and object centers in world space, including diagonal runs.
    p.onGrid = true;
    auto snap = [](Cell c, float subdivisions = 1.f) {
        return Cell{std::round(c.x * subdivisions) / subdivisions,
                    std::round(c.z * subdivisions) / subdivisions};
    };
    if (p.editCorner) {
        p.end = snap(p.end);
    } else if (isFurniture(p.tool)) {
        p.rotation = gridRotation(rotationRadians(p.rotation));
        p.start = p.end = snap(p.start, quarterTiles ? 4.f : 2.f);
    } else if (p.tool == Tool::Floor || p.tool == Tool::FloorPaint || p.tool == Tool::Pool ||
               p.tool == Tool::Ground) {
        // A brush covers both endpoint tiles, even for a single click or reverse drag.
        auto tile = [lotSize](float v) { return std::clamp(std::floor(v), 0.f, float(lotSize - 1)); };
        const Cell a = p.start, b = p.end;
        p.start = {tile(std::min(a.x, b.x)), tile(std::min(a.z, b.z))};
        p.end = {tile(std::max(a.x, b.x)) + 1, tile(std::max(a.z, b.z)) + 1};
    } else if (p.tool == Tool::Room || p.tool == Tool::Curve) {
        p.start = snap(p.start);
        p.end = snap(p.end);
    } else if (p.tool == Tool::Wall || p.tool == Tool::HalfWall || p.tool == Tool::Fence) {
        p.start = snap(p.start);
        const Cell d = snap(p.end) - p.start;
        const float x = std::abs(d.x), z = std::abs(d.z);
        // Project onto the closest of the eight directions. Bound both axes together
        // so a diagonal ending at the property line stays exactly 45 degrees.
        if (std::min(x, z) <= std::max(x, z) * (std::numbers::sqrt2_v<float> - 1)) {
            p.end = p.start + (x > z ? Cell{d.x, 0} : Cell{0, d.z});
        } else {
            float n = std::min({std::round((x + z) * .5f), d.x < 0 ? p.start.x : lotSize - p.start.x,
                                d.z < 0 ? p.start.z : lotSize - p.start.z});
            p.end = p.start + Cell{std::copysign(n, d.x), std::copysign(n, d.z)};
        }
    }
    return p;
}

// Use a common span for the ghost and the committed edit. A diagonal cell is
// sqrt(2) metres long. Openings are centered in it and keep their one-metre width.
Wall wallSection(const Wall& w, const Plan& p) {
    Wall part = w;
    const bool opening = p.tool == Tool::Window || p.tool == Tool::Door;
    if (!opening && (!p.onGrid || w.type == Tool::Door || w.type == Tool::Window)) return w;
    const auto dir = axis(w);
    const float dx = std::abs(dir.x), dz = std::abs(dir.z);
    float center = dot(p.start - w.at, dir);
    const bool diagonal = std::abs(dx - dz) < epsilon;
    const float step = diagonal ? std::numbers::sqrt2_v<float> : 1.f;
    if (p.onGrid && (diagonal || std::min(dx, dz) < epsilon)) {
        // Anchor to world grid lines even after a door divides a longer run.
        float base = dx > dz ? w.at.x / dir.x : w.at.z / dir.z;
        center = (std::floor((base + center) / step) + .5f) * step - base;
    } else if (!opening)
        return w;
    part.length = std::min(w.length, opening ? 1.f : step);
    part.at = w.at + dir * std::clamp(center - part.length * .5f, 0.f, w.length - part.length);
    return part;
}
Cell footprint(Tool type, int rotation) {
    // Keep legacy anchors independent of trigonometric roundoff across platforms.
    const int nearestQuarter = rotation >= 100 ? (rotation - 100 + 4500) / 9000 : (stepIndex(rotation) + 3) / 6;
    if (type == Tool::Bed || type == Tool::Sofa || type == Tool::Table || type == Tool::Dresser)
        return nearestQuarter % 2 ? Cell{1, 2} : Cell{2, 1};
    return {1, 1};
}
Cell dimensions(Tool type, int rotation) {
    const auto d = objectSize(type);
    const Cell right = rightAxis(rotation);
    const float c = std::abs(right.x), s = std::abs(right.z);
    return {d.x * c + d.z * s, d.z * c + d.x * s};
}
Cell placementSize(Tool type) {
    const auto size = objectSize(type);
    return {std::ceil(size.x), std::ceil(size.z)};
}
Cell centerOf(const Object& obj) {
    return obj.at + footprint(obj.type, obj.rotation) * .5f;
}
Cell wallEnd(const Wall& wall) {
    return wall.at + axis(wall) * wall.length;
}
Cell toObjectLocal(const Object& item, Cell point) {
    return oriented(item).local(point);
}
bool contains(const Object& obj, Cell point) {
    const auto box = oriented(obj);
    const auto p = box.local(point);
    return std::abs(p.x) <= box.half.x && std::abs(p.z) <= box.half.z;
}
bool furnitureOverlap(const Object& a, const Object& b) {
    return overlaps(oriented(a), oriented(b));
}
static bool poolOverlap(const House& house, const OrientedBox& obj) {
    for (const auto& r : house.regions)
        if (r.type == Tool::Pool && overlaps(obj, oriented(bounds(r)))) return true;
    for (const auto& s : house.surfaces)
        if (s.type == Tool::Pool && overlaps(obj, oriented(Box{s.at, s.at + Cell{1, 1}}))) return true;
    return false;
}
bool poolOverlap(const House& house, const Object& item) {
    return poolOverlap(house, oriented(item));
}
bool obstructs(const Object& item, Cell a, Cell b) {
    return intersects(oriented(item), a, b);
}
bool obstructs(const Region& area, Cell a, Cell b) {
    return intersects(oriented(bounds(area)), a, b);
}
bool contains(const Region& r, Cell point) {
    return inside(bounds(r), point);
}
bool obstructs(const Wall& wall, Cell a, Cell b) {
    if (wall.type == Tool::Door) return false;
    auto d = axis(wall), v = b - a;
    float denom = cross(v, d);
    if (std::abs(denom) < 1e-6f) {
        // Both ends can be outside a short wall while the segment runs along it.
        if (std::abs(cross(a - wall.at, d)) >= .045f) return false;
        float first = dot(a - wall.at, d), last = dot(b - wall.at, d);
        return std::max(first, last) >= -epsilon && std::min(first, last) <= wall.length + epsilon;
    }
    float t = cross(wall.at - a, d) / denom, s = cross(wall.at - a, v) / denom;
    return t >= -epsilon && t <= 1 + epsilon && s >= -epsilon && s <= wall.length + epsilon;
}
double arcLength(const Plan& p) {
    const auto arc = makeArc(p);
    return arc.radius * std::abs(arc.sweep);
}
std::vector<Wall> freeEdges(const Plan& p) {
    Cell a = p.start, b = p.end;
    float x = std::min(a.x, b.x), z = std::min(a.z, b.z), width = std::abs(b.x - a.x),
          depth = std::abs(b.z - a.z);
    if (p.tool == Tool::Room)
        return {{{x, z}, true, Tool::Wall, 0, width},
                {{x, z + depth}, true, Tool::Wall, 0, width},
                {{x, z}, false, Tool::Wall, 0, depth},
                {{x + width, z}, false, Tool::Wall, 0, depth}};
    if (p.tool == Tool::Curve) {
        const auto arc = makeArc(p);
        if (!std::isfinite(arc.radius) || arc.radius < epsilon || p.rotation < 0 || p.rotation > 3) return {};
        const int count = arc.segments();
        std::vector<Wall> spans;
        spans.reserve(count);
        Cell from = a;
        for (int i = 1; i <= count; ++i) {
            const Cell to = i == count ? b : arc.point(arc.begin + arc.sweep * i / count);
            const Cell delta = to - from;
            spans.push_back({from, true, Tool::Wall, 0, length(delta), std::atan2(delta.z, delta.x)});
            from = to;
        }
        return spans;
    }
    if (p.tool == Tool::Wall || p.tool == Tool::HalfWall || p.tool == Tool::Fence) {
        if (width < epsilon) return {{{x, z}, false, p.tool, 0, depth}};
        if (depth < epsilon) return {{{x, z}, true, p.tool, 0, width}};
        if (b.x < a.x) std::swap(a, b);
        return {{a, true, p.tool, 0, length(b - a), std::atan2(b.z - a.z, b.x - a.x)}};
    }
    return {};
}

bool FloorStrip::includes(Cell p) const {
    if (p.z < a.z || p.z > d.z) return false;
    float t = (p.z - a.z) / (d.z - a.z);
    return p.x >= a.x + (d.x - a.x) * t && p.x <= b.x + (c.x - b.x) * t;
}

// Weld endpoint roundoff once for the mesh and the floor walk. Only explicit
// endpoints can split a run, so crossings without a joint stay independent.
std::vector<WallRay> wallGraph(const std::vector<Wall>& walls, bool includeHalfWalls) {
    std::vector<Cell> points;
    std::vector<std::pair<Cell, int>> ends;
    ends.reserve(walls.size() * 2);
    for (int i = 0; i < int(walls.size()); ++i) {
        const auto& w = walls[i];
        if (w.type == Tool::Fence || (!includeHalfWalls && w.type == Tool::HalfWall)) continue;
        ends.emplace_back(w.at, i * 2);
        ends.emplace_back(wallEnd(w), i * 2 + 1);
    }
    std::sort(ends.begin(), ends.end(), [](auto a, auto b) {
        return a.first.x == b.first.x ? a.first.z < b.first.z : a.first.x < b.first.x;
    });
    std::vector<int> nodes(walls.size() * 2, -1);
    for (auto [p, index] : ends) {
        int id = int(points.size());
        for (int j = id - 1; j >= 0 && p.x - points[j].x < epsilon; --j) {
            Cell d = p - points[j];
            if (dot(d, d) < epsilon * epsilon) {
                id = j;
                break;
            }
        }
        if (id == int(points.size())) points.push_back(p);
        nodes[index] = id;
    }

    std::vector<WallRay> edges;
    edges.reserve(ends.size());
    std::vector<std::vector<int>> branches(points.size());
    std::vector<std::pair<float, int>> cuts;
    for (int i = 0; i < int(walls.size()); ++i) {
        int a = nodes[i * 2], b = nodes[i * 2 + 1];
        if (a == b) continue;
        cuts.clear();
        // Retain one editable, billable wall across a T. An opening stays rigid.
        if (walls[i].type == Tool::Wall || walls[i].type == Tool::HalfWall) {
            Cell delta = points[b] - points[a];
            float span = length(delta);
            Cell dir = delta * (1.f / span);
            float lo = std::min(points[a].x, points[b].x) - epsilon;
            float hi = std::max(points[a].x, points[b].x) + epsilon;
            auto it =
                std::lower_bound(points.begin(), points.end(), lo, [](Cell p, float x) { return p.x < x; });
            for (; it != points.end() && it->x <= hi; ++it) {
                Cell rel = *it - points[a];
                float t = dot(dir, rel);
                if (t > epsilon && t < span - epsilon && std::abs(cross(dir, rel)) < epsilon)
                    cuts.emplace_back(t, int(it - points.begin()));
            }
            std::sort(cuts.begin(), cuts.end());
        }
        cuts.emplace_back(walls[i].length, b);
        for (const auto& cut : cuts) {
            int next = cut.second;
            // A room preview can reuse part of an existing wall. Give the
            // shared span just one pair of rays, owned by the first wall.
            auto same = [&](int edge) { return edges[edge].to == points[next]; };
            if (std::none_of(branches[a].begin(), branches[a].end(), same)) {
                branches[a].push_back(int(edges.size()));
                edges.push_back({points[a], points[next], i});
                branches[next].push_back(int(edges.size()));
                edges.push_back({points[next], points[a], i});
            }
            a = next;
        }
    }
    auto heading = [&](int i) {
        Cell d = edges[i].to - edges[i].from;
        return std::atan2(d.z, d.x);
    };
    for (auto& row : branches) {
        std::sort(row.begin(), row.end(), [&](int a, int b) { return heading(a) < heading(b); });
        for (size_t i = 0; i < row.size(); ++i)
            edges[row[i]].clockwise = row[i ? i - 1 : row.size() - 1];
    }
    return edges;
}

// Traverse each directed edge once. Keeping the next clockwise turn at a
// junction separates rooms sharing a wall and leaves the exterior winding negative.
std::vector<FloorStrip> enclosedFloors(const House& house) {
    std::vector<FloorStrip> strips;
    if (!house.metric) return strips;
    auto edges = wallGraph(house.walls, false);
    std::vector<bool> visited(edges.size());
    for (int start = 0; start < int(edges.size()); ++start) {
        if (visited[start]) continue;
        std::vector<Cell> loop;
        std::vector<float> heights;
        float area = 0;
        int h = start;
        do {
            auto& edge = edges[h];
            visited[h] = true;
            Cell a = edge.from, b = edge.to;
            area += cross(a, b);
            loop.push_back(a);
            heights.push_back(a.z);
            h = edges[h ^ 1].clockwise;
        } while (h != start);
        if (area <= epsilon) continue;
        std::sort(heights.begin(), heights.end());
        // Trapezoids between successive endpoint heights cover concave
        // outlines and arc chords exactly, with no permanent raster grid.
        for (size_t j = 1; j < heights.size(); ++j) {
            float z0 = heights[j - 1], z1 = heights[j], mid = (z0 + z1) * .5f;
            if (z1 - z0 < epsilon) continue;
            std::vector<std::pair<float, float>> cuts;
            for (size_t k = 0; k < loop.size(); ++k) {
                Cell a = loop[k], b = loop[(k + 1) % loop.size()];
                if ((a.z < mid) == (b.z < mid)) continue;
                float slope = (b.x - a.x) / (b.z - a.z);
                cuts.emplace_back(a.x + (z0 - a.z) * slope, a.x + (z1 - a.z) * slope);
            }
            std::sort(cuts.begin(), cuts.end(),
                      [](auto a, auto b) { return a.first + a.second < b.first + b.second; });
            for (size_t k = 1; k < cuts.size(); k += 2) {
                auto [x0, x1] = cuts[k - 1];
                auto [x2, x3] = cuts[k];
                if (x2 + x3 - x0 - x1 < epsilon) continue;
                strips.push_back({{x0, z0}, {x2, z0}, {x3, z1}, {x1, z1}});
            }
        }
    }
    return strips;
}
namespace {
// Keep new brush strokes independently editable by tile. Rooms and older
// free-sized surfaces retain their original geometry and resize handles.
Quote paintTiles(House& h, Box area, Tool tool, int finish) {
    int changed = 0;
    for (int x = int(area.lo.x); x < area.hi.x; ++x) {
        for (int z = int(area.lo.z); z < area.hi.z; ++z) {
            const Cell tile{x, z};
            if (tool == Tool::Floor) {
                if (supported(h, {tile, tile + Cell{1, 1}})) continue;
                h.floors.push_back(tile);
            } else if (tool == Tool::Pool) {
                h.surfaces.push_back({tile, tool, finish});
            } else {
                auto existing = std::find_if(h.regions.rbegin(), h.regions.rend(), [&](const Region& r) {
                    return r.type == tool && contains(r, tile + Cell{.5, .5});
                });
                if (existing != h.regions.rend() && existing->at == tile && existing->width == 1 &&
                    existing->depth == 1) {
                    if (existing->finish == finish) continue;
                    existing->finish = finish;
                } else {
                    h.regions.push_back({tile, 1, 1, tool, finish});
                }
            }
            ++changed;
        }
    }
    if (h.regions.size() > 4096) return invalid("Surface limit reached.");
    if (!changed) return invalid("Already applied.");
    return {true, changed * price(tool), {}};
}

Quote moveCorner(const Game& game, const Plan& p, House& h) {
    Cell delta = p.end - p.start;
    if (length(delta) < epsilon) return invalid("Drag a wall endpoint.");
    auto near = [](float a, float b) { return std::abs(a - b) < epsilon; };
    std::vector<Box> rooms;
    for (auto& r : h.regions) {
        if (r.type != Tool::Room) continue;
        Box old = bounds(r);
        bool left = near(p.start.x, old.lo.x), top = near(p.start.z, old.lo.z);
        if (!(left || near(p.start.x, old.hi.x)) || !(top || near(p.start.z, old.hi.z))) continue;
        rooms.push_back(old);
        if (left) r.at.x += delta.x;
        if (top) r.at.z += delta.z;
        r.width += left ? -delta.x : delta.x;
        r.depth += top ? -delta.z : delta.z;
        if (r.width < 1 || r.depth < 1 || poolOverlap(h, bounds(r)))
            return invalid("Keep rooms clear and at least 1 m wide.");
    }
    auto map = [&](Cell a) {
        Cell b = a;
        if (length(a - p.start) < epsilon) return p.end;
        for (auto box : rooms) {
            if (near(a.x, p.start.x) && a.z >= box.lo.z - epsilon && a.z <= box.hi.z + epsilon)
                b.x = a.x + delta.x;
            if (near(a.z, p.start.z) && a.x >= box.lo.x - epsilon && a.x <= box.hi.x + epsilon)
                b.z = a.z + delta.z;
        }
        return b;
    };
    // Openings stay rigid. Their jambs are anchors for adjoining wall runs.
    std::vector<std::pair<Cell, Cell>> jambs;
    for (auto& w : h.walls)
        if (w.type == Tool::Window || w.type == Tool::Door) {
            Cell a = w.at, b = wallEnd(w), u = map(a), v = map(b);
            if (length((v - u) - (b - a)) > epsilon) {
                if (rooms.empty()) {
                    Cell d = length(a - p.start) < epsilon ? u - a : v - b;
                    u = a + d;
                    v = b + d;
                } else {
                    if (dot(v - u, b - a) < w.length * w.length - epsilon)
                        return invalid("Leave room for the opening.");
                    if (length(a - p.start) < epsilon)
                        v = u + (b - a);
                    else
                        u = v - (b - a);
                }
            }
            jambs.emplace_back(a, u);
            jambs.emplace_back(b, v);
        }
    auto move = [&](Cell a) {
        for (auto [old, pos] : jambs)
            if (length(old - a) < epsilon) return pos;
        return map(a);
    };
    double before = 0, after = 0;
    bool changed = false;
    for (auto& w : h.walls) {
        Cell oldEnd = wallEnd(w), a = move(w.at), b = move(oldEnd);
        before += w.length;
        if (length(w.at - a) < epsilon && length(oldEnd - b) < epsilon) continue;
        changed = true;
        Cell d = b - a;
        if (length(d) < .01f || (!rooms.empty() && dot(d, axis(w)) < epsilon))
            return invalid("Leave room for connected walls and openings.");
        if (!validPoint(a, game.size()) || !validPoint(b, game.size()))
            return invalid("Keep the wall inside the lot.");
        if (p.onGrid && !near(d.x, 0) && !near(d.z, 0) && !near(std::abs(d.x), std::abs(d.z)))
            return invalid("Align connected walls straight or at 45 degrees.");
        if ((w.type == Tool::Window || w.type == Tool::Door) && !near(length(d), w.length))
            return invalid("Opening blocked.");
        w.at = a;
        w.length = length(d);
        w.angle = std::atan2(d.z, d.x);
        w.alongX = true;
        if (auto clearance = wallClearance(game, h, w); !clearance.valid) return clearance;
    }
    if (!changed) return invalid("Choose a wall endpoint.");
    House rebuilt;
    for (bool openings : {true, false})
        for (auto& w : h.walls) {
            if ((w.type == Tool::Window || w.type == Tool::Door) != openings) continue;
            float added = insertRun(rebuilt, w);
            if (openings && added < w.length - epsilon) return invalid("Openings would overlap.");
            after += added;
        }
    h.walls.swap(rebuilt.walls);
    if (h.walls.size() > 2048) return invalid("Wall limit reached.");
    return {true, std::max(0, int(std::ceil((after - before) * price(Tool::Wall) - epsilon))), {}};
}
} // namespace

Quote checkWallStart(const Game& game, Cell point) {
    return wallClearance(game, game.house, {point, true, Tool::Wall, 0, 0});
}

Quote evaluateFree(const Game& game, const Plan& p, House& house) {
    const int n = game.size();
    if (!n || !validPoint(p.start, n) || !validPoint(p.end, n)) return invalid("Keep the edit inside the lot.");
    if (isFurniture(p.tool) ? !validRotation(p.rotation) : (p.rotation < 0 || p.rotation > 3))
        return invalid("Invalid orientation.");
    Cell a = p.start, b = p.end;
    auto t = p.tool;
    if (p.editCorner && p.tool == Tool::Wall) return moveCorner(game, p, house);
    auto splitWall = [&](auto it) {
        const auto index = it - house.walls.begin();
        const Wall old = *it, part = wallSection(old, p);
        *it = part;
        Wall remainder = old;
        if (old.type == Tool::Door || old.type == Tool::Window) remainder.type = Tool::Wall;
        remainder.length = length(part.at - old.at);
        if (remainder.length > epsilon) house.walls.push_back(remainder);
        remainder.at = wallEnd(part);
        remainder.length = length(wallEnd(old) - remainder.at);
        if (remainder.length > epsilon) house.walls.push_back(remainder);
        return house.walls.begin() + index;
    };
    if (t == Tool::Sell) {
        for (auto it = house.objects.begin(); it != house.objects.end(); ++it)
            if (contains(*it, a)) {
                int refund = price(it->type) * 4 / 5;
                house.objects.erase(it);
                return {true, -refund, {}};
            }
        auto wall = closestWall(house, a);
        if (wall != house.walls.end()) {
            if (wall->type == Tool::Door || wall->type == Tool::Window)
                wall->type = Tool::Wall;
            else
                house.walls.erase(splitWall(wall));
            return {true, 0, {}};
        }
        Cell tile{std::floor(a.x), std::floor(a.z)};
        if (p.onGrid &&
            std::erase_if(house.surfaces, [&](auto& s) { return s.at == tile && s.type == Tool::Pool; }))
            return {true, 0, {}};
        for (auto it = house.regions.rbegin(); it != house.regions.rend(); ++it)
            if (contains(*it, a) && (!p.onGrid || (a.x < it->at.x + it->width && a.z < it->at.z + it->depth))) {
                house.regions.erase(std::next(it).base());
                return {true, 0, {}};
            }
        if (std::erase_if(house.surfaces, [&](auto& s) { return s.at == tile; }) ||
            std::erase(house.floors, tile))
            return {true, 0, {}};
        return invalid("Nothing to remove here.");
    }
    if (isFurniture(t)) {
        Object obj{a - footprint(t, p.rotation) * .5f, t, p.rotation};
        const auto shape = oriented(obj, p.onGrid);
        Box box = bounds(shape);
        if (!validPoint(box.lo, n) || !validPoint(box.hi, n)) return invalid("Item extends past the property.");
        for (int i = 0; i < game.count(); ++i) {
            const auto& resident = game.member(i);
            if (intersects(shape, {resident.x, resident.z}, {resident.x, resident.z}))
                return invalid("Move your resident first.");
        }
        if (poolOverlap(house, shape)) return invalid("Pool in the way.");
        for (auto& other : house.objects)
            if (overlaps(shape, oriented(other, p.onGrid))) return invalid("That spot is occupied.");
        for (const auto& w : house.walls)
            if (cuts(obj, w)) return invalid("A wall blocks this item.");
        if (house.objects.size() >= 2048) return invalid("Furniture limit reached.");
        house.objects.push_back(obj);
        return {true, price(t), {}};
    }
    if (t == Tool::Door || t == Tool::Window || t == Tool::WallPaint) {
        auto it = closestWall(house, a);
        if (it == house.walls.end()) return invalid("Point at the base of a wall.");
        if (t == Tool::WallPaint) {
            if (it->finish == p.rotation) return invalid("Already painted.");
            it = splitWall(it);
            it->finish = p.rotation;
            return {true, int(std::ceil(price(t) * it->length)), {}};
        }
        if (it->type == Tool::HalfWall || it->type == Tool::Fence || it->length < .999f)
            return invalid("Choose a full wall at least 1 m long.");
        if (it->type == t) return invalid("Already installed.");
        splitWall(it)->type = t;
        return {true, price(t), {}};
    }
    float width = std::abs(a.x - b.x), depth = std::abs(a.z - b.z);
    Region patch{{std::min(a.x, b.x), std::min(a.z, b.z)}, width, depth, t, p.rotation};
    auto area = bounds(patch);
    int cost = 0;
    if (t == Tool::Room || t == Tool::Floor || t == Tool::Pool || t == Tool::Ground || t == Tool::FloorPaint) {
        float minimum = t == Tool::Room ? 1.f : .1f;
        if (width < minimum || depth < minimum)
            return invalid(t == Tool::Room ? "Drag at least 1 m each way." : "Drag to draw the area.");
        if (poolOverlap(house, area)) return invalid("Remove the pool first.");
        if (house.regions.size() >= 4096) return invalid("Surface limit reached.");
        if (t == Tool::FloorPaint && !supported(house, area)) return invalid("Paint within an existing floor.");
        if (t == Tool::Pool) {
            for (auto& strip : enclosedFloors(house))
                if (strip.includes((area.lo + area.hi) * .5f)) return invalid("Build pools outside.");
            if (occupied(game, area)) return invalid("Move your resident first.");
            for (auto& obj : house.objects)
                if (overlaps(oriented(obj, p.onGrid), oriented(area))) return invalid("Clear the pool area.");
            for (auto& w : house.walls)
                if (cuts(area, w)) return invalid("A wall is in the way.");
            for (auto& r : house.regions)
                if ((r.type == Tool::Room || r.type == Tool::Floor) && overlaps(area, bounds(r)))
                    return invalid("Build pools outside.");
            for (auto pos : house.floors)
                if (overlaps({pos, pos + Cell{1, 1}}, area)) return invalid("Remove flooring first.");
        }
        if (p.onGrid && t != Tool::Room) return paintTiles(house, area, t, p.rotation);
        if (t != Tool::Room) cost = int(std::ceil(price(t) * width * depth));
        if (t != Tool::Room || !supported(house, area)) house.regions.push_back(patch);
    }
    const bool curved = t == Tool::Curve;
    if (curved && (length(b - a) < .1f || !makeArc(p).fits(n)))
        return invalid("Drag a curved wall inside the lot.");
    const auto runs = freeEdges(p);
    const double arcPerSpan = curved && !runs.empty() ? arcLength(p) / runs.size() : 0;
    double amount = 0;
    for (const auto& w : runs) {
        if (!curved && w.length < .1f) return invalid("Drag to draw a wall.");
        if (!validPoint(w.at, n) || !validPoint(wallEnd(w), n)) return invalid("Keep the wall inside the lot.");
        // Reusing a shared wall should only check the newly added portions.
        const auto firstNew = house.walls.size();
        const double added = insertRun(house, w);
        for (auto i = firstNew; i < house.walls.size(); ++i)
            if (auto clearance = wallClearance(game, house, house.walls[i]); !clearance.valid)
                return clearance;
        // Prorate the exact arc length by the uncovered fraction of this chord.
        amount += curved ? price(t) * arcPerSpan * (added / w.length) : added * price(w.type);
    }
    if (house.walls.size() > 2048) return invalid("Wall limit reached.");
    cost += int(std::ceil(amount - epsilon));
    if (cost == 0) return invalid("Already built here.");
    return {true, cost, {}};
}
} // namespace toon
