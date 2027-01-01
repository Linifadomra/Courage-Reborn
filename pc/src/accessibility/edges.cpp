#include "cr/core/config/config.hpp"

#include "SSystem/SComponent/c_bg_w.h"
#include "SSystem/SComponent/c_math.h"
#include "d/actor/d_a_alink.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_lin_chk.h"
#include "d/d_com_inf_game.h"

#include "ground.hpp"
#include "places.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

namespace cr::accessibility::edges {
namespace {

using Clock = std::chrono::steady_clock;

constexpr f32 kStepDist = 50.0f;
constexpr f32 kSideRange = 100.0f;
constexpr f32 kFramesAhead = 20.0f;
constexpr f32 kMinSpeed = 2.0f;
constexpr f32 kStepHeight = 60.0f;
constexpr f32 kMinDropHeight = 200.0f;
constexpr f32 kMaxJumpDist = 300.0f;
constexpr f32 kJumpHeight = 100.0f;
constexpr f32 kMaxLedgeHeight = 230.0f;
constexpr f32 kUnitsPerMeter = 100.0f;
constexpr u32 kCrawlingStatus = 0x8000000;
constexpr f32 kMinWaitMS = 200.0f;
constexpr f32 kMaxWaitMS = 400.0f;
constexpr f32 kMaxVolume = 0.6f;
constexpr f32 kMinVolume = 0.25f;
constexpr f32 kCheckIntervalMS = 100.0f;
constexpr f32 kMaxSlideDist = 1000.0f;
constexpr int kWeakJumpStage = 3;

struct Edge {
    Cue cue;
    cXyz position;
    f32 distance;
    bool isJumpableGap = false;
};

struct Jump {
    f32 speed;
    s16 tilt;
    f32 gravity;
    f32 fastestFall;
};

Clock::time_point s_nextCheck;

f32 floorAt(const cXyz& position, f32 height) {
    return ground::getFloorHeight({position.x, position.y + height, position.z});
}

bool isWater(const cXyz& position, f32 floor) {
    dBgS_LinkGndChk ground;
    ground.SetPos(&position);
    return dComIfG_Bgsp().GroundCross(&ground) < floor;
}

Jump getAutoJump() {
    const daAlink_c& link = *daAlink_getAlinkActorClass();
    const auto& human = daAlinkHIO_autoJump_c0::m;
    const auto& wolf = daAlinkHIO_wlAutoJump_c0::m;
    if (!link.checkWolf()) {
        return {human.mMaxJumpSpeed * human.mJumpSpeedRate, human.mJumpAngle, human.mGravity,
                human.mMaxFallSpeed};
    }
    if (link.checkWolfDashMode() && link.field_0x2fc7 != kWeakJumpStage) {
        return {wolf.mJumpMaxSpeed * wolf.mJumpSpeedRate, wolf.mJumpAngle, wolf.mGravity,
                wolf.mMaxFallSpeed};
    }
    return {wolf.mWeakJumpMaxSpeed * wolf.mWeakJumpSpeedRate, wolf.mWeakJumpAngle, wolf.mGravity,
            wolf.mMaxFallSpeed};
}

bool isHarmfulFall(cXyz position, f32 harmfulY) {
    dBgS& collision = dComIfG_Bgsp();
    dBgS_LinkGndChk ground;
    cM3dGPla slope;
    for (f32 slideDist = 0.0f; slideDist < kMaxSlideDist; slideDist += kStepDist) {
        const f32 floor = floorAt(position, 0.0f);
        if (isWater(position, floor)) {
            return false;
        }
        if (floor <= harmfulY) {
            return true;
        }
        ground.SetPos(&position);
        collision.GroundCross(&ground);
        collision.GetTriPla(ground, &slope);
        if (!ground::isSlippery(ground)) {
            return false;
        }
        cXyz downhill(slope.mNormal.x, 0.0f, slope.mNormal.z);
        position += downhill.normalizeZP() * kStepDist;
    }
    return true;
}

bool isJumpHarmful(const cXyz& edge, s16 angle, f32 harmfulY) {
    const Jump jump = getAutoJump();
    const f32 across = jump.speed * cM_scos(jump.tilt);
    cXyz speed(cM_ssin(angle) * across, jump.speed * cM_ssin(jump.tilt), cM_scos(angle) * across);
    dBgS_LinkLinChk line;
    cXyz from = edge;
    while (true) {
        speed.y = std::max(speed.y + jump.gravity, jump.fastestFall);
        const cXyz to = from + speed;
        const f32 floor = floorAt(from, 0.0f);
        line.Set(&from, &to, nullptr);
        const bool isHit = dComIfG_Bgsp().LineCross(&line);
        const bool isWall = isHit && !cBgW_CheckBGround(dBgS_GetNY(line));
        if ((isWall || floor > to.y) && isWater(from, floor)) {
            return false;
        }
        if (isHit) {
            const cXyz position = isWall ? from : line.GetCross() + cXyz(0.0f, kStepHeight, 0.0f);
            return isHarmfulFall(position, harmfulY);
        }
        if (to.y <= harmfulY && floor == -G_CM3D_F_INF) {
            return true;
        }
        from = to;
    }
}

bool isJumpableGap(const cXyz& edge, const cXyz& step) {
    cXyz position = edge;
    dBgS_LinkLinChk line;
    for (f32 across = 0.0f; across < kMaxJumpDist; across += kStepDist) {
        position += step;
        if (ground::isBlocked(edge, position, edge.y + kStepHeight, line)) {
            return false;
        }
        if (edge.y - floorAt(position, kJumpHeight) <= kMinDropHeight) {
            return true;
        }
    }
    return false;
}

std::optional<Edge> findEdge(cXyz here, s16 angle, f32 range) {
    const cXyz step(cM_ssin(angle) * kStepDist, 0.0f, cM_scos(angle) * kStepDist);
    const bool isWolf = daPy_py_c::checkNowWolf();
    const bool canJump = isWolf || !daAlink_c::checkNotAutoJumpStage();
    dBgS_LinkLinChk line;
    for (f32 distance = kStepDist; distance <= range; distance += kStepDist) {
        const cXyz next = here + step;
        if (ground::isBlocked(here - step * 0.5f, next, here.y + kStepHeight, line)) {
            cXyz top = line.GetCross() + step;
            top.y = floorAt({top.x, here.y, top.z}, kMaxLedgeHeight);
            if (top.y - here.y <= kStepHeight || !ground::canClimbTo(here, top) ||
                ground::isBlocked(here, top, top.y + kStepHeight, line))
            {
                return std::nullopt;
            }
            return Edge{Cue::Ledge, next, distance};
        }
        const f32 floor = floorAt(next, kStepHeight);
        const f32 drop = here.y - floor;
        if (drop > kMinDropHeight) {
            const f32 safeHeight = isWolf ? daAlinkHIO_wlDamFall_c0::m.mSmallDamageHeight :
                                            daAlinkHIO_damFall_c0::m.mSmallDmgHeight;
            const f32 harmfulY = here.y + kJumpHeight - safeHeight * kUnitsPerMeter;
            const bool isHarmful =
                isHarmfulFall(next, harmfulY) || isJumpHarmful(next, angle, harmfulY);
            return Edge{isHarmful ? Cue::Danger : Cue::Drop, next, distance,
                        canJump && isJumpableGap(next, step)};
        }
        here.set(next.x, floor, next.z);
    }
    return std::nullopt;
}

}  // namespace

void tick() {
    const Clock::time_point now = Clock::now();
    if (!Config::accessibility.edges.value || now < s_nextCheck || !places::hasControl()) {
        return;
    }
    daPy_py_c& player = *daPy_getPlayerActorClass();
    if (player.speedF < kMinSpeed || player.checkPlayerFly() || player.checkRide() ||
        player.checkMagneBootsOn() || dComIfGp_checkPlayerStatus0(0, kCrawlingStatus))
    {
        return;
    }
    const f32 ahead = kSideRange + player.speedF * kFramesAhead;
    f32 wait = kCheckIntervalMS;
    for (const int side : {0x4000, -0x4000, 0}) {
        const f32 range = side ? kSideRange : ahead;
        const auto edge =
            findEdge(player.current.pos, static_cast<s16>(player.current.angle.y + side), range);
        if (!edge || (side && edge->cue == Cue::Ledge)) {
            continue;
        }
        const f32 distanceRatio = side ? 1.0f : edge->distance / range;
        const f32 volume = std::lerp(kMaxVolume, kMinVolume, distanceRatio);
        const s16 turn = places::cameraAngleTo(edge->position);
        cues::play(edge->cue, volume, turn);
        if (edge->isJumpableGap && !side) {
            cues::play(Cue::Gap, volume, turn);
        }
        wait = std::lerp(kMinWaitMS, kMaxWaitMS, distanceRatio);
    }
    s_nextCheck = now + std::chrono::milliseconds(std::lround(wait));
}

}  // namespace cr::accessibility::edges
