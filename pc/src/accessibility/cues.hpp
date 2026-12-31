#pragma once

#include "dolphin/types.h"

namespace cr::accessibility {
enum class Cue { Enemy, Person, Epona, Chest, Item, Eye, Switch, Door, Animal, Count };

namespace cues {
void play(Cue cue, f32 volume, s16 turn);
}  // namespace cues
}  // namespace cr::accessibility
