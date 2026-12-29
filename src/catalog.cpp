#include "app.hpp"
#include "build_icons.hpp"
#include "sim/objects.hpp"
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
        return "Click a tile or drag across several tiles.";
    case Tool::Curve:
        return "Click two endpoints or drag. R flips the arc or changes its sweep.";
    case Tool::Wall:
    case Tool::HalfWall:
    case Tool::Fence:
        return "Drag straight or diagonally. Right-click ends the run.";
    case Tool::Door:
    case Tool::Window:
    case Tool::WallPaint:
        return "Click the wall face or its base.";
    case Tool::Sell:
        return "Remove a structure or sell furniture for 80%.";
    default:
        return "Click to place. Comma and period rotate 45 degrees.";
    }
}

struct Group {
    const char* name;
    std::vector<Tool> items;
};
const std::vector<Group> groups[] = {
    {{"Construction",
      {Tool::Room, Tool::Wall, Tool::Door, Tool::Window, Tool::Floor, Tool::HalfWall, Tool::Curve,
       Tool::WallPaint, Tool::FloorPaint, Tool::Fence}},
     {"Openings", {Tool::Door, Tool::Window}},
     {"Finishes", {Tool::WallPaint, Tool::FloorPaint}},
     {"Outdoors", {Tool::Fence, Tool::Pool, Tool::Ground, Tool::Tree, Tool::Flowers}}},
    {{"Furniture",
      {Tool::Sofa, Tool::Bed, Tool::Table, Tool::Chair, Tool::Lamp, Tool::Dresser, Tool::Plant, Tool::Fridge,
       Tool::Sink, Tool::Counter, Tool::Shower, Tool::Toilet, Tool::Desk, Tool::Bookcase}},
     {"Kitchen", {Tool::Fridge, Tool::Sink, Tool::Counter, Tool::Table, Tool::Chair}},
     {"Bathroom", {Tool::Shower, Tool::Toilet, Tool::Sink}},
     {"Study", {Tool::Desk, Tool::Bookcase, Tool::Lamp, Tool::Chair}},
     {"Decor", {Tool::Plant, Tool::Lamp, Tool::Flowers}}},
    {{"Garden",
      {Tool::Ground, Tool::Pool, Tool::Tree, Tool::Flowers, Tool::Plant, Tool::Fence, Tool::HalfWall}},
     {"Water", {Tool::Pool}},
     {"Plants", {Tool::Tree, Tool::Flowers, Tool::Plant}},
     {"Borders", {Tool::Fence, Tool::HalfWall}}},
    {{"Bedroom", {Tool::Bed, Tool::Dresser, Tool::Lamp}},
     {"Living", {Tool::Sofa, Tool::Bookcase, Tool::Plant, Tool::Lamp}},
     {"Kitchen", {Tool::Fridge, Tool::Sink, Tool::Counter, Tool::Table, Tool::Chair}},
     {"Bathroom", {Tool::Shower, Tool::Toilet, Tool::Sink}},
     {"Office", {Tool::Desk, Tool::Bookcase, Tool::Chair, Tool::Lamp}}},
    {{"Favorites", {}}}};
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
    using namespace build;
    const float cx = ui.w / 2;
    std::string tip, detail;
    Rect anchor{};
    auto explain = [&](Rect r, std::string title, std::string action = {}) {
        if (!ui.hover(r)) return;
        anchor = r;
        tip = std::move(title);
        detail = std::move(action);
    };
    auto button = [&](Rect r, Icon glyph, const char* title, bool selected = false, bool enabled = true) {
        bool hover = ui.hover(r);
        if (selected || (enabled && hover)) ui.fill(r, selected ? active : rgb(0xd9ebf3), r.h * .48f);
        icon(ui, glyph, r.cx(), r.cy(), !enabled ? rgb(0x98b3bd) : selected ? white : teal, .96f);
        explain(r, title);
        return ui.hit(r, enabled);
    };

    plate(ui, {23, 15, 231, 74}, 36);
    ui.disk(61, 50, 28, teal);
    ui.flower(61, 50, 22, white, honey);
    ui.text(worlds[game.world].lots[game.lot].name, 163, 35, 22, teal, Font::Bold, .5f, 132);
    ui.fill({102, 49, 122, 2}, rim, 1);
    ui.text(cash(game.funds), 163, 65, 25, teal, Font::Bold, .5f, 136);
    blossom(ui, 28, 73, 9);

    const float pitchX = 66;
    plate(ui, {cx - 273, 16, 546, 64}, 32);
    for (int i = -3; i <= 3; ++i)
        ui.fill({cx + i * pitchX - 1, 29, 2, 34}, rim, 1);
    auto toolButton = [&](int i, Icon glyph, const char* title, bool selected = false, bool enabled = true) {
        return button({cx + (i - 3.5f) * pitchX - 26, 22, 52, 48}, glyph, title, selected, enabled);
    };
    auto history = [&](bool redo) {
        if (movingItem) toggleMove();
        cloneMode = false;
        chainStart.reset();
        drag.reset();
        dirty |= redo ? game.redo() : game.undo();
        say(game.current().message);
    };
    const bool shortcut = ui.enabled && !searching && in.ctrl;
    if (toolButton(0, Icon::Undo, "Undo   Ctrl+Z", false, game.canUndo()) ||
        (shortcut && in.key(GLFW_KEY_Z) && game.canUndo()))
        history(false);
    if (toolButton(1, Icon::Redo, "Redo   Ctrl+Y", false, game.canRedo()) ||
        (shortcut && in.key(GLFW_KEY_Y) && game.canRedo()))
        history(true);
    if (toolButton(2, Icon::Hand, "Move furniture or a wall joint   H", movingItem)) {
        cloneMode = false;
        toggleMove();
    }
    if (toolButton(3, Icon::Copy, "Copy furniture   Ctrl+E", cloneMode, !game.house.objects.empty())) {
        if (movingItem) toggleMove();
        cloneMode = !cloneMode;
        drag.reset();
        chainStart.reset();
    }
    if (toolButton(4, Icon::Hammer, "Sell or remove   K", tool == Tool::Sell && !movingItem && !cloneMode))
        chooseTool(Tool::Sell);
    if (toolButton(5, Icon::Rotate, tool == Tool::Curve ? "Change arc   R" : "Rotate 45 degrees   .", false,
                   !cloneMode && (tool == Tool::Curve || isFurniture(tool)) && (!movingItem || moveFrom)))
        rotateTool(3);
    if (toolButton(6, Icon::Grid, hideGrid ? "Show grid   G" : "Hide grid   G", !hideGrid))
        hideGrid = !hideGrid;
    if (toolButton(7, previewTime == 2 ? Icon::Moon : Icon::Sun,
                   std::array{"Preview daylight", "Preview night", "Use game time"}[previewTime]))
        previewTime = (previewTime + 1) % 3;

    const float mode = ui.w - 346;
    plate(ui, {mode, 16, 253, 64}, 32);
    ui.fill({mode + 7, 22, 126, 48}, active, 24);
    icon(ui, Icon::Hammer, mode + 35, 46, white, .85f);
    ui.text("Build", mode + 56, 46, 21, white, Font::Bold);
    blossom(ui, mode + 13, 73, 10);
    Rect live{mode + 136, 22, 110, 48};
    if (ui.hover(live)) ui.fill(live, wash, 24);
    icon(ui, Icon::Play, live.x + 26, 46, teal, .87f);
    ui.text("Live", live.x + 47, 46, 21, teal, Font::Bold);
    explain(live, "Return to Live mode   F1");
    if (ui.hit(live)) {
        go(Screen::Live);
        return;
    }
    auto roundButton = [&](float x, float y, Icon glyph, const char* title, bool on = false) {
        plate(ui, {x - 26, y - 26, 52, 54}, 26);
        return button({x - 22, y - 22, 44, 44}, glyph, title, on);
    };
    float rx = ui.w - 49;
    if (roundButton(rx, 46, Icon::Gear, "Menu and save   Esc")) dialog = Dialog::Pause;
    if (roundButton(rx, 131, Icon::Compass, "Reset view   Home")) resetView();
    ui.text("N", rx, 119, 11, teal, Font::Bold, .5f);
    if (roundButton(rx, 192, Icon::Plus, "Zoom in")) zoom *= 1.16f;
    if (roundButton(rx, 251, Icon::Minus, "Zoom out")) zoom /= 1.16f;
    if (roundButton(rx, 310, Icon::Orbit, ui.mouse.x < rx ? "Orbit left   Q" : "Orbit right   E"))
        yaw += (ui.mouse.x < rx ? -1 : 1) * std::numbers::pi_v<float> / 4;
    if (roundButton(rx, 369, Icon::Plan, "Overhead view   T", pitch > 1.35f)) {
        if (pitch > 1.35f)
            pitch = previousPitch;
        else {
            previousPitch = pitch;
            pitch = std::numbers::pi_v<float> / 2;
        }
    }
    if (roundButton(rx, 428, Icon::Walls,
                    std::array{"Low walls   V", "Raise walls   V", "Show roof   V", "Cutaway   V"}[wallMode]))
        wallMode = (wallMode + 1) % 4;
    if (roundButton(rx, 487, Icon::Tilt, "Tilt camera"))
        pitch = pitch < .64f ? .76f : pitch < 1.f ? 1.2f : .46f;
    Rect help{25, 103, 43, 43};
    plate(ui, help, 21);
    ui.text("?", help.cx(), help.cy() - 2, 25, teal, Font::Bold, .5f);
    explain(help, "Controls");
    if (ui.hit(help)) dialog = Dialog::Help;

    const bool bare = game.house.walls.empty() && game.house.objects.empty() && game.house.floors.empty() &&
                      game.house.regions.empty() && game.house.surfaces.empty();
    auto selectGroup = [&](int index, int group) {
        section = index;
        category = group;
        firstTile = 0;
        query.clear();
        searching = false;
        const auto& choices = groups[index][group].items;
        if (!choices.empty()) chooseTool(choices.front());
    };
    float top = ui.h - 187;
    const float left = 306, width = ui.w - left - 15;
    if (collapsed) {
        const float x = cx - 114, y = ui.h - 72;
        plate(ui, {x, y, 228, 58}, 29);
        icon(ui, Icon::Expand, x + 30, y + 27, teal, .8f);
        ui.text("Show catalog", x + 58, y + 27, 20, teal, Font::Bold);
        if (ui.hit({x, y, 228, 58})) collapsed = false;
    } else {
        // Room targets follow the four compartments in the illustrated cutaway.
        Rect cottage{10, ui.h - 247, 304, 240};
        ui.cottage(cottage);
        ui.block(cottage);
        constexpr int rooms[] = {0, 3, 2, 1};
        for (int i = 0; i < 4; ++i) {
            Rect room{cottage.x + (i % 2 ? 154 : 48.f), cottage.y + (i / 2 ? 130 : 71.f), 101,
                      i / 2 ? 73.f : 55.f};
            const int group = rooms[i];
            const bool chosen = section == 3 && category == group && query.empty();
            if (ui.hover(room) || chosen) {
                auto color = chosen ? honey : white;
                ui.fill(room, rgb(0xffeda1, .18f), 5);
                for (float f : {0.f, 1.f}) {
                    ui.fill({room.x - 2, room.y + room.h * f - 2, room.w + 4, 4}, color, 2);
                    ui.fill({room.x + room.w * f - 2, room.y - 2, 4, room.h + 4}, color, 2);
                }
            }
            explain(room, groups[3][group].name, "Browse this room");
            if (ui.hit(room)) selectGroup(3, group);
        }
        Rect roof{cottage.x + 34, cottage.y + 6, 238, 63};
        explain(roof, "Walls and rooms");
        if (ui.hit(roof)) selectGroup(0, 0);

        const float tabWidth = std::min(100.f, (width - 468) / 5);
        for (int i = 0; i < 5; ++i) {
            Rect tab{left + 22 + tabWidth * i, top - 52, tabWidth - 3, 65};
            bool on = section == i && query.empty();
            ui.fill(tab, on ? honey : rim, 29);
            ui.fill(tab.pad(2.5f), on ? active : ui.hover(tab) ? wash : porcelain, 27);
            icon(ui, std::array{Icon::Home, Icon::Couch, Icon::Plant, Icon::Plan, Icon::Heart}[i], tab.cx(),
                 tab.y + 28, on ? white : teal, 1.24f);
            if (on)
                for (int k = -1; k <= 1; ++k)
                    ui.line({tab.cx() + k * 7, tab.y - 3.f}, {tab.cx() + k * 10, tab.y - 10.f + (k != 0) * 2},
                            4, honey);
            explain(tab, std::array{"Build   F3", "Furnish   F2", "Garden", "By room", "Favorites"}[i]);
            if (ui.hit(tab)) selectGroup(i, 0);
        }
        blossom(ui, left + 16, top - 9, 11);
        const float right = ui.w - 27;
        Rect search{right - 263, top - 47, 197, 42};
        if (ui.pressed && ui.enabled) searching = search.has(ui.mouse);
        if (searching && ui.enabled) {
            if (in.key(GLFW_KEY_ENTER)) searching = false;
            if (in.key(GLFW_KEY_BACKSPACE) && !query.empty()) query.pop_back();
            query += in.letters;
            if (query.size() > 22) query.resize(22);
            firstTile = 0;
        }
        plate(ui, search, 21);
        ui.fill(search.pad(4), searching ? wash : white, 17);
        icon(ui, Icon::Search, search.x + 23, search.cy() - 1, teal, .8f);
        ui.text(query.empty() && !searching ? "Search" : query + (searching ? "|" : ""), search.x + 42,
                search.cy() - 2, 18, muted, Font::Body, 0, 122);
        if (!query.empty() && button({search.x + 159, search.y + 3, 34, 34}, Icon::Close, "Clear search")) {
            query.clear();
            searching = false;
            firstTile = 0;
        }
        ui.hit(search);
        Rect fold{right - 58, top - 47, 56, 42};
        plate(ui, fold, 21);
        if (button(fold.pad(3), Icon::Collapse, "Hide catalog")) {
            collapsed = true;
            searching = false;
        }
        if (query.empty()) {
            const int count = int(groups[section].size());
            Rect group{right - 420, top - 47, 150, 42};
            plate(ui, group, 21);
            if (count > 1) {
                if (button({group.x + 2, group.y + 2, 36, 36}, Icon::Left, "Previous category"))
                    selectGroup(section, (category + count - 1) % count);
                if (button({group.x + 112, group.y + 2, 36, 36}, Icon::Right, "Next category"))
                    selectGroup(section, (category + 1) % count);
            }
            ui.text(groups[section][category].name, group.cx(), group.cy() - 2, 17, teal, Font::Bold, .5f, 93);
        }

        plate(ui, {left, top, width, 171}, 32);
        auto items = groups[section][category].items;
        if (!query.empty() || section == 4) {
            items.clear();
            const std::string filter = lower(query);
            for (int i = 0; i < int(Tool::Count); ++i)
                if (filter.empty() ? favourites[i] : lower(label(Tool(i))).find(filter) != std::string::npos)
                    items.push_back(Tool(i));
        }
        if (items.empty())
            ui.text(query.empty() ? "Tap the heart on an item to save it here." : "No matching items.",
                    left + width / 2, top + 85, 22, muted, Font::Body, .5f);
        const int per = std::clamp(int((width - 66) / 142), 6, 10);
        const int pages = (int(items.size()) + per - 1) / per;
        if (firstTile >= int(items.size())) firstTile = 0;
        firstTile = firstTile / per * per;
        const float inset = pages > 1 ? 46 : 21;
        if (pages > 1) {
            int change = 0;
            if (button({left + 5, top + 64, 40, 44}, Icon::Left, "Previous page")) change = -1;
            if (button({left + width - 45, top + 64, 40, 44}, Icon::Right, "Next page")) change = 1;
            if (ui.hover({left, top, width, 171}) && in.scroll) change = in.scroll > 0 ? -1 : 1;
            firstTile = ((firstTile / per + change + pages) % pages) * per;
            for (int i = 0; i < pages; i++)
                ui.disk(left + width / 2 + (i - (pages - 1) * .5f) * 12, top + 158, 3,
                        firstTile / per == i ? active : rim);
        }
        const float step = std::min(168.f, (width - 2 * inset) / per);
        for (int i = 0; i < per && firstTile + i < int(items.size()); ++i) {
            Tool t = items[firstTile + i];
            Rect tile{left + inset + step * i + 4, top + 17, step - 8, 132};
            const bool on = t == tool && !movingItem && !cloneMode;
            const bool hot = ui.hover(tile);
            const int cost = price(t);
            ui.fill(tile, on ? teal : hot ? active : rim, 20);
            ui.fill(tile.pad(on ? 4.f : 2.f), on ? wash : hot ? rgb(0xe1f6f6) : rgb(0xfcfcff), 17);
            itemPreview(t, {tile.x + 7, tile.y + 7, tile.w - 14, 88});
            std::string unit;
            if (t == Tool::Wall || t == Tool::HalfWall || t == Tool::Fence || t == Tool::Room ||
                t == Tool::Curve || t == Tool::WallPaint)
                unit = " / m";
            if (t == Tool::Floor || t == Tool::FloorPaint || t == Tool::Ground || t == Tool::Pool)
                unit = " / tile";
            ui.text(cost ? "$" + std::to_string(cost) + unit : "Sell", tile.cx(), tile.y + 108, 22,
                    cost > game.funds ? berry : teal, Font::Bold, .5f, tile.w - 12);
            if (on) {
                ui.disk(tile.x + tile.w - 9, tile.y + 9, 15, teal);
                ui.disk(tile.x + tile.w - 9, tile.y + 9, 13, honey);
                icon(ui, Icon::Check, tile.x + tile.w - 9, tile.y + 9, teal, .83f);
            }
            explain(tile, label(t), hintFor(t));
            Rect heart{tile.x + 2, tile.y + 2, 32, 32};
            bool& favorite = favourites[int(t)];
            if (favorite || hot) {
                ui.disk(heart.cx(), heart.cy(), 14, white);
                icon(ui, Icon::Heart, heart.cx(), heart.cy(), favorite ? berry : muted, .78f);
                if (!favorite) ui.disk(heart.cx(), heart.cy(), 9, rgb(0xffffff, .6f));
                explain(heart, favorite ? "Remove from favorites" : "Add to favorites");
                if (ui.hit(heart)) favorite = !favorite;
            }
            if (ui.hit(tile)) {
                searching = false;
                chooseTool(t);
            }
        }
        blossom(ui, ui.w - 37, ui.h - 37, 14);
    }

    // Contextual controls stay available even with the catalog folded away.
    if (bare && !collapsed) {
        for (int i = 0; i < 2; ++i) {
            const auto q = game.starterQuote(i != 0);
            Rect r{22, 166.f + 61 * i, 159, 52};
            plate(ui, r, 26);
            if (ui.hover(r)) ui.fill(r.pad(4), wash, 22);
            icon(ui, i ? Icon::Couch : Icon::Home, r.x + 26, r.cy() - 1);
            ui.text(i ? "Furnished" : "Starter", r.x + 51, r.y + 15, 16, teal, Font::Bold);
            ui.text(cash(q.cost), r.x + 51, r.y + 34, 19, q.valid ? teal : berry, Font::Bold);
            explain(r, i ? "Place a furnished home" : "Place a starter home",
                    q.valid ? "Undo is available." : q.message);
            if (ui.hit(r, q.valid)) {
                if (game.starter(i != 0)) {
                    dirty = true;
                    play("build");
                    chooseTool(Tool::Room);
                    toggleMove();
                }
                say(game.current().message);
            }
        }
    }
    if (!cloneMode && (!movingItem || moveFrom)) {
        const float y = bare && !collapsed ? 291 : 170;
        if (isFurniture(tool)) {
            Rect snap{24, y, 112, 44};
            plate(ui, snap, 22);
            icon(ui, Icon::Grid, snap.x + 23, snap.cy() - 1, active, .65f);
            ui.text(quarterTiles ? "1/4 tile" : "1/2 tile", snap.x + 42, snap.cy() - 1, 18, teal, Font::Bold);
            explain(snap, "Placement grid   F5", "Switch between half and quarter tiles.");
            if (ui.hit(snap)) quarterTiles = !quarterTiles;
        } else if (finish(tool)) {
            plate(ui, {22, y, 190, 55}, 27);
            for (int i = 0; i < 4; ++i) {
                const float x = 50 + 44 * i;
                ui.disk(x, y + 26, 20, rotation == i ? teal : rim);
                ui.disk(x, y + 26, 16, swatch(tool, i));
                if (ui.hit({x - 21, y + 5, 42, 42})) rotation = i;
            }
        }
    }
    if (!tip.empty()) {
        float w = std::max(ui.width(tip, 19, Font::Bold), ui.width(detail, 16)) + 36;
        float h = detail.empty() ? 40 : 62;
        float x = std::clamp(anchor.cx() - w / 2, 9.f, ui.w - w - 9);
        float y = anchor.y > ui.h * .55f ? std::min(anchor.y - 9, top - 62) - h : anchor.y + anchor.h + 9;
        ui.fill({x, y, w, h}, teal, 16);
        ui.text(tip, x + w / 2, y + 19, 19, white, Font::Bold, .5f);
        if (!detail.empty()) ui.text(detail, x + w / 2, y + 42, 16, wash, Font::Body, .5f);
    }
}
} // namespace toon
