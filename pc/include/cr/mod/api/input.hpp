#pragma once

#include <string_view>

union SDL_Event;

namespace cr::mod::api {
    void handleInputEvent(const SDL_Event *event);

    void releaseInput(std::string_view modId);
}
