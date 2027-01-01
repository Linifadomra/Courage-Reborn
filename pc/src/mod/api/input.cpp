#include "cr/mod/game_api.hpp"

#include "cr/core/input/setup.hpp"
#include "cr/input/mouse_look.hpp"
#include "cr/mod/api/input.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/runtime.hpp"
#include "cr/utility/log.hpp"
CR_FILENAME_LOGGER();

#include "m_Do/m_Do_controller_pad.h"
#include "rainfall/input/backend/input_backend.h"

#include <SDL3/SDL.h>
#include <lua.h>
#include <lualib.h>

#include <iterator>
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <string>

namespace cr::mod {
    namespace {
        constexpr int kPadCount = static_cast<int>(std::size(mDoCPd_c::m_cpadInfo));

        struct ButtonName {
            const char *name;
            u32 mask;
        };

        constexpr ButtonName kButtons[] = {
            {"LEFT", PAD_BUTTON_LEFT},
            {"RIGHT", PAD_BUTTON_RIGHT},
            {"DOWN", PAD_BUTTON_DOWN},
            {"UP", PAD_BUTTON_UP},
            {"Z", PAD_TRIGGER_Z},

            {.name = "R", .mask = PAD_TRIGGER_R},
            {"L", PAD_TRIGGER_L},
            {"A", PAD_BUTTON_A},
            {"B", PAD_BUTTON_B},
            {"X", PAD_BUTTON_X},
            {"Y", PAD_BUTTON_Y},
            {"START", PAD_BUTTON_START},
        };

        int padIndex(lua_State *L) {
            const int pad = luaL_optinteger(L, 1, 0);
            return pad >= 0 && pad < kPadCount ? pad : -1;
        }

        int padTrigger(lua_State *L) {
            const int pad = padIndex(L);
            lua_pushnumber(L, pad < 0 ? 0 : mDoCPd_c::getTrig(static_cast<u32>(pad)));
            return 1;
        }

        int padHold(lua_State *L) {
            const int pad = padIndex(L);
            lua_pushnumber(L, pad < 0 ? 0 : mDoCPd_c::getHold(static_cast<u32>(pad)));
            return 1;
        }

        int padStick(lua_State *L) {
            const int pad = padIndex(L);
            lua_createtable(L, 0, 4);
            lua_pushnumber(L, pad < 0 ? 0 : mDoCPd_c::getStickX(static_cast<u32>(pad)));
            lua_setfield(L, -2, "x");
            lua_pushnumber(L, pad < 0 ? 0 : mDoCPd_c::getStickY(static_cast<u32>(pad)));
            lua_setfield(L, -2, "y");
            lua_pushnumber(L, pad < 0 ? 0 : mDoCPd_c::getStickValue(static_cast<u32>(pad)));
            lua_setfield(L, -2, "value");
            lua_pushnumber(L, pad < 0 ? 0 : mDoCPd_c::getStickAngle(static_cast<u32>(pad)));
            lua_setfield(L, -2, "angle");
            return 1;
        }

        int keyDown(lua_State *L) {
            const int scancode = luaL_checkinteger(L, 1);
            int count = 0;
            const bool *state = SDL_GetKeyboardState(&count);
            lua_pushboolean(L, state && scancode >= 0 && scancode < count && state[scancode] ? 1 : 0);
            return 1;
        }

        struct KeyBind {
            std::string modId;
            std::string action;
        };

        struct KeyMap {
            std::string modId;
            u32 button;
            float substickX;
            float substickY;
        };

        struct SubstickName {
            const char *name;
            float x;
            float y;
        };

        constexpr SubstickName kSubstickNames[] = {
            {"C_UP", 0.0f, 1.0f},
            {"C_DOWN", 0.0f, -1.0f},
            {"C_LEFT", -1.0f, 0.0f},
            {"C_RIGHT", 1.0f, 0.0f},
        };

        std::map<int, KeyBind> sKeyBinds;
        std::map<int, KeyMap> sKeyMaps;
        std::map<int, std::set<std::string, std::less<> > > sClearedKeys;

