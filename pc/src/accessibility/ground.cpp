#include "ground.hpp"

#include "cr/core/config/config.hpp"

#include "SSystem/SComponent/c_bg_w.h"
#include "d/actor/d_a_alink.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_roof_chk.h"
#include "d/d_bg_s_wtr_chk.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "f_op/f_op_actor_mng.h"

#include <algorithm>
#include <cmath>

namespace cr::accessibility::ground {
namespace {

constexpr f32 kSwimDepth = 140.0f;
constexpr f32 kMaxVerticalNormalY = 0.05f;
constexpr f32 kSwimStepHeight = 35.0f;
constexpr int kAlwaysSlides = 1;
constexpr int kHoldsFeet = 2;
constexpr int kNoFloor = 4;
constexpr int kHangOnly = 6;
constexpr int kNeverSlides = 8;
constexpr int kLongFall = 10;
constexpr int kNoLedgeGrab = 2;

bool canGrabLedge(const cXyz& feet, const cXyz& wall, const cXyz& normal) {
    dBgS& collision = dComIfG_Bgsp();
    const auto& wallHang = daAlinkHIO_wallHang_c0::m;
    const f32 hangHeight = feet.y + wallHang.jump_hang_height;
    const auto floorAt = [&](const cXyz& spot, dBgS_LinkGndChk& ground) {
        const cXyz above(spot.x, hangHeight, spot.z);
        ground.SetPos(&above);
        return collision.GroundCross(&ground);
    };
    dBgS_LinkGndChk lip;
    dBgS_LinkGndChk other;
    const f32 top = floorAt(wall - normal * 1.5f, lip);
    if (top == -G_CM3D_F_INF) {
        return false;
    }
    if (top - getFloorHeight({wall.x + normal.x, top, wall.z + normal.z}) <
        wallHang.auto_walk_height)
    {
        return true;
    }
    dBgS_LinkLinChk line;
    if (top < feet.y || !cBgW_CheckBGround(dBgS_GetNY(lip)) ||
        std::abs(floorAt(wall - normal * 7.5f, other) - top) >= wallHang.auto_walk_height ||
        (collision.GetGroundCode(lip) != kHangOnly &&
         isBlocked(wall + normal * 10.0f, wall - normal * 36.5f, top + wallHang.auto_walk_height,
                   line)))
    {
        return false;
    }
    if (isBlocked(feet, wall - normal * 50.0f, hangHeight, line)) {
        cM3dGPla behind;
        collision.GetTriPla(line, &behind);
        if (floorAt(line.GetCross() + behind.mNormal * 25.0f, other) <=
                feet.y + wallHang.auto_walk_height ||
            !cBgW_CheckBGround(dBgS_GetNY(other)))
        {
            return false;
        }
    }
    dBgS_LinkRoofChk roof;
    roof.SetPos(feet);
    return collision.RoofChk(&roof) > hangHeight + 10.0f;
}

}  // namespace

f32 getFloorHeight(const cXyz& position) {
    dBgS_LinkGndChk ground;
    ground.SetPos(&position);
    dBgS& collision = dComIfG_Bgsp();
    const f32 floor = collision.GroundCross(&ground);
    const int code = floor == -G_CM3D_F_INF ? kNoFloor : collision.GetGroundCode(ground);
    if (code == kNoFloor || code == kLongFall ||
        (collision.GetPolyAtt0(ground) == 3 && collision.GetPolyAtt1(ground) == 2) ||
        (dKy_pol_argument_get(&ground) & 0x80))
    {
        return -G_CM3D_F_INF;
    }
    cXyz bottom(position.x, floor, position.z);
    dBgS_WtrChk water;
    water.Set(bottom, position.y + kSwimDepth);
    if (!collision.WaterChk(&water)) {
        return floor;
    }
    const f32 surface = water.GetHeight();
    const bool isDeep = surface - floor > kSwimDepth;
    const bool isFreezing =
        isDeep && collision.GetRoomId(ground) == 0 && daAlink_c::checkStageName("F_SP114");
    if (isFreezing || collision.GetPolyAtt0(water) == 6 || (dKy_pol_argument_get(&water) & 0x80)) {
        return -G_CM3D_F_INF;
    }
    return isDeep ? surface : floor;
}

bool isBlocked(const cXyz& from, const cXyz& to, f32 height, dBgS_LinkLinChk& line) {
    const cXyz start(from.x, height, from.z);
    const cXyz end(to.x, height, to.z);
    line.Set(&start, &end, nullptr);
    return dComIfG_Bgsp().LineCross(&line);
}

bool isSlippery(const cBgS_PolyInfo& face) {
    dBgS& collision = dComIfG_Bgsp();
    daAlink_c* link = daAlink_getAlinkActorClass();
    const int special = collision.GetSpecialCode(face);
    const bool holdsFeet =
        special == kHoldsFeet || (special == dBgW_SPCODE_HEAVY_SNOW && !link->checkWolf());
    const bool isLoose = special == dBgW_SPCODE_LIGHT_SNOW && !link->checkWolf() &&
                         dBgS_GetNY(face) < cM_scos(link->field_0x3122);
    return isLoose ||
           (collision.GetGroundCode(face) != kNeverSlides &&
            (special == kAlwaysSlides || (!holdsFeet && dBgS_GetNY(face) < link->getSlideLimit())));
}

bool isVerticalWall(f32 normalY) {
    return std::abs(normalY) <= kMaxVerticalNormalY;
}

bool canClimbTo(const cXyz& from, const cXyz& to) {
    const f32 rise = to.y - from.y;
    if (rise <= kSwimStepHeight) {
        return true;
    }
    dBgS_LinkLinChk line;
    const bool isWall = isBlocked(from, to, from.y + kKneeHeight, line) &&
                        (isVerticalWall(dBgS_GetNY(line)) || isSlippery(line));
    cM3dGPla wall;
    cXyz feet = from;
    cXyz face = from;
    cXyz top = to;
    if (isWall) {
        dComIfG_Bgsp().GetTriPla(line, &wall);
        const cXyz start(from.x, line.GetCross().y, from.z);
        const f32 distance = wall.getSignedLenPos(&start);
        feet = line.GetCross() + (start - line.GetCross()) * std::min(1.0f, kStandDist / distance);
        face = feet - wall.mNormal * std::min(distance, kStandDist);
        feet.y = getFloorHeight(feet);
        top = face - wall.mNormal * 7.5f;
    }
    top.y = to.y + kChestHeight;
    dBgS_LinkGndChk ground;
    ground.SetPos(&top);
    if ((isWall && dComIfG_Bgsp().GetWallCode(line) == kNoLedgeGrab) ||
        (dComIfG_Bgsp().GroundCross(&ground) > to.y - kStepHeight && isSlippery(ground)))
    {
        return false;
    }
    const f32 knee = feet.y - kKneeHeight;
    const bool isWet = fopAcM_wt_c::waterCheck(&feet);
    if (to.y - feet.y > daAlinkHIO_wallHang_c0::m.jump_hang_height ||
        getFloorHeight({feet.x, knee, feet.z}) > knee ||
        (isWet && fopAcM_wt_c::getWaterY() - feet.y > kChestHeight))
    {
        return false;
    }
    if (!isWall || !isVerticalWall(dBgS_GetNY(line))) {
        return rise <= (isWall ? kStepHeight : kSameFloorHeight);
    }
    const bool canClimb = daPy_py_c::checkNowWolf() || !daAlink_c::checkRoomOnly() ||
                          Config::enhancements.agile_everywhere.value;
    return canGrabLedge(feet, face, wall.mNormal) &&
           (rise <= kStepHeight || (canClimb && getFloorHeight(top) >= to.y - kStepHeight));
}

}  // namespace cr::accessibility::ground
