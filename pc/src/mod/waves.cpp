#include "cr/mod/waves.hpp"

#include "cr/mod/registry.hpp"
#include "cr/mod/runtime.hpp"

#include <algorithm>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace cr::mod::waves {
    namespace {
        constexpr double kMinSampleRate = 1000.0;
        constexpr double kMaxSampleRate = 192000.0;

        struct Replacement {
            int handle;
            u32 key;
            std::string modId;
            WavePtr wave;
        };

        std::vector<Replacement> sReplacements;
        int sNextHandle = 1;
        int sListener = 0;

        std::mutex sActiveMutex;
        std::unordered_map<u32, WavePtr> sActive;

        u32 keyOf(u32 bank, u32 id) {
            return bank << 16 | id;
        }

        bool inRange(double value, double low, double high) {
            return value >= low && value <= high;
        }

        WavePtr winnerOf(u32 key) {
            const Replacement *winner = nullptr;
            for (const Replacement &entry: sReplacements) {
                if (entry.key != key)
                    continue;
                if (!winner || registry::loadOrderOf(entry.modId) <= registry::loadOrderOf(winner->modId))
                    winner = &entry;
            }
            return winner ? winner->wave : nullptr;
        }

        void activate(u32 key) {
            WavePtr wave = winnerOf(key);
            std::lock_guard<std::mutex> lock(sActiveMutex);
            sActive[key].swap(wave);
        }

        void activateAll() {
            for (const Replacement &entry: sReplacements)
                activate(entry.key);
        }
    }

    std::string build(const Options &options, std::vector<u8> samples, Wave &out) {
        const bool adpcm = options.format == "adpcm4";
        if (!adpcm && options.format != "pcm16")
            return "unknown format '" + options.format + "', use adpcm4 or pcm16";

        const std::size_t blockBytes = adpcm ? 9 : 2;
        const std::size_t blockSamples = adpcm ? 16 : 1;
        if (samples.empty() || samples.size() % blockBytes != 0)
            return std::to_string(samples.size()) + " bytes is not a whole number of " + options.format + " blocks";

        const std::size_t count = samples.size() / blockBytes * blockSamples;
        if (count > kMaxSamples)
            return std::to_string(count) + " samples is too long, the limit is " + std::to_string(kMaxSamples);
        if (!inRange(options.sampleRate, kMinSampleRate, kMaxSampleRate))
            return "sample_rate " + std::to_string(options.sampleRate) + " is not between 1000 and 192000";
        if (!inRange(options.baseKey, 0, 127))
            return "base_key must be between 0 and 127";
        if (!inRange(options.last, -32768, 32767) || !inRange(options.penult, -32768, 32767))
            return "sample_value_last and sample_value_penult must be between -32768 and 32767";

        const double loopStart = options.loop ? options.loopStart : 0.0;
        const double loopEnd = options.loop ? (std::min)(options.loopEnd, static_cast<double>(count)) : count;
        if (!(loopStart >= 0.0 && loopEnd >= loopStart + 1.0))
            return "the loop must start before it ends";

        out.info.mWaveFormat = adpcm ? WAVE_FORMAT_ADPCM4 : WAVE_FORMAT_PCM16;
        out.info.mBaseKey = static_cast<u8>(options.baseKey);
        out.info.mLoopFlag = options.loop ? 0xFF : 0;
        out.info.mSampleRate = static_cast<f32>(options.sampleRate);
        out.info.mOffsetStart = 0;
        out.info.mOffsetLength = static_cast<int>(samples.size());
        out.info.mLoopStartSample = static_cast<u32>(loopStart);
        out.info.mLoopEndSample = static_cast<int>(loopEnd);
        out.info.mSampleCount = static_cast<int>(count);
        out.info.mpLast = static_cast<s16>(options.last);
        out.info.mpPenult = static_cast<s16>(options.penult);
        out.samples = std::move(samples);
        return {};
    }

    int replace(u32 bank, u16 id, std::string_view modId, WavePtr wave) {
        if (sListener == 0)
            sListener = subscribeChanged([] { activateAll(); });

        const int handle = sNextHandle++;
        const u32 key = keyOf(bank, id);
        sReplacements.push_back({handle, key, std::string(modId), std::move(wave)});
        activate(key);
        return handle;
    }

    bool remove(int handle, std::string_view modId) {
        const auto it = std::find_if(sReplacements.begin(), sReplacements.end(), [&](const Replacement &entry) {
            return entry.handle == handle && entry.modId == modId;
        });
        if (it == sReplacements.end())
            return false;

        const u32 key = it->key;
        sReplacements.erase(it);
        activate(key);
        return true;
    }

    void releaseMod(std::string_view modId) {
        std::vector<u32> keys;
        for (const Replacement &entry: sReplacements) {
            if (entry.modId == modId)
                keys.push_back(entry.key);
        }
        std::erase_if(sReplacements, [&](const Replacement &entry) { return entry.modId == modId; });
        for (const u32 key: keys)
            activate(key);
    }

    void clear() {
        sReplacements.clear();
        std::unordered_map<u32, WavePtr> old;
        std::lock_guard<std::mutex> lock(sActiveMutex);
        sActive.swap(old);
    }

    WavePtr find(u32 bank, u32 id) {
        std::lock_guard<std::mutex> lock(sActiveMutex);
        const auto it = sActive.find(keyOf(bank, id));
        return it == sActive.end() ? nullptr : it->second;
    }
}
