#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include "d/actor/d_a_title.h"
#include "d/d_com_inf_game.h"
#include "f_pc/f_pc_name.h"

#include <utility>

namespace cr::accessibility::narration::title {
namespace {

constexpr u8 kLogoShown = 2;
constexpr u8 kPressStart = 3;

u8 s_state = 0;

u8 getTitleState(const daTitle_c& title);

template <u8 daTitle_c::* State>
struct TitleReader {
    friend u8 getTitleState(const daTitle_c& title) { return title.*State; }
};

template struct TitleReader<&daTitle_c::mProcID>;

}  // namespace

void tick() {
    const bool canShow = Config::accessibility.narration.value && dComIfGp_event_runCheck();
    const auto* title =
        static_cast<daTitle_c*>(canShow ? fopAcM_SearchByName(fpcNm_TITLE_e) : nullptr);
    const u8 state = title ? getTitleState(*title) : 0;
    const u8 before = std::exchange(s_state, state);
    if (state == before || (state != kLogoShown && state != kPressStart)) {
        return;
    }
    if (before != kLogoShown) {
        voice::say("The Legend of Zelda, Twilight Princess", voice::Mode::Queue);
    }
    if (state == kPressStart) {
        voice::say("Press Start", voice::Mode::Queue);
    }
}

}  // namespace cr::accessibility::narration::title
