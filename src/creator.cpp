#include "app.hpp"
#include "measurements.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>

namespace toon {
void App::portrait(const Character& person, float x, float y, float r) {
    for (int i = 0; i < game.count(); ++i)
        if (&game.member(i).person == &person) {
            portraits.draw(renderer, ui, models, game, i, x, y, r);
            return;
        }
}
void App::selectResident(int index) {
    contextTarget.reset();
    game.select(index);
    socialTarget = {};
    typing = false;
    until = 0;
}
void App::trackResident(int index) {
    selectResident(index);
    followResident = game.selectedId();
    zoom = std::max(zoom, 2.1f);
}
void App::creator(const Input& in) {
    const float mid = ui.w * .5f, cy = ui.h * .5f, x = mid - 563, y = cy - 368, cx = mid + 237;
    auto& p = game.current().person;
    ui.panel({x, y, 471, 735}, 30);
    ui.text("01   /   CREATE A HOUSEHOLD", x + 31, y + 41, 18, jade, Font::Bold);
    ui.text("Meet your resident", x + 29, y + 89, 42, ink, Font::Title, 0, 408);
    Rect name{x + 31, y + 133, 409, 53};
    if (in.press) {
        selectName = !typing && name.has(ui.mouse);
        typing = name.has(ui.mouse);
    }
    ui.hit(name);
    if (typing) {
        if (selectName && (!in.letters.empty() || in.key(GLFW_KEY_BACKSPACE))) {
            p.name.clear();
            selectName = false;
        }
        if (in.key(GLFW_KEY_BACKSPACE) && !p.name.empty()) p.name.pop_back();
        for (char c : in.letters)
            if (p.name.size() < 21) p.name += c;
        if (in.key(GLFW_KEY_ENTER)) typing = false;
    }
    ui.fill(name.pad(-2), typing ? jade : mint, 15);
    ui.fill(name, cloud, 13);
    ui.text("Name", name.x + 15, name.cy(), 18, muted);
    if (typing && selectName)
        ui.fill({name.x + 80, name.y + 9, std::min(315.f, ui.width(p.name, 24) + 8), 34}, rgb(0xbce6d7), 5);
    ui.text(p.name + (typing && std::fmod(now, 1.f) < .55f ? "|" : ""), name.x + 84, name.cy(), 24, ink,
            Font::Bold, 0, 311);
    for (int i = 0; i < 2; ++i) {
        if (ui.button({x + 31 + i * 209, y + 202, 200, 44}, i ? "Male" : "Female",
                      p.female == (i == 0) ? Style::Filled : Style::Plain)) {
            p.female = !i;
            if (p.name == "Elio" || p.name == "Flor") {
                if (p.skin == (i ? 0 : 2) && p.hair == (i ? 0 : 1) && p.outfit == (i ? 2 : 0)) {
                    p.skin = i ? 2 : 0;
                    p.hair = i ? 1 : 0;
                    p.outfit = i ? 0 : 2;
                }
                p.name = i ? "Elio" : "Flor";
            }
        }
    }
    const char* tabs[] = {"Look", "Wardrobe", "Personality"};
    for (int i = 0; i < 3; ++i)
        if (ui.button({x + 31 + i * 138, y + 272, 132, 41}, tabs[i],
                      i == creatorTab ? Style::Dark : Style::Plain, true, 18))
            creatorTab = i;
    auto step = [&](const char* label, int& value, std::initializer_list<const char*> values, float top) {
        ui.text(label, x + 32, y + top, 20, ink, Font::Bold);
        if (ui.button({x + 180, y + top - 19, 39, 38}, "<", Style::Plain))
            value = (value + int(values.size()) - 1) % int(values.size());
        ui.text(*(values.begin() + value), x + 310, y + top, 20, jade, Font::Bold, .5f, 164);
        if (ui.button({x + 400, y + top - 19, 39, 38}, ">", Style::Plain))
            value = (value + 1) % int(values.size());
    };
    auto palette = [&](const char* title, float top, int& index, auto color) {
        ui.text(title, x + 31, y + top, 20, ink, Font::Bold);
        for (int i = 0; i < 6; ++i) {
            float xx = x + 181 + 47 * i, yy = y + top;
            Rect swatch{xx - 20, yy - 20, 40, 40};
            if (i == index || ui.hover(swatch)) ui.disk(xx, yy, 21, i == index ? ink : jade);
            ui.disk(xx, yy, 18, paper);
            ui.disk(xx, yy, 16, Color(color(i), 1));
            if (ui.hit(swatch)) index = i;
        }
    };
    if (creatorTab == 2) {
        const char* traits[] = {"Creative", "Social", "Active"};
        const char* description[] = {"Enjoys drawing and creative projects.", "Feels at home among friends.",
                                     "Loves an energetic daily routine."};
        ui.text("Choose a trait", x + 31, y + 357, 24, ink, Font::Bold);
        for (int i = 0; i < 3; ++i) {
            Rect line{x + 31, y + 390 + i * 68, 409, 59};
            ui.fill(line, p.trait == i ? mint : cloud, 13);
            ui.text(traits[i], line.x + 16, line.y + 17, 20, jade, Font::Bold);
            ui.text(description[i], line.x + 16, line.y + 41, 18, ink);
            if (ui.hit(line)) p.trait = i;
        }
    } else if (creatorTab == 0) {
        char height[32]{};
        std::snprintf(height, sizeof(height), "Height   %.2f m", metric::residentHeight(p.female));
        ui.text(height, x + 31, y + 618, 18, muted);
        step("Frame", p.build, {"Regular", "Slim", "Broad"}, 359);
        step("Face", p.face, {"Oval", "Angular", "Round"}, 412);
        palette("Skin tone", 466, p.skin, skinColor);
        if (models.available(p.female))
            step("Hairstyle", p.hairStyle, {p.female ? "Bob" : "Side part", "Swept", "Fuller", "Lifted"}, 521);
        else
            step("Hairstyle", p.hairStyle,
                 {p.female ? "Bob" : "Side part", p.female ? "Ponytail" : "Waves", "Long", "Bun"}, 521);
        palette("Hair color", 577, p.hair, hairColor);
    } else {
        step("Outfit", p.outfitStyle, {"Classic", "Dark", "Sport"}, 370);
        palette("Fabric", 435, p.outfit, outfitColor);
        ui.text("Coordinated looks", x + 31, y + 500, 21, ink, Font::Bold);
        for (int i = 0; i < 3; ++i) {
            if (ui.button({x + 31 + i * 138, y + 529, 132, 43}, std::array{"Beach", "City", "Trail"}[i])) {
                p.outfitStyle = i;
                p.outfit = std::array{2, 3, 4}[i];
                p.hairStyle = i;
            }
        }
        if (models.available(p.female))
            ui.text(p.female ? "UE5  /  Quinn A-pose" : "UE5  /  Manny A-pose", x + 31, y + 594, 18, muted);
    }
    bool names = true;
    for (int i = 0; i < game.count(); ++i)
        names &= game.member(i).person.name.find_first_not_of(' ') != std::string::npos;
    if (!names) ui.text("Give each resident a name.", x + 440, y + 618, 18, berry, Font::Body, 1);
    if (ui.button({x + 31, y + 653, 111, 53}, "Back")) back();
    if (ui.button({x + 152, y + 653, 288, 53}, "Choose a world   >", Style::Sunny, names, 21))
        go(Screen::World);
    ui.text("HOUSEHOLD FUNDS", cx, y + 16, 17, jade, Font::Bold, .5f);
    ui.text("$20,000", cx, y + 53, 37, ink, Font::Bold, .5f);
    if (ui.button({cx - 240, cy - 36, 52, 52}, "<", Style::Glass, true, 26)) previewYaw -= .7854f;
    if (ui.button({cx + 188, cy - 36, 52, 52}, ">", Style::Glass, true, 26)) previewYaw += .7854f;
    if (ui.button({cx + 191, y + 34, 96, 39}, creatorZoom > 1 ? "Full view" : "Face", Style::Glass))
        creatorZoom = creatorZoom > 1 ? 1.f : 4.3f;
    if (in.dragging) previewYaw += in.delta.x * .012f / ui.scale;
    if (!typing && in.key(GLFW_KEY_LEFT)) previewYaw -= .7854f;
    if (!typing && in.key(GLFW_KEY_RIGHT)) previewYaw += .7854f;
    if (!ui.blocked) creatorZoom = std::clamp(creatorZoom * std::exp(in.scroll * .12f), 1.f, 4.6f);
    ui.panel({cx - 298, y + 619, 596, 115}, 25);
    int remove = -1;
    for (int i = 0; i < game.count(); ++i) {
        float xx = cx - 232 + i * 101, yy = y + 668;
        Rect chip{xx - 45, yy - 38, 90, 92};
        if (i == game.selected() || ui.hover(chip)) ui.fill(chip, i == game.selected() ? mint : cloud, 15);
        portrait(game.member(i).person, xx, yy - 4, 24);
        ui.text(game.member(i).person.name, xx, yy + 34, 17, ink, Font::Bold, .5f, 75);
        if (ui.hit(chip)) selectResident(i);
    }
    if (ui.button({cx + 137, y + 634, 145, 40}, "+   Add adult", Style::Filled, game.count() < 4, 18)) {
        Character next;
        next.female = game.count() % 2 == 0;
        next.name = std::array{"Flor", "Elio", "June", "Ren"}[game.count()];
        next.skin = (game.count() * 2) % 5;
        next.outfit = std::array{2, 0, 3, 5}[game.count()];
        next.trait = game.count() % 3;
        next.outfitStyle = game.count() % 3;
        next.hairStyle = game.count() == 1 ? 0 : game.count() % 4;
        next.hair = game.count() % 4;
        game.addResident(next);
        creatorTab = 0;
        creatorZoom = 1;
    }
    if (ui.button({cx + 137, y + 682, 145, 37}, "Remove", Style::Plain, game.count() > 1, 17))
        remove = game.selected();
    if (remove >= 0) game.removeResident(remove);
    scene.creator = true;
    scene.creatorYaw = previewYaw;
    float span = 3.35f * ui.h / 800 / creatorZoom;
    auto proj = glm::ortho(-span * ui.w / ui.h / 2, span * ui.w / ui.h / 2, -span / 2, span / 2, .1f, 40.f);
    proj[1][1] *= -1;
    proj[3][0] = 2 * (cx - mid) / ui.w;
    proj[3][1] = -45 / ui.h;
    float center = .89f + std::min(1.f, (creatorZoom - 1) / 3.3f) * (p.female ? .64f : .76f);
    matrix = proj * glm::lookAt(glm::vec3(0, center, 8), glm::vec3(0, center, 0), glm::vec3(0, 1, 0));
}
} // namespace toon
