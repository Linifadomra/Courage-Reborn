#include "aiming.hpp"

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
#include "cr/core/config/config.hpp"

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
constexpr u32 kSwings = AT_TYPE_NORMAL_SWORD | AT_TYPE_WOLF_ATTACK;
constexpr f32 kSwingReach = 230.0f;
constexpr f32 kSwingRadius = 45.0f;
constexpr f32 kSwingHeight = 105.0f;
constexpr int kField = 0x109;
constexpr int kSpiderOnGround = 2;
constexpr int kSpiderFights = 0x33;
constexpr int kSpiderGuards = 2;
constexpr f32 kAfterEnemies = 1000.0f;
constexpr int kFightRun = 3;
constexpr int kGuard = 7;
constexpr int kNoShield = 0xFF;
constexpr int kFaceToFace = 0x6000;

constexpr int kRays = 1024;
constexpr int kRaysPerTick = 32;
constexpr f32 kNearestHold = 300.0f;

constexpr float kReadyWait = 0.1f;
constexpr float kShortestWait = 0.16f;
constexpr float kLongestWait = 0.9f;
constexpr float kSwingWait = 0.8f;
constexpr float kLow = 0.5f;
constexpr float kFieldStep = 1.0f / 6.0f;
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
const fopAc_ac_c* s_inReach = nullptr;
bool s_isEnemyInReach = false;
int s_caught = 0;
bool s_isFieldFull = false;
std::optional<cXyz> s_hold;
int s_ray = 0;

