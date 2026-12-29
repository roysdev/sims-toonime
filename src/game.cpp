#include "game.hpp"
#include "layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <numeric>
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

namespace detail {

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

Cell neighbor(Cell c, int side) {
    constexpr Cell offsets[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    return {c.x + offsets[side].x, c.z + offsets[side].z};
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
// Whether an item stays on the lot, out of the water and clear of other furniture.
bool fits(const House& house, const Object& item, int size) {
    const Cell center = centerOf(item), span = dimensions(item.type, item.rotation);
    const auto within = [size](float middle, float width) {
        return middle - width * .5f >= -.001f && middle + width * .5f <= size + .001f;
    };
    return within(center.x, span.x) && within(center.z, span.z) && !poolOverlap(house, item) &&
           std::none_of(house.objects.begin(), house.objects.end(),
                        [&](const Object& other) { return &other != &item && furnitureOverlap(other, item); });
}
bool canTalk(const House& house, const Resident& a, const Resident& b) {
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

// Keep the outcome and its estimated utility together. Special actions (outfit,
// conversations) have their own handlers. Two needs cover all current objects.
struct Effect {
    const char* message;
    double Resident::* first;
    float gain;
    double Resident::* second = nullptr;
    float extra = 0;
};
Effect effect(const Resident& r, Tool type, Offer intent = Offer::Standard) {
    using R = Resident;
    switch (type) {
    case Tool::Bed:
        return {"Rested up.", &R::energy, intent == Offer::Nap ? 35.f : 100.f};
    case Tool::Fridge:
        return {"Enjoyed a meal.", &R::hunger, 100};
    case Tool::Table:
    case Tool::Counter:
        return {"Enjoyed a fresh meal.", &R::hunger, 100};
    case Tool::Shower:
        return {"Fresh and clean.", &R::hygiene, 100};
    case Tool::Desk:
        return {"Finished a sketch.", &R::fun, 100, &R::social, 35};
    case Tool::Sofa:
        return {"Relaxed on the sofa.", &R::fun, 50, &R::energy, 25};
    case Tool::Chair:
        return {"Took a break.", &R::energy, 20};
    case Tool::Plant:
        return {"Watered the plant.", &R::fun, 15};
    case Tool::Toilet:
        return {"Feeling relieved.", &R::bladder, 100};
    case Tool::Sink:
        return {"Washed hands.", &R::hygiene, 40};
    case Tool::Lamp:
    case Tool::Bookcase:
        return {"Enjoyed a story.", &R::fun, r.person.trait == 0 ? 70.f : 50.f};
    case Tool::Tree:
    case Tool::Flowers:
        return {"Enjoyed the garden.", &R::fun, 25};
    default:
        return {"", nullptr, 0};
    }
}
float benefit(const Resident& r, Tool type, float fun, float social) {
    auto e = effect(r, type);
    auto weight = [&](double Resident::* field) {
        if (!field) return 0.f;
        if (field == &Resident::fun) return fun;
        if (field == &Resident::social) return social;
        return urgency(float(r.*field));
    };
    if (type == Tool::Desk && r.person.trait == 0) e.gain += 25;
    if ((type == Tool::Tree || type == Tool::Flowers) && r.person.trait == 2) e.gain += 15;
    return weight(e.first) * e.gain + weight(e.second) * e.extra;
}

} // namespace detail
using namespace detail;

const char* actionTitle(Tool item) {
    switch (item) {
    case Tool::Bed:
        return "Sleep";
    case Tool::Fridge:
        return "Have a meal";
    case Tool::Shower:
        return "Take a shower";
    case Tool::Desk:
        return "Draw a sketch";
    case Tool::Bookcase:
    case Tool::Lamp:
        return "Read a story";
    case Tool::Counter:
        return "Cook a meal";
    case Tool::Table:
        return "Have lunch";
    case Tool::Chair:
        return "Take a seat";
    case Tool::Sofa:
        return "Relax";
    case Tool::Plant:
        return "Water the plant";
    case Tool::Flowers:
    case Tool::Tree:
        return "Enjoy the garden";
    case Tool::Dresser:
        return "Change outfit";
    case Tool::Sink:
        return "Wash hands";
    case Tool::Toilet:
        return "Use toilet";
    default:
        return "Go here";
    }
}
Interaction interaction(Tool type, Offer offer) {
    if (type == Tool::Counter && offer == Offer::Cook) return {"Cook for two", "Cooking", 25};
    if (type == Tool::Counter && offer == Offer::Special) return {"Garden stew", "Making stew", 20};
    if (type == Tool::Chair && offer == Offer::Dine) return {"Eat dinner", "Eating", 20};
    if (offer == Offer::Nap && type == Tool::Bed) return {"Nap", "Napping", 30};
    if (!isFurniture(type) || offer != Offer::Standard) return {"Go here", "Walking", 0};
    const auto& entry = catalog[int(type)];
    return {actionTitle(type), entry.activity, entry.minutes};
}
const Object* House::find(ObjectId id) const {
    if (id)
        for (auto& item : objects)
            if (item.id == id) return &item;
    return nullptr;
}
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
    for (const auto& object : objects)
        if (contains(object, c)) return &object;
    return nullptr;
}

const Wall* House::wallAt(Cell tile, int side) const {
    const Cell at{tile.x + (side == 1), tile.z + (side == 2)};
    for (const auto& wall : walls)
        if (wall.at == at && wall.alongX == (side % 2 == 0)) return &wall;
    return nullptr;
}

int House::floorFinish(Cell c) const {
    for (auto& s : surfaces)
        if (s.at == c && s.type == Tool::FloorPaint) return s.finish;
    return 0;
}
bool House::poolAt(Cell c) const {
    return std::any_of(surfaces.begin(), surfaces.end(),
                       [&](const Surface& s) { return s.at == c && s.type == Tool::Pool; });
}

Game::Game() {
    roster[0].id = focus;
}
int Game::indexOf(ResidentId id) const {
    for (int i = 0; i < count(); ++i)
        if (roster[i].id == id) return i;
    return -1;
}
Resident& Game::member(int i) {
    return roster.at(i);
}
const Resident& Game::member(int i) const {
    return roster.at(i);
}
const Object* Game::activeObject(int i) const {
    const auto& r = member(i);
    return r.busy() && !r.socializing() ? house.find(r.object) : nullptr;
}
bool Game::select(int i) {
    if (i < 0 || i >= controllable()) return false;
    focus = member(i).id;
    return true;
}
bool Game::addResident(const Character& character) {
    if (residents >= 4 || size() || !validPerson(character)) return false;
    roster[residents] = Resident{};
    roster[residents].id = ResidentId{nextResident++};
    roster[residents].person = character;
    ++residents;
    return select(residents - 1);
}
bool Game::removeResident(int i) {
    if (size() || residents <= 1 || !select(i)) return false;
    for (int j = i; j < residents - 1; ++j)
        member(j) = std::move(member(j + 1));
    --residents;
    select(std::min(i, residents - 1));
    return true;
}
bool Game::occupied(Cell c) const {
    for (int i = 0; i < count(); ++i)
        if (member(i).cell() == c) return true;
    return false;
}
bool Game::reserved(const Resident& actor, ObjectId id) const {
    for (int i = 0; i < count(); ++i)
        if (member(i).id != actor.id && member(i).object == id) return true;
    return false;
}
// Revalidate only interactions whose target or remaining route no longer works.
void Game::reconcile(const House& old) {
    ++revision;
    walkMap = {};
    for (int i = 0; i < count(); ++i) {
        auto& r = member(i);
        std::erase_if(r.queue, [&](auto& cmd) {
            if (!cmd.object) return false;
            const auto* item = house.find(cmd.object);
            if (!item) {
                r.message = "Queued object was sold.";
                return true;
            }
            cmd.at = centerOf(*item);
            return false;
        });
        if (!r.moving() && !r.busy()) continue;
        auto* target = house.find(r.object);
        auto* before = old.find(r.object);
        bool ok =
            !r.object || (target && before && target->at == before->at && target->rotation == before->rotation);
        Cell from{r.x, r.z};
        for (auto cell : r.route) {
            if (!ok) break;
            const Cell end{cell.x + .5, cell.z + .5};
            ok = vacant(house, end) && clearWalk(house, from, end);
            from = end;
        }
        if (ok && target) ok = inReach(house, from, *target);
        if (ok && r.intent == Offer::Dine && r.busy()) ok = target && tableAt(*target) == r.table;
        if (ok && r.partner && r.busy()) ok = canTalk(house, r, member(r.partner));
        if (ok) continue;
        if (r.moving() && (!r.object || target)) {
            const Cell end{r.route.back().x + .5, r.route.back().z + .5};
            Command cmd{end, r.partner, r.joking, r.intent, r.object, !r.partner && !r.object};
            if (navigate(r, cmd, r.automatic)) continue;
        }
        r.interrupt();
        r.message = "The home changed. Action interrupted.";
    }
    updateDinner();
}
int Game::size() const {
    return validLot(world, lot) ? worlds[world].lots[lot].size : 0;
}

bool Game::buy(int worldIndex, int lotIndex) {
    if (world != -1 || !validLot(worldIndex, lotIndex)) {
        current().message = "Select an available lot.";
        return false;
    }
    for (int i = 0; i < count(); ++i)
        if (!validPerson(member(i).person)) {
            current().message = "Check your resident's name and appearance.";
            return false;
        }
    const Lot& site = worlds[worldIndex].lots[lotIndex];
    if (funds < site.price) {
        current().message = "Not enough money for this lot.";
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
    current().message = std::string("Welcome to ") + site.name + "!";
    return true;
}

Quote Game::moveItem(Cell source, Plan plan, bool commitIt) {
    auto reject = [&](const char* reason) {
        if (commitIt) current().message = reason;
        return Quote{false, 0, reason};
    };
    const Object* item = house.atAnchor(source);
    if (!item) item = house.objectAt(source);
    if (!item) return reject("Choose a piece of furniture.");
    plan.tool = item->type;
    if (item->rotation == plan.rotation && separation(centerOf(*item), plan.start) < .001f)
        return reject("Move or rotate this item.");
    House next = house;
    next.objects.erase(next.objects.begin() + (item - house.objects.data()));
    auto q = applyPlan(*this, plan, next);
    q.cost = 0;
    if (commitIt) {
        if (q.valid) {
            next.objects.back().id = item->id;
            commit(std::move(next), 0);
            current().message = "Furniture moved.";
        } else
            current().message = q.message;
    }
    return q;
}

Quote Game::evaluate(const Plan& plan, House& next) const {
    if (!size()) return {false, 0, "Choose a lot first."};
    next = house;
    auto q = applyPlan(*this, plan, next);
    if (q.valid && q.cost > funds) return {false, q.cost, "Not enough household funds."};
    if (q.valid && static_cast<long long>(funds) - q.cost > balanceLimit(*this))
        return {false, q.cost, "Household funds limit reached."};
    return q;
}

Game::Preview Game::preview(const Plan& plan) const {
    Preview p;
    p.plan = plan;
    p.revision = revision;
    p.estimate = evaluate(plan, p.result);
    return p;
}
bool Game::apply(const Preview& p) {
    if (!p.estimate.valid || p.revision != revision) {
        current().message = p.estimate.valid ? "Layout changed. Preview again." : p.estimate.message;
        return false;
    }
    // Balance and resident positions can change without a layout revision.
    return build(p.plan);
}
Quote Game::quote(const Plan& plan) const {
    House next;
    return evaluate(plan, next);
}

void Game::commit(House&& next, int cost) {
    for (auto& o : next.objects)
        if (!o.id) o.id = ObjectId{nextObject++};
    // Keep only the economic delta in history, so undo never rolls back a paycheck.
    past.push_back({std::move(house), cost});
    if (past.size() > 64) past.pop_front();
    future.clear();
    house = std::move(next);
    funds -= cost;
    reconcile(past.back().previous);
}

bool Game::build(const Plan& plan) {
    House next;
    const auto result = evaluate(plan, next);
    if (!result.valid) {
        current().message = result.message;
        return false;
    }
    commit(std::move(next), result.cost);
    current().message = plan.tool == Tool::Sell ? "Removed." : std::string(label(plan.tool)) + " placed.";
    if (result.cost > 0) current().message += " -$" + std::to_string(result.cost);
    if (result.cost < 0) current().message += " +$" + std::to_string(-result.cost);
    return true;
}

Quote Game::evaluateStarter(House& next, bool furnished) const {
    if (!size()) return {false, 0, "Choose a lot first."};
    if (!house.floors.empty() || !house.walls.empty() || !house.objects.empty() || !house.surfaces.empty() ||
        !house.regions.empty())
        return {false, 0, "The starter home needs an empty lot."};

    // An 8 by 7 m cottage. One wall and floor tile per metre keeps every panel separately
    // editable and lets a single roof cover the three rooms.
    const Cell corner{(size() - 8) / 2, (size() - 7) / 2};
    next = {};
    int cost = 0;
    auto wall = [&](float x, float z, bool alongX) {
        const Cell at{corner.x + x, corner.z + z};
        for (const auto& w : next.walls)
            if (w.at == at && w.alongX == alongX) return; // Rooms share this one.
        next.walls.push_back({at, alongX, Tool::Wall});
        cost += price(Tool::Wall);
    };
    struct {
        int x0, z0, x1, z1;
    } constexpr rooms[] = {{0, 0, 5, 3}, {5, 0, 8, 3}, {0, 3, 8, 7}}; // Bedroom, bathroom, living room
    for (const auto& room : rooms) {
        for (int x = room.x0; x < room.x1; ++x) {
            wall(x, room.z0, true);
            wall(x, room.z1, true);
        }
        for (int z = room.z0; z < room.z1; ++z) {
            wall(room.x1, z, false);
            wall(room.x0, z, false);
        }
        for (int x = room.x0; x < room.x1; ++x)
            for (int z = room.z0; z < room.z1; ++z)
                next.floors.push_back({corner.x + x, corner.z + z});
    }
    struct Fitting {
        Tool type;
        Cell at; // The middle of an opening or piece of furniture
        int rotation = 0;
    };
    std::vector<Fitting> fittings = {
        {Tool::Door, {3.5, 3}},     {Tool::Door, {6.5, 3}},    {Tool::Door, {4.5, 7}},
        {Tool::Window, {1.5, 0}},   {Tool::Window, {8, 1.5}},  {Tool::Window, {1.5, 7}},
        {Tool::Window, {8, 4.5}},   {Tool::Window, {0, 4.5}},  {Tool::Bed, {1, 1.5}},
        {Tool::Plant, {4.5, .5}},   {Tool::Shower, {7.5, .5}}, {Tool::Sofa, {.5, 5}, 1},
        {Tool::Fridge, {7.5, 3.5}}, {Tool::Desk, {2.5, 3.5}}};
    if (furnished)
        fittings.insert(fittings.end(), {{Tool::Toilet, {5.5, .5}},
                                         {Tool::Sink, {5.5, 2.5}, 2},
                                         {Tool::Dresser, {3, .5}},
                                         {Tool::Bed, {1, 2.5}},
                                         {Tool::Table, {6, 5.5}},
                                         {Tool::Chair, {5.5, 4.5}},
                                         {Tool::Bookcase, {.5, 3.5}},
                                         {Tool::Counter, {7.5, 4.5}, 3},
                                         {Tool::Lamp, {1.5, 6.5}},
                                         {Tool::Flowers, {.5, 7.5}},
                                         {Tool::Tree, {7.5, 7.5}}});
    for (const auto& item : fittings) {
        const Cell at{corner.x + item.at.x, corner.z + item.at.z};
        const Quote result = applyPlan(*this, {item.type, at, at, item.rotation}, next);
        if (!result.valid) return result;
        cost += result.cost;
    }
    if (funds < cost) return {false, cost, "Not enough household funds."};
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
        current().message = result.message;
        return false;
    }
    commit(std::move(next), result.cost);
    current().message = "Starter home built. -$" + std::to_string(result.cost);
    return true;
}

bool Game::restore(std::deque<Edit>& from, std::deque<Edit>& to) {
    if (from.empty()) return false;
    Edit& edit = from.back();
    if (funds + edit.cost < 0 || funds + edit.cost > balanceLimit(*this)) {
        current().message = "Insufficient funds or balance limit reached.";
        return false;
    }
    for (int i = 0; i < count(); ++i)
        if (!vacant(edit.previous, {member(i).x, member(i).z})) {
            current().message = "Move your resident first.";
            return false;
        }
    funds += edit.cost;
    to.push_back({std::move(house), -edit.cost});
    house = std::move(edit.previous);
    from.pop_back();
    reconcile(to.back().previous);
    current().message = &from == &past ? "Edit undone." : "Edit redone.";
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
    if (busy() && isFurniture(pending)) return interaction(pending, intent).activity;
    return "At home";
}
int Game::affinity(ResidentId first, ResidentId second) const {
    auto it = friends.find(std::minmax(first, second));
    return it == friends.end() ? 0 : it->second;
}
int Game::friendship(int i) const {
    return i >= 0 && i < count() ? affinity(focus, member(i).id) : 0;
}
std::string Game::queueLabel(const Resident& actor, int i) const {
    if (i < 0 || i >= actor.queued()) return {};
    const auto& cmd = actor.queue[i];
    if (cmd.partner)
        return std::string(cmd.joke ? "Joke with " : "Chat with ") + member(cmd.partner).person.name;
    if (cmd.intent != Offer::Standard) {
        auto* item = house.find(cmd.object);
        return item ? interaction(item->type, cmd.intent).title : "Unavailable";
    }
    const auto* object = house.find(cmd.object);
    return object ? label(object->type) : "Walk here";
}
bool Game::cancelQueued(ResidentId source, int i) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    if (i < 0 || i >= actor.queued()) return false;
    actor.queue.erase(actor.queue.begin() + i);
    actor.message = "Removed from queue.";
    return true;
}
bool Game::cancelCurrent(ResidentId source) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    if (actor.working()) {
        actor.action = {};
        actor.workLeft = 0;
        actor.message = "Left work early. No pay for this shift.";
        return true;
    }
    if (!actor.moving() && !actor.busy()) return false;
    actor.interrupt();
    updateDinner();
    actor.message = "Action cancelled.";
    return true;
}
bool Game::schedule(Resident& actor, Command cmd) {
    if (cmd.partner && cmd.partner == departing) return false;
    if (!cmd.partner) {
        auto* item = house.objectAt(cmd.at);
        if (item)
            cmd.object = item->id;
        else
            cmd.ground = true;
        if (cmd.intent != Offer::Standard && (!item || !interaction(item->type, cmd.intent).minutes))
            return false;
    }
    if (!size() || (!inside(cmd.at, size()) && !house.objectAt(cmd.at)) ||
        (cmd.partner && indexOf(cmd.partner) < 0) || cmd.partner == actor.id)
        return false;
    if (!actor.willQueue()) {
        if (navigate(actor, cmd)) return true;
        actor.message =
            cmd.object && reserved(actor, cmd.object) ? "Already in use." : "No reachable approach.";
        return false;
    }
    if (actor.queued() >= 6) {
        actor.message = "Action queue is full.";
        return false;
    }
    actor.queue.push_back(cmd);
    actor.message = "Queued " + queueLabel(actor, actor.queued() - 1) + ".";
    return true;
}
bool Game::enqueue(ResidentId source, Cell c, Offer intent) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    return schedule(actor, {c, {}, false, intent});
}
bool Game::enqueueSocial(ResidentId source, int i, bool joke) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    return i >= 0 && i < count() && schedule(actor, {{}, member(i).id, joke});
}
bool Game::socialize(ResidentId source, int i, bool joke) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    if (actor.working() || !size() || i < 0 || i >= count() || member(i).id == actor.id) return false;
    if (!navigate(actor, {{}, member(i).id, joke})) {
        actor.message = "They are busy or out of reach.";
        return false;
    }
    actor.queue.clear();
    return true;
}
bool Game::interact(ResidentId source, Cell c) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    if (actor.working()) {
        actor.message = "Your resident is at work.";
        return false;
    }
    if (!inside(c, size()) && !house.objectAt(c)) {
        actor.message = "Choose a spot on your lot.";
        return false;
    }
    if (navigate(actor, {c})) {
        actor.queue.clear();
        return true;
    }
    actor.message = "No path. Check the doorway and furniture.";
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
    served = {};
    table = {};
    object = {};
    action = {};
    intent = Offer::Standard;
    automatic = false;
    route.clear();
    segmentLeft = 0;
    pending = Tool::Count;
    target = {-1, -1};
    useLeft = 0;
    partner = {};
    joking = false;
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

