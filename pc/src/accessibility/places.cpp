#include "places.hpp"

#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"
#include "cr/debug/dev/warp_targets.hpp"

#include "SSystem/SComponent/c_lib.h"
#include "SSystem/SComponent/c_m3d_g_lin.h"
#include "SSystem/SComponent/c_m3d_g_tri.h"
#include "d/actor/d_a_player.h"
#include "d/actor/d_a_scene_exit.h"
#include "d/actor/d_a_scene_exit2.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_w_kcol.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_camera_mng.h"
#include "f_op/f_op_overlap_mng.h"
#include "f_pc/f_pc_name.h"

#include "actors.hpp"
#include "ground.hpp"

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
constexpr size_t kDungeonStageLength = 6;
constexpr f32 kMergeDist = 70.0f;
constexpr f32 kEntranceDist = 70.0f;
constexpr f32 kSurfaceDepth = 5.0f;
constexpr f32 kUnitsPerMeter = 100.0f;
constexpr f32 kMaxCrawlLength = 300.0f;

constexpr const char* kDirections[] = {"ahead",  "ahead left",   "left",  "behind left",
                                       "behind", "behind right", "right", "ahead right"};

struct WallType {
    int code;
    Cue cue;
    std::array<const char*, 2> names;
};

constexpr WallType kWallTypes[] = {
    {1, Cue::Wall, {"Climbing wall going up", "Climbing wall going down"}},
    {4, Cue::Ladder, {"Ladder going up", "Ladder going down"}},
    {5, Cue::Ladder, {"Ladder going up", "Ladder going down"}},
    {6, Cue::Crawl, {"Crawlspace"}},
};

struct Surface {
    Place place;
    std::array<const char*, 2> names = {"Exit"};
    cXyz normal;
    cM3dGAab bounds;
    std::vector<cM3dGTri> triangles;
};

using ActorSearch = std::pair<const cXyz&, std::vector<Place>&>;

struct Room {
    fpc_ProcID id = fpcM_ERROR_PROCESS_ID_e;
    std::vector<Surface> surfaces;
};

std::array<Room, kRoomCount> s_rooms;
u64 s_nextId = 1ull << 32;

std::string stageName(const char* stage) {
    const char* known = dev::warptargets::StageName(stage);
    std::string name = known ? known : "";
    if (std::string_view(stage).starts_with("D_MN") && std::strlen(stage) > kDungeonStageLength) {
        const size_t boss = name.find(": ");
        name.resize(boss != std::string::npos ? boss : 0);
    }
    return name;
}

const char* exitStageName(int room, int number) {
    const stage_scls_info_dummy_class* exits =
        room < 0 ? dComIfGp_getStageSclsInfo() :
                   dComIfGp_roomControl_getStatusRoomDt(room)->getSclsInfo();
    return exits && number < exits->num ? exits->m_entries[number].mStage : nullptr;
}

bool mergeSurface(Surface& surface, const Surface& other) {
    cM3dGAab expanded = surface.bounds;
    expanded.PlusR(kMergeDist);
    if (other.place.cue != surface.place.cue || other.place.stage != surface.place.stage ||
        !expanded.Cross(&other.bounds) ||
        (surface.place.cue != Cue::Ladder && other.normal.inprod(surface.normal) <= 0.0f))
    {
        return false;
    }
    surface.normal += other.normal;
    surface.bounds.SetMinMax(other.bounds);
    std::ranges::copy(other.triangles, std::back_inserter(surface.triangles));
    return true;
}

