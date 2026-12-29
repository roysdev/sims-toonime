#include "scene.hpp"
#include "layout.hpp"
#include "materials.hpp"
#include "measurements.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat3x3.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace toon {
namespace {

using V = glm::vec3;
constexpr float pi = std::numbers::pi_v<float>;
constexpr V up{0, 1, 0};

constexpr V rgb(unsigned hex) {
    return V((hex >> 16) & 255, (hex >> 8) & 255, hex & 255) / 255.f;
}

constexpr V cream = rgb(0xfff2df), wood = rgb(0xa47058), oak = rgb(0xe2b588);
constexpr V teal = rgb(0x478f8a), ink = rgb(0x302c41), white = rgb(0xfffcf3);
constexpr V coral = rgb(0xdf7866), gold = rgb(0xf4b844), sky = rgb(0x9ccbd9);
constexpr V poolBlue = rgb(0x24a7be);

glm::mat3 yaw(float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {{c, 0, -s}, up, {s, 0, c}};
}

glm::mat3 tilt(float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}};
}

// A small local frame. All measurements are metres, from the item's floor anchor.
struct Mesh {
    std::vector<Vertex>& out;
    V origin{0};
    glm::mat3 axes{1};
    V tint{1};
    float alpha = 1;
    Surface surface = Surface::Standard;
    int grain = 0;       // Axis that wood grain and brushing follow. X already runs along U.
    glm::vec2 shift{0}; // Starts each board at its own place in the texture.

    Mesh local(V p, const glm::mat3& r = glm::mat3(1)) const {
        return {out, origin + axes * p, axes * r, tint, alpha, surface};
    }

    Surface kind(V color) const {
        return surface == Surface::Standard && (color == oak || color == wood) ? Surface::Oak : surface;
    }
    bool grained(V color) const {
        const auto k = kind(color);
        return k == Surface::Oak || k == Surface::Painted || k == Surface::Metal;
    }

    // Texture coordinates are metres. U runs along a wall and V up it. Level faces use X and Z.
    glm::vec2 planar(V p, V n) const {
        const bool level = glm::dot(n, n) < .001f || std::abs(n.y) > .6f;
        glm::vec2 uv(p.x, p.z);
        if (!level) uv = {glm::dot(p, glm::normalize(V{n.z, 0, -n.x})), p.y};
        if (level ? grain == 2 : grain == 1) uv = {uv.y, uv.x};
        return uv + shift;
    }

    Vertex vertex(V p, V color, V n, glm::vec2 uv) const {
        // Water projects paint in world space. Only the waterfront supplies bank distances.
        if (surface == Surface::Water) uv = glm::vec2(-1);
        return {origin + axes * p, axes * n, {color * tint, alpha}, uv, 0, kind(color)};
    }
    Vertex vertex(V p, V color, V n) const { return vertex(p, color, n, planar(p, n)); }

    // Run the grain along a part's longest side.
    Mesh board(V p, V size, V color) const {
        Mesh part = *this;
        if (!grained(color)) return part;
        part.grain = size.y > size.x && size.y > size.z ? 1 : size.z > size.x ? 2 : 0;
        const float seed = std::sin(glm::dot(p, V{12.9898f, 78.233f, 37.719f})) * 43.7585f;
        part.shift = {seed - std::floor(seed), seed * 7.3f - std::floor(seed * 7.3f)};
        return part;
    }

    void tri(V a, V b, V c, V color, V n = V(0)) const {
        out.push_back(vertex(a, color, n));
        out.push_back(vertex(b, color, n));
        out.push_back(vertex(c, color, n));
    }

    void quad(V a, V b, V c, V d, V color, V n = V(0)) const {
        tri(a, b, c, color, n);
        tri(a, c, d, color, n);
    }

    void panel(V p, V u, V v, V color, V n = V(0)) const {
        quad(p - u - v, p + u - v, p + u + v, p - u + v, color, n);
    }

    void tile(V p, float width, float depth, V color) const {
        panel(p, {width * .5f, 0, 0}, {0, 0, depth * .5f}, color);
    }

    void box(V p, V size, V color) const {
        const V a{size.x * .5f, 0, 0}, b{0, size.y * .5f, 0}, c{0, 0, size.z * .5f};
        const Mesh part = board(p, size, color);
        part.panel(p + a, b, c, color, {1, 0, 0});
        part.panel(p - a, b, c, color, {-1, 0, 0});
        part.panel(p + b, a, c, color, up);
        part.panel(p - b, a, c, color, -up);
        part.panel(p + c, a, b, color, {0, 0, 1});
        part.panel(p - c, a, b, color, {0, 0, -1});
    }

    // Sample six rounded faces on a shared bevel radius, retaining a flat central panel.
    void softBox(V center, V size, V color, float radius) const {
        V half = size * .5f;
        float r = std::min({radius, half.x * .94f, half.y * .94f, half.z * .94f});
        V core = half - V(r);
        const Mesh part = board(center, size, color);
        for (int axis = 0; axis < 3; axis++)
            for (float side : {-1.f, 1.f}) {
                int u = (axis + 1) % 3, v = (axis + 2) % 3;
                Vertex grid[4][4];
                V facing{0};
                facing[axis] = side;
                for (int i = 0; i < 4; i++)
                    for (int j = 0; j < 4; j++) {
                        V p{};
                        p[axis] = half[axis] * side;
                        p[u] = (i < 2 ? -1.f : 1.f) * (i == 0 || i == 3 ? half[u] : core[u]);
                        p[v] = (j < 2 ? -1.f : 1.f) * (j == 0 || j == 3 ? half[v] : core[v]);
                        V c = glm::clamp(p, -core, core);
                        V normal = glm::normalize(p - c);
                        const V at = center + c + r * normal;
                        // The whole face shares one projection, so the bevel does not smear.
                        grid[i][j] = part.vertex(at, color, normal, part.planar(at, facing));
                        if (!i || !j) continue;
                        const auto& a = grid[i - 1][j - 1];
                        const auto& b = grid[i - 1][j];
                        const auto& d = grid[i][j - 1];
                        out.insert(out.end(), {a, b, grid[i][j], a, grid[i][j], d});
                    }
            }
    }

    // Tapered cylinders, elliptical shadows and plates use the same horizontal rings.
    void ring(V p, float rx, float rz, V color, int sides = 12, float height = 0, float topScale = 1) const {
        V prev{rx, 0, 0};
        const bool upright = grained(color);
        const float arc = pi * (rx + rz) / sides;
        for (int i = 1; i <= sides; ++i) {
            float a = (2 * pi * i) / sides;
            V next{rx * std::cos(a), 0, rz * std::sin(a)};
            if (height == 0) {
                tri(p, p + prev, p + next, color);
            } else {
                V top = p + up * height;
                V n = glm::normalize(glm::cross(top - p + prev * (topScale - 1), next - prev));
                // Unroll the side. Grain climbs a leg, while bark and thrown clay wrap around it.
                auto corner = [&](V at, int step, float h) {
                    glm::vec2 uv(step * arc, h);
                    return vertex(at, color, n, upright ? glm::vec2(uv.y, uv.x) : uv);
                };
                const Vertex a0 = corner(p + prev, i - 1, 0), b0 = corner(p + next, i, 0),
                             c0 = corner(top + next * topScale, i, height),
                             d0 = corner(top + prev * topScale, i - 1, height);
                out.insert(out.end(), {a0, b0, c0, a0, c0, d0});
                tri(top, top + prev * topScale, top + next * topScale, color, up);
                tri(p, p + prev, p + next, color, -up);
            }
            prev = next;
        }
    }

    // Smooth ellipsoids retain broad bands in the toon shader.
    void puff(V p, V radii, V color, int sides = 8, int bands = 4) const {
        std::array<Vertex, 25> previous;
        // Unwrap from the top down, which hides the pinch underneath. Measure along the surface
        // so flat cushions and long leaves keep an even texture density.
        std::array<float, 25> reach{};
        const float girth = (radii.x + radii.z) * .5f;
        for (int j = bands; j-- > 0;) {
            const float mid = pi * ((j + .5f) / bands - .5f);
            reach[j] = reach[j + 1] + pi / bands * std::hypot(girth * std::sin(mid), radii.y * std::cos(mid));
        }
        for (int j = 0; j <= bands; ++j) {
            float phi = pi * (float(j) / bands - .5f);
            float r = std::cos(phi);
            Vertex last{}, left{};
            for (int i = 0; i <= sides; ++i) {
                float a = (2 * pi * i) / sides;
                V d{std::cos(a) * r, std::sin(phi), std::sin(a) * r};
                const glm::vec2 uv = glm::vec2(std::cos(a) * radii.x, std::sin(a) * radii.z) * (reach[j] / girth);
                Vertex v = vertex(p + d * radii, color, glm::normalize(d / radii), uv);
                if (j && i) {
                    if (j != 1) {
                        out.push_back(left);
                        out.push_back(last);
                        out.push_back(previous[i]);
                    }
                    if (j != bands) {
                        out.push_back(previous[i]);
                        out.push_back(last);
                        out.push_back(v);
                    }
                }
                if (j) left = previous[i];
                previous[i] = v;
                last = v;
            }
        }
    }

    void stem(V a, V b, float radius, V color, float topScale = 1) const {
        V y = glm::normalize(b - a);
        V x = glm::normalize(glm::cross(y, std::abs(y.z) < .95f ? V{0, 0, 1} : up));
        local(a, {x, y, glm::cross(x, y)}).ring({}, radius, radius, color, 7, glm::length(b - a), topScale);
    }

    Mesh coated(Surface type) const {
        Mesh copy = *this;
        copy.surface = type;
        return copy;
    }
};
} // namespace

glm::vec3 skinColor(int index) {
    constexpr unsigned palette[]{0xffc9a3, 0xeaa464, 0xc37b4f, 0x965639, 0x683f38, 0xffe0cf};
    return rgb(palette[std::clamp(index, 0, 5)]);
}
glm::vec3 hairColor(int index) {
    constexpr unsigned palette[]{0x653e38, 0x2c2b41, 0xbf5438, 0xffbf57, 0xf2879b, 0x7974bd};
    return rgb(palette[std::clamp(index, 0, 5)]);
}
glm::vec3 outfitColor(int index) {
    constexpr unsigned palette[]{0x428c83, 0xd9913e, 0xd75c4e, 0x7863af, 0x749458, 0x558ab4};
    return rgb(palette[std::clamp(index, 0, 5)]);
}

ResidentColors residentColors(const Character& p) {
    // Alpha controls how much of the original painted color to replace.
    return {{skinColor(p.skin), p.skin == (p.female ? 0 : 2) ? 0.f : 1.f},
            {hairColor(p.hair), p.hair == (p.female ? 0 : 1) ? 0.f : 1.f},
            {outfitColor(p.outfit) * (p.outfitStyle == 1 ? .72f : 1.f), 1.f}};
}

