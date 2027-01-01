#include "nearby.hpp"

#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"

#include "../places.hpp"
#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cr::accessibility::nearby {
namespace {

using Clock = std::chrono::steady_clock;

constexpr size_t kCueCount = static_cast<size_t>(Cue::Count);
constexpr auto kGap = std::chrono::milliseconds(300);
constexpr float kShortestWait = 900.0f;
constexpr float kLongestWait = 3000.0f;
constexpr float kLoudest = 0.6f;
constexpr float kQuietest = 0.15f;
constexpr float kForgetRatio = 1.4f;
constexpr u8 kObjectsRemoved = 8;
constexpr float kHerdReach = 8000.0f;
constexpr u32 kPushing = 0x4000000;

struct Reach {
    float sound;
    float name;
};

constexpr std::array<Reach, kCueCount> kReaches = {{
    {1500, 1000},
    {900, 500},
    {1500, 700},
    {1200, 700},
    {800, 500},
    {1500, 1000},
    {900, 500},
    {800, 400},
    {500, 0},
    {1000, 1000},
    {800, 400},
    {600, 300},
    {700, 700},
    {1200, 700},
}};

struct Nearest {
    places::Place place;
    float distance = INFINITY;
};

using Found = std::array<Nearest, kCueCount>;

Clock::time_point s_nextLook;
std::array<Clock::time_point, kCueCount> s_due;
std::unordered_map<u64, const char*> s_named;
std::array<u64, kCueCount> s_unsaid;
std::unordered_map<u64, places::Place> s_breakable;
bool s_hasCrawled = false;

float nameReach(const places::Place& place) {
    return place.isInReach ? INFINITY : kReaches[static_cast<size_t>(place.cue)].name;
}

float soundReach(size_t cue) {
    const bool isHerd = cue == static_cast<size_t>(Cue::Animal) && daAlink_c::checkCowGame();
    return isHerd ? kHerdReach : kReaches[cue].sound;
}

void offer(Found& found, const places::Place& place) {
    const size_t cue = static_cast<size_t>(place.cue);
    const float distance = place.position.abs(dComIfGp_getPlayer(0)->current.pos);
    if (distance > nameReach(place) * kForgetRatio) {
        s_named.erase(place.id);
    }
    if (place.cue == Cue::Crawl && s_hasCrawled) {
        s_named[place.id] = place.name;
    }
    if (distance < found[cue].distance && distance <= soundReach(cue) && !place.isMissing) {
        found[cue] = {place, distance};
    }
}

void sayName(const Nearest& nearest) {
    if (!Config::accessibility.narration.value) {
        return;
    }
    const size_t cue = static_cast<size_t>(nearest.place.cue);
    s_unsaid[cue] = voice::isSpeaking() ? nearest.place.id : 0;
    if (nearest.distance < nameReach(nearest.place) && !s_unsaid[cue] &&
        std::exchange(s_named[nearest.place.id], nearest.place.name) != nearest.place.name)
    {
        voice::say(places::describe(nearest.place), voice::Mode::Queue);
        if (nearest.place.broken) {
            s_breakable[nearest.place.id] = nearest.place;
        }
    }
}

void sayBroken(const std::vector<places::Place>& places) {
    std::erase_if(s_breakable, [&](const auto& named) {
        const places::Place& place = named.second;
        const auto now = std::ranges::find(places, place.id, &places::Place::id);
        if (now != places.end() && !now->isMissing) {
            return false;
        }
        const base_process_class* room = fpcM_SearchByID(place.room);
        if (room && !dComIfGp_roomControl_checkStatusFlag(fpcM_GetParam(room), kObjectsRemoved)) {
            voice::say(place.broken, voice::Mode::Queue);
        }
        return true;
    });
}

}  // namespace

void tick() {
    const daAlink_c* link = daAlink_getAlinkActorClass();
    s_hasCrawled |= link && link->checkModeFlg(daAlink_c::MODE_UNK_1000000);
    const Clock::time_point now = Clock::now();
    if (!Config::accessibility.nearby.value || now < s_nextLook || !places::hasControl()) {
        return;
    }
    s_nextLook = now + kGap;
    Found found;
    const std::vector<places::Place> places = places::find();
    sayBroken(places);
    for (const places::Place& place : places) {
        offer(found, place);
        if (place.isInReach && !place.isMissing) {
            sayName({place, place.position.abs(dComIfGp_getPlayer(0)->current.pos)});
        }
    }
    s_hasCrawled = false;
    if (dComIfGp_checkPlayerStatus0(0, kPushing)) {
        found[static_cast<size_t>(Cue::Obstacle)] = {};
    }
    size_t next = kCueCount;
    Clock::time_point longest = now;
    for (size_t cue = 0; cue < kCueCount; cue++) {
        const places::Place& place = found[cue].place;
        if (place.id && place.id == s_unsaid[cue]) {
            sayName(found[cue]);
        }
        if (place.id && s_due[cue] <= longest) {
            next = cue;
            longest = s_due[cue];
            if (next == static_cast<size_t>(Cue::Enemy)) {
                break;
            }
        }
    }
    if (next == kCueCount) {
        return;
    }
    const float far = found[next].distance / soundReach(next);
    const std::chrono::milliseconds wait(std::lround(std::lerp(kShortestWait, kLongestWait, far)));
    s_due[next] = now + wait;
    cues::play(static_cast<Cue>(next), std::lerp(kLoudest, kQuietest, far),
               places::turnTo(found[next].place));
    sayName(found[next]);
}

}  // namespace cr::accessibility::nearby
