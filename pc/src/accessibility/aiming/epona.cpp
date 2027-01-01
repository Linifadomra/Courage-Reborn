#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#include "SSystem/SComponent/c_math.h"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_horse.h"
#include "d/actor/d_a_tag_hjump.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"

#include "../cues.hpp"
#include "../places.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace cr::accessibility::aiming::epona {
namespace {

using Clock = std::chrono::steady_clock;

constexpr f32 kFenceRange = 2500.0f;
constexpr f32 kRefuseDist = 350.0f;
constexpr auto kCueInterval = std::chrono::milliseconds(300);

int s_lastCue = 0;
bool s_hasExplained = false;
Clock::time_point s_nextCueTimes[2];
fpc_ProcID s_fenceId = fpcM_ERROR_PROCESS_ID_e;

void playCue(Cue cue, s16 turn, int side = 0) {
    const int last = std::exchange(s_lastCue, static_cast<int>(cue) + side);
    Clock::time_point& next = s_nextCueTimes[cue == Cue::Ready];
    if ((last != s_lastCue && cue != Cue::Ready) || (cue != Cue::Gap && Clock::now() >= next)) {
        next = Clock::now() + kCueInterval;
        cues::play(cue, cues::kVolume, turn);
    }
}

void* findFence(void* actor, void* speed) {
    if (fopAcM_GetName(actor) != fpcNm_Tag_Hjump_e) {
        return nullptr;
    }
    const daTagHjump_c& tag = *static_cast<daTagHjump_c*>(actor);
    daHorse_c& horse = *dComIfGp_getHorseActor();
    const f32 normal = horse.getNormalMaxSpeedF();
    const f32 fastest = horse.getLashMaxSpeedF();
    const f32 needed = tag.field_0x5ad > 3 ? (normal + fastest) / 2 : fastest * 0.8f;
    const bool isDisabled = tag.mOffFlagID != 0xFFF &&
                            dComIfGs_isEventBit(dSv_event_flag_c::saveBitLabels[tag.mOffFlagID]);
    cXyz rider;
    fpoAcM_relativePos(&tag, &horse.current.pos, &rider);
    const s16 turn = horse.shape_angle.y - tag.shape_angle.y + (rider.z > 0 ? 0x8000 : 0);
    const f32 tilt = std::copysign(1.0f, rider.z) * std::tan(cM_s2rad(turn));
    const f32 distance = std::abs(rider.z);
    const bool isOpen = tag.mType == daTagHjump_c::TYPE_TRIGGER_e && tag.field_0x5ad == 4;
    const f32 nearest = tag.scale.z - tag.field_0x5b8;
    const f32 farthest = tag.scale.z + tag.field_0x5b8;
    const f32 step = horse.speedF * DELTA_TIME * cM_scos(turn);
    const f32 middle = rider.x - distance * tilt;
    const f32 first =
        std::min(distance, std::max(nearest, kRefuseDist * cM_scos(turn)) + step) * tilt;
    const f32 last = std::min(distance, farthest - step) * tilt;
    const f32 across = isOpen ? std::min(std::abs(middle + first), std::abs(middle + last)) :
                                std::abs(middle) + std::abs(first);
    const bool isAhead = distance < kFenceRange && distance >= nearest &&
                         std::abs(turn) < tag.field_0x5ae && across <= tag.scale.x &&
                         (!speed || *static_cast<f32*>(speed) > needed);
    return !isDisabled && isAhead ? actor : nullptr;
}

void updateFence(daHorse_c& horse, bool isStatusOn) {
    const fopAc_ac_c* jumped = fopAcM_SearchByID(std::exchange(s_fenceId, fpcM_ERROR_PROCESS_ID_e));
    if (jumped && isStatusOn && horse.checkLand() && !horse.field_0x1720) {
        cXyz rider;
        fpoAcM_relativePos(jumped, &horse.current.pos, &rider);
        const bool isOver = rider.z * cM_scos(horse.shape_angle.y - jumped->shape_angle.y) > 0;
        voice::say(isOver ? "Over the fence" : "Not over the fence", voice::Mode::Queue);
    }
    const bool isRunning = horse.m_procID == daHorse_c::PROC_MOVE_e;
    void* fast = isRunning ? fopAcIt_Judge(findFence, &horse.speedF) : nullptr;
    if (void* found = fast ? fast : fopAcIt_Judge(findFence, nullptr)) {
        const auto* tag = static_cast<daTagHjump_c*>(found);
        s_fenceId = fast ? fopAcM_GetID(tag) : s_fenceId;
        playCue(fast ? Cue::Ready : Cue::Gap, places::cameraAngleTo(tag->current.pos));
    } else {
        s_lastCue = 0;
    }
}

void updateWildEpona(daHorse_c& horse, bool isStatusOn) {
    if (!std::exchange(s_hasExplained, true) && isStatusOn) {
        voice::say("Push towards the sound, then press A when she rears", voice::Mode::Queue);
    }
    if (horse.speedF > 0) {
        const bool isRight = horse.checkRodeoLeft();
        const s16 side = isRight != Config::input.invert_x ? -0x4000 : 0x4000;
        playCue(Cue::Aim, side, side);
    } else if (horse.getRodeoPointCnt() && horse.checkTurnStand()) {
        playCue(Cue::Ready, 0);
    }
}

}  // namespace

void tick() {
    const AccessibilityConfig& settings = Config::accessibility;
    const daAlink_c* link = daAlink_getAlinkActorClass();
    if (!settings.aiming.value || !places::hasControl() || !link->checkHorseRide()) {
        return;
    }
    daHorse_c& horse = *dComIfGp_getHorseActor();
    if (link->mProcID == daAlink_c::PROC_HORSE_RUN) {
        updateWildEpona(horse, settings.status.value);
    } else if (!horse.checkJump()) {
        s_hasExplained = false;
        updateFence(horse, settings.status.value);
    }
}

}  // namespace cr::accessibility::aiming::epona