namespace {
// Apply non-uniform shaping in the part's own frame. Inverse-transpose normals
// keep the toon light bands consistent after resizing.
void reshape(Mesh m, size_t first, V scale) {
    const auto inv = glm::transpose(m.axes);
    for (size_t i = first; i < m.out.size(); ++i) {
        auto& v = m.out[i];
        v.pos = m.origin + m.axes * ((inv * (v.pos - m.origin)) * scale);
        if (glm::dot(v.normal, v.normal) > .001f)
            v.normal = glm::normalize(m.axes * ((inv * v.normal) / scale));
    }
}

void plant(Mesh m, float height) {
    // Tallest leaf reaches from the soil to the tip of the first branch.
    const float k = height / (.448f + (.306f + .329f) * std::cos(.27f));
    m.surface = Surface::Terracotta;
    m.ring({}, .195f * k, .195f * k, coral, 10, .397f * k, 1.33f);
    m.ring({0, .375f * k, 0}, .285f * k, .285f * k, cream, 10, .082f * k);
    m.ring({0, .459f * k, 0}, .254f * k, .254f * k, wood * .7f);
    m.surface = Surface::Ceramic; // Waxy leaves
    for (int j = 0; j < 6; ++j) {
        Mesh branch = m.local({0, .448f * k, 0}, yaw(j * 2.4f) * tilt(.27f + j * .17f));
        V leaf = j % 2 ? rgb(0x5aba76) : rgb(0x248e73);
        branch.coated(Surface::Standard).stem({0, 0, 0}, {0, .57f * k, .04f * k}, .015f * k, leaf * .67f, .3f);
        branch.puff({0, .306f * k, 0}, {.133f * k, .329f * k, .067f * k}, leaf, 7, 4);
    }
}

void furniture(Mesh m, Tool type) {
    const auto first = m.out.size();
    const auto size = objectSize(type);
    const auto seat = metric::seatFor(type);
    switch (type) {
    case Tool::Bed: {
        // Keep the whole mattress usable inside the frame, including at the pillow end.
        float board = size.x - metric::mattressLength;
        float head = -metric::mattressLength * .5f;
        m.box({0, .16f, 0}, {1.93f, .32f, .914f}, wood);
        m.box({0, .32f, 0}, {size.x, .092f, .94f}, oak);
        m.box({head, size.y * .5f, 0}, {board * .8f, size.y, size.z}, oak);
        m.box({head, size.y - .035f, 0}, {board, .07f, size.z}, wood);
        m.surface = Surface::Cloth;
        m.softBox({board * .5f, metric::mattressTop - .088f, 0}, {metric::mattressLength, .176f, .90f}, cream,
                  .048f);
        m.puff({metric::sleepingCrownX + .16f, metric::mattressTop + .028f, 0}, {.20f, .072f, .33f}, white, 10);
        m.softBox({.268f, .486f, 0}, {1.278f, .157f, .932f}, teal, .051f);
        for (int j = 0; j < 5; ++j)
            m.softBox({-.103f + .228f * j, .561f, 0}, {.219f, .027f, .866f},
                      glm::mix(teal, sky, .09f * (j % 2)), .012f);
        m.box({-.284f, .52f, 0}, {.16f, .14f, .946f}, sky);
        for (float x : {.568f, .674f})
            m.box({x, .53f, 0}, {.046f, .084f, .939f}, cream);
        break;
    }
    case Tool::Fridge: {
        m.box({0, .092f, 0}, {.694f, .164f, .65f}, ink);
        m.coated(Surface::Clearcoat).softBox({0, .908f, -.039f}, {.816f, 1.57f, .714f}, rgb(0x78b8ab), .045f);
        m.box({0, .91f, .304f}, {.79f, 1.54f, .042f}, ink);
        auto enamel = m.coated(Surface::Clearcoat);
        enamel.softBox({0, .618f, .36f}, {.831f, .983f, .138f}, rgb(0x91d6bf), .055f);
        enamel.softBox({0, 1.413f, .36f}, {.831f, .551f, .138f}, rgb(0xb1e9d3), .055f);
        auto metal = m.coated(Surface::Metal);
        for (float y : {.883f, 1.341f}) {
            for (float t : {-.116f, .116f})
                metal.box({-.31f, y + t, .456f}, {.052f, .044f, .067f}, cream);
            metal.softBox({-.31f, y, .495f}, {.043f, .31f, .048f}, cream, .018f);
        }
        for (int i = 0; i < 9; i++)
            m.box({-.28f + .07f * i, .092f, .332f}, {.044f, .064f, .018f}, wood);
        m.local({.082f, 1.45f, .426f}, tilt(-.17f)).box({}, {.256f, .239f, .013f}, cream);
        m.puff({.086f, 1.521f, .446f}, V(.039f), coral);
        break;
    }
    case Tool::Shower:
        m.surface = Surface::Ceramic;
        m.softBox({0, metric::showerTray * .5f, 0}, {.967f, metric::showerTray, .967f}, cream, .024f);
        m.box({0, metric::showerTray - .005f, 0}, {.839f, .012f, .839f}, rgb(0xbde1df));
        m.coated(Surface::Tile).box({0, 1.155f, -.433f}, {.943f, 2.15f, .055f}, rgb(0x66b3ba));
        m.surface = Surface::Metal;
        for (float x : {-.457f, .457f}) {
            m.box({x, 1.155f, .42f}, {.04f, 2.154f, .039f}, cream);
            m.box({x, 2.231f, 0}, {.057f, .056f, .945f}, cream);
        }
        m.box({0, 2.231f, .417f}, {.945f, .057f, .055f}, cream);
        m.box({0, 1.452f, -.381f}, {.041f, 1.526f, .044f}, cream);
        m.box({0, 2.206f, -.192f}, {.053f, .056f, .438f}, cream);
        m.ring({0, 2.13f, 0}, .148f, .148f, ink, 10, .067f, .76f);
        for (float x : {-.457f, .457f}) {
            Mesh glass = m.coated(Surface::Glass);
            glass.alpha *= .34f;
            glass.panel({x, 1.173f, 0}, {0, 1.048f, 0}, {0, 0, .427f}, sky);
        }
        break;
    case Tool::Sofa:
        for (float x : {-.79f, .79f})
            for (float z : {-.31f, .31f})
                m.stem({x, 0, z}, {x, .16f, z}, .039f, wood, 1.5f);
        m.softBox({0, .154f, 0}, {1.85f, .09f, .80f}, oak, .025f);
        m.surface = Surface::Cloth;
        m.softBox({0, .222f, 0}, {1.924f, .15f, .864f}, coral * .86f, .047f);
        for (float side : {-1.f, 1.f}) {
            m.softBox({side * .411f, size.y - .29f, -.327f}, {.814f, .58f, .257f}, coral, .092f);
            m.softBox({side * .406f, seat.height - .077f, .084f}, {.798f, .154f, .668f}, rgb(0xf2977f), .062f);
            m.softBox({side * .886f, .43f, 0}, {.172f, .457f, .883f}, coral, .066f);
            m.stem({side * .06f, seat.height - .06f, .419f}, {side * .751f, seat.height - .06f, .419f}, .006f,
                   cream);
            m.local({side * .576f, seat.height + .18f, -.033f}, tilt(-side * .32f))
                .puff({}, {.181f, .191f, .132f}, side > 0 ? gold : cream);
        }
        break;
    case Tool::Desk:
        for (float x : {-.387f, .387f})
            m.box({x, .35f, -.15f}, {.072f, .70f, .583f}, wood);
        m.softBox({0, metric::deskTop - .025f, -.15f}, {.97f, .05f, .67f}, oak, .016f);
        m.box({0, .767f, -.078f}, {.374f, .052f, .202f}, ink);
        m.box({0, .873f, -.19f}, {.064f, .246f, .058f}, ink);
        m.coated(Surface::Metal).softBox({0, size.y - .20f, -.19f}, {.628f, .40f, .055f}, ink, .022f);
        m.coated(Surface::Emissive).box({0, 1.114f, -.158f}, {.568f, .311f, .006f}, sky);
        m.box({0, .748f, .131f}, {.438f, .033f, .13f}, cream);
        for (int i = 0; i < 10; ++i)
            for (int j = 0; j < 3; ++j)
                m.box({-.18f + .04f * i, .767f, .091f + .04f * j}, {.034f, .01f, .031f},
                      i == 9 ? coral : white);
        m.ring({0, 0, seat.z}, .11f, .11f, wood, 8, seat.height - .08f);
        m.coated(Surface::Cloth).ring({0, seat.height - .08f, seat.z}, .145f, .145f, teal, 12, .08f);
        break;
    case Tool::Plant:
        plant(m, size.y);
        break;
    case Tool::Toilet:
        m.surface = Surface::Ceramic;
        m.ring({}, .14f, .19f, cream, 14, .26f);
        m.puff({0, seat.height - .136f, seat.z}, {.195f, .13f, .26f}, white, 14, 6);
        m.ring({0, seat.height - .044f, seat.z}, .20f, .27f, cream, 16, .044f);
        m.ring({0, seat.height + .001f, seat.z}, .14f, .19f, sky, 16);
        m.softBox({0, .54f, -.25f}, {.43f, .49f, .18f}, white, .041f);
        m.box({0, size.y - .022f, -.25f}, {size.x, .044f, .22f}, cream);
        m.coated(Surface::Metal).box({.13f, .69f, -.145f}, {.10f, .035f, .04f}, teal);
        break;
    case Tool::Chair:
    case Tool::Table: {
        bool chair = type == Tool::Chair;
        float h = chair ? seat.height - .075f : metric::tableTop - .03f;
        float w = size.x, d = size.z;
        for (float s : {-1.f, 1.f})
            for (float t : {-1.f, 1.f})
                m.box({s * w * .401f, h * .5f, t * d * .395f}, {.071f, h, .075f}, wood);
        m.softBox({0, h, 0}, {w, .06f, d}, oak, .018f);
        for (float z : {-.36f, .36f})
            m.box({0, h - .072f, z * d}, {w * .79f, .089f, .041f}, wood);

        if (chair) {
            m.coated(Surface::Cloth).softBox({0, seat.height - .025f, 0}, {w, .05f, d}, teal, .018f);
            m.box({0, (size.y + h) * .5f, -.224f}, {w, size.y - h, .062f}, wood);
            m.coated(Surface::Cloth).box({0, size.y - .205f, -.19f}, {.44f, .374f, .067f}, teal);
        } else {
            m.coated(Surface::Cloth).box({0, metric::tableTop + .003f, 0}, {.413f, .006f, d}, coral);
            plant(m.local({0, metric::tableTop + .006f, 0}), size.y - metric::tableTop - .006f);
            for (float x : {-.569f, .569f})
                m.coated(Surface::Ceramic).ring({x, metric::tableTop, 0}, .135f, .135f, cream, 20, .018f);
        }
        break;
    }
    case Tool::Lamp:
        m.coated(Surface::Ceramic).ring({}, .237f, .237f, teal, 24, .075f, .74f);
        m.coated(Surface::Metal).ring({}, .14f, .14f, gold, 24, .10f, .44f);
        m.puff({.036f, 1.15f, 0}, V(.022f), ink);
        m.coated(Surface::Metal).ring({}, .029f, .029f, gold, 8, 1.54f);
        m.coated(Surface::Emissive).puff({0, 1.268f, 0}, V(.113f), white);
        m.coated(Surface::Emissive).ring({0, 1.253f, 0}, .377f, .377f, rgb(0xffd477), 14, .398f, .62f);
        m.coated(Surface::Cloth).ring({0, 1.24f, 0}, .382f, .382f, coral, 14, .042f);
        break;
    case Tool::Bookcase:
        m.box({0, .884f, -.308f}, {.93f, 1.779f, .069f}, wood);
        for (float s : {-.432f, .432f})
            m.box({s, .875f, -.118f}, {.063f, 1.757f, .429f}, oak);
        for (int j = 0; j <= 4; ++j) {
            float h = .053f + .427f * j;
            m.softBox({0, h, -.118f}, {.948f, .062f, .439f}, oak, .013f);
            if (j == 4) break;
            const V spines[] = {teal, coral, sky, ink, gold, cream};
            for (int i = 0; i < 7; ++i) {
                float size = .219f + .039f * ((i + j * 2) % 4);
                float x = -.331f + .107f * i;
                m.coated(Surface::Cloth)
                    .box({x, h + .033f + size * .5f, -.081f}, {.097f, size, .277f}, spines[(i + j * 3) % 6]);
                m.box({x, h + .032f + size, .004f}, {.081f, .005f, .091f}, cream);
                m.box({x, h + .107f, .062f}, {.091f, .024f, .013f}, cream);
            }
        }
        break;
    case Tool::Counter:
    case Tool::Sink:
    case Tool::Dresser: {
        float w = type == Tool::Dresser ? 1.896f : .942f;
        m.box({0, .428f, 0}, {w, .856f, .754f}, wood);
        m.coated(type == Tool::Dresser ? Surface::Oak : Surface::Terrazzo)
            .softBox({0, metric::worktop - .025f, 0}, {w + .039f, .05f, .842f},
                     type == Tool::Dresser ? oak : cream, .014f);
        for (int i = 0; i < 3; ++i) {
            m.coated(Surface::Oak)
                .softBox({0, .186f + .254f * i, .389f}, {w - .075f, .232f, .05f},
                         type == Tool::Dresser ? oak : teal, .012f);
            m.coated(Surface::Metal).softBox({0, .211f + .254f * i, .43f}, {.217f, .04f, .061f}, gold, .013f);
        }
        if (type == Tool::Sink) {
            m.surface = Surface::Ceramic;
            m.ring({0, metric::worktop, 0}, .379f, .284f, white, 16, .018f);
            m.ring({0, metric::worktop + .019f, 0}, .31f, .222f, sky, 16);
            m.surface = Surface::Metal;
            m.box({0, (size.y + metric::worktop) * .5f, -.321f}, {.045f, size.y - metric::worktop, .056f}, ink);
            m.box({0, size.y - .022f, -.213f}, {.045f, .044f, .253f}, ink);
        }
        if (type == Tool::Dresser) plant(m.local({.612f, metric::worktop, 0}), size.y - metric::worktop);
        break;
    }
    case Tool::Tree:
        m.coated(Surface::Bark).ring({}, .144f, .144f, wood, 9, 1.639f, .631f);
        m.surface = Surface::Hedge;
        m.puff({0, 1.654f, 0}, {.83f, .81f, .806f}, rgb(0x319e73), 10, 6);
        m.puff({-.288f, 2.091f, .118f}, {.598f, .651f, .601f}, rgb(0x78c855), 9, 5);
        for (float x : {-.378f, .199f})
            m.coated(Surface::Clearcoat).puff({x, 1.679f, .706f}, V(.112f), coral);
        break;
    case Tool::Flowers:
        for (int i = 0; i < 7; ++i) {
            Mesh bloom = m.local({.314f * std::sin(i * 2.69f), 0, .297f * std::cos(i * 2.69f)});
            bloom.puff({0, .107f, 0}, {.171f, .173f, .16f}, rgb(0x5aba76));
            for (int j = 0; j < 5; ++j)
                bloom.local({0, .25f, 0}, yaw(2 * pi * j / 5))
                    .puff({0, .015f, .081f}, {.063f, .049f, .093f}, i % 2 ? coral : cream, 6, 4);
            bloom.puff({0, .329f, 0}, V(.06f), gold);
        }
        break;
    default:
        return;
    }
    // All placement, picking and catalog rendering use the same measured envelope.
    // Anchor the assembled model on the floor, including any overhanging handles.
    const auto inv = glm::transpose(m.axes);
    V low{100.f}, high{-100.f};
    for (auto i = first; i < m.out.size(); ++i) {
        V local = inv * (m.out[i].pos - m.origin);
        low = glm::min(low, local);
        high = glm::max(high, local);
    }
    V scale = V{size.x, size.y, size.z} / (high - low);
    V center = (high + low) * .5f;
    center.y = low.y;
    for (auto i = first; i < m.out.size(); ++i) {
        auto& v = m.out[i];
        v.pos = m.origin + m.axes * ((inv * (v.pos - m.origin) - center) * scale);
        if (glm::dot(v.normal, v.normal) > .001f)
            v.normal = glm::normalize(m.axes * ((inv * v.normal) / scale));
    }
}

Mesh atObject(Mesh m, const Object& item) {
    Cell center = centerOf(item);
    return m.local({center.x, metric::floorY, center.z}, yaw(rotationRadians(item.rotation)));
}

void snores(Mesh m, V head, float angle, float time) {
    // Face the camera even when the player spins the room.
    const glm::mat3 pitch{{1, 0, 0}, {0, .8f, -.6f}, {0, .6f, .8f}};
    Mesh letters = m.local(head, yaw(angle) * pitch);
    for (int i = 0; i < 3; ++i) {
        float phase = std::fmod(time * .39f + i / 3.f, 1.f);
        float r = .051f + .048f * phase;
        Mesh z = letters.local({.135f + .32f * phase, .341f + .698f * phase, .196f}, tilt(-.22f));
        for (int layer = 0; layer < 2; ++layer) {
            float width = layer ? .018f : .034f;
            float depth = .014f * layer;
            V color = layer ? white : ink;
            for (float h : {-r, r})
                z.panel({0, h, depth}, {r + width, 0, 0}, {0, width, 0}, color);
            z.panel({0, 0, depth}, {r, r, 0}, {-width * .78f, width * .78f, 0}, color);
        }
    }
}

// Bedding, water and other effects around a resident using an item.
void performActivity(Mesh m, Mesh standing, const Object& item, const SceneOptions& view) {
    Mesh model = atObject(m, item);
    const float time = view.seconds;
    switch (item.type) {
    case Tool::Bed: {
        float breath = .013f * std::sin(time * 2.6f);
        model.surface = Surface::Cloth;
        model.softBox({.318f, .705f + breath, 0}, {1.249f, .354f, .886f}, teal, .11f);
        model.softBox({-.231f, .712f + breath, 0}, {.153f, .368f, .914f}, sky, .065f);
        for (float x : {.568f, .674f})
            model.softBox({x, .881f + breath, 0}, {.047f, .008f, .702f}, cream, .003f);
        snores(m, model.origin + model.axes * V{-.561f, 1.164f, 0}, view.cameraYaw, time);
        break;
    }
    case Tool::Shower:
        for (int i = 0; i < 14; ++i) {
            float phase = std::fmod(time * .55f + i * .351f, 1.f);
            float azimuth = 2.4f * i + phase;
            V center{.41f * std::sin(azimuth), .46f + 1.986f * phase, .403f * std::cos(azimuth)};
            float r = .05f + .061f * phase;
            model.puff(center, V(r), i % 2 ? sky : white, 7, 4);
            model.puff(center + V{0, r * .74f, r * .45f}, V(r * .32f), white, 6, 3);
        }
        break;
    case Tool::Plant:
        for (int i = 0; i < 6; ++i) {
            float t = std::fmod(time * 1.9f + i / 6.f, 1.f);
            standing.puff({.034f * std::sin(4 * i + t), 1.246f - .686f * t * t, .766f + t * .219f},
                          {.028f, .047f, .028f}, sky, 6, 3);
        }
        break;
    default:
        break;
    }
}

Mesh atWall(Mesh m, Wall w) {
    Cell end = wallEnd(w);
    V middle{(w.at.x + end.x) * .5f, 0, (w.at.z + end.z) * .5f};
    return m.local(middle, yaw(-std::atan2(end.z - w.at.z, end.x - w.at.x)));
}

constexpr V paints[]{rgb(0xffe3b6), rgb(0xffbbc6), rgb(0xa8e4ce), rgb(0xb2d9ff)};
constexpr V finishes[]{rgb(0xffd59a), rgb(0xb47254), rgb(0xf5f4de), rgb(0x77c8c6)};
constexpr V grounds[]{rgb(0x75ba69), rgb(0xf8d797), rgb(0xc5805b), rgb(0xb3b3b8)};
constexpr Surface finishSurfaces[]{Surface::Floor, Surface::Floor, Surface::Tile, Surface::Tile};
constexpr Surface groundSurfaces[]{Surface::Turf, Surface::Sand, Surface::Brick, Surface::Paving};

using metric::cutHeight;
using metric::halfWallHeight;
using metric::wallHeight;
constexpr float trimDepth = .172f, windowJamb = .076f, doorJamb = (1 - metric::doorWidth) * .5f;

struct WallEnd {
    struct Side {
        V offset; // In half-thicknesses, shared by the two faces meeting here.
        bool cap = true;
    };
    V center;
    Side left, right;
};

V wallPoint(Cell p) {
    return {p.x, 0, p.z};
}

// For equal widths the offset-line intersection lies 1/sin(angle/2)
// half-widths along the bisector. Limit it to four, as in Stories Engine.
V miter(const WallRay& a, const WallRay& b, const std::vector<Wall>& walls, float halfWidth) {
    const V d = wallPoint(a.to) - wallPoint(a.from), e = wallPoint(b.to) - wallPoint(b.from);
    const V dir = glm::normalize(d);
    const V bisector = glm::cross(glm::normalize(e) - dir, up);
    const float span = glm::length(bisector);
    if (span < .00001f) return dir;
    const V unit = bisector / span;
    float reach = std::min(4.f, 2.f / span);
    // Two inside corners must never trim past each other on a short arc chord.
    const float along = glm::dot(unit, dir);
    if (along > 0.f) {
        float inset = .49f * std::min(glm::length(d), glm::length(e)) / halfWidth;
        // Stop before the square, inner edge of either jamb. Limit both
        // incident faces together so their vertices still coincide.
        for (Tool type : {walls[a.wall].type, walls[b.wall].type}) {
            if (type == Tool::Window) inset = std::min(inset, .99f * windowJamb / .0625f);
            if (type == Tool::Door) inset = std::min(inset, .99f * doorJamb / .082f);
        }
        reach = std::min(reach, inset / along);
    }
    return unit * reach;
}

// Intersect the facing sides of consecutive rays, so a T or four-way
// join gets one shared corner per sector.
std::vector<WallEnd> wallEnds(const std::vector<WallRay>& rays, const std::vector<Wall>& walls,
                              float halfWidth) {
    std::vector<WallEnd> ends(rays.size());
    for (int i = 0; i < int(rays.size()); ++i) {
        const auto& ray = rays[i];
        auto& end = ends[i];
        end.center = wallPoint(ray.from);
        const int j = ray.clockwise;
        if (j == i) {
            end.left.offset = glm::cross(glm::normalize(wallPoint(ray.to) - end.center), up);
            end.right.offset = -end.left.offset;
        } else
            end.right = ends[j].left = {miter(ray, rays[j], walls, halfWidth), false};
    }
    return ends;
}

// Sweep each half separately through the node. A single quad across both
// faces would leave a triangular hole between three or more incident walls.
void wallBand(Mesh m, const WallEnd& a, const WallEnd& b, float y, float height, float depth, V color) {
    const V bottom = up * (y - height * .5f), rise = up * height;
    auto half = [&](const WallEnd& start, const WallEnd& end) {
        const V p = start.center + bottom, q = end.center + bottom;
        const V l = p + start.left.offset * (depth * .5f), r = q + end.right.offset * (depth * .5f);
        m.quad(p + rise, l + rise, r + rise, q + rise, color, up);
        m.quad(p, q, r, l, color, -up);
        auto face = [&](V from, V to) {
            V n = glm::cross(to - from, up);
            if (glm::dot(n, n) > 1.e-12f) m.quad(from, to, to + rise, from + rise, color, glm::normalize(n));
        };
        face(l, r);
        if (start.left.cap) face(p, l);
        if (end.right.cap) face(r, q);
    };
    half(a, b);
    half(b, a);
}

void wall(Mesh world, const WallEnd& a, const WallEnd& b, const Wall& w, float height, bool night) {
    const Tool type = w.type;
    const int finish = w.finish;
    const V trim = rgb(0x945953);
    V plaster = paints[finish];
    const bool low = height == cutHeight;
    Mesh m = atWall(world, w);
    // Only the outer edge of each jamb follows the corner. The opening and
    // its fittings stay square and keep their original width.
    auto jambs = [&](Mesh mesh, float width, float y, float h, float depth, V color) {
        const V d = glm::normalize(b.center - a.center), n = glm::cross(d, up);
        wallBand(mesh, a, {a.center + d * width, {-n}, {n}}, y, h, depth, color);
        wallBand(mesh, {b.center - d * width, {n}, {-n}}, b, y, h, depth, color);
    };
    if (low && type == Tool::Door) {
        // A visible break in the cutaway wall and a brass threshold mark the passage.
        m.coated(Surface::Metal).box({0, .037f, 0}, {.95f, .044f, .246f}, gold);
        world.surface = Surface::Painted;
        jambs(world, .1425f, .198f, .39f, .207f, teal);
        jambs(world, .1545f, .393f, .057f, .228f, cream);
        return;
    }
    if (type != Tool::Door) {
        auto paint = world.coated(Surface::Plaster);
        if (type == Tool::Window && !low) {
            wallBand(paint, a, b, .405f, .81f, .125f, plaster);
            wallBand(paint, a, b, 2.14f, .53f, .125f, plaster);
            jambs(paint, windowJamb, 1.342f, 1.066f, .125f, plaster);
        } else
            wallBand(paint, a, b, height * .5f, height, .125f, plaster);
    }
    world.surface = m.surface = Surface::Painted;
    if (low) {
        wallBand(world, a, b, height, metric::cutTrimHeight, .163f,
                 type == Tool::Window ? sky
                 : finish             ? plaster
                                      : trim);
        return;
    }
    if (type == Tool::Window) {
        for (float sign : {-1.f, 1.f}) {
            m.coated(Surface::Oak).box({sign * .407f, 1.351f, 0}, {.071f, 1.108f, .18f}, wood);
            m.coated(Surface::Oak).box({0, 1.351f + sign * .508f, 0}, {.777f, .057f, .19f}, wood);
        }
        Mesh pane = m.coated(Surface::Glass);
        pane.alpha *= .16f;
        pane.panel({0, 1.351f, 0}, {.384f, 0, 0}, {0, .486f, 0}, sky, {0, 0, 1});
        m.box({0, 1.351f, 0}, {.044f, 1.062f, .207f}, cream);
        m.box({0, 1.351f, 0}, {.793f, .045f, .207f}, cream);
        m.box({0, .805f, 0}, {.966f, .082f, .267f}, cream);
    }
    if (type == Tool::Door) {
        constexpr float lintel = metric::doorHeight + .051f;
        wallBand(world.coated(Surface::Plaster), a, b, (height + lintel) * .5f, height - lintel, .125f,
                 plaster);
        jambs(world, doorJamb, lintel * .5f, lintel, .164f, trim);
        wallBand(world.coated(Surface::Oak), a, b, lintel, .102f, .192f, wood);
        m.softBox({0, (metric::doorHeight + .02f) * .5f, 0},
                  {metric::doorWidth, metric::doorHeight - .02f, .075f}, teal, .015f);
        for (float z : {-.05f, .05f})
            for (float x : {-.16f, .16f})
                m.softBox({x, .53f, z}, {.285f, .69f, .032f}, teal * .89f, .012f);
        m.coated(Surface::Clearcoat).box({0, 1.471f, 0}, {.522f, .562f, .119f}, night ? gold : sky);
        for (float z : {-.083f, .083f})
            m.coated(Surface::Metal).puff({.261f, .92f, z}, V(.06f), gold);
    }
    wallBand(world, a, b, height, metric::trimHeight, trimDepth, trim);
}

void drawWalls(Mesh m, const House& house, const SceneOptions& view, bool night) {
    const auto& walls = house.walls;
    std::vector<float> heights;
    heights.reserve(walls.size());
    for (auto& w : walls) {
        heights.push_back(cutawayWall(w, house, view) ? cutHeight
                          : w.type == Tool::HalfWall  ? halfWallHeight
                                                      : wallHeight);
        if (w.type != Tool::Fence) continue;
        auto frame = atWall(m, w);
        const auto first = m.out.size();
        for (float h : {.269f, .623f})
            frame.box({0, h, 0}, {1, .115f, .067f}, wood);
        for (int j = 0; j < 4; ++j) {
            float x = -.375f + .25f * j;
            frame.coated(Surface::Oak).box({x, .412f, .04f}, {.16f, .824f, .082f}, paints[w.finish]);
            frame.coated(Surface::Painted)
                .box({x, metric::fenceHeight - .0235f, .04f}, {.178f, .047f, .107f}, cream);
        }
        if (w.length != 1.f) reshape(frame, first, {w.length, 1, 1});
    }
    auto rays = wallGraph(walls, true);
    auto ends = wallEnds(rays, walls, trimDepth * .5f);
    auto door = [&](int i) { return walls[rays[i].wall].type == Tool::Door; };
    auto height = [&](int i) { return heights[rays[i].wall]; };
    for (int i = 0; i < int(rays.size()); ++i) {
        int j = rays[i].clockwise;
        if (door(i) || door(j)) ends[i].right.cap = ends[j].left.cap = true;
    }
    for (int i = 0; i < int(rays.size()); i += 2)
        if (!door(i)) wallBand(m, ends[i], ends[i + 1], .069f, .125f, .144f, wood);

    // Above a lower branch, continue the two taller faces across the joint.
    // Keep the original baseboard join and close exposed ends at each step.
    for (int i = 0; i < int(rays.size()); ++i) {
        int j = rays[i].clockwise;
        if (height(i) != height(j)) ends[i].right.cap = ends[j].left.cap = true;
    }
    for (float level : {halfWallHeight, wallHeight}) {
        for (int i = 0; i < int(rays.size()); ++i) {
            int j = rays[i].clockwise;
            if (height(i) < level || height(j) >= level) continue;
            do {
                j = rays[j].clockwise;
            } while (height(j) < level);
            if (j != i)
                ends[i].right = ends[j].left = {miter(rays[i], rays[j], walls, trimDepth * .5f),
                                                door(i) || door(j) || height(i) != height(j)};
        }
    }
    for (int i = 0; i < int(rays.size()); i += 2) {
        int index = rays[i].wall;
        wall(m, ends[i], ends[i + 1], walls[index], heights[index], night);
    }
}

struct Palette {
    V grass, lawn, leaf, crown, roof;
};
constexpr Palette districts[] = {{rgb(0x88ae76), rgb(0x7bb979), rgb(0x447b59), rgb(0x91b65c), rgb(0x527f8c)},
                                 {rgb(0xb2ae6c), rgb(0x96b775), rgb(0xa74d37), rgb(0xea9e3c), rgb(0x975244)},
                                 {rgb(0x83ad86), rgb(0x86c789), rgb(0xd38791), rgb(0xffc7cc), rgb(0x626582)}};

// Stable scatter, independent of frame count or any simulation random stream.
struct Scatter {
    std::uint32_t seed;
    float unit() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) * (1.f / 16777216.f);
    }
};

