#pragma once

#include <array>
#include <map>
#include <iosfwd>
#include <compare>
#include <deque>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace toon {

struct Lot {
    const char* name;
    int size, price;
};
struct World {
    const char* name;
    const char* description;
    std::array<Lot, 3> lots;
};
extern const std::array<World, 3> worlds;

struct Character {
    std::string name = "Flor";
    bool female = true;
    int skin = 0, hair = 0, outfit = 0; // Palette indices 0..5
    bool studioModel = false;
    int hairStyle = 0, outfitStyle = 0, build = 0, face = 0; // Hair 0..3, others 0..2
    int trait = 0;                                           // Creative, social, active
};

struct Cell {
    float x = 0, z = 0;
    constexpr Cell() = default;
    template <class X, class Z>
    constexpr Cell(X xVal, Z zVal) : x(static_cast<float>(xVal)), z(static_cast<float>(zVal)) {}
    bool operator==(const Cell&) const = default;
};
enum class Tool {
    Room,
    Wall,
    Door,
    Window,
    Floor,
    Bed,
    Fridge,
    Shower,
    Sofa,
    Desk,
    Plant,
    Sell,
    Toilet,
    Table,
    Chair,
    Lamp,
    Bookcase,
    Sink,
    Counter,
    Dresser,
    HalfWall,
    Fence,
    WallPaint,
    FloorPaint,
    Ground,
    Pool,
    Tree,
    Flowers,
    Curve,
    Count
};
struct Wall {
    Cell at;
    bool alongX;
    Tool type;
    int finish = 0;
    float length = 1, angle = 0;
    bool operator==(const Wall&) const = default;
}; // Positive direction from grid corner
struct ObjectId {
    unsigned value = 0;
    bool operator==(const ObjectId&) const = default;
    explicit operator bool() const { return value != 0; }
};
struct ActionId {
    unsigned long long value = 0;
    bool operator==(const ActionId&) const = default;
};
enum class Offer { Standard, Nap, Cook, Special, Dine };
struct Object {
    Cell at;
    Tool type;
    int rotation;
    ObjectId id;
    bool operator==(const Object&) const = default;
}; // Anchored at the corner of its nominal footprint. Turn it with rotateBy.
struct Region {
    Cell at;
    float width, depth;
    Tool type;
    int finish;
    bool operator==(const Region&) const = default;
};
struct House {
    std::vector<Region> regions;
    struct Surface {
        Cell at;
        Tool type;
        int finish;
        bool operator==(const Surface&) const = default;
    };
    std::vector<Surface> surfaces;
    int floorFinish(Cell c) const;
    bool poolAt(Cell c) const;
    std::vector<Cell> floors;
    std::vector<Wall> walls;
    std::vector<Object> objects;
    const Object* find(ObjectId id) const;
    const Object* objectAt(Cell c) const;
    const Object* atAnchor(Cell anchor) const;
    const Wall* wallAt(Cell tile, int side) const; // One-metre walls on -Z, +X, +Z, -X
    bool operator==(const House&) const = default;
};

// An edit in world coordinates. Furniture and openings only use the start.
struct Plan {
    Tool tool = Tool::Room;
    Cell start{}, end = start;
    int rotation = 0; // Also selects a finish or the shape of a curve
    bool editCorner = false, rotateDrag = false, onGrid = false;
};
struct Quote {
    bool valid;
    int cost;
    std::string message;
}; // Negative cost means refund
// Whether an order or edit went ahead, with the line to show the player
struct Result {
    bool done = false;
    std::string message;
    explicit operator bool() const { return done; }
};

struct Career {
    const char* name;
    int hours;
    std::array<int, 3> hourly;
};
extern const std::array<Career, 3> careers;

enum class Autonomy { Off, Basic, Intelligent };

struct ResidentId {
    int value = -1;
    auto operator<=>(const ResidentId&) const = default;
    explicit operator bool() const { return value >= 0; }
};