std::vector<Surface> loadSurfaces(int room) {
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
    std::vector<Surface> surfaces;
    for (int index = 1; index < end - first; index++) {
        dBgPc code;
        collision.getPolyCode(index, &code);
        const cM3dGPla plane = collision.GetTriPla(index);
        const WallType* wallType =
            std::ranges::find(kWallTypes, code.getWallCode(), &WallType::code);
        const bool isWall =
            wallType != std::end(kWallTypes) && ground::isVerticalWall(plane.mNormal.y);
        cXyz corners[3];
        if ((!isWall && code.getExit() == kNoExit) ||
            !collision.GetTriPnt(index, &corners[0], &corners[1], &corners[2]))
        {
            continue;
        }
        Surface surface;
        if (isWall) {
            surface.place.cue = wallType->cue;
            surface.names = wallType->names;
        } else {
            surface.place.stage = exitStageName(room, code.getExit());
        }
        surface.normal =
            plane.mNormal * (corners[1] - corners[0]).outprod(corners[2] - corners[0]).abs();
        surface.bounds.ClearForMinMax();
        for (cXyz& corner : corners) {
            surface.bounds.SetMinMax(corner);
            corner -= plane.mNormal * kSurfaceDepth;
        }
        surface.triangles.emplace_back().set(&corners[0], &corners[1], &corners[2], &plane.mNormal);
        while (std::erase_if(surfaces,
                             [&](const Surface& other) { return mergeSurface(surface, other); }))
        {
        }
        surfaces.push_back(std::move(surface));
    }
    return surfaces;
}

cXyz closestPoint(const cXyz& from, std::span<const cM3dGTri> triangles) {
    cXyz nearest = triangles[0].mA;
    const auto tryPoint = [&](const cXyz& point) {
        if (from.abs2(point) < from.abs2(nearest)) {
            nearest = point;
        }
    };
    for (const cM3dGTri& triangle : triangles) {
        const cXyz mirrored = from - triangle.mNormal * (2.0f * triangle.getSignedLenPos(&from));
        const cM3dGLin line(from, mirrored);
        cXyz inside;
        if (triangle.cross(&line, &inside, true, true)) {
            tryPoint(inside);
        }
        const cXyz corners[] = {triangle.mA, triangle.mB, triangle.mC};
        for (int index = 0; index < 3; index++) {
            const cXyz side = corners[(index + 1) % 3] - corners[index];
            const f32 part = (from - corners[index]).inprod(side) / side.abs2();
            tryPoint(corners[index] + side * std::clamp(part, 0.0f, 1.0f));
        }
    }
    return nearest;
}

bool isCrawlEntrance(const cM3dGTri& crawl) {
    const cXyz front =
        (cXyz(crawl.mA) + crawl.mB + crawl.mC) / 3.0f + cXyz(crawl.mNormal) * kEntranceDist;
    dBgS_LinkGndChk ground;
    ground.SetPos(&front);
    return dComIfG_Bgsp().GroundCross(&ground) != -G_CM3D_F_INF &&
           dComIfG_Bgsp().GetExitId(ground) == kNoExit;
}

