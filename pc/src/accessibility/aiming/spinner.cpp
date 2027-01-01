#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_spinner.h"
#include "d/actor/d_a_tag_sppath.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_pc/f_pc_name.h"

#include "../cues.hpp"
#include "../places.hpp"

#include <algorithm>
#include <cmath>

namespace cr::accessibility::aiming::spinner {
namespace {

constexpr s16 kJumpAngle = 0x3000;
constexpr f32 kJumpSpeed = 20.0f;
constexpr s16 kMaxGlanceAngle = 0x3800;
constexpr f32 kTrackDist = 30.0f;
constexpr f32 kSpinnerCenterHeight = 42.5f;
constexpr f32 kGroundCheckHeight = 60.0f;
constexpr f32 kWallCheckHeight = 50.01f;
constexpr f32 kRideWallRadius = 58.0f;
constexpr f32 kSpinWallRadius = 100.0f;
constexpr f32 kSpinFrames = 15.0f;
constexpr f32 kReactionFrames = 6.0f;
constexpr f32 kFramesPerSecond = 30.0f;
constexpr f32 kCueIntervalFrames = 3.0f;

f32 s_canJumpFrames = 0.0f;

bool canReachTrack(daTagSppath_c& tag, f32 delay) {
    daAlink_c& link = *daAlink_getAlinkActorClass();
    daSpinner_c& spinner = *link.getSpinnerActor();
    const csXyz& angle = spinner.current.angle;
    const s16 toNext = cLib_targetAngleY(spinner.getPathNextPos(), &spinner.current.pos) - angle.y;
    const s16 jumpAngle = angle.y + (toNext > 0 ? kJumpAngle : -kJumpAngle);
    const cXyz direction(cM_ssin(angle.y) * cM_scos(angle.x), -cM_ssin(angle.x),
                         cM_scos(angle.y) * cM_scos(angle.x));
    cXyz position = spinner.current.pos + direction * (spinner.speedF * delay);
    position.y += direction.y * spinner.speedF * DELTA_TIME;
    cXyz speed(spinner.speedF * cM_ssin(jumpAngle), kJumpSpeed,
               spinner.speedF * cM_scos(jumpAngle));
    cXyz before;
    cXyz point;
    cXyz landing;
    dBgS_AcchCir side;
    side.SetWall(kWallCheckHeight, kRideWallRadius);
    dBgS_LinkAcch body;
    body.Set(&position, &before, &spinner, 1, &side, &speed, nullptr, nullptr);
    body.OnLineCheck();
    body.SetGrndNone();
    body.SetWaterNone();
    bool hasLeftTrack = false;
    for (f32 frame = 0.0f; frame < kFramesPerSecond; frame += DELTA_TIME) {
        speed.y = std::max(speed.y + spinner.gravity * DELTA_TIME, spinner.maxFallSpeed);
        before = position;
        position += speed * DELTA_TIME;
        body.CrrPos(dComIfG_Bgsp());
        side.SetWallR(frame + DELTA_TIME < kSpinFrames ? kSpinWallRadius : kRideWallRadius);
        if (std::fmod(frame, 1.0f) < DELTA_TIME) {
            const cXyz rider = link.current.pos;
            link.current.pos += position - spinner.current.pos;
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
            const bool isTouching = landing.absXZ(position) <= side.GetWallR() + kTrackDist &&
                                    std::abs(landing.y - position.y - kSpinnerCenterHeight) <=
                                        tag.mHeight / 2 + kSpinnerCenterHeight;
            if (isTouching && (hasLeftTrack || nearest != spinner.checkPathMoveNow())) {
                return nearest != spinner.checkPathMoveNow();
            }
            hasLeftTrack |= !isTouching;
        }
        const cXyz above = position + cXyz(0.0f, kGroundCheckHeight, 0.0f);
        link.mLinkLinChk.Set(&above, &position, &link);
        if ((side.ChkWallHit() &&
             std::abs(s16(jumpAngle - side.GetWallAngleY())) > kMaxGlanceAngle) ||
            dComIfG_Bgsp().LineCross(&link.mLinkLinChk))
        {
            return false;
        }
    }
    return false;
}

int checkTrack(void* process, void* data) {
    daTagSppath_c& tag = *static_cast<daTagSppath_c*>(process);
    if (fopAcM_GetName(&tag) == fpcNm_Tag_Sppath_e &&
        (tag.mSwNo1 == 0xFF || fopAcM_isSwitch(&tag, tag.mSwNo1)) &&
        (tag.mSwNo2 == 0xFF || !fopAcM_isSwitch(&tag, tag.mSwNo2)))
    {
        *static_cast<bool*>(data) |=
            canReachTrack(tag, 0.0f) && canReachTrack(tag, kReactionFrames);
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
        fopAcIt_Executor(checkTrack, &canJump);
    }
    if (canJump && s_canJumpFrames < kFramesPerSecond &&
        std::fmod(s_canJumpFrames, kCueIntervalFrames) < DELTA_TIME)
    {
        cues::play(Cue::Ready, cues::kVolume, 0);
    }
    s_canJumpFrames = canJump ? s_canJumpFrames + DELTA_TIME : 0.0f;
}

}  // namespace cr::accessibility::aiming::spinner
