#pragma once

#include "dolphin/types.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace cr::mod::api {
    struct TrackLayer {
        std::vector<s16> samples;
        int channels = 0;
        float volume = 0.0f;
        float target = 0.0f;
        float step = 0.0f;

        void fadeTo(float wanted, std::size_t frames) {
            target = wanted;
            step = (wanted - volume) / static_cast<float>(std::max<std::size_t>(frames, 1));
        }

        float nextVolume() {
            if (step != 0.0f) {
                volume += step;
                if ((step > 0.0f) == (volume >= target)) {
                    volume = target;
                    step = 0.0f;
                }
            }
            return volume;
        }
    };

    struct LayeredTrack {
        std::vector<TrackLayer> layers;
        std::size_t frames = 0;
        std::size_t position = 0;
        bool playing = false;
        bool loops = false;

        void mix(float *out, int count) {
            if (!playing || frames == 0)
                return;
            for (int i = 0; i < count; ++i) {
                for (TrackLayer &layer: layers) {
                    const float gain = layer.nextVolume();
                    if (gain == 0.0f)
                        continue;
                    const s16 *sample = &layer.samples[position * layer.channels];
                    out[i * 2] += sample[0] * gain;
                    out[i * 2 + 1] += sample[layer.channels - 1] * gain;
                }
                if (++position >= frames) {
                    position = 0;
                    if (!loops) {
                        playing = false;
                        return;
                    }
                }
            }
        }
    };
}
