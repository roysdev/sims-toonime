#include "app.hpp"
#include <algorithm>
#include <cctype>
#include <glm/geometric.hpp>
#include <numeric>

namespace toon {
namespace {
std::string lower(std::string input) {
    for (char& c : input)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return input;
}
bool finish(Tool t) {
    return t == Tool::WallPaint || t == Tool::FloorPaint || t == Tool::Ground;
}
Color swatch(Tool t, int variant) {
    constexpr int colors[][4] = {{0xffdfb1, 0xec98a0, 0x85cbb8, 0x75bcec},
                                 {0xfdd395, 0x9f6859, 0xf1eff4, 0x53b5af},
                                 {0x94c96d, 0xf2cf87, 0xc48163, 0x98a6ae}};
    return rgb(colors[t == Tool::WallPaint ? 0 : t == Tool::FloorPaint ? 1 : 2][variant]);
}
const char* hintFor(Tool t) {
    switch (t) {
    case Tool::Room:
        return "Drag to enclose a room. Add a door for access.";
    case Tool::Floor:
    case Tool::Pool:
    case Tool::Ground:
    case Tool::FloorPaint:
        return "Drag to cover an area.";
    case Tool::Curve:
        return "Click two endpoints or drag. R flips the arc or changes its sweep.";
    case Tool::Wall:
    case Tool::HalfWall:
    case Tool::Fence:
        return "Click to chain walls. Right-click ends the run.";
    case Tool::Door:
    case Tool::Window:
    case Tool::WallPaint:
        return "Click the wall face or its base.";
    case Tool::Sell:
        return "Remove a structure or sell furniture for 80%.";
    default:
        return "Click to place. R rotates. Shift+R turns 15 degrees.";
    }
}

struct Group {
    const char* name;
    std::vector<Tool> items;
};
const std::vector<Group> groups[] = {
    {{"Walls & rooms",
      {Tool::Room, Tool::Wall, Tool::Curve, Tool::HalfWall, Tool::Door, Tool::Window, Tool::Floor}},
     {"Openings", {Tool::Door, Tool::Window}},
     {"Finishes", {Tool::WallPaint, Tool::FloorPaint}},
     {"Outdoors", {Tool::Fence, Tool::Pool, Tool::Ground, Tool::Tree, Tool::Flowers}}},
    {{"Comfort", {Tool::Bed, Tool::Sofa, Tool::Chair, Tool::Table, Tool::Dresser}},
     {"Kitchen", {Tool::Fridge, Tool::Sink, Tool::Counter, Tool::Table, Tool::Chair}},
     {"Bathroom", {Tool::Shower, Tool::Toilet, Tool::Sink}},
     {"Study", {Tool::Desk, Tool::Bookcase, Tool::Lamp, Tool::Chair}},
     {"Decor", {Tool::Plant, Tool::Lamp, Tool::Flowers}},
     {"Favorites", {}}},
    {{"Ground", {Tool::Ground}},
     {"Water", {Tool::Pool}},
     {"Plants", {Tool::Tree, Tool::Flowers, Tool::Plant}},
     {"Borders", {Tool::Fence, Tool::HalfWall}}},
    {{"Bedroom", {Tool::Bed, Tool::Dresser, Tool::Lamp}},
     {"Living", {Tool::Sofa, Tool::Bookcase, Tool::Plant, Tool::Lamp}},
     {"Kitchen", {Tool::Fridge, Tool::Sink, Tool::Counter, Tool::Table, Tool::Chair}},
     {"Bathroom", {Tool::Shower, Tool::Toilet, Tool::Sink}},
     {"Office", {Tool::Desk, Tool::Bookcase, Tool::Chair, Tool::Lamp}}}};
} // namespace

// Use the actual lot meshes for the catalogue. Bake the projection and sort
// once per object type so the player sees the same silhouette and colors.
void App::itemPreview(Tool t, Rect r) {
    const auto x = r.cx(), y = r.cy();
    if (t == Tool::Sell) {
        ui.icon(t, x, y, berry);
        return;
    }
    auto& ready = thumbnails[int(t)];
    if (ready.empty()) {
        std::vector<Vertex> geometry;
        drawItem(geometry, t);
        if (geometry.empty()) return;
        Point lo(1e6f), hi(-1e6f);
        const glm::vec3 view = glm::normalize(glm::vec3(.58f, .54f, 1)),
                        right = glm::normalize(glm::vec3(1, 0, -.58f)), up = glm::cross(view, right);
        for (auto& v : geometry) {
            v.pos = {glm::dot(right, v.pos), -glm::dot(up, v.pos), glm::dot(view, v.pos)};
            lo = glm::min(lo, Point(v.pos));
            hi = glm::max(hi, Point(v.pos));
            float brightness = .82f + .2f * std::max(0.f, glm::dot(v.normal, glm::vec3(-.4f, .8f, .4f)));
            v.color *= Color(brightness, brightness, brightness, 1);
        }
        std::vector<size_t> order(geometry.size() / 3);
        std::iota(order.begin(), order.end(), 0);
        auto z = [&](size_t i) {
            return geometry[i * 3].pos.z + geometry[i * 3 + 1].pos.z + geometry[i * 3 + 2].pos.z;
        };
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return z(a) < z(b); });
        for (size_t i : order)
            for (int j = 0; j < 3; ++j) {
                Vertex v = geometry[3 * i + j];
                v.pos = glm::vec3((Point(v.pos) - (lo + hi) * .5f) / std::max(hi.x - lo.x, hi.y - lo.y), 0);
                ready.push_back(v);
            }
    }
    for (auto v : ready) {
        v.pos = glm::vec3((Point{x, y} + Point(v.pos) * std::min(r.w, r.h)) * ui.scale, 0);
        ui.vertices.push_back(v);
    }
}

