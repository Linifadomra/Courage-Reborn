#include "cr/mod/api/tracks.hpp"

#include "cr/core/config/config.hpp"
#include "cr/mod/api/audio.hpp"
#include "cr/mod/api/track_mixer.hpp"
#include "cr/mod/context.hpp"
#include "rainfall/audio/audio.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr double kFramesPerSecond = 32000.0;
        constexpr double kShortestFade = 0.01;
        constexpr double kLongestFade = 30.0;
        constexpr double kMaxVolume = 2.0;
        constexpr std::size_t kMaxTracks = 16;
        constexpr std::size_t kMaxLayers = 8;
        constexpr float kLoudest = 32767.0f;

        struct ModTrack {
            std::string modId;
            LayeredTrack track;
        };

        std::mutex sLock;
        std::map<int, ModTrack> sTracks;
        std::atomic<float> sMusicVolume{1.0f};
        std::vector<float> sMix;
        int sNextTrack = 1;
        int sSource = -1;

        double checkRange(lua_State *L, double value, double low, double high, const char *what, const char *name) {
            if (!(value >= low && value <= high))
                luaL_error(L, "%s: %s %g is out of range (%g..%g)", what, name, value, low, high);
            return value;
        }

        std::size_t frameAt(const LayeredTrack &track, double seconds) {
            const auto frame = static_cast<std::size_t>(std::max(0.0, seconds) * kFramesPerSecond + 0.5);
            return track.loops ? frame % track.frames : std::min(frame, track.frames - 1);
        }

        void mixTracks(void *, s16 *out, int frames) {
            const std::lock_guard guard(sLock);
            sMix.assign(static_cast<std::size_t>(frames) * 2, 0.0f);
            for (auto &[handle, entry]: sTracks)
                entry.track.mix(sMix.data(), frames);
            const float volume = sMusicVolume.load(std::memory_order_relaxed);
            for (std::size_t i = 0; i < sMix.size(); ++i)
                out[i] = static_cast<s16>(std::clamp(sMix[i] * volume, -kLoudest, kLoudest));
        }

        void refreshMusicVolume() {
            sMusicVolume.store(std::clamp(Config::audio.music_vol.value, 0, 100) / 100.0f, std::memory_order_relaxed);
        }

        LayeredTrack *findTrack(int handle) {
            const auto found = sTracks.find(handle);
            return found != sTracks.end() && found->second.modId == activeModId() ? &found->second.track : nullptr;
        }

        void removeSource() {
            if (sSource >= 0)
                PC_RemovePCMSource(sSource);
            sSource = -1;
        }

        void removeUnusedSource() {
            bool unused = false;
            {
                const std::lock_guard guard(sLock);
                unused = sTracks.empty();
            }
            if (unused)
                removeSource();
        }

        bool readLayer(const char *path, TrackLayer &layer, std::size_t &frames) {
            int count = 0;
            if (!decodeAudio(path, layer.samples, count, layer.channels) || layer.channels < 1 || layer.channels > 2)
                return false;
            frames = static_cast<std::size_t>(count);
            return true;
        }
    }

    int audioLoadTrack(lua_State *L) {
        const char *path = luaL_checkstring(L, 1);
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "Audio.loadTrack needs an active mod");
        ModTrack entry;
        entry.modId = owner;
        TrackLayer layer;
        if (!readLayer(path, layer, entry.track.frames))
            return 0;
        entry.track.layers.push_back(std::move(layer));
        int handle = 0;
        {
            const std::lock_guard guard(sLock);
            if (sTracks.size() >= kMaxTracks)
                return 0;
            handle = sNextTrack++;
            sTracks.emplace(handle, std::move(entry));
        }
        refreshMusicVolume();
        if (sSource < 0)
            sSource = PC_AddPCMSource(mixTracks, nullptr);
        lua_pushinteger(L, handle);
        return 1;
    }

    int audioAddLayer(lua_State *L) {
        const int handle = luaL_checkinteger(L, 1);
        const char *path = luaL_checkstring(L, 2);
        TrackLayer layer;
        std::size_t frames = 0;
        if (!readLayer(path, layer, frames))
            return 0;
        std::size_t count = 0;
        {
            const std::lock_guard guard(sLock);
            LayeredTrack *track = findTrack(handle);
            if (!track || track->frames != frames || track->layers.size() >= kMaxLayers)
                return 0;
            track->layers.push_back(std::move(layer));
            count = track->layers.size();
        }
        lua_pushinteger(L, static_cast<int>(count));
        return 1;
    }

    int audioFreeTrack(lua_State *L) {
        const int handle = luaL_checkinteger(L, 1);
        bool found = false;
        {
            const std::lock_guard guard(sLock);
            found = findTrack(handle) != nullptr;
            if (found)
                sTracks.erase(handle);
        }
        removeUnusedSource();
        lua_pushboolean(L, found ? 1 : 0);
        return 1;
    }

    int audioStartTrack(lua_State *L) {
        const int handle = luaL_checkinteger(L, 1);
        const bool loops = lua_isnoneornil(L, 2) || lua_toboolean(L, 2) != 0;
        const double from = checkRange(L, luaL_optnumber(L, 3, 0.0), 0.0, 86400.0, "Audio.startTrack", "the start");
        const std::lock_guard guard(sLock);
        LayeredTrack *track = findTrack(handle);
        if (track) {
            track->loops = loops;
            track->position = frameAt(*track, from);
            track->playing = true;
        }
        lua_pushboolean(L, track ? 1 : 0);
        return 1;
    }

    int audioStopTrack(lua_State *L) {
        const int handle = luaL_checkinteger(L, 1);
        const std::lock_guard guard(sLock);
        LayeredTrack *track = findTrack(handle);
        if (track)
            track->playing = false;
        lua_pushboolean(L, track ? 1 : 0);
        return 1;
    }

    int audioFadeLayer(lua_State *L) {
        constexpr const char *what = "Audio.fadeLayer";
        const int handle = luaL_checkinteger(L, 1);
        const int number = luaL_checkinteger(L, 2);
        const double volume = checkRange(L, luaL_checknumber(L, 3), 0.0, kMaxVolume, what, "the volume");
        const double seconds = checkRange(L, luaL_optnumber(L, 4, 0.0), 0.0, kLongestFade, what, "the fade");
        const std::lock_guard guard(sLock);
        LayeredTrack *track = findTrack(handle);
        const bool found = track && number >= 1 && number <= static_cast<int>(track->layers.size());
        if (found)
            track->layers[number - 1].fadeTo(static_cast<float>(volume), static_cast<std::size_t>(std::max(seconds, kShortestFade) * kFramesPerSecond));
        lua_pushboolean(L, found ? 1 : 0);
        return 1;
    }

    int audioTrackTime(lua_State *L) {
        const int handle = luaL_checkinteger(L, 1);
        const std::lock_guard guard(sLock);
        const LayeredTrack *track = findTrack(handle);
        if (!track)
            return 0;
        if (track->playing)
            lua_pushnumber(L, track->position / kFramesPerSecond);
        else
            lua_pushnil(L);
        lua_pushnumber(L, track->frames / kFramesPerSecond);
        return 2;
    }

    TrackManager &TrackManager::instance() {
        static TrackManager sInstance;
        return sInstance;
    }

    void TrackManager::onModUnload(std::string_view modId) {
        {
            const std::lock_guard guard(sLock);
            std::erase_if(sTracks, [modId](const auto &entry) { return entry.second.modId == modId; });
        }
        removeUnusedSource();
    }

    void TrackManager::onShutdown() {
        removeSource();
        const std::lock_guard guard(sLock);
        sTracks.clear();
    }

    void TrackManager::onUpdate() {
        if (sSource >= 0)
            refreshMusicVolume();
    }
}
