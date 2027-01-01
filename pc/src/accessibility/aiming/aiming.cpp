#include "cr/core/config/config.hpp"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_e_dd.h"
#include "d/actor/d_a_e_mf.h"
#include "d/actor/d_a_e_sf.h"
#include "d/actor/d_a_e_st.h"
#include "d/actor/d_a_horse.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_camera_mng.h"
#include "f_pc/f_pc_name.h"

#include "../cues.hpp"
#include "../places.hpp"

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
constexpr u32 kClawshotTargetStatus = 0x280000;
constexpr int kMaxTargetWeapons = 4;
constexpr f32 kHawkRange = 5200.0f;
constexpr f32 kHawkRadius = 80.0f;
constexpr f32 kHawkGrabRadius = 150.0f;
constexpr f32 kHawkTargetHeight = 30.0f;
constexpr f32 kArrowRadius = 5.0f;
constexpr f32 kSeedRadius = 8.0f;
constexpr u32 kSwingTypes = AT_TYPE_NORMAL_SWORD | AT_TYPE_WOLF_ATTACK;
constexpr f32 kSwingRange = 230.0f;
constexpr f32 kSwingRadius = 45.0f;
constexpr f32 kSwingHeight = 105.0f;
constexpr int kWolfFieldItem = 0x109;
constexpr int kSpiderOnGround = 2;
constexpr int kSpiderFightAction = 0x33;
constexpr int kSpiderGuardPhase = 2;
constexpr f32 kNonEnemyPenalty = 1000.0f;
constexpr int kFightRunAction = 3;
constexpr int kStalfosGuardAction = 7;
constexpr int kNoShield = 0xFF;
constexpr int kFacingAngle = 0x6000;

constexpr int kRayCount = 1024;
constexpr int kRaysPerTick = 32;
constexpr f32 kMinHookDist = 300.0f;

constexpr f32 kReadyWaitSeconds = 0.1f;
constexpr f32 kMinWaitSeconds = 0.16f;
constexpr f32 kMaxWaitSeconds = 0.9f;
constexpr f32 kSwingWaitSeconds = 0.8f;
constexpr f32 kLowPitch = 0.5f;
constexpr f32 kFieldPitchStep = 1.0f / 6.0f;
constexpr f32 kMaxAimAngle = std::numbers::pi_v<f32> / 3.0f;
constexpr f32 kOctaveAngle = std::numbers::pi_v<f32> / 6.0f;
constexpr int kSidePanScale = 6;
constexpr int kQuarterTurn = 0x4000;

struct Shot {
    u32 type;
    f32 range;
    cXyz start;
    dBgS_LinChk& line;
    csXyz angle;
    f32 radius = kArrowRadius;
    f32 speed = 0.0f;
    Mtx view{};
    cXyz aimOffset;
    f32 aimAngle = std::numeric_limits<f32>::max();
};

Clock::time_point s_lastSoundTime;
bool s_wasAiming = false;
const fopAc_ac_c* s_swingTarget = nullptr;
bool s_isSwingTargetEnemy = false;
int s_lockedCount = 0;
bool s_isFieldFull = false;
std::optional<cXyz> s_hookPoint;
int s_rayIndex = 0;

