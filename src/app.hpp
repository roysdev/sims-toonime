#pragma once

#include "ui.hpp"
#include "sim/neighborhood.hpp"
#include "resident.hpp"
#include "portraits.hpp"
#include <GLFW/glfw3.h>

namespace toon {
struct Input {
    std::array<bool, GLFW_KEY_LAST + 1> keys{};
    Point mouse{}, delta{};
    Point pull{}; // Right drag, measured from where the button went down. Zero for a click.
    bool press{}, release{}, dragging{}, orbit{}, secondary{}, shift{}, ctrl{}, alt{};
    bool pointerInside = false;
    float scroll{};
    std::string letters;
    bool key(int k) const { return keys[k]; }
};

// A camera pose. Height is the span of the focal plane from the top of the screen to the bottom.
struct CameraView {
    Point pan{};
    float yaw = 0, pitch = 0, height = 0, aim = 0, offset = 0;
};

class App {
  public:
    App(GLFWwindow*, Renderer&, std::filesystem::path assets, std::filesystem::path save);
    void frame(int width, int height, const Input&, double dt, const std::string& shot = {});
    void smoke(const std::filesystem::path& directory);
    void closeRequested();
    bool pointing() const { return ui.pointing; }
    bool playing() const { return screen == Screen::Build || screen == Screen::Live; }

  private:
    enum class Screen { Home, Gallery, Creator, World, Lot, Build, Live };
    enum class Dialog { None, Pause, Jobs, Help, SaveOver };
    GLFWwindow* window;
    Renderer& renderer;
    std::filesystem::path assets, savePath;
    UI ui;
    ResidentModels models;
    Portraits portraits;
    WorldMesh mesh; // Rebuilt every frame. The backdrop holds everything else.
    Backdrop backdrop;
    std::vector<ResidentPose> residents;
    glm::mat4 matrix{1};
    Color sky{};
    Neighborhood town;
    Game& game = town.active;
    bool showTown = false;
    Screen screen = Screen::Home;
    Dialog dialog = Dialog::None;
    bool sound = true, typing = false, selectName = false, dirty = false, overwrite = false;
    bool hideGrid = false, quarterTiles = false, collapsed = false, cloneMode = false, searching = false;
    std::optional<Cell> chainStart, contextTarget;
    Point actionCenter{}, pickupPoint{};
    bool pickingUp = false;
    bool showDecisions = false;
    ResidentId followResident;
    int grassBlades = 4;
    bool shadows = true;
    int creatorTab = 0, wallMode = 0, previewTime = 0, category = 0, section = 0, firstTile = 0;
    ResidentId socialTarget;
    float pitch = .60f, previousPitch = .60f, creatorZoom = 1;
    std::string query;
    std::array<bool, int(Tool::Count)> favourites{};
    std::array<std::vector<Vertex>, int(Tool::Count)> thumbnails;
    bool builtThisFrame = false;
    bool movingItem = false;
    std::optional<Cell> moveFrom;
    int galleryPage = 0, world = 0, lot = 0, rotation = 0;
    float animationTime = 0;
    float yaw = .63f, zoom = 1, previewYaw = 0, now = 0, until = 0;
    Point pan{};
    CameraView view; // What is on screen. It glides towards pan, yaw, pitch and zoom.
    std::string notice;
    Tool tool = Tool::Room;
    std::optional<Plan> drag;
    SceneOptions scene;

    static std::string cash(int amount);
    bool report(const Result& result);
    void say(std::string value);
    void play(const char* soundName);
    void go(Screen to);
    void buildWorld(const Game* shown, const SceneOptions& view); // Null outside a home
    void menu();
    void gallery();
    void creator(const Input&);
    void chooseWorld();
    void chooseLot();
    void moveIn(bool furnished);
    void inGame(const Input&, float dt);
    void buildBar(const Input& in);
    void liveControls(const Input& in);
    void itemPreview(Tool type, Rect rect);
    void chooseTool(Tool type);
    void portrait(const Character& person, float x, float y, float radius);
    void selectResident(int index);
    void trackResident(int index);
    void liveBar(const Input& in);
    void actionMenu(const Input&);
    void focusPoint(Cell);
    void rotateTool(int steps);
    void modal();
    void careerPanel();
    void camera(const Input&, float dt);
    void pick(const Input&);
    void back();
    void toggleMove();
    void saveGame();
    void resetView();
};
} // namespace toon