// Both player orders and autonomous choices use the same routes and reservations.
// A failed search must leave the current action (and the other resident) intact.
bool Game::navigate(Resident& actor, Command cmd, bool fromAI) {
    const auto* item =
        cmd.object ? house.find(cmd.object) : (!cmd.partner && !cmd.ground ? house.objectAt(cmd.at) : nullptr);
    if (cmd.object && !item) return false;
    if (item) {
        if (!canServe(actor, *item, cmd.intent) || reserved(actor, item->id) ||
            !interaction(item->type, cmd.intent).minutes)
            return false;
        cmd.at = centerOf(*item);
    }
    if (cmd.ground && house.objectAt(cmd.at)) return false;
    if (cmd.partner) {
        if (cmd.partner == departing) return false;
        const auto& other = member(cmd.partner);
        if (other.working() || other.busy() || (other.moving() && (fromAI || !other.exploring()))) return false;
        for (int i = 0; i < count(); ++i)
            if (member(i).id != actor.id && member(i).partner == cmd.partner) return false;
        cmd.at = {other.x, other.z};
    }
    ++stats.searches;
    if (!findRoute(actor, cmd.at, item, indexOf(cmd.partner))) return false;
    releasePartner(actor.id);
    actor.action = {nextAction++};
    actor.object = item ? item->id : ObjectId{};
    actor.intent = cmd.intent;
    actor.automatic = fromAI;
    actor.partner = cmd.partner;
    actor.joking = cmd.joke;
    if (actor.partner) {
        auto& other = member(actor.partner);
        if (other.moving()) other.interrupt();
        actor.message = "Joining " + other.person.name + ".";
    } else if (item) {
        actor.pending = item->type;
        actor.target = item->at;
        actor.message = std::string("Going to ") + label(actor.pending) + ".";
    } else {
        actor.message = "Walking...";
    }
    if (!actor.moving()) arrive(actor);
    updateDinner();
    return true;
}