constexpr float broadleafHeight = 3.42f;
// Nested layers share cluster centers between distance levels, as in NPR's BakedFoliage.
void tree(Mesh m, const Palette& p, float k, bool pine, float crownRadius = 0) {
    auto bark = m.coated(Surface::Bark);
    bark.ring({0, crownRadius ? 0.f : -.04f, 0}, .17f * k, .17f * k, wood * .83f, 10, 2.46f * k, .36f);
    for (int i = 0; i < 5; i++) {
        float a = i * 2.4f;
        bark.stem(V(0, .81f + .18f * i, 0) * k, V(.65f * std::sin(a), 1.72f + i * .18f, .65f * std::cos(a)) * k,
                  .091f * k, wood * .81f, .34f);
    }
    // Include the shader-expanded leaf radius in the planted tree's bounds.
    constexpr float maxSpread = 1.28f, maxDiameter = .69f + .14f;
    const float canopy = crownRadius ? crownRadius / (maxSpread + maxDiameter * .5f) : k;
    auto card = [&](V center, float diameter, float tint, int tier) {
        V normal = glm::normalize(V(center.x, .65f + (center.y - 2.f) * .63f, center.z));
        V pigment = pine ? glm::mix(rgb(0x1b6460), rgb(0x75b571), tint) : glm::mix(p.leaf, p.crown, tint);
        center *= V(canopy, k, canopy);
        diameter *= canopy;
        if (crownRadius) center.y = std::min(center.y, broadleafHeight * k - diameter * .5f);
        auto v = m.vertex(center, pigment, normal);
        v.surface = Surface::Leaves;
        // The shader expands the center to a camera-facing quad. Pack the level in the integer part.
        v.texture = -(tier * 8.f + diameter);
        for (glm::vec2 uv :
             {glm::vec2(-.5f, -.5f), {.5f, -.5f}, {.5f, .5f}, {.5f, .5f}, {-.5f, .5f}, {-.5f, -.5f}}) {
            v.uv = uv;
            m.out.push_back(v);
        }
    };
    for (int i = 0; i < 38; i++) {
        float t = std::fmod(.5f + i * .618034f, 1.f), a = i * 2.39996f;
        float spread = pine ? .83f * (1 - t) : .74f * std::sin(pi * t);
        float y = pine ? 1.17f + 2.61f * t : 1.60f + 1.51f * t;
        card({spread * std::cos(a), y, spread * std::sin(a)}, pine ? 1.52f - .68f * t : 1.61f, t,
             i < 4    ? 2
             : i < 12 ? 1
                      : 0);
    }
    for (int i = 0; i < 64; i++) {
        float t = std::fmod(.5f + .5698403f * i, 1.f), a = 2 * pi * (.21f + .7548777f * i);
        float spread = pine ? 1.25f * (1.f - t) + .12f : maxSpread * std::sqrt(1.f - (2 * t - 1) * (2 * t - 1));
        float y = pine ? 1.21f + 2.72f * t : glm::mix(1.27f, broadleafHeight, t);
        card({spread * std::cos(a), y, spread * std::sin(a)},
             .69f + .14f * std::sin(i * 2.71f), glm::clamp(.16f + .79f * t + .14f * std::sin(a), 0.f, 1.f),
             i < 16 ? 1 : 0);
    }
}

