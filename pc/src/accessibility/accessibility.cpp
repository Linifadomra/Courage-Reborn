#include "cr/accessibility/accessibility.hpp"

#include "cr/accessibility/voice.hpp"

#include "narration/dialogue.hpp"
#include "nearby/nearby.hpp"

namespace cr::accessibility {

void tick() {
    narration::dialogue::tick();
    nearby::tick();
}

void shutdown() {
    voice::shutdown();
}

}  // namespace cr::accessibility
