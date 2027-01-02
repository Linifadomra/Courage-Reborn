#include "cr/cheats/cheats.hpp"

#include "cr/core/config/config.hpp"

#include "d/d_com_inf_game.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"

// The game queues every gain and loss, and the HUD applies them once per frame.
// Each cheat drops its queue and keeps the saved value at its maximum.
namespace cr::cheats {
    namespace {
        void fillHealth() {
            dComIfGp_clearItemLifeCount();
            dComIfGs_setLife(dComIfGs_getMaxLifeGauge());
        }

        void fillOxygen() {
            if (!dComIfGp_getOxygenShowFlag()) {
                return;
            }
            dComIfGp_clearOxygenCount();
            dComIfGp_setOxygen(dComIfGp_getMaxOxygen());
        }

        void fillRupees() {
            dComIfGp_clearItemRupeeCount();
            dComIfGs_setRupee(dComIfGs_getRupeeMax());
        }

        void fillOil() {
            // The slot is empty while the monkey in Faron Woods has the lantern
            if (dComIfGs_getItem(SLOT_1, false) != dItemNo_KANTERA_e) {
                return;
            }
            dComIfGp_clearItemOilCount();
            dComIfGs_setOil(dComIfGs_getMaxOil());
        }

        void fillArrows() {
            if (dComIfGs_getItem(SLOT_4, false) == dItemNo_NONE_e) {
                return;
            }
            dComIfGp_clearItemArrowNumCount();
            dComIfGs_setArrowNum(dComIfGs_getArrowMax());
        }

        void fillBombs() {
            for (int bag = 0; bag < dSv_player_item_c::BOMB_BAG_MAX; bag++) {
                const u8 bombMax = dComIfGs_getBombMax(dComIfGs_getItem(SLOT_15 + bag, false));
                // A bag at zero is being emptied or refilled by the game, for example when selling bombs
                if (bombMax == 0 || dComIfGs_getBombNum(bag) == 0) {
                    continue;
                }
                dComIfGp_clearItemBombNumCount(bag);
                dComIfGs_setBombNum(bag, bombMax);
            }
        }

        void fillSeeds() {
            if (dComIfGs_getItem(SLOT_23, false) != dItemNo_PACHINKO_e) {
                return;
            }
            dComIfGp_clearItemPachinkoNumCount();
            dComIfGs_setPachinkoNum(dComIfGs_getPachinkoMax());
        }

        constexpr u8 kAllPoes = 60;
        constexpr int kRevivedCatFlag = 457;

        // The title screen has its own scene, and its save data is thrown away
        bool inPlay() {
            return fpcM_SearchByName(fpcNm_PLAY_SCENE_e) != nullptr && dComIfGp_getPlayer(0) != nullptr;
        }

        bool hasAllInsects() {
            for (int item = dItemNo_M_BEETLE_e; item <= dItemNo_F_MAYFLY_e; item++) {
                if (!dComIfGs_isItemFirstBit(item)) {
                    return false;
                }
            }
            return true;
        }

        const char *status(bool collected) {
            if (!inPlay()) {
                return "In Game Only";
            }
            return collected ? "Collected" : "Collect";
        }
    }

    void collectInsects() {
        if (!inPlay()) {
            return;
        }
        // Caught, but not given to Agitha, so that she still hands out her rewards
        for (int item = dItemNo_M_BEETLE_e; item <= dItemNo_F_MAYFLY_e; item++) {
            dComIfGs_onItemFirstBit(item);
        }
    }

    void collectPoes() {
        if (!inPlay()) {
            return;
        }
        if (dComIfGs_getPohSpiritNum() < kAllPoes) {
            dComIfGs_setPohSpiritNum(kAllPoes);
        }
        // The game only revives Jovani's cat when the count lands exactly on 20
        dComIfGs_onEventBit(dSv_event_flag_c::saveBitLabels[kRevivedCatFlag]);
    }

    const char *insectsStatus() {
        return status(hasAllInsects());
    }

    const char *poesStatus() {
        return status(dComIfGs_getPohSpiritNum() >= kAllPoes);
    }

    void update() {
        const CheatsConfig &cheats = Config::cheats;
        if (cheats.infinite_health.value) {
            fillHealth();
        }
        if (cheats.infinite_oxygen.value) {
            fillOxygen();
        }
        if (cheats.infinite_rupees.value) {
            fillRupees();
        }
        if (cheats.infinite_oil.value) {
            fillOil();
        }
        if (cheats.infinite_arrows.value) {
            fillArrows();
        }
        if (cheats.infinite_bombs.value) {
            fillBombs();
        }
        if (cheats.infinite_seeds.value) {
            fillSeeds();
        }
    }
}
