#include "text.hpp"

#include "d/d_msg_class.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace cr::accessibility::text {
namespace {

constexpr int kMaleSign = 0xB2;
constexpr int kFemaleSign = 0xB3;

constexpr std::array<std::string_view, 32> kWindows1252 = {
    "€", "",  "‚", "ƒ", "„", "…", "†", "‡", "ˆ", "‰", "Š", "‹", "Œ", "", "Ž", "",
    "",  "‘", "’", "“", "”", "",  "–", "—", "˜", "",  "š", "›", "œ", "", "ž", "Ÿ",
};

struct Icon {
    u32 tag;
    std::string_view name;
};

constexpr Icon kIcons[] = {
    {MSGTAG_ABTN, "A button"},
    {MSGTAG_ABTN_STAR, "A button"},
    {MSGTAG_BBTN, "B button"},
    {MSGTAG_CSTICK, "C stick"},
    {MSGTAG_LBTN, "L button"},
    {MSGTAG_RBTN, "R button"},
    {MSGTAG_XBTN, "X button"},
    {MSGTAG_YBTN, "Y button"},
    {MSGTAG_ZBTN, "Z button"},
    {MSGTAG_XYBTN, "X or Y button"},
    {MSGTAG_YXBTN, "Y or X button"},
    {MSGTAG_DPAD, "d-pad"},
    {MSGTAG_STICK_CROSS, "control stick"},
    {MSGTAG_LEFT_ARROW, "left"},
    {MSGTAG_RIGHT_ARROW, "right"},
    {MSGTAG_UP_ARROW, "up"},
    {MSGTAG_DOWN_ARROW, "down"},
    {MSGTAG_STICK_UP, "control stick up"},
    {MSGTAG_STICK_DOWN, "control stick down"},
    {MSGTAG_STICK_LEFT, "control stick left"},
    {MSGTAG_STICK_RIGHT, "control stick right"},
    {MSGTAG_STICK_VERTICAL, "control stick up and down"},
    {MSGTAG_STICK_HORIZONTAL, "control stick left and right"},
    {MSGTAG_HEART, "heart"},
    {MSGTAG_GROUP(6) | MSGTAG_MALE_ICON, "male"},
    {MSGTAG_GROUP(6) | MSGTAG_FEMALE_ICON, "female"},
};

}  // namespace

void appendCharacter(std::string& out, int code) {
    if (code == '\n') {
        out += ' ';
    } else if (code == kMaleSign) {
        out += "male";
    } else if (code == kFemaleSign) {
        out += "female";
    } else if (code >= 0x20 && code < 0x80) {
        out += static_cast<char>(code);
    } else if (code >= 0x80 && code < 0xA0) {
        out += kWindows1252[code - 0x80];
    } else if (code >= 0xA0 && code <= 0xFF) {
        out += static_cast<char>(0xC0 | code >> 6);
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
}

void appendIcon(std::string& out, u32 tag) {
    const auto* icon = std::ranges::find(kIcons, tag, &Icon::tag);
    if (icon == std::end(kIcons)) {
        return;
    }
    const std::string name = std::string(icon->name) + " ";
    if (!out.ends_with(name)) {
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
