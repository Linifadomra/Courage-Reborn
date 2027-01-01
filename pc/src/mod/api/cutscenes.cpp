#include "cr/mod/api/cutscenes.hpp"

#include "cr/debug/dev/cutscene_targets.hpp"
#include "cr/mod/api/world_actions.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/runtime.hpp"

#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"
#include "d/d_demo.h"
#include "d/d_event_manager.h"
#include "d/d_stage.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"

#include <lua.h>
#include <lualib.h>

#include <chrono>
#include <cmath>
#include <cstring>
#include <optional>
#include <string>

namespace cr::mod::api {
    namespace {
        using dev::cutscenetargets::Cutscene;
        using Clock = std::chrono::steady_clock;

        constexpr double kStartSeconds = 60.0;
        constexpr int kMaxFrame = 36000;
        constexpr double kMaxFreezeSeconds = 30.0;
        constexpr int kNoFrame = -1;
        constexpr double kMinRate = 0.25;
        constexpr double kMaxRate = 2.0;
        constexpr s32 kDemoPlaying = 1;
        constexpr s32 kDemoFinished = 2;
        constexpr fpc_ProcID kNoScene = static_cast<fpc_ProcID>(fpcM_ERROR_PROCESS_ID_e);

        struct Replay {
            std::string modId;
            const Cutscene *cutscene;
            bool hidesMessages;
            fpc_ProcID fromScene;
            int startFrame = 0;
            int freezeAt = kNoFrame;
            double freezeSeconds = 0.0;
            int endFrame = kNoFrame;
            float rate = 1.0f;
            Clock::time_point requestedAt = Clock::now();
            fpc_ProcID scene = kNoScene;
            bool sawEvent = false;
            bool sawDemo = false;
            bool seeked = false;
            bool reachedFreeze = false;
            bool frozen = false;
            bool cutShort = false;
            Clock::time_point frozenUntil{};
        };

        std::optional<Replay> sReplay;

        fpc_ProcID playScene() {
            base_process_class *scene = fpcM_SearchByName(static_cast<s16>(fpcNm_PLAY_SCENE_e));
            return scene ? scene->id : kNoScene;
        }

        bool started(const Replay &replay) {
            return replay.scene != kNoScene;
        }

        bool inReplayScene(const Replay &replay) {
            const fpc_ProcID scene = playScene();
            return scene != kNoScene && scene != replay.fromScene;
        }

        bool hasDemo(const Replay &replay) {
            return replay.cutscene->archive && replay.cutscene->archive[0] != '\0';
        }

        bool ownDemoLoaded(const Replay &replay) {
            const char *loaded = dStage_roomControl_c::getDemoArcName();
            return hasDemo(replay) && std::strcmp(loaded, replay.cutscene->archive) == 0;
        }

        bool ownEventRunning(const Replay &replay) {
            const char *name = dComIfGp_getEventManager().getRunEventName();
            return name && std::strcmp(name, replay.cutscene->event) == 0;
        }

        bool replayDemoLoaded() {
            return sReplay && ownDemoLoaded(*sReplay) && inReplayScene(*sReplay);
        }

        bool replayDemoRunning() {
            return dDemo_c::getMode() == kDemoPlaying && replayDemoLoaded();
        }

        bool replayDemoCutShort() {
            return dDemo_c::getMode() == kDemoFinished && replayDemoLoaded() && sReplay->cutShort;
        }

        bool countsAsReplayEvent(const Replay &replay) {
            return !hasDemo(replay) || ownEventRunning(replay) || replayDemoRunning();
        }

        bool expired(const Replay &replay) {
            return Clock::now() - replay.requestedAt > std::chrono::duration<double>(kStartSeconds);
        }

        void finishReplay() {
            queueGameEvent("game:cutsceneDone", {
                               {"event", std::string(sReplay->cutscene->event)},
                               {"played", sReplay->sawDemo || sReplay->sawEvent},
                           });
            sReplay.reset();
        }

        void freeze(Replay &replay, double seconds) {
            const double held = seconds > 0.0 ? seconds : kMaxFreezeSeconds;
            replay.frozen = true;
            replay.frozenUntil = Clock::now() + std::chrono::duration_cast<Clock::duration>(
                                     std::chrono::duration<double>(held));
        }