static std::array<int, 8> walkSteps(int width) {
    return {-width, 1, width, -1, -width - 1, -width + 1, width - 1, width + 1};
}
static Cell walkPoint(int index, int width) {
    return {(index % width + .5f) * .25f, (index / width + .5f) * .25f};
}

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
    auto point = [&](int index) -> Cell {
        return index == first ? origin : walkPoint(index, width);
    };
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

bool Game::chooseActivity(Resident& actor) {
    actor.decision = "Idle";
    actor.alternative.clear();
    actor.rejected.clear();
    // Comfortable residents occasionally look for company or a hobby between walks.
    const bool leisure = actor.mode == Autonomy::Intelligent && actor.randomUnit() < .35f;
    const float play = urgency(actor.fun, leisure ? 80.f : 70.f);
    const float company = urgency(actor.social, leisure ? 80.f : 70.f);
    if (!actor.cookingGoal && !play && !company &&
        std::min({actor.hunger, actor.energy, actor.hygiene, actor.bladder}) >= 70)
        return false;

    struct Choice {
        Command command;
        float score;
    };
    std::vector<Choice> choices;
    const Cell here{actor.x, actor.z};
    for (const auto& item : house.objects) {
        const Cell center = centerOf(item);
        const float distance = separation(here, center);
        if (reserved(actor, item.id)) {
            actor.rejected = std::string(label(item.type)) + " in use";
            continue;
        }
        if (item.type == Tool::Chair && actor.hunger < 70 && canServe(actor, item, Offer::Dine))
            choices.push_back(
                {{center, {}, false, Offer::Dine, item.id}, urgency(actor.hunger) * 160 / (1 + distance)});
        if (item.type == Tool::Counter && actor.cookingGoal && actor.hunger >= 35 &&
            canServe(actor, item, Offer::Cook))
            choices.push_back({{center, {}, false, actor.cookingXP ? Offer::Special : Offer::Cook, item.id},
                               30 / (1 + distance)});
        const float gain = benefit(actor, item.type, play, company);
        if (gain <= 0 || reserved(actor, item.id)) continue;
        const float score = gain / (1 + distance);
        choices.push_back({{center, {}, false, Offer::Standard, item.id}, score});
        if (item.type == Tool::Bed && actor.energy > 45)
            choices.push_back({{center, {}, false, Offer::Nap, item.id}, score * 1.2f});
    }
    if (actor.mode == Autonomy::Intelligent && (company || play)) {
        for (int i = 0; i < count(); ++i) {
            const auto& other = member(i);
            if (member(i).id == actor.id || other.mode != Autonomy::Intelligent || other.working() ||
                other.moving() || other.busy() || other.queued() ||
                std::min({other.hunger, other.energy, other.hygiene, other.bladder}) < 35)
                continue;
            const bool joke = play > company || (play && actor.randomUnit() < .5f);
            const float gain = company * 45 + (joke ? play * 30 : 0);
            const float affinity =
                (actor.hunger < 35 ? 0.f : 1.f) *
                ((actor.person.trait == 1 ? 1.5f : 1.f) + this->affinity(actor.id, member(i).id) * .0025f +
                 (!actor.memories.empty() && actor.memories.back().friendId == other.id &&
                          now() - actor.memories.back().when < 1440000000LL
                      ? .65f
                      : 0.f));
            if (!affinity) continue;
            choices.push_back(
                {{{}, member(i).id, joke}, gain * affinity / (1 + separation(here, {other.x, other.z}))});
        }
    }
    // Try the strongest offers first. Bound path searches even on a lot full of
    // unreachable furniture and keep equal scores in placement/household order.
    stats.candidates += choices.size();
    std::stable_sort(choices.begin(), choices.end(),
                     [](const auto& a, const auto& b) { return a.score > b.score; });
    auto explain = [&](const Choice& choice) {
        const auto& c = choice.command;
        auto* item = house.find(c.object);
        auto title = item ? std::string(interaction(item->type, c.intent).title)
                          : "Chat with " + member(c.partner).person.name;
        Cell dest = item ? centerOf(*item) : Cell{member(c.partner).x, member(c.partner).z};
        return title + "   score " + std::to_string(int(choice.score * 10) / 10.).substr(0, 4) + "   " +
               std::to_string(int(separation(here, dest))) + "m";
    };
    for (size_t i = 0; i < choices.size() && i < 8; ++i) {
        if (navigate(actor, choices[i].command, true)) {
            actor.decision = explain(choices[i]);
            if (i + 1 < choices.size()) actor.alternative = explain(choices[i + 1]);
            return true;
        }
        actor.rejected = explain(choices[i]) + " blocked";
        ++stats.retries;
    }
    return false;
}

