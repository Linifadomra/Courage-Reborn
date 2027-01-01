#include "cr/mod/api/corpses.hpp"

#include "cr/mod/api/darknut.hpp"
#include "cr/mod/api/pace.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/events.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/lua_util.hpp"

#include "JSystem/J3DGraphAnimator/J3DModel.h"
#include "JSystem/J3DGraphBase/J3DMaterial.h"
#include "SSystem/SComponent/c_xyz.h"
#include "Z2AudioLib/Z2Creature.h"
#include "Z2AudioLib/Z2SoundObjMgr.h"
#include "d/d_com_inf_game.h"
#include "d/d_s_play.h"
#include "f_op/f_op_actor.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_profile.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr s8 kProcessRunning = 2;
        constexpr int kFadeFrames = 24;
        constexpr float kDarkestTint = -20.0f;

        enum class Stage {
            Marked,
            Pending,
            Held,
            Releasing,
        };

        struct Corpse {
            std::string modId;
            Stage stage = Stage::Marked;
            cXyz burstPos;
            u8 burstSize = 0;
            u8 burstType = 0;
            u8 enemyId = 0xFF;
            int fadeFrame = 0;
        };

        struct CorpseEvent {
            const char *name;
            fpc_ProcID id;
            s16 procName;
            cXyz pos;
        };

        std::unordered_map<fpc_ProcID, Corpse> sCorpses;
        std::vector<CorpseEvent> sEvents;
        bool sClampTint = false;
        s16 sTintFloor = 0;

        bool lying(const Corpse &corpse) {
            return corpse.stage == Stage::Held || corpse.stage == Stage::Releasing;
        }

        void queueEvent(const char *name, const fopAc_ac_c *actor) {
            sEvents.push_back({name, fopAcM_GetID(actor), fopAcM_GetProfName(actor), actor->current.pos});
        }

        void silenceBattleMusic(const fopAc_ac_c *actor) {
            Z2SoundObjMgr *sounds = Z2GetSoundObjMgr();
            if (!sounds)
                return;
            const auto begin = reinterpret_cast<std::uintptr_t>(actor);
            const std::uintptr_t end = begin + actor->profile->process_size;
            for (JSULink<Z2CreatureEnemy> *link = sounds->getEnemyList()->getFirst(); link; link = link->getNext()) {
                Z2CreatureEnemy *sound = link->getObject();
                const auto address = reinterpret_cast<std::uintptr_t>(sound);
                if (sound && address >= begin && address < end)
                    sound->setEnemyName(nullptr);
            }
        }

        void layDown(fopAc_ac_c *actor) {
            actor->group = fopAc_ACTOR_e;
            actor->attention_info.flags = 0;
            silenceBattleMusic(actor);
            queueEvent("game:enemyDowned", actor);
        }

        void burst(fopAc_ac_c *actor, const Corpse &corpse, bool remove) {
            actor->group = fopAc_ENEMY_e;
            fopAcM_createDisappear(actor, &corpse.burstPos, corpse.burstSize, corpse.burstType, corpse.enemyId);
            if (remove)
                fopAcM_delete(actor);
        }

        void finish(fpc_ProcID id) {
            const auto found = sCorpses.find(id);
            if (found == sCorpses.end())
                return;
            const Corpse corpse = std::move(found->second);
            sCorpses.erase(found);
            fopAc_ac_c *actor = fopAcM_SearchByID(id);
            if (!actor)
                return;
            queueEvent("game:corpseGone", actor);
            if (corpse.stage != Stage::Marked)
                burst(actor, corpse, lying(corpse));
        }

        std::vector<fpc_ProcID> corpseIds() {
            std::vector<fpc_ProcID> ids;
            ids.reserve(sCorpses.size());
            for (const auto &[id, corpse]: sCorpses)
                ids.push_back(id);
            return ids;
        }

        bool gamePaused() {
            return dComIfGp_isPauseFlag() || dScnPly_c::isPause();
        }

        void advance(fpc_ProcID id) {
            const auto found = sCorpses.find(id);
            if (found == sCorpses.end())
                return;
            Corpse &corpse = found->second;
            if (!fopAcM_SearchByID(id)) {
                sEvents.push_back({"game:corpseGone", id, static_cast<s16>(-1), cXyz(0.0f, 0.0f, 0.0f)});
                sCorpses.erase(found);
                return;
            }
            if (corpse.stage == Stage::Pending) {
                finish(id);
                return;
            }
            if (corpse.stage != Stage::Releasing || gamePaused())
                return;
            if (++corpse.fadeFrame >= kFadeFrames)
                finish(id);
        }

        void fireEvents() {
            std::vector<CorpseEvent> queued;
            queued.swap(sEvents);
            for (const CorpseEvent &event: queued) {
                const char *name = actorProcName(event.procName);
                const events::Payload payload = {
                    {"id", static_cast<double>(event.id)},
                    {"name", std::string(name ? name : "")},
                    {"pos", std::array<double, 3>{event.pos.x, event.pos.y, event.pos.z}},
                };
                events::fire(event.name, &payload);
            }
        }

        fpc_ProcID checkId(lua_State *L, int index, const char *what) {
            const double value = luaL_checknumber(L, index);
            if (!(value >= 0.0 && value < static_cast<double>(static_cast<fpc_ProcID>(fpcM_UNK_PROCESS_ID_e))) || std::floor(value) != value)
                luaL_error(L, "%s: the actor id %g is not valid", what, value);
            return static_cast<fpc_ProcID>(value);
        }

        void setNumber(lua_State *L, const char *key, double value) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }

        void pushCorpse(lua_State *L, const fopAc_ac_c *actor, const Corpse &corpse) {
            lua_createtable(L, 0, 4);
            setNumber(L, "id", static_cast<double>(fopAcM_GetID(actor)));
            const char *name = actorProcName(fopAcM_GetProfName(actor));
            lua_pushstring(L, name ? name : "");
            lua_setfield(L, -2, "name");
            lua_createtable(L, 0, 3);
            setNumber(L, "x", actor->current.pos.x);
            setNumber(L, "y", actor->current.pos.y);
            setNumber(L, "z", actor->current.pos.z);
            lua_setfield(L, -2, "pos");
            lua_pushboolean(L, corpse.stage == Stage::Releasing ? 1 : 0);
            lua_setfield(L, -2, "releasing");
        }
    }

    int actorsIdOf(lua_State *L) {
        void *pointer = lua::checkPointer(L, 1, "Actors.idOf");
        if (!fopAc_IsActor(pointer)) {
            lua_pushnil(L);
            return 1;
        }
        auto *actor = static_cast<fopAc_ac_c *>(pointer);
        if (fopAcM_SearchByID(fopAcM_GetID(actor)) != actor) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushnumber(L, static_cast<double>(fopAcM_GetID(actor)));
        return 1;
    }

    int actorsHoldCorpse(lua_State *L) {
        constexpr const char *what = "Actors.holdCorpse";
        const fpc_ProcID id = checkId(L, 1, what);
        const bool wanted = lua_isnoneornil(L, 2) || lua_toboolean(L, 2) != 0;
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);
        const auto found = sCorpses.find(id);
        if (!wanted) {
            const bool marked = found != sCorpses.end() && found->second.stage == Stage::Marked &&
                                found->second.modId == owner;
            if (marked)
                sCorpses.erase(found);
            lua_pushboolean(L, marked ? 1 : 0);
            return 1;
        }
        if (found != sCorpses.end()) {
            lua_pushboolean(L, found->second.modId == owner ? 1 : 0);
            return 1;
        }
        const fopAc_ac_c *actor = inPlayScene() ? fopAcM_SearchByID(id) : nullptr;
        const bool usable = actor && actor->state.init_state == kProcessRunning &&
                            fopAcM_GetGroup(actor) == fopAc_ENEMY_e;
        if (usable) {
            Corpse corpse;
            corpse.modId = owner;
            sCorpses.emplace(id, std::move(corpse));
        }
        lua_pushboolean(L, usable ? 1 : 0);
        return 1;
    }

    int actorsCorpses(lua_State *L) {
        lua_newtable(L);
        int count = 0;
        for (const auto &[id, corpse]: sCorpses) {
            if (!lying(corpse))
                continue;
            const fopAc_ac_c *actor = fopAcM_SearchByID(id);
            if (!actor)
                continue;
            pushCorpse(L, actor, corpse);
            lua_rawseti(L, -2, ++count);
        }
        return 1;
    }

    int actorsReleaseCorpse(lua_State *L) {
        const fpc_ProcID id = checkId(L, 1, "Actors.releaseCorpse");
        const auto found = sCorpses.find(id);
        const bool held = found != sCorpses.end() && found->second.stage == Stage::Held;
        if (held) {
            found->second.stage = Stage::Releasing;
            found->second.fadeFrame = 0;
        }
        lua_pushboolean(L, held ? 1 : 0);
        return 1;
    }

    bool holdCorpse(const fopAc_ac_c *actor, const cXyz *pos, unsigned char size, unsigned char type,
                    unsigned char enemyId) {
        if (sCorpses.empty())
            return false;
        const auto found = sCorpses.find(fopAcM_GetID(actor));
        if (found == sCorpses.end())
            return false;
        Corpse &corpse = found->second;
        if (lying(corpse))
            return false;
        if (actor->state.init_state != kProcessRunning || dComIfGp_event_runCheck()) {
            queueEvent("game:corpseGone", actor);
            sCorpses.erase(found);
            return false;
        }
        corpse.stage = Stage::Pending;
        corpse.burstPos = *pos;
        corpse.burstSize = size;
        corpse.burstType = type;
        corpse.enemyId = enemyId;
        return true;
    }

    bool keepCorpse(fopAc_ac_c *actor) {
        if (sCorpses.empty())
            return false;
        const auto found = sCorpses.find(fopAcM_GetID(actor));
        if (found == sCorpses.end() || found->second.stage != Stage::Pending)
            return false;
        found->second.stage = Stage::Held;
        layDown(actor);
        return true;
    }

    bool corpseHeld(const fopAc_ac_c *actor) {
        if (paceHolds(actor) || darknutDirected(actor))
            return true;
        if (sCorpses.empty())
            return false;
        const auto found = sCorpses.find(fopAcM_GetID(actor));
        return found != sCorpses.end() && lying(found->second);
    }

    void corpseDrawBegin(const fopAc_ac_c *actor) {
        if (sCorpses.empty())
            return;
        const auto found = sCorpses.find(fopAcM_GetID(actor));
        if (found == sCorpses.end())
            return;
        const Corpse &corpse = found->second;
        if (!lying(corpse) && dComIfGp_event_runCheck())
            return;
        sClampTint = true;
        sTintFloor = corpse.stage == Stage::Releasing
                         ? static_cast<s16>(kDarkestTint * static_cast<float>(corpse.fadeFrame) / kFadeFrames)
                         : 0;
    }

    void corpseDrawEnd() {
        sClampTint = false;
    }

    void corpseModel(J3DModel *model) {
        if (!sClampTint)
            return;
        J3DModelData *data = model->getModelData();
        for (u16 i = 0; i < data->getMaterialNum(); ++i) {
            J3DGXColorS10 *tint = data->getMaterialNodePointer(i)->getTevColor(0);
            if (!tint)
                continue;
            tint->r = std::max(tint->r, sTintFloor);
            tint->g = std::max(tint->g, sTintFloor);
            tint->b = std::max(tint->b, sTintFloor);
        }
    }

    CorpseManager &CorpseManager::instance() {
        static CorpseManager sInstance;
        return sInstance;
    }

    void CorpseManager::onModUnload(std::string_view modId) {
        for (const fpc_ProcID id: corpseIds()) {
            const auto found = sCorpses.find(id);
            if (found == sCorpses.end() || found->second.modId != modId)
                continue;
            if (inPlayScene())
                finish(id);
            else
                sCorpses.erase(found);
        }
    }

    void CorpseManager::onShutdown() {
        sCorpses.clear();
        sEvents.clear();
        sClampTint = false;
    }

    void CorpseManager::onUpdate() {
        sClampTint = false;
        if (!inPlayScene()) {
            sCorpses.clear();
            sEvents.clear();
            return;
        }
        if (!sCorpses.empty()) {
            for (const fpc_ProcID id: corpseIds())
                advance(id);
        }
        if (!sEvents.empty())
            fireEvents();
    }
}
