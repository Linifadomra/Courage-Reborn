#include "text.hpp"

#include "d/d_msg_class.h"

#include <array>

namespace cr::accessibility::text {
namespace {

constexpr std::array<char16_t, 32> kWindows1252 = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
    0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0,
    0x2013, 0x2014, 0x02DC, 0,      0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178,
};

char16_t toUnicode(int code) {
    if (code >= 0x80 && code < 0xA0) {
        return kWindows1252[code - 0x80];
    }
    return code >= 0x20 && code <= 0xFF ? static_cast<char16_t>(code) : 0;
}

std::string_view iconName(u32 tag) {
    switch (tag) {
    case MSGTAG_ABTN:
    case MSGTAG_ABTN_STAR:
        return "A button";
    case MSGTAG_BBTN:
        return "B button";
    case MSGTAG_CSTICK:
        return "C stick";
    case MSGTAG_LBTN:
        return "L button";
    case MSGTAG_RBTN:
        return "R button";
    case MSGTAG_XBTN:
        return "X button";
    case MSGTAG_YBTN:
        return "Y button";
    case MSGTAG_ZBTN:
        return "Z button";
    case MSGTAG_XYBTN:
        return "X or Y button";
    case MSGTAG_YXBTN:
        return "Y or X button";
    case MSGTAG_DPAD:
        return "d-pad";
    case MSGTAG_STICK_CROSS:
        return "control stick";
    case MSGTAG_LEFT_ARROW:
        return "left";
    case MSGTAG_RIGHT_ARROW:
        return "right";
    case MSGTAG_UP_ARROW:
        return "up";
    case MSGTAG_DOWN_ARROW:
        return "down";
    case MSGTAG_STICK_UP:
        return "control stick up";
    case MSGTAG_STICK_DOWN:
        return "control stick down";
    case MSGTAG_STICK_LEFT:
        return "control stick left";
    case MSGTAG_STICK_RIGHT:
        return "control stick right";
    case MSGTAG_STICK_VERTICAL:
        return "control stick up and down";
    case MSGTAG_STICK_HORIZONTAL:
        return "control stick left and right";
    case MSGTAG_HEART:
        return "heart";
    case MSGTAG_GROUP(6) | MSGTAG_MALE_ICON:
        return "male";
    case MSGTAG_GROUP(6) | MSGTAG_FEMALE_ICON:
        return "female";
    default:
        return {};
    }
}

}  // namespace

void appendCharacter(std::string& out, int code) {
    const char16_t letter = toUnicode(code == '\n' ? ' ' : code);
    if (letter == 0) {
        return;
    }
    if (letter < 0x80) {
        out += static_cast<char>(letter);
    } else if (letter < 0x800) {
        out += static_cast<char>(0xC0 | letter >> 6);
        out += static_cast<char>(0x80 | (letter & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | letter >> 12);
        out += static_cast<char>(0x80 | (letter >> 6 & 0x3F));
        out += static_cast<char>(0x80 | (letter & 0x3F));
    }
}

void appendIcon(std::string& out, u32 tag) {
    const std::string name = std::string(iconName(tag)) + " ";
    if (name != " " && !out.ends_with(name)) {
        out.append(" ").append(name);
    }
}

std::string tidy(std::string_view text) {
    std::string out;
    for (const char letter : text) {
        if (letter != ' ' || (!out.empty() && out.back() != ' ')) {
            out += letter;
        }
    }
    if (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

}  // namespace cr::accessibility::text