bool Game::wander(Resident& actor) {
    // The lot bounds the resident's home range. Favor rooms, then try the yard
    // and nearby tiles so an inaccessible house doesn't strand anyone outside.
    const auto sample = [&](int count) {
        return std::uniform_int_distribution<int>(0, count - 1)(actor.random);
    };
    const bool indoors = actor.randomUnit() < (actor.person.trait == 2 ? .55f : .8f);
    for (int attempt = 0; attempt < 8; ++attempt) {
        Cell tile;
        if (indoors && attempt < 4 && !house.floors.empty()) {
            tile = house.floors[sample(int(house.floors.size()))];
        } else if (indoors && attempt < 4 && !house.regions.empty()) {
            const auto& r = house.regions[sample(int(house.regions.size()))];
            if (r.type != Tool::Room && r.type != Tool::Floor) continue;
            tile = {std::floor(r.at.x + actor.randomUnit() * r.width),
                    std::floor(r.at.z + actor.randomUnit() * r.depth)};
        } else if (attempt < 6) {
            tile = {sample(size()), sample(size())};
        } else {
            tile = neighbor(actor.cell(), sample(4));
        }
        const Cell center{tile.x + .5f, tile.z + .5f};
        if (!inside(tile, size()) || separation({actor.x, actor.z}, center) < (attempt < 6 ? 1.75f : .5f))
            continue;
        if (!house.objectAt(center) && navigate(actor, {center}, true)) return true;
    }
    return false;
}

