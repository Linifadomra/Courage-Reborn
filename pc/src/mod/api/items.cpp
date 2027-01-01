#include "cr/mod/api/items.hpp"

#include "cr/mod/api/custom_items.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/lua_util.hpp"

#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2_info.h"
#include "d/d_save.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <map>
#include <optional>
#include <string>

namespace cr::mod::api {
    namespace {
        struct SlotInfo {
            const char *id;
            const char *name;
        };

        struct ItemName {
            u8 item;
            const char *name;
        };

        struct Ammo {
            int count;
            int max;
        };

        constexpr SlotInfo kSlots[] = {
            {"boomerang", "Gale Boomerang"},
            {"lantern", "Lantern"},
            {"spinner", "Spinner"},
            {"iron_boots", "Iron Boots"},
            {"bow", "Hero's Bow"},
            {"hawkeye", "Hawkeye"},
            {"ball_and_chain", "Ball and Chain"},
            {"slot_7", "Item"},
            {"dominion_rod", "Dominion Rod"},
            {"clawshot", "Clawshot"},
            {"double_clawshot", "Double Clawshots"},
            {"bottle_1", "Bottle"},
            {"bottle_2", "Bottle"},
            {"bottle_3", "Bottle"},
            {"bottle_4", "Bottle"},
            {"bomb_bag_1", "Bomb Bag"},
            {"bomb_bag_2", "Bomb Bag"},
            {"bomb_bag_3", "Bomb Bag"},
            {"ooccoo", "Ooccoo"},
            {"memo", "Memo"},
            {"fishing_rod", "Fishing Rod"},
            {"quest_item", "Quest Item"},
            {"sky_book", "Ancient Sky Book"},
            {"slingshot", "Slingshot"},
        };

        constexpr ItemName kItemNames[] = {
            {dItemNo_EMPTY_BOTTLE_e, "Empty Bottle"},
            {dItemNo_RED_BOTTLE_e, "Red Potion"},
            {dItemNo_RED_BOTTLE_2_e, "Red Potion"},
            {dItemNo_GREEN_BOTTLE_e, "Green Potion"},
            {dItemNo_BLUE_BOTTLE_e, "Blue Potion"},
            {dItemNo_MILK_BOTTLE_e, "Milk"},
            {dItemNo_HALF_MILK_BOTTLE_e, "Milk (half)"},
            {dItemNo_OIL_BOTTLE_e, "Lantern Oil"},
            {dItemNo_OIL_BOTTLE_2_e, "Lantern Oil"},
            {dItemNo_OIL_BOTTLE3_e, "Lantern Oil"},
            {dItemNo_WATER_BOTTLE_e, "Water"},
            {dItemNo_UGLY_SOUP_e, "Nasty Soup"},
            {dItemNo_HOT_SPRING_e, "Hot Spring Water"},
            {dItemNo_HOT_SPRING_2_e, "Hot Spring Water"},
            {dItemNo_FAIRY_e, "Fairy"},
            {dItemNo_FAIRY_DROP_e, "Great Fairy's Tears"},
            {dItemNo_DROP_BOTTLE_e, "Great Fairy's Tears"},
            {dItemNo_WORM_e, "Worm"},
            {dItemNo_BEE_CHILD_e, "Bee Larva"},
            {dItemNo_SHOP_BEE_CHILD_e, "Bee Larva"},
            {dItemNo_CHUCHU_RARE_e, "Rare Chu Jelly"},
            {dItemNo_CHUCHU_RED_e, "Red Chu Jelly"},
            {dItemNo_CHUCHU_BLUE_e, "Blue Chu Jelly"},
            {dItemNo_CHUCHU_GREEN_e, "Green Chu Jelly"},
            {dItemNo_CHUCHU_YELLOW_e, "Yellow Chu Jelly"},
            {dItemNo_CHUCHU_YELLOW2_e, "Yellow Chu Jelly"},
            {dItemNo_CHUCHU_PURPLE_e, "Purple Chu Jelly"},
            {dItemNo_CHUCHU_BLACK_e, "Black Chu Jelly"},
            {dItemNo_LV1_SOUP_e, "Simple Soup"},
            {dItemNo_LV2_SOUP_e, "Good Soup"},
            {dItemNo_LV3_SOUP_e, "Superb Soup"},
            {dItemNo_NORMAL_BOMB_e, "Bombs"},
            {dItemNo_WATER_BOMB_e, "Water Bombs"},
            {dItemNo_POKE_BOMB_e, "Bomblings"},
            {dItemNo_BOMB_BAG_LV1_e, "Empty Bomb Bag"},
            {dItemNo_LIGHT_ARROW_e, "Hero's Bow"},
            {dItemNo_DUNGEON_EXIT_e, "Ooccoo"},
            {dItemNo_LV7_DUNGEON_EXIT_e, "Ooccoo"},
            {dItemNo_DUNGEON_BACK_e, "Ooccoo Jr."},
            {dItemNo_TKS_LETTER_e, "Ooccoo's Note"},
            {dItemNo_RAFRELS_MEMO_e, "Auru's Memo"},
            {dItemNo_ASHS_SCRIBBLING_e, "Ashei's Sketch"},
            {dItemNo_ZORAS_JEWEL_e, "Coral Earring"},
            {dItemNo_LETTER_e, "Renado's Letter"},
            {dItemNo_BILL_e, "Invoice"},
            {dItemNo_WOOD_STATUE_e, "Wooden Statue"},
            {dItemNo_IRIAS_PENDANT_e, "Ilia's Charm"},
            {dItemNo_HORSE_FLUTE_e, "Horse Call"},
            {dItemNo_AIR_LETTER_e, "Ancient Sky Book"},
            {dItemNo_ANCIENT_DOCUMENT_e, "Ancient Sky Book"},
            {dItemNo_ANCIENT_DOCUMENT2_e, "Ancient Sky Book"},
        };

