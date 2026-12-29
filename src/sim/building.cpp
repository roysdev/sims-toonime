#include "rules.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace toon {
namespace detail {
// Whether an item stays on the lot, out of the water and clear of other furniture.
bool fits(const House& house, const Object& item, int size) {
    const Cell center = centerOf(item), span = dimensions(item.type, item.rotation);
    const auto within = [size](float middle, float width) {
        return middle - width * .5f >= -.001f && middle + width * .5f <= size + .001f;
    };
    return within(center.x, span.x) && within(center.z, span.z) && !poolOverlap(house, item) &&
           std::none_of(house.objects.begin(), house.objects.end(),
                        [&](const Object& other) { return &other != &item && furnitureOverlap(other, item); });
}
} // namespace detail
using namespace detail;

Quote Game::evaluate(const Plan& plan, House& next) const {
    if (!size()) return {false, 0, "Choose a lot first."};
    next = house;
    auto q = applyPlan(*this, plan, next);
    if (q.valid && q.cost > funds) return {false, q.cost, "Not enough household funds."};
    if (q.valid && static_cast<long long>(funds) - q.cost > balanceLimit(*this))
        return {false, q.cost, "Household funds limit reached."};
    return q;
}

Game::Preview Game::preview(const Plan& plan) const {
    Preview p;
    p.plan = plan;
    p.revision = revision;
    p.estimate = evaluate(plan, p.result);
    return p;
}

Quote Game::quote(const Plan& plan) const {
    House next;
    return evaluate(plan, next);
}

Result Game::build(const Plan& plan) {
    House next;
    const auto quote = evaluate(plan, next);
    if (!quote.valid) return {false, quote.message};
    commit(std::move(next), quote.cost);
    std::string message = plan.tool == Tool::Sell ? "Removed." : std::string(label(plan.tool)) + " placed.";
    if (quote.cost > 0) message += " -$" + std::to_string(quote.cost);
    if (quote.cost < 0) message += " +$" + std::to_string(-quote.cost);
    return {true, message};
}

Result Game::apply(const Preview& p) {
    if (!p.estimate.valid) return {false, p.estimate.message};
    if (p.revision != revision) return {false, "Layout changed. Preview again."};
    // Balance and resident positions can change without a layout revision.
    return build(p.plan);
}

Quote Game::evaluateMove(Cell source, Plan plan, House& next) const {
    const Object* item = house.atAnchor(source);
    if (!item) item = house.objectAt(source);
    if (!item) return {false, 0, "Choose a piece of furniture."};
    plan.tool = item->type;
    if (item->rotation == plan.rotation && separation(centerOf(*item), plan.start) < .001f)
        return {false, 0, "Move or rotate this item."};
    next = house;
    next.objects.erase(next.objects.begin() + (item - house.objects.data()));
    auto quote = applyPlan(*this, plan, next);
    quote.cost = 0;
    if (quote.valid) next.objects.back().id = item->id;
    return quote;
}

Quote Game::moveQuote(Cell source, const Plan& plan) const {
    House next;
    return evaluateMove(source, plan, next);
}

Result Game::moveItem(Cell source, const Plan& plan) {
    House next;
    const auto quote = evaluateMove(source, plan, next);
    if (!quote.valid) return {false, quote.message};
    commit(std::move(next), 0);
    return {true, "Furniture moved."};
}

