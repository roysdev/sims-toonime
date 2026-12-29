#pragma once
#include "game.hpp"

namespace toon {
struct Dimensions {
    float x, y, z;
};
struct Gain {
    double Resident::* need = nullptr;
    float amount = 0;
};
// One thing a resident can do with an object
struct Interaction {
    Offer offer = Offer::Standard;
    const char* title = "Go here";    // In menus, hints and the queue
    const char* activity = "Walking"; // While it's under way
    int minutes = 0;
    int cost = 0;
    const char* result = "";
    const char* needs = "No reachable approach."; // Shown when it isn't available
    Gain first, second;
    // Residents with this trait gain more of the first need, or just like it more.
    int trait = -1;
    float traitGain = 0, traitAppeal = 0;
};
// Everything the rules, menus, autonomy and saves know about an entry in the build catalog
struct ObjectInfo {
    Tool type = Tool::Count;
    const char* name = "";
    int price = 0;
    const char* key = "";     // Identifies furniture in saves, so never change one.
    Dimensions size{1, 1, 1}; // Of the mesh, in metres
    Cell footprint{1, 1};     // Whole tiles before turning
    std::array<Interaction, 3> uses{};
};
const ObjectInfo& objectInfo(Tool type);
const Interaction& interaction(Tool type, Offer offer = Offer::Standard);
// The choice an object gives this resident besides its usual use, or null
const Interaction* extraUse(const Resident& resident, Tool type);

inline bool isFurniture(Tool type) {
    return objectInfo(type).uses[0].minutes > 0;
}
inline const char* label(Tool type) {
    return objectInfo(type).name;
}
inline int price(Tool type) {
    return objectInfo(type).price;
}
inline Dimensions objectSize(Tool type) {
    return objectInfo(type).size;
}
} // namespace toon