        constexpr int kSlotCount = static_cast<int>(std::size(kSlots));
        constexpr int kButtonCount = 2;
        constexpr u8 kNoSlot = 0xFF;

        std::uint8_t sTap = 0;
        std::uint8_t sHeldBefore = 0;
        std::map<std::string, std::uint8_t, std::less<> > sHolds;

        std::uint8_t heldBits() {
            std::uint8_t bits = 0;
            for (const auto &[modId, held]: sHolds)
                bits |= held;
            return bits;
        }

        std::optional<int> findSlot(std::string_view id) {
            if (!id.empty() && id == customItemId())
                return SLOT_7;
            for (int slot = 0; slot < kSlotCount; slot++) {
                if (id == kSlots[slot].id)
                    return slot;
            }
            return std::nullopt;
        }

        int checkSlot(lua_State *L, int index) {
            const char *id = luaL_checkstring(L, index);
            const std::optional<int> slot = findSlot(id);
            if (!slot)
                luaL_error(L, "Courage.Items: unknown item \"%s\"", id);
            return *slot;
        }

        int checkButton(lua_State *L, int index) {
            const char *button = luaL_optstring(L, index, "x");
            if (std::strcmp(button, "x") == 0)
                return SELECT_ITEM_X;
            if (std::strcmp(button, "y") == 0)
                return SELECT_ITEM_Y;
            luaL_error(L, "Courage.Items: button must be \"x\" or \"y\", got \"%s\"", button);
            return SELECT_ITEM_X;
        }

        u8 itemInSlot(int slot) {
            return dComIfGs_getItem(slot, false);
        }

        const char *nameOf(int slot, u8 item) {
            if (item == kCustomItemNo)
                return customItemName();
            for (const ItemName &entry: kItemNames) {
                if (entry.item == item)
                    return entry.name;
            }
            return kSlots[slot].name;
        }

