#pragma once

#include "cr/mod/module.hpp"

#include "dolphin/types.h"

#include <string>
#include <string_view>
#include <vector>

struct lua_State;
class fopAc_ac_c;
class dMsgFlow_c;

namespace cr::mod::api {
    struct DialogChoices {
        std::string text;
        int count = 0;
        int cancel = 0;
    };

    int openCourageDialog(lua_State *L);

    bool midnaDialogWaiting();

    bool midnaDialogRunning();

    bool startMidnaDialog(fopAc_ac_c *midna);

    bool runMidnaDialog(fopAc_ac_c *midna);

    bool beginMidnaTurnBack(fopAc_ac_c *midna);

    bool runMidnaTurnBack();

    const std::string *dialogText(u32 messageId);

    char *dialogChoiceText(u32 messageId);

    std::string toMessageBytes(std::string_view text);

    std::vector<std::string> checkDialogLines(lua_State *L, int index, const char *what);

    DialogChoices checkDialogChoices(lua_State *L, int specIndex, const char *what);

    void orderNpcDialog(fopAc_ac_c *actor);

    bool claimNpcTalk(fopAc_ac_c *partner);

    bool beginNpcTalk(dMsgFlow_c *flow, fopAc_ac_c *partner, int flowId);

    bool appendNpcDialog(dMsgFlow_c *flow, fopAc_ac_c *partner);

    bool npcDialogOwns(const dMsgFlow_c *flow);

    bool runNpcDialog(fopAc_ac_c *partner);

    u8 dialogSpeakerSound(u8 speaker);

    class DialogManager : public IModModule {
    public:
        static DialogManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        DialogManager() = default;
    };
}
