#include "message_reader.hpp"

#include "d/d_meter2_info.h"
#include "d/d_msg_class.h"
#include "d/d_msg_object.h"

#include "text.hpp"

#include <cctype>
#include <utility>

namespace cr::accessibility {
namespace {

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

bool isOption(u32 tag) {
    return tag == MSGTAG_SELECT_2WAY || tag == MSGTAG_SELECT_3WAY || isInlineOption(tag);
}

bool isSymbol(u32 tag) {
    return tag >= (MSGTAG_GROUP(6) | MSGTAG_MALE_ICON) &&
           tag <= (MSGTAG_GROUP(6) | MSGTAG_THIN_DOWN_ARROW);
}

void endPriceTag(std::string& line) {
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

class Reader final : public jmessage_tMeasureProcessor {
public:
    Reader(Reference& reference, bool isPriceTag)
        : jmessage_tMeasureProcessor(&reference), isPriceTag_(isPriceTag) {}

    [[nodiscard]] Message take() {
        for (std::string& page : message_.pages) {
            page = text::tidy(page);
        }
        for (std::string& option : message_.options) {
            option = text::tidy(option);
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
        if (code == '\n' && std::exchange(isPriceTag_, false) && !target().empty()) {
            endPriceTag(target());
        }
        text::appendCharacter(target(), code);
    }

    bool do_tag(u32 tag, const void* data, u32 size) override {
        if (tag == MSGTAG_AUTOBOX || tag == MSGTAG_UNK_3) {
            return true;
        }
        if (isOption(tag)) {
            message_.options.emplace_back();
            isInOption_ = true;
            isInline_ = isInlineOption(tag);
        } else {
            text::appendIcon(target(), tag);
        }
        return isSymbol(tag) || jmessage_tMeasureProcessor::do_tag(tag, data, size);
    }

private:
    std::string& target() {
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

Message readMessage(dMsgObject_c& object) {
    const jmessage_tSequenceProcessor& sequence = *object.mpSeqProc;
    Reference reference(*object.mpRefer);
    const auto& entry = *static_cast<const JMSMesgEntry_c*>(sequence.mpEntry);
    Reader reader(reference, dMeter2Info_isShopTalkFlag() && entry.output_type == 1);
    reader.process_messageEntryText(&sequence, sequence.mpEntry, sequence.mpText);
    return reader.take();
}

}  // namespace cr::accessibility
