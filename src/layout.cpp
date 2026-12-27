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
OrientedBox oriented(const Object& o) {
    const Cell right = rightAxis(o.rotation);
    const auto size = objectSize(o.type);
    return {centerOf(o), right, {-right.z, right.x}, {size.x * .5f, size.z * .5f}};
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
Box bounds(const Object& obj) {
    Cell h = dimensions(obj.type, obj.rotation) * .5f, center = centerOf(obj);
    return {center - h, center + h};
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

float rotationRadians(int rotation) {
    return stepIndex(rotation) * std::numbers::pi_v<float> / 12;
}
int rotateBy(int rotation, int steps) {
    const int index = (stepIndex(rotation) + steps % 24 + 24) % 24;
    return index % 6 == 0 ? index / 6 : 4 + (index / 6) * 5 + index % 6 - 1;
}
Cell footprint(Tool type, int rotation) {
    // Keep legacy anchors independent of trigonometric roundoff across platforms.
    const int nearestQuarter = (stepIndex(rotation) + 3) / 6;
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
bool poolOverlap(const House& house, const Object& item) {
    const auto obj = oriented(item);
    for (const auto& r : house.regions)
        if (r.type == Tool::Pool && overlaps(obj, oriented(bounds(r)))) return true;
    for (const auto& s : house.surfaces)
        if (s.type == Tool::Pool && overlaps(obj, oriented(Box{s.at, s.at + Cell{1, 1}}))) return true;
    return false;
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
    if (std::abs(denom) < 1e-7f) return std::min(distanceTo(a, wall), distanceTo(b, wall)) < .045f;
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

Quote evaluateFree(const Game& game, const Plan& p, House& house) {
    const int n = game.size();
    if (!n || !validPoint(p.start, n) || !validPoint(p.end, n)) return invalid("Keep the edit inside the lot.");
    if (p.rotation < 0 || p.rotation > (isFurniture(p.tool) ? 23 : 3)) return invalid("Invalid orientation.");
    Cell a = p.start, b = p.end;
    auto t = p.tool;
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
                house.walls.erase(wall);
            return {true, 0, {}};
        }
        for (auto it = house.regions.rbegin(); it != house.regions.rend(); ++it)
            if (contains(*it, a)) {
                house.regions.erase(std::next(it).base());
                return {true, 0, {}};
            }
        Cell tile{std::floor(a.x), std::floor(a.z)};
        if (std::erase_if(house.surfaces, [&](auto& s) { return s.at == tile; }) ||
            std::erase(house.floors, tile))
            return {true, 0, {}};
        return invalid("Nothing to remove here.");
    }
    if (isFurniture(t)) {
        Object obj{a - footprint(t, p.rotation) * .5f, t, p.rotation};
        Box box = bounds(obj);
        if (!validPoint(box.lo, n) || !validPoint(box.hi, n)) return invalid("Item extends past the property.");
        for (int i = 0; i < game.count(); ++i) {
            const auto& resident = game.member(i);
            if (contains(obj, {resident.x, resident.z})) return invalid("Move your resident first.");
        }
        if (poolOverlap(house, obj)) return invalid("Pool in the way.");
        for (auto& other : house.objects)
            if (furnitureOverlap(obj, other)) return invalid("That spot is occupied.");
        for (auto& w : house.walls)
            if (intersects(oriented(obj), w.at, wallEnd(w), epsilon))
                return invalid("A wall blocks this item.");
        if (house.objects.size() >= 2048) return invalid("Furniture limit reached.");
        house.objects.push_back(obj);
        return {true, price(t), {}};
    }
    if (t == Tool::Door || t == Tool::Window || t == Tool::WallPaint) {
        auto it = closestWall(house, a);
        if (it == house.walls.end()) return invalid("Point at the base of a wall.");
        if (t == Tool::WallPaint) {
            if (it->finish == p.rotation) return invalid("Already painted.");
            it->finish = p.rotation;
            return {true, int(std::ceil(price(t) * it->length)), {}};
        }
        if (it->type == Tool::HalfWall || it->type == Tool::Fence || it->length < .999f)
            return invalid("Choose a full wall at least 1 m long.");
        if (it->type == t) return invalid("Already installed.");
        Wall old = *it;
        Cell dir = axis(old);
        float from = std::clamp(dot(a - old.at, dir) - .5f, 0.f, std::max(0.f, old.length - 1));
        it->type = t;
        it->at = old.at + dir * from;
        it->length = 1;
        if (from > epsilon)
            house.walls.push_back({old.at, old.alongX, Tool::Wall, old.finish, from, old.angle});
        float tail = old.length - from - 1;
        if (tail > epsilon)
            house.walls.push_back(
                {old.at + dir * (from + 1), old.alongX, Tool::Wall, old.finish, tail, old.angle});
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
        if (house.regions.size() >= 1024) return invalid("Surface limit reached.");
        if (t == Tool::FloorPaint && !supported(house, area)) return invalid("Paint within an existing floor.");
        if (t == Tool::Pool) {
            if (occupied(game, area)) return invalid("Move your resident first.");
            for (auto& obj : house.objects)
                if (overlaps(oriented(obj), oriented(area))) return invalid("Clear the pool area.");
            for (auto& w : house.walls)
                if (cuts(area, w)) return invalid("A wall is in the way.");
            for (auto& r : house.regions)
                if ((r.type == Tool::Room || r.type == Tool::Floor) && overlaps(area, bounds(r)))
                    return invalid("Build pools outside.");
            for (auto pos : house.floors)
                if (overlaps({pos, pos + Cell{1, 1}}, area)) return invalid("Remove flooring first.");
        }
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
        for (auto& obj : house.objects)
            if (intersects(oriented(obj), w.at, wallEnd(w), epsilon))
                return invalid("Furniture blocks this wall.");
        for (auto& r : house.regions)
            if (r.type == Tool::Pool && cuts(bounds(r), w)) return invalid("Pool in the way.");
        for (auto& s : house.surfaces)
            if (s.type == Tool::Pool && cuts({s.at, s.at + Cell{1, 1}}, w)) return invalid("Pool in the way.");
        for (int i = 0; i < game.count(); ++i)
            if (distanceTo({game.member(i).x, game.member(i).z}, w) < .12f)
                return invalid("Move your resident first.");
        const double added = insertRun(house, w);
        // Prorate the exact arc length by the uncovered fraction of this chord.
        amount += curved ? price(t) * arcPerSpan * (added / w.length) : added * price(w.type);
    }
    if (house.walls.size() > 2048) return invalid("Wall limit reached.");
    cost += int(std::ceil(amount - epsilon));
    if (cost == 0) return invalid("Already built here.");
    return {true, cost, {}};
}
} // namespace toon