        void syncKeyClaim(int scancode) {
            cr::input::SetKeyClaimed(scancode, sKeyBinds.contains(scancode) || sClearedKeys.contains(scancode));
        }

        KeyMap checkKeyTarget(lua_State *L, int index, const std::string &owner) {
            std::string name = luaL_checkstring(L, index);
            std::transform(name.begin(), name.end(), name.begin(),
                           [](unsigned char letter) { return static_cast<char>(std::toupper(letter)); });
            for (const SubstickName &direction: kSubstickNames) {
                if (name == direction.name)
                    return KeyMap{owner, 0, direction.x, direction.y};
            }
            if (name.starts_with("DPAD_"))
                name.erase(0, 5);
            for (const ButtonName &button: kButtons) {
                if (name == button.name)
                    return KeyMap{owner, button.mask, 0.0f, 0.0f};
            }
            luaL_error(L, "Courage.Input: unknown button \"%s\" (use A, B, X, Y, Z, L, R, START, DPAD_UP/DOWN/LEFT/RIGHT or C_UP/DOWN/LEFT/RIGHT)",
                       lua_tostring(L, index));
            return KeyMap{};
        }

        void applyKeyMap(int scancode, const KeyMap &map) {
            cr::input::SetKeyButtons(scancode, map.button);
            cr::input::SetKeySubstick(scancode, map.substickX, map.substickY);
        }

        static_assert(SDL_SCANCODE_COUNT <= cr::input::MouseKeyBase);

        struct MouseKeyName {
            const char *name;
            int button;
        };

        constexpr MouseKeyName kMouseKeys[] = {
            {"MOUSELEFT", SDL_BUTTON_LEFT}, {"MOUSERIGHT", SDL_BUTTON_RIGHT}, {"MOUSEMIDDLE", SDL_BUTTON_MIDDLE},
            {"MOUSE4", SDL_BUTTON_X1},      {"MOUSE5", SDL_BUTTON_X2},
        };

        int mouseKeyFromName(std::string name) {
            std::transform(name.begin(), name.end(), name.begin(),
                           [](unsigned char letter) { return static_cast<char>(std::toupper(letter)); });
            for (const MouseKeyName &key: kMouseKeys) {
                if (name == key.name)
                    return cr::input::MouseKeyBase + key.button;
            }
            return 0;
        }

        std::string keyName(int code) {
            for (const MouseKeyName &key: kMouseKeys) {
                if (code == cr::input::MouseKeyBase + key.button)
                    return key.name;
            }
            return SDL_GetScancodeName(static_cast<SDL_Scancode>(code));
        }

        int checkKey(lua_State *L, int index) {
            if (lua_type(L, index) == LUA_TNUMBER) {
                const int scancode = lua_tointeger(L, index);
                if (scancode <= SDL_SCANCODE_UNKNOWN || scancode >= SDL_SCANCODE_COUNT)
                    luaL_error(L, "Courage.Input: scancode %d is out of range", scancode);
                return scancode;
            }
            const char *name = luaL_checkstring(L, index);
            if (const int mouse = mouseKeyFromName(name); mouse != 0)
                return mouse;
            const SDL_Scancode scancode = SDL_GetScancodeFromName(name);
            if (scancode == SDL_SCANCODE_UNKNOWN)
                luaL_error(L, "Courage.Input: unknown key \"%s\" (use an SDL scancode name such as \"1\", \"F\" or \"Space\", or MouseLeft, MouseRight, MouseMiddle, Mouse4, Mouse5)",
                           name);
            return scancode;
        }

        const std::string &checkOwner(lua_State *L, const char *what) {
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Courage.Input: %s needs an active mod", what);
            return owner;
        }

        bool keysReachGameplay() {
            if (!inPlayScene() || cr::input::IsGameInputBlockedBy(cr::input::InputBlocker::Menu))
                return false;
            SDL_Window *window = SDL_GetKeyboardFocus();
            return window != nullptr && !SDL_TextInputActive(window);
        }

