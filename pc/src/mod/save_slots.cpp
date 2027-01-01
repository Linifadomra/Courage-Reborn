#include "cr/mod/save_slots.hpp"

#include "cr/core/save_folder.hpp"
#include "cr/mod/events.hpp"
#include "cr/mod/registry.hpp"
#include "cr/mod/runtime.hpp"
#include "cr/utility/log.hpp"
CR_FILENAME_LOGGER();

#include <json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <system_error>

namespace cr::mod::saveSlots {
    namespace fs = std::filesystem;

    namespace {
        using Json = nlohmann::json;
        using ModValues = std::map<std::string, std::string, std::less<> >;
        using SlotData = std::map<std::string, ModValues, std::less<> >;

        struct LoadedMod {
            std::string id;
            std::string name;
            std::string version;
            bool declaresProfile = false;
        };

        constexpr int kSidecarVersion = 1;
        constexpr std::string_view kCardExtension = ".gci";
        constexpr std::string_view kSidecarExtension = ".mods.json";
        constexpr std::string_view kDefaultCardId = "gczelda2";
        constexpr std::string_view kProfileCharacters = "abcdefghijklmnopqrstuvwxyz0123456789-_";

        std::mutex sMutex;
        std::vector<LoadedMod> sLoadedMods;
        std::string sDeclaredProfile;
        bool sProfileResolved = false;

        SlotData &slotData() {
            static SlotData data;
            return data;
        }

        bool isValidProfile(std::string_view profile) {
            return !profile.empty() && profile.size() <= 32 &&
                   profile.find_first_not_of(kProfileCharacters) == std::string_view::npos;
        }

        std::string declaredProfile(const std::vector<registry::Record> &records) {
            std::string declared;
            for (const registry::Record &record: records) {
                const std::string &profile = record.info.saveProfile;
                if (profile.empty())
                    continue;
                if (!isValidProfile(profile)) {
                    LOG_WARN("mod {} declares save profile \"{}\", only a-z, 0-9, - and _ are allowed", record.info.id,
                             profile);
                    continue;
                }
                if (declared.empty())
                    declared = profile;
                else if (declared != profile)
                    LOG_WARN("mod {} declares save profile \"{}\" but \"{}\" is already active, \"{}\" is ignored",
                             record.info.id, profile, declared, profile);
            }
            return declared;
        }

        std::vector<LoadedMod> loadedMods() {
            std::lock_guard<std::mutex> lock(sMutex);
            return sLoadedMods;
        }

        std::string activeCardId() {
            const std::string active = saveFolder::activeSave();
            std::string_view name = active;
            if (name.size() >= kCardExtension.size() &&
                name.compare(name.size() - kCardExtension.size(), kCardExtension.size(), kCardExtension) == 0)
                name.remove_suffix(kCardExtension.size());
            return std::string(name.empty() ? kDefaultCardId : name);
        }

        fs::path sidecarPath(std::string_view cardId) {
            const std::string fileName = std::string(cardId) + std::string(kSidecarExtension);
            return saveFolder::path() / fs::path(std::u8string(fileName.begin(), fileName.end()));
        }

        Json readSidecar(const fs::path &path) {
            std::ifstream file(path, std::ios::binary);
            if (!file)
                return Json::object();
            std::ostringstream content;
            content << file.rdbuf();
            Json doc = Json::parse(content.str(), nullptr, false);
            if (!doc.is_object()) {
                LOG_WARN("{} is not valid json and is ignored", path.string());
                return Json::object();
            }
            return doc;
        }

        bool writeSidecar(const fs::path &path, const Json &doc) {
            fs::path temp = path;
            temp += ".tmp";
            {
                std::ofstream file(temp, std::ios::binary | std::ios::trunc);
                if (!file) {
                    LOG_ERROR("could not open {} for writing", temp.string());
                    return false;
                }
                file << doc.dump(2, ' ', false, Json::error_handler_t::replace) << '\n';
                if (!file) {
                    LOG_ERROR("could not write {}", temp.string());
                    return false;
                }
            }
            std::error_code ec;
            fs::rename(temp, path, ec);
            if (ec) {
                LOG_ERROR("could not replace {}: {}", path.string(), ec.message());
                return false;
            }
            return true;
        }