        int pushRefusal(lua_State *L, const char *reason) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, reason);
            return 2;
        }

        const char *optionalStage(lua_State *L) {
            lua_getfield(L, 2, "stage");
            const char *stage = lua_isnil(L, -1) ? nullptr : luaL_checkstring(L, -1);
            lua_pop(L, 1);
            return stage;
        }

        bool optionHidesMessages(lua_State *L) {
            lua_getfield(L, 2, "messages");
            const bool hides = lua_isboolean(L, -1) && !lua_toboolean(L, -1);
            lua_pop(L, 1);
            return hides;
        }

        int optionalFrame(lua_State *L, const char *field, int fallback) {
            lua_getfield(L, 2, field);
            const int frame = lua_isnil(L, -1) ? fallback : luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            if (frame != fallback && (frame < 0 || frame > kMaxFrame))
                luaL_error(L, "World.playCutscene: %s must be 0 to %d", field, kMaxFrame);
            return frame;
        }

        double checkFreezeSeconds(lua_State *L, int index, const char *what) {
            const double seconds = luaL_optnumber(L, index, 0.0);
            if (!std::isfinite(seconds) || seconds < 0.0 || seconds > kMaxFreezeSeconds)
                luaL_error(L, "%s: freeze seconds must be 0 to %g", what, kMaxFreezeSeconds);
            return seconds;
        }

        double optionalFreezeSeconds(lua_State *L) {
            lua_getfield(L, 2, "freezeSeconds");
            const double seconds = checkFreezeSeconds(L, -1, "World.playCutscene");
            lua_pop(L, 1);
            return seconds;
        }

        float optionalRate(lua_State *L) {
            lua_getfield(L, 2, "rate");
            const double rate = luaL_optnumber(L, -1, 1.0);
            lua_pop(L, 1);
            if (!(rate >= kMinRate && rate <= kMaxRate))
                luaL_error(L, "World.playCutscene: rate must be %g to %g", kMinRate, kMaxRate);
            return static_cast<float>(rate);
        }
    }

    int worldPlayCutscene(lua_State *L) {
        constexpr const char *what = "World.playCutscene";
        const char *event = luaL_checkstring(L, 1);
        const bool hasOptions = !lua_isnoneornil(L, 2);
        if (hasOptions)
            luaL_checktype(L, 2, LUA_TTABLE);
        const char *stage = hasOptions ? optionalStage(L) : nullptr;
        const bool hidesMessages = hasOptions && optionHidesMessages(L);
        const int startFrame = hasOptions ? optionalFrame(L, "startFrame", 0) : 0;
        const int freezeAt = hasOptions ? optionalFrame(L, "freezeAt", kNoFrame) : kNoFrame;
        const double freezeSeconds = hasOptions ? optionalFreezeSeconds(L) : 0.0;
        const int endFrame = hasOptions ? optionalFrame(L, "endFrame", kNoFrame) : kNoFrame;
        if (endFrame != kNoFrame && endFrame <= startFrame)
            luaL_error(L, "%s: endFrame must be after startFrame", what);
        const float rate = hasOptions ? optionalRate(L) : 1.0f;
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);

        if (!inPlayScene() || !dComIfGp_getPlayer(0))
            return pushRefusal(L, "no stage is loaded");
        if (sReplay)
            return pushRefusal(L, "a cutscene is already playing");
        if (dComIfGp_event_runCheck() || dComIfGp_isEnableNextStage())
            return pushRefusal(L, "an event is running");
        if (daPy_py_c::checkNowWolf())
            return pushRefusal(L, "the player is a wolf");
        const Cutscene *cutscene = dev::cutscenetargets::FindCutscene(event, stage);
        if (!cutscene || cutscene->disabled)
            return pushRefusal(L, "unknown cutscene");

        dev::cutscenetargets::Play(*cutscene);
        sReplay = Replay{owner, cutscene, hidesMessages, playScene(), startFrame, freezeAt, freezeSeconds,
                         endFrame, rate};
        lua_pushboolean(L, 1);
        return 1;
    }

    int worldCutscenePlaying(lua_State *L) {
        if (sReplay)
            lua_pushstring(L, sReplay->cutscene->event);
        else
            lua_pushnil(L);
        return 1;
    }

    int worldCutsceneFrame(lua_State *L) {
        if (replayDemoRunning())
            lua_pushinteger(L, static_cast<int>(dDemo_c::getFrame()));
        else
            lua_pushnil(L);
        return 1;
    }

    int worldFreezeCutscene(lua_State *L) {
        constexpr const char *what = "World.freezeCutscene";
        luaL_checktype(L, 1, LUA_TBOOLEAN);
        const bool wanted = lua_toboolean(L, 1);
        const double seconds = checkFreezeSeconds(L, 2, what);
        if (!sReplay || sReplay->modId != activeModId() || !replayDemoRunning()) {
            lua_pushboolean(L, 0);
            return 1;
        }
        if (wanted)
            freeze(*sReplay, seconds);
        else
            sReplay->frozen = false;
        lua_pushboolean(L, 1);
        return 1;
    }

    bool demoMessagesHidden() {
        return sReplay && sReplay->hidesMessages && inReplayScene(*sReplay);
    }

    float demoStepFrames(int frame, float step) {
        if (replayDemoCutShort())
            return 0.0f;
        if (!replayDemoRunning())
            return step;
        Replay &replay = *sReplay;
        replay.sawDemo = true;
        if (!replay.seeked) {
            replay.seeked = true;
            if (frame < replay.startFrame)
                return static_cast<float>(replay.startFrame - frame);
        }
        if (replay.endFrame != kNoFrame && frame >= replay.endFrame) {
            replay.cutShort = true;
            dDemo_c::m_mode = kDemoFinished;
            return 0.0f;
        }
        if (!replay.reachedFreeze && replay.freezeAt != kNoFrame && frame >= replay.freezeAt) {
            replay.reachedFreeze = true;
            freeze(replay, replay.freezeSeconds);
        }
        if (replay.frozen && Clock::now() >= replay.frozenUntil)
            replay.frozen = false;
        return replay.frozen ? 0.0f : step * replay.rate;
    }

    CutsceneManager &CutsceneManager::instance() {
        static CutsceneManager sInstance;
        return sInstance;
    }

    void CutsceneManager::onModUnload(std::string_view modId) {
        if (sReplay && sReplay->modId == modId)
            sReplay.reset();
    }

    void CutsceneManager::onShutdown() {
        sReplay.reset();
    }

    void CutsceneManager::onUpdate() {
        if (!sReplay)
            return;
        const fpc_ProcID scene = gameReady() ? playScene() : kNoScene;
        if (scene == kNoScene)
            return;
        Replay &replay = *sReplay;
        if (!started(replay)) {
            if (scene != replay.fromScene)
                replay.scene = scene;
            else if (expired(replay))
                finishReplay();
            return;
        }
        if (scene != replay.scene) {
            finishReplay();
        } else if (dComIfGp_event_runCheck()) {
            if (countsAsReplayEvent(replay))
                replay.sawEvent = true;
        } else if (replay.sawEvent || replay.sawDemo || expired(replay)) {
            finishReplay();
        }
    }
}
