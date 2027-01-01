#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"

#include "d/d_msg_class.h"
#include "d/d_msg_object.h"

#include "message_reader.hpp"

#include <optional>

namespace cr::accessibility::narration::dialogue {
namespace {

constexpr u16 kStatusOpening = 2;
constexpr u16 kStatusWriting = 6;
constexpr u16 kStatusTwoChoices = 8;
constexpr u16 kStatusThreeChoices = 9;
constexpr u16 kStatusFloating = 11;
constexpr u16 kStatusInlineChoices = 20;

struct State {
    u16 status = 0;
    const char* text = nullptr;
    Message message;
    std::optional<u8> option;
};

State s_state;

bool isShowing(u16 status) {
    return status == kStatusOpening || status == kStatusWriting || status == kStatusFloating;
}

bool isChoosing(u16 status) {
    return status == kStatusTwoChoices || status == kStatusThreeChoices ||
           status == kStatusInlineChoices;
}

void sayChoice(u8 position) {
    const std::vector<std::string>& options = s_state.message.options;
    if (options.empty() || s_state.option == position) {
        return;
    }
    const std::string selected = position < options.size() ? options[position] : "";
    if (s_state.option) {
        voice::say(selected, voice::Mode::Interrupt);
    } else {
        std::string line = "Choose: " + options.front();
        for (size_t i = 1; i < options.size(); i++) {
            line += ", or " + options[i];
        }
        line += selected.empty() ? "." : ". Selected: " + selected;
        voice::say(line, voice::Mode::Queue);
    }
    s_state.option = position;
}

}  // namespace

void tick() {
    dMsgObject_c* object =
        Config::accessibility.narration.value ? dMsgObject_getMsgObjectClass() : nullptr;
    if (!object) {
        s_state = {};
        return;
    }
    const u16 status = object->getStatusLocal();
    const char* text = object->mpSeqProc->mpText;
    const bool isStarting = isShowing(status) && !isShowing(s_state.status);
    const bool isNew = (isShowing(status) || isChoosing(status)) && text != s_state.text;
    if (isNew || isStarting) {
        s_state = {.text = text, .message = readMessage(*object)};
        const std::vector<std::string>& pages = s_state.message.pages;
        if (const size_t page = object->mpRefer->field_0x5d2; page < pages.size()) {
            voice::say(pages[page], voice::Mode::Interrupt);
        }
    } else if (isChoosing(status)) {
        sayChoice(object->mpRefer->getSelectPos());
    }
    s_state.status = status;
}

}  // namespace cr::accessibility::narration::dialogue
