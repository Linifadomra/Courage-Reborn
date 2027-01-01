#include "places.hpp"

#include "SSystem/SComponent/c_lib.h"
#include "SSystem/SComponent/c_m3d_g_lin.h"
#include "SSystem/SComponent/c_m3d_g_tri.h"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_player.h"
#include "d/actor/d_a_scene_exit.h"
#include "d/actor/d_a_scene_exit2.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_wtr_chk.h"
#include "d/d_bg_w_kcol.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_camera_mng.h"
#include "f_op/f_op_overlap_mng.h"
#include "f_pc/f_pc_name.h"

#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"
#include "cr/debug/dev/warp_targets.hpp"
#include "things.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <span>
#include <string_view>
#include <utility>

namespace cr::accessibility::places {
namespace {

constexpr int kRoomCount = 64;
constexpr u8 kCollisionReady = 0x10;
constexpr int kNoExit = 0x3F;
constexpr size_t kDungeonLength = 6;
constexpr f32 kUpright = 0.05f;
constexpr f32 kGap = 70.0f;
constexpr f32 kDepth = 5.0f;
constexpr f32 kMeter = 100.0f;
constexpr f32 kSwimDepth = 140.0f;
constexpr f32 kTunnel = 300.0f;
constexpr int kAlwaysSlides = 1;
constexpr int kHoldsFeet = 2;
constexpr int kNeverSlides = 8;

constexpr const char* kDirections[] = {"ahead",  "ahead left",   "left",  "behind left",
                                       "behind", "behind right", "right", "ahead right"};

struct Wall {
    int code;
    Cue cue;
    std::array<const char*, 2> names;
};

constexpr Wall kWalls[] = {
    {1, Cue::Wall, {"Climbing wall going up", "Climbing wall going down"}},
    {4, Cue::Ladder, {"Ladder going up", "Ladder going down"}},
    {5, Cue::Ladder, {"Ladder going up", "Ladder going down"}},
    {6, Cue::Crawl, {"Crawlspace"}},
};

struct Way {
    Place place;
    std::array<const char*, 2> names = {"Exit"};
    cXyz face;
    cM3dGAab box;
    std::vector<cM3dGTri> triangles;
};

using Search = std::pair<const cXyz&, std::vector<Place>&>;

struct Room {
    fpc_ProcID id = fpcM_ERROR_PROCESS_ID_e;
    std::vector<Way> ways;
};

std::array<Room, kRoomCount> s_rooms;
u64 s_nextId = 1ull << 32;

std::string stageName(const char* stage) {
    const char* known = dev::warptargets::StageName(stage);
    std::string name = known ? known : "";
    if (std::string_view(stage).starts_with("D_MN") && std::strlen(stage) > kDungeonLength) {
        const size_t boss = name.find(": ");
        name.resize(boss != std::string::npos ? boss : 0);
    }
    return name;
}

const char* exitStage(int room, int number) {
    const stage_scls_info_dummy_class* exits =
        room < 0 ? dComIfGp_getStageSclsInfo() :
                   dComIfGp_roomControl_getStatusRoomDt(room)->getSclsInfo();
    return exits && number < exits->num ? exits->m_entries[number].mStage : nullptr;
}

bool join(Way& way, const Way& other) {
    cM3dGAab around = way.box;
    around.PlusR(kGap);
    if (other.place.cue != way.place.cue || other.place.stage != way.place.stage ||
        !around.Cross(&other.box) ||
        (way.place.cue != Cue::Ladder && other.face.inprod(way.face) <= 0.0f))
    {
        return false;
    }
    way.face += other.face;
    way.box.SetMinMax(other.box);
    std::ranges::copy(other.triangles, std::back_inserter(way.triangles));
    return true;
}

std::vector<Way> readRoom(int room) {
    const char* archive = dComIfG_getRoomArcName(room);
    auto* header = static_cast<KC_Header*>(dComIfG_getStageRes(archive, "room.kcl"));
    void* codes = dComIfG_getStageRes(archive, "room.plc");
    if (!header || !codes) {
        return {};
    }
    dBgWKCol collision;
    collision.create(header, codes);
    const KC_PrismData* first = header->m_prism_data;
    const KC_PrismData* end = header->m_block_data;
    std::vector<Way> ways;
    for (int index = 1; index < end - first; index++) {
        dBgPc code;
        collision.getPolyCode(index, &code);
        const cM3dGPla plane = collision.GetTriPla(index);
        const Wall* wall = std::ranges::find(kWalls, code.getWallCode(), &Wall::code);
        const bool isWall = wall != std::end(kWalls) && std::abs(plane.mNormal.y) <= kUpright;
        cXyz corners[3];
        if ((!isWall && code.getExit() == kNoExit) ||
            !collision.GetTriPnt(index, &corners[0], &corners[1], &corners[2]))
        {
            continue;
        }
        Way way;
        if (isWall) {
            way.place.cue = wall->cue;
            way.names = wall->names;
        } else {
            way.place.stage = exitStage(room, code.getExit());
        }
        way.face = plane.mNormal * (corners[1] - corners[0]).outprod(corners[2] - corners[0]).abs();
        way.box.ClearForMinMax();
        for (cXyz& corner : corners) {
            way.box.SetMinMax(corner);
            corner -= plane.mNormal * kDepth;
        }
        way.triangles.emplace_back().set(&corners[0], &corners[1], &corners[2], &plane.mNormal);
        while (std::erase_if(ways, [&](const Way& other) { return join(way, other); })) {
        }
        ways.push_back(std::move(way));
    }
    return ways;
}

cXyz closest(const cXyz& from, std::span<const cM3dGTri> triangles) {
    cXyz nearest = triangles[0].mA;
    const auto take = [&](const cXyz& point) {
        if (from.abs2(point) < from.abs2(nearest)) {
            nearest = point;
        }
    };
    for (const cM3dGTri& triangle : triangles) {
        const cXyz mirrored = from - triangle.mNormal * (2.0f * triangle.getSignedLenPos(&from));
        const cM3dGLin line(from, mirrored);
        cXyz inside;
        if (triangle.cross(&line, &inside, true, true)) {
            take(inside);
        }
        const cXyz corners[] = {triangle.mA, triangle.mB, triangle.mC};
        for (int index = 0; index < 3; index++) {
            const cXyz side = corners[(index + 1) % 3] - corners[index];
            const f32 part = (from - corners[index]).inprod(side) / side.abs2();
            take(corners[index] + side * std::clamp(part, 0.0f, 1.0f));
        }
    }
    return nearest;
}

bool isOutside(const cM3dGTri& mouth) {
    const cXyz front = (cXyz(mouth.mA) + mouth.mB + mouth.mC) / 3.0f + cXyz(mouth.mNormal) * kGap;
    dBgS_LinkGndChk ground;
    ground.SetPos(&front);
    return dComIfG_Bgsp().GroundCross(&ground) != -G_CM3D_F_INF &&
           dComIfG_Bgsp().GetExitId(ground) == kNoExit;
}

int addActor(void* process, void* data) {
    fopAc_ac_c& actor = *static_cast<fopAc_ac_c*>(process);
    auto& [from, places] = *static_cast<Search*>(data);
    cXyz position = actor.current.pos;
    if (const Thing* thing = findThing(actor)) {
        const s8 room = fopAcM_GetRoomNo(&actor);
        if (thing->cue == Cue::Enemy && actor.eyePos != actor.attention_info.position &&
            actor.eyePos.abs2(from) < position.abs2(from))
        {
            position = actor.eyePos;
        }
        position.y = std::clamp(from.y, position.y - thing->drop, position.y);
        places.push_back(
            {fopAcM_GetID(&actor), thing->cue, position, nameOf(actor, *thing), nullptr,
             isMissing(actor, *thing), isInReach(actor), thing->broken,
             room < 0 ? fpcM_ERROR_PROCESS_ID_e : dStage_roomControl_c::getStatusProcID(room)});
        return 1;
    }
    if (fpcM_IsCreating(fopAcM_GetID(&actor))) {
        return 1;
    }
    if (fopAcM_GetName(&actor) == fpcNm_SCENE_EXIT_e && static_cast<daScex_c&>(actor).checkWork()) {
        cXyz inside;
        mDoMtx_multVec(static_cast<daScex_c&>(actor).mMatrix, &from, &inside);
        inside.x = std::clamp(inside.x, -actor.scale.x, actor.scale.x);
        inside.y = std::clamp(inside.y, 0.0f, actor.scale.y);
        inside.z = std::clamp(inside.z, -actor.scale.z, actor.scale.z);
        cLib_offsetPos(&position, &actor.current.pos, actor.shape_angle.y, &inside);
    } else if (fopAcM_GetName(&actor) == fpcNm_SCENE_EXIT2_e) {
        const f32 radius = static_cast<daScExit_c&>(actor).mRadius;
        const cXyz center(actor.current.pos.x, from.y, actor.current.pos.z);
        position = center + (from - center) * (radius / std::max(from.abs(center), radius));
    } else {
        return 1;
    }
    const char* stage = exitStage(fopAcM_GetRoomNo(&actor), fopAcM_GetParamBit(&actor, 0, 8));
    places.push_back({fopAcM_GetID(&actor), Cue::Exit, position, "Exit", stage});
    return 1;
}

}  // namespace

std::string nameOf(const Place& place) {
    const std::string goal = place.stage ? stageName(place.stage) : "";
    if (goal.empty()) {
        return place.name;
    }
    const bool isHere = goal == stageName(dComIfGp_getStartStageName());
    return place.name + std::string(isHere ? " to another part of " : " to ") + goal;
}

s16 turnTo(const Place& place) {
    camera_class* camera = dComIfGp_getCamera(0);
    const s16 view = cLib_targetAngleY(fopCamM_GetEye_p(camera), fopCamM_GetCenter_p(camera));
    const s16 angle = cLib_targetAngleY(&dComIfGp_getPlayer(0)->current.pos, &place.position);
    const s16 turn = static_cast<s16>(angle - view);
    return Config::input.invert_x ? static_cast<s16>(-turn) : turn;
}

std::string describe(const Place& place) {
    const f32 distance = place.position.abs(dComIfGp_getPlayer(0)->current.pos);
    const int meters = static_cast<int>(std::lround(distance / kMeter));
    const char* direction = kDirections[static_cast<u16>(turnTo(place) + 0x1000) >> 13];
    return nameOf(place) + ", " + std::to_string(meters) +
           (meters == 1 ? " meter, " : " meters, ") + direction;
}

bool hasControl() {
    return dComIfGp_getPlayer(0) && !dComIfGp_isPauseFlag() && !vdt::isPaused() &&
           !dComIfGp_event_runCheck() && !dComIfGp_isEnableNextStage() && !fopOvlpM_IsDoingReq();
}

f32 floorBelow(const cXyz& position) {
    dBgS_LinkGndChk ground;
    ground.SetPos(&position);
    dBgS& collision = dComIfG_Bgsp();
    const f32 floor = collision.GroundCross(&ground);
    const int code = floor == -G_CM3D_F_INF ? 4 : collision.GetGroundCode(ground);
    if (code == 4 || code == 10 ||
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

namespace {

std::vector<Place> findFrom(const cXyz& from) {
    std::vector<Place> places;
    Search search{from, places};
    fopAcIt_Executor(addActor, &search);
    for (int number = 0; number < kRoomCount; number++) {
        Room& room = s_rooms[number];
        const bool isReady = dComIfGp_roomControl_checkStatusFlag(number, kCollisionReady) != 0;
        const fpc_ProcID id =
            isReady ? dStage_roomControl_c::getStatusProcID(number) : fpcM_ERROR_PROCESS_ID_e;
        if (room.id != id) {
            room = {id, isReady ? readRoom(number) : std::vector<Way>()};
        }
        for (Way& way : room.ways) {
            Place& place = way.place;
            const bool isClimb = place.cue == Cue::Ladder || place.cue == Cue::Wall;
            if ((isClimb && daPy_py_c::checkNowWolf()) ||
                (place.cue == Cue::Crawl && !isOutside(way.triangles[0])))
            {
                continue;
            }
            const bool isAbove = isClimb && from.y > (way.box.GetMinY() + way.box.GetMaxY()) / 2.0f;
            if (!place.id) {
                place.id = s_nextId++;
            }
            place.name = way.names[isAbove];
            place.position = closest(from, way.triangles);
            places.push_back(place);
        }
    }
    return places;
}

}  // namespace

std::vector<Place> find() {
    const cXyz& from = dComIfGp_getPlayer(0)->current.pos;
    std::vector<Place> places = findFrom(from);
    std::vector<Place*> holes(places.size());
    for (Place& mouth : places) {
        const auto seen = mouth.cue == Cue::Crawl ? findFrom(mouth.position) : std::vector<Place>();
        for (size_t i = 0; i < seen.size(); i++) {
            if (seen[i].cue == Cue::Exit && seen[i].position.abs(mouth.position) < kTunnel) {
                Place& hole = *(holes[i] = holes[i] ? holes[i] : &mouth);
                hole.stage = places[i].stage;
                places[i].isMissing = true;
                mouth.isMissing = &hole != &mouth;
                if (mouth.position.abs2(from) < hole.position.abs2(from)) {
                    hole.position = mouth.position;
                }
            }
        }
    }
    return places;
}

std::vector<Climb> climbsNear(const cXyz& from, f32 reach) {
    std::vector<Climb> climbs;
    if (daPy_py_c::checkNowWolf()) {
        return climbs;
    }
    cM3dGAab around;
    around.Set(&from, &from);
    around.PlusR(reach);
    for (const Room& room : s_rooms) {
        for (const Way& way : room.ways) {
            const bool isLadder = way.place.cue == Cue::Ladder;
            if ((!isLadder && way.place.cue != Cue::Wall) || !around.Cross(&way.box)) {
                continue;
            }
            const cXyz middle = (way.box.mMin + way.box.mMax) * 0.5f;
            for (const cM3dGTri& triangle : way.triangles) {
                climbs.push_back({isLadder ? middle : closest(from, {&triangle, 1}),
                                  triangle.mNormal, way.box.GetMinY(), way.box.GetMaxY(),
                                  way.names});
            }
        }
    }
    return climbs;
}

bool isSlide(const cBgS_PolyInfo& face) {
    dBgS& collision = dComIfG_Bgsp();
    daAlink_c* link = daAlink_getAlinkActorClass();
    const int special = collision.GetSpecialCode(face);
    const bool holdsFeet =
        special == kHoldsFeet || (special == dBgW_SPCODE_HEAVY_SNOW && !link->checkWolf());
    return collision.GetGroundCode(face) != kNeverSlides &&
           (special == kAlwaysSlides || (!holdsFeet && dBgS_GetNY(face) < link->getSlideLimit()));
}

}  // namespace cr::accessibility::places