// Rasterize the editable footprint once per patch. Each open patch may hold one tuft of fat blades,
// and tufts gather in drifts that leave the painted ground visible between them.
void meadow(Mesh m, const Game& game, V color, int blades, const std::vector<FloorStrip>& floors) {
    if (blades <= 0) return;
    constexpr int density = 4;
    const int cells = game.size() * density;
    std::vector<unsigned char> blocked(cells * cells);
    auto mask = [&](Cell a, Cell b, float pad, auto covered) {
        const int x0 = std::max(0, int((std::min(a.x, b.x) - pad) * density));
        const int z0 = std::max(0, int((std::min(a.z, b.z) - pad) * density));
        for (int z = z0; z < cells && z < (std::max(a.z, b.z) + pad) * density; z++)
            for (int x = x0; x < cells && x < (std::max(a.x, b.x) + pad) * density; x++)
                if (covered(Cell{(x + .5f) / density, (z + .5f) / density})) blocked[z * cells + x] = 1;
    };
    auto rectangle = [&](Cell a, float w, float d) {
        mask(a, {a.x + w, a.z + d}, .05f, [](Cell) { return true; });
    };
    for (auto& s : floors)
        mask({std::min(s.a.x, s.d.x), s.a.z}, {std::max(s.b.x, s.c.x), s.c.z}, .05f,
             [&](Cell p) { return s.includes(p); });
    for (auto c : game.house.floors)
        rectangle(c, 1, 1);
    for (auto c : game.house.surfaces)
        if (c.type != Tool::Ground || c.finish) rectangle(c.at, 1, 1);
    for (auto r : game.house.regions)
        if (r.type != Tool::Ground || r.finish) rectangle(r.at, r.width, r.depth);
    for (const auto& obj : game.house.objects) {
        auto c = centerOf(obj);
        auto dim = objectSize(obj.type);
        float radius = .5f * std::hypot(dim.x, dim.z);
        mask(c, c, radius + .1f, [&](Cell p) { return contains(obj, p); });
    }
    for (const auto& wall : game.house.walls) {
        auto a = wall.at, b = wallEnd(wall);
        mask(a, b, .24f, [&](Cell p) {
            glm::vec2 edge(b.x - a.x, b.z - a.z), d(p.x - a.x, p.z - a.z);
            return glm::length(d - edge * glm::clamp(glm::dot(d, edge) / glm::dot(edge, edge), 0.f, 1.f)) <
                   .24f;
        });
    }
    for (int z = 0; z < cells; z++)
        for (int x = 0; x < cells; x++) {
            if (blocked[z * cells + x]) continue;
            Scatter rng{(unsigned(x) * 198491317u) ^ (unsigned(z) * 6542989u) ^ unsigned(game.world + 17)};
            bool border = std::min({z, x, cells - z - 1, cells - x - 1}) < 2;
            const V center{(x + .2f + .6f * rng.unit()) / density, -.003f, (z + .2f + .6f * rng.unit()) / density};
            const float drift = .5f + .3f * std::sin(center.x * 1.9f + 1.3f * std::sin(center.z * 1.1f)) +
                                .2f * std::sin(center.z * 2.7f - center.x * .8f);
            if (!border && rng.unit() > drift * .62f) continue;
            for (int i = 0; i < blades; i++) {
                const V root = center + V{.045f * (rng.unit() * 2 - 1), 0, .045f * (rng.unit() * 2 - 1)};
                float h = (.7f + .4f * rng.unit()) * (border ? .14f : .065f);
                float seed = rng.unit();
                for (glm::vec2 uv : {glm::vec2(-1, 0), {1, 0}, {0, 1}})
                    m.out.push_back({root, {h, 1, 0}, {color, 1}, uv, -seed, Surface::Grass});
            }
        }
}

