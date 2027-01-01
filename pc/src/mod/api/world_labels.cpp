#include "cr/mod/api/world_labels.hpp"

#include "cr/core/render/render.hpp"
#include "cr/core/render/viewport.hpp"
#include "cr/interp/interp.hpp"
#include "cr/mod/api/world_props.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/hooks.hpp"
#include "cr/mod/runtime.hpp"

#if CR_UI_CREACT
#include "cr/ui/overlay.hpp"
#endif

#include "JSystem/J2DGraph/J2DOrthoGraph.h"
#include "JSystem/JGeometry.h"
#include "JSystem/JUtility/JUTFont.h"
#include "JSystem/JUtility/TColor.h"
#include "SSystem/SComponent/c_xyz.h"
#include "d/d_com_inf_game.h"
#include "d/d_drawlist.h"
#include "f_op/f_op_actor_mng.h"
#include "f_op/f_op_view.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_ext.h"
#include "rainfall/render/rf/renderer.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr std::size_t kMaxLabels = 256;
        constexpr std::size_t kMaxTextLength = 96;
        constexpr float kReferenceHeight = 1080.0f;
        constexpr float kDefaultSize = 24.0f;
        constexpr float kMinSize = 8.0f;
        constexpr float kMaxSize = 128.0f;
        constexpr float kDefaultFadeStart = 600.0f;
        constexpr float kDefaultFadeEnd = 1800.0f;
        constexpr float kCullNdc = 1.5f;
        constexpr float kOutlineRatio = 0.07f;
        constexpr float kOutlineAlpha = 0.8f;
        constexpr char kUnknownCharacter = '?';
        constexpr float kSubTextRatio = 0.7f;
        constexpr float kSubTextGapRatio = 0.1f;
        constexpr float kBarGapRatio = 0.25f;
        constexpr float kBarHeightRatio = 0.3f;
        constexpr float kBarBorder = 1.5f;
        constexpr float kDefaultBarWidth = 96.0f;
        constexpr float kMinBarWidth = 8.0f;
        constexpr float kMaxBarWidth = 1024.0f;
        constexpr float kBarBorderAlpha = 0.9f;
        constexpr float kBarBackAlpha = 0.75f;
        constexpr u8 kBarBackShade = 0x28;
        constexpr float kFollowSnapDistance = 300.0f;
        constexpr s8 kProcessRunning = 2;

        struct Color {
            u8 red = 0xFF;
            u8 green = 0xFF;
            u8 blue = 0xFF;
            u8 alpha = 0xFF;
        };

        struct Bar {
            bool shown = false;
            float value = 1.0f;
            float width = kDefaultBarWidth;
            Color color = {0xD9, 0x4C, 0x4C, 0xFF};
        };

        struct Label {
            std::string modId;
            std::string id;
            std::string text;
            std::string subText;
            fpc_ProcID sceneId = fpcM_ERROR_PROCESS_ID_e;
            fpc_ProcID attachId = fpcM_ERROR_PROCESS_ID_e;
            cXyz pos;
            cXyz previousPos;
            float offsetY = 0.0f;
            float size = kDefaultSize;
            float fadeStart = kDefaultFadeStart;
            float fadeEnd = kDefaultFadeEnd;
            Color color;
            Bar bar;
        };

        struct Placement {
            const Label *label;
            float centerX;
            float centerY;
            float height;
            float opacity;
        };

        struct ScreenArea {
            float minX;
            float width;
            float height;
            float unitsPerPixel;
            bool mirrored;
        };

        class LabelDrawList : public dDlst_base_c {
        public:
            void draw() override;
        };

        std::vector<Label> sLabels;
        std::vector<Placement> sPlacements;
        LabelDrawList sDrawList;
        JUTFont *sFont = nullptr;

        fpc_ProcID playSceneId() {
            base_process_class *scene = fpcM_SearchByName(static_cast<s16>(fpcNm_PLAY_SCENE_e));
            return scene ? scene->id : fpcM_ERROR_PROCESS_ID_e;
        }

        JUTFont *labelFont() {
            if (!sFont)
                sFont = mDoExt_getMesgFont();
            return sFont;
        }

        bool menuOpen() {
#if CR_UI_CREACT
            return ui::overlay().visible();
#else
            return false;
#endif
        }

        bool labelsHidden() {
            return dComIfGp_event_runCheck() || dComIfGp_isEnableNextStage() || menuOpen();
        }

        const fopAc_ac_c *followedActor(fpc_ProcID actorId) {
            const fopAc_ac_c *actor = fopAcM_SearchByID(actorId);
            if (!actor || actor->state.init_state != kProcessRunning)
                return nullptr;
            if (fopAcM_GetGroup(actor) == fopAc_ENEMY_e && actor->health <= 0)
                return nullptr;
            return actor;
        }

        void followActors() {
            const bool ticked = !cr::interp::isReplayDraw();
            std::erase_if(sLabels, [&](Label &label) {
                if (label.attachId == fpcM_ERROR_PROCESS_ID_e)
                    return false;
                const fopAc_ac_c *actor = followedActor(label.attachId);
                if (!actor)
                    return true;
                if (ticked) {
                    label.previousPos = label.pos;
                    label.pos = actor->current.pos;
                }
                return false;
            });
        }

        cXyz drawnPosition(const Label &label) {
            if (label.attachId == fpcM_ERROR_PROCESS_ID_e)
                return label.pos;
            const float dx = label.pos.x - label.previousPos.x;
            const float dy = label.pos.y - label.previousPos.y;
            const float dz = label.pos.z - label.previousPos.z;
            if (dx * dx + dy * dy + dz * dz > kFollowSnapDistance * kFollowSnapDistance)
                return label.pos;
            const float alpha = cr::interp::drawAlpha();
            return cXyz(label.previousPos.x + dx * alpha, label.previousPos.y + dy * alpha,
                        label.previousPos.z + dz * alpha);
        }

        float fadeFactor(const Label &label, const cXyz &pos, const cXyz &viewer) {
            const float dx = pos.x - viewer.x;
            const float dy = pos.y - viewer.y;
            const float dz = pos.z - viewer.z;
            const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance <= label.fadeStart)
                return 1.0f;
            if (distance >= label.fadeEnd)
                return 0.0f;
            return (label.fadeEnd - distance) / (label.fadeEnd - label.fadeStart);
        }

        float textWidth(JUTFont *font, const std::string &text, float fontScale) {
            float width = 0.0f;
            for (const char character: text)
                width += static_cast<float>(font->getWidth(static_cast<u8>(character))) * fontScale;
            return width;
        }

        void drawText(JUTFont *font, const std::string &text, float left, float baseline, float cellWidth,
                      float height, const JUtility::TColor &color) {
            font->setCharColor(color);
            float x = left;
            for (const char character: text)
                x += font->drawChar_scale(x, baseline, cellWidth, height, static_cast<u8>(character), true);
        }

        void placeLabel(const Label &label, const Mtx44 projView, const ScreenArea &area, const cXyz &viewer) {
            const cXyz pos = drawnPosition(label);
            const float fade = fadeFactor(label, pos, viewer);
            if (fade <= 0.0f)
                return;

            const float worldY = pos.y + label.offsetY;
            const auto row = [&](int index) {
                return projView[index][0] * pos.x + projView[index][1] * worldY + projView[index][2] * pos.z +
                       projView[index][3];
            };
            const float clipW = row(3);
            if (clipW <= 0.0f)
                return;
            float ndcX = row(0) / clipW;
            const float ndcY = row(1) / clipW;
            if (std::fabs(ndcX) > kCullNdc || std::fabs(ndcY) > kCullNdc)
                return;
            if (area.mirrored)
                ndcX = -ndcX;

            Placement placement;
            placement.label = &label;
            placement.centerX = area.minX + (ndcX * 0.5f + 0.5f) * area.width;
            placement.centerY = (0.5f - ndcY * 0.5f) * area.height;
            placement.height = label.size * area.unitsPerPixel;
            placement.opacity = fade * static_cast<float>(label.color.alpha) / 255.0f;
            sPlacements.push_back(placement);
        }

        float subTextHeight(const Placement &placement) {
            return placement.label->subText.empty() ? 0.0f : placement.height * kSubTextRatio;
        }

        float subTextTop(const Placement &placement) {
            return placement.centerY + placement.height * (0.5f + kSubTextGapRatio);
        }

        float barTop(const Placement &placement) {
            const float textBottom = placement.label->subText.empty()
                                         ? placement.centerY + placement.height * 0.5f
                                         : subTextTop(placement) + subTextHeight(placement);
            return textBottom + placement.height * kBarGapRatio;
        }

        void fillBox(J2DOrthoGraph *port, float left, float top, float width, float height,
                     const JUtility::TColor &color) {
            port->setColor(color);
            port->fillBox(JGeometry::TBox2<f32>(left, top, left + width, top + height));
        }

        void drawBar(J2DOrthoGraph *port, const Placement &placement, const ScreenArea &area) {
            const Bar &bar = placement.label->bar;
            const float width = bar.width * area.unitsPerPixel;
            const float height = placement.height * kBarHeightRatio;
            const float border = kBarBorder * area.unitsPerPixel;
            const float left = placement.centerX - width * 0.5f;
            const float top = barTop(placement);
            const float innerWidth = width - border * 2.0f;
            const float innerHeight = height - border * 2.0f;
            const u8 shownAlpha = static_cast<u8>(placement.opacity * 255.0f);

            fillBox(port, left, top, width, height,
                    JUtility::TColor(0, 0, 0, static_cast<u8>(placement.opacity * kBarBorderAlpha * 255.0f)));
            if (innerWidth <= 0.0f || innerHeight <= 0.0f)
                return;
            fillBox(port, left + border, top + border, innerWidth, innerHeight,
                    JUtility::TColor(kBarBackShade, kBarBackShade, kBarBackShade,
                                     static_cast<u8>(placement.opacity * kBarBackAlpha * 255.0f)));
            if (bar.value > 0.0f)
                fillBox(port, left + border, top + border, innerWidth * bar.value, innerHeight,
                        JUtility::TColor(bar.color.red, bar.color.green, bar.color.blue, shownAlpha));
        }

        void drawOutlinedText(JUTFont *font, const std::string &text, float centerX, float centerY, float height,
                              const Color &color, float opacity) {
            const float fontScale = height / static_cast<float>(font->getHeight());
            const float cellWidth = fontScale * static_cast<float>(font->getCellWidth());
            const float left = centerX - textWidth(font, text, fontScale) * 0.5f;
            const float baseline =
                centerY + static_cast<float>(font->getAscent() - font->getDescent()) * 0.5f * fontScale;

            const JUtility::TColor outline(0, 0, 0, static_cast<u8>(opacity * kOutlineAlpha * 255.0f));
            const JUtility::TColor fill(color.red, color.green, color.blue, static_cast<u8>(opacity * 255.0f));
            const float outlineOffset = height * kOutlineRatio;
            constexpr float kOutlineSteps[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}};
            for (const auto &step: kOutlineSteps)
                drawText(font, text, left + step[0] * outlineOffset, baseline + step[1] * outlineOffset, cellWidth,
                         height, outline);
            drawText(font, text, left, baseline, cellWidth, height, fill);
        }

        void drawTexts(JUTFont *font, const Placement &placement) {
            const Label &label = *placement.label;
            drawOutlinedText(font, label.text, placement.centerX, placement.centerY, placement.height, label.color,
                             placement.opacity);
            if (label.subText.empty())
                return;
            const float height = subTextHeight(placement);
            drawOutlinedText(font, label.subText, placement.centerX, subTextTop(placement) + height * 0.5f, height,
                             label.color, placement.opacity);
        }

        void LabelDrawList::draw() {
            view_class *view = dComIfGd_getView();
            const fopAc_ac_c *player = dComIfGp_getPlayer(0);
            JUTFont *font = labelFont();
            if (!view || !player || !font || !cr::render::is3DScene())
                return;

            Mtx44 projView;
            if (!cr::interp::drawnProjViewMtx(projView))
                std::memcpy(projView, view->projViewMtx, sizeof(projView));

            ScreenArea area;
            area.minX = cr::render::viewport::GetHUDOrthoMinX();
            area.width = cr::render::viewport::GetHUDOrthoW();
            area.height = cr::render::viewport::GetHUDOrthoH();
            area.unitsPerPixel = area.height / kReferenceHeight;
            area.mirrored = rainfall::renderer::isMirrorModeEnabled();

            sPlacements.clear();
            for (const Label &label: sLabels)
                placeLabel(label, projView, area, player->current.pos);

            J2DOrthoGraph *port = cr::render::viewport::beginFrame(nullptr, false, false, false);
            if (port) {
                for (const Placement &placement: sPlacements) {
                    if (placement.label->bar.shown)
                        drawBar(port, placement, area);
                }
            }
            font->setGX();
            for (const Placement &placement: sPlacements)
                drawTexts(font, placement);
            cr::render::viewport::end();
        }

        void queueLabels() {
            if (sLabels.empty())
                return;
            followActors();
            if (sLabels.empty() || labelsHidden())
                return;
            dComIfGd_set2DOpa(&sDrawList);
        }

        std::string toFontText(std::string_view utf8) {
            std::string text;
            for (std::size_t i = 0; i < utf8.size() && text.size() < kMaxTextLength;) {
                const u8 lead = static_cast<u8>(utf8[i]);
                if (lead < 0x80) {
                    text.push_back(lead >= 0x20 ? static_cast<char>(lead) : ' ');
                    ++i;
                    continue;
                }
                std::size_t length = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
                length = std::min(length, utf8.size() - i);
                const bool latin = length == 2 && (lead == 0xC2 || lead == 0xC3);
                if (latin)
                    text.push_back(static_cast<char>(((lead & 0x03) << 6) | (static_cast<u8>(utf8[i + 1]) & 0x3F)));
                else
                    text.push_back(kUnknownCharacter);
                i += length;
            }
            return text;
        }

        bool parseColor(std::string_view text, Color &color) {
            if (text.empty() || text.front() != '#' || (text.size() != 7 && text.size() != 9))
                return false;
            std::uint32_t value = 0;
            const char *first = text.data() + 1;
            const char *last = text.data() + text.size();
            const auto result = std::from_chars(first, last, value, 16);
            if (result.ec != std::errc() || result.ptr != last)
                return false;
            if (text.size() == 7)
                value = (value << 8) | 0xFF;
            color.red = static_cast<u8>(value >> 24);
            color.green = static_cast<u8>(value >> 16);
            color.blue = static_cast<u8>(value >> 8);
            color.alpha = static_cast<u8>(value);
            return true;
        }

        float numberField(lua_State *L, int tableIndex, const char *field, float fallback, const char *what) {
            lua_getfield(L, tableIndex, field);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return fallback;
            }
            if (lua_type(L, -1) != LUA_TNUMBER)
                luaL_error(L, "%s: '%s' must be a number", what, field);
            const double value = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(value))
                luaL_error(L, "%s: '%s' must be finite", what, field);
            return static_cast<float>(value);
        }

        void colorField(lua_State *L, int tableIndex, Color &color, const char *what) {
            lua_getfield(L, tableIndex, "color");
            if (!lua_isnil(L, -1)) {
                if (lua_type(L, -1) != LUA_TSTRING || !parseColor(lua_tostring(L, -1), color))
                    luaL_error(L, "%s: 'color' must look like \"#rrggbb\" or \"#rrggbbaa\"", what);
            }
            lua_pop(L, 1);
        }

        std::string textField(lua_State *L, int tableIndex, const char *field, bool required, const char *what) {
            lua_getfield(L, tableIndex, field);
            if (lua_isnil(L, -1) && !required) {
                lua_pop(L, 1);
                return {};
            }
            if (lua_type(L, -1) != LUA_TSTRING)
                luaL_error(L, "%s: '%s' must be a string", what, field);
            std::size_t length = 0;
            const char *text = lua_tolstring(L, -1, &length);
            std::string fontText = toFontText(std::string_view(text, length));
            lua_pop(L, 1);
            return fontText;
        }

        Bar barField(lua_State *L, int tableIndex, const char *what) {
            Bar bar;
            lua_getfield(L, tableIndex, "bar");
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return bar;
            }
            if (!lua_istable(L, -1))
                luaL_error(L, "%s: 'bar' must be a table", what);
            const int barIndex = lua_gettop(L);
            bar.shown = true;
            bar.value = std::clamp(numberField(L, barIndex, "value", 1.0f, what), 0.0f, 1.0f);
            bar.width = numberField(L, barIndex, "width", kDefaultBarWidth, what);
            if (bar.width < kMinBarWidth || bar.width > kMaxBarWidth)
                luaL_error(L, "%s: bar width %g is out of range (%g..%g)", what, bar.width, kMinBarWidth,
                           kMaxBarWidth);
            colorField(L, barIndex, bar.color, what);
            lua_pop(L, 1);
            return bar;
        }

        fpc_ProcID attachField(lua_State *L, int tableIndex, const char *what) {
            lua_getfield(L, tableIndex, "attachTo");
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return fpcM_ERROR_PROCESS_ID_e;
            }
            if (lua_type(L, -1) != LUA_TNUMBER)
                luaL_error(L, "%s: 'attachTo' must be an actor id", what);
            const double value = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!(value >= 0.0 && value < static_cast<double>(static_cast<fpc_ProcID>(fpcM_UNK_PROCESS_ID_e))) || std::floor(value) != value)
                luaL_error(L, "%s: 'attachTo' %g is not a valid actor id", what, value);
            return static_cast<fpc_ProcID>(value);
        }

        std::vector<Label>::iterator findLabel(std::string_view modId, std::string_view id) {
            return std::find_if(sLabels.begin(), sLabels.end(), [&](const Label &label) {
                return label.modId == modId && label.id == id;
            });
        }
    }

    WorldLabelManager &WorldLabelManager::instance() {
        static WorldLabelManager sInstance;
        return sInstance;
    }

    void WorldLabelManager::install() {
        hooks::sceneDraw2D = queueLabels;
    }

    void WorldLabelManager::onModUnload(std::string_view modId) {
        std::erase_if(sLabels, [&](const Label &label) { return label.modId == modId; });
    }

    void WorldLabelManager::onShutdown() {
        hooks::sceneDraw2D = nullptr;
        sLabels.clear();
    }

    void WorldLabelManager::onUpdate() {
        if (sLabels.empty() || !gameReady())
            return;
        const fpc_ProcID sceneId = playSceneId();
        std::erase_if(sLabels, [&](const Label &label) { return label.sceneId != sceneId; });
    }

    int setWorldLabel(lua_State *L) {
        constexpr const char *what = "World.setLabel";
        const std::string id = luaL_checkstring(L, 1);
        luaL_checktype(L, 2, LUA_TTABLE);

        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);

        Label label;
        label.modId = owner;
        label.id = id;

        label.attachId = attachField(L, 2, what);
        if (label.attachId == fpcM_ERROR_PROCESS_ID_e) {
            lua_getfield(L, 2, "pos");
            label.pos = checkWorldPosition(L, lua_gettop(L), what);
            lua_pop(L, 1);
        }

        label.text = textField(L, 2, "text", true, what);
        label.subText = textField(L, 2, "subText", false, what);
        colorField(L, 2, label.color, what);
        label.bar = barField(L, 2, what);

        label.size = numberField(L, 2, "size", kDefaultSize, what);
        if (label.size < kMinSize || label.size > kMaxSize)
            luaL_error(L, "%s: size %g is out of range (%g..%g)", what, label.size, kMinSize, kMaxSize);
        label.fadeStart = numberField(L, 2, "fadeStart", kDefaultFadeStart, what);
        label.fadeEnd = numberField(L, 2, "fadeEnd", kDefaultFadeEnd, what);
        if (label.fadeStart < 0.0f || label.fadeEnd < label.fadeStart)
            luaL_error(L, "%s: fadeStart must be 0 or more and fadeEnd must not be below fadeStart", what);
        label.offsetY = numberField(L, 2, "offsetY", 0.0f, what);

        if (!inPlayScene()) {
            lua_pushboolean(L, 0);
            return 1;
        }
        label.sceneId = playSceneId();

        const auto existing = findLabel(owner, id);
        if (label.attachId != fpcM_ERROR_PROCESS_ID_e) {
            const fopAc_ac_c *actor = followedActor(label.attachId);
            if (!actor) {
                if (existing != sLabels.end())
                    sLabels.erase(existing);
                lua_pushboolean(L, 0);
                return 1;
            }
            const bool following = existing != sLabels.end() && existing->attachId == label.attachId;
            label.pos = following ? existing->pos : actor->current.pos;
            label.previousPos = following ? existing->previousPos : label.pos;
        }

        if (existing != sLabels.end()) {
            *existing = std::move(label);
        } else {
            if (sLabels.size() >= kMaxLabels)
                luaL_error(L, "%s: too many labels (limit %d)", what, static_cast<int>(kMaxLabels));
            sLabels.push_back(std::move(label));
        }
        lua_pushboolean(L, 1);
        return 1;
    }

    int clearWorldLabel(lua_State *L) {
        const std::string id = luaL_checkstring(L, 1);
        const auto existing = findLabel(activeModId(), id);
        const bool found = existing != sLabels.end();
        if (found)
            sLabels.erase(existing);
        lua_pushboolean(L, found ? 1 : 0);
        return 1;
    }
}
