#include "resident.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_EXTERNAL_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>

namespace toon {
namespace {

// Byte reads also work with interleaved data and unaligned buffer offsets.
template <class T> T valueAt(const unsigned char* p) {
    T value;
    std::memcpy(&value, p, sizeof(T));
    return value;
}

struct Attribute {
    const unsigned char* data{};
    size_t count{}, stride{};
    int type{};
    bool normalized{};

    Attribute(const tinygltf::Model& model, int index, int shape) {
        if (index == -1) return;
        const auto& a = model.accessors.at(index);
        const auto& view = model.bufferViews.at(a.bufferView);
        const auto& buffer = model.buffers.at(view.buffer).data;
        const int step = a.ByteStride(view);
        type = a.componentType;
        normalized = a.normalized;
        const int width = tinygltf::GetComponentSizeInBytes(type) * tinygltf::GetNumComponentsInType(shape);
        if (a.type != shape || a.sparse.isSparse || !a.count || width <= 0 || step < width ||
            view.byteOffset > buffer.size() || view.byteLength > buffer.size() - view.byteOffset ||
            a.byteOffset > view.byteLength || view.byteLength - a.byteOffset < size_t(width) ||
            a.count - 1 > (view.byteLength - a.byteOffset - width) / step)
            throw std::runtime_error("Unsupported or truncated GLB attribute");
        data = buffer.data() + view.byteOffset + a.byteOffset;
        count = a.count;
        stride = step;
    }

    const unsigned char* at(size_t i) const {
        if (i >= count) throw std::runtime_error("GLB vertex index out of range");
        return data + i * stride;
    }

    size_t index(size_t i) const {
        if (!data) return i;
        switch (type) {
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            return *at(i);
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
            return valueAt<uint16_t>(at(i));
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
            return valueAt<uint32_t>(at(i));
        default:
            throw std::runtime_error("Unsupported GLB index format");
        }
    }

    float channel(size_t i, int component) const {
        const auto* p = at(i);
        if (type == TINYGLTF_COMPONENT_TYPE_FLOAT) return valueAt<float>(p + component * 4);
        if (normalized && type == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
            return valueAt<uint16_t>(p + component * 2) / 65535.f;
        if (normalized && type == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) return p[component] / 255.f;
        throw std::runtime_error("Unsupported GLB attribute format");
    }

    glm::vec3 vector(size_t i) const { return {channel(i, 0), channel(i, 1), channel(i, 2)}; }
};

glm::mat4 localTransform(const tinygltf::Node& node) {
    if (node.matrix.size() == 16) return glm::mat4(glm::make_mat4(node.matrix.data()));
    glm::mat4 result(1);
    if (node.translation.size() == 3)
        result = glm::translate(result, glm::vec3(glm::make_vec3(node.translation.data())));
    if (node.rotation.size() == 4) {
        const auto& r = node.rotation;
        result *= glm::mat4_cast(glm::quat(float(r[3]), float(r[0]), float(r[1]), float(r[2])));
    }
    if (node.scale.size() == 3) result = glm::scale(result, glm::vec3(glm::make_vec3(node.scale.data())));
    return result;
}

struct Import {
    const tinygltf::Model& model;
    int slot;
    std::vector<Vertex> vertices;
    int image = -1;

    void primitive(const tinygltf::Primitive& p, const glm::mat4& transform) {
        if (p.mode != TINYGLTF_MODE_TRIANGLES) return;
        auto attribute = [&](const std::string& name) {
            auto found = p.attributes.find(name);
            return found == p.attributes.end() ? -1 : found->second;
        };
        const Attribute position(model, p.attributes.at("POSITION"), TINYGLTF_TYPE_VEC3);
        const Attribute normal(model, attribute("NORMAL"), TINYGLTF_TYPE_VEC3);
        const Attribute indices(model, p.indices, TINYGLTF_TYPE_SCALAR);
        const auto normalTransform = glm::transpose(glm::inverse(glm::mat3(transform)));
        const int colorId = attribute("COLOR_0");
        const int shape = colorId >= 0 && model.accessors.at(colorId).type == TINYGLTF_TYPE_VEC4
                              ? TINYGLTF_TYPE_VEC4
                              : TINYGLTF_TYPE_VEC3;
        const Attribute colors(model, colorId, shape);
        glm::vec3 factor(1);
        float texture = 0;
        int uvSet = 0;
        if (p.material >= 0) {
            const auto& material = model.materials.at(p.material).pbrMetallicRoughness;
            for (int k = 0; k < 3; ++k)
                factor[k] = float(material.baseColorFactor.at(k));
            const auto& base = material.baseColorTexture;
            if (base.index >= 0) {
                const int source = model.textures.at(base.index).source;
                if (source < 0 || (image >= 0 && image != source))
                    throw std::runtime_error("Expected one embedded base color atlas per resident");
                image = source;
                texture = float(slot);
                uvSet = base.texCoord;
            }
        }
        const Attribute uv(model, attribute("TEXCOORD_" + std::to_string(uvSet)), TINYGLTF_TYPE_VEC2);
        const size_t count = indices.data ? indices.count : position.count;
        if (count % 3) throw std::runtime_error("Incomplete GLB triangles");
        vertices.reserve(vertices.size() + count);
        for (size_t i = 0; i < count; i += 3) {
            Vertex tri[3];
            for (size_t j = 0; j < 3; ++j) {
                size_t index = indices.index(i + j);
                // glTF factors and vertex colors are linear. The renderer accepts sRGB tints.
                glm::vec3 color = factor;
                if (colors.data) color *= colors.vector(index);
                color = glm::pow(glm::clamp(color, 0.f, 1.f), glm::vec3(1.f / 2.2f));
                tri[j] = {glm::vec3(transform * glm::vec4(position.vector(index), 1)),
                          {},
                          {color, 1},
                          texture ? glm::vec2(uv.channel(index, 0), uv.channel(index, 1)) : glm::vec2(0),
                          texture};
                if (normal.data) tri[j].normal = normalTransform * normal.vector(index);
            }
            const auto side = glm::cross(tri[1].pos - tri[0].pos, tri[2].pos - tri[0].pos);
            if (!(glm::dot(side, side) > 0)) continue;
            for (auto& v : tri) {
                v.normal = glm::normalize(normal.data && glm::dot(v.normal, v.normal) > 0 ? v.normal : side);
                vertices.push_back(v);
            }
        }
    }

