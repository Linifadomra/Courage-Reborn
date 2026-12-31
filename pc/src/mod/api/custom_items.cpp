#include "cr/mod/api/custom_items.hpp"

#include "cr/mod/api/dialog.hpp"
#include "cr/mod/api/item_icon.hpp"
#include "cr/mod/api/items.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/host.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/registry.hpp"
#include "cr/mod/save_slots.hpp"

#include "JSystem/J2DGraph/J2DTextBox.h"
#include "JSystem/JUtility/JUTFont.h"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_save.h"

#include <lua.h>
#include <lualib.h>
#include <petrichor/luau.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>

namespace cr::mod::api {
    namespace {
        struct CustomItem {
            std::string modId;
            std::string id;
            std::string name;
            std::string description;
            ItemIcon icon;
            bool emptyHands = false;
            int canUseRef = LUA_NOREF;
            int onUseRef = LUA_NOREF;
        };

        constexpr const char *kRegister = "Items.register";
        constexpr u32 kItemNameMessage = 0x165;
        constexpr u32 kItemDescriptionMessage = 0x265;
        constexpr std::size_t kMaxNameBytes = 0x1F;
        constexpr std::size_t kMaxDescriptionBytes = 0x1FF;
        constexpr u8 kNoSlot = 0xFF;

        static_assert(kCustomItemNo == dItemNo_NOENTRY_58_e);

        std::optional<CustomItem> sItem;

        std::string saveKey() {
            return std::string(saveSlots::kEngineKeyPrefix) + "item." + sItem->id;
        }

        std::optional<std::string> savedButton() {
            return saveSlots::modData(sItem->modId, saveKey());
        }

        void saveButton(std::optional<std::string> button) {
            saveSlots::setModData(sItem->modId, saveKey(), std::move(button));
        }

        const char *buttonName(int button) {
            return button == SELECT_ITEM_X ? "x" : "y";
        }

        bool inWheel() {
            return dComIfGs_getItem(SLOT_7, false) == kCustomItemNo;
        }

        void rememberButton() {
            if (!sItem || !inWheel())
                return;
            std::string button;
            for (const int candidate: {SELECT_ITEM_X, SELECT_ITEM_Y}) {
                if (dComIfGs_getSelectItemIndex(candidate) == SLOT_7)
                    button = buttonName(candidate);
            }
            saveButton(button);
        }

        void putInWheel() {
            dComIfGs_setItem(SLOT_7, kCustomItemNo);
            for (const int button: {SELECT_ITEM_X, SELECT_ITEM_Y}) {
                if (savedButton() == buttonName(button) && dComIfGs_getSelectItemIndex(button) == kNoSlot) {
                    dComIfGs_setMixItemIndex(button, kNoSlot);
                    dComIfGs_setSelectItemIndex(button, SLOT_7);
                }
            }
        }

        void clearFromWheel() {
            if (inWheel())
                dComIfGs_setItem(SLOT_7, dItemNo_NONE_e);
        }

        std::string checkText(lua_State *L, const char *field, std::size_t maxBytes) {
            lua_getfield(L, 1, field);
            std::size_t length = 0;
            const char *text = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : nullptr;
            if (!text || length == 0)
                luaL_error(L, "%s: '%s' must be a non-empty string", kRegister, field);
            std::string bytes = toMessageBytes(std::string_view(text, length));
            lua_pop(L, 1);
            const bool plain = std::none_of(bytes.begin(), bytes.end(), [](unsigned char letter) {
                return letter < ' ' && letter != '\n';
            });
            if (!plain)
                luaL_error(L, "%s: '%s' must be plain text", kRegister, field);
            if (bytes.size() > maxBytes)
                luaL_error(L, "%s: '%s' is too long (limit %d bytes)", kRegister, field, static_cast<int>(maxBytes));
            return bytes;
        }

        std::string checkId(lua_State *L) {
            lua_getfield(L, 1, "id");
            const std::string id = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
            lua_pop(L, 1);
            if (id.empty())
                luaL_error(L, "%s: 'id' must be a non-empty string", kRegister);
            if (isGameItemId(id))
                luaL_error(L, "%s: id \"%s\" belongs to an item of the game", kRegister, id.c_str());
            return id;
        }

        std::filesystem::path modFolder(const std::string &modId) {
            if (const auto record = registry::find(modId); record && !record->dir.empty())
                return record->dir;
            return host().modDir(modId);
        }

