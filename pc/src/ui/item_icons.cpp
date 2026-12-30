#include "cr/ui/item_icons.hpp"

#include "cr/utility/log.hpp"
CR_FILENAME_LOGGER();

#include "JSystem/JKernel/JKRArchive.h"
#include "JSystem/JKernel/JKRExpHeap.h"
#include "cr/ui/game_textures.hpp"
#include "d/d_item_data.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <optional>

namespace cr::ui::itemIcons {
    namespace {
        constexpr const char *kArchivePath = "/res/Layout/itemicon.arc";

        struct IconItem {
            std::string_view name;
            u8 item;
        };

        constexpr IconItem kIcons[] = {
            {"woodenSword", dItemNo_WOOD_STICK_e},
            {"ordonSword", dItemNo_SWORD_e},
            {"masterSword", dItemNo_MASTER_SWORD_e},
            {"lightSword", dItemNo_LIGHT_SWORD_e},
            {"woodenShield", dItemNo_WOOD_SHIELD_e},
            {"ordonShield", dItemNo_SHIELD_e},
            {"hylianShield", dItemNo_HYLIA_SHIELD_e},
            {"heroClothes", dItemNo_WEAR_KOKIRI_e},
            {"zoraArmor", dItemNo_WEAR_ZORA_e},
            {"magicArmor", dItemNo_ARMOR_e},
            {"mirrorShard", dItemNo_MIRROR_PIECE_2_e},
            {"poeSoul", dItemNo_POU_SPIRIT_e},
            {"heartPiece", dItemNo_KAKERA_HEART_e},
        };

        std::optional<u8> findItem(std::string_view name) {
            for (const IconItem &icon: kIcons) {
                if (icon.name == name)
                    return icon.item;
            }

            unsigned int number = 0;
            const char *end = name.data() + name.size();
            const auto parsed = std::from_chars(name.data(), end, number);
            if (parsed.ec != std::errc() || parsed.ptr != end || number >= std::size(dItem_data::item_resource))
                return std::nullopt;
            return static_cast<u8>(number);
        }

        gameTextures::Image padToSquare(const gameTextures::Image &image) {
            const int side = std::max(image.width, image.height);
            if (image.rgba.empty() || (image.width == side && image.height == side))
                return image;

            gameTextures::Image square{side, side, {}};
            square.rgba.resize(static_cast<size_t>(side) * side * 4);
            const int left = (side - image.width) / 2;
            const int top = (side - image.height) / 2;
            const size_t rowBytes = static_cast<size_t>(image.width) * 4;
            for (int row = 0; row < image.height; row++) {
                const auto source = image.rgba.begin() + static_cast<size_t>(row) * rowBytes;
                const size_t target = (static_cast<size_t>(top + row) * side + left) * 4;
                std::copy(source, source + rowBytes, square.rgba.begin() + target);
            }
            return square;
        }

        std::vector<std::uint8_t> encodeIcon(JKRArchive &archive, std::string_view name) {
            const std::optional<u8> item = findItem(name);
            if (!item) {
                LOG_WARN("Unknown item icon {}", name);
                return {};
            }

            const s16 index = dItem_data::getTexture(*item);
            if (index < 0)
                return {};

            const auto *timg = static_cast<const ResTIMG *>(archive.getIdxResource(index));
            if (!timg)
                return {};

            return gameTextures::encodePng(padToSquare(gameTextures::decode(timg)));
        }
    }

    std::vector<gameImages::BuiltImage> build(JKRHeap *heap, const std::vector<std::string> &names) {
        std::vector<gameImages::BuiltImage> built;
        JKRArchive *archive =
            JKRArchive::mount(kArchivePath, JKRArchive::MOUNT_MEM, heap, JKRArchive::MOUNT_DIRECTION_TAIL);
        if (!archive) {
            LOG_WARN("Could not mount {}", kArchivePath);
            return built;
        }

        for (const std::string &name: names)
            built.push_back({name, encodeIcon(*archive, name)});

        archive->unmount();
        return built;
    }
}
