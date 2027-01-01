#ifdef CR_VOICE

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "cr/mod/hooks.hpp"
#include "cr/utility/log.hpp"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_obj_iceblock.h"
#include "d/actor/d_a_obj_movebox.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2_info.h"

#include "actors.hpp"
#include "places.hpp"

#include <SDL3/SDL_scancode.h>
#include <fmt/format.h>
#include <rainfall/input/backend/input_backend.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

CR_FILENAME_LOGGER();

namespace cr::accessibility::status {
namespace {

using States = std::array<std::string, 4>;

constexpr rainfall::input::Binding kOilKey = {rainfall::input::SourceType::Keyboard,
                                              SDL_SCANCODE_F6};
constexpr int kPiecesPerHeart = 5;
constexpr f32 kQuartersPerHeart = 4.0f;
constexpr std::string_view kCompassNames[] = {"south", "east", "north", "west"};

struct ItemTotal {
    u8 first;
    u8 last;
    const char* name;
    int count;
};

bool s_wasKeyDown = false;
fpc_ProcID s_linkId = fpcM_ERROR_PROCESS_ID_e;
States s_states;
fpc_ProcID s_blockId = fpcM_ERROR_PROCESS_ID_e;
bool s_isHoldingBlock = false;
bool s_isBlockMoving = false;
bool s_wasRidingTrack = false;
std::string s_blockLine;
std::string s_lastMoveLine;
std::string s_itemNames;
std::vector<u8> s_newItems;
bool s_isItemCounted = true;
int s_tearCount = 0;
int s_arrowCount = 0;

std::string_view compassName(s16 angle) {
    const s16 viewAngle = Config::input.invert_x ? -angle : angle;
    return kCompassNames[static_cast<u16>(viewAngle + 0x2000) >> 14];
}

void updateBlock(daAlink_c& link) {
    const s16 name = daAlink_c::getMoveBGActorName(link.mPolyInfo1, TRUE);
    const bool isPulling = link.mProcID == daAlink_c::PROC_PULL_MOVE;
    const bool isHolding = (name == fpcNm_Obj_Movebox_e || name == fpcNm_Obj_IceBlock_e) &&
                           (isPulling || link.mProcID == daAlink_c::PROC_PUSH_PULL_WAIT ||
                            link.mProcID == daAlink_c::PROC_PUSH_MOVE);
    s16 angle = link.shape_angle.y + (isPulling ? 0x8000 : 0);
    if (!std::exchange(s_isHoldingBlock, isHolding) && isHolding) {
        s_blockId = fopAcM_GetID(dComIfG_Bgsp().GetActorPointer(link.mPolyInfo1));
        s_blockLine = fmt::format("Holding the block, facing {}. ", compassName(angle));
    }
    fopAc_ac_c* block = fopAcM_SearchByID(s_blockId);
    const bool isIce = block && fopAcM_GetName(block) == fpcNm_Obj_IceBlock_e;
    const bool isMoving =
        isIce ? static_cast<daObjIceBlk_c*>(block)->mMode == daObjIceBlk_c::MODE_PROC_WALK_e :
                block && static_cast<daObjMovebox::Act_c*>(block)->field_0x902 == 0;
    const bool wasMoving = std::exchange(s_isBlockMoving, isMoving);
    if (s_isBlockMoving && !wasMoving) {
        if (isIce) {
            angle = block->current.angle.y;
        }
        const std::string line = fmt::format("Block moves {}. ", compassName(angle));
        if (std::exchange(s_lastMoveLine, line) != line || !s_blockLine.starts_with("Block")) {
            voice::say(line, voice::Mode::Interrupt);
        }
        s_blockLine.clear();
    } else if (block && wasMoving && !s_isBlockMoving) {
        const bool isFree = static_cast<dBgS_MoveBgActor*>(block)->mpBgW->ChkPushPullOk();
        s_blockLine += isFree ? "Block stopped. " : "Block in place. ";
    }
}

void updateSpinnerTrack(daAlink_c& link) {
    const bool isRiding =
        link.getSpinnerActor() && (s_wasRidingTrack || link.checkSpinnerPathMove());
    if (!std::exchange(s_wasRidingTrack, isRiding) && isRiding &&
        Config::accessibility.aiming.value)
    {
        s_blockLine = "When you hear the sound, press A to jump to another track. ";
    }
}

States readStates(daAlink_c& link) {
    States states = {"Lantern off", "Senses off", "Off the magnet", ""};
    if (link.checkUseKandelaar(0) && dComIfGs_getOil() == 0) {
        states[0] = "Lantern empty";
    } else if (link.checkUseKandelaar(0) &&
               !link.checkNoResetFlg2(daPy_py_c::FLG2_KANDELAAR_LIGHT_OFF))
    {
        states[0] = "Lantern on";
    }
    if (link.checkWolfEyeUp()) {
        states[1] = "Senses on";
    }
    if (link.mProcID == daAlink_c::PROC_MAGNE_BOOTS_FLY) {
        states[2] = "Pulled by the magnet";
    } else if (link.checkMagneBootsOn()) {
        states[2] = "On the magnet";
    }
    if (link.checkHorseRide()) {
        states[3] = fmt::format("{} of 6 spurs", dMeter2Info_getHorseLifeCount());
    }
    return states;
}

int countBombs(u8 kind) {
    int count = 0;
    for (int bag = 0; bag < dSv_player_item_c::BOMB_BAG_MAX; bag++) {
        if (dComIfGs_getItem(SLOT_15 + bag, false) == kind) {
            count += dComIfGs_getBombNum(bag);
        }
    }
    return count;
}

int countTears() {
    const u8 area = dComIfGp_getStartStageDarkArea();
    return area < LIGHT_DROP_STAGE ? dComIfGs_getLightDropNum(area) : 0;
}

std::string itemTotal(u8 item) {
    const ItemTotal totals[] = {
        {dItemNo_GREEN_RUPEE_e, dItemNo_SILVER_RUPEE_e, "rupee", dComIfGs_getRupee()},
        {dItemNo_BOMB_5_e, dItemNo_BOMB_30_e, "bomb", countBombs(dItemNo_NORMAL_BOMB_e)},
        {dItemNo_ARROW_10_e, dItemNo_ARROW_1_e, "arrow", dComIfGs_getArrowNum()},
        {dItemNo_PACHINKO_SHOT_e, dItemNo_PACHINKO_SHOT_e, "seed", dComIfGs_getPachinkoNum()},
        {dItemNo_WATER_BOMB_5_e, dItemNo_WATER_BOMB_30_e, "water bomb",
         countBombs(dItemNo_WATER_BOMB_e)},
        {dItemNo_BOMB_INSECT_5_e, dItemNo_BOMB_INSECT_30_e, "bombling",
         countBombs(dItemNo_POKE_BOMB_e)},
        {dItemNo_SMALL_KEY_e, dItemNo_SMALL_KEY_e, "small key", dComIfGs_getKeyNum()},
        {dItemNo_POU_SPIRIT_e, dItemNo_POU_SPIRIT_e, "Poe soul", dComIfGs_getPohSpiritNum()},
    };
    for (const auto& [first, last, name, count] : totals) {
        if (item >= first && item <= last) {
            return fmt::format("You have {} {}{}. ", count, name, count == 1 ? "" : "s");
        }
    }
    switch (item) {
    case dItemNo_HEART_e:
    case dItemNo_UTAWA_HEART_e:
    case dItemNo_RECOVERY_FAILY_e:
        return fmt::format("You have {:g} of {} hearts. ", dComIfGs_getLife() / kQuartersPerHeart,
                           dComIfGs_getMaxLife() / kPiecesPerHeart);
    case dItemNo_LIGHT_DROP_e:
        return fmt::format("You have {} of {} tears. ", countTears(),
                           dComIfGp_getNeedLightDropNum());
    default:
        return "";
    }
}

void sayOil() {
    const int maxOil = dComIfGs_getMaxOil();
    const bool hasLantern = dComIfGs_getItem(SLOT_1, false) == dItemNo_KANTERA_e;
    voice::say(hasLantern ? fmt::format("Lantern oil, {} percent",
                                        (dComIfGs_getOil() * 100 + maxOil - 1) / maxOil) :
                            "You have no lantern",
               voice::Mode::Interrupt);
}

void onItemGet(AugmentCtx* context, void*) {
    if (context->cancelled || !Config::accessibility.status.value) {
        return;
    }
    u8 item = *static_cast<const u8*>(context->args[0]);
    const int tears = countTears();
    if (item == dItemNo_HEART_e && std::exchange(s_tearCount, tears) < tears) {
        item = dItemNo_LIGHT_DROP_e;
    }
    s_isItemCounted = false;
    if (std::ranges::count(s_newItems, item) != 0) {
        return;
    }
    const char* name = places::itemName(item);
    const bool isReadAloud = Config::accessibility.narration.value && dComIfGp_event_runCheck();
    if (name && !isReadAloud) {
        s_itemNames.append(name).append(". ");
    }
    s_newItems.push_back(item);
}

bool registerItemHook() {
    const auto symbol = mod::hooks::symbolOf("execItemGet");
    if (!symbol || !augment_self_test() ||
        !augment_register(symbol->c_str(), AUGMENT_PHASE_AFTER, onItemGet, nullptr, nullptr))
    {
        LOG_ERROR("item pickups cannot be announced, execItemGet cannot be hooked");
        return false;
    }
    return true;
}

}  // namespace

void tick() {
    s_tearCount = countTears();
    const int arrows = std::exchange(s_arrowCount, dComIfGs_getArrowNum());
    if (!Config::accessibility.status.value) {
        s_linkId = fpcM_ERROR_PROCESS_ID_e;
        return;
    }
    [[maybe_unused]] static const bool s_isItemHookRegistered = registerItemHook();
    const bool isKeyDown = rainfall::input::isBindingHeld(kOilKey);
    const bool isKeyPressed = !std::exchange(s_wasKeyDown, isKeyDown) && isKeyDown;
    if (!places::hasControl()) {
        return;
    }
    daAlink_c& link = *daAlink_getAlinkActorClass();
    const States states = readStates(link);
    updateBlock(link);
    updateSpinnerTrack(link);
    if (std::exchange(s_linkId, fopAcM_GetID(&link)) != fopAcM_GetID(&link)) {
        s_states = states;
        s_itemNames.clear();
        s_blockLine.clear();
        s_newItems.clear();
    }
    if (isKeyPressed) {
        sayOil();
    }
    if (s_arrowCount > arrows && !dMeter2Info_getMiniGameItemSetFlag()) {
        s_newItems.push_back(dItemNo_ARROW_1_e);
    }
    const bool isCounted = std::exchange(s_isItemCounted, true);
    if (!isCounted || (s_newItems.empty() && states == s_states && s_blockLine.empty()) ||
        voice::isSpeaking())
    {
        return;
    }
    std::string line = std::exchange(s_itemNames, {});
    for (const u8 item : std::exchange(s_newItems, {})) {
        const std::string total = itemTotal(item);
        if (line.find(total) == std::string::npos) {
            line += total;
        }
    }
    for (size_t i = 0; i < states.size(); i++) {
        if (states[i] != s_states[i] && !states[i].empty() && !s_states[i].empty()) {
            line.append(states[i]).append(". ");
        }
    }
    s_states = states;
    line += std::exchange(s_blockLine, {});
    voice::say(line, voice::Mode::Queue);
}

}  // namespace cr::accessibility::status

#endif
