#include "scene.hpp"
#include "measurements.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <glm/common.hpp>

using namespace toon;

namespace {
struct Bounds {
    glm::vec3 low{1e6f}, high{-1e6f};
    void include(glm::vec3 p) {
        low = glm::min(low, p);
        high = glm::max(high, p);
    }
};

void check(const char* name, float actual, float expected, float tolerance = .001f) {
    if (std::abs(actual - expected) <= tolerance) return;
    std::cerr << name << " measured " << actual << " m, expected " << expected << " m\n";
    throw std::runtime_error("Scale mismatch");
}

void checkCatalog() {
    for (int i = 0; i < int(Tool::Count); ++i) {
        Tool type = Tool(i);
        if (!isFurniture(type)) continue;
        std::vector<Vertex> mesh;
        drawItem(mesh, type);
        Bounds bounds;
        for (const auto& v : mesh)
            bounds.include(v.pos);
        auto size = objectSize(type);
        check(label(type), bounds.low.y, 0);
        check(label(type), bounds.high.y, size.y);
        check(label(type), bounds.high.x, size.x / 2);
        check(label(type), bounds.low.x, -size.x / 2);
        check(label(type), bounds.high.z, size.z / 2);
        check(label(type), bounds.low.z, -size.z / 2);

        // Check the working surfaces independently of the backrests, monitor,
        // shower head, tap and other details that set the overall height.
        auto surface = [&](float height, Surface material, float minSpan) {
            Bounds top;
            for (const auto& v : mesh)
                if (v.surface == material && v.normal.y > .99f && std::abs(v.pos.y - height) < .002f)
                    top.include(v.pos);
            if (top.high.x - top.low.x < minSpan)
                throw std::runtime_error(std::string(label(type)) + " missing surface at " +
                                         std::to_string(height) + " m");
        };
        switch (type) {
        case Tool::Bed:
            surface(.53f, Surface::Cloth, 1.80f);
            break;
        case Tool::Chair:
            surface(.45f, Surface::Cloth, .44f);
            break;
        case Tool::Sofa:
            surface(.43f, Surface::Cloth, 1.40f);
            break;
        case Tool::Desk:
            surface(.46f, Surface::Cloth, .27f);
            surface(.74f, Surface::Oak, .92f);
            break;
        case Tool::Table:
            surface(.75f, Surface::Oak, 1.8f);
            break;
        case Tool::Sink:
        case Tool::Counter:
            surface(.90f, Surface::Terrazzo, .91f);
            break;
        case Tool::Toilet:
            surface(.42f, Surface::Ceramic, .37f);
            break;
        case Tool::Shower:
            surface(.10f, Surface::Ceramic, .80f);
            break;
        default:
            break;
        }
    }
}

void checkFallback() {
    Game game;
    for (bool female : {true, false}) {
        game.current().person.female = female;
        std::vector<Vertex> mesh;
        drawScene(mesh, game, {.creator = true, .meshOnly = true});
        Bounds body;
        for (const auto& v : mesh)
            body.include(v.pos);
        check("Fallback sole", body.low.y, 0);
        check("Fallback crown", body.high.y, female ? 1.69f : 1.81f, .002f);
    }
}

void checkWorld() {
    Game game;
    if (!game.buy(0, 0)) throw std::runtime_error("Missing starter lot");
    game.house.objects.push_back({{5.5f, 5.5f}, Tool::Tree});
    game.house.walls.push_back({{3, 3}, true, Tool::Door});
    std::vector<Vertex> mesh;
    drawScene(mesh, game, {.building = true, .fullWalls = true, .grassBlades = 0});
    Bounds lawn, crown, door, lintel;
    for (const auto& v : mesh) {
        if (v.surface == Surface::Lawn) lawn.include(v.pos);
        if (std::abs(v.pos.z - 3) < .1f) {
            if (v.surface == Surface::Painted && std::abs(v.pos.x - 3.5f) < .5f && v.pos.y < 2.2f)
                door.include(v.pos);
            if (v.surface == Surface::Oak && v.pos.x >= 3 && v.pos.x <= 4) lintel.include(v.pos);
        }
        if (v.surface != Surface::Leaves || std::abs(v.pos.x - 6) > 2 || std::abs(v.pos.z - 6) > 2) continue;
        // Leaf cards store their diameter alongside the distance tier.
        float radius = .5f * std::fmod(-v.texture, 8.f);
        crown.include(v.pos + glm::vec3(radius));
        crown.include(v.pos - glm::vec3(radius));
    }
    check("Lot width", lawn.high.x - lawn.low.x, float(game.size()));
    check("Lot depth", lawn.high.z - lawn.low.z, float(game.size()));
    check("Door width", door.high.x - door.low.x, .834f);
    check("Door lintel", lintel.low.y, 2.04f);
    auto tree = objectSize(Tool::Tree);
    check("Tree height", crown.high.y - metric::floorY, tree.y);
    check("Tree width", crown.high.x - crown.low.x, tree.x, .09f);
    check("Tree depth", crown.high.z - crown.low.z, tree.z, .09f);
}
} // namespace

int main() try {
    checkCatalog();
    checkFallback();
    checkWorld();
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
