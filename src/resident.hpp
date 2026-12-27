#pragma once

#include "scene.hpp"

namespace toon {

// UE5 mannequin residents with embedded motion. Missing residents use drawScene's local model.
class ResidentModels {
  public:
    void load(Renderer& renderer, const std::filesystem::path& modelsDir);
    bool available(bool female) const;
    // Call once after drawScene, even if only an unselected resident has an imported appearance.
    void draw(std::vector<Vertex>& vertices, const Game& game, const SceneOptions& options) const;

  private:
    struct Model;
    std::array<std::shared_ptr<Model>, 2> models;
};

} // namespace toon
