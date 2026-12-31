#include "cr/accessibility/accessibility.hpp"

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include "narration/dialogue.hpp"
#include "nearby/nearby.hpp"

namespace cr::accessibility {

void tick() {
    if (Config::accessibility.narration.value) {
        voice::open();
    }
    narration::dialogue::tick();
    nearby::tick();
}

void shutdown() {
    voice::shutdown();
}

}  // namespace cr::accessibility
