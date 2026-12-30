#include "cr/access/access.hpp"

#include "cr/core/config/config.hpp"

#include "dialogue.hpp"
#include "voice.hpp"

namespace cr::access {

void tick() {
    if (!Config::audio.narration.value) {
        shutdown();
        return;
    }
    dialogue::tick();
}

void shutdown() {
    dialogue::reset();
    voice::shutdown();
}

}  // namespace cr::access
