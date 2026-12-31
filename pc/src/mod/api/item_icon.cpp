#include "cr/mod/api/item_icon.hpp"

#include "cr/ui/game_textures.hpp"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <span>
#include <vector>

namespace cr::mod::api {
    namespace {
        using Color = std::array<u8, 4>;

        struct Spread {
            int channel = 0;
            int range = 0;
        };

        constexpr int kBlockWidth = 8;
        constexpr int kBlockHeight = 4;
        constexpr int kOpaqueAlpha = 7;

        ui::gameTextures::Image readPng(const std::filesystem::path &png) {
            std::ifstream file(png, std::ios::binary);
            const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

            int width = 0;
            int height = 0;
            int channels = 0;
            stbi_uc *pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()),
                                                    static_cast<int>(bytes.size()), &width, &height, &channels, 4);
            if (!pixels)
                return {};

            const std::size_t size = static_cast<std::size_t>(width) * height * 4;
            ui::gameTextures::Image image{width, height, {pixels, pixels + size}};
            stbi_image_free(pixels);
            return image;
        }

        std::vector<Color> colorsOf(const ui::gameTextures::Image &image) {
            std::vector<Color> colors(image.rgba.size() / 4);
            for (std::size_t i = 0; i < colors.size(); i++) {
                const u8 *pixel = &image.rgba[i * 4];
                if (pixel[3] != 0)
                    colors[i] = {pixel[0], pixel[1], pixel[2], pixel[3]};
            }
            return colors;
        }

        Spread widestSpread(std::span<const Color> colors) {
            Spread widest;
            for (int channel = 0; channel < 4; channel++) {
                const auto [low, high] = std::minmax_element(
                    colors.begin(), colors.end(),
                    [channel](const Color &a, const Color &b) { return a[channel] < b[channel]; });
                const int range = (*high)[channel] - (*low)[channel];
                if (range > widest.range)
                    widest = {channel, range};
            }
            return widest;
        }

        Color averageOf(std::span<const Color> colors) {
            std::array<std::size_t, 4> sums = {};
            for (const Color &color: colors) {
                for (int channel = 0; channel < 4; channel++)
                    sums[channel] += color[channel];
            }
            Color average = {};
            for (int channel = 0; channel < 4; channel++)
                average[channel] = static_cast<u8>(sums[channel] / colors.size());
            return average;
        }

        std::vector<Color> buildPalette(std::vector<Color> colors) {
            std::vector<std::span<Color> > groups = {colors};
            while (groups.size() < kItemIconColors) {
                std::size_t target = 0;
                Spread widest;
                for (std::size_t i = 0; i < groups.size(); i++) {
                    const Spread spread = widestSpread(groups[i]);
                    if (spread.range > widest.range) {
                        widest = spread;
                        target = i;
                    }
                }
                if (widest.range == 0)
                    break;

                const std::span<Color> group = groups[target];
                std::sort(group.begin(), group.end(), [&](const Color &a, const Color &b) {
                    return a[widest.channel] < b[widest.channel];
                });
                groups[target] = group.first(group.size() / 2);
                groups.push_back(group.subspan(group.size() / 2));
            }

            std::vector<Color> palette;
            for (const std::span<Color> group: groups)
                palette.push_back(averageOf(group));
            return palette;
        }

        int distance(const Color &a, const Color &b) {
            int sum = 0;
            for (int channel = 0; channel < 4; channel++) {
                const int difference = a[channel] - b[channel];
                sum += difference * difference;
            }
            return sum;
        }

        u8 nearestIndex(const std::vector<Color> &palette, const Color &color) {
            const auto nearest = std::min_element(palette.begin(), palette.end(), [&](const Color &a, const Color &b) {
                return distance(a, color) < distance(b, color);
            });
            return static_cast<u8>(nearest - palette.begin());
        }

        u16 toLevel(u8 value, int max) {
            return static_cast<u16>((value * max + 127) / 255);
        }

        u16 toRgb5a3(const Color &color) {
            const u16 alpha = toLevel(color[3], kOpaqueAlpha);
            if (alpha == kOpaqueAlpha)
                return static_cast<u16>(0x8000 | toLevel(color[0], 31) << 10 | toLevel(color[1], 31) << 5 |
                                        toLevel(color[2], 31));
            return static_cast<u16>(alpha << 12 | toLevel(color[0], 15) << 8 | toLevel(color[1], 15) << 4 |
                                    toLevel(color[2], 15));
        }

        int blockOffset(int x, int y) {
            const int block = y / kBlockHeight * (kItemIconSize / kBlockWidth) + x / kBlockWidth;
            return block * kBlockWidth * kBlockHeight + y % kBlockHeight * kBlockWidth + x % kBlockWidth;
        }

        ResTIMG iconHeader() {
            ResTIMG header = {};
            header.format = GX_TF_C8;
            header.alphaEnabled = 1;
            header.width = kItemIconSize;
            header.height = kItemIconSize;
            header.wrapS = GX_CLAMP;
            header.wrapT = GX_CLAMP;
            header.indexTexture = 1;
            header.colorFormat = GX_TL_RGB5A3;
            header.numColors = kItemIconColors;
            header.paletteOffset = offsetof(ItemIcon, palette);
            header.minFilter = GX_LINEAR;
            header.magFilter = GX_LINEAR;
            header.mipmapCount = 1;
            header.imageOffset = offsetof(ItemIcon, pixels);
            return header;
        }
    }

    std::optional<ItemIcon> loadItemIcon(const std::filesystem::path &png) {
        const ui::gameTextures::Image source = readPng(png);
        if (source.width != source.height || source.width < kItemIconSize)
            return std::nullopt;

        const std::vector<Color> colors = colorsOf(ui::gameTextures::shrink(source, kItemIconSize));
        const std::vector<Color> palette = buildPalette(colors);

        ItemIcon icon = {iconHeader(), {}, {}};
        for (int y = 0; y < kItemIconSize; y++) {
            for (int x = 0; x < kItemIconSize; x++)
                icon.pixels[blockOffset(x, y)] = nearestIndex(palette, colors[y * kItemIconSize + x]);
        }
        for (std::size_t i = 0; i < palette.size(); i++) {
            const u16 color = toRgb5a3(palette[i]);
            icon.palette[i * 2] = static_cast<u8>(color >> 8);
            icon.palette[i * 2 + 1] = static_cast<u8>(color & 0xFF);
        }
        return icon;
    }
}
