#include "cr/ui/archive_textures.hpp"

#include "cr/utility/log.hpp"
CR_FILENAME_LOGGER();

#include "JSystem/JKernel/JKRArchive.h"
#include "JSystem/JKernel/JKRExpHeap.h"
#include "dolphin/dvd.h"
#include "cr/ui/game_textures.hpp"

#include <optional>
#include <utility>

namespace cr::ui::archiveTextures {
    namespace {
        constexpr std::string_view kArchiveSuffix = ".arc";
        constexpr std::string_view kTextureSuffix = ".bti";

        struct Request {
            std::string archivePath;
            std::string texturePath;
        };

        std::optional<Request> parseRequest(std::string_view name) {
            if (!name.ends_with(kTextureSuffix) || name.starts_with('/') ||
                name.find("..") != std::string_view::npos || name.find_first_of("\\:") != std::string_view::npos)
                return std::nullopt;

            for (size_t slash = name.find('/'); slash != std::string_view::npos; slash = name.find('/', slash + 1)) {
                std::string archivePath = "/res/" + std::string(name.substr(0, slash)) + std::string(kArchiveSuffix);
                if (DVDConvertPathToEntrynum(archivePath.c_str()) >= 0)
                    return Request{std::move(archivePath), std::string(name.substr(slash))};
            }
            return std::nullopt;
        }

        std::vector<std::uint8_t> encodeTexture(JKRHeap *heap, const std::string &name) {
            const std::optional<Request> request = parseRequest(name);
            if (!request) {
                LOG_WARN("Bad archive texture name {}", name);
                return {};
            }

            JKRArchive *archive = JKRArchive::mount(request->archivePath.c_str(), JKRArchive::MOUNT_MEM, heap,
                                                    JKRArchive::MOUNT_DIRECTION_TAIL);
            if (!archive) {
                LOG_WARN("Could not mount {}", request->archivePath);
                return {};
            }

            std::vector<std::uint8_t> png;
            if (const auto *timg = static_cast<const ResTIMG *>(archive->getResource(request->texturePath.c_str())))
                png = gameTextures::encodePng(gameTextures::decode(timg));
            else
                LOG_WARN("Could not find {} in {}", request->texturePath, request->archivePath);

            archive->unmount();
            return png;
        }
    }

    std::vector<gameImages::BuiltImage> build(JKRHeap *heap, const std::vector<std::string> &names) {
        std::vector<gameImages::BuiltImage> built;
        for (const std::string &name: names)
            built.push_back({name, encodeTexture(heap, name)});
        return built;
    }
}
