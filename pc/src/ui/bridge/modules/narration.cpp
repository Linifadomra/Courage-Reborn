#include "cr/ui/bridge/module.hpp"

#include "cr/accessibility/narration.hpp"
#include "cr/core/config/config.hpp"

namespace cr::ui::bridge {
    namespace {
        class Narration final : public Module {
        public:
            Narration() {
                on("narration/say", &Narration::say);

                if (!Config::game.play_style_chosen.value && accessibility::narration::hasScreenReader())
                    Config::accessibility.narration.value = true;
            }

        private:
            static void say(const Json &message) {
                accessibility::narration::say(message.value("text", ""), message.value("interrupt", false));
            }
        };

        CR_BRIDGE_MODULE(Narration)
    } // namespace
} // namespace cr::ui::bridge
