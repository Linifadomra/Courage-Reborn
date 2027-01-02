#include "cr/mod/api/audio.hpp"

#include "cr/mod/context.hpp"
#include "cr/mod/host.hpp"
#include "cr/utility/log.hpp"
#include "rainfall/audio/audio.h"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio_config.hpp"

#include <lua.h>
#include <lualib.h>
#include <sol/sol.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

CR_FILENAME_LOGGER();

namespace cr::mod::api {
namespace {

namespace fs = std::filesystem;

constexpr std::uintmax_t kMaxWaveFileBytes = 64 * 1024 * 1024;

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

int waveBankNumber(const std::string &name) {
    if (name == "sound_effects") return waves::kSoundEffects;
    if (name == "music_samples") return waves::kMusicSamples;
    return -1;
}

fs::path modFilePath(std::string file) {
    std::replace(file.begin(), file.end(), '\\', '/');
    const fs::path modDir = host().modDir(activeModId());
    if (file.empty() || modDir.empty()) return {};
    try {
        const fs::path root = fs::weakly_canonical(modDir);
        const fs::path path = fs::weakly_canonical(root / fs::path(std::u8string(file.begin(), file.end())));
        const fs::path inside = path.lexically_relative(root);
        if (inside.empty() || *inside.begin() == "..") return {};
        return path;
    } catch (const std::exception &) {
        return {};
    }
}

bool readWaveFile(const fs::path &path, std::vector<u8> &out) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return false;
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec || size > kMaxWaveFileBytes) return false;
    std::ifstream file(path, std::ios::binary);
    out.resize(static_cast<std::size_t>(size));
    return static_cast<bool>(file.read(reinterpret_cast<char *>(out.data()), static_cast<std::streamsize>(size)));
}

bool decodeWav(const std::vector<u8> &file, std::vector<u8> &samples, waves::Options &options) {
    ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 1, 0);
    config.encodingFormat = ma_encoding_format_wav;
    ma_decoder decoder;
    if (ma_decoder_init_memory(file.data(), file.size(), &config, &decoder) != MA_SUCCESS) return false;

    ma_uint64 frames = 0;
    ma_decoder_get_length_in_pcm_frames(&decoder, &frames);
    std::vector<s16> pcm(static_cast<std::size_t>(std::min<ma_uint64>(frames, waves::kMaxSamples + 1)));
    ma_uint64 read = 0;
    ma_decoder_read_pcm_frames(&decoder, pcm.data(), pcm.size(), &read);
    options.format = "pcm16";
    options.sampleRate = decoder.outputSampleRate;
    ma_decoder_uninit(&decoder);

    samples.clear();
    for (std::size_t i = 0; i < read; ++i) {
        samples.push_back(static_cast<u8>(pcm[i] >> 8));
        samples.push_back(static_cast<u8>(pcm[i]));
    }
    return true;
}

std::string loadSamples(const std::string &file, waves::Options &options, std::vector<u8> &samples) {
    const fs::path path = modFilePath(file);
    if (path.empty()) return "the path is not inside the mod folder";
    if (!readWaveFile(path, samples)) return "the file is missing, unreadable or too big";
    if (options.raw) return {};

    const std::vector<u8> wav = std::move(samples);
    if (!decodeWav(wav, samples, options)) return "the file is not a .wav, raw samples need raw_wave";
    return {};
}

waves::Options waveOptions(const sol::optional<sol::table> &info) {
    waves::Options options;
    if (!info) return options;
    options.baseKey = info->get_or("base_key", options.baseKey);
    options.loop = info->get_or("loop", options.loop);
    options.loopStart = info->get_or("loop_start_sample", options.loopStart);
    options.loopEnd = info->get_or("loop_end_sample", options.loopEnd);

    const sol::optional<sol::table> raw = (*info)["raw_wave"];
    if (!raw) return options;
    options.raw = true;
    options.format = raw->get_or("format", options.format);
    options.sampleRate = raw->get_or("sample_rate", options.sampleRate);
    options.last = raw->get_or("sample_value_last", options.last);
    options.penult = raw->get_or("sample_value_penult", options.penult);
    return options;
}

} // namespace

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

int AudioManager::replaceWave(const char *bank, double id, const char *file, waves::Options options) {
    const std::string bankName = bank ? bank : "";
    const std::string fileName = file ? file : "";
    const int bankNumber = waveBankNumber(bankName);
    std::vector<u8> samples;
    auto wave = std::make_shared<waves::Wave>();

    std::string error;
    if (bankNumber < 0)
        error = "unknown bank, use sound_effects or music_samples";
    else if (!(id >= 0 && id <= 0xFFFF) || id != std::floor(id))
        error = "the wave id must be a whole number from 0 to 65535";
    else
        error = loadSamples(fileName, options, samples);
    if (error.empty())
        error = waves::build(options, std::move(samples), *wave);
    if (!error.empty()) {
        LOG_WARN("mod {}: replace_wave {} {} with '{}' failed: {}", activeModId(), bankName, id, fileName, error);
        return -1;
    }
    return waves::replace(bankNumber, static_cast<u16>(id), activeModId(), std::move(wave));
}

bool AudioManager::removeWave(int handle) {
    return waves::remove(handle, activeModId());
}

void AudioManager::releaseMod(std::string_view modId) {
    if (modId.empty()) return;
    waves::releaseMod(modId);
    for (auto it = s_activeHandles.begin(); it != s_activeHandles.end();) {
        if (it->second == modId) {
            PC_StopPCM(it->first);
            it = s_activeHandles.erase(it);
        } else {
            ++it;
        }
    }
}

void AudioManager::shutdown() {
    stopAll();
    waves::clear();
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

    audio["replace_wave"] = [](sol::this_state s, const char* bank, sol::optional<double> id, const char* file, sol::optional<sol::table> info) -> sol::object {
        int handle = AudioManager::instance().replaceWave(bank, id.value_or(-1.0), file, waveOptions(info));
        if (handle < 0) return sol::make_object(s, sol::lua_nil);
        return sol::make_object(s, handle);
    };

    audio["remove_wave"] = [](sol::optional<int> handle) -> bool {
        return AudioManager::instance().removeWave(handle.value_or(-1));
    };

    sol::stack::push(L, audio);
    return 1;
}

} // namespace cr::mod::api

