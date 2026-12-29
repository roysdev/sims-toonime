#pragma once
#include "objects.hpp"

// Helpers shared by the simulation's own source files. The game and tests go through Game.
namespace toon::detail {
inline constexpr SimTime oneMinute = 1'000'000, oneDay = 1440 * oneMinute; // In game time
inline constexpr SimTime lastInstant = oneDay * 10'000'000 - 1;
inline constexpr SimTime dinnerLength = 8 * oneMinute; // Company needed for a shared memory

// game.cpp
inline constexpr int maxFunds = 1'000'000'000;
bool wallLine(Tool type);
bool surface(Tool type);
bool inside(Cell point, int size);
int balanceLimit(const Game& game);

// navigation.cpp
float separation(Cell a, Cell b);
bool vacant(const House& house, Cell point);
bool clearLine(const House& house, Cell a, Cell b);
bool clearWalk(const House& house, Cell a, Cell b);
float approachDistance(Cell here, const Object& item);
bool inReach(const House& house, Cell here, const Object& item);
bool canTalk(const House& house, const Resident& a, const Resident& b);

// building.cpp
bool fits(const House& house, const Object& item, int size);

// autonomy.cpp
std::minstd_rand residentRandom(int world, int lot, int index);
} // namespace toon::detail
