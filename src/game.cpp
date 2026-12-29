#include "game.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <queue>
#include <utility>
#include <string_view>

namespace toon {

const std::array<World, 3> worlds{
    {{"Clover Bay",
      "Salt air and sunny cottages",
      {{{"Shell Lane", 12, 1800}, {"Sailor's Walk", 16, 3200}, {"Lighthouse Hill", 20, 5100}}}},
     {"Maple Heights",
      "Amber woods and mountain views",
      {{{"Acorn Bend", 12, 1500}, {"Foxglove Pass", 16, 2800}, {"Copper Ridge", 20, 4800}}}},
     {"Peachbank",
      "Riverside streets in full bloom",
      {{{"Petal Court", 12, 2000}, {"Willow Quay", 16, 3500}, {"Orchard Park", 20, 5500}}}}}};

const std::array<Career, 3> careers{
    {{"Barista", 4, {32, 48, 70}}, {"Florist", 6, {38, 55, 85}}, {"Illustrator", 8, {45, 72, 110}}}};

namespace {

struct Item {
    const char* name;
    int cost;
    int minutes = 0;
    const char* activity = "";
};
constexpr Item catalog[] = {{"Room", 60},
                            {"Wall", 60},
                            {"Door", 95},
                            {"Window", 65},
                            {"Floor", 12},
                            {"Bed", 480, 90, "Sleeping"},
                            {"Fridge", 580, 20, "Eating"},
                            {"Shower", 340, 15, "Showering"},
                            {"Sofa", 365, 30, "Relaxing"},
                            {"Desk", 280, 35, "Sketching"},
                            {"Plant", 45, 5, "Watering the plant"},
                            {"Sell", 0},
                            {"Toilet", 230, 8, "Using toilet"},
                            {"Dining table", 270, 20, "Having lunch"},
                            {"Chair", 80, 15, "Sitting"},
                            {"Lamp", 70, 5, "Reading by lamplight"},
                            {"Bookcase", 210, 35, "Reading"},
                            {"Sink", 125, 5, "Washing hands"},
                            {"Counter", 220, 25, "Cooking"},
                            {"Dresser", 260, 10, "Changing outfit"},
                            {"Half wall", 45},
                            {"Fence", 30},
                            {"Wall paint", 15},
                            {"Floor paint", 8},
                            {"Ground", 5},
                            {"Pool", 140},
                            {"Tree", 90, 20, "Enjoying shade"},
                            {"Flowers", 25, 10, "Gardening"},
                            {"Curved wall", 90}};
static_assert(std::size(catalog) == static_cast<int>(Tool::Count));
constexpr int maxFunds = 1'000'000'000;
// Keep the no-activity sentinel stable when build tools are appended to the catalog.
constexpr int noActivity = 28;
// Stable asset keys are independent of display names and enum order.
struct AssetKey {
    Tool type;
    std::string_view key;
};
constexpr AssetKey assets[] = {
    {Tool::Bed, "bed"},         {Tool::Fridge, "fridge"},     {Tool::Shower, "shower"},
    {Tool::Sofa, "sofa"},       {Tool::Desk, "desk"},         {Tool::Plant, "plant"},
    {Tool::Toilet, "toilet"},   {Tool::Table, "table"},       {Tool::Chair, "chair"},
    {Tool::Lamp, "lamp"},       {Tool::Bookcase, "bookcase"}, {Tool::Sink, "sink"},
    {Tool::Counter, "counter"}, {Tool::Dresser, "dresser"},   {Tool::Tree, "tree"},
    {Tool::Flowers, "flowers"}, {Tool::Count, "idle"}};
std::string_view assetKey(Tool type) {
    for (auto& a : assets)
        if (a.type == type) return a.key;
    return {};
}
bool readAsset(std::istream& input, Tool& type) {
    std::string key;
    if (!(input >> key)) return false;
    for (auto& a : assets)
        if (a.key == key) {
            type = a.type;
            return true;
        }
    return false;
}

constexpr std::array<Cell, 4> offsets{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};

bool wallLine(Tool t) {
    return t == Tool::Wall || t == Tool::HalfWall || t == Tool::Fence;
}
bool surface(Tool t) {
    return t == Tool::Ground || t == Tool::FloorPaint || t == Tool::Pool;
}

bool inside(Cell p, int size) {
    return p.x >= 0 && p.z >= 0 && p.x < size && p.z < size;
}

bool validLot(int world, int lot) {
    return world >= 0 && world < static_cast<int>(worlds.size()) && lot >= 0 &&
           lot < static_cast<int>(worlds[world].lots.size());
}

bool validName(const std::string& name) {
    return name.size() <= 48 && name.find_first_not_of(' ') != std::string::npos &&
           std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32; });
}

bool validPerson(const Character& p) {
    const auto color = [](int i) { return i >= 0 && i < 6; };
    auto choice = [](int v) { return v >= 0 && v < 3; };
    return validName(p.name) && color(p.skin) && color(p.hair) && color(p.outfit) && p.hairStyle >= 0 &&
           p.hairStyle < 4 && choice(p.outfitStyle) && choice(p.trait) && choice(p.build) && choice(p.face);
}

int balanceLimit(const Game& game) {
    // A sale made during an active shift must leave room for its pending paycheck.
    int limit = maxFunds;
    for (int i = 0; i < game.count(); ++i) {
        const auto& r = game.member(i);
        if (r.working() && r.career >= 0 && r.career < 3 && r.level >= 0 && r.level < 3)
            limit -= r.hourlyPay() * careers[r.career].hours;
    }
    return limit;
}

Wall edge(Cell c, int side, Tool type) {
    return {{c.x + (side == 1), c.z + (side == 2)}, side % 2 == 0, type};
}

bool sameEdge(const Wall& a, const Wall& b) {
    return a.at == b.at && a.alongX == b.alongX;
}

bool occupies(const Object& object, Cell c) {
    Cell span = footprint(object.type, object.rotation);
    return c.x >= object.at.x && c.z >= object.at.z && c.x < object.at.x + span.x && c.z < object.at.z + span.z;
}

// Two-cell furniture cannot straddle a wall, even if that wall has a door.
bool splitsObject(const House& house, const Wall& wall) {
    const auto* object = house.objectAt(wall.at);
    Cell other = wall.at;
    if (wall.alongX)
        --other.z;
    else
        --other.x;
    return object && occupies(*object, other);
}

bool blocked(const House& house, Cell c, int side) {
    const Wall* wall = house.wallAt(c, side);
    return wall && wall->type != Tool::Door;
}

Cell neighbor(Cell c, int side) {
    return {c.x + offsets[side].x, c.z + offsets[side].z};
}

bool adjacentTo(const House& house, Cell c, const Object& target) {
    for (int side = 0; side < 4; ++side) {
        if (occupies(target, neighbor(c, side)) && !blocked(house, c, side)) return true;
    }
    return false;
}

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
    if (!house.metric) return adjacentTo(house, a.cell(), {b.cell(), Tool::Count, 0});
    return separation({a.x, a.z}, {b.x, b.z}) <= 1.45f && clearLine(house, {a.x, a.z}, {b.x, b.z});
}

// Separate random streams keep a housemate's choices independent of selection.
std::minstd_rand residentRandom(int world, int lot, int index) {
    std::minstd_rand stream(1 + index + 4 * (lot + 3 * world));
    stream.discard(3);
    return stream;
}

// Stories Engine's need curve. Distress steepens the squared deficit below 35.
float urgency(float value, float seek = 70.f) {
    if (value >= seek) return 0;
    const float deficit = 1.f - value / 100.f;
    return deficit * deficit * (1.f + 3.f * std::max(0.f, 35.f - value) / 35.f);
}

// Weight the benefits applied by finishUse. A creative resident particularly
// likes sketching and reading, while an active one prefers the garden.
float benefit(const Resident& r, Tool type, float fun, float social) {
    switch (type) {
    case Tool::Bed:
        return urgency(r.energy) * 100;
    case Tool::Fridge:
    case Tool::Table:
    case Tool::Counter:
        return urgency(r.hunger) * 100;
    case Tool::Shower:
        return urgency(r.hygiene) * 100;
    case Tool::Desk:
        return fun * (r.person.trait == 0 ? 125 : 100) + social * 35;
    case Tool::Sofa:
        return fun * 50 + urgency(r.energy) * 25;
    case Tool::Chair:
        return urgency(r.energy) * 20;
    case Tool::Plant:
        return fun * 15;
    case Tool::Toilet:
        return urgency(r.bladder) * 100;
    case Tool::Sink:
        return urgency(r.hygiene) * 40;
    case Tool::Lamp:
    case Tool::Bookcase:
        return fun * (r.person.trait == 0 ? 70 : 50);
    case Tool::Tree:
    case Tool::Flowers:
        return fun * (r.person.trait == 2 ? 40 : 25);
    default:
        return 0;
    }
}

} // namespace

