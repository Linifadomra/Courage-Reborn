#include "cr/accessibility/narration.hpp"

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

}  // namespace cr::accessibility::narration
