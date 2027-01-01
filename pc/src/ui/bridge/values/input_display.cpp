#include "cr/ui/bridge/module.hpp"

#include "cr/core/config/config.hpp"
#include "cr/input/pad_display.hpp"
#include "cr/ui/overlay.hpp"
#include "cr/ui/session.hpp"

#include <optional>

namespace cr::ui::bridge {
    namespace {
        struct ShownInput {
            input::display::PadState pad;
            input::display::KeyStates keys;
            bool keyboard = false;

            bool operator==(const ShownInput &other) const = default;
        };

        Json heldActions(const input::display::PadState &pad) {
            Json actions = Json::array();
            for (int action = 0; action < GC_ACTION_COUNT; ++action) {
                if (pad.held[action])
                    actions.push_back(action);
            }
            return actions;
        }

        Json keyNames(const input::display::KeyStates &keys) {
            Json names = Json::array();
            for (int scancode = 0; scancode < rainfall::input::kKeyCount; ++scancode) {
                if (keys[scancode])
                    names.push_back(
                        InputConfig::getBindingDisplayName({rainfall::input::SourceType::Keyboard, scancode}));
            }
            return names;
        }

        ShownInput shownInput(float dt) {
            const bool keyboard = overlay().keyboardUsedLast();
            const ShownInput shown = {input::display::shown(dt), input::display::shownKeys(dt), keyboard};
            return overlay().takesKeyboard() ? ShownInput{.keyboard = keyboard} : shown;
        }

        class InputDisplay final : public Module {
        public:
            InputDisplay() {
                on("input/display-watch", &InputDisplay::watch);
            }

            void tick(float dt) override {
                if (!watching_)
                    return;
                if (phase() != Phase::Game) {
                    sent_.reset();
                    return;
                }

                const ShownInput shown = shownInput(dt);
                if (sent_ == shown)
                    return;
                sent_ = shown;
                emitInput(shown);
            }

        private:
            void watch(const Json &message) {
                watching_ = message.value("active", false);
                sent_.reset();
            }

            void emitInput(const ShownInput &shown) const {
                const input::display::PadState &pad = shown.pad;
                emit({
                    {"type", "input/display"},
                    {"held", heldActions(pad)},
                    {"keys", keyNames(shown.keys)},
                    {"stick", {{"x", pad.stickX}, {"y", pad.stickY}}},
                    {"cStick", {{"x", pad.cStickX}, {"y", pad.cStickY}}},
                    {"triggerL", pad.triggerL},
                    {"triggerR", pad.triggerR},
                    {"keyboard", shown.keyboard},
                });
            }

            bool watching_ = false;
            std::optional<ShownInput> sent_;
        };

        CR_BRIDGE_MODULE(InputDisplay)
    }
}
