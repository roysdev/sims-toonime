#pragma once

#include <filesystem>
#include <memory>
#include <span>
#include <string>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

struct GLFWwindow;

namespace toon {

struct Vertex {
    glm::vec3 pos, normal;
    glm::vec4 color;
    glm::vec2 uv;
    float texture;
};

class Renderer {
  public:
    Renderer(GLFWwindow* window, const std::filesystem::path& shaderDirectory);
    ~Renderer();

    // Slot zero is white. Slots 1 to 11 accept RGBA8 with straight alpha.
    static constexpr int textureSlots = 12;
    void upload(int slot, int width, int height, const unsigned char* rgba);

    // Both spans contain triangles. UI positions are framebuffer pixels from top left.
    // World projection must use Vulkan Y orientation and the [0,1] depth range.
    void draw(std::span<const Vertex> world, std::span<const Vertex> ui, const glm::mat4& viewProjection,
              glm::vec4 clearColor, const std::string& screenshot = {});

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace toon
