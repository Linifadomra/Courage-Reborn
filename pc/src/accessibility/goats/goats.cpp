#include "goats.hpp"

#include "SSystem/SComponent/c_lib.h"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"

#include "../places.hpp"
#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <chrono>

namespace cr::accessibility::goats {
namespace {

using Clock = std::chrono::steady_clock;

constexpr f32 kSlowSpeed = 12.0f;
constexpr f32 kVolume = 0.5f;
constexpr int kBehind = 0x5800;
constexpr auto kBarnWait = std::chrono::milliseconds(2500);
constexpr auto kReadyWait = std::chrono::milliseconds(500);

int s_count = 0;
Clock::time_point s_nextBarn, s_nextReady;

int visit(void* process, void* data) {
    fopAc_ac_c* goat = static_cast<fopAc_ac_c*>(process);
    fopAc_ac_c*& nearest = *static_cast<fopAc_ac_c**>(data);
    if (fopAcM_GetName(goat) != fpcNm_COW_e || goat->current.pos.x <= places::kBarnDoor.x) {
        return 1;
    }
    if (Config::accessibility.slow_goats.value) {
        goat->speedF = std::min(goat->speedF, kSlowSpeed);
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
    s_count = std::min(s_count, count);
    if (settings.status.value && count > s_count && !voice::isSpeaking()) {
        s_count = count;
        voice::say(fmt::format("{} of {} goats in", count, dMeter2Info_getMaxCount()),
                   voice::Mode::Queue);
    }
    fopAc_ac_c* goat = nullptr;
    fopAcIt_Executor(visit, &goat);
    if (!goat || !settings.nearby.value || !places::hasControl()) {
        return;
    }
    const Clock::time_point now = Clock::now();
    if (now >= s_nextBarn) {
        s_nextBarn = now + kBarnWait;
        cues::play(Cue::Door, kVolume, places::turnTo({.position = places::kBarnDoor}));
    }
    const s16 toBarn = cLib_targetAngleY(&goat->current.pos, &places::kBarnDoor);
    const s16 toRider = fopAcM_searchPlayerAngleY(goat);
    if (now >= s_nextReady && cLib_distanceAngleS(toBarn, toRider) > kBehind) {
        s_nextReady = now + kReadyWait;
        cues::play(Cue::Ready, kVolume, places::turnTo({.position = goat->current.pos}));
    }
}

}  // namespace cr::accessibility::goats