std::optional<Shot> findShot(daAlink_c& link) {
    const bool isBiting = link.checkWolf() && link.mEquipItem != kWolfFieldItem;
    if ((isBiting || link.checkItemSwordEquip()) && !link.checkHorseRide() &&
        !link.checkPlayerFly())
    {
        const u32 type = isBiting ? AT_TYPE_WOLF_ATTACK : AT_TYPE_NORMAL_SWORD;
        const cXyz start = link.current.pos + cXyz(0.0f, kSwingHeight, 0.0f);
        const csXyz ahead(0, link.shape_angle.y, 0);
        return Shot{type, kSwingRange, start, link.mLinkLinChk, ahead, kSwingRadius};
    }
    if (link.getAtnActor()) {
        return std::nullopt;
    }
    csXyz angle(link.mBodyAngle.x, link.shape_angle.y + link.mBodyAngle.y, 0);
    if (dComIfGp_checkPlayerStatus0(0, kBowReady) && link.checkBowChargeWaitAnime()) {
        f32 range = 0.0f;
        f32 speed = 0.0f;
        link.getArrowFlyData(&range, &speed, FALSE);
        const cXyz* bow = link.checkBowCameraArrowPosP(&angle.x, &angle.y);
        if (bow ? !link.mItemAcKeep.getActor() : dComIfGs_getPachinkoNum() == 0) {
            return std::nullopt;
        }
        if (link.checkHorseRide()) {
            const daHorse_c& horse = *dComIfGp_getHorseActor();
            cXyz arrowVelocity(0.0f, 0.0f, speed);
            cXyz horseVelocity(0.0f, 0.0f, horse.speedF);
            mDoMtx_stack_c::ZXYrotS(angle);
            mDoMtx_stack_c::multVec(&arrowVelocity, &arrowVelocity);
            cLib_offsetPos(&arrowVelocity, &arrowVelocity, horse.shape_angle.y, &horseVelocity);
            angle.set(arrowVelocity.atan2sY_XZ(), arrowVelocity.atan2sX_Z(), 0);
        }
        const u32 type = bow ? AT_TYPE_ARROW : AT_TYPE_SLINGSHOT;
        const f32 radius = bow ? kArrowRadius : kSeedRadius;
        return Shot{type, range, link.mHeldItemRootPos, link.mArrowLinChk, angle, radius, speed};
    }
    if (!link.mSight.getDrawFlg()) {
        return std::nullopt;
    }
    if (link.checkHawkWait() && link.field_0x280c.getActor()) {
        const cXyz& start = link.field_0x280c.getActor()->current.pos;
        return Shot{AT_TYPE_THROW_OBJ, kHawkRange, start, link.mLinkLinChk, angle, kHawkRadius};
    }
    if (dComIfGp_checkPlayerStatus0(0, kClawshotReady)) {
        const auto& clawshot = link.mpHIO->mItem.mHookshot.m;
        const f32 range = link.checkLv7BossRoom() ? clawshot.mBossMaxLength : clawshot.mMaxLength;
        angle.set(link.field_0x301c, link.field_0x301e, 0);
        return Shot{AT_TYPE_HOOKSHOT, range, link.mHeldItemRootPos, link.mRopeLinChk, angle};
    }
    if (link.checkBoomerangLockAccept() && link.mItemAcKeep.getActor()) {
        const cXyz& eye = *fopCamM_GetEye_p(dComIfGp_getCamera(0));
        return Shot{AT_TYPE_BOOMERANG, link.getBoomLockMax(), eye, link.mBoomerangLinChk, angle};
    }
    return std::nullopt;
}

bool isEnemy(const fopAc_ac_c* actor) {
    return fopAcM_GetGroup(actor) == fopAc_ENEMY_e;
}

bool isGuarding(const daAlink_c& link, fopAc_ac_c& actor, cCcD_Obj& collider) {
    if (static_cast<dCcD_GObjInf*>(collider.GetGObjInf())->ChkTgShield()) {
        return true;
    }
    const s16 angleBetween = actor.shape_angle.y - link.shape_angle.y;
    const bool isFacing = std::abs(angleBetween) >= kFacingAngle;
    switch (fopAcM_GetName(&actor)) {
    case fpcNm_E_ST_e: {
        const auto& spider = reinterpret_cast<const e_st_class&>(actor);
        return spider.arg0 == kSpiderOnGround && spider.mAction == kSpiderFightAction &&
               spider.mActionPhase == kSpiderGuardPhase;
    }
    case fpcNm_E_DD_e:
        return &collider != &reinterpret_cast<const e_dd_class&>(actor).field_0xa74[2];
    case fpcNm_E_MF_e:
        return isFacing && reinterpret_cast<const e_mf_class&>(actor).mAction == kFightRunAction;
    case fpcNm_E_SF_e: {
        const auto& stalfos = reinterpret_cast<const e_sf_class&>(actor);
        const int guardsFrom = link.checkWolf() ? kStalfosGuardAction : kFightRunAction;
        return isFacing && stalfos.arg3 != kNoShield && stalfos.mAction >= guardsFrom &&
               stalfos.mAction <= kStalfosGuardAction;
    }
    default:
        return false;
    }
}

