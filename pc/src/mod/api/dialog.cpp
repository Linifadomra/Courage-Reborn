#include "cr/mod/api/dialog.hpp"

#include "cr/mod/api/npcs.hpp"
#include "cr/mod/api/world_actions.hpp"
#include "cr/mod/api/world_props.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/events.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/runtime.hpp"

#include "SSystem/SComponent/c_xyz.h"
#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"
#include "d/d_msg_flow.h"
#include "d/d_msg_object.h"
#include "delta_time.h"
#include "f_op/f_op_actor_mng.h"
#include "f_op/f_op_msg.h"
#include "f_op/f_op_msg_mng.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_audio.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <list>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr u32 kMidnaMessage = 2030;
        constexpr s16 kMidnaFlow = 0xBB9;
        constexpr u32 kNoSelectMessage = 1000;
        constexpr int kMidnaPoseFirst = 0x1F;
        constexpr unsigned char kControlCode = 0x1A;
        constexpr std::size_t kLineWidth = 34;
        constexpr std::size_t kMaxLineBytes = 400;
        constexpr int kMaxLines = 16;
        constexpr std::size_t kMaxQueued = 8;
        constexpr int kAbandonedFrames = 60;
        constexpr u16 kTurnBackEventFlag = 0x400;
        constexpr u16 kTurnBackEventPriority = 0x14F;
        constexpr u32 kWalkDemoMode = 3;
        constexpr f32 kArrivedDistance = 50.0f;
        constexpr f32 kTurnBackTicks = 240.0f;
        constexpr u32 kNpcMessage = 3000;
        constexpr s16 kNpcFlow = 3000;
        constexpr u32 kSpiritMessage = 3205;
        constexpr f32 kNpcTalkRange = 1000.0f;
        constexpr int kNpcWaitFrames = 600;
        constexpr int kNpcSilentFrames = 90;
        constexpr int kNpcStalledFrames = 600;
        constexpr std::chrono::seconds kNpcReleaseTime{3};
        constexpr int kMaxVoice = 0xFF;
        constexpr f32 kHoldTicks = 4.0f;
        constexpr int kMinChoices = 2;
        constexpr int kMaxChoices = 3;
        constexpr std::size_t kMaxChoiceBytes = 32;
        constexpr char kAwaitChoiceTag[] = {0x1A, 0x05, 0x00, 0x00, 0x20};
        constexpr char kTwoWayTag = 0x08;
        constexpr char kThreeWayTag = 0x09;

        using Clock = std::chrono::steady_clock;

        enum class Phase {
            Waiting,
            Opening,
            Showing,
            Holding,
            Closing,
            Closed,
            TurningBack,
        };

        struct Request {
            int handle;
            std::string modId;
            std::vector<std::string> lines;
            fpc_ProcID sceneId;
            bool turnsBack;
            cXyz backTo;
            fpc_ProcID npcId = static_cast<fpc_ProcID>(fpcM_ERROR_PROCESS_ID_e);
            u8 voice = 0;
            DialogChoices choices;
            int choice = 0;
            bool reported = false;
        };

        struct Append {
            const dMsgFlow_c *flow;
            Request request;
        };

        struct Finished {
            int handle;
            bool shown;
            int choice;
            fpc_ProcID npcId;
        };

        std::list<Request> sQueue;
        std::list<Request> sSpoken;
        std::optional<Request> sReply;
        f32 sHoldTicks = 0.0f;
        std::vector<Finished> sFinished;
        Phase sPhase = Phase::Waiting;
        std::size_t sLine = 0;
        bool sPosed = false;
        fpc_ProcID sMessage = fpcM_ERROR_PROCESS_ID_e;
        int sIdleFrames = 0;
        f32 sTurnBackTicks = 0.0f;
        int sLastHandle = 0;
        const dMsgFlow_c *sFlow = nullptr;
        std::optional<Append> sAppend;
        fpc_ProcID sTalkNpc = fpcM_ERROR_PROCESS_ID_e;
        int sWaitFrames = 0;
        int sSilentFrames = 0;
        std::unordered_map<s16, u8> sVoices;
        bool sSelfRun = false;
        bool sOwnsTalk = false;
        fpc_ProcID sReleaseNpc = fpcM_ERROR_PROCESS_ID_e;
        Clock::time_point sReleaseAt;

        bool frontIsNpc() {
            return !sQueue.empty() && sQueue.front().npcId != fpcM_ERROR_PROCESS_ID_e;
        }

        bool frontIsSpirit() {
            if (!frontIsNpc())
                return false;
            fopAc_ac_c *npc = fopAcM_SearchByID(sQueue.front().npcId);
            return npc && fopAcM_GetName(npc) == fpcNm_NPC_SEIREI_e;
        }

        u32 frontMessage() {
            if (frontIsSpirit())
                return kSpiritMessage;
            return frontIsNpc() ? kNpcMessage : kMidnaMessage;
        }

        s16 frontFlow() {
            return frontIsNpc() ? kNpcFlow : kMidnaFlow;
        }

        u8 voiceOf(fopAc_ac_c *npc) {
            const auto learned = sVoices.find(fopAcM_GetName(npc));
            return learned != sVoices.end() ? learned->second : 0;
        }

        bool talkEventRuns() {
            return dComIfGp_event_runCheck() && dComIfGp_getEvent()->getMode() == dEvt_mode_TALK_e;
        }

        bool talkingTo(fopAc_ac_c *npc) {
            if (!dComIfGp_event_runCheck())
                return false;
            return npc->eventInfo.checkCommandTalk() || (talkEventRuns() && dComIfGp_getEvent()->getPt2() == npc);
        }

        bool messageShowing() {
            return dMsgObject_getMsgObjectClass() && dMsgObject_isTalkNowCheck();
        }

        fpc_ProcID playSceneId() {
            base_process_class *scene = fpcM_SearchByName(static_cast<s16>(fpcNm_PLAY_SCENE_e));
            return scene ? scene->id : fpcM_ERROR_PROCESS_ID_e;
        }

        void releasePlayer() {
            if (sPhase != Phase::TurningBack)
                return;
            dComIfGp_event_reset();
            if (daPy_py_c *link = daPy_getLinkPlayerActorClass())
                link->cancelOriginalDemo();
        }

        std::size_t controlLength(std::string_view text, std::size_t at) {
            if (at + 1 >= text.size())
                return text.size() - at;
            const std::size_t length = static_cast<unsigned char>(text[at + 1]);
            return std::min(std::max<std::size_t>(length, 2), text.size() - at);
        }

        std::size_t sequenceLength(unsigned char lead) {
            if ((lead & 0xE0) == 0xC0)
                return 2;
            if ((lead & 0xF0) == 0xE0)
                return 3;
            if ((lead & 0xF8) == 0xF0)
                return 4;
            return 0;
        }

        void appendCodePoint(std::string &out, u32 codePoint) {
            switch (codePoint) {
            case 0x2018:
            case 0x2019:
                out.push_back('\'');
                break;
            case 0x201C:
            case 0x201D:
                out.push_back('"');
                break;
            case 0x2013:
            case 0x2014:
                out.push_back('-');
                break;
            case 0x2026:
                out.append("...");
                break;
            default:
                out.push_back(codePoint < 0x100 ? static_cast<char>(codePoint) : '?');
                break;
            }
        }

        std::string toMessageBytes(std::string_view text) {
            std::string out;
            out.reserve(text.size());
            for (std::size_t i = 0; i < text.size();) {
                const auto lead = static_cast<unsigned char>(text[i]);
                if (lead == kControlCode) {
                    const std::size_t length = controlLength(text, i);
                    out.append(text.substr(i, length));
                    i += length;
                    continue;
                }
                const std::size_t length = sequenceLength(lead);
                bool valid = length != 0 && i + length <= text.size();
                u32 codePoint = valid ? lead & (0xFF >> (length + 1)) : 0;
                for (std::size_t k = 1; valid && k < length; ++k) {
                    const auto next = static_cast<unsigned char>(text[i + k]);
                    valid = (next & 0xC0) == 0x80;
                    codePoint = (codePoint << 6) | (next & 0x3F);
                }
                if (!valid) {
                    out.push_back(text[i]);
                    ++i;
                    continue;
                }
                appendCodePoint(out, codePoint);
                i += length;
            }
            return out;
        }

        std::string wrapLine(std::string_view text) {
            std::string out;
            out.reserve(text.size());
            std::size_t column = 0;
            std::size_t breakAt = std::string::npos;
            std::size_t columnAtBreak = 0;
            for (std::size_t i = 0; i < text.size();) {
                const char c = text[i];
                if (static_cast<unsigned char>(c) == kControlCode) {
                    const std::size_t length = controlLength(text, i);
                    out.append(text.substr(i, length));
                    i += length;
                    continue;
                }
                ++i;
                if (c == '\n') {
                    out.push_back(c);
                    column = 0;
                    breakAt = std::string::npos;
                    continue;
                }
                out.push_back(c);
                ++column;
                if (c == ' ') {
                    breakAt = out.size() - 1;
                    columnAtBreak = column;
                }
                if (column > kLineWidth && breakAt != std::string::npos) {
                    out[breakAt] = '\n';
                    column -= columnAtBreak;
                    breakAt = std::string::npos;
                }
            }
            return out;
        }

        void finishFront(bool shown) {
            const Request &front = sQueue.front();
            const int choice = shown ? front.choice : 0;
            if (!front.reported && (front.handle != 0 || choice != 0))
                sFinished.push_back({front.handle, shown, choice, front.npcId});
            if (front.choices.count != 0 && dMsgObject_getMsgObjectClass())
                dMsgObject_setSelectCancelPos(0);
            sQueue.pop_front();
            sSpoken.clear();
            if (sReply)
                sFinished.push_back({sReply->handle, false});
            sReply.reset();
            sPhase = Phase::Waiting;
            sLine = 0;
            sIdleFrames = 0;
            sWaitFrames = 0;
            sSilentFrames = 0;
            sFlow = nullptr;
            sSelfRun = false;
            sOwnsTalk = false;
            sMessage = fpcM_ERROR_PROCESS_ID_e;
        }

        void cancelAll() {
            while (!sQueue.empty())
                finishFront(false);
        }

        bool heldOpen(const Finished &entry) {
            return entry.choice != 0 && sPhase == Phase::Holding && sQueue.front().handle == entry.handle;
        }

        void fireTalkChoice(const Finished &entry) {
            fopAc_ac_c *npc = gameReady() ? fopAcM_SearchByID(entry.npcId) : nullptr;
            const char *name = npc ? actorProcName(fopAcM_GetProfName(npc)) : nullptr;
            const events::Payload payload = {
                {"npc", static_cast<double>(entry.npcId)},
                {"name", std::string(name ? name : "")},
                {"choice", static_cast<double>(entry.choice)},
                {"open", heldOpen(entry)},
            };
            events::fire("game:npcTalkChoice", &payload);
        }

        void fireFinished() {
            std::vector<Finished> finished;
            finished.swap(sFinished);
            for (const Finished &entry: finished) {
                if (entry.handle == 0) {
                    fireTalkChoice(entry);
                    continue;
                }
                events::Payload payload = {
                    {"handle", static_cast<double>(entry.handle)},
                    {"shown", entry.shown},
                };
                if (entry.choice != 0) {
                    payload.push_back({"choice", static_cast<double>(entry.choice)});
                    payload.push_back({"open", heldOpen(entry)});
                }
                events::fire("game:dialogDone", &payload);
            }
        }

        bool onChoiceLine() {
            const Request &front = sQueue.front();
            return front.choices.count != 0 && sLine + 1 == front.lines.size();
        }

        void armChoices() {
            if (onChoiceLine())
                dMsgObject_setSelectCancelPos(static_cast<u8>(sQueue.front().choices.cancel));
        }

        void openLine(fopAc_ac_c *partner) {
            sMessage = fopMsgM_messageSet(frontMessage(), partner, kNoSelectMessage);
            if (sMessage == fpcM_ERROR_PROCESS_ID_e)
                return;
            armChoices();
            dMsgObject_setNowTalkFlowNo(frontFlow());
            sPosed = false;
            sPhase = Phase::Showing;
        }

        void poseMidna() {
            if (sPosed)
                return;
            sPosed = true;
            const int motion = dComIfGp_getMesgAnimeAttrInfo();
            const int face = dComIfGp_getMesgFaceAnimeAttrInfo();
            if (motion >= kMidnaPoseFirst)
                daPy_py_c::setMidnaMotionNum(motion);
            if (face >= kMidnaPoseFirst)
                daPy_py_c::setMidnaFaceNum(face);
        }

        void continueMessage(msg_class *message) {
            sPosed = false;
            armChoices();
            message->mode = fopMsg_MODE_MSG_CONTINUE_e;
            fopMsgM_messageSet(frontMessage(), kNoSelectMessage);
        }

        void endMessage(msg_class *message) {
            message->mode = fopMsg_MODE_MSG_END_e;
            dMsgObject_endFlowGroup();
            sPhase = Phase::Closing;
        }

        void holdForReply() {
            Request &front = sQueue.front();
            front.reported = true;
            sFinished.push_back({front.handle, true, front.choice, front.npcId});
            sHoldTicks = 0.0f;
            sPhase = Phase::Holding;
        }

        void showReply(msg_class *message) {
            sSpoken.clear();
            sSpoken.splice(sSpoken.begin(), sQueue, sQueue.begin());
            sQueue.push_front(std::move(*sReply));
            sReply.reset();
            sLine = 0;
            sPhase = Phase::Showing;
            continueMessage(message);
        }

        void holdMessage(msg_class *message) {
            if (sReply) {
                showReply(message);
                return;
            }
            if (sFinished.empty())
                sHoldTicks += DELTA_TIME;
            if (sHoldTicks > kHoldTicks)
                endMessage(message);
        }

        void queueRequest(Request request) {
            const bool replies = sPhase == Phase::Holding && !sReply && !dMsgObject_isKillMessageFlag() &&
                                 sQueue.front().modId == request.modId && sQueue.front().npcId == request.npcId;
            if (replies)
                sReply = std::move(request);
            else
                sQueue.push_back(std::move(request));
        }

        void showLine(msg_class *message) {
            if (message->mode == fopMsg_MODE_MSG_TYPING_e) {
                if (!frontIsNpc())
                    poseMidna();
                return;
            }
            if (message->mode != fopMsg_MODE_MSG_DISPLAYED_e && message->mode != fopMsg_MODE_BOX_CLOSED_e)
                return;
            if (sLine + 1 < sQueue.front().lines.size()) {
                ++sLine;
                continueMessage(message);
                return;
            }
            if (onChoiceLine() && message->mode == fopMsg_MODE_MSG_DISPLAYED_e) {
                sQueue.front().choice = message->select_idx + 1;
                if (!sQueue.front().turnsBack) {
                    holdForReply();
                    return;
                }
            }
            endMessage(message);
        }

        void runMessage(fopAc_ac_c *partner) {
            if (sPhase == Phase::Opening) {
                openLine(partner);
                return;
            }
            msg_class *message = fopMsgM_SearchByID(sMessage);
            if (!message)
                sPhase = sPhase == Phase::Holding ? Phase::Closing : Phase::Opening;
            else if (dMsgObject_isKillMessageFlag())
                sPhase = Phase::Closing;
            else if (sPhase == Phase::Holding)
                holdMessage(message);
            else
                showLine(message);
        }

        bool closeBox() {
            if (msg_class *message = fopMsgM_SearchByID(sMessage)) {
                if (message->mode != fopMsg_MODE_BOX_CLOSED_e)
                    return false;
                message->mode = fopMsg_MODE_MSG_DESTROYED_e;
            }
            sMessage = fpcM_ERROR_PROCESS_ID_e;
            if (!frontIsNpc()) {
                daPy_py_c::setMidnaMotionNum(0);
                daPy_py_c::setMidnaFaceNum(0);
                mDoAud_seStart(Z2SE_NAVI_TALK_END, nullptr, 0, 0);
            }
            sPhase = Phase::Closed;
            return true;
        }

        void startNpcDialog(const dMsgFlow_c *flow, fopAc_ac_c *partner) {
            dComIfGp_setMesgCameraInfoActor(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                            nullptr, nullptr);
            dMsgObject_changeFlowGroup(kNpcFlow);
            dMsgObject_setTalkPartner(partner);
            dMsgObject_setSelectWordFlag(0);
            sFlow = flow;
            sLine = 0;
            sIdleFrames = 0;
            sMessage = fpcM_ERROR_PROCESS_ID_e;
            sPhase = Phase::Opening;
        }

        void abandonNpcDialog(bool resetEvent) {
            fopAc_ac_c *npc = fopAcM_SearchByID(sQueue.front().npcId);
            if (fopMsgM_SearchByID(sMessage))
                dMsgObject_onKillMessageFlag();
            const bool ownsEvent = sOwnsTalk && talkEventRuns();
            if (resetEvent && (ownsEvent || (npc && talkingTo(npc))))
                dComIfGp_event_reset();
            finishFront(false);
        }

        void watchNpcDialog() {
            fopAc_ac_c *npc = fopAcM_SearchByID(sQueue.front().npcId);
            const bool talking = npc && talkingTo(npc);
            if (sPhase != Phase::Waiting) {
                if (++sIdleFrames > (talking ? kNpcStalledFrames : kAbandonedFrames))
                    abandonNpcDialog(true);
                return;
            }
            if (!npc || ++sWaitFrames > kNpcWaitFrames) {
                abandonNpcDialog(false);
                return;
            }
            sSilentFrames = talking && !messageShowing() ? sSilentFrames + 1 : 0;
        }

        void watchRelease(fopAc_ac_c *npc) {
            if (!npc)
                return;
            sReleaseNpc = fopAcM_GetID(npc);
            sReleaseAt = Clock::now() + kNpcReleaseTime;
        }

        void releaseStuckTalk() {
            fopAc_ac_c *npc = gameReady() ? fopAcM_SearchByID(sReleaseNpc) : nullptr;
            const bool talkingAgain = frontIsNpc() && sPhase != Phase::Waiting;
            if (!npc || !talkingTo(npc) || talkingAgain) {
                sReleaseNpc = fpcM_ERROR_PROCESS_ID_e;
                return;
            }
            if (Clock::now() < sReleaseAt)
                return;
            dComIfGp_event_reset();
            sReleaseNpc = fpcM_ERROR_PROCESS_ID_e;
        }

        std::vector<std::string> checkLines(lua_State *L, int specIndex, const char *what) {
            lua_getfield(L, specIndex, "lines");
            std::vector<std::string> lines = checkDialogLines(L, lua_gettop(L), what);
            lua_pop(L, 1);
            return lines;
        }

        fopAc_ac_c *checkNpc(lua_State *L, int specIndex, const char *what) {
            lua_getfield(L, specIndex, "npc");
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return nullptr;
            }
            const double id = luaL_checknumber(L, -1);
            lua_pop(L, 1);
            if (!(id >= 0.0 && id < static_cast<double>(static_cast<fpc_ProcID>(fpcM_UNK_PROCESS_ID_e))))
                luaL_error(L, "%s: 'npc' must be an actor id", what);
            return fopAcM_SearchByID(static_cast<fpc_ProcID>(id));
        }

        int checkVoice(lua_State *L, int specIndex, fopAc_ac_c *npc, const char *what) {
            lua_getfield(L, specIndex, "voice");
            const int voice = lua_isnil(L, -1) ? voiceOf(npc) : luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            if (voice < 0 || voice > kMaxVoice)
                luaL_error(L, "%s: 'voice' must be 0 to %d", what, kMaxVoice);
            return voice;
        }

        int pushFailure(lua_State *L, const char *reason) {
            lua_pushnil(L);
            lua_pushstring(L, reason);
            return 2;
        }

        std::string checkChoice(lua_State *L, int listIndex, int position, const char *what) {
            lua_rawgeti(L, listIndex, position);
            std::size_t length = 0;
            const char *text = lua_isstring(L, -1) ? lua_tolstring(L, -1, &length) : nullptr;
            if (!text || length == 0)
                luaL_error(L, "%s: choice %d must be a non-empty string", what, position);
            std::string choice = toMessageBytes(std::string_view(text, length));
            lua_pop(L, 1);
            const bool plain = choice.find(static_cast<char>(kControlCode)) == std::string::npos &&
                               choice.find('\n') == std::string::npos;
            if (!plain || choice.size() > kMaxChoiceBytes)
                luaL_error(L, "%s: choice %d must be one plain line of at most %d bytes", what, position,
                           static_cast<int>(kMaxChoiceBytes));
            return choice;
        }

        void attachChoices(Request &request, DialogChoices choices) {
            if (choices.count == 0)
                return;
            request.lines.back().append(kAwaitChoiceTag, sizeof(kAwaitChoiceTag));
            request.choices = std::move(choices);
        }

        int sayAsNpc(lua_State *L, const std::string &owner, std::vector<std::string> lines, const char *what) {
            if (!inPlayScene())
                return pushFailure(L, "no player is loaded");
            fopAc_ac_c *npc = checkNpc(L, 1, what);
            const fopAc_ac_c *player = dComIfGp_getPlayer(0);
            if (!npc || !player)
                return pushFailure(L, "the npc is not loaded");
            const int voice = checkVoice(L, 1, npc, what);
            DialogChoices choices = checkDialogChoices(L, 1, what);
            if (npc->current.pos.abs(player->current.pos) > kNpcTalkRange)
                return pushFailure(L, "npc is too far");
            if (sQueue.size() >= kMaxQueued)
                return pushFailure(L, "too many dialogs are waiting");

            const int handle = ++sLastHandle;
            Request request{handle, owner, std::move(lines), playSceneId(), false, cXyz(0.0f, 0.0f, 0.0f),
                            fopAcM_GetID(npc), static_cast<u8>(voice)};
            attachChoices(request, std::move(choices));
            queueRequest(std::move(request));
            lua_pushinteger(L, handle);
            return 1;
        }
    }

    std::vector<std::string> checkDialogLines(lua_State *L, int index, const char *what) {
        if (!lua_istable(L, index))
            luaL_error(L, "%s: 'lines' must be a list of strings", what);
        const int count = lua_objlen(L, index);
        if (count < 1 || count > kMaxLines)
            luaL_error(L, "%s: 'lines' needs 1 to %d entries", what, kMaxLines);
        std::vector<std::string> lines;
        lines.reserve(static_cast<std::size_t>(count));
        for (int i = 1; i <= count; ++i) {
            lua_rawgeti(L, index, i);
            std::size_t length = 0;
            const char *text = lua_isstring(L, -1) ? lua_tolstring(L, -1, &length) : nullptr;
            if (!text || length == 0)
                luaL_error(L, "%s: line %d must be a non-empty string", what, i);
            std::string line = wrapLine(toMessageBytes(std::string_view(text, length)));
            if (line.size() > kMaxLineBytes)
                luaL_error(L, "%s: line %d is too long (limit %d bytes)", what, i,
                           static_cast<int>(kMaxLineBytes));
            lines.push_back(std::move(line));
            lua_pop(L, 1);
        }
        return lines;
    }

    DialogChoices checkDialogChoices(lua_State *L, int specIndex, const char *what) {
        DialogChoices choices;
        lua_getfield(L, specIndex, "choices");
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            return choices;
        }
        const int list = lua_gettop(L);
        const int count = lua_istable(L, list) ? lua_objlen(L, list) : 0;
        if (count < kMinChoices || count > kMaxChoices)
            luaL_error(L, "%s: 'choices' needs %d or %d strings", what, kMinChoices, kMaxChoices);
        for (int position = 1; position <= count; ++position) {
            const std::string choice = checkChoice(L, list, position, what);
            if (position > 1)
                choices.text.push_back('\n');
            const char tag[] = {static_cast<char>(kControlCode), 0x06, 0x00, 0x00,
                                count == kMinChoices ? kTwoWayTag : kThreeWayTag, static_cast<char>(position)};
            choices.text.append(tag, sizeof(tag));
            choices.text.append(choice);
        }
        lua_pop(L, 1);
        lua_getfield(L, specIndex, "cancel");
        choices.cancel = lua_isnil(L, -1) ? count : luaL_checkinteger(L, -1);
        lua_pop(L, 1);
        if (choices.cancel < 1 || choices.cancel > count)
            luaL_error(L, "%s: 'cancel' must be 1 to %d", what, count);
        choices.count = count;
        return choices;
    }

    namespace {
        int dialogSay(lua_State *L) {
            constexpr const char *what = "Dialog.say";
            luaL_checktype(L, 1, LUA_TTABLE);
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "%s needs an active mod", what);

            lua_getfield(L, 1, "npc");
            const bool hasNpc = !lua_isnil(L, -1);
            lua_getfield(L, 1, "speaker");
            const char *speaker = lua_isnil(L, -1) ? (hasNpc ? "npc" : "midna") : lua_tostring(L, -1);
            const std::string_view speakerName = speaker ? speaker : "";
            if (speakerName != "midna" && speakerName != "npc")
                return pushFailure(L, "unknown speaker");
            std::vector<std::string> lines = checkLines(L, 1, what);
            if (speakerName == "npc")
                return sayAsNpc(L, owner, std::move(lines), what);

            lua_getfield(L, 1, "turnBack");
            const bool turnsBack = !lua_isnil(L, -1);
            const cXyz backTo = turnsBack ? checkWorldPosition(L, lua_gettop(L), what) : cXyz(0.0f, 0.0f, 0.0f);
            DialogChoices choices = checkDialogChoices(L, 1, what);

            if (!inPlayScene())
                return pushFailure(L, "no player is loaded");
            if (!daPy_py_c::checkFirstMidnaDemo())
                return pushFailure(L, "midna is not with the player");
            if (sQueue.size() >= kMaxQueued)
                return pushFailure(L, "too many dialogs are waiting");

            const int handle = ++sLastHandle;
            Request request{handle, owner, std::move(lines), playSceneId(), turnsBack, backTo};
            attachChoices(request, std::move(choices));
            queueRequest(std::move(request));
            lua_pushinteger(L, handle);
            return 1;
        }

        int dialogCancel(lua_State *L) {
            const int handle = luaL_checkinteger(L, 1);
            const std::string &owner = activeModId();
            const auto requested = [&](const Request &request) {
                return request.handle == handle && request.modId == owner;
            };
            const auto found = std::find_if(sQueue.begin(), sQueue.end(), requested);
            const bool running = found == sQueue.begin() && sPhase != Phase::Waiting;
            const bool replying = sReply && requested(*sReply);
            const bool cancelled = replying || (found != sQueue.end() && !running);
            if (replying)
                sReply.reset();
            else if (cancelled)
                sQueue.erase(found);
            if (cancelled)
                sFinished.push_back({handle, false});
            lua_pushboolean(L, cancelled ? 1 : 0);
            return 1;
        }

        int dialogActive(lua_State *L) {
            lua_pushboolean(L, sQueue.empty() ? 0 : 1);
            return 1;
        }

        const char *phaseName() {
            switch (sPhase) {
            case Phase::Opening:
                return "opening";
            case Phase::Showing:
                return "showing";
            case Phase::Holding:
                return "holding";
            case Phase::Closing:
                return "closing";
            case Phase::Closed:
                return "closed";
            case Phase::TurningBack:
                return "turningBack";
            default:
                return "waiting";
            }
        }

        void setField(lua_State *L, const char *key, double value) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }

        void setField(lua_State *L, const char *key, const char *value) {
            lua_pushstring(L, value);
            lua_setfield(L, -2, key);
        }

        int dialogState(lua_State *L) {
            lua_createtable(L, 0, 10);
            lua_pushboolean(L, sQueue.empty() ? 0 : 1);
            lua_setfield(L, -2, "active");
            setField(L, "queued", static_cast<double>(sQueue.size()));
            if (sQueue.empty())
                return 1;
            const Request &front = sQueue.front();
            setField(L, "phase", phaseName());
            setField(L, "handle", front.handle);
            setField(L, "mod", front.modId.c_str());
            setField(L, "speaker", frontIsNpc() ? "npc" : "midna");
            if (frontIsNpc())
                setField(L, "npc", static_cast<double>(front.npcId));
            setField(L, "line", static_cast<double>(sLine + 1));
            setField(L, "lines", static_cast<double>(front.lines.size()));
            setField(L, "idleFrames", sPhase == Phase::Waiting ? sWaitFrames : sIdleFrames);
            lua_pushboolean(L, sOwnsTalk ? 1 : 0);
            lua_setfield(L, -2, "ownsTalk");
            return 1;
        }

        int dialogAbort(lua_State *L) {
            const bool running = !sQueue.empty() && sPhase != Phase::Waiting && inPlayScene() &&
                                 sQueue.front().modId == activeModId();
            if (!running) {
                lua_pushboolean(L, 0);
                return 1;
            }
            if (frontIsNpc()) {
                abandonNpcDialog(true);
            } else {
                if (fopMsgM_SearchByID(sMessage))
                    dMsgObject_onKillMessageFlag();
                if (sPhase == Phase::TurningBack)
                    releasePlayer();
                else if (talkEventRuns())
                    dComIfGp_event_reset();
                finishFront(false);
            }
            lua_pushboolean(L, 1);
            return 1;
        }
    }

    bool midnaDialogWaiting() {
        return !sQueue.empty() && sPhase == Phase::Waiting && !frontIsNpc();
    }

    bool midnaDialogRunning() {
        return !sQueue.empty() && sPhase != Phase::Waiting && !frontIsNpc();
    }

    void orderNpcDialog(fopAc_ac_c *actor) {
        if (!frontIsNpc() || fopAcM_GetID(actor) != sQueue.front().npcId)
            return;
        if (sSelfRun) {
            if (sPhase != Phase::Waiting && talkingTo(actor) && runNpcDialog(actor))
                dComIfGp_event_reset();
            return;
        }
        if (sPhase != Phase::Waiting)
            return;
        if (talkingTo(actor)) {
            if (sSilentFrames > kNpcSilentFrames) {
                sTalkNpc = fopAcM_GetID(actor);
                startNpcDialog(nullptr, actor);
                sSelfRun = true;
            }
            return;
        }
        if (dComIfGp_event_runCheck() || !dMsgObject_getMsgObjectClass())
            return;
        actor->eventInfo.onCondition(dEvtCnd_CANTALK_e);
        fopAcM_orderSpeakEvent(actor, 0, 0);
    }

    bool claimNpcTalk(fopAc_ac_c *partner) {
        if (!partner || !frontIsNpc() || sPhase != Phase::Waiting || !dMsgObject_getMsgObjectClass())
            return false;
        const fpc_ProcID id = fopAcM_GetID(partner);
        if (sQueue.front().npcId != id)
            return false;
        partner->eventInfo.setCommand(dEvtCmd_NONE_e);
        sTalkNpc = id;
        sReleaseNpc = fpcM_ERROR_PROCESS_ID_e;
        startNpcDialog(nullptr, partner);
        sSelfRun = true;
        sOwnsTalk = true;
        return true;
    }

    bool beginNpcTalk(dMsgFlow_c *flow, fopAc_ac_c *partner, int flowId) {
        if (!partner)
            return false;
        const fpc_ProcID id = fopAcM_GetID(partner);
        sReleaseNpc = fpcM_ERROR_PROCESS_ID_e;
        if (sSelfRun && frontIsNpc() && sQueue.front().npcId == id) {
            sSelfRun = false;
            sFlow = flow;
            return true;
        }
        if (sPhase == Phase::Waiting && frontIsNpc() && sQueue.front().npcId == id && talkingTo(partner)) {
            sTalkNpc = id;
            startNpcDialog(flow, partner);
            return true;
        }
        if ((!sQueue.empty() && sPhase != Phase::Waiting) || id == sTalkNpc || !isNpcActor(partner) ||
            !(talkingTo(partner) || npcTalkEventRuns(partner)))
            return false;

        sTalkNpc = id;
        sAppend.reset();
        const char *name = actorProcName(fopAcM_GetProfName(partner));
        queueGameEvent("game:npcTalked", {
                           {"npc", static_cast<double>(id)},
                           {"name", std::string(name ? name : "")},
                           {"flow", static_cast<double>(flowId)},
                       });
        std::optional<NpcTalkAnswer> answer = askNpcTalkHooks(partner, flowId);
        if (!answer)
            return false;

        Request request{0, std::move(answer->modId), std::move(answer->lines), playSceneId(), false,
                        cXyz(0.0f, 0.0f, 0.0f), id, voiceOf(partner)};
        attachChoices(request, std::move(answer->choices));
        if (!answer->replace || npcTalkEventRuns(partner)) {
            sAppend = Append{flow, std::move(request)};
            return false;
        }
        sQueue.push_front(std::move(request));
        startNpcDialog(flow, partner);
        return true;
    }

    bool appendNpcDialog(dMsgFlow_c *flow, fopAc_ac_c *partner) {
        if (!sAppend || sAppend->flow != flow)
            return false;
        Request request = std::move(sAppend->request);
        sAppend.reset();
        int item = 0;
        if (!partner || flow->getEventId(&item) != 0 || dMsgObject_isKillMessageFlag() ||
            (!sQueue.empty() && sPhase != Phase::Waiting))
            return false;
        request.voice = voiceOf(partner);
        sQueue.push_front(std::move(request));
        startNpcDialog(flow, partner);
        return true;
    }

    bool npcDialogOwns(const dMsgFlow_c *flow) {
        return sFlow == flow && frontIsNpc() && sPhase != Phase::Waiting;
    }

    bool runNpcDialog(fopAc_ac_c *partner) {
        sIdleFrames = 0;
        if (!dMsgObject_getMsgObjectClass())
            return false;
        dMsgObject_changeFlowGroup(kNpcFlow);
        if (sPhase == Phase::Closing) {
            if (!closeBox())
                return false;
            watchRelease(partner);
            finishFront(true);
            return true;
        }
        runMessage(partner);
        return false;
    }

    u8 dialogSpeakerSound(u8 speaker) {
        if (frontIsNpc() && (sPhase == Phase::Opening || sPhase == Phase::Showing))
            return sQueue.front().voice != 0 ? sQueue.front().voice : speaker;
        fopAc_ac_c *partner = dComIfGp_event_runCheck() ? dComIfGp_event_getTalkPartner() : nullptr;
        if (speaker != 0 && partner && partner->eventInfo.checkCommandTalk())
            sVoices[fopAcM_GetName(partner)] = speaker;
        return speaker;
    }

    bool startMidnaDialog(fopAc_ac_c *midna) {
        if (midnaDialogRunning() && sPhase == Phase::Closed)
            finishFront(true);
        if (!midnaDialogWaiting() || !dMsgObject_getMsgObjectClass())
            return false;
        dComIfGp_setMesgCameraInfoActor(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                        nullptr, nullptr);
        dMsgObject_changeFlowGroup(kMidnaFlow);
        dMsgObject_setTalkPartner(midna);
        dMsgObject_setSelectWordFlag(0);
        mDoAud_seStart(Z2SE_NAVI_TALK_START, nullptr, 0, 0);
        sLine = 0;
        sIdleFrames = 0;
        sMessage = fpcM_ERROR_PROCESS_ID_e;
        sPhase = Phase::Opening;
        return true;
    }

    bool runMidnaDialog(fopAc_ac_c *midna) {
        sIdleFrames = 0;
        if (sPhase == Phase::Closed)
            return true;
        if (!dMsgObject_getMsgObjectClass())
            return false;
        dMsgObject_changeFlowGroup(kMidnaFlow);
        if (sPhase == Phase::Closing)
            return closeBox();
        runMessage(midna);
        return false;
    }

    bool beginMidnaTurnBack(fopAc_ac_c *midna) {
        if (sQueue.empty() || sPhase != Phase::Closed || !sQueue.front().turnsBack)
            return false;
        daPy_py_c *link = daPy_getLinkPlayerActorClass();
        if (!link || link->checkHorseRide())
            return false;
        fopAcM_orderPotentialEvent(midna, kTurnBackEventFlag, kTurnBackEventPriority, 1);
        link->changeOriginalDemo();
        link->changeDemoMode(kWalkDemoMode, 0, 0, 0);
        link->changeDemoPos0(&sQueue.front().backTo);
        sTurnBackTicks = 0.0f;
        sIdleFrames = 0;
        sPhase = Phase::TurningBack;
        return true;
    }

    bool runMidnaTurnBack() {
        if (sQueue.empty() || sPhase != Phase::TurningBack)
            return false;
        sIdleFrames = 0;
        sTurnBackTicks += DELTA_TIME;
        const daPy_py_c *link = daPy_getLinkPlayerActorClass();
        const bool arrived = link && sQueue.front().backTo.absXZ(link->current.pos) < kArrivedDistance;
        if (!link || arrived || sTurnBackTicks > kTurnBackTicks) {
            releasePlayer();
            finishFront(true);
        }
        return true;
    }

    const std::string *dialogText(u32 messageId) {
        if (sQueue.empty() || messageId != frontMessage() || sPhase == Phase::Waiting || sPhase == Phase::Closed ||
            sPhase == Phase::TurningBack)
            return nullptr;
        return &sQueue.front().lines[sLine];
    }

    char *dialogChoiceText(u32 messageId) {
        if (!dialogText(messageId) || !onChoiceLine())
            return nullptr;
        return sQueue.front().choices.text.data();
    }

    DialogManager &DialogManager::instance() {
        static DialogManager sInstance;
        return sInstance;
    }

    void DialogManager::onModUnload(std::string_view modId) {
        const bool running = !sQueue.empty() && sPhase != Phase::Waiting;
        for (auto request = running ? std::next(sQueue.begin()) : sQueue.begin(); request != sQueue.end();)
            request = request->modId == modId ? sQueue.erase(request) : std::next(request);
        if (sReply && sReply->modId == modId)
            sReply.reset();
        if (sAppend && sAppend->request.modId == modId)
            sAppend.reset();
    }

    void DialogManager::onShutdown() {
        sQueue.clear();
        sSpoken.clear();
        sReply.reset();
        sFinished.clear();
        sAppend.reset();
        sFlow = nullptr;
        sSelfRun = false;
        sOwnsTalk = false;
        sReleaseNpc = fpcM_ERROR_PROCESS_ID_e;
        sPhase = Phase::Waiting;
    }

    void DialogManager::onUpdate() {
        if (sTalkNpc != fpcM_ERROR_PROCESS_ID_e && (!gameReady() || !dComIfGp_event_runCheck())) {
            sTalkNpc = fpcM_ERROR_PROCESS_ID_e;
            sAppend.reset();
        }
        if (sReleaseNpc != fpcM_ERROR_PROCESS_ID_e)
            releaseStuckTalk();
        if (!sQueue.empty()) {
            if (!inPlayScene() || sQueue.front().sceneId != playSceneId())
                cancelAll();
            else if (frontIsNpc())
                watchNpcDialog();
            else if (sPhase == Phase::Closed && !dComIfGp_event_runCheck())
                finishFront(true);
            else if (sPhase != Phase::Waiting && sPhase != Phase::Closed && ++sIdleFrames > kAbandonedFrames &&
                     (!daPy_py_c::getMidnaActor() || !dComIfGp_event_runCheck() || sPhase == Phase::TurningBack)) {
                releasePlayer();
                finishFront(sPhase == Phase::TurningBack);
            }
        }
        if (!sFinished.empty())
            fireFinished();
    }

    int openCourageDialog(lua_State *L) {
        lua_createtable(L, 0, 7);
        lua::setFunction(L, "say", dialogSay);
        lua::setFunction(L, "cancel", dialogCancel);
        lua::setFunction(L, "active", dialogActive);
        lua::setFunction(L, "state", dialogState);
        lua::setFunction(L, "abort", dialogAbort);
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "choices");
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "continues");
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