void Game::releasePartner(ResidentId id) {
    for (int i = 0; i < count(); ++i)
        if (member(i).partner == id) {
            auto& r = member(i);
            r.interrupt();
            r.message = "Conversation interrupted.";
        }
}
void Game::arrive(Resident& actor) {
    if (actor.partner) {
        auto& other = member(actor.partner);
        if (other.working() || other.busy() || other.moving() || !canTalk(house, actor, other)) {
            actor.interrupt();
            actor.message = "Conversation interrupted.";
            return;
        }
        actor.yaw = float(std::atan2(other.x - actor.x, other.z - actor.z));
        other.yaw = float(std::atan2(actor.x - other.x, actor.z - other.z));
        actor.useLeft = actor.joking ? 8 : 15;
        actor.message = actor.actionName() + " with " + other.person.name + ".";
        return;
    }
    const auto* item = house.find(actor.object);
    if (!item) {
        actor.action = {};
        actor.message = "Arrived.";
        // Three seconds at normal speed, varied by +/-40% as in AniBehavior.
        actor.autonomyDelay = actor.automatic ? 9 * (.6f + .8f * actor.randomUnit()) : 15;
        actor.automatic = false;
        return;
    }
    const Cell span = footprint(actor.pending, item->rotation);
    actor.yaw = static_cast<float>(
        std::atan2(actor.target.x + span.x * 0.5 - actor.x, actor.target.z + span.z * 0.5 - actor.z));
    const auto definition = interaction(actor.pending, actor.intent);
    if (!beginMealAction(actor, *item)) {
        actor.interrupt();
        actor.message = "Meal unavailable.";
        return;
    }
    actor.useLeft = definition.minutes;
    actor.message = std::string(definition.activity) + "...";
}

