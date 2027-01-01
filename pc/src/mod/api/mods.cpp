#include "cr/mod/api/mods.hpp"

#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/registry.hpp"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <string>

#include "prelude_courage_mods_inc.h"

namespace cr::mod::api {
    namespace {
        int activeId(lua_State *L) {
            const std::string &id = activeModId();
            lua_pushlstring(L, id.data(), id.size());
            return 1;
        }

        int isLoaded(lua_State *L) {
            const auto record = registry::find(luaL_checkstring(L, 1));
            lua_pushboolean(L, record && record->loaded && record->info.enabled);
            return 1;
        }

        int dependsOn(lua_State *L) {
            const auto record = registry::find(luaL_checkstring(L, 1));
            const std::string dependency = luaL_checkstring(L, 2);
            const bool listed = !record || std::find(record->info.dependencies.begin(),
                                                    record->info.dependencies.end(),
                                                    dependency) != record->info.dependencies.end();
            lua_pushboolean(L, listed);
            return 1;
        }
    }

    int openCourageMods(lua_State *L) {
        if (!lua::loadSharedModule(L, "Courage.Mods", courage_mods_luau, courage_mods_luau_len) || !lua_isfunction(L, -1))
            luaL_error(L, "Courage.Mods: failed to load");
        lua_createtable(L, 0, 3);
        lua::setFunction(L, "activeModId", activeId);
        lua::setFunction(L, "isLoaded", isLoaded);
        lua::setFunction(L, "dependsOn", dependsOn);
        lua_call(L, 1, 1);
        return 1;
    }
}