const char* label(Tool tool) {
    return tool >= Tool::Room && tool < Tool::Count ? catalog[static_cast<int>(tool)].name : "";
}

int price(Tool tool) {
    return tool >= Tool::Room && tool < Tool::Count ? catalog[static_cast<int>(tool)].cost : 0;
}

Dimensions objectSize(Tool type) {
    switch (type) {
    case Tool::Bed:
        return {1.98f, .92f, .97f};
    case Tool::Fridge:
        return {.75f, 1.78f, .78f};
    case Tool::Shower:
        return {.96f, 2.26f, .96f};
    case Tool::Sofa:
        return {1.94f, .86f, .89f};
    case Tool::Desk:
        return {.97f, 1.30f, .97f};
    case Tool::Plant:
        return {.80f, 1.10f, .80f};
    case Tool::Toilet:
        return {.45f, .81f, .72f};
    case Tool::Table:
        return {1.88f, 1.19f, .86f};
    case Tool::Chair:
        return {.50f, .94f, .51f};
    case Tool::Lamp:
        return {.46f, 1.65f, .46f};
    case Tool::Bookcase:
        return {.95f, 1.79f, .36f};
    case Tool::Sink:
        return {.96f, 1.16f, .63f};
    case Tool::Counter:
        return {.96f, .9f, .63f};
    case Tool::Dresser:
        return {1.8f, 1.45f, .55f};
    case Tool::Tree:
        return {1.72f, 2.78f, 1.72f};
    case Tool::Flowers:
        return {.93f, .4f, .93f};
    default:
        return {1, 1, 1};
    }
}

const Object* House::atAnchor(Cell anchor) const {
    for (const auto& object : objects)
        if (object.at == anchor) return &object;
    return nullptr;
}

const Object* House::objectAt(Cell c) const {
    if (metric) {
        for (const auto& object : objects)
            if (contains(object, c)) return &object;
        return nullptr;
    }
    for (const auto& object : objects)
        if (occupies(object, c)) return &object;
    return nullptr;
}

const Wall* House::wallAt(Cell c, int side) const {
    Wall key = edge(c, side, Tool::Wall);
    for (const auto& wall : walls)
        if (sameEdge(wall, key)) return &wall;
    return nullptr;
}

std::vector<Wall> edges(const Plan& plan) {
    const auto [x0, x1] = std::minmax(plan.start.x, plan.end.x);
    const auto [z0, z1] = std::minmax(plan.start.z, plan.end.z);
    std::vector<Wall> result;
    if (plan.tool == Tool::Door || plan.tool == Tool::Window || plan.tool == Tool::WallPaint) {
        result.push_back(edge(plan.start, plan.side, plan.tool));
    } else if (plan.tool == Tool::Room) {
        for (int x = x0; x <= x1; ++x) {
            result.push_back(edge({x, z0}, 0, Tool::Wall));
            result.push_back(edge({x, z1}, 2, Tool::Wall));
        }
        for (int z = z0; z <= z1; ++z) {
            result.push_back(edge({x1, z}, 1, Tool::Wall));
            result.push_back(edge({x0, z}, 3, Tool::Wall));
        }
    } else if (wallLine(plan.tool)) {
        if (plan.side % 2 == 0) {
            for (int x = x0; x <= x1; ++x)
                result.push_back(edge({x, plan.start.z}, plan.side, plan.tool));
        } else {
            for (int z = z0; z <= z1; ++z)
                result.push_back(edge({plan.start.x, z}, plan.side, plan.tool));
        }
    }
    return result;
}

int House::floorFinish(Cell c) const {
    for (auto& s : surfaces)
        if (s.at == c && s.type == Tool::FloorPaint) return s.finish;
    return 0;
}
int House::groundFinish(Cell c) const {
    for (auto& s : surfaces)
        if (s.at == c && s.type == Tool::Ground) return s.finish;
    return -1;
}
bool House::poolAt(Cell c) const {
    return std::any_of(surfaces.begin(), surfaces.end(),
                       [&](const Surface& s) { return s.at == c && s.type == Tool::Pool; });
}

Resident& Game::member(int i) {
    return i == focus ? static_cast<Resident&>(*this) : others.at(i);
}
const Resident& Game::member(int i) const {
    return i == focus ? static_cast<const Resident&>(*this) : others.at(i);
}
const Object* Game::activeObject(int i) const {
    const auto& r = member(i);
    return r.busy() && !r.socializing() ? house.atAnchor(r.target) : nullptr;
}
bool Game::select(int i) {
    if (i < 0 || i >= count()) return false;
    if (i != focus) {
        others[focus] = std::move(static_cast<Resident&>(*this));
        static_cast<Resident&>(*this) = std::move(others[i]);
        focus = i;
    }
    return true;
}
bool Game::addResident(const Character& character) {
    if (residents >= 4 || size() || !validPerson(character)) return false;
    others[residents] = Resident{};
    others[residents].person = character;
    ++residents;
    return select(residents - 1);
}
bool Game::removeResident(int i) {
    if (size() || residents <= 1 || !select(i)) return false;
    for (int j = i; j < residents - 1; ++j)
        member(j) = std::move(member(j + 1));
    if (focus == residents - 1) select(focus - 1);
    --residents;
    return true;
}
bool Game::occupied(Cell c) const {
    for (int i = 0; i < count(); ++i)
        if (member(i).cell() == c) return true;
    return false;
}
bool Game::reserved(Cell c) const {
    for (int i = 0; i < count(); ++i)
        if (i != focus && member(i).target == c) return true;
    return false;
}
void Game::resetActions() {
    for (int i = 0; i < count(); ++i) {
        member(i).interrupt();
        member(i).queue.clear();
    }
}
int Game::size() const {
    return validLot(world, lot) ? worlds[world].lots[lot].size : 0;
}

bool Game::buy(int worldIndex, int lotIndex) {
    if (world != -1 || !validLot(worldIndex, lotIndex)) {
        message = "Select an available lot.";
        return false;
    }
    for (int i = 0; i < count(); ++i)
        if (!validPerson(member(i).person)) {
            message = "Check your resident's name and appearance.";
            return false;
        }
    const Lot& site = worlds[worldIndex].lots[lotIndex];
    if (funds < site.price) {
        message = "Not enough money for this lot.";
        return false;
    }
    world = worldIndex;
    lot = lotIndex;
    funds -= site.price;
    for (int i = 0; i < count(); ++i) {
        constexpr int positions[] = {0, 1, -1, 2};
        member(i).x = site.size / 2 + .5 + positions[i];
        member(i).z = site.size - 1.5;
        member(i).random = residentRandom(world, lot, i);
    }
    message = std::string("Welcome to ") + site.name + "!";
    return true;
}

Quote Game::place(Object item, House& next) const {
    if (!inside(item.at, size())) return {false, 0, "Keep furniture inside your lot."};
    if (item.rotation < 0 || item.rotation > 3) return {false, 0, "Invalid orientation."};
    const Cell span = footprint(item.type, item.rotation);
    for (int dx = 0; dx < span.x; ++dx) {
        for (int dz = 0; dz < span.z; ++dz) {
            Cell c{item.at.x + dx, item.at.z + dz};
            if (!inside(c, size())) return {false, 0, "Item extends outside your lot."};
            if (occupied(c)) return {false, 0, "Move your resident first."};
            if (next.poolAt(c)) return {false, 0, "Water blocks this item."};
            if (next.objectAt(c)) return {false, 0, "That space is occupied."};
            if ((dx && next.wallAt(c, 3)) || (dz && next.wallAt(c, 0)))
                return {false, 0, "A wall blocks this item."};
        }
    }
    next.objects.push_back(item);
    return {true, 0, {}};
}

