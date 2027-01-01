#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#include "m_Do/m_Do_ext.h"

#include "d/actor/d_a_mg_rod.h"
#include "d/actor/d_a_npc_ks.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"

#include "../cues.hpp"

#include <chrono>
#include <utility>

namespace cr::accessibility::aiming::timing {
namespace {

using Clock = std::chrono::steady_clock;

constexpr f32 kFrogHookFrames = 15.0f;
constexpr auto kPullInterval = std::chrono::milliseconds(100);

s16 s_rodAction = 0;
bool s_hasExplained = false;
bool s_isMonkeyHolding = false;
f32 s_swingPhase = 0.0f;
Clock::time_point s_nextPull;

bool canPull(const dmg_rod_class& rod) {
    if (rod.kind == MG_ROD_KIND_UKI) {
        return rod.action == ACTION_UKI_STANDBY && rod.field_0x10a5 > 0 && rod.timers[2] == 0;
    }
    if (rod.action != ACTION_LURE_HIT) {
        return false;
    }
    fopAc_ac_c* fish = fopAcM_SearchByID(rod.mg_fish_id);
    const f32 remaining = fish ? reinterpret_cast<mg_fish_class*>(fish)->mRemainingHookTime : 0;
    return remaining > 0 && (rod.lure_type != MG_LURE_FR || remaining < kFrogHookFrames);
}

void updateRod(const dmg_rod_class& rod, bool isStatusOn) {
    const s16 before = std::exchange(s_rodAction, rod.action);
    if (isStatusOn && before == ACTION_UKI_HIT && rod.action < ACTION_UKI_HIT) {
        voice::say("It got away", voice::Mode::Queue);
    } else if (isStatusOn && !s_hasExplained && rod.action != ACTION_UKI_READY) {
        s_hasExplained = true;
        voice::say(rod.kind == MG_ROD_KIND_UKI ? "Pull the C-stick back on the sound" :
                                                 "Pull the stick back on the sound",
                   voice::Mode::Queue);
    }
    if (canPull(rod) && Clock::now() >= s_nextPull) {
        s_nextPull = Clock::now() + kPullInterval;
        cues::play(Cue::Ready, cues::kVolume, 0);
    }
}

void* findHoldingMonkey(void* actor, void*) {
    const bool isMonkeyActor = fopAcM_GetName(actor) == fpcNm_NPC_KS_e;
    return isMonkeyActor && static_cast<npc_ks_class*>(actor)->field_0x620 != 0 ? actor : nullptr;
}

}  // namespace

void tick() {
    const AccessibilityConfig& settings = Config::accessibility;
    if (!settings.aiming.value || dComIfGp_isPauseFlag() || vdt::isPaused()) {
        return;
    }
    if (fopAc_ac_c* rod = fopAcM_SearchByName(fpcNm_MG_ROD_e)) {
        updateRod(*reinterpret_cast<dmg_rod_class*>(rod), settings.status.value);
    } else {
        s_rodAction = 0;
        s_hasExplained = false;
    }
    void* monkey = dComIfGp_event_runCheck() ? fopAcIt_Judge(findHoldingMonkey, nullptr) : nullptr;
    const bool wasHolding = std::exchange(s_isMonkeyHolding, monkey != nullptr);
    if (!monkey) {
        return;
    }
    if (settings.status.value && !wasHolding) {
        voice::say("Press A on the sound", voice::Mode::Queue);
    }
    const f32 before = std::exchange(s_swingPhase, static_cast<npc_ks_class*>(monkey)->field_0x5fa);
    if (before >= 0 && s_swingPhase < 0) {
        cues::play(Cue::Ready, cues::kVolume, 0);
    }
}

}  // namespace cr::accessibility::aiming::timing
