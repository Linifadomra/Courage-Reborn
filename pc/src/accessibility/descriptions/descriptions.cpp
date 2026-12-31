#include "descriptions.hpp"

#if CR_UI_CREACT

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/frames/vdt.hpp"
#include "cr/ui/themes/paths.hpp"
#include "cr/ui/themes/theme.hpp"
#include "cr/utility/log.hpp"
#include "d/d_camera.h"
#include "d/d_com_inf_game.h"
#include "d/d_demo.h"
#include "d/d_msg_object.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_controller_pad.h"

#include "../text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

CR_FILENAME_LOGGER();

namespace cr::accessibility::descriptions {
namespace {

using Json = nlohmann::json;

constexpr f32 kLongestWait = 60.0f;
constexpr f32 kSamePlace = 10.0f;
constexpr u16 kEventStarted = 0x100;
constexpr u16 kBoxIdle = 1;
constexpr u16 kBoxFloating = 11;

struct Line {
    f32 frame = 0.0f;
    u32 after = 0;
    std::string text;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Line, frame, after, text)

struct State {
    bool isPlaying = false;
    bool isDemo = false;
    bool isSkipped = false;
    bool hasSpoken = false;
    f32 clock = 0.0f;
    u32 box = 0;
    Json camera;
    std::vector<Line> lines;
    Line waiting;
};

Json s_scenes;
State s_state;

void loadScenes() {
    std::ifstream file(ui::themes::builtInDir() / ui::themes::kDefaultId /
                       "cutscene_descriptions.json");
    s_scenes = Json::parse(file, nullptr, false);
    if (!s_scenes.is_object()) {
        LOG_ERROR("cutscene descriptions could not be read");
        s_scenes = Json::object();
    }
}

void fillIn(std::string& line, std::string_view key, const char* name) {
    std::string filled;
    for (; *name; name++) {
        text::appendCharacter(filled, static_cast<u8>(*name));
    }
    for (size_t at = line.find(key); at != std::string::npos;
         at = line.find(key, at + filled.size()))
    {
        line.replace(at, key.size(), filled);
    }
}

void sayWaiting() {
    std::string& line = s_state.waiting.text;
    if (line.empty() || s_state.box != 0) {
        return;
    }
    fillIn(line, "{player}", dComIfGs_getPlayerName());
    fillIn(line, "{horse}", dComIfGs_getHorseName());
    voice::say(line, voice::Mode::Queue);
    line.clear();
    s_state.hasSpoken = true;
}

int roomNo() {
    const int stay = dComIfGp_roomControl_getStayNo();
    return stay < 0 ? dComIfGp_getStartStageRoomNo() : stay;
}

void startScene() {
    const Json event = dComIfGp_getEventManager().getRunEventName();
    const Json place = {
        {"stage", dComIfGp_getStartStageName()},
        {"room", roomNo()},
        {"layer", dComIfG_play_c::getLayerNo(0)},
    };
    for (const Json& scene : s_scenes["events"]) {
        const Json& places = scene["places"];
        if (scene["event"] == event && std::ranges::find(places, place) != places.end()) {
            s_state.isPlaying = true;
            s_state.isDemo = scene["clock"] == "demo";
            scene["lines"].get_to(s_state.lines);
            return;
        }
    }
}

void startShot() {
    if (s_state.isSkipped || !dComIfGp_getCamera(0) || dCam_getBody()->Active()) {
        return;
    }
    const Json stage = dComIfGp_getStartStageName();
    const cXyz eye = dCam_getBody()->Eye();
    for (const Json& shot : s_scenes["shots"]) {
        const Json& camera = shot["camera"];
        if (shot["stage"] == stage && shot["room"] == roomNo() && camera != s_state.camera &&
            eye.abs(cXyz(camera[0], camera[1], camera[2])) < kSamePlace)
        {
            s_state.isPlaying = true;
            s_state.isDemo = false;
            s_state.waiting.frame -= s_state.clock;
            s_state.clock = 0.0f;
            s_state.camera = camera;
            shot["lines"].get_to(s_state.lines);
            return;
        }
    }
}

u32 closedBox() {
    dMsgObject_c* object = dMsgObject_getMsgObjectClass();
    const u16 status = object ? object->getStatusLocal() : kBoxIdle;
    const bool isOpen = status > kBoxIdle && status != kBoxFloating;
    const u32 before = std::exchange(s_state.box, isOpen ? object->getMessageIDLocal() : 0);
    if (before == 0 && s_state.box != 0) {
        s_state.waiting = {};
    }
    return before == s_state.box ? 0 : before;
}

}  // namespace

void tick() {
    if (!Config::accessibility.descriptions.value) {
        s_scenes = nullptr;
        s_state = {};
        return;
    }
    if (s_scenes.is_null()) {
        loadScenes();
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
        sayWaiting();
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
    const u32 closed = closedBox();
    if (!s_state.isDemo) {
        s_state.clock += DELTA_TIME;
    } else if (dDemo_c::getMode() != 0) {
        s_state.clock = dDemo_c::getFrameNoMsg();
    }
    std::erase_if(s_state.lines, [&](const Line& line) {
        const bool isDue = line.after ? line.after == closed : line.frame <= s_state.clock;
        if (isDue) {
            s_state.waiting = {line.after ? s_state.clock : line.frame, 0, line.text};
        }
        return isDue;
    });
    if (s_state.clock - s_state.waiting.frame > kLongestWait) {
        s_state.waiting = {};
    } else if (!s_state.waiting.text.empty() && !voice::isSpeaking()) {
        sayWaiting();
    }
}

}  // namespace cr::accessibility::descriptions

#else

namespace cr::accessibility::descriptions {
void tick() {}
}  // namespace cr::accessibility::descriptions

#endif
