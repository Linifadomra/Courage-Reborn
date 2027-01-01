#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "f_pc/f_pc_manager.h"

#include "cues.hpp"
#include "places.hpp"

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
constexpr auto kCheckInterval = std::chrono::milliseconds(300);
constexpr f32 kMinWaitMS = 900.0f;
constexpr f32 kMaxWaitMS = 3000.0f;
constexpr f32 kMaxVolume = 0.6f;
constexpr f32 kMinVolume = 0.15f;
constexpr f32 kForgetNameRatio = 1.4f;
constexpr u8 kObjectsRemoved = 8;
constexpr f32 kHerdRange = 8000.0f;
constexpr u32 kPushingStatus = 0x4000000;

struct CueRange {
    f32 sound;
    f32 name;
};

constexpr std::array<CueRange, kCueCount> kCueRanges = {{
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
    f32 distance = INFINITY;
};

using NearestPlaces = std::array<Nearest, kCueCount>;

Clock::time_point s_nextCheck;
std::array<Clock::time_point, kCueCount> s_nextCueTimes;
std::unordered_map<u64, const char*> s_spokenNames;
std::array<u64, kCueCount> s_pendingNames;
std::unordered_map<u64, places::Place> s_breakablePlaces;
bool s_hasCrawled = false;

f32 nameRange(const places::Place& place) {
    return place.isInBoomerangRange ? INFINITY : kCueRanges[static_cast<size_t>(place.cue)].name;
}

f32 soundRange(size_t cue) {
    const bool isHerd = cue == static_cast<size_t>(Cue::Animal) && daAlink_c::checkCowGame();
    return isHerd ? kHerdRange : kCueRanges[cue].sound;
}

void updateNearest(NearestPlaces& found, const places::Place& place) {
    const size_t cue = static_cast<size_t>(place.cue);
    const f32 distance = place.position.abs(dComIfGp_getPlayer(0)->current.pos);
    if (distance > nameRange(place) * kForgetNameRatio) {
        s_spokenNames.erase(place.id);
    }
    if (place.cue == Cue::Crawl && s_hasCrawled) {
        s_spokenNames[place.id] = place.name;
    }
    if (distance < found[cue].distance && distance <= soundRange(cue) && !place.isInactive) {
        found[cue] = {place, distance};
    }
}

void sayName(const Nearest& nearest) {
    if (!Config::accessibility.narration.value) {
        return;
    }
    const size_t cue = static_cast<size_t>(nearest.place.cue);
    s_pendingNames[cue] = voice::isSpeaking() ? nearest.place.id : 0;
    if (nearest.distance < nameRange(nearest.place) && !s_pendingNames[cue] &&
        std::exchange(s_spokenNames[nearest.place.id], nearest.place.name) != nearest.place.name)
    {
        voice::say(places::describePlace(nearest.place), voice::Mode::Queue);
        if (nearest.place.brokenText) {
            s_breakablePlaces[nearest.place.id] = nearest.place;
        }
    }
}

void sayBrokenPlaces(const std::vector<places::Place>& places) {
    std::erase_if(s_breakablePlaces, [&](const auto& named) {
        const places::Place& place = named.second;
        const auto now = std::ranges::find(places, place.id, &places::Place::id);
        if (now != places.end() && !now->isInactive) {
            return false;
        }
        const base_process_class* room = fpcM_SearchByID(place.room);
        if (room && !dComIfGp_roomControl_checkStatusFlag(fpcM_GetParam(room), kObjectsRemoved)) {
            voice::say(place.brokenText, voice::Mode::Queue);
        }
        return true;
    });
}

}  // namespace

void tick() {
    const daAlink_c* link = daAlink_getAlinkActorClass();
    s_hasCrawled |= link && link->checkModeFlg(daAlink_c::MODE_UNK_1000000);
    const Clock::time_point now = Clock::now();
    if (!Config::accessibility.nearby.value || now < s_nextCheck || !places::hasControl()) {
        return;
    }
    s_nextCheck = now + kCheckInterval;
    NearestPlaces found;
    const std::vector<places::Place> places = places::findPlaces();
    sayBrokenPlaces(places);
    for (const places::Place& place : places) {
        updateNearest(found, place);
        if (place.isInBoomerangRange && !place.isInactive) {
            sayName({place, place.position.abs(dComIfGp_getPlayer(0)->current.pos)});
        }
    }
    s_hasCrawled = false;
    if (dComIfGp_checkPlayerStatus0(0, kPushingStatus)) {
        found[static_cast<size_t>(Cue::Obstacle)] = {};
    }
    size_t next = kCueCount;
    Clock::time_point longest = now;
    for (size_t cue = 0; cue < kCueCount; cue++) {
        const places::Place& place = found[cue].place;
        if (place.id && place.id == s_pendingNames[cue]) {
            sayName(found[cue]);
        }
        if (place.id && s_nextCueTimes[cue] <= longest) {
            next = cue;
            longest = s_nextCueTimes[cue];
            if (next == static_cast<size_t>(Cue::Enemy)) {
                break;
            }
        }
    }
    if (next == kCueCount) {
        return;
    }
    const f32 distanceRatio = found[next].distance / soundRange(next);
    const std::chrono::milliseconds wait(
        std::lround(std::lerp(kMinWaitMS, kMaxWaitMS, distanceRatio)));
    s_nextCueTimes[next] = now + wait;
    cues::play(static_cast<Cue>(next), std::lerp(kMaxVolume, kMinVolume, distanceRatio),
               places::cameraAngleTo(found[next].place.position));
    sayName(found[next]);
}

}  // namespace cr::accessibility::nearby