Quote Game::evaluateMove(Cell source, Cell destination, int rotation, House& next) const {
    const auto* item = house.objectAt(source);
    if (!item) return {false, 0, "Choose a piece of furniture."};
    if (item->at == destination && item->rotation == rotation) return {false, 0, "Move or rotate this item."};
    next = house;
    std::erase_if(next.objects, [&](const Object& o) { return o.at == item->at; });
    return place({destination, item->type, rotation}, next);
}

Quote Game::relocateQuote(Cell source, Cell destination, int rotation) const {
    House next;
    return evaluateMove(source, destination, rotation, next);
}

Quote Game::moveFree(Cell source, Plan plan, bool commitIt) {
    auto reject = [&](const char* reason) {
        if (commitIt) message = reason;
        return Quote{false, 0, reason};
    };
    const Object* item = house.atAnchor(source);
    if (!item) item = house.objectAt(source);
    if (!item) return reject("Choose a piece of furniture.");
    plan.tool = item->type;
    plan.free = true;
    const auto span = footprint(item->type, item->rotation);
    if (item->rotation == plan.rotation && std::abs(item->at.x + span.x * .5f - plan.start.x) < .001f &&
        std::abs(item->at.z + span.z * .5f - plan.start.z) < .001f)
        return reject("Move or rotate this item.");
    House next = house;
    next.metric = true;
    std::erase_if(next.objects, [&](const Object& o) { return o.at == item->at; });
    auto q = evaluateFree(*this, plan, next);
    q.cost = 0;
    if (commitIt) {
        if (q.valid) {
            commit(std::move(next), 0);
            message = "Furniture moved.";
        } else
            message = q.message;
    }
    return q;
}

bool Game::relocate(Cell source, Cell destination, int rotation) {
    House next;
    const auto result = evaluateMove(source, destination, rotation, next);
    if (!result.valid) {
        message = result.message;
        return false;
    }
    commit(std::move(next), 0);
    message = "Furniture moved.";
    return true;
}

Quote Game::evaluate(const Plan& p, House& next) const {
    if (p.free) {
        if (!size()) return {false, 0, "Choose a lot first."};
        next = house;
        next.metric = true;
        auto q = evaluateFree(*this, p, next);
        if (q.valid && q.cost > funds) return {false, q.cost, "Not enough household funds."};
        if (q.valid && static_cast<long long>(funds) - q.cost > balanceLimit(*this))
            return {false, q.cost, "Household funds limit reached."};
        return q;
    }
    const bool drag = p.tool == Tool::Room || wallLine(p.tool) || p.tool == Tool::Floor || surface(p.tool);
    if (!inside(p.start, size()) || (drag && !inside(p.end, size())))
        return {false, 0, "Keep construction inside your lot."};
    if (p.rotation < 0 || p.rotation > 3 || p.side < 0 || p.side > 3) return {false, 0, "Invalid orientation."};

    next = house;
    int cost = 0;
    bool changed = false;
    if (p.tool == Tool::Sell) {
        if (const auto* item = house.objectAt(p.start)) {
            cost = -price(item->type) * 4 / 5;
            std::erase_if(next.objects, [&](const Object& o) { return o.at == item->at; });
        } else if (const auto* wall = house.wallAt(p.start, p.side)) {
            std::erase_if(next.walls, [&](const Wall& w) { return sameEdge(w, *wall); });
        } else if (std::erase(next.floors, p.start)) {
            std::erase_if(next.surfaces,
                          [&](const auto& s) { return s.at == p.start && s.type == Tool::FloorPaint; });
        } else if (house.poolAt(p.start)) {
            std::erase_if(next.surfaces,
                          [&](const auto& s) { return s.at == p.start && s.type == Tool::Pool; });
        } else if (!std::erase_if(next.surfaces, [&](const auto& s) { return s.at == p.start; })) {
            return {false, 0, "Select an item, edge or floor to remove."};
        }
        changed = true;
    } else if (isFurniture(p.tool)) {
        const auto result = place({p.start, p.tool, p.rotation}, next);
        if (!result.valid) return result;
        cost = price(p.tool);
        changed = true;
    } else {
        for (const Wall& segment : edges(p)) {
            auto existing = std::find_if(next.walls.begin(), next.walls.end(),
                                         [&](const Wall& w) { return sameEdge(w, segment); });
            if (wallLine(segment.type)) {
                if (existing != next.walls.end()) {
                    // Charge only the added structural value when raising a low wall.
                    if (wallLine(existing->type) && price(segment.type) > price(existing->type)) {
                        cost += price(segment.type) - price(existing->type);
                        existing->type = segment.type;
                        changed = true;
                    }
                    continue;
                }
                if (splitsObject(house, segment)) return {false, 0, "Furniture blocks this wall."};
                next.walls.push_back(segment);
            } else if (segment.type == Tool::WallPaint) {
                if (existing == next.walls.end()) return {false, 0, "Select a wall to paint."};
                if (existing->finish == p.rotation) continue;
                existing->finish = p.rotation;
            } else {
                if (existing == next.walls.end()) return {false, 0, "Select a wall edge."};
                if (existing->type == Tool::HalfWall || existing->type == Tool::Fence)
                    return {false, 0, "Choose a full wall."};
                if (existing->type == segment.type) continue;
                existing->type = segment.type;
            }
            cost += price(segment.type);
            changed = true;
        }
        if (p.tool == Tool::Room || p.tool == Tool::Floor || surface(p.tool)) {
            const auto [x0, x1] = std::minmax(p.start.x, p.end.x);
            const auto [z0, z1] = std::minmax(p.start.z, p.end.z);
            for (int fx = x0; fx <= x1; ++fx) {
                for (int fz = z0; fz <= z1; ++fz) {
                    Cell tile{fx, fz};
                    bool floored =
                        std::find(house.floors.begin(), house.floors.end(), tile) != house.floors.end();
                    if (house.poolAt(tile)) {
                        if (p.tool == Tool::Pool) continue;
                        return {false, 0, "Remove the pool first."};
                    }
                    if (surface(p.tool)) {
                        if ((p.tool == Tool::FloorPaint) != floored)
                            return {false, 0, "Select the correct surface."};
                        if (p.tool == Tool::Pool && (house.objectAt(tile) || occupied(tile)))
                            return {false, 0, "Clear the pool area first."};
                        if ((p.tool == Tool::FloorPaint && house.floorFinish(tile) == p.rotation) ||
                            (p.tool == Tool::Ground && house.groundFinish(tile) == p.rotation))
                            continue;
                        std::erase_if(next.surfaces,
                                      [&](const auto& s) { return s.at == tile && s.type == p.tool; });
                        next.surfaces.push_back({tile, p.tool, p.rotation});
                        cost += price(p.tool);
                        changed = true;
                        continue;
                    }
                    if (floored) continue;
                    next.floors.push_back(tile);
                    if (p.tool == Tool::Floor) cost += price(p.tool);
                    changed = true;
                }
            }
        }
    }
    if (!changed) return {false, 0, "Already built here."};
    if (cost > funds) return {false, cost, "Not enough household funds."};
    if (funds - cost > balanceLimit(*this)) return {false, cost, "Household funds limit reached."};
    return {true, cost, {}};
}

Quote Game::quote(const Plan& plan) const {
    House next;
    return evaluate(plan, next);
}

void Game::commit(House&& next, int cost) {
    // Keep only the economic delta in history, so undo never rolls back a paycheck.
    past.push_back({std::move(house), cost});
    if (past.size() > 64) past.pop_front();
    future.clear();
    house = std::move(next);
    funds -= cost;
    resetActions();
}

bool Game::build(const Plan& plan) {
    House next;
    const auto result = evaluate(plan, next);
    if (!result.valid) {
        message = result.message;
        return false;
    }
    commit(std::move(next), result.cost);
    message = plan.tool == Tool::Sell ? "Removed." : std::string(label(plan.tool)) + " placed.";
    if (result.cost > 0) message += " -$" + std::to_string(result.cost);
    if (result.cost < 0) message += " +$" + std::to_string(-result.cost);
    return true;
}

