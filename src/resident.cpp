#include "resident.hpp"
#include "layout.hpp"
#include "measurements.hpp"
#include <type_traits>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <stb_image_resize2.h>

#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_EXTERNAL_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>

namespace toon {
glm::vec3 PortraitAtlas::sample(glm::vec2 uv) const {
    uv = glm::clamp(uv, glm::vec2(0), glm::vec2(1));
    int x = std::min(int(uv.x * width), width - 1), y = std::min(int(uv.y * height), height - 1);
    const auto* pixel = pixels.data() + 4 * (size_t(y) * width + x);
    return glm::vec3(pixel[0], pixel[1], pixel[2]) / 255.f;
}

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

using V = glm::vec3;
using M = glm::mat4;
struct Bone {
    std::string name;
    int parent = -1;
    M bind{1}, inverse{1};
    std::vector<float> times;
    std::vector<glm::quat> rotations;
    std::vector<float> offsets;
    std::vector<V> positions;
};
struct PointWeight {
    Vertex v{};
    glm::ivec4 joints{};
    glm::vec4 weights{};
    V local{}; // Bind position relative to the head joint, in units of joint-to-crown height.
    float hairMask{}, jacketMask{}, cheekMask{};
};
struct Rig {
    std::vector<Bone> bones;
    std::vector<PointWeight> points;
    std::vector<unsigned> triangles;
    float duration = 0;
    std::vector<unsigned char> pixels;
    int width{}, height{};
    float headSize{};
    float soleY{}, pelvisY{}, worldScale{};
    PortraitAtlas texture() const { return {pixels, width, height}; }
    void read(const tinygltf::Model& model, int slot, Renderer& renderer) {
        const auto& skin = model.skins.at(0);
        Attribute matrices(model, skin.inverseBindMatrices, TINYGLTF_TYPE_MAT4);
        if (matrices.count != skin.joints.size() || matrices.type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
            matrices.count > 256)
            throw std::runtime_error("Unexpected inverse bind matrices");
        std::vector<int> indices(model.nodes.size(), -1);
        bones.resize(skin.joints.size());
        for (int i = 0; i < int(bones.size()); ++i) {
            indices.at(skin.joints[i]) = i;
            auto& b = bones[i];
            b.name = model.nodes.at(skin.joints[i]).name;
            b.name.erase(0, b.name.find_last_of(':') + 1);
            std::memcpy(glm::value_ptr(b.inverse), matrices.at(i), sizeof(M));
            b.bind = glm::inverse(b.inverse);
        }
        for (int i = 0; i < int(bones.size()); ++i)
            for (int child : model.nodes.at(skin.joints[i]).children)
                if (int j = indices.at(child); j >= 0) {
                    if (j <= i) throw std::runtime_error("Expected parent-first UE5 joints");
                    bones[j].parent = i;
                }
        auto id = [&](std::string_view name) {
            for (int i = 0; i < int(bones.size()); ++i)
                if (bones[i].name == name) return i;
            throw std::runtime_error("Missing UE5 joint " + std::string(name));
        };
        auto chain = [&](std::initializer_list<const char*> names) {
            int parent = -1;
            for (auto name : names) {
                int i = id(name);
                if (parent >= 0 && bones[i].parent != parent)
                    throw std::runtime_error("Incompatible mannequin hierarchy");
                parent = i;
            }
        };
        chain({"root", "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01",
               "neck_02", "head"});
        chain({"clavicle_l", "upperarm_l", "lowerarm_l", "hand_l"});
        chain({"clavicle_r", "upperarm_r", "lowerarm_r", "hand_r"});
        chain({"pelvis", "thigh_l", "calf_l", "foot_l", "ball_l"});
        chain({"pelvis", "thigh_r", "calf_r", "foot_r", "ball_r"});
        const V pivot(bones[id("head")].bind[3]);
        const auto& clip = model.animations.at(0);
        for (auto& channel : clip.channels) {
            int joint = indices.at(channel.target_node);
            if (joint < 0 || channel.target_path == "scale") continue;
            auto& b = bones[joint];
            auto& s = clip.samplers.at(channel.sampler);
            bool rotate = channel.target_path == "rotation";
            Attribute t(model, s.input, TINYGLTF_TYPE_SCALAR);
            Attribute a(model, s.output, rotate ? TINYGLTF_TYPE_VEC4 : TINYGLTF_TYPE_VEC3);
            if (!t.count || t.count != a.count || s.interpolation != "LINEAR")
                throw std::runtime_error("Expected linear walk clip");
            auto& times = rotate ? b.times : b.offsets;
            for (size_t k = 0; k < t.count; k++) {
                float key = t.channel(k, 0);
                if (!std::isfinite(key) || key < 0 || (!times.empty() && key <= times.back()))
                    throw std::runtime_error("Invalid walk timing");
                times.push_back(key);
                if (rotate)
                    b.rotations.emplace_back(a.channel(k, 3), a.channel(k, 0), a.channel(k, 1),
                                             a.channel(k, 2));
                else
                    b.positions.push_back(a.vector(k));
            }
            duration = std::max(duration, times.back());
        }
        if (duration <= 0) throw std::runtime_error("Empty walk");
        const auto& mesh = model.meshes.at(0);
        int atlas = -1;
        float top = pivot.y;
        soleY = pelvisY = bones[id("pelvis")].bind[3].y;
        for (const auto& p : mesh.primitives) {
            const auto& material = model.materials.at(p.material).pbrMetallicRoughness;
            int source = model.textures.at(material.baseColorTexture.index).source;
            if (atlas != -1 && source != atlas) throw std::runtime_error("Expected a packed Meshy atlas");
            atlas = source;
            Attribute coords(model, p.attributes.at("POSITION"), TINYGLTF_TYPE_VEC3);
            Attribute normals(model, p.attributes.at("NORMAL"), TINYGLTF_TYPE_VEC3);
            Attribute uv(model, p.attributes.at("TEXCOORD_0"), TINYGLTF_TYPE_VEC2);
            Attribute j(model, p.attributes.at("JOINTS_0"), TINYGLTF_TYPE_VEC4);
            Attribute w(model, p.attributes.at("WEIGHTS_0"), TINYGLTF_TYPE_VEC4);
            Attribute index(model, p.indices, TINYGLTF_TYPE_SCALAR);
            if (index.count % 3 || !index.count || (j.type != 5121 && j.type != 5123))
                throw std::runtime_error("Invalid joint or triangle data");
            const auto start = unsigned(points.size());
            for (size_t i = 0; i < coords.count; ++i) {
                PointWeight a;
                a.v = {coords.vector(i),
                       normals.vector(i),
                       glm::vec4(1),
                       {uv.channel(i, 0), uv.channel(i, 1)},
                       float(slot)};
                top = std::max(top, a.v.pos.y);
                soleY = std::min(soleY, a.v.pos.y);
                for (int k = 0; k < 4; ++k) {
                    a.joints[k] = j.type == 5121 ? j.at(i)[k] : valueAt<uint16_t>(j.at(i) + k * 2);
                    if (a.joints[k] >= int(bones.size())) throw std::runtime_error("Missing joint");
                    a.weights[k] = w.channel(i, k);
                }
                float total = glm::dot(a.weights, glm::vec4(1));
                if (!std::isfinite(total) || total < .001f ||
                    glm::any(glm::lessThan(a.weights, glm::vec4(0))) || !std::isfinite(a.v.uv.x + a.v.uv.y))
                    throw std::runtime_error("Invalid skin weights or UV");
                a.weights /= total;
                points.push_back(a);
            }
            for (size_t i = 0; i < index.count; i++) {
                auto k = index.index(i);
                if (k >= coords.count) throw std::runtime_error("Missing vertex");
                triangles.push_back(start + unsigned(k));
            }
        }
        const auto& image = model.images.at(atlas);
        width = image.width;
        height = image.height;
        headSize = top - pivot.y;
        if (!(headSize > 0 && soleY < pelvisY && pelvisY < pivot.y) || !std::isfinite(top - soleY) ||
            image.bits != 8 || image.component != 4 ||
            width < 1 || height < 1 ||
            image.image.size() != size_t(width) * height * 4)
            throw std::runtime_error("Invalid Meshy texture or scale");
        // The two GLBs each have one atlas. Use the bind pose to separate the scalp
        // from similarly colored eyes and clothing, independent of the current pose.
        const PortraitAtlas atlasView{image.image, width, height};
        const bool flor = slot == 5;
        // Calibrate once from the unmodified bind pose. Hair, gait and seated poses
        // must never change the scale of the body or its joint translations.
        worldScale = metric::residentHeight(flor) / (top - soleY);
        for (auto& point : points) {
            auto& v = point.v;
            const V q = point.local = (v.pos - pivot) / headSize;
            const V c = atlasView.sample(v.uv);
            float face = glm::smoothstep(.04f, .20f, q.y) * glm::smoothstep(.18f, .31f, q.z) *
                         (1 - glm::smoothstep(.22f, .31f, std::abs(q.x))) *
                         (1 - glm::smoothstep(.44f, .54f, q.y));
            point.hairMask = glm::smoothstep(-.06f, .07f, q.y) * (flor ? 1 - face : 1.f);
            point.jacketMask = glm::smoothstep(.85f, flor ? .9f : 1.055f, v.pos.y) *
                               (1 - glm::smoothstep(.0f, .09f, q.y));
            // Both atlases have stray white flecks just outside the lower lids.
            // Protect the actual eye and only correct pale pigment on the cheek.
            float x = std::abs(q.x - (flor ? 0.f : .012f));
            float lid = flor ? .375f : .412f;
            float corner = glm::smoothstep(.15f, .20f, x);
            point.cheekMask = face * (1 - glm::smoothstep(lid - .015f, lid + .012f, q.y - .038f * corner));
            bool hair = flor ? c.r < .46f : c.b > c.r && c.g < .21f;
            if (point.hairMask > .5f && hair)
                v.surface = Surface::Hair;
            else if (q.y > .05f || (v.pos.y > .85f && c.r > 1.13f * c.g && c.r < 1.75f * c.g && c.g > c.b))
                v.surface = Surface::Skin;
            else
                v.surface = Surface::Cloth;
            if (v.surface == Surface::Skin && face > 0) {
                // Soften extra light bands on the small nose and lip triangles.
                V broad = glm::normalize(V(q.x, q.y - .36f, q.z));
                v.normal = glm::normalize(glm::mix(v.normal, broad, face * .62f));
            }
        }
        renderer.upload(slot, width, height, image.image.data());
        // Retain a smaller mip for the 128 px CPU portraits.
        width = std::min(width, 1024);
        height = std::min(height, 1024);
        pixels.resize(size_t(width) * height * 4);
        if (!stbir_resize_uint8_srgb(image.image.data(), image.width, image.height, 0, pixels.data(),
                                     width, height, 0, STBIR_RGBA))
            throw std::runtime_error("Cannot downsample Meshy atlas");
    }

