#pragma once

namespace cr::audio {

void applyConfig();
void applyChannels();
void applyReverb();

float musicVolumeScale();
void setMusicHeld(bool held);
float sfxVolumeScale();

}  // namespace cr::audio
