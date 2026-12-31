#include "timing.hpp"

#include "m_Do/m_Do_ext.h"

#include "d/actor/d_a_mg_rod.h"
#include "d/actor/d_a_npc_ks.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"

#include "../cues.hpp"
#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#include <chrono>
#include <utility>

namespace cr::accessibility::aiming::timing {
namespace {

using Clock = std::chrono::steady_clock;

constexpr f32 kVolume = 0.6f;
constexpr f32 kFrogTime = 15.0f;
constexpr auto kPullWait = std::chrono::milliseconds(100);

s16 s_action = 0;
bool s_isTold = false;
bool s_isHeld = false;
f32 s_swing = 0.0f;
Clock::time_point s_nextPull;

bool canPull(const dmg_rod_class& rod) {
    if (rod.kind == MG_ROD_KIND_UKI) {
        return rod.action == ACTION_UKI_STANDBY && rod.field_0x10a5 > 0 && rod.timers[2] == 0;
    }
    if (rod.action != ACTION_LURE_HIT) {
        return false;
    }
    fopAc_ac_c* fish = fopAcM_SearchByID(rod.mg_fish_id);
    const f32 left = fish ? reinterpret_cast<mg_fish_class*>(fish)->mRemainingHookTime : 0;
    return left > 0 && (rod.lure_type != MG_LURE_FR || left < kFrogTime);
}

void hearRod(const dmg_rod_class& rod, bool isStatusOn) {
    const s16 before = std::exchange(s_action, rod.action);
    if (isStatusOn && before == ACTION_UKI_HIT && rod.action < ACTION_UKI_HIT) {
        voice::say("It got away", voice::Mode::Queue);
    } else if (isStatusOn && !s_isTold && rod.action != ACTION_UKI_READY) {
        s_isTold = true;
        voice::say(rod.kind == MG_ROD_KIND_UKI ? "Pull the C-stick back on the sound" :
                                                 "Pull the stick back on the sound",
                   voice::Mode::Queue);
    }
    if (canPull(rod) && Clock::now() >= s_nextPull) {
        s_nextPull = Clock::now() + kPullWait;
        cues::play(Cue::Ready, kVolume, 0);
    }
}

void* findHolder(void* actor, void*) {
    const bool isMonkey = fopAcM_GetName(actor) == fpcNm_NPC_KS_e;
    return isMonkey && static_cast<npc_ks_class*>(actor)->field_0x620 != 0 ? actor : nullptr;
}

}  // namespace

void tick() {
    const AccessibilityConfig& settings = Config::accessibility;
    if (!settings.aiming.value || dComIfGp_isPauseFlag() || vdt::isPaused()) {
        return;
    }
    if (fopAc_ac_c* rod = fopAcM_SearchByName(fpcNm_MG_ROD_e)) {
        hearRod(*reinterpret_cast<dmg_rod_class*>(rod), settings.status.value);
    } else {
        s_action = 0;
        s_isTold = false;
    }
    void* holder = dComIfGp_event_runCheck() ? fopAcIt_Judge(findHolder, nullptr) : nullptr;
    const bool wasHeld = std::exchange(s_isHeld, holder != nullptr);
    if (!holder) {
        return;
    }
    if (settings.status.value && !wasHeld) {
        voice::say("Press A on the sound", voice::Mode::Queue);
    }
    const f32 before = std::exchange(s_swing, static_cast<npc_ks_class*>(holder)->field_0x5fa);
    if (before >= 0 && s_swing < 0) {
        cues::play(Cue::Ready, kVolume, 0);
    }
}

}  // namespace cr::accessibility::aiming::timing