    template <class T>
    static T interpolate(const std::vector<float>& ts, const std::vector<T>& values, float t, T fallback) {
        if (ts.empty()) return fallback;
        auto i = size_t(std::upper_bound(ts.begin(), ts.end(), t) - ts.begin());
        if (!i) return values.front();
        if (i == ts.size()) return values.back();
        float f = (t - ts[i - 1]) / (ts[i] - ts[i - 1]);
        if constexpr (std::is_same_v<T, glm::quat>)
            return glm::slerp(values[i - 1], values[i], f);
        else
            return glm::mix(values[i - 1], values[i], f);
    }

    std::vector<M> pose(float seconds, bool walking, bool talking, Tool use, bool reference) const {
        std::vector<M> delta(bones.size(), M(1));
        if (reference) return delta;
        float phase = std::fmod(seconds * 1.85f, duration);
        const auto support = metric::seatFor(use);
        const bool seat = support.height > 0;
        // The fitted pelvis joint is 14 cm above the seated garment.
        const float seatedPelvis = support.height + .14f;
        const bool reach =
            use == Tool::Fridge || use == Tool::Sink || use == Tool::Counter || use == Tool::Bookcase;
        for (size_t i = 0; i < bones.size(); i++) {
            auto& b = bones[i];
            M parent = b.parent < 0 ? M(1) : delta[b.parent];
            if (walking) {
                M base = b.parent < 0 ? M(1) : bones[b.parent].bind;
                M local = glm::inverse(base) * b.bind;
                V tr = interpolate(b.offsets, b.positions, phase, V(local[3]));
                auto rot = interpolate(b.times, b.rotations, phase, glm::quat_cast(local));
                delta[i] = parent * base * glm::translate(M(1), tr) * glm::mat4_cast(rot) * b.inverse;
                continue;
            }
            V pivot(b.bind[3]);
            auto& name = b.name;
            const float side = name.ends_with("_l") ? 1.f : -1.f;
            const V x(1, 0, 0), y(0, 1, 0);
            M turn(1);
            // Aim the anatomical axis in world space, keeping each mannequin joint's local basis.
            auto joint = [&](const char* next) {
                auto child = std::find_if(bones.begin(), bones.end(), [&](auto& a) { return a.name == next; });
                return V(child->bind[3]);
            };
            auto aim = [&](const char* next, V direction) {
                auto v = glm::normalize(joint(next) - pivot);
                auto goal = glm::transpose(glm::mat3(parent)) * glm::normalize(direction);
                return glm::mat4_cast(glm::quat(v, goal));
            };
            if (name == "upperarm_l" || name == "upperarm_r") {
                float lift = use == Tool::Desk ? -.12f : reach ? 1.75f : seat ? .44f : talking ? .26f : .02f;
                turn = aim(side > 0 ? "lowerarm_l" : "lowerarm_r",
                           {side * .24f, -1, lift + .055f * std::sin(seconds * 2.f)});
            } else if ((name == "lowerarm_l" || name == "lowerarm_r") && use == Tool::Desk) {
                // Aim the wrist above the keys from the actual posed elbow.
                V elbow = V(parent * glm::vec4(pivot, 1));
                elbow.y -= pelvisY;
                elbow *= worldScale;
                elbow.y += seatedPelvis;
                V wrist{side * .13f, metric::deskTop + .048f, support.z - .16f};
                turn = aim(side > 0 ? "hand_l" : "hand_r", wrist - elbow);
            } else if (name == "lowerarm_l" || name == "lowerarm_r") {
                float lift = reach ? .46f : seat ? -.17f : talking ? -.6f + .65f * std::sin(seconds * 4) : -1;
                turn = aim(side > 0 ? "hand_l" : "hand_r", {side * (seat || talking ? -.25f : .07f), lift,
                                                            reach || seat || talking ? 1.f : .22f});
            } else if ((name == "thigh_l" || name == "thigh_r") && seat) {
                // Solve the thigh pitch with a vertical shin and a flat shoe.
                const char* knee = side > 0 ? "calf_l" : "calf_r";
                const V calf = joint(knee), foot = joint(side > 0 ? "foot_l" : "foot_r");
                float hip = seatedPelvis / worldScale + pivot.y - pelvisY;
                float rise = foot.y - soleY + glm::length(calf - foot) - hip;
                float slope = std::clamp(rise / glm::length(calf - pivot), -.95f, .95f);
                V forward = glm::normalize(V(side * .13f, 0, 1));
                turn = aim(knee, forward * std::sqrt(1 - slope * slope) + y * slope);
            } else if ((name == "calf_l" || name == "calf_r") && seat)
                turn = aim(side > 0 ? "foot_l" : "foot_r", {0, -1, .035f});
            else if (seat && (name == "foot_l" || name == "foot_r"))
                turn = glm::mat4(glm::transpose(glm::mat3(parent)));
            else if (name == "head")
                turn = glm::rotate(M(1), .064f * std::sin(seconds * 1.46f), y) *
                       glm::rotate(M(1),
                                   talking ? .104f * std::sin(seconds * 5) : .016f * std::sin(seconds * 2), x);
            else if (name == "spine_01")
                turn = glm::rotate(M(1), (use == Tool::Bed ? .13f : 0.f) + .016f * std::sin(seconds * 2.4f), x);
            delta[i] = parent * glm::translate(M(1), pivot) * turn * glm::translate(M(1), -pivot);
        }
        return delta;
    }

