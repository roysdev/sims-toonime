#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

struct GLFWwindow;

namespace toon {

enum class Surface : unsigned {
    Standard,
    Skin,
    Clearcoat,
    Cloth,
    Leaves,
    Oak,
    Metal,
    Ceramic,
    Emissive,
    Plaster,
    Floor,
    Lawn,
    Grass,
    Bark,
    Glass,
    Hair
};

struct Material {
    glm::vec4 factors{.73f, 0, 1, 0}; // roughness, metalness, occlusion, emission
    glm::ivec4 maps{};                // normal, ORM, emissive and alpha cutoff in thousandths
};

struct ResidentColors {
    glm::vec4 skin{}, hair{}, jacket{};
};

struct Lighting {
    glm::mat4 lightMatrix{1}, inverseViewProjection{1};
    glm::vec4 eye{}, sun{}, ambient{}, key{}, cartoon{.91f, .066f, .24f, .47f};
    glm::vec4 settings{.32f, 1.f, 0, 0}; // ink, exposure, time, lamp count
    std::array<glm::vec4, 12> lamps{};
    std::array<Material, 16> materials{};
    std::array<glm::vec4,4> actors{};
    glm::vec4 focus{};
    glm::vec4 features{1,0,0,0}; // X enables directional shadows.
    std::array<ResidentColors, 4> residents{};
};

struct Vertex {
    glm::vec3 pos, normal;
    glm::vec4 color;
    glm::vec2 uv;
    float texture;
    Surface surface = Surface::Standard;
};

class Renderer {
  public:
    Renderer(GLFWwindow* window, const std::filesystem::path& shaderDirectory);
    ~Renderer();

    // Slot zero is white. Slots 1 to 12 accept RGBA8 with straight alpha.
    static constexpr int textureSlots = 13;
    void upload(int slot, int width, int height, const unsigned char* rgba);

    // Both spans contain triangles. UI positions are framebuffer pixels from top left.
    // World projection must use Vulkan Y orientation and the [0,1] depth range.
    void draw(std::span<const Vertex> world, std::span<const Vertex> ui, const glm::mat4& viewProjection,
              glm::vec4 clearColor, const Lighting& light, const std::string& screenshot = {});

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace toon
