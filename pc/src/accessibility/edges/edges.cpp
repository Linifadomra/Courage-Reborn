#include "edges.hpp"

#include "SSystem/SComponent/c_bg_w.h"
#include "SSystem/SComponent/c_math.h"
#include "d/actor/d_a_alink.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_lin_chk.h"
#include "d/d_com_inf_game.h"

#include "../places.hpp"
#include "cr/core/config/config.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

namespace cr::accessibility::edges {
namespace {

using Clock = std::chrono::steady_clock;

constexpr f32 kStep = 50.0f;
constexpr f32 kBeside = 100.0f;
constexpr f32 kFramesAhead = 20.0f;
constexpr f32 kSlowest = 2.0f;
constexpr f32 kRise = 60.0f;
constexpr f32 kDrop = 200.0f;
constexpr f32 kJump = 300.0f;
constexpr f32 kJumpRise = 100.0f;
constexpr f32 kClimb = 230.0f;
constexpr f32 kUpright = 0.05f;
constexpr int kNoGrip = 2;
constexpr f32 kMeter = 100.0f;
constexpr u32 kCrawling = 0x8000000;
constexpr f32 kQuickest = 200.0f;
constexpr f32 kLongest = 400.0f;
constexpr f32 kLoudest = 0.6f;
constexpr f32 kQuietest = 0.25f;
constexpr f32 kLook = 100.0f;
constexpr f32 kLongSlide = 1000.0f;
constexpr int kNeverSlides = 8;
constexpr int kAlwaysSlides = 1;
constexpr int kHoldsFeet = 2;
constexpr int kWeakJumpStage = 3;

struct Edge {
    Cue cue;
    cXyz position;
    f32 distance;
    bool isGap = false;
};

struct Jump {
    f32 speed;
    s16 tilt;
    f32 gravity;
    f32 fastestFall;
};

Clock::time_point s_nextLook;

bool isBlocked(const cXyz& from, const cXyz& to, dBgS_LinkLinChk& line) {
    const cXyz start(from.x, from.y + kRise, from.z);
    const cXyz end(to.x, from.y + kRise, to.z);
    line.Set(&start, &end, nullptr);
    return dComIfG_Bgsp().LineCross(&line);
}

f32 floorAt(const cXyz& position, f32 rise) {
    return places::floorBelow({position.x, position.y + rise, position.z});
}

bool isWater(const cXyz& position, f32 floor) {
    dBgS_LinkGndChk ground;
    ground.SetPos(&position);
    return dComIfG_Bgsp().GroundCross(&ground) < floor;
}

Jump nextJump() {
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

bool isDeep(cXyz spot, f32 deep) {
    dBgS& collision = dComIfG_Bgsp();
    dBgS_LinkGndChk ground;
    cM3dGPla slope;
    for (f32 slid = 0.0f; slid < kLongSlide; slid += kStep) {
        const f32 floor = floorAt(spot, 0.0f);
        if (isWater(spot, floor)) {
            return false;
        }
        if (floor <= deep) {
            return true;
        }
        ground.SetPos(&spot);
        collision.GroundCross(&ground);
        collision.GetTriPla(ground, &slope);
        daAlink_c* link = daAlink_getAlinkActorClass();
        const int special = collision.GetSpecialCode(ground);
        const bool holdsFeet =
            special == kHoldsFeet || (special == dBgW_SPCODE_HEAVY_SNOW && !link->checkWolf());
        const bool isSteep = slope.mNormal.y < link->getSlideLimit();
        if (collision.GetGroundCode(ground) == kNeverSlides ||
            (special != kAlwaysSlides && (holdsFeet || !isSteep)))
        {
            return false;
        }
        cXyz downhill(slope.mNormal.x, 0.0f, slope.mNormal.z);
        spot += downhill.normalizeZP() * kStep;
    }
    return true;
}

bool isJumpHarmful(const cXyz& edge, s16 angle, f32 deep) {
    const Jump jump = nextJump();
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
            const cXyz spot = isWall ? from : line.GetCross() + cXyz(0.0f, kRise, 0.0f);
            return isDeep(spot, deep);
        }
        if (to.y <= deep && floor == -G_CM3D_F_INF) {
            return true;
        }
        from = to;
    }
}

bool isGap(const cXyz& edge, const cXyz& step) {
    cXyz spot = edge;
    dBgS_LinkLinChk line;
    for (f32 across = 0.0f; across < kJump; across += kStep) {
        spot += step;
        if (isBlocked(edge, spot, line)) {
            return false;
        }
        if (edge.y - floorAt(spot, kJumpRise) <= kDrop) {
            return true;
        }
    }
    return false;
}

std::optional<Edge> find(cXyz here, s16 angle, f32 reach) {
    const cXyz step(cM_ssin(angle) * kStep, 0.0f, cM_scos(angle) * kStep);
    const bool isWolf = daPy_py_c::checkNowWolf();
    const bool canClimb =
        isWolf || !daAlink_c::checkRoomOnly() || Config::enhancements.agile_everywhere.value;
    const bool canJump = isWolf || !daAlink_c::checkNotAutoJumpStage();
    dBgS_LinkLinChk line;
    for (f32 distance = kStep; distance <= reach; distance += kStep) {
        const cXyz next = here + step;
        if (isBlocked(here - step * 0.5f, next, line)) {
            const bool canGrip = canClimb && std::abs(dBgS_GetNY(line)) <= kUpright &&
                                 dComIfG_Bgsp().GetWallCode(line) != kNoGrip;
            cXyz top = line.GetCross() + step;
            top.y = floorAt({top.x, here.y, top.z}, kClimb);
            if (!canGrip || top.y - here.y <= kRise ||
                isBlocked({here.x, top.y, here.z}, top, line))
            {
                return std::nullopt;
            }
            return Edge{Cue::Ledge, next, distance};
        }
        const f32 floor = floorAt(next, kRise);
        const f32 drop = here.y - floor;
        if (drop > kDrop) {
            const f32 safe = isWolf ? daAlinkHIO_wlDamFall_c0::m.mSmallDamageHeight :
                                      daAlinkHIO_damFall_c0::m.mSmallDmgHeight;
            const f32 deep = here.y + kJumpRise - safe * kMeter;
            const bool hurts = isDeep(next, deep) || isJumpHarmful(next, angle, deep);
            return Edge{hurts ? Cue::Danger : Cue::Drop, next, distance,
                        canJump && isGap(next, step)};
        }
        here.set(next.x, floor, next.z);
    }
    return std::nullopt;
}

}  // namespace

