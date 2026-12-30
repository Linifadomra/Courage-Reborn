#include "cr/mod/api/combat.hpp"

#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>

namespace cr::mod::api {
    namespace {
        constexpr float kMinScale = 0.1f;
        constexpr float kMaxScale = 10.0f;

        std::map<std::string, float, std::less<> > sDealt;
        std::map<std::string, float, std::less<> > sTaken;
        std::set<std::string, std::less<> > sDownedHits;

        std::map<std::string, float, std::less<> > &scalesFor(lua_State *L, int index) {
            const char *kind = luaL_checkstring(L, index);
            if (std::strcmp(kind, "dealt") == 0)
                return sDealt;
            if (std::strcmp(kind, "taken") == 0)
                return sTaken;
            luaL_error(L, "Courage.Combat: damage kind must be \"dealt\" or \"taken\", got \"%s\"", kind);
            return sDealt;
        }

        float product(const std::map<std::string, float, std::less<> > &scales) {
            float total = 1.0f;
            for (const auto &[modId, scale]: scales)
                total *= scale;
            return std::clamp(total, kMinScale, kMaxScale);
        }

        int setDamageScale(lua_State *L) {
            auto &scales = scalesFor(L, 1);
            const double value = luaL_checknumber(L, 2);
            if (!std::isfinite(value) || value < kMinScale || value > kMaxScale)
                luaL_error(L, "Courage.Combat: scale %g is out of range (%g..%g)", value, kMinScale, kMaxScale);
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Courage.Combat: setDamageScale needs an active mod");
            if (value == 1.0)
                scales.erase(owner);
            else
                scales.insert_or_assign(owner, static_cast<float>(value));
            return 0;
        }

        int setDownedHits(lua_State *L) {
            const bool on = luaL_checkboolean(L, 1);
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Courage.Combat: setDownedHits needs an active mod");
            if (on)
                sDownedHits.insert(owner);
            else
                sDownedHits.erase(owner);
            return 0;
        }

        int damageScale(lua_State *L) {
            lua_pushnumber(L, product(scalesFor(L, 1)));
            return 1;
        }
    }

    float dealtDamageScale() {
        return sDealt.empty() ? 1.0f : product(sDealt);
    }

    float takenDamageScale() {
        return sTaken.empty() ? 1.0f : product(sTaken);
    }

    bool downedHitsOn() {
        return !sDownedHits.empty();
    }

    void releaseCombat(std::string_view modId) {
        if (const auto it = sDealt.find(modId); it != sDealt.end())
            sDealt.erase(it);
        if (const auto it = sTaken.find(modId); it != sTaken.end())
            sTaken.erase(it);
        if (const auto it = sDownedHits.find(modId); it != sDownedHits.end())
            sDownedHits.erase(it);
    }

    int openCourageCombat(lua_State *L) {
        lua_createtable(L, 0, 3);
        lua::setFunction(L, "setDamageScale", setDamageScale);
        lua::setFunction(L, "damageScale", damageScale);
        lua::setFunction(L, "setDownedHits", setDownedHits);
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
