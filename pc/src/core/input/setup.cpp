#include "cr/core/input/setup.hpp"

#include "cr/input/dpad.hpp"
#include "cr/input/gyro.hpp"
#include "cr/input/mouse_look.hpp"
#include "rainfall/input/backend/input_backend.h"
#include "rainfall/input/gamepad.h"
#include "rainfall/input/local_source.hpp"

#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#if PC_MOD
#include "cr/mod/api/input.hpp"
#include "cr/mod/api/microphone.hpp"
#endif

#if PLATFORM_ANDROID
#include "cr/input/touch/touch_overlay_android.hpp"
#endif

#include <algorithm>
#include <array>
#include <map>
#include <set>

namespace {
    bool isIdle(const rainfall::pad::Status &status) {
        return status.button == 0 && status.triggerL == 0 && status.triggerR == 0 && status.analogA == 0 &&
               status.analogB == 0;
    }

    unsigned sMaskedButtons = 0;
    std::map<int, unsigned> sKeyButtons;

    struct StickPush {
        float x;
        float y;
    };

    std::map<int, StickPush> sKeySubsticks;
    unsigned sPulseButtons = 0;
    int sPulseReads = 0;

    bool modKeyHeld(int scancode) {
        return scancode >= cr::input::MouseKeyBase
                   ? cr::input::mouseLook::buttonHeld(scancode - cr::input::MouseKeyBase)
                   : rainfall::input::keyHeld(scancode);
    }

    void pushSubstick(rainfall::pad::Status *out) {
        float x = cr::input::mouseLook::substickX();
        float y = cr::input::mouseLook::substickY();
        for (const auto &[scancode, push]: sKeySubsticks) {
            if (modKeyHeld(scancode)) {
                x += push.x;
                y += push.y;
            }
        }
        if (x != 0.0f || y != 0.0f) {
            out->substickX = std::clamp(out->substickX + x, -1.0f, 1.0f);
            out->substickY = std::clamp(out->substickY + y, -1.0f, 1.0f);
        }
    }

    void pressKeyButtons(rainfall::pad::Status *out) {
        unsigned buttons = 0;
        for (const auto &[scancode, mask]: sKeyButtons) {
            if (modKeyHeld(scancode)) {
                buttons |= mask;
            }
        }
        out->button |= static_cast<u16>(buttons);
        if (buttons & PAD_TRIGGER_L) {
            out->triggerL = 255;
        }
        if (buttons & PAD_TRIGGER_R) {
            out->triggerR = 255;
        }
    }

    class GatedSource final : public rainfall::pad::ISource {
    public:
        void attach(ISource *inner, bool keyboard) {
            mInner = inner;
            mKeyboard = keyboard;
        }

        void block() {
            mState = State::Blocked;
            if (mInner != nullptr) {
                mInner->SetMotor(PAD_MOTOR_STOP_HARD);
            }
        }

        void unblock() {
            if (mState == State::Blocked) {
                mState = State::AwaitRelease;
            }
        }

        bool IsConnected() override { return mInner != nullptr && mInner->IsConnected(); }

        void Read(rainfall::pad::Status *out) override {
            if (mState == State::Blocked) {
                *out = {};
                return;
            }
            mInner->Read(out);
            if (mKeyboard) {
                pressKeyButtons(out);
                pushSubstick(out);
            }
            if (mState == State::AwaitRelease) {
                if (!isIdle(*out)) {
                    *out = {};
                    return;
                }
                mState = State::Open;
            }
            if (mKeyboard && sPulseReads > 0) {
                out->button |= static_cast<u16>(sPulseButtons);
                --sPulseReads;
            }
            out->button &= ~sMaskedButtons;
        }

        void ReadUngated(rainfall::pad::Status *out) {
            if (mInner != nullptr) {
                mInner->Read(out);
            }
        }

        void Reset() override { mInner->Reset(); }
        void SetMotor(u32 command) override { mInner->SetMotor(mState == State::Blocked ? PAD_MOTOR_STOP : command); }
        void Tick() override { mInner->Tick(); }

    private:
        enum class State {
            Open,
            Blocked,
            AwaitRelease,
        };

        ISource *mInner = nullptr;
        bool mKeyboard = false;
        State mState = State::Open;
    };

    std::array<GatedSource, PAD_MAX_CONTROLLERS> sGates;
    int sGateCount = 0;
    unsigned sBlockers = 0;

    void gateSources() {
        const int channels = std::min<int>(rainfall::pad::GetMaxChannels(), PAD_MAX_CONTROLLERS);
        for (int ch = 0; ch < channels; ch++) {
            rainfall::pad::ISource *inner = rainfall::pad::internal::getSource(ch);
            if (inner == nullptr) {
                continue;
            }
            sGates[ch].attach(inner, ch == 0);
            rainfall::pad::registerSource(ch, &sGates[ch]);
            sGateCount = ch + 1;
        }
    }

    std::set<int> sClaimedKeys;
    rainfall::input::Binding sGameBindings[GC_ACTION_COUNT][2];