        std::optional<Ammo> ammoOf(int slot, u8 item) {
            switch (item) {
            case dItemNo_BOW_e:
            case dItemNo_LIGHT_ARROW_e:
                return Ammo{dComIfGs_getArrowNum(), dComIfGs_getArrowMax()};
            case dItemNo_PACHINKO_e:
                return Ammo{dComIfGs_getPachinkoNum(), dComIfGs_getPachinkoMax()};
            case dItemNo_KANTERA_e:
                return Ammo{dComIfGs_getOil(), dComIfGs_getMaxOil()};
            case dItemNo_NORMAL_BOMB_e:
            case dItemNo_WATER_BOMB_e:
            case dItemNo_POKE_BOMB_e:
                return Ammo{dComIfGs_getBombNum(static_cast<u8>(slot - SLOT_15)), dComIfGs_getBombMax(item)};
            case dItemNo_BOMB_BAG_LV1_e:
                return Ammo{0, 0};
            case dItemNo_BEE_CHILD_e:
                return Ammo{dComIfGs_getBottleNum(static_cast<u8>(slot - SLOT_11)), dComIfGs_getBottleMax()};
            default:
                return std::nullopt;
            }
        }

        const char *buttonOf(int slot) {
            if (dComIfGs_getSelectItemIndex(SELECT_ITEM_X) == slot)
                return "x";
            if (dComIfGs_getSelectItemIndex(SELECT_ITEM_Y) == slot)
                return "y";
            return nullptr;
        }

        void pushItem(lua_State *L, int slot, u8 item) {
            const bool custom = item == kCustomItemNo;
            const std::string_view id = custom ? customItemId() : kSlots[slot].id;
            lua_createtable(L, 0, 8);
            lua_pushlstring(L, id.data(), id.size());
            lua_setfield(L, -2, "id");
            lua_pushinteger(L, item);
            lua_setfield(L, -2, "item");
            lua_pushinteger(L, slot);
            lua_setfield(L, -2, "slot");
            lua_pushstring(L, nameOf(slot, item));
            lua_setfield(L, -2, "name");
            if (!custom) {
                lua_pushfstring(L, "game/items/%d.png", static_cast<int>(item));
                lua_setfield(L, -2, "icon");
            }
            if (const std::optional<Ammo> ammo = ammoOf(slot, item)) {
                lua_pushinteger(L, ammo->count);
                lua_setfield(L, -2, "count");
                lua_pushinteger(L, ammo->max);
                lua_setfield(L, -2, "max");
            }
            if (const char *button = buttonOf(slot)) {
                lua_pushstring(L, button);
                lua_setfield(L, -2, "button");
            }
        }

        int itemsOwned(lua_State *L) {
            lua_newtable(L);
            if (!inPlayScene())
                return 1;

            int count = 0;
            for (int index = 0; index < kSlotCount; index++) {
                const u8 slot = dComIfGs_getLineUpItem(index);
                if (slot >= kSlotCount)
                    continue;
                const u8 item = itemInSlot(slot);
                if (item == dItemNo_NONE_e)
                    continue;
                pushItem(L, slot, item);
                lua_rawseti(L, -2, ++count);
            }
            return 1;
        }

        int itemsCount(lua_State *L) {
            const int slot = checkSlot(L, 1);
            if (!inPlayScene())
                return 0;
            const u8 item = itemInSlot(slot);
            if (item == dItemNo_NONE_e)
                return 0;
            const std::optional<Ammo> ammo = ammoOf(slot, item);
            if (!ammo)
                return 0;
            lua_pushinteger(L, ammo->count);
            lua_pushinteger(L, ammo->max);
            return 2;
        }

