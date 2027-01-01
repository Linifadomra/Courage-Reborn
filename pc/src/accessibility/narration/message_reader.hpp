#pragma once

#include <string>
#include <vector>

class dMsgObject_c;

namespace cr::accessibility {
struct Message {
    std::vector<std::string> pages;
    std::vector<std::string> options;
};

void appendCharacter(std::string& out, int code);
[[nodiscard]] Message readMessage(dMsgObject_c& object);
}  // namespace cr::accessibility
