#include "place_list.hpp"

#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"

#include "../places.hpp"
#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/input/setup.hpp"
#include "cr/freecam/freecam.hpp"
#include "route.hpp"

#include <rainfall/input/backend/input_backend.h>
#include <rainfall/input/hooks.h>
#ifndef __SWITCH__
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>
#endif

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

#ifdef __SWITCH__
constexpr int kLeftStick = 7;
constexpr rainfall::input::Binding kListButtons[] = {{SourceType::GamepadButton, kLeftStick}};
#else
constexpr rainfall::input::Binding kListButtons[] = {
    {SourceType::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
    {SourceType::Keyboard, SDL_SCANCODE_N},
};
#endif

constexpr unsigned kUsed = PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT | PAD_BUTTON_UP | PAD_BUTTON_DOWN |
                           PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_X;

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

constexpr float kInTheSky = 3000.0f;
constexpr float kArrived = 160.0f;
constexpr float kArrivedHeight = 200.0f;
constexpr float kNear = 150.0f;
constexpr float kFar = 3000.0f;
constexpr float kShortestWait = 150.0f;
constexpr float kLongestWait = 800.0f;
constexpr float kVolume = 0.6f;

struct Goal {
    u64 id;
    std::string name;
    cXyz position;
    Cue cue;
    const char* climb = nullptr;
    bool isWarned = false;
};

bool s_wasDown = false;
bool s_isOpen = false;
unsigned s_held = 0;
unsigned s_masked = 0;
size_t s_category = 0;
u64 s_choice = 0;
std::optional<Goal> s_goal;
Clock::time_point s_nextBeep;

void answer(const std::string& text) {
    voice::say(text, voice::Mode::Interrupt);
}

std::vector<Place> findPresent() {
    const cXyz& from = dComIfGp_getPlayer(0)->current.pos;
    std::vector<Place> present = places::find();
    std::erase_if(present, [&](const Place& place) {
        const bool isInTheSky = place.position.y - from.y > kInTheSky;
        return place.isMissing || (place.cue < Cue::Exit && isInTheSky);
    });
    std::ranges::sort(present, {}, [&](const Place& place) { return place.position.abs2(from); });
    return present;
}

void showCategory(size_t step, const std::string& intro) {
    const std::vector<Place> present = findPresent();
    const auto isShown = [](const Place& place) {
        return place.cue == kCategories[s_category].cue;
    };
    s_isOpen = !present.empty();
    if (!s_isOpen) {
        answer("No places here");
        return;
    }
    while (std::ranges::none_of(present, isShown)) {
        s_category = (s_category + step) % kCategoryCount;
    }
    const Place& nearest = *std::ranges::find_if(present, isShown);
    s_choice = nearest.id;
    answer(intro + kCategories[s_category].label + ", " +
           std::to_string(std::ranges::count_if(present, isShown)) + ". " +
           places::describe(nearest));
}

void moveCategory(size_t step) {
    s_category = (s_category + step) % kCategoryCount;
    showCategory(step, "");
}

void moveChoice(int step) {
    std::vector<Place> shown = findPresent();
    std::erase_if(shown,
                  [](const Place& place) { return place.cue != kCategories[s_category].cue; });
    if (shown.empty()) {
        showCategory(1, "");
        return;
    }
    const auto last = std::ranges::find(shown, s_choice, &Place::id);
    const size_t index =
        last == shown.end() ? 0 : (last - shown.begin() + step + shown.size()) % shown.size();
    s_choice = shown[index].id;
    answer(std::to_string(index + 1) + " of " + std::to_string(shown.size()) + ". " +
           places::describe(shown[index]));
}

void start() {
    const std::vector<Place> present = findPresent();
    const auto choice = std::ranges::find(present, s_choice, &Place::id);
    if (choice == present.end()) {
        answer("That is gone now");
        return;
    }
    s_isOpen = false;
    s_goal = {s_choice, places::nameOf(*choice), choice->position, choice->cue};
    route::clear();
    s_nextBeep = {};
    answer("Going to " + places::describe(*choice));
}

void stop(const std::string& text) {
    s_goal.reset();
    answer(text);
}

void readButtons(unsigned pressed, bool isListPressed) {
    if (pressed & PAD_BUTTON_LEFT) {
        moveCategory(kCategoryCount - 1);
    } else if (pressed & PAD_BUTTON_RIGHT) {
        moveCategory(1);
    } else if (pressed & PAD_BUTTON_UP) {
        moveChoice(-1);
    } else if (pressed & PAD_BUTTON_DOWN) {
        moveChoice(1);
    } else if (pressed & PAD_BUTTON_A) {
        start();
    } else if (isListPressed || (pressed & (PAD_BUTTON_B | PAD_BUTTON_X))) {
        s_isOpen = false;
        answer("Closed");
    }
}

void lead() {
    if (!dComIfGp_getPlayer(0) || dComIfGp_isEnableNextStage()) {
        stop("Navigation stopped, the area changed");
        return;
    }
    const Clock::time_point now = Clock::now();
    if (!places::hasControl() || freecam::active()) {
        return;
    }
    const route::Next next = route::follow(s_goal->position, s_goal->cue);
    if (next.climb && next.climb != s_goal->climb) {
        answer(std::string("Climb here. ") + next.climb);
    }
    s_goal->climb = next.climb;
    if (next.isPartial && !std::exchange(s_goal->isWarned, true)) {
        voice::say("No clear path found. The sound leads as close as it can, then points straight "
                   "at it.",
                   voice::Mode::Queue);
    }
    if (now < s_nextBeep) {
        return;
    }
    const std::vector<Place> places = places::find();
    const auto goal = std::ranges::find(places, s_goal->id, &Place::id);
    if (goal == places.end() || (goal->isMissing && goal->cue > Cue::Person)) {
        stop(s_goal->name + " is gone. Navigation stopped");
        return;
    }
    if (goal->isMissing) {
        return;
    }
    s_goal->position = goal->position;
    const cXyz way = goal->position - dComIfGp_getPlayer(0)->current.pos;
    const float distance = way.absXZ();
    if (distance < kArrived && std::abs(way.y) < kArrivedHeight) {
        cues::play(Cue::Arrival, kVolume, 0);
        stop("You have reached your destination");
        return;
    }
    const float far = std::clamp((next.distance - kNear) / (kFar - kNear), 0.0f, 1.0f);
    s_nextBeep = now + std::chrono::milliseconds(
                           std::lround(std::lerp(kShortestWait, kLongestWait, std::sqrt(far))));
    cues::play(Cue::Beacon, kVolume, places::turnTo({.position = next.position}));
}

}  // namespace

