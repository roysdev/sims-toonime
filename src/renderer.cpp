#include "renderer.hpp"

#include <vulkan/vulkan.h>
#include <GLFW/glfw3.h>
#include <stb_image_write.h>
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image_resize2.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace toon {
namespace {

constexpr uint32_t slotCount = Renderer::textureSlots;
constexpr uint32_t firstMipmappedSlot = 5;
constexpr auto forever = std::numeric_limits<uint64_t>::max();
constexpr auto textureFormat = VK_FORMAT_R8G8B8A8_UNORM;

void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (VkResult " + std::to_string(result) + ")");
}

// Handles are filled in place so the owner can clean up partial initialization.
struct Buffer {
    VkBuffer handle{};
    VkDeviceMemory memory{};
    VkDeviceSize capacity{};
    std::byte* mapped{};

    void reset(VkDevice device) {
        if (mapped) vkUnmapMemory(device, memory);
        vkDestroyBuffer(device, handle, nullptr);
        vkFreeMemory(device, memory, nullptr);
        *this = {};
    }
};

struct Image {
    VkImage handle{};
    VkDeviceMemory memory{};
    VkImageView view{};
    VkExtent2D extent{};

    void reset(VkDevice device) {
        vkDestroyImageView(device, view, nullptr);
        vkDestroyImage(device, handle, nullptr);
        vkFreeMemory(device, memory, nullptr);
        *this = {};
    }
};

struct BackBuffer {
    VkImage handle{};
    VkImageView view{};
    VkFramebuffer framebuffer{};
    // Acquiring this exact image again guarantees presentation finished using the semaphore.
    VkSemaphore rendered{};
};

struct Projection {
    glm::mat4 transform;
    uint32_t overlay;
};

struct Shader {
    VkDevice device;
    VkShaderModule handle{};

    Shader(VkDevice device, const std::filesystem::path& path) : device(device) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        const std::streamoff size = file.tellg();
        if (size <= 0 || size % 4 != 0) throw std::runtime_error("Invalid or missing shader: " + path.string());
        std::vector<uint32_t> bytes(static_cast<size_t>(size) / 4);
        if (!file.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size))
            throw std::runtime_error("Could not read shader: " + path.string());
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = static_cast<size_t>(size);
        info.pCode = bytes.data();
        check(vkCreateShaderModule(device, &info, nullptr, &handle), "Create shader module");
    }

    ~Shader() { vkDestroyShaderModule(device, handle, nullptr); }
};

float linear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

VkSurfaceFormatKHR surfaceFormat(VkPhysicalDevice gpu, VkSurfaceKHR surface) {
    uint32_t count = 0;
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, nullptr), "Count surface formats");
    std::vector<VkSurfaceFormatKHR> formats(count);
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats.data()), "Read surface formats");
    if (count == 1 && formats[0].format == VK_FORMAT_UNDEFINED)
        return {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    for (VkFormat desired :
         {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB})
        for (const auto& format : formats)
            if (format.format == desired && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                return format;
    throw std::runtime_error("No compatible 8-bit Vulkan surface format");
}

} // namespace

struct Renderer::Impl {
    GLFWwindow* window{};
    std::filesystem::path shaders;
    VkInstance instance{};
    VkSurfaceKHR surface{};
    VkPhysicalDevice gpu{};
    VkDevice device{};
    VkQueue queue{};
    uint32_t family{};
    VkCommandPool commands{};
    VkCommandBuffer cmd{};
    VkFence finished{};
    VkSemaphore acquired{};

    VkSampler sampler{}, pointSampler{}, materialSampler{};
    Image materialMaps;
    bool anisotropy{};
    Buffer frame;
    struct Target {
        VkRenderPass pass{};
        VkFramebuffer buffer{};
        VkPipeline pipeline{}, residents{};
        Image color, depth;
        void reset(VkDevice device) {
            vkDestroyPipeline(device, pipeline, nullptr);
            vkDestroyPipeline(device, residents, nullptr);
            vkDestroyFramebuffer(device, buffer, nullptr);
            vkDestroyRenderPass(device, pass, nullptr);
            color.reset(device);
            depth.reset(device);
            *this = {};
        }
    } scene, shadow;
    static constexpr VkExtent2D shadowSize{2048, 2048};
    VkDescriptorSetLayout descriptorLayout{};
    VkDescriptorPool pool{};
    VkDescriptorSet descriptors{};
    VkPipelineLayout layout{};
    std::array<Image, slotCount> textures{};
    // Solid triangles, then glass. The moving batch also holds the interface.
    struct Batch {
        Buffer buffer;
        uint32_t solid{}, glass{};
    } backdrop, moving;
    struct Model {
        Buffer vertices, triangles;
        uint32_t count{};
    };
    std::array<Model, 2> models;
    static constexpr size_t maxResidents = std::tuple_size_v<decltype(Lighting::residents)>;
    Buffer poses;
    Buffer staging;

    VkSwapchainKHR swapchain{};
    VkExtent2D extent{};
    VkFormat format{};
    VkFormat depthFormat{};
    VkSampleCountFlagBits samples{};
    bool supportsCapture{};
    bool resize{};
    VkRenderPass pass{};
    VkPipeline glassPipeline{}, worldPipeline{}, uiPipeline{};
    Image color, depth;
    std::vector<BackBuffer> images;

