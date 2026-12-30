#include "cr/mod/api/holds.hpp"

#include "cr/audio/volume.hpp"
#include "cr/mod/api/world_actions.hpp"
#include "cr/mod/context.hpp"

#include "d/actor/d_a_obj_yobikusa.h"
#include "d/d_attention.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"

#include <lua.h>
#include <lualib.h>

#include <cmath>

namespace cr::mod::api {
    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr double kDefaultSeconds = 1.0;
        constexpr double kMaxSeconds = 10.0;
        constexpr int kHawkGrass = 0;
        constexpr f32 kCloseTalkRange = 300.0f;

        HoldList sWhistleHolds;
        HoldList sFarTalkHolds;
        HoldList sAreaEventHolds;
        HoldList sMusicHolds;
    }

    void HoldList::hold(lua_State *L, const char *what) {
        const double seconds = luaL_optnumber(L, 1, kDefaultSeconds);
        if (!std::isfinite(seconds) || seconds <= 0.0 || seconds > kMaxSeconds)
            luaL_error(L, "%s: seconds must be above 0 and at most %g", what, kMaxSeconds);
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);
        const Clock::time_point until =
            Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
        for (Hold &hold: m_holds) {
            if (hold.modId == owner) {
                hold.until = until;
                return;
            }
        }
        m_holds.push_back({owner, until});
    }

    void HoldList::release() {
        dropMod(activeModId());
    }

    bool HoldList::active() {
        if (m_holds.empty())
            return false;
        const Clock::time_point now = Clock::now();
        std::erase_if(m_holds, [now](const Hold &hold) { return hold.until <= now; });
        return !m_holds.empty();
    }

    void HoldList::dropMod(std::string_view modId) {
        std::erase_if(m_holds, [modId](const Hold &hold) { return hold.modId == modId; });
    }

    void HoldList::clear() {
        m_holds.clear();
    }

    int playerHoldWhistle(lua_State *L) {
        sWhistleHolds.hold(L, "Player.holdWhistle");
        return 0;
    }

    int playerReleaseWhistle(lua_State *) {
        sWhistleHolds.release();
        return 0;
    }

    bool blockWhistle(fopAc_ac_c *grass) {
        if (!grass || fopAcM_GetName(grass) != fpcNm_Obj_Yobikusa_e || !sWhistleHolds.active())
            return false;
        const int type = static_cast<daObjYobikusa_c *>(grass)->getType();
        queueGameEvent("game:whistleBlocked", {
                           {"kind", std::string(type == kHawkGrass ? "hawk" : "horse")},
                           {"grass", static_cast<double>(fopAcM_GetID(grass))},
                       });
        return true;
    }

    int playerHoldFarTalk(lua_State *L) {
        sFarTalkHolds.hold(L, "Player.holdFarTalk");
        return 0;
    }

    int playerReleaseFarTalk(lua_State *) {
        sFarTalkHolds.release();
        return 0;
    }

    bool farTalkHeld(f32 distance) {
        return distance > kCloseTalkRange && sFarTalkHolds.active();
    }

    bool farTalkOffered() {
        if (dComIfGp_getDoStatus() != BUTTON_STATUS_SPEAK)
            return false;
        dAttention_c *attention = dComIfGp_getAttention();
        const dAttList_c *offer = attention ? attention->getActionBtnB() : nullptr;
        return offer && offer->mType == fopAc_attn_SPEAK_e && offer->mDistance > kCloseTalkRange;
    }

    int worldHoldAreaEvents(lua_State *L) {
        sAreaEventHolds.hold(L, "World.holdAreaEvents");
        return 0;
    }

    int worldReleaseAreaEvents(lua_State *) {
        sAreaEventHolds.release();
        return 0;
    }

    bool areaEventsHeld() {
        return sAreaEventHolds.active();
    }

    int audioHoldMusic(lua_State *L) {
        sMusicHolds.hold(L, "Audio.holdMusic");
        cr::audio::setMusicHeld(true);
        return 0;
    }

    int audioReleaseMusic(lua_State *) {
        sMusicHolds.release();
        cr::audio::setMusicHeld(sMusicHolds.active());
        return 0;
    }

    HoldManager &HoldManager::instance() {
        static HoldManager sInstance;
        return sInstance;
    }

    void HoldManager::onModUnload(std::string_view modId) {
        sWhistleHolds.dropMod(modId);
        sFarTalkHolds.dropMod(modId);
        sAreaEventHolds.dropMod(modId);
        sMusicHolds.dropMod(modId);
    }

    void HoldManager::onShutdown() {
        sWhistleHolds.clear();
        sFarTalkHolds.clear();
        sAreaEventHolds.clear();
        sMusicHolds.clear();
        cr::audio::setMusicHeld(false);
    }

    void HoldManager::onUpdate() {
        cr::audio::setMusicHeld(sMusicHolds.active());
    }
}
