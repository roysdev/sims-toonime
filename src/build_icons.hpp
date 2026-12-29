#pragma once
#include "ui.hpp"
#include <cmath>
#include <numbers>

namespace toon::build {
inline constexpr Color porcelain = rgb(0xf6f9ff), rim = rgb(0xc5d3e5), teal = rgb(0x00545c),
                       active = rgb(0x007678), wash = rgb(0xc7ffeb), honey = rgb(0xffc529);

inline void plate(UI& ui, Rect r, float radius) {
    ui.block(r);
    ui.fill({r.x, r.y + 5, r.w, r.h}, rgb(0x15304a, .22f), radius);
    ui.fill(r, rgb(0x819db0), radius);
    ui.fill(r.pad(1.5f), rim, radius - 1);
    ui.fill({r.x + 2, r.y + 1, r.w - 4, r.h - 5}, white, radius - 1);
    ui.fill(r.pad(5), porcelain, radius - 4);
}

inline void blossom(UI& ui, float x, float y, float size) {
    for (float sign : {-1.f, 1.f}) {
        for (float dx : {1.0f, 1.55f}) {
            Point a{x + sign * size * .65f, y + size * .35f};
            Point b{x + sign * size * dx, y + size * (dx == 1.f ? -.66f : .56f)};
            ui.line(a, b, size * .71f, teal);
            ui.line(a, b, size * .5f, rgb(0x7ab657));
            ui.disk(b.x, b.y, size * .28f, rgb(0x7ab657));
        }
    }
    ui.flower(x, y, size + 1, rgb(0xddac62), honey);
    ui.flower(x, y, size, white, honey);
}

enum class Icon {
    Undo,
    Redo,
    Hand,
    Copy,
    Hammer,
    Rotate,
    Grid,
    Sun,
    Moon,
    Gear,
    Play,
    Compass,
    Plus,
    Minus,
    Orbit,
    Tilt,
    Plan,
    Walls,
    Home,
    Couch,
    Plant,
    Heart,
    Search,
    Collapse,
    Expand,
    Left,
    Right,
    Check,
    Close
};

// Draw on a 32-unit canvas so small toolbar glyphs and large catalog tabs share their silhouettes.
inline void icon(UI& ui, Icon id, float x, float y, Color c = teal, float s = 1) {
    auto pt = [&](float a, float b) { return Point{x + a * s, y + b * s}; };
    auto dot = [&](float a, float b, float r, Color color) { ui.disk(x + a * s, y + b * s, r * s, color); };
    auto line = [&](float a, float b, float d, float e, float w = 3.6f) {
        ui.line(pt(a, b), pt(d, e), s * w, c);
        dot(a, b, w / 2, c);
        dot(d, e, w / 2, c);
    };
    auto box = [&](float a, float b, float w, float h, float r, Color color) {
        ui.fill({x + a * s, y + b * s, w * s, h * s}, color, r * s);
    };
    auto arc = [&](float start, float end, float w, float h, float thick) {
        Point last{};
        for (int i = 0; i <= 18; ++i) {
            const float a = std::lerp(start, end, i / 18.f);
            auto p = pt(w * std::cos(a), h * std::sin(a));
            if (i) ui.line(last, p, s * thick, c);
            last = p;
        }
    };
    const float pi = std::numbers::pi_v<float>;
    switch (id) {
    case Icon::Undo:
    case Icon::Redo: {
        const float k = id == Icon::Undo ? 1.f : -1.f;
        line(3 * k, -6, -12 * k, -6, 4);
        line(-6 * k, -11, -12 * k, -6, 4);
        line(-6 * k, -1, -12 * k, -6, 4);
        Point prev = pt(3 * k, -6);
        for (int i = 1; i <= 14; ++i) {
            float a = pi * (i / 14.f - .5f);
            Point p = pt(k * (3 + 8 * std::cos(a)), 2 + 8 * std::sin(a));
            ui.line(prev, p, 4 * s, c);
            prev = p;
        }
        line(3 * k, 10, -2 * k, 10, 4);
        break;
    }
    case Icon::Hand:
        for (int i = 0; i < 4; i++)
            line(-7 + i * 5.f, 3, -8 + i * 6.f, -13 + std::abs(i - 1) * 2.f, 4);
        line(-7, 8, -14, 0, 4);
        box(-9, -3, 19, 17, 7, c);
        break;
    case Icon::Copy:
        for (float i : {-4.f, 4.f}) {
            box(i - 9, i - 9, 18, 18, 5, c);
            box(i - 6, i - 6, 12, 12, 2, c == white ? active : porcelain);
        }
        break;
    case Icon::Hammer:
        line(-11, 11, 4, -4, 5);
        line(-1, -10, 9, 0, 7);
        line(-5, -9, 0, -11, 3);
        line(7, 2, 11, -2, 4);
        break;
    case Icon::Rotate:
        arc(-pi + .18f, -.3f, 12, 11, 3.8f);
        arc(.18f, pi - .3f, 12, 11, 3.8f);
        for (float k : {-1.f, 1.f}) {
            line(6 * k, -4 * k, 12 * k, -2 * k);
            line(12 * k, -2 * k, 13 * k, -9 * k);
        }
        break;
    case Icon::Grid:
        for (float i : {-11.f, 0.f, 11.f}) {
            line(-11, i, 11, i, 3.1f);
            line(i, -11, i, 11, 3.1f);
        }
        break;
    case Icon::Sun:
    case Icon::Gear:
        for (int i = 0; i < 8; i++) {
            float a = i * pi / 4, r = id == Icon::Sun ? 11 : 9;
            line(r * std::cos(a), r * std::sin(a), 14 * std::cos(a), 14 * std::sin(a),
                 id == Icon::Sun ? 2.8f : 5.f);
        }
        dot(0, 0, id == Icon::Sun ? 9 : 12, c);
        dot(0, 0, id == Icon::Sun ? 6.8f : 5, id == Icon::Sun ? honey : porcelain);
        break;
    case Icon::Moon:
        dot(-1, 0, 12, c);
        dot(4, -5, 10, porcelain);
        dot(8, -7, 2, honey);
        break;
    case Icon::Play:
        ui.tri(pt(-8, -11), pt(10, 0), pt(-8, 11), c);
        break;
    case Icon::Compass:
        ui.tri(pt(0, -11), pt(-7, 5), pt(7, 5), c);
        ui.tri(pt(0, 15), pt(-7, 5), pt(7, 5), c);
        ui.tri(pt(0, -5), pt(-3, 3), pt(3, 3), honey);
        ui.tri(pt(0, 11), pt(-3, 6), pt(3, 6), white);
        break;
    case Icon::Plus:
    case Icon::Minus:
        line(-9, 0, 9, 0, 4.6f);
        if (id == Icon::Plus) line(0, -9, 0, 9, 4.6f);
        break;
    case Icon::Orbit:
        arc(-pi * .92f, -.48f, 14, 7, 3);
        arc(.08f, pi - .48f, 14, 7, 3);
        for (float k : {-1.f, 1.f}) {
            line(10 * k, -10 * k, 14 * k, -3 * k, 3);
            line(7 * k, -2 * k, 14 * k, -3 * k, 3);
        }
        break;
    case Icon::Tilt:
        line(-13, 9, 13, 9, 3);
        line(-13, 9, 8, -10, 3);
        line(0, -10, 8, -10, 3);
        line(8, -2, 8, -10, 3);
        break;
    case Icon::Plan:
        for (float i : {-12.f, 12.f}) {
            line(-12, i, 12, i, 2.6f);
            line(i, -12, i, 12, 2.6f);
        }
        line(1, -12, 1, -4, 2.5f);
        line(1, 3, 1, 11, 2.5f);
        line(-11, 2, -5, 2, 2.5f);
        line(1, -3, 6, -3, 2.5f);
        break;
    case Icon::Walls:
        ui.tri(pt(-13, -7), pt(0, -13), pt(-13, 12), c);
        ui.tri(pt(-13, 12), pt(0, -13), pt(0, 6), c);
        line(1, -11, 12, -6, 3);
        line(1, 5, 12, 10, 3);
        line(12, -6, 12, 10, 3);
        break;
    case Icon::Home:
        box(-10, -3, 20, 16, 2, c);
        box(-8, -4, 16, 15, 1, rgb(0xffdfae));
        box(-3, 3, 6, 9, 1, c);
        ui.tri(pt(-10, -3), pt(0, -12), pt(10, -3), rgb(0xffdfae));
        for (float k : {-1.f, 1.f}) {
            line(-13 * k, -2, 0, -13, 5);
            ui.line(pt(-13 * k, -2), pt(0, -13), 2.4f * s, coral);
        }
        break;
    case Icon::Couch:
        box(-11, -11, 22, 16, 6, c);
        box(-14, 0, 28, 10, 4, c);
        for (float k : {-1.f, 1.f}) {
            dot(k * 12, -1, 4, c);
            line(10 * k, 8, 10 * k, 12, 3);
        }
        box(-8, -1, 16, 6, 2, c == white ? active : rgb(0xff9a83));
        break;
    case Icon::Plant:
        line(0, 1, 0, -6, 2.5f);
        for (float k : {-1.f, 1.f}) {
            line(k * 4, -5, k * 10, -11, 8);
            ui.line(pt(k * 3, -4), pt(k * 11, -12), 4 * s, rgb(0x78ba57));
        }
        box(-8, 1, 16, 12, 3, c);
        box(-6, 3, 12, 8, 2, rgb(0xf69649));
        box(-10, -1, 20, 5, 2, c);
        box(-8, 0, 16, 2, 1, honey);
        break;
    case Icon::Heart:
        for (int i = 0; i < 2; i++) {
            auto color = i ? rgb(0xff786d) : c;
            dot(-6, -4, 8 - i * 1.9f, color);
            dot(6, -4, 8 - i * 1.9f, color);
            ui.tri(pt(-13 + i * 2.3f, -1), pt(13 - i * 2.3f, -1), pt(0, 13 - i * 2.8f), color);
        }
        dot(-8, -6, 1.8f, white);
        break;
    case Icon::Search:
        dot(-3, -3, 10, c);
        dot(-3, -3, 6.5f, porcelain);
        line(4, 4, 12, 12, 4);
        break;
    case Icon::Expand:
    case Icon::Collapse:
    case Icon::Left:
    case Icon::Right: {
        const bool horizontal = id == Icon::Left || id == Icon::Right;
        float k = id == Icon::Expand || id == Icon::Left ? -1.f : 1.f;
        if (horizontal) {
            line(-4 * k, -8, 4 * k, 0);
            line(-4 * k, 8, 4 * k, 0);
        } else
            for (float j : {-5.f, 5.f}) {
                line(-8, j - 3 * k, 0, j + 3 * k);
                line(8, j - 3 * k, 0, j + 3 * k);
            }
        break;
    }
    case Icon::Check:
        line(-8, 0, -2, 6, 4);
        line(-2, 6, 9, -6, 4);
        break;
    case Icon::Close:
        line(-7, -7, 7, 7);
        line(-7, 7, 7, -7);
        break;
    }
}
} // namespace toon::build