        int fail(lua_State *L, const char *reason) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, reason);
            return 2;
        }

        const char *ownedProblem(int slot) {
            if (!inPlayScene())
                return "not in game";
            if (itemInSlot(slot) == dItemNo_NONE_e)
                return "not owned";
            return nullptr;
        }

        void assign(int slot, int button) {
            const int other = button == SELECT_ITEM_X ? SELECT_ITEM_Y : SELECT_ITEM_X;
            const u8 previousSlot = dComIfGs_getSelectItemIndex(button);
            const u8 previousMix = dComIfGs_getMixItemIndex(button);

            if (dComIfGs_getSelectItemIndex(other) == slot || dComIfGs_getMixItemIndex(other) == slot) {
                dComIfGs_setMixItemIndex(other, previousMix);
                dComIfGs_setSelectItemIndex(other, previousSlot);
            }
            dComIfGs_setMixItemIndex(button, kNoSlot);
            dComIfGs_setSelectItemIndex(button, static_cast<u8>(slot));
        }

        bool onButtonAlone(int slot, int button) {
            return dComIfGs_getSelectItemIndex(button) == slot && dComIfGs_getMixItemIndex(button) == kNoSlot;
        }

        int itemsEquip(lua_State *L) {
            const int slot = checkSlot(L, 1);
            const int button = checkButton(L, 2);
            if (const char *problem = ownedProblem(slot))
                return fail(L, problem);

            if (!onButtonAlone(slot, button))
                assign(slot, button);
            lua_pushboolean(L, 1);
            return 1;
        }

        const char *useProblem(int slot) {
            if (const char *problem = ownedProblem(slot))
                return problem;
            if (!dComIfGp_getLinkPlayer())
                return "not in game";

            daAlink_c *link = daAlink_getAlinkActorClass();
            if (link->checkWolf())
                return "wolf";
            if (link->checkEventRun())
                return "event";
            if (dMeter2Info_getPauseStatus() != 0)
                return "paused";
            return nullptr;
        }

        int itemsUse(lua_State *L) {
            const int slot = checkSlot(L, 1);
            int button = checkButton(L, 2);
            if (const char *problem = useProblem(slot))
                return fail(L, problem);

            if (lua_isnoneornil(L, 2) && onButtonAlone(slot, SELECT_ITEM_Y))
                button = SELECT_ITEM_Y;
            if (!onButtonAlone(slot, button))
                assign(slot, button);

            sTap |= static_cast<std::uint8_t>(1 << button);
            lua_pushboolean(L, 1);
            return 1;
        }

        int itemsHold(lua_State *L) {
            const int button = checkButton(L, 1);
            const bool down = lua_toboolean(L, 2) != 0;
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Courage.Items: hold needs an active mod");

            const auto bit = static_cast<std::uint8_t>(1 << button);
            const auto existing = sHolds.find(owner);
            const std::uint8_t before = existing == sHolds.end() ? 0 : existing->second;
            const std::uint8_t after = down ? before | bit : before & ~bit;
            if (after == 0)
                sHolds.erase(owner);
            else
                sHolds.insert_or_assign(owner, after);
            return 0;
        }
    }

    bool isGameItemId(std::string_view id) {
        return std::any_of(std::begin(kSlots), std::end(kSlots), [&](const SlotInfo &slot) { return id == slot.id; });
    }

    ItemPress takeItemPress() {
        const std::uint8_t held = heldBits();
        const ItemPress press = {
            static_cast<std::uint8_t>(sTap | (held & ~sHeldBefore)),
            static_cast<std::uint8_t>(sTap | held),
        };
        sHeldBefore = held;
        sTap = 0;
        return press;
    }

    void tapItemButton(int button) {
        sTap |= static_cast<std::uint8_t>(1 << button);
    }

    void releaseItems(std::string_view modId) {
        if (const auto it = sHolds.find(modId); it != sHolds.end())
            sHolds.erase(it);
    }

    int openCourageItems(lua_State *L) {
        lua_createtable(L, 0, 9);
        lua::setFunction(L, "owned", itemsOwned);
        lua::setFunction(L, "count", itemsCount);
        lua::setFunction(L, "equip", itemsEquip);
        lua::setFunction(L, "use", itemsUse);
        lua::setFunction(L, "hold", itemsHold);
        lua::setFunction(L, "register", itemsRegister);
        lua::setFunction(L, "give", itemsGive);
        lua::setFunction(L, "take", itemsTake);
        lua::setFunction(L, "has", itemsHas);
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
