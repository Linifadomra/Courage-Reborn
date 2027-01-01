#include "cr/input/key_cap.hpp"

#include "cr/core/input/setup.hpp"

#include "rainfall/input/backend/input_backend.h"
#include "rainfall/input/hooks.h"

#include "JSystem/J2DGraph/J2DGrafContext.h"
#include "JSystem/J2DGraph/J2DOrthoGraph.h"
#include "JSystem/J2DGraph/J2DPane.h"
#include "JSystem/JUtility/JUTFont.h"
#include "JSystem/JUtility/TColor.h"
#include "d/d_com_inf_game.h"
#include "m_Do/m_Do_ext.h"

#ifndef __SWITCH__
#include <SDL3/SDL_keyboard.h>
#endif

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace {
constexpr float capHeight = 20.0f;
constexpr float minWidthRatio = 1.5f;
constexpr float textHeight = 12.0f;
constexpr float sidePadding = 5.6f;
constexpr float cornerRadius = 4.4f;
constexpr float borderWidth = 0.6f;
constexpr float lipHeight = 2.0f;
constexpr float highlightHeight = 0.8f;
constexpr float shadowDrop = 1.4f;
constexpr float shadowSpread = 0.6f;
constexpr float shadowOpacity = 0.55f;
constexpr float boldOffset = 0.35f;
constexpr float stripHeight = 0.25f;
constexpr float dimmestPulse = 0.7f;
constexpr float fullTurn = 6.2831853f;

struct Shade {
    float red;
    float green;
    float blue;
};

constexpr Shade shadowShade{0.0f, 0.0f, 0.0f};
constexpr Shade borderShade{60.0f, 54.0f, 36.0f};
constexpr Shade lipTopShade{176.0f, 168.0f, 142.0f};
constexpr Shade lipBottomShade{140.0f, 132.0f, 108.0f};
constexpr Shade faceTopShade{246.0f, 241.0f, 226.0f};
constexpr Shade faceBottomShade{207.0f, 199.0f, 173.0f};
constexpr Shade highlightShade{255.0f, 252.0f, 240.0f};
constexpr Shade letterShade{38.0f, 35.0f, 26.0f};

JUTFont* cachedFont = nullptr;

JUTFont* messageFont() {
    if (cachedFont == nullptr) {
        cachedFont = mDoExt_getMesgFont();
    }
    return cachedFont;
}

int confirmKey() {
    return cr::input::KeyboardKeyFor(GC_A, PAD_BUTTON_A);
}

std::string keyName(int scancode) {
#ifndef __SWITCH__
    std::string name = SDL_GetScancodeName(static_cast<SDL_Scancode>(scancode));
    std::erase_if(name, [](unsigned char letter) { return letter < 0x20 || letter > 0x7E; });
    return name;
#else
    (void)scancode;
    return {};
#endif
}

float textWidth(JUTFont* capFont, const std::string& text, float fontScale) {
    float width = 0.0f;
    for (const char letter : text) {
        width += static_cast<float>(capFont->getWidth(static_cast<u8>(letter))) * fontScale;
    }
    return width;
}

u8 toAlpha(float opacity) {
    return static_cast<u8>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
}

JUtility::TColor toColor(const Shade& shade, float opacity) {
    return JUtility::TColor(static_cast<u8>(shade.red), static_cast<u8>(shade.green), static_cast<u8>(shade.blue),
                            toAlpha(opacity));
}

Shade mix(const Shade& from, const Shade& to, float amount) {
    return Shade{from.red + (to.red - from.red) * amount, from.green + (to.green - from.green) * amount,
                 from.blue + (to.blue - from.blue) * amount};
}

void fillRounded(J2DOrthoGraph& port, float left, float top, float width, float height, float radius,
                 const Shade& topShade, const Shade& bottomShade, float opacity) {
    const int stripCount = std::max(1, static_cast<int>(std::ceil(height / stripHeight)));
    for (int strip = 0; strip < stripCount; strip++) {
        const float stripTop = std::min(height, static_cast<float>(strip) * stripHeight);
        const float stripBottom = std::min(height, static_cast<float>(strip + 1) * stripHeight);
        const float middle = (stripTop + stripBottom) * 0.5f;
        const float edgeDistance = std::min(middle, height - middle);
        float inset = 0.0f;
        if (edgeDistance < radius) {
            const float rise = radius - edgeDistance;
            inset = radius - std::sqrt(radius * radius - rise * rise);
        }
        port.setColor(toColor(mix(topShade, bottomShade, middle / height), opacity));
        port.fillBox(JGeometry::TBox2<f32>(left + inset, top + stripTop, left + width - inset, top + stripBottom));
    }
}
}