Quote Game::evaluateStarter(House& next, bool furnished) const {
    if (!size()) return {false, 0, "Choose a lot first."};
    if (!house.floors.empty() || !house.walls.empty() || !house.objects.empty() || !house.surfaces.empty() ||
        !house.regions.empty())
        return {false, 0, "The starter home needs an empty lot."};

    // Build a furnished 8 by 7 cottage in a scratch state. Reuse the placement rules
    // and shared-wall pricing, then check affordability once for the entire package.
    Game preview;
    preview.world = world;
    preview.lot = lot;
    preview.residents = residents;
    for (int i = 0; i < count(); ++i) {
        preview.member(i).x = member(i).x;
        preview.member(i).z = member(i).z;
    }
    preview.funds = maxFunds;
    std::vector<Plan> cottage = {{Tool::Room, {0, 0}, {4, 2}}, // Bedroom
                                 {Tool::Room, {5, 0}, {7, 2}}, // Bathroom
                                 {Tool::Room, {0, 3}, {7, 6}}, // Living room
                                 {Tool::Door, {3, 2}, {}, 0, 2},
                                 {Tool::Door, {6, 2}, {}, 0, 2},
                                 {Tool::Door, {4, 6}, {}, 0, 2},
                                 {Tool::Window, {1, 0}, {}, 0, 0},
                                 {Tool::Window, {7, 1}, {}, 0, 1},
                                 {Tool::Window, {1, 6}, {}, 0, 2},
                                 {Tool::Window, {7, 4}, {}, 0, 1},
                                 {Tool::Window, {0, 4}, {}, 0, 3},
                                 {Tool::Bed, {0, 1}},
                                 {Tool::Plant, {4, 0}},
                                 {Tool::Shower, {7, 0}},
                                 {Tool::Sofa, {0, 4}, {}, 1},
                                 {Tool::Fridge, {7, 3}, {}, 0},
                                 {Tool::Desk, {2, 3}}};
    if (furnished)
        cottage.insert(cottage.end(), {{Tool::Toilet, {5, 0}},
                                       {Tool::Sink, {5, 2}, {}, 2},
                                       {Tool::Dresser, {2, 0}},
                                       {Tool::Bed, {0, 2}},
                                       {Tool::Table, {5, 5}},
                                       {Tool::Chair, {5, 4}},
                                       {Tool::Bookcase, {0, 3}},
                                       {Tool::Counter, {7, 4}, {}, 3},
                                       {Tool::Lamp, {1, 6}},
                                       {Tool::Flowers, {0, 7}},
                                       {Tool::Tree, {7, 7}}});
    const auto center = [n = size()](Cell c) { return Cell{c.x + (n - 8) / 2, c.z + (n - 7) / 2}; };
    int cost = 0;
    for (Plan plan : cottage) {
        plan.start = center(plan.start);
        plan.end = center(plan.end);
        House step;
        const Quote result = preview.evaluate(plan, step);
        if (!result.valid) return result;
        cost += result.cost;
        preview.house = std::move(step);
    }
    if (funds < cost) return {false, cost, "Not enough household funds."};
    next = std::move(preview.house);
    next.metric = house.metric;
    return {true, cost, {}};
}

Quote Game::starterQuote(bool furnished) const {
    House next;
    return evaluateStarter(next, furnished);
}

bool Game::starter(bool furnished) {
    House next;
    const auto result = evaluateStarter(next, furnished);
    if (!result.valid) {
        message = result.message;
        return false;
    }
    commit(std::move(next), result.cost);
    message = "Starter home built. -$" + std::to_string(result.cost);
    return true;
}

bool Game::restore(std::deque<Edit>& from, std::deque<Edit>& to) {
    if (from.empty()) return false;
    Edit& edit = from.back();
    if (funds + edit.cost < 0 || funds + edit.cost > balanceLimit(*this)) {
        message = "Insufficient funds or balance limit reached.";
        return false;
    }
    for (int i = 0; i < count(); ++i)
        if (edit.previous.metric
                ? !vacant(edit.previous, {member(i).x, member(i).z})
                : (edit.previous.objectAt(member(i).cell()) || edit.previous.poolAt(member(i).cell()))) {
            message = "Move your resident first.";
            return false;
        }
    funds += edit.cost;
    to.push_back({std::move(house), -edit.cost});
    house = std::move(edit.previous);
    from.pop_back();
    resetActions();
    message = &from == &past ? "Edit undone." : "Edit redone.";
    return true;
}

bool Game::undo() {
    return restore(past, future);
}
bool Game::redo() {
    return restore(future, past);
}

std::string Resident::actionName() const {
    if (working()) return "At work";
    if (exploring()) return "Exploring";
    if (moving()) return "Walking";
    if (socializing()) return joking ? "Telling a joke" : "Chatting";
    if (busy() && isFurniture(pending)) return catalog[int(pending)].activity;
    return "At home";
}
int Game::friendship(int i) const {
    return i >= 0 && i < count() ? friends[focus][i] : 0;
}
std::string Game::queueLabel(int i) const {
    if (i < 0 || i >= queued()) return {};
    const auto& cmd = queue[i];
    if (cmd.partner >= 0)
        return std::string(cmd.joke ? "Joke with " : "Chat with ") + member(cmd.partner).person.name;
    const auto* object = house.objectAt(cmd.at);
    return object ? label(object->type) : "Walk here";
}
bool Game::cancelQueued(int i) {
    if (i < 0 || i >= queued()) return false;
    queue.erase(queue.begin() + i);
    message = "Removed from queue.";
    return true;
}
bool Game::cancelCurrent() {
    if (working()) {
        workLeft = 0;
        message = "Left work early. No pay for this shift.";
        return true;
    }
    if (!moving() && !busy()) return false;
    interrupt();
    message = "Action cancelled.";
    return true;
}
bool Game::schedule(Command cmd) {
    if (!size() || (!inside(cmd.at, size()) && !house.objectAt(cmd.at)) || cmd.partner >= count() ||
        cmd.partner == focus)
        return false;
    if (!willQueue()) {
        return cmd.partner < 0 ? interact(cmd.at) : socialize(cmd.partner, cmd.joke);
    }
    if (queued() >= 6) {
        message = "Action queue is full.";
        return false;
    }
    queue.push_back(cmd);
    message = "Queued " + queueLabel(queued() - 1) + ".";
    return true;
}
bool Game::enqueue(Cell c) {
    return schedule({c});
}
bool Game::enqueueSocial(int i, bool joke) {
    return i >= 0 && schedule({{}, i, joke});
}
bool Game::socialize(int i, bool joke) {
    if (working() || !size() || i < 0 || i >= count() || i == focus) return false;
    if (!navigate({{}, i, joke})) {
        message = "They are busy or out of reach.";
        return false;
    }
    queue.clear();
    return true;
}
bool Game::interact(Cell c) {
    if (working()) {
        message = "Your resident is at work.";
        return false;
    }
    if (!inside(c, size()) && !house.objectAt(c)) {
        message = "Choose a spot on your lot.";
        return false;
    }
    if (navigate({c})) {
        queue.clear();
        return true;
    }
    message = "No path. Check the doorway and furniture.";
    return false;
}

float Resident::randomUnit() {
    return float(random()) / float(random.max());
}

void Resident::setAutonomy(Autonomy next) {
    if (mode == next) return;
    mode = next;
    if (automatic && (mode == Autonomy::Off || pending == Tool::Count)) interrupt();
    autonomyDelay = 0;
}

void Resident::interrupt() {
    if (moving() || busy()) autonomyDelay = 15;
    automatic = false;
    route.clear();
    pending = Tool::Count;
    target = {-1, -1};
    useLeft = 0;
    partner = -1;
    joking = false;
}