        Json slotEntry(const Json &doc, int slot) {
            const auto slots = doc.find("slots");
            if (slots == doc.end() || !slots->is_object())
                return Json::object();
            const auto entry = slots->find(std::to_string(slot));
            if (entry == slots->end() || !entry->is_object())
                return Json::object();
            return *entry;
        }

        std::string textField(const Json &object, const char *key) {
            const auto field = object.find(key);
            if (field == object.end() || !field->is_string())
                return {};
            return field->get<std::string>();
        }

        bool isRequired(const Json &mod) {
            const auto field = mod.find("required");
            return field != mod.end() && field->is_boolean() && field->get<bool>();
        }

        bool isLoaded(const std::vector<LoadedMod> &mods, std::string_view id) {
            return std::any_of(mods.begin(), mods.end(), [id](const LoadedMod &mod) { return mod.id == id; });
        }

        bool needsMod(const ModValues &values) {
            return std::any_of(values.begin(), values.end(),
                               [](const auto &entry) { return !entry.first.starts_with(kEngineKeyPrefix); });
        }

        Json manifestJson() {
            const std::vector<LoadedMod> loaded = loadedMods();
            Json mods = Json::array();
            for (const LoadedMod &mod: loaded) {
                const auto values = slotData().find(mod.id);
                mods.push_back({
                    {"id", mod.id},
                    {"name", mod.name},
                    {"version", mod.version},
                    {"required", mod.declaresProfile || (values != slotData().end() && needsMod(values->second))},
                });
            }
            for (const auto &[modId, values]: slotData()) {
                if (!isLoaded(loaded, modId) && needsMod(values))
                    mods.push_back({{"id", modId}, {"name", modId}, {"version", ""}, {"required", true}});
            }
            return mods;
        }

        Json dataJson() {
            Json data = Json::object();
            for (const auto &[modId, values]: slotData())
                data[modId] = values;
            return data;
        }

        SlotData dataFromJson(const Json &entry) {
            SlotData data;
            const auto stored = entry.find("data");
            if (stored == entry.end() || !stored->is_object())
                return data;
            for (const auto &[modId, values]: stored->items()) {
                if (!values.is_object())
                    continue;
                for (const auto &[key, value]: values.items()) {
                    if (value.is_string())
                        data[modId][key] = value.get<std::string>();
                }
            }
            return data;
        }

        void fireSlotEvent(std::string_view name, int slot) {
            if (!gameReady())
                return;
            const events::Payload payload = {
                {"slot", static_cast<double>(slot)},
                {"file", activeCardId()},
            };
            events::fire(name, &payload);
        }
    }

    void refreshMods() {
        std::vector<registry::Record> active = registry::snapshot();
        std::erase_if(active, [](const registry::Record &record) { return !record.loaded || !record.info.enabled; });

        const std::string declared = declaredProfile(active);
        if (!sProfileResolved) {
            sProfileResolved = true;
            saveFolder::setProfile(declared);
            if (!declared.empty())
                LOG_INFO("save profile \"{}\" is active, saves live in {}", declared, saveFolder::path().string());
        } else if (declared != sDeclaredProfile && declared != saveFolder::profile()) {
            LOG_WARN("the loaded mods now ask for save profile \"{}\", \"{}\" stays active until the game restarts",
                     declared, saveFolder::profile());
        }
        sDeclaredProfile = declared;

        const std::string profile = saveFolder::profile();
        std::vector<LoadedMod> mods;
        for (const registry::Record &record: active) {
            mods.push_back({
                .id = record.info.id,
                .name = record.info.name,
                .version = record.info.version,
                .declaresProfile = !profile.empty() && record.info.saveProfile == profile,
            });
        }

        std::lock_guard<std::mutex> lock(sMutex);
        sLoadedMods = std::move(mods);
    }

