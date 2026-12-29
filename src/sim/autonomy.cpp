#include "rules.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cmath>

namespace toon {
namespace detail {
// Separate random streams keep a housemate's choices independent of selection.
std::minstd_rand residentRandom(int world, int lot, int index) {
    std::minstd_rand stream(1 + index + 4 * (lot + 3 * world));
    stream.discard(3);
    return stream;
}
} // namespace detail
using namespace detail;

namespace {
Cell neighbor(Cell c, int side) {
    constexpr Cell offsets[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    return {c.x + offsets[side].x, c.z + offsets[side].z};
}

// Stories Engine's need curve. Distress steepens the squared deficit below 35.
float urgency(float value, float seek = 70.f) {
    if (value >= seek) return 0;
    const float deficit = 1.f - value / 100.f;
    return deficit * deficit * (1.f + 3.f * std::max(0.f, 35.f - value) / 35.f);
}

// How much a use would help right now. Fun and company have their own thresholds.
float benefit(const Resident& r, const Interaction& use, float fun, float social) {
    auto weight = [&](double Resident::* need) {
        if (!need) return 0.f;
        if (need == &Resident::fun) return fun;
        if (need == &Resident::social) return social;
        return urgency(float(r.*need));
    };
    const float bonus = r.person.trait == use.trait ? use.traitGain + use.traitAppeal : 0.f;
    return weight(use.first.need) * (use.first.amount + bonus) + weight(use.second.need) * use.second.amount;
}
} // namespace

float Resident::randomUnit() {
    return float(random()) / float(random.max());
}

void Resident::setAutonomy(Autonomy next) {
    if (mode == next) return;
    mode = next;
    if (automatic && (mode == Autonomy::Off || pending == Tool::Count)) interrupt();
    autonomyDelay = 0;
}

bool Game::chooseActivity(Resident& actor) {
    actor.decision = "Idle";
    actor.alternative.clear();
    actor.rejected.clear();
    // Comfortable residents occasionally look for company or a hobby between walks.
    const bool leisure = actor.mode == Autonomy::Intelligent && actor.randomUnit() < .35f;
    const float play = urgency(actor.fun, leisure ? 80.f : 70.f);
    const float company = urgency(actor.social, leisure ? 80.f : 70.f);
    if (!actor.cookingGoal && !play && !company &&
        std::min({actor.hunger, actor.energy, actor.hygiene, actor.bladder}) >= 70)
        return false;

    struct Choice {
        Command command;
        float score;
    };
    std::vector<Choice> choices;
    const Cell here{actor.x, actor.z};
    for (const auto& item : house.objects) {
        const Cell center = centerOf(item);
        const float distance = separation(here, center);
        if (reserved(actor, item.id)) {
            actor.rejected = std::string(label(item.type)) + " in use";
            continue;
        }
        auto consider = [&](Offer offer, float gain) {
            choices.push_back({{center, {}, false, offer, item.id}, gain / (1 + distance)});
        };
        const auto* extra = extraUse(actor, item.type);
        if (extra && extra->offer != Offer::Nap) {
            const bool dinner = extra->offer == Offer::Dine;
            const float gain =
                dinner ? urgency(actor.hunger) * 160 : (actor.cookingGoal && actor.hunger >= 35 ? 30.f : 0.f);
            if (gain > 0 && canServe(actor, item, extra->offer)) consider(extra->offer, gain);
        }
        const float gain = benefit(actor, interaction(item.type), play, company);
        if (gain <= 0) continue;
        consider(Offer::Standard, gain);
        if (extra && extra->offer == Offer::Nap && actor.energy > 45) consider(Offer::Nap, gain * 1.2f);
    }
    if (actor.mode == Autonomy::Intelligent && (company || play)) {
        for (int i = 0; i < count(); ++i) {
            const auto& other = member(i);
            if (member(i).id == actor.id || other.mode != Autonomy::Intelligent || other.working() ||
                other.moving() || other.busy() || other.queued() ||
                std::min({other.hunger, other.energy, other.hygiene, other.bladder}) < 35)
                continue;
            const bool joke = play > company || (play && actor.randomUnit() < .5f);
            const float gain = company * 45 + (joke ? play * 30 : 0);
            const float affinity =
                (actor.hunger < 35 ? 0.f : 1.f) *
                ((actor.person.trait == 1 ? 1.5f : 1.f) + this->affinity(actor.id, member(i).id) * .0025f +
                 (!actor.memories.empty() && actor.memories.back().friendId == other.id &&
                          now() - actor.memories.back().when < oneDay
                      ? .65f
                      : 0.f));
            if (!affinity) continue;
            choices.push_back(
                {{{}, member(i).id, joke}, gain * affinity / (1 + separation(here, {other.x, other.z}))});
        }
    }
    // Try the strongest offers first. Bound path searches even on a lot full of
    // unreachable furniture and keep equal scores in placement/household order.
    stats.candidates += choices.size();
    std::stable_sort(choices.begin(), choices.end(),
                     [](const auto& a, const auto& b) { return a.score > b.score; });
    auto explain = [&](const Choice& choice) {
        const auto& c = choice.command;
        auto* item = house.find(c.object);
        auto title = item ? std::string(interaction(item->type, c.intent).title)
                          : "Chat with " + member(c.partner).person.name;
        Cell dest = item ? centerOf(*item) : Cell{member(c.partner).x, member(c.partner).z};
        return title + "   score " + std::to_string(int(choice.score * 10) / 10.).substr(0, 4) + "   " +
               std::to_string(int(separation(here, dest))) + "m";
    };
    for (size_t i = 0; i < choices.size() && i < 8; ++i) {
        if (navigate(actor, choices[i].command, true)) {
            actor.decision = explain(choices[i]);
            if (i + 1 < choices.size()) actor.alternative = explain(choices[i + 1]);
            return true;
        }
        actor.rejected = explain(choices[i]) + " blocked";
        ++stats.retries;
    }
    return false;
}

bool Game::wander(Resident& actor) {
    // The lot bounds the resident's home range. Favor rooms, then try the yard
    // and nearby tiles so an inaccessible house doesn't strand anyone outside.
    const auto sample = [&](int count) {
        return std::uniform_int_distribution<int>(0, count - 1)(actor.random);
    };
    const bool indoors = actor.randomUnit() < (actor.person.trait == 2 ? .55f : .8f);
    for (int attempt = 0; attempt < 8; ++attempt) {
        Cell tile;
        if (indoors && attempt < 4 && !house.floors.empty()) {
            tile = house.floors[sample(int(house.floors.size()))];
        } else if (indoors && attempt < 4 && !house.regions.empty()) {
            const auto& r = house.regions[sample(int(house.regions.size()))];
            if (r.type != Tool::Room && r.type != Tool::Floor) continue;
            tile = {std::floor(r.at.x + actor.randomUnit() * r.width),
                    std::floor(r.at.z + actor.randomUnit() * r.depth)};
        } else if (attempt < 6) {
            tile = {sample(size()), sample(size())};
        } else {
            tile = neighbor(actor.cell(), sample(4));
        }
        const Cell center{tile.x + .5f, tile.z + .5f};
        if (!inside(tile, size()) || separation({actor.x, actor.z}, center) < (attempt < 6 ? 1.75f : .5f))
            continue;
        if (!house.objectAt(center) && navigate(actor, {center}, true)) return true;
    }
    return false;
}
} // namespace toon
