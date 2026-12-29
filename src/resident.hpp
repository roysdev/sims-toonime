#pragma once

#include "scene.hpp"

namespace toon {

// A view of the imported texture for the CPU portrait rasterizer.
struct PortraitAtlas {
    std::span<const unsigned char> pixels;
    int width{}, height{};
    glm::vec3 sample(glm::vec2 uv) const;
};

// UE5 mannequin residents with embedded motion.
class ResidentModels {
  public:
    // Throws when a model is missing or unusable.
    void load(Renderer& renderer, const std::filesystem::path& modelsDir);
    // Everyone on screen. The creator shows only the selected resident, in the reference pose.
    std::vector<ResidentPose> pose(const Game& game, const SceneOptions& options) const;
    // Appends the surface the GPU draws for a pose, for portraits and measurements.
    void append(std::vector<Vertex>& out, const ResidentPose& pose) const;
    PortraitAtlas portrait(std::vector<Vertex>& mesh, const Character& person) const;

  private:
    struct Model;
    std::array<std::shared_ptr<Model>, 2> models;
};

} // namespace toon