namespace cr::input::keyCap {
bool wanted() {
    return rainfall::input::useMouse() && messageFont() != nullptr && !keyName(confirmKey()).empty();
}

void draw(J2DPane* marker, float pulsePhase) {
    JUTFont* capFont = messageFont();
    const std::string name = keyName(confirmKey());
    if (capFont == nullptr || name.empty()) {
        return;
    }

    const float localX = (marker->mBounds.i.x + marker->mBounds.f.x) * 0.5f;
    const float localY = (marker->mBounds.i.y + marker->mBounds.f.y) * 0.5f;
    const MtxP globalMtx = marker->getGlbMtx();
    const float centerX = globalMtx[0][0] * localX + globalMtx[0][1] * localY + globalMtx[0][3];
    const float centerY = globalMtx[1][0] * localX + globalMtx[1][1] * localY + globalMtx[1][3];

    const float fontScale = textHeight / static_cast<float>(capFont->getHeight());
    const float cellWidth = fontScale * static_cast<float>(capFont->getCellWidth());
    const float nameWidth = textWidth(capFont, name, fontScale);
    const float width = std::max(capHeight * minWidthRatio, nameWidth + sidePadding * 2.0f);
    const float left = centerX - width * 0.5f;
    const float top = centerY - capHeight * 0.5f;
    const float innerLeft = left + borderWidth;
    const float innerTop = top + borderWidth;
    const float innerWidth = width - borderWidth * 2.0f;
    const float innerHeight = capHeight - borderWidth * 2.0f;
    const float innerRadius = cornerRadius - borderWidth;
    const float faceHeight = innerHeight - lipHeight;

    const float pulse = dimmestPulse + (1.0f - dimmestPulse) * (0.5f + 0.5f * std::cos(pulsePhase * fullTurn));
    const float opacity = pulse * static_cast<float>(marker->getAlpha()) / 255.0f;

    J2DGrafContext* port = dComIfGp_getCurrentGrafPort();
    port->setScissor();
    port->setup2D();

    J2DOrthoGraph capPort;
    fillRounded(capPort, left - shadowSpread, top + shadowDrop, width + shadowSpread * 2.0f, capHeight,
                cornerRadius + shadowSpread, shadowShade, shadowShade, opacity * shadowOpacity);
    fillRounded(capPort, left, top, width, capHeight, cornerRadius, borderShade, borderShade, opacity);
    fillRounded(capPort, innerLeft, innerTop, innerWidth, innerHeight, innerRadius, lipTopShade, lipBottomShade,
                opacity);
    fillRounded(capPort, innerLeft, innerTop, innerWidth, faceHeight, innerRadius, faceTopShade, faceBottomShade,
                opacity);
    fillRounded(capPort, innerLeft + innerRadius, innerTop, innerWidth - innerRadius * 2.0f, highlightHeight, 0.0f,
                highlightShade, faceTopShade, opacity);

    capFont->setGX();
    capFont->setCharColor(toColor(letterShade, opacity));
    const float faceCenterY = innerTop + faceHeight * 0.5f;
    const float baseline =
        faceCenterY + static_cast<float>(capFont->getAscent() - capFont->getDescent()) * 0.5f * fontScale;
    for (const float shift : {-boldOffset, boldOffset}) {
        float penX = centerX - nameWidth * 0.5f + shift;
        for (const char letter : name) {
            penX += capFont->drawChar_scale(penX, baseline, cellWidth, textHeight, static_cast<u8>(letter), true);
        }
    }
}
}