    std::vector<std::string> missingMods(std::string_view cardId, int slot) {
        std::vector<std::string> missing;
        if (saveFolder::profile().empty())
            return missing;

        const Json entry = slotEntry(readSidecar(sidecarPath(cardId)), slot);
        const auto mods = entry.find("mods");
        if (mods == entry.end() || !mods->is_array())
            return missing;

        const std::vector<LoadedMod> loaded = loadedMods();
        for (const Json &mod: *mods) {
            if (!mod.is_object() || !isRequired(mod))
                continue;
            const std::string id = textField(mod, "id");
            if (id.empty() || isLoaded(loaded, id))
                continue;
            const std::string name = textField(mod, "name");
            const std::string version = textField(mod, "version");
            std::string label = name.empty() ? id : name;
            if (!version.empty())
                label += " " + version;
            missing.push_back(std::move(label));
        }
        return missing;
    }

    bool refusesLoad(int slot) {
        const std::string cardId = activeCardId();
        const std::vector<std::string> missing = missingMods(cardId, slot);
        if (missing.empty())
            return false;

        std::string names;
        for (const std::string &name: missing)
            names += (names.empty() ? "" : ", ") + name;
        LOG_WARN("save load refused: slot {} of {} needs mods that are not loaded: {}", slot, cardId, names);
        return true;
    }

    void reset() {
        slotData().clear();
        if (gameReady())
            events::fire("save_reset", nullptr);
    }

    void slotLoaded(int slot) {
        slotData() = dataFromJson(slotEntry(readSidecar(sidecarPath(activeCardId())), slot));
        fireSlotEvent("save_loaded", slot);
    }

    void slotWritten(int slot) {
        fireSlotEvent("save_writing", slot);

        const fs::path path = sidecarPath(activeCardId());
        std::error_code ec;
        if (saveFolder::profile().empty() && slotData().empty() && !fs::exists(path, ec))
            return;

        Json doc = readSidecar(path);
        doc["version"] = kSidecarVersion;
        if (!doc.contains("slots") || !doc["slots"].is_object())
            doc["slots"] = Json::object();
        doc["slots"][std::to_string(slot)] = {{"mods", manifestJson()}, {"data", dataJson()}};
        if (writeSidecar(path, doc))
            fireSlotEvent("save_written", slot);
    }

    void slotErased(int slot) {
        const fs::path path = sidecarPath(activeCardId());
        Json doc = readSidecar(path);
        const auto slots = doc.find("slots");
        if (slots != doc.end() && slots->is_object() && slots->erase(std::to_string(slot)) > 0)
            writeSidecar(path, doc);
    }

    void slotCopied(int from, int to) {
        const fs::path path = sidecarPath(activeCardId());
        Json doc = readSidecar(path);
        const auto slots = doc.find("slots");
        if (slots == doc.end() || !slots->is_object())
            return;
        const auto source = slots->find(std::to_string(from));
        if (source == slots->end()) {
            if (slots->erase(std::to_string(to)) == 0)
                return;
        } else {
            (*slots)[std::to_string(to)] = Json(*source);
        }
        writeSidecar(path, doc);
    }

    std::optional<std::string> modData(std::string_view modId, std::string_view key) {
        const SlotData &data = slotData();
        const auto values = data.find(modId);
        if (values == data.end())
            return std::nullopt;
        const auto value = values->second.find(key);
        if (value == values->second.end())
            return std::nullopt;
        return value->second;
    }

    void setModData(std::string_view modId, std::string_view key, std::optional<std::string> value) {
        SlotData &data = slotData();
        if (value) {
            data[std::string(modId)].insert_or_assign(std::string(key), std::move(*value));
            return;
        }
        const auto values = data.find(modId);
        if (values == data.end())
            return;
        if (const auto stored = values->second.find(key); stored != values->second.end())
            values->second.erase(stored);
        if (values->second.empty())
            data.erase(values);
    }

    void cardDeleted(std::string_view cardId) {
        std::error_code ec;
        fs::remove(sidecarPath(cardId), ec);
    }
}
