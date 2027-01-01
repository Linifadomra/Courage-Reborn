#pragma once

#include "JSystem/JUtility/JUTTexture.h"

#include "dolphin/types.h"

#include <filesystem>
#include <optional>

namespace cr::mod::api {
    constexpr int kItemIconSize = 48;
    constexpr int kItemIconColors = 256;

    struct ItemIcon {
        ResTIMG header;
        u8 pixels[kItemIconSize * kItemIconSize];
        u8 palette[kItemIconColors * 2];
    };

    std::optional<ItemIcon> loadItemIcon(const std::filesystem::path &png);
}
