#include "portraits.hpp"
#include "resident.hpp"
#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>

namespace toon {
namespace {
using glm::abs;
using glm::clamp;
using glm::max;
using glm::mix;
using glm::smoothstep;
using glm::vec3;
#include "../shaders/resident.glsl"

using V = glm::vec3;
constexpr int side = 128;
constexpr int samples = side * 2;

V celLight(V normal, V base) {
    if (glm::dot(normal, normal) < .0001f) return base;
    // A slightly more frontal key light keeps small facial details readable.
    float light = glm::dot(glm::normalize(normal), V{-.41f, .70f, .58f});
    if (light < -.13f) return base * V{.67f, .72f, .86f} + V{.035f, .023f, .046f};
    if (light < .55f) return base * V{.89f, .91f, .97f};
    return base * V{1.045f, 1.02f, .985f};
}

float cross(Point a, Point b) {
    return a.x * b.y - a.y * b.x;
}

// An orthographic portrait is small enough to render once per appearance change.
// The camera faces -Z, so larger world Z wins. Both triangle windings are visible.
void rasterize(std::vector<V>& color, std::vector<float>& depth, const Vertex& a, const Vertex& b,
               const Vertex& c, const PortraitAtlas& atlas, const ResidentColors& palette) {
    const Point p(a.pos), ab = Point(b.pos) - p, ac = Point(c.pos) - p;
    const float area = cross(ab, ac);
    if (std::abs(area) < .00001f) return;
    const Point low = glm::min(p, glm::min(Point(b.pos), Point(c.pos)));
    const Point high = glm::max(p, glm::max(Point(b.pos), Point(c.pos)));
    int left = std::max(0, int(low.x)), right = std::min(samples - 1, int(high.x));
    int top = std::max(0, int(low.y)), bottom = std::min(samples - 1, int(high.y));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            Point delta = Point{x + .5f, y + .5f} - p;
            float u = cross(delta, ac) / area, v = cross(ab, delta) / area, w = 1 - u - v;
            if (u < 0 || v < 0 || w < 0) continue;
            int at = y * samples + x;
            float z = w * a.pos.z + u * b.pos.z + v * c.pos.z;
            if (z < depth[at]) continue;
            depth[at] = z;
            auto tint = w * a.color + u * b.color + v * c.color;
            V base(tint);
            if (!atlas.pixels.empty()) {
                auto pixel = atlas.sample(w * a.uv + u * b.uv + v * c.uv);
                base = residentAlbedo(pixel, a.texture == 5, {tint.g, tint.b, tint.a}, palette);
            }
            color[at] = celLight(w * a.normal + u * b.normal + v * c.normal, base);
        }
    }
}

std::vector<unsigned char> thumbnail(const ResidentModels& models, const Character& person) {
    std::vector<Vertex> mesh;
    auto atlas = models.portrait(mesh, person);
    if (atlas.pixels.empty()) drawAnimeHead(mesh, person, {0, 1.46f, 0}, glm::mat3(1), 0, false, false);

    float crown = .01f;
    for (const auto& v : mesh)
        crown = std::max(crown, v.pos.y);
    const float scale = samples / ((atlas.pixels.empty() ? .243f : .202f) * crown);
    for (auto& v : mesh) {
        v.pos.x = samples * (atlas.pixels.empty() ? .48f : person.female ? .54f : .51f) + v.pos.x * scale;
        v.pos.y = samples * .045f + (crown - v.pos.y) * scale;
    }
    std::vector<float> depth(samples * samples, -std::numeric_limits<float>::infinity());
    std::vector<V> color(samples * samples);
    const V pastel = glm::mix(V(mint), outfitColor(person.outfit), .32f);
    for (int y = 0; y < samples; ++y)
        std::fill_n(color.begin() + y * samples, samples, glm::mix(V(paper), pastel, .2f + .8f * y / samples));
    const auto palette = residentColors(person);
    for (size_t i = 0; i + 2 < mesh.size(); i += 3)
        rasterize(color, depth, mesh[i], mesh[i + 1], mesh[i + 2], atlas, palette);

    std::vector<unsigned char> rgba(side * side * 4, 255);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            int i = 2 * (y * samples + x);
            V pixel = .25f * (color[i] + color[i + 1] + color[i + samples] + color[i + samples + 1]);
            for (int k = 0; k < 3; ++k)
                rgba[(y * side + x) * 4 + k] =
                    static_cast<unsigned char>(std::clamp(pixel[k], 0.f, 1.f) * 255 + .5f);
        }
    }
    return rgba;
}
} // namespace

void Portraits::draw(Renderer& renderer, UI& ui, const ResidentModels& models, const Game& game, int index,
                     float x, float y, float radius) {
    if (index < 0 || index >= game.count() || index >= int(cached.size())) return;
    const Character& p = game.member(index).person;
    const Rect frame{x - radius, y - radius, radius * 2, radius * 2};
    ui.disk(x, y, radius + 2, Color(outfitColor(p.outfit), 1));
    Look look{p.female, p.skin, p.hair, p.outfit, p.hairStyle, p.outfitStyle, p.build, p.face};
    int slot = 8 + index;
    if (cached[index] != look) {
        auto pixels = thumbnail(models, p);
        renderer.upload(slot, side, side, pixels.data());
        cached[index] = look;
    }
    ui.image(slot, frame, radius);
}
} // namespace toon
