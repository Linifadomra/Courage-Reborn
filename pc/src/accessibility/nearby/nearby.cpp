#include "nearby.hpp"

#include "SSystem/SComponent/c_lib.h"
#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_camera_mng.h"
#include "f_op/f_op_overlap_mng.h"

#include "../places.hpp"
#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"
#include "things.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <string>
#include <unordered_set>

namespace cr::accessibility::nearby {
namespace {

using Clock = std::chrono::steady_clock;

constexpr size_t kCueCount = static_cast<size_t>(Cue::Count);
constexpr auto kGap = std::chrono::milliseconds(300);
constexpr float kShortestWait = 900.0f;
constexpr float kLongestWait = 3000.0f;
constexpr float kLoudest = 0.6f;
constexpr float kQuietest = 0.15f;
constexpr float kForgetRatio = 1.4f;
constexpr float kMeter = 100.0f;

struct Reach {
    float sound;
    float name;
};

constexpr std::array<Reach, kCueCount> kReaches = {{
    {1500, 1000},
    {900, 500},
    {1500, 700},
    {1200, 700},
    {800, 500},
    {1500, 1000},
    {900, 500},
    {800, 400},
    {500, 0},
    {1000, 1000},
    {800, 400},
    {600, 300},
    {700, 700},
}};

constexpr const char* kDirections[] = {"ahead",  "ahead left",   "left",  "behind left",
                                       "behind", "behind right", "right", "ahead right"};

struct Nearest {
    places::Place place;
    float distance = INFINITY;
};

using Found = std::array<Nearest, kCueCount>;

Clock::time_point s_nextLook;
std::array<Clock::time_point, kCueCount> s_due;
std::unordered_set<u64> s_named;
std::array<u64, kCueCount> s_unsaid;

bool hasControl() {
    return dComIfGp_getPlayer(0) && !dComIfGp_isPauseFlag() && !vdt::isPaused() &&
           !dComIfGp_event_runCheck() && !dComIfGp_isEnableNextStage() && !fopOvlpM_IsDoingReq();
}

void offer(Found& found, const places::Place& place, bool isMissing) {
    const size_t cue = static_cast<size_t>(place.cue);
    const float distance = place.position.abs(dComIfGp_getPlayer(0)->current.pos);
    if (distance > kReaches[cue].name * kForgetRatio) {
        s_named.erase(place.id);
    }
    if (distance < found[cue].distance && distance <= kReaches[cue].sound && !isMissing) {
        found[cue] = {place, distance};
    }
}

int visit(void* process, void* data) {
    fopAc_ac_c& actor = *static_cast<fopAc_ac_c*>(process);
    if (const Thing* thing = findThing(actor)) {
        offer(*static_cast<Found*>(data),
              {fopAcM_GetID(&actor), thing->cue, actor.current.pos, nameOf(actor, *thing)},
              isMissing(actor, *thing));
    }
    return 1;
}

s16 turnTo(const cXyz& position) {
    camera_class* camera = dComIfGp_getCamera(0);
    const s16 view = cLib_targetAngleY(fopCamM_GetEye_p(camera), fopCamM_GetCenter_p(camera));
    const s16 angle = cLib_targetAngleY(&dComIfGp_getPlayer(0)->current.pos, &position);
    const s16 turn = static_cast<s16>(angle - view);
    return Config::enhancements.mirror_mode.value ? static_cast<s16>(-turn) : turn;
}

void sayName(const Nearest& nearest, s16 turn) {
    if (!Config::accessibility.narration.value) {
        return;
    }
    const size_t cue = static_cast<size_t>(nearest.place.cue);
    s_unsaid[cue] = voice::isSpeaking() ? nearest.place.id : 0;
    if (nearest.distance < kReaches[cue].name && !s_unsaid[cue] &&
        s_named.insert(nearest.place.id).second)
    {
        const int meters = static_cast<int>(std::lround(nearest.distance / kMeter));
        const char* direction = kDirections[static_cast<u16>(turn + 0x1000) >> 13];
        voice::say(places::nameOf(nearest.place) + ", " + std::to_string(meters) +
                       (meters == 1 ? " meter, " : " meters, ") + direction,
                   voice::Mode::Queue);
    }
}

}  // namespace

void tick() {
    const Clock::time_point now = Clock::now();
    if (!Config::accessibility.nearby.value || now < s_nextLook || !hasControl()) {
        return;
    }
    s_nextLook = now + kGap;
    Found found;
    fopAcIt_Executor(visit, &found);
    for (const places::Place& place : places::find()) {
        offer(found, place, false);
    }
    size_t next = kCueCount;
    Clock::time_point longest = now;
    for (size_t cue = 0; cue < kCueCount; cue++) {
        const places::Place& place = found[cue].place;
        if (place.id && place.id == s_unsaid[cue]) {
            sayName(found[cue], turnTo(place.position));
        }
        if (place.id && s_due[cue] <= longest) {
            next = cue;
            longest = s_due[cue];
            if (next == static_cast<size_t>(Cue::Enemy)) {
                break;
            }
        }
    }
    if (next == kCueCount) {
        return;
    }
    const float far = found[next].distance / kReaches[next].sound;
    const std::chrono::milliseconds wait(std::lround(std::lerp(kShortestWait, kLongestWait, far)));
    s_due[next] = now + wait;
    const s16 turn = turnTo(found[next].place.position);
    cues::play(static_cast<Cue>(next), std::lerp(kLoudest, kQuietest, far), turn);
    sayName(found[next], turn);
}

}  // namespace cr::accessibility::nearby
