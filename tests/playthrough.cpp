#include "app.hpp"
#include "layout.hpp"
#include "camera.hpp"
#include "materials.hpp"
#include "measurements.hpp"
#include "plans.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <cstdio>
#include <fstream>
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

#include <source_location>
#include <stdexcept>

namespace toon {
namespace fs = std::filesystem;
using std::to_string;

void App::smoke(const fs::path& directory) {
    sound = false;
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    auto capture = [&](const char* name) {
        auto path = directory / (std::string(name) + ".png");
        frame(w, h, {}, 0, path.string());
        if (!fs::is_regular_file(path)) throw std::runtime_error("No screenshot for " + path.string());
    };
    auto click = [&](float x, float y) {
        Input event;
        event.mouse = {x * ui.scale, y * ui.scale};
        event.press = event.release = true;
        frame(w, h, event, 0);
    };
    auto require = [](const auto& value, std::source_location line = std::source_location::current()) {
        if (!value) throw std::runtime_error("UI smoke test failed on line " + to_string(line.line()));
    };
    auto worldClick = [&](glm::vec3 pos, bool down = true, bool up = true, bool shift = false) {
        auto pixel = projectPixel(matrix, pos, {w, h});
        require(pixel.has_value());
        auto ray = pointerRay(matrix, *pixel, {w, h});
        require(glm::length(glm::cross(pos - ray.start, glm::normalize(ray.delta))) < .002f);
        Input event;
        event.mouse = *pixel;
        event.shift = shift;
        event.press = down;
        event.release = up;
        frame(w, h, event, 0);
    };
    auto key = [&](int code) {
        Input event;
        event.keys[code] = true;
        frame(w, h, event, 0);
    };
    capture("title");
    float cx = ui.w / 2, cy = ui.h / 2;
    click(ui.w * .072f + 175, cy + 88);
    require(screen == Screen::Gallery);
    click(ui.w - 100, ui.h - 63);
    require(galleryPage == 3);
    capture("portraits");
    key(GLFW_KEY_ESCAPE);
    click(ui.w * .072f + 175, cy - 44);
    require(screen == Screen::Creator);
    capture("creator");
    previewYaw = -1.5707963f;
    capture("quinn-side");
    previewYaw = -3.14159265f;
    capture("quinn-back");
    previewYaw = 0;
    click(cx + 475, cy - 315);
    require(creatorZoom > 2);
    capture("face");
    // The posed surface of everyone on screen, measured on the CPU.
    auto resident = [&] {
        std::vector<Vertex> vertices;
        for (const auto& pose : models.pose(game, scene))
            models.append(vertices, pose);
        require(!vertices.empty());
        return vertices;
    };
    auto checkHead = [&](const char* shot) {
        Character original = game.current().person;
        auto initial = resident();
        auto crown = [](const auto& vertices) {
            float y = 0;
            for (auto& v : vertices)
                y = std::max(y, v.pos.y);
            return y;
        };
        float height = crown(initial);
        require(std::abs(height - metric::residentHeight(original.female)) < .001f);
        auto sole = std::min_element(initial.begin(), initial.end(),
                                     [](const Vertex& a, const Vertex& b) { return a.pos.y < b.pos.y; });
        require(std::abs(sole->pos.y) < .001f);
        require(std::any_of(initial.begin(), initial.end(), [&](const Vertex& v) {
            return v.pos.y > height - .05f && v.surface == Surface::Hair;
        }));
        for (const auto& v : initial) {
            require(v.texture == (original.female ? 5 : 6));
            if (v.pos.y < height - .30f) require(v.color.a == 0 && v.color.g == 0);
        }
        std::vector<Vertex> portrait;
        auto atlas = models.portrait(portrait, original);
        require(!atlas.pixels.empty() && portrait.size() == initial.size() && crown(portrait) == height);
        game.current().person.face = 2;
        auto round = resident();
        require(round.size() == initial.size());
        bool jawChanged = false;
        for (size_t i = 0; i < initial.size(); ++i)
            if (glm::distance(initial[i].pos, round[i].pos) > .002f) {
                require(initial[i].pos.y > height - .30f);
                jawChanged = true;
            }
        require(jawChanged);
        game.current().person.hairStyle = 3;
        require(crown(resident()) > height + .02f);
        game.current().person.hair = original.female ? 3 : 4;
        game.current().person.skin = original.female ? 4 : 0;
        capture(shot);
        game.current().person = original;
    };
    checkHead("flor-custom");
    click(cx + 475, cy - 315);
    click(cx - 330, cy - 76);
    require(creatorTab == 1);
    capture("wardrobe");
    auto originalLook = game.current().person;
    game.current().person.hairStyle = 1;
    game.current().person.outfitStyle = 2;
    game.current().person.outfit = 3;
    capture("variation");
    game.current().person = originalLook;
    click(cx - 467, cy - 76);
    click(cx - 360, cy - 209);
    Input type;
    type.letters = "Maya";
    frame(w, h, type, 0);
    require(game.current().person.name == "Maya");
    game.current().person.name = "Flor";
    click(cx - 176, cy - 145);
    require(!game.current().person.female);
    capture("creator-male");
    creatorZoom = 4.3f;
    capture("elio-face");
    checkHead("elio-custom");
    creatorZoom = 1;
    previewYaw = -1.5707963f;
    capture("manny-side");
    previewYaw = -3.14159265f;
    capture("manny-back");
    previewYaw = 0;
    click(cx - 421, cy - 145);
    click(cx - 259, cy + 313);
    require(screen == Screen::World);
    capture("worlds");
    // Visit the other two districts before buying Shell Lane. Returning to the
    // world picker must leave the household budget intact and reset lot choice.
    for (int district : {1, 2}) {
        click(cx + (district - 1) * 365, cy);
        require(screen == Screen::Lot && world == district && lot == 0);
        capture(district == 1 ? "lots-maple" : "lots-peachbank");
        click(cx - 204, cy - 70);
        require(lot == 1);
        key(GLFW_KEY_ESCAPE);
        require(screen == Screen::World && game.funds == 20000);
    }
    click(cx - 350, cy);
    require(screen == Screen::Lot && world == 0 && lot == 0);
    capture("lots");
    click(cx + 276, cy + 256);
    require(screen == Screen::Build && game.funds == 18200);
    require(!hideGrid && !quarterTiles);
    until = 0;
    capture("empty");
    key(GLFW_KEY_G);
    require(hideGrid && !movingItem);
    pitch = .13f;
    zoom = 3.9f;
    pan = {-2.f, -2.f};
    capture("garden");
    resetView();
    frame(w, h, {}, 0);
    worldClick({3.25f, 0, 3.3f}, true, false);
    worldClick({7.45f, 0, 6.9f}, false, true);
    if (!(game.house.walls.size() == 4 && game.funds == 17240))
        throw std::runtime_error("Room placement failed, balance " + to_string(game.funds));
    require(game.house.regions.front().at == Cell{3, 3} && game.house.regions.front().width == 4);
    key(GLFW_KEY_G);
    capture("room");
    // Both side faces must actually share each miter vertex. Two square
    // boxes meeting on their centerlines leave the outer vertex missing.
    auto joinedAt = [&](glm::vec3 point) {
        glm::vec3 normal{};
        for (const auto& v : mesh.solid) {
            if (std::abs(v.normal.y) > .001f || glm::distance(v.pos, point) > .0001f) continue;
            if (glm::length(glm::cross(normal, v.normal)) > .1f) return true;
            normal = v.normal;
        }
        return false;
    };
    require(joinedAt({3 - .0625f, 2.404f, 3 - .0625f})); // Outer plaster
    require(joinedAt({3 + .0625f, 2.404f, 3 + .0625f})); // Inner plaster
    require(joinedAt({7 + .0815f, .235f, 7 + .0815f}));  // Cutaway trim
    toggleMove();
    worldClick({7.05f, 0, 6.9f}, true, false);
    require(drag && drag->editCorner);
    worldClick({8.45f, 0, 7.4f}, false, true);
    require(game.house.regions.front().width == 5);
    capture("resized");
    require(game.undo() && game.funds == 17240);
    toggleMove();
    chooseTool(Tool::Door);
    worldClick({5.13f, 0, 6.9f});
    require(game.house.walls.size() == 6);
    chooseTool(Tool::Wall);
    worldClick({7.45f, 0, 3.3f});
    require(chainStart.has_value());
    worldClick({9.55f, 0, 5.1f}, false, false);
    require(joinedAt({7 + .114f, .2965f, 3 + (1.f + std::sqrt(2.f)) * .114f}));
    worldClick({9.55f, 0, 5.1f});
    require(game.house.walls.size() == 7);
    require(std::abs(game.house.walls.back().angle - .785398f) < .001f);
    capture("diagonal");
    Input endChain;
    endChain.secondary = true;
    frame(w, h, endChain, 0);
    require(!chainStart);
    // Inspect the three-way joint and the outside corner from above the trim.
    wallMode = 2;
    zoom = 3.25f;
    pitch = 1.19f;
    pan = {1.f, -3.65f};
    capture("wall-joints");
    require(joinedAt({7 + .086f, 2.4505f, 7 + .086f}));
    require(joinedAt({7 + .086f, 2.4505f, 3 + (1.f + std::sqrt(2.f)) * .086f}));
    require(joinedAt({7 + (std::sqrt(2.f) - 1.f) * .086f, 2.4505f, 3 - .086f}));
    // The first metre from the junction can also be an opening. Its outer
    // corner must remain shared while the opposite jamb stays square.
    for (auto opening : {Tool::Window, Tool::Door}) {
        require(game.build(gridPlan({opening, {7, 3.5}}, game.size())));
        frame(w, h, {}, 0);
        require(joinedAt({7 + (std::sqrt(2.f) - 1.f) * .086f, 2.4505f, 3 - .086f}));
        require(joinedAt({7 - .086f, 2.4505f, 3 + .086f}));
        require(game.undo());
    }
    wallMode = 0;
    capture("wall-joints-cutaway");
    require(joinedAt({7 - (std::sqrt(2.f) - 1.f) * .086f, 2.4505f, 3 + .086f}));
    resetView();
    key(GLFW_KEY_F2);
    require(section == 1 && screen == Screen::Build);
    key(GLFW_KEY_F5);
    require(quarterTiles);
    worldClick({5.25f, 0, 4.96f}, true, false, true);
    worldClick({5.64073f, 0, 5.88050f}, false, true, true);
    require(game.house.objects.size() == 1 && centerOf(game.house.objects[0]) == Cell{5.25, 5} &&
            game.house.objects[0].rotation == rotateBy(0, 3));
    require(game.undo());
    key(GLFW_KEY_F5);
    rotation = 0;
    key(GLFW_KEY_PERIOD);
    require(rotation == rotateBy(0, 3));
    worldClick({5.25f, 0, 4.96f});
    require(game.house.objects.size() == 1 && centerOf(game.house.objects[0]) == Cell{5.5, 5});
    capture("grid");
    chooseTool(Tool::Wall);
    worldClick({5, 0, 5}); // A click inside the sofa must not trap the next wall there.
    require(!scene.valid && !chainStart && !drag);
    worldClick({4, 0, 4}, true, false);
    worldClick({4, 0, 6}, false, true);
    require(game.house.walls.size() == 8 && game.house.walls.back().at == Cell{4, 4});
    require(game.undo());
    Input undo;
    undo.ctrl = true;
    undo.keys[GLFW_KEY_Z] = true;
    frame(w, h, undo, 0); // Remove the sofa, start a chain, then restore the sofa under it.
    worldClick({5, 0, 5});
    require(chainStart == Cell{5, 5});
    Input redo;
    redo.ctrl = true;
    redo.keys[GLFW_KEY_Y] = true;
    frame(w, h, redo, 0);
    require(!chainStart && game.house.objects.size() == 1);
    for (int i = 0; i < 3; i++)
        frame(w, h, undo, 0);
    require(game.funds == 17240);
    key(GLFW_KEY_F3);
    chooseTool(Tool::Window);
    worldClick({5.4f, 1.32f, 3.f});
    require(game.house.walls.size() == 6);
    frame(w, h, undo, 0);
    chooseTool(Tool::Curve);
    key(GLFW_KEY_R);
    key(GLFW_KEY_R);
    require(rotation == 2);
    worldClick({3.25f, 0, 3.3f}, true, false);
    worldClick({7.45f, 0, 3.3f}, false, true);
    require(game.house.walls.size() > 8);
    until = 0;
    capture("arc");
    frame(w, h, undo, 0);
    require(game.funds == 17240 && game.house.walls.size() == 4);
    click(cx - 231, 49);
    require(game.house.walls.empty() && game.funds == 18200);
    click(90, 191);
    require(!game.house.objects.empty() && game.funds == 13040);
    until = 0;
    zoom = 1.14f;
    capture("build");
    key(GLFW_KEY_T);
    require(pitch > 1.5f);
    capture("overhead");
    key(GLFW_KEY_T);
    require(pitch < 1.f);
    Input orbit;
    orbit.dragging = orbit.orbit = true;
    orbit.delta = {90, 35};
    frame(w, h, orbit, 0);
    require(yaw < .4f && pitch > .7f);
    Input edge;
    edge.pointerInside = true;
    edge.mouse = {3, h * .5f};
    frame(w, h, edge, .05);
    require(pan.x < -.1f);
    key(GLFW_KEY_HOME);
    require(pan == Point(0.f));
    zoom = 1.14f;
    frame(w, h, {}, 0);
    // A held right drag keeps scrolling. The view starts softly, then settles on the target.
    Input scroll;
    scroll.dragging = true;
    scroll.mouse = {w * .6f, h * .3f};
    scroll.pull = {h * .15f, 0};
    frame(w, h, scroll, 1. / 60);
    const float firstStep = pan.x, firstShown = view.pan.x;
    frame(w, h, scroll, 1. / 60);
    require(firstStep > 0 && pan.x > firstStep * 1.9f);
    require(firstShown > 0 && firstShown < firstStep * .5f);
    for (int i = 0; i < 60; ++i)
        frame(w, h, {}, 1. / 60);
    require(glm::distance(view.pan, pan) < .001f);
    // The ground under the pointer stays put throughout an animated zoom.
    Input wheel;
    wheel.mouse = {w * .62f, h * .34f};
    auto under = [&] {
        const auto ray = pointerRay(matrix, wheel.mouse, {w, h});
        return ray.start - ray.delta * (ray.start.y / ray.delta.y);
    };
    const auto anchor = under();
    const float startHeight = view.height;
    wheel.scroll = 2;
    for (int i = 0; i < 40; ++i) {
        frame(w, h, wheel, 1. / 60);
        wheel.scroll = 0;
        require(glm::distance(under(), anchor) < .02f);
        if (!i) require(view.height < startHeight && view.height > startHeight * .9f);
    }
    require(view.height < startHeight * .75f);
    // The plan view glides in and out. Orbiting turns it without leaving it.
    Input plan;
    plan.keys[GLFW_KEY_T] = true;
    frame(w, h, plan, 1. / 60);
    require(pitch > 1.5f && view.pitch < 1.f);
    for (int i = 0; i < 9; ++i)
        frame(w, h, {}, 1. / 60);
    frame(w, h, {}, 1. / 60, (directory / "overhead-turn.png").string());
    const float planYaw = yaw;
    frame(w, h, orbit, 0);
    require(pitch > 1.5f && yaw != planYaw);
    key(GLFW_KEY_T);
    require(pitch < 1.f);
    key(GLFW_KEY_HOME);
    zoom = 1.14f;
    click(478, ui.h - 211);
    require(section == 1 && tool == Tool::Sofa);
    capture("furnish");
    Input hover;
    hover.mouse = *projectPixel(matrix, {6.f, 0, 7.5f}, {w, h});
    frame(w, h, hover, 0, (directory / "placement.png").string());
    require(scene.preview && scene.valid && scene.preview->start == Cell{6, 7.5});
    click(ui.w - 42, ui.h - 102);
    require(firstTile == 7);
    click(332, ui.h - 102);
    require(firstTile == 0);
    click(374, ui.h - 152);
    require(favourites[int(Tool::Sofa)]);
    click(778, ui.h - 211);
    require(section == 4);
    click(ui.w - 184, ui.h - 213);
    require(searching);
    Input search;
    search.letters = "sink";
    frame(w, h, search, 0);
    require(query == "sink");
    click(406, ui.h - 100);
    require(tool == Tool::Sink && !searching);
    click(ui.w - 58, ui.h - 213);
    require(collapsed);
    click(cx, ui.h - 46);
    require(!collapsed);
    click(205, ui.h - 84);
    require(section == 3 && category == 1 && query.empty());
    capture("living");
    click(578, ui.h - 211);
    require(section == 2);
    capture("terrain");
    click(378, ui.h - 211);
    require(section == 0);
    // Exercise the compact layout with the minimum logical canvas width.
    ui.frame(1240, 800, {735, 588}, true);
    buildBar({});
    require(section == 4);
    ui.frame(1240, 800, {370, 588}, true);
    buildBar({});
    require(section == 0);
    frame(w, h, {}, 0);
    key(GLFW_KEY_M);
    worldClick({6.5f, .3f, 2.5f});
    require(moveFrom.has_value());
    worldClick({6.5f, 0, 7.5f});
    require(game.house.objectAt({6.5f, 7.5f}) && game.funds == 13040);
    click(cx - 231, 49);
    require(game.house.objectAt({6.5f, 2.5f}) && game.funds == 13040);
    click(ui.w - 152, 49);
    require(screen == Screen::Live);
    worldClick({6.28f, 0, 9.81f});
    require(contextTarget && *contextTarget == Cell{6.5, 9.5});
    capture("go-here");
    // Neither pointing at open ground nor its action menu draws a tile marker.
    const auto menuMesh = mesh.solid.size();
    key(GLFW_KEY_ESCAPE);
    frame(w, h, {}, 0);
    require(mesh.solid.size() == menuMesh);
    Input ground;
    ground.mouse = *projectPixel(matrix, {6.28f, 0, 9.81f}, {w, h});
    frame(w, h, ground, 0);
    require(scene.hover && mesh.solid.size() == menuMesh);
    ground.mouse = *projectPixel(matrix, {9.5f, 1.44f, 5.5f}, {w, h});
    frame(w, h, ground, 0);
    require(mesh.solid.size() > menuMesh);
    zoom = 1.32f;
    capture("live");
    for (int hour : {12, 17, 21}) {
        const auto old = game.minute;
        game.minute = 60 * hour;
        capture(hour == 12 ? "noon" : hour == 17 ? "golden" : "evening");
        game.minute = old;
    }
    click(cx + 435, ui.h - 94);
    require(dialog == Dialog::Jobs);
    capture("careers");
    click(cx + 185, cy + 125);
    require(game.current().career == 2);
    click(cx + 437, ui.h - 50);
    require(game.current().working());
    game.speed = 3;
    frame(w, h, {}, 8.1);
    require(game.funds == 13400);
    capture("payday");
    game.speed = 1;
    worldClick({9.5f, 1.44f, 5.5f});
    require(contextTarget.has_value());
    capture("actions");
    click(actionCenter.x, actionCenter.y - 74);
    require(!contextTarget);
    for (int i = 0; i < 100 && game.current().moving(); ++i)
        frame(w, h, {}, .1);
    require(game.current().activity() == Tool::Fridge);
    until = 0;
    capture("meal");
    frame(w, h, {}, 7.1);
    require(game.current().hunger > 98);
    require(game.current().autonomy() == Autonomy::Intelligent);
    click(98, 160);
    require(game.current().autonomy() == Autonomy::Basic);
    key(GLFW_KEY_ESCAPE);
    require(dialog == Dialog::Pause);
    capture("pause");
    overwrite = false;
    click(cx, cy - 36);
    require(!dirty);
    game = Game{};
    go(Screen::Home);
    click(ui.w * .072f + 175, cy + 22);
    require(screen == Screen::Live && game.funds == 13400 && game.current().autonomy() == Autonomy::Basic);
    const auto started = glfwGetTime();
    for (int i = 0; i < 60; ++i) {
        glfwPollEvents();
        frame(w, h, {}, 1. / 60);
    }
    std::ofstream(directory / "performance.txt")
        << "60 Live frames took " << glfwGetTime() - started << " seconds\n";
    game.minute = 21 * 60;
    click(98, 160);
    require(game.current().autonomy() == Autonomy::Off);
    worldClick({3.25f, .42f, 3.5f});
    require(contextTarget.has_value());
    click(actionCenter.x, actionCenter.y - 74);
    for (int i = 0; i < 100 && game.current().moving(); ++i)
        frame(w, h, {}, .1);
    require(game.current().activity() == Tool::Bed);
    until = 0;
    capture("night");
    game = Game{};
    game.current().person.outfit = 2;
    go(Screen::Creator);
    click(cx + 446, cy + 286);
    require(game.count() == 2);
    capture("household");
    click(cx - 259, cy + 313);
    click(cx, cy);
    require(screen == Screen::Lot);
    capture("mountains");
    click(cx + 370, cy + 152);
    require(screen == Screen::Live && game.count() == 2);
    until = 0;
    capture("family");
    // Compare sizes without perspective foreshortening or the live HUD.
    {
        Game room;
        require(room.addResident({"Elio", false, 2, 1, 0}) && room.buy(0, 0));
        room.member(0).person.outfit = 2;
        room.member(0).x = 4.35;
        room.member(1).x = 7.22;
        room.member(0).z = room.member(1).z = 6;
        room.house.walls = {{{2, 5}, true, Tool::Wall, 0, 3.77f},
                            {{5.77f, 5}, true, Tool::Door},
                            {{6.77f, 5}, true, Tool::Wall, 0, 3.23f}};
        room.house.regions = {{{2, 5}, 8, 6, Tool::Floor, 0}};
        room.house.objects = {
            {{3.15f, 5.5f}, Tool::Chair}, {{4.69f, 5.5f}, Tool::Fridge}, {{7.65f, 5.5f}, Tool::Counter}};
        SceneOptions view{.building = true,
                          .eye = {6, 1.12f, 11},
                          .focus = {6, .87f, 6},
                          .cameraYaw = 0,
                          .fullWalls = true,
                          .hideGrid = true};
        buildWorld(&room, view);
        const float half = 2.85f * h / w;
        auto projection = glm::ortho(-2.85f, 2.85f, half, -half, .06f, 80.f);
        auto camera = projection * glm::lookAt(view.eye, view.focus, glm::vec3(0, 1, 0));
        ui.frame(w, h, {}, false);
        ui.fill({0, ui.h - 150, ui.w, 150}, paper);
        auto dimension = [&](float x, const char* name, float metres) {
            auto pixel = projectPixel(camera, {x, 0, 6}, {ui.w, ui.h});
            require(pixel.has_value());
            char value[24];
            std::snprintf(value, sizeof(value), "%.2f m", metres);
            ui.text(name, pixel->x, ui.h - 98, 22, muted, Font::Bold, .5f);
            ui.text(value, pixel->x, ui.h - 56, 37, ink, Font::Title, .5f);
        };
        for (const auto& item : room.house.objects)
            dimension(centerOf(item).x, item.type == Tool::Chair ? "Chair back" : label(item.type),
                      objectSize(item.type).y);
        for (int i = 0; i < room.count(); ++i) {
            const auto& r = room.member(i);
            dimension(float(r.x), r.person.name.c_str(), metric::residentHeight(r.person.female));
        }
        dimension(room.house.walls[1].at.x + .5f, "Door opening", metric::doorHeight);
        auto path = directory / "scale.png";
        renderer.draw(mesh, residents, ui.vertices, camera, sky, sceneLighting(room, view, camera),
                      path.string());
        require(std::filesystem::is_regular_file(path));
        frame(w, h, {}, 0);
    }
    // No orders after move-in. Both residents should leave their spawn positions.
    {
        const Game movedIn = game;
        frame(w, h, {}, .25);
        for (int i = 0; i < game.count(); ++i) {
            const auto& r = game.member(i);
            require(r.automaticAction() && r.moving());
            require(std::hypot(r.x - movedIn.member(i).x, r.z - movedIn.member(i).z) > .5);
        }
        capture("exploring");
        click(98, 160);
        require(game.current().autonomy() == Autonomy::Basic && !game.current().moving());
        click(98, 160);
        require(game.current().autonomy() == Autonomy::Off);
        click(98, 160);
        require(game.current().autonomy() == Autonomy::Intelligent);
        game = movedIn;
        until = 0;
        frame(w, h, {}, 0);
    }
    // Reuse the live scene for a close-up without the HUD covering either head.
    {
        auto view = scene;
        auto& a = game.member(0);
        auto& b = game.member(1);
        view.focus = {float(a.x + b.x) * .5f, 1.49f, float(a.z + b.z) * .5f};
        view.eye = view.focus + glm::vec3(0, .05f, 2.45f);
        auto projection = glm::perspective(glm::radians(23.f), float(w) / h, .06f, 180.f);
        projection[1][1] *= -1;
        auto camera = projection * glm::lookAt(view.eye, view.focus, glm::vec3(0, 1, 0));
        auto path = directory / "resident-heads.png";
        renderer.draw(mesh, residents, {}, camera, sky, sceneLighting(game, view, camera), path.string());
        require(std::filesystem::is_regular_file(path));
    }
    pan = Point(-.2f, 1.3f);
    pitch = .26f;
    yaw = -.45f;
    zoom = 4.1f;
    capture("interior");
    {
        // Every textured triangle needs a usable projection. A collapsed one smears its
        // texture into streaks and leaves the normal map without a tangent.
        const auto lighting = sceneLighting(game, scene, matrix);
        std::array<int, size_t(Surface::Count)> used{};
        std::array<glm::vec2, size_t(Surface::Count)> density{};
        density.fill({1e9f, 0.f});
        auto triangles = backdrop.mesh.solid;
        triangles.insert(triangles.end(), mesh.solid.begin(), mesh.solid.end());
        for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
            const auto &a = triangles[i], &b = triangles[i + 1], &c = triangles[i + 2];
            if (!lighting.materials[size_t(a.surface)].maps.x || a.texture != 0) continue;
            const float area = glm::length(glm::cross(b.pos - a.pos, c.pos - a.pos));
            if (area < 1e-5f) continue;
            // Water paints in world metres. Its vertex UVs carry the bank distances.
            auto uv = [](const Vertex& p) {
                return p.surface == Surface::Water ? glm::vec2(p.pos.x, p.pos.z) : p.uv;
            };
            const auto u = uv(b) - uv(a), v = uv(c) - uv(a);
            const float covered = std::abs(u.x * v.y - u.y * v.x) / area;
            require(std::isfinite(covered));
            ++used[size_t(a.surface)];
            auto& range = density[size_t(a.surface)];
            range.x = std::min(range.x, covered);
            // Rounded shapes gather their texture at the far pole. Flat faces have no such excuse.
            if (a.normal == b.normal && b.normal == c.normal) range.y = std::max(range.y, covered);
        }
        std::ofstream coverage(directory / "texture-density.txt");
        bool even = true;
        for (size_t i = 0; i < used.size(); ++i) {
            if (!used[i]) continue;
            coverage << "surface " << i << ", " << used[i] << " triangles, at least " << density[i].x
                     << " times true area, flat faces at most " << density[i].y << '\n';
            // Trunks and stems taper to a third of their width, which tightens the texture to match.
            even = even && density[i].x > .5f && density[i].y < 4.f;
        }
        coverage.close();
        require(even);
        for (auto s : {Surface::Oak, Surface::Painted, Surface::Cloth, Surface::Plaster, Surface::Floor,
                       Surface::Ceramic, Surface::Metal, Surface::Tile, Surface::Roof, Surface::Brick,
                       Surface::Paving, Surface::Asphalt, Surface::Turf, Surface::Hedge, Surface::Bark})
            require(used[size_t(s)] > 0);

        buildWorld(nullptr, scene);
        WorldMesh samples;
        drawMaterialSamples(samples.solid);
        auto view = scene;
        view.previewHour = 10;
        view.focus = {0, .3f, .1f};
        view.eye = {0, 4.1f, 5.7f};
        auto projection = glm::perspective(glm::radians(46.f), float(w) / h, .06f, 180.f);
        projection[1][1] *= -1;
        auto camera = projection * glm::lookAt(view.eye, view.focus, glm::vec3(0, 1, 0));
        auto light = sceneLighting(game, view, camera);
        light.features.x = 0; // The shadow map frames the lot.
        light.settings.w = 0;
        auto shoot = [&](const char* name) {
            auto path = directory / (std::string(name) + ".png");
            renderer.draw(samples, {}, {}, camera, sky, light, path.string());
            require(fs::is_regular_file(path));
        };
        shoot("materials");
        // Without the texture folder the same surfaces fall back to plain paint.
        require(loadMaterials(renderer, directory / "missing-assets") == 0);
        shoot("materials-missing");
        const double before = glfwGetTime();
        require(loadMaterials(renderer, assets / "materials") == int(TextureSet::Count) - 1);
        std::ofstream(directory / "materials.txt")
            << "Loading every texture set took " << (glfwGetTime() - before) * 1000 << " ms\n";
    }
    auto savedHour = game.minute;
    game.minute = 21 * 60;
    capture("lamplight");
    game.minute = savedHour;
    resetView();
    key(GLFW_KEY_F2);
    key(GLFW_KEY_F1);
    require(screen == Screen::Live);
    click(75, 114);
    require(dialog == Dialog::Help);
    capture("controls");
    click(cx, cy + 230);
    key(GLFW_KEY_V);
    key(GLFW_KEY_V);
    key(GLFW_KEY_V);
    capture("roof");
    key(GLFW_KEY_V);
    selectResident(0);
    click(cx - 563 + 174 + 60, ui.h - 184);
    require(socialTarget == game.member(1).id);
    capture("friends");
    click(cx - 77, ui.h - 270);
    require(game.current().socializing() || game.current().moving());
    for (int i = 0; i < 150 && game.current().moving(); ++i)
        frame(w, h, {}, .1);
    require(game.current().socializing());
    require(game.enqueue({2, 3}));
    capture("chat");
    Input portraitClick;
    portraitClick.mouse = Point{cx - 563 + 49, ui.h - 143 + 49} * ui.scale;
    portraitClick.secondary = true;
    frame(w, h, portraitClick, 0);
    require(followResident &&
            glm::distance(pan, Point{game.current().x, game.current().z} - game.size() * .5f) < 1.5f);
    portraitClick.secondary = false;
    portraitClick.mouse = {w * .5f, h * .5f};
    portraitClick.dragging = true;
    portraitClick.pull = {0, h * .1f};
    frame(w, h, portraitClick, .02);
    require(!followResident);
    key(GLFW_KEY_F);
    require(followResident == game.selectedId());
    capture("eye-level");
    pitch = .53f;
    zoom = 3.3f;
    until = 0;
    capture("follow");
    key(GLFW_KEY_HOME);
    require(!followResident);
    frame(w, h, {}, 25);
    require(game.friendship(1) > 0);
    key(GLFW_KEY_TAB);
    require(game.selected() == 1);
    key(GLFW_KEY_TAB);
    require(game.selected() == 0);
    require(game.save(savePath));
    Game loaded;
    require(loaded.load(savePath) && loaded.count() == 2 && loaded.friendship(1) > 0);
    go(Screen::Creator);
    game = Game{};
    game.current().person.outfit = 2;
    for (int i = 0; i < 3; i++)
        click(cx + 446, cy + 286);
    require(game.count() == 4);
    capture("four");
    click(cx - 259, cy + 313);
    click(cx + 355, cy);
    require(screen == Screen::Lot && world == 2);
    click(cx + 370, cy + 152);
    require(screen == Screen::Live && game.count() == 4);
    until = 0;
    capture("four-live");
    require(game.save(savePath) && loaded.load(savePath) && loaded.count() == 4);
    wallMode = 0;
    // A repeatable large-lot workload. Keep this fixture identical for baseline builds.
    game = Game{};
    for (int i = 1; i < 4; i++) {
        Character p;
        p.female = i % 2 == 0;
        p.name = "Housemate " + to_string(i);
        p.hair = i;
        p.outfit = i;
        require(game.addResident(p));
    }
    require(game.buy(2, 2));
    require(game.starter(true));
    for (int i = 1; i <= 17; i += 2) {
        for (int z : {1, 16}) {
            Cell center{i + .5f, z + .5f};
            require(game.build({i % 4 == 1 ? Tool::Tree : Tool::Flowers, center, center}));
        }
    }
    resetView();
    until = 0;
    game.minute = 12 * 60;
    std::ofstream perf(directory / "benchmark.txt");
    perf << w << "x" << h << ", four residents, 20 m lot, furnished garden, 120 frames after 20 warmups\n";
    auto measure = [&](const char* stage) {
        std::vector<double> elapsed;
        for (int i = 0; i < 140; ++i) {
            double before = glfwGetTime();
            frame(w, h, {}, 1. / 60);
            if (i >= 20) elapsed.push_back((glfwGetTime() - before) * 1000.);
        }
        std::sort(elapsed.begin(), elapsed.end());
        perf << stage << " median " << (elapsed[59] + elapsed[60]) * .5 << " ms, p95 " << elapsed[113]
             << " ms, " << (backdrop.mesh.solid.size() + mesh.solid.size()) / 3 << " triangles besides residents";
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS memory{};
        if (GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
            perf << ", working set " << memory.WorkingSetSize / 1048576. << " MiB";
#endif
        perf << '\n';
    };
    measure("Full");

    capture("benchmark");
    shadows = false;
    measure("Without shadows");
    shadows = true;
    grassBlades = 0;
    measure("Without grass");
    key(GLFW_KEY_F9);
    require(!shadows && grassBlades == 2);
    measure("Light");
    key(GLFW_KEY_F9);
    require(shadows && grassBlades == 4);
    double startActors = glfwGetTime();
    for (int i = 0; i < 120; ++i) {
        scene.seconds += 1.f / 60;
        require(models.pose(game, scene).size() == 4);
    }
    perf << "Posing four residents on the CPU " << (glfwGetTime() - startActors) * 1000 / 120 << " ms mean\n";
    // At maximum build zoom-out on the 20 m lot, the camera is over 60 m from the house.
    key(GLFW_KEY_F3);
    zoom = .55f;
    capture("build-zoomed-out");
    key(GLFW_KEY_F1);
    bool reported = false;
    try {
        ResidentModels{}.load(renderer, directory / "missing-assets");
    } catch (const std::runtime_error& e) {
        reported = std::string(e.what()).find("flor-meshy.glb") != std::string::npos;
    }
    require(reported);
    const auto legacy = directory / "legacy-v5.daybloom";
    std::ofstream(legacy) << "DAYBLOOM 5\n0 0 8000 1 600 1\n1 0\n0\n0\n1\n7 10 6 5\n0\n1 0\n"
                          << "\"Lia\" 1 0 2 1 1 1 2 0 0 0\n6.5 10.5 0 5 80 80 80 80 80\n-1 0 0 0 0 0\n"
                          << "6 0\n0 0 12 7 10 -1 0 0\n0\nEND\n";
    require(game.load(legacy) && game.current().activity() == Tool::Fridge);
    game.tick(5);
    require(game.build({Tool::Chair, {5, 6}, {}, rotationFromRadians(.40142573f)}));
    auto retained = game;
    require(game.save(savePath));
    game.tick(25 * 60);
    require(game.day > retained.day);
    require(game.save(savePath) && loaded.load(savePath) && loaded.day == game.day);
    for (bool female : {true, false}) {
        for (int i = 0; i < int(Tool::Count); ++i) {
            Tool type = Tool(i);
            if (!isFurniture(type)) continue;
            game = Game{};
            require(game.buy(0, 0));
            game.current().person.name = female ? "Flor" : "Elio";
            game.current().person.female = female;
            game.current().person.hair = female ? 0 : 1;
            game.current().person.outfit = female ? 2 : 0;
            game.current().person.skin = female ? 0 : 2;
            require(game.build({type, {6, 6}, {}, rotationFromRadians(.40142573f)}));
            require(game.interact({6, 6}));
            if (type == Tool::Chair) {
                game.tick(.35);
                require(game.current().moving());
                pan = {float(game.current().x) - 6, float(game.current().z) - 6};
                zoom = 4.1f;
                pitch = .24f;
                yaw = 1.97f;
                animationTime = .15f;
                capture(female ? "flor-walk" : "elio-walk");
                // The lowest vertex of the whole body has to touch the floor throughout the walk.
                for (int k = 0; k < 24; ++k) {
                    scene.seconds = k * .061f;
                    const auto body = resident();
                    const auto low = std::min_element(body.begin(), body.end(), [](const Vertex& a, const Vertex& b) {
                        return a.pos.y < b.pos.y;
                    });
                    require(std::abs(low->pos.y - metric::floorY) < .001f);
                }
            }
            for (int k = 0; k < 150 && game.current().moving(); ++k)
                game.tick(.1);
            require(game.current().activity() == type);
            zoom = 4.4f;
            yaw = type == Tool::Bed ? .13f : 1.2f;
            pitch = type == Tool::Bed ? .93f : .23f;
            pan = {};
            frame(w, h, {}, 0);
            for (auto& v : mesh.solid)
                require(std::isfinite(v.pos.x + v.pos.y + v.pos.z));
            {
                // Check the skinned mesh in the rotated object's frame.
                const auto actors = resident();
                const Object& item = *game.activeObject();
                auto seat = metric::seatFor(type);
                float bottom = 100, hip = 100, head = 100, feet = -100;
                for (const auto& v : actors) {
                    auto local = toObjectLocal(item, {v.pos.x, v.pos.z});
                    float y = v.pos.y - metric::floorY;
                    bottom = std::min(bottom, y);
                    if (std::abs(local.z - seat.z) < .12f && std::abs(local.x) < .16f) hip = std::min(hip, y);
                    head = std::min(head, local.x);
                    feet = std::max(feet, local.x);
                }
                if (type == Tool::Bed) {
                    require(head > -.91f && feet < .99f && bottom >= metric::mattressTop - .02f);
                } else {
                    require(std::abs(bottom - (type == Tool::Shower ? metric::showerTray : 0.f)) < .001f);
                    if (seat.height) require(std::abs(hip - seat.height) < .015f);
                }
            }
            if (type == Tool::Bed || type == Tool::Chair || type == Tool::Fridge || type == Tool::Desk) {
                std::string name = std::string(female ? "flor-" : "elio-") + label(type);
                capture(name.c_str());
            }
        }
    }
    resetView();
    for (int i = 0; i < 3; ++i) {
        game = Game{};
        require(game.buy(i, 0) && game.starter());
        zoom = 1;
        until = 0;
        capture(i == 0 ? "clover" : i == 1 ? "maple" : "peachbank");
    }
    // Frame the water without the HUD. Include a tiled pool beside a freely sized one.
    auto waterView = [&](int district, const char* name, float seconds = 2.f, float hour = 10.f,
                         bool low = false) {
        Game site;
        require(site.buy(district, 0));
        const bool pools = district == 1;
        if (pools) {
            require(site.build(area(Tool::Pool, {2, 3}, {4, 6})));
            require(site.build({Tool::Pool, {5.6, 3.25}, {10.1, 6.75}}));
        }
        SceneOptions view;
        view.seconds = seconds;
        view.previewHour = hour;
        view.focus = pools ? glm::vec3(6, 0, 5) : glm::vec3(-7.6f, 0, 5.6f);
        view.eye = view.focus + (pools ? glm::vec3(1, 5.4f, 4.3f) : glm::vec3(6, 6.5f, 4));
        if (low) view.eye = view.focus + glm::vec3(4.f, 1.6f, 3.5f);
        view.cameraYaw = std::atan2(view.eye.x - view.focus.x, view.eye.z - view.focus.z);
        auto projection = glm::perspective(glm::radians(46.f), float(w) / h, .06f, 180.f);
        projection[1][1] *= -1;
        auto camera = projection * glm::lookAt(view.eye, view.focus, glm::vec3(0, 1, 0));
        buildWorld(&site, view);
        bool foundWater = false;
        for (const auto& v : backdrop.mesh.solid) {
            if (v.surface != Surface::Water) continue;
            foundWater = true;
            require(pools ? v.uv.x == -1 : v.uv.x >= 0);
            require(district == 2 ? v.uv.y >= 0 : v.uv.y == -1);
        }
        require(foundWater);
        auto path = directory / name;
        renderer.draw(mesh, residents, {}, camera, sky, sceneLighting(site, view, camera), path.string());
        require(fs::is_regular_file(path));
    };
    waterView(0, "coast.png");
    waterView(0, "coast-low.png", 3.f, 10.f, true);
    waterView(0, "coast-evening.png", 4.8f, 18.5f);
    waterView(1, "pools.png");
    waterView(2, "river.png");

    // A household view and a visiting resident use distinct portrait/model slots.
    town = Neighborhood{};
    game.current().person = {"Mira", true, 1, 3, 2};
    require(game.buy(0, 0));
    Game neighbors;
    require(neighbors.addResident({"Val", false, 3, 2, 4}) && neighbors.addResident({"Rin", true, 0, 5, 2}) &&
            neighbors.addResident({"Ali", false, 1, 1, 3}));
    require(neighbors.buy(0, 1) && neighbors.starter(true));
    require(town.connect(std::move(neighbors)) && town.visit());
    town.advanceTo(game.now() + 15000000);
    require(game.count() == 5 && game.controllable() == 4);
    go(Screen::Live);
    resetView();
    key(GLFW_KEY_F6);
    require(showTown);
    socialTarget = game.guestId();
    require(town.save(directory / "visit.daybloom") && town.load(directory / "visit.daybloom"));
    capture("visit");
    click(ui.w - 306, 292);
    require(town.traveling());
    frame(w, h, {}, 5);
    require(game.count() == 1 && !game.visiting());

    // A real counter menu order persists through preparation and dining.
    town = Neighborhood{};
    require(game.addResident({"Leo", false, 3, 2, 1}) && game.buy(0, 0) && game.select(0));
    for (int i = 0; i < game.count(); ++i)
        game.member(i).setAutonomy(Autonomy::Off);
    require(game.build(place(Tool::Counter, {5, 10})) && game.build(place(Tool::Chair, {6, 9}, 2)) &&
            game.build(place(Tool::Chair, {7, 9}, 2)));
    require(game.build(place(Tool::Table, {6, 8})));
    go(Screen::Live);
    resetView();
    actionCenter = {cx, cy};
    contextTarget = at(5, 10);
    capture("cook-menu");
    click(cx, cy - 124);
    require(game.current().offer() == Offer::Cook);
    frame(w, h, {}, 9);
    require(game.meal.servings == 2);
    require(game.enqueue(game.member(0).id, at(6, 9), Offer::Dine));
    require(game.enqueue(game.member(1).id, at(7, 9), Offer::Dine));
    frame(w, h, {}, .1f);
    key(GLFW_KEY_F4);
    require(showDecisions && game.atDinner(game.selectedId()));
    capture("dinner");
    frame(w, h, {}, 3);
    require(game.friendship(1) == 12 && game.current().memories.size() == 1);

    // Preserve the sleeper's orders through a repaint and a mid-shower reload.
    town = Neighborhood{};
    require(game.addResident({"Sam", false}) && game.addResident({"Bea"}) && game.addResident({"Lee", false}));
    require(game.buy(0, 2) && game.starter(true));
    for (int i = 0; i < 4; ++i)
        game.member(i).setAutonomy(Autonomy::Off);
    auto fixture = [&](Tool t) {
        for (auto& object : game.house.objects)
            if (object.type == t) return centerOf(object);
        throw std::runtime_error("Missing morning fixture");
    };
    auto a = game.member(0).id, b = game.member(1).id, c = game.member(2).id, d = game.member(3).id;
    require(game.hire(d, 0) && game.work(d));
    require(game.interact(c, fixture(Tool::Bed)) && game.enqueue(c, {0, 0}));
    require(game.interact(a, fixture(Tool::Shower)) && !game.interact(b, fixture(Tool::Shower)));
    require(game.cancelCurrent(a) && game.interact(b, fixture(Tool::Shower)));
    auto wall = game.house.walls.front();
    require(game.build({Tool::WallPaint, wall.at, wall.at, 1}) && game.undo() && game.redo());
    for (int i = 0; i < 50 && game.member(b).moving(); ++i)
        game.tick(.25);
    require(game.member(b).busy() && game.member(c).queued() == 1);
    require(town.save(directory / "morning.daybloom") && town.load(directory / "morning.daybloom"));
    go(Screen::Live);
    resetView();
    capture("morning");
    game.speed = 3;
    game.tick(game.member(b).actionLeft() / 60);
    require(game.member(b).hygiene == 100 && game.member(c).busy());
    game.tick(4);
    require(game.member(d).earned == 128);
}
} // namespace toon
