#pragma once
#include <filesystem>

namespace toon {
class Renderer;

// Tileable PBR sets. Names and order match the folders listed in materials.cpp.
enum class TextureSet : int {
    None,
    Oak,
    Linen,
    Plaster,
    Terrazzo,
    Glaze,
    Metal,
    Tile,
    Shingles,
    Brick,
    Paving,
    Asphalt,
    Sand,
    Turf,
    Bark,
    Foliage,
    Terracotta,
    Water,
    Count
};

// Reads albedo.png, normal.png and orm.png from each set's folder and uploads them together.
// A missing map falls back to a plain surface. Returns the number of complete sets.
int loadMaterials(Renderer& renderer, const std::filesystem::path& folder);
} // namespace toon
