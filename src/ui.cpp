#include "ui.hpp"

#include <stb_image.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <glm/geometric.hpp>

namespace toon {
namespace fs = std::filesystem;
namespace {
constexpr float atlasSize = 2048, fontSize = 64;
constexpr float pi = 3.14159265f;
Point radial(float angle) {
    return {std::cos(angle), std::sin(angle)};
}

fs::path fontFile(int index) {
#ifdef _WIN32
    const char* names[] = {"seguisb.ttf", "seguibl.ttf", "georgiaz.ttf"};
    auto root = std::getenv("WINDIR");
    fs::path fonts = fs::path(root ? root : "C:/Windows") / "Fonts";
    if (fs::exists(fonts / names[index])) return fonts / names[index];
    return fonts / (index ? "arialbd.ttf" : "arial.ttf");
#else
    const char* names[] = {"DejaVuSans.ttf", "DejaVuSans-Bold.ttf", "DejaVuSerif-Bold.ttf"};
    return fs::path("/usr/share/fonts/truetype/dejavu") / names[index];
#endif
}
} // namespace

void UI::init(Renderer& renderer, const fs::path& images) {
    constexpr int side = int(atlasSize);
    std::vector<unsigned char> mask(side * side);
    stbtt_pack_context ctx{};
    if (!stbtt_PackBegin(&ctx, mask.data(), side, side, 0, 3, nullptr))
        throw std::runtime_error("Cannot allocate text atlas");
    for (int i = 0; i < 3; ++i) {
        auto path = fontFile(i);
        std::ifstream stream(path, std::ios::binary);
        std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(stream)), {});
        stbtt_fontinfo info{};
        if (bytes.empty() || !stbtt_InitFont(&info, bytes.data(), 0) ||
            !stbtt_PackFontRange(&ctx, bytes.data(), 0, fontSize, 32, 95, faces[i].glyphs.data())) {
            stbtt_PackEnd(&ctx);
            throw std::runtime_error("Cannot load font " + path.string());
        }
        int a, d;
        stbtt_GetFontVMetrics(&info, &a, &d, nullptr);
        faces[i].baseline = (a + d) * .5f * stbtt_ScaleForPixelHeight(&info, fontSize);
    }
    stbtt_PackEnd(&ctx);
    std::vector<unsigned char> pixels(mask.size() * 4, 255);
    for (size_t i = 0; i < mask.size(); ++i)
        pixels[i * 4 + 3] = mask[i];
    renderer.upload(1, side, side, pixels.data());
    int slot = 2;
    for (const char* file :
         {"moving-day.png", "neighborhoods.png", "first-home.png", "residents.png", "home-materials.png"}) {
        if (slot == 5) slot = 7;
        if (slot == 8) slot = 12;
        int x, y;
        auto path = images / file;
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> img(
            stbi_load(path.string().c_str(), &x, &y, nullptr, 4), stbi_image_free);
        if (!img) throw std::runtime_error("Cannot open " + path.string());
        aspects[slot] = float(x) / y;
        if (slot == 7) {
            // Pack the two UI-only illustrations together to stay within the original
            // sixteen fragment samplers, including the three scene attachments.
            const auto cottage = images / "build-cottage.png";
            int w, h;
            std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> art(
                stbi_load(cottage.string().c_str(), &w, &h, nullptr, 4), stbi_image_free);
            if (!art) throw std::runtime_error("Cannot open " + cottage.string());
            const int stride = std::max(x, w), height = y + 4 + h;
            std::vector<unsigned char> sheet(stride * height * 4);
            for (int row = 0; row < y; ++row)
                std::copy_n(img.get() + row * x * 4, x * 4, sheet.data() + row * stride * 4);
            for (int row = 0; row < h; ++row)
                std::copy_n(art.get() + row * w * 4, w * 4, sheet.data() + (row + y + 4) * stride * 4);
            galleryUV = {float(x) / stride, float(y) / height};
            cottageUV = {float(w) / stride, float(h) / height};
            renderer.upload(slot, stride, height, sheet.data());
        } else
            renderer.upload(slot, x, y, img.get());
        ++slot;
    }
}

