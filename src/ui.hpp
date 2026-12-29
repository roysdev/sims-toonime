#pragma once

#include "renderer.hpp"
#include "game.hpp"
#include <stb_truetype.h>
#include <array>
#include <string_view>
#include <vector>

namespace toon {
using Point = glm::vec2;
using Color = glm::vec4;

inline constexpr Color rgb(int hex, float opacity = 1) {
    return {((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f, opacity};
}
inline constexpr auto paper = rgb(0xfffcf1), ink = rgb(0x183e40), muted = rgb(0x526f6a), mint = rgb(0xd8f1e1),
                      jade = rgb(0x12695e), gold = rgb(0xffcd58), berry = rgb(0xb8453d), coral = rgb(0xff8061),
                      white = rgb(0xffffff), cloud = rgb(0xedf4eb);

struct Rect {
    float x, y, w, h;
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
    bool has(Point p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
    Rect pad(float v) const { return {x + v, y + v, w - 2 * v, h - 2 * v}; }
};
enum class Font { Body, Bold, Title };
enum class Style { Plain, Filled, Sunny, Dark, Danger, Glass };

struct UI {
    UI() { aspects.fill(1.f); } // Generated portraits use square textures.
    float w{}, h{}, scale{};
    Point mouse{};
    bool pressed = false, blocked = false, enabled = true, pointing = false, clicked = false;
    std::vector<Vertex> vertices;
    void init(Renderer&, const std::filesystem::path& images);
    void frame(int width, int height, Point pointer, bool press);
    void fill(Rect r, Color c, float radius = 0);
    void panel(Rect r, float radius = 24, Color color = paper);
    void line(Point a, Point b, float thickness, Color color);
    void disk(float x, float y, float radius, Color color);
    void tri(Point a, Point b, Point c, Color color);
    void flower(float x, float y, float radius, Color petals = white, Color middle = gold);
    void icon(Tool tool, float x, float y, Color color);
    void image(int slot, Rect r, float radius = 0, float start = 0, float end = 1);
    void cottage(Rect r);
    float width(std::string_view value, float size, Font face = Font::Body) const;
    void text(std::string_view value, float x, float centerY, float size, Color color = ink,
              Font face = Font::Body, float align = 0, float maxWidth = 10000);
    bool hit(Rect r, bool active = true);
    bool hover(Rect r) const { return enabled && r.has(mouse); }
    bool button(Rect r, std::string_view label, Style style = Style::Plain, bool active = true,
                float size = 19);
    void block(Rect r) { blocked |= r.has(mouse); }

  private:
    struct Typeface {
        std::array<stbtt_packedchar, 95> glyphs;
        float baseline;
    };
    std::array<Typeface, 3> faces;
    std::array<float, Renderer::textureSlots> aspects{};
    Point galleryUV{}, cottageUV{};
    void surface(Rect r, float radius, Color color, int texture = 0, Point uv = {}, Point uvEnd = {1, 1});
};
} // namespace toon
