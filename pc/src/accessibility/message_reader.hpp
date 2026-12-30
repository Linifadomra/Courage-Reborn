#pragma once

#include <string>
#include <vector>

class dMsgObject_c;

namespace cr::accessibility {
struct Message {
    std::vector<std::string> pages;
    std::vector<std::string> options;
};

[[nodiscard]] Message readMessage(dMsgObject_c& object);
}  // namespace cr::accessibility