        int bindKey(lua_State *L) {
            const int scancode = checkKey(L, 1);
            const std::string action = luaL_checkstring(L, 2);
            if (action.empty() || action.find(':') != std::string::npos)
                luaL_error(L, "Courage.Input: bindKey action must be non-empty and contain no ':'");
            const std::string &owner = checkOwner(L, "bindKey");
            if (const auto it = sKeyBinds.find(scancode); it != sKeyBinds.end() && it->second.modId != owner)
                LOG_WARN("input: key {} was bound by mod {} ({}) and is now bound by mod {} ({})",
                         keyName(scancode), it->second.modId, it->second.action,
                         owner, action);
            sKeyBinds.insert_or_assign(scancode, KeyBind{owner, action});
            syncKeyClaim(scancode);
            lua_pushboolean(L, 1);
            return 1;
        }

        int unbindKey(lua_State *L) {
            const int scancode = checkKey(L, 1);
            const std::string &owner = checkOwner(L, "unbindKey");
            const auto it = sKeyBinds.find(scancode);
            const bool owned = it != sKeyBinds.end() && it->second.modId == owner;
            if (owned) {
                sKeyBinds.erase(it);
                syncKeyClaim(scancode);
            }
            lua_pushboolean(L, owned ? 1 : 0);
            return 1;
        }

        int mapKey(lua_State *L) {
            const int scancode = checkKey(L, 1);
            const std::string &owner = checkOwner(L, "mapKey");
            const KeyMap map = checkKeyTarget(L, 2, owner);
            if (const auto it = sKeyMaps.find(scancode); it != sKeyMaps.end() && it->second.modId != owner)
                LOG_WARN("input: key {} was mapped by mod {} and is now mapped by mod {}",
                         keyName(scancode), it->second.modId, owner);
            sKeyMaps.insert_or_assign(scancode, map);
            applyKeyMap(scancode, map);
            lua_pushboolean(L, 1);
            return 1;
        }

        int unmapKey(lua_State *L) {
            const int scancode = checkKey(L, 1);
            const std::string &owner = checkOwner(L, "unmapKey");
            const auto it = sKeyMaps.find(scancode);
            const bool owned = it != sKeyMaps.end() && it->second.modId == owner;
            if (owned) {
                sKeyMaps.erase(it);
                applyKeyMap(scancode, KeyMap{});
            }
            lua_pushboolean(L, owned ? 1 : 0);
            return 1;
        }

        int clearKey(lua_State *L) {
            const int scancode = checkKey(L, 1);
            sClearedKeys[scancode].insert(checkOwner(L, "clearKey"));
            syncKeyClaim(scancode);
            return 0;
        }

        int restoreKey(lua_State *L) {
            const int scancode = checkKey(L, 1);
            const std::string &owner = checkOwner(L, "restoreKey");
            const auto it = sClearedKeys.find(scancode);
            const bool owned = it != sClearedKeys.end() && it->second.erase(owner) > 0;
            if (owned && it->second.empty())
                sClearedKeys.erase(it);
            syncKeyClaim(scancode);
            lua_pushboolean(L, owned ? 1 : 0);
            return 1;
        }

        int keyHeld(lua_State *L) {
            const int scancode = checkKey(L, 1);
            if (scancode >= cr::input::MouseKeyBase) {
                lua_pushboolean(L, cr::input::mouseLook::buttonHeld(scancode - cr::input::MouseKeyBase) ? 1 : 0);
                return 1;
            }
            int count = 0;
            const bool *state = SDL_GetKeyboardState(&count);
            lua_pushboolean(L, state && scancode < count && state[scancode] ? 1 : 0);
            return 1;
        }

        int requireMouseMode(lua_State *L) {
            const bool wanted = luaL_checkboolean(L, 1);
            cr::input::mouseLook::require(checkOwner(L, "requireMouseMode"), wanted);
            return 0;
        }

