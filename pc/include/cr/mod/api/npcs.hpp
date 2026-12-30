#pragma once

#include "cr/mod/api/dialog.hpp"
#include "cr/mod/module.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;
class fopAc_ac_c;

namespace cr::mod::api {
    struct NpcTalkAnswer {
        std::string modId;
        std::vector<std::string> lines;
        bool replace = false;
        DialogChoices choices;
    };

    int openCourageNpcs(lua_State *L);

    bool isNpcActor(fopAc_ac_c *actor);

    std::optional<NpcTalkAnswer> askNpcTalkHooks(fopAc_ac_c *npc, int flowId);

    void noteNpcTalkEvent(fopAc_ac_c *npc);

    bool npcTalkEventRuns(fopAc_ac_c *npc);

    class NpcManager : public IModModule {
    public:
        static NpcManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        NpcManager() = default;
    };
}
