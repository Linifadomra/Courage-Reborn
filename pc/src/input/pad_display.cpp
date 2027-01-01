#include "cr/input/pad_display.hpp"
#include "cr/core/config/config.hpp"
#include "m_Do/m_Do_controller_pad.h"
#include "rainfall/input/backend/gyro/gyro_aim.h"
#include <array>
#ifndef __SWITCH__
#include <SDL3/SDL_keyboard.h>
#endif

namespace {
    struct ActionButton {
        GCAction action;
        u32 button;
    };

    constexpr ActionButton actionButtons[] = {
        {GC_A, PAD_BUTTON_A},
        {GC_B, PAD_BUTTON_B},
        {GC_X, PAD_BUTTON_X},
        {GC_Y, PAD_BUTTON_Y},
        {GC_L, PAD_TRIGGER_L},
        {GC_R, PAD_TRIGGER_R},
        {GC_Z, PAD_TRIGGER_Z},
        {GC_START, PAD_BUTTON_START},
        {GC_DPAD_UP, PAD_BUTTON_UP},
        {GC_DPAD_DOWN, PAD_BUTTON_DOWN},
        {GC_DPAD_LEFT, PAD_BUTTON_LEFT},
        {GC_DPAD_RIGHT, PAD_BUTTON_RIGHT},
    };

    constexpr float STICK_HELD = 0.5f;
    constexpr float MIN_SHOWN_SECONDS = 1.0f / 15.0f;

    cr::input::display::PadState latest;
    std::array<float, GC_ACTION_COUNT> shownSeconds = {};

    cr::input::display::KeyStates pressedKeys;
    std::array<float, rainfall::input::kKeyCount> keyShownSeconds = {};

    bool isKeyDown(int scancode) {
#ifdef __SWITCH__
        return false;
#else
        return SDL_GetKeyboardState(nullptr)[scancode];
#endif
    }

    bool isGyroAiming() {
        float x = 0.0f;
        float y = 0.0f;
        return rainfall::gyroAim::getStickOverride(&x, &y);
    }

    float controllerAxis(float gameAxis, bool inverted) {
        return inverted ? -gameAxis : gameAxis;
    }

    void holdDirections(cr::input::display::PadState &state, GCAction negative, GCAction positive, float pushed) {
        state.held[negative] = pushed <= -STICK_HELD;
        state.held[positive] = pushed >= STICK_HELD;
    }

    cr::input::display::PadState readPad(const JUTGamePad &pad) {
        cr::input::display::PadState state;
        const bool cameraInverts = !isGyroAiming();
        state.stickX = controllerAxis(pad.getMainStickX(), Config::input.invert_x);
        state.stickY = controllerAxis(pad.getMainStickY(), Config::input.invert_y);
        state.cStickX = controllerAxis(pad.getSubStickX(), cameraInverts && Config::input.invert_x_camera);
        state.cStickY = controllerAxis(pad.getSubStickY(), cameraInverts && Config::input.invert_y_camera);
        mDoCPd_TRIGGER_CONV(pad.getAnalogL(), state.triggerL);
        mDoCPd_TRIGGER_CONV(pad.getAnalogR(), state.triggerR);

        for (const ActionButton &entry: actionButtons) {
            state.held[entry.action] = (pad.getButton() & entry.button) != 0;
        }
        holdDirections(state, GC_STICK_LEFT, GC_STICK_RIGHT, state.stickX);
        holdDirections(state, GC_STICK_DOWN, GC_STICK_UP, state.stickY);
        holdDirections(state, GC_CSTICK_LEFT, GC_CSTICK_RIGHT, state.cStickX);
        holdDirections(state, GC_CSTICK_DOWN, GC_CSTICK_UP, state.cStickY);
        return state;
    }
}

namespace cr::input::display {
    void record() {
        const JUTGamePad *pad = mDoCPd_c::getGamePad(PAD_1);
        if (!Config::display.input_display.value || pad == nullptr) {
            return;
        }

        const PadState state = readPad(*pad);
        for (int action = 0; action < GC_ACTION_COUNT; action++) {
            if (state.held[action] && !latest.held[action]) {
                shownSeconds[action] = MIN_SHOWN_SECONDS;
            }
        }
        latest = state;
    }

    PadState shown(float dt) {
        PadState state = latest;
        for (int action = 0; action < GC_ACTION_COUNT; action++) {
            if (shownSeconds[action] > 0.0f) {
                state.held[action] = true;
                shownSeconds[action] -= dt;
            }
        }
        return state;
    }

    void recordKey(int scancode) {
        if (!Config::display.input_display.value || scancode < 0 || scancode >= rainfall::input::kKeyCount) {
            return;
        }
        pressedKeys[scancode] = true;
        keyShownSeconds[scancode] = MIN_SHOWN_SECONDS;
    }

    KeyStates shownKeys(float dt) {
        KeyStates keys;
        for (int scancode = 0; scancode < rainfall::input::kKeyCount; scancode++) {
            pressedKeys[scancode] = pressedKeys[scancode] && isKeyDown(scancode);
            keys[scancode] = pressedKeys[scancode] || keyShownSeconds[scancode] > 0.0f;
            if (keyShownSeconds[scancode] > 0.0f) {
                keyShownSeconds[scancode] -= dt;
            }
        }
        return keys;
    }
}
