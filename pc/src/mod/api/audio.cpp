#include "cr/mod/api/audio.hpp"

#include "cr/mod/api/game_music.hpp"
#include "cr/mod/api/holds.hpp"
#include "cr/mod/api/tracks.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"
#include "rainfall/audio/audio.h"

#if CR_UI_CREACT
#include "cr/ui/overlay.hpp"
#include "cr/ui/themes/runtime.hpp"
#include "cr/ui/ui_audio.hpp"
#endif

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio_config.hpp"

#include <lua.h>
#include <lualib.h>
#include <sol/sol.hpp>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cr::mod::api {
namespace {

int decodeAudioFile(const char* path, std::vector<s16>& outSamples, int* outFrames, int* outChannels) {
    if (!path || !outFrames || !outChannels) return -1;
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 32000);
    ma_decoder dec;
    if (ma_decoder_init_file(path, &cfg, &dec) != MA_SUCCESS) return -1;

    ma_uint64 total = 0;
    ma_decoder_get_length_in_pcm_frames(&dec, &total);

    int channels = static_cast<int>(dec.outputChannels);
    if (total == 0) total = 1024 * 1024;

    try {
        outSamples.resize(static_cast<size_t>(total * channels));
    } catch (...) {
        ma_decoder_uninit(&dec);
        return -1;
    }

    ma_uint64 read = 0;
    ma_decoder_read_pcm_frames(&dec, outSamples.data(), total, &read);
    ma_decoder_uninit(&dec);

    outSamples.resize(static_cast<size_t>(read * channels));
    *outFrames = static_cast<int>(read);
    *outChannels = channels;
    return 0;
}

std::unordered_map<int, std::string> s_activeHandles;

constexpr float kMaxThemeVolume = 2.0f;
constexpr float kMaxThemeFadeSeconds = 30.0f;

std::string themeTrackName(std::string_view modId) {
    return "mod:" + std::string(modId);
}

#if CR_UI_CREACT
const cr::ui::themes::AudioFile *findThemeTrack(std::string_view name) {
    const cr::ui::themes::Theme *theme = cr::ui::themes::active();
    if (!theme)
        return nullptr;
    const auto found = theme->tracks.find(name);
    return found == theme->tracks.end() ? nullptr : &found->second;
}

int audioPlayTheme(lua_State *L) {
    const char *track = luaL_checkstring(L, 1);
    const float volume = static_cast<float>(luaL_optnumber(L, 2, 1.0));
    const std::string &owner = activeModId();
    if (owner.empty())
        luaL_error(L, "Audio.playTheme needs an active mod");
    if (!(volume >= 0.0f && volume <= kMaxThemeVolume))
        luaL_error(L, "Audio.playTheme: volume must be 0 to %g", kMaxThemeVolume);
    const cr::ui::themes::AudioFile *found = findThemeTrack(track);
    if (!found) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::filesystem::path file(std::u8string(found->file.begin(), found->file.end()));
    cr::ui::playTrack(themeTrackName(owner), cr::ui::overlay().assetsRoot() / file, found->gain * volume, false, 0.0f);
    lua_pushboolean(L, 1);
    return 1;
}

int audioStopTheme(lua_State *L) {
    const float fadeSeconds = static_cast<float>(luaL_optnumber(L, 1, 0.0));
    if (!(fadeSeconds >= 0.0f && fadeSeconds <= kMaxThemeFadeSeconds))
        luaL_error(L, "Audio.stopTheme: fade seconds must be 0 to %g", kMaxThemeFadeSeconds);
    cr::ui::stopTrack(themeTrackName(activeModId()), fadeSeconds);
    return 0;
}
#endif

} // namespace

bool decodeAudio(const char *path, std::vector<s16> &samples, int &frames, int &channels) {
    return decodeAudioFile(path, samples, &frames, &channels) == 0 && frames > 0 && !samples.empty();
}

AudioManager &AudioManager::instance() {
    static AudioManager s_instance;
    return s_instance;
}

int AudioManager::play(const char *path, float volume, bool loop) {
    if (!path || !path[0]) return -1;
    std::vector<s16> samples;
    int frames = 0;
    int channels = 0;

    if (decodeAudioFile(path, samples, &frames, &channels) != 0 || samples.empty()) {
        return -1;
    }

    int handle = PC_SubmitPCM(samples.data(), frames, channels, volume, loop);

    if (handle >= 0) {
        s_activeHandles[handle] = std::string(activeModId());
    }
    return handle;
}

void AudioManager::stop(int handle) {
    PC_StopPCM(handle);
    s_activeHandles.erase(handle);
}

void AudioManager::setVolume(int handle, float volume) {
    PC_SetPCMVolume(handle, volume);
}

bool AudioManager::isPlaying(int handle) const {
    return PC_IsPCMPlaying(handle);
}

void AudioManager::stopAll() {
    PC_StopAllPCM();
    s_activeHandles.clear();
}

void AudioManager::releaseMod(std::string_view modId) {
    if (modId.empty()) return;
    for (auto it = s_activeHandles.begin(); it != s_activeHandles.end();) {
        if (it->second == modId) {
            PC_StopPCM(it->first);
            it = s_activeHandles.erase(it);
        } else {
            ++it;
        }
    }
#if CR_UI_CREACT
    cr::ui::stopTrack(themeTrackName(modId), 0.0f);
#endif
}

void AudioManager::shutdown() {
    stopAll();
}

int openCourageAudio(lua_State *L) {
    sol::state_view lua(L);
    sol::table audio = lua.create_table();

    audio["play"] = [](sol::this_state s, const char* path, sol::optional<float> vol, sol::optional<bool> loop) -> sol::object {
        int handle = AudioManager::instance().play(path, vol.value_or(1.0f), loop.value_or(false));
        if (handle < 0) return sol::make_object(s, sol::lua_nil);
        return sol::make_object(s, handle);
    };

    audio["stop"] = [](int handle) {
        AudioManager::instance().stop(handle);
    };

    audio["set_volume"] = [](int handle, float volume) {
        AudioManager::instance().setVolume(handle, volume);
    };

    audio["is_playing"] = [](int handle) -> bool {
        return AudioManager::instance().isPlaying(handle);
    };

    audio["stop_all"] = []() {
        AudioManager::instance().stopAll();
    };

    sol::stack::push(L, audio);
    lua::setFunction(L, "holdMusic", audioHoldMusic);
    lua::setFunction(L, "releaseMusic", audioReleaseMusic);
    lua::setFunction(L, "loadTrack", audioLoadTrack);
    lua::setFunction(L, "addLayer", audioAddLayer);
    lua::setFunction(L, "freeTrack", audioFreeTrack);
    lua::setFunction(L, "startTrack", audioStartTrack);
    lua::setFunction(L, "stopTrack", audioStopTrack);
    lua::setFunction(L, "fadeLayer", audioFadeLayer);
    lua::setFunction(L, "trackTime", audioTrackTime);
    lua::setFunction(L, "playBgm", audioPlayBgm);
    lua::setFunction(L, "stopBgm", audioStopBgm);
    lua::setFunction(L, "bgmPlaying", audioBgmPlaying);
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "bgmOptions");
#if CR_UI_CREACT
    lua::setFunction(L, "playTheme", audioPlayTheme);
    lua::setFunction(L, "stopTheme", audioStopTheme);
#endif
    return 1;
}

} // namespace cr::mod::api

