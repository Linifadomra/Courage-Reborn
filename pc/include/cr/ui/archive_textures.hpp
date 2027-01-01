#ifndef CR_UI_ARCHIVE_TEXTURES_HPP
#define CR_UI_ARCHIVE_TEXTURES_HPP

#include "cr/ui/game_images.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace cr::ui::archiveTextures {
    inline constexpr std::string_view kPrefix = "game/tex/";

    std::vector<gameImages::BuiltImage> build(JKRHeap *heap, const std::vector<std::string> &names);
}

#endif
