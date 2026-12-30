#include "cr/accessibility/accessibility.hpp"

#include "cr/accessibility/narration.hpp"

#include "voice.hpp"

namespace cr::accessibility {

void tick() {
    narration::tick();
}

void shutdown() {
    voice::shutdown();
}

}  // namespace cr::accessibility
