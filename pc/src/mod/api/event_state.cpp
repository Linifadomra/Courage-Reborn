#include "cr/mod/api/event_state.hpp"

#include "cr/mod/game_api.hpp"
#include "cr/mod/runtime.hpp"

#if CR_UI_CREACT
#include "cr/ui/overlay.hpp"
#endif

#include "SSystem/SComponent/c_xyz.h"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"
#include "d/d_demo.h"
#include "d/d_event.h"
#include "d/d_event_data.h"
#include "d/d_event_manager.h"
#include "d/d_msg_object.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_op/f_op_camera_mng.h"

#include <lua.h>
#include <lualib.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace cr::mod::api {
    namespace {
        constexpr std::uint32_t kHashSeed = 2166136261u;
        constexpr std::uint32_t kHashPrime = 16777619u;
        constexpr f32 kPositionStep = 2.0f;
        constexpr f32 kMotionStep = 8.0f;
        constexpr std::size_t kStaffNameLength = 8;
        constexpr u16 kMessageIdle = 1;
        constexpr u16 kInputStatuses[] = {8, 9, 15, 16, 20, 21};

        struct Progress {
            std::uint32_t hash = kHashSeed;

            void add(std::int64_t value) {
                for (int shift = 0; shift < 64; shift += 8) {
                    hash ^= static_cast<std::uint32_t>((value >> shift) & 0xFF);
                    hash *= kHashPrime;
                }
            }

            void add(const cXyz &position, f32 step = kPositionStep) {
                add(static_cast<std::int64_t>(std::floor(position.x / step)));
                add(static_cast<std::int64_t>(std::floor(position.y / step)));
                add(static_cast<std::int64_t>(std::floor(position.z / step)));
            }
        };

        void *addActorMotion(void *process, void *data) {
            const fopAc_ac_c *actor = static_cast<fopAc_ac_c *>(process);
            static_cast<Progress *>(data)->add(actor->current.pos, kMotionStep);
            return nullptr;
        }

        void setBoolean(lua_State *L, const char *key, bool value) {
            lua_pushboolean(L, value ? 1 : 0);
            lua_setfield(L, -2, key);
        }

        void setNumber(lua_State *L, const char *key, double value) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }

        void setString(lua_State *L, const char *key, const char *value) {
            lua_pushstring(L, value);
            lua_setfield(L, -2, key);
        }

        bool menuShowing() {
#if CR_UI_CREACT
            return ui::overlay().visible();
#else
            return false;
#endif
        }

        const char *modeName(u8 mode) {
            switch (mode) {
            case dEvt_mode_TALK_e:
                return "talk";
            case dEvt_mode_DEMO_e:
                return "demo";
            case dEvt_mode_COMPULSORY_e:
                return "compulsory";
            default:
                return "wait";
            }
        }

        void setActor(lua_State *L, const char *nameKey, const char *idKey, fopAc_ac_c *actor) {
            if (!actor)
                return;
            const char *name = actorProcName(fopAcM_GetProfName(actor));
            setString(L, nameKey, name ? name : "");
            setNumber(L, idKey, static_cast<double>(fopAcM_GetID(actor)));
        }

        bool acceptsInput(u16 status) {
            for (const u16 input: kInputStatuses) {
                if (status == input)
                    return true;
            }
            return false;
        }

        void pushStaff(lua_State *L, Progress &progress) {
            dEvent_manager_c &manager = dComIfGp_getEventManager();
            dEvDtEvent_c *data = manager.getEventData(dComIfGp_getEvent()->mEventId);
            dEvDtBase_c &base = manager.getBase();
            lua_createtable(L, 0, 0);
            if (!data || !base.getHeaderP() || data->mEventState != dEvDt_State_START_e) {
                lua_setfield(L, -2, "staff");
                return;
            }
            int listed = 0;
            for (int i = 0; i < data->getNStaff(); ++i) {
                const int index = data->getStaff(i);
                if (index < 0 || index >= base.getStaffNum())
                    continue;
                dEvDtStaff_c *staff = base.getStaffP(index);
                progress.add(staff->mCurrentCut);
                progress.add(staff->mWaitTimer);
                progress.add(staff->field_0x3c);
                std::string name(staff->mName, kStaffNameLength);
                name.resize(std::strlen(name.c_str()));
                lua_createtable(L, 0, 3);
                setString(L, "name", name.c_str());
                setNumber(L, "cut", staff->mCurrentCut - staff->mStartCut);
                setNumber(L, "timer", staff->mWaitTimer);
                lua_rawseti(L, -2, ++listed);
            }
            lua_setfield(L, -2, "staff");
        }

        void pushMessage(lua_State *L, Progress &progress) {
            const bool exists = dMsgObject_getMsgObjectClass() != nullptr;
            const u16 status = exists ? dMsgObject_c::getStatus() : kMessageIdle;
            const u32 id = exists ? dMsgObject_getMessageID() : 0;
            progress.add(status);
            progress.add(id);
            lua_createtable(L, 0, 4);
            setBoolean(L, "open", status != kMessageIdle);
            setNumber(L, "status", status);
            setNumber(L, "id", id);
            setBoolean(L, "input", acceptsInput(status));
            lua_setfield(L, -2, "message");
        }

        void pushPlayer(lua_State *L, Progress &progress) {
            const daAlink_c *link = daAlink_getAlinkActorClass();
            if (!link)
                return;
            progress.add(link->current.pos);
            progress.add(link->mProcID);
            lua_createtable(L, 0, 2);
            setNumber(L, "proc", link->mProcID);
            setNumber(L, "demoMode", link->getDemoMode());
            lua_setfield(L, -2, "player");
        }
    }

    int worldEventState(lua_State *L) {
        lua_createtable(L, 0, 16);
        const bool ready = inPlayScene() && dComIfGp_getPlayer(0) != nullptr;
        setBoolean(L, "ready", ready);
        if (!ready)
            return 1;

        dEvt_control_c *event = dComIfGp_getEvent();
        const bool running = dComIfGp_event_runCheck();
        Progress progress;
        setBoolean(L, "running", running);
        setBoolean(L, "paused", dComIfGp_isPauseFlag() || menuShowing());
        setBoolean(L, "loading", dComIfGp_isEnableNextStage());
        if (running) {
            setString(L, "mode", modeName(event->getMode()));
            setString(L, "name", dComIfGp_getEventManager().getRunEventName());
            setNumber(L, "id", event->mEventId);
            setNumber(L, "status", event->mEventStatus);
            setActor(L, "owner", "ownerId", event->getPt1());
            setActor(L, "partner", "partnerId", event->getPt2());
            progress.add(event->mEventId);
            progress.add(event->mEventStatus);
            progress.add(event->getMode());
            pushStaff(L, progress);
        }
        pushMessage(L, progress);
        pushPlayer(L, progress);

        const u32 demoFrame = dDemo_c::getFrame();
        progress.add(demoFrame);
        setNumber(L, "demoFrame", demoFrame);
        if (camera_process_class *camera = dComIfGp_getCamera(0)) {
            progress.add(camera->view.lookat.eye);
            progress.add(camera->view.lookat.center);
        }
        setNumber(L, "progress", progress.hash);
        Progress motion;
        fopAcIt_Judge(addActorMotion, &motion);
        setNumber(L, "motion", motion.hash);
        return 1;
    }

    int worldEndEvent(lua_State *L) {
        const bool running = inPlayScene() && dComIfGp_getPlayer(0) && dComIfGp_event_runCheck() &&
                             !dComIfGp_isEnableNextStage();
        if (!running) {
            lua_pushboolean(L, 0);
            return 1;
        }
        if (dMsgObject_getMsgObjectClass() && dMsgObject_isTalkNowCheck())
            dMsgObject_onKillMessageFlag();
        dComIfGp_event_reset();
        if (daPy_py_c *link = daPy_getLinkPlayerActorClass())
            link->cancelOriginalDemo();
        lua_pushboolean(L, 1);
        return 1;
    }
}
