#pragma once

#include <array>
#include <optional>

namespace toon {
class Renderer;
struct UI;
class Game;
class ResidentModels;

class Portraits {
  public:
    void draw(Renderer& renderer, UI& ui, const ResidentModels& models, const Game& game, int index,
              float x, float y, float radius);

  private:
    // Name, personality and in-game state do not affect the thumbnail.
    using Look = std::array<int, 8>;
    std::array<std::optional<Look>, 4> cached;
};
} // namespace toon
