#ifdef CR_VOICE

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"

#include "d/d_camera.h"
#include "d/d_com_inf_game.h"
#include "d/d_demo.h"
#include "d/d_msg_object.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_controller_pad.h"

#include "../narration/message_reader.hpp"
#include "scenes.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cr::accessibility::descriptions {
namespace {

constexpr f32 kMaxWaitFrames = 60.0f;
constexpr f32 kSameCameraDist = 10.0f;
constexpr u16 kEventStarted = 0x100;
constexpr u16 kBoxIdle = 1;
constexpr u16 kBoxFloating = 11;

struct State {
    bool isPlaying = false;
    bool isDemo = false;
    bool isSkipped = false;
    bool hasSpoken = false;
    f32 frame = 0.0f;
    u32 messageId = 0;
    const Shot* shot = nullptr;
    std::vector<Line> lines;
    f32 pendingSince = 0.0f;
    std::string pendingLine;
};

State s_state;

void replaceName(std::string& line, std::string_view key, const char* name) {
    std::string filled;
    for (; *name; name++) {
        appendCharacter(filled, static_cast<u8>(*name));
    }
    for (size_t at = line.find(key); at != std::string::npos;
         at = line.find(key, at + filled.size()))
    {
        line.replace(at, key.size(), filled);
    }
}

void sayPendingLine() {
    std::string& line = s_state.pendingLine;
    if (line.empty() || s_state.messageId != 0) {
        return;
    }
    replaceName(line, "{player}", dComIfGs_getPlayerName());
    replaceName(line, "{horse}", dComIfGs_getHorseName());
    voice::say(line, voice::Mode::Queue);
    line.clear();
    s_state.hasSpoken = true;
}

int currentRoomNo() {
    const int stay = dComIfGp_roomControl_getStayNo();
    return stay < 0 ? dComIfGp_getStartStageRoomNo() : stay;
}

void startScene() {
    const std::string_view name = dComIfGp_getEventManager().getRunEventName();
    const Place place = {dComIfGp_getStartStageName(), currentRoomNo(),
                         dComIfG_play_c::getLayerNo(0)};
    for (const Event& event : events()) {
        if (event.name == name && std::ranges::find(event.places, place) != event.places.end()) {
            s_state.isPlaying = true;
            s_state.isDemo = event.isDemo;
            s_state.lines = event.lines;
            return;
        }
    }
}

void startShot() {
    if (s_state.isSkipped || !dComIfGp_getCamera(0) || dCam_getBody()->Active()) {
        return;
    }
    const std::string_view stage = dComIfGp_getStartStageName();
    const int room = currentRoomNo();
    const cXyz eye = dCam_getBody()->Eye();
    for (const Shot& shot : shots()) {
        if (shot.room == room && &shot != s_state.shot && eye.abs(shot.camera) < kSameCameraDist &&
            shot.stage == stage)
        {
            s_state.isPlaying = true;
            s_state.isDemo = false;
            s_state.pendingSince -= s_state.frame;
            s_state.frame = 0.0f;
            s_state.shot = &shot;
            s_state.lines = shot.lines;
            return;
        }
    }
}

u32 takeClosedMessage() {
    dMsgObject_c* object = dMsgObject_getMsgObjectClass();
    const u16 status = object ? object->getStatusLocal() : kBoxIdle;
    const bool isOpen = status > kBoxIdle && status != kBoxFloating;
    const u32 before = std::exchange(s_state.messageId, isOpen ? object->getMessageIDLocal() : 0);
    if (before == 0 && s_state.messageId != 0) {
        s_state.pendingLine.clear();
    }
    return before == s_state.messageId ? 0 : before;
}

}  // namespace

void tick() {
    if (!Config::accessibility.descriptions.value) {
        s_state = {};
        return;
    }
    if (dComIfGp_isPauseFlag()) {
        return;
    }
    dEvt_control_c& control = *dComIfGp_getEvent();
    const bool isSkipped = control.mSkipTimer < 0.0f || control.checkSkipEdge();
    if (s_state.isPlaying) {
        const bool isTitleSilenced =
            (mDoCPd_c::getTrig(PAD_1) || vdt::isPaused()) && fopAcM_SearchByName(fpcNm_TITLE_e);
        if (isSkipped || isTitleSilenced) {
            if (isSkipped || s_state.hasSpoken) {
                voice::stop();
            }
            s_state = {};
            s_state.isSkipped = true;
        }
    }
    s_state.isSkipped |= isSkipped;
    if (control.chkEventFlag(kEventStarted) || !control.runCheck()) {
        sayPendingLine();
        s_state = {};
        if (control.runCheck()) {
            startScene();
        }
    }
    if (control.runCheck()) {
        startShot();
    }
    if (!s_state.isPlaying || vdt::isPaused()) {
        return;
    }
    const u32 closed = takeClosedMessage();
    if (!s_state.isDemo) {
        s_state.frame += DELTA_TIME;
    } else if (dDemo_c::getMode() != 0) {
        s_state.frame = dDemo_c::getFrameNoMsg();
    }
    std::erase_if(s_state.lines, [&](const Line& line) {
        const bool isDue = line.after ? line.after == closed : line.frame <= s_state.frame;
        if (isDue) {
            s_state.pendingSince = line.after ? s_state.frame : line.frame;
            s_state.pendingLine = line.text;
        }
        return isDue;
    });
    if (s_state.frame - s_state.pendingSince > kMaxWaitFrames) {
        s_state.pendingLine.clear();
    } else if (!s_state.pendingLine.empty() && !voice::isSpeaking()) {
        sayPendingLine();
    }
}

}  // namespace cr::accessibility::descriptions

#endif