void Game::finishUse(Resident& actor) {
    auto e = effect(actor, actor.pending, actor.intent);
    if (actor.intent == Offer::Cook || actor.intent == Offer::Special || actor.intent == Offer::Dine)
        completeMealAction(actor);
    else if (e.first) {
        actor.*e.first = std::min(100., actor.*e.first + e.gain);
        if (e.second) actor.*e.second = std::min(100., actor.*e.second + e.extra);
        actor.message = e.message;
    } else if (actor.pending == Tool::Dresser) {
        actor.person.outfitStyle = (actor.person.outfitStyle + 1) % 3;
        actor.message = "Changed clothes.";
    } else {
        if (actor.partner) {
            auto& other = member(actor.partner);
            int gain = (actor.joking ? 9 : 12) + (actor.person.trait == 1 ? 4 : 0);
            friends[std::minmax(actor.id, actor.partner)] =
                std::min(100, affinity(actor.id, actor.partner) + gain);
            for (auto* r : {&actor, &other}) {
                r->social = std::min(100., r->social + 45);
                if (actor.joking) r->fun = std::min(100., r->fun + 30);
            }
            actor.message = "Friendship with " + other.person.name + " is now " +
                            std::to_string(affinity(actor.id, actor.partner)) + ".";
            actor.partner = {};
            actor.joking = false;
        } else
            actor.message = "Arrived.";
    }
    actor.intent = Offer::Standard;
    actor.object = {};
    actor.action = {};
    actor.pending = Tool::Count;
    actor.target = {-1, -1};
    actor.automatic = false;
    actor.autonomyDelay = 20;
}

