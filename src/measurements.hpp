#pragma once

#include "game.hpp"

namespace toon::metric {
// One world unit is a metre. Furniture and residents share a small offset
// above the layered floor finishes. All contact heights are relative to it.
inline constexpr float floorY = .012f;
inline constexpr float cutHeight = .213f, halfWallHeight = 1.054f, wallHeight = 2.404f;
inline constexpr float trimHeight = .093f, cutTrimHeight = .044f, fenceHeight = .8555f;
inline constexpr float doorWidth = .834f, doorHeight = 2.04f;

// Sole to crown in the reference pose, before styling the hair.
constexpr float residentHeight(bool female) {
    return female ? 1.69f : 1.81f;
}

struct Seat {
    float height, z; // Top of the seat and hip position along the item's local +Z.
};
constexpr Seat seatFor(Tool type) {
    switch (type) {
    case Tool::Chair:
        return {.45f, .035f};
    case Tool::Sofa:
        return {.43f, .075f};
    case Tool::Desk:
        return {.46f, .34f};
    case Tool::Toilet:
        return {.42f, .065f};
    default:
        return {};
    }
}

inline constexpr float deskTop = .74f, tableTop = .75f, worktop = .90f;
inline constexpr float showerTray = .10f;
inline constexpr float mattressTop = .53f, mattressLength = 1.90f;
inline constexpr float sleepingCrownX = -.865f, sleepingBackY = mattressTop + .15f;
struct Contact {
    float x, y, z;
    bool turn;
};
constexpr Contact contact(Tool type, bool female) {
    if (type == Tool::Bed) return {sleepingCrownX + residentHeight(female), sleepingBackY, 0, false};
    if (type == Tool::Shower) return {0, showerTray, 0, false};
    return {0, 0, seatFor(type).z, type == Tool::Desk};
}
} // namespace toon::metric