Quote Game::evaluateStarter(House& next, bool furnished) const {
    if (!size()) return {false, 0, "Choose a lot first."};
    if (!house.floors.empty() || !house.walls.empty() || !house.objects.empty() || !house.surfaces.empty() ||
        !house.regions.empty())
        return {false, 0, "The starter home needs an empty lot."};

    // An 8 by 7 m cottage. One wall and floor tile per metre keeps every panel separately
    // editable and lets a single roof cover the three rooms.
    const Cell corner{(size() - 8) / 2, (size() - 7) / 2};
    next = {};
    int cost = 0;
    auto wall = [&](float x, float z, bool alongX) {
        const Cell at{corner.x + x, corner.z + z};
        for (const auto& w : next.walls)
            if (w.at == at && w.alongX == alongX) return; // Rooms share this one.
        next.walls.push_back({at, alongX, Tool::Wall});
        cost += price(Tool::Wall);
    };
    struct {
        int x0, z0, x1, z1;
    } constexpr rooms[] = {{0, 0, 5, 3}, {5, 0, 8, 3}, {0, 3, 8, 7}}; // Bedroom, bathroom, living room
    for (const auto& room : rooms) {
        for (int x = room.x0; x < room.x1; ++x) {
            wall(x, room.z0, true);
            wall(x, room.z1, true);
        }
        for (int z = room.z0; z < room.z1; ++z) {
            wall(room.x1, z, false);
            wall(room.x0, z, false);
        }
        for (int x = room.x0; x < room.x1; ++x)
            for (int z = room.z0; z < room.z1; ++z)
                next.floors.push_back({corner.x + x, corner.z + z});
    }
    struct Fitting {
        Tool type;
        Cell at; // The middle of an opening or piece of furniture
        int rotation = 0;
    };
    std::vector<Fitting> fittings = {
        {Tool::Door, {3.5, 3}},     {Tool::Door, {6.5, 3}},    {Tool::Door, {4.5, 7}},
        {Tool::Window, {1.5, 0}},   {Tool::Window, {8, 1.5}},  {Tool::Window, {1.5, 7}},
        {Tool::Window, {8, 4.5}},   {Tool::Window, {0, 4.5}},  {Tool::Bed, {1, 1.5}},
        {Tool::Plant, {4.5, .5}},   {Tool::Shower, {7.5, .5}}, {Tool::Sofa, {.5, 5}, 1},
        {Tool::Fridge, {7.5, 3.5}}, {Tool::Desk, {2.5, 3.5}}};
    if (furnished)
        fittings.insert(fittings.end(), {{Tool::Toilet, {5.5, .5}},
                                         {Tool::Sink, {5.5, 2.5}, 2},
                                         {Tool::Dresser, {3, .5}},
                                         {Tool::Bed, {1, 2.5}},
                                         {Tool::Table, {6, 5.5}},
                                         {Tool::Chair, {5.5, 4.5}},
                                         {Tool::Bookcase, {.5, 3.5}},
                                         {Tool::Counter, {7.5, 4.5}, 3},
                                         {Tool::Lamp, {1.5, 6.5}},
                                         {Tool::Flowers, {.5, 7.5}},
                                         {Tool::Tree, {7.5, 7.5}}});
    for (const auto& item : fittings) {
        const Cell at{corner.x + item.at.x, corner.z + item.at.z};
        const Quote result = applyPlan(*this, {item.type, at, at, item.rotation}, next);
        if (!result.valid) return result;
        cost += result.cost;
    }
    if (funds < cost) return {false, cost, "Not enough household funds."};
    return {true, cost, {}};
}

Quote Game::starterQuote(bool furnished) const {
    House next;
    return evaluateStarter(next, furnished);
}

Result Game::starter(bool furnished) {
    House next;
    const auto quote = evaluateStarter(next, furnished);
    if (!quote.valid) return {false, quote.message};
    commit(std::move(next), quote.cost);
    return {true, "Starter home built. -$" + std::to_string(quote.cost)};
}

void Game::commit(House&& next, int cost) {
    for (auto& o : next.objects)
        if (!o.id) o.id = ObjectId{nextObject++};
    // Keep only the economic delta in history, so undo never rolls back a paycheck.
    past.push_back({std::move(house), cost});
    if (past.size() > 64) past.pop_front();
    future.clear();
    house = std::move(next);
    funds -= cost;
    reconcile(past.back().previous);
}

Result Game::restore(std::deque<Edit>& from, std::deque<Edit>& to) {
    if (from.empty()) return {false, "Nothing to change."};
    Edit& edit = from.back();
    if (funds + edit.cost < 0 || funds + edit.cost > balanceLimit(*this))
        return {false, "Insufficient funds or balance limit reached."};
    for (int i = 0; i < count(); ++i)
        if (!vacant(edit.previous, {member(i).x, member(i).z})) return {false, "Move your resident first."};
    funds += edit.cost;
    to.push_back({std::move(house), -edit.cost});
    house = std::move(edit.previous);
    from.pop_back();
    reconcile(to.back().previous);
    return {true, &from == &past ? "Edit undone." : "Edit redone."};
}

Result Game::undo() {
    return restore(past, future);
}

Result Game::redo() {
    return restore(future, past);
}

// Revalidate only interactions whose target or remaining route no longer works.
void Game::reconcile(const House& old) {
    ++revision;
    walkMap = {};
    for (int i = 0; i < count(); ++i) {
        auto& r = member(i);
        std::erase_if(r.queue, [&](auto& cmd) {
            if (!cmd.object) return false;
            const auto* item = house.find(cmd.object);
            if (!item) return true; // Sold
            cmd.at = centerOf(*item);
            return false;
        });
        if (!r.moving() && !r.busy()) continue;
        auto* target = house.find(r.object);
        auto* before = old.find(r.object);
        bool ok =
            !r.object || (target && before && target->at == before->at && target->rotation == before->rotation);
        Cell from{r.x, r.z};
        for (auto cell : r.route) {
            if (!ok) break;
            const Cell end{cell.x + .5, cell.z + .5};
            ok = vacant(house, end) && clearWalk(house, from, end);
            from = end;
        }
        if (ok && target) ok = inReach(house, from, *target);
        if (ok && r.intent == Offer::Dine && r.busy()) ok = target && tableAt(*target) == r.table;
        if (ok && r.partner && r.busy()) ok = canTalk(house, r, member(r.partner));
        if (ok) continue;
        if (r.moving() && (!r.object || target)) {
            const Cell end{r.route.back().x + .5, r.route.back().z + .5};
            Command cmd{end, r.partner, r.joking, r.intent, r.object, !r.partner && !r.object};
            if (navigate(r, cmd, r.automatic)) continue;
        }
        r.interrupt();
    }
    updateDinner();
}
} // namespace toon
