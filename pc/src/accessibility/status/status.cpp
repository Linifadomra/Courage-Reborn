#include "cr/accessibility/status.hpp"

#ifdef CR_VOICE

#include "cr/accessibility/voice.hpp"
#include "cr/core/config/config.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_obj_iceblock.h"
#include "d/actor/d_a_obj_movebox.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2_info.h"

#include "../places.hpp"
#include "../things.hpp"

#include <SDL3/SDL_scancode.h>
#include <fmt/format.h>
#include <rainfall/input/backend/input_backend.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cr::accessibility::status {
namespace {

using States = std::array<std::string_view, 4>;

constexpr rainfall::input::Binding kOilKey = {rainfall::input::SourceType::Keyboard,
                                              SDL_SCANCODE_F6};
constexpr int kPiecesPerHeart = 5;
constexpr f32 kQuarters = 4.0f;
constexpr std::string_view kSpurs[] = {"0 of 6 spurs", "1 of 6 spurs", "2 of 6 spurs",
                                       "3 of 6 spurs", "4 of 6 spurs", "5 of 6 spurs",
                                       "6 of 6 spurs"};
constexpr std::string_view kWays[] = {"south", "east", "north", "west"};

struct Total {
    u8 first;
    u8 last;
    const char* name;
    int count;
};

bool s_wasKeyDown = false;
fpc_ProcID s_link = fpcM_ERROR_PROCESS_ID_e;
States s_states;
fpc_ProcID s_block = fpcM_ERROR_PROCESS_ID_e;
bool s_isHolding = false;
bool s_isMoving = false;
bool s_wasRiding = false;
std::string s_blockLine;
std::string s_moveLine;
std::string s_names;
std::vector<u8> s_items;
bool s_isCounted = true;
int s_tears = 0;
int s_arrows = 0;

bool isMoving(fopAc_ac_c& block) {
    return fopAcM_GetName(&block) == fpcNm_Obj_IceBlock_e ?
               static_cast<daObjIceBlk_c&>(block).mMode == daObjIceBlk_c::MODE_PROC_WALK_e :
               static_cast<daObjMovebox::Act_c&>(block).field_0x902 == 0;
}

std::string_view wayOf(s16 angle) {
    const s16 seen = Config::input.invert_x ? -angle : angle;
    return kWays[static_cast<u16>(seen + 0x2000) >> 14];
}

void readBlock(daAlink_c& link) {
    const s16 name = daAlink_c::getMoveBGActorName(link.mPolyInfo1, TRUE);
    const bool isPulling = link.mProcID == daAlink_c::PROC_PULL_MOVE;
    const bool isHolding = (name == fpcNm_Obj_Movebox_e || name == fpcNm_Obj_IceBlock_e) &&
                           (isPulling || link.mProcID == daAlink_c::PROC_PUSH_PULL_WAIT ||
                            link.mProcID == daAlink_c::PROC_PUSH_MOVE);
    s16 angle = link.shape_angle.y + (isPulling ? 0x8000 : 0);
    if (!std::exchange(s_isHolding, isHolding) && isHolding) {
        s_block = fopAcM_GetID(dComIfG_Bgsp().GetActorPointer(link.mPolyInfo1));
        s_blockLine = fmt::format("Holding the block, facing {}. ", wayOf(angle));
    }
    fopAc_ac_c* block = fopAcM_SearchByID(s_block);
    const bool wasMoving = std::exchange(s_isMoving, block && isMoving(*block));
    if (s_isMoving && !wasMoving) {
        if (fopAcM_GetName(block) == fpcNm_Obj_IceBlock_e) {
            angle = block->current.angle.y;
        }
        const std::string line = fmt::format("Block moves {}. ", wayOf(angle));
        if (std::exchange(s_moveLine, line) != line || !s_blockLine.starts_with("Block")) {
            voice::say(line, voice::Mode::Interrupt);
        }
        s_blockLine.clear();
    } else if (block && wasMoving && !s_isMoving) {
        const bool isFree = static_cast<dBgS_MoveBgActor*>(block)->mpBgW->ChkPushPullOk();
        s_blockLine += isFree ? "Block stopped. " : "Block in place. ";
    }
}

void readTrack(daAlink_c& link) {
    const bool isRiding = link.getSpinnerActor() && (s_wasRiding || link.checkSpinnerPathMove());
    if (!std::exchange(s_wasRiding, isRiding) && isRiding && Config::accessibility.aiming.value) {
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
        states[3] = kSpurs[dMeter2Info_getHorseLifeCount()];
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

std::string totalOf(u8 item) {
    const Total totals[] = {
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
        return fmt::format("You have {:g} of {} hearts. ", dComIfGs_getLife() / kQuarters,
                           dComIfGs_getMaxLife() / kPiecesPerHeart);
    case dItemNo_LIGHT_DROP_e:
        return fmt::format("You have {} of {} tears. ", countTears(),
                           dComIfGp_getNeedLightDropNum());
    default:
        return "";
    }
}

void sayOil() {
    const int most = dComIfGs_getMaxOil();
    const bool hasLantern = dComIfGs_getItem(SLOT_1, false) == dItemNo_KANTERA_e;
    voice::say(hasLantern ? fmt::format("Lantern oil, {} percent",
                                        (dComIfGs_getOil() * 100 + most - 1) / most) :
                            "You have no lantern",
               voice::Mode::Interrupt);
}

}  // namespace

void pickUp(u8 item) {
    if (!Config::accessibility.status.value) {
        return;
    }
    const int tears = countTears();
    if (item == dItemNo_HEART_e && std::exchange(s_tears, tears) < tears) {
        item = dItemNo_LIGHT_DROP_e;
    }
    s_isCounted = false;
    if (std::ranges::count(s_items, item) != 0) {
        return;
    }
    const char* name = places::itemName(item);
    const bool isReadAloud = Config::accessibility.narration.value && dComIfGp_event_runCheck();
    if (name && !isReadAloud) {
        s_names.append(name).append(". ");
    }
    s_items.push_back(item);
}

void tick() {
    s_tears = countTears();
    const int arrows = std::exchange(s_arrows, dComIfGs_getArrowNum());
    if (!Config::accessibility.status.value) {
        s_link = fpcM_ERROR_PROCESS_ID_e;
        return;
    }
    const bool isKeyDown = rainfall::input::isBindingHeld(kOilKey);
    const bool isKeyPressed = !std::exchange(s_wasKeyDown, isKeyDown) && isKeyDown;
    if (!places::hasControl()) {
        return;
    }
    daAlink_c& link = *daAlink_getAlinkActorClass();
    const States states = readStates(link);
    readBlock(link);
    readTrack(link);
    if (std::exchange(s_link, fopAcM_GetID(&link)) != fopAcM_GetID(&link)) {
        s_states = states;
        s_names.clear();
        s_blockLine.clear();
        s_items.clear();
    }
    if (isKeyPressed) {
        sayOil();
    }
    if (s_arrows > arrows && !dMeter2Info_getMiniGameItemSetFlag()) {
        s_items.push_back(dItemNo_ARROW_1_e);
    }
    const bool isCounted = std::exchange(s_isCounted, true);
    if (!isCounted || (s_items.empty() && states == s_states && s_blockLine.empty()) ||
        voice::isSpeaking())
    {
        return;
    }
    std::string line = std::exchange(s_names, {});
    for (const u8 item : std::exchange(s_items, {})) {
        const std::string total = totalOf(item);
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

#else

namespace cr::accessibility::status {
void pickUp(u8) {}
}  // namespace cr::accessibility::status

#endif
