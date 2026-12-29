#pragma once
#include "layout.hpp"

#include <algorithm>

// Tests describe homes in whole tiles. These helpers return the matching world-space edits.
namespace toon {
// The middle of a tile
inline Cell at(float x, float z) {
    return {x + .5f, z + .5f};
}
// A room or surface that covers both corner tiles
inline Plan area(Tool tool, Cell a, Cell b, int finish = 0) {
    Plan plan{tool,
              {std::min(a.x, b.x), std::min(a.z, b.z)},
              {std::max(a.x, b.x) + 1, std::max(a.z, b.z) + 1},
              finish};
    plan.onGrid = true;
    return plan;
}
// Furniture whose footprint starts at a tile
inline Plan place(Tool tool, Cell tile, int rotation = 0) {
    const Cell span = footprint(tool, rotation);
    const Cell middle{tile.x + span.x * .5f, tile.z + span.z * .5f};
    return {tool, middle, middle, rotation};
}
// Sides follow House::wallAt: -Z, +X, +Z, -X.
inline Plan edge(Tool tool, Cell tile, int side, int finish = 0) {
    constexpr Cell middles[] = {{.5f, 0}, {1, .5f}, {.5f, 1}, {0, .5f}};
    const Cell middle{tile.x + middles[side].x, tile.z + middles[side].z};
    return {tool, middle, middle, finish};
}
// A wall along the same side of every tile between two tiles
inline Plan wall(Tool tool, Cell a, Cell b, int side = 0) {
    if (side % 2)
        return {tool, {a.x + (side == 1), std::min(a.z, b.z)}, {a.x + (side == 1), std::max(a.z, b.z) + 1}};
    return {tool, {std::min(a.x, b.x), a.z + (side == 2)}, {std::max(a.x, b.x) + 1, a.z + (side == 2)}};
}
} // namespace toon
