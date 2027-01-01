#include "cr/accessibility/accessibility.hpp"

#include "cr/accessibility/status.hpp"
#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include "aiming/aiming.hpp"
#include "aiming/epona.hpp"
#include "aiming/spinner.hpp"
#include "aiming/timing.hpp"
#include "descriptions/descriptions.hpp"
#include "edges/edges.hpp"
#include "goats/goats.hpp"
#include "narration/dialogue.hpp"
#include "narration/title.hpp"
#include "nearby/nearby.hpp"
#include "place_list/place_list.hpp"

namespace cr::accessibility {

void tick() {
    const AccessibilityConfig& settings = Config::accessibility;
    if (settings.narration.value || settings.descriptions.value || settings.place_list.value ||
        settings.status.value)
    {
        voice::open();
    }
    narration::dialogue::tick();
    narration::title::tick();
    nearby::tick();
    aiming::tick();
    aiming::timing::tick();
    aiming::epona::tick();
    aiming::spinner::tick();
    edges::tick();
    goats::tick();
    descriptions::tick();
#ifdef CR_VOICE
    placelist::tick();
    status::tick();
#endif
}

void shutdown() {
    voice::shutdown();
}

}  // namespace cr::accessibility
