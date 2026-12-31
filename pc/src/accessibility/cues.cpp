#include "cues.hpp"

#include "SSystem/SComponent/c_math.h"
#include "cr/accessibility/voice.hpp"
#include "cr/audio/volume.hpp"
#include "cr/utility/log.hpp"

#include <rainfall/audio/audio.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>
#include <random>
#include <span>
#include <vector>

CR_FILENAME_LOGGER();

namespace cr::accessibility::cues {
namespace {

constexpr float kRate = 32000.0f;
constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
constexpr float kLevel = 0.16f * 32767.0f;
constexpr float kUnderVoice = 0.5f;
constexpr float kBehindCutoff = 650.0f;
constexpr s16 kQuarterTurn = 0x4000;

struct Partial {
    float ratio;
    float level;
};

using Wave = std::array<Partial, 3>;

constexpr Wave kNoise = {};
constexpr Wave kSine = {{{1, 1}}};
constexpr Wave kSoft = {{{1, 0.7f}, {2, 0.25f}, {3, 0.1f}}};
constexpr Wave kSquare = {{{1, 1}, {3, 1 / 3.0f}, {5, 1 / 5.0f}}};
constexpr Wave kBell = {{{1, 0.6f}, {2.76f, 0.3f}, {5.4f, 0.15f}}};

struct Tone {
    Cue cue;
    Wave wave;
    float from;
    float to;
    float seconds;
    float fade;
    float rest = 0.0f;
    float cutoff = 0.0f;
};

constexpr Tone kTones[] = {
    {Cue::Enemy, kSquare, 196, 147, 0.11f, 2, 0.03f},
    {Cue::Enemy, kSquare, 196, 110, 0.16f, 3},
    {Cue::Person, kSoft, 330, 392, 0.09f, 5},
    {Cue::Person, kSoft, 392, 349, 0.14f, 5},
    {Cue::Epona, kNoise, 0, 0, 0.04f, 8, 0.05f, 1400},
    {Cue::Epona, kNoise, 0, 0, 0.04f, 8, 0.09f, 1400},
    {Cue::Epona, kNoise, 0, 0, 0.04f, 8, 0.05f, 1400},
    {Cue::Epona, kNoise, 0, 0, 0.04f, 8, 0, 1400},
    {Cue::Chest, kBell, 1047, 1047, 0.07f, 5},
    {Cue::Chest, kBell, 1397, 1397, 0.07f, 5},
    {Cue::Chest, kBell, 1760, 1760, 0.22f, 5},
    {Cue::Item, kBell, 2093, 2093, 0.05f, 5, 0.03f},
    {Cue::Item, kBell, 2637, 2637, 0.14f, 5},
    {Cue::Eye, kBell, 1568, 2093, 0.1f, 2},
    {Cue::Eye, kBell, 2093, 1568, 0.16f, 5},
    {Cue::Switch, kSquare, 1800, 1800, 0.02f, 5, 0.05f},
    {Cue::Switch, kSquare, 900, 900, 0.05f, 5},
    {Cue::Door, kNoise, 0, 0, 0.07f, 7, 0.06f, 900},
    {Cue::Door, kNoise, 0, 0, 0.09f, 7, 0, 900},
    {Cue::Animal, kSine, 620, 740, 0.08f, 5},
    {Cue::Animal, kSine, 740, 560, 0.08f, 5},
    {Cue::Exit, kSine, 392, 784, 0.16f, 1.5f},
    {Cue::Exit, kSine, 784, 784, 0.14f, 5},
    {Cue::Ladder, kSquare, 440, 440, 0.045f, 5, 0.02f},
    {Cue::Ladder, kSquare, 554, 554, 0.045f, 5, 0.02f},
    {Cue::Ladder, kSquare, 659, 659, 0.045f, 5, 0.02f},
    {Cue::Ladder, kSquare, 880, 880, 0.06f, 5},
    {Cue::Wall, kSquare, 440, 440, 0.045f, 5, 0.02f},
    {Cue::Wall, kSquare, 554, 554, 0.045f, 5, 0.02f},
    {Cue::Wall, kSquare, 659, 659, 0.045f, 5, 0.02f},
    {Cue::Wall, kSquare, 880, 880, 0.06f, 5},
    {Cue::Crawl, kNoise, 0, 0, 0.3f, 1.5f, 0, 700},
    {Cue::Crawl, kSine, 147, 98, 0.16f, 5},
    {Cue::Obstacle, kSquare, 131, 131, 0.07f, 4, 0.05f},
    {Cue::Obstacle, kSquare, 98, 98, 0.12f, 4},
    {Cue::Aim, kSine, 660, 660, 0.05f, 3},
    {Cue::Ready, kBell, 1319, 1319, 0.05f, 4},
    {Cue::Beacon, kSoft, 1175, 1175, 0.07f, 3},
    {Cue::Arrival, kSoft, 784, 784, 0.1f, 5},
    {Cue::Arrival, kSoft, 988, 988, 0.1f, 5},
    {Cue::Arrival, kSoft, 1319, 1319, 0.3f, 5},
    {Cue::Drop, kSoft, 440, 220, 0.12f, 2},
    {Cue::Danger, kSquare, 220, 220, 0.06f, 1, 0.02f},
    {Cue::Danger, kSquare, 156, 156, 0.1f, 2},
    {Cue::Gap, kBell, 988, 1480, 0.12f, 3},
    {Cue::Ledge, kSoft, 294, 587, 0.14f, 2},
};

std::vector<s16> s_sounds[static_cast<size_t>(Cue::Count)][2];

void muffle(std::span<float> samples, float cutoff) {
    const float part = 1.0f - std::exp(-kTurn * cutoff / kRate);
    float last = 0.0f;
    for (float& value : samples) {
        last += part * (value - last);
        value = last;
    }
}

std::vector<s16> build(Cue cue, bool isBehind) {
    std::minstd_rand noise;
    std::uniform_real_distribution<float> hiss(-1.0f, 1.0f);
    std::vector<float> samples;
    float sounding = 0.0f;
    for (const Tone& tone : kTones) {
        if (tone.cue != cue) {
            continue;
        }
        const size_t start = samples.size();
        const float count = std::round(tone.seconds * kRate);
        sounding += count;
        float phase = 0.0f;
        for (float n = 0.0f; n < count; n++) {
            const float at = n / count;
            phase += kTurn * std::lerp(tone.from, tone.to, at) / kRate;
            float value = tone.cutoff > 0.0f ? hiss(noise) : 0.0f;
            for (const Partial& partial : tone.wave) {
                value += partial.level * std::sin(partial.ratio * phase);
            }
            const float edges =
                std::min({1.0f, n / (0.004f * kRate), (count - n) / (0.005f * kRate)});
            samples.push_back(value * edges * std::exp(-tone.fade * at));
        }
        if (tone.cutoff > 0.0f) {
            muffle(std::span(samples).subspan(start), tone.cutoff);
        }
        samples.resize(samples.size() + static_cast<size_t>(tone.rest * kRate));
    }
    if (isBehind) {
        muffle(samples, kBehindCutoff);
    }
    const float power = std::inner_product(samples.begin(), samples.end(), samples.begin(), 0.0f);
    const float gain = kLevel / std::sqrt(power / sounding);
    std::vector<s16> pcm;
    for (const float value : samples) {
        pcm.push_back(static_cast<s16>(std::clamp(value * gain, -32767.0f, 32767.0f)));
    }
    return pcm;
}

}  // namespace

void play(Cue cue, f32 volume, s16 turn, f32 pitch) {
    const bool isBehind = std::abs(turn) > kQuarterTurn;
    std::vector<s16>& samples = s_sounds[static_cast<size_t>(cue)][isBehind];
    if (samples.empty()) {
        samples = build(cue, isBehind);
    }
    std::vector<s16> pitched;
    for (f32 at = 0.0f; at <= samples.size() - 1; at += pitch) {
        const size_t before = static_cast<size_t>(at);
        const size_t after = static_cast<size_t>(std::ceil(at));
        pitched.push_back(
            static_cast<s16>(std::lerp(samples[before], samples[after], at - before)));
    }
    const float pan = (1.0f - cM_ssin(turn)) / 2.0f;
    const float room = voice::isSpeaking() ? kUnderVoice : 1.0f;
    if (PC_SubmitPCMPanned(pitched.data(), static_cast<int>(pitched.size()), 1,
                           volume * room * audio::sfxVolumeScale(), pan, false) < 0)
    {
        LOG_WARN("a cue could not be played");
    }
}

}  // namespace cr::accessibility::cues