std::optional<Cell> Game::groundTarget(Cell point) const {
    if (!inside(point, size())) return std::nullopt;
    const Cell tile{std::floor(point.x), std::floor(point.z)};
    if (!house.metric) return tile;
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

// Both player orders and autonomous choices use the same routes and reservations.
// A failed search must leave the current action (and the other resident) intact.
bool Game::navigate(Command cmd, bool fromAI) {
    const auto* item = cmd.partner < 0 ? house.objectAt(cmd.at) : nullptr;
    if (item && reserved(item->at)) return false;
    Object companion{};
    if (cmd.partner >= 0) {
        const auto& other = member(cmd.partner);
        if (other.working() || other.busy() || (other.moving() && (fromAI || !other.exploring()))) return false;
        for (int i = 0; i < count(); ++i)
            if (i != focus && member(i).partner == cmd.partner) return false;
        cmd.at = {other.x, other.z};
        companion = {other.cell(), Tool::Count, 0};
    }
    ++stats.searches;
    if (house.metric) {
        if (!navigateMetric(cmd.at, item, cmd.partner)) return false;
    } else if (!navigateGrid(cmd.at, cmd.partner >= 0 ? &companion : item)) {
        return false;
    }
    automatic = fromAI;
    partner = cmd.partner;
    joking = cmd.joke;
    if (partner >= 0) {
        auto& other = member(partner);
        if (other.moving()) other.interrupt();
        message = "Joining " + other.person.name + ".";
    } else if (item) {
        pending = item->type;
        target = item->at;
        message = std::string("Going to ") + label(pending) + ".";
    } else {
        message = "Walking...";
    }
    if (!moving()) arrive();
    return true;
}

// A* to a destination or reachable interaction position.
bool Game::navigateMetric(Cell goal, const Object* item, int partnerIndex) {
    // Four walking cells per tile along each axis. Keep the exact origin for
    // interrupted walks, and exact endpoints for queued orders in existing saves.
    const int width = size() * 4;
    const Cell origin{x, z};
    const int first = int(z * 4) * width + int(x * 4);
    auto point = [&](int index) -> Cell {
        if (index == first) return origin;
        return {(index % width + .5f) * .25f, (index / width + .5f) * .25f};
    };
    const auto available = [&](Cell p) {
        for (int i = 0; i < count(); ++i)
            if (i != focus) {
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
        interrupt();
        if (separation(origin, goal) > .00001f) route.push_back({goal.x - .5f, goal.z - .5f});
        return true;
    }
    const auto heuristic = [&](Cell p) {
        if (item) return approachDistance(p, *item);
        return std::max(0.f, separation(p, goal) - (walk ? .38f : 1.45f));
    };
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
        if (walk) {
            if (separation(here, goal) < .38f && clearWalk(house, here, goal)) {
                destination = current;
                break;
            }
        } else if (available(here) &&
                   (item ? inReach(house, here, *item)
                         : separation(here, goal) <= 1.45f && clearLine(house, here, goal))) {
            destination = current;
            break;
        }
        for (int step : {-width, 1, width, -1, -width - 1, -width + 1, width - 1, width + 1}) {
            const int next = current + step;
            if (next < 0 || next >= width * width || closed[next] ||
                std::abs(next % width - current % width) > 1)
                continue;
            const Cell there = point(next);
            const float distance = cost[current] + separation(here, there);
            if (distance >= cost[next] || !clearWalk(house, here, there)) continue;
            cost[next] = distance;
            previous[next] = current;
            open.emplace(distance + heuristic(there), next);
        }
    }
    if (destination < 0) return false;
    interrupt();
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
        route.push_back({next.x - .5f, next.z - .5f});
        from = next;
    }
    return true;
}

bool Game::navigateGrid(Cell goal, const Object* object) {
    const int width = size();
    std::optional<Cell> destination;
    const Cell start{static_cast<int>(x), static_cast<int>(z)};
    // Residents may pass through one another in a one-cell doorway, but cannot
    // claim the same destination or reserve the same furniture simultaneously.
    const auto available = [&](Cell here) {
        for (int i = 0; i < count(); ++i)
            if (i != focus) {
                const auto& other = member(i);
                if (other.cell() == here || (other.moving() && other.route.back() == here)) return false;
            }
        return true;
    };
    const auto index = [width](Cell p) { return p.z * width + p.x; };
    std::vector<Cell> previous(width * width, Cell{-1, -1});
    previous[index(start)] = start;
    std::queue<Cell> open;
    open.push(start);
    while (!open.empty()) {
        Cell here = open.front();
        open.pop();
        if ((object ? adjacentTo(house, here, *object) : here == goal) && available(here)) {
            destination = here;
            break;
        }
        for (int side = 0; side < 4; ++side) {
            const Cell next = neighbor(here, side);
            if (!inside(next, width) || previous[index(next)].x != -1 || blocked(house, here, side) ||
                house.poolAt(next))
                continue;
            if (house.objectAt(next)) continue;
            previous[index(next)] = here;
            open.push(next);
        }
    }
    if (!destination) return false;
    interrupt();
    for (Cell step = *destination; step != start; step = previous[index(step)])
        route.push_front(step);
    if (x != start.x + 0.5 || z != start.z + 0.5) route.push_front(start);
    return true;
}

bool Game::chooseActivity() {
    // Comfortable residents occasionally look for company or a hobby between walks.
    const bool leisure = mode == Autonomy::Intelligent && randomUnit() < .35f;
    const float play = urgency(fun, leisure ? 80.f : 70.f);
    const float company = urgency(social, leisure ? 80.f : 70.f);
    if (!play && !company && std::min({hunger, energy, hygiene, bladder}) >= 70) return false;

    struct Choice {
        Command command;
        float score;
    };
    std::vector<Choice> choices;
    const Cell here{x, z};
    for (const auto& item : house.objects) {
        const float gain = benefit(*this, item.type, play, company);
        if (gain <= 0 || reserved(item.at)) continue;
        const Cell center = centerOf(item);
        choices.push_back({{house.metric ? center : item.at}, gain / (1 + separation(here, center))});
    }
    if (mode == Autonomy::Intelligent && (company || play)) {
        for (int i = 0; i < count(); ++i) {
            const auto& other = member(i);
            if (i == focus || other.mode != Autonomy::Intelligent || other.working() || other.moving() ||
                other.busy() || other.queued() ||
                std::min({other.hunger, other.energy, other.hygiene, other.bladder}) < 35)
                continue;
            const bool joke = play > company || (play && randomUnit() < .5f);
            const float gain = company * 45 + (joke ? play * 30 : 0);
            const float affinity = (person.trait == 1 ? 1.5f : 1.f) + friendship(i) * .0025f;
            choices.push_back({{{}, i, joke}, gain * affinity / (1 + separation(here, {other.x, other.z}))});
        }
    }
    // Try the strongest offers first. Bound path searches even on a lot full of
    // unreachable furniture and keep equal scores in placement/household order.
    stats.candidates += choices.size();
    std::stable_sort(choices.begin(), choices.end(),
                     [](const auto& a, const auto& b) { return a.score > b.score; });
    for (size_t i = 0; i < choices.size() && i < 8; ++i)
        if (navigate(choices[i].command, true)) return true;
        else ++stats.retries;
    return false;
}

bool Game::wander() {
    // The lot bounds the resident's home range. Favor rooms, then try the yard
    // and nearby tiles so an inaccessible house doesn't strand anyone outside.
    const auto sample = [&](int count) { return std::uniform_int_distribution<int>(0, count - 1)(random); };
    const bool indoors = randomUnit() < (person.trait == 2 ? .55f : .8f);
    for (int attempt = 0; attempt < 8; ++attempt) {
        Cell tile;
        if (indoors && attempt < 4 && !house.floors.empty()) {
            tile = house.floors[sample(int(house.floors.size()))];
        } else if (indoors && attempt < 4 && !house.regions.empty()) {
            const auto& r = house.regions[sample(int(house.regions.size()))];
            if (r.type != Tool::Room && r.type != Tool::Floor) continue;
            tile = {std::floor(r.at.x + randomUnit() * r.width), std::floor(r.at.z + randomUnit() * r.depth)};
        } else if (attempt < 6) {
            tile = {sample(size()), sample(size())};
        } else {
            tile = neighbor(cell(), sample(4));
        }
        const Cell center{tile.x + .5f, tile.z + .5f};
        if (!inside(tile, size()) || separation({x, z}, center) < (attempt < 6 ? 1.75f : .5f)) continue;
        const Cell destination = house.metric ? center : tile;
        if (!house.objectAt(destination) && navigate({destination}, true)) return true;
    }
    return false;
}

void Game::arrive() {
    if (partner >= 0) {
        auto& other = member(partner);
        if (other.working() || other.busy() || other.moving() || !canTalk(house, *this, other)) {
            interrupt();
            message = "Conversation interrupted.";
            return;
        }
        yaw = float(std::atan2(other.x - x, other.z - z));
        other.yaw = float(std::atan2(x - other.x, z - other.z));
        useLeft = joking ? 8 : 15;
        message = actionName() + " with " + other.person.name + ".";
        return;
    }
    const auto* item = house.atAnchor(target);
    if (!item) {
        message = "Arrived.";
        // Three seconds at normal speed, varied by +/-40% as in AniBehavior.
        autonomyDelay = automatic ? 9 * (.6f + .8f * randomUnit()) : 15;
        automatic = false;
        return;
    }
    const Cell span = footprint(pending, item->rotation);
    yaw = static_cast<float>(std::atan2(target.x + span.x * 0.5 - x, target.z + span.z * 0.5 - z));
    const Item& definition = catalog[static_cast<int>(pending)];
    useLeft = definition.minutes;
    message = std::string(definition.activity) + "...";
}