// Courses run parallel to the ridge. Turning one side around points V toward the eaves on both.
Mesh shingled(Mesh frame, float side, V size, V color) {
    const Mesh slope = frame.local({}, yaw(side < 0 ? pi : 0.f)).coated(Surface::Roof);
    const auto first = slope.out.size();
    slope.box({}, size, color);
    for (auto i = first; i < slope.out.size(); ++i) {
        auto& uv = slope.out[i].uv;
        const V local = glm::transpose(slope.axes) * slope.out[i].normal;
        if (std::abs(local.y) > .6f) uv = {uv.y, uv.x};
    }
    return slope;
}

void cottage(Mesh m, V roof, bool night) {
    const V pane = night ? gold : rgb(0x74b4d4);
    Mesh shade = m;
    shade.alpha = .23f;
    shade.tile({.81f, -.032f, -.72f}, 5.37f, 4.77f, ink);
    m.coated(Surface::Brick).box({0, .19f, 0}, {4.55f, .407f, 3.94f}, wood);
    constexpr float step = .16f;
    m.box({0, step * .5f, 2.297f}, {1.409f, step, .673f}, oak);
    // The porch is the floor datum for the neighbouring houses.
    Mesh house = m.local({0, step, 0});
    house.coated(Surface::Plaster).box({0, wallHeight * .5f, 0}, {4.5f, wallHeight, 3.85f}, cream);
    Mesh attic = house.local({0, wallHeight, 0});
    const Mesh trim = house.coated(Surface::Painted), glazing = house.coated(Surface::Clearcoat);
    for (float side : {-1.f, 1.f}) {
        attic.coated(Surface::Plaster)
            .tri({-2.25f, 0, 1.924f * side}, {2.25f, 0, 1.924f * side}, {0, 1.578f, 1.924f * side},
                 cream, {0, 0, side});
        shingled(attic.local({side * 1.28f, .692f, 0}, tilt(-side * .606f)), side, {3.28f, .21f, 4.391f}, roof);
        house.coated(Surface::Oak).box({side * 1.363f, .796f, 2.113f}, {1.142f, .127f, .303f}, oak);
        house.box({side * 1.363f, 1.35f, 1.971f}, {1.061f, 1.034f, .135f}, wood);
        glazing.box({side * 1.363f, 1.35f, 2.044f}, {.886f, .872f, .063f}, pane);
        trim.box({side * 1.363f, 1.35f, 2.099f}, {.062f, .966f, .052f}, cream);
        trim.box({side * 1.363f, 1.35f, 2.093f}, {1, .07f, .055f}, cream);
        glazing.box({side * 2.258f, 1.35f, 0}, {.094f, .925f, 1.01f}, pane);
    }
    attic.coated(Surface::Terracotta).box({0, 1.622f, 0}, {.281f, .193f, 4.46f}, roof * .9f);
    trim.box({0, metric::doorHeight * .5f, 1.997f}, {metric::doorWidth, metric::doorHeight, .159f}, roof);
    glazing.box({0, 1.536f, 2.103f}, {.547f, .527f, .055f}, pane);
    attic.coated(Surface::Brick).box({1.38f, .967f, -.818f}, {.591f, 1.435f, .631f}, wood);
    attic.coated(Surface::Paving).box({1.38f, 1.658f, -.818f}, {.689f, .241f, .722f}, cream);
}

constexpr float waterY = -.024f, coast = -4.85f;
void waterfront(Mesh m, float n, bool river) {
    constexpr float deckY = .107f;
    const float bank = river ? -4.2f : coast;
    const float width = river ? 6.9f : 46.f;
    const Mesh lake = m.coated(Surface::Water), beach = m.coated(Surface::Sand);
    const V deep = river ? rgb(0x116d88) : rgb(0x095f9e);
    const V sand = river ? rgb(0xf0d2b6) : rgb(0xffe0ac);

    // Each cross section follows the sand. Interpolating the bank distances keeps the
    // shallows attached to the curves, even where the river changes width.
    auto section = [&](float z) {
        float nearX = bank + .29f * std::sin(.61f * z) + .12f * std::sin(1.46f * z);
        float farX = bank - width;
        if (river) farX += .34f * std::sin(.54f * z + 1.6f) + .15f * std::sin(1.16f * z);
        float span = nearX - farX;
        auto left = lake.vertex({farX, waterY, z}, deep, up);
        auto right = lake.vertex({nearX, waterY, z}, deep, up);
        left.uv = {span, river ? 0.f : -1.f};
        right.uv = {0, river ? span : -1.f};
        return std::array{right, left};
    };
    const float halfLength = 52.f, step = .5f;
    auto last = section(n * .5f - halfLength);
    for (float z = -halfLength + step; z <= halfLength; z += step) {
        auto next = section(n * .5f + z);
        m.out.insert(m.out.end(), {last[0], last[1], next[1], last[0], next[1], next[0]});
        for (int side = 0; side < (river ? 2 : 1); ++side) {
            V a = last[side].pos, b = next[side].pos;
            V across{side ? -.74f : river ? .74f : 1.93f, 0, 0};
            beach.quad(a, b, b + across, a + across, sand, up);
        }
        last = next;
    }
    const float bridge = river ? width + 1.4f : 5.8f;
    Mesh pier = m.local({bank + .701f, deckY, n * .43f});
    int boards = int(bridge / .36f);
    for (int j = 0; j < boards; ++j)
        pier.box({-.18f - .36f * j, 0, 0}, {.35f, .188f, 1.92f}, j % 2 ? oak : oak * .94f);
    for (float side : {-1.f, 1.f}) {
        for (float x = .24f; x < bridge; x += 1.394f)
            pier.ring({-x, -.15f, side * .87f}, .107f, .107f, wood, 7, .752f);
        if (river) pier.box({-bridge * .5f, .614f, side * .869f}, {bridge, .101f, .148f}, coral);
    }
}

// Moored beside the pier. Keep the hull in the water throughout the bob.
void sailboat(Mesh m, float n, float time) {
    Mesh boat = m.local({coast - 2.759f, waterY + .084f + .037f * std::sin(time * 1.6f), n * .43f + 2.046f});
    boat.ring({0, -.138f, 0}, .864f, .431f, coral, 10, .39f, 1.17f);
    boat.ring({0, .248f, 0}, 1.061f, .511f, cream, 10, .08f);
    boat.ring({}, .042f, .042f, wood, 6, 2.141f);
    boat.tri({.054f, .66f, 0}, {.818f, .66f, 0}, {.054f, 1.982f, 0}, cream);
    boat.tri({-.054f, .66f, 0}, {-.691f, .66f, 0}, {-.054f, 1.691f, 0}, gold);
}

// Leaves and petals stay local to the treeline. Keep build cells legible.
void fallingLeaves(Mesh m, const Game& game, float time) {
    const Palette& p = districts[game.world];
    const float n = float(game.size());
    Scatter rng{500u + unsigned(game.world * 10 + game.lot)};
    for (int i = 0; i < 75; ++i) {
        float a = rng.unit() * n, b = -.46f - rng.unit() * 3.22f;
        V pos = i % 2 ? V{a, -.033f, b} : V{b, -.033f, a};
        if (i % 4 < 2) {
            float phase = std::fmod(time * (.268f + (.04f * i / 75)) + rng.unit(), 1.f);
            pos += V{.63f * std::sin(phase * 2 * pi), 2.24f * (1 - phase), .307f * std::cos(phase * 2 * pi)};
        }
        m.local(pos, yaw(1.5f * i + time * .24f) * tilt(.56f)).tile({}, .124f, .071f, i % 3 ? p.crown : p.leaf);
    }
}

