#if CR_UI_CREACT

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/ui/bridge/module.hpp"

namespace cr::ui::bridge {
namespace {

class Narration final : public Module {
public:
    Narration() {
        on("narration/say", &Narration::say);
        if (!Config::game.play_style_chosen.value && accessibility::voice::hasScreenReader()) {
            Config::accessibility.narration.value = true;
        }
    }

private:
    static void say(const Json& message) {
        using accessibility::voice::Mode;
        const Mode mode = message.value("interrupt", false) ? Mode::Interrupt : Mode::Queue;
        accessibility::voice::say(message.value("text", ""), mode);
    }
};

CR_BRIDGE_MODULE(Narration)

}  // namespace
}  // namespace cr::ui::bridge

#endif