void Game::finishUse() {
    switch (pending) {
    case Tool::Bed:
        energy = 100;
        message = "Rested up.";
        break;
    case Tool::Fridge:
        hunger = 100;
        message = "Enjoyed a meal.";
        break;
    case Tool::Shower:
        hygiene = 100;
        message = "Fresh and clean.";
        break;
    case Tool::Sofa:
        energy = std::min(energy + 25, 100.f);
        fun = std::min(fun + 50, 100.f);
        message = "Relaxed on the sofa.";
        break;
    case Tool::Desk:
        fun = 100;
        social = std::min(100.f, social + 35);
        message = "Finished a sketch.";
        break;
    case Tool::Plant:
        fun = std::min(fun + 15, 100.f);
        message = "Watered the plant.";
        break;
    case Tool::Toilet:
        bladder = 100;
        message = "Feeling relieved.";
        break;
    case Tool::Table:
    case Tool::Counter:
        hunger = 100;
        message = "Enjoyed a fresh meal.";
        break;
    case Tool::Chair:
        energy = std::min(100.f, energy + 20);
        message = "Took a break.";
        break;
    case Tool::Sink:
        hygiene = std::min(100.f, hygiene + 40);
        message = "Washed hands.";
        break;
    case Tool::Lamp:
    case Tool::Bookcase:
        fun = std::min(100.f, fun + (person.trait == 0 ? 70 : 50));
        message = "Enjoyed a story.";
        break;
    case Tool::Dresser:
        person.outfitStyle = (person.outfitStyle + 1) % 3;
        message = "Changed clothes.";
        break;
    case Tool::Tree:
    case Tool::Flowers:
        fun = std::min(100.f, fun + 25);
        message = "Enjoyed the garden.";
        break;
    default:
        if (partner >= 0) {
            auto& other = member(partner);
            int gain = (joking ? 9 : 12) + (person.trait == 1 ? 4 : 0);
            friends[focus][partner] = friends[partner][focus] = std::min(100, friendship(partner) + gain);
            for (auto* r : {static_cast<Resident*>(this), &other}) {
                r->social = std::min(100.f, r->social + 45);
                if (joking) r->fun = std::min(100.f, r->fun + 30);
            }
            message =
                "Friendship with " + other.person.name + " is now " + std::to_string(friendship(partner)) + ".";
            partner = -1;
            joking = false;
        } else
            message = "Arrived.";
        break;
    }
    pending = Tool::Count;
    target = {-1, -1};
    automatic = false;
    autonomyDelay = 20;
}

bool Game::hire(int index) {
    if (working()) {
        message = "Finish the shift before switching jobs.";
        return false;
    }
    if (!size() || index < 0 || index >= static_cast<int>(careers.size()) || career == index) return false;
    career = index;
    shifts = level = 0;
    message = std::string("Hired as a ") + careers[career].name + "!";
    return true;
}

int Resident::hourlyPay() const {
    return career < 0 ? 0 : careers[career].hourly[level];
}

bool Game::work() {
    if (career < 0) {
        message = "Choose a career first.";
        return false;
    }
    if (working() || workedToday()) {
        message = working() ? "Already at work." : "Next shift available tomorrow.";
        return false;
    }
    if (funds > balanceLimit(*this) - hourlyPay() * careers[career].hours) {
        message = "Spend some household funds before the next shift.";
        return false;
    }
    interrupt();
    queue.clear();
    lastShift = day;
    workLeft = careers[career].hours * 60;
    message = "At work. Speed up time to finish sooner.";
    return true;
}

void Game::finishShift() {
    const int pay = hourlyPay() * careers[career].hours;
    funds += pay;
    earned += pay;
    ++shifts;
    message = "Shift complete! +$" + std::to_string(pay);
    if (level < 2 && shifts % 3 == 0) {
        ++level;
        message += " Promoted to $" + std::to_string(hourlyPay()) + "/hr.";
    }
    autonomyDelay = 15;
}

void Game::tick(double seconds) {
    if (!size() || speed < 1 || speed > 3 || !std::isfinite(seconds) || seconds <= 0) return;
    constexpr double rates[] = {0, 3, 12, 60};
    const double elapsed = std::min(seconds * rates[speed], 1440.0);
    minute += elapsed;
    if (minute >= 1440) {
        ++day;
        minute -= 1440;
    }
    const int original = focus;
    for (int i = 0; i < count(); ++i) {
        select(i);
        tickResident(elapsed);
    }
    select(original);
}

void Game::tickResident(double elapsed) {
    const auto decay = [&](float& need, double minutes, double hourly) {
        need = static_cast<float>(std::max(0.0, need - minutes * hourly / 60));
    };
    const auto advance = [&](double minutes) {
        decay(hunger, minutes, 6);
        decay(energy, minutes, person.trait == 2 ? 4 : 5);
        decay(hygiene, minutes, 4);
        decay(fun, minutes, 3);
        decay(bladder, minutes, 7);
        decay(social, minutes, 3);
    };

    // Account for each event boundary, even if a single fast-forward frame spans
    // multiple steps, an action's completion and a subsequent autonomous choice.
    double remaining = elapsed;
    const auto consume = [&](double& timer) {
        const double step = std::min(remaining, timer);
        advance(step);
        timer -= step;
        remaining -= step;
        return step;
    };
    while (remaining > 0) {
        if (working()) {
            const double attended = consume(workLeft);
            decay(energy, attended, 1.5);
            decay(fun, attended, 2);
            if (!working()) finishShift();
            continue;
        }
        if (busy()) {
            if (partner >= 0 && (member(partner).working() || member(partner).busy() ||
                                 member(partner).moving() || !canTalk(house, *this, member(partner)))) {
                interrupt();
                message = "Conversation interrupted.";
                continue;
            }
            consume(useLeft);
            if (!busy()) finishUse();
            continue;
        }
        if (!moving()) {
            if (!queue.empty()) {
                const auto cmd = queue.front();
                queue.pop_front();
                if (!navigate(cmd)) message = "Skipped an unavailable action.";
                continue;
            }
            bool inConversation = false;
            for (int i = 0; i < count(); ++i)
                if (member(i).partner == focus) inConversation = true;
            if (inConversation) {
                advance(remaining);
                return;
            }
            if (mode == Autonomy::Off) {
                autonomyDelay = std::max(0.0, autonomyDelay - remaining);
                advance(remaining);
                return;
            }
            if (autonomyDelay > 0) {
                consume(autonomyDelay);
                continue;
            }
            if (chooseActivity() || (mode == Autonomy::Intelligent && wander())) continue;
            autonomyDelay = 20;
            continue;
        }
        const double dx = route.front().x + 0.5 - x;
        const double dz = route.front().z + 0.5 - z;
        const double distance = std::hypot(dx, dz);
        if (distance > 0) yaw = static_cast<float>(std::atan2(dx, dz));
        if (distance > remaining) {
            x += dx * remaining / distance;
            z += dz * remaining / distance;
            advance(remaining);
            return;
        }
        x = route.front().x + 0.5;
        z = route.front().z + 0.5;
        route.pop_front();
        advance(distance);
        remaining -= distance;
        if (!moving()) arrive();
    }
}