bool Game::hire(ResidentId source, int index) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    if (actor.working()) {
        actor.message = "Finish the shift before switching jobs.";
        return false;
    }
    if (!size() || index < 0 || index >= static_cast<int>(careers.size()) || actor.career == index)
        return false;
    actor.dailyShift = false;
    actor.career = index;
    actor.shifts = actor.level = 0;
    actor.message = std::string("Hired as a ") + careers[actor.career].name + "!";
    return true;
}

int Resident::hourlyPay() const {
    return career < 0 ? 0 : careers[career].hourly[level];
}

bool Game::work(ResidentId source) {
    if (indexOf(source) < 0 || source == guest || source == departing) return false;
    auto& actor = member(source);
    if (actor.career < 0) {
        actor.message = "Choose a career first.";
        return false;
    }
    if (actor.working() || (actor.lastShift == day)) {
        actor.message = actor.working() ? "Already at work." : "Next shift available tomorrow.";
        return false;
    }
    if (funds > balanceLimit(*this) - actor.hourlyPay() * careers[actor.career].hours) {
        actor.message = "Spend some household funds before the next shift.";
        return false;
    }
    actor.interrupt();
    actor.queue.clear();
    releasePartner(actor.id);
    actor.action = {nextAction++};
    updateDinner();
    actor.lastShift = day;
    actor.workLeft = careers[actor.career].hours * 60;
    actor.message = "At work. Speed up time to finish sooner.";
    return true;
}

