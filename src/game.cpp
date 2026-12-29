#include "sim/rules.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cmath>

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

} // namespace detail
using namespace detail;

const Object* House::find(ObjectId id) const {
    if (id)
        for (auto& item : objects)
            if (item.id == id) return &item;
    return nullptr;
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
int Game::size() const {
    return validLot(world, lot) ? worlds[world].lots[lot].size : 0;
}

Result Game::buy(int worldIndex, int lotIndex) {
    if (world != -1 || !validLot(worldIndex, lotIndex)) return {false, "Select an available lot."};
    for (int i = 0; i < count(); ++i)
        if (!validPerson(member(i).person)) return {false, "Check your resident's name and appearance."};
    const Lot& site = worlds[worldIndex].lots[lotIndex];
    if (funds < site.price) return {false, "Not enough money for this lot."};
    world = worldIndex;
    lot = lotIndex;
    funds -= site.price;
    for (int i = 0; i < count(); ++i) {
        constexpr int positions[] = {0, 1, -1, 2};
        member(i).x = site.size / 2 + .5 + positions[i];
        member(i).z = site.size - 1.5;
        member(i).random = residentRandom(world, lot, i);
    }
    return {true, std::string("Welcome to ") + site.name + "!"};
}

int Game::affinity(ResidentId first, ResidentId second) const {
    auto it = friends.find(std::minmax(first, second));
    return it == friends.end() ? 0 : it->second;
}
int Game::friendship(int i) const {
    return i >= 0 && i < count() ? affinity(focus, member(i).id) : 0;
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
