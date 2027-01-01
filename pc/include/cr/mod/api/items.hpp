#pragma once

#include <cstdint>
#include <string_view>

struct lua_State;

namespace cr::mod::api {
    struct ItemPress {
        std::uint8_t trigger;
        std::uint8_t held;
    };

    int openCourageItems(lua_State *L);

    bool isGameItemId(std::string_view id);

    ItemPress takeItemPress();

    void tapItemButton(int button);

    void releaseItems(std::string_view modId);
}
