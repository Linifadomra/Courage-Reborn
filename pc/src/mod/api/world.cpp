#include "cr/mod/game_api.hpp"

#include "cr/debug/dev/warp_targets.hpp"
#include "cr/interp/interp.hpp"
#include "cr/mod/api/cutscenes.hpp"
#include "cr/mod/api/event_state.hpp"
#include "cr/mod/api/exits.hpp"
#include "cr/mod/api/holds.hpp"
#include "cr/mod/api/stage.hpp"
#include "cr/mod/api/travel.hpp"
#include "cr/mod/api/world_labels.hpp"
#include "cr/mod/api/world_props.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/runtime.hpp"

#if CR_UI_CREACT
#include "cr/ui/overlay.hpp"
#endif

#include "SSystem/SComponent/c_m3d_g_pla.h"
#include "SSystem/SComponent/c_xyz.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_lin_chk.h"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "f_op/f_op_view.h"
#include "m_Do/m_Do_audio.h"
#include "m_Do/m_Do_lib.h"
#include "m_Do/m_Do_mtx.h"
#include "dolphin/dvd.h"
#include "rainfall/render/rf/renderer.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace cr::mod {
    void reloadAudio() {
        mDoAud_requestSoundReload();
    }

    bool reloadScene() {
        fopAc_ac_c *player = dComIfGp_getPlayer(0);
        daAlink_c *link = daAlink_getAlinkActorClass();
        if (!inPlayScene() || !player || !link || dComIfGp_isEnableNextStage())
            return false;

        dComIfGs_setTurnRestart(player->current.pos, player->shape_angle.y, fopAcM_GetRoomNo(player),
                                fopAcM_GetParam(player));
        if (const view_class *camera = reinterpret_cast<view_class *>(dComIfGp_getCamera(0))) {
            dComIfGs_getTurnRestart().setCameraEye(camera->lookat.eye);
            dComIfGs_getTurnRestart().setCameraCtr(camera->lookat.center);
            dComIfGs_getTurnRestart().setCameraUp(camera->lookat.up);
            dComIfGs_getTurnRestart().setCameraFvy(camera->fovy);
        }

        u32 lastMode = 0;
        link->setLastSceneMode(&lastMode);
        dSv_info_c *info = dComIfGs_getSaveInfo();
        info->getRestart().setLastSceneInfo(0.0f, lastMode, 0);
        dComIfGp_setSuppressWorldChangeOut(true);
        dComIfGp_setReloadResidentArchives(true);
        dComIfGp_setNextStage(dComIfGp_getStartStageName(), -2, dComIfGs_getTurnRestartRoomNo(), -1, 0.0f, 0, 0, 9, 0,
                              1, 0);
        info->getRestart().setLastSceneInfo(0.0f, lastMode, 0);
        return true;
    }

    namespace {
        constexpr std::size_t kMaxStageNameLength = 7;

        bool validStageName(std::string_view name) {
            return std::all_of(name.begin(), name.end(), [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
            });
        }

        bool stageExists(std::string_view name) {
            return api::StageManager::instance().hasStage(name) || api::stageFilesExist(name);
        }

        int currentStage(lua_State *L) {
            const char *stage = gameReady() ? dComIfGp_getStartStageName() : nullptr;
            if (stage && stage[0])
                lua_pushstring(L, stage);
            else
                lua_pushnil(L);
            return 1;
        }

        int currentLayer(lua_State *L) {
            if (!inPlayScene()) {
                lua_pushnil(L);
                return 1;
            }
            lua_pushinteger(L, dComIfG_play_c::getLayerNo(0));
            return 1;
        }

        int currentRoom(lua_State *L) {
            const int room = inPlayScene() ? dComIfGp_roomControl_getStayNo() : -1;
            if (room >= 0)
                lua_pushinteger(L, room);
            else
                lua_pushnil(L);
            return 1;
        }

        void setNumber(lua_State *L, const char *key, double value) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }

        void setVector(lua_State *L, const char *key, const cXyz &value) {
            lua_createtable(L, 0, 3);
            setNumber(L, "x", value.x);
            setNumber(L, "y", value.y);
            setNumber(L, "z", value.z);
            lua_setfield(L, -2, key);
        }

        void setSurface(lua_State *L, const cBgS_PolyInfo &poly) {
            dBgS &bg = dComIfG_Bgsp();
            setNumber(L, "att0", bg.GetPolyAtt0(poly));
            setNumber(L, "att1", bg.GetPolyAtt1(poly));
            setNumber(L, "ground_code", bg.GetGroundCode(poly));
            setNumber(L, "special_code", bg.GetSpecialCode(poly));
            setNumber(L, "sound", bg.GetMtrlSndId(poly));
            setNumber(L, "poly_room", bg.GetRoomId(poly));
            cM3dGPla plane;
            if (bg.GetTriPla(poly, &plane))
                setVector(L, "normal", *plane.GetNP());
        }

        int raycast(lua_State *L) {
            constexpr const char *what = "World.raycast";
            const cXyz from = api::checkWorldPosition(L, 1, what);
            const cXyz to = api::checkWorldPosition(L, 2, what);
            if (!inPlayScene()) {
                lua_pushnil(L);
                return 1;
            }
            dBgS_ObjLinChk line;
            line.Set(&from, &to, nullptr);
            if (!dComIfG_Bgsp().LineCross(&line)) {
                lua_pushnil(L);
                return 1;
            }
            const cXyz hit = line.GetCross();
            lua_createtable(L, 0, 12);
            setNumber(L, "x", hit.x);
            setNumber(L, "y", hit.y);
            setNumber(L, "z", hit.z);
            setNumber(L, "distance", (hit - from).abs());
            setSurface(L, line);
            return 1;
        }

        int ground(lua_State *L) {
            constexpr const char *what = "World.ground";
            const cXyz position = api::checkWorldPosition(L, 1, what);
            const double rise = luaL_optnumber(L, 2, 50.0);
            if (!std::isfinite(rise) || rise < 0.0 || rise > 10000.0)
                luaL_error(L, "%s: rise %g is out of range (0..10000)", what, rise);
            if (!inPlayScene()) {
                lua_pushnil(L);
                return 1;
            }
            dBgS_ObjGndChk check;
            const cXyz probe(position.x, position.y + static_cast<f32>(rise), position.z);
            check.SetPos(&probe);
            const f32 groundY = dComIfG_Bgsp().GroundCross(&check);
            if (groundY == -G_CM3D_F_INF) {
                lua_pushnil(L);
                return 1;
            }
            lua_createtable(L, 0, 9);
            setNumber(L, "y", groundY);
            setSurface(L, check);
            return 1;
        }

        int place(lua_State *L) {
            const char *stage = inPlayScene() ? dComIfGp_getStartStageName() : nullptr;
            if (!stage || !stage[0]) {
                lua_pushnil(L);
                return 1;
            }
            lua_createtable(L, 0, 14);
            lua_pushstring(L, stage);
            lua_setfield(L, -2, "stage");
            if (const char *name = cr::dev::warptargets::StageName(stage)) {
                lua_pushstring(L, name);
                lua_setfield(L, -2, "name");
            }
            setNumber(L, "room", dComIfGp_roomControl_getStayNo());
            setNumber(L, "layer", dComIfG_play_c::getLayerNo(0));
            setNumber(L, "start_room", dComIfGp_getStartStageRoomNo());
            setNumber(L, "start_point", dComIfGp_getStartStagePoint());
            setNumber(L, "start_layer", dComIfGp_getStartStageLayer());
            lua_pushboolean(L, dKy_darkworld_check() ? 1 : 0);
            lua_setfield(L, -2, "twilight");
            setNumber(L, "time", dComIfGs_getTime());
            setNumber(L, "hour", dKy_getdaytime_hour());
            setNumber(L, "minute", dKy_getdaytime_minute());
            lua_pushboolean(L, dKy_daynight_check() ? 1 : 0);
            lua_setfield(L, -2, "night");
            setNumber(L, "day", dComIfGs_getDate());
            return 1;
        }

        int warp(lua_State *L) {
            requireGameReady(L, "World.warp");
            std::size_t length = 0;
            const char *stage = luaL_checklstring(L, 1, &length);
            if (length == 0 || length > kMaxStageNameLength || !validStageName(std::string_view(stage, length)))
                luaL_error(L, "World.warp: stage name must be 1 to %d letters, digits or underscores",
                       static_cast<int>(kMaxStageNameLength));
            const int point = luaL_checkinteger(L, 2);
            const int room = luaL_checkinteger(L, 3);
            const int layer = luaL_optinteger(L, 4, -1);
            if (point < -32768 || point > 32767)
                luaL_error(L, "World.warp: point %d is out of range", point);
            if (room < -128 || room > 127)
                luaL_error(L, "World.warp: room %d is out of range", room);
            if (layer < -1 || layer > 14)
                luaL_error(L, "World.warp: layer %d is out of range (-1..14)", layer);
            if (!inPlayScene() || !dComIfGp_getPlayer(0))
                luaL_error(L, "World.warp: no stage is loaded");
            if (dComIfGp_isEnableNextStage())
                luaL_error(L, "World.warp: a stage change is already pending");
            if (!stageExists(std::string_view(stage, length)))
                luaL_error(L, "World.warp: stage '%s' does not exist", stage);

            dComIfGp_setNextStage(stage, static_cast<s16>(point), static_cast<s8>(room), static_cast<s8>(layer));
            return 0;
        }

        int project(lua_State *L) {
            Vec source;
            source.x = static_cast<f32>(luaL_checknumber(L, 1));
            source.y = static_cast<f32>(luaL_checknumber(L, 2));
            source.z = static_cast<f32>(luaL_checknumber(L, 3));

            view_class *view = gameReady() ? dComIfGd_getView() : nullptr;
            if (!view) {
                lua_pushnil(L);
                return 1;
            }

            Vec screen;
            mDoLib_project(&source, &screen);
            Vec viewSpace;
            cMtx_multVec(view->viewMtx, &source, &viewSpace);

            lua_pushnumber(L, screen.x);
            lua_pushnumber(L, screen.y);
            lua_pushnumber(L, screen.z);
            lua_pushboolean(L, viewSpace.z < 0.0f ? 1 : 0);
            return 4;
        }

        bool uiSize(float &width, float &height) {
            width = static_cast<float>(rainfall::renderer::getWindowWidth());
            height = static_cast<float>(rainfall::renderer::getWindowHeight());
#if CR_UI_CREACT
            if (const ui::SurfaceMetrics metrics = ui::overlay().metrics(); metrics.valid()) {
                width = static_cast<float>(metrics.logicalWidth);
                height = static_cast<float>(metrics.logicalHeight);
            }
#endif
            return width > 0.0f && height > 0.0f;
        }

        int toScreen(lua_State *L) {
            cXyz position;
            if (lua_istable(L, 1))
                position = api::checkWorldPosition(L, 1, "World.toScreen");
            else
                position.set(static_cast<f32>(luaL_checknumber(L, 1)), static_cast<f32>(luaL_checknumber(L, 2)),
                             static_cast<f32>(luaL_checknumber(L, 3)));

            view_class *view = inPlayScene() ? dComIfGd_getView() : nullptr;
            int viewportX = 0, viewportY = 0, viewportWidth = 0, viewportHeight = 0;
            rainfall::renderer::getViewport(&viewportX, &viewportY, &viewportWidth, &viewportHeight);
            const float windowWidth = static_cast<float>(rainfall::renderer::getWindowWidth());
            const float windowHeight = static_cast<float>(rainfall::renderer::getWindowHeight());
            float uiWidth = 0.0f, uiHeight = 0.0f;
            if (!view || viewportWidth <= 0 || viewportHeight <= 0 || windowWidth <= 0.0f || windowHeight <= 0.0f ||
                !uiSize(uiWidth, uiHeight)) {
                lua_pushnil(L);
                return 1;
            }

            Mtx44 projView;
            if (!cr::interp::drawnProjViewMtx(projView))
                std::memcpy(projView, view->projViewMtx, sizeof(projView));

            const auto row = [&](int index) {
                return projView[index][0] * position.x + projView[index][1] * position.y +
                       projView[index][2] * position.z + projView[index][3];
            };
            const float clipW = row(3);
            const bool inFront = clipW > 0.0f;
            const float depth = inFront ? clipW : 1.0f;
            float ndcX = row(0) / depth;
            const float ndcY = row(1) / depth;
            if (rainfall::renderer::isMirrorModeEnabled())
                ndcX = -ndcX;

            const float pixelX = static_cast<float>(viewportX) + (ndcX * 0.5f + 0.5f) * static_cast<float>(viewportWidth);
            const float pixelY = static_cast<float>(viewportY) + (0.5f - ndcY * 0.5f) * static_cast<float>(viewportHeight);
            const bool onScreen = std::fabs(ndcX) <= 1.0f && std::fabs(ndcY) <= 1.0f;

            lua_pushnumber(L, pixelX / windowWidth * uiWidth);
            lua_pushnumber(L, pixelY / windowHeight * uiHeight);
            lua_pushboolean(L, inFront && onScreen ? 1 : 0);
            return 3;
        }

        int viewport(lua_State *L) {
            view_port_class *port = gameReady() ? dComIfGd_getViewport() : nullptr;
            if (!port) {
                lua_pushnil(L);
                return 1;
            }
            lua_pushnumber(L, port->width);
            lua_pushnumber(L, port->height);
            return 2;
        }

        bool overlayVisible() {
#if CR_UI_CREACT
            return ui::overlay().visible();
#else
            return false;
#endif
        }

        int registerStage(lua_State *L) {
            const char *name = luaL_checkstring(L, 1);
            luaL_checktype(L, 2, LUA_TTABLE);

            std::string_view nameView(name);
            if (nameView.empty() || nameView.size() > kMaxStageNameLength || !validStageName(nameView)) {
                luaL_error(L, "World.register_stage: stage name must be 1 to %d alphanumeric characters",
                           static_cast<int>(kMaxStageNameLength));
            }

            api::StageDefinition def;
            def.name = name;
            def.modId = std::string(activeModId());

            lua_getfield(L, 2, "title");
            if (lua_isstring(L, -1)) def.title = lua_tostring(L, -1);
            lua_pop(L, 1);

            lua_getfield(L, 2, "path");
            if (lua_isstring(L, -1)) def.arcPath = lua_tostring(L, -1);
            lua_pop(L, 1);

            lua_getfield(L, 2, "dark_world");
            if (lua_isboolean(L, -1)) def.darkWorld = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);

            lua_getfield(L, 2, "default_camera");
            if (lua_isnumber(L, -1)) def.defaultCamera = static_cast<int>(lua_tointeger(L, -1));
            lua_pop(L, 1);

            lua_getfield(L, 2, "room_heaps");
            if (lua_istable(L, -1)) {
                lua_pushnil(L);
                while (lua_next(L, -2) != 0) {
                    if (lua_isnumber(L, -2) && lua_isnumber(L, -1)) {
                        int room = static_cast<int>(lua_tointeger(L, -2));
                        uint32_t size = static_cast<uint32_t>(lua_tointeger(L, -1));
                        def.roomHeaps[room] = size;
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);

            bool ok = api::StageManager::instance().registerStage(std::move(def));
            lua_pushboolean(L, ok ? 1 : 0);
            return 1;
        }

        int unregisterStage(lua_State *L) {
            const char *name = luaL_checkstring(L, 1);
            bool ok = api::StageManager::instance().unregisterStage(name);
            lua_pushboolean(L, ok ? 1 : 0);
            return 1;
        }

        int hasControl(lua_State *L) {
            const bool control = inPlayScene() && dComIfGp_getPlayer(0) && !dComIfGp_isPauseFlag() && !overlayVisible()
                                 &&
                                 !dComIfGp_event_runCheck() && !dComIfGp_isEnableNextStage();
            lua_pushboolean(L, control ? 1 : 0);
            return 1;
        }

        int eventRunning(lua_State *L) {
            const bool running = inPlayScene() && (dComIfGp_event_runCheck() || dComIfGp_isEnableNextStage());
            lua_pushboolean(L, running ? 1 : 0);
            return 1;
        }
    }

    int openCourageWorld(lua_State *L) {
        lua_createtable(L, 0, 26);
        lua::setFunction(L, "current_stage", currentStage);
        lua::setFunction(L, "current_layer", currentLayer);
        lua::setFunction(L, "current_room", currentRoom);
        lua::setFunction(L, "warp", warp);
        lua::setFunction(L, "project", project);
        lua::setFunction(L, "viewport", viewport);
        lua::setFunction(L, "has_control", hasControl);
        lua::setFunction(L, "eventRunning", eventRunning);
        lua::setFunction(L, "playCutscene", api::worldPlayCutscene);
        lua::setFunction(L, "cutscenePlaying", api::worldCutscenePlaying);
        lua::setFunction(L, "cutsceneFrame", api::worldCutsceneFrame);
        lua::setFunction(L, "freezeCutscene", api::worldFreezeCutscene);
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "cutsceneTrim");
        lua::setFunction(L, "eventState", api::worldEventState);
        lua::setFunction(L, "endEvent", api::worldEndEvent);
        lua::setFunction(L, "register_stage", registerStage);
        lua::setFunction(L, "unregister_stage", unregisterStage);
        lua::setFunction(L, "spawnProp", api::spawnWorldProp);
        lua::setFunction(L, "moveProp", api::moveWorldProp);
        lua::setFunction(L, "despawnProp", api::despawnWorldProp);
        lua::setFunction(L, "playSound", api::playWorldSound);
        lua::setFunction(L, "toScreen", toScreen);
        lua::setFunction(L, "setLabel", api::setWorldLabel);
        lua::setFunction(L, "clearLabel", api::clearWorldLabel);
        lua::setFunction(L, "travel", api::worldTravel);
        lua::setFunction(L, "unlockDoor", api::worldUnlockDoor);
        lua::setFunction(L, "relockDoor", api::worldRelockDoor);
        lua::setFunction(L, "holdExit", api::worldHoldExit);
        lua::setFunction(L, "releaseExit", api::worldReleaseExit);
        lua::setFunction(L, "holdAreaEvents", api::worldHoldAreaEvents);
        lua::setFunction(L, "releaseAreaEvents", api::worldReleaseAreaEvents);
        lua::setFunction(L, "raycast", raycast);
        lua::setFunction(L, "ground", ground);
        lua::setFunction(L, "place", place);
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
