#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include "SSystem/SComponent/c_lib.h"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"

#include "cues.hpp"
#include "places.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <chrono>

namespace cr::accessibility::goats {
namespace {

using Clock = std::chrono::steady_clock;

constexpr f32 kMaxSlowSpeed = 12.0f;
constexpr f32 kVolume = 0.5f;
constexpr int kMinBehindAngle = 0x5800;
constexpr auto kBarnCueInterval = std::chrono::milliseconds(2500);
constexpr auto kReadyCueInterval = std::chrono::milliseconds(500);

int s_announcedCount = 0;
Clock::time_point s_nextBarnCue;
Clock::time_point s_nextReadyCue;

int updateGoat(void* process, void* data) {
    fopAc_ac_c* goat = static_cast<fopAc_ac_c*>(process);
    fopAc_ac_c*& nearest = *static_cast<fopAc_ac_c**>(data);
    if (fopAcM_GetName(goat) != fpcNm_COW_e || goat->current.pos.x <= places::kBarnDoor.x) {
        return 1;
    }
    if (Config::accessibility.slow_goats.value) {
        goat->speedF = std::min(goat->speedF, kMaxSlowSpeed);
    }
    if (!nearest || fopAcM_searchPlayerDistance(goat) < fopAcM_searchPlayerDistance(nearest)) {
        nearest = goat;
    }
    return 1;
}

}  // namespace

void tick() {
    const AccessibilityConfig& settings = Config::accessibility;
    const bool isOn = settings.nearby.value || settings.status.value || settings.slow_goats.value;
    if (!isOn || !dComIfGp_getPlayer(0) || !daAlink_c::checkCowGame()) {
        return;
    }
    const int count = dMeter2Info_getNowCount();
    s_announcedCount = std::min(s_announcedCount, count);
    if (settings.status.value && count > s_announcedCount && !voice::isSpeaking()) {
        s_announcedCount = count;
        voice::say(fmt::format("{} of {} goats in", count, dMeter2Info_getMaxCount()),
                   voice::Mode::Queue);
    }
    fopAc_ac_c* goat = nullptr;
    fopAcIt_Executor(updateGoat, &goat);
    if (!goat || !settings.nearby.value || !places::hasControl()) {
        return;
    }
    const Clock::time_point now = Clock::now();
    if (now >= s_nextBarnCue) {
        s_nextBarnCue = now + kBarnCueInterval;
        cues::play(Cue::Door, kVolume, places::cameraAngleTo(places::kBarnDoor));
    }
    const s16 toBarn = cLib_targetAngleY(&goat->current.pos, &places::kBarnDoor);
    const s16 toRider = fopAcM_searchPlayerAngleY(goat);
    if (now >= s_nextReadyCue && cLib_distanceAngleS(toBarn, toRider) > kMinBehindAngle) {
        s_nextReadyCue = now + kReadyCueInterval;
        cues::play(Cue::Ready, kVolume, places::cameraAngleTo(goat->current.pos));
    }
}

}  // namespace cr::accessibility::goats
