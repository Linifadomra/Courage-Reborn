#ifndef CR_CORE_SAVE_FOLDER_HPP
#define CR_CORE_SAVE_FOLDER_HPP

#include <filesystem>
#include <string>
#include <string_view>

namespace cr::saveFolder {
    void setProfile(std::string_view profile);

    std::string profile();

    std::filesystem::path path();

    std::string activeSave();

    void setActiveSave(std::string_view name);
}

#endif
