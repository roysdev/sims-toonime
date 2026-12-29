#include "scene.hpp"

#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace gltf = tinygltf;

float linear(float s) {
    return s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f);
}

// Separate tightly-packed streams work with both Blender and small glTF loaders.
template <class T> int stream(gltf::Model& model, const std::vector<T>& data, bool indices = false) {
    static_assert(std::endian::native == std::endian::little);
    auto& buffer = model.buffers.front().data;
    auto& view = model.bufferViews.emplace_back();
    view.buffer = 0;
    view.byteOffset = buffer.size();
    view.byteLength = data.size() * sizeof(T);
    view.target = indices ? TINYGLTF_TARGET_ELEMENT_ARRAY_BUFFER : TINYGLTF_TARGET_ARRAY_BUFFER;
    auto bytes = reinterpret_cast<const unsigned char*>(data.data());
    buffer.insert(buffer.end(), bytes, bytes + view.byteLength);

    auto& access = model.accessors.emplace_back();
    access.bufferView = int(model.bufferViews.size()) - 1;
    access.componentType = indices ? TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT : TINYGLTF_COMPONENT_TYPE_FLOAT;
    access.type = indices ? TINYGLTF_TYPE_SCALAR : TINYGLTF_TYPE_VEC3;
    access.count = data.size() / (indices ? 1 : 3);
    return int(model.accessors.size()) - 1;
}

void exportResident(const fs::path& file, const toon::Character& person) {
    toon::Game game;
    game.person = person;
    toon::SceneOptions options;
    options.creator = options.meshOnly = true;
    toon::WorldMesh mesh;
    toon::drawScene(mesh, game, options);
    auto& triangles = mesh.solid;
    if (triangles.empty() || triangles.size() % 3) throw std::runtime_error("Invalid triangle list");

    std::map<std::array<float, 9>, std::uint32_t> unique;
    std::vector<float> positions, normals, colors;
    std::vector<std::uint32_t> indices;
    glm::vec3 lo = triangles[0].pos, hi = lo;
    for (size_t i = 0; i < triangles.size(); i += 3) {
        // The game uses two-sided triangles. Establish outward winding for other tools.
        auto* v = triangles.data() + i;
        auto face = glm::cross(v[1].pos - v[0].pos, v[2].pos - v[0].pos);
        if (glm::dot(face, v[0].normal + v[1].normal + v[2].normal) < 0) std::swap(v[1], v[2]);
        for (int j = 0; j < 3; ++j) {
            auto p = v[j].pos, n = v[j].normal;
            auto c = v[j].color;
            std::array<float, 9> key{p.x, p.y, p.z, n.x, n.y, n.z, c.x, c.y, c.z};
            for (float& value : key) {
                if (!std::isfinite(value)) throw std::runtime_error("Invalid vertex");
                value = std::round(value * 1e6f) * 1e-6f;
            }
            auto [it, inserted] = unique.try_emplace(key, std::uint32_t(unique.size()));
            indices.push_back(it->second);
            if (!inserted) continue;
            for (int k = 0; k < 3; ++k) {
                positions.push_back(p[k]);
                normals.push_back(n[k]);
                colors.push_back(linear(c[k]));
                lo[k] = std::min(lo[k], p[k]);
                hi[k] = std::max(hi[k], p[k]);
            }
        }
    }

    gltf::Model model;
    model.asset.version = "2.0";
    model.asset.generator = "Daybloom character creator";
    model.buffers.emplace_back();
    auto& material = model.materials.emplace_back();
    material.name = "Paint";
    material.pbrMetallicRoughness.metallicFactor = 0;
    material.pbrMetallicRoughness.roughnessFactor = .88;
    auto& body = model.meshes.emplace_back();
    body.name = person.name;
    auto& primitive = body.primitives.emplace_back();
    primitive.mode = TINYGLTF_MODE_TRIANGLES;
    primitive.material = 0;
    primitive.attributes["POSITION"] = stream(model, positions);
    model.accessors.back().minValues = {lo.x, lo.y, lo.z};
    model.accessors.back().maxValues = {hi.x, hi.y, hi.z};
    primitive.attributes["NORMAL"] = stream(model, normals);
    primitive.attributes["COLOR_0"] = stream(model, colors);
    primitive.indices = stream(model, indices, true);
    auto& node = model.nodes.emplace_back();
    node.name = person.name;
    node.mesh = 0;
    model.scenes.emplace_back().nodes.push_back(0);
    model.defaultScene = 0;

    gltf::TinyGLTF io;
    if (!io.WriteGltfSceneToFile(&model, file.string(), true, true, false, true))
        throw std::runtime_error("Cannot write " + file.string());
    gltf::Model check;
    std::string error, warning;
    if (!io.LoadBinaryFromFile(&check, &error, &warning, file.string()) ||
        check.buffers.at(0).data != model.buffers.at(0).data ||
        check.meshes.at(0).primitives.at(0).attributes != primitive.attributes)
        throw std::runtime_error("Round-trip failed for " + file.string() + " " + error);
    std::cout << file << "  " << unique.size() << " vertices, " << indices.size() / 3 << " triangles\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        fs::path directory = argc > 1 ? argv[1] : "large_assets/models";
        fs::create_directories(directory);
        exportResident(directory / "blossom.glb", {"Blossom", true, 0, 0, 2});
        toon::Character sprout{"Sprout", false, 2, 1, 0};
        sprout.face = 1;
        sprout.build = 2;
        sprout.outfitStyle = 1;
        exportResident(directory / "sprout.glb", sprout);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
