#include "cr/mod/api/hud.hpp"

#include "cr/core/render/viewport.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/lua_util.hpp"

#include "d/d_camera.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter2.h"
#include "d/d_meter2_draw.h"
#include "d/d_meter2_info.h"
#include "d/d_msg_object.h"
#include "f_op/f_op_camera_mng.h"
#include "m_Do/m_Do_graphic.h"

#include <lua.h>
#include <lualib.h>

#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <optional>
#include <set>
#include <string>

namespace cr::mod::api {
    namespace {
        struct ElementName {
            const char *name;
            HudElement element;
        };

        constexpr ElementName kElements[] = {
            {"hearts", HudElement::Hearts},
            {"magic", HudElement::Magic},
            {"rupees", HudElement::Rupees},
            {"buttons", HudElement::Buttons},
            {"minimap", HudElement::Minimap},
            {"lightdrops", HudElement::LightDrops},
            {"spurs", HudElement::Spurs},
            {"actionprompt", HudElement::ActionPrompt},
            {"rprompt", HudElement::RPrompt},
            {"zprompt", HudElement::ZPrompt},
            {"all", HudElement::All},
        };

        using ModSet = std::set<std::string, std::less<> >;

        std::array<ModSet, static_cast<size_t>(HudElement::Count)> sHiders;
        std::optional<HudRect> sMinimapRect;
        std::string sMinimapRectOwner;

        struct ButtonPromptState {
            int status;
            bool emphasis;
            unsigned meterStatus;
        };

        constexpr unsigned kMeterHudOff = 0x4000;
        constexpr unsigned kMeterMenuOpen = 0x8 | 0x10 | 0x20;
        constexpr unsigned kMeterFirstPerson = 0x80 | 0x1000 | 0x40000000;
        constexpr unsigned kMeterEventRunning = 0x40;
        constexpr unsigned kPromptBlocked = kMeterHudOff | kMeterMenuOpen | kMeterFirstPerson;

        struct PromptName {
            const char *name;
            PromptButton button;
        };

        constexpr PromptName kPromptButtons[] = {
            {"A", PromptButton::A},
            {"R", PromptButton::R},
            {"Z", PromptButton::Z},
        };

        std::array<std::optional<ButtonPromptState>, static_cast<size_t>(PromptButton::Count)> sButtonPrompts;
        bool sMidnaCalling = false;

        std::string latin1ToUtf8(const char *text) {
            std::string utf8;
            for (const char *cursor = text; *cursor != '\0'; cursor++) {
                const unsigned char byte = static_cast<unsigned char>(*cursor);
                if (byte < 0x80) {
                    utf8.push_back(static_cast<char>(byte));
                } else {
                    utf8.push_back(static_cast<char>(0xC0 | (byte >> 6)));
                    utf8.push_back(static_cast<char>(0x80 | (byte & 0x3F)));
                }
            }
            return utf8;
        }

        ModSet &hidersOf(HudElement element) {
            return sHiders[static_cast<size_t>(element)];
        }

        HudElement checkElement(lua_State *L, int index) {
            const char *name = luaL_checkstring(L, index);
            for (const ElementName &entry: kElements) {
                if (std::strcmp(name, entry.name) == 0)
                    return entry.element;
            }
            luaL_error(L, "Courage.Hud: unknown element \"%s\" (use hearts, magic, rupees, buttons, minimap, lightdrops, spurs, actionprompt, rprompt, zprompt or all)",
                       name);
            return HudElement::All;
        }

        const std::string &checkOwner(lua_State *L, const char *what) {
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Courage.Hud: %s needs an active mod", what);
            return owner;
        }

        int hide(lua_State *L) {
            const HudElement element = checkElement(L, 1);
            hidersOf(element).insert(checkOwner(L, "hide"));
            return 0;
        }

        int show(lua_State *L) {
            const HudElement element = checkElement(L, 1);
            hidersOf(element).erase(checkOwner(L, "show"));
            return 0;
        }

        int isHidden(lua_State *L) {
            lua_pushboolean(L, hudHidden(checkElement(L, 1)) ? 1 : 0);
            return 1;
        }

        int screenSize(lua_State *L) {
            lua_pushnumber(L, cr::render::viewport::GetHUDOrthoW());
            lua_pushnumber(L, cr::render::viewport::GetHUDOrthoH());
            return 2;
        }

