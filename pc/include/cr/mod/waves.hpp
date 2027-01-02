#ifndef CR_MOD_WAVES_HPP
#define CR_MOD_WAVES_HPP

#include "JSystem/JAudio2/JASWaveInfo.h"

#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace cr::mod::waves {
    constexpr u32 kSoundEffects = 0;
    constexpr u32 kMusicSamples = 1;
    constexpr u32 kBankCount = 2;
    constexpr u32 kMaxSamples = 0xFFFF0;

    struct Options {
        bool raw = false;
        std::string format;
        double sampleRate = 0.0;
        double baseKey = 60.0;
        bool loop = false;
        double loopStart = 0.0;
        double loopEnd = std::numeric_limits<double>::infinity();
        double last = 0.0;
        double penult = 0.0;
    };

    struct Wave {
        JASWaveInfo info;
        std::vector<u8> samples;
    };

    using WavePtr = std::shared_ptr<const Wave>;

#if PC_MOD

    std::string build(const Options &options, std::vector<u8> samples, Wave &out);

    int replace(u32 bank, u16 id, std::string_view modId, WavePtr wave);

    bool remove(int handle, std::string_view modId);

    void releaseMod(std::string_view modId);

    void clear();

    WavePtr find(u32 bank, u32 id);

#else

    inline WavePtr find(u32, u32) {
        return {};
    }

#endif
}

#endif
