#pragma once

#include <string>

namespace cr::accessibility::voice {
enum class Mode { Queue, Interrupt };

void say(const std::string& text, Mode mode);
void shutdown();
}  // namespace cr::accessibility::voice