    // Deform the continuous mesh in bind space. Vertices at a UV seam must move
    // together, so all shape falloffs depend on position alone.
    V shape(const PointWeight& point, const Character& person) const {
        V q = point.local;
        V offset(0);
        if (person.face) {
            float jaw = glm::smoothstep(-.04f, .13f, q.y) * (1 - glm::smoothstep(.18f, .41f, q.y)) *
                        glm::smoothstep(.09f, .29f, q.z);
            offset.x = q.x * jaw * (person.face == 1 ? -.14f : .15f);
            offset.y = jaw * (person.face == 1 ? -.025f : .018f);
        }
        if (person.hairStyle) {
            float crown = glm::smoothstep(.46f, .98f, q.y);
            float sides = glm::smoothstep(.21f, .40f, std::abs(q.x)) * glm::smoothstep(0.f, .5f, q.y);
            if (person.hairStyle == 1) offset.x += .16f * crown;
            if (person.hairStyle == 2) {
                offset.x += .20f * sides * q.x;
                offset.z += .10f * crown * q.z;
            }
            if (person.hairStyle == 3) {
                offset.y += .15f * crown;
                offset.z -= .11f * crown;
            }
        }
        return point.v.pos + offset * headSize;
    }

    void append(std::vector<Vertex>& out, const Resident& r, const SceneOptions& view, const Object* item,
                float time, int member) const {
        const auto& person = r.person;
        bool walking = r.moving() && !view.creator && !view.building;
        Tool use = item ? item->type : Tool::Count;
        auto seat = metric::seatFor(use);
        auto palette = pose(time, walking, r.socializing(), use, view.creator);
        float angle = view.creator ? view.creatorYaw : r.yaw;
        V origin = view.creator ? V(0) : V(r.x, metric::floorY, r.z);
        if (seat.height || use == Tool::Bed || use == Tool::Shower) {
            auto c = centerOf(*item);
            origin = {c.x, metric::floorY, c.z};
            angle = rotationRadians(item->rotation);
        }
        glm::mat3 axes(glm::rotate(M(1), angle, V(0, 1, 0)));
        if (seat.height) {
            origin += axes * V(0, 0, seat.z);
            if (use == Tool::Desk) axes = axes * glm::mat3(-1, 0, 0, 0, 1, 0, 0, 0, -1);
        }
        if (use == Tool::Bed) {
            origin += axes * V(metric::sleepingCrownX + metric::residentHeight(person.female),
                               metric::sleepingBackY, 0);
            axes = axes * glm::mat3(0, 0, -1, -1, 0, 0, 0, 1, 0);
        }
        if (use == Tool::Shower) origin.y += metric::showerTray;
        std::vector<Vertex> posed;
        posed.reserve(points.size());
        float bodyWidth = person.build == 1 ? .90f : person.build == 2 ? 1.125f : 1;
        float bottom = 100;
        for (const auto& a : points) {
            M skinning(0);
            for (int i = 0; i < 4; i++)
                if (a.weights[i] > 0) skinning += palette[a.joints[i]] * a.weights[i];
            Vertex v = a.v;
            float band = person.female ? 1.21f : 1.32f;
            bool stripe = person.outfitStyle == 2 &&
                          (std::abs(v.pos.x) > .25f || std::abs(v.pos.y - band) < .055f);
            // Meshy slots use color for the palette index and three region masks.
            v.color = {float(member), a.hairMask, stripe ? -a.jacketMask : a.jacketMask, a.cheekMask};
            v.pos = V(skinning * glm::vec4(shape(a, person), 1));
            v.pos.y -= soleY;
            v.pos *= worldScale;
            float width = glm::mix(bodyWidth, 1.f, glm::smoothstep(-.4f, 0.f, a.local.y));
            v.pos.x *= width;
            v.normal = glm::mat3(skinning) * v.normal;
            v.normal.x /= width;
            bottom = std::min(bottom, v.pos.y);
            v.normal = glm::normalize(axes * v.normal);
            v.pos = axes * v.pos;
            posed.push_back(v);
        }
        if (use != Tool::Bed && !view.creator) origin.y -= bottom;
        out.reserve(out.size() + triangles.size());
        for (unsigned index : triangles) {
            auto v = posed[index];
            v.pos += origin;
            out.push_back(v);
        }
    }
};
} // namespace