void tick() {
    const Clock::time_point now = Clock::now();
    if (!Config::accessibility.edges.value || now < s_nextLook || !places::hasControl()) {
        return;
    }
    daPy_py_c& player = *daPy_getPlayerActorClass();
    if (player.speedF < kSlowest || player.checkPlayerFly() || player.checkRide() ||
        player.checkMagneBootsOn() || dComIfGp_checkPlayerStatus0(0, kCrawling))
    {
        return;
    }
    const f32 ahead = kBeside + player.speedF * kFramesAhead;
    f32 wait = kLook;
    for (const int side : {0x4000, -0x4000, 0}) {
        const f32 reach = side ? kBeside : ahead;
        const auto edge =
            find(player.current.pos, static_cast<s16>(player.current.angle.y + side), reach);
        if (!edge || (side && edge->cue == Cue::Ledge)) {
            continue;
        }
        const f32 far = side ? 1.0f : edge->distance / reach;
        const f32 volume = std::lerp(kLoudest, kQuietest, far);
        const s16 turn = places::turnTo({.position = edge->position});
        cues::play(edge->cue, volume, turn);
        if (edge->isGap && !side) {
            cues::play(Cue::Gap, volume, turn);
        }
        wait = std::lerp(kQuickest, kLongest, far);
    }
    s_nextLook = now + std::chrono::milliseconds(std::lround(wait));
}

}  // namespace cr::accessibility::edges
