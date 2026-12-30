#include "cr/mod/game_api.hpp"

#include "cr/mod/api/game.hpp"
#include "cr/mod/api/shaders.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/runtime.hpp"
#include "cr/core/input/setup.hpp"
#if CR_UI_CREACT
#include "cr/ui/overlay.hpp"
#endif

#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "m_Do/m_Do_controller_pad.h"

#include <lua.h>
#include <lualib.h>

#include <array>
#include <cstring>
#include <set>
#include <string>

namespace cr::mod {

namespace {
    struct MenuName {
        const char *name;
        api::Menu menu;
    };

    constexpr MenuName kMenus[] = {
        {"items", api::Menu::Items},
        {"collection", api::Menu::Collection},
        {"map", api::Menu::Map},
    };

    using ModSet = std::set<std::string, std::less<> >;

    std::array<ModSet, static_cast<size_t>(api::Menu::Count)> sMenuBlockers;

    const MenuName &checkMenu(lua_State *L, int index) {
        const char *name = luaL_checkstring(L, index);
        for (const MenuName &entry: kMenus) {
            if (std::strcmp(name, entry.name) == 0)
                return entry;
        }
        luaL_error(L, "Courage.Game: unknown menu \"%s\" (use items, collection or map)", name);
        return kMenus[0];
    }

    const std::string &checkOwner(lua_State *L, const char *what) {
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "Courage.Game: %s needs an active mod", what);
        return owner;
    }

    int blockMenu(lua_State *L) {
        const MenuName &entry = checkMenu(L, 1);
        sMenuBlockers[static_cast<size_t>(entry.menu)].insert(checkOwner(L, "blockMenu"));
        return 0;
    }

    int unblockMenu(lua_State *L) {
        const MenuName &entry = checkMenu(L, 1);
        sMenuBlockers[static_cast<size_t>(entry.menu)].erase(checkOwner(L, "unblockMenu"));
        return 0;
    }

    bool stageHasMapScreen() {
        if (!inPlayScene())
            return false;
        stage_stag_info_class *stageInfo = dComIfGp_getStage()->getStagInfo();
        if (stageInfo == nullptr)
            return false;
        const s32 upButton = dStage_stagInfo_GetUpButton(stageInfo);
        return upButton != 2 && upButton != 7;
    }

    int openMenu(lua_State *L) {
        const MenuName &entry = checkMenu(L, 1);
        if (entry.menu != api::Menu::Map)
            luaL_error(L, "Courage.Game: openMenu only supports \"map\" for now");
        if (!stageHasMapScreen()) {
            lua_pushboolean(L, 0);
            return 1;
        }
#if CR_UI_CREACT
        if (cr::ui::overlay().visible())
            cr::ui::overlay().defer([] { cr::ui::overlay().closeMenu(); });
#endif
        const bool minimapShown = dMeter2Info_getMapStatus() == 1;
        cr::input::PulseButtons(minimapShown ? PAD_BUTTON_RIGHT : PAD_BUTTON_LEFT, 2);
        lua_pushboolean(L, 1);
        return 1;
    }

    int isMenuBlocked(lua_State *L) {
        const MenuName &entry = checkMenu(L, 1);
        lua_pushboolean(L, sMenuBlockers[static_cast<size_t>(entry.menu)].empty() ? 0 : 1);
        return 1;
    }
}

namespace api {
    bool interceptMenuOpen(Menu menu) {
        const ModSet &blockers = sMenuBlockers[static_cast<size_t>(menu)];
        if (blockers.empty())
            return false;
        const std::string action = std::string("menu/") + kMenus[static_cast<size_t>(menu)].name;
        for (const std::string &modId: blockers)
            uiEmit(modId, action, {});
        return true;
    }

    void releaseGame(std::string_view modId) {
        for (ModSet &blockers: sMenuBlockers) {
            if (const auto it = blockers.find(modId); it != blockers.end())
                blockers.erase(it);
        }
    }
}

int openCourageGame(lua_State *L) {
    lua_createtable(L, 0, 7);

    openCouragePlayer(L);
    lua_setfield(L, -2, "player");

    openCourageWorld(L);
    lua_setfield(L, -2, "world");

    api::openCourageShaders(L);
    lua_setfield(L, -2, "shaders");

    openCourageAssets(L);
    lua_setfield(L, -2, "assets");

    lua::setFunction(L, "blockMenu", blockMenu);
    lua::setFunction(L, "unblockMenu", unblockMenu);
    lua::setFunction(L, "isMenuBlocked", isMenuBlocked);
    lua::setFunction(L, "openMenu", openMenu);

    return 1;
}

} // namespace cr::mod
