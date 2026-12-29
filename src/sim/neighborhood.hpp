#pragma once
#include "game.hpp"

namespace toon {
// A household owns its lot and budget. A visitor is present only in the host roster.
enum class HouseholdId { First, Second };
struct LotId {
    int world, lot;
    bool operator==(const LotId&) const = default;
};
struct Account {
    int lastBill = 0;
    int outstanding = 0;
    int shiftsPaid = 0;
    ActionId lastShift;
};
class Neighborhood {
  public:
    Game active;
    bool enabled() const { return linked; }
    bool traveling() const { return arrival != 0; }
    HouseholdId household() const { return home; }
    LotId location() const { return {active.world, active.lot}; }
    const Game& away() const { return other; }
    const Account& account(HouseholdId h) const { return accounts[int(h)]; }
    bool connect(Game neighbor);
    bool createNeighbor();
    bool switchHome();
    bool visit();
    void tick(double seconds);
    void advanceTo(SimTime time);
    Result save(const std::filesystem::path& path) const;
    Result load(const std::filesystem::path& path);
    Result recover(const std::filesystem::path& path);
    std::string notice;

  private:
    Game other;
    bool linked = false;
    HouseholdId home = HouseholdId::First;
    SimTime arrival = 0, nextBill = 0;
    std::array<Account, 2> accounts{};
    void swapHomes();
    void transfer();
    void accountFor(Game& game, Account& account);
    Result read(const std::filesystem::path& path);
    bool write(std::ostream& out) const;
    bool consistent() const;
};
} // namespace toon