void tick() {
    const bool isOn = Config::accessibility.place_list.value;
    if (!isOn && !s_masked) {
        s_goal.reset();
        return;
    }
    const bool isDown = std::ranges::any_of(kListButtons, rainfall::input::isBindingHeld);
    const bool isPressed = !std::exchange(s_wasDown, isDown) && isDown;
    unsigned held = 0;
    for (const auto& [action, button] : std::span(rainfall::input::kRfDefaultActionPadTable,
                                                  rainfall::input::kRfDefaultActionPadTableCount))
    {
        if (rainfall::input::isActionHeld(action)) {
            held |= button & kUsed;
        }
    }
    const unsigned pressed = held & ~std::exchange(s_held, held);
    const bool canUse = isOn && places::hasControl() && !freecam::active();
    s_isOpen = s_isOpen && canUse;
    if (s_isOpen) {
        readButtons(pressed, isPressed);
    } else if (canUse && isPressed && s_goal) {
        stop("Navigation cancelled");
    } else if (canUse && isPressed) {
        showCategory(1, "Navigation. ");
    }
    const unsigned masked = s_isOpen ? kUsed : s_masked & held;
    if (masked != s_masked) {
        input::SetMaskedButtons(masked);
        s_masked = masked;
    }
    if (s_goal) {
        lead();
    }
}

}  // namespace cr::accessibility::placelist
