#include "spinner.hpp"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_spinner.h"
#include "d/actor/d_a_tag_sppath.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_pc/f_pc_name.h"

#include "../cues.hpp"
#include "../places.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#include <algorithm>
#include <cmath>

namespace cr::accessibility::aiming::spinner {
namespace {

constexpr s16 kJumpTurn = 0x3000;
constexpr f32 kJumpSpeed = 20.0f;
constexpr s16 kGlance = 0x3800;
constexpr f32 kTrackReach = 30.0f;
constexpr f32 kSpinnerMiddle = 42.5f;
constexpr f32 kGroundUp = 60.0f;
constexpr f32 kWallUp = 50.01f;
constexpr f32 kRideReach = 58.0f;
constexpr f32 kSpinReach = 100.0f;
constexpr f32 kSpinTime = 15.0f;
constexpr f32 kReaction = 6.0f;
constexpr f32 kSecond = 30.0f;
constexpr f32 kReadyWait = 3.0f;
constexpr f32 kVolume = 0.6f;

f32 s_canJump = 0.0f;

bool canLand(daTagSppath_c& tag, f32 later) {
    daAlink_c& link = *daAlink_getAlinkActorClass();
    daSpinner_c& spinner = *link.getSpinnerActor();
    const csXyz& angle = spinner.current.angle;
    const s16 toNext = cLib_targetAngleY(spinner.getPathNextPos(), &spinner.current.pos) - angle.y;
    const s16 way = angle.y + (toNext > 0 ? kJumpTurn : -kJumpTurn);
    const cXyz ride(cM_ssin(angle.y) * cM_scos(angle.x), -cM_ssin(angle.x),
                    cM_scos(angle.y) * cM_scos(angle.x));
    cXyz spot = spinner.current.pos + ride * (spinner.speedF * later), before, point, landing;
    spot.y += ride.y * spinner.speedF * DELTA_TIME;
    cXyz speed(spinner.speedF * cM_ssin(way), kJumpSpeed, spinner.speedF * cM_scos(way));
    dBgS_AcchCir side;
    side.SetWall(kWallUp, kRideReach);
    dBgS_LinkAcch body;
    body.Set(&spot, &before, &spinner, 1, &side, &speed, nullptr, nullptr);
    body.OnLineCheck();
    body.SetGrndNone();
    body.SetWaterNone();
    bool hasLeft = false;
    for (f32 time = 0.0f; time < kSecond; time += DELTA_TIME) {
        speed.y = std::max(speed.y + spinner.gravity * DELTA_TIME, spinner.maxFallSpeed);
        before = spot;
        spot += speed * DELTA_TIME;
        body.CrrPos(dComIfG_Bgsp());
        side.SetWallR(time + DELTA_TIME < kSpinTime ? kSpinReach : kRideReach);
        if (std::fmod(time, 1.0f) < DELTA_TIME) {
            const cXyz rider = link.current.pos;
            link.current.pos += spot - spinner.current.pos;
            dPath* nearest = nullptr;
            for (dPath* track = tag.mpInitPath; track;
                 track = dPath_GetNextRoomPath(track, fopAcM_GetRoomNo(&tag)))
            {
                tag.getNearPathPos(&point, track);
                if (!nearest || point.abs2(link.current.pos) < landing.abs2(link.current.pos)) {
                    nearest = track;
                    landing = point;
                }
            }
            link.current.pos = rider;
            const bool isTouching =
                landing.absXZ(spot) <= side.GetWallR() + kTrackReach &&
                std::abs(landing.y - spot.y - kSpinnerMiddle) <= tag.mHeight / 2 + kSpinnerMiddle;
            if (isTouching && (hasLeft || nearest != spinner.checkPathMoveNow())) {
                return nearest != spinner.checkPathMoveNow();
            }
            hasLeft |= !isTouching;
        }
        const cXyz above = spot + cXyz(0.0f, kGroundUp, 0.0f);
        link.mLinkLinChk.Set(&above, &spot, &link);
        if ((side.ChkWallHit() && std::abs(s16(way - side.GetWallAngleY())) > kGlance) ||
            dComIfG_Bgsp().LineCross(&link.mLinkLinChk))
        {
            return false;
        }
    }
    return false;
}

int considerTracks(void* process, void* data) {
    daTagSppath_c& tag = *static_cast<daTagSppath_c*>(process);
    if (fopAcM_GetName(&tag) == fpcNm_Tag_Sppath_e &&
        (tag.mSwNo1 == 0xFF || fopAcM_isSwitch(&tag, tag.mSwNo1)) &&
        (tag.mSwNo2 == 0xFF || !fopAcM_isSwitch(&tag, tag.mSwNo2)))
    {
        *static_cast<bool*>(data) |= canLand(tag, 0.0f) && canLand(tag, kReaction);
    }
    return 1;
}

}  // namespace

void tick() {
    daAlink_c* link = daAlink_getAlinkActorClass();
    bool canJump = false;
    if (Config::accessibility.aiming.value && places::hasControl() && DELTA_TIME > 0.0f &&
        link->checkSpinnerPathMove() && !link->getSpinnerActor()->reflectAccept())
    {
        fopAcIt_Executor(considerTracks, &canJump);
    }
    if (canJump && s_canJump < kSecond && std::fmod(s_canJump, kReadyWait) < DELTA_TIME) {
        cues::play(Cue::Ready, kVolume, 0);
    }
    s_canJump = canJump ? s_canJump + DELTA_TIME : 0.0f;
}

}  // namespace cr::accessibility::aiming::spinner