struct ResidentModels::Model : Rig {};

void ResidentModels::load(Renderer& renderer, const std::filesystem::path& dir) {
    for (int i = 0; i < 2; ++i) {
        auto path = dir / (i ? "elio-meshy.glb" : "flor-meshy.glb");
        models[i].reset();
        if (!std::filesystem::exists(path)) continue;
        try {
            tinygltf::TinyGLTF reader;
            tinygltf::Model source;
            std::string warning, error;
            if (!reader.LoadBinaryFromFile(&source, &error, &warning, path.string()))
                throw std::runtime_error(error);
            auto model = std::make_shared<Model>();
            model->read(source, 5 + i, renderer);
            models[i] = std::move(model);
        } catch (const std::exception& e) {
            std::cerr << "Using built-in resident for " << path << " (" << e.what() << ")\n";
        }
    }
}
bool ResidentModels::available(bool female) const {
    return bool(models[female ? 0 : 1]);
}
PortraitAtlas ResidentModels::portrait(std::vector<Vertex>& mesh, const Character& person) const {
    const auto& rig = models[person.female ? 0 : 1];
    if (!rig) return {};
    Resident resident;
    resident.person = person;
    SceneOptions view;
    view.creator = true;
    rig->append(mesh, resident, view, nullptr, 0, 0);
    return rig->texture();
}
void ResidentModels::draw(std::vector<Vertex>& out, const Game& game, const SceneOptions& view) const {
    if (!view.creator && game.size() <= 0) return;
    for (int i = 0; i < game.count(); i++) {
        const auto& a = game.member(i);
        if (view.creator ? i != game.selected() || !view.customModel
                         : a.working() || !view.imported(i, game.selected()))
            continue;
        const auto& rig = models[a.person.female ? 0 : 1];
        if (rig)
            rig->append(out, a, view, view.creator || view.building ? nullptr : game.activeObject(i),
                        view.seconds + i * .43f, i);
    }
}
} // namespace toon
