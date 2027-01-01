#include "cr/mod/api/game_music.hpp"

#include "cr/mod/context.hpp"

#include "JSystem/JAudio2/JAIStreamMgr.h"
#include "JSystem/JAudio2/JAUSoundTable.h"
#include "Z2AudioLib/Z2SceneMgr.h"
#include "Z2AudioLib/Z2SeqMgr.h"
#include "Z2AudioLib/Z2SoundInfo.h"

#include "rainfall/audio/audio.h"

#include <lua.h>
#include <lualib.h>

#include <cctype>
#include <chrono>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace cr::mod::api {
    namespace {
        constexpr u8 kSequenceSection = 1;
        constexpr u8 kStreamSection = 2;
        constexpr u8 kNoType = 0xFF;
        constexpr u32 kNoBgm = 0xFFFFFFFF;
        constexpr double kMaxFadeSeconds = 30.0;
        constexpr double kAudioFramesPerSecond = 30.0;
        constexpr double kMaxStartSeconds = 600.0;
        constexpr std::chrono::seconds kStreamStartTime{5};

        using Clock = std::chrono::steady_clock;

        struct Options {
            double startSeconds = 0.0;
            u32 fadeIn = 0;
            bool alone = false;
        };

        struct Session {
            std::string modId;
            u32 id;
            bool stream;
            Options options;
            bool sceneMuted = false;
            bool muted = false;
            Clock::time_point startBy{};
        };

        std::optional<Session> sSession;

        JAUSoundTable *soundTable() {
            JAUSoundTable *table = JASGlobalInstance<JAUSoundTable>::getInstance();
            return table && table->isValid() ? table : nullptr;
        }

        bool knownSound(JAUSoundTable &table, u32 id) {
            const JAISoundID sound(id);
            const u8 section = sound.id_.info.type.parts.sectionID;
            const u8 group = sound.id_.info.type.parts.groupID;
            if (section != kSequenceSection && section != kStreamSection)
                return false;
            if (sound.id_.info.waveID >= table.getNumItems_inGroup(section, group))
                return false;
            if (table.getTypeID(sound) == kNoType)
                return false;
            return section == kSequenceSection || Z2GetSoundInfo()->getStreamFilePath(sound) != nullptr;
        }

        std::string lowerStem(std::string_view path) {
            const size_t slash = path.find_last_of("/\\");
            std::string_view stem = slash == std::string_view::npos ? path : path.substr(slash + 1);
            if (stem.size() > 4 && stem.substr(stem.size() - 4) == ".ast")
                stem.remove_suffix(4);
            std::string lower(stem);
            for (char &c: lower)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return lower;
        }

        std::optional<u32> streamNamed(JAUSoundTable &table, std::string_view name) {
            const std::string wanted = lowerStem(name);
            const int count = table.getNumItems_inGroup(kStreamSection, 0);
            for (int wave = 0; wave < count; wave++) {
                const JAISoundID sound(kStreamSection, 0, wave);
                if (table.getTypeID(sound) == kNoType)
                    continue;
                const char *path = Z2GetSoundInfo()->getStreamFilePath(sound);
                if (path && lowerStem(path) == wanted)
                    return static_cast<u32>(sound);
            }
            return std::nullopt;
        }

        std::optional<u32> resolveBgm(lua_State *L) {
            JAUSoundTable *table = soundTable();
            if (!table || !Z2GetSoundInfo())
                return std::nullopt;
            if (lua_type(L, 1) == LUA_TSTRING)
                return streamNamed(*table, lua_tostring(L, 1));
            const double number = luaL_checknumber(L, 1);
            if (!(number >= 0.0 && number < 4294967295.0) || std::floor(number) != number)
                return std::nullopt;
            const u32 id = static_cast<u32>(number);
            if (!knownSound(*table, id))
                return std::nullopt;
            return id;
        }

        u32 fadeFrames(lua_State *L, int index, const char *what) {
            const double seconds = luaL_optnumber(L, index, 0.0);
            if (!std::isfinite(seconds) || seconds < 0.0 || seconds > kMaxFadeSeconds)
                luaL_error(L, "%s: fade seconds must be 0 to %g", what, kMaxFadeSeconds);
            return static_cast<u32>(seconds * kAudioFramesPerSecond);
        }

        double optionalSeconds(lua_State *L, const char *field, double most) {
            lua_getfield(L, 2, field);
            const double seconds = luaL_optnumber(L, -1, 0.0);
            lua_pop(L, 1);
            if (!std::isfinite(seconds) || seconds < 0.0 || seconds > most)
                luaL_error(L, "Audio.playBgm: %s must be 0 to %g", field, most);
            return seconds;
        }

        Options checkOptions(lua_State *L) {
            Options options;
            if (lua_isnoneornil(L, 2))
                return options;
            luaL_checktype(L, 2, LUA_TTABLE);
            options.startSeconds = optionalSeconds(L, "startSeconds", kMaxStartSeconds);
            options.fadeIn = static_cast<u32>(optionalSeconds(L, "fadeIn", kMaxFadeSeconds) * kAudioFramesPerSecond);
            lua_getfield(L, 2, "alone");
            options.alone = lua_toboolean(L, -1);
            lua_pop(L, 1);
            return options;
        }

        bool resumesScene(lua_State *L) {
            if (!lua_istable(L, 2))
                return true;
            lua_getfield(L, 2, "resume");
            const bool resumes = !lua_isboolean(L, -1) || lua_toboolean(L, -1);
            lua_pop(L, 1);
            return resumes;
        }

        void stopOtherStreams(u32 id) {
            JAIStreamMgr *streams = JASGlobalInstance<JAIStreamMgr>::getInstance();
            if (!streams)
                return;
            for (JSULink<JAIStream> *link = streams->getStreamList()->getFirst(); link; link = link->getNext()) {
                JAIStream *stream = link->getObject();
                if (static_cast<u32>(stream->getID()) != id)
                    stream->stop();
            }
        }

        void muteUntilStarted(Session &session, Z2SeqMgr &seq) {
            if (!seq.mStreamBgmHandle || (session.options.startSeconds <= 0.0 && session.options.fadeIn == 0))
                return;
            session.muted = true;
            session.startBy = Clock::now() + kStreamStartTime;
            seq.mStreamBgmHandle->getFader()->forceOut();
        }

        bool ownStreamSounding(const Session &session, PCASTPosition &position) {
            const char *path = Z2GetSoundInfo() ? Z2GetSoundInfo()->getStreamFilePath(JAISoundID(session.id)) : nullptr;
            return path && PC_GetASTPosition(&position) && position.sampleRate != 0 &&
                   lowerStem(position.path) == lowerStem(path);
        }

        void revealWhenStarted(Session &session, Z2SeqMgr &seq) {
            PCASTPosition position;
            const bool sounding = ownStreamSounding(session, position);
            if (!sounding && Clock::now() < session.startBy)
                return;
            if (sounding && session.options.startSeconds > 0.0)
                PC_SeekAST(position.token, static_cast<u64>(session.options.startSeconds * position.sampleRate));
            session.muted = false;
            if (seq.mStreamBgmHandle)
                seq.mStreamBgmHandle->getFader()->fadeIn(session.options.fadeIn);
        }

        bool sessionPlaying(const Session &session) {
            Z2SeqMgr *seq = Z2GetSeqMgr();
            if (!seq)
                return false;
            return (session.stream ? seq->getStreamBgmID() : seq->getMainBgmID()) == session.id;
        }

        void endSession(u32 fade, bool resumeScene = true) {
            Z2SeqMgr *seq = Z2GetSeqMgr();
            const Session session = *sSession;
            sSession.reset();
            if (!seq)
                return;
            bool replaced = false;
            if (session.stream) {
                if (seq->getStreamBgmID() == session.id)
                    seq->bgmStreamStop(fade);
                if (session.sceneMuted)
                    seq->unMuteSceneBgm(fade);
            } else if (seq->getMainBgmID() == session.id) {
                seq->bgmStop(fade, 0);
                replaced = true;
            }
            Z2SceneMgr *scene = Z2GetSceneMgr();
            if (resumeScene && scene && scene->isInGame() && (replaced || seq->getMainBgmID() == kNoBgm))
                scene->sceneBgmStart();
        }
    }

    int audioPlayBgm(lua_State *L) {
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "Audio.playBgm needs an active mod");
        if (lua_type(L, 1) != LUA_TSTRING && lua_type(L, 1) != LUA_TNUMBER)
            luaL_error(L, "Audio.playBgm: expected a sound id or a stream name");
        const Options options = checkOptions(L);
        Z2SeqMgr *seq = Z2GetSeqMgr();
        const std::optional<u32> id = seq ? resolveBgm(L) : std::nullopt;
        if (!id) {
            lua_pushboolean(L, 0);
            return 1;
        }
        if (sSession && sSession->modId != owner && sessionPlaying(*sSession)) {
            lua_pushboolean(L, 0);
            return 1;
        }
        if (sSession)
            endSession(0);
        const bool stream = JAISoundID(*id).id_.info.type.parts.sectionID == kStreamSection;
        Session session{owner, *id, stream, options};
        if (stream) {
            if (options.alone)
                stopOtherStreams(*id);
            seq->bgmStreamPrepare(*id);
            muteUntilStarted(session, *seq);
            seq->bgmStreamPlay();
        } else {
            seq->bgmStart(*id, 0, 0);
        }
        sSession = std::move(session);
        lua_pushboolean(L, 1);
        return 1;
    }

    int audioStopBgm(lua_State *L) {
        const u32 fade = fadeFrames(L, 1, "Audio.stopBgm");
        if (sSession && sSession->modId == activeModId())
            endSession(fade, resumesScene(L));
        return 0;
    }

    int audioBgmPlaying(lua_State *L) {
        const bool playing = sSession && sSession->modId == activeModId() && sessionPlaying(*sSession);
        lua_pushboolean(L, playing ? 1 : 0);
        return 1;
    }

    GameMusicManager &GameMusicManager::instance() {
        static GameMusicManager sInstance;
        return sInstance;
    }

    void GameMusicManager::onModUnload(std::string_view modId) {
        if (sSession && sSession->modId == modId)
            endSession(0);
    }

    void GameMusicManager::onShutdown() {
        sSession.reset();
    }

    void GameMusicManager::onUpdate() {
        Z2SeqMgr *seq = Z2GetSeqMgr();
        if (!sSession || !sSession->stream || !seq)
            return;
        const bool playing = sessionPlaying(*sSession);
        if (playing && sSession->options.alone)
            stopOtherStreams(sSession->id);
        if (playing && sSession->muted)
            revealWhenStarted(*sSession, *seq);
        if (playing || sSession->sceneMuted)
            return;
        seq->muteSceneBgm(0, 0.0f);
        sSession->sceneMuted = true;
    }
}