        int mouseToCStick(lua_State *L) {
            const bool wanted = luaL_checkboolean(L, 1);
            cr::input::mouseLook::routeToSubstick(checkOwner(L, "mouseToCStick"), wanted);
            return 0;
        }

        int mouseModeRequired(lua_State *L) {
            lua_pushboolean(L, cr::input::mouseLook::enabled() ? 1 : 0);
            return 1;
        }

        int setClipboard(lua_State *L) {
            const char *text = luaL_checkstring(L, 1);
            lua_pushboolean(L, SDL_SetClipboardText(text) ? 1 : 0);
            return 1;
        }

        int usesKeyboard(lua_State *L) {
            lua_pushboolean(L, s_inputContext.activeDevice == rainfall::input::Device::KeyboardMouse ? 1 : 0);
            return 1;
        }
    }

    namespace api {
        void handleInputEvent(const SDL_Event *event) {
            if (event == nullptr)
                return;
            int code = 0;
            if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat)
                code = event->key.scancode;
            else if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && cr::input::mouseLook::buttonsActive())
                code = cr::input::MouseKeyBase + event->button.button;
            if (code == 0)
                return;
            const auto it = sKeyBinds.find(code);
            if (it == sKeyBinds.end() || !keysReachGameplay())
                return;
            uiEmit(it->second.modId, "key/" + it->second.action, {});
        }

        void releaseInput(std::string_view modId) {
            for (auto it = sKeyBinds.begin(); it != sKeyBinds.end();) {
                if (it->second.modId == modId) {
                    const int scancode = it->first;
                    it = sKeyBinds.erase(it);
                    syncKeyClaim(scancode);
                } else {
                    ++it;
                }
            }
            for (auto it = sKeyMaps.begin(); it != sKeyMaps.end();) {
                if (it->second.modId == modId) {
                    applyKeyMap(it->first, KeyMap{});
                    it = sKeyMaps.erase(it);
                } else {
                    ++it;
                }
            }
            for (auto it = sClearedKeys.begin(); it != sClearedKeys.end();) {
                const int scancode = it->first;
                if (const auto owner = it->second.find(modId); owner != it->second.end())
                    it->second.erase(owner);
                it = it->second.empty() ? sClearedKeys.erase(it) : std::next(it);
                syncKeyClaim(scancode);
            }
            cr::input::mouseLook::require(modId, false);
            cr::input::mouseLook::routeToSubstick(modId, false);
        }
    }

    bool keyMappedInPlay(int scancode) {
        return sKeyMaps.contains(scancode) && keysReachGameplay();
    }

    int openCourageInput(lua_State *L) {
        lua_createtable(L, 0, 17);
        lua::setFunction(L, "pad_trigger", padTrigger);
        lua::setFunction(L, "pad_hold", padHold);
        lua::setFunction(L, "stick", padStick);
        lua::setFunction(L, "key_down", keyDown);
        lua::setFunction(L, "bindKey", bindKey);
        lua::setFunction(L, "unbindKey", unbindKey);
        lua::setFunction(L, "keyHeld", keyHeld);
        lua::setFunction(L, "mapKey", mapKey);
        lua::setFunction(L, "unmapKey", unmapKey);
        lua::setFunction(L, "clearKey", clearKey);
        lua::setFunction(L, "restoreKey", restoreKey);
        lua::setFunction(L, "requireMouseMode", requireMouseMode);
        lua::setFunction(L, "mouseModeRequired", mouseModeRequired);
        lua::setFunction(L, "mouseToCStick", mouseToCStick);
        lua::setFunction(L, "usesKeyboard", usesKeyboard);
        lua::setFunction(L, "setClipboard", setClipboard);
        lua_createtable(L, 0, static_cast<int>(std::size(kButtons)));
        for (const ButtonName &button: kButtons) {
            lua_pushnumber(L, button.mask);
            lua_setfield(L, -2, button.name);
        }
        lua_setreadonly(L, -1, true);
        lua_setfield(L, -2, "BUTTON");
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