        ItemIcon checkIcon(lua_State *L, const std::string &modId) {
            lua_getfield(L, 1, "icon");
            if (lua_type(L, -1) != LUA_TSTRING)
                luaL_error(L, "%s: 'icon' must be a PNG inside the mod folder, such as \"assets/icon.png\"", kRegister);
            const std::string text = lua_tostring(L, -1);
            lua_pop(L, 1);

            const std::filesystem::path relative(std::u8string(text.begin(), text.end()));
            const bool escapes = std::find(relative.begin(), relative.end(), "..") != relative.end();
            if (relative.has_root_path() || escapes)
                luaL_error(L, "%s: icon '%s' must be a relative path without '..'", kRegister, text.c_str());

            const std::optional<ItemIcon> icon = loadItemIcon(modFolder(modId) / relative);
            if (!icon)
                luaL_error(L, "%s: icon '%s' could not be read as a square PNG of at least %d pixels", kRegister, text.c_str(),
                           kItemIconSize);
            return *icon;
        }

        bool checkFlag(lua_State *L, const char *field) {
            lua_getfield(L, 1, field);
            if (!lua_isnil(L, -1) && !lua_isboolean(L, -1))
                luaL_error(L, "%s: '%s' must be true or false", kRegister, field);
            const bool value = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            return value;
        }

        void checkFunction(lua_State *L, const char *field, bool required) {
            lua_getfield(L, 1, field);
            if (!lua_isfunction(L, -1) && (required || !lua_isnil(L, -1)))
                luaL_error(L, "%s: '%s' must be a function", kRegister, field);
            lua_pop(L, 1);
        }

        int functionRef(lua_State *L, const char *field) {
            lua_getfield(L, 1, field);
            const int ref = lua_isfunction(L, -1) ? lua_ref(L, -1) : LUA_NOREF;
            lua_pop(L, 1);
            return ref;
        }

        bool callFunction(int ref, int button, const char *what) {
            lua_State *T = lua::callbackThread();
            if (!T)
                return false;
            const std::string modId = sItem->modId;
            const ModScope scope(modId);
            const int top = lua_gettop(T);
            lua_rawgeti(T, LUA_REGISTRYINDEX, ref);
            lua_pushstring(T, buttonName(button));
            const bool answer = lua::protectedCall(T, 1, 1, modId, what) && lua_toboolean(T, -1) != 0;
            lua_settop(T, top);
            return answer;
        }

        bool isRegistered(const char *id) {
            return sItem && sItem->id == id;
        }

        void checkRegistered(lua_State *L, const char *id, const char *what) {
            if (!isRegistered(id))
                luaL_error(L, "%s: no item \"%s\" is registered", what, id);
        }

        std::string wrapToBox(std::string text, const J2DTextBox &box) {
            const JUTFont *font = box.getFont();
            J2DTextBox::TFontSize size;
            box.getFontSize(size);
            const float scale = size.mSizeX / static_cast<float>(font->getCellWidth());

            float lineWidth = 0.0f;
            float widthAtSpace = 0.0f;
            std::size_t space = std::string::npos;
            for (std::size_t i = 0; i < text.size(); i++) {
                if (text[i] == '\n') {
                    lineWidth = 0.0f;
                    space = std::string::npos;
                    continue;
                }
                lineWidth += static_cast<float>(font->getWidth(static_cast<u8>(text[i]))) * scale + box.getCharSpace();
                if (text[i] == ' ') {
                    space = i;
                    widthAtSpace = lineWidth;
                } else if (lineWidth > box.getWidth() && space != std::string::npos) {
                    text[space] = '\n';
                    lineWidth -= widthAtSpace;
                    space = std::string::npos;
                }
            }
            return text;
        }
    }

    int itemsRegister(lua_State *L) {
        const std::string modId = activeModId();
        if (modId.empty())
            luaL_error(L, "%s needs an active mod", kRegister);
        luaL_checktype(L, 1, LUA_TTABLE);
        if (sItem)
            luaL_error(L, "%s: the custom item slot is taken by \"%s\" from %s, only one custom item fits", kRegister,
                       sItem->id.c_str(), sItem->modId.c_str());

        CustomItem item;
        item.modId = modId;
        item.id = checkId(L);
        item.name = checkText(L, "name", kMaxNameBytes);
        item.description = checkText(L, "description", kMaxDescriptionBytes);
        item.icon = checkIcon(L, modId);
        item.emptyHands = checkFlag(L, "emptyHands");
        checkFunction(L, "canUse", false);
        checkFunction(L, "onUse", true);
        item.canUseRef = functionRef(L, "canUse");
        item.onUseRef = functionRef(L, "onUse");
        sItem = std::move(item);

        restoreCustomItem();
        return 0;
    }