    void refreshGameBindings() {
        for (int action = 0; action < GC_ACTION_COUNT; action++) {
            for (int slot = 0; slot < 2; slot++) {
                const rainfall::input::Binding binding = Config::input.bindings[action][slot];
                const bool claimed =
                    binding.type == rainfall::input::SourceType::Keyboard && sClaimedKeys.contains(binding.code);
                sGameBindings[action][slot] = claimed ? rainfall::input::bindingNone() : binding;
            }
        }
    }

    void scaleMouseToTickRate() {
        const float delta = cr::vdt::get();
        if (delta <= 0.0f) {
            return;
        }
        for (int ch = 0; ch < rainfall::input::kMaxGamepads; ch++) {
            if (rainfall::pad::LocalSource *src = rainfall::pad::getLocalSource(ch)) {
                src->SetMouseSensitivity(Config::input.mouse_sensitivity / delta);
            }
        }
    }
}

void cr::input::ProcessEvent(void* event) {
    cr::input::gyro::processEvent(event);
    cr::input::mouseLook::processEvent(event);
    rainfall::input::processEvent(event);
#if PC_MOD
    mod::api::handleInputEvent(static_cast<const SDL_Event*>(event));
    mod::api::MicrophoneManager::instance().handleEvent(static_cast<const SDL_Event*>(event));
#endif
}

void cr::input::Initialize() {
#if PLATFORM_ANDROID
    cr::input::touch::android::Install();
#endif
    rainfall::input::gamepadInitAttached();
    rainfall::pad::initLocalSources();
    gateSources();
    rainfall::pad::updateGamepadAssignments();

    Config::input.registerWithRainfall();
}

void cr::input::Tick() {
    refreshGameBindings();
    scaleMouseToTickRate();
#if PLATFORM_ANDROID
    cr::input::touch::android::Update();
#endif
    rainfall::pad::tickAll();
    rainfall::pad::updateGamepadAssignments();
    cr::input::dpad::update();
    cr::input::gyro::tick();
    cr::input::mouseLook::tick();
}

void cr::input::SetGameInputBlocked(InputBlocker blocker, bool blocked) {
    const unsigned bit = static_cast<unsigned>(blocker);
    const bool wasBlocked = sBlockers != 0;
    sBlockers = blocked ? (sBlockers | bit) : (sBlockers & ~bit);
    if (wasBlocked == (sBlockers != 0)) {
        return;
    }
    for (int ch = 0; ch < sGateCount; ch++) {
        if (sBlockers != 0) {
            sGates[ch].block();
        } else {
            sGates[ch].unblock();
        }
    }
}

void cr::input::SetMaskedButtons(unsigned buttons) {
    sMaskedButtons = buttons;
}

bool cr::input::IsGameInputBlockedBy(InputBlocker blocker) {
    return (sBlockers & static_cast<unsigned>(blocker)) != 0;
}

void cr::input::SetKeyClaimed(int scancode, bool claimed) {
    if (claimed) {
        sClaimedKeys.insert(scancode);
    } else {
        sClaimedKeys.erase(scancode);
    }
    refreshGameBindings();
}

void cr::input::SetKeyButtons(int scancode, unsigned buttons) {
    if (buttons != 0) {
        sKeyButtons.insert_or_assign(scancode, buttons);
    } else {
        sKeyButtons.erase(scancode);
    }
}

void cr::input::SetKeySubstick(int scancode, float x, float y) {
    if (x != 0.0f || y != 0.0f) {
        sKeySubsticks.insert_or_assign(scancode, StickPush{x, y});
    } else {
        sKeySubsticks.erase(scancode);
    }
}

void cr::input::PulseButtons(unsigned buttons, int reads) {
    sPulseButtons = buttons;
    sPulseReads = reads;
}

int cr::input::KeyboardKeyFor(int action, unsigned padButton) {
    for (const auto &[scancode, mask]: sKeyButtons) {
        if ((mask & padButton) != 0 && scancode < MouseKeyBase) {
            return scancode;
        }
    }
    if (action < 0 || action >= GC_ACTION_COUNT) {
        return 0;
    }
    refreshGameBindings();
    for (const rainfall::input::Binding &binding: sGameBindings[action]) {
        if (binding.type == rainfall::input::SourceType::Keyboard) {
            return binding.code;
        }
    }
    return 0;
}

rainfall::input::Binding* cr::input::GameBindings() {
    refreshGameBindings();
    return &sGameBindings[0][0];
}

bool cr::input::ReadRawPad(int channel, rainfall::pad::Status* out) {
    if (channel < 0 || channel >= sGateCount) {
        return false;
    }
    sGates[channel].ReadUngated(out);
    return true;
}

bool cr::input::PollBindingCapture(bool keyboard, bool gamepad, rainfall::input::Binding &captured) {
    if (keyboard) {
        int key = 0;
        if (rainfall::input::pollLastPressedKey(&key) && InputConfig::isListenCandidate(key)) {
            captured = {rainfall::input::SourceType::Keyboard, key};
            return true;
        }
    }
    if (gamepad) {
        int device = -1;
        if (rainfall::input::pollLastGamepadInput(&device, &captured)) {
            return true;
        }
    }
    return false;
}
