#include "neighborhood.hpp"
#include "rules.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <set>
#include <limits>

namespace toon {
using namespace detail;

namespace {
constexpr SimTime week = 7 * oneDay;
constexpr SimTime billTime = 6 * oneDay + 480 * oneMinute; // 8 AM on the last day of the week
constexpr int bill = 100;
constexpr SimTime tripLength = 15 * oneMinute;
constexpr size_t maxSection = 4 * 1024 * 1024;
} // namespace
bool Neighborhood::createNeighbor() {
    Game next;
    next.current().person = {"Sana", false, 2, 2, 1};
    if (!next.buy(active.world, (active.lot + 1) % 3) || !next.starter(true)) return false;
    return connect(std::move(next));
}

bool Neighborhood::connect(Game neighbor) {
    if (linked || !active.valid() || !neighbor.valid() || neighbor.world != active.world ||
        neighbor.lot == active.lot || active.nextResident > 1000000000)
        return false;
    // The incoming household is newly created. Allocate IDs out of the world's sequence.
    for (int i = 0; i < neighbor.count(); ++i) {
        const auto& r = neighbor.member(i);
        if (r.working() || r.busy() || r.moving() || r.queued() || !r.memories.empty()) return false;
    }
    if (!neighbor.friends.empty() || neighbor.count() < 1 || neighbor.count() > 4) return false;
    for (int i = 0; i < neighbor.count(); ++i)
        neighbor.member(i).id = {active.nextResident++};
    neighbor.select(0);
    neighbor.nextResident = active.nextResident;
    neighbor.nextAction = active.nextAction;
    neighbor.day = active.day;
    neighbor.minute = active.minute;
    neighbor.background = true;
    other = std::move(neighbor);
    linked = true;
    nextBill = active.now() / week * week + billTime;
    if (nextBill <= active.now()) nextBill += week;
    notice = "Neighbor moved in. Weekly bills are $100 per home.";
    return true;
}

void Neighborhood::swapHomes() {
    // The active lot owns the cross-household relationship map. The background
    // copy only changes when an already running conversation completes.
    other.friends = std::move(active.friends);
    active.nextAction = other.nextAction = std::max(active.nextAction, other.nextAction);
    auto rate = active.speed;
    std::swap(active, other);
    std::swap(active.fraction, other.fraction);
    std::swap(active.backlog, other.backlog);
    active.speed = rate;
    active.background = false;
    other.background = true;
    active.events.clear();
    other.events.clear();
    home = home == HouseholdId::First ? HouseholdId::Second : HouseholdId::First;
    notice = worlds[active.world].lots[active.lot].name;
}
bool Neighborhood::switchHome() {
    if (!linked || traveling() || active.guest) return false;
    swapHomes();
    return true;
}

bool Neighborhood::visit() {
    if (!linked || traveling() || !other.arrivalPoint()) return false;
    auto& r = active.guest ? active.member(active.guest) : active.current();
    if (r.working()) return false;
    active.releasePartner(r.id);
    r.interrupt();
    r.queue.clear();
    active.updateDinner();
    for (int i = 0; i < active.count(); ++i)
        std::erase_if(active.member(i).queue, [&](auto& order) { return order.partner == r.id; });
    active.departing = r.id;
    arrival = active.now() + tripLength;
    notice = "Traveling for 15 game minutes.";
    return true;
}
void Neighborhood::transfer() {
    auto position = other.arrivalPoint();
    auto id = active.departing;
    active.departing = {};
    arrival = 0;
    if (!position) {
        notice = "No safe arrival point. Stayed on the original lot.";
        return;
    }
    bool returning = bool(active.guest);
    int source = active.indexOf(id);
    auto& moved = other.roster.at(other.residents++);
    moved = std::move(active.roster[source]);
    moved.x = position->x;
    moved.z = position->z;
    for (int j = source + 1; j < active.count(); ++j)
        active.roster[j - 1] = std::move(active.roster[j]);
    active.roster[--active.residents] = Resident{};
    if (!active.count())
        active.focus = {};
    else if (active.focus == id)
        active.select(0);
    active.guest = {};
    if (returning)
        other.focus = id;
    else
        other.guest = id;
    swapHomes();
    notice = returning ? "Back home." : active.member(id).person.name + " is visiting. You control the hosts.";
}

void Neighborhood::accountFor(Game& game, Account& account) {
    for (auto& e : game.events)
        if (e.kind == Outcome::Paid) {
            ++account.shiftsPaid;
            account.lastShift = e.action;
            if (game.background) notice = game.member(e.actor).person.name + "   " + e.message;
        }
    if (game.now() == nextBill) {
        account.lastBill = int(nextBill / week) + 1;
        account.outstanding += bill;
        if (!game.background) notice = "Weekly household bill   $100";
    }
    const int paid = std::min(game.funds, account.outstanding);
    game.funds -= paid;
    account.outstanding -= paid;
}

void Neighborhood::tick(double seconds) {
    if (!linked) {
        active.tick(seconds);
        return;
    }
    if (!std::isfinite(seconds) || seconds <= 0 || active.speed < 1 || active.speed > 3) return;
    advanceTo(active.requestTime(seconds));
}
void Neighborhood::advanceTo(SimTime time) {
    if (!linked) {
        active.advanceTo(time);
        return;
    }
    if (time > lastInstant) return;
    std::vector<Event> results;
    while (active.now() < time) {
        SimTime step = std::min(time, nextBill);
        if (arrival) step = std::min(step, arrival);
        active.advanceTo(step);
        other.friends = active.friends;
        other.nextAction = active.nextAction;
        other.advanceTo(step);
        active.nextAction = other.nextAction;
        for (const auto& [pair, value] : other.friends)
            active.friends[pair] = std::max(value, active.friends[pair]);
        other.friends.clear();
        accountFor(active, accounts[int(home)]);
        accountFor(other, accounts[1 - int(home)]);
        results.insert(results.end(), active.events.begin(), active.events.end());
        if (step == nextBill) nextBill += week;
        if (step == arrival) {
            transfer();
            results.clear();
        }
    }
    active.events = std::move(results);
}
bool Neighborhood::consistent() const {
    if (!active.valid() || active.count() < 1 || active.controllable() < 1 || active.controllable() > 4)
        return false;
    if (!linked) return !active.guest;
    if (!other.valid() || other.count() > 4 || active.world != other.world || active.lot == other.lot ||
        active.now() != other.now() || nextBill <= active.now() || nextBill > active.now() + week ||
        nextBill % week != billTime || active.nextResident != other.nextResident)
        return false;
    if (bool(active.departing) != bool(arrival)) return false;
    if (arrival && (arrival <= active.now() || arrival > active.now() + tripLength ||
                    active.indexOf(active.departing) < 0 || active.member(active.departing).working() ||
                    active.member(active.departing).moving() || active.member(active.departing).busy()))
        return false;
    if (active.guest) {
        if (active.guest != active.member(active.count() - 1).id || active.guest == active.focus ||
            other.count() > 3 || active.member(active.guest).working() ||
            (arrival && active.departing != active.guest))
            return false;
    } else if (!other.count())
        return false;
    std::set<int> ids;
    for (auto* game : {&active, &other})
        for (int i = 0; i < game->count(); ++i)
            if (!ids.insert(game->member(i).id.value).second) return false;
    for (auto& [pair, value] : active.friends)
        if (!ids.contains(pair.first.value) || !ids.contains(pair.second.value) || value < 0 || value > 100)
            return false;
    for (auto& a : accounts)
        if (a.lastBill < 0 || a.lastBill > nextBill / week || a.outstanding < 0 || a.outstanding > 150000000 ||
            a.shiftsPaid < 0 || a.shiftsPaid > 100000000)
            return false;
    return true;
}
bool Neighborhood::write(std::ostream& out) const {
    if (!consistent()) return false;
    if (!linked) return active.encode(out);
    out << "DAYBLOOM_TOWN 1\n"
        << int(home) << ' ' << arrival << ' ' << active.departing.value << ' ' << active.guest.value << ' '
        << nextBill << '\n';
    for (auto& a : accounts)
        out << a.lastBill << ' ' << a.outstanding << ' ' << a.shiftsPaid << ' ' << a.lastShift.value << '\n';
    out << active.friends.size() << '\n';
    for (auto& [pair, value] : active.friends)
        out << pair.first.value << ' ' << pair.second.value << ' ' << value << '\n';
    for (auto* game : {&active, &other}) {
        std::ostringstream section;
        if (!game->encode(section) || section.view().size() > maxSection) return false;
        out << section.view().size() << '\n' << section.view();
    }
    return bool(out);
}
Result Neighborhood::read(const std::filesystem::path& path) {
    const Result invalid{false, "Save unavailable or invalid."};
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) > 2 * maxSection + 4096 || ec) return invalid;
    std::ifstream in(path, std::ios::binary);
    in.imbue(std::locale::classic());
    std::string header;
    if (!(in >> header)) return invalid;
    if (header == "DAYBLOOM") return active.load(path);
    int version, number;
    ResidentId passenger, visitor;
    if (header != "DAYBLOOM_TOWN" ||
        !(in >> version >> number >> arrival >> passenger.value >> visitor.value >> nextBill) || version != 1 ||
        number < 0 || number > 1 || passenger.value < -1 || visitor.value < -1)
        return invalid;
    home = HouseholdId(number);
    linked = true;
    for (auto& a : accounts)
        if (!(in >> a.lastBill >> a.outstanding >> a.shiftsPaid >> a.lastShift.value)) return invalid;
    int pairs;
    if (!(in >> pairs) || pairs < 0 || pairs > 36) return invalid;
    decltype(active.friends) relations;
    for (int i = 0; i < pairs; ++i) {
        ResidentId a, b;
        int value;
        if (!(in >> a.value >> b.value >> value) || a > b ||
            !relations.emplace(std::make_pair(a, b), value).second)
            return invalid;
    }
    for (Game* game : {&active, &other}) {
        size_t length;
        if (!(in >> length) || length > maxSection || in.get() != '\n') return invalid;
        std::string bytes(length, ' ');
        if (!in.read(bytes.data(), length)) return invalid;
        std::istringstream section(bytes);
        if (!game->decode(section, true)) return invalid;
        for (const auto& [key, value] : game->friends) {
            auto it = relations.find(key);
            if (it == relations.end() || it->second != value) return invalid;
        }
    }
    for (const auto& [key, value] : relations) {
        if (active.indexOf(key.first) >= 0 && active.indexOf(key.second) >= 0 &&
            active.affinity(key.first, key.second) != value)
            return invalid;
    }
    active.friends = std::move(relations);
    other.friends.clear();
    active.departing = passenger;
    active.guest = visitor;
    other.background = true;
    if (!(in >> std::ws).eof() || !consistent()) return invalid;
    return {true, "Welcome home, " + active.current().person.name + "!"};
}
Result Neighborhood::load(const std::filesystem::path& path) {
    Neighborhood candidate;
    const auto result = candidate.read(path);
    if (result) *this = std::move(candidate);
    return result;
}
Result Neighborhood::recover(const std::filesystem::path& path) {
    auto copy = path;
    copy += ".bak";
    if (!load(copy)) return {false, "No usable household or backup."};
    return {true, "Recovered previous save. Save to keep this version."};
}
Result Neighborhood::save(const std::filesystem::path& path) const {
    const Result failed{false, "Could not save household."};
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return failed;
    auto temp = path;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.imbue(std::locale::classic());
    bool ok = out && write(out);
    out.close();
    Neighborhood verify;
    if (ok && out && verify.read(temp)) {
        if (std::filesystem::exists(path, ec) && !ec) {
            Neighborhood old;
            if (old.read(path)) {
                auto prior = path;
                prior += ".bak";
                std::filesystem::copy_file(path, prior, std::filesystem::copy_options::overwrite_existing, ec);
            }
        }
        if (!ec) std::filesystem::rename(temp, path, ec);
        if (!ec) return {true, "Household saved."};
    }
    std::filesystem::remove(temp, ec);
    return failed;
}
} // namespace toon