    int itemsGive(lua_State *L) {
        checkRegistered(L, luaL_checkstring(L, 1), "Items.give");
        const char *problem = nullptr;
        if (!inPlayScene())
            problem = "not in game";
        else if (!inWheel() && dComIfGs_getItem(SLOT_7, false) != dItemNo_NONE_e)
            problem = "slot in use";
        if (problem) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, problem);
            return 2;
        }

        if (!savedButton())
            saveButton("");
        if (!inWheel())
            putInWheel();
        lua_pushboolean(L, 1);
        return 1;
    }

    int itemsTake(lua_State *L) {
        checkRegistered(L, luaL_checkstring(L, 1), "Items.take");
        saveButton(std::nullopt);
        clearFromWheel();
        return 0;
    }

    int itemsHas(lua_State *L) {
        lua_pushboolean(L, isRegistered(luaL_checkstring(L, 1)) && inWheel() ? 1 : 0);
        return 1;
    }

    std::string_view customItemId() {
        return sItem ? std::string_view(sItem->id) : std::string_view();
    }

    const char *customItemName() {
        return sItem ? sItem->name.c_str() : "";
    }

    bool customItemOnButton(int button) {
        return dComIfGp_getSelectItem(button) == kCustomItemNo;
    }

    bool canUseCustomItem(int button) {
        const daAlink_c *link = daAlink_getAlinkActorClass();
        if (!sItem || link->checkWolf() || link->checkEventRun())
            return false;
        return sItem->canUseRef == LUA_NOREF || callFunction(sItem->canUseRef, button, "Items canUse");
    }

    bool customItemEmptiesHands() {
        return sItem && sItem->emptyHands;
    }

    void useCustomItem(int button) {
        if (sItem)
            callFunction(sItem->onUseRef, button, "Items onUse");
    }

    u32 copyCustomItemIcon(void *buffer, u32 capacity) {
        if (!sItem || capacity < sizeof(ItemIcon))
            return 0;
        std::memcpy(buffer, &sItem->icon, sizeof(ItemIcon));
        return sizeof(ItemIcon);
    }

    bool writeCustomItemName(u32 messageId, J2DTextBox *box) {
        if (!sItem || messageId != kItemNameMessage + kCustomItemNo)
            return false;
        std::strcpy(box->getStringPtr(), sItem->name.c_str());
        return true;
    }

    bool writeCustomItemDescription(u32 messageId, J2DTextBox *box) {
        if (!sItem || messageId != kItemDescriptionMessage + kCustomItemNo)
            return false;
        std::strcpy(box->getStringPtr(), wrapToBox(sItem->description, *box).c_str());
        return true;
    }

    void removeCustomItem(dSv_save_c &cardSave) {
        rememberButton();
        dSv_player_item_c &items = cardSave.getPlayer().getItem();
        if (items.getItem(SLOT_7, false) != kCustomItemNo)
            return;
        dSv_player_status_a_c &status = cardSave.getPlayer().getPlayerStatusA();
        for (const int button: {SELECT_ITEM_X, SELECT_ITEM_Y}) {
            if (status.getSelectItemIndex(button) == SLOT_7)
                status.setSelectItemIndex(button, kNoSlot);
        }
        items.setItem(SLOT_7, dItemNo_NONE_e);
    }

    void restoreCustomItem() {
        if (gameReady() && sItem && savedButton() && dComIfGs_getItem(SLOT_7, false) == dItemNo_NONE_e)
            putInWheel();
    }

    CustomItemManager &CustomItemManager::instance() {
        static CustomItemManager sInstance;
        return sInstance;
    }

    void CustomItemManager::onModUnload(std::string_view modId) {
        if (!sItem || sItem->modId != modId)
            return;
        if (gameReady()) {
            rememberButton();
            clearFromWheel();
        }
        if (lua_State *L = petrichor::lua_state()) {
            if (sItem->canUseRef != LUA_NOREF)
                lua_unref(L, sItem->canUseRef);
            lua_unref(L, sItem->onUseRef);
        }
        sItem.reset();
    }

    void CustomItemManager::onShutdown() {
        sItem.reset();
    }
}
