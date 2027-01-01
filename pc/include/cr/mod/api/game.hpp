#pragma once

#include <string_view>

namespace cr::mod::api {
    enum class Menu {
        Items,
        Collection,
        Map,
        Count,
    };

    bool interceptMenuOpen(Menu menu);

    void releaseGame(std::string_view modId);
}