void neighborhood(Mesh m, const Game& game, bool night, int blades, const std::vector<FloorStrip>& floors) {
    const Palette& p = districts[game.world];
    const float n = float(game.size());
    Scatter rng{100u + unsigned(game.world * 10 + game.lot)};
    m.coated(Surface::Turf).tile({n * .5f, -.05f, n * .5f}, 104, 104, p.grass);
    m.coated(Surface::Lawn).tile({n * .5f, 0, n * .5f}, n, n, p.lawn);
    meadow(m, game, p.lawn, blades, floors);
    for (int i = 0; i < 74; ++i) {
        float a = rng.unit() * (n + 1), b = -.384f - rng.unit() * 1.617f;
        Mesh flower = m.local(i % 2 ? V{a, 0, b} : V{b, 0, a});
        flower.puff({0, .014f, 0}, {.18f, .099f, .147f}, rgb(0x65ad63), 5, 2);
        flower.puff({.068f, .093f, 0}, {.116f, .109f, .104f}, i % 3 ? cream : gold, 5, 2);
    }
    for (int j = 0; j < 2; ++j) {
        Mesh fence = m.local({}, yaw(j ? -pi * .5f : 0.f)).coated(Surface::Oak);
        for (int i = 0; i <= n; ++i) {
            fence.box({float(i), .317f, -.307f}, {.114f, .751f, .127f}, cream);
            if (i % 4 == 0) fence.box({float(i), .711f, -.307f}, {.16f, .091f, .151f}, oak);
        }
        for (float h : {.207f, .486f})
            fence.box({n * .5f, h, -.307f}, {n, .127f, .075f}, cream);
    }

    // Corner lot, two quiet streets with inset curbs and a zebra crossing.
    constexpr float lane = 2.8f, sidewalk = 1.2f;
    const float streetCenter = n + lane + sidewalk;
    for (int j = 0; j < 2; ++j) {
        Mesh street =
            m.local(j ? V{streetCenter, 0, n * .5f} : V{n * .5f, 0, streetCenter}, yaw(j ? pi * .5f : 0.f));
        const float length = j ? 104.f : n + 2 * (lane + sidewalk);
        street.coated(Surface::Paving).tile({0, -.042f, 0}, length, 2 * (lane + sidewalk), rgb(0xe0d1bf));
        street.coated(Surface::Asphalt).tile({0, -.033f + j * .003f, 0}, length, 2 * lane, rgb(0x717986));
        for (float side : {-1.f, 1.f})
            street.tile({0, -.025f, side * (lane - .06f)}, length, .12f, cream);
        for (float x = -n * .5f - 3; x <= n * .5f; x += 2.179f)
            street.tile({x, -.022f, 0}, 1.087f, .094f, cream);
    }
    // Keep the junction clear of the overlapping road markings.
    m.coated(Surface::Asphalt).tile({streetCenter, -.023f, streetCenter}, 2 * lane, 2 * lane, rgb(0x717986));
    for (int j = -4; j <= 4; ++j)
        m.tile({n, -.018f, streetCenter + .57f * j}, 1.6f, .28f, white);

    if (game.world != 1) waterfront(m, n, game.world == 2);
    for (int i = 0; i < 5; ++i) {
        float x = i * 6.829f - 1.f;
        V roof = i % 3 == 0 ? p.roof : (i % 3 == 1 ? coral : rgb(0x5984aa));
        cottage(m.local({x, 0, -7.219f}), roof, night);
        tree(m.local({x + 3.39f, 0, -4.347f}), p, .911f + .4f * rng.unit(), game.world == 1 && i % 2);
        if (game.world == 1) tree(m.local({-5.f - rng.unit() * 2, 0, x}), p, 1.42f, i % 2 != 0);
        if (i < 3) cottage(m.local({n + 11.733f, 0, 2.329f + 7.107f * i}, yaw(-pi * .5f)), roof, night);
    }
    for (float t = 1.f; t < n + 2; t += 4.54f) {
        tree(m.local({t, 0, n + 9.883f}), p, 1.07f, game.world == 1);
        tree(m.local({n + 8.55f, 0, t}), p, .89f, game.world == 1);
    }
    // Framing trees leave the lot edges unobstructed from the initial view.
    for (V pos :
         {V{-2.319f, 0, 1.312f}, V{-1.881f, 0, n - 1.938f}, V{n - 2.012f, 0, -2.053f}, V{3.14f, 0, -2.421f}})
        tree(m.local(pos), p, .882f + .238f * rng.unit(), false);
    for (int j = 0; j < 11; ++j) {
        float x = j % 2 ? n + .29f : -1.28f;
        float z = j % 2 ? j * .807f : n - j * .817f;
        for (int i = 0; i < 5; ++i)
            m.coated(Surface::Hedge)
                .puff({x + .123f * std::sin(i * 2.f), .171f + .076f * std::cos(i * 2.f), z - .403f + .2f * i},
                   {.279f, .247f, .304f}, glm::mix(rgb(0x48815d), rgb(0x92ac69), i * .162f), 7);
    }

    Mesh mailbox = m.local({.615f, 0, n + .67f});
    mailbox.ring({0, -.047f, 0}, .081f, .081f, wood, 7, .776f);
    mailbox.coated(Surface::Clearcoat).box({0, .859f, 0}, {.43f, .308f, .58f}, coral);
    mailbox.coated(Surface::Clearcoat).puff({0, .979f, 0}, {.233f, .193f, .31f}, coral);
    mailbox.box({0, .911f, .294f}, {.258f, .038f, .025f}, ink);
    mailbox.box({.22f, 1.04f, 0}, {.037f, .343f, .056f}, cream);
    mailbox.box({.22f, 1.177f, .07f}, {.049f, .095f, .207f}, gold);
}

void outline(Mesh m, V p, float w, float d, V color, float thickness) {
    for (float side : {-1.f, 1.f}) {
        m.tile(p + V{side * w * .5f, 0, 0}, thickness, d + thickness, color);
        m.tile(p + V{0, 0, side * d * .5f}, w, thickness, color);
    }
}

void runner(Mesh model, const House& house, const Object& item) {
    // Sample the rug in object space, including its outer corners. A rug should
    // not protrude past a room or reach through an angled wall.
    for (float x : {-.925f, 0.f, .925f}) {
        for (float z : {.55f, 1.22f}) {
            V p = model.origin + model.axes * V{x, 0, z};
            Cell point{p.x, p.z}, cell{std::floor(p.x), std::floor(p.z)};
            if (house.objectAt(house.metric ? point : cell)) return;
            bool floor = std::find(house.floors.begin(), house.floors.end(), cell) != house.floors.end();
            for (const auto& region : house.regions)
                if ((region.type == Tool::Room || region.type == Tool::Floor) && contains(region, point))
                    floor = true;
            if (!floor) return;
            for (const auto& wall : house.walls)
                if (obstructs(wall, centerOf(item), point)) return;
        }
    }
    V color = item.type == Tool::Bed ? rgb(0x65b7ae) : rgb(0xffaa51);
    model.surface = Surface::Cloth;
    model.tile({0, .002f, .811f}, 1.863f, .834f, cream);
    model.tile({0, .003f, .811f}, 1.772f, .737f, color);
    for (float x : {-.754f, 0.f, .754f}) {
        Mesh motif = model.local({x, .004f, .821f}, yaw(pi * .25f));
        motif.tile({}, .17f, .17f, cream);
        motif.tile({0, .001f, 0}, .086f, .086f, color);
    }
    for (float z : {.547f, 1.091f})
        model.tile({0, .004f, z}, 1.77f, .039f, cream);
}