using SimTime = long long;
enum class Outcome { Paid, Completed, Arrived, Friendship, Interrupted };
struct Event {
    SimTime at;
    ResidentId actor;
    Outcome kind;
    std::string message;
    bool automatic = false;
    ActionId action;
};
struct Memory {
    ActionId event;
    ResidentId friendId;
    SimTime when;
};
struct Meal {
    ActionId batch;
    int servings = 0;
    bool special = false;
};
struct Dinner {
    ActionId id;
    ResidentId first, second;
    SimTime end = 0;
};
struct Resident {
    int cookingXP = 0;
    bool cookingGoal = false;
    bool dailyShift = false;
    SimTime happyUntil = 0;
    std::deque<Memory> memories;
    std::string decision, alternative, rejected;
    ObjectId table;
    ActionId served, talked;
    ResidentId id;
    ObjectId objectId() const { return object; }
    ActionId actionId() const { return action; }
    Offer offer() const { return intent; }
    Character person;
    double x = 0, z = 0;
    float yaw = 0;                                           // Radians from +Z towards +X
    double hunger = 85, energy = 90, hygiene = 90, fun = 80; // 100 is satisfied
    double bladder = 85, social = 80;
    long long earned = 0;
    int career = -1, level = 0, shifts = 0; // Level 0..2, promotion every three shifts
    double workLeft = 0;                    // In-game minutes
    std::string message;                    // What they are doing, or how it turned out
    Autonomy autonomy() const { return mode; }
    void setAutonomy(Autonomy next);
    bool automaticAction() const { return automatic; }
    bool willQueue() const { return working() || queued() || (!automatic && (moving() || busy())); }
    bool moving() const { return !route.empty(); }
    bool busy() const { return useLeft > 0; }
    bool socializing() const { return partner && busy(); }
    Tool activity() const { return busy() ? pending : Tool::Count; }
    double actionLeft() const { return useLeft; }
    bool working() const { return workLeft > 0; }
    int hourlyPay() const;
    int queued() const { return static_cast<int>(queue.size()); }
    std::string actionName() const;
    Cell cell() const { return {int(x), int(z)}; }

  private:
    friend class Game;
    friend class Neighborhood;
    struct Command {
        Cell at;
        ResidentId partner;
        bool joke = false;
        Offer intent = Offer::Standard;
        ObjectId object;
        bool ground = false;
    };
    std::deque<Command> queue;
    std::deque<Cell> route;
    SimTime segmentLeft = 0;
    ObjectId object;
    ActionId action;
    Offer intent = Offer::Standard;
    Tool pending = Tool::Count;
    Cell target{-1, -1};
    double useLeft = 0, autonomyDelay = 0;
    int lastShift = 0;
    ResidentId partner;
    bool joking = false;
    Autonomy mode = Autonomy::Intelligent;
    bool automatic = false;
    std::minstd_rand random;
    bool exploring() const { return automatic && moving() && pending == Tool::Count && !partner; }
    float randomUnit();
    void interrupt();
};

struct SimulationStats {
    unsigned long long searches = 0, candidates = 0, retries = 0;
};
class Game {
    friend class Neighborhood;
    using Command = Resident::Command;

  public:
    Game();
    SimulationStats stats;
    Meal meal;
    bool atDinner(ResidentId id) const;
    bool canServe(const Resident&, const Object&, Offer) const;
    Resident& current() { return member(selected()); }
    const Resident& current() const { return member(selected()); }
    ResidentId selectedId() const { return focus; }
    int indexOf(ResidentId id) const;
    Resident& member(ResidentId id) { return member(indexOf(id)); }
    const Resident& member(ResidentId id) const { return member(indexOf(id)); }
    House house;
    int world = -1, lot = -1, funds = 20000;
    int day = 1, speed = 1;
    double minute = 480;
    int count() const { return residents; }
    int controllable() const { return residents - int(bool(guest)); }
    bool visiting() const { return bool(guest); }
    bool traveling(ResidentId id) const { return id == departing; }
    ResidentId guestId() const { return guest; }
    int selected() const { return indexOf(focus); }
    Resident& member(int i);
    const Resident& member(int i) const;
    bool addResident(const Character& person);
    bool removeResident(int i);
    bool select(int i);
    int friendship(int i) const;
    Result socialize(ResidentId source, int i, bool joke = false);
    Result socialize(int i, bool joke = false) { return socialize(focus, i, joke); }
    // Player orders replace autonomous actions and queue behind other player orders.
    Result enqueueSocial(ResidentId source, int i, bool joke = false);
    Result enqueueSocial(int i, bool joke = false) { return enqueueSocial(focus, i, joke); }
    Result enqueue(ResidentId source, Cell c, Offer intent = Offer::Standard);
    Result enqueue(Cell c) { return enqueue(focus, c); }
    Result cancelCurrent(ResidentId source);
    Result cancelCurrent() { return cancelCurrent(focus); }
    Result cancelQueued(ResidentId source, int i);
    Result cancelQueued(int i) { return cancelQueued(focus, i); }
    std::string queueLabel(const Resident& actor, int i) const;
    std::string queueLabel(int i) const { return queueLabel(current(), i); }

