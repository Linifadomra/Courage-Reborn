#pragma once

#include <string_view>

namespace cr::input::mouseLook {
bool enabled();
void require(std::string_view owner, bool wanted);
void processEvent(void* event);
void update();
void tick();
float yawDegrees();
float pitchDegrees();
float wheelSteps();
bool middleClicked();
bool isCaptured();
bool buttonHeld(int button);
bool buttonsActive();
void routeToSubstick(std::string_view owner, bool wanted);
float substickX();
float substickY();
}