void UI::frame(int width, int height, Point pointer, bool press) {
    vertices.clear();
    scale = std::min(height / 800.f, width / 1240.f);
    w = width / scale;
    h = height / scale;
    mouse = pointer / scale;
    pressed = press;
    blocked = pointing = clicked = false;
    enabled = true;
}
void UI::tri(Point a, Point b, Point c, Color color) {
    for (Point p : {a, b, c})
        vertices.push_back({{p * scale, 0}, {}, color, {}, 0});
}
void UI::line(Point a, Point b, float thickness, Color c) {
    auto v = glm::normalize(Point{a.y - b.y, b.x - a.x}) * thickness * .5f;
    tri(a - v, a + v, b + v, c);
    tri(a - v, b + v, b - v, c);
}

void UI::surface(Rect r, float radius, Color color, int texture, Point uv, Point uvEnd) {
    if (r.w <= 0 || r.h <= 0) return;
    auto vertex = [&](Point p) {
        Point t = (p - Point{r.x, r.y}) / Point{r.w, r.h};
        vertices.push_back({{p * scale, 0}, {}, color, uv + t * (uvEnd - uv), float(texture)});
    };
    if (radius <= 0) {
        const Point a{r.x, r.y}, b{r.x + r.w, r.y}, c{r.x + r.w, r.y + r.h}, d{r.x, r.y + r.h};
        vertex(a);
        vertex(b);
        vertex(c);
        vertex(a);
        vertex(c);
        vertex(d);
        return;
    }
    radius = std::min({radius, r.w * .5f, r.h * .5f});
    const Point center{r.cx(), r.cy()};
    Point prev{r.x + r.w, r.cy() + r.h * .5f - radius};
    for (int i = 0; i < 4; ++i) {
        Point corner{(i == 0 || i == 3) ? r.x + r.w - radius : r.x + radius,
                     i < 2 ? r.y + r.h - radius : r.y + radius};
        for (int j = 0; j <= 8; ++j) {
            Point p = corner + radial((i + j / 8.f) * pi / 2) * radius;
            vertex(center);
            vertex(prev);
            vertex(p);
            prev = p;
        }
    }
    vertex(center);
    vertex(prev);
    vertex({r.x + r.w, r.y + r.h - radius});
}
void UI::fill(Rect r, Color c, float radius) {
    surface(r, radius, c);
}
void UI::disk(float x, float y, float r, Color c) {
    fill({x - r, y - r, r * 2, r * 2}, c, r);
}
void UI::panel(Rect r, float radius, Color c) {
    block(r);
    fill({r.x - 2, r.y + 5, r.w + 4, r.h + 2}, rgb(0x113336, .14f), radius + 2);
    fill(r, c, radius);
}
void UI::image(int slot, Rect r, float radius, float start, float end) {
    float aspect = aspects[slot] * (end - start);
    float target = r.w / r.h;
    float dx = std::min(1.f, target / aspect) * .5f * (end - start);
    float dy = std::min(1.f, aspect / target) * .5f;
    const Point span = slot == 7 ? galleryUV : Point{1, 1};
    surface(r, radius, white, slot, span * Point{(start + end) * .5f - dx, .5f - dy},
            span * Point{(start + end) * .5f + dx, .5f + dy});
}
void UI::cottage(Rect r) {
    surface(r, 0, white, 7, {0, 1 - cottageUV.y}, {cottageUV.x, 1});
}
float UI::width(std::string_view s, float size, Font face) const {
    float advance = 0;
    for (unsigned char c : s)
        advance += faces[int(face)].glyphs[(c >= 32 && c < 127 ? c : '?') - 32].xadvance;
    return advance * size / fontSize;
}
void UI::text(std::string_view s, float x, float y, float size, Color c, Font face, float align,
              float maxWidth) {
    auto& f = faces[int(face)];
    float span = width(s, size, face);
    if (span > maxWidth) size *= maxWidth / span;
    x -= std::min(span, maxWidth) * align;
    float k = size / fontSize;
    y += f.baseline * k;
    for (unsigned char ch : s) {
        auto& g = f.glyphs[(ch >= 32 && ch < 127 ? ch : '?') - 32];
        surface({x + g.xoff * k, y + g.yoff * k, (g.xoff2 - g.xoff) * k, (g.yoff2 - g.yoff) * k}, 0, c, 1,
                {g.x0 / atlasSize, g.y0 / atlasSize}, {g.x1 / atlasSize, g.y1 / atlasSize});
        x += g.xadvance * k;
    }
}
bool UI::hit(Rect r, bool active) {
    block(r);
    if (!active || !hover(r)) return false;
    pointing = true;
    if (!pressed || clicked) return false;
    clicked = true;
    return true;
}
bool UI::button(Rect r, std::string_view label, Style style, bool active, float size) {
    const bool hot = active && hover(r);
    Color bg = cloud, fg = ink;
    switch (style) {
    case Style::Filled:
        bg = jade;
        fg = white;
        break;
    case Style::Sunny:
        bg = gold;
        break;
    case Style::Dark:
        bg = ink;
        fg = paper;
        break;
    case Style::Danger:
        bg = berry;
        fg = white;
        break;
    case Style::Glass:
        bg = rgb(0xfffcf1, .94f);
        break;
    default:
        break;
    }
    if (!active) {
        bg = rgb(0xe5ebe4);
        fg = rgb(0x78918a);
    } else if (hot)
        bg = glm::mix(bg, style == Style::Plain ? mint : white, .28f);
    if (hot) fill(r.pad(-2), rgb(0x65b9a1), 16);
    fill(r, bg, 14);
    text(label, r.cx(), r.cy(), size, fg, Font::Bold, .5f, r.w - 12);
    return hit(r, active);
}

