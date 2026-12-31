#pragma once

#include "cr/mod/module.hpp"

#include "dolphin/types.h"

#include <string_view>

struct lua_State;
class J2DTextBox;
class dSv_save_c;

namespace cr::mod::api {
    constexpr u8 kCustomItemNo = 0x3A;

    int itemsRegister(lua_State *L);

    int itemsGive(lua_State *L);

    int itemsTake(lua_State *L);

    int itemsHas(lua_State *L);

    std::string_view customItemId();

    const char *customItemName();

    bool customItemOnButton(int button);

    bool canUseCustomItem(int button);

    bool customItemEmptiesHands();

    void useCustomItem(int button);

    u32 copyCustomItemIcon(void *buffer, u32 capacity);

    bool writeCustomItemName(u32 messageId, J2DTextBox *box);

    bool writeCustomItemDescription(u32 messageId, J2DTextBox *box);

    void removeCustomItem(dSv_save_c &cardSave);

    void restoreCustomItem();

    class CustomItemManager : public IModModule {
    public:
        static CustomItemManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

    private:
        CustomItemManager() = default;
    };
}
