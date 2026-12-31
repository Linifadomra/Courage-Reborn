#pragma once

#include <string>

namespace cr::accessibility::voice {
enum class Mode { Queue, Interrupt };

void open();
void say(const std::string& text, Mode mode);
void stop();
bool isSpeaking();
bool hasScreenReader();
void shutdown();
}  // namespace cr::accessibility::voice
