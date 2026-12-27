#pragma once
#include <glm/glm.hpp>
#include <optional>

namespace toon {
struct PointerRay {
    glm::vec3 start, delta; // parameter 0..1 spans the Vulkan depth interval
};

inline PointerRay pointerRay(const glm::mat4& matrix, glm::vec2 pixel, glm::vec2 viewport) {
    const auto inverse = glm::inverse(glm::dmat4(matrix));
    const auto ndc = pixel / viewport * 2.f - 1.f;
    auto point = [&](float depth) {
        auto p = inverse * glm::dvec4(ndc, depth, 1);
        return glm::vec3(glm::dvec3(p) / p.w);
    };
    auto start = point(0);
    return {start, point(1) - start};
}

inline std::optional<glm::vec2> projectPixel(const glm::mat4& matrix, glm::vec3 world, glm::vec2 viewport) {
    const auto p = matrix * glm::vec4(world, 1);
    if (p.w <= 0 || p.z < 0 || p.z > p.w) return {};
    return (glm::vec2(p) / p.w + 1.f) * viewport * .5f;
}
} // namespace toon
