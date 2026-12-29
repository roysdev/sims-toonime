#include "game.hpp"
#include "plans.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <set>
#include <stdexcept>

using namespace toon;

namespace {

// Keep the checks active even in a Release build.
#define CHECK(...)                                                                                             \
    do {                                                                                                       \
        if (!(__VA_ARGS__))                                                                                    \
            throw std::runtime_error("line " + std::to_string(__LINE__) + " failed: " #__VA_ARGS__);           \
    } while (false)

struct TestSave {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("daybloom-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
         ".sav");
    ~TestSave() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
};

// Fixtures that deliberately leave a resident at a specific location for hours.
void manualControl(Game& game) {
    for (int i = 0; i < game.count(); ++i)
        game.member(i).setAutonomy(Autonomy::Off);
}

void lots() {
    for (int w = 0; w < 3; ++w) {
        for (int l = 0; l < 3; ++l) {
            Game g;
            CHECK(g.funds == 20000 && g.size() == 0);
            CHECK(!g.buy(w, 3) && !g.buy(-1, l) && g.funds == 20000);
            CHECK(g.buy(w, l));
            CHECK(g.size() == worlds[w].lots[l].size);
            CHECK(g.funds == 20000 - worlds[w].lots[l].price);
            CHECK(!g.buy(w, l) && g.funds == 20000 - worlds[w].lots[l].price);
        }
    }
    Game g;
    g.current().person.name = " ";
    CHECK(!g.buy(0, 0));
    g.current().person.name = "Lee";
    g.funds = 1;
    CHECK(!g.buy(0, 0) && g.world == -1 && g.funds == 1);
}

void construction() {
    Game g;
    CHECK(g.buy(0, 0));
    const int starting = g.funds;
    const Plan room = area(Tool::Room, {4, 4}, {1, 2});
    auto q = g.quote(room);
    CHECK(q.valid && q.cost == 14 * 60 && g.house.walls.empty());
    CHECK(g.build(room) && g.funds == starting - q.cost);
    CHECK(g.house.walls.size() == 4 && g.house.regions.size() == 1);
    CHECK(!g.build(room));
    CHECK(!g.build(area(Tool::Room, {4, 4}, {4, 12})));
    CHECK(g.funds == starting - q.cost);

    const Plan other = area(Tool::Room, {5, 2}, {6, 4});
    CHECK(g.quote(other).cost == 7 * 60); // The party wall already exists.
    CHECK(g.build(other) && g.house.walls.size() == 7);
    CHECK(g.build(edge(Tool::Door, {5, 3}, 3)));
    CHECK(g.house.wallAt({4, 3}, 1)->type == Tool::Door);
    CHECK(!g.build(edge(Tool::Window, {8, 8}, 1)));
    CHECK(g.build(edge(Tool::Window, {2, 2}, 0)));
    CHECK(g.house.wallAt({2, 1}, 2)->type == Tool::Window);
    CHECK(g.build(edge(Tool::Sell, {2, 1}, 2)));
    CHECK(g.house.wallAt({2, 2}, 0)->type == Tool::Wall); // Closes the opening first.
    CHECK(g.undo() && g.house.wallAt({2, 1}, 2)->type == Tool::Window);
    CHECK(g.build(area(Tool::Floor, {10, 11}, {11, 11})));
    CHECK(!g.canRedo());

    const Plan divider = wall(Tool::Wall, {8, 4}, {9, 0}, 1);
    const auto line = planWalls(divider);
    CHECK(line.size() == 1 && line.front() == Wall{{9, 0}, false, Tool::Wall, 0, 5});
    CHECK(g.build(divider));
    CHECK(!g.build(place(Tool::Bed, {8, 1}))); // Would cross that wall.
    CHECK(!g.build(place(Tool::Bed, {11, 1})));
    CHECK(!g.build(place(Tool::Desk, {int(g.current().x), int(g.current().z)})));
    CHECK(g.build(place(Tool::Bed, {11, 1}, 1)));
    CHECK(g.house.objectAt(at(11, 2))->type == Tool::Bed);
    CHECK(!g.build(place(Tool::Sofa, {10, 2})));
    CHECK(!g.build(wall(Tool::Wall, {11, 2}, {11, 2})));
    const int beforeSale = g.funds;
    CHECK(g.build({Tool::Sell, at(11, 2)}));
    CHECK(g.funds == beforeSale + price(Tool::Bed) * 4 / 5);
    CHECK(g.undo() && g.funds == beforeSale && g.house.objectAt(at(11, 1)));
    CHECK(g.redo() && !g.house.objectAt(at(11, 1)));
}

void objectTable() {
    std::set<std::string> keys{"idle"};
    for (int i = 0; i < int(Tool::Count); ++i) {
        const auto& info = objectInfo(Tool(i));
        CHECK(info.type == Tool(i) && *info.name);
        CHECK(isFurniture(info.type) == bool(*info.key));
        if (*info.key) CHECK(keys.insert(info.key).second && info.price > 0 && *info.uses[0].result);
    }
    CHECK(!isFurniture(Tool::Count) && !isFurniture(Tool(-1)) && !isFurniture(Tool(99)));
    // The second menu choice depends on the item and on what the resident has learned.
    Game g;
    manualControl(g);
    CHECK(g.buy(0, 0) && g.build(place(Tool::Counter, {5, 10})) && g.build(place(Tool::Chair, {7, 10})));
    CHECK(extraUse(g.current(), Tool::Bed)->offer == Offer::Nap && !extraUse(g.current(), Tool::Sofa));
    CHECK(extraUse(g.current(), Tool::Counter)->offer == Offer::Cook);
    const auto dinner = g.enqueue(g.selectedId(), at(7, 10), Offer::Dine);
    CHECK(!dinner && dinner.message == interaction(Tool::Chair, Offer::Dine).needs);
    g.funds = 19;
    const auto stew = g.enqueue(g.selectedId(), at(5, 10), Offer::Cook);
    CHECK(!stew && stew.message == interaction(Tool::Counter, Offer::Cook).needs);
    g.current().cookingXP = 1;
    CHECK(extraUse(g.current(), Tool::Counter)->offer == Offer::Special);
}

void orderResults() {
    Game g;
    CHECK(g.addResident({"Mika"}) && g.buy(0, 0) && g.build(place(Tool::Fridge, {3, 10})));
    manualControl(g);
    // A refused order explains itself without disturbing anyone.
    const auto status = g.member(0).message;
    const auto refused = g.enqueue(g.member(1).id, {-9, -9});
    CHECK(!refused && refused.message == "Choose a spot on your lot.");
    CHECK(g.member(0).message == status && !g.member(1).busy() && !g.member(1).moving());
    CHECK(!g.cancelQueued(g.member(1).id, 0) && !g.cancelCurrent(ResidentId{99}));
    // The answer belongs to whoever got the order, not to the selected resident.
    const auto sent = g.enqueue(g.member(1).id, at(3, 10));
    CHECK(sent && sent.message == g.member(1).message && g.member(0).message == status);
}

void historyAndMoney() {
    Game g;
    manualControl(g);
    CHECK(g.buy(0, 0));
    const Plan room = area(Tool::Room, {0, 0}, {2, 2});
    const int cost = g.quote(room).cost;
    g.funds = cost - 1;
    CHECK(!g.quote(room).valid && g.quote(room).cost == cost);
    CHECK(!g.build(room) && !g.canUndo() && g.house.walls.empty() && g.funds == cost - 1);
    g.funds = cost;
    CHECK(g.build(room) && g.funds == 0);
    CHECK(g.undo() && g.funds == cost);
    --g.funds;
    CHECK(!g.redo() && g.canRedo() && g.house.walls.empty());
    CHECK(g.hire(0) && g.work());
    g.speed = 3;
    g.tick(careers[0].hours);
    const int balance = g.funds;
    CHECK(g.redo() && g.funds == balance - cost);
    CHECK(g.undo() && g.funds == balance);

    CHECK(g.build(place(Tool::Desk, {3, 3})));
    CHECK(g.undo() && g.interact(at(3, 3)));
    g.tick(1);
    CHECK(!g.redo() && g.canRedo()); // Cannot restore an object under the resident.
}

void relocation() {
    Game g;
    CHECK(g.buy(0, 0) && g.build(place(Tool::Bed, {3, 2})));
    CHECK(g.build(place(Tool::Plant, {1, 2})));
    CHECK(g.build(wall(Tool::Wall, {4, 5}, {4, 5}, 1)));
    g.funds = 0;
    auto move = [&](Cell from, Cell to, int rotation) {
        return g.moveItem(at(from.x, from.z), place(Tool::Bed, to, rotation));
    };
    CHECK(!move({4, 2}, {3, 2}, 0));
    CHECK(!move({4, 2}, {1, 2}, 0));
    CHECK(!move({4, 2}, {11, 3}, 0));
    CHECK(!move({4, 2}, {4, 5}, 0)); // Wall crosses the new footprint.
    CHECK(!move({4, 2}, g.current().cell(), 1));
    CHECK(!move({4, 2}, {2, 2}, 24));
    CHECK(!move({0, 0}, {1, 1}, 0));
    const auto q = g.moveQuote(at(4, 2), place(Tool::Bed, {3, 2}, 1));
    CHECK(q.valid && q.cost == 0 && g.house.objectAt(at(4, 2))->rotation == 0);
    CHECK(move({4, 2}, {3, 2}, 1)); // Rotate in place from a non-anchor cell.
    CHECK(!g.house.objectAt(at(4, 2)) && g.house.objectAt(at(3, 3))->rotation == 1);
    CHECK(move({3, 3}, {3, 3}, 0)); // Move while overlapping the old footprint.
    CHECK(!g.house.objectAt(at(3, 2)) && g.house.objectAt(at(4, 3))->type == Tool::Bed);
    CHECK(g.undo() && g.house.objectAt(at(3, 2))->rotation == 1);
    CHECK(g.undo() && g.house.objectAt(at(4, 2))->rotation == 0);
    CHECK(g.redo() && g.redo() && g.house.objectAt(at(4, 3))->type == Tool::Bed);
    CHECK(g.funds == 0 && g.house.objects.size() == 2);
}

void starterHome() {
    Game empty;
    CHECK(!empty.starter());
    for (int i = 0; i < 3; ++i) {
        Game g;
        manualControl(g);
        CHECK(g.buy(i, i));
        const int balance = g.funds;
        const auto q = g.starterQuote();
        CHECK(q.valid && q.cost == 5160 && !g.canUndo() && g.house.walls.empty());
        g.funds = q.cost - 1;
        CHECK(!g.starter() && g.funds == q.cost - 1 && g.house.floors.empty() && !g.canUndo());
        g.funds = balance;
        CHECK(g.starter() && g.funds == balance - q.cost);
        CHECK(g.house.floors.size() == 56 && g.house.walls.size() == 41 && g.house.objects.size() == 6);
        CHECK(!g.starter() && g.funds == balance - q.cost);
        CHECK(g.undo() && g.funds == balance && g.house.objects.empty() && g.house.walls.empty() &&
              g.house.floors.empty() && !g.canUndo());
        CHECK(g.redo() && g.funds == balance - q.cost && g.house.objects.size() == 6);
        for (const auto& item : g.house.objects) {
            if (item.type == Tool::Fridge) CHECK(item.rotation == 0);
            CHECK(g.interact(centerOf(item)));
            g.tick(40);
            CHECK(!g.current().moving() && !g.current().busy());
        }
    }
    Game occupied;
    manualControl(occupied);
    CHECK(occupied.buy(0, 0) && occupied.interact(at(2, 3)));
    occupied.tick(10);
    CHECK(!occupied.starter() && occupied.house.objects.empty() && !occupied.canUndo());
    CHECK(occupied.build(place(Tool::Plant, {0, 0})) && !occupied.starter());
}

void movement() {
    Game g;
    CHECK(g.buy(2, 2));
    CHECK(g.build(area(Tool::Room, {1, 1}, {5, 5})));
    CHECK(g.build(place(Tool::Fridge, {3, 3})));
    CHECK(!g.interact(at(3, 3)) && !g.interact(at(3, 2)));
    CHECK(g.build(edge(Tool::Window, {3, 5}, 2)));
    CHECK(!g.interact(at(3, 3)));
    CHECK(g.build(edge(Tool::Door, {3, 5}, 2)));
    g.current().hunger = 1;
    CHECK(g.interact(at(3, 3)) && g.current().moving());
    g.speed = 0;
    const double z = g.current().z;
    g.tick(10);
    CHECK(g.current().z == z && g.current().hunger == 1 && g.minute == 480);
    g.speed = 1;
    g.tick(0.1);

    TestSave save;
    CHECK(g.save(save.path));
    Game resumed;
    CHECK(resumed.load(save.path) && resumed.current().moving());
    resumed.tick(10);
    CHECK(!resumed.current().moving() && resumed.current().busy() && resumed.current().hunger < 2);
    CHECK(std::hypot(resumed.current().x - 3.5, resumed.current().z - 3.5) < 1.1);
    resumed.tick(resumed.current().actionLeft() / 3);
    CHECK(!resumed.current().busy() && resumed.current().hunger == 100);
    CHECK(resumed.interact(at(10, 10)) && resumed.current().moving());
    resumed.current().setAutonomy(Autonomy::Off);
    CHECK(resumed.build(wall(Tool::Wall, {7, 7}, {7, 9})) && resumed.current().moving());
    resumed.tick(10);
    CHECK(resumed.current().cell()==Cell{10,10} && !resumed.current().moving());
}

// This path touches the corner of the flowers exactly. Rounding partway along it must not
// make the household impossible to save.
void savingBesideCorners() {
    Game g;
    manualControl(g);
    CHECK(g.buy(0, 0) && g.build({Tool::Flowers, {10.5, 6.5}}));
    g.current().x = 7.875;
    g.current().z = 9.875;
    CHECK(g.interact({10.125, 5.875}));
    TestSave save;
    int saves = 0;
    for (; g.current().moving(); ++saves) {
        CHECK(g.save(save.path));
        g.tick(1 / 60.);
    }
    CHECK(saves > 60 && g.current().cell() == Cell{10, 5});
}

void needs() {
    Game g;
    manualControl(g);
    CHECK(g.buy(0, 0));
    g.speed = 3;
    g.tick(24);
    CHECK(g.current().hunger == 0 && g.current().energy == 0 && g.current().hygiene == 0 && g.current().fun < 10);
    CHECK(g.build(place(Tool::Bed, {3, 3})));
    CHECK(g.interact(at(4, 3))); // Select the second tile of the bed.
    g.tick(0.5);
    CHECK(g.current().busy() && g.current().activity() == Tool::Bed && g.current().energy == 0);
    g.tick(1.5);
    CHECK(g.current().energy > 95);
    CHECK(g.build(place(Tool::Shower, {2, 3})) && g.interact(at(2, 3)));
    g.tick(0.5);
    CHECK(g.current().hygiene > 95);
    CHECK(g.build(place(Tool::Plant, {0, 1})) && g.interact(at(0, 1)));
    g.tick(0.5);
    CHECK(g.current().fun > 10 && g.current().fun < 25);
    CHECK(g.build(place(Tool::Sofa, {0, 3}, 1)) && g.interact(at(0, 4)));
    g.tick(1);
    CHECK(g.current().fun > 55 && g.current().fun < 75);
    CHECK(g.build(place(Tool::Desk, {9, 9})) && g.interact(at(9, 9)));
    g.tick(1);
    CHECK(g.current().fun > 95);
}

void timedActions() {
    Game g;
    CHECK(g.buy(0, 0) && g.build(place(Tool::Fridge, {7, 10}, 1)));
    g.current().hunger = 5;
    CHECK(g.interact(at(7, 10)) && g.current().busy() && !g.current().moving());
    CHECK(g.current().activity() == Tool::Fridge && g.current().actionLeft() == 20);
    CHECK(g.activeObject()->at == Cell{7, 10} && std::abs(g.current().yaw - 1.5707963f) < 0.001f);
    g.tick(2);
    CHECK(g.current().hunger < 5 && g.current().actionLeft() == 14);
    g.speed = 0;
    g.tick(100);
    CHECK(g.current().actionLeft() == 14);
    TestSave save;
    g.current().setAutonomy(Autonomy::Basic);
    CHECK(g.save(save.path));
    Game resumed;
    CHECK(resumed.load(save.path) && resumed.current().autonomy() == Autonomy::Basic &&
          resumed.current().activity() == Tool::Fridge);
    CHECK(resumed.activeObject()->at == Cell{7, 10} && resumed.current().actionLeft() == 14);
    resumed.speed = 3;
    resumed.tick(0.25);
    CHECK(!resumed.current().busy() && !resumed.activeObject() && resumed.current().hunger > 99);
    CHECK(!g.moveItem(at(7, 10), place(Tool::Fridge, {6, 10}, 1)) && g.current().busy());
    CHECK(g.moveItem(at(7, 10), place(Tool::Fridge, {5, 10}, 1)) && !g.current().busy());
    CHECK(g.interact(at(5, 10)) && g.current().busy() && g.undo() && !g.current().busy());
    CHECK(g.interact(at(7, 10)) && g.interact(at(3, 4)) && g.current().moving() && !g.current().busy());
    CHECK(g.interact(at(7, 10)) && g.current().busy() && g.hire(0) && g.work());
    CHECK(!g.current().busy() && !g.current().moving() && g.current().working());
}

void automaticCare() {
    Game g;
    g.current().setAutonomy(Autonomy::Off);
    CHECK(g.buy(0, 0) && g.build(area(Tool::Room, {0, 0}, {3, 3})));
    CHECK(g.build(place(Tool::Fridge, {2, 2})) && g.build(place(Tool::Shower, {7, 10})));
    g.current().hunger = 1;
    g.current().hygiene = 15;
    g.tick(1);
    CHECK(!g.current().busy() && !g.current().moving());
    g.current().setAutonomy(Autonomy::Basic);
    g.tick(1);
    CHECK(g.current().activity() == Tool::Shower && g.current().actionLeft() == 12); // Fridge inaccessible.
    g.tick(4);
    CHECK(g.current().hygiene == 100 && !g.current().busy() && !g.current().moving());
    CHECK(g.build(edge(Tool::Door, {2, 3}, 2)));
    g.tick(1);
    CHECK(!g.current().busy() && !g.current().moving()); // Cooldown.
    g.tick(6);
    CHECK(g.current().moving());
    CHECK(g.interact(at(11, 11)));
    g.tick(3);
    CHECK(g.current().x == 11.5 && g.current().z == 11.5 && !g.current().moving() && !g.current().busy());
    g.tick(18);
    CHECK(g.current().hunger > 95);

    Game retry;
    CHECK(retry.buy(0, 0));
    retry.current().setAutonomy(Autonomy::Basic);
    retry.current().hunger = 10;
    retry.tick(1);
    CHECK(!retry.current().moving() && !retry.current().busy());
    CHECK(retry.build(place(Tool::Fridge, {7, 10})));
    retry.tick(1);
    CHECK(!retry.current().busy()); // Failed searches back off.
    retry.tick(5);
    CHECK(retry.current().busy() && retry.current().activity() == Tool::Fridge);
}

void autonomousWalks() {
    {
        Game g;
        CHECK(g.addResident({"Sana"}) && g.buy(0, 0) && g.select(1));
        g.speed = 0;
        g.tick(1);
        CHECK(!g.current().moving() && !g.member(0).moving());
        g.speed = 1;
        g.tick(.1);
        CHECK(g.selected() == 1);
        for (int i = 0; i < g.count(); ++i) {
            const auto& r = g.member(i);
            CHECK(r.autonomy() == Autonomy::Intelligent && r.automaticAction() && r.moving());
            CHECK(std::hypot(r.x - (6.5 + i), r.z - 10.5) > .29);
        }
        TestSave save;
        Game loaded;
        CHECK(g.save(save.path) && loaded.load(save.path) && loaded.current().automaticAction());
        bool rested = false, resumed = false;
        for (int step = 0; step < 100; ++step) {
            g.tick(.2);
            loaded.tick(.2);
            CHECK(g.current().x == loaded.current().x && g.current().z == loaded.current().z && g.current().actionName() == loaded.current().actionName());
            CHECK(g.member(0).x == loaded.member(0).x && g.member(0).z == loaded.member(0).z);
            if (!g.current().moving() && !g.current().busy()) rested = true;
            if (rested && g.current().moving()) resumed = true;
        }
        CHECK(rested && resumed);

        // A player can call over a wandering housemate. Neither resumes wandering mid-chat.
        CHECK(loaded.load(save.path) && loaded.enqueueSocial(0));
        CHECK(loaded.current().queued() == 0 && !loaded.current().automaticAction() && !loaded.member(0).moving());
        loaded.tick(6);
        CHECK(loaded.friendship(0) > 0);
        CHECK(loaded.load(save.path));
        loaded.current().setAutonomy(Autonomy::Basic);
        loaded.tick(10);
        CHECK(!loaded.current().moving() && !loaded.current().busy());
    }
}

void autonomousChoices() {
    {
        Game g;
        CHECK(g.addResident({"Mika"}) && g.buy(0, 0) && g.select(0));
        CHECK(g.build(place(Tool::Fridge, {6, 9})) && g.build(place(Tool::Bookcase, {5, 10})));
        g.current().hunger = g.member(1).hunger = 10;
        g.current().fun = 45;
        g.member(1).setAutonomy(Autonomy::Basic);
        g.tick(.1);
        CHECK(g.current().automaticAction() && g.current().activity() == Tool::Fridge);
        CHECK(!g.member(1).busy() && !g.member(1).moving()); // One fridge, one reservation.
        CHECK(!g.current().willQueue() && g.enqueue(at(0, 0)) && g.current().moving() &&
              !g.current().automaticAction());
        CHECK(g.current().willQueue() && g.enqueue(at(1, 1)) && g.current().queued() == 1);
        g.current().setAutonomy(Autonomy::Off);
        g.tick(10);
        CHECK(!g.current().moving() && !g.current().busy() && !g.current().queued() && g.current().cell() == Cell{1, 1});
        CHECK(g.current().hunger < 10 && g.member(1).activity() == Tool::Fridge);
        g.tick(6);
        CHECK(g.member(1).hunger > 95);

        Game pair;
        CHECK(pair.addResident({"Mika"}) && pair.buy(0, 0) && pair.select(0));
        pair.current().social = 25;
        pair.tick(.1);
        CHECK(pair.current().automaticAction() && pair.current().socializing() && !pair.member(1).moving());
        pair.tick(5);
        CHECK(pair.current().social > 65 && pair.friendship(1) == 12);

        Game trapped;
        CHECK(trapped.buy(0, 0) && trapped.build(area(Tool::Room, {5, 9}, {7, 11})));
        CHECK(trapped.build(place(Tool::Fridge, {6, 8})));
        trapped.current().hunger = 1;
        bool moved = false;
        for (int step = 0; step < 100; ++step) {
            trapped.tick(.2);
            moved |= trapped.current().moving();
            CHECK(trapped.current().x >= 5 && trapped.current().x < 8 && trapped.current().z >= 9 && !trapped.current().busy());
        }
        CHECK(moved && trapped.current().hunger == 0);
        CHECK(trapped.build(edge(Tool::Door, {6, 9}, 0)));
        trapped.tick(16);
        CHECK(trapped.current().hunger > 95);
    }
}

void autonomousHousehold() {
    Game g;
    CHECK(g.addResident({"Sana"}) && g.addResident({"Lee"}) && g.addResident({"Kai"}));
    CHECK(g.buy(0, 0) && g.starter(true));
    std::array<bool, 4> walked{}, usedFurniture{};
    TestSave save;
    g.speed = 3;
    for (int step = 0; step < 240; ++step) {
        g.tick(.05);
        for (int i = 0; i < g.count(); ++i) {
            const auto& r = g.member(i);
            walked[i] |= r.moving();
            usedFurniture[i] |= g.activeObject(i) != nullptr;
            if (g.activeObject(i))
                for (int j = 0; j < i; ++j)
                    CHECK(g.activeObject(i) != g.activeObject(j));
        }
        if (step % 20 == 0) CHECK(g.save(save.path) && g.load(save.path));
    }
    for (int i = 0; i < g.count(); ++i)
        CHECK(walked[i] && usedFurniture[i] && g.member(i).hunger > 35 && g.member(i).bladder > 35);
}

void employment() {
    for (int job = 0; job < 3; ++job) {
        Game g;
        CHECK(g.buy(1, 1));
        CHECK(!g.work() && !g.hire(-1) && !g.hire(3));
        CHECK(g.hire(job));
        g.speed = 3;
        const auto& career = careers[job];
        for (int i = 0; i < 8; ++i) {
            CHECK(g.current().level == std::min(i / 3, 2));
            const int expected = g.funds + career.hourly[g.current().level] * career.hours;
            CHECK(g.work() && !g.work() && !g.hire((job + 1) % 3));
            CHECK(!g.interact(at(0, 0)));
            g.tick(career.hours - 0.5);
            CHECK(g.current().workLeft == 30 && g.funds < expected);
            g.tick(0.5);
            CHECK(!g.current().working() && g.funds == expected && g.current().shifts == i + 1);
            CHECK(!g.work());
            g.tick(24 - career.hours);
            CHECK(g.day == i + 2 && g.minute == 480 && g.funds == expected);
        }
        CHECK(g.hire((job + 1) % 3) && g.current().shifts == 0 && g.current().level == 0);
    }
}

void persistence() {
    Game g;
    g.current().person = {"Lin \"Sunny\" Park", false, 5, 3, 1, true};
    CHECK(g.buy(2, 0));
    CHECK(g.build(area(Tool::Room, {1, 1}, {4, 4})));
    CHECK(g.build(place(Tool::Shower, {1, 1})));
    TestSave save;
    CHECK(g.save(save.path));
    CHECK(g.hire(1) && g.work());
    g.speed = 3;
    g.tick(1.25);
    CHECK(g.save(save.path)); // Overwrite an existing save.
    Game resumed;
    CHECK(resumed.load(save.path));
    CHECK(resumed.current().person.name == g.current().person.name && !resumed.current().person.female && resumed.current().person.skin == 5 &&
          resumed.current().person.studioModel);
    CHECK(resumed.world == 2 && resumed.lot == 0 && resumed.house.walls.size() == 4);
    CHECK(resumed.house.objectAt(at(1, 1))->type == Tool::Shower);
    CHECK(resumed.current().workLeft == g.current().workLeft && resumed.speed == 3 && !resumed.canUndo());
    resumed.tick(6);
    CHECK(resumed.funds == g.funds + careers[1].hours * careers[1].hourly[0]);
    CHECK(!resumed.work());

    const int before = resumed.funds;
    std::ofstream(save.path, std::ios::app) << "junk";
    CHECK(!resumed.load(save.path) && resumed.funds == before);
    std::ofstream(save.path) << "DAYBLOOM 1\n \"x\" 1 0 0 0\n0 0 1 1 0 1\n1 1 0 1 1 1 1\n"
                             << "-1 0 0 0 0\n99999999\n";
    CHECK(!resumed.load(save.path) && resumed.funds == before);
    std::ofstream(save.path) << "DAYBLOOM 1\n";
    CHECK(!resumed.load(save.path) && resumed.funds == before);
    CHECK(resumed.house.objectAt(at(1, 1)) && resumed.current().person.name == g.current().person.name);
}

void overnightShift() {
    Game g;
    CHECK(g.buy(1, 1) && g.hire(2));
    g.speed = 3;
    g.tick(15); // 23:00
    const int balance = g.funds;
    CHECK(g.work() && g.workedToday());
    g.tick(2);
    CHECK(g.day == 2 && !g.workedToday() && !g.work() && g.funds == balance);
    TestSave save;
    CHECK(g.save(save.path));
    Game resumed;
    CHECK(resumed.load(save.path) && resumed.current().working());
    resumed.tick(6);
    CHECK(resumed.funds == balance + careers[2].hourly[0] * careers[2].hours);
    CHECK(resumed.work()); // A new day allows a new shift.
}

void olderSaves() {
    TestSave save;
    // V1 had a single character style. V2 added the studio model flag.
    for (int version = 1; version <= 2; ++version) {
        std::ofstream(save.path) << "DAYBLOOM " << version << "\n\"Lia\" 1 0 0 0" << (version == 2 ? " 1" : "")
                                 << "\n0 0 8000 1 600 1\n"
                                 << "6.5 10.5 0 5 80 80 80\n-1 0 0 0 0\n0\n0\n1\n8 10 6 0\n6 1\n7 10\nEND\n";
        Game g;
        CHECK(g.load(save.path) && g.current().person.studioModel == (version == 2) && g.current().moving());
        CHECK(g.current().autonomy() == Autonomy::Off && !g.current().busy());
        g.tick(1);
        CHECK(g.current().activity() == Tool::Fridge && g.activeObject()->at == Cell{8, 10});
    }
    for (int version : {4, 5, 6}) {
        int rotation = version == 4 ? 1 : version == 5 ? 5 : 2400;
        std::ofstream(save.path) << "DAYBLOOM " << version << "\n0 0 8000 1 600 1\n"
                                 << (version >= 5 ? "1 0\n" : "") << "0\n0\n1\n7 10 6 " << rotation
                                 << "\n0\n1 0\n"
                                 << "\"Lia\" 1 0 2 1 1 1 2 0 0 0\n6.5 10.5 0 5 80 80 80 80 80\n-1 0 0 0 0 0\n"
                                 << "6 0\n0 0 12 7 10 -1 0 0\n0\nEND\n";
        Game old;
        CHECK(old.load(save.path) && old.funds == 8000 && old.current().activity() == Tool::Fridge);
        CHECK(old.activeObject()->rotation == rotation && old.current().person.hairStyle == 1);
        CHECK(old.save(save.path));
        std::ifstream f(save.path);
        std::string data((std::istreambuf_iterator<char>(f)), {});
        f.close();
        CHECK(data.starts_with("DAYBLOOM 13") && data.find("flor.ue5") != std::string::npos);
        CHECK(old.load(save.path) && old.current().activity() == Tool::Fridge && old.current().actionLeft() == 12);
        data.replace(data.find("fridge"), 6, "bogus");
        std::ofstream(save.path) << data;
        CHECK(!old.load(save.path) && old.current().activity() == Tool::Fridge);
    }
    // The old Auto care switch maps to Basic or Off. An old walk is player-directed.
    for (int care : {0, 1}) {
        std::ofstream(save.path) << "DAYBLOOM 7\n0 0 8000 1 600 1\n1 0\n0\n0\n0\n0\n1 0\n"
                                 << "\"Lia\" flor.ue5 0 2 1 1 1 2 0 0 0\n6.5 10.5 0 85 80 80 80 80 80\n"
                                 << "-1 0 0 0 0 0\nidle 1\n7 10\n"
                                 << care << " 0 0 -1 -1 -1 0 0\n0\nEND\n";
        Game old;
        CHECK(old.load(save.path) && old.current().willQueue() && !old.current().automaticAction());
        CHECK(old.current().autonomy() == (care ? Autonomy::Basic : Autonomy::Off));
        old.current().setAutonomy(Autonomy::Intelligent);
        old.tick(1);
        CHECK(old.current().x == 7.5 && !old.current().moving());
        old.tick(4.5);
        CHECK(old.current().moving() && old.current().automaticAction());
    }
    // A forged action cannot pay out without a reachable item and plausible duration.
    Game g;
    for (const auto* action : {"1 0 99 7 10", "1 0 20 0 0", "1 30 10 7 10", "1 0 -1 7 10"}) {
        std::ofstream(save.path) << "DAYBLOOM 3\n\"Lia\" 1 0 0 0 1\n0 0 8000 1 600 1\n"
                                 << "6.5 10.5 0 5 80 80 80\n-1 0 0 0 0\n0\n0\n1\n7 10 6 0\n6 0\n"
                                 << action << "\nEND\n";
        CHECK(!g.load(save.path) && !g.current().busy() && g.funds == 20000);
    }
}

void expandedHousehold() {
    Game g;
    CHECK(g.addResident({"Alex", false, 3, 2, 1, true, 3, 2, 1, 1, 2}));
    CHECK(g.addResident({"May"}) && g.addResident({"Kai"}));
    CHECK(!g.addResident({"Fifth"}) && !g.select(4) && g.count() == 4);
    CHECK(g.select(1) && g.current().person.name == "Alex" && g.current().person.hairStyle == 3);
    CHECK(g.removeResident(2) && g.member(2).person.name == "Kai" && g.count() == 3);
    CHECK(g.removeResident(2) && g.selected() == 1 && g.current().person.name == "Alex");
    CHECK(g.addResident({"May"}) && g.addResident({"Nora"}));
    CHECK(g.buy(0, 0) && !g.removeResident(1) && !g.addResident({"More"}));
    CHECK(!g.build(place(Tool::Lamp, g.member(1).cell())));
    CHECK(g.select(0) && g.hire(0) && g.work());
    CHECK(g.select(1) && g.hire(1) && g.work());
    CHECK(g.select(2) && g.hire(2) && g.work());
    CHECK(g.select(3) && !g.socialize(0));
    const int before = g.funds;
    g.speed = 3;
    g.tick(4);
    CHECK(g.selected() == 3 && g.member(0).earned == 128 && !g.member(0).working());
    CHECK(g.member(1).working() && g.member(2).working() && g.funds == before + 128);
    CHECK(g.minute == 720);
    TestSave save;
    CHECK(g.save(save.path));
    Game restored;
    CHECK(restored.load(save.path) && restored.count() == 4 && restored.selected() == 3);
    CHECK(restored.member(1).person.hairStyle == 3 && restored.member(1).person.trait == 2);
    restored.tick(4);
    CHECK(restored.member(1).earned == 228 && restored.member(2).earned == 360);
    CHECK(restored.funds == before + 128 + 228 + 360);
    CHECK(restored.select(0) && !restored.work() && restored.current().earned == 128);
}

void friendsAndActions() {
    Game g;
    CHECK(g.addResident({"Mika"}) && g.buy(0, 0) && g.select(0));
    manualControl(g);
    g.current().social = 5;
    g.member(1).social = 5;
    CHECK(g.socialize(1) && g.current().socializing() && g.current().queued() == 0);
    CHECK(g.enqueueSocial(1, true) && g.enqueue(at(1, 1)) && g.enqueue(at(10, 11)));
    CHECK(g.current().queued() == 3 && g.queueLabel(0) == "Joke with Mika");
    CHECK(g.cancelQueued(1) && !g.cancelQueued(2));
    CHECK(g.select(1) && !g.current().busy() && g.member(0).busy());
    TestSave save;
    CHECK(g.save(save.path));
    Game loaded;
    CHECK(loaded.load(save.path) && loaded.member(0).queued() == 2);
    loaded.tick(5);
    CHECK(loaded.friendship(0) > 0 && loaded.current().social > 40);
    loaded.tick(3);
    CHECK(loaded.friendship(0) == 21 && loaded.member(0).moving());
    CHECK(loaded.select(0) && loaded.friendship(1) == 21 && loaded.current().queued() == 0);
    CHECK(loaded.cancelCurrent() && !loaded.current().moving() && !loaded.cancelCurrent());
    CHECK(loaded.interact(at(0, 0)) && loaded.enqueue(at(1, 0)));
    CHECK(loaded.interact(at(2, 10)) && loaded.current().queued() == 0);
    CHECK(loaded.enqueueSocial(1));
    loaded.tick(15);
    CHECK(loaded.friendship(1) == 33);
    CHECK(loaded.save(save.path) && loaded.load(save.path) && loaded.friendship(1) == 33);
    CHECK(loaded.interact(at(0, 0)));
    for (int i = 0; i < 6; ++i)
        CHECK(loaded.enqueue(at(i, 1)));
    CHECK(!loaded.enqueue(at(7, 1)) && loaded.current().queued() == 6);
    loaded.tick(20);
    CHECK(!loaded.current().moving() && loaded.current().queued() == 0 && loaded.current().cell() == Cell{5, 1});
}

void furnishedHomes() {
    for (int index = 0; index < 3; ++index) {
        Game g;
        CHECK(g.addResident({"Kai"}) && g.addResident({"Mira"}) && g.addResident({"Sam"}));
        manualControl(g);
        CHECK(g.buy(index, index));
        int balance = g.funds;
        auto q = g.starterQuote(true);
        CHECK(q.valid && q.cost == 7220 && g.starter(true) && g.funds == balance - q.cost);
        CHECK(g.undo() && g.house.objects.empty() && g.funds == balance && g.redo());
        for (int i = 0; i < 4; ++i) {
            CHECK(g.select(i));
            g.current().bladder = 0;
            const int originalStyle = g.current().person.outfitStyle;
            for (const auto& obj : g.house.objects) {
                CHECK(g.interact(centerOf(obj)));
                g.tick(45);
                CHECK(!g.current().busy() && !g.current().moving());
                if (obj.type == Tool::Toilet) CHECK(g.current().bladder > 75);
            }
            CHECK(g.current().person.outfitStyle != (originalStyle));
            CHECK(g.interact(at(i, 0)));
            g.tick(20);
        }
    }
}

void landscaping() {
    Game g;
    CHECK(g.buy(0, 0));
    CHECK(g.build(wall(Tool::Fence, {1, 2}, {4, 2})));
    CHECK(g.quote(wall(Tool::HalfWall, {3, 4}, {6, 4})).cost == 180);
    CHECK(g.build(wall(Tool::HalfWall, {3, 4}, {6, 4})));
    CHECK(!g.build(edge(Tool::Door, {1, 2}, 0)));
    CHECK(g.build(edge(Tool::WallPaint, {1, 2}, 0, 2)) && g.house.wallAt({1, 2}, 0)->finish == 2);
    CHECK(!g.build(area(Tool::FloorPaint, {1, 1}, {2, 2}, 1)));
    CHECK(g.build(area(Tool::Floor, {1, 1}, {2, 2})));
    CHECK(g.build(area(Tool::FloorPaint, {1, 1}, {2, 2}, 1)));
    CHECK(g.house.regions.back() == Region{{2, 2}, 1, 1, Tool::FloorPaint, 1});
    CHECK(g.build(area(Tool::Ground, {8, 5}, {9, 6}, 2)));
    CHECK(g.house.regions.back() == Region{{9, 6}, 1, 1, Tool::Ground, 2});
    CHECK(!g.build(area(Tool::Pool, {5, 10}, {7, 10}))); // A resident stands there.
    CHECK(!g.build(area(Tool::Pool, {3, 3}, {4, 4})));   // The half wall crosses it.
    CHECK(g.build(area(Tool::Pool, {8, 5}, {9, 6})) && g.house.poolAt({9, 6}));
    CHECK(!g.build(place(Tool::Flowers, {8, 5})) && !g.interact(at(9, 6)));
    CHECK(g.undo() && !g.house.poolAt({9, 6}) && g.redo());
    TestSave save;
    CHECK(g.save(save.path) && g.load(save.path) && g.house.poolAt({9, 6}));
    CHECK(g.house.wallAt({1, 2}, 0)->finish == 2 && g.house.regions.size() == 8);
    CHECK(g.build(gridPlan({Tool::Sell, at(9, 5)}, g.size())) && !g.house.poolAt({9, 5}));
    CHECK(!g.build(place(Tool::Tree, {9, 5}))); // Its branches would hang over the water.
}

void gridConstruction() {
    Game g;
    CHECK(g.buy(0, 0));
    auto snap = [&](Plan p) { return gridPlan(p, g.size()); };
    auto room = snap({Tool::Room, {3.22, 3.1}, {7.45, 6.9}});
    CHECK(room.start == Cell{3, 3} && room.end == Cell{7, 7} && g.quote(room).cost == 960);
    CHECK(g.build(room));
    CHECK(g.build(snap({Tool::Door, {4.85, 7}})));
    const auto door = g.house.walls[1];
    CHECK(door.type == Tool::Door && door.at == Cell{4, 7} && door.length == 1);
    CHECK(g.build(snap({Tool::WallPaint, {6.3, 3}, {}, 2})));
    CHECK(g.house.walls.front().finish == 2 && g.house.walls.front().length == 1);
    CHECK(g.build(snap({Tool::Sell, {6.4, 3}})) && g.undo() && g.undo());
    CHECK(g.house.walls.front().length == 4);
    auto bed = snap({Tool::Bed, {5.09, 4.6}});
    CHECK(bed.start == Cell{5, 4.5} && g.build(bed));
    CHECK(centerOf(g.house.objects.front()) == bed.start);
    auto move = gridPlan({Tool::Bed, {5.31, 4.68}, {}, 1}, g.size(), true);
    CHECK(move.start == Cell{5.25, 4.75});
    CHECK(g.moveItem(g.house.objects.front().at, move));
    CHECK(centerOf(g.house.objects.front()) == move.start);
    CHECK(g.undo() && centerOf(g.house.objects.front()) == bed.start);
    CHECK(g.build(snap({Tool::Lamp, {3.5, 3.5}})));
    CHECK(!g.build(snap({Tool::Lamp, {4, 3.5}}))); // Full footprint, even for a small shade.
    CHECK(g.build(snap({Tool::Lamp, {4.5, 3.5}})));
    auto brush = snap({Tool::Ground, {9.7, 5.1}, {8.9, 3.01}});
    CHECK(brush.start == Cell{8, 3} && brush.end == Cell{10, 6});
    CHECK(g.quote(brush).cost == 6 * price(Tool::Ground));
    CHECK(g.build(brush) && !g.quote(brush).valid);
    CHECK(g.build(snap({Tool::Sell, {8.2, 3.2}})) && g.quote(brush).cost == price(Tool::Ground));
    CHECK(g.build(snap({Tool::Floor, {9.2, 2.8}, {10.2, 2.8}})) && g.house.floors.size() == 2);
    CHECK(!g.build(snap({Tool::Floor, {9.2, 2.8}})));
    CHECK(g.build(snap({Tool::FloorPaint, {9.2, 2.8}, {10.2, 2.8}, 2})));
    CHECK(g.build(snap({Tool::Sell, {9.7, 2.3}})) && g.house.floors.size() == 2);
    auto pool = snap({Tool::Pool, {11.95, 4.01}});
    CHECK(pool.start == Cell{11, 4} && pool.end == Cell{12, 5} && g.build(pool));
    CHECK(g.house.poolAt({11, 4}));
    CHECK(!g.groundTarget({11.9, 4.2}) && !g.groundTarget({12, 3}));
    CHECK(g.groundTarget({7.03, 9.91}) == Cell{7.5, 9.5});
    CHECK(g.interact(*g.groundTarget({4.1, 5.99})));
    g.tick(5);
    CHECK(!g.current().moving() && g.current().x == 4.5 && g.current().z == 5.5);
    TestSave save;
    CHECK(g.save(save.path) && g.load(save.path) && g.house.poolAt({11, 4}));
}

void wallClearance() {
    Game g;
    CHECK(g.buy(0, 0));
    auto snap = [&](Plan p) { return gridPlan(p, g.size(), true); };
    // A 36 cm deep bookcase clears this wall even though its reserved tile overlaps it.
    auto shelf = snap({Tool::Bookcase, {4, 4.25}});
    auto wall = snap({Tool::Wall, {2, 4}, {6, 4}});
    CHECK(g.build(shelf));
    auto preview = g.preview(wall);
    CHECK(preview.quote().valid && preview.quote().cost == 240 && g.apply(preview));
    CHECK(g.undo() && g.undo());
    CHECK(g.build(wall) && g.build(shelf)); // Same clearance in either placement order.
    CHECK(g.undo() && g.undo());

    // Extending a wall alongside a rotated chair should also respect its actual size.
    CHECK(g.build(snap({Tool::Chair, {4.5, 4}, {}, rotateBy(0, 3)})));
    CHECK(g.build(snap({Tool::Wall, {4, 2}, {4, 3}})));
    CHECK(g.build(snap({Tool::Wall, {4, 3}, {4, 6}, 0, true})));
    const int funds = g.funds;
    auto blocked = g.preview(snap({Tool::Wall, {3, 4}, {6, 4}}));
    CHECK(!blocked.quote().valid && blocked.quote().message.find("Chair") != std::string::npos);
    CHECK(!g.apply(blocked) && g.funds == funds && g.house.walls.size() == 1);

    // The starter tree overhangs the front corner of the furnished 12 m lot.
    Game cottage;
    CHECK(cottage.buy(0, 0) && cottage.starter(true));
    CHECK(cottage.build(gridPlan({Tool::Wall, {10, 9}, {12, 9}}, cottage.size())));
    CHECK(!cottage.build(gridPlan({Tool::Wall, {9, 9}, {11, 11}}, cottage.size())));
    CHECK(cottage.undo());
    // A resident in the existing doorway doesn't obstruct a two-metre extension.
    cottage.current().x = 6.5f;
    cottage.current().z = 9;
    auto extension = gridPlan({Tool::Wall, {2, 9}, {12, 9}}, cottage.size());
    CHECK(cottage.quote(extension).cost == 120 && cottage.build(extension));
}

void wallJunctions() {
    Game g;
    CHECK(g.buy(0, 0));
    auto build = [&](Cell a, Cell b) { return g.build(gridPlan({Tool::Wall, a, b}, g.size())); };
    CHECK(build({1, 2}, {9, 2}));
    CHECK(build({3, 5}, {3, 2}));
    CHECK(build({6, 2}, {6, 5}));
    CHECK(enclosedFloors(g.house).empty());
    CHECK(build({6, 5}, {3, 5}));
    CHECK(g.house.walls.size() == 4); // Two T junctions on one editable run.
    auto floors = enclosedFloors(g.house);
    CHECK(floors.size() == 1 && floors.front().includes({4, 3}) && !floors.front().includes({2, 3}));
    CHECK(g.undo() && enclosedFloors(g.house).empty());
    CHECK(g.redo() && enclosedFloors(g.house).size() == 1);
    CHECK(build({3, 2}, {3, 1}));
    auto rays = wallGraph(g.house.walls, true);
    CHECK(rays.size() == 14);
    int turns = 0;
    for (auto& ray : rays)
        if (ray.from == Cell{3, 2}) {
            CHECK(rays[ray.clockwise].from == ray.from && rays[ray.clockwise].to != ray.to);
            ++turns;
        }
    CHECK(turns == 4);
    auto shared = g.house.walls;
    shared.push_back({{3, 2}, true, Tool::Wall, 0, 3});
    CHECK(wallGraph(shared, true).size() == rays.size());
    g.house.walls[3].type = Tool::HalfWall;
    CHECK(enclosedFloors(g.house).empty() && wallGraph(g.house.walls, true).size() == rays.size());
    g.house.walls[3].type = Tool::Fence;
    CHECK(wallGraph(g.house.walls, true).size() == rays.size() - 2);
    // A crossing with no endpoint does not introduce a handle or a room.
    CHECK(wallGraph({{{2, 4}, true, Tool::Wall, 0, 4}, {{4, 2}, false, Tool::Wall, 0, 4}}, true).size() == 4);
}

void gridDiagonals() {
    Game g;
    CHECK(g.buy(0, 0));
    auto snap = [&](Plan p) { return gridPlan(p, g.size()); };
    for (auto t : {Tool::Wall, Tool::HalfWall, Tool::Fence}) {
        CHECK(snap({t, {1, 1}, {8, 2}}).end == Cell{8, 1});
        CHECK(snap({t, {1, 1}, {2, 7}}).end == Cell{1, 7});
        CHECK(snap({t, {10, 4}, {12, 8}}).end == Cell{12, 6});
        CHECK(snap({t, {7, 8}, {3, 11}}).end == Cell{3, 12});
    }
    CHECK(g.build(snap({Tool::Wall, {2, 2}, {8, 2}})));
    CHECK(g.build(snap({Tool::Wall, {2, 8}, {2, 2}})));
    CHECK(g.build(snap({Tool::Wall, {8, 2}, {2, 8}})));
    CHECK(!enclosedFloors(g.house).empty());
    CHECK(!g.build(snap({Tool::Wall, {2, 8}, {8, 2}})));
    CHECK(!g.build(snap({Tool::Chair, {5.5, 4.5}})));
    CHECK(!g.build(snap({Tool::Wall, {2, 2}, {3, 4}, 0, true})));
    CHECK(!g.interact({3.5, 3.5}));
    CHECK(!g.groundTarget({5.5, 4.5}));
    const auto inner = g.groundTarget({5.18, 4.15}), outer = g.groundTarget({5.78, 4.75});
    CHECK(inner && outer && inner->x + inner->z < 10 && outer->x + outer->z > 10);
    CHECK(!g.interact(*inner) && g.interact(*outer));
    g.tick(6);
    CHECK(!g.current().moving());
    CHECK(g.build(snap({Tool::Window, {4.8, 5.2}})) && !g.interact({3.5, 3.5}));
    CHECK(g.undo());
    auto door = snap({Tool::Door, {4.8, 5.2}});
    const auto preview = wallSection(g.house.walls.back(), door);
    CHECK(g.build(door));
    const Wall passage = g.house.walls[2];
    CHECK(passage.type == Tool::Door && passage.at == preview.at && passage.length == 1);
    const Cell end = wallEnd(passage);
    CHECK(std::abs((passage.at.x + end.x) / 2 - 4.5) < .001 &&
          std::abs((passage.at.z + end.z) / 2 - 5.5) < .001);
    CHECK(g.interact({3.5, 3.5}) && g.current().moving() && g.enqueue(*outer));
    TestSave save;
    Game loaded;
    CHECK(g.save(save.path) && loaded.load(save.path) && loaded.current().moving() && loaded.current().queued() == 1);
    for (int i = 0; i < 200 && (loaded.current().moving() || loaded.current().queued()); ++i) {
        Cell last{loaded.current().x, loaded.current().z};
        loaded.tick(.02);
        for (const auto& wall : loaded.house.walls)
            CHECK(!obstructs(wall, last, {loaded.current().x, loaded.current().z}));
    }
    CHECK(!loaded.current().moving() && loaded.current().queued() == 0 && Cell{loaded.current().x, loaded.current().z} == *outer);
}

void metricConstruction() {
    Game g;
    CHECK(g.buy(0, 0));
    auto near = [](float a, float b) { return std::abs(a - b) < .0001f; };
    const Plan room{Tool::Room, {1.33, 2.14}, {5.53, 5.74}};
    const int before = g.funds;
    CHECK(g.quote(room).cost == 936 && g.build(room));
    CHECK(g.house.regions.size() == 1 && g.funds == before - 936);
    CHECK(near(g.house.regions[0].width, 4.2f) && near(g.house.regions[0].depth, 3.6f));
    CHECK(!g.build(room));
    const Plan shared{Tool::Room, {5.53, 2.14}, {8.53, 5.74}};
    CHECK(g.quote(shared).cost == 576 && g.build(shared));
    CHECK(g.house.walls.size() == 7 && g.undo());
    const Plan fridge{Tool::Fridge, {2.138, 3.471}};
    CHECK(g.build(fridge));
    auto* installed = g.house.objectAt(fridge.start);
    CHECK(installed && near(centerOf(*installed).x, fridge.start.x) &&
          near(centerOf(*installed).z, fridge.start.z));
    CHECK(!g.build({Tool::Chair, {2.204, 3.47}}));
    CHECK(!g.interact(fridge.start)); // No opening yet.
    CHECK(g.build({Tool::Window, {4.1, 5.74}}) && !g.interact(fridge.start));
    CHECK(g.build({Tool::Door, {4.1, 5.74}}));
    CHECK(g.build({Tool::Wall, {7.4, 7.5}, {10.4, 11.5}}));
    const auto& wall = g.house.walls.back();
    CHECK(near(wall.length, 5) && near(wallEnd(wall).x, 10.4f) && near(wallEnd(wall).z, 11.5f));
    CHECK(!g.build({Tool::Chair, {8.9, 9.5}}));
    CHECK(g.build({Tool::Pool, {1.25, 7.25}, {2.95, 8.65}}) && !g.interact({1.5, 8.2}));
    CHECK(g.build({Tool::FloorPaint, {1.43, 2.24}, {5.43, 5.64}, 2}));
    g.current().hunger = 5;
    CHECK(g.interact(fridge.start));
    g.tick(.8);
    TestSave save;
    CHECK(g.save(save.path));
    Game resumed;
    CHECK(resumed.load(save.path) && resumed.current().moving());
    CHECK(near(resumed.house.walls.back().length, 5) && resumed.house.regions.size() == 3);
    resumed.tick(4);
    CHECK(resumed.current().activity() == Tool::Fridge && resumed.save(save.path));
    resumed.tick(7);
    CHECK(resumed.current().hunger > 98);
    CHECK(resumed.interact({4.07, 3.199}));
    resumed.tick(1);
    CHECK(near(float(resumed.current().x), 4.07f) && near(float(resumed.current().z), 3.199f));
    resumed.funds = 0;
    CHECK(!resumed.build({Tool::Lamp, {6.7, 2.15}}));
    const Plan move{Tool::Fridge, {9.217, 1.62}, {}, 1};
    CHECK(resumed.moveQuote(fridge.start, move).valid && resumed.house.objectAt(fridge.start));
    CHECK(resumed.moveItem(fridge.start, move) && resumed.house.objectAt(move.start));
    CHECK(resumed.funds == 0 && resumed.undo() && resumed.house.objectAt(fridge.start));
    CHECK(resumed.redo() && resumed.house.objectAt(move.start)->rotation == 1);
}

void metricResidents() {
    Game g;
    CHECK(g.addResident({"Sana"}) && g.addResident({"Lee"}) && g.buy(0, 0));
    manualControl(g);
    CHECK(g.starter(true));
    TestSave save;
    CHECK(g.save(save.path));
    CHECK(g.select(0) && g.socialize(1) && g.current().socializing());
    g.tick(6);
    CHECK(g.friendship(1) > 0);
    for (const auto& obj : g.house.objects) {
        CHECK(g.interact(centerOf(obj)));
        g.tick(45);
        CHECK(!g.current().moving() && !g.current().busy());
        CHECK(g.save(save.path));
    }
    CHECK(g.load(save.path));
}

void precisionPicking() {
    Game g;
    CHECK(g.buy(0, 0));
    CHECK(g.build({Tool::Lamp, {1, 1}}));
    CHECK(g.build({Tool::Chair, {1.5, 1.5}}));
    // The first lamp's physical center coincides with the second item's anchor.
    CHECK(g.house.objectAt({1, 1})->type == Tool::Lamp);
    CHECK(g.house.atAnchor({1, 1})->type == Tool::Chair);
    CHECK(g.moveItem({1, 1}, {Tool::Chair, {3.66, 4.44}, {}, 1}));
    CHECK(g.house.objectAt({3.66, 4.44})->type == Tool::Chair);
    CHECK(g.house.objectAt({1, 1})->type == Tool::Lamp);
    CHECK(g.interact({9.5, 6.5}));
    g.tick(1. / 3);
    CHECK(std::abs(g.current().x - 7.1) < .0001 && std::abs(g.current().z - 9.7) < .0001);
}

void freeEditing() {
    Game g;
    CHECK(g.buy(0, 0));
    Plan room{Tool::Room, {1.3, 2.1}, {5.5, 5.7}};
    CHECK(g.quote(room).cost == 936 && g.build(room));
    CHECK(g.build({Tool::Door, {3.5, 5.7}}));
    CHECK(g.build({Tool::Window, {5.5, 4}}));
    Plan resize{Tool::Wall, room.end, {6.5, 6.2}, 0, true};
    int funds = g.funds;
    CHECK(g.quote(resize).cost == 180 && g.build(resize) && g.funds == funds - 180);
    for (auto w : g.house.walls) {
        if (w.type == Tool::Door) CHECK(w.length == 1 && std::abs(w.at.z - 6.2f) < .001f);
        if (w.type == Tool::Window) CHECK(w.length == 1 && std::abs(w.at.x - 6.5f) < .001f);
    }
    CHECK(g.undo() && g.funds == funds);
    g.funds = 0;
    CHECK(!g.build(resize) && g.funds == 0);
    g.funds = funds;
    CHECK(g.redo());
    int angle = rotationFromRadians(23 * 3.14159265f / 180);
    CHECK(rotateBy(rotateBy(angle, 1), -1) == angle);
    CHECK(std::abs(rotationRadians(angle) - .40142573f) < .00001f);
    CHECK(g.build({Tool::Chair, {3.5, 4.1}, {}, angle}));
    CHECK(g.interact({3.5, 4.1}));
    g.tick(5);
    CHECK(g.current().activity() == Tool::Chair);
    TestSave save;
    CHECK(g.save(save.path));
    Game loaded;
    CHECK(loaded.load(save.path) && loaded.house.objects.back().rotation == angle);
    Game shape;
    CHECK(shape.buy(0, 0));
    CHECK(shape.build({Tool::Curve, {3, 5}, {7, 5}, 2}));
    CHECK(enclosedFloors(shape.house).empty());
    CHECK(shape.build({Tool::Wall, {3, 5}, {7, 5}}));
    auto strips = enclosedFloors(shape.house);
    CHECK(!strips.empty());
    CHECK(std::any_of(strips.begin(), strips.end(),
                      [](auto& s) { return s.includes({5, 4}) || s.includes({5, 6}); }));
    CHECK(shape.undo() && enclosedFloors(shape.house).empty());
}

void angledFurniture() {
    std::array<bool, 24> seen{};
    for (int step = 0; step < 24; ++step) {
        const int r = rotateBy(0, step);
        CHECK(r >= 0 && r < 24 && !seen[r]);
        seen[r] = true;
        if (step % 6 == 0) CHECK(r == step / 6);
        CHECK(rotateBy(r, -step) == 0 && rotateBy(r, 24) == r && rotateBy(rotateBy(r, 1), -1) == r);
        CHECK(std::abs(rotationRadians(r) - step * std::numbers::pi_v<float> / 12) < .00001f);
        const Cell span = footprint(Tool::Bed, r);
        Object obj{{4 - .5f * span.x, 4 - .5f * span.z}, Tool::Bed, r};
        const float s = std::sin(rotationRadians(r)), c = std::cos(rotationRadians(r));
        Cell tip{4 + .9f * c, 4 - .9f * s};
        CHECK(contains(obj, tip) && !contains(obj, {4 + .6f * s, 4 + .6f * c}));
        CHECK(std::abs(toObjectLocal(obj, tip).x - .9f) < .0001f);
        CHECK(rotateBy(r, 6) == rotateBy(0, step + 6));
    }
    Game g;
    CHECK(g.buy(0, 0));
    const int r = rotateBy(0, 3);
    const auto dim = dimensions(Tool::Bed, r);
    CHECK(std::abs(dim.x - 2.086f) < .001f && std::abs(dim.x - dim.z) < .0001f);
    CHECK(!g.build({Tool::Bed, {4, 4}, {}, 24}));
    CHECK(!g.build({Tool::Bed, {.95, 4}, {}, r}));
    CHECK(g.build({Tool::Bed, {4, 4}, {}, r}));
    CHECK(g.house.objectAt({4.6, 3.4}) && !g.house.objectAt({4.7, 4.7}));
    const auto bed = g.house.objects.front();
    CHECK(!obstructs(bed, {4.45, 4.8}, {4.92, 4.8}));
    CHECK(obstructs(bed, {3, 5}, {5, 3}));
    CHECK(!g.build({Tool::Wall, {3, 5}, {5, 3}}));
    CHECK(g.build({Tool::Wall, {4.45, 4.8}, {4.92, 4.8}}) && g.undo());
    CHECK(!g.build({Tool::Pool, {3.86, 3.86}, {4.14, 4.14}}));
    CHECK(g.build({Tool::Pool, {4.7, 4.7}, {4.95, 4.95}}) && g.undo());
    // Parallel beds with overlapping axis-aligned bounds but a clear 5 cm gap.
    CHECK(!g.build({Tool::Bed, {4.6, 4.6}, {}, r}));
    CHECK(g.build({Tool::Bed, {4.72, 4.72}, {}, r}));
    CHECK(!furnitureOverlap(g.house.objects[0], g.house.objects[1]));
    CHECK(g.interact({4, 4}));
    g.tick(4);
    CHECK(g.current().busy() && g.activeObject()->rotation == r);
    TestSave save;
    CHECK(g.save(save.path) && g.load(save.path) && g.activeObject()->rotation == r);
    const int funds = g.funds;
    CHECK(g.moveItem(g.house.objects[1].at, {Tool::Bed, {7.25, 6.5}, {}, rotateBy(r, 1)}));
    CHECK(g.funds == funds && g.undo() && g.redo());
    CHECK(g.house.objectAt({7.25, 6.5})->rotation == rotateBy(r, 1));

    Game walk;
    CHECK(walk.buy(0, 0) && walk.build({Tool::Bed, {6.5, 6.5}, {}, r}));
    CHECK(walk.interact({6.5, 2.5}));
    const Object& obstacle = walk.house.objects.front();
    for (int i = 0; i < 100 && walk.current().moving(); ++i) {
        Cell previous{walk.current().x, walk.current().z};
        walk.tick(.05);
        CHECK(!obstructs(obstacle, previous, {walk.current().x, walk.current().z}));
    }
    CHECK(!walk.current().moving() && walk.current().x == 6.5 && walk.current().z == 2.5);
}

void curvedWalls() {
    CHECK(price(Tool::Curve) == 90 && !isFurniture(Tool::Curve));
    for (int shape = 0; shape < 4; ++shape) {
        const Plan arc{Tool::Curve, {4, 6}, {8, 6}, shape};
        const auto spans = planWalls(arc);
        CHECK(spans.size() >= 8 && spans.size() % 2 == 0);
        const auto middle = spans[spans.size() / 2].at;
        const double rise = shape < 2 ? std::sqrt(8.) - 2. : 2.;
        CHECK(std::abs(middle.x - 6) < .0001);
        CHECK(std::abs(middle.z - (6 + (shape % 2 ? rise : -rise))) < .0001);
        const double expected = shape < 2 ? std::sqrt(2.) * std::numbers::pi : 2 * std::numbers::pi;
        CHECK(std::abs(arcLength(arc) - expected) < .0001);
        Cell join = arc.start;
        for (const Wall& s : spans) {
            CHECK(s.type == Tool::Wall && std::hypot(s.at.x - join.x, s.at.z - join.z) < .0001);
            join = wallEnd(s);
        }
        CHECK(std::hypot(join.x - arc.end.x, join.z - arc.end.z) < .0001);
        Game g;
        CHECK(g.buy(0, 0));
        const int balance = g.funds;
        const auto quote = g.quote(arc);
        CHECK(quote.valid && quote.cost == int(std::ceil(expected * 90)));
        g.funds = quote.cost - 1;
        CHECK(!g.build(arc) && g.house.walls.empty() && !g.canUndo());
        g.funds = balance;
        CHECK(g.build(arc) && g.house.walls.size() == spans.size() && g.funds == balance - quote.cost);
        CHECK(!g.build(arc));
        CHECK(!g.build({Tool::Curve, arc.end, arc.start, shape ^ 1}));
        CHECK(g.undo() && g.house.walls.empty() && g.funds == balance);
        CHECK(g.redo() && g.house.walls.size() == spans.size() && g.funds == balance - quote.cost);
        TestSave save;
        CHECK(g.save(save.path) && g.load(save.path) && g.house.walls.size() == spans.size());
        CHECK(!g.quote(arc).valid && g.funds == balance - quote.cost);
    }
    Game g;
    CHECK(g.buy(0, 0));
    // A 2.002 m radius crosses a whole-dollar boundary only when billing the true
    // arc. Pricing the shorter rendering chords would undercharge this edit by $1.
    const Plan rounded{Tool::Curve, {4, 6}, {8.004, 6}, 2};
    double chords = 0;
    for (const auto& wall : planWalls(rounded))
        chords += wall.length;
    CHECK(std::ceil(chords * 90) == 566 && g.quote(rounded).cost == 567);
    const Plan half{Tool::Curve, {4, 6}, {8, 6}, 2};
    CHECK(g.build({Tool::Curve, {4, 6}, {6, 4}}));
    CHECK(g.quote(half).cost == int(std::ceil(std::numbers::pi * 90)));
    CHECK(g.build(half) && g.house.walls.size() == planWalls(half).size());
    CHECK(!g.build({Tool::Curve, {1, 1}, {8, 1}, 2}));         // Bulge outside lot.
    CHECK(!g.build({Tool::Curve, {4.5, 8.5}, {8.5, 8.5}, 3})); // Resident.
    CHECK(!g.build({Tool::Curve, {1, 1}, {1, 1}}));

    Game blocked;
    CHECK(blocked.buy(0, 0));
    CHECK(blocked.build({Tool::Chair, {6, 4}}));
    CHECK(!blocked.build(half) && blocked.house.walls.empty() && blocked.undo());
    CHECK(blocked.build({Tool::Pool, {5.6, 3.8}, {6.4, 4.2}}));
    CHECK(!blocked.build(half) && blocked.house.walls.empty() && blocked.undo());
    CHECK(blocked.build(half));
    CHECK(!blocked.build({Tool::Chair, {6, 4}}));
    CHECK(blocked.build({Tool::Curve, {4, 6}, {8, 6}, 3}));
    CHECK(!blocked.interact({6, 6})); // Opposing arcs form a closed boundary.
}

} // namespace

void simulationScenarios(bool benchmark);
int main(int argc, char** argv) {
    try {
        simulationScenarios(argc == 2 && std::string(argv[1]) == "--benchmark");
        lots();
        construction();
        objectTable();
        orderResults();
        historyAndMoney();
        relocation();
        starterHome();
        movement();
        savingBesideCorners();
        needs();
        timedActions();
        automaticCare();
        autonomousWalks();
        autonomousChoices();
        autonomousHousehold();
        employment();
        persistence();
        overnightShift();
        olderSaves();
        expandedHousehold();
        friendsAndActions();
        furnishedHomes();
        landscaping();
        gridConstruction();
        wallClearance();
        wallJunctions();
        gridDiagonals();
        metricConstruction();
        metricResidents();
        precisionPicking();
        freeEditing();
        angledFurniture();
        curvedWalls();
        std::cout << "Daybloom gameplay tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