void App::chooseTool(Tool type) {
    chainStart.reset();
    drag.reset();
    moveFrom.reset();
    pickingUp = false;
    cloneMode = movingItem = false;
    rotation = finish(type) ? 1 : 0;
    tool = type;
    if (wallMode == 3) wallMode = 0;
}

void App::buildBar(const Input& in) {
    const float cx = ui.w / 2;
    ui.panel({cx - 248, 16, 496, 66}, 21);
    auto history = [&](bool redo) {
        if (movingItem) toggleMove();
        chainStart.reset();
        drag.reset();
        dirty |= redo ? game.redo() : game.undo();
        say(game.message);
    };
    if (ui.button({cx - 238, 28, 68, 42}, "Undo", Style::Plain, game.canUndo(), 17)) history(false);
    if (ui.button({cx - 164, 28, 68, 42}, "Redo", Style::Plain, game.canRedo(), 17)) history(true);
    if (ui.button({cx - 90, 28, 95, 42}, std::array{"Cutaway", "Low walls", "Walls up", "Roof"}[wallMode],
                  Style::Plain, true, 17))
        wallMode = (wallMode + 1) % 4;
    if (ui.button({cx + 11, 28, 75, 42}, "Homes", Style::Plain, true, 17)) {
        section = 3;
        category = 0;
        collapsed = false;
        query.clear();
        firstTile = 0;
    }
    if (ui.button({cx + 92, 28, 69, 42}, hideGrid ? "Free" : "Snap", Style::Plain, true, 17))
        hideGrid = !hideGrid;
    if (ui.button({cx + 167, 28, 71, 42}, std::array{"Clock", "Day", "Night"}[previewTime], Style::Plain, true,
                  17))
        previewTime = (previewTime + 1) % 3;

    float x = 19, top = ui.h - 241, left = 322, width = ui.w - left - 19;
    bool bare = game.house.walls.empty() && game.house.objects.empty() && game.house.floors.empty() &&
                game.house.regions.empty() && game.house.surfaces.empty();
    if (!collapsed) {
        ui.panel({x, top, 286, 225}, 19);
        Rect search{x + 12, top + 11, 262, 36};
        if (ui.pressed && ui.enabled) searching = search.has(ui.mouse);
        ui.hit(search);
        if (searching && ui.enabled) {
            if (in.key(GLFW_KEY_ENTER)) searching = false;
            if (in.key(GLFW_KEY_BACKSPACE) && !query.empty()) query.pop_back();
            if (query.size() < 22) query += in.letters;
            firstTile = 0;
        }
        ui.fill(search, searching ? mint : cloud, 10);
        ui.text(query.empty() && !searching ? "Search all items" : query + (searching ? "|" : ""),
                search.x + 12, search.cy(), 18, muted, Font::Body, 0, 212);
        if (!query.empty()) {
            ui.text("x", search.x + 243, search.cy(), 20, jade, Font::Bold, .5f);
            if (ui.pressed && ui.enabled && search.has(ui.mouse) && ui.mouse.x > search.x + 224) {
                query.clear();
                searching = false;
            }
        }
        for (int i = 0; i < 3; ++i) {
            if (ui.button({x + 12 + i * 89, top + 55, 84, 36}, std::array{"Build", "Furnish", "Terrain"}[i],
                          i == section ? Style::Filled : Style::Plain, true, 18)) {
                section = i;
                category = 0;
                firstTile = 0;
                query.clear();
                searching = false;
                chooseTool(groups[i][0].items[0]);
            }
        }
        for (int i = 0; i < int(groups[section].size()); ++i) {
            if (ui.button({x + 12 + i % 2 * 133, top + 99 + 37 * (i / 2), 129, 33}, groups[section][i].name,
                          i == category ? Style::Dark : Style::Plain, true, 16)) {
                category = i;
                firstTile = 0;
                query.clear();
                searching = false;
                if (!groups[section][i].items.empty()) chooseTool(groups[section][i].items[0]);
            }
        }
        if (section != 1 && section != 3) {
            if (ui.button({x + 12, top + 175, 262, 38}, "Browse by room", Style::Sunny, true, 17)) {
                section = 3;
                category = 0;
                query.clear();
                firstTile = 0;
            }
        }

        ui.panel({left, top, width, 225}, 20);
        auto& group = groups[section][category];
        auto items = group.items;
        if (!query.empty() || items.empty()) {
            items.clear();
            for (int i = 0; i < int(Tool::Count); ++i) {
                if (query.empty() ? favourites[i]
                                  : lower(label(Tool(i))).find(lower(query)) != std::string::npos)
                    items.push_back(Tool(i));
            }
        }
        std::string title =
            query.empty() ? (section == 3 ? "Rooms   /   " : "") + std::string(group.name) : "Search results";
        ui.text(title, left + 20, top + 28, 23, ink, Font::Bold, 0, width - 503);
        if (bare) {
            auto starter = game.starterQuote(), furnished = game.starterQuote(true);
            if (ui.button({ui.w - 506, top + 10, 221, 37}, "Starter   $" + std::to_string(starter.cost),
                          Style::Sunny, starter.valid, 18)) {
                if (game.starter()) {
                    dirty = true;
                    play("build");
                }
                say(game.message);
            }
            if (ui.button({ui.w - 276, top + 10, 241, 37}, "Furnished   $" + std::to_string(furnished.cost),
                          Style::Filled, furnished.valid, 18)) {
                if (game.starter(true)) {
                    dirty = true;
                    play("build");
                }
                say(game.message);
            }
        } else {
            if (ui.button({ui.w - 349, top + 10, 137, 37}, "By room",
                          section == 3 ? Style::Filled : Style::Plain, true, 17)) {
                category = 0;
                section = 3;
                query.clear();
                firstTile = 0;
            }
            if (ui.button({ui.w - 205, top + 10, 166, 37}, "Favorites", Style::Plain, true, 17)) {
                category = 5;
                section = 1;
                query.clear();
                firstTile = 0;
            }
        }
        int per = std::clamp(int((width - 28) / 119), 5, 10);
        if (firstTile >= int(items.size())) firstTile = 0;
        bool paged = int(items.size()) > per;
        float step = (width - 28 - (paged ? 101 : 0)) / per;

        if (items.empty())
            ui.text(query.empty() ? "Star an item to keep it here." : "No matching items.", left + 33,
                    top + 100, 22, muted);
        for (int i = 0; i < per && i + firstTile < int(items.size()); ++i) {
            Tool t = items[firstTile + i];
            Rect tile{left + 14 + i * step, top + 55, step - 8, 102};
            bool on = t == tool && !movingItem && !cloneMode;
            ui.fill(tile, on ? mint : ui.hover(tile) ? rgb(0xe0eae0) : cloud, 14);
            if (on) ui.fill({tile.x + 16, tile.y + 98, tile.w - 32, 4}, jade, 2);
            Rect star{tile.x + tile.w - 27, tile.y + 1, 26, 28};
            bool& fav = favourites[int(t)];
            if (ui.hit(star)) fav = !fav;
            if (fav || ui.hover(tile))
                ui.text("*", star.cx(), star.cy() + 2, 27, fav ? berry : muted, Font::Bold, .5f);
            if (ui.hit(tile)) chooseTool(t);
            itemPreview(t, {tile.x + 5, tile.y + 5, tile.w - 10, 48});
            ui.text(label(t), tile.cx(), tile.y + 65, 18, ink, Font::Bold, .5f, tile.w - 8);
            auto cost = price(t);
            std::string unit;
            if (t == Tool::Curve || t == Tool::Wall || t == Tool::Room || t == Tool::HalfWall ||
                t == Tool::Fence)
                unit = " / m";
            if (t == Tool::Floor || t == Tool::FloorPaint || t == Tool::Ground || t == Tool::Pool)
                unit = " / m2";
            ui.text(cost ? "$" + std::to_string(cost) + unit : "Free", tile.cx(), tile.y + 85, 16, jade,
                    Font::Bold, .5f);
        }
        if (paged) {
            if (ui.button({left + width - 105, top + 87, 89, 36}, "More   >", Style::Dark, true, 17)) {
                firstTile += per;
                if (firstTile >= int(items.size())) firstTile = 0;
            }
        }
    } else {
        left = ui.w / 2 - 463;
        width = 926;
    }
    float bottom = ui.h - 68;
    if (collapsed) ui.panel({left, bottom - 6, width, 58}, 18);
    auto btn = [&](int offset, const char* label, bool selected = false, bool active = true) {
        return ui.button({left + 15 + offset * 87, bottom, 81, 39}, label,
                         selected ? Style::Filled : Style::Plain, active, 17);
    };
    if (btn(0, "Move", movingItem, !game.house.objects.empty())) {
        cloneMode = false;
        if (moveFrom) toggleMove();
        if (!movingItem) toggleMove();
    }
    if (btn(1, "Clone", cloneMode, !game.house.objects.empty())) {
        if (movingItem) toggleMove();
        cloneMode = !cloneMode;
        drag.reset();
        chainStart.reset();
    }
    if (btn(2, "Hammer", tool == Tool::Sell && !movingItem && !cloneMode)) chooseTool(Tool::Sell);
    if (btn(3, "Rotate", false, (tool == Tool::Curve || isFurniture(tool)) && (!movingItem || moveFrom)))
        rotateTool(in.shift ? 1 : 6);
    if (ui.button({left + width - 92, bottom, 77, 39}, collapsed ? "Show" : "Hide", Style::Dark, true, 17)) {
        collapsed = !collapsed;
        searching = false;
    }
    if (finish(tool) && !movingItem && !cloneMode) {
        for (int i = 0; i < 4; ++i) {
            float xx = left + 399 + i * 45;
            Rect choice{xx - 19, bottom, 38, 39};
            if (i == rotation) ui.disk(xx, bottom + 19, 19, ink);
            ui.disk(xx, bottom + 19, 16, swatch(tool, i));
            if (ui.hit(choice)) rotation = i;
        }
        ui.text(hintFor(tool), left + 570, bottom + 19, 17, muted, Font::Body, 0, width - 682);
    } else {
        const char* hint = cloneMode    ? "Click an item to buy another like it."
                           : movingItem ? (moveFrom ? "Click to place for free. R rotates. Esc cancels."
                                                    : "Click a piece of furniture to move it.")
                                        : hintFor(tool);
        ui.text(hint, left + 377, bottom + 19, 18, muted, Font::Body, 0, width - 488);
    }
}
} // namespace toon