std::optional<Shot> findShot(daAlink_c& link) {
    const bool isBiting = link.checkWolf() && link.mEquipItem != kField;
    if ((isBiting || link.checkItemSwordEquip()) && !link.checkHorseRide() &&
        !link.checkPlayerFly())
    {
        const u32 type = isBiting ? AT_TYPE_WOLF_ATTACK : AT_TYPE_NORMAL_SWORD;
        const cXyz start = link.current.pos + cXyz(0.0f, kSwingHeight, 0.0f);
        const csXyz ahead(0, link.shape_angle.y, 0);
        return Shot{type, kSwingReach, start, link.mLinkLinChk, ahead, kSwingRadius};
    }
    if (link.getAtnActor()) {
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

bool isEnemy(const fopAc_ac_c* actor) {
    return fopAcM_GetGroup(actor) == fopAc_ENEMY_e;
}

bool isGuarding(const daAlink_c& link, fopAc_ac_c& actor, const cCcD_Obj& collider) {
    const s16 turned = actor.shape_angle.y - link.shape_angle.y;
    const bool isFacing = std::abs(turned) >= kFaceToFace;
    switch (fopAcM_GetName(&actor)) {
    case fpcNm_E_ST_e: {
        const auto& spider = reinterpret_cast<const e_st_class&>(actor);
        return spider.arg0 == kSpiderOnGround && spider.mAction == kSpiderFights &&
               spider.mActionPhase == kSpiderGuards;
    }
    case fpcNm_E_DD_e:
        return &collider != &reinterpret_cast<const e_dd_class&>(actor).field_0xa74[2];
    case fpcNm_E_MF_e:
        return isFacing && reinterpret_cast<const e_mf_class&>(actor).mAction == kFightRun;
    case fpcNm_E_SF_e: {
        const auto& stalfos = reinterpret_cast<const e_sf_class&>(actor);
        const int guardsFrom = link.checkWolf() ? kGuard : kFightRun;
        return isFacing && stalfos.arg3 != kNoShield && stalfos.mAction >= guardsFrom &&
               stalfos.mAction <= kGuard;
    }
    default:
        return false;
    }
}

bool isOpen(const daAlink_c& link, fopAc_ac_c& actor, cCcD_Obj& collider) {
    return fopAcM_GetGroup(&actor) != fopAc_NPC_e &&
           !static_cast<dCcD_GObjInf*>(collider.GetGObjInf())->ChkTgShield() &&
           !isGuarding(link, actor, collider);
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

fopAc_ac_c* findHittable(daAlink_c& link, Shot& shot, cXyz end) {
    if (hitsWall(shot, end, &link)) {
        end = shot.line.GetCross();
    }
    cCcD_CpsAttr path;
    path.Set(shot.start, end, shot.radius);
    const f32 growsFrom = link.getArrowIncAtMaxStart();
    const bool isSwing = (shot.type & kSwings) != 0;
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
        const bool wanted = isSwing ? isOpen(link, *actor, *collider) :
                                      isWanted(shot, *actor, collider->GetTgType());
        cXyz center, hit;
        shape.GetWorkAab().CalcCenter(&center);
        const f32 away = shot.start.abs(center);
        if (shot.type == AT_TYPE_ARROW) {
            const f32 grown =
                (away - shot.speed - growsFrom) / (link.getArrowIncAtMax() - growsFrom);
            path.SetR(shot.radius + std::clamp(grown, 0.0f, 1.0f) * link.getArrowIncAtR());
        }
        const f32 behind = isSwing && !isEnemy(actor) ? kAfterEnemies : 0.0f;
        if (shape.CrossAtTg(path, &hit) && shot.start.abs(hit) + behind < nearest) {
            nearest = shot.start.abs(hit) + behind;
            first = wanted ? actor : nullptr;
        }
        if (wanted && !isSwing) {
            consider(shot, center, actor);
        }
    }
    return first;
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

void playReach(const fopAc_ac_c* target) {
    if (!target) {
        s_inReach = nullptr;
        return;
    }
    const bool isFoe = isEnemy(target);
    const std::chrono::duration<float> since = Clock::now() - s_lastSound;
    const bool isSame = s_inReach && (isFoe ? s_isEnemyInReach : target == s_inReach);
    if (isSame ? isFoe && since.count() >= kSwingWait : since.count() >= kShortestWait) {
        cues::play(Cue::Ready, kVolume, 0, isFoe ? 1.0f : kLow);
        s_inReach = target;
        s_isEnemyInReach = isFoe;
        s_lastSound = Clock::now();
    }
}

void playField(daAlink_c& link) {
    const int caught = link.mEquipItem == kField ? link.mWolfLockNum : 0;
    s_caught = std::min(s_caught, caught);
    s_isFieldFull = s_isFieldFull && caught > 0;
    const std::chrono::duration<float> since = Clock::now() - s_lastSound;
    if (caught == 0 || since.count() < kShortestWait) {
        return;
    }
    if (s_caught < caught) {
        const fopAc_ac_c* enemy = link.mWolfLockAcKeep[caught - s_caught - 1].getActor();
        const s16 turn = enemy ? places::turnTo({.position = enemy->current.pos}) : 0;
        cues::play(Cue::Ready, kVolume, turn, std::exp2(s_caught * kFieldStep));
        s_caught++;
        s_isFieldFull = false;
        s_lastSound = Clock::now();
    } else if (!s_isFieldFull && link.getSearchBallScale() >= daAlinkHIO_wlAtLock_c0::m.mMaxRadius)
    {
        cues::play(Cue::Arrival, kVolume, 0);
        s_isFieldFull = true;
        s_lastSound = Clock::now();
    }
}

}  // namespace

void tick() {
    daAlink_c* link = daAlink_getAlinkActorClass();
    const bool isOn = Config::accessibility.aiming.value && link && places::hasControl();
    if (isOn) {
        playField(*link);
    }
    std::optional<Shot> shot = isOn ? findShot(*link) : std::nullopt;
    const bool wasAiming = std::exchange(s_wasAiming, shot.has_value());
    if (!shot) {
        return;
    }
    if (!wasAiming) {
        s_hold.reset();
        s_inReach = nullptr;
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
    const fopAc_ac_c* target = findHittable(*link, *shot, end);
    if (shot->type & kSwings) {
        playReach(target);
        return;
    }
    isLinedUp |= target && shot->type != AT_TYPE_HOOKSHOT;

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
