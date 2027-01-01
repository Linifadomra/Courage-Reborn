#include "cr/mod/api/world_actions.hpp"

#include "cr/core/config/config.hpp"
#include "cr/mod/events.hpp"
#include "cr/mod/runtime.hpp"

#include "SSystem/SComponent/c_xyz.h"
#include "d/actor/d_a_obj_carry.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "d/d_save.h"
#include "f_pc/f_pc_manager.h"

#include <array>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr std::size_t kMaxQueued = 256;
        constexpr int kDigTypePassage = 1;
        constexpr int kDigTypeGround = 4;
        constexpr f32 kFishScaleToCm = 100.0f;
        constexpr int kFreeHerdingStartBit = 181;
        constexpr int kThirdDayHerdingStartBit = 179;
        constexpr const char *kFishSpecies[] = {
            "hylianBass", "hylianLoach", "hylianPike", "ordonCatfish", "reekfish", "greengill",
        };

        struct QueuedAction {
            WorldAction action;
            std::array<double, 3> pos;
            int room;
            const char *kind;
            int value;
            const char *species = nullptr;
            double size = 0.0;
        };

        struct QueuedEvent {
            std::string name;
            events::Payload payload;
        };

        std::vector<QueuedAction> sQueue;
        std::vector<QueuedEvent> sEvents;
        unsigned int sReportedHerder = fpcM_ERROR_PROCESS_ID_e;

        int herdingDay() {
            if (dComIfGs_isTmpBit(dSv_event_tmp_flag_c::tempBitLabels[kFreeHerdingStartBit]))
                return 0;
            if (dComIfGs_isTmpBit(dSv_event_tmp_flag_c::tempBitLabels[kThirdDayHerdingStartBit]))
                return 3;
            return 1;
        }

        const char *eventName(WorldAction action) {
            switch (action) {
                case WorldAction::GrassCut:
                    return "game:grassCut";
                case WorldAction::PotBreak:
                    return "game:potBreak";
                case WorldAction::WolfDig:
                    return "game:wolfDig";
                case WorldAction::FishCaught:
                    return "game:fishCaught";
                case WorldAction::BugCaught:
                    return "game:bugCaught";
            }
            return "";
        }

        void fireActions(const std::vector<QueuedAction> &queued) {
            const char *stage = dComIfGp_getStartStageName();
            const std::string stageName = stage ? stage : "";
            for (const QueuedAction &entry: queued) {
                events::Payload payload = {
                    {"stage", stageName},
                    {"room", static_cast<double>(entry.room)},
                    {"pos", entry.pos},
                    {"kind", std::string(entry.kind)},
                };
                if (entry.value != kNoActionValue)
                    payload.push_back({"value", static_cast<double>(entry.value)});
                if (entry.species) {
                    payload.push_back({"species", std::string(entry.species)});
                    payload.push_back({"size", entry.size});
                }
                events::fire(eventName(entry.action), &payload);
            }
        }
    }

    void queueWorldAction(WorldAction action, const cXyz &pos, int room, const char *kind, int value) {
        if (sQueue.size() >= kMaxQueued)
            return;
        sQueue.push_back({action, {pos.x, pos.y, pos.z}, room, kind, value});
    }

    void queueFishCaught(const cXyz &pos, int room, const char *method, int fishKind, f32 scale) {
        if (sQueue.size() >= kMaxQueued)
            return;
        const bool known = fishKind >= 0 && fishKind < static_cast<int>(std::size(kFishSpecies));
        sQueue.push_back({WorldAction::FishCaught, {pos.x, pos.y, pos.z}, room, method, fishKind,
                          known ? kFishSpecies[fishKind] : "unknown", static_cast<double>(scale * kFishScaleToCm)});
    }

    void queueGameEvent(std::string name, events::Payload payload) {
        if (sEvents.size() >= kMaxQueued)
            return;
        sEvents.push_back({std::move(name), std::move(payload)});
    }

    void reportGoatHerding(unsigned int herderId) {
        if (herderId == sReportedHerder)
            return;
        sReportedHerder = herderId;
        const bool skipped = Config::enhancements.goat_herding_skip.value;
        queueGameEvent("game:goatHerding", {
                           {"completed", true},
                           {"skipped", skipped},
                           {"goats", static_cast<double>(dMeter2Info_getMaxCount())},
                           {"time", skipped ? 0.0 : dComIfG_getTimerNowTimeMs() / 1000.0},
                           {"day", static_cast<double>(herdingDay())},
                       });
    }

    const char *carryObjectKind(int type) {
        switch (type) {
            case daObjCarry_c::TYPE_TSUBO:
            case daObjCarry_c::TYPE_TSUBO_2:
                return "pot";
            case daObjCarry_c::TYPE_OOTSUBO:
            case daObjCarry_c::TYPE_AOTSUBO:
                return "bigPot";
            case daObjCarry_c::TYPE_KIBAKO:
                return "box";
            case daObjCarry_c::TYPE_TARU:
                return "barrel";
            case daObjCarry_c::TYPE_DOKURO:
                return "skull";
            case daObjCarry_c::TYPE_BOKKURI:
                return "dekuNut";
            case daObjCarry_c::TYPE_TSUBO_S:
                return "twilightPot";
            case daObjCarry_c::TYPE_TSUBO_B:
                return "bigTwilightPot";
            default:
                return "other";
        }
    }

    const char *wolfDigKind(int digType) {
        if (digType == kDigTypeGround)
            return "ground";
        if (digType == kDigTypePassage)
            return "passage";
        return "spot";
    }

    WorldActionQueue &WorldActionQueue::instance() {
        static WorldActionQueue sInstance;
        return sInstance;
    }

    void WorldActionQueue::onShutdown() {
        sQueue.clear();
        sEvents.clear();
    }

    void WorldActionQueue::onUpdate() {
        if (sQueue.empty() && sEvents.empty())
            return;

        std::vector<QueuedAction> queued;
        queued.swap(sQueue);
        std::vector<QueuedEvent> queuedEvents;
        queuedEvents.swap(sEvents);
        if (!gameReady())
            return;

        fireActions(queued);
        for (const QueuedEvent &event: queuedEvents)
            events::fire(event.name, &event.payload);
    }
}
