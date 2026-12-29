#include "app.hpp"
#include <cmath>
#include <cstdio>

namespace toon {
using std::to_string;
void App::focusPoint(Cell point) {
    followResident = {};
    pan = {point.x - game.size() * .5f, point.z - game.size() * .5f};
    zoom = std::max(zoom, 2.1f);
}
void App::actionMenu(const Input& in) {
    if (dialog != Dialog::None || in.dragging || in.secondary || in.scroll || socialTarget || ui.clicked) {
        contextTarget.reset();
        return;
    }
    const auto target = *contextTarget;
    const auto* item = game.house.objectAt(target);
    scene.hover = target;
    const float x = actionCenter.x, y = std::max(153.f, actionCenter.y);
    const bool busy = game.current().willQueue();
    auto option = [&](float dx, float dy, float width, const std::string& title, Style style = Style::Plain,
                      bool active = true) {
        Rect button{x + dx - width * .5f, y + dy - 21, width, 42};
        ui.fill({button.x, button.y + 4, button.w, button.h}, rgb(0x0f383c, .24f), 17);
        return ui.button(button, title, style, active, 18);
    };
    ui.disk(x, y + 4, 39, rgb(0x0f383c, .22f));
    ui.disk(x, y, 39, paper);
    portrait(game.current().person, x, y, 32);
    std::string title = interaction(item ? item->type : Tool::Count).title;
    if (option(0, -74, 222, busy ? "Queue   /   " + title : title, Style::Sunny)) {
        if (game.enqueue(target)) dirty = true;
        say(game.current().message);
    }
    if (item && item->type == Tool::Bed &&
        option(0, -124, 152, interaction(item->type, Offer::Nap).title, Style::Filled)) {
        if (game.enqueue(game.selectedId(), target, Offer::Nap)) dirty = true;
        say(game.current().message);
    }
    if (item && (item->type == Tool::Counter || item->type == Tool::Chair)) {
        auto offer = item->type == Tool::Chair  ? Offer::Dine
                     : game.current().cookingXP ? Offer::Special
                                                : Offer::Cook;
        std::string extra = interaction(item->type, offer).title;
        if (offer != Offer::Dine)
            extra += "   $20";
        else
            extra += "   (" + to_string(game.meal.servings) + ")";
        if (option(0, -124, 222, extra, Style::Filled)) {
            if (game.enqueue(game.selectedId(), target, offer))
                dirty = true;
            else
                game.current().message = offer == Offer::Dine
                                             ? "Place a chair beside a table and cook dinner first."
                                             : "Need $20, a free counter and an empty serving dish.";
            say(game.current().message);
        }
    }
    if (option(-123, 0, 142, "Focus view", Style::Plain)) focusPoint(target);
    if (option(123, 0, 142, item ? "Move item" : "Build here", Style::Plain)) {
        focusPoint(target);
        go(Screen::Build);
        if (item) {
            if (!movingItem) toggleMove();
            moveFrom = item->at;
            tool = item->type;
            rotation = item->rotation;
        } else
            chooseTool(Tool::Room);
    }
    if (busy && !game.current().working()) {
        if (option(-78, 72, 149, "Do this now", Style::Filled)) {
            if (game.interact(target)) dirty = true;
            say(game.current().message);
        }
        option(78, 72, 134, "Cancel", Style::Dark);
    } else
        option(0, 72, 134, "Cancel", Style::Dark);
    if (in.press) contextTarget.reset();
}
void App::liveBar(const Input& in) {
    float x = ui.w / 2 - 563, y = ui.h - 143;
    if (showDecisions) {
        auto& r = game.current();
        float dx = ui.w - 558, dy = 110;
        ui.panel({dx, dy, 410, 226}, 16);
        auto row = [&](int line, std::string text) {
            ui.text(text, dx + 16, dy + 22 + line * 26, 16, ink, Font::Body, 0, 380);
        };
        row(0, r.person.name + "   /   Decisions   F4");
        row(1, r.autonomy() == Autonomy::Off ? "Player control"
               : r.decision.empty()          ? "Waiting for a decision"
                                             : "Choice   " + r.decision);
        row(2, r.alternative.empty() ? "No other ranked action" : "Alternative   " + r.alternative);
        row(3, r.rejected.empty() ? "No blocked actions" : "Unavailable   " + r.rejected);
        row(4, "Hunger " + to_string(int(r.hunger)) + "   Energy " + to_string(int(r.energy)) + "   Social " +
                   to_string(int(r.social)));
        row(5, "Cooking " + to_string(r.cookingXP) + "   Memories " + to_string(r.memories.size()) +
                   (game.now() < r.happyUntil ? "   Happy" : ""));
        if (ui.button({dx + 14, dy + 169, 382, 42},
                      r.cookingGoal ? "Goal   Cook dinner" : "Set goal   Cook dinner",
                      r.cookingGoal ? Style::Filled : Style::Plain)) {
            r.cookingGoal = !r.cookingGoal;
            dirty = true;
        }
        if (ui.hover({dx, dy, 410, 226})) ui.clicked = true;
    }
    ui.panel({x, y, 1126, 126}, 23);
    portrait(game.current().person, x + 49, y + 49, 31);
    const Rect active{x + 15, y + 15, 68, 68};
    if (ui.hit(active)) focusPoint({game.current().x, game.current().z});
    if (in.secondary && ui.hover(active)) trackResident(game.selected());
    ui.text(game.current().person.name, x + 93, y + 32, 24, ink, Font::Bold, 0, 140);
    ui.text(std::array{"Creative", "Social", "Active"}[game.current().person.trait], x + 93, y + 63, 18, jade,
            Font::Body);
    ui.text(
        (game.atDinner(game.selectedId()) ? std::string("Eating and chatting") : game.current().actionName()) +
            (game.current().busy() ? "   " + to_string(int(std::ceil(game.current().actionLeft()))) + "m" : ""),
        x + 22, y + 100, 19, muted, Font::Bold, 0, 202);
    auto meter = [&](float xx, float yy, const char* name, float amount) {
        ui.text(name, xx, yy, 18, ink, Font::Body);
        ui.fill({xx + 78, yy - 5, 122, 11}, rgb(0xdbe6dd), 6);
        ui.fill({xx + 78, yy - 5, 1.22f * amount, 11},
                amount < 30   ? coral
                : amount < 55 ? gold
                              : rgb(0x39ac87),
                6);
        if (ui.hover({xx, yy - 15, 211, 30})) {
            ui.fill({xx + 127, yy - 13, 41, 26}, ink, 8);
            ui.text(to_string(int(amount)), xx + 148, yy, 16, white, Font::Bold, .5f);
        }
    };
    meter(x + 249, y + 28, "Hunger", game.current().hunger);
    meter(x + 249, y + 63, "Energy", game.current().energy);
    meter(x + 249, y + 98, "Bladder", game.current().bladder);
    meter(x + 477, y + 28, "Hygiene", game.current().hygiene);
    meter(x + 477, y + 63, "Fun", game.current().fun);
    meter(x + 477, y + 98, "Social", game.current().social);
    ui.fill({x + 705, y + 15, 2, 96}, mint);
    std::string job = "No career", detail = "Choose a paid shift", stats = "No earnings yet";
    if (game.current().career >= 0) {
        job = std::string(careers[game.current().career].name) + "   /   Lv. " +
              to_string(game.current().level + 1);
        detail = "$" + to_string(game.current().hourlyPay()) + " per hour";
        stats = game.current().level < 2 ? to_string(3 - game.current().shifts % 3) + " shifts to promotion"
                                         : "Top level";
        if (game.current().working())
            detail = to_string(int(std::ceil(game.current().workLeft))) + " min left";
        else if (game.workedToday())
            detail = "Next shift tomorrow";
    }
    ui.text(job, x + 729, y + 28, 21, ink, Font::Bold, 0, 184);
    ui.text(detail, x + 729, y + 62, 18, muted, Font::Body, 0, 184);
    ui.text(stats, x + 729, y + 96, 17, jade, Font::Body, 0, 184);
    if (ui.button({x + 923, y + 16, 183, 42}, "Careers", Style::Plain, !game.current().working()))
        dialog = Dialog::Jobs;
    if (ui.button({x + 923, y + 68, 183, 42}, game.current().career < 0 ? "Find a job" : "Start shift",
                  Style::Sunny, !game.current().working() && !game.workedToday())) {
        if (game.current().career < 0)
            dialog = Dialog::Jobs;
        else {
            if (game.work()) {
                dirty = true;
                if (!game.speed) game.speed = 1;
            }
            say(game.current().message);
        }
    }
    ui.panel({ui.w / 2 - 223, 16, 446, 66}, 21);
    ui.text("Day " + to_string(game.day), ui.w / 2 - 202, 48, 20, muted, Font::Bold, 0, 90);
    char clock[24];
    int hour = int(game.minute) / 60;
    std::snprintf(clock, sizeof(clock), "%d:%02d %s", hour % 12 ? hour % 12 : 12, int(game.minute) % 60,
                  hour >= 12 ? "PM" : "AM");
    ui.text(clock, ui.w / 2 - 103, 48, 22, ink, Font::Bold, 0, 107);
    for (int i = 0; i < 4; ++i) {
        constexpr const char* speeds[] = {"II", ">", ">>", ">>>"};
        if (ui.button({ui.w / 2 + 12 + i * 51, 28, 46, 42}, speeds[i],
                      game.speed == i ? Style::Filled : Style::Plain, true, 19))
            game.speed = i;
    }
    constexpr const char* modes[] = {"AI   /   Off", "AI   /   Basic", "AI   /   Intelligent"};
    if (ui.button({20, 143, 188, 39}, modes[int(game.current().autonomy())],
                  game.current().autonomy() == Autonomy::Off ? Style::Glass : Style::Filled, true, 17)) {
        if (game.current().autonomy() == Autonomy::Intelligent) {
            game.current().setAutonomy(Autonomy::Basic);
            say(game.current().person.name + " will use furniture to take care of needs.");
        } else if (game.current().autonomy() == Autonomy::Basic) {
            game.current().setAutonomy(Autonomy::Off);
            say("You control all of " + game.current().person.name + "'s activities.");
        } else {
            game.current().setAutonomy(Autonomy::Intelligent);
            say(game.current().person.name + " will explore, socialize and take care of needs.");
        }
        dirty = true;
    }
    if (game.count() > 1) {
        ui.panel({x, y - 81, game.controllable() * 87.f + 12, 71}, 19);
        for (int i = 0; i < game.controllable(); ++i) {
            Rect chip{x + 6 + 87 * i, y - 76, 85, 61};
            auto& resident = game.member(i);
            if (game.selected() == i || ui.hover(chip)) ui.fill(chip, game.selected() == i ? gold : mint, 13);
            portrait(resident.person, chip.cx(), chip.y + 21, 17);
            ui.text(resident.person.name, chip.cx(), chip.y + 48, 16, ink, Font::Bold, .5f, 75);
            if (ui.hit(chip)) selectResident(i);
            if (in.secondary && ui.hover(chip)) trackResident(i);
        }
        if (ui.button({x + game.controllable() * 87 + 21, y - 69, 134, 47}, "Socialize", Style::Glass)) {
            socialTarget = socialTarget ? ResidentId{} : game.member((game.selected() + 1) % game.count()).id;
        }
    }
    if (game.indexOf(socialTarget) >= 0) {
        float px = ui.w / 2 - 166, py = y - 217;
        auto& friendResident = game.member(socialTarget);
        ui.panel({px, py, 332, 126}, 20);
        portrait(friendResident.person, px + 38, py + 34, 23);
        ui.text(friendResident.person.name, px + 73, py + 23, 20, ink, Font::Bold, 0, 174);
        ui.text("Friendship    " + to_string(game.friendship(game.indexOf(socialTarget))) + " / 100", px + 73,
                py + 47, 17, muted);
        if (ui.button({px + 276, py + 12, 42, 35}, "x")) socialTarget = {};
        if (socialTarget && game.count() > 2 && ui.button({px + 225, py + 12, 43, 35}, ">")) {
            do {
                socialTarget = game.member((game.indexOf(socialTarget) + 1) % game.count()).id;
            } while (socialTarget == game.selectedId());
        }
        for (int j = 0; j < 2; ++j)
            if (socialTarget && ui.button({px + 14 + j * 156, py + 70, 148, 41}, j ? "Tell a joke" : "Chat",
                                          Style::Filled, !friendResident.working())) {
                if (game.enqueueSocial(game.indexOf(socialTarget), j == 1)) {
                    dirty = true;
                    socialTarget = {};
                }
                say(game.current().message);
            }
    }
    if (game.current().busy() || game.current().working() || game.current().moving() ||
        game.current().queued()) {
        float top = 194;
        ui.panel({20, top, 188, 84 + game.current().queued() * 33.f}, 17);
        ui.text(game.current().automaticAction() ? "AI ACTION" : "ACTIONS", 35, top + 20, 15, muted,
                Font::Bold);
        ui.text(game.current().actionName(), 35, top + 53, 17, jade, Font::Bold, 0, 120);
        if (!game.current().working() && ui.button({165, top + 38, 30, 30}, "x", Style::Plain, true, 16)) {
            dirty |= game.cancelCurrent();
            say(game.current().message);
        }
        for (int i = 0; i < game.current().queued(); ++i) {
            float yy = top + 85 + i * 33;
            ui.text(game.queueLabel(i), 35, yy, 17, ink, Font::Body, 0, 122);
            if (ui.button({165, yy - 15, 30, 30}, "x", Style::Plain, true, 16)) {
                dirty |= game.cancelQueued(i);
                say(game.current().message);
                break;
            }
        }
    }
}
} // namespace toon
