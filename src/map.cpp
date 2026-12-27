#include "app.hpp"

#include <algorithm>
#include <cmath>

namespace toon {
namespace {

std::string priceTag(int amount) {
    auto digits = std::to_string(amount);
    for (int pos = int(digits.size()) - 3; pos > 0; pos -= 3)
        digits.insert(pos, ",");
    return "$" + digits;
}

// The map uses a 2:1 isometric ground plane, with screen-space trees and roofs.
struct District {
    UI& ui;
    Point origin;
    int region;
    float time;

    void quad(Point a, Point b, Point c, Point d, Color color) {
        ui.tri(origin + a, origin + b, origin + c, color);
        ui.tri(origin + a, origin + c, origin + d, color);
    }
    void diamond(Point p, float r, Color color) {
        const Point u{r, 0}, v{0, .5f * r};
        quad(p - u, p - v, p + u, p + v, color);
    }
    void tree(Point p, float h, int type) {
        const Color leaves[] = {rgb(0x50a977), rgb(0x8ac65a), rgb(0x39a286), rgb(0x5fbb66),
                                rgb(0xe68b49), rgb(0xffbb49), rgb(0xf389a1), rgb(0xfcb3bd)};
        Color leaf = leaves[type];
        auto base = origin + p;
        ui.fill({base.x - h * .25f, base.y - h * .09f, h * .77f, h * .29f}, rgb(0x1e6355, .22f), h);
        ui.line(base, base - Point{0, h * .5f}, h * .11f, rgb(0x91634e));
        if (type == 2) {
            for (float t : {.67f, .46f}) {
                Point tip = base - Point{0, h * (t + .4f)};
                Point a = base - Point{0, h * (t - .25f)}, r{h * (.17f + .19f * t), 0};
                ui.tri(a - r, tip, a + r, rgb(0x208972));
                ui.tri(a - r, tip, a, rgb(0x4cb27e));
            }
        } else {
            Point top = base - Point{0, h * .61f};
            ui.disk(top.x, top.y, .37f * h, glm::mix(leaf, jade, .22f));
            ui.disk(top.x - h * .065f, top.y - h * .091f, h * .328f, leaf);
            ui.disk(top.x - h * .13f, top.y - h * .192f, h * .115f, rgb(0xfff7bb, .45f));
        }
    }
    void house(Point p, float r, Color roof) {
        const Point u{r, .5f * r}, v{-r, .5f * r}, up{0, -.99f * r};
        diamond(p + Point{4, 3}, r * 1.54f, rgb(0x47754e, .23f));
        const Point front = p + u + v, right = p + u, left = p + v;
        quad(front, left, left + up, front + up, paper);
        quad(front, right, right + up, front + up, rgb(0xffda9f));
        Point tip = p + v + u * .5f + up * 1.7f;
        ui.tri(origin + left + up, origin + front + up, origin + tip, paper);
        auto door = front - u * .2f;
        quad(door, door - .28f * u, door - .28f * u + .67f * up, door + .67f * up, jade);
        for (float k : {.18f, .6f}) {
            Point sill = right + k * v + .31f * up;
            quad(sill, sill + v * .24f, sill + v * .24f + .38f * up, sill + .38f * up, rgb(0x699aa0));
        }
        auto ridge = tip - v * 1.12f;
        quad(left + up - .13f * u, p + up - .13f * u - .12f * v, ridge, tip, roof);
        quad(tip, ridge, right + up + .12f * u - .12f * v, front + up + .12f * u, glm::mix(roof, ink, .22f));
        ui.line(origin + left + up - .13f * u, origin + tip, 2.8f, roof);
        ui.line(origin + front + up + .12f * u, origin + tip, 2.8f, roof);
    }
    void road(float offset, bool mirror) {
        // Parallel avenues meet on diamond corners, leaving the plots clear.
        float start = std::max(0.f, (-70 - offset) * 2);
        float end = std::min(720.f, (544 - 70 - offset) * 2);
        auto at = [&](float x) { return Point{mirror ? 720 - x : x, 70 + offset + .5f * x}; };
        auto strip = [&](float halfWidth, Color c) {
            Point d{0, halfWidth};
            quad(at(start) - d, at(end) - d, at(end) + d, at(start) + d, c);
        };
        strip(14, rgb(0xf8e8c1));
        strip(10, rgb(0xbbbdb3));
        for (float x = start + 6; x < end - 10; x += 23) {
            float y = at(x).y;
            if (std::abs(std::remainder(y - 54, 98.f)) > 17)
                ui.line(origin + at(x), origin + at(x + 10), 1.9f, paper);
        }
    }
    void coast() {
        const Point shore[] = {{0, 539}, {120, 521}, {285, 480}, {450, 428}, {634, 387}, {720, 349}};
        auto layer = [&](float offset, Color c) {
            for (int i = 1; i < 6; ++i) {
                Point a = shore[i - 1], b = shore[i];
                quad(a + Point{0, offset}, b + Point{0, offset}, {b.x, 544}, {a.x, 544}, c);
            }
        };
        layer(-31, rgb(0xffdf9d));
        layer(-10, paper);
        layer(-4, rgb(0x87dfd6));
        layer(11, rgb(0x4ec7cf));
        for (int i = 0; i < 27; ++i) {
            float x = 275.f + (i * 137) % 415;
            float y = 533 - (i * 33) % int(.28f * (x - 240));
            ui.fill({origin.x + x + std::sin(time + i) * 3, origin.y + y, 17, 3}, rgb(0xd9fff4, .65f), 2);
        }
        // Continue the diagonal avenue onto the timber pier.
        const Point first{333, 432.5f}, plank{6, 3}, edge{-14, 7};
        const Point last = first + 13.f * plank;
        quad(first - edge, last - edge, last + edge, first + edge, rgb(0xad7852));
        for (int i = 0; i < 13; ++i) {
            Point p = first + float(i) * plank;
            quad(p - edge, p + edge, p + edge + .81f * plank, p - edge + .81f * plank, rgb(0xffbe79));
            if (i % 4 == 0)
                for (float side : {-1.f, 1.f}) {
                    Point post = origin + p + side * edge;
                    ui.disk(post.x, post.y, 4, rgb(0x955d43));
                }
        }
        for (Point p : {Point{606, 458}, Point{447, 508}}) {
            p += origin + Point{0, std::sin(time * 1.6f + p.x) * 2};
            ui.tri(p + Point{-15, -3}, p + Point{0, -27}, p + Point{0, -3}, paper);
            ui.tri(p + Point{3, -22}, p + Point{14, -3}, p + Point{3, -3}, coral);
            ui.line(p - Point{15, 0}, p + Point{15, 0}, 5, ink);
        }
        Point p{512, 379};
        diamond(p, 33, rgb(0xf9edce));
        quad(p - Point{15, 0}, p - Point{10, 62}, p + Point{10, -62}, p + Point{15, 0}, paper);
        quad(p - Point{14, 17}, p - Point{12, 34}, p + Point{12, -34}, p + Point{14, -17}, coral);
        p += origin;
        ui.fill({p.x - 13, p.y - 75, 26, 18}, ink, 3);
        ui.fill({p.x - 8, p.y - 72, 16, 11}, gold, 3);
        ui.tri(p - Point{17, 75}, p - Point{0, 87}, p + Point{17, -75}, coral);
    }
    void river() {
        // Footbridges reach the orchard across the south bank.
        auto path = [&](float x) { return Point{x, 423 + 24 * std::sin(x * .012f)}; };
        auto band = [&](float w, Color c) {
            Point d{0, w};
            for (int i = 0; i < 36; ++i) {
                Point a = path(i * 20.f), b = path((i + 1) * 20.f);
                quad(a - d, b - d, b + d, a + d, c);
            }
        };
        band(38, rgb(0xffdfaa));
        band(33, rgb(0xa7f3df));
        band(28, rgb(0x55c7cf));
        for (int i = 0; i < 26; ++i) {
            auto p = origin + path(15.f + i * 26) + Point{std::sin(time + i) * 4, i % 2 ? 11 : -9};
            ui.fill({p.x, p.y, 15, 3}, rgb(0xd4fff6), 2);
        }
        for (float x : {125.f, 553.f}) {
            Point base = origin + path(x);
            ui.fill({base.x - 20, base.y - 48, 40, 96}, rgb(0xb27452), 3);
            for (int j = -5; j <= 5; ++j)
                ui.fill({base.x - 17, base.y + j * 8 - 3, 34, 6}, rgb(0xffc68c), 1);
            for (int j : {-1, 1})
                for (int k : {-1, 1})
                    ui.disk(base.x + j * 18, base.y + k * 46, 5, berry);
        }
        for (int i = 0; i < 15; ++i)
            tree({31.f + i * 46, 513.f + i % 2 * 18}, 39, 6 + (i % 2));
    }
    void mountain(float x, float y, float h) {
        Point base = origin + Point{x, y}, peak = base - Point{0, h};
        Point edge{h * .88f, 0};
        ui.tri(base - edge, peak, base + edge, rgb(0x8ebca6));
        ui.tri(base, peak, base + edge, rgb(0x5e968a));
        ui.tri(peak, peak + Point{-h * .29f, h * .33f}, peak + Point{h * .26f, h * .3f}, paper);
    }
    void draw() {
        constexpr Color grass[] = {rgb(0xb8dd86), rgb(0xe0d58b), rgb(0xbde49c)};
        ui.fill({origin.x, origin.y, 720, 544}, grass[region]);
        for (int i = 0; i < 415; ++i) {
            Point p{7.f + (i * 433 % 706), 5.f + (i * 227 % 534)};
            diamond(p, 3 + i % 4, i % 3 ? rgb(0x397c4b, .09f) : rgb(0xfffacc, .52f));
        }
        for (float d : {-196.f, 196.f, 0.f}) {
            road(d, false);
            road(d, true);
        }
        if (region == 1) {
            mountain(67, 87, 73);
            mountain(133, 101, 98);
            mountain(581, 84, 77);
            mountain(657, 81, 64);
        }
        const int wood[] = {1, 4, 6};
        auto grove = [&](float x, float y, int count, float height) {
            for (int j = 0; j < count; ++j)
                tree({x + j * 19, y + (j * 7 % 13)}, height + (j * 9 % 16), j % 3 ? wood[region] + j % 2 : 2);
        };
        grove(24, 106, 6, 37);
        grove(595, 106, 6, 37);
        grove(235, 60, 3, 35);
        grove(449, 60, 3, 35);
        house({161, 60}, 26, coral);
        house({554, 57}, 23, rgb(0x6c9bb2));
        if (region != 1) {
            grove(20, 45, 5, 26);
            grove(612, 46, 5, 26);
        }
        for (float x : {47.f, 674.f}) {
            tree({x, 191}, 51, wood[region]);
            tree({x - 17, 211}, 39, 2);
            tree({x + 9, 280}, 42, wood[region]);
            tree({x - 4, 303}, 31, wood[region] + 1);
        }
        grove(278, 271, 3, 28);
        grove(414, 255, 3, 25);
        grove(30, 382, 5, 43);
        grove(605, 357, 5, 38);
        house({318, 345}, 34, rgb(0xd9785e));
        house({414, 348}, 28, rgb(0x6399ad));
        tree({361, 363}, 46, wood[region]);
        tree({271, 356}, 30, wood[region] + 1);
        if (region == 2)
            river();
        else {
            grove(28, 507, 5, 48);
            house({153, 436}, 29, rgb(0x629c9f));
            house({226, 443}, 21, coral);
            if (region == 0)
                coast();
            else {
                grove(212, 512, 9, 47);
                grove(373, 522, 12, 43);
                house({565, 445}, 33, rgb(0xcb664a));
                grove(609, 473, 5, 52);
                grove(483, 434, 3, 41);
            }
        }
        // Trim the avenues at the top and bottom and round the paper map corners.
        ui.fill({origin.x, origin.y - 14, 720, 14}, paper);
        ui.fill({origin.x, origin.y + 544, 720, 14}, paper);
        for (float x : {-1.f, 1.f})
            for (float y : {-1.f, 1.f}) {
                Point corner = origin + Point{360 + 360 * x, 272 + 272 * y};
                auto arc = [&](float a) {
                    return corner - Point{x * (1 - std::cos(a)), y * (1 - std::sin(a))} * 23.f;
                };
                for (int i = 0; i < 12; ++i)
                    ui.tri(corner, arc(i * .131f), arc((i + 1) * .131f), paper);
            }
    }

