#include "cr/accessibility/accessibility.hpp"

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include "features.hpp"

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
#ifdef CR_VOICE
    descriptions::tick();
    placelist::tick();
    status::tick();
#endif
}

}  // namespace cr::accessibility