void Game::finishShift(Resident& actor) {
    actor.action = {};
    const int pay = actor.hourlyPay() * careers[actor.career].hours;
    funds += pay;
    actor.earned += pay;
    ++actor.shifts;
    actor.message = "Shift complete! +$" + std::to_string(pay);
    if (actor.level < 2 && actor.shifts % 3 == 0) {
        ++actor.level;
        actor.message += " Promoted to $" + std::to_string(actor.hourlyPay()) + "/hr.";
    }
    actor.autonomyDelay = 15;
}

std::optional<Cell> Game::arrivalPoint() const {
    for (int z = size() - 1; z >= 0; --z)
        for (int x = 0; x < size(); ++x) {
            Cell tile{x, z}, point{x + .5, z + .5};
            if (!occupied(tile) && vacant(house, point)) return point;
        }
    return {};
}
bool Game::valid() const {
    const int n = size();
    if (!n || day < 1 || day > 10'000'000 || speed < 0 || speed > 3 || !(minute >= 0 && minute < 1440) ||
        count() < 0 || count() > 5 || (count() && selected() < 0))
        return false;
    if (funds < 0 || funds > balanceLimit(*this)) return false;

    // Reject duplicate or overlapping data before publishing any part of a loaded game.
    const auto integral = [](Cell p) { return p.x == std::floor(p.x) && p.z == std::floor(p.z); };
    const auto boundary = [n](Cell p) {
        return p.x >= -.001f && p.x <= n + .001f && p.z >= -.001f && p.z <= n + .001f;
    };
    if (house.regions.size() > 4096 || house.objects.size() > 4096 || house.walls.size() > 8192) return false;
    for (const auto& region : house.regions) {
        if (!(region.width > 0 && region.depth > 0) || !boundary(region.at) ||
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
    for (const Object& obj : house.objects)
        if (!isFurniture(obj.type) || !validRotation(obj.rotation) || !fits(house, obj, n)) return false;
    for (const Wall& w : house.walls)
        if ((!wallLine(w.type) && w.type != Tool::Door && w.type != Tool::Window) || w.finish < 0 ||
            w.finish > 3 || !boundary(w.at) || !std::isfinite(w.angle) || !(w.length > 0) ||
            !boundary(wallEnd(w)))
            return false;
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
            if (affinity(r.id, member(j).id) < 0 || affinity(r.id, member(j).id) > 100) return false;
        for (const auto& cmd : r.queue)
            if (cmd.partner.value < -1 || (cmd.partner && indexOf(cmd.partner) < 0) || cmd.partner == r.id ||
                (!inside(cmd.at, n) && !house.objectAt(cmd.at)))
                return false;
        // Someone partway along a stretch is on a line that was clear when it was planned. Rounding
        // can put them just inside a corner that the line touches, so only check what lies ahead.
        bool underway = r.segmentLeft > 0;
        Cell previous{r.x, r.z};
        if (!underway && !vacant(house, previous)) return false;
        for (const Cell& step : r.route) {
            const Cell point{step.x + .5f, step.z + .5f};
            if (!inside(point, n) || !vacant(house, point) || (!underway && !clearWalk(house, previous, point)))
                return false;
            previous = point;
            underway = false;
        }
        if (bool(r.action.value) != (r.busy() || r.moving() || r.working()) || r.action.value >= nextAction)
            return false;
        for (int j = 0; j < i; ++j)
            if ((r.action.value && r.action == member(j).action) ||
                (r.partner && r.partner == member(j).partner))
                return false;
        if (r.partner && listening(r)) return false;
        if (r.partner.value < -1 || (r.partner && indexOf(r.partner) < 0) || r.partner == r.id) return false;
        if (r.partner) {
            if ((!r.moving() && !r.busy()) || r.pending != Tool::Count || r.useLeft > (r.joking ? 8 : 15))
                return false;
        } else if (r.pending == Tool::Count && r.busy())
            return false;
        if (r.pending == Tool::Count) {
            if (r.object || r.intent != Offer::Standard || r.target != Cell{-1, -1}) return false;
            continue;
        }
        if (!isFurniture(r.pending) || (!r.moving() && !r.busy()) ||
            r.useLeft > interaction(r.pending, r.intent).minutes)
            return false;
        const Object* item = house.atAnchor(r.target);
        if (!item || item->id != r.object || item->at != r.target || item->type != r.pending ||
            !inReach(house, previous, *item))
            return false;
        for (int j = 0; j < i; ++j)
            if (r.target == member(j).target) return false;
    }
    return true;
}

} // namespace toon
