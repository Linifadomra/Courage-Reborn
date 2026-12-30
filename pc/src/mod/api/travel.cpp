#include "cr/mod/api/travel.hpp"

#include "cr/mod/api/stage.hpp"
#include "cr/mod/api/world_props.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/overrides.hpp"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_door_knob00.h"
#include "d/d_com_inf_game.h"
#include "d/d_stage.h"
#include "dolphin/dvd.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr std::size_t kMaxStageNameLength = 7;
        constexpr s16 kNoDoorMessage = -1;
        constexpr int kStandStartMode = 0;
        constexpr int kNoStartEvent = 0xFF;
        constexpr s16 kRestartPoint = -1;

        struct Destination {
            std::string stage;
            int room = 0;
            int layer = -1;
            int point = 0;
            std::optional<cXyz> position;
            s16 angle = 0;
        };

        struct UnlockedDoor {
            std::string modId;
            int exit;
            fpc_ProcID actorId;
            s16 message;
            stage_scls_info_class exitInfo;
        };

        std::vector<UnlockedDoor> sDoors;

        int checkRange(lua_State *L, const char *key, int fallback, int low, int high, const char *what) {
            lua_getfield(L, -1, key);
            const int value = lua_isnil(L, -1) ? fallback : luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            if (value < low || value > high)
                luaL_error(L, "%s: %s %d is out of range (%d..%d)", what, key, value, low, high);
            return value;
        }

        Destination checkDestination(lua_State *L, int index, const char *what) {
            luaL_checktype(L, index, LUA_TTABLE);
            lua_pushvalue(L, index);

            Destination destination;
            lua_getfield(L, -1, "stage");
            const char *stage = luaL_checkstring(L, -1);
            destination.stage = stage;
            lua_pop(L, 1);
            if (destination.stage.empty() || destination.stage.size() > kMaxStageNameLength)
                luaL_error(L, "%s: stage name must be 1 to %d characters", what, static_cast<int>(kMaxStageNameLength));
            if (!stageFilesExist(destination.stage))
                luaL_error(L, "%s: stage '%s' has no files", what, destination.stage.c_str());

            destination.room = checkRange(L, "room", 0, 0, 63, what);
            destination.layer = checkRange(L, "layer", -1, -1, 14, what);
            destination.point = checkRange(L, "point", 0, 0, 0xFF, what);
            destination.angle = static_cast<s16>(checkRange(L, "angle", 0, -0x8000, 0xFFFF, what));

            lua_getfield(L, -1, "pos");
            if (!lua_isnil(L, -1))
                destination.position = checkWorldPosition(L, lua_gettop(L), what);
            lua_pop(L, 2);
            return destination;
        }

        void applyDestination(const Destination &destination, int wipe, int wipeSpeed) {
            s16 point = static_cast<s16>(destination.point);
            u32 startParameters = 0;
            if (destination.position) {
                point = kRestartPoint;
                startParameters = daPy_py_c::setParamData(destination.room, kStandStartMode, kNoStartEvent, 0);
                dComIfGs_setRestartRoom(*destination.position, destination.angle, static_cast<s8>(destination.room));
            }
            dComIfGp_setNextStage(destination.stage.c_str(), point, static_cast<s8>(destination.room),
                                  static_cast<s8>(destination.layer), 0.0f, 0, destination.position ? 0 : 1,
                                  static_cast<s8>(wipe), 0, 1, wipeSpeed);
            dComIfGs_setRestartRoomParam(startParameters);
        }

        struct DoorSearch {
            int exit;
        };

        void *judgeDoor(void *candidate, void *context) {
            fopAc_ac_c *actor = static_cast<fopAc_ac_c *>(candidate);
            if (!fopAc_IsActor(actor) || fopAcM_GetName(actor) != fpcNm_KNOB20_e)
                return nullptr;
            const DoorSearch &search = *static_cast<const DoorSearch *>(context);
            return knob_param_c::getExitNo(actor) == search.exit ? actor : nullptr;
        }

        stage_scls_info_class *exitInfoOf(fopAc_ac_c *door, int exit) {
            const int room = fopAcM_GetRoomNo(door);
            if (room < 0 || room >= 64)
                return nullptr;
            dStage_roomDt_c *data = dComIfGp_roomControl_getStatusRoomDt(room);
            stage_scls_info_dummy_class *exits = data ? data->getSclsInfo() : nullptr;
            if (!exits || exit >= exits->num)
                return nullptr;
            stage_scls_info_class *entries = exits->m_entries;
            return &entries[exit];
        }

        void relock(const UnlockedDoor &door) {
            fopAc_ac_c *actor = fopAcM_SearchByID(door.actorId);
            if (!actor)
                return;
            actor->home.angle.x = door.message;
            if (stage_scls_info_class *info = exitInfoOf(actor, door.exit))
                *info = door.exitInfo;
        }

        void forgetGoneDoors() {
            std::erase_if(sDoors, [](const UnlockedDoor &door) { return !fopAcM_SearchByID(door.actorId); });
        }

        int refuse(lua_State *L, const char *reason) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, reason);
            return 2;
        }
    }

    bool stageFilesExist(std::string_view stage) {
        const StageDefinition *definition = StageManager::instance().findStage(stage);
        if (definition && !definition->arcPath.empty())
            return true;
        const std::string path = "/res/Stage/" + std::string(stage) + "/Stg_00.arc";
        return DVDConvertPathToEntrynum(path.c_str()) >= 0 || overrides::load(path) != nullptr;
    }

    int worldTravel(lua_State *L) {
        constexpr const char *what = "World.travel";
        const Destination destination = checkDestination(L, 1, what);
        lua_getfield(L, 1, "replace");
        const bool replace = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);

        if (!inPlayScene() || !dComIfGp_getPlayer(0))
            return refuse(L, "no stage is loaded");
        const bool pending = dComIfGp_isEnableNextStage() != 0;
        if (pending && !replace)
            return refuse(L, "a stage change is already pending");
        if (!pending && replace)
            return refuse(L, "no stage change is pending");

        int wipe = 0;
        if (replace) {
            wipe = dComIfGp_getNextStageWipe();
            dComIfGp_offEnableNextStage();
        }
        applyDestination(destination, wipe, 0);
        lua_pushboolean(L, 1);
        return 1;
    }

    int worldUnlockDoor(lua_State *L) {
        constexpr const char *what = "World.unlockDoor";
        const int exit = luaL_checkinteger(L, 1);
        if (exit < 0 || exit > 0x3F)
            luaL_error(L, "%s: exit %d is out of range (0..63)", what, exit);
        const Destination destination = checkDestination(L, 2, what);
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);
        if (!inPlayScene())
            return refuse(L, "no stage is loaded");

        forgetGoneDoors();
        for (const UnlockedDoor &door: sDoors) {
            if (door.exit == exit) {
                if (door.modId != owner)
                    return refuse(L, "another mod opened this door");
                lua_pushboolean(L, 1);
                return 1;
            }
        }

        DoorSearch search{exit};
        fopAc_ac_c *actor = static_cast<fopAc_ac_c *>(fopAcIt_Judge(judgeDoor, &search));
        if (!actor)
            return refuse(L, "this stage has no such door");
        stage_scls_info_class *info = exitInfoOf(actor, exit);
        if (!info)
            return refuse(L, "the door has no exit entry");

        sDoors.push_back({owner, exit, fopAcM_GetID(actor), actor->home.angle.x, *info});
        std::memset(info->mStage, 0, sizeof(info->mStage));
        std::memcpy(info->mStage, destination.stage.data(), destination.stage.size());
        info->mStart = static_cast<u8>(destination.point);
        info->mRoom = static_cast<s8>(destination.room);
        actor->home.angle.x = kNoDoorMessage;
        lua_pushboolean(L, 1);
        return 1;
    }

    int worldRelockDoor(lua_State *L) {
        const int exit = luaL_checkinteger(L, 1);
        const std::string &owner = activeModId();
        const auto door = std::find_if(sDoors.begin(), sDoors.end(), [&](const UnlockedDoor &candidate) {
            return candidate.exit == exit && candidate.modId == owner;
        });
        const bool found = door != sDoors.end();
        if (found) {
            relock(*door);
            sDoors.erase(door);
        }
        lua_pushboolean(L, found ? 1 : 0);
        return 1;
    }

    UnlockedDoorManager &UnlockedDoorManager::instance() {
        static UnlockedDoorManager sInstance;
        return sInstance;
    }

    void UnlockedDoorManager::onModUnload(std::string_view modId) {
        for (const UnlockedDoor &door: sDoors) {
            if (door.modId == modId)
                relock(door);
        }
        std::erase_if(sDoors, [modId](const UnlockedDoor &door) { return door.modId == modId; });
    }

    void UnlockedDoorManager::onShutdown() {
        sDoors.clear();
    }
}
