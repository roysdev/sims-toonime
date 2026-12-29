#pragma once
#include "sim/objects.hpp"

namespace toon {
// Serialized values 0..3 remain quarter turns. 4..23 encode the five
// intermediate 15-degree positions in each of the four quadrants.
// Values starting at 100 store hundredths of a degree. Keep old invalid codes reserved.
bool validRotation(int rotation);
int rotationFromRadians(float radians);
float rotationRadians(int rotation);
int rotateBy(int rotation, int steps);
int gridRotation(float radians);
// Convert pointer coordinates to the same world-space geometry used by saved homes.
Plan gridPlan(Plan pointer, int lotSize, bool quarterTiles = false);
Wall wallSection(const Wall& wall, const Plan& plan);
// Positions and sizes in metres. Object anchors always center the mesh on
// the original nominal footprint, independent of its measured physical size.
Cell dimensions(Tool type, int rotation);
Cell footprint(Tool type, int rotation);
Cell placementSize(Tool type);
Cell centerOf(const Object& item);
Cell toObjectLocal(const Object& item, Cell worldPoint);
bool furnitureOverlap(const Object& a, const Object& b);
bool poolOverlap(const House& house, const Object& item);
bool obstructs(const Object& item, Cell a, Cell b);
bool obstructs(const Region& area, Cell a, Cell b);
Cell wallEnd(const Wall& wall);
bool contains(const Object& item, Cell point);
bool contains(const Region& region, Cell point);
bool obstructs(const Wall& wall, Cell a, Cell b);
double arcLength(const Plan& plan);
std::vector<Wall> planWalls(const Plan& plan); // The runs a room, wall or curve would add
// Each span has two outgoing directions, paired at i and i ^ 1. Clockwise
// points to the next direction at the same corner, or itself at a free end.
struct WallRay {
    Cell from, to;
    int wall, clockwise;
};
std::vector<WallRay> wallGraph(const std::vector<Wall>& walls, bool includeHalfWalls);
struct FloorStrip {
    Cell a, b, c, d;
    bool includes(Cell point) const;
};
std::vector<FloorStrip> enclosedFloors(const House& house);
Quote checkWallStart(const Game& game, Cell point);
// Applies an edit to the given house and returns its price. The house is only usable if it's valid.
Quote applyPlan(const Game& game, const Plan& plan, House& next);
} // namespace toon
