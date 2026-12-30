#pragma once

#include "dolphin/types.h"

#include <string>
#include <string_view>

namespace cr::access::text {
void appendCharacter(std::string& out, int code);
void appendIcon(std::string& out, u32 tag);
[[nodiscard]] std::string tidy(std::string_view text);
}  // namespace cr::access::text
