#include "cr/mod/api/pace.hpp"

#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"

#include "SSystem/SComponent/c_xyz.h"
#include "d/d_com_inf_game.h"
#include "d/d_s_play.h"
#include "f_op/f_op_actor.h"
#include "f_op/f_op_actor_mng.h"

#include <lua.h>
#include <lualib.h>

#include <cmath>
#include <string>
#include <unordered_map>

namespace cr::mod::api {
    namespace {
        constexpr double kMaxPace = 4.0;
        constexpr f32 kLongestStep = 100.0f;

        struct Pace {
            std::string modId;
            float factor = 1.0f;
            float due = 0.0f;
            cXyz pushedTo;
            bool pushed = false;
        };

        std::unordered_map<fpc_ProcID, Pace> sPaces;

        void pushAhead(fopAc_ac_c *actor, Pace &pace) {
            cXyz &current = actor->current.pos;
            if (pace.pushed && pace.pushedTo.x == current.x && pace.pushedTo.z == current.z)
                return;
            const f32 alongX = current.x - actor->old.pos.x;
            const f32 alongZ = current.z - actor->old.pos.z;
            if (alongX * alongX + alongZ * alongZ > kLongestStep * kLongestStep)
                return;
            current.x += alongX * (pace.factor - 1.0f);
            current.z += alongZ * (pace.factor - 1.0f);
            pace.pushedTo = current;
            pace.pushed = true;
        }
    }

    int actorsSetPace(lua_State *L) {
        constexpr const char *what = "Actors.setPace";
        const double value = luaL_checknumber(L, 1);
        const double factor = luaL_optnumber(L, 2, 1.0);
        if (!(value >= 0.0 && value < static_cast<double>(static_cast<fpc_ProcID>(fpcM_UNK_PROCESS_ID_e))) || std::floor(value) != value)
            luaL_error(L, "%s: the actor id %g is not valid", what, value);
        if (!(factor >= 0.0 && factor <= kMaxPace))
            luaL_error(L, "%s: the factor %g is out of range (0..%g)", what, factor, kMaxPace);
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);
        const auto id = static_cast<fpc_ProcID>(value);
        const bool exists = inPlayScene() && fopAcM_SearchByID(id) != nullptr;
        if (!exists || factor == 1.0) {
            sPaces.erase(id);
        } else {
            Pace &pace = sPaces[id];
            pace.modId = owner;
            pace.factor = static_cast<float>(factor);
            pace.pushed = false;
        }
        lua_pushboolean(L, exists ? 1 : 0);
        return 1;
    }

    bool paceHolds(const fopAc_ac_c *actor) {
        if (sPaces.empty() || dComIfGp_event_runCheck())
            return false;
        const auto found = sPaces.find(fopAcM_GetID(actor));
        if (found == sPaces.end() || found->second.factor >= 1.0f)
            return false;
        Pace &pace = found->second;
        pace.due += pace.factor;
        if (pace.due < 1.0f)
            return true;
        pace.due -= 1.0f;
        return false;
    }

    PaceManager &PaceManager::instance() {
        static PaceManager sInstance;
        return sInstance;
    }

    void PaceManager::onModUnload(std::string_view modId) {
        std::erase_if(sPaces, [modId](const auto &entry) { return entry.second.modId == modId; });
    }

    void PaceManager::onShutdown() {
        sPaces.clear();
    }

    void PaceManager::onUpdate() {
        if (sPaces.empty())
            return;
        if (!inPlayScene()) {
            sPaces.clear();
            return;
        }
        const bool moving = !dComIfGp_isPauseFlag() && !dScnPly_c::isPause() && !dComIfGp_event_runCheck();
        for (auto entry = sPaces.begin(); entry != sPaces.end();) {
            fopAc_ac_c *actor = fopAcM_SearchByID(entry->first);
            if (!actor) {
                entry = sPaces.erase(entry);
                continue;
            }
            if (moving && entry->second.factor > 1.0f)
                pushAhead(actor, entry->second);
            ++entry;
        }
    }
}
