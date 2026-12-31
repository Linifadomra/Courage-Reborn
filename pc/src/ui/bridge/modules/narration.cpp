#include "cr/ui/bridge/module.hpp"

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

namespace cr::ui::bridge {
    namespace {
        class Narration final : public Module {
        public:
            Narration() {
                on("narration/say", &Narration::say);

                if (!Config::game.play_style_chosen.value && accessibility::voice::hasScreenReader())
                    Config::accessibility.narration.value = true;
            }

        private:
            static void say(const Json &message) {
                using accessibility::voice::Mode;
                accessibility::voice::say(message.value("text", ""), message.value("interrupt", false) ? Mode::Interrupt : Mode::Queue);
            }
        };

        CR_BRIDGE_MODULE(Narration)
    } // namespace
} // namespace cr::ui::bridge
