#include "rules.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cmath>

namespace toon {
using namespace detail;

namespace {
const char* const undirected = "This resident isn't taking orders right now.";
}

std::string Resident::actionName() const {
    if (working()) return "At work";
    if (exploring()) return "Exploring";
    if (moving()) return "Walking";
    if (socializing()) return joking ? "Telling a joke" : "Chatting";
    if (busy() && isFurniture(pending)) return interaction(pending, intent).activity;
    return "At home";
}

void Resident::interrupt() {
    if (moving() || busy()) autonomyDelay = 15;
    served = {};
    table = {};
    object = {};
    action = {};
    intent = Offer::Standard;
    automatic = false;
    route.clear();
    segmentLeft = 0;
    pending = Tool::Count;
    target = {-1, -1};
    useLeft = 0;
    partner = {};
    joking = false;
}

bool Game::reserved(const Resident& actor, ObjectId id) const {
    for (int i = 0; i < count(); ++i)
        if (member(i).id != actor.id && member(i).object == id) return true;
    return false;
}

std::string Game::queueLabel(const Resident& actor, int i) const {
    if (i < 0 || i >= actor.queued()) return {};
    const auto& cmd = actor.queue[i];
    if (cmd.partner)
        return std::string(cmd.joke ? "Joke with " : "Chat with ") + member(cmd.partner).person.name;
    if (cmd.intent != Offer::Standard) {
        auto* item = house.find(cmd.object);
        return item ? interaction(item->type, cmd.intent).title : "Unavailable";
    }
    const auto* object = house.find(cmd.object);
    return object ? label(object->type) : "Walk here";
}

// The resident, if the player may direct them. Guests and travelers make their own way.
Resident* Game::directed(ResidentId id) {
    const int i = indexOf(id);
    return i < 0 || id == guest || id == departing ? nullptr : &member(i);
}

Result Game::cancelQueued(ResidentId source, int i) {
    auto* actor = directed(source);
    if (!actor) return {false, undirected};
    if (i < 0 || i >= actor->queued()) return {false, "That order has already started."};
    actor->queue.erase(actor->queue.begin() + i);
    return {true, "Removed from queue."};
}

Result Game::cancelCurrent(ResidentId source) {
    auto* actor = directed(source);
    if (!actor) return {false, undirected};
    if (actor->working()) {
        actor->action = {};
        actor->workLeft = 0;
        return {true, "Left work early. No pay for this shift."};
    }
    if (!actor->moving() && !actor->busy()) return {false, "Nothing to cancel."};
    actor->interrupt();
    updateDinner();
    return {true, "Action cancelled."};
}

// Starts an order, or queues it behind the ones the player already gave.
Result Game::schedule(Resident& actor, Command cmd) {
    if (!size()) return {false, "Choose a lot first."};
    const Object* item = nullptr;
    if (cmd.partner) {
        if (cmd.partner == departing || cmd.partner == actor.id || indexOf(cmd.partner) < 0)
            return {false, "They are busy or out of reach."};
    } else {
        item = house.objectAt(cmd.at);
        if (!item && !inside(cmd.at, size())) return {false, "Choose a spot on your lot."};
        if (item)
            cmd.object = item->id;
        else
            cmd.ground = true;
        const auto& use = interaction(item ? item->type : Tool::Count, cmd.intent);
        if (cmd.intent != Offer::Standard && !use.minutes) return {false, use.needs};
    }
    if (actor.willQueue()) {
        if (actor.queued() >= 6) return {false, "Action queue is full."};
        actor.queue.push_back(cmd);
        return {true, "Queued " + queueLabel(actor, actor.queued() - 1) + "."};
    }
    if (navigate(actor, cmd)) return {true, actor.message};
    if (item && reserved(actor, item->id)) return {false, "Already in use."};
    if (item && !canServe(actor, *item, cmd.intent)) return {false, interaction(item->type, cmd.intent).needs};
    return {false, "No reachable approach."};
}

Result Game::enqueue(ResidentId source, Cell c, Offer intent) {
    auto* actor = directed(source);
    return actor ? schedule(*actor, {c, {}, false, intent}) : Result{false, undirected};
}

Result Game::enqueueSocial(ResidentId source, int i, bool joke) {
    auto* actor = directed(source);
    if (!actor) return {false, undirected};
    if (i < 0 || i >= count()) return {false, "Choose someone on this lot."};
    return schedule(*actor, {{}, member(i).id, joke});
}

Result Game::socialize(ResidentId source, int i, bool joke) {
    auto* actor = directed(source);
    if (!actor) return {false, undirected};
    if (actor->working() || !size() || i < 0 || i >= count() || member(i).id == actor->id ||
        !navigate(*actor, {{}, member(i).id, joke}))
        return {false, "They are busy or out of reach."};
    actor->queue.clear();
    return {true, actor->message};
}

Result Game::interact(ResidentId source, Cell c) {
    auto* actor = directed(source);
    if (!actor) return {false, undirected};
    if (actor->working()) return {false, "Your resident is at work."};
    if (!inside(c, size()) && !house.objectAt(c)) return {false, "Choose a spot on your lot."};
    if (!navigate(*actor, {c})) return {false, "No path. Check the doorway and furniture."};
    actor->queue.clear();
    return {true, actor->message};
}

// Both player orders and autonomous choices use the same routes and reservations.
// A failed search must leave the current action (and the other resident) intact.
bool Game::navigate(Resident& actor, Command cmd, bool fromAI) {
    const auto* item =
        cmd.object ? house.find(cmd.object) : (!cmd.partner && !cmd.ground ? house.objectAt(cmd.at) : nullptr);
    if (cmd.object && !item) return false;
    if (item) {
        if (!canServe(actor, *item, cmd.intent) || reserved(actor, item->id)) return false;
        cmd.at = centerOf(*item);
    }
    if (cmd.ground && house.objectAt(cmd.at)) return false;
    if (cmd.partner) {
        if (cmd.partner == departing) return false;
        const auto& other = member(cmd.partner);
        if (other.working() || other.busy() || (other.moving() && (fromAI || !other.exploring()))) return false;
        for (int i = 0; i < count(); ++i)
            if (member(i).id != actor.id && member(i).partner == cmd.partner) return false;
        cmd.at = {other.x, other.z};
    }
    ++stats.searches;
    if (!findRoute(actor, cmd.at, item, indexOf(cmd.partner))) return false;
    releasePartner(actor.id);
    actor.action = {nextAction++};
    actor.object = item ? item->id : ObjectId{};
    actor.intent = cmd.intent;
    actor.automatic = fromAI;
    actor.partner = cmd.partner;
    actor.joking = cmd.joke;
    if (actor.partner) {
        auto& other = member(actor.partner);
        if (other.moving()) other.interrupt();
        actor.message = "Joining " + other.person.name + ".";
    } else if (item) {
        actor.pending = item->type;
        actor.target = item->at;
        actor.message = std::string("Going to ") + label(actor.pending) + ".";
    } else {
        actor.message = "Walking...";
    }
    if (!actor.moving()) arrive(actor);
    updateDinner();
    return true;
}

void Game::releasePartner(ResidentId id) {
    for (int i = 0; i < count(); ++i)
        if (member(i).partner == id) member(i).interrupt();
}

void Game::arrive(Resident& actor) {
    if (actor.partner) {
        auto& other = member(actor.partner);
        if (other.working() || other.busy() || other.moving() || !canTalk(house, actor, other)) {
            actor.interrupt();
            actor.message = "Conversation interrupted.";
            return;
        }
        actor.yaw = float(std::atan2(other.x - actor.x, other.z - actor.z));
        other.yaw = float(std::atan2(actor.x - other.x, actor.z - other.z));
        actor.useLeft = actor.joking ? 8 : 15;
        actor.message = actor.actionName() + " with " + other.person.name + ".";
        return;
    }
    const auto* item = house.find(actor.object);
    if (!item) {
        actor.action = {};
        actor.message = "Arrived.";
        // Three seconds at normal speed, varied by +/-40% as in AniBehavior.
        actor.autonomyDelay = actor.automatic ? 9 * (.6f + .8f * actor.randomUnit()) : 15;
        actor.automatic = false;
        return;
    }
    const Cell span = footprint(actor.pending, item->rotation);
    actor.yaw = static_cast<float>(
        std::atan2(actor.target.x + span.x * 0.5 - actor.x, actor.target.z + span.z * 0.5 - actor.z));
    const auto& use = interaction(actor.pending, actor.intent);
    if (!beginMealAction(actor, *item)) {
        actor.interrupt();
        actor.message = "Meal unavailable.";
        return;
    }
    actor.useLeft = use.minutes;
    actor.message = std::string(use.activity) + "...";
}

void Game::finishUse(Resident& actor) {
    const auto& use = interaction(actor.pending, actor.intent);
    if (actor.intent == Offer::Cook || actor.intent == Offer::Special || actor.intent == Offer::Dine)
        completeMealAction(actor);
    else if (use.minutes) {
        const float bonus = actor.person.trait == use.trait ? use.traitGain : 0.f;
        if (use.first.need)
            actor.*use.first.need = std::min(100., actor.*use.first.need + use.first.amount + bonus);
        if (use.second.need)
            actor.*use.second.need = std::min(100., actor.*use.second.need + use.second.amount);
        if (actor.pending == Tool::Dresser) actor.person.outfitStyle = (actor.person.outfitStyle + 1) % 3;
        actor.message = use.result;
    } else {
        if (actor.partner) {
            auto& other = member(actor.partner);
            int gain = (actor.joking ? 9 : 12) + (actor.person.trait == 1 ? 4 : 0);
            friends[std::minmax(actor.id, actor.partner)] =
                std::min(100, affinity(actor.id, actor.partner) + gain);
            for (auto* r : {&actor, &other}) {
                r->social = std::min(100., r->social + 45);
                if (actor.joking) r->fun = std::min(100., r->fun + 30);
            }
            actor.message = "Friendship with " + other.person.name + " is now " +
                            std::to_string(affinity(actor.id, actor.partner)) + ".";
            actor.partner = {};
            actor.joking = false;
        } else
            actor.message = "Arrived.";
    }
    actor.intent = Offer::Standard;
    actor.object = {};
    actor.action = {};
    actor.pending = Tool::Count;
    actor.target = {-1, -1};
    actor.automatic = false;
    actor.autonomyDelay = 20;
}

Result Game::hire(ResidentId source, int index) {
    auto* actor = directed(source);
    if (!actor) return {false, undirected};
    if (actor->working()) return {false, "Finish the shift before switching jobs."};
    if (!size() || index < 0 || index >= static_cast<int>(careers.size()) || actor->career == index)
        return {false, "Choose another career."};
    actor->dailyShift = false;
    actor->career = index;
    actor->shifts = actor->level = 0;
    return {true, std::string("Hired as a ") + careers[index].name + "!"};
}

Result Game::work(ResidentId source) {
    auto* actor = directed(source);
    if (!actor) return {false, undirected};
    if (actor->career < 0) return {false, "Choose a career first."};
    if (actor->working()) return {false, "Already at work."};
    if (actor->lastShift == day) return {false, "Next shift available tomorrow."};
    const int hours = careers[actor->career].hours;
    if (funds > balanceLimit(*this) - actor->hourlyPay() * hours)
        return {false, "Spend some household funds before the next shift."};
    actor->interrupt();
    actor->queue.clear();
    releasePartner(actor->id);
    actor->action = {nextAction++};
    updateDinner();
    actor->lastShift = day;
    actor->workLeft = hours * 60;
    return {true, "At work. Speed up time to finish sooner."};
}

int Resident::hourlyPay() const {
    return career < 0 ? 0 : careers[career].hourly[level];
}

void Game::finishShift(Resident& actor) {
    actor.action = {};
    const int pay = actor.hourlyPay() * careers[actor.career].hours;
    funds += pay;
    actor.earned += pay;
    ++actor.shifts;
    actor.message = "Shift complete! +$" + std::to_string(pay);
    if (actor.level < 2 && actor.shifts % 3 == 0) {
        ++actor.level;
        actor.message += " Promoted to $" + std::to_string(actor.hourlyPay()) + "/hr.";
    }
    actor.autonomyDelay = 15;
}
} // namespace toon