    bool marker(Point p, const Lot& lot, bool selected) {
        const float radius = lot.size * 4.6f + 18;
        Point center = origin + p;
        Rect sign{center.x - 85, center.y - 96, 170, 62};
        Point delta = ui.mouse - center;
        const bool onGround = std::abs(delta.x) + 2 * std::abs(delta.y) < radius + 10;
        bool hot = ui.hover(sign) || onGround;
        if (hot) sign.y -= 3;
        Color border = selected ? jade : hot ? coral : white;
        diamond(p + Point{0, 5}, radius, rgb(0x265d42, .28f));
        diamond(p, radius + 3, white);
        diamond(p, radius + 1, selected ? jade : hot ? coral : rgb(0x79b674));
        diamond(p, radius - 4, selected ? gold : rgb(0xe1efad));
        Point u{radius * .47f, radius * .235f}, v{-u.x, u.y};
        for (int i = 1; i <= 4; ++i) {
            float t = i * .4f - 1;
            ui.line(center + t * u - v, center + t * u + v, 1.4f, rgb(0xffffff, .62f));
            ui.line(center + t * v - u, center + t * v + u, 1.4f, rgb(0xffffff, .62f));
        }
        Color bg = selected ? jade : paper;
        ui.disk(center.x, center.y, 11, border);
        ui.disk(center.x, center.y, 6, selected ? white : jade);
        ui.tri({center.x - 15, sign.y + 59}, {center.x + 15, sign.y + 59}, center - Point{0, 10}, bg);
        ui.fill({sign.x, sign.y + 4, sign.w, sign.h}, rgb(0x1b493f, .17f), 19);
        ui.fill(sign, bg, 19);
        ui.text(lot.name, center.x, sign.y + 20, 21, selected ? white : ink, Font::Bold, .5f, 149);
        ui.text(priceTag(lot.price), center.x, sign.y + 44, 19, selected ? gold : jade, Font::Bold, .5f);
        if (selected) {
            Point tick{sign.x + sign.w - 5, sign.y + 3};
            ui.disk(tick.x, tick.y, 14, paper);
            ui.disk(tick.x, tick.y, 11, gold);
            ui.line(tick - Point{6, 0}, tick + Point{-1, 5}, 3, ink);
            ui.line(tick + Point{-2, 5}, tick + Point{6, -4}, 3, ink);
        }
        return ui.hit({sign.x, sign.y, sign.w, center.y - sign.y}) ||
               (onGround && ui.hit({center.x - radius - 10, center.y - radius, 2 * radius + 20, 2 * radius}));
    }
};
} // namespace

void App::chooseLot() {
    const auto& place = worlds[world];
    float cx = ui.w * .5f, cy = ui.h * .5f;
    const Point map{cx - 564, cy - 222};
    ui.panel({cx - 580, cy - 338, 752, 676}, 34);
    if (ui.button({map.x + 10, cy - 307, 135, 49}, "<   Worlds")) back();
    ui.text("03    /    CHOOSE A LOT", map.x + 168, cy - 309, 17, jade, Font::Bold);
    ui.text(place.name, map.x + 168, cy - 268, 44, ink, Font::Title);
    ui.text("3 available", map.x + 707, cy - 268, 19, muted, Font::Body, 1);
    District district{ui, map, world, now};
    district.draw();
    const Point centers[] = {{164, 250}, {360, 152}, {556, 250}};
    for (int i = 0; i < 3; ++i)
        if (district.marker(centers[i], place.lots[i], i == lot)) lot = i;

    const Lot& parcel = place.lots[lot];
    Game preview = game;
    bool canBuy = preview.buy(world, lot);
    Quote starter = canBuy ? preview.starterQuote(true) : Quote{};
    const float x = cx + 216, w = 338;
    ui.panel({cx + 190, cy - 338, 390, 676}, 34);
    ui.image(3, {cx + 202, cy - 326, 366, 162}, 24, world / 3.f + .002f, (world + 1) / 3.f - .002f);
    ui.text(parcel.name, x, cy - 125, 37, ink, Font::Title, 0, w);
    const auto size = std::to_string(parcel.size);
    ui.text(size + " x " + size + " m", x, cy - 82, 21, jade, Font::Bold);
    ui.text("Residential", x + w, cy - 82, 20, muted, Font::Body, 1);
    ui.fill({x, cy - 54, w, 2}, mint);
    auto cost = [&](float y, std::string label, int value) {
        ui.text(label, x, cy + y, 21, muted);
        ui.text(priceTag(value), x + w, cy + y, 22, ink, Font::Bold, 1);
    };
    cost(-22, "Household funds", game.funds);
    cost(15, "Land price", parcel.price);
    cost(52, "Add furnished home", starter.cost);
    ui.fill({x, cy + 83, w, 2}, mint);
    auto action = [&](float y, bool furnished, bool active, int balance, const char* label) {
        Rect button{x, cy + y - 40, w, 80};
        bool hot = active && ui.hover(button);
        Color bg = furnished ? jade : gold;
        ui.fill(button, active ? (hot ? glm::mix(bg, white, .16f) : bg) : cloud, 20);
        ui.text(label, button.cx(), button.cy() - 13, 24, furnished && active ? white : ink, Font::Bold, .5f);
        ui.text(active ? priceTag(balance) + " left" : "Unavailable", button.cx(), button.cy() + 16, 19,
                furnished && active ? mint : ink, Font::Body, .5f);
        if (ui.hit(button, active)) moveIn(furnished);
    };
    action(152, true, starter.valid, preview.funds - starter.cost, "Move in furnished");
    action(256, false, canBuy, preview.funds, "Buy empty lot & build");
}

} // namespace toon