void UI::flower(float x, float y, float r, Color petals, Color middle) {
    for (int i = 0; i < 6; ++i) {
        Point p = radial(i * pi / 3 - .26f) * (.63f * r);
        disk(x + p.x, y + p.y, r * .4f, petals);
    }
    disk(x, y, r * .43f, middle);
}
void UI::icon(Tool t, float x, float y, Color c) {
    auto box = [&](float a, float b, float w, float h) { fill({x + a, y + b, w, h}, c, 1.7f); };
    auto stroke = [&](float a, float b, float u, float v) { line({x + a, y + b}, {x + u, y + v}, 3, c); };
    auto frame = [&](float w, float h) {
        box(-w, -h, 2 * w, 3);
        box(-w, h - 3, 2 * w, 3);
        box(-w, -h, 3, 2 * h);
        box(w - 3, -h, 3, 2 * h);
    };
    switch (t) {
    case Tool::Room:
        frame(13, 11);
        box(-2, -10, 3, 12);
        box(0, -1, 7, 3);
        break;
    case Tool::Wall:
        for (int i = -1; i <= 1; ++i) {
            box(-14, i * 8.f - 3, i ? 11 : 16, 6);
            box(i ? -1.f : 4.f, i * 8.f - 3, i ? 15 : 10, 6);
        }
        break;
    case Tool::Door:
        frame(10, 14);
        disk(x + 3, y + 1, 2, c);
        break;
    case Tool::Window:
        frame(12, 12);
        box(-1, -10, 2, 22);
        box(-10, -1, 22, 2);
        break;
    case Tool::Floor:
        for (int i : {-1, 0})
            for (int j : {-1, 0})
                box(i * 13.f + 1, j * 13.f + 1, 11, 11);
        break;
    case Tool::Bed:
        box(-15, -10, 3, 21);
        box(12, 0, 3, 11);
        box(-12, 2, 26, 5);
        box(-3, -6, 18, 7);
        box(-11, -5, 7, 5);
        break;
    case Tool::Fridge:
        frame(10, 14);
        box(-8, -4, 16, 3);
        box(-5, 1, 2, 6);
        break;
    case Tool::Shower:
        stroke(-11, 13, -11, -11);
        stroke(-11, -11, 2, -11);
        box(1, -11, 3, 6);
        box(-5, -6, 16, 4);
        for (int i : {-1, 0, 1}) {
            box(i * 6.f + 2, 1, 2, 4);
            box(i * 6.f + 2, 8, 2, 4);
        }
        break;
    case Tool::Sofa:
        box(-11, -10, 22, 10);
        box(-12, 2, 24, 7);
        box(-15, -4, 5, 14);
        box(10, -4, 5, 14);
        break;
    case Tool::Desk:
        box(-15, -4, 30, 4);
        box(-12, 0, 3, 12);
        box(9, 0, 3, 12);
        box(0, 2, 10, 4);
        box(4, -12, 8, 7);
        break;
    case Tool::Plant:
        box(-7, 3, 14, 10);
        box(-9, 1, 18, 4);
        stroke(0, 4, 0, -11);
        disk(x - 6, y - 6, 5, c);
        disk(x + 5, y - 10, 6, c);
        break;
    case Tool::Sell:
        box(-12, -10, 24, 3);
        box(-5, -14, 10, 4);
        box(-9, -5, 3, 17);
        box(6, -5, 3, 17);
        box(-8, 10, 16, 3);
        box(-1, -4, 2, 11);
        break;
    default:
        break;
    }
}
} // namespace toon
