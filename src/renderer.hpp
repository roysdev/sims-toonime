#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/gtc/type_precision.hpp>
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
    Hair,
    Painted,
    Terrazzo,
    Tile,
    Roof,
    Brick,
    Paving,
    Asphalt,
    Sand,
    Turf,
    Hedge,
    Terracotta,
    Water,
    Count
};

struct Material {
    glm::vec4 factors{.73f, 0, 1, 0}; // roughness, metalness, occlusion, emission
    glm::vec4 detail{1, 1, 1, 1};     // repeats per metre in U and V, normal strength, albedo strength
    glm::ivec4 maps{};                // texture set, unused, emissive slot and alpha cutoff in thousandths
};

struct ResidentColors {
    glm::vec4 skin{}, hair{}, jacket{};
};

struct Lighting {
    glm::mat4 lightMatrix{1}, inverseViewProjection{1};
    glm::vec4 eye{}, sun{}, ambient{}, key{}, cartoon{.91f, .066f, .24f, .47f};
    glm::vec4 settings{.32f, 1.f, 0, 0}; // ink, exposure, time, lamp count
    std::array<glm::vec4, 12> lamps{};
    std::array<Material, size_t(Surface::Count)> materials{};
    std::array<glm::vec4,5> actors{};
    glm::vec4 focus{};
    glm::vec4 features{1,0,0,0}; // X enables directional shadows, Y is the lot's half-width in metres.
    std::array<ResidentColors, 5> residents{};
};

struct Vertex {
    glm::vec3 pos, normal;
    glm::vec4 color;
    glm::vec2 uv;
    float texture;
    Surface surface = Surface::Standard;
};

// World triangles. Glass is drawn after everything solid and never hides what is behind it.
struct WorldMesh {
    std::vector<Vertex> solid, glass;
    void clear() {
        solid.clear();
        glass.clear();
    }
};

// One vertex of a resident model in its bind pose.
struct SkinVertex {
    glm::vec3 pos, normal;
    glm::vec2 uv;
    glm::vec3 head;  // Relative to the head joint, in units of joint-to-crown height.
    glm::vec3 masks; // Hair, jacket and cheek regions of the painted atlas.
    glm::u8vec4 joints;
    glm::vec4 weights;
    Surface surface = Surface::Standard;
};

// One resident in the scene. Matches Pose in resident.vert.
struct ResidentPose {
    static constexpr int maxJoints = 192;
    glm::mat4 world{1};
    float sole{}, scale{}, headSize{}, torso{1}; // Sole and head heights use the model's own units.
    int face{}, hairStyle{}, outfitStyle{}, model{};
    int member{}, unused[3]{};
    std::array<glm::mat4, maxJoints> joints{};
};
static_assert(sizeof(ResidentPose) == 112 + 64 * ResidentPose::maxJoints);

class Renderer {
  public:
    Renderer(GLFWwindow* window, const std::filesystem::path& shaderDirectory);
    ~Renderer();

    // Slot zero is white. Slots 1 to 11 accept RGBA8 with straight alpha.
    static constexpr int textureSlots = 13;
    void upload(int slot, int width, int height, const unsigned char* rgba);

    // Two square RGBA8 layers per texture set. The first holds sRGB albedo and occlusion, the second
    // normal XY, roughness and metalness. Levels run from largest to smallest, each with every layer.
    void uploadMaterials(int size, int layers, int levels, std::span<const unsigned char> pixels);

    // Stays in video memory and is drawn with every frame until it is replaced.
    void setBackdrop(const WorldMesh& mesh);

    // Residents refer to models by index, 0 or 1.
    void setModel(int index, std::span<const SkinVertex> vertices, std::span<const unsigned> triangles);

    // UI triangles use framebuffer pixels from top left.
    // World projection must use Vulkan Y orientation and the [0,1] depth range.
    void draw(const WorldMesh& moving, std::span<const ResidentPose> residents, std::span<const Vertex> ui,
              const glm::mat4& viewProjection, glm::vec4 clearColor, const Lighting& light,
              const std::string& screenshot = {});

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace toon