bool isTarget(const Shot& shot, fopAc_ac_c& actor, u32 weapons) {
    if (shot.type == AT_TYPE_HOOKSHOT && !fopAcM_CheckStatus(&actor, kClawshotTargetStatus)) {
        return false;
    }
    if (isEnemy(&actor)) {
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
    return std::popcount(weapons) <= kMaxTargetWeapons ||
           fopAcM_CheckStatus(&actor, kClawshotTargetStatus) ||
           fopAcM_GetName(&actor) == fpcNm_SWHIT0_e ||
           fopAcM_GetName(&actor) == fpcNm_OBJ_ITAMATO_e;
}

bool hitsWall(const Shot& shot, const cXyz& end, const fopAc_ac_c* ignored) {
    shot.line.Set(&shot.start, &end, ignored);
    return dComIfG_Bgsp().LineCross(&shot.line);
}

bool updateClosest(Shot& shot, const cXyz& point, const fopAc_ac_c* actor) {
    cXyz aimOffset;
    MTXMultVec(shot.view, &point, &aimOffset);
    const f32 aimAngle = std::atan2(std::hypot(aimOffset.x, aimOffset.y), aimOffset.z);
    if (aimAngle >= shot.aimAngle ||
        (actor && (shot.start.abs(point) > shot.range || hitsWall(shot, point, actor))))
    {
        return false;
    }
    shot.aimOffset = aimOffset;
    shot.aimAngle = aimAngle;
    return true;
}

fopAc_ac_c* findTarget(daAlink_c& link, Shot& shot, cXyz end) {
    if (hitsWall(shot, end, &link)) {
        end = shot.line.GetCross();
    }
    cCcD_CpsAttr path;
    path.Set(shot.start, end, shot.radius);
    const f32 growthStart = link.getArrowIncAtMaxStart();
    const bool isSwing = (shot.type & kSwingTypes) != 0;
    f32 nearest = std::numeric_limits<f32>::max();
    fopAc_ac_c* first = nullptr;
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
        const bool canTarget = isSwing ? fopAcM_GetGroup(actor) != fopAc_NPC_e &&
                                             !isGuarding(link, *actor, *collider) :
                                         isTarget(shot, *actor, collider->GetTgType());
        cXyz center;
        cXyz hit;
        shape.GetWorkAab().CalcCenter(&center);
        const f32 distance = shot.start.abs(center);
        if (shot.type == AT_TYPE_ARROW) {
            const f32 growth =
                (distance - shot.speed - growthStart) / (link.getArrowIncAtMax() - growthStart);
            path.SetR(shot.radius + std::clamp(growth, 0.0f, 1.0f) * link.getArrowIncAtR());
        }
        const f32 penalty = isSwing && !isEnemy(actor) ? kNonEnemyPenalty : 0.0f;
        if (shape.CrossAtTg(path, &hit) && shot.start.abs(hit) + penalty < nearest) {
            nearest = shot.start.abs(hit) + penalty;
            first = canTarget ? actor : nullptr;
        }
        if (canTarget && !isSwing) {
            updateClosest(shot, center, actor);
        }
    }
    return first;
}

int checkHawkTarget(void* process, void* data) {
    fopAc_ac_c* actor = static_cast<fopAc_ac_c*>(process);
    Shot& shot = *static_cast<Shot*>(data);
    if (fopAcM_CheckCarryType(actor, fopAcM_CARRY_CHICKEN)) {
        updateClosest(shot, actor->current.pos + cXyz(0.0f, kHawkTargetHeight, 0.0f), actor);
    }
    return 1;
}

void checkHookPoint(daAlink_c& link, Shot& shot, const cXyz& direction) {
    if (hitsWall(shot, shot.start + direction * shot.range, &link) &&
        shot.start.abs(shot.line.GetCross()) > kMinHookDist &&
        link.checkHookshotStickBG(shot.line) && updateClosest(shot, shot.line.GetCross(), nullptr))
    {
        s_hookPoint = shot.line.GetCross();
    }
}

void findHookPoints(daAlink_c& link, Shot& shot) {
    if (auto last = std::exchange(s_hookPoint, std::nullopt)) {
        checkHookPoint(link, shot, (*last - shot.start).normalizeZP());
    }
    for (int n = 0; n < kRaysPerTick; n++) {
        s_rayIndex = (s_rayIndex + 1) % kRayCount;
        const f32 y = 1.0f - (2.0f * s_rayIndex + 1.0f) / kRayCount;
        const f32 angle = s_rayIndex * std::numbers::pi_v<f32> * (3.0f - std::sqrt(5.0f));
        const f32 radius = std::sqrt(1.0f - y * y);
        checkHookPoint(link, shot, cXyz(radius * std::sin(angle), y, radius * std::cos(angle)));
    }
}

void playSwingCue(const fopAc_ac_c* target) {
    if (!target) {
        s_swingTarget = nullptr;
        return;
    }
    const bool isTargetEnemy = isEnemy(target);
    const std::chrono::duration<f32> elapsed = Clock::now() - s_lastSoundTime;
    const bool isSame =
        s_swingTarget && (isTargetEnemy ? s_isSwingTargetEnemy : target == s_swingTarget);
    if (isSame ? isTargetEnemy && elapsed.count() >= kSwingWaitSeconds :
                 elapsed.count() >= kMinWaitSeconds)
    {
        cues::play(Cue::Ready, cues::kVolume, 0, isTargetEnemy ? 1.0f : kLowPitch);
        s_swingTarget = target;
        s_isSwingTargetEnemy = isTargetEnemy;
        s_lastSoundTime = Clock::now();
    }
}

