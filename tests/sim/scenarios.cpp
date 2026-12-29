#include "game.hpp"
#include "sim/neighborhood.hpp"
#include "../plans.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace toon;
namespace {
#define REQUIRE(...)                                                                                           \
    do {                                                                                                       \
        if (!(__VA_ARGS__))                                                                                    \
            throw std::runtime_error("scenario " + std::to_string(__LINE__) + ": " #__VA_ARGS__);              \
    } while (false)
struct TempSave {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("daybloom-scenario-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
         ".sav");
    ~TempSave() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        auto backup = path;
        backup += ".bak";
        std::filesystem::remove(backup, ec);
    }
};

Game pairHome() {
    Game g;
    REQUIRE(g.addResident({"Mika"}) && g.buy(0, 0) && g.select(0));
    for (int i = 0; i < 2; ++i) {
        g.member(i).setAutonomy(Autonomy::Off);
        g.member(i).social = 90;
    }
    return g;
}

void identity() {
    Game g;
    REQUIRE(g.addResident({"Lee"}) && g.addResident({"Kai"}));
    auto removed = g.member(1).id;
    auto kai = g.member(2).id;
    REQUIRE(g.removeResident(1) && g.addResident({"Rin"}));
    REQUIRE(g.indexOf(removed) < 0 && g.indexOf(kai) == 1);
    auto* pointer = &g.member(kai);
    REQUIRE(g.select(0) && &g.member(kai) == pointer && g.buy(0, 0));
    REQUIRE(!g.hire(removed, 1) && g.hire(kai, 1) && g.work(kai));
    REQUIRE(!g.current().working() && g.member(kai).working());
    TempSave save;
    REQUIRE(g.save(save.path) && g.load(save.path));
    REQUIRE(g.member(kai).working() && g.member(kai).person.name == "Kai" && g.indexOf(removed) < 0);
}
void week(bool reload, bool extraSwitches) {
    constexpr SimTime min = 1000000, day = 1440 * min;
    TempSave save;
    Neighborhood town;
    auto& g = town.active;
    Game other;
    REQUIRE(g.buy(0, 0) && other.buy(0, 1));
    REQUIRE(other.build(place(Tool::Counter, {7, 14})));
    g.current().setAutonomy(Autonomy::Off);
    other.current().setAutonomy(Autonomy::Off);
    g.funds = other.funds = 1000;
    auto traveler = g.selectedId();
    REQUIRE(town.connect(other));
    auto checkpoint = [&] {
        if (reload) REQUIRE(town.save(save.path) && town.load(save.path));
    };
    REQUIRE(g.build(place(Tool::Plant, {2, 2})) && g.funds == 955);
    REQUIRE(town.switchHome() && g.funds == 1000 && town.switchHome());
    town.advanceTo(day + 1380 * min);
    REQUIRE(g.hire(2) && g.work() && !g.work());
    town.advanceTo(2 * day + 60 * min);
    checkpoint();
    REQUIRE(town.switchHome());
    town.advanceTo(2 * day + 420 * min);
    REQUIRE(town.away().stats.searches == 0);
    REQUIRE(town.switchHome() && g.funds == 1315);
    town.advanceTo(3 * day + 480 * min);
    REQUIRE(town.visit() && !town.switchHome());
    town.advanceTo(g.now() + 5 * min);
    checkpoint();
    town.advanceTo(g.now() + 10 * min);
    REQUIRE(g.visiting() && g.guestId() == traveler && g.count() == 2 && g.controllable() == 1 && !g.select(1));
    REQUIRE(town.away().count() == 0 && g.funds == 1000);
    REQUIRE(g.enqueue(g.selectedId(), at(7, 14), Offer::Cook));
    town.advanceTo(g.now() + 30 * min);
    REQUIRE(g.funds == 980 && g.meal.servings == 2);
    REQUIRE(g.socialize(1));
    town.advanceTo(g.now() + 60 * min);
    REQUIRE(g.friendship(1) == 12);
    town.advanceTo(4 * day + 480 * min);
    checkpoint();
    REQUIRE(town.visit());
    town.advanceTo(g.now() + 15 * min);
    REQUIRE(g.selectedId() == traveler && g.house.objectAt(at(2, 2)) && g.count() == 1);
    REQUIRE(town.switchHome() && g.hire(0) && g.work());
    if (extraSwitches) REQUIRE(town.switchHome());
    town.advanceTo(g.now() + 240 * min);
    if (extraSwitches) REQUIRE(town.switchHome());
    REQUIRE(g.funds == 1108);
    town.advanceTo(5 * day + 480 * min);
    REQUIRE(town.switchHome() && town.switchHome());
    checkpoint();
    town.advanceTo(6 * day + 480 * min - 1);
    checkpoint();
    town.advanceTo(g.now() + 1);
    checkpoint();
    REQUIRE(g.funds == 1008 && town.away().funds == 1215);
    for (auto id : {HouseholdId::First, HouseholdId::Second}) {
        REQUIRE(town.account(id).lastBill == 1 && town.account(id).shiftsPaid == 1);
    }
    if (reload) {
        REQUIRE(town.save(save.path));
        std::ofstream(save.path) << "DAYBLOOM_TOWN 1\n0 0 ";
        REQUIRE(!town.load(save.path) && g.funds == 1008);
        REQUIRE(town.recover(save.path) && g.funds == 1008);
        town.advanceTo(g.now() + day);
        REQUIRE(g.funds == 1008 && town.away().funds == 1215);
    }
}
void attendance() {
    Neighborhood town;
    auto& g = town.active;
    REQUIRE(g.buy(0, 0) && g.hire(0) && !g.current().dailyShift);
    g.current().dailyShift = true;
    REQUIRE(town.createNeighbor() && town.switchHome());
    town.advanceTo(540000000);
    REQUIRE(town.away().current().working());
    TempSave save;
    REQUIRE(town.save(save.path) && town.load(save.path));
    town.advanceTo(780000000);
    REQUIRE(town.away().current().earned == 128);
    REQUIRE(town.switchHome() && g.current().dailyShift);
    town.advanceTo(2220000000LL);
    REQUIRE(g.current().earned == 256 && town.account(HouseholdId::First).shiftsPaid == 2);
    REQUIRE(g.hire(2) && !g.current().dailyShift);
}
void visitors() {
    Neighborhood town;
    auto& g = town.active;
    REQUIRE(g.buy(0, 0));
    Game other;
    REQUIRE(other.addResident({"A"}) && other.addResident({"B"}) && other.addResident({"C"}) &&
            other.buy(0, 1));
    REQUIRE(town.connect(other) && town.visit());
    town.advanceTo(g.now() + 15000000);
    REQUIRE(g.count() == 5 && g.controllable() == 4 && !g.select(4));
    TempSave save;
    REQUIRE(town.save(save.path) && town.load(save.path));
    REQUIRE(g.count() == 5 && town.visit());
    town.advanceTo(g.now() + 15000000);
    REQUIRE(g.count() == 1 && town.away().count() == 4);
}
void preferences() {
    Game g;
    REQUIRE(g.addResident({"Lee"}) && g.addResident({"Kai"}) && g.buy(0, 0) && g.select(0));
    g.current().social = 5;
    auto control = g;
    g.current().memories.push_back({{1}, g.member(2).id, g.now()});
    g.tick(.1);
    control.tick(.1);
    REQUIRE(g.current().decision.find("Kai") != std::string::npos);
    REQUIRE(control.current().decision.find("Lee") != std::string::npos);
    Game chef;
    REQUIRE(chef.buy(0, 0) && chef.build(place(Tool::Counter, {5, 10})) &&
            chef.build(place(Tool::Fridge, {7, 10})));
    chef.current().cookingGoal = true;
    auto hungry = chef;
    hungry.current().hunger = 5;
    hungry.tick(.1);
    REQUIRE(hungry.current().offer() == Offer::Standard);
    chef.tick(.1);
    REQUIRE(chef.current().offer() == Offer::Cook);
}
void dinnerForTwo() {
    Game g = pairHome();
    REQUIRE(g.build(place(Tool::Counter, {5, 10})) && g.build(place(Tool::Chair, {6, 9})) &&
            g.build(place(Tool::Chair, {7, 9})));
    REQUIRE(g.build(place(Tool::Table, {6, 8})));
    int before = g.funds;
    REQUIRE(g.enqueue(g.selectedId(), at(5, 10), Offer::Cook) && g.funds == before - 20);
    g.tick(8);
    TempSave save;
    REQUIRE(g.save(save.path) && g.load(save.path));
    g.advanceTo(g.now() + 1000000);
    REQUIRE(g.current().cookingXP == 1 && g.meal.servings == 2 && g.funds == before - 20);
    REQUIRE(g.enqueue(g.member(0).id, at(6, 9), Offer::Dine));
    REQUIRE(g.enqueue(g.member(1).id, at(7, 9), Offer::Dine));
    g.tick(.1); // Both step up to their chairs.
    REQUIRE(!g.meal.servings && g.atDinner(g.selectedId()));
    g.tick(1);
    REQUIRE(g.save(save.path) && g.load(save.path));
    auto interrupted = g;
    REQUIRE(interrupted.hire(1) && interrupted.work());
    interrupted.tick(6);
    REQUIRE(interrupted.friendship(1) == 0 && interrupted.current().memories.empty() &&
            !interrupted.member(1).busy() && interrupted.member(1).hunger > 99);
    g.tick(6);
    REQUIRE(g.friendship(1) == 12 && g.member(1).memories.size() == 1 && g.current().happyUntil > g.now());
    REQUIRE(g.save(save.path) && g.load(save.path));
    g.tick(41);
    REQUIRE(g.current().happyUntil < g.now() && g.current().memories.size() == 1 && g.friendship(1) == 12);
    REQUIRE(g.enqueue(g.selectedId(), at(5, 10), Offer::Special) && g.cancelCurrent());
    REQUIRE(!g.meal.servings && g.current().cookingXP == 1);
}
void morning() {
    Game g;
    REQUIRE(g.addResident({"A"}) && g.addResident({"B"}) && g.addResident({"C"}));
    REQUIRE(g.buy(0, 2) && g.starter(true));
    for (int i = 0; i < 4; ++i)
        g.member(i).setAutonomy(Autonomy::Off);
    auto spot = [&](Tool type) {
        for (auto& item : g.house.objects)
            if (item.type == type) return centerOf(item);
        throw std::runtime_error("Missing object");
    };
    auto first = g.member(0).id, second = g.member(1).id, sleeper = g.member(2).id, worker = g.member(3).id;
    REQUIRE(g.hire(worker, 0) && g.work(worker));
    REQUIRE(g.interact(sleeper, spot(Tool::Bed)) && g.enqueue(sleeper, at(0, 0)));
    REQUIRE(g.interact(first, spot(Tool::Shower)) && !g.interact(second, spot(Tool::Shower)));
    REQUIRE(g.cancelCurrent(first) && g.interact(second, spot(Tool::Shower)));
    auto wall = g.house.walls.front();
    REQUIRE(g.build(edge(Tool::WallPaint, wall.at, wall.alongX ? 0 : 3, 1)));
    REQUIRE(g.undo() && g.redo());
    for (int i = 0; i < 50 && g.member(second).moving(); ++i)
        g.tick(.25);
    REQUIRE(g.member(second).busy() && g.member(sleeper).queued() == 1);
    g.tick(1);
    TempSave temp;
    REQUIRE(g.save(temp.path) && g.load(temp.path));
    g.speed = 3;
    g.tick(g.member(second).actionLeft() / 60);
    REQUIRE(g.member(second).hygiene == 100 && g.member(sleeper).busy());
    g.tick(4);
    REQUIRE(g.member(worker).earned == 128);
}
void edits() {
    Game g;
    REQUIRE(g.buy(0, 0) && g.build(place(Tool::Bed, {4, 10})) && g.build(place(Tool::Fridge, {8, 10})));
    g.current().setAutonomy(Autonomy::Off);
    REQUIRE(g.interact(at(5, 10)) && g.enqueue(at(8, 10)));
    auto id = g.current().actionId();
    auto preview = g.preview(place(Tool::Plant, {2, 2}));
    REQUIRE(g.build(wall(Tool::Wall, {0, 0}, {1, 0})));
    int funds = g.funds;
    REQUIRE(!g.apply(preview) && g.funds == funds);
    REQUIRE(g.build(edge(Tool::WallPaint, {0, 0}, 0, 1)));
    REQUIRE(g.current().actionId() == id && g.current().busy() && g.current().queued() == 1);
    REQUIRE(g.undo() && g.redo() && g.current().actionId() == id);
    REQUIRE(g.moveItem(at(8, 10), place(Tool::Fridge, {9, 10}), true).valid && g.current().queued() == 1);
    REQUIRE(g.build({Tool::Sell, at(9, 10)}) && !g.current().queued() && g.current().busy());
    REQUIRE(g.moveItem(at(4, 10), place(Tool::Bed, {3, 10}), true).valid && !g.current().busy());
    REQUIRE(g.interact(at(3, 10)) && g.current().moving());
    auto bed = g.current().objectId();
    REQUIRE(g.moveItem(at(3, 10), place(Tool::Bed, {1, 10}), true).valid && g.current().objectId() == bed);
    g.tick(3);
    REQUIRE(g.current().busy() && g.activeObject()->id == bed);
}
void reservations() {
    auto g = pairHome();
    auto first = g.member(0).id, second = g.member(1).id;
    REQUIRE(g.build(place(Tool::Shower, {3, 10})));
    REQUIRE(g.interact(first, at(3, 10)) && g.member(0).moving());
    REQUIRE(!g.interact(second, at(3, 10)) && g.cancelCurrent(first));
    REQUIRE(g.interact(second, at(3, 10)));
    auto id = g.member(1).actionId();
    g.tick(3);
    REQUIRE(g.member(1).busy());
    TempSave temp;
    REQUIRE(g.save(temp.path) && g.load(temp.path) && g.member(1).actionId() == id);
    g.tick(g.member(1).actionLeft() / 3);
    REQUIRE(g.member(1).hygiene == 100 && g.member(0).hygiene < 90);
    REQUIRE(g.events.size() == 1 && g.events.front().action == id && !g.member(1).objectId());
    Game nap;
    REQUIRE(nap.buy(0, 0) && nap.build(place(Tool::Bed, {4, 10})));
    nap.current().energy = 50;
    REQUIRE(nap.enqueue(nap.selectedId(), at(5, 10), Offer::Nap));
    REQUIRE(nap.current().busy() && nap.current().actionLeft() == 30);
    nap.tick(10);
    REQUIRE(nap.current().energy > 80 && nap.current().energy < 86);
}
void timeline() {
    auto base = pairHome();
    REQUIRE(base.socialize(1));
    REQUIRE(base.hire(base.member(0).id, 2));
    for (int speed = 1; speed <= 3; ++speed) {
        auto g = base;
        g.speed = speed;
        const int rate = speed == 1 ? 3 : speed == 2 ? 12 : 60;
        int events = 0;
        for (int dt : {1, 7, 3, 4, 6, 33, 70, 150, 300, 500, 366}) {
            g.tick(double(dt) / rate);
            events += int(g.events.size());
            if (g.minute == 495) REQUIRE(g.work(g.member(0).id));
        }
        REQUIRE(g.day == 2 && g.minute == 480 && events == 2 && g.current().earned == 360 &&
                g.friendship(1) == 12);
    }
    auto cancel = base;
    cancel.advanceTo(cancel.now() + 14999999);
    REQUIRE(cancel.cancelCurrent() && cancel.friendship(1) == 0);
    base.advanceTo(base.now() + 15000000);
    REQUIRE(!base.cancelCurrent() && base.friendship(1) == 12);
}
void conversation() {
    auto a = pairHome();
    a.speed = 3;
    REQUIRE(a.socialize(1));
    auto b = a;
    for (int i = 0; i < 2; ++i)
        a.tick(.125);
    for (int i = 0; i < 4; ++i)
        b.tick(.0625);
    REQUIRE(a.friendship(1) == 12 && b.friendship(1) == 12);
    REQUIRE(a.member(1).social == 100 && b.member(1).social == 100);
    REQUIRE(a.events.size() == 1 && a.events[0].kind == Outcome::Friendship);
    auto r = pairHome();
    REQUIRE(r.socialize(r.member(1).id, 0));
    r.tick(2.5);
    TempSave save;
    REQUIRE(r.save(save.path) && r.load(save.path));
    r.tick(2.5);
    REQUIRE(r.member(0).social == 100 && r.member(1).social == 100);
    auto worker = pairHome();
    auto id = worker.member(1).id;
    REQUIRE(worker.hire(id, 2) && worker.work(id));
    worker.advanceTo(worker.now() + 3LL * 1440 * 1000000);
    REQUIRE(worker.day == 4 && worker.events.size() == 1 && worker.events[0].actor == id &&
            worker.member(id).earned == 360);
    std::cout << "08:15 partner social: " << a.member(1).social << " / " << b.member(1).social << '\n';
}

enum class Order { Walk, Eat, Shift, Check };
struct Step {
    int minute, actor;
    Order order;
    Cell point{};
};
Game replay(Game g, int focus) {
    const Step script[] = {{0, 0, Order::Walk, at(5, 10)},
                           {1, 1, Order::Shift},
                           {3, 0, Order::Eat, at(5, 9)},
                           {30, 0, Order::Check},
                           {250, 1, Order::Check}};
    int last = 0;
    for (auto s : script) {
        REQUIRE(g.select(focus));
        g.tick((s.minute - last) / 3.);
        last = s.minute;
        REQUIRE(g.select(s.actor));
        if (s.order == Order::Shift)
            REQUIRE(g.hire(0) && g.work());
        else if (s.order == Order::Check) {
            const auto& r = g.member(s.actor);
            if (s.actor ? r.earned != 128 : r.hunger < 98)
                throw std::runtime_error("minute " + std::to_string(last) + " actor " +
                                         std::to_string(s.actor) + (s.actor ? " earnings" : " hunger"));
        } else
            REQUIRE(g.interact(s.point));
    }
    return g;
}

void fixtures() {
    TempSave save;
    for (int v = 1; v <= 8; ++v) {
        Game g;
        REQUIRE(g.load(std::filesystem::path(SAVE_FIXTURES) / ("v" + std::to_string(v) + ".sav")));
        REQUIRE(g.member(0).moving() && g.save(save.path));
        Game next;
        REQUIRE(next.load(save.path));
        next.tick(1);
        REQUIRE(next.member(0).activity() == Tool::Fridge);
        next.tick(7);
        REQUIRE(next.member(0).hunger > 99);
        std::ofstream(save.path) << "DAYBLOOM " << v << "\n";
        REQUIRE(!next.load(save.path) && next.funds == 8000);
    }
    // A home saved by the old tile-based editor, with three actions and a walk in progress. One of its
    // two trees overlaps other furniture in world coordinates.
    Game tiles;
    REQUIRE(tiles.load(std::filesystem::path(SAVE_FIXTURES) / "tiles.sav") && tiles.count() == 4);
    int busy = 0, walking = 0, queued = 0;
    for (int i = 0; i < 4; ++i) {
        busy += tiles.member(i).busy();
        walking += tiles.member(i).moving();
        queued += tiles.member(i).queued();
    }
    REQUIRE(busy == 3 && walking == 1 && queued == 7);
    REQUIRE(tiles.house.objects.size() == 23 && tiles.funds == 90685 + price(Tool::Tree));
    REQUIRE(tiles.save(save.path) && tiles.load(save.path) && tiles.house.objects.size() == 23);
    tiles.speed = 3;
    tiles.tick(5);
    REQUIRE(tiles.save(save.path) && tiles.load(save.path));
    std::ofstream(save.path) << std::string(4194305, 'x');
    auto current = pairHome();
    REQUIRE(!current.load(save.path) && current.count() == 2);
}

void benchmark() {
    for (int scene = 0; scene < 3; ++scene) {
        Game base;
        REQUIRE(base.addResident({"A"}) && base.addResident({"B"}) && base.addResident({"C"}));
        REQUIRE(base.buy(0, 2));
        if (scene == 1) {
            REQUIRE(base.build(area(Tool::Room, {3, 3}, {6, 6})));
            REQUIRE(base.build(place(Tool::Fridge, {4, 4})));
        } else
            REQUIRE(base.starter(true));
        base.speed = 3;
        for (int i = 0; i < 4; ++i) {
            base.member(i).hunger = 5;
            if (scene == 2) base.member(i).setAutonomy(Autonomy::Off);
        }
        std::vector<double> days, frames;
        for (int run = 0; run < 6; ++run) {
            auto g = base;
            using Clock = std::chrono::steady_clock;
            auto start = Clock::now();
            for (int i = 0; i < 480; ++i) {
                auto before = Clock::now();
                g.tick(.05);
                if (run)
                    frames.push_back(std::chrono::duration<double, std::micro>(Clock::now() - before).count());
            }
            if (run) days.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
            if (run == 5) {
                std::sort(days.begin(), days.end());
                std::sort(frames.begin(), frames.end());
                std::cout << "scene " << scene << " median ms/day " << days[2] << " p95 us "
                          << frames[frames.size() * 95 / 100] << " searches " << g.stats.searches
                          << " candidates " << g.stats.candidates << " retries " << g.stats.retries << '\n';
            }
        }
    }
}
} // namespace

void simulationScenarios(bool measure) {
    fixtures();
    identity();
    week(false, false);
    week(true, false);
    week(true, true);
    attendance();
    visitors();
    preferences();
    dinnerForTwo();
    morning();
    edits();
    reservations();
    timeline();
    conversation();
    auto start = pairHome();
    REQUIRE(start.build(place(Tool::Fridge, {5, 9})));
    auto a = replay(start, 0), b = replay(start, 1);
    REQUIRE(a.funds == b.funds && a.member(0).hunger == b.member(0).hunger);
    if (measure) benchmark();
}
