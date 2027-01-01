#ifdef CR_VOICE

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/input/setup.hpp"
#include "cr/freecam/freecam.hpp"

#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"

#include "../places.hpp"
#include "route.hpp"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>
#include <rainfall/input/backend/input_backend.h>
#include <rainfall/input/hooks.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace cr::accessibility::placelist {
namespace {

using Clock = std::chrono::steady_clock;
using places::Place;
using rainfall::input::SourceType;

constexpr rainfall::input::Binding kListButtons[] = {
    {SourceType::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
    {SourceType::Keyboard, SDL_SCANCODE_N},
};

constexpr unsigned kListPadButtons = PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT | PAD_BUTTON_UP |
                                     PAD_BUTTON_DOWN | PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_X;

struct Category {
    Cue cue;
    const char* label;
};

constexpr Category kCategories[] = {
    {Cue::Person, "People"},       {Cue::Exit, "Exits"},         {Cue::Door, "Doors"},
    {Cue::Ladder, "Ladders"},      {Cue::Epona, "Epona"},        {Cue::Chest, "Chests"},
    {Cue::Item, "Items"},          {Cue::Switch, "Switches"},    {Cue::Eye, "Eye switches"},
    {Cue::Wall, "Climbing walls"}, {Cue::Crawl, "Crawlspaces"},  {Cue::Enemy, "Enemies"},
    {Cue::Animal, "Animals"},      {Cue::Obstacle, "Obstacles"},
};
constexpr size_t kCategoryCount = std::size(kCategories);

constexpr f32 kMaxHeightAbove = 3000.0f;
constexpr f32 kArrivedDist = 160.0f;
constexpr f32 kArrivedHeight = 200.0f;
constexpr f32 kMinBeepDist = 150.0f;
constexpr f32 kMaxBeepDist = 3000.0f;
constexpr f32 kMinBeepMS = 150.0f;
constexpr f32 kMaxBeepMS = 800.0f;

struct Goal {
    u64 id;
    std::string name;
    cXyz position;
    Cue cue;
    const char* climb = nullptr;
    bool hasWarned = false;
};

bool s_wasListHeld = false;
bool s_isOpen = false;
unsigned s_heldButtons = 0;
unsigned s_maskedButtons = 0;
size_t s_categoryIndex = 0;
u64 s_selectedId = 0;
std::optional<Goal> s_goal;
Clock::time_point s_nextBeep;

void sayNow(const std::string& text) {
    voice::say(text, voice::Mode::Interrupt);
}

std::vector<Place> findListedPlaces() {
    const cXyz& from = dComIfGp_getPlayer(0)->current.pos;
    std::vector<Place> listed = places::findPlaces();
    std::erase_if(listed, [&](const Place& place) {
        const bool isInTheSky = place.position.y - from.y > kMaxHeightAbove;
        return place.isInactive || (place.cue < Cue::Exit && isInTheSky);
    });
    std::ranges::sort(listed, {}, [&](const Place& place) { return place.position.abs2(from); });
    return listed;
}

void showCategory(size_t step, const std::string& intro) {
    const std::vector<Place> listed = findListedPlaces();
    const auto isShown = [](const Place& place) {
        return place.cue == kCategories[s_categoryIndex].cue;
    };
    s_isOpen = !listed.empty();
    if (!s_isOpen) {
        sayNow("No places here");
        return;
    }
    while (std::ranges::none_of(listed, isShown)) {
        s_categoryIndex = (s_categoryIndex + step) % kCategoryCount;
    }
    const Place& nearest = *std::ranges::find_if(listed, isShown);
    s_selectedId = nearest.id;
    sayNow(intro + kCategories[s_categoryIndex].label + ", " +
           std::to_string(std::ranges::count_if(listed, isShown)) + ". " +
           places::describePlace(nearest));
}

void moveCategory(size_t step) {
    s_categoryIndex = (s_categoryIndex + step) % kCategoryCount;
    showCategory(step, "");
}

void moveSelection(int step) {
    std::vector<Place> shown = findListedPlaces();
    std::erase_if(shown,
                  [](const Place& place) { return place.cue != kCategories[s_categoryIndex].cue; });
    if (shown.empty()) {
        showCategory(1, "");
        return;
    }
    const auto last = std::ranges::find(shown, s_selectedId, &Place::id);
    const size_t index =
        last == shown.end() ? 0 : (last - shown.begin() + step + shown.size()) % shown.size();
    s_selectedId = shown[index].id;
    sayNow(std::to_string(index + 1) + " of " + std::to_string(shown.size()) + ". " +
           places::describePlace(shown[index]));
}

void startNavigation() {
    const std::vector<Place> listed = findListedPlaces();
    const auto selected = std::ranges::find(listed, s_selectedId, &Place::id);
    if (selected == listed.end()) {
        sayNow("That is gone now");
        return;
    }
    s_isOpen = false;
    s_goal = {s_selectedId, places::placeName(*selected), selected->position, selected->cue};
    route::clear();
    s_nextBeep = {};
    sayNow("Going to " + places::describePlace(*selected));
}

void stopNavigation(const std::string& text) {
    s_goal.reset();
    sayNow(text);
}

void readButtons(unsigned pressed, bool isListPressed) {
    if (pressed & PAD_BUTTON_LEFT) {
        moveCategory(kCategoryCount - 1);
    } else if (pressed & PAD_BUTTON_RIGHT) {
        moveCategory(1);
    } else if (pressed & PAD_BUTTON_UP) {
        moveSelection(-1);
    } else if (pressed & PAD_BUTTON_DOWN) {
        moveSelection(1);
    } else if (pressed & PAD_BUTTON_A) {
        startNavigation();
    } else if (isListPressed || (pressed & (PAD_BUTTON_B | PAD_BUTTON_X))) {
        s_isOpen = false;
        sayNow("Closed");
    }
}

void updateNavigation() {
    if (!dComIfGp_getPlayer(0) || dComIfGp_isEnableNextStage()) {
        stopNavigation("Navigation stopped, the area changed");
        return;
    }
    const Clock::time_point now = Clock::now();
    if (!places::hasControl() || freecam::active()) {
        return;
    }
    const route::Waypoint next = route::getNextWaypoint(s_goal->position, s_goal->cue);
    if (next.climb && next.climb != s_goal->climb) {
        sayNow(std::string("Climb here. ") + next.climb);
    }
    s_goal->climb = next.climb;
    if (next.isPartial && !std::exchange(s_goal->hasWarned, true)) {
        voice::say("No clear path found. The sound leads as close as it can, then points straight "
                   "at it.",
                   voice::Mode::Queue);
    }
    if (now < s_nextBeep) {
        return;
    }
    const std::vector<Place> places = places::findPlaces();
    const auto goal = std::ranges::find(places, s_goal->id, &Place::id);
    if (goal == places.end() || (goal->isInactive && goal->cue > Cue::Person)) {
        stopNavigation(s_goal->name + " is gone. Navigation stopped");
        return;
    }
    if (goal->isInactive) {
        return;
    }
    s_goal->position = goal->position;
    const cXyz delta = goal->position - dComIfGp_getPlayer(0)->current.pos;
    const f32 distance = delta.absXZ();
    if (distance < kArrivedDist && std::abs(delta.y) < kArrivedHeight) {
        cues::play(Cue::Arrival, cues::kVolume, 0);
        stopNavigation("You have reached your destination");
        return;
    }
    const f32 distanceRatio =
        std::clamp((next.distance - kMinBeepDist) / (kMaxBeepDist - kMinBeepDist), 0.0f, 1.0f);
    s_nextBeep = now + std::chrono::milliseconds(std::lround(
                           std::lerp(kMinBeepMS, kMaxBeepMS, std::sqrt(distanceRatio))));
    cues::play(Cue::Beacon, cues::kVolume, places::cameraAngleTo(next.position));
}

}  // namespace

void tick() {
    const bool isOn = Config::accessibility.place_list.value;
    if (!isOn && !s_maskedButtons) {
        s_goal.reset();
        return;
    }
    const bool isDown = std::ranges::any_of(kListButtons, rainfall::input::isBindingHeld);
    const bool isPressed = !std::exchange(s_wasListHeld, isDown) && isDown;
    unsigned held = 0;
    for (const auto& [action, button] : std::span(rainfall::input::kRfDefaultActionPadTable,
                                                  rainfall::input::kRfDefaultActionPadTableCount))
    {
        if (rainfall::input::isActionHeld(action)) {
            held |= button & kListPadButtons;
        }
    }
    const unsigned pressed = held & ~std::exchange(s_heldButtons, held);
    const bool canUse = isOn && places::hasControl() && !freecam::active();
    s_isOpen = s_isOpen && canUse;
    if (s_isOpen) {
        readButtons(pressed, isPressed);
    } else if (canUse && isPressed && s_goal) {
        stopNavigation("Navigation cancelled");
    } else if (canUse && isPressed) {
        showCategory(1, "Navigation. ");
    }
    const unsigned masked = s_isOpen ? kListPadButtons : s_maskedButtons & held;
    if (masked != s_maskedButtons) {
        input::SetMaskedButtons(masked);
        s_maskedButtons = masked;
    }
    if (s_goal) {
        updateNavigation();
    }
}

}  // namespace cr::accessibility::placelist

#endif
