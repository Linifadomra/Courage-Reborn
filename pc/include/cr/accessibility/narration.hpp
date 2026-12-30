#pragma once

#include <string>

namespace cr::accessibility::narration {
void tick();
void say(const std::string& text, bool interrupt);
void stop();
bool hasScreenReader();
}  // namespace cr::accessibility::narration