    ~Impl() {
        if (device) {
            vkDeviceWaitIdle(device);
            releaseSwapchain();
            vkDestroyCommandPool(device, commands, nullptr);
            vkDestroyFence(device, finished, nullptr);
            vkDestroySemaphore(device, acquired, nullptr);
            vkDestroyPipelineLayout(device, layout, nullptr);
            vkDestroyDescriptorPool(device, pool, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptorLayout, nullptr);
            vkDestroySampler(device, sampler, nullptr);
            for (auto& texture : textures)
                texture.reset(device);
            frame.reset(device);
            vkDestroySampler(device, pointSampler, nullptr);
            vkDestroySampler(device, materialSampler, nullptr);
            materialMaps.reset(device);
            backdrop.buffer.reset(device);
            moving.buffer.reset(device);
            for (auto& model : models) {
                model.vertices.reset(device);
                model.triangles.reset(device);
            }
            poses.reset(device);
            staging.reset(device);
            vkDestroyDevice(device, nullptr);
        }
        if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }

    void initialize() {
        uint32_t count = 0;
        const char** extensions = glfwGetRequiredInstanceExtensions(&count);
        if (!extensions) throw std::runtime_error("GLFW could not find a Vulkan driver");
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "Daybloom";
        app.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo setup{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        setup.pApplicationInfo = &app;
        setup.enabledExtensionCount = count;
        setup.ppEnabledExtensionNames = extensions;
        check(vkCreateInstance(&setup, nullptr, &instance), "Create Vulkan instance");
        check(glfwCreateWindowSurface(instance, window, nullptr, &surface), "Create window surface");

        check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Count GPUs");
        std::vector<VkPhysicalDevice> devices(count);
        check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "Enumerate GPUs");
        int best = 0;
        for (auto candidate : devices) {
            uint32_t num = 0;
            if (vkEnumerateDeviceExtensionProperties(candidate, nullptr, &num, nullptr) != VK_SUCCESS) continue;
            std::vector<VkExtensionProperties> available(num);
            if (vkEnumerateDeviceExtensionProperties(candidate, nullptr, &num, available.data()) != VK_SUCCESS)
                continue;
            if (std::none_of(available.begin(), available.end(), [](const auto& ext) {
                    return std::strcmp(ext.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
                }))
                continue;
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &num, nullptr);
            std::vector<VkQueueFamilyProperties> families(num);
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &num, families.data());
            for (uint32_t i = 0; i < num; ++i) {
                VkBool32 present = VK_FALSE;
                if (!(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) ||
                    vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, surface, &present) != VK_SUCCESS ||
                    !present)
                    continue;
                VkPhysicalDeviceProperties properties;
                vkGetPhysicalDeviceProperties(candidate, &properties);
                const int rank = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 3
                                 : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                                                   : 1;
                if (rank > best) {
                    best = rank;
                    gpu = candidate;
                    family = i;
                }
                break;
            }
        }
        if (!gpu) throw std::runtime_error("No Vulkan graphics device can present to this window");

        const float priority = 1.f;
        VkDeviceQueueCreateInfo queues{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queues.queueFamilyIndex = family;
        queues.queueCount = 1;
        queues.pQueuePriorities = &priority;
        const char* extension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        VkDeviceCreateInfo dev{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dev.queueCreateInfoCount = 1;
        dev.pQueueCreateInfos = &queues;
        dev.enabledExtensionCount = 1;
        dev.ppEnabledExtensionNames = &extension;
        VkPhysicalDeviceFeatures available{}, features{};
        vkGetPhysicalDeviceFeatures(gpu, &available);
        features.samplerAnisotropy = available.samplerAnisotropy;
        anisotropy = available.samplerAnisotropy == VK_TRUE;
        dev.pEnabledFeatures = &features;
        check(vkCreateDevice(gpu, &dev, nullptr, &device), "Create device");
        vkGetDeviceQueue(device, family, 0, &queue);

        VkCommandPoolCreateInfo commandPool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        commandPool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        commandPool.queueFamilyIndex = family;
        check(vkCreateCommandPool(device, &commandPool, nullptr, &commands), "Create command pool");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = commands;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(device, &allocate, &cmd), "Allocate command buffer");
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(device, &sem, nullptr, &acquired), "Create acquire semaphore");
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        check(vkCreateFence(device, &fence, nullptr, &finished), "Create render fence");
        createBindings();
        constexpr unsigned char white[] = {255, 255, 255, 255};
        upload(0, 1, 1, white);
        // A flat, white, fully rough set keeps the binding valid until the materials load.
        constexpr unsigned char plain[] = {255, 255, 255, 255, 128, 128, 255, 0};
        uploadMaterials(1, 2, 1, plain);
    }

    void createBindings() {
        VkSamplerCreateInfo filter{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        filter.minFilter = filter.magFilter = VK_FILTER_LINEAR;
        filter.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        filter.maxLod = VK_LOD_CLAMP_NONE;
        filter.addressModeU = filter.addressModeV = filter.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(device, &filter, nullptr, &sampler), "Create texture sampler");

        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(gpu, &properties);
        auto repeat = filter;
        repeat.addressModeU = repeat.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        repeat.anisotropyEnable = anisotropy;
        repeat.maxAnisotropy = anisotropy ? std::min(8.f, properties.limits.maxSamplerAnisotropy) : 1.f;
        check(vkCreateSampler(device, &repeat, nullptr, &materialSampler), "Create material sampler");

        filter.minFilter = filter.magFilter = VK_FILTER_NEAREST;
        filter.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        check(vkCreateSampler(device, &filter, nullptr, &pointSampler), "Create depth sampler");
        ensureBuffer(frame, sizeof(Lighting), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        const auto sampled = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        const auto frag = VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutBinding bindings[] = {
            {0, sampled, slotCount, frag, nullptr},
            {1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, frag | VK_SHADER_STAGE_VERTEX_BIT, nullptr},
            {2, sampled, 1, frag, nullptr},
            {3, sampled, 1, frag, nullptr},
            {4, sampled, 1, frag, nullptr},
            {5, sampled, 1, frag, nullptr},
            {6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        set.bindingCount = std::size(bindings);
        set.pBindings = bindings;
        check(vkCreateDescriptorSetLayout(device, &set, nullptr, &descriptorLayout),
              "Create descriptor layout");
        VkDescriptorPoolSize sizes[] = {{sampled, slotCount + 4},
                                        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
                                        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
        VkDescriptorPoolCreateInfo desc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        desc.maxSets = 1;
        desc.poolSizeCount = std::size(sizes);
        desc.pPoolSizes = sizes;
        check(vkCreateDescriptorPool(device, &desc, nullptr, &pool), "Create descriptor pool");
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &descriptorLayout;
        check(vkAllocateDescriptorSets(device, &alloc, &descriptors), "Allocate descriptor set");
        ensureBuffer(poses, sizeof(ResidentPose) * maxResidents, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const VkDescriptorBufferInfo skeletons{poses.handle, 0, poses.capacity};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = descriptors;
        write.dstBinding = 6;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &skeletons;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);

        VkPushConstantRange camera{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Projection)};
        VkPipelineLayoutCreateInfo pipeline{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pipeline.setLayoutCount = 1;
        pipeline.pSetLayouts = &descriptorLayout;
        pipeline.pushConstantRangeCount = 1;
        pipeline.pPushConstantRanges = &camera;
        check(vkCreatePipelineLayout(device, &pipeline, nullptr, &layout), "Create pipeline layout");
    }

    VkDeviceMemory allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags required,
                            VkMemoryPropertyFlags preferred = 0) {
        VkPhysicalDeviceMemoryProperties memory;
        vkGetPhysicalDeviceMemoryProperties(gpu, &memory);
        for (auto flags : {required | preferred, required}) {
            for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
                if (!(requirements.memoryTypeBits & (1u << i)) ||
                    (memory.memoryTypes[i].propertyFlags & flags) != flags)
                    continue;
                VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                allocation.memoryTypeIndex = i;
                allocation.allocationSize = requirements.size;
                VkDeviceMemory block;
                const VkResult result = vkAllocateMemory(device, &allocation, nullptr, &block);
                if (result == VK_SUCCESS) return block;
                // The preferred heap can be as small as 256 MB and is shared with other programs.
                if (flags == required) check(result, "Allocate GPU memory");
            }
        }
        throw std::runtime_error("No compatible Vulkan memory type");
    }

    void ensureBuffer(Buffer& buffer, VkDeviceSize bytes, VkBufferUsageFlags usage) {
        if (buffer.capacity >= bytes) return;
        buffer.reset(device);
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = bytes;
        info.usage = usage;
        check(vkCreateBuffer(device, &info, nullptr, &buffer.handle), "Create buffer");
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(device, buffer.handle, &req);
        // The shadow and scene passes both read all the geometry. Write it straight into video memory
        // where the driver allows it, so the GPU doesn't fetch it across the bus twice.
        constexpr VkBufferUsageFlags geometry = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                                VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        buffer.memory = allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                 usage & geometry ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : 0);
        check(vkBindBufferMemory(device, buffer.handle, buffer.memory, 0), "Bind buffer");
        void* address{};
        check(vkMapMemory(device, buffer.memory, 0, bytes, 0, &address), "Map buffer");
        buffer.mapped = static_cast<std::byte*>(address);
        buffer.capacity = bytes;
    }

    VkImageView createView(VkImage image, VkFormat type, VkImageAspectFlags aspect, uint32_t levels = 1,
                           uint32_t layers = 1) {
        VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        info.image = image;
        info.format = type;
        info.viewType = layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        info.subresourceRange = {aspect, 0, levels, 0, layers};
        VkImageView view;
        check(vkCreateImageView(device, &info, nullptr, &view), "Create image view");
        return view;
    }

    void createImage(Image& image, VkExtent2D size, VkFormat type, VkSampleCountFlagBits count,
                     VkImageUsageFlags usage, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT,
                     uint32_t levels = 1, uint32_t layers = 1) {
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = type;
        info.extent = {size.width, size.height, 1};
        info.mipLevels = levels;
        info.arrayLayers = layers;
        info.samples = count;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        check(vkCreateImage(device, &info, nullptr, &image.handle), "Create image");
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(device, image.handle, &req);
        image.memory = allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkBindImageMemory(device, image.handle, image.memory, 0), "Bind image");
        image.view = createView(image.handle, type, aspect, levels, layers);
        image.extent = size;
    }

    // A single outstanding render submission owns the shared depth, MSAA and mapped buffers.
    void wait() { check(vkWaitForFences(device, 1, &finished, VK_TRUE, forever), "Wait for graphics queue"); }

    void begin() {
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd, &info), "Begin recording");
    }

    void submit(VkSemaphore signal = VK_NULL_HANDLE) {
        check(vkEndCommandBuffer(cmd), "Finish recording");
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        info.commandBufferCount = 1;
        info.pCommandBuffers = &cmd;
        VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        if (signal) {
            info.waitSemaphoreCount = info.signalSemaphoreCount = 1;
            info.pWaitSemaphores = &acquired;
            info.pWaitDstStageMask = &stage;
            info.pSignalSemaphores = &signal;
        }
        check(vkResetFences(device, 1, &finished), "Reset render fence");
        check(vkQueueSubmit(queue, 1, &info, finished), "Submit graphics work");
    }

    void transition(VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags source,
                    VkPipelineStageFlags dest, VkAccessFlags writes, VkAccessFlags reads, uint32_t levels = 1,
                    uint32_t layers = 1) {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.srcAccessMask = writes;
        barrier.dstAccessMask = reads;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.image = image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers};
        vkCmdPipelineBarrier(cmd, source, dest, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    void upload(uint32_t slot, uint32_t w, uint32_t h, const unsigned char* data) {
        // The previous frame may still be sampling this slot. Retire it before touching
        // the image or its shared descriptor set. Queue submission also uses this fence.
        wait();
        // Portraits are shown at many small sizes. Filter them once in linear light,
        // with area coverage for odd dimensions, instead of point-sampling tiny facial details.
        std::vector<VkBufferImageCopy> copies;
        VkDeviceSize bytes = 0;
        for (uint32_t level = 0;; ++level) {
            VkBufferImageCopy region{};
            region.bufferOffset = bytes;
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
            region.imageExtent = {w >> level, h >> level, 1};
            copies.push_back(region);
            bytes += VkDeviceSize(region.imageExtent.width) * region.imageExtent.height * 4;
            if (slot < firstMipmappedSlot || std::min(region.imageExtent.width, region.imageExtent.height) < 16)
                break;
        }
        const auto levels = static_cast<uint32_t>(copies.size());
        ensureBuffer(staging, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        std::memcpy(staging.mapped, data, size_t(w) * h * 4);
        std::vector<unsigned char> previous;
        for (uint32_t i = 1; i < levels; ++i) {
            const auto src = copies[i - 1].imageExtent, dst = copies[i].imageExtent;
            std::vector<unsigned char> next(size_t(dst.width) * dst.height * 4);
            if (!stbir_resize_uint8_srgb(i == 1 ? data : previous.data(), int(src.width), int(src.height), 0,
                                         next.data(), int(dst.width), int(dst.height), 0, STBIR_RGBA))
                throw std::runtime_error("Cannot downsample resident portraits");
            std::memcpy(staging.mapped + copies[i].bufferOffset, next.data(), next.size());
            previous.swap(next);
        }
        Image& texture = textures[slot];
        const bool reuse = texture.view && texture.extent.width == w && texture.extent.height == h;
        if (!reuse) {
            texture.reset(device);
            createImage(texture, {w, h}, textureFormat, VK_SAMPLE_COUNT_1_BIT,
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                        levels);
        }
        begin();
        // Every mip is overwritten. UNDEFINED discards the previous image contents.
        transition(texture.handle, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                   VK_ACCESS_TRANSFER_WRITE_BIT, levels);
        vkCmdCopyBufferToImage(cmd, staging.handle, texture.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               levels, copies.data());
        transition(texture.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_READ_BIT, levels);
        submit();
        wait();
        staging.reset(device);
        if (reuse) return;

        std::array<VkDescriptorImageInfo, slotCount> slots{};
        for (uint32_t i = 0; i < slotCount; ++i) {
            VkImageView view = textures[i].view ? textures[i].view : textures[0].view;
            slots[i] = {sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        }
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = descriptors;
        write.descriptorCount = slotCount;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = slots.data();
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }

    void uploadMaterials(uint32_t size, uint32_t layers, uint32_t levels, std::span<const unsigned char> pixels) {
        wait();
        std::vector<VkBufferImageCopy> copies(levels);
        VkDeviceSize bytes = 0;
        for (uint32_t level = 0; level < levels; ++level) {
            auto& region = copies[level];
            region.bufferOffset = bytes;
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, layers};
            region.imageExtent = {size >> level, size >> level, 1};
            bytes += VkDeviceSize(size >> level) * (size >> level) * 4 * layers;
        }
        ensureBuffer(staging, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        std::memcpy(staging.mapped, pixels.data(), size_t(bytes));
        materialMaps.reset(device);
        createImage(materialMaps, {size, size}, textureFormat, VK_SAMPLE_COUNT_1_BIT,
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT, levels,
                    layers);
        begin();
        transition(materialMaps.handle, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                   VK_ACCESS_TRANSFER_WRITE_BIT, levels, layers);
        vkCmdCopyBufferToImage(cmd, staging.handle, materialMaps.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               levels, copies.data());
        transition(materialMaps.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   levels, layers);
        submit();
        wait();
        staging.reset(device);
        const VkDescriptorImageInfo info{materialSampler, materialMaps.view,
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = descriptors;
        write.dstBinding = 5;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &info;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }

    void releaseSwapchain() {
        for (auto& image : images) {
            vkDestroyFramebuffer(device, image.framebuffer, nullptr);
            vkDestroyImageView(device, image.view, nullptr);
            vkDestroySemaphore(device, image.rendered, nullptr);
        }
        images.clear();
        scene.reset(device);
        shadow.reset(device);
        vkDestroyPipeline(device, glassPipeline, nullptr);
        vkDestroyPipeline(device, worldPipeline, nullptr);
        vkDestroyPipeline(device, uiPipeline, nullptr);
        vkDestroyRenderPass(device, pass, nullptr);
        color.reset(device);
        depth.reset(device);
        vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
        glassPipeline = worldPipeline = uiPipeline = VK_NULL_HANDLE;
        pass = VK_NULL_HANDLE;
    }

    void selectAttachments() {
        VkImageFormatProperties colorProps{}, depthProps{};
        check(vkGetPhysicalDeviceImageFormatProperties(gpu, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
                                                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 0, &colorProps),
              "Query color format");
        depthFormat = VK_FORMAT_UNDEFINED;
        for (VkFormat candidate : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM}) {
            if (vkGetPhysicalDeviceImageFormatProperties(
                    gpu, candidate, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 0,
                    &depthProps) == VK_SUCCESS) {
                depthFormat = candidate;
                break;
            }
        }
        if (depthFormat == VK_FORMAT_UNDEFINED) throw std::runtime_error("No Vulkan depth format");
        const auto supported = colorProps.sampleCounts & depthProps.sampleCounts;
        samples = (supported & VK_SAMPLE_COUNT_4_BIT)   ? VK_SAMPLE_COUNT_4_BIT
                  : (supported & VK_SAMPLE_COUNT_2_BIT) ? VK_SAMPLE_COUNT_2_BIT
                                                        : VK_SAMPLE_COUNT_1_BIT;
    }

    bool recreate(uint32_t width, uint32_t height) {
        VkSurfaceCapabilitiesKHR caps{};
        check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps), "Query window capabilities");
        extent = caps.currentExtent;
        if (extent.width == std::numeric_limits<uint32_t>::max()) {
            extent.width = std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height = std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        if (!extent.width || !extent.height) return false;
        check(vkDeviceWaitIdle(device), "Wait for resize");
        releaseSwapchain();

        auto chosen = surfaceFormat(gpu, surface);
        format = chosen.format;
        supportsCapture = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface;
        info.minImageCount = caps.minImageCount + 1;
        if (caps.maxImageCount) info.minImageCount = std::min(info.minImageCount, caps.maxImageCount);
        info.imageFormat = format;
        info.imageColorSpace = chosen.colorSpace;
        info.imageExtent = extent;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (supportsCapture) info.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        for (auto mode :
             {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
              VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR}) {
            if (caps.supportedCompositeAlpha & mode) {
                info.compositeAlpha = mode;
                break;
            }
        }
        info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        info.clipped = VK_TRUE;
        VkResult result = vkCreateSwapchainKHR(device, &info, nullptr, &swapchain);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            swapchain = VK_NULL_HANDLE;
            return false;
        }
        check(result, "Create swapchain");

        selectAttachments();
        createRenderPass();
        createTarget(shadow, shadowSize, false);
        createTarget(scene, extent, true);
        bindTargets();
        createPipelines();
        createImage(depth, extent, depthFormat, samples, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT);
        const bool msaa = samples != VK_SAMPLE_COUNT_1_BIT;
        if (msaa) createImage(color, extent, format, samples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);

        uint32_t count = 0;
        check(vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr), "Count swapchain images");
        std::vector<VkImage> handles(count);
        check(vkGetSwapchainImagesKHR(device, swapchain, &count, handles.data()), "Read swapchain images");
        images.resize(count);
        for (size_t i = 0; i < images.size(); ++i) {
            BackBuffer& image = images[i];
            image.handle = handles[i];
            image.view = createView(image.handle, format, VK_IMAGE_ASPECT_COLOR_BIT);
            VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            check(vkCreateSemaphore(device, &sem, nullptr, &image.rendered), "Create present semaphore");
            const VkImageView views[] = {msaa ? color.view : image.view, depth.view, image.view};
            VkFramebufferCreateInfo buffer{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            buffer.renderPass = pass;
            buffer.attachmentCount = msaa ? 3 : 2;
            buffer.pAttachments = views;
            buffer.width = extent.width;
            buffer.height = extent.height;
            buffer.layers = 1;
            check(vkCreateFramebuffer(device, &buffer, nullptr, &image.framebuffer), "Create framebuffer");
        }
        resize = false;
        return true;
    }

    void createTarget(Target& target, VkExtent2D size, bool hdr) {
        constexpr auto rgba = VK_FORMAT_R16G16B16A16_SFLOAT;
        createImage(target.depth, size, depthFormat, VK_SAMPLE_COUNT_1_BIT,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT);
        if (hdr)
            createImage(target.color, size, rgba, VK_SAMPLE_COUNT_1_BIT,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        VkAttachmentDescription attachments[2]{};
        for (auto& a : attachments) {
            a.samples = VK_SAMPLE_COUNT_1_BIT;
            a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            a.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        attachments[0].format = depthFormat;
        attachments[1].format = rgba;
        VkAttachmentReference z{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkAttachmentReference rgb{1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pDepthStencilAttachment = &z;
        subpass.colorAttachmentCount = hdr ? 1 : 0;
        subpass.pColorAttachments = &rgb;
        VkSubpassDependency out{};
        out.dstSubpass = VK_SUBPASS_EXTERNAL;
        out.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                           VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                           VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        out.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        out.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        out.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        info.attachmentCount = hdr ? 2 : 1;
        info.pAttachments = attachments;
        info.subpassCount = info.dependencyCount = 1;
        info.pSubpasses = &subpass;
        info.pDependencies = &out;
        check(vkCreateRenderPass(device, &info, nullptr, &target.pass), "Create offscreen render pass");
        VkImageView views[]{target.depth.view, target.color.view};
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = target.pass;
        fb.attachmentCount = info.attachmentCount;
        fb.pAttachments = views;
        fb.width = size.width;
        fb.height = size.height;
        fb.layers = 1;
        check(vkCreateFramebuffer(device, &fb, nullptr, &target.buffer), "Create offscreen framebuffer");
    }

    void bindTargets() {
        VkDescriptorBufferInfo buffer{frame.handle, 0, sizeof(Lighting)};
        VkDescriptorImageInfo maps[]{
            {pointSampler, shadow.depth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {sampler, scene.color.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {pointSampler, scene.depth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkWriteDescriptorSet writes[4]{};
        for (uint32_t i = 0; i < 4; ++i) {
            auto& entry = writes[i];
            entry.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            entry.dstSet = descriptors;
            entry.dstBinding = i + 1;
            entry.descriptorCount = 1;
            entry.descriptorType =
                i ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            if (i)
                entry.pImageInfo = &maps[i - 1];
            else
                entry.pBufferInfo = &buffer;
        }
        vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
    }

    void createRenderPass() {
        const bool msaa = samples != VK_SAMPLE_COUNT_1_BIT;
        VkAttachmentDescription attachments[3]{};
        for (auto& attachment : attachments) {
            attachment.format = format;
            attachment.samples = samples;
            attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            attachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
        attachments[1].format = depthFormat;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachments[2].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[msaa ? 2 : 0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        VkAttachmentReference target{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference z{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkAttachmentReference resolve{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &target;
        subpass.pDepthStencilAttachment = &z;
        if (msaa) subpass.pResolveAttachments = &resolve;
        VkSubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.srcStageMask = dependency.dstStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.dstAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        info.attachmentCount = msaa ? 3 : 2;
        info.pAttachments = attachments;
        info.subpassCount = 1;
        info.pSubpasses = &subpass;
        info.dependencyCount = 1;
        info.pDependencies = &dependency;
        check(vkCreateRenderPass(device, &info, nullptr, &pass), "Create render pass");
    }

    bool srgb() const { return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB; }

    void createPipelines() {
        Shader vertex(device, shaders / "toon.vert.spv"), skinned(device, shaders / "resident.vert.spv");
        Shader fragment(device, shaders / "toon.frag.spv");
        VkBool32 convert = srgb();
        VkSpecializationMapEntry key{0, 0, sizeof(convert)};
        VkSpecializationInfo specialization{1, &key, sizeof(convert), &convert};
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].pName = stages[1].pName = "main";
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertex.handle;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fragment.handle;
        stages[1].pSpecializationInfo = &specialization;

        VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attributes[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
            {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)},
            {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
            {4, 0, VK_FORMAT_R32_SFLOAT, offsetof(Vertex, texture)},
            {5, 0, VK_FORMAT_R32_UINT, offsetof(Vertex, surface)}};
        VkPipelineVertexInputStateCreateInfo inputs{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        inputs.vertexBindingDescriptionCount = 1;
        inputs.pVertexBindingDescriptions = &binding;
        inputs.vertexAttributeDescriptionCount = std::size(attributes);
        inputs.pVertexAttributeDescriptions = attributes;
        VkVertexInputBindingDescription skinBinding{0, sizeof(SkinVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription skinAttributes[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinVertex, pos)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinVertex, normal)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(SkinVertex, uv)},
            {3, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinVertex, head)},
            {4, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinVertex, masks)},
            {5, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(SkinVertex, joints)},
            {6, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SkinVertex, weights)},
            {7, 0, VK_FORMAT_R32_UINT, offsetof(SkinVertex, surface)}};
        auto skinInputs = inputs;
        skinInputs.pVertexBindingDescriptions = &skinBinding;
        skinInputs.vertexAttributeDescriptionCount = std::size(skinAttributes);
        skinInputs.pVertexAttributeDescriptions = skinAttributes;
        VkPipelineInputAssemblyStateCreateInfo assembly{
            VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport view{0, 0, static_cast<float>(extent.width), static_cast<float>(extent.height), 0, 1};
        VkRect2D scissor{{0, 0}, extent};
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        viewport.pViewports = &view;
        viewport.pScissors = &scissor;
        VkPipelineRasterizationStateCreateInfo raster{
            VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = samples;
        VkPipelineDepthStencilStateCreateInfo z{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        z.depthTestEnable = z.depthWriteEnable = VK_TRUE;
        z.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineColorBlendAttachmentState attachment{};
        attachment.blendEnable = VK_TRUE;
        attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                    VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = 1;
        blend.pAttachments = &attachment;

        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &inputs;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &ms;
        info.pDepthStencilState = &z;
        info.pColorBlendState = &blend;
        info.layout = layout;
        auto compile = [&](VkPipeline& pipeline, VkRenderPass renderPass) {
            info.renderPass = renderPass;
            check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline),
                  "Create graphics pipeline");
        };
        auto compileTarget = [&](Target& target) {
            compile(target.pipeline, target.pass);
            stages[0].module = skinned.handle;
            info.pVertexInputState = &skinInputs;
            compile(target.residents, target.pass);
            stages[0].module = vertex.handle;
            info.pVertexInputState = &inputs;
        };
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        stages[1].pSpecializationInfo = nullptr;
        // Keep the foremost surface's ink mask in HDR alpha.
        attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        compileTarget(scene);
        // Glass leaves the depth and ink of whatever is behind it.
        const auto allChannels = attachment.colorWriteMask;
        attachment.colorWriteMask &= ~VkColorComponentFlags(VK_COLOR_COMPONENT_A_BIT);
        z.depthWriteEnable = VK_FALSE;
        compile(glassPipeline, scene.pass);
        attachment.colorWriteMask = allChannels;
        z.depthWriteEnable = VK_TRUE;
        attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;

        Shader caster(device, shaders / "shadow.frag.spv");
        stages[1].module = caster.handle;
        view.width = view.height = float(shadowSize.width);
        scissor.extent = shadowSize;
        blend.attachmentCount = 0;
        raster.depthBiasEnable = VK_TRUE;
        raster.depthBiasConstantFactor = 1.5f;
        raster.depthBiasSlopeFactor = 1.25f;
        compileTarget(shadow);

        raster.depthBiasEnable = VK_FALSE;
        blend.attachmentCount = 1;
        view.width = float(extent.width);
        view.height = float(extent.height);
        scissor.extent = extent;
        ms.rasterizationSamples = samples;
        z.depthTestEnable = z.depthWriteEnable = VK_FALSE;
        Shader uiShader(device, shaders / "ui.frag.spv");
        stages[1].module = uiShader.handle;
        stages[1].pSpecializationInfo = &specialization;
        compile(uiPipeline, pass);
        Shader screen(device, shaders / "post.vert.spv"), grade(device, shaders / "post.frag.spv");
        stages[0].module = screen.handle;
        stages[1].module = grade.handle;
        inputs.vertexAttributeDescriptionCount = inputs.vertexBindingDescriptionCount = 0;
        attachment.blendEnable = VK_FALSE;
        compile(worldPipeline, pass);
    }

    void capture(VkImage image) {
        ensureBuffer(staging, VkDeviceSize(extent.width) * extent.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        transition(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {extent.width, extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging.handle, 1, &region);
        VkMemoryBarrier visible{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        visible.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        visible.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &visible, 0,
                             nullptr, 0, nullptr);
        transition(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                   VK_ACCESS_TRANSFER_READ_BIT, 0);
    }

    void saveCapture(const std::string& path) {
        wait();
        // Staging memory may be write-combined. Read once before CPU pixel processing.
        std::vector<unsigned char> pixels(staging.capacity);
        std::memcpy(pixels.data(), staging.mapped, pixels.size());
        if (format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB) {
            for (size_t offset = 0; offset < staging.capacity; offset += 4)
                std::swap(pixels[offset], pixels[offset + 2]);
        }
        const int w = static_cast<int>(extent.width), h = static_cast<int>(extent.height);
        if (!stbi_write_png(path.c_str(), w, h, 4, pixels.data(), 4 * w))
            throw std::runtime_error("Could not save screenshot: " + path);
        staging.reset(device);
    }

    // The previous frame must have finished with the batch.
    void fill(Batch& batch, const WorldMesh& mesh, std::span<const Vertex> ui = {}) {
        batch.solid = uint32_t(mesh.solid.size());
        batch.glass = uint32_t(mesh.glass.size());
        const std::span<const Vertex> parts[]{mesh.solid, mesh.glass, ui};
        size_t bytes = 0;
        for (auto part : parts)
            bytes += part.size_bytes();
        if (batch.buffer.capacity < bytes)
            ensureBuffer(batch.buffer, bytes + bytes / 2, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        auto* target = batch.buffer.mapped;
        for (auto part : parts) {
            if (part.empty()) continue;
            std::memcpy(target, part.data(), part.size_bytes());
            target += part.size_bytes();
        }
    }

    void bind(const Batch& batch) {
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &batch.buffer.handle, &offset);
    }

    void draw(const WorldMesh& mesh, std::span<const ResidentPose> residents, std::span<const Vertex> ui,
              const glm::mat4& viewProjection, glm::vec4 clear, const Lighting& light,
              const std::string& screenshot) {
        int width{}, height{};
        glfwGetFramebufferSize(window, &width, &height);
        if (width <= 0 || height <= 0) return;
        const uint32_t w = static_cast<uint32_t>(width), h = static_cast<uint32_t>(height);
        wait();
        if (!swapchain || resize || w != extent.width || h != extent.height)
            if (!recreate(w, h)) return;
        if (!screenshot.empty() && !supportsCapture)
            throw std::runtime_error("This Vulkan surface does not support screenshot capture");

        uint32_t index = 0;
        const VkResult result =
            vkAcquireNextImageKHR(device, swapchain, forever, acquired, VK_NULL_HANDLE, &index);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            resize = true;
            return;
        }
        if (result == VK_SUBOPTIMAL_KHR)
            resize = true;
        else
            check(result, "Acquire swapchain image");

        const BackBuffer& image = images[index];
        fill(moving, mesh, ui);
        if (!residents.empty()) std::memcpy(poses.mapped, residents.data(), residents.size_bytes());
        std::memcpy(frame.mapped, &light, sizeof(light));

        begin();
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptors, 0, nullptr);
        const Batch* world[]{&backdrop, &moving};
        const bool hasWorld = backdrop.solid || moving.solid || !residents.empty();
        if (hasWorld) {
            auto drawWorld = [&](Target& target, const glm::mat4& transform) {
                VkClearValue clearValues[2]{};
                clearValues[0].depthStencil = {1, 0};
                clearValues[1].color = {{linear(clear.r), linear(clear.g), linear(clear.b), 1}};
                VkRenderPassBeginInfo beginInfo{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
                beginInfo.renderPass = target.pass;
                beginInfo.framebuffer = target.buffer;
                beginInfo.renderArea = {{0, 0}, target.depth.extent};
                beginInfo.clearValueCount = target.color.view ? 2 : 1;
                beginInfo.pClearValues = clearValues;
                vkCmdBeginRenderPass(cmd, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
                Projection camera{transform, 0};
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, target.pipeline);
                vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(camera), &camera);
                if (&target == &scene || light.features.x > .5f) {
                    for (const Batch* batch : world) {
                        if (!batch->solid) continue;
                        bind(*batch);
                        vkCmdDraw(cmd, batch->solid, 1, 0, 0);
                    }
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, target.residents);
                    for (uint32_t i = 0; i < residents.size(); ++i) {
                        const Model& model = models[residents[i].model];
                        const VkDeviceSize offset = 0;
                        vkCmdBindVertexBuffers(cmd, 0, 1, &model.vertices.handle, &offset);
                        vkCmdBindIndexBuffer(cmd, model.triangles.handle, 0, VK_INDEX_TYPE_UINT32);
                        vkCmdDrawIndexed(cmd, model.count, 1, 0, 0, i);
                    }
                }
                if (&target == &scene) {
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, glassPipeline);
                    for (const Batch* batch : world) {
                        if (!batch->glass) continue;
                        bind(*batch);
                        vkCmdDraw(cmd, batch->glass, 1, batch->solid, 0);
                    }
                }
                vkCmdEndRenderPass(cmd);
            };
            drawWorld(shadow, light.lightMatrix);
            drawWorld(scene, viewProjection);
        }
        if (srgb()) clear = {linear(clear.r), linear(clear.g), linear(clear.b), clear.a};
        VkClearValue values[2]{};
        values[0].color = {{clear.r, clear.g, clear.b, clear.a}};
        values[1].depthStencil = {1, 0};
        VkRenderPassBeginInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        render.renderPass = pass;
        render.framebuffer = image.framebuffer;
        render.renderArea = {{0, 0}, extent};
        render.clearValueCount = 2;
        render.pClearValues = values;
        vkCmdBeginRenderPass(cmd, &render, VK_SUBPASS_CONTENTS_INLINE);
        if (hasWorld) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, worldPipeline);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        }
        if (!ui.empty()) {
            Projection camera{glm::mat4(1.0f), 1};
            camera.transform[0][0] = 2.f / static_cast<float>(extent.width);
            camera.transform[1][1] = 2.f / static_cast<float>(extent.height);
            camera.transform[3][0] = camera.transform[3][1] = -1.f;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, uiPipeline);
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(camera), &camera);
            bind(moving);
            vkCmdDraw(cmd, static_cast<uint32_t>(ui.size()), 1, moving.solid + moving.glass, 0);
        }
        vkCmdEndRenderPass(cmd);
        if (!screenshot.empty())
            capture(image.handle);
        else
            transition(image.handle, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                       VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0);
        submit(image.rendered);

        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = present.swapchainCount = 1;
        present.pWaitSemaphores = &image.rendered;
        present.pSwapchains = &swapchain;
        present.pImageIndices = &index;
        const VkResult shown = vkQueuePresentKHR(queue, &present);
        if (shown == VK_SUBOPTIMAL_KHR || shown == VK_ERROR_OUT_OF_DATE_KHR)
            resize = true;
        else
            check(shown, "Present swapchain image");
        if (!screenshot.empty()) saveCapture(screenshot);
    }
};

Renderer::Renderer(GLFWwindow* window, const std::filesystem::path& shaderDirectory)
    : impl(std::make_unique<Impl>()) {
    impl->window = window;
    impl->shaders = shaderDirectory;
    impl->initialize();
}

Renderer::~Renderer() = default;

void Renderer::upload(int slot, int width, int height, const unsigned char* rgba) {
    if (slot < 1 || slot >= static_cast<int>(slotCount) || width <= 0 || height <= 0 || !rgba)
        throw std::invalid_argument("Invalid RGBA8 texture or slot");
    impl->upload(static_cast<uint32_t>(slot), static_cast<uint32_t>(width), static_cast<uint32_t>(height),
                 rgba);
}

void Renderer::uploadMaterials(int size, int layers, int levels, std::span<const unsigned char> pixels) {
    size_t bytes = 0;
    for (int i = 0; i < levels; ++i)
        bytes += size_t(size >> i) * (size >> i) * 4 * layers;
    if (size < 1 || layers < 2 || levels < 1 || !(size >> (levels - 1)) || pixels.size() != bytes)
        throw std::invalid_argument("Invalid material texture array");
    impl->uploadMaterials(uint32_t(size), uint32_t(layers), uint32_t(levels), pixels);
}

void Renderer::setBackdrop(const WorldMesh& mesh) {
    impl->wait();
    impl->fill(impl->backdrop, mesh);
}

void Renderer::setModel(int index, std::span<const SkinVertex> vertices, std::span<const unsigned> triangles) {
    auto& model = impl->models.at(index);
    if (vertices.empty() || triangles.empty()) throw std::invalid_argument("Empty resident model");
    impl->wait();
    impl->ensureBuffer(model.vertices, vertices.size_bytes(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    impl->ensureBuffer(model.triangles, triangles.size_bytes(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    std::memcpy(model.vertices.mapped, vertices.data(), vertices.size_bytes());
    std::memcpy(model.triangles.mapped, triangles.data(), triangles.size_bytes());
    model.count = uint32_t(triangles.size());
}

void Renderer::draw(const WorldMesh& moving, std::span<const ResidentPose> residents, std::span<const Vertex> ui,
                    const glm::mat4& viewProjection, glm::vec4 clearColor, const Lighting& light,
                    const std::string& screenshot) {
    if (residents.size() > Impl::maxResidents) throw std::invalid_argument("Too many residents to draw");
    impl->draw(moving, residents, ui, viewProjection, clearColor, light, screenshot);
}

} // namespace toon