bool Game::valid() const {
    const int n = size();
    if (!n || day < 1 || day > 10'000'000 || speed < 0 || speed > 3 || !(minute >= 0 && minute < 1440) ||
        count() < 1 || count() > 4 || focus < 0 || focus >= count())
        return false;
    if (funds < 0 || funds > balanceLimit(*this)) return false;

    // Reject duplicate or overlapping data before publishing any part of a loaded game.
    const auto integral = [](Cell p) { return p.x == std::floor(p.x) && p.z == std::floor(p.z); };
    const auto boundary = [n](Cell p) {
        return p.x >= -.001f && p.x <= n + .001f && p.z >= -.001f && p.z <= n + .001f;
    };
    if (house.regions.size() > 4096 || house.objects.size() > 4096 || house.walls.size() > 8192) return false;
    for (const auto& region : house.regions) {
        if (!house.metric || !(region.width > 0 && region.depth > 0) || !boundary(region.at) ||
            !boundary({region.at.x + region.width, region.at.z + region.depth}) ||
            (!surface(region.type) && region.type != Tool::Floor && region.type != Tool::Room) ||
            region.finish < 0 || region.finish > 3)
            return false;
    }
    std::vector<bool> tiles(n * n);
    for (Cell tile : house.floors) {
        if (!inside(tile, n) || !integral(tile) || tiles[tile.z * n + tile.x]) return false;
        tiles[tile.z * n + tile.x] = true;
    }
    std::vector<int> finishes(n * n);
    for (const auto& s : house.surfaces) {
        if (!inside(s.at, n) || !integral(s.at) || !surface(s.type) || s.finish < 0 || s.finish > 3)
            return false;
        int id = s.at.z * n + s.at.x;
        if (s.type == Tool::FloorPaint && !tiles[id]) return false;
        if (s.type == Tool::Pool && tiles[id]) return false;
        int bit = s.type == Tool::Pool ? 1 : s.type == Tool::FloorPaint ? 2 : 4;
        if (finishes[id] & bit) return false;
        finishes[id] |= bit;
    }
    std::fill(tiles.begin(), tiles.end(), false);
    for (const Object& obj : house.objects) {
        if (!isFurniture(obj.type) || !validRotation(obj.rotation) || (!house.metric && obj.rotation > 3))
            return false;
        if (house.metric) {
            const Cell center = centerOf(obj), dims = dimensions(obj.type, obj.rotation);
            if (!boundary({center.x - dims.x * .5f, center.z - dims.z * .5f}) ||
                !boundary({center.x + dims.x * .5f, center.z + dims.z * .5f}) || poolOverlap(house, obj))
                return false;
            for (const auto& prior : house.objects) {
                if (&prior == &obj) break;
                if (furnitureOverlap(prior, obj)) return false;
            }
            continue;
        }
        if (!inside(obj.at, n) || !integral(obj.at)) return false;
        Cell span = footprint(obj.type, obj.rotation);
        for (int dx = 0; dx < span.x; ++dx) {
            for (int dz = 0; dz < span.z; ++dz) {
                const Cell c{obj.at.x + dx, obj.at.z + dz};
                if (!inside(c, n) || tiles[c.z * n + c.x] || house.poolAt(c)) return false;
                tiles[c.z * n + c.x] = true;
            }
        }
    }
    std::vector<bool> occupiedEdges(2 * (n + 1) * (n + 1));
    for (const Wall& w : house.walls) {
        const int maxX = w.alongX ? n - 1 : n;
        const int maxZ = w.alongX ? n : n - 1;
        if ((!wallLine(w.type) && w.type != Tool::Door && w.type != Tool::Window) || w.finish < 0 ||
            w.finish > 3)
            return false;
        if (house.metric) {
            if (!boundary(w.at) || !std::isfinite(w.angle) || !(w.length > 0) || !boundary(wallEnd(w)))
                return false;
            continue;
        }
        if (w.angle != 0 || w.length != 1 || !integral(w.at) || w.at.x < 0 || w.at.z < 0 || w.at.x > maxX ||
            w.at.z > maxZ || splitsObject(house, w))
            return false;
        const int id = (w.at.z * (n + 1) + w.at.x) * 2 + w.alongX;
        if (occupiedEdges[id]) return false;
        occupiedEdges[id] = true;
    }
    for (int i = 0; i < count(); ++i) {
        const auto& r = member(i);
        const auto need = [](float v) { return v >= 0 && v <= 100; };
        if (!validPerson(r.person) || !(r.x >= 0 && r.x < n && r.z >= 0 && r.z < n) || !std::isfinite(r.yaw) ||
            !need(r.hunger) || !need(r.energy) || !need(r.hygiene) || !need(r.fun) || !need(r.bladder) ||
            !need(r.social))
            return false;
        if (r.career < -1 || r.career >= static_cast<int>(careers.size()) || r.lastShift < 0 ||
            r.lastShift > day || r.shifts < 0 || r.shifts > r.lastShift ||
            r.level != std::min(2, r.shifts / 3) || !(r.workLeft >= 0) ||
            (r.career == -1 && (r.lastShift || r.shifts || r.working())) || r.earned < 0 ||
            r.earned > day * 1000LL)
            return false;
        if (r.working() && (r.workLeft > careers[r.career].hours * 60 || r.lastShift < 1 ||
                            r.lastShift < day - 1 || r.moving() || r.busy()))
            return false;
        if (!(r.autonomyDelay >= 0 && r.autonomyDelay <= 20) || !(r.useLeft >= 0) || (r.moving() && r.busy()))
            return false;
        if (r.automatic && (r.mode == Autonomy::Off || (!r.moving() && !r.busy()) || r.queued() ||
                            (r.mode == Autonomy::Basic && r.pending == Tool::Count)))
            return false;
        for (int j = 0; j < count(); ++j)
            if (friends[i][j] < 0 || friends[i][j] > 100 || friends[i][j] != friends[j][i]) return false;
        for (const auto& cmd : r.queue)
            if (cmd.partner < -1 || cmd.partner >= count() || cmd.partner == i ||
                (!inside(cmd.at, n) && !house.objectAt(cmd.at)))
                return false;
        Cell previous = house.metric ? Cell{r.x, r.z} : r.cell();
        if (house.metric ? !vacant(house, previous) : (house.objectAt(previous) || house.poolAt(previous)))
            return false;
        for (const Cell& step : r.route) {
            if (house.metric) {
                const Cell point{step.x + .5f, step.z + .5f};
                if (!inside(point, n) || !vacant(house, point) || !clearWalk(house, previous, point))
                    return false;
                previous = point;
                continue;
            }
            if (!inside(step, n) || house.objectAt(step) || house.poolAt(step)) return false;
            bool reachable = step == previous && &step == &r.route.front();
            for (int side = 0; side < 4; ++side)
                if (neighbor(previous, side) == step && !blocked(house, previous, side)) reachable = true;
            if (!reachable) return false;
            previous = step;
        }
        if (r.partner < -1 || r.partner >= count() || r.partner == i) return false;
        if (r.partner >= 0) {
            if ((!r.moving() && !r.busy()) || r.pending != Tool::Count || r.useLeft > (r.joking ? 8 : 15))
                return false;
        } else if (r.pending == Tool::Count && r.busy())
            return false;
        if (r.pending == Tool::Count) {
            if (r.target != Cell{-1, -1}) return false;
            continue;
        }
        if (!isFurniture(r.pending) || (!r.moving() && !r.busy()) ||
            r.useLeft > catalog[static_cast<int>(r.pending)].minutes)
            return false;
        const Object* item = house.atAnchor(r.target);
        if (!item || item->at != r.target || item->type != r.pending ||
            !(house.metric ? inReach(house, previous, *item) : adjacentTo(house, previous, *item)))
            return false;
        for (int j = 0; j < i; ++j)
            if (r.target == member(j).target) return false;
    }
    return true;
}

