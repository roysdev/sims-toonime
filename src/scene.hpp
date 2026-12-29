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
    std::array<bool, 4> customModels{};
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

// Appends triangles. In creator mode the resident stands at the world origin.
void drawScene(std::vector<Vertex>& vertices, const Game& game, const SceneOptions& options);

} // namespace toon
