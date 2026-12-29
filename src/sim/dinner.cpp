#include "rules.hpp"
#include "layout.hpp"
#include <cmath>
#include <algorithm>
namespace toon {
using namespace detail;

namespace {
bool cooking(Offer type) {
    return type == Offer::Cook || type == Offer::Special;
}
} // namespace

ObjectId Game::tableAt(const Object& chair) const {
    auto c = centerOf(chair);
    float closest = 2.25f;
    ObjectId table;
    for (auto& item : house.objects)
        if (item.type == Tool::Table) {
            auto p = centerOf(item);
            float d = std::hypot(p.x - c.x, p.z - c.z);
            if (d < closest &&
                std::none_of(
                    house.walls.begin(), house.walls.end(), [&](auto& w) { return obstructs(w, c, p); })) {
                closest = d;
                table = item.id;
            }
        }
    return table;
}
bool Game::canServe(const Resident& who, const Object& item, Offer offer) const {
    if (!interaction(item.type, offer).minutes) return false;
    if (cooking(offer)) {
        if (who.id == guest || funds < interaction(item.type, offer).cost || meal.servings ||
            (offer == Offer::Special && !who.cookingXP))
            return false;
        for (int i = 0; i < count(); ++i)
            if (member(i).id != who.id && cooking(member(i).intent)) return false;
    }
    if (offer == Offer::Dine) {
        if (!tableAt(item)) return false;
        int available = meal.servings;
        for (int i = 0; i < count(); ++i) {
            const auto& r = member(i);
            if (r.id != who.id && r.intent == Offer::Dine && r.moving()) --available;
        }
        return available > 0;
    }
    return true;
}
bool Game::beginMealAction(Resident& actor, const Object& item) {
    if (!canServe(actor, item, actor.intent)) return false;
    funds -= interaction(item.type, actor.intent).cost;
    if (actor.intent == Offer::Dine) {
        --meal.servings;
        actor.table = tableAt(item);
        actor.served = meal.batch;
    }
    return true;
}
void Game::completeMealAction(Resident& actor) {
    if (cooking(actor.intent)) {
        ++actor.cookingXP;
        meal = {actor.action, 2, actor.intent == Offer::Special};
        actor.message =
            actor.cookingXP == 1 ? "Dinner is ready. Garden stew unlocked!" : "Dinner for two is ready.";
    } else {
        actor.hunger = 100;
        actor.message = "Enjoyed dinner.";
        actor.served = {};
        actor.table = {};
    }
}
bool Game::tablePartners(const Resident& a, const Resident& b) const {
    return a.busy() && b.busy() && a.intent == Offer::Dine && b.intent == Offer::Dine && a.table &&
           a.table == b.table && a.served == b.served && house.find(a.table);
}
void Game::updateDinner() {
    if (dinner.id.value) {
        auto& a = member(dinner.first);
        auto& b = member(dinner.second);
        if (!tablePartners(a, b)) {
            dinner = {};
            return;
        }
        if (now() < dinner.end) return;
        auto key = std::minmax(a.id, b.id);
        friends[key] = std::min(100, affinity(a.id, b.id) + 12);
        for (auto* r : {&a, &b}) {
            r->social = std::min(100., r->social + 45);
            r->happyUntil = now() + 120 * oneMinute;
            if (r->memories.size() >= 8) r->memories.pop_front();
            r->memories.push_back({dinner.id, r == &a ? b.id : a.id, now()});
        }
        events.push_back(
            {now(), a.id, Outcome::Friendship, "A good dinner together. Friendship +12", false, dinner.id});
        dinner = {};
    }
    for (int i = 0; i < count(); ++i)
        for (int j = i + 1; j < count(); ++j) {
            auto& a = member(i);
            auto& b = member(j);
            if (!tablePartners(a, b) || a.talked == a.served || b.talked == b.served) continue;
            a.talked = b.talked = a.served;
            dinner = {{nextAction++}, a.id, b.id, now() + dinnerLength};
            return;
        }
}
bool Game::atDinner(ResidentId id) const {
    return dinner.id.value && (dinner.first == id || dinner.second == id);
}
} // namespace toon
