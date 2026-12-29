#include "materials.hpp"
#include "renderer.hpp"

#include <stb_image.h>
#include <stb_image_resize2.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <future>
#include <memory>
#include <stdexcept>
#include <vector>

namespace toon {
namespace fs = std::filesystem;
namespace {
constexpr int side = 512, levels = 10; // 512 down to 1
static_assert(side >> (levels - 1) == 1);

struct Source {
    const char* name;
    float roughness, metalness; // Used when the ORM map is missing.
};
constexpr Source sources[]{
    {"oak", .54f, 0},   {"linen", .94f, 0},  {"plaster", .85f, 0}, {"terrazzo", .31f, 0},
    {"glaze", .20f, 0}, {"metal", .30f, 1},  {"tile", .25f, 0},    {"shingles", .70f, 0},
    {"brick", .86f, 0}, {"paving", .85f, 0}, {"asphalt", .90f, 0}, {"sand", .93f, 0},
    {"turf", .90f, 0},  {"bark", .92f, 0},   {"foliage", .62f, 0}, {"terracotta", .80f, 0},
    {"water", .08f, 0},
};
static_assert(std::size(sources) == size_t(TextureSet::Count) - 1);

using Pixels = std::vector<unsigned char>;

// Returns RGBA at the array's size, or nothing if the file is missing.
Pixels read(const fs::path& path, bool srgb) {
    if (!fs::is_regular_file(path)) return {};
    int w, h;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> image(
        stbi_load(path.string().c_str(), &w, &h, nullptr, 4), stbi_image_free);
    if (!image) throw std::runtime_error("Cannot read " + path.string());
    Pixels result(side * side * 4);
    if (w == side && h == side)
        std::copy_n(image.get(), result.size(), result.data());
    else if (!(srgb ? stbir_resize_uint8_srgb : stbir_resize_uint8_linear)(image.get(), w, h, 0, result.data(),
                                                                           side, side, 0, STBIR_4CHANNEL))
        throw std::runtime_error("Cannot resize " + path.string());
    return result;
}

unsigned char byte(float value) {
    return static_cast<unsigned char>(std::clamp(value, 0.f, 1.f) * 255 + .5f);
}
float encode(float c) {
    return c <= .0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - .055f;
}
const std::array<float, 256>& decode() {
    static const auto table = [] {
        std::array<float, 256> values{};
        for (int i = 0; i < 256; ++i) {
            float c = i / 255.f;
            values[i] = c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
        }
        return values;
    }();
    return table;
}

struct Texel {
    glm::vec4 color;   // linear RGB, occlusion
    glm::vec3 normal;  // unnormalized below the first level
    glm::vec2 surface; // roughness, metalness
};

struct Set {
    std::array<Pixels, levels> color, detail;
    bool complete = false;
};

// Average color in linear light. Shortened average normals measure the bumps a smaller level
// can no longer show, which widens its highlight instead of letting it sparkle.
Set prepare(const fs::path& folder, const Source& source) {
    const auto albedo = read(folder / source.name / "albedo.png", true);
    const auto normal = read(folder / source.name / "normal.png", false);
    const auto orm = read(folder / source.name / "orm.png", false);
    Set set;
    set.complete = !albedo.empty() && !normal.empty() && !orm.empty();
    std::vector<Texel> texels(side * side);
    const auto& linear = decode();
    for (size_t i = 0; i < texels.size(); ++i) {
        const size_t k = i * 4;
        auto& t = texels[i];
        t.color = albedo.empty()
                      ? glm::vec4(1)
                      : glm::vec4(linear[albedo[k]], linear[albedo[k + 1]], linear[albedo[k + 2]], 1);
        t.normal = {0, 0, 1};
        if (!normal.empty()) {
            glm::vec3 n = glm::vec3(normal[k], normal[k + 1], normal[k + 2]) / 127.5f - 1.f;
            if (glm::dot(n, n) > .01f) t.normal = glm::normalize(n);
        }
        t.surface = {source.roughness, source.metalness};
        if (!orm.empty()) {
            t.color.w = orm[k] / 255.f;
            t.surface = glm::vec2(orm[k + 1], orm[k + 2]) / 255.f;
        }
    }
    for (int level = 0, size = side; level < levels; ++level, size /= 2) {
        auto &color = set.color[level], &detail = set.detail[level];
        color.resize(texels.size() * 4);
        detail.resize(texels.size() * 4);
        for (size_t i = 0; i < texels.size(); ++i) {
            const auto& t = texels[i];
            const float length = std::max(glm::length(t.normal), .001f);
            const glm::vec3 n = t.normal / length;
            const float alpha = t.surface.x * t.surface.x;
            const float rough = std::pow(std::min(1.f, alpha * alpha + .5f * (1 - length) / length), .25f);
            const float values[]{
                encode(t.color.x), encode(t.color.y), encode(t.color.z),           t.color.w,
                n.x * .5f + .5f,   n.y * .5f + .5f,   level ? rough : t.surface.x, t.surface.y};
            for (int k = 0; k < 4; ++k) {
                color[i * 4 + k] = byte(values[k]);
                detail[i * 4 + k] = byte(values[k + 4]);
            }
        }
        if (size == 1) break;
        const int half = size / 2;
        std::vector<Texel> next(half * half);
        for (int y = 0; y < half; ++y)
            for (int x = 0; x < half; ++x) {
                const Texel *a = &texels[(2 * y) * size + 2 * x], *b = a + size;
                next[y * half + x] = {(a[0].color + a[1].color + b[0].color + b[1].color) * .25f,
                                      (a[0].normal + a[1].normal + b[0].normal + b[1].normal) * .25f,
                                      (a[0].surface + a[1].surface + b[0].surface + b[1].surface) * .25f};
            }
        texels.swap(next);
    }
    return set;
}
} // namespace

int loadMaterials(Renderer& renderer, const fs::path& folder) {
    decode();
    std::vector<std::future<Set>> jobs;
    for (const auto& source : sources)
        jobs.push_back(std::async(std::launch::async, prepare, std::cref(folder), std::cref(source)));
    std::vector<Set> sets;
    for (auto& job : jobs)
        sets.push_back(job.get());
    Pixels packed;
    packed.reserve(sets.size() * 2 * side * side * 4 * 4 / 3 + 4096);
    for (int level = 0; level < levels; ++level)
        for (const auto& set : sets)
            for (const auto* layer : {&set.color[level], &set.detail[level]})
                packed.insert(packed.end(), layer->begin(), layer->end());
    renderer.uploadMaterials(side, int(sets.size()) * 2, levels, packed);
    return int(std::count_if(sets.begin(), sets.end(), [](const Set& s) { return s.complete; }));
}
} // namespace toon
