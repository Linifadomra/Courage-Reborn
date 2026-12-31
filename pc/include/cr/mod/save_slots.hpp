#ifndef CR_MOD_SAVE_SLOTS_HPP
#define CR_MOD_SAVE_SLOTS_HPP

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cr::mod::saveSlots {
    inline constexpr std::string_view kEngineKeyPrefix = "courage.";

#if PC_MOD

    void refreshMods();

    std::vector<std::string> missingMods(std::string_view cardId, int slot);

    bool refusesLoad(int slot);

    void reset();

    void slotLoaded(int slot);

    void slotWritten(int slot);

    void slotErased(int slot);

    void slotCopied(int from, int to);

    std::optional<std::string> modData(std::string_view modId, std::string_view key);

    void setModData(std::string_view modId, std::string_view key, std::optional<std::string> value);

    void cardDeleted(std::string_view cardId);

#else

    inline std::vector<std::string> missingMods(std::string_view, int) {
        return {};
    }

    inline void slotWritten(int) {
    }

    inline void cardDeleted(std::string_view) {
    }

#endif
}

#endif