    int size() const;
    Result buy(int worldIndex, int lotIndex);
    class Preview {
        friend class Game;
        friend class Neighborhood;
        Plan plan;
        House result;
        Quote estimate;
        unsigned long long revision;

      public:
        const Quote& quote() const { return estimate; }
        const House& layout() const { return result; }
    };
    Preview preview(const Plan&) const;
    Result apply(const Preview&);
    // Each quote prices an edit without making it.
    Quote quote(const Plan& plan) const;
    Result build(const Plan& plan);
    Quote moveQuote(Cell source, const Plan& plan) const;
    Result moveItem(Cell source, const Plan& plan);
    Quote starterQuote(bool furnished = false) const;
    Result starter(bool furnished = false);
    Result undo();
    Result redo();
    bool canUndo() const { return !past.empty(); }
    bool canRedo() const { return !future.empty(); }
    // Walks to a spot or uses the object there now, replacing any other orders.
    Result interact(ResidentId source, Cell c);
    Result interact(Cell c) { return interact(focus, c); }
    std::optional<Cell> groundTarget(Cell point) const;
    const Object* activeObject(int i) const;
    const Object* activeObject() const { return activeObject(selected()); }
    bool workedToday() const { return current().lastShift == day; }
    Result hire(ResidentId source, int index);
    Result hire(int index) { return hire(focus, index); }
    Result work(ResidentId source);
    Result work() { return work(focus); }
    SimTime now() const;
    void advanceTo(SimTime time);
    std::vector<Event> events;
    void tick(double seconds);
    // One home on its own. Neighborhood::save adds a backup and replaces the file safely.
    bool save(const std::filesystem::path& path) const;
    Result load(const std::filesystem::path& path);

  private:
    struct Edit {
        House previous;
        int cost;
    };
    std::deque<Edit> past, future;
    int residents = 1;
    ResidentId focus{0};
    unsigned nextObject = 1;
    unsigned long long nextAction = 1;
    void releasePartner(ResidentId id);
    int nextResident = 1;
    std::array<Resident, 5> roster;
    ResidentId guest, departing;
    bool background = false;
    bool encode(std::ostream&) const;
    int decode(std::istream&, bool nested = false); // The save's version, or 0 if it's invalid
    void convertTiles();
    SimTime requestTime(double seconds);
    std::optional<Cell> arrivalPoint() const;
    std::map<std::pair<ResidentId, ResidentId>, int> friends;
    int affinity(ResidentId first, ResidentId second) const;
    bool occupied(Cell c) const;
    bool reserved(const Resident& actor, ObjectId id) const;
    unsigned long long revision = 0;
    // Quarter-metre walking cells for the current layout. Edits clear it.
    struct WalkMap {
        int width = 0;
        std::vector<unsigned char> links; // One bit per direction, in walkSteps order
        std::vector<int> area;            // Cells share a value when a walk can join them
    } walkMap;
    void mapWalks();
    void reconcile(const House& previous);
    Resident* directed(ResidentId id);
    Result schedule(Resident& actor, Command command);
    SimTime backlog = 0;
    double fraction = 0;
    bool listening(const Resident&) const;
    void dispatch();
    Dinner dinner;
    ObjectId tableAt(const Object&) const;
    bool tablePartners(const Resident&, const Resident&) const;
    bool beginMealAction(Resident&, const Object&);
    void completeMealAction(Resident&);
    void updateDinner();
    Quote evaluate(const Plan& plan, House& next) const;
    Quote evaluateMove(Cell source, Plan plan, House& next) const;
    Quote evaluateStarter(House& next, bool furnished) const;
    void commit(House&& next, int cost);
    Result restore(std::deque<Edit>& from, std::deque<Edit>& to);
    bool chooseActivity(Resident& actor);
    bool wander(Resident& actor);
    bool navigate(Resident& actor, Command cmd, bool fromAI = false);
    bool findRoute(Resident& actor, Cell goal, const Object* item, int partnerIndex);
    void arrive(Resident& actor);
    void finishUse(Resident& actor);
    void finishShift(Resident& actor);
    bool valid() const;
};

} // namespace toon