int addActor(void* process, void* data) {
    fopAc_ac_c& actor = *static_cast<fopAc_ac_c*>(process);
    auto& [from, places] = *static_cast<ActorSearch*>(data);
    cXyz position = actor.current.pos;
    if (const ActorInfo* info = findActorInfo(actor)) {
        const s8 room = fopAcM_GetRoomNo(&actor);
        if (info->cue == Cue::Enemy && actor.eyePos != actor.attention_info.position &&
            actor.eyePos.abs2(from) < position.abs2(from))
        {
            position = actor.eyePos;
        }
        position.y = std::clamp(from.y, position.y - info->depthBelow, position.y);
        places.push_back(
            {fopAcM_GetID(&actor), info->cue, position, actorName(actor, *info), nullptr,
             isInactive(actor, *info), isInBoomerangRange(actor), info->brokenText,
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
    const char* stage = exitStageName(fopAcM_GetRoomNo(&actor), fopAcM_GetParamBit(&actor, 0, 8));
    places.push_back({fopAcM_GetID(&actor), Cue::Exit, position, "Exit", stage});
    return 1;
}

std::vector<Place> findPlacesFrom(const cXyz& from) {
    std::vector<Place> places;
    ActorSearch search{from, places};
    fopAcIt_Executor(addActor, &search);
    for (int number = 0; number < kRoomCount; number++) {
        Room& room = s_rooms[number];
        const bool isReady = dComIfGp_roomControl_checkStatusFlag(number, kCollisionReady) != 0;
        const fpc_ProcID id =
            isReady ? dStage_roomControl_c::getStatusProcID(number) : fpcM_ERROR_PROCESS_ID_e;
        if (room.id != id) {
            room = {id, isReady ? loadSurfaces(number) : std::vector<Surface>()};
        }
        for (Surface& surface : room.surfaces) {
            Place& place = surface.place;
            const bool isClimb = place.cue == Cue::Ladder || place.cue == Cue::Wall;
            if ((isClimb && daPy_py_c::checkNowWolf()) ||
                (place.cue == Cue::Crawl && !isCrawlEntrance(surface.triangles[0])))
            {
                continue;
            }
            const bool isAbove =
                isClimb && from.y > (surface.bounds.GetMinY() + surface.bounds.GetMaxY()) / 2.0f;
            if (!place.id) {
                place.id = s_nextId++;
            }
            place.name = surface.names[isAbove];
            place.position = closestPoint(from, surface.triangles);
            places.push_back(place);
        }
    }
    return places;
}

}  // namespace

std::string placeName(const Place& place) {
    const std::string destination = place.stage ? stageName(place.stage) : "";
    if (destination.empty()) {
        return place.name;
    }
    const bool isHere = destination == stageName(dComIfGp_getStartStageName());
    return place.name + std::string(isHere ? " to another part of " : " to ") + destination;
}

s16 cameraAngleTo(const cXyz& position) {
    camera_class* camera = dComIfGp_getCamera(0);
    const s16 view = cLib_targetAngleY(fopCamM_GetEye_p(camera), fopCamM_GetCenter_p(camera));
    const s16 angle = cLib_targetAngleY(&dComIfGp_getPlayer(0)->current.pos, &position);
    const s16 turn = static_cast<s16>(angle - view);
    return Config::input.invert_x ? static_cast<s16>(-turn) : turn;
}

std::string describePlace(const Place& place) {
    const f32 distance = place.position.abs(dComIfGp_getPlayer(0)->current.pos);
    const int meters = static_cast<int>(std::lround(distance / kUnitsPerMeter));
    const char* direction =
        kDirections[static_cast<u16>(cameraAngleTo(place.position) + 0x1000) >> 13];
    return placeName(place) + ", " + std::to_string(meters) +
           (meters == 1 ? " meter, " : " meters, ") + direction;
}

bool hasControl() {
    return dComIfGp_getPlayer(0) && !dComIfGp_isPauseFlag() && !vdt::isPaused() &&
           !dComIfGp_event_runCheck() && !dComIfGp_isEnableNextStage() && !fopOvlpM_IsDoingReq();
}

std::vector<Place> findPlaces() {
    const cXyz& from = dComIfGp_getPlayer(0)->current.pos;
    std::vector<Place> places = findPlacesFrom(from);
    std::vector<Place*> entrances(places.size());
    for (Place& crawl : places) {
        const auto fromCrawl =
            crawl.cue == Cue::Crawl ? findPlacesFrom(crawl.position) : std::vector<Place>();
        for (size_t i = 0; i < fromCrawl.size(); i++) {
            if (fromCrawl[i].cue == Cue::Exit &&
                fromCrawl[i].position.abs(crawl.position) < kMaxCrawlLength)
            {
                Place& entrance = *(entrances[i] = entrances[i] ? entrances[i] : &crawl);
                entrance.stage = places[i].stage;
                places[i].isInactive = true;
                crawl.isInactive = &entrance != &crawl;
                if (crawl.position.abs2(from) < entrance.position.abs2(from)) {
                    entrance.position = crawl.position;
                }
            }
        }
    }
    return places;
}

std::vector<Climb> findClimbs(const cXyz& from, f32 range) {
    std::vector<Climb> climbs;
    if (daPy_py_c::checkNowWolf()) {
        return climbs;
    }
    cM3dGAab searchBox;
    searchBox.Set(&from, &from);
    searchBox.PlusR(range);
    for (const Room& room : s_rooms) {
        for (const Surface& surface : room.surfaces) {
            const bool isLadder = surface.place.cue == Cue::Ladder;
            if ((!isLadder && surface.place.cue != Cue::Wall) || !searchBox.Cross(&surface.bounds))
            {
                continue;
            }
            const cXyz middle = (surface.bounds.mMin + surface.bounds.mMax) * 0.5f;
            for (const cM3dGTri& triangle : surface.triangles) {
                climbs.push_back({isLadder ? middle : closestPoint(from, {&triangle, 1}),
                                  triangle.mNormal, surface.bounds.GetMinY(),
                                  surface.bounds.GetMaxY(), surface.names});
            }
        }
    }
    return climbs;
}

}  // namespace cr::accessibility::places
