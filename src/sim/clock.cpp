#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace toon {
namespace detail {
bool canTalk(const House&, const Resident&, const Resident&);
}

namespace {
constexpr SimTime unit = 1000000; // one million subdivisions per game minute
constexpr SimTime dayLength = unit * 1440;
constexpr SimTime limit = dayLength * 10000000 - 1;
SimTime duration(double minutes) {
    return std::llround(minutes * unit);
}
double minutes(SimTime t) {
    return double(t) / unit;
}

void decay(Resident& r, double dt) {
    auto apply = [dt](double& need, double rate) { need = std::max(0., need - dt * rate / 60); };
    apply(r.hunger, 6);
    apply(r.energy, (r.person.trait == 2 ? 4 : 5) + (r.working() ? 1.5 : 0.));
    apply(r.hygiene, 4);
    apply(r.fun, r.working() ? 5 : 3);
    apply(r.bladder, 7);
    apply(r.social, 3);
}
} // namespace
SimTime Game::now() const {
    return (day - 1) * dayLength + duration(minute);
}
void Game::tick(double seconds) {
    events.clear();
    if (!size() || speed < 1 || speed > 3 || !std::isfinite(seconds) || seconds <= 0) return;
    advanceTo(requestTime(seconds));
}
SimTime Game::requestTime(double seconds) {
    constexpr int rates[]{0, 3, 12, 60};
    double wanted = std::min(seconds * rates[speed] * unit, double(limit - now())) + fraction;
    const auto elapsed = std::llround(wanted);
    fraction = wanted - elapsed;
    const auto end = std::min(limit, now() + backlog + elapsed);
    auto target = std::min(now() + dayLength, end);
    backlog = end - target;
    return target;
}

bool Game::listening(const Resident& r) const {
    for (int i = 0; i < count(); ++i)
        if (member(i).partner == r.id) return true;
    return false;
}
void Game::dispatch() {
    if (background) return;
    // All player queues get a chance before any autonomous decision.
    for (int i = 0; i < count(); ++i) {
        auto& r = member(i);
        if (r.busy() && r.partner) {
            const auto& other = member(r.partner);
            if (other.working() || other.busy() || other.moving() || !detail::canTalk(house, r, other)) {
                r.interrupt();
                r.message = "Conversation interrupted.";
                events.push_back({now(), r.id, Outcome::Interrupted, r.message});
            }
        }
        while (!r.working() && !r.moving() && !r.busy() && !r.queue.empty() && !listening(r)) {
            auto next = r.queue.front();
            r.queue.pop_front();
            if (!navigate(r, next)) r.message = "Skipped an unavailable action.";
        }
    }
    for (int i = 0; i < count(); ++i) {
        auto& r = member(i);
        if (r.id == departing || r.working() || r.moving() || r.busy() || r.mode == Autonomy::Off ||
            r.autonomyDelay > 0 || listening(r))
            continue;
        if (!chooseActivity(r) && (r.mode != Autonomy::Intelligent || !wander(r))) r.autonomyDelay = 20;
    }
}

void Game::advanceTo(SimTime target) {
    events.clear();
    if (!size() || target > limit) return;
    SimTime time = now();
    while (time < target) {
        dispatch();
        updateDinner();
        auto step = std::min(target - time, dayLength - time % dayLength);
        constexpr SimTime startShift = 540 * unit;
        if (time % dayLength < startShift) step = std::min(step, startShift - time % dayLength);
        if (background) {
            auto today = time % dayLength;
            for (int hour : {7, 12, 18, 22})
                if (hour * 60 * unit > today) step = std::min(step, hour * 60 * unit - today);
        }
        if (dinner.id.value) step = std::min(step, dinner.end - time);
        for (int i = 0; i < count(); ++i) {
            auto& r = member(i);
            if (r.moving() && !r.segmentLeft) {
                const double dx = r.route.front().x + .5 - r.x, dz = r.route.front().z + .5 - r.z;
                const auto length = std::hypot(dx, dz);
                if (length > 0) r.yaw = float(std::atan2(dx, dz));
                r.segmentLeft = std::max<SimTime>(1, duration(length));
            }
            auto left = r.working()  ? duration(r.workLeft)
                        : r.busy()   ? duration(r.useLeft)
                        : r.moving() ? r.segmentLeft
                                     : duration(r.autonomyDelay);
            if (left > 0) step = std::min(step, left);
        }
        // No shared effect may run until everyone has reached this instant.
        enum Due { None, Pay, Use, Arrival };
        std::array<Due, 5> due{};
        auto decrement = [step](double& timer) {
            timer = minutes(std::max<SimTime>(0, duration(timer) - step));
            return timer == 0;
        };
        for (int i = 0; i < count(); ++i) {
            auto& r = member(i);
            decay(r, minutes(step));
            if (r.working()) {
                if (decrement(r.workLeft)) due[i] = Pay;
            } else if (r.busy()) {
                if (decrement(r.useLeft)) due[i] = Use;
            } else if (r.moving()) {
                const double x = r.route.front().x + .5, z = r.route.front().z + .5;
                r.x += (x - r.x) * step / r.segmentLeft;
                r.z += (z - r.z) * step / r.segmentLeft;
                r.segmentLeft -= step;
                if (!r.segmentLeft) {
                    r.x = x;
                    r.z = z;
                    r.route.pop_front();
                    if (!r.moving()) due[i] = Arrival;
                }
            } else
                decrement(r.autonomyDelay);
        }
        time += step;
        day = int(time / dayLength) + 1;
        minute = minutes(time % dayLength);
        if (background)
            for (int i = 0; i < count(); ++i) {
                auto& r = member(i);
                if (r.mode == Autonomy::Off || r.busy() || r.working() || r.moving() || due[i] != None)
                    continue;
                if (minute == 420 || minute == 720 || minute == 1080) r.hunger = 95;
                if (minute == 420) {
                    r.hygiene = 90;
                    r.bladder = 95;
                }
                if (minute == 1320) r.energy = 100;
            }
        updateDinner();
        for (int i = 0; i < count(); ++i) {
            auto& r = member(i);
            const bool automatic = r.automatic;
            const bool shared = bool(r.partner);
            const auto action = r.action;
            if (due[i] == Pay) {
                finishShift(r);
                events.push_back({time, r.id, Outcome::Paid, r.message, false, action});
            } else if (due[i] == Use) {
                finishUse(r);
                events.push_back({time, r.id, shared ? Outcome::Friendship : Outcome::Completed, r.message,
                                  automatic, action});
            }
        }
        for (int i = 0; i < count(); ++i)
            if (due[i] == Arrival) {
                auto& r = member(i);
                const bool automatic = r.automatic;
                auto action = r.action;
                arrive(r);
                if (!r.busy()) events.push_back({time, r.id, Outcome::Arrived, r.message, automatic, action});
            }
        if (time % dayLength == startShift) {
            for (int i = 0; i < count(); ++i) {
                auto& r = member(i);
                if (r.dailyShift && !r.working() && r.lastShift != day && r.id != guest && r.id != departing)
                    work(r.id);
            }
        }
        updateDinner();
    }
}
} // namespace toon