    void visit(int index, glm::mat4 transform, std::vector<bool>& visited) {
        const auto& node = model.nodes.at(index);
        if (visited[index]) throw std::runtime_error("Repeated node in GLB scene");
        visited[index] = true;
        transform *= localTransform(node);
        if (node.mesh >= 0)
            for (const auto& p : model.meshes.at(node.mesh).primitives)
                primitive(p, transform);
        for (int child : node.children)
            visit(child, transform, visited);
    }

    void read(Renderer& renderer) {
        std::vector<bool> visited(model.nodes.size());
        const auto& scene = model.scenes.at(std::max(0, model.defaultScene));
        for (int root : scene.nodes)
            visit(root, glm::mat4(1), visited);
        if (vertices.empty()) throw std::runtime_error("No resident triangles");
        glm::vec3 low = vertices.front().pos, high = low;
        for (const auto& v : vertices) {
            low = glm::min(low, v.pos);
            high = glm::max(high, v.pos);
        }
        if (!(high.y > low.y)) throw std::runtime_error("Resident has no height");
        glm::vec3 feet = (low + high) * .5f;
        feet.y = low.y;
        for (auto& v : vertices)
            v.pos = (v.pos - feet) * (1.85f / (high.y - low.y));
        if (image >= 0) {
            const auto& atlas = model.images.at(image);
            if (atlas.bits != 8 || atlas.component != 4 || atlas.width <= 0 || atlas.height <= 0 ||
                atlas.image.size() != size_t(atlas.width) * atlas.height * 4)
                throw std::runtime_error("Invalid resident texture");
            renderer.upload(slot, atlas.width, atlas.height, atlas.image.data());
        }
    }
};

} // namespace

void ResidentModels::load(Renderer& renderer, const std::filesystem::path& modelsDir) {
    for (int i = 0; i < 2; ++i) {
        models[i].clear();
        const auto path = modelsDir / (i == 0 ? "flor.glb" : "elio.glb");
        try {
            if (!std::filesystem::exists(path)) continue;
            tinygltf::TinyGLTF reader;
            tinygltf::Model model;
            std::string error, warning;
            if (!reader.LoadBinaryFromFile(&model, &error, &warning, path.string()))
                throw std::runtime_error(error);
            Import mesh{model, 5 + i};
            mesh.read(renderer);
            models[i] = std::move(mesh.vertices);
        } catch (const std::exception& error) {
            std::cerr << "Using built-in resident for " << path << " (" << error.what() << ")\n";
        }
    }
}

bool ResidentModels::available(bool female) const {
    return !models[female ? 0 : 1].empty();
}

void ResidentModels::draw(std::vector<Vertex>& vertices, const Game& game, const SceneOptions& options) const {
    if (!options.creator && game.size() <= 0) return;
    const float hour = options.previewHour >= 0 ? options.previewHour : float(game.minute) / 60;
    const float sun = options.creator ? 1.f : std::clamp(std::min(hour - 5, 20 - hour) * .5f, 0.f, 1.f);
    const glm::vec4 tint = glm::mix(glm::vec4(.56f, .64f, .79f, 1), glm::vec4(1), sun);

    // Keep the same resident indices as drawScene, even when focus moves to a built-in character.
    for (int i = 0; i < game.count(); ++i) {
        const auto& resident = game.member(i);
        if (options.creator) {
            if (i != game.selected() || !options.customModel) continue;
        } else if (!options.imported(i, game.selected()) || resident.working()) {
            continue;
        }
        const bool walking = !options.creator && !options.building && resident.moving() && game.speed > 0;
        const float stride = walking ? std::sin((options.seconds + i * .527f) * 10) : 0;
        const float angle = options.creator ? options.creatorYaw : resident.yaw;
        const float c = std::cos(angle), s = std::sin(angle);
        const glm::mat3 rotation({c, 0, -s}, {0, 1, 0}, {s, 0, c});
        const float height = .042f + .055f * std::abs(stride);
        const glm::vec3 origin =
            options.creator ? glm::vec3(0) : glm::vec3(float(resident.x), height, float(resident.z));
        const auto& mesh = models[resident.person.female ? 0 : 1];
        vertices.reserve(vertices.size() + mesh.size());
        for (auto v : mesh) {
            // Static exports have no skeleton. Blend stride smoothly below the hips.
            if (walking) {
                const float side = std::clamp(v.pos.x * 12.f, -1.f, 1.f);
                v.pos.z += side * stride * std::max(0.f, .82f - v.pos.y) * .32f;
            }
            v.pos = origin + rotation * v.pos;
            v.normal = rotation * v.normal;
            v.color *= tint;
            vertices.push_back(v);
        }
    }
}

} // namespace toon
