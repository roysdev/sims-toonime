#pragma once

#include "game.hpp"
#include "renderer.hpp"

#include <array>
#include <glm/mat3x3.hpp>
#include <optional>
#include <vector>

namespace toon {

struct SceneOptions {
    bool building = false;
    bool creator = false;
    bool customModel = false;
    float seconds = 0;
    glm::vec3 eye{}, focus{};
    float cameraYaw = 0.7854f; // radians, looking from +Z at zero
    float creatorYaw = 0;
    std::optional<Cell> hover;
    std::optional<Plan> preview;
    bool valid = true;
    bool lowWalls = false;
    bool meshOnly = false; // In the creator, omit the pedestal and contact shadow for export.
    bool fullWalls = false;
    bool roof = false; // Exterior view. Requires fullWalls.
    float previewHour = -1;
    bool hideGrid = false;
    bool showHandles = false;
    bool shadows = true;
    int grassBlades = 4;
    std::vector<Wall> editedWalls;
    std::array<bool, 5> customModels{};
    bool imported(int i, int selected) const { return customModels[i] || (i == selected && customModel); }
};

void drawAnimeHead(std::vector<Vertex>&, const Character&, glm::vec3 pivot, glm::mat3 axes, float time,
                   bool sleeping, bool talking);
Lighting sceneLighting(const Game&, const SceneOptions&, const glm::mat4&);
glm::vec3 skinColor(int index);
glm::vec3 hairColor(int index);
glm::vec3 outfitColor(int index);
ResidentColors residentColors(const Character&);
void drawItem(std::vector<Vertex>& vertices, Tool type);
// A sphere and a slab of every textured surface, centered on the origin.
void drawMaterialSamples(std::vector<Vertex>& vertices);
bool cutawayWall(const Wall& w, const House& house, const SceneOptions& view);

// Appends the lot, its furniture and the neighborhood.
void drawBackdrop(WorldMesh& mesh, const Game& game, const SceneOptions& options);

// Appends what can change every frame: cutaway walls, markers, residents and effects.
// In creator mode the resident stands at the world origin.
void drawScene(WorldMesh& mesh, const Game& game, const SceneOptions& options);

// Building the backdrop takes several milliseconds, so keep it until one of its inputs changes.
class Backdrop {
  public:
    WorldMesh mesh;
    // Null outside a home. Returns true when the mesh changed.
    bool update(const Game* game, const SceneOptions& options);

  private:
    struct Inputs {
        House house;
        int world, lot, grassBlades;
        bool building, grid, roof, night;
        bool operator==(const Inputs&) const = default;
    };
    std::optional<Inputs> built;
};

} // namespace toon