void playFieldCue(daAlink_c& link) {
    const int lockedCount = link.mEquipItem == kWolfFieldItem ? link.mWolfLockNum : 0;
    s_lockedCount = std::min(s_lockedCount, lockedCount);
    s_isFieldFull = s_isFieldFull && lockedCount > 0;
    const std::chrono::duration<f32> elapsed = Clock::now() - s_lastSoundTime;
    if (lockedCount == 0 || elapsed.count() < kMinWaitSeconds) {
        return;
    }
    if (s_lockedCount < lockedCount) {
        const fopAc_ac_c* enemy = link.mWolfLockAcKeep[lockedCount - s_lockedCount - 1].getActor();
        const s16 turn = enemy ? places::cameraAngleTo(enemy->current.pos) : 0;
        cues::play(Cue::Ready, cues::kVolume, turn, std::exp2(s_lockedCount * kFieldPitchStep));
        s_lockedCount++;
        s_isFieldFull = false;
        s_lastSoundTime = Clock::now();
    } else if (!s_isFieldFull && link.getSearchBallScale() >= daAlinkHIO_wlAtLock_c0::m.mMaxRadius)
    {
        cues::play(Cue::Arrival, cues::kVolume, 0);
        s_isFieldFull = true;
        s_lastSoundTime = Clock::now();
    }
}

}  // namespace

void tick() {
    daAlink_c* link = daAlink_getAlinkActorClass();
    const bool isOn = Config::accessibility.aiming.value && link && places::hasControl();
    if (isOn) {
        playFieldCue(*link);
    }
    std::optional<Shot> shot = isOn ? findShot(*link) : std::nullopt;
    const bool wasAiming = std::exchange(s_wasAiming, shot.has_value());
    if (!shot) {
        return;
    }
    if (!wasAiming) {
        s_hookPoint.reset();
        s_swingTarget = nullptr;
        std::ranges::fill(dComIfG_Ccsp()->mpObjTg, nullptr);
        return;
    }
    mDoMtx_stack_c::transS(shot->start);
    if (shot->type == AT_TYPE_ARROW || shot->type == AT_TYPE_BOOMERANG) {
        link->concatMagneBootMtx();
    }
    mDoMtx_stack_c::ZXYrotM(shot->angle);
    cXyz end(0.0f, 0.0f, shot->range);
    mDoMtx_stack_c::multVec(&end, &end);
    MTXInverse(mDoMtx_stack_c::get(), shot->view);

    bool isLinedUp = false;
    if (shot->type == AT_TYPE_HOOKSHOT) {
        findHookPoints(*link, *shot);
        isLinedUp = link->mSight.getLockFlg();
    } else if (shot->type == AT_TYPE_THROW_OBJ) {
        fopAcIt_Executor(checkHawkTarget, &*shot);
        isLinedUp = shot->aimAngle < kMaxAimAngle &&
                    std::hypot(shot->aimOffset.x, shot->aimOffset.y) <= kHawkGrabRadius;
    }
    const fopAc_ac_c* target = findTarget(*link, *shot, end);
    if (shot->type & kSwingTypes) {
        playSwingCue(target);
        return;
    }
    isLinedUp |= target && shot->type != AT_TYPE_HOOKSHOT;

    const std::chrono::duration<f32> elapsed = Clock::now() - s_lastSoundTime;
    const f32 wait =
        std::lerp(kMinWaitSeconds, kMaxWaitSeconds, std::min(1.0f, shot->aimAngle / kMaxAimAngle));
    if (isLinedUp && elapsed.count() >= kReadyWaitSeconds) {
        cues::play(Cue::Ready, cues::kVolume, 0);
    } else if (!isLinedUp && shot->aimAngle <= std::numbers::pi_v<f32> && elapsed.count() >= wait) {
        const cXyz& aimOffset = shot->aimOffset;
        const int turn = cM_atan2s(aimOffset.x, aimOffset.z);
        const int side = std::abs(turn) > kQuarterTurn ?
                             turn :
                             std::clamp(turn * kSidePanScale, -kQuarterTurn, kQuarterTurn);
        const f32 elevation = std::atan2(aimOffset.y, std::hypot(aimOffset.x, aimOffset.z));
        const bool isFlipped = Config::input.invert_x != Config::input.invert_x_aiming;
        cues::play(Cue::Aim, cues::kVolume, static_cast<s16>(isFlipped ? -side : side),
                   std::exp2(std::clamp(elevation / kOctaveAngle, -1.0f, 1.0f)));
    } else {
        return;
    }
    s_lastSoundTime = Clock::now();
}

}  // namespace cr::accessibility::aiming
