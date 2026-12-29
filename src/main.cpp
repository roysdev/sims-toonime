#include "app.hpp"
#include <algorithm>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;
using namespace toon;

namespace {
struct Session {
    Session() {
        if (!glfwInit()) throw std::runtime_error("GLFW could not start.");
    }
    ~Session() { glfwTerminate(); }
};
struct Events {
    Input current;
    Point last{}, rightDown{};
    bool pan = false, orbit = false;
    bool turning = false, pulled = false; // The current right drag orbits, or has left the click zone.
    static Events& get(GLFWwindow* w) { return *static_cast<Events*>(glfwGetWindowUserPointer(w)); }
    explicit Events(GLFWwindow* w) {
        glfwSetWindowUserPointer(w, this);
        glfwSetKeyCallback(w, [](GLFWwindow* w, int key, int, int action, int) {
            if (key >= 0 && (action == GLFW_PRESS || (key == GLFW_KEY_BACKSPACE && action == GLFW_REPEAT)))
                get(w).current.keys[key] = true;
        });
        glfwSetCharCallback(w, [](GLFWwindow* w, unsigned int c) {
            if (c >= 32 && c < 127) get(w).current.letters += char(c);
        });
        glfwSetMouseButtonCallback(w, [](GLFWwindow* w, int button, int action, int mods) {
            if (button == GLFW_MOUSE_BUTTON_RIGHT) {
                auto& events = get(w);
                double x, y;
                glfwGetCursorPos(w, &x, &y);
                if (action == GLFW_PRESS) {
                    events.rightDown = {float(x), float(y)};
                    events.turning = mods & GLFW_MOD_CONTROL;
                    events.pulled = false;
                } else if (!events.pulled && glm::distance(events.rightDown, Point{float(x), float(y)}) < 4)
                    events.current.secondary = true;
            }
            if (button == GLFW_MOUSE_BUTTON_LEFT) {
                if (action == GLFW_PRESS) get(w).current.press = true;
                if (action == GLFW_RELEASE) get(w).current.release = true;
            }
        });
        glfwSetScrollCallback(w, [](GLFWwindow* w, double, double y) { get(w).current.scroll += float(y); });
    }
    Input read(GLFWwindow* window, int width, int height) {
        double x, y;
        int ww, wh;
        glfwGetCursorPos(window, &x, &y);
        glfwGetWindowSize(window, &ww, &wh);
        current.mouse = {float(x * width / std::max(1, ww)), float(y * height / std::max(1, wh))};
        bool held = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        current.orbit =
            glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS || (held && turning);
        const Point cursor{float(x), float(y)};
        // Bringing a drag back to its start stops the camera. It must not count as a click.
        if (held && glm::distance(cursor, rightDown) >= 4) pulled = true;
        if (held && pulled && !current.orbit)
            current.pull = (cursor - rightDown) * float(height) / float(std::max(1, wh));
        current.dragging = held || current.orbit;
        current.pointerInside =
            glfwGetWindowAttrib(window, GLFW_FOCUSED) && glfwGetWindowAttrib(window, GLFW_HOVERED);
        auto down = [&](int key) { return glfwGetKey(window, key) == GLFW_PRESS; };
        current.shift = down(GLFW_KEY_LEFT_SHIFT) || down(GLFW_KEY_RIGHT_SHIFT);
        current.ctrl = down(GLFW_KEY_LEFT_CONTROL) || down(GLFW_KEY_RIGHT_CONTROL);
        current.alt = down(GLFW_KEY_LEFT_ALT) || down(GLFW_KEY_RIGHT_ALT);
        if ((held && pan) || (orbit && current.orbit)) current.delta = current.mouse - last;
        orbit = current.orbit;
        last = current.mouse;
        pan = held;
        auto result = std::move(current);
        current = {};
        return result;
    }
};

int run(const fs::path& exe, const fs::path& smokePath) {
    Session glfw;
    if (!glfwVulkanSupported()) throw std::runtime_error("Install a Vulkan graphics driver to play Daybloom.");
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWmonitor* monitor = nullptr;
    int width, height;
    if (smokePath.empty()) {
        monitor = glfwGetPrimaryMonitor();
        const auto* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
        if (!mode) throw std::runtime_error("Could not get the primary display mode for fullscreen play.");
        width = mode->width;
        height = mode->height;
        glfwWindowHint(GLFW_RED_BITS, mode->redBits);
        glfwWindowHint(GLFW_GREEN_BITS, mode->greenBits);
        glfwWindowHint(GLFW_BLUE_BITS, mode->blueBits);
        glfwWindowHint(GLFW_REFRESH_RATE, mode->refreshRate);
    } else {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        width = 1440;
        height = 810;
    }
    std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)> window(
        glfwCreateWindow(width, height, "Daybloom", monitor, nullptr), glfwDestroyWindow);
    if (!window) throw std::runtime_error("Window creation failed.");
    auto* w = window.get();
    Events events(w);
    auto dir = fs::absolute(exe).parent_path();
    auto assets = fs::is_directory(dir / "large_assets") ? dir / "large_assets" : fs::path(DAYBLOOM_ASSETS);
    auto shaders = fs::is_directory(dir / "shaders") ? dir / "shaders" : fs::path(DAYBLOOM_SHADERS);
    const char* user = std::getenv("LOCALAPPDATA");
    if (!user) user = std::getenv("HOME");
    fs::path save = smokePath.empty() ? fs::path(user ? user : ".") / "Daybloom" : smokePath;
    fs::create_directories(save);
    Renderer renderer(w, shaders);
    App app(w, renderer, assets, save / (smokePath.empty() ? "home.daybloom" : "smoke.daybloom"));
    if (!smokePath.empty()) {
        app.smoke(smokePath);
        return 0;
    }
    std::unique_ptr<GLFWcursor, decltype(&glfwDestroyCursor)> hand(
        glfwCreateStandardCursor(GLFW_POINTING_HAND_CURSOR), glfwDestroyCursor);
    std::unique_ptr<GLFWcursor, decltype(&glfwDestroyCursor)> scroll(
        glfwCreateStandardCursor(GLFW_RESIZE_ALL_CURSOR), glfwDestroyCursor);
    double last = glfwGetTime();
    while (!glfwWindowShouldClose(w)) {
        glfwPollEvents();
        if (glfwWindowShouldClose(w)) {
            app.closeRequested();
            if (glfwWindowShouldClose(w)) break;
        }
        glfwGetFramebufferSize(w, &width, &height);
        double now = glfwGetTime(), dt = std::min(.125, now - last);
        last = now;
        if (!width || !height) {
            glfwWaitEventsTimeout(.15);
            continue;
        }
        const Input input = events.read(w, width, height);
        app.frame(width, height, input, dt);
        const bool scrolling = app.playing() && input.pull != Point{};
        glfwSetCursor(w, scrolling ? scroll.get() : app.pointing() ? hand.get() : nullptr);
    }
    return 0;
}
} // namespace
#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    int argc;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    fs::path exe = argv[0], shots;
    if (argc == 3 && std::wstring_view(argv[1]) == L"--smoke") shots = argv[2];
    LocalFree(argv);
#else
int main(int argc, char** argv) {
    fs::path exe = argv[0], shots;
    if (argc == 3 && std::string_view(argv[1]) == "--smoke") shots = argv[2];
#endif
    try {
        return run(exe, shots);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        if (!shots.empty()) {
            std::ofstream(shots / "failure.txt") << e.what();
        }
#ifdef _WIN32
        else
            MessageBoxA(nullptr, e.what(), "Daybloom", MB_ICONERROR);
#endif
        return 1;
    }
}
#include <glm/geometric.hpp>
