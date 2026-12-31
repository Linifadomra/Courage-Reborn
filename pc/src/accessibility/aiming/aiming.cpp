#include "aiming.hpp"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_horse.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_camera_mng.h"
#include "f_pc/f_pc_name.h"

#include "../cues.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <utility>

namespace cr::accessibility::aiming {
namespace {

using Clock = std::chrono::steady_clock;

constexpr u32 kBowReady = 0x1040;
constexpr u32 kClawshotReady = 0x4000;
constexpr u32 kCanBeCaught = 0x280000;
constexpr int kFewWeapons = 4;
constexpr f32 kHawkReach = 5200.0f;
constexpr f32 kHawkRadius = 80.0f;
constexpr f32 kHawkGrab = 150.0f;
constexpr f32 kHawkAbove = 30.0f;
constexpr f32 kArrowRadius = 5.0f;
constexpr f32 kStoneRadius = 8.0f;

constexpr int kRays = 1024;
constexpr int kRaysPerTick = 32;
constexpr f32 kNearestHold = 300.0f;

constexpr float kReadyWait = 0.1f;
constexpr float kShortestWait = 0.16f;
constexpr float kLongestWait = 0.9f;
constexpr float kFarOff = std::numbers::pi_v<float> / 3.0f;
constexpr float kOctave = std::numbers::pi_v<float> / 6.0f;
constexpr float kVolume = 0.6f;
constexpr int kSideGain = 6;
constexpr int kQuarterTurn = 0x4000;

struct Shot {
    u32 type;
    f32 reach;
    cXyz start;
    dBgS_LinChk& line;
    csXyz angle;
    f32 radius = kArrowRadius;
    f32 speed = 0.0f;
    Mtx view{};
    cXyz aim;
    float off = std::numeric_limits<float>::max();
};

Clock::time_point s_lastSound;
bool s_wasAiming = false;
std::optional<cXyz> s_hold;
int s_ray = 0;

std::optional<Shot> findShot(daAlink_c& link) {
    if (link.getAtnActor() || dComIfGp_isPauseFlag() || vdt::isPaused() ||
        dComIfGp_event_runCheck() || dComIfGp_isEnableNextStage())
    {
        return std::nullopt;
    }
    csXyz angle(link.mBodyAngle.x, link.shape_angle.y + link.mBodyAngle.y, 0);
    if (dComIfGp_checkPlayerStatus0(0, kBowReady) && link.checkBowChargeWaitAnime()) {
        f32 reach = 0.0f, speed = 0.0f;
        link.getArrowFlyData(&reach, &speed, FALSE);
        const cXyz* bow = link.checkBowCameraArrowPosP(&angle.x, &angle.y);
        if (bow ? !link.mItemAcKeep.getActor() : dComIfGs_getPachinkoNum() == 0) {
            return std::nullopt;
        }
        if (link.checkHorseRide()) {
            const daHorse_c& horse = *dComIfGp_getHorseActor();
            cXyz way(0.0f, 0.0f, speed), ride(0.0f, 0.0f, horse.speedF);
            mDoMtx_stack_c::ZXYrotS(angle);
            mDoMtx_stack_c::multVec(&way, &way);
            cLib_offsetPos(&way, &way, horse.shape_angle.y, &ride);
            angle.set(way.atan2sY_XZ(), way.atan2sX_Z(), 0);
        }
        const u32 type = bow ? AT_TYPE_ARROW : AT_TYPE_SLINGSHOT;
        const f32 radius = bow ? kArrowRadius : kStoneRadius;
        return Shot{type, reach, link.mHeldItemRootPos, link.mArrowLinChk, angle, radius, speed};
    }
    if (!link.mSight.getDrawFlg()) {
        return std::nullopt;
    }
    if (link.checkHawkWait() && link.field_0x280c.getActor()) {
        const cXyz& start = link.field_0x280c.getActor()->current.pos;
        return Shot{AT_TYPE_THROW_OBJ, kHawkReach, start, link.mLinkLinChk, angle, kHawkRadius};
    }
    if (dComIfGp_checkPlayerStatus0(0, kClawshotReady)) {
        const auto& clawshot = link.mpHIO->mItem.mHookshot.m;
        const f32 reach = link.checkLv7BossRoom() ? clawshot.mBossMaxLength : clawshot.mMaxLength;
        angle.set(link.field_0x301c, link.field_0x301e, 0);
        return Shot{AT_TYPE_HOOKSHOT, reach, link.mHeldItemRootPos, link.mRopeLinChk, angle};
    }
    if (link.checkBoomerangLockAccept() && link.mItemAcKeep.getActor()) {
        const cXyz& eye = *fopCamM_GetEye_p(dComIfGp_getCamera(0));
        return Shot{AT_TYPE_BOOMERANG, link.getBoomLockMax(), eye, link.mBoomerangLinChk, angle};
    }
    return std::nullopt;
}

bool isWanted(const Shot& shot, fopAc_ac_c& actor, u32 weapons) {
    if (shot.type == AT_TYPE_HOOKSHOT && !fopAcM_CheckStatus(&actor, kCanBeCaught)) {
        return false;
    }
    if (fopAcM_GetGroup(&actor) == fopAc_ENEMY_e) {
        return true;
    }
    if (fopAcM_GetGroup(&actor) == fopAc_NPC_e) {
        return (weapons & (AT_TYPE_SLINGSHOT | AT_TYPE_NORMAL_SWORD)) == AT_TYPE_SLINGSHOT;
    }
    if ((actor.attention_info.flags & fopAc_AttnFlag_CARRY_e) != 0) {
        return false;
    }
    if (fopAcM_GetName(&actor) == fpcNm_ITEM_e) {
        return shot.type == AT_TYPE_HOOKSHOT || shot.type == AT_TYPE_BOOMERANG;
    }
    return std::popcount(weapons) <= kFewWeapons || fopAcM_CheckStatus(&actor, kCanBeCaught) ||
           fopAcM_GetName(&actor) == fpcNm_SWHIT0_e ||
           fopAcM_GetName(&actor) == fpcNm_OBJ_ITAMATO_e;
}

bool hitsWall(const Shot& shot, const cXyz& end, const fopAc_ac_c* ignored) {
    shot.line.Set(&shot.start, &end, ignored);
    return dComIfG_Bgsp().LineCross(&shot.line);
}

bool consider(Shot& shot, const cXyz& point, const fopAc_ac_c* actor) {
    cXyz aim;
    MTXMultVec(shot.view, &point, &aim);
    const float off = std::atan2(std::hypot(aim.x, aim.y), aim.z);
    if (off >= shot.off ||
        (actor && (shot.start.abs(point) > shot.reach || hitsWall(shot, point, actor))))
    {
        return false;
    }
    shot.aim = aim;
    shot.off = off;
    return true;
}

bool findHittable(daAlink_c& link, Shot& shot, cXyz end) {
    if (hitsWall(shot, end, &link)) {
        end = shot.line.GetCross();
    }
    cCcD_CpsAttr path;
    path.Set(shot.start, end, shot.radius);
    const f32 growsFrom = link.getArrowIncAtMaxStart();
    f32 nearest = std::numeric_limits<f32>::max();
    bool isLinedUp = false;
    for (cCcD_Obj*& entry : dComIfG_Ccsp()->mpObjTg) {
        cCcD_Obj* collider = std::exchange(entry, nullptr);
        if (!collider || !collider->ChkTgSet() || (collider->GetTgType() & shot.type) == 0) {
            continue;
        }
        fopAc_ac_c* actor = collider->GetAc();
        if (!actor || actor == &link || actor == link.mItemAcKeep.getActor()) {
            continue;
        }
        cCcD_ShapeAttr& shape = *collider->GetShapeAttr();
        const bool wanted = isWanted(shot, *actor, collider->GetTgType());
        cXyz center, hit;
        shape.GetWorkAab().CalcCenter(&center);
        const f32 away = shot.start.abs(center);
        if (shot.type == AT_TYPE_ARROW) {
            const f32 grown =
                (away - shot.speed - growsFrom) / (link.getArrowIncAtMax() - growsFrom);
            path.SetR(shot.radius + std::clamp(grown, 0.0f, 1.0f) * link.getArrowIncAtR());
        }
        if (shape.CrossAtTg(path, &hit) && shot.start.abs(hit) < nearest) {
            nearest = shot.start.abs(hit);
            isLinedUp = wanted;
        }
        if (wanted) {
            consider(shot, center, actor);
        }
    }
    return isLinedUp;
}

int considerFetchable(void* process, void* data) {
    fopAc_ac_c* actor = static_cast<fopAc_ac_c*>(process);
    Shot& shot = *static_cast<Shot*>(data);
    if (fopAcM_CheckCarryType(actor, fopAcM_CARRY_CHICKEN)) {
        consider(shot, actor->current.pos + cXyz(0.0f, kHawkAbove, 0.0f), actor);
    }
    return 1;
}

void considerHold(daAlink_c& link, Shot& shot, const cXyz& direction) {
    if (hitsWall(shot, shot.start + direction * shot.reach, &link) &&
        shot.start.abs(shot.line.GetCross()) > kNearestHold &&
        link.checkHookshotStickBG(shot.line) && consider(shot, shot.line.GetCross(), nullptr))
    {
        s_hold = shot.line.GetCross();
    }
}

void findHolds(daAlink_c& link, Shot& shot) {
    if (auto last = std::exchange(s_hold, std::nullopt)) {
        considerHold(link, shot, (*last - shot.start).normalizeZP());
    }
    for (int n = 0; n < kRaysPerTick; n++) {
        s_ray = (s_ray + 1) % kRays;
        const float y = 1.0f - (2.0f * s_ray + 1.0f) / kRays;
        const float around = s_ray * std::numbers::pi_v<float> * (3.0f - std::sqrt(5.0f));
        const float flat = std::sqrt(1.0f - y * y);
        considerHold(link, shot, cXyz(flat * std::sin(around), y, flat * std::cos(around)));
    }
}

}  // namespace

void tick() {
    daAlink_c* link = daAlink_getAlinkActorClass();
    std::optional<Shot> shot =
        Config::accessibility.aiming.value && link ? findShot(*link) : std::nullopt;
    const bool wasAiming = std::exchange(s_wasAiming, shot.has_value());
    if (!shot) {
        return;
    }
    if (!wasAiming) {
        s_hold.reset();
        std::ranges::fill(dComIfG_Ccsp()->mpObjTg, nullptr);
        return;
    }
    mDoMtx_stack_c::transS(shot->start);
    if (shot->type == AT_TYPE_ARROW || shot->type == AT_TYPE_BOOMERANG) {
        link->concatMagneBootMtx();
    }
    mDoMtx_stack_c::ZXYrotM(shot->angle);
    cXyz end(0.0f, 0.0f, shot->reach);
    mDoMtx_stack_c::multVec(&end, &end);
    MTXInverse(mDoMtx_stack_c::get(), shot->view);

    bool isLinedUp = false;
    if (shot->type == AT_TYPE_HOOKSHOT) {
        findHolds(*link, *shot);
        isLinedUp = link->mSight.getLockFlg();
    } else if (shot->type == AT_TYPE_THROW_OBJ) {
        fopAcIt_Executor(considerFetchable, &*shot);
        isLinedUp = shot->off < kFarOff && std::hypot(shot->aim.x, shot->aim.y) <= kHawkGrab;
    }
    const bool hits = findHittable(*link, *shot, end);
    isLinedUp |= hits && shot->type != AT_TYPE_HOOKSHOT;

    const std::chrono::duration<float> since = Clock::now() - s_lastSound;
    const float wait = std::lerp(kShortestWait, kLongestWait, std::min(1.0f, shot->off / kFarOff));
    if (isLinedUp && since.count() >= kReadyWait) {
        cues::play(Cue::Ready, kVolume, 0);
    } else if (!isLinedUp && shot->off <= std::numbers::pi_v<float> && since.count() >= wait) {
        const cXyz& aim = shot->aim;
        const int turn = cM_atan2s(aim.x, aim.z);
        const int side = std::abs(turn) > kQuarterTurn ?
                             turn :
                             std::clamp(turn * kSideGain, -kQuarterTurn, kQuarterTurn);
        const float rise = std::atan2(aim.y, std::hypot(aim.x, aim.z));
        cues::play(Cue::Aim, kVolume,
                   static_cast<s16>(Config::enhancements.mirror_mode.value ? -side : side),
                   std::exp2(std::clamp(rise / kOctave, -1.0f, 1.0f)));
    } else {
        return;
    }
    s_lastSound = Clock::now();
}

}  // namespace cr::accessibility::aiming
