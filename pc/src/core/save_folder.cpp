#include "cr/core/save_folder.hpp"

#include "cr/core/config/config.hpp"
#include "cr/core/paths.hpp"
#include "cr/utility/log.hpp"
CR_FILENAME_LOGGER();

#include <fstream>
#include <mutex>
#include <system_error>

namespace cr::saveFolder {
    namespace {
        namespace fs = std::filesystem;

        constexpr std::string_view kActiveSaveFile = "active_save.txt";

        std::mutex sMutex;
        std::string sProfile;
        std::string sProfileActiveSave;

        fs::path profileFolder(std::string_view profile) {
            const fs::path base = Paths::UserDirFolder(Config::paths.save_folder.value);
            return profile.empty() ? base : base / profile;
        }

        std::string readActiveSave(const fs::path &folder) {
            std::ifstream file(folder / kActiveSaveFile, std::ios::binary);
            std::string name;
            std::getline(file, name);
            while (!name.empty() && (name.back() == '\r' || name.back() == ' '))
                name.pop_back();
            return name;
        }

        void writeActiveSave(const fs::path &folder, std::string_view name) {
            std::error_code ec;
            fs::create_directories(folder, ec);
            std::ofstream file(folder / kActiveSaveFile, std::ios::binary | std::ios::trunc);
            file << name << '\n';
            if (!file)
                LOG_WARN("could not write {}", (folder / kActiveSaveFile).string());
        }
    }

    void setProfile(std::string_view profile) {
        std::lock_guard<std::mutex> lock(sMutex);
        sProfile = profile;
        sProfileActiveSave = profile.empty() ? std::string() : readActiveSave(profileFolder(profile));
    }

    std::string profile() {
        std::lock_guard<std::mutex> lock(sMutex);
        return sProfile;
    }

    std::filesystem::path path() {
        return profileFolder(profile());
    }

    std::string activeSave() {
        std::lock_guard<std::mutex> lock(sMutex);
        return sProfile.empty() ? Config::paths.active_save.value : sProfileActiveSave;
    }

    void setActiveSave(std::string_view name) {
        std::lock_guard<std::mutex> lock(sMutex);
        if (sProfile.empty()) {
            if (Config::paths.active_save.value != name) {
                Config::paths.active_save.value = name;
                Config::WriteConfig();
            }
            return;
        }
        if (sProfileActiveSave == name)
            return;
        sProfileActiveSave = name;
        writeActiveSave(profileFolder(sProfile), name);
    }
}
