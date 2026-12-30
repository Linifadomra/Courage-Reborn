#pragma once

#include "cr/mod/events.hpp"
#include "cr/mod/module.hpp"

#include "dolphin/types.h"

#include <string>
#include <string_view>

struct cXyz;

namespace cr::mod::api {
    enum class WorldAction {
        GrassCut,
        PotBreak,
        WolfDig,
        FishCaught,
        BugCaught,
    };

    constexpr int kNoActionValue = -1;

    void queueWorldAction(WorldAction action, const cXyz &pos, int room, const char *kind, int value = kNoActionValue);

    void queueFishCaught(const cXyz &pos, int room, const char *method, int fishKind, f32 scale);

    void queueGameEvent(std::string name, events::Payload payload);

    void reportGoatHerding(unsigned int herderId);

    const char *carryObjectKind(int type);

    const char *wolfDigKind(int digType);

    class WorldActionQueue : public IModModule {
    public:
        static WorldActionQueue &instance();

        void onModUnload(std::string_view) override {
        }

        void onShutdown() override;

        void onUpdate() override;

    private:
        WorldActionQueue() = default;
    };
}