void roof(Mesh m, const Game& game) {
    auto gable = [&](float x, float z, float width, float depth) {
        V color = districts[game.world].roof;
        float half = width * .5f, rise = std::min(half * .54f, 2.4f), slope = std::atan2(rise, half);
        Mesh cap = m.local({x + half, wallHeight + .01f, z + depth * .5f});
        for (float s : {-1.f, 1.f}) {
            float end = depth * .5f * s;
            cap.coated(Surface::Plaster).tri({-half, 0, end}, {half, 0, end}, {0, rise, end}, cream, {0, 0, s});
            float length = std::hypot(half, rise) + .363f;
            Mesh side = shingled(cap.local({s * half * .5f, rise * .5f, 0}, tilt(-s * slope)), s,
                                 {length, .157f, depth + .551f}, color);
            side.coated(Surface::Painted).box({length * .5f, 0, 0}, {.108f, .185f, depth + .584f}, cream);
        }
        cap.coated(Surface::Terracotta).box({0, rise + .074f, 0}, {.248f, .168f, depth + .591f}, color * .76f);
    };
    for (const auto& r : game.house.regions)
        if (r.type == Tool::Room) gable(r.at.x, r.at.z, r.width, r.depth);
    if (game.house.floors.empty()) return;
    // Flood from outside across unsealed edges. This leaves patios, gardens
    // and rooms with unfinished walls open even when they have flooring.
    int stride = game.size() + 2;
    std::vector<bool> exposed(stride * stride);
    exposed[0] = true;
    std::vector<Cell> queue{{-1, -1}};
    auto index = [stride](Cell c) { return int(c.z + 1) * stride + int(c.x + 1); };
    constexpr Cell offsets[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    for (size_t i = 0; i < queue.size(); ++i) {
        Cell c = queue[i];
        for (int side = 0; side < 4; ++side) {
            Cell next{c.x + offsets[side].x, c.z + offsets[side].z};
            if (next.x < -1 || next.z < -1 || next.x > stride - 2 || next.z > stride - 2 ||
                exposed[index(next)])
                continue;
            auto w = game.house.wallAt(c, side);
            if (w && w->type != Tool::HalfWall && w->type != Tool::Fence) continue;
            exposed[index(next)] = true;
            queue.push_back(next);
        }
    }
    for (int z = 0; z < game.size(); ++z)
        for (int x = 0; x < game.size(); ++x) {
            if (exposed[index({x, z})]) continue;
            int width = 1, depth = 1;
            while (!exposed[index({x + width, z})])
                ++width;
            auto fullRow = [&]() {
                for (int j = 0; j < width; ++j)
                    if (exposed[index({x + j, z + depth})]) return false;
                return true;
            };
            while (fullRow())
                ++depth;
            for (int j = 0; j < width; ++j)
                for (int k = 0; k < depth; ++k)
                    exposed[index({x + j, z + k})] = true;
            gable(float(x), float(z), float(width), float(depth));
        }
}

void region(Mesh m, const Region& r, float layer) {
    float w = r.width, d = r.depth;
    V center{r.at.x + w * .5f, .009f + layer, r.at.z + d * .5f};
    if (r.type == Tool::Ground) {
        center.y = .004f + layer;
        m.coated(groundSurfaces[r.finish]).tile(center, w, d, grounds[r.finish]);
    } else if (r.type == Tool::Pool) {
        m.coated(Surface::Water).tile(center, w, d, poolBlue);
        outline(m.coated(Surface::Paving), center + up * .01f, w, d, cream, .099f);
    } else {
        V color = finishes[r.finish];
        m.coated(finishSurfaces[r.finish]).tile(center, w, d, color);
    }
}

void lot(Mesh m, const Game& g, const SceneOptions& view, const std::vector<FloorStrip>& floors) {
    const float n = float(g.size());
    for (auto& s : floors) {
        auto at = [](Cell p) { return V(p.x, .007f, p.z); };
        m.coated(Surface::Floor).quad(at(s.a), at(s.d), at(s.c), at(s.b), finishes[0], up);
    }
    for (auto s : g.house.surfaces) {
        V p{s.at.x + .5f, .004f, s.at.z + .5f};
        if (s.type == Tool::Ground) {
            m.coated(groundSurfaces[s.finish]).tile(p, 1, 1, grounds[s.finish]);
        } else if (s.type == Tool::Pool) {
            m.coated(Surface::Water).tile(p + V{0, .002f, 0}, 1, 1, poolBlue);
            for (int a : {-1, 1}) {
                if (!g.house.poolAt({s.at.x + a, s.at.z}))
                    m.coated(Surface::Paving).box(p + V{a * .446f, .036f, 0}, {.113f, .101f, 1}, cream);
                if (!g.house.poolAt({s.at.x, s.at.z + a}))
                    m.coated(Surface::Paving).box(p + V{0, .036f, a * .446f}, {1, .101f, .113f}, cream);
            }
        }
    }
    for (Cell cell : g.house.floors) {
        V p{cell.x + .5f, .007f, cell.z + .5f};
        int finish = g.house.floorFinish(cell);
        V color = finishes[finish];
        m.coated(finishSurfaces[finish]).tile(p, 1, 1, color);
    }
    float layer = 0;
    for (const auto& r : g.house.regions) {
        layer += .002f / (g.house.regions.size() + 1);
        region(m, r, layer);
    }
    if (view.building && !view.hideGrid) {
        Mesh grid = m;
        grid.alpha = .54f;
        for (int i = 0; i <= n; ++i) {
            grid.tile({float(i), .018f, n * .5f}, .025f, n, white);
            grid.tile({n * .5f, .018f, float(i)}, n, .025f, white);
        }
    }
    outline(m, {n * .5f, .016f, n * .5f}, n, n, cream, .065f);
    if (view.fullWalls && view.roof) roof(m, g);
    for (const auto& item : g.house.objects) {
        Mesh model = atObject(m, item);
        if (!view.building && (item.type == Tool::Bed || item.type == Tool::Sofa)) runner(model, g.house, item);
        if (item.type == Tool::Tree) {
            const auto size = objectSize(item.type);
            tree(model, districts[g.world], size.y / broadleafHeight, false, size.x * .5f);
        } else
            furniture(model, item.type);
    }
}

void wallPreview(Mesh m, const std::vector<Wall>& walls, int previewCount, float y, float height, float depth,
                 V color) {
    auto rays = wallGraph(walls, true);
    auto ends = wallEnds(rays, walls, depth * .5f);
    // Existing walls shape the ends of a chain without receiving its tint.
    for (int i = 0; i < int(rays.size()); ++i) {
        int j = rays[i].clockwise;
        if ((rays[i].wall < previewCount) != (rays[j].wall < previewCount))
            ends[i].right.cap = ends[j].left.cap = true;
    }
    for (size_t i = 0; i < rays.size(); i += 2)
        if (rays[i].wall < previewCount) wallBand(m, ends[i], ends[i + 1], y, height, depth, color);
}

void highlight(Mesh m, const Game& g, const SceneOptions& view) {
    if (view.showHandles) {
        for (auto& w : g.house.walls)
            for (auto c : {w.at, wallEnd(w)})
                m.coated(Surface::Emissive).puff({c.x, .125f, c.z}, V(.125f), gold, 8, 4);
    }
    const auto& hover = view.hover;
    const auto* item = hover ? g.house.objectAt(*hover) : nullptr;
    if (!view.preview || (view.preview->tool == Tool::Sell && item)) {
        // Live mode never marks the ground. Only the item under the pointer is outlined.
        if (!hover || (!view.building && !item)) return;
        if (item) {
            auto d = objectSize(item->type);
            outline(atObject(m, *item), {0, .022f, 0}, d.x, d.z, view.preview ? coral : gold, .045f);
        } else {
            const float offset = g.house.metric ? 0.f : .5f;
            Cell p{hover->x + offset, hover->z + offset};
            outline(m, {p.x, .034f, p.z}, .48f, .48f, white, .036f);
        }
        return;
    }
    const Plan& plan = *view.preview;
    auto tool = plan.tool;
    int finish = std::clamp(plan.rotation, 0, 3);
    V color = !view.valid || tool == Tool::Sell ? rgb(0xf94a50) : rgb(0x038c80);
    if (plan.editCorner) {
        wallPreview(m, view.editedWalls, int(view.editedWalls.size()), .18f, .075f, .16f, color);
        for (auto& w : view.editedWalls)
            if (w.type == Tool::Fence) atWall(m, w).box({0, .18f, 0}, {w.length, .075f, .16f}, color);
        m.stem({plan.start.x, .16f, plan.start.z}, {plan.end.x, .16f, plan.end.z}, .027f, color);
        return;
    }
    if (plan.onGrid && (tool == Tool::Wall || tool == Tool::Room || tool == Tool::HalfWall ||
                        tool == Tool::Fence || tool == Tool::Curve)) {
        for (auto p : {plan.start, plan.end})
            m.coated(Surface::Emissive).puff({p.x, .09f, p.z}, V(.095f), color, 8, 4);
        if (plan.start == plan.end) return;
    } else if (plan.free && (tool == Tool::Wall || tool == Tool::Room || tool == Tool::Curve)) {
        for (auto& w : g.house.walls)
            for (auto c : {w.at, wallEnd(w)})
                if ((std::abs(c.x - plan.end.x) < .001f || std::abs(c.z - plan.end.z) < .001f) &&
                    std::hypot(c.x - plan.end.x, c.z - plan.end.z) > .08f)
                    m.stem({c.x, .06f, c.z}, {plan.end.x, .06f, plan.end.z}, .011f, gold);
    }
    auto spans = plan.free ? freeEdges(plan) : edges(plan);
    if (tool == Tool::Room || tool == Tool::Wall || tool == Tool::HalfWall || tool == Tool::Curve) {
        const int count = int(spans.size());
        spans.insert(spans.end(), g.house.walls.begin(), g.house.walls.end());
        wallPreview(m, spans, count, .151f, .291f, .228f, color);
        spans.clear();
    }
    if (plan.free &&
        (tool == Tool::WallPaint || tool == Tool::Window || tool == Tool::Door || tool == Tool::Sell)) {
        float best = .32f;
        for (const auto& wall : g.house.walls) {
            auto frame = atWall(m, wall);
            auto rel = glm::transpose(frame.axes) * (V{plan.start.x, 0, plan.start.z} - frame.origin);
            float d = std::hypot(rel.z, std::max(0.f, std::abs(rel.x) - wall.length * .5f));
            if (d >= best) continue;
            Wall sample = wallSection(wall, plan);
            sample.type = tool;
            spans = {sample};
            best = d;
        }
        if (spans.empty()) outline(m, {plan.start.x, .028f, plan.start.z}, .27f, .27f, color, .04f);
    }
    for (Wall edge : spans) {
        auto cursor = atWall(m, edge);
        cursor.box({0, .151f, 0}, {std::max(.024f, edge.length), .291f, .228f}, color);
        if (edge.type == Tool::WallPaint && view.valid) {
            cursor.alpha = .72f;
            for (float z : {-.116f, .116f})
                cursor.panel({0, 1.206f, z}, {edge.length * .5f, 0, 0}, {0, 1.198f, 0}, paints[finish]);
        }
        if (edge.type == Tool::Door || edge.type == Tool::Window) {
            const bool window = edge.type == Tool::Window;
            const float h = window ? .524f : metric::doorHeight * .5f;
            const float halfWidth = window ? .418f : metric::doorWidth * .5f;
            for (float z : {-.132f, .132f})
                cursor.panel({0, window ? 1.32f : h, z}, {halfWidth, 0, 0}, {0, h, 0}, color);
        }
    }
    if (isFurniture(tool)) {
        Cell f = footprint(tool, plan.rotation);
        auto d = objectSize(tool);
        Object sample{plan.start, tool, plan.rotation};
        if (plan.free) sample.at = {plan.start.x - f.x * .5f, plan.start.z - f.z * .5f};
        auto ghost = atObject(m, sample);
        const auto [width, depth] = placementSize(tool);
        ghost.alpha = .67f;
        ghost.tile({0, .017f, 0}, width, depth, color);
        ghost.alpha = 1;
        outline(ghost, {0, .025f, 0}, width, depth, color, .055f);
        for (float i = 1; i < width; ++i)
            ghost.tile({i - width / 2, .023f, 0}, .025f, depth, white);
        for (float i = 1; i < depth; ++i)
            ghost.tile({0, .023f, i - depth / 2}, width, .025f, white);
        const auto first = m.out.size();
        ghost.alpha = .72f;
        furniture(ghost, tool);
        // Preserve the mesh shading but make the entire ghost legible on wood and grass.
        const V overlay = view.valid ? rgb(0x74ffe5) : rgb(0xff5466);
        for (auto i = first; i < m.out.size(); ++i) {
            auto& v = m.out[i];
            v.color = {glm::mix(V(v.color), overlay, .78f), v.color.a};
            v.surface = Surface::Standard;
        }
        ghost.alpha = 1;
        float front = d.z * .5f + .067f;
        ghost.tri({-.16f, .025f, front}, {.16f, .025f, front}, {0, .025f, front + .175f}, color);
    } else if (tool == Tool::Room || tool == Tool::Floor || tool == Tool::Pool || tool == Tool::Ground ||
               tool == Tool::FloorPaint) {
        float extra = plan.free ? 0.f : 1.f;
        float w = std::abs(plan.start.x - plan.end.x) + extra;
        float d = std::abs(plan.start.z - plan.end.z) + extra;
        V center{(plan.start.x + plan.end.x + extra) * .5f, .032f, (plan.start.z + plan.end.z + extra) * .5f};
        outline(m, center, w, d, color, .079f);
        V swatch = color;
        if (view.valid && tool == Tool::FloorPaint) {
            swatch = finishes[finish];
            m.surface = finishSurfaces[finish];
        }
        if (view.valid && tool == Tool::Ground) {
            swatch = grounds[finish];
            m.surface = groundSurfaces[finish];
        }
        if (view.valid && tool == Tool::Pool) {
            swatch = poolBlue;
            m.surface = Surface::Water;
        }
        m.alpha = swatch == color ? .35f : .79f;
        m.tile(center - up * .004f, w, d, swatch);
    }
}

void feedback(Mesh m, V origin, const SceneOptions& view, bool selected, bool talking) {
    const glm::mat3 pitch{{1, 0, 0}, {0, .80f, -.6f}, {0, .6f, .8f}};
    Mesh marker =
        m.local(origin + up * (2.215f + .059f * std::sin(view.seconds * 3)), yaw(view.cameraYaw) * pitch);
    if (selected) {
        for (int j = 0; j < 6; ++j) {
            auto petal = marker.local({}, tilt(j * pi / 3 + view.seconds * .52f));
            petal.puff({0, .145f, 0}, {.083f, .104f, .049f}, gold);
        }
        marker.puff({0, 0, .018f}, V(.103f), rgb(0x97482e));
        marker.puff({0, 0, .077f}, V(.069f), cream);
    }
    if (talking) {
        auto bubble = marker.local({selected ? .491f : 0.f, .06f, .03f});
        bubble.puff({}, {.282f, .169f, .068f}, white, 12, 6);
        bubble.tri({-.164f, -.077f, 0}, {-.201f, -.224f, 0}, {-.037f, -.129f, 0}, white);
        for (int i = -1; i <= 1; ++i)
            bubble.puff({i * .101f, .029f * std::sin(view.seconds * 6 + i), .069f}, V(.032f), teal);
    }
}

bool isNight(const Game& game, const SceneOptions& view) {
    const float hour = view.previewHour >= 0 ? view.previewHour : float(game.minute) / 60.f;
    return hour < 6.f || hour >= 19.f;
}

// Windows and shower panels blend over the finished scene, so nothing behind them is hidden.
void separateGlass(WorldMesh& mesh) {
    auto panes = std::stable_partition(mesh.solid.begin(), mesh.solid.end(),
                                       [](const Vertex& v) { return v.surface != Surface::Glass; });
    mesh.glass.insert(mesh.glass.end(), panes, mesh.solid.end());
    mesh.solid.erase(panes, mesh.solid.end());
}
} // namespace

bool cutawayWall(const Wall& w, const House& house, const SceneOptions& view) {
    if (view.fullWalls) return false;
    if (view.lowWalls) return true;
    auto end = wallEnd(w);
    Cell normal{(w.at.z - end.z) / w.length, (end.x - w.at.x) / w.length};
    const float facing = (view.eye.x - w.at.x) * normal.x + (view.eye.z - w.at.z) * normal.z;
    const float target = (view.focus.x - w.at.x) * normal.x + (view.focus.z - w.at.z) * normal.z;
    if (view.eye.y < 4.f) return facing * target < 0;
    float sign = facing > 0 ? .081f : -.081f;
    Cell behind{(end.x + w.at.x) * .5f - normal.x * sign, (end.z + w.at.z) * .5f - normal.z * sign};
    Cell tile{std::floor(behind.x), std::floor(behind.z)};
    if (std::find(house.floors.begin(), house.floors.end(), tile) != house.floors.end()) return true;
    for (const Region& r : house.regions)
        if (r.type == Tool::Room && contains(r, behind)) return true;
    return false;
}
void drawItem(std::vector<Vertex>& vertices, Tool type) {
    Mesh m{vertices};
    if (isFurniture(type)) {
        furniture(m, type);
    } else if (type == Tool::Curve) {
        drawWalls(m, {.walls = freeEdges({Tool::Curve, {0, 0}, {3, 0}, 2, 0, true})}, {.fullWalls = true},
                  false);
    } else if (type == Tool::Room) {
        drawWalls(m, {.walls = {{{-.5f, -.5f}, true, Tool::Window}, {{-.5f, -.5f}, false, Tool::Wall}}},
                  {.fullWalls = true}, false);
        m.box({0, 0, 0}, {1, .073f, 1}, oak);
    } else if (type == Tool::Floor || type == Tool::FloorPaint || type == Tool::Ground || type == Tool::Pool) {
        V swatch = type == Tool::Ground       ? grounds[0]
                   : type == Tool::Pool       ? poolBlue
                   : type == Tool::FloorPaint ? finishes[3]
                                              : oak;
        for (float x : {-.25f, .25f})
            for (float z : {-.25f, .25f})
                m.box({x, .039f, z}, {.481f, .077f, .481f}, swatch);
        if (type == Tool::Pool) outline(m, {0, .081f, 0}, 1, 1, cream, .121f);
    } else if (type != Tool::Sell && type != Tool::Count) {
        drawWalls(m, {.walls = {{{-.5f, 0}, true, type, type == Tool::WallPaint ? 1 : 0}}}, {.fullWalls = true},
                  false);
    }
}

