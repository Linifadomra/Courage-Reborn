#pragma once

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    enum class HudElement {
        Hearts,
        Magic,
        Rupees,
        Buttons,
        Minimap,
        LightDrops,
        Spurs,
        ActionPrompt,
        RPrompt,
        ZPrompt,
        All,
        Count,
    };

    enum class PromptButton {
        A,
        R,
        Z,
        Count,
    };

    struct HudRect {
        float x;
        float y;
        float w;
        float h;
    };

    int openCourageHud(lua_State *L);

    bool hudHidden(HudElement element);

    const HudRect *minimapRect();

    void setButtonPrompt(PromptButton button, int status, bool emphasis, unsigned meterStatus);

    void setMidnaCall(bool calling);

    void clearButtonPrompts();

    void releaseHud(std::string_view modId);
}