        int setMinimapRect(lua_State *L) {
            const double x = luaL_checknumber(L, 1);
            const double y = luaL_checknumber(L, 2);
            const double w = luaL_checknumber(L, 3);
            const double h = luaL_checknumber(L, 4);
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) || w <= 0.0 || h <= 0.0)
                luaL_error(L, "Courage.Hud: setMinimapRect needs finite numbers and a positive width and height");
            sMinimapRectOwner = checkOwner(L, "setMinimapRect");
            sMinimapRect = HudRect{static_cast<float>(x), static_cast<float>(y), static_cast<float>(w),
                                   static_cast<float>(h)};
            return 0;
        }

        int clearMinimapRect(lua_State *L) {
            if (sMinimapRectOwner == checkOwner(L, "clearMinimapRect")) {
                sMinimapRect.reset();
                sMinimapRectOwner.clear();
            }
            return 0;
        }

        PromptButton checkPromptButton(lua_State *L, int index) {
            const char *name = luaL_optstring(L, index, "A");
            for (const PromptName &entry: kPromptButtons) {
                if (std::strcmp(name, entry.name) == 0)
                    return entry.button;
            }
            luaL_error(L, "Courage.Hud: unknown prompt button \"%s\" (use A, R or Z)", name);
            return PromptButton::A;
        }

        int actionPrompt(lua_State *L) {
            const PromptButton button = checkPromptButton(L, 1);
            const std::optional<ButtonPromptState> &stored = sButtonPrompts[static_cast<size_t>(button)];
            if (!stored || dMsgObject_isTalkNowCheck())
                return 0;
            const ButtonPromptState &prompt = *stored;
            const bool midna = button == PromptButton::Z && sMidnaCalling;
            const unsigned blocked = prompt.emphasis ? kPromptBlocked : kPromptBlocked | kMeterEventRunning;
            if ((prompt.status == 0 && !midna) || (prompt.meterStatus & blocked) != 0)
                return 0;
            dMeter2Draw_c *meterDraw = dMeter2Info_getMeterClass()->getMeterDrawPtr();
            const std::string text = latin1ToUtf8(meterDraw->getActionString(static_cast<u8>(prompt.status), 0, NULL));
            if (text.empty() && !midna)
                return 0;
            lua_createtable(L, 0, 4);
            lua_pushinteger(L, prompt.status);
            lua_setfield(L, -2, "id");
            lua_pushlstring(L, text.data(), text.size());
            lua_setfield(L, -2, "text");
            lua_pushboolean(L, prompt.emphasis ? 1 : 0);
            lua_setfield(L, -2, "emphasis");
            lua_pushboolean(L, midna ? 1 : 0);
            lua_setfield(L, -2, "midna");
            return 1;
        }

        float trimTargetHeight(dCamera_c &camera) {
            switch (camera.mTrimSize) {
            case 1:
                return camera.mCamSetup.VistaTrimHeight();
            case 2:
#if WIDESCREEN_SUPPORT
                if (mDoGph_gInf_c::isWide() && mDoGph_gInf_c::isWideZoom())
                    return 16.0f;
#endif
                return camera.mCamSetup.CinemaScopeTrimHeight();
            case 3:
                return camera.mCamSetup.CinemaScopeTrimHeight();
            default:
                return 0.0f;
            }
        }

        int letterbox(lua_State *L) {
            camera_process_class *process = inPlayScene() ? dComIfGp_getCamera(0) : nullptr;
            if (process == nullptr)
                return 0;
            dCamera_c &camera = process->mCamera;
            const bool shown = camera.mTrimSize >= 1 && camera.mTrimSize <= 3;
            lua_createtable(L, 0, 2);
            lua_pushboolean(L, shown ? 1 : 0);
            lua_setfield(L, -2, "shown");
            lua_pushnumber(L, trimTargetHeight(camera) / static_cast<float>(FB_HEIGHT));
            lua_setfield(L, -2, "height");
            return 1;
        }
    }

    bool hudHidden(HudElement element) {
        return !hidersOf(element).empty() || !hidersOf(HudElement::All).empty();
    }

    const HudRect *minimapRect() {
        return sMinimapRect ? &*sMinimapRect : nullptr;
    }

    void setButtonPrompt(PromptButton button, int status, bool emphasis, unsigned meterStatus) {
        sButtonPrompts[static_cast<size_t>(button)] = ButtonPromptState{status, emphasis, meterStatus};
    }

    void setMidnaCall(bool calling) {
        sMidnaCalling = calling;
    }

    void clearButtonPrompts() {
        sButtonPrompts.fill(std::nullopt);
        sMidnaCalling = false;
    }

    void releaseHud(std::string_view modId) {
        for (ModSet &hiders: sHiders) {
            if (const auto it = hiders.find(modId); it != hiders.end())
                hiders.erase(it);
        }
        if (sMinimapRectOwner == modId) {
            sMinimapRect.reset();
            sMinimapRectOwner.clear();
        }
    }

    int openCourageHud(lua_State *L) {
        lua_createtable(L, 0, 8);
        lua::setFunction(L, "hide", hide);
        lua::setFunction(L, "show", show);
        lua::setFunction(L, "isHidden", isHidden);
        lua::setFunction(L, "screenSize", screenSize);
        lua::setFunction(L, "setMinimapRect", setMinimapRect);
        lua::setFunction(L, "clearMinimapRect", clearMinimapRect);
        lua::setFunction(L, "actionPrompt", actionPrompt);
        lua::setFunction(L, "letterbox", letterbox);
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
