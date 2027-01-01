#include "message_reader.hpp"

#include "d/d_meter2_info.h"
#include "d/d_msg_class.h"
#include "d/d_msg_object.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <iterator>
#include <string_view>
#include <utility>

namespace cr::accessibility {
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

std::string trimSpaces(std::string_view text) {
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

struct Reference final : jmessage_tReference {
    explicit Reference(const jmessage_tReference& game) : jmessage_tReference(game) {
        onSelectSetCancelFlag();
    }
    ~Reference() override { mpStick = nullptr; }
};

bool isInlineOption(u32 tag) {
    return tag == MSGTAG_INLINE_2_FIRST || tag == MSGTAG_INLINE_2_NEXT ||
           tag == MSGTAG_INLINE_3_FIRST || tag == MSGTAG_INLINE_3_NEXT;
}

void punctuatePriceTag(std::string& line) {
    const size_t digit = line.find_last_of("0123456789");
    if (digit != std::string::npos && line[digit + 1] == ' ') {
        const size_t name = line.find_last_not_of(' ', line.find_last_of(' ', digit));
        if (name != std::string::npos && line[name] != ':' && line[name] != '!') {
            line.insert(name + 1, ",");
        }
    }
    if (std::isalpha(static_cast<unsigned char>(line.back()))) {
        line += '.';
    }
}

class MessageReader final : public jmessage_tMeasureProcessor {
public:
    MessageReader(Reference& reference, bool isPriceTag)
        : jmessage_tMeasureProcessor(&reference), isPriceTag_(isPriceTag) {}

    [[nodiscard]] Message takeMessage() {
        for (std::string& page : message_.pages) {
            page = trimSpaces(page);
        }
        for (std::string& option : message_.options) {
            option = trimSpaces(option);
            if (option.ends_with('.') && !option.ends_with("..")) {
                option.pop_back();
            }
        }
        return std::move(message_);
    }

    void do_begin(const void*, const char*) override {}
    void do_end() override {}

    void do_character(int code) override {
        jmessage_tMeasureProcessor::do_character(code);
        if (code == '\n' && isInline_) {
            isInline_ = false;
            isInOption_ = false;
        }
        if (code == '\n' && std::exchange(isPriceTag_, false) && !currentText().empty()) {
            punctuatePriceTag(currentText());
        }
        appendCharacter(currentText(), code);
    }

    bool do_tag(u32 tag, const void* data, u32 size) override {
        if (tag == MSGTAG_AUTOBOX || tag == MSGTAG_UNK_3) {
            return true;
        }
        if (tag == MSGTAG_SELECT_2WAY || tag == MSGTAG_SELECT_3WAY || isInlineOption(tag)) {
            message_.options.emplace_back();
            isInOption_ = true;
            isInline_ = isInlineOption(tag);
        } else {
            appendIcon(currentText(), tag);
        }
        const bool isSymbol = tag >= (MSGTAG_GROUP(6) | MSGTAG_MALE_ICON) &&
                              tag <= (MSGTAG_GROUP(6) | MSGTAG_THIN_DOWN_ARROW);
        return isSymbol || jmessage_tMeasureProcessor::do_tag(tag, data, size);
    }

private:
    std::string& currentText() {
        if (isInOption_) {
            return message_.options.back();
        }
        const size_t page = field_0x40;
        if (message_.pages.size() <= page) {
            message_.pages.resize(page + 1);
        }
        return message_.pages[page];
    }

    Message message_;
    bool isInOption_ = false;
    bool isInline_ = false;
    bool isPriceTag_;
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

Message readMessage(dMsgObject_c& object) {
    const jmessage_tSequenceProcessor& sequence = *object.mpSeqProc;
    Reference reference(*object.mpRefer);
    const auto& entry = *static_cast<const JMSMesgEntry_c*>(sequence.mpEntry);
    MessageReader reader(reference, dMeter2Info_isShopTalkFlag() && entry.output_type == 1);
    reader.process_messageEntryText(&sequence, sequence.mpEntry, sequence.mpText);
    return reader.takeMessage();
}

}  // namespace cr::accessibility