bool Game::save(const std::filesystem::path& path) {
    message = "Could not save the household.";
    if (!valid()) return false;
    auto temporary = path;
    temporary += ".tmp";
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10) << "DAYBLOOM 8\n"
        << world << ' ' << lot << ' ' << funds << ' ' << day << ' ' << minute << ' ' << speed << '\n'
        << house.metric << ' ' << house.regions.size() << '\n';
    for (const auto& r : house.regions)
        out << r.at.x << ' ' << r.at.z << ' ' << r.width << ' ' << r.depth << ' ' << int(r.type) << ' '
            << r.finish << '\n';
    out << house.floors.size() << '\n';
    for (Cell c : house.floors)
        out << c.x << ' ' << c.z << '\n';
    out << house.walls.size() << '\n';
    for (const Wall& w : house.walls)
        out << w.at.x << ' ' << w.at.z << ' ' << w.alongX << ' ' << static_cast<int>(w.type) << ' ' << w.finish
            << ' ' << w.length << ' ' << w.angle << '\n';
    out << house.objects.size() << '\n';
    for (const Object& o : house.objects)
        out << o.at.x << ' ' << o.at.z << ' ' << assetKey(o.type) << ' ' << o.rotation << '\n';
    out << house.surfaces.size() << '\n';
    for (const auto& s : house.surfaces)
        out << s.at.x << ' ' << s.at.z << ' ' << int(s.type) << ' ' << s.finish << '\n';
    out << count() << ' ' << focus << '\n';
    for (int i = 0; i < count(); ++i) {
        const auto& r = member(i);
        const auto& p = r.person;
        out << std::quoted(p.name) << ' ' << (p.female ? "flor.ue5" : "elio.ue5") << ' ' << p.skin << ' '
            << p.hair << ' ' << p.outfit << ' ' << p.studioModel << ' ' << p.hairStyle << ' ' << p.outfitStyle
            << ' ' << p.build << ' ' << p.face << ' ' << p.trait << '\n'
            << r.x << ' ' << r.z << ' ' << r.yaw << ' ' << r.hunger << ' ' << r.energy << ' ' << r.hygiene
            << ' ' << r.fun << ' ' << r.bladder << ' ' << r.social << '\n'
            << r.career << ' ' << r.level << ' ' << r.shifts << ' ' << r.workLeft << ' ' << r.lastShift << ' '
            << r.earned << '\n'
            << assetKey(r.pending) << ' ' << r.route.size() << '\n';
        for (Cell c : r.route)
            out << c.x << ' ' << c.z << '\n';
        out << int(r.mode) << ' ' << r.autonomyDelay << ' ' << r.useLeft << ' ' << r.target.x << ' '
            << r.target.z << ' ' << r.partner << ' ' << r.joking << ' ' << r.queue.size() << '\n'
            << r.automatic << ' ' << r.random << '\n';
        for (auto cmd : r.queue)
            out << cmd.at.x << ' ' << cmd.at.z << ' ' << cmd.partner << ' ' << cmd.joke << '\n';
        for (int j = 0; j < count(); ++j)
            out << friends[i][j] << ' ';
        out << '\n';
    }
    out << "END\n";
    out.close();
    if (out) std::filesystem::rename(temporary, path, ec);
    if (!out || ec) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    message = "Household saved.";
    return true;
}

bool Game::load(const std::filesystem::path& path) {
    message = "Save unavailable or invalid.";
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) > 4 * 1024 * 1024 || ec) return false;
    std::ifstream in(path, std::ios::binary);
    in.imbue(std::locale::classic());
    Game g;
    std::string tag;
    int version;
    if (!(in >> tag >> version) || tag != "DAYBLOOM" || version < 1 || version > 8) return false;
    if (version < 4) {
        if (!(in >> std::quoted(g.person.name) >> g.person.female >> g.person.skin >> g.person.hair >>
              g.person.outfit))
            return false;
        if (version >= 2 && !(in >> g.person.studioModel)) return false;
        if (!(in >> g.world >> g.lot >> g.funds >> g.day >> g.minute >> g.speed >> g.x >> g.z >> g.yaw >>
              g.hunger >> g.energy >> g.hygiene >> g.fun >> g.career >> g.level >> g.shifts >> g.workLeft >>
              g.lastShift))
            return false;
    } else if (!(in >> g.world >> g.lot >> g.funds >> g.day >> g.minute >> g.speed))
        return false;
    const int n = g.size();
    if (!n) return false;
    const auto readCount = [&](auto& entries, int limit) {
        int count;
        if (!(in >> count) || count < 0 || count > limit) return false;
        entries.resize(count);
        return true;
    };
    if (version >= 5) {
        if (!(in >> g.house.metric) || !readCount(g.house.regions, 4096)) return false;
        for (auto& r : g.house.regions) {
            int t;
            if (!(in >> r.at.x >> r.at.z >> r.width >> r.depth >> t >> r.finish)) return false;
            r.type = static_cast<Tool>(t);
        }
    }
    if (!readCount(g.house.floors, n * n)) return false;
    for (Cell& c : g.house.floors)
        if (!(in >> c.x >> c.z)) return false;
    if (!readCount(g.house.walls, g.house.metric ? 8192 : 2 * n * (n + 1))) return false;
    int tool;
    for (Wall& w : g.house.walls) {
        if (!(in >> w.at.x >> w.at.z >> w.alongX >> tool)) return false;
        w.type = static_cast<Tool>(tool);
        if (version >= 4 && !(in >> w.finish)) return false;
        if (version >= 5 && !(in >> w.length >> w.angle)) return false;
    }
    if (!readCount(g.house.objects, g.house.metric ? 4096 : n * n)) return false;
    for (Object& o : g.house.objects) {
        if (!(in >> o.at.x >> o.at.z)) return false;
        if (version >= 7) {
            if (!readAsset(in, o.type)) return false;
        } else {
            if (!(in >> tool)) return false;
            o.type = static_cast<Tool>(tool);
        }
        if (!(in >> o.rotation) || (version < 6 && o.rotation > 23)) return false;
    }
    if (version >= 4) {
        if (!readCount(g.house.surfaces, 2 * n * n)) return false;
        for (auto& s : g.house.surfaces) {
            if (!(in >> s.at.x >> s.at.z >> tool >> s.finish)) return false;
            s.type = static_cast<Tool>(tool);
        }
        if (!(in >> g.residents >> g.focus) || g.residents < 1 || g.residents > 4 || g.focus < 0 ||
            g.focus >= g.residents)
            return false;
    }
    for (int i = 0; i < g.count(); ++i) {
        auto& r = g.member(i);
        if (version >= 4) {
            auto& p = r.person;
            if (!(in >> std::quoted(p.name))) return false;
            if (version >= 7) {
                std::string profile;
                if (!(in >> profile) || (profile != "flor.ue5" && profile != "elio.ue5")) return false;
                p.female = profile == "flor.ue5";
            } else if (!(in >> p.female))
                return false;
            if (!(in >> p.skin >> p.hair >> p.outfit >> p.studioModel >> p.hairStyle >> p.outfitStyle >>
                  p.build >> p.face >> p.trait >> r.x >> r.z >> r.yaw >> r.hunger >> r.energy >> r.hygiene >>
                  r.fun >> r.bladder >> r.social >> r.career >> r.level >> r.shifts >> r.workLeft >>
                  r.lastShift >> r.earned))
                return false;
        }
        if (version >= 7) {
            if (!readAsset(in, r.pending)) return false;
        } else {
            if (!(in >> tool)) return false;
            r.pending = tool == (version < 4 ? 12 : noActivity) ? Tool::Count : static_cast<Tool>(tool);
        }
        if (!readCount(r.route, g.house.metric ? 16 * n * n + 1 : n * n)) return false;
        for (Cell& c : r.route)
            if (!(in >> c.x >> c.z)) return false;
        // Versions 3-7 stored Auto care as 0 (Off) or 1 (Basic).
        int mode = 0;
        if (version >= 3) {
            if (!(in >> mode >> r.autonomyDelay >> r.useLeft >> r.target.x >> r.target.z) || mode < 0 ||
                mode > (version >= 8 ? 2 : 1))
                return false;
        } else if (g.moving() && isFurniture(g.pending) && inside(g.route.back(), n)) {
            // Older saves stored only the item type and the resident's approach cell.
            for (const auto& item : g.house.objects) {
                if (item.type == g.pending && inside(item.at, n) && adjacentTo(g.house, g.route.back(), item)) {
                    g.target = item.at;
                    break;
                }
            }
        }
        r.mode = static_cast<Autonomy>(mode);
        if (version < 8) r.random = residentRandom(g.world, g.lot, i);
        if (version >= 4) {
            if (!(in >> r.partner >> r.joking) || !readCount(r.queue, 6)) return false;
            if (version >= 8 && !(in >> r.automatic >> r.random)) return false;
            for (auto& cmd : r.queue)
                if (!(in >> cmd.at.x >> cmd.at.z >> cmd.partner >> cmd.joke)) return false;
            for (int j = 0; j < g.count(); ++j)
                if (!(in >> g.friends[i][j])) return false;
        }
    }
    if (!(in >> tag) || tag != "END" || !(in >> std::ws).eof() || !g.valid()) return false;
    *this = std::move(g);
    message = version < 8 ? "Choose AI / Intelligent for each resident to let them explore."
                          : "Welcome home, " + person.name + "!";
    return true;
}

} // namespace toon
