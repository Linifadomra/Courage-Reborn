#pragma once

#include "dolphin/types.h"

#include <string>
#include <string_view>

namespace cr::accessibility::text {
void appendCharacter(std::string& out, int code);
void appendIcon(std::string& out, u32 tag);
[[nodiscard]] std::string tidy(std::string_view text);
}  // namespace cr::accessibility::text
