#include "app.hpp"
#include "layout.hpp"
#include "camera.hpp"
#include "materials.hpp"
#include "measurements.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace toon {
namespace fs = std::filesystem;
using std::to_string;
std::string App::cash(int amount) {
    auto digits = to_string(std::abs(amount));
    for (int i = int(digits.size()) - 3; i > 0; i -= 3)
        digits.insert(i, ",");
    return (amount < 0 ? "+$" : "$") + digits;
}

constexpr float pi = 3.14159265f;

App::App(GLFWwindow* w, Renderer& r, fs::path root, fs::path save)
    : window(w), renderer(r), assets(std::move(root)), savePath(std::move(save)) {
    ui.init(renderer, assets / "images");
    loadMaterials(renderer, assets / "materials");
    models.load(renderer, assets / "models");
    mesh.reserve(90000);
}
void App::play(const char* name) {
    if (std::string_view(name) == "build") builtThisFrame = true;
#ifdef _WIN32
    if (sound)
        PlaySoundW((assets / "sounds" / (std::string(name) + ".wav")).c_str(), nullptr,
                   SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
#endif
}
void App::say(std::string value) {
    notice = std::move(value);
    until = now + 3;
}
void App::go(Screen to) {
    showTown = showDecisions = false;
    if (to != Screen::Live) followResident = {};
    if (!playing()) view = {}; // Open a household in place, without a glide from the last one.
    drag.reset();
    chainStart.reset();
    if (to != Screen::Build) {
        movingItem = false;
        moveFrom.reset();
    }
    typing = searching = cloneMode = false;
    socialTarget = {};
    dialog = Dialog::None;
    contextTarget.reset();
    pickingUp = false;
    if (to != Screen::Build) query.clear();
    screen = to;
    until = 0;
}
void App::resetView() {
    followResident = {};
    pan = {};
    yaw = .32f;
    view.yaw = yaw + std::remainder(view.yaw - yaw, 2 * pi); // Turn back the short way.
    pitch = previousPitch = .60f;
    zoom = 1.f;
}
void App::closeRequested() {
    if (playing() && dirty) {
        glfwSetWindowShouldClose(window, GLFW_FALSE);
        dialog = Dialog::Pause;
        drag.reset();
        say("Save before leaving, or return to the title without saving.");
    }
}
void App::back() {
    if (dialog != Dialog::None) {
        dialog = dialog == Dialog::Help || dialog == Dialog::SaveOver ? Dialog::Pause : Dialog::None;
        return;
    }
    if (contextTarget) {
        contextTarget.reset();
        return;
    }
    if (screen == Screen::Build && (searching || !query.empty())) {
        query.clear();
        searching = false;
        firstTile = 0;
        return;
    }
    if (socialTarget) {
        socialTarget = {};
        return;
    }
    if (cloneMode) {
        cloneMode = false;
        return;
    }
    if (chainStart) {
        chainStart.reset();
        drag.reset();
        return;
    }
    if (drag) {
        drag.reset();
        return;
    }
    if (screen == Screen::Build && (!movingItem || moveFrom)) {
        if (movingItem) toggleMove();
        toggleMove();
        return;
    }
    switch (screen) {
    case Screen::Gallery:
    case Screen::Creator:
        go(Screen::Home);
        break;
    case Screen::World:
        go(Screen::Creator);
        break;
    case Screen::Lot:
        go(Screen::World);
        break;
    case Screen::Build:
    case Screen::Live:
        dialog = Dialog::Pause;
        break;
    default:
        break;
    }
}
void App::rotateTool(int steps) {
    if (isFurniture(tool))
        rotation = rotateBy(gridRotation(rotationRadians(rotation)), steps);
    else if (tool == Tool::Curve || tool == Tool::WallPaint || tool == Tool::FloorPaint || tool == Tool::Ground)
        rotation = (rotation + (steps < 0 ? 3 : 1)) % 4;
}
void App::toggleMove() {
    chainStart.reset();
    pickingUp = false;
    drag.reset();
    moveFrom.reset();
    movingItem = !movingItem;
    rotation = 0;
    if (!movingItem) tool = Tool::Room;
}
void App::saveGame() {
    if (overwrite && fs::exists(savePath)) {
        dialog = Dialog::SaveOver;
        return;
    }
    if (town.save(savePath)) {
        dirty = false;
        overwrite = false;
    }
    say(game.current().message);
}
void App::menu() {
    ui.image(2, {0, 0, ui.w, ui.h});
    float x = std::max(48.f, ui.w * .072f), y = ui.h * .5f - 262;
    ui.panel({x, y, 409, 524}, 38, rgb(0xfffcf1, .97f));
    ui.flower(x + 204, y + 2, 40, jade, gold);
    ui.text("Daybloom", x + 201, y + 86, 78, ink, Font::Title, .5f, 355);
    ui.text("A little life of your own", x + 205, y + 140, 24, muted, Font::Body, .5f);
    auto option = [&](float top, const char* caption, Style s, bool active = true) {
        return ui.button({x + 42, y + top, 325, 55}, caption, s, active, 24);
    };
    if (option(191, "New household", Style::Sunny)) {
        town = Neighborhood{};
        game.current().person.outfit = 2;
        creatorTab = 0;
        creatorZoom = 1;
        previewYaw = 0;
        world = lot = 0;
        overwrite = true;
        go(Screen::Creator);
    }
    auto backup = savePath;
    backup += ".bak";
    if (option(257, "Continue", Style::Filled, fs::exists(savePath) || fs::exists(backup))) {
        if (town.load(savePath) || town.recover(savePath)) {
            resetView();
            dirty = false;
            overwrite = false;
            wallMode = section = category = firstTile = previewTime = 0;
            query.clear();
            hideGrid = quarterTiles = false;
            collapsed = false;
            tool = Tool::Room;
            go(Screen::Live);
        } else
            game.current().message = "No usable household or backup.";
        say(game.current().message);
    }
    if (option(323, "Concept art", Style::Plain)) {
        galleryPage = 2;
        go(Screen::Gallery);
    }
    if (ui.button({x + 42, y + 393, 156, 44}, sound ? "Sound on" : "Sound off", Style::Plain)) sound = !sound;
    if (ui.button({x + 210, y + 393, 157, 44}, "Quit", Style::Plain))
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    ui.text("DAYBLOOM     /     EARLY BUILD     0.1", x + 205, y + 480, 16, muted, Font::Bold, .5f);
}
void App::gallery() {
    static constexpr const char* captions[] = {"Moving day", "The three neighborhoods",
                                               "Residents & first home", "Portrait studies"};
    const float aspect = galleryPage == 3 ? 2.f : galleryPage == 1 ? 1.5f : 16.f / 9;
    float w = std::min(ui.w - 100, (ui.h - 149) * aspect);
    ui.image(galleryPage == 3 ? 7 : galleryPage + 2, {(ui.w - w) / 2, 33, w, w / aspect}, 24);
    ui.text(captions[galleryPage], ui.w / 2, ui.h - 61, 36, ink, Font::Title, .5f);
    if (ui.button({46, ui.h - 89, 145, 52}, "<   Back", Style::Glass)) back();
    if (ui.button({ui.w - 292, ui.h - 89, 115, 52}, "Previous", Style::Glass))
        galleryPage = (galleryPage + 3) % 4;
    if (ui.button({ui.w - 166, ui.h - 89, 120, 52}, "Next   >", Style::Filled))
        galleryPage = (galleryPage + 1) % 4;
}
void App::chooseWorld() {
    const float mid = ui.w / 2, y = ui.h / 2 - 355;
    ui.text("02    /    FIND A HOME", mid, y + 20, 19, jade, Font::Bold, .5f);
    ui.text("Choose your world", mid, y + 75, 54, ink, Font::Title, .5f);
    for (int i = 0; i < 3; ++i) {
        const auto& place = worlds[i];
        Rect card{mid - 537 + 365 * i, y + 136, 344, 483};
        bool hot = ui.hover(card);
        if (hot) card.y -= 5;
        ui.panel(card, 27, hot ? gold : paper);
        ui.image(3, {card.x + 10, card.y + 10, 324, 356}, 20, i / 3.f + .002f, (i + 1) / 3.f - .002f);
        ui.text(place.name, card.cx(), card.y + 404, 33, ink, Font::Bold, .5f);
        ui.text(place.description, card.cx(), card.y + 446, 20, hot ? ink : muted, Font::Body, .5f, 312);
        if (ui.hit(card)) {
            world = i;
            lot = 0;
            go(Screen::Lot);
        }
    }
    if (ui.button({mid - 537, y + 650, 146, 50}, "<   Resident", Style::Glass)) back();
    ui.text("3 lots per world     /     " + cash(game.funds) + " to get started", mid + 537, y + 674, 22, ink,
            Font::Body, 1);
}
void App::moveIn(bool furnished) {
    Game next = game;
    if (!next.buy(world, lot) || (furnished && !next.starter(true))) {
        say(next.current().message);
        return;
    }
    game = std::move(next);
    game.house.metric = true;
    resetView();
    dirty = true;
    wallMode = previewTime = rotation = category = section = 0;
    hideGrid = quarterTiles = false;
    collapsed = cloneMode = searching = false;
    query.clear();
    tool = Tool::Room;
    go(furnished ? Screen::Live : Screen::Build);
    say(std::string("Welcome to ") + worlds[world].lots[lot].name + "!");
}

// Input moves pan, yaw, pitch and zoom at once. The view on screen glides after them, which gives
// every pan, orbit and zoom a soft start and stop. Frames without elapsed time jump to the target.
void App::camera(const Input& in, float dt) {
    const float size = game.size();
    const bool catalog = screen == Screen::Build && !collapsed;
    const float base = size * (catalog ? 1.46f : 1.14f);
    auto target = [&] {
        zoom = std::clamp(zoom, .55f, size * .94f);
        const float height = base / zoom;
        // A movable focal plane keeps a low close-up at shoulder height.
        const float aim = followResident ? 1.06f : .25f + .78f * (1.f - glm::smoothstep(2.f, 6.f, height));
        return CameraView{pan, yaw, pitch, height, aim, catalog ? -.18f : -.064f};
    };
    const bool jump = dt <= 0 || view.height <= 0;
    if (jump) view = target();

    auto viewAt = [&](const CameraView& v) {
        // Flatten the lens into a plan over the last few degrees below straight down.
        const float plan = glm::smoothstep(glm::radians(76.f), pi * .5f, v.pitch);
        const float width = v.height * ui.w / ui.h;
        // Overhead, stay above the trees and below the distance haze at every zoom level.
        const float distance = glm::mix(v.height / (2.f * std::tan(glm::radians(23.f))), 20.f, plan);
        const glm::vec3 south{std::sin(v.yaw), 0, std::cos(v.yaw)}, rise{0, 1, 0};
        scene.focus = {size / 2 + v.pan.x, v.aim, size / 2 + v.pan.y};
        scene.eye = scene.focus + distance * (south * std::cos(v.pitch) + rise * std::sin(v.pitch));
        auto proj = glm::perspective(2.f * std::atan(v.height * .5f / distance), ui.w / ui.h, .06f, 180.f);
        const auto flat =
            glm::ortho(-width / 2, width / 2, -v.height / 2, v.height / 2, .06f, 180.f) * distance;
        proj += (flat - proj) * plan;
        proj[1][1] *= -1;
        proj[2][1] = -v.offset * (1.f - plan);
        proj[3][1] = v.offset * distance * plan;
        return proj * glm::lookAt(scene.eye, scene.focus, rise * std::cos(v.pitch) - south * std::sin(v.pitch));
    };
    auto groundAt = [&](const CameraView& v) -> std::optional<Point> {
        const auto ray = pointerRay(viewAt(v), ui.mouse, {ui.w, ui.h});
        const float t = ray.delta.y < -.001f ? -ray.start.y / ray.delta.y : -1.f;
        if (t <= 0 || t >= 1) return {};
        return Point(ray.start.x + ray.delta.x * t, ray.start.z + ray.delta.z * t);
    };

    if (dialog == Dialog::None && !searching) {
        auto held = [&](std::initializer_list<int> keys) {
            return std::any_of(keys.begin(), keys.end(),
                               [&](int key) { return glfwGetKey(window, key) == GLFW_PRESS; })
                       ? 1.f
                       : 0.f;
        };
        if (!in.ctrl) {
            yaw += (held({GLFW_KEY_E}) - held({GLFW_KEY_Q})) * dt * pi / 2;
            zoom *= std::exp((held({GLFW_KEY_Z, GLFW_KEY_EQUAL, GLFW_KEY_KP_ADD}) -
                              held({GLFW_KEY_X, GLFW_KEY_MINUS, GLFW_KEY_KP_SUBTRACT})) *
                             1.5f * dt);
        }
        if (in.key(GLFW_KEY_HOME)) resetView();
        if (in.key(GLFW_KEY_V)) wallMode = (wallMode + 1) % 4;
        if (in.key(GLFW_KEY_T)) {
            if (pitch > 1.35f)
                pitch = previousPitch;
            else {
                previousPitch = pitch;
                pitch = pi * .5f;
            }
        }
        if (in.orbit) {
            yaw -= in.delta.x * .2f * pi / 180;
            // The plan turns without tilting. T leaves it.
            if (pitch <= 1.35f)
                pitch = std::clamp(pitch + in.delta.y * .2f * pi / 180, 3.f * pi / 180, 76.f * pi / 180);
        }

        Point motion{held({GLFW_KEY_D, GLFW_KEY_RIGHT}) - held({GLFW_KEY_A, GLFW_KEY_LEFT}),
                     (in.ctrl ? 0 : held({GLFW_KEY_S, GLFW_KEY_DOWN})) - held({GLFW_KEY_W, GLFW_KEY_UP})};
        const Point screenSize = Point{ui.w, ui.h} * ui.scale;
        if (in.pointerInside && !in.dragging && !contextTarget) {
            // Full speed is reached a few pixels before the border. Panels do not stop the scroll.
            const Point low = glm::clamp((10.f - in.mouse / ui.scale) / 6.f, 0.f, 1.f);
            const Point high = glm::clamp((10.f - (screenSize - in.mouse) / ui.scale) / 6.f, 0.f, 1.f);
            motion += high - low;
        }
        if (glm::length(motion) > 1) motion = glm::normalize(motion);
        // Holding a right drag keeps scrolling. Pull further from the start to go faster.
        Point pull = in.pull / screenSize.y * 5.f;
        if (glm::length(pull) > 2.5f) pull = glm::normalize(pull) * 2.5f;
        motion += pull;
        if (motion != Point{}) followResident = {};
        motion *= base / zoom * .85f * dt * (in.shift ? 2.5f : 1.f);
        pan += motion.x * Point{std::cos(view.yaw), -std::sin(view.yaw)} +
               motion.y * Point{std::sin(view.yaw), std::cos(view.yaw)};

        if (in.scroll && !ui.blocked) {
            // Pan and height ease at the same rate, so the ground under the pointer holds still.
            zoom *= std::pow(1.2f, in.scroll);
            const auto before = groundAt(view), after = groundAt(target());
            if (!followResident && before && after && glm::distance(*before, *after) < size)
                pan += *before - *after;
        }
        if (game.indexOf(followResident) >= 0 && !game.member(followResident).working()) {
            const auto& followed = game.member(followResident);
            Cell at{followed.x, followed.z};
            if (auto item = game.activeObject(game.indexOf(followResident))) at = centerOf(*item);
            pan = Point(at.x, at.z) - size * .5f;
        }
        pan = glm::clamp(pan, Point(-size * .66f), Point(size * .66f));
    }

    const auto goal = target();
    auto ease = [&](float rate) { return jump ? 1.f : 1.f - std::exp(-rate * dt); };
    const float glide = ease(9.f), turn = ease(in.orbit ? 20.f : 9.f);
    view.pan = glm::mix(view.pan, goal.pan, glide);
    view.height = glm::mix(view.height, goal.height, glide);
    view.aim = glm::mix(view.aim, goal.aim, glide);
    view.offset = glm::mix(view.offset, goal.offset, glide);
    view.yaw = glm::mix(view.yaw, goal.yaw, turn);
    view.pitch = glm::mix(view.pitch, goal.pitch, turn);
    matrix = viewAt(view);
    scene.cameraYaw = view.yaw;
    scene.lowWalls = wallMode == 1;
    scene.fullWalls = wallMode >= 2;
    scene.roof = wallMode == 3;
    scene.hideGrid = hideGrid;
    if (screen == Screen::Build && previewTime) scene.previewHour = previewTime == 1 ? 12 : 0;
    scene.building = screen == Screen::Build;
}
namespace {
// Walk and use clicks hit the visible height of an item, including above the
// rear edge of a lot. Building still targets the ground plane for precision.
const Object* pickObject(const House& house, glm::vec3 start, glm::vec3 direction) {
    const Object* nearest = nullptr;
    float distance = 1.f;
    for (const auto& item : house.objects) {
        auto d = objectSize(item.type);
        Cell a = toObjectLocal(item, {start.x, start.z});
        Cell b = toObjectLocal(item, {start.x + direction.x, start.z + direction.z});
        glm::vec3 local{a.x, start.y - metric::floorY, a.z}, ray{b.x - a.x, direction.y, b.z - a.z};
        glm::vec3 lo{-d.x * .5f, 0, -d.z * .5f}, hi{d.x * .5f, d.y, d.z * .5f};
        float entry = 0, exit = distance;
        for (int d = 0; d < 3; ++d) {
            if (std::abs(ray[d]) < 1e-6f) {
                if (local[d] < lo[d] || local[d] > hi[d]) exit = -1;
                continue;
            }
            float a = (lo[d] - local[d]) / ray[d], b = (hi[d] - local[d]) / ray[d];
            entry = std::max(entry, std::min(a, b));
            exit = std::min(exit, std::max(a, b));
        }
        if (entry <= exit) {
            nearest = &item;
            distance = entry;
        }
    }
    return nearest;
}
// Match the cutaway renderer when pointing at a tall wall. Project the hit
// back onto the wall centre line, where opening placement is evaluated.
std::optional<Cell> pickWall(const House& house, const SceneOptions& view, glm::vec3 start, glm::vec3 ray) {
    std::optional<Cell> result;
    float nearest = 1;
    for (auto& wall : house.walls) {
        auto end = wallEnd(wall);
        glm::vec2 tangent{end.x - wall.at.x, end.z - wall.at.z}, normal{-tangent.y, tangent.x};
        glm::vec2 from{start.x - wall.at.x, start.z - wall.at.z}, direction{ray.x, ray.z};
        float denominator = glm::dot(normal, direction);
        if (std::abs(denominator) < 1.e-6f) continue;
        float t = -glm::dot(normal, from) / denominator;
        if (t < 0 || t > nearest) continue;
        float along = glm::dot(from + direction * t, tangent) / glm::dot(tangent, tangent);
        if (along < 0 || along > 1) continue;
        float y = start.y + t * ray.y;
        float top = (wall.type == Tool::HalfWall ? metric::halfWallHeight : metric::wallHeight) +
                    metric::trimHeight * .5f;
        if (wall.type == Tool::Fence)
            top = metric::fenceHeight;
        else if (cutawayWall(wall, house, view))
            top = metric::cutHeight + metric::cutTrimHeight * .5f;
        if (y < 0 || y > top) continue;
        nearest = t;
        result = Cell{wall.at.x + along * tangent.x, wall.at.z + along * tangent.y};
    }
    return result;
}
} // namespace

void App::pick(const Input& in) {
    scene.showHandles = scene.building && movingItem && !moveFrom;
    // In Build, a wall or held item stays with the pointer while the camera moves.
    if (ui.blocked || (in.dragging && !scene.building) || dialog != Dialog::None) {
        if (in.release) pickingUp = false;
        if (in.release || dialog != Dialog::None) drag.reset();
        return;
    }
    if (!scene.building) {
        for (int i = 0; i < game.count(); ++i) {
            if (i == game.selected() || game.member(i).working()) continue;
            const auto& r = game.member(i);
            auto feet = projectPixel(matrix, {r.x, metric::floorY, r.z}, {ui.w, ui.h});
            auto head = projectPixel(
                matrix, {r.x, metric::floorY + metric::residentHeight(r.person.female), r.z}, {ui.w, ui.h});
            auto shoulder = projectPixel(
                matrix, {r.x + .36f * std::cos(view.yaw), 1, r.z - .36f * std::sin(view.yaw)}, {ui.w, ui.h});
            auto middle = projectPixel(matrix, {r.x, 1, r.z}, {ui.w, ui.h});
            if (!feet || !head || !middle || !shoulder) continue;
            float radius = glm::distance(*middle, *shoulder);
            if (std::abs(ui.mouse.x - middle->x) < radius && ui.mouse.y >= head->y - radius * .65f &&
                ui.mouse.y <= feet->y + radius * .65f) {
                ui.pointing = true;
                if (in.press) socialTarget = game.member(i).id;
                return;
            }
        }
    }
    auto [p, direction] = pointerRay(matrix, ui.mouse, {ui.w, ui.h});
    const Object* selected = nullptr;
    if (cloneMode || !scene.building || (!movingItem && tool == Tool::Sell) ||
        (movingItem && !moveFrom && !drag))
        selected = pickObject(game.house, p, direction);
    std::optional<Cell> wallPoint;
    if (scene.building && !movingItem && !cloneMode &&
        (tool == Tool::Door || tool == Tool::Window || tool == Tool::WallPaint || tool == Tool::Sell))
        wallPoint = pickWall(game.house, scene, p, direction);
    if (!selected && !wallPoint && (direction.y >= -.001f || p.y + direction.y > 0)) {
        if (in.release) drag.reset();
        return;
    }
    if (direction.y < -.001f) p -= direction * (p.y / direction.y);
    // Stabilize metric prices at exact currency boundaries after unprojection.
    p.x = std::round(p.x * 10000.f) / 10000.f;
    p.z = std::round(p.z * 10000.f) / 10000.f;
    if (wallPoint) {
        p.x = wallPoint->x;
        p.z = wallPoint->z;
    }
    if (selected) {
        auto center = centerOf(*selected);
        p.x = center.x;
        p.z = center.z;
    }
    if (p.x < -.001f || p.z < -.001f || p.x > game.size() + .001f || p.z > game.size() + .001f) {
        if (in.release) drag.reset();
        return;
    }
    Cell c{std::clamp(p.x, 0.f, float(game.size())), std::clamp(p.z, 0.f, float(game.size()))};
    if (!scene.building) {
        if (const auto* item = selected ? selected : game.house.objectAt(c)) {
            c = game.house.metric ? centerOf(*item) : item->at;
        } else if (auto target = game.groundTarget(c)) {
            c = *target;
        } else {
            if (in.press || in.secondary) say("Choose an open tile.");
            return;
        }
    }
    scene.hover = c;
    std::string hint;
    bool valid = true;
    if (scene.building && cloneMode) {
        if (auto obj = game.house.objectAt(c)) {
            hint = std::string("Clone ") + label(obj->type) + "  " + cash(price(obj->type));
            ui.pointing = true;
            if (in.press) {
                chooseTool(obj->type);
                rotation = obj->rotation;
            }
        }
    } else if (scene.building && movingItem && !moveFrom) {
        std::optional<Cell> handle;
        float closest = .23f;
        for (const auto& w : game.house.walls)
            for (auto pt : {w.at, wallEnd(w)}) {
                float dist = std::hypot(pt.x - c.x, pt.z - c.z);
                if (dist < closest) {
                    handle = pt;
                    closest = dist;
                }
            }
        if (drag && drag->editCorner) {
            drag->end = c;
            *drag = gridPlan(*drag, game.size());
            scene.preview = *drag;
            auto preview = game.preview(*drag);
            const auto& q = preview.quote();
            valid = scene.valid = q.valid;
            if (q.valid) scene.editedWalls = preview.layout().walls;
            char label[80]{};
            std::snprintf(label, sizeof(label), "Move %.2f m    ",
                          std::hypot(drag->end.x - drag->start.x, drag->end.z - drag->start.z));
            hint = q.valid ? std::string(label) + cash(q.cost) : q.message;
            if (in.release) {
                if (game.apply(preview)) {
                    play("build");
                    dirty = true;
                } else
                    say(game.current().message);
                drag.reset();
                scene.preview.reset();
            }
        } else if (handle) {
            hint = "Drag to resize or move this corner";
            ui.pointing = true;
            if (in.press && !in.release) drag = Plan{Tool::Wall, *handle, *handle, 0, 0, true, true};
        } else if (auto obj = game.house.objectAt(c)) {
            hint = std::string("Move ") + label(obj->type);
            ui.pointing = true;
            if (in.press) {
                moveFrom = obj->at;
                pickingUp = !in.release;
                pickupPoint = ui.mouse;
                tool = obj->type;
                rotation = obj->rotation;
            }
        }
    } else if (scene.building) {
        const bool line =
            tool == Tool::Curve || tool == Tool::Wall || tool == Tool::HalfWall || tool == Tool::Fence;
        const bool stretch = line || tool == Tool::Room || tool == Tool::Floor || tool == Tool::Ground ||
                             tool == Tool::Pool || tool == Tool::FloorPaint;
        Plan plan{tool, c, c, rotation, 0, true};
        if (in.press) {
            plan.rotateDrag = in.shift && isFurniture(tool);
            drag = plan;
        }
        if (drag && drag->rotateDrag) {
            float dx = p.x - drag->start.x, dz = p.z - drag->start.z;
            if (std::hypot(dx, dz) > .08f) rotation = gridRotation(std::atan2(dx, dz));
            plan = *drag;
            plan.rotation = rotation;
        }
        if (pickingUp && in.release) {
            pickingUp = false;
            if (glm::distance(pickupPoint, ui.mouse) > 5.f) drag = plan;
        }
        if (stretch) {
            if (drag) plan = *drag;
            plan.rotation = rotation;
            if (line && chainStart) plan.start = *chainStart;
            plan.end = c;
        }
        plan = gridPlan(plan, game.size(), quarterTiles);
        if (stretch) {
            if (!drag && !chainStart) {
                if (line || tool == Tool::Room) {
                    hint = line ? "Click or drag a wall" : "Drag a room";
                    scene.preview = plan;
                }
            } else if (line && drag && !chainStart && in.release && plan.start == plan.end) {
                chainStart = plan.start;
                drag.reset();
                return;
            }
        }
        if (hint.empty()) {
            std::optional<Game::Preview> preview;
            if (!moveFrom) preview = game.preview(plan);
            auto q = moveFrom ? game.moveFree(*moveFrom, plan) : preview->quote();
            scene.valid = valid = q.valid;
            scene.preview = plan;
            if (!valid)
                hint = q.message;
            else {
                char dims[74]{};
                float dx = std::abs(plan.end.x - plan.start.x), dz = std::abs(plan.end.z - plan.start.z);
                if (tool == Tool::Curve) {
                    double arc = arcLength(plan);
                    std::snprintf(dims, sizeof(dims), "%.2f m arc   %d deg    ", arc, rotation >= 2 ? 180 : 90);
                } else if (line)
                    std::snprintf(dims, sizeof(dims), "%.2f m   %s    ", std::hypot(dx, dz),
                                  dx && dz ? "45 deg" : "");
                else if (stretch)
                    std::snprintf(dims, sizeof(dims), "%.0f x %.0f m    ", dx, dz);
                else if (isFurniture(tool)) {
                    float angle = rotationRadians(plan.rotation) * 180 / pi;
                    const auto size = objectSize(tool);
                    std::snprintf(dims, sizeof(dims), "%s   %.2f x %.2f x %.2f m   %.0f deg    ", label(tool),
                                  size.x, size.z, size.y, angle);
                }
                hint = std::string(dims) + (moveFrom ? "Place" : q.cost ? cash(q.cost) : "Remove");
            }
            if (in.release && drag) {
                if (moveFrom ? game.moveFree(*moveFrom, plan, true).valid : game.apply(*preview)) {
                    play("build");
                    dirty = true;
                    moveFrom.reset();
                    if (line && chainStart) chainStart = plan.end;
                } else
                    say(game.current().message);
                scene.preview.reset();
                drag.reset();
                return;
            }
        }
    } else {

        if (auto obj = game.house.objectAt(c)) {
            switch (obj->type) {
            case Tool::Bed:
                hint = "Sleep";
                break;
            case Tool::Fridge:
            case Tool::Table:
                hint = "Eat a meal";
                break;
            case Tool::Shower:
                hint = "Take a shower";
                break;
            case Tool::Plant:
                hint = "Water the plant";
                break;
            case Tool::Desk:
                hint = "Sketch";
                break;
            case Tool::Bookcase:
            case Tool::Lamp:
                hint = "Read";
                break;
            case Tool::Dresser:
                hint = "Change clothes";
                break;
            case Tool::Sink:
                hint = "Wash hands";
                break;
            case Tool::Counter:
                hint = "Cook";
                break;
            default:
                hint = std::string("Use ") + label(obj->type);
            }
            if (game.current().willQueue()) hint = "Queue   /   " + hint;
            ui.pointing = true;
        }
        if (in.press && !in.shift) {
            contextTarget = c;
            socialTarget = {};
            actionCenter = {std::clamp(ui.mouse.x, 384.f, ui.w - 299.f),
                            std::clamp(ui.mouse.y, 214.f, ui.h - 344.f)};
        } else if (in.press || in.secondary) {
            if (in.shift ? game.enqueue(c) : game.interact(c)) dirty = true;
            say(game.current().message);
        }
    }
    if (!hint.empty()) {
        float w = ui.width(hint, 18, Font::Bold) + 28;
        float left = std::clamp(ui.mouse.x + 17, 5.f, ui.w - w - 5);
        float top = std::max(10.f, ui.mouse.y - 42);
        if (scene.preview && isFurniture(scene.preview->tool)) {
            const Cell center = scene.preview->start;
            const auto above =
                projectPixel(matrix, {center.x, metric::floorY + objectSize(tool).y, center.z}, {ui.w, ui.h});
            if (above) {
                left = std::clamp(above->x - w / 2, 5.f, ui.w - w - 5);
                top = above->y - 74;
                if (top < 92) top = std::min(ui.h - 58, ui.mouse.y + 30);
            }
        }
        if (scene.building && valid) {
            Point a{left + w / 2, top + 34};
            ui.tri(a + Point{-12, 0}, a + Point{12, 0}, a + Point{0, 15}, ink);
            ui.fill({left - 2, top - 2, w + 4, 40}, ink, 20);
            ui.fill({left, top, w, 35}, rgb(0xf8faff), 18);
            ui.tri(a + Point{-10, -1}, a + Point{10, -1}, a + Point{0, 12}, rgb(0xf8faff));
            ui.text(hint, left + w / 2, top + 17, 18, ink, Font::Bold, .5f);
        } else {
            ui.fill({left, top, w, 35}, valid ? ink : berry, 13);
            ui.text(hint, left + w / 2, top + 17, 18, paper, Font::Bold, .5f);
        }
    }
}

void App::inGame(const Input& in, float dt) {
    if (dialog == Dialog::None && !searching) {
        if (in.key(GLFW_KEY_F1)) go(Screen::Live);
        if (in.key(GLFW_KEY_F2) || in.key(GLFW_KEY_F3)) {
            go(Screen::Build);
            collapsed = false;
            query.clear();
            section = in.key(GLFW_KEY_F2) ? 1 : 0;
            category = firstTile = 0;
            chooseTool(section ? Tool::Sofa : Tool::Room);
        }
        if (in.key(GLFW_KEY_B)) go(screen == Screen::Live ? Screen::Build : Screen::Live);
        if (in.key(GLFW_KEY_F9)) {
            shadows = !shadows;
            grassBlades = shadows ? 4 : 2;
            say(shadows ? "Full lighting and grass" : "Light mode   /   Reduced grass and shadows");
        }
        const bool ctrl = in.ctrl;
        if (ctrl && in.key(GLFW_KEY_S)) saveGame();
        if (screen == Screen::Build) {
            if (in.secondary || in.key(GLFW_KEY_ENTER)) {
                if (chainStart || drag) {
                    chainStart.reset();
                    drag.reset();
                } else {
                    cloneMode = false;
                    if (moveFrom) toggleMove();
                    if (!movingItem) toggleMove();
                }
            }
            if (in.key(GLFW_KEY_G)) hideGrid = !hideGrid;
            if (in.key(GLFW_KEY_F5)) quarterTiles = !quarterTiles;
            if (in.key(GLFW_KEY_M) || in.key(GLFW_KEY_H)) {
                cloneMode = false;
                if (moveFrom) toggleMove();
                if (!movingItem) toggleMove();
            }
            if (in.key(GLFW_KEY_K)) chooseTool(Tool::Sell);
            if (in.key(GLFW_KEY_E) && !game.house.objects.empty() && in.ctrl) {
                if (movingItem) toggleMove();
                chainStart.reset();
                cloneMode = !cloneMode;
            }
            if (in.key(GLFW_KEY_DELETE) && moveFrom) {
                if (auto item = game.house.atAnchor(*moveFrom)) {
                    auto point = centerOf(*item);
                    if (game.build({Tool::Sell, point, point, 0, 0, true})) dirty = true;
                    say(game.current().message);
                }
                toggleMove();
            }
            if (ctrl && movingItem && (in.key(GLFW_KEY_Z) || in.key(GLFW_KEY_Y))) toggleMove();
            if (in.key(GLFW_KEY_COMMA)) rotateTool(-3);
            if (in.key(GLFW_KEY_PERIOD)) rotateTool(3);
            if (in.key(GLFW_KEY_R)) rotateTool(in.shift ? 3 : 6);
            if (ctrl && in.key(GLFW_KEY_Z) && game.canUndo()) {
                dirty |= game.undo();
                say(game.current().message);
            }
            if (ctrl && in.key(GLFW_KEY_Y) && game.canRedo()) {
                dirty |= game.redo();
                say(game.current().message);
            }
        } else {
            if (in.key(GLFW_KEY_F4)) {
                showDecisions = !showDecisions;
                showTown = false;
            }
            if (in.key(GLFW_KEY_F6)) {
                showTown = !showTown;
                showDecisions = false;
            }
            if (in.key(GLFW_KEY_TAB)) selectResident((game.selected() + 1) % game.controllable());
            if (in.key(GLFW_KEY_SPACE)) game.speed = game.speed ? 0 : 1;
            for (int i = 0; i < 4; ++i)
                if (in.key(GLFW_KEY_0 + i)) game.speed = i;
            if (in.key(GLFW_KEY_J) && !game.current().working()) dialog = Dialog::Jobs;
        }
    }
    ui.enabled = dialog == Dialog::None;
    if (screen == Screen::Live && ui.enabled && game.speed && dt > 0) {
        auto household = town.household();
        town.tick(dt);
        if (household != town.household()) {
            go(Screen::Live);
            resetView();
        }
        if (!town.notice.empty()) {
            say(town.notice);
            town.notice.clear();
        }
        dirty = true;
        for (const auto& event : game.events) {
            if (event.kind == Outcome::Paid) {
                play("pay");
                say(game.member(event.actor).person.name + "  " + event.message);
            } else if (event.actor == game.selectedId() && !event.automatic) {
                say(event.message);
            }
        }
    }
    if (screen == Screen::Build)
        buildBar(in);
    else
        liveControls(in);
    camera(in, dt);
    if (contextTarget)
        actionMenu(in);
    else
        pick(in);
    ui.enabled = true;
}

void App::liveControls(const Input& in) {
    ui.panel({20, 16, 337, 66}, 21);
    ui.flower(54, 49, 19, jade, gold);
    ui.text(worlds[game.world].lots[game.lot].name, 85, 36, 20, ink, Font::Bold, 0, 149);
    ui.text(worlds[game.world].name, 85, 60, 16, muted);
    ui.text(cash(game.funds), 337, 47, 26, jade, Font::Bold, 1, 97);
    ui.panel({ui.w - 350, 16, 330, 66}, 20);
    if (ui.button({ui.w - 340, 27, 94, 44}, "Build", screen == Screen::Build ? Style::Filled : Style::Plain))
        go(Screen::Build);
    if (ui.button({ui.w - 240, 27, 94, 44}, "Live", screen == Screen::Live ? Style::Filled : Style::Plain))
        go(Screen::Live);
    if (ui.button({ui.w - 140, 27, 110, 44}, "Menu", Style::Dark)) dialog = Dialog::Pause;
    liveBar(in);

    float rx = ui.w - 126;
    if (ui.button({rx, 372, 106, 39}, "Town", showTown ? Style::Filled : Style::Glass, true, 17)) {
        showTown = !showTown;
        showDecisions = false;
    }
    if (showTown) {
        const float left = rx - 344;
        ui.panel({left, 96, 326, 244}, 22);
        auto row = [&](int n, const std::string& text) {
            ui.text(text, left + 18, 122 + n * 27, 17, ink, n ? Font::Body : Font::Bold, 0, 292);
        };
        row(0, "Neighborhood   /   F6");
        if (town.enabled()) {
            const auto& other = town.away();
            const auto& account = town.account(town.household());
            row(1, std::string(worlds[other.world].lots[other.lot].name) + "   " + cash(other.funds));
            row(2, town.traveling()  ? "On the way..."
                   : game.visiting() ? game.member(game.guestId()).person.name + " is visiting"
                                     : "Weekly bills   $100");
            row(3, "Balance due   " + cash(account.outstanding));
            if (ui.button({left + 16, 217, 294, 43}, "Switch household", Style::Plain,
                          !game.visiting() && !town.traveling()) &&
                town.switchHome()) {
                go(Screen::Live);
                resetView();
                dirty = true;
                return;
            }
            if (ui.button({left + 16, 272, 294, 43}, game.visiting() ? "Return home" : "Visit neighbor",
                          Style::Sunny, !town.traveling())) {
                if (town.visit()) {
                    dirty = true;
                    showTown = false;
                    if (!game.speed) game.speed = 1;
                } else
                    say("Finish work or clear the arrival space.");
            }
        } else {
            row(1, "Add a furnished home nearby.");
            row(2, "Each home pays $100 per week.");
            row(3, "Visit or switch between homes.");
            if (ui.button({left + 16, 218, 294, 44}, "Add neighbor", Style::Sunny)) {
                if (town.createNeighbor())
                    dirty = true;
                else
                    say("Could not create a neighbor.");
            }
        }
        if (ui.hover({left, 96, 326, 244})) ui.clicked = true;
    }
    if (screen == Screen::Live &&
        ui.button({rx, 97, 106, 39}, std::array{"Cutaway", "Low walls", "Walls up", "Roof"}[wallMode],
                  Style::Glass, true, 17))
        wallMode = (wallMode + 1) % 4;
    if (ui.button({rx, 143, 106, 39}, "Center", Style::Glass, true, 17)) resetView();
    if (ui.button({rx, 189, 50, 38}, "<", Style::Glass, true, 23)) yaw -= pi / 4;
    if (ui.button({rx + 56, 189, 50, 38}, ">", Style::Glass, true, 23)) yaw += pi / 4;
    if (ui.button({rx, 234, 50, 38}, "-", Style::Glass, true, 24)) zoom /= 1.16f;
    if (ui.button({rx + 56, 234, 50, 38}, "+", Style::Glass, true, 24)) zoom *= 1.16f;
    if (ui.button({rx, 280, 106, 38}, "Tilt view", Style::Glass, true, 17))
        pitch = pitch < .64f ? .76f : pitch < 1.f ? 1.2f : .46f;
    if (screen == Screen::Live && (ui.button({rx, 326, 106, 38}, followResident ? "Following" : "Follow",
                                             followResident ? Style::Filled : Style::Glass, true, 17) ||
                                   (in.key(GLFW_KEY_F) && ui.enabled))) {
        followResident = followResident ? ResidentId{} : game.selectedId();
        if (followResident) {
            zoom = std::max(zoom, game.size() * .29f);
            pitch = .21f;
        }
    }
    if (ui.button({20, 97, 108, 39}, "Controls", Style::Glass, true, 17)) dialog = Dialog::Help;
}

void App::careerPanel() {
    float x = ui.w / 2 - 326, y = ui.h / 2 - 289;
    ui.panel({x, y, 652, 578}, 31);
    ui.text("Careers", x + 37, y + 54, 45, ink, Font::Title);
    ui.text("One shift per day. Get promoted after 3 and 6 shifts.", x + 38, y + 109, 21, muted);
    for (int i = 0; i < 3; ++i) {
        auto& job = careers[i];
        Rect r{x + 37, y + 152 + i * 108, 578, 96};
        bool active = game.current().career == i;
        int wage = active ? game.current().hourlyPay() : job.hourly[0];
        ui.fill(r, active ? mint : cloud, 18);
        ui.text(job.name, r.x + 20, r.y + 27, 25, ink, Font::Bold);
        ui.text(to_string(job.hours) + " h    /    " + cash(wage) + " per hour    /    " +
                    cash(wage * job.hours) + " per shift",
                r.x + 20, r.y + 65, 20, muted);
        if (ui.button({r.x + 406, r.y + 23, 154, 48},
                      active                      ? to_string(game.current().shifts) + " shifts"
                      : game.current().career < 0 ? "Join"
                                                  : "Switch",
                      Style::Filled, !active)) {
            if (game.hire(i)) {
                dirty = true;
                dialog = Dialog::None;
            }
            say(game.current().message);
        }
    }
    if (game.current().career >= 0) {
        auto& scheduled = game.current().dailyShift;
        if (ui.button({x + 37, y + 490, 388, 52},
                      scheduled ? "Daily at 9 AM   /   On" : "Daily at 9 AM   /   Off",
                      scheduled ? Style::Filled : Style::Plain)) {
            scheduled = !scheduled;
            dirty = true;
        }
    } else
        ui.text("Changing jobs resets your career level.", x + 38, y + 516, 19, muted);
    if (ui.button({x + 465, y + 490, 150, 52}, "Back", Style::Dark)) dialog = Dialog::None;
}
void App::modal() {
    ui.fill({0, 0, ui.w, ui.h}, rgb(0x0e2942, .51f));
    if (dialog == Dialog::Jobs) {
        careerPanel();
        return;
    }
    float mid = ui.w / 2, cy = ui.h / 2;
    if (dialog == Dialog::Help) {
        ui.panel({mid - 339, cy - 283, 678, 566}, 29);
        ui.text("Controls", mid, cy - 224, 43, ink, Font::Title, .5f);
        auto row = [&](int i, const char* action, const char* key) {
            float y = cy - 164 + 37 * i;
            ui.text(action, mid - 295, y, 20, muted);
            ui.text(key, mid + 295, y, 20, ink, Font::Bold, 1);
        };
        row(0, "Move / zoom to pointer", "Hold right and drag, WASD / wheel or Z, X");
        row(1, "Turn and tilt / overhead / reset", "Middle drag or Q, E / T / Home");
        row(2, "Center / follow a resident", "Click / right-click a portrait");
        row(3, "Live / Furnish / Build", "F1 / F2 / F3     B toggles");
        row(4, "Cutaway / move / sell / clone", "V / H / K / Ctrl+E");
        row(5, "Rotate 45 or 90 degrees", "Comma or period / R");
        row(6, "Grid lines / half or quarter tile", "G / F5");
        row(7, "Actions / queue / go now", "Click / Shift+click / right-click");
        row(8, "Pause / speed / jobs / switch", "Space / 1, 2, 3 / J / Tab");
        row(9, "Undo / redo / save / cancel", "Ctrl+Z / Ctrl+Y / Ctrl+S / Esc");
        if (ui.button({mid - 117, cy + 211, 234, 49}, "Back to game", Style::Filled)) dialog = Dialog::None;
    } else if (dialog == Dialog::SaveOver) {
        ui.panel({mid - 263, cy - 120, 526, 240});
        ui.text("Replace saved game?", mid, cy - 66, 34, ink, Font::Title, .5f);
        ui.text("This will replace your previous household.", mid, cy - 9, 20, muted, Font::Body, .5f);
        if (ui.button({mid - 223, cy + 37, 211, 50}, "Cancel")) dialog = Dialog::Pause;
        if (ui.button({mid + 10, cy + 37, 211, 50}, "Replace save", Style::Danger)) {
            overwrite = false;
            dialog = Dialog::Pause;
            saveGame();
        }
    } else {
        float top = cy - 249;
        ui.panel({mid - 202, top, 404, 498}, 31);
        ui.flower(mid, top + 2, 32, jade);
        ui.text("Paused", mid, top + 71, 46, ink, Font::Title, .5f);
        auto entry = [&](int i, const char* label, Style style = Style::Plain) {
            return ui.button({mid - 164, top + 125 + i * 62, 328, 50}, label, style, true, 21);
        };
        if (entry(0, "Resume", Style::Sunny)) dialog = Dialog::None;
        if (entry(1, "Save household", Style::Filled)) saveGame();
        if (entry(2, "Controls")) dialog = Dialog::Help;
        if (entry(3, sound ? "Sound on" : "Sound off")) sound = !sound;
        if (entry(4, dirty ? "Leave without saving" : "Main menu", dirty ? Style::Danger : Style::Dark))
            go(Screen::Home);
        ui.text("Time is stopped", mid, top + 461, 18, muted, Font::Body, .5f);
    }
}
void App::frame(int width, int height, const Input& in, double dt, const std::string& shot) {
    builtThisFrame = false;
    now += float(dt);
    ui.frame(width, height, in.mouse, in.press);
    scene = {};
    scene.grassBlades = grassBlades;
    scene.shadows = shadows;
    mesh.clear();
    sky = rgb(0xceebdc);
    if (in.key(GLFW_KEY_ESCAPE)) back();
    Screen page = screen;
    switch (page) {
    case Screen::Home:
        menu();
        break;
    case Screen::Gallery:
        gallery();
        break;
    case Screen::Creator:
        creator(in);
        break;
    case Screen::World:
        chooseWorld();
        break;
    case Screen::Lot:
        chooseLot();
        break;
    case Screen::Build:
    case Screen::Live:
        sky = rgb(0xa2dce5);
        inGame(in, float(dt));
        break;
    }
    if (scene.creator || page == Screen::Build || page == Screen::Live) {
        if (scene.creator || (page == Screen::Live && dialog == Dialog::None && game.speed))
            animationTime += float(dt);
        scene.seconds = animationTime;
        for (int i = 0; i < game.count(); ++i) {
            auto& p = game.member(i).person;
            scene.customModels[i] = models.available(p.female);
        }
        scene.customModel = scene.customModels[game.selected()];
        drawScene(mesh, game, scene);
        models.draw(mesh, game, scene);
    }
    if (dialog != Dialog::None) modal();
    if (now < until && !notice.empty()) {
        float width = ui.width(notice, 19, Font::Bold) + 47;
        float top = playing() ? 94.f : ui.h - 62;
        ui.fill({(ui.w - width) / 2, top, width, 43}, ink, 17);
        ui.text(notice, ui.w / 2, top + 21, 19, paper, Font::Bold, .5f);
    }
    if (ui.clicked && !builtThisFrame) play("pop");
    renderer.draw(mesh, ui.vertices, matrix, sky, sceneLighting(game, scene, matrix), shot);
}

} // namespace toon