void drawMaterialSamples(std::vector<Vertex>& vertices) {
    struct Sample {
        Surface surface;
        V color;
    };
    const Sample samples[]{{Surface::Oak, oak},
                           {Surface::Painted, teal},
                           {Surface::Plaster, paints[0]},
                           {Surface::Cloth, coral},
                           {Surface::Clearcoat, rgb(0x91d6bf)},
                           {Surface::Ceramic, white},
                           {Surface::Metal, gold},
                           {Surface::Terrazzo, cream},
                           {Surface::Tile, finishes[3]},
                           {Surface::Terracotta, coral},
                           {Surface::Brick, grounds[2]},
                           {Surface::Roof, districts[0].roof},
                           {Surface::Paving, grounds[3]},
                           {Surface::Asphalt, rgb(0x717986)},
                           {Surface::Sand, grounds[1]},
                           {Surface::Turf, grounds[0]},
                           {Surface::Hedge, rgb(0x65ad63)},
                           {Surface::Bark, wood * .83f},
                           {Surface::Water, poolBlue},
                           {Surface::Floor, finishes[0]},
                           {Surface::Metal, cream}};
    constexpr int columns = 7;
    for (int i = 0; i < int(std::size(samples)); ++i) {
        const V at{(i % columns - 3) * 1.12f, 0, (i / columns - 1) * 1.45f};
        Mesh m = Mesh{vertices}.local(at).coated(samples[i].surface);
        m.softBox({0, .09f, 0}, {1.02f, .18f, 1.3f}, samples[i].color, .03f);
        m.puff({0, .58f, -.17f}, V(.4f), samples[i].color, 24, 24);
    }
}

Lighting sceneLighting(const Game& game, const SceneOptions& view, const glm::mat4& matrix) {
    Lighting light;
    light.features.x = view.shadows ? 1.f : 0.f;
    light.features.y = game.size() * .5f;
    light.inverseViewProjection = glm::inverse(matrix);
    const bool studio = view.creator || game.size() <= 0;
    const float hour = studio ? 10.f : view.previewHour >= 0 ? view.previewHour : float(game.minute) / 60.f;
    float daylight = glm::smoothstep(5.f, 7.f, hour) * (1.f - glm::smoothstep(17.7f, 20.f, hour));
    float angle = (hour - 5.75f) * pi / 13.5f;
    float warmth = 1.f - glm::smoothstep(.18f, .80f, std::sin(angle));
    V sun = glm::normalize(V(-std::cos(angle), std::max(.22f, std::sin(angle)), .44f));
    if (studio) sun = glm::normalize(V(-.46f, .66f, .84f));
    light.eye = {studio ? V(0, 2, 8) : view.eye, studio ? 1.f : 0.f};
    light.sun = {sun, daylight};
    light.ambient = {glm::mix(V(.14f, .17f, .35f), V(.52f, .54f, .60f), daylight), warmth};
    light.key = {
        glm::mix(V(.23f, .27f, .52f), glm::mix(V(2.36f, 2.21f, 2.f), V(2.85f, 1.62f, .78f), warmth), daylight),
        1.f};
    if (!studio) {
        static constexpr V bounce[] = {{.97f, 1.045f, 1.07f}, {1.08f, 1.f, .92f}, {1.06f, .985f, 1.04f}};
        light.ambient *= glm::vec4(bounce[game.world], 1);
    }
    light.settings.y = 1.12f + .24f * (1.f - daylight);
    light.settings.z = view.seconds;
    light.focus = {view.focus, view.cameraYaw};
    for (int i = 0; i < game.count(); ++i)
        light.residents[i] = residentColors(game.member(i).person);
    if (!studio)
        for (int i = 0; i < game.count(); i++) {
            const auto& a = game.member(i);
            if (!a.working()) light.actors[i] = {float(a.x), 0, float(a.z), .43f};
        }
    float radius = studio ? 2.4f : game.size() * .78f + 5.f;
    V center = studio ? V(0, 1, 0) : V(game.size() * .5f, 1, game.size() * .5f);
    light.lightMatrix =
        glm::ortho(-radius, radius, -radius, radius, .1f, 100.f) * glm::lookAt(center + sun * 45.f, center, up);
    if (!studio)
        for (const auto& obj : game.house.objects) {
            if (obj.type != Tool::Lamp || light.settings.w >= light.lamps.size()) continue;
            auto p = centerOf(obj);
            light.lamps[int(light.settings.w++)] = {p.x, 1.42f, p.z, .25f + 3.8f * (1.f - daylight)};
        }
    auto set = [&](Surface id, float rough, float metal = 0.f, float emission = 0.f) {
        light.materials[unsigned(id)].factors = {rough, metal, 1, emission};
    };
    set(Surface::Skin, .67f);
    set(Surface::Emissive, .52f, 0, .27f + 2.f * (1.f - daylight));
    set(Surface::Glass, .15f, .23f);
    set(Surface::Hair, .38f);
    // Roughness multiplies the map. A negative V keeps the image upright on walls. Low albedo
    // strength leaves flat paint over the relief of the wood below it.
    auto cover = [&](Surface id, TextureSet map, glm::vec2 repeats, float relief, float pigment,
                     float rough = 1.f, float metal = 0.f) {
        light.materials[unsigned(id)] = {
            {rough, metal, 1, 0}, {repeats, relief, pigment}, {int(map), 0, 0, 0}};
    };
    cover(Surface::Oak, TextureSet::Oak, {.77f, 1.8f}, .6f, 1);
    cover(Surface::Floor, TextureSet::Oak, {.45f, .95f}, .3f, .4f);
    cover(Surface::Painted, TextureSet::Oak, {.77f, 1.8f}, .4f, .45f, .95f);
    cover(Surface::Cloth, TextureSet::Linen, {2.2f, -2.2f}, .6f, .8f);
    cover(Surface::Plaster, TextureSet::Plaster, {.42f, -.42f}, .4f, .3f);
    cover(Surface::Clearcoat, TextureSet::Glaze, {1.2f, -1.2f}, .4f, .3f, 1.4f);
    cover(Surface::Ceramic, TextureSet::Glaze, {1.8f, -1.8f}, .5f, 1, 1.3f);
    cover(Surface::Terrazzo, TextureSet::Terrazzo, {1.5f, -1.5f}, 0, 1);
    cover(Surface::Tile, TextureSet::Tile, {1, -1}, .7f, 1);
    cover(Surface::Metal, TextureSet::Metal, {1.6f, 1.6f}, 0, .9f, .9f, .94f);
    cover(Surface::Terracotta, TextureSet::Terracotta, {1.4f, -2.2f}, .5f, .8f);
    cover(Surface::Roof, TextureSet::Shingles, {.56f, .56f}, .8f, .9f);
    cover(Surface::Brick, TextureSet::Brick, {.9f, -.9f}, .8f, .9f);
    cover(Surface::Paving, TextureSet::Paving, {1 / 1.2f, -1 / 1.2f}, .6f, .75f);
    cover(Surface::Asphalt, TextureSet::Asphalt, {.38f, .38f}, 0, .4f);
    cover(Surface::Sand, TextureSet::Sand, {.42f, .42f}, .6f, .85f);
    cover(Surface::Turf, TextureSet::Turf, {.34f, .34f}, .5f, 1);
    cover(Surface::Lawn, TextureSet::Turf, {.34f, .34f}, .5f, 1);
    cover(Surface::Hedge, TextureSet::Foliage, {1, 1}, .7f, .8f);
    cover(Surface::Bark, TextureSet::Bark, {1.3f, -.9f}, .8f, .9f);
    cover(Surface::Water, TextureSet::Water, {.14f, .18f}, 0, 1);
    return light;
}

void drawBackdrop(WorldMesh& mesh, const Game& game, const SceneOptions& view) {
    Mesh m{mesh.solid};
    const auto floors = enclosedFloors(game.house);
    neighborhood(m, game, isNight(game, view), view.grassBlades, floors);
    lot(m, game, view, floors);
    separateGlass(mesh);
}

bool Backdrop::update(const Game* game, const SceneOptions& view) {
    std::optional<Inputs> next;
    if (game && game->size() > 0 && !view.creator)
        next = {game->house,   game->world,
                game->lot,     view.grassBlades,
                view.building, view.building && !view.hideGrid,
                view.fullWalls && view.roof, isNight(*game, view)};
    if (next == built) return false;
    built = std::move(next);
    mesh.clear();
    if (built) drawBackdrop(mesh, *game, view);
    return true;
}

void drawScene(WorldMesh& mesh, const Game& game, const SceneOptions& view) {
    Mesh m{mesh.solid};
    if (view.creator) {
        m.ring({0, -.089f, 0}, .712f, .712f, teal, 48, .078f, 1.04f);
        m.ring({0, -.019f, 0}, .749f, .749f, cream, 48, .018f);
        m.ring({0, 0, 0}, .684f, .684f, rgb(0xd2f3da), 48);
        return;
    }
    if (game.size() <= 0) return;
    // Only keep full walls when looking into a room, including after a camera orbit.
    drawWalls(m, game.house, view, isNight(game, view));
    separateGlass(mesh);
    if (game.world == 0) sailboat(m, float(game.size()), view.seconds);
    if (game.world != 0) fallingLeaves(m, game, view.seconds);
    highlight(m, game, view);

    for (int i = 0; i < game.count(); ++i) {
        auto& r = game.member(i);
        if (r.working()) continue;
        bool selected = i == game.selected();
        Mesh actor = m.local({float(r.x), metric::floorY, float(r.z)}, yaw(r.yaw));
        const auto* active = view.building ? nullptr : game.activeObject(i);
        if(active && r.offer()==Offer::Dine){
            if(auto* table=game.house.find(r.table)){
                auto plate=atObject(m,*table);
                auto side=toObjectLocal(*table,centerOf(*active)).x<0?-.569f:.569f;
                plate.puff({side,metric::tableTop+.034f,0},{.101f,.046f,.097f},rgb(0xffb447),10,5);
                plate.puff({side+.034f,metric::tableTop+.067f,.013f},{.04f,.021f,.032f},rgb(0x78ae52),7,4);
            }
        }
        if (active) performActivity(m, actor, *active, view);
        V marker = actor.origin;
        if (active) {
            Mesh item = atObject(m, *active);
            if (active->type == Tool::Bed) marker = item.origin + item.axes * V{-.634f, -.861f, 0};
            if (auto seat = metric::seatFor(active->type); seat.height)
                marker = item.origin + item.axes * V{0, seat.height - .80f, seat.z};
            if (active->type == Tool::Shower) marker = item.origin + up * metric::showerTray;
        }
        if (!view.building) feedback(m, marker, view, selected, r.socializing());
    }
}

} // namespace toon
