#include "game.hpp"
#include "layout.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <string_view>
#include <set>
namespace toon {
namespace detail {
int balanceLimit(const Game&);
float approachDistance(Cell here, const Object&);
bool clearLine(const House&, Cell a, Cell b);
bool fits(const House&, const Object&, int size);
std::minstd_rand residentRandom(int, int, int);
} // namespace detail
using namespace detail;
namespace {
// Keep the no-activity sentinel stable when build tools are appended to the catalog.
constexpr int noActivity = 28;
// Stable asset keys are independent of display names and enum order.
struct AssetKey {
    Tool type;
    std::string_view key;
};
constexpr AssetKey assets[] = {
    {Tool::Bed, "bed"},         {Tool::Fridge, "fridge"},     {Tool::Shower, "shower"},
    {Tool::Sofa, "sofa"},       {Tool::Desk, "desk"},         {Tool::Plant, "plant"},
    {Tool::Toilet, "toilet"},   {Tool::Table, "table"},       {Tool::Chair, "chair"},
    {Tool::Lamp, "lamp"},       {Tool::Bookcase, "bookcase"}, {Tool::Sink, "sink"},
    {Tool::Counter, "counter"}, {Tool::Dresser, "dresser"},   {Tool::Tree, "tree"},
    {Tool::Flowers, "flowers"}, {Tool::Count, "idle"}};
std::string_view assetKey(Tool type) {
    for (auto& a : assets)
        if (a.type == type) return a.key;
    return {};
}
bool readAsset(std::istream& input, Tool& type) {
    std::string key;
    if (!(input >> key)) return false;
    for (auto& a : assets)
        if (a.key == key) {
            type = a.type;
            return true;
        }
    return false;
}

} // namespace
bool Game::save(const std::filesystem::path& path) {
    current().message = "Could not save the household.";
    if (!valid()) return false;
    auto temporary = path;
    temporary += ".tmp";
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    if (!encode(out)) return false;
    out.close();
    if (out) std::filesystem::rename(temporary, path, ec);
    if (!out || ec) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    current().message = "Household saved.";
    return true;
}

bool Game::encode(std::ostream& out) const {
    if (!valid()) return false;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10) << "DAYBLOOM 13\n"
        << world << ' ' << lot << ' ' << funds << ' ' << day << ' ' << minute << ' ' << speed << '\n'
        << "1 " << house.regions.size() << '\n'; // Homes saved with 0 here used whole tiles.
    for (const auto& r : house.regions)
        out << r.at.x << ' ' << r.at.z << ' ' << r.width << ' ' << r.depth << ' ' << int(r.type) << ' '
            << r.finish << '\n';
    out << house.floors.size() << '\n';
    for (Cell c : house.floors)
        out << c.x << ' ' << c.z << '\n';
    out << house.walls.size() << '\n';
    for (const Wall& w : house.walls)
        out << w.at.x << ' ' << w.at.z << ' ' << w.alongX << ' ' << static_cast<int>(w.type) << ' ' << w.finish
            << ' ' << w.length << ' ' << w.angle << '\n';
    out << house.objects.size() << '\n';
    for (const Object& o : house.objects)
        out << o.at.x << ' ' << o.at.z << ' ' << assetKey(o.type) << ' ' << o.rotation << '\n';
    out << house.surfaces.size() << '\n';
    for (const auto& s : house.surfaces)
        out << s.at.x << ' ' << s.at.z << ' ' << int(s.type) << ' ' << s.finish << '\n';
    out << count() << ' ' << selected() << ' ' << nextResident << '\n';
    for (int i = 0; i < count(); ++i)
        out << member(i).id.value << '\n';
    for (int i = 0; i < count(); ++i) {
        const auto& r = member(i);
        const auto& p = r.person;
        out << std::quoted(p.name) << ' ' << (p.female ? "flor.ue5" : "elio.ue5") << ' ' << p.skin << ' '
            << p.hair << ' ' << p.outfit << ' ' << p.studioModel << ' ' << p.hairStyle << ' ' << p.outfitStyle
            << ' ' << p.build << ' ' << p.face << ' ' << p.trait << '\n'
            << r.x << ' ' << r.z << ' ' << r.yaw << ' ' << r.hunger << ' ' << r.energy << ' ' << r.hygiene
            << ' ' << r.fun << ' ' << r.bladder << ' ' << r.social << '\n'
            << r.career << ' ' << r.level << ' ' << r.shifts << ' ' << r.workLeft << ' ' << r.lastShift << ' '
            << r.earned << '\n'
            << assetKey(r.pending) << ' ' << r.route.size() << '\n';
        for (Cell c : r.route)
            out << c.x << ' ' << c.z << '\n';
        out << int(r.mode) << ' ' << r.autonomyDelay << ' ' << r.useLeft << ' ' << r.target.x << ' '
            << r.target.z << ' ' << r.partner.value << ' ' << r.joking << ' ' << r.queue.size() << '\n'
            << r.automatic << ' ' << r.random << '\n';
        for (auto cmd : r.queue)
            out << cmd.at.x << ' ' << cmd.at.z << ' ' << cmd.partner.value << ' ' << cmd.joke << '\n';
        for (int j = 0; j < count(); ++j)
            out << affinity(r.id, member(j).id) << ' ';
        out << '\n';
    }
    out << fraction << ' ' << backlog << '\n';
    for (int i = 0; i < count(); ++i)
        out << member(i).segmentLeft << '\n';
    out << nextObject << ' ' << nextAction << '\n';
    for (auto& item : house.objects)
        out << item.id.value << '\n';
    for (int i = 0; i < count(); ++i) {
        auto& r = member(i);
        out << r.action.value << ' ' << r.object.value << ' ' << int(r.intent) << '\n';
        for (auto& cmd : r.queue)
            out << cmd.object.value << ' ' << int(cmd.intent) << ' ' << cmd.ground << '\n';
    }
    out << meal.batch.value << ' ' << meal.servings << ' ' << meal.special << '\n'
        << dinner.id.value << ' ' << dinner.first.value << ' ' << dinner.second.value << ' ' << dinner.end
        << '\n';
    for (int i = 0; i < count(); ++i) {
        const auto& r = member(i);
        out << r.cookingXP << ' ' << r.cookingGoal << ' ' << r.happyUntil << ' ' << r.served.value << ' '
            << r.talked.value << ' ' << r.table.value << ' ' << r.memories.size() << '\n';
        for (auto& m : r.memories)
            out << m.event.value << ' ' << m.friendId.value << ' ' << m.when << '\n';
    }
    for (int i = 0; i < count(); ++i)
        out << member(i).dailyShift << '\n';
    out << "END\n";
    return bool(out);
}
bool Game::load(const std::filesystem::path& path) {
    current().message = "Save unavailable or invalid.";
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) > 4 * 1024 * 1024 || ec) return false;
    std::ifstream in(path, std::ios::binary);
    return decode(in);
}
// Early homes positioned everything by whole tiles, which already line up in world coordinates.
// Two things differ. A tree is wider than the tile it reserved, so refund any that now overlap
// something. Residents also stood in the next tile, slightly too far from small furniture.
void Game::convertTiles() {
    for (auto it = house.objects.begin(); it != house.objects.end();) {
        if (it->type != Tool::Tree || fits(house, *it, size())) {
            ++it;
            continue;
        }
        for (int i = 0; i < count(); ++i) {
            auto& r = member(i);
            if (r.object == it->id) r.interrupt();
            std::erase_if(r.queue, [&](const auto& cmd) { return cmd.object == it->id; });
        }
        funds = std::min(balanceLimit(*this), funds + price(Tool::Tree));
        it = house.objects.erase(it);
    }
    for (int i = 0; i < count(); ++i) {
        auto& r = member(i);
        const auto* item = house.find(r.object);
        if (!item) continue;
        Cell stand = r.moving() ? Cell{r.route.back().x + .5, r.route.back().z + .5} : Cell{r.x, r.z};
        const Cell center = centerOf(*item);
        const float gap = approachDistance(stand, *item);
        if (gap <= 0 || gap > .3f) continue;
        const float step = gap * 1.2f / std::hypot(center.x - stand.x, center.z - stand.z);
        stand = {std::lerp(stand.x, center.x, step), std::lerp(stand.z, center.z, step)};
        if (r.moving()) {
            r.route.back() = {stand.x - .5f, stand.z - .5f};
        } else {
            r.x = stand.x;
            r.z = stand.z;
        }
    }
}

