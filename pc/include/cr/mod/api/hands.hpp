#pragma once

#include "cr/mod/module.hpp"

#include <dolphin/types.h>

#include <string_view>

struct lua_State;
class J3DModel;

namespace cr::mod::api {
    int openCourageHands(lua_State *L);

    void poseLinkHands(J3DModel *hands, u8 &leftShape, u8 &rightShape);

    void forgetLinkHands();

    class HandManager : public IModModule {
    public:
        static HandManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        HandManager() = default;
    };
}
