#pragma once

#include "SSystem/SComponent/c_xyz.h"

#include <string_view>
#include <vector>

namespace cr::accessibility::descriptions {

struct Line {
    f32 frame = 0.0f;
    u32 after = 0;
    std::string_view text;
};

struct Place {
    std::string_view stage;
    int room;
    int layer;

    bool operator==(const Place&) const = default;
};

struct Event {
    std::string_view name;
    bool isDemo;
    std::vector<Place> places;
    std::vector<Line> lines;
};

struct Shot {
    std::string_view stage;
    int room;
    cXyz camera;
    std::vector<Line> lines;
};

const std::vector<Event>& events();
const std::vector<Shot>& shots();

}  // namespace cr::accessibility::descriptions