bool Game::decode(std::istream& in, bool nested) {
    in.imbue(std::locale::classic());
    Game g;
    std::string tag;
    int version;
    if (!(in >> tag >> version) || tag != "DAYBLOOM" || version < 1 || version > 13) return false;
    if (version < 4) {
        if (!(in >> std::quoted(g.current().person.name) >> g.current().person.female >>
              g.current().person.skin >> g.current().person.hair >> g.current().person.outfit))
            return false;
        if (version >= 2 && !(in >> g.current().person.studioModel)) return false;
        if (!(in >> g.world >> g.lot >> g.funds >> g.day >> g.minute >> g.speed >> g.current().x >>
              g.current().z >> g.current().yaw >> g.current().hunger >> g.current().energy >>
              g.current().hygiene >> g.current().fun >> g.current().career >> g.current().level >>
              g.current().shifts >> g.current().workLeft >> g.current().lastShift))
            return false;
    } else if (!(in >> g.world >> g.lot >> g.funds >> g.day >> g.minute >> g.speed))
        return false;
    const int n = g.size();
    if (!n) return false;
    const auto readCount = [&](auto& entries, int limit) {
        int count;
        if (!(in >> count) || count < 0 || count > limit) return false;
        entries.resize(count);
        return true;
    };
    bool world = false; // Coordinates in metres instead of tile numbers
    if (version >= 5) {
        if (!(in >> world) || !readCount(g.house.regions, 4096)) return false;
        for (auto& r : g.house.regions) {
            int t;
            if (!(in >> r.at.x >> r.at.z >> r.width >> r.depth >> t >> r.finish)) return false;
            r.type = static_cast<Tool>(t);
        }
    }
    if (!readCount(g.house.floors, n * n)) return false;
    for (Cell& c : g.house.floors)
        if (!(in >> c.x >> c.z)) return false;
    if (!readCount(g.house.walls, 8192)) return false;
    int tool;
    for (Wall& w : g.house.walls) {
        if (!(in >> w.at.x >> w.at.z >> w.alongX >> tool)) return false;
        w.type = static_cast<Tool>(tool);
        if (version >= 4 && !(in >> w.finish)) return false;
        if (version >= 5 && !(in >> w.length >> w.angle)) return false;
    }
    if (!readCount(g.house.objects, 4096)) return false;
    for (Object& o : g.house.objects) {
        if (!(in >> o.at.x >> o.at.z)) return false;
        if (version >= 7) {
            if (!readAsset(in, o.type)) return false;
        } else {
            if (!(in >> tool)) return false;
            o.type = static_cast<Tool>(tool);
        }
        if (!(in >> o.rotation) || (version < 6 && o.rotation > 23)) return false;
    }
    if (version >= 4) {
        if (!readCount(g.house.surfaces, 2 * n * n)) return false;
        for (auto& s : g.house.surfaces) {
            if (!(in >> s.at.x >> s.at.z >> tool >> s.finish)) return false;
            s.type = static_cast<Tool>(tool);
        }
        int selectedIndex;
        if (!(in >> g.residents >> selectedIndex) || g.residents < (nested ? 0 : 1) ||
            g.residents > (nested ? 5 : 4) ||
            (g.residents == 0 ? selectedIndex != -1 : (selectedIndex < 0 || selectedIndex >= g.residents)))
            return false;
        g.nextResident = g.residents;
        if (version >= 9 && (!(in >> g.nextResident) || g.nextResident < g.residents)) return false;
        for (int i = 0; i < g.count(); ++i) {
            int id = i;
            if (version >= 9 && (!(in >> id) || id < 0 || id >= g.nextResident)) return false;
            for (int j = 0; j < i; ++j)
                if (g.member(j).id.value == id) return false;
            g.member(i).id = ResidentId{id};
        }
        if (g.count())
            g.select(selectedIndex);
        else
            g.focus = {};
    }
    for (int i = 0; i < g.count(); ++i) {
        auto& r = g.member(i);
        if (version >= 4) {
            auto& p = r.person;
            if (!(in >> std::quoted(p.name))) return false;
            if (version >= 7) {
                std::string profile;
                if (!(in >> profile) || (profile != "flor.ue5" && profile != "elio.ue5")) return false;
                p.female = profile == "flor.ue5";
            } else if (!(in >> p.female))
                return false;
            if (!(in >> p.skin >> p.hair >> p.outfit >> p.studioModel >> p.hairStyle >> p.outfitStyle >>
                  p.build >> p.face >> p.trait >> r.x >> r.z >> r.yaw >> r.hunger >> r.energy >> r.hygiene >>
                  r.fun >> r.bladder >> r.social >> r.career >> r.level >> r.shifts >> r.workLeft >>
                  r.lastShift >> r.earned))
                return false;
        }
        if (version >= 7) {
            if (!readAsset(in, r.pending)) return false;
        } else {
            if (!(in >> tool)) return false;
            r.pending = tool == (version < 4 ? 12 : noActivity) ? Tool::Count : static_cast<Tool>(tool);
        }
        if (!readCount(r.route, 16 * n * n + 1)) return false;
        for (Cell& c : r.route)
            if (!(in >> c.x >> c.z)) return false;
        // Versions 3-7 stored Auto care as 0 (Off) or 1 (Basic).
        int mode = 0;
        if (version >= 3) {
            if (!(in >> mode >> r.autonomyDelay >> r.useLeft >> r.target.x >> r.target.z) || mode < 0 ||
                mode > (version >= 8 ? 2 : 1))
                return false;
        } else if (r.moving() && isFurniture(r.pending)) {
            // Older saves stored only the item type and the tile next to it.
            const Cell stand{r.route.back().x + .5, r.route.back().z + .5};
            for (const auto& item : g.house.objects)
                if (item.type == r.pending && approachDistance(stand, item) < .3f &&
                    clearLine(g.house, stand, centerOf(item))) {
                    r.target = item.at;
                    break;
                }
        }
        r.mode = static_cast<Autonomy>(mode);
        if (version < 8) r.random = residentRandom(g.world, g.lot, i);
        if (version >= 4) {
            if (!(in >> r.partner.value >> r.joking) || !readCount(r.queue, 6)) return false;
            if (version >= 8 && !(in >> r.automatic >> r.random)) return false;
            for (auto& cmd : r.queue) {
                if (!(in >> cmd.at.x >> cmd.at.z >> cmd.partner.value >> cmd.joke)) return false;
                if (!world) cmd.at = {cmd.at.x + .5, cmd.at.z + .5};
            }
            for (int j = 0; j < g.count(); ++j) {
                int value;
                if (!(in >> value) || value < 0 || value > 100) return false;
                auto other = g.member(j).id;
                if (j < i && g.affinity(r.id, other) != value) return false;
                if (value) g.friends[std::minmax(r.id, other)] = value;
            }
        }
    }
    if (version >= 10) {
        if (!(in >> g.fraction >> g.backlog) || !(g.fraction >= -.5 && g.fraction <= .5) || g.backlog < 0 ||
            g.backlog > 14400000000000000LL)
            return false;
        for (int i = 0; i < g.count(); ++i) {
            auto& r = g.member(i);
            if (!(in >> r.segmentLeft) || r.segmentLeft < 0 || r.segmentLeft > 30000000 ||
                (!r.moving() && r.segmentLeft))
                return false;
        }
    }
    if (version >= 11 && (!(in >> g.nextObject >> g.nextAction) || !g.nextObject || !g.nextAction ||
                          g.nextObject > 2000000000u || g.nextAction > 9000000000000000000ULL))
        return false;
    std::set<unsigned> seen;
    for (auto& item : g.house.objects) {
        if (version < 11)
            item.id = {g.nextObject++};
        else if (!(in >> item.id.value) || !item.id || item.id.value >= g.nextObject ||
                 !seen.insert(item.id.value).second)
            return false;
    }
    for (int i = 0; i < g.count(); ++i) {
        auto& r = g.member(i);
        if (version >= 11) {
            int offer;
            if (!(in >> r.action.value >> r.object.value >> offer) || offer < 0 || offer > int(Offer::Dine))
                return false;
            r.intent = Offer(offer);
            if (r.intent != Offer::Standard && !interaction(r.pending, r.intent).minutes) return false;
        } else {
            if (r.working() || r.busy() || r.moving()) r.action = {g.nextAction++};
            if (auto* item = g.house.atAnchor(r.target); item && isFurniture(r.pending)) r.object = item->id;
        }
        for (auto& cmd : r.queue) {
            if (version < 11) {
                if (!cmd.partner) {
                    if (auto* item = g.house.objectAt(cmd.at))
                        cmd.object = item->id;
                    else
                        cmd.ground = true;
                }
            } else {
                int offer;
                if (!(in >> cmd.object.value >> offer >> cmd.ground) || offer < 0 || offer > int(Offer::Dine))
                    return false;
                cmd.intent = Offer(offer);
                const auto* item = g.house.find(cmd.object);
                if (int(bool(cmd.partner)) + int(bool(cmd.object)) + int(cmd.ground) != 1 ||
                    (cmd.object && !item) ||
                    (cmd.intent != Offer::Standard && (!item || !interaction(item->type, cmd.intent).minutes)))
                    return false;
            }
        }
    }
    if (!world) g.convertTiles();
    if (version >= 12) {
        auto& m = g.meal;
        auto& d = g.dinner;
        if (!(in >> m.batch.value >> m.servings >> m.special >> d.id.value >> d.first.value >> d.second.value >>
              d.end) ||
            m.servings < 0 || m.servings > 2 || (m.servings && !m.batch.value) ||
            m.batch.value >= g.nextAction || d.id.value >= g.nextAction)
            return false;
        int claims = 0;
        for (int i = 0; i < g.count(); ++i) {
            auto& r = g.member(i);
            if (!(in >> r.cookingXP >> r.cookingGoal >> r.happyUntil >> r.served.value >> r.talked.value >>
                  r.table.value) ||
                r.cookingXP < 0 || r.cookingXP > 10000000 || !readCount(r.memories, 8))
                return false;
            for (auto& memory : r.memories)
                if (!(in >> memory.event.value >> memory.friendId.value >> memory.when) || memory.when < 0 ||
                    memory.event.value >= g.nextAction)
                    return false;
            if (r.intent == Offer::Dine && r.moving()) ++claims;
            if (r.intent == Offer::Dine && r.busy()) {
                const auto* item = g.house.find(r.object);
                if (!item || !r.table || g.tableAt(*item) != r.table || !r.served.value) return false;
            } else if (r.table || r.served.value)
                return false;
        }
        if (claims > m.servings) return false;
        if (!g.valid()) return false;
        if (d.id.value &&
            (g.indexOf(d.first) < 0 || g.indexOf(d.second) < 0 || d.first == d.second || d.end <= g.now() ||
             d.end > g.now() + 8000000 || !g.tablePartners(g.member(d.first), g.member(d.second))))
            return false;
    }
    if (version >= 13)
        for (int i = 0; i < g.count(); ++i) {
            auto& r = g.member(i);
            if (!(in >> r.dailyShift) || (r.dailyShift && r.career < 0)) return false;
        }
    if (!(in >> tag) || tag != "END" || !(in >> std::ws).eof() || !g.valid()) return false;
    *this = std::move(g);
    if (count())
        current().message = version < 8 ? "Choose AI / Intelligent for each resident to let them explore."
                                        : "Welcome home, " + current().person.name + "!";
    return true;
}

} // namespace toon
