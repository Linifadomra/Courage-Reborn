#include "cr/input/mouse_look.hpp"

#include "cr/core/config/config.hpp"
#include "cr/core/input/setup.hpp"
#include "cr/freecam/freecam.hpp"
#if CR_UI_CREACT
#include "cr/ui/overlay.hpp"
#include "cr/ui/session.hpp"
#endif

#include "rainfall/input/backend/input_backend.h"
#include "rainfall/render/rf/render.hpp"
#include "rainfall/render/rf/renderer.h"
#include "rainfall/window.h"

#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "d/d_msg_object.h"

#ifndef __SWITCH__
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_keyboard.h>
#endif

#include <algorithm>
#include <functional>
#include <set>
#include <string>

namespace {
constexpr float degreesPerPixelAtFullSensitivity = 0.5f;
constexpr float maxYawDegreesPerTick = 170.0f;
constexpr float maxPitchDegreesPerTick = 90.0f;
constexpr float degreesForFullSubstick = 45.0f;

std::set<std::string, std::less<>> requesters;
std::set<std::string, std::less<>> substickRequesters;
float substickPosX = 0.0f;
float substickPosY = 0.0f;
bool captured = false;
float pendingX = 0.0f;
float pendingY = 0.0f;
float pendingWheel = 0.0f;
bool pendingMiddle = false;
float tickYaw = 0.0f;
float tickPitch = 0.0f;
float tickWheel = 0.0f;
bool tickMiddle = false;

bool inGame() {
#if CR_UI_CREACT
    return cr::ui::phase() == cr::ui::Phase::Game && !cr::ui::overlay().visible();
#else
    return true;
#endif
}

bool altHeld() {
#ifndef __SWITCH__
    return (SDL_GetModState() & SDL_KMOD_ALT) != 0;
#else
    return false;
#endif
}

bool wantsCapture() {
    return cr::input::mouseLook::enabled() && inGame() && rainfall::input::isWindowFocused() &&
           !cr::input::IsGameInputBlockedBy(cr::input::InputBlocker::Menu) && !cr::freecam::active() &&
           !dComIfGp_isPauseFlag() && dMeter2Info_getWindowStatus() == 0 && !altHeld();
}
}

namespace cr::input::mouseLook {
bool enabled() {
    return !requesters.empty();
}

void require(std::string_view owner, bool wanted) {
    if (wanted) {
        requesters.emplace(owner);
    } else if (const auto it = requesters.find(owner); it != requesters.end()) {
        requesters.erase(it);
    }
    rainfall::input::setMouseModeEnabled(enabled());
}

void processEvent(void* event) {
#ifdef __SWITCH__
    (void)event;
#else
    const SDL_Event* e = static_cast<const SDL_Event*>(event);
    if (!captured) {
        return;
    }
    if (e->type == SDL_EVENT_MOUSE_MOTION) {
        pendingX += e->motion.xrel;
        pendingY += e->motion.yrel;
    } else if (e->type == SDL_EVENT_MOUSE_WHEEL) {
        pendingWheel += e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y;
    } else if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN && e->button.button == SDL_BUTTON_MIDDLE) {
        pendingMiddle = true;
    }
#endif
}

void update() {
    const bool capture = wantsCapture();
    rainfall::Window& window = rainfall::renderer::getWindow();
    if (window) {
        if (capture && !window.getRelativeMouseMode()) {
            window.setRelativeMouseMode(true);
        } else if (!capture && captured) {
            window.setRelativeMouseMode(false);
        }
    }
    captured = capture;
    if (!captured) {
        pendingX = 0.0f;
        pendingY = 0.0f;
        pendingWheel = 0.0f;
        pendingMiddle = false;
    }
}

void tick() {
    tickYaw = 0.0f;
    tickPitch = 0.0f;
    tickWheel = 0.0f;
    tickMiddle = false;
    if (captured && rainfall::input::useMouse()) {
        tickWheel = pendingWheel;
        tickMiddle = pendingMiddle;
        const float degreesPerPixel = Config::input.mouse_sensitivity * degreesPerPixelAtFullSensitivity;
        const bool flipYaw = Config::input.invert_x_camera != rainfall::render::isMirrored();
        const float yaw = pendingX * degreesPerPixel * (flipYaw ? -1.0f : 1.0f);
        const float pitch = pendingY * degreesPerPixel * (Config::input.invert_y_camera ? 1.0f : -1.0f);
        if (substickRequesters.empty()) {
            tickYaw = std::clamp(yaw, -maxYawDegreesPerTick, maxYawDegreesPerTick);
            tickPitch = std::clamp(pitch, -maxPitchDegreesPerTick, maxPitchDegreesPerTick);
        } else {
            const float substickPerPixel = degreesPerPixel / degreesForFullSubstick;
            substickPosX = std::clamp(substickPosX + pendingX * substickPerPixel, -1.0f, 1.0f);
            substickPosY = std::clamp(substickPosY - pendingY * substickPerPixel, -1.0f, 0.0f);
        }
    }
    if (substickRequesters.empty() || !captured) {
        substickPosX = 0.0f;
        substickPosY = 0.0f;
    }
    pendingX = 0.0f;
    pendingY = 0.0f;
    pendingWheel = 0.0f;
    pendingMiddle = false;
}

float yawDegrees() {
    return tickYaw;
}

float pitchDegrees() {
    return tickPitch;
}

float wheelSteps() {
    return tickWheel;
}

bool isCaptured() {
    return captured;
}

bool buttonsActive() {
    return captured && !dMsgObject_isTalkNowCheck() && !dComIfGp_event_runCheck();
}

bool buttonHeld(int button) {
#ifndef __SWITCH__
    return buttonsActive() && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MASK(button)) != 0;
#else
    return false;
#endif
}

bool middleClicked() {
    return tickMiddle;
}

void routeToSubstick(std::string_view owner, bool wanted) {
    if (wanted) {
        substickRequesters.emplace(owner);
    } else if (const auto it = substickRequesters.find(owner); it != substickRequesters.end()) {
        substickRequesters.erase(it);
    }
}

float substickX() {
    return substickPosX;
}

float substickY() {
    return substickPosY;
}
}
