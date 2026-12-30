#include "cr/accessibility/narration.hpp"

#include "../voice.hpp"
#include "cr/core/config/config.hpp"
#include "dialogue.hpp"

namespace cr::accessibility::narration {

void tick() {
    if (Config::accessibility.narration.value) {
        dialogue::tick();
    } else {
        dialogue::reset();
    }
}

void say(const std::string& text, bool interrupt) {
    voice::say(text, interrupt ? voice::Mode::Interrupt : voice::Mode::Queue);
}

void stop() {
    voice::stop();
}

bool hasScreenReader() {
    return voice::hasScreenReader();
}

}  // namespace cr::accessibility::narration
