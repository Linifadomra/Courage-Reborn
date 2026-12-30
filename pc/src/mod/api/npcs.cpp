#include "cr/mod/api/npcs.hpp"

#include "cr/mod/api/dialog.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/lua_util.hpp"

#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"

#include <lua.h>
#include <lualib.h>
#include <petrichor/petrichor.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr std::string_view kNpcPrefix = "NPC_";
        constexpr int kTalkEventGapFrames = 30;

        struct TalkHook {
            std::string modId;
            int fnRef = LUA_NOREF;
        };

        struct TalkCall {
            const TalkHook *hook;
            fopAc_ac_c *npc;
            int flowId;
            NpcTalkAnswer *answer;
            bool answered = false;
        };

        std::vector<TalkHook> sTalkHooks;
        fpc_ProcID sTalkEventNpc = fpcM_ERROR_PROCESS_ID_e;
        int sTalkEventIdleFrames = 0;

        void unrefFunction(int fnRef) {
            if (lua_State *L = petrichor::lua_state())
                lua_unref(L, fnRef);
        }

        void dropHook(std::string_view modId) {
            std::erase_if(sTalkHooks, [modId](const TalkHook &hook) {
                if (hook.modId != modId)
                    return false;
                unrefFunction(hook.fnRef);
                return true;
            });
        }

        const char *npcName(const fopAc_ac_c *actor) {
            const char *name = actorProcName(fopAcM_GetProfName(actor));
            return name ? name : "";
        }

        int collectNpc(void *process, void *list) {
            auto *actor = static_cast<fopAc_ac_c *>(process);
            if (isNpcActor(actor))
                static_cast<std::vector<fopAc_ac_c *> *>(list)->push_back(actor);
            return 1;
        }

        std::vector<fopAc_ac_c *> loadedNpcs() {
            std::vector<fopAc_ac_c *> npcs;
            if (inPlayScene())
                fopAcIt_Executor(collectNpc, &npcs);
            return npcs;
        }

        void setNumber(lua_State *L, const char *key, double value) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }

        void pushNpc(lua_State *L, fopAc_ac_c *actor) {
            lua_createtable(L, 0, 7);
            setNumber(L, "id", static_cast<double>(fopAcM_GetID(actor)));
            setNumber(L, "proc", fopAcM_GetProfName(actor));
            lua_pushstring(L, npcName(actor));
            lua_setfield(L, -2, "name");
            lua_createtable(L, 0, 3);
            setNumber(L, "x", actor->current.pos.x);
            setNumber(L, "y", actor->current.pos.y);
            setNumber(L, "z", actor->current.pos.z);
            lua_setfield(L, -2, "pos");
            setNumber(L, "room", fopAcM_GetRoomNo(actor));
        }

        std::string upperCase(std::string_view text) {
            std::string upper(text);
            std::transform(upper.begin(), upper.end(), upper.begin(),
                           [](unsigned char letter) { return static_cast<char>(std::toupper(letter)); });
            return upper;
        }

        bool matchesName(const fopAc_ac_c *actor, const std::string &wanted) {
            const std::string_view name = npcName(actor);
            if (name == wanted)
                return true;
            return name.starts_with(kNpcPrefix) && name.substr(kNpcPrefix.size()) == wanted;
        }

        int npcsList(lua_State *L) {
            lua_newtable(L);
            int count = 0;
            for (fopAc_ac_c *actor: loadedNpcs()) {
                pushNpc(L, actor);
                lua_rawseti(L, -2, ++count);
            }
            return 1;
        }

        int npcsFind(lua_State *L) {
            const std::string wanted = upperCase(luaL_checkstring(L, 1));
            const fopAc_ac_c *player = inPlayScene() ? dComIfGp_getPlayer(0) : nullptr;
            fopAc_ac_c *nearest = nullptr;
            f32 nearestDistance = 0.0f;
            for (fopAc_ac_c *actor: loadedNpcs()) {
                if (!matchesName(actor, wanted))
                    continue;
                const f32 distance = player ? actor->current.pos.abs(player->current.pos) : 0.0f;
                if (!nearest || distance < nearestDistance) {
                    nearest = actor;
                    nearestDistance = distance;
                }
            }
            if (nearest)
                pushNpc(L, nearest);
            else
                lua_pushnil(L);
            return 1;
        }

        int npcsOnTalk(lua_State *L) {
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Npcs.onTalk needs an active mod");
            if (!lua_isnoneornil(L, 1))
                luaL_checktype(L, 1, LUA_TFUNCTION);
            dropHook(owner);
            if (lua_isfunction(L, 1))
                sTalkHooks.push_back({owner, lua_ref(L, 1)});
            return 0;
        }

        int talkTrampoline(lua_State *T) {
            constexpr const char *what = "Npcs.onTalk handler";
            auto *call = static_cast<TalkCall *>(lua_touserdata(T, 1));
            ModScope scope(call->hook->modId);
            lua_rawgeti(T, LUA_REGISTRYINDEX, call->hook->fnRef);
            pushNpc(T, call->npc);
            setNumber(T, "npc", static_cast<double>(fopAcM_GetID(call->npc)));
            setNumber(T, "flow", call->flowId);
            if (!lua::protectedCall(T, 1, 1, call->hook->modId, what) || !lua_istable(T, -1))
                return 0;

            const int answer = lua_gettop(T);
            lua_getfield(T, answer, "lines");
            const bool wrapped = lua_istable(T, -1);
            if (wrapped) {
                lua_getfield(T, answer, "replace");
                call->answer->replace = lua_toboolean(T, -1) != 0;
                lua_pop(T, 1);
                call->answer->choices = checkDialogChoices(T, answer, what);
            }
            call->answer->lines = checkDialogLines(T, wrapped ? lua_gettop(T) : answer, what);
            call->answer->modId = call->hook->modId;
            call->answered = true;
            return 0;
        }
    }

    bool isNpcActor(fopAc_ac_c *actor) {
        const s16 name = fopAcM_GetName(actor);
        return name == fpcNm_NPC_SEIREI_e || (fopAcM_GetGroup(actor) == fopAc_NPC_e && name != fpcNm_MIDNA_e);
    }

    void noteNpcTalkEvent(fopAc_ac_c *npc) {
        if (!npc->eventInfo.checkCommandTalk() || dComIfGp_event_chkTalkXY() || !isNpcActor(npc))
            return;
        sTalkEventNpc = fopAcM_GetID(npc);
        sTalkEventIdleFrames = 0;
    }

    bool npcTalkEventRuns(fopAc_ac_c *npc) {
        return dComIfGp_event_runCheck() && !npc->eventInfo.checkCommandTalk() &&
               fopAcM_GetID(npc) == sTalkEventNpc;
    }

    std::optional<NpcTalkAnswer> askNpcTalkHooks(fopAc_ac_c *npc, int flowId) {
        if (sTalkHooks.empty())
            return std::nullopt;
        lua_State *T = lua::callbackThread();
        if (!T)
            return std::nullopt;

        const std::vector<TalkHook> hooks = sTalkHooks;
        std::optional<NpcTalkAnswer> appended;
        for (const TalkHook &hook: hooks) {
            NpcTalkAnswer answer;
            TalkCall call{&hook, npc, flowId, &answer};
            lua::runProtected(T, &talkTrampoline, &call, hook.modId, "Npcs.onTalk handler");
            if (!call.answered)
                continue;
            if (answer.replace)
                return answer;
            if (!appended)
                appended = std::move(answer);
        }
        return appended;
    }

    NpcManager &NpcManager::instance() {
        static NpcManager sInstance;
        return sInstance;
    }

    void NpcManager::onModUnload(std::string_view modId) {
        dropHook(modId);
    }

    void NpcManager::onShutdown() {
        sTalkHooks.clear();
        sTalkEventNpc = fpcM_ERROR_PROCESS_ID_e;
    }

    void NpcManager::onUpdate() {
        if (sTalkEventNpc == fpcM_ERROR_PROCESS_ID_e)
            return;
        sTalkEventIdleFrames = inPlayScene() && dComIfGp_event_runCheck() ? 0 : sTalkEventIdleFrames + 1;
        if (sTalkEventIdleFrames > kTalkEventGapFrames)
            sTalkEventNpc = fpcM_ERROR_PROCESS_ID_e;
    }

    int openCourageNpcs(lua_State *L) {
        lua_createtable(L, 0, 5);
        lua::setFunction(L, "list", npcsList);
        lua::setFunction(L, "find", npcsFind);
        lua::setFunction(L, "onTalk", npcsOnTalk);
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "talkChoices");
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "spirits");
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
