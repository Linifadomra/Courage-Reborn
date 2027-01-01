#include "actors.hpp"

#include "d/d_com_inf_game.h"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_b_bq.h"
#include "d/actor/d_a_b_mgn.h"
#include "d/actor/d_a_bg_obj.h"
#include "d/actor/d_a_e_bee.h"
#include "d/actor/d_a_e_df.h"
#include "d/actor/d_a_e_gb.h"
#include "d/actor/d_a_e_rd.h"
#include "d/actor/d_a_itembase.h"
#include "d/actor/d_a_npc_kolinb.h"
#include "d/actor/d_a_obj_bemos.h"
#include "d/actor/d_a_obj_bky_rock.h"
#include "d/actor/d_a_obj_drop.h"
#include "d/actor/d_a_obj_iceblock.h"
#include "d/actor/d_a_obj_key.h"
#include "d/actor/d_a_obj_keyhole.h"
#include "d/actor/d_a_obj_lv2Candle.h"
#include "d/actor/d_a_obj_lv6bemos2.h"
#include "d/actor/d_a_obj_poTbox.h"
#include "d/actor/d_a_obj_stone.h"
#include "d/actor/d_a_obj_swpush.h"
#include "d/actor/d_a_swhit0.h"
#include "d/actor/d_a_tbox.h"
#include "d/actor/d_a_tbox2.h"
#include "d/d_bg_s_movebg_actor.h"
#include "d/d_bg_w.h"
#include "d/d_bomb.h"
#include "d/d_item.h"
#include "d/d_item_data.h"
#include "f_pc/f_pc_name.h"

#include "places.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace cr::accessibility::places {
namespace {

constexpr u8 kRalisInBed = 2;
constexpr u16 kChestHidden = 0x41;
constexpr u32 kTargetFlags = fopAc_AttnFlags_LOCK | fopAc_AttnFlags_ACTION;

constexpr ActorInfo kActors[] = {
    {Cue::Enemy, "Armos", {fpcNm_E_AI_e}},
    {Cue::Enemy, "Keese", {fpcNm_E_BA_e}},
    {Cue::Enemy, "Bees", {fpcNm_E_BEE_e}},
    {Cue::Enemy, "Bomb fish", {fpcNm_E_BG_e, fpcNm_E_OctBg_e}},
    {Cue::Enemy, "Bomb insect", {fpcNm_E_BI_e}},
    {Cue::Enemy, "Stalkin", {fpcNm_E_BS_e}},
    {Cue::Enemy, "Bubble", {fpcNm_E_BU_e}},
    {Cue::Enemy, "Bombskit", {fpcNm_E_CR_e}},
    {Cue::Enemy, "Deku Baba", {fpcNm_E_DB_e}},
    {Cue::Enemy, "Dodongo", {fpcNm_E_DD_e}},
    {Cue::Enemy, "Deku Like", {fpcNm_E_DF_e}},
    {Cue::Enemy, "Bari", {fpcNm_E_DK_e}},
    {Cue::Enemy, "Lizalfos", {fpcNm_E_DN_e}},
    {Cue::Enemy, "Deku Toad", {fpcNm_E_DT_e}},
    {Cue::Enemy, "Freezard", {fpcNm_E_FB_e}},
    {Cue::Enemy, "Phantom rider", {fpcNm_E_FK_e}},
    {Cue::Enemy, "Fyrus", {fpcNm_E_FM_e}},
    {Cue::Enemy, "Puppet", {fpcNm_E_FS_e}},
    {Cue::Enemy, "Mini Freezard", {fpcNm_E_FZ_e}},
    {Cue::Enemy, "Big Baba", {fpcNm_E_GB_e}},
    {Cue::Enemy, "Guay", {fpcNm_E_GE_e}},
    {Cue::Enemy, "Gibdo", {fpcNm_E_GI_e}},
    {Cue::Enemy, "Baby Gohma", {fpcNm_E_GM_e}},
    {Cue::Enemy, "Dangoro", {fpcNm_E_GOB_e}},
    {Cue::Enemy, "Hebi Baba", {fpcNm_E_HB_e}},
    {Cue::Enemy, "Torch Slug", {fpcNm_E_HM_e}},
    {Cue::Enemy, "Poe", {fpcNm_E_HP_e, fpcNm_E_PO_e}},
    {Cue::Enemy, "Puppet Zelda", {fpcNm_E_HZELDA_e}},
    {Cue::Enemy, "Tile Worm", {fpcNm_E_HZ_e}},
    {Cue::Enemy, "Armos Titan", {fpcNm_E_IS_e}},
    {Cue::Enemy, "Young Gohma", {fpcNm_E_KG_e}},
    {Cue::Enemy, "Chilfos", {fpcNm_E_KK_e}},
    {Cue::Enemy, "Kargarok", {fpcNm_E_KR_e}},
    {Cue::Enemy, "Ook", {fpcNm_E_MB_e, fpcNm_E_MK_e}},
    {Cue::Enemy, "Dynalfos", {fpcNm_E_MF_e}},
    {Cue::Enemy, "Helmasaur", {fpcNm_E_MM_e}},
    {Cue::Enemy, "Rat", {fpcNm_E_MS_e}},
    {Cue::Enemy, "Ghoul Rat", {fpcNm_E_NZ_e}},
    {Cue::Enemy, "Bokoblin", {fpcNm_E_OC_e}},
    {Cue::Enemy, "Toado", {fpcNm_E_OT_e}},
    {Cue::Enemy, "Peahat", {fpcNm_E_PH_e}},
    {Cue::Enemy, "Skull Kid", {fpcNm_E_PM_e}},
    {Cue::Enemy, "Phantom Zant", {fpcNm_E_PZ_e}},
    {Cue::Enemy, "Leever", {fpcNm_E_RB_e}},
    {Cue::Enemy, "Bulblin", {fpcNm_E_RD_e}},
    {Cue::Enemy, "King Bulblin", {fpcNm_E_RDB_e}},
    {Cue::Enemy, "Shadow Bulblin", {fpcNm_E_RDY_e}},
    {Cue::Enemy, "Shadow Beast", {fpcNm_E_S1_e}},
    {Cue::Enemy, "Shell Blade", {fpcNm_E_SB_e}},
    {Cue::Enemy, "Stalfos", {fpcNm_E_SF_e}},
    {Cue::Enemy, "Skullfish", {fpcNm_E_SG_e}},
    {Cue::Enemy, "Stalhound", {fpcNm_E_SH_e}},
    {Cue::Enemy, "Chu Worm", {fpcNm_E_SM_e}},
    {Cue::Enemy, "Chuchu", {fpcNm_E_SM2_e}},
    {Cue::Enemy, "Skulltula", {fpcNm_E_ST_e}},
    {Cue::Enemy, "Moldorm", {fpcNm_E_SW_e}},
    {Cue::Enemy, "Darkhammer", {fpcNm_E_TH_e}},
    {Cue::Enemy, "Water Toadpoli", {fpcNm_E_TK_e}},
    {Cue::Enemy, "Fire Toadpoli", {fpcNm_E_TK2_e}},
    {Cue::Enemy, "Tektite", {fpcNm_E_TT_e}},
    {Cue::Enemy, "Death Sword", {fpcNm_E_VT_e}},
    {Cue::Enemy, "Bullbo", {fpcNm_E_WB_e}},
    {Cue::Enemy, "Wall Skulltula", {fpcNm_E_WS_e}},
    {Cue::Enemy, "White Wolfos", {fpcNm_E_WW_e}},
    {Cue::Enemy, "Twilight Kargarok", {fpcNm_E_YC_e, fpcNm_E_YR_e}},
    {Cue::Enemy, "Twilight Deku Baba", {fpcNm_E_YD_e}},
    {Cue::Enemy, "Twilight vermin", {fpcNm_E_YG_e}},
    {Cue::Enemy, "Twilight Hebi Baba", {fpcNm_E_YH_e}},
    {Cue::Enemy, "Shadow Keese", {fpcNm_E_YK_e}},
    {Cue::Enemy, "Shadow Insect", {fpcNm_E_YM_e}},
    {Cue::Enemy, "Twilit Bloat", {fpcNm_E_YMB_e}},
    {Cue::Enemy, "Zant's Hand", {fpcNm_E_ZH_e}},
    {Cue::Enemy, "Zant Mask", {fpcNm_E_ZM_e}},
    {Cue::Enemy, "Staltroop", {fpcNm_E_ZS_e}},
    {Cue::Enemy, "Diababa", {fpcNm_B_BQ_e}},
    {Cue::Enemy, "Baba head", {fpcNm_B_BH_e}},
    {Cue::Enemy, "Morpheel", {fpcNm_B_OB_e}},
    {Cue::Enemy, "Stallord", {fpcNm_B_DS_e}},
    {Cue::Enemy, "Argorok", {fpcNm_B_DR_e}},
    {Cue::Enemy, "Aeralfos", {fpcNm_B_GG_e}},
    {Cue::Enemy, "Armogohma", {fpcNm_B_GM_e}},
    {Cue::Enemy, "Ganondorf", {fpcNm_B_GND_e}},
    {Cue::Enemy, "Ganon", {fpcNm_B_MGN_e}},
    {Cue::Enemy, "Darknut", {fpcNm_B_TN_e}},
    {Cue::Enemy, "Blizzeta", {fpcNm_B_YO_e}},
    {Cue::Enemy, "Zant", {fpcNm_B_ZANT_e}},
    {Cue::Enemy, "Beamos", {fpcNm_Obj_Bemos_e, fpcNm_Obj_Lv6bemos_e, fpcNm_Obj_Lv6bemos2_e}},
    {Cue::Person, "Fado", {fpcNm_NPC_ARU_e}},
    {Cue::Person, "Ashei", {fpcNm_NPC_ASH_e, fpcNm_NPC_ASHB_e}},
    {Cue::Person, "Barnes", {fpcNm_NPC_BANS_e}},
    {Cue::Person, "Beth", {fpcNm_NPC_BESU_e, fpcNm_NPC_PACHI_BESU_e}},
    {Cue::Person, "Mayor Bo", {fpcNm_NPC_BOU_e, fpcNm_NPC_BOU_S_e}},
    {Cue::Person, "Townsperson", {fpcNm_NPC_CD3_e, fpcNm_NPC_CHAT_e}},
    {Cue::Person, "Purlo", {fpcNm_NPC_CHIN_e}},
    {Cue::Person, "Chudley", {fpcNm_NPC_CLERKA_e}},
    {Cue::Person, "Malver", {fpcNm_NPC_CLERKB_e}},
    {Cue::Person, "Oocca shopkeeper", {fpcNm_NPC_CLERKT_e}},
    {Cue::Person, "Doctor Borville", {fpcNm_NPC_DOC_e}},
    {Cue::Person, "Doorman", {fpcNm_NPC_DOORBOY_e}},
    {Cue::Person, "Soldier", {fpcNm_NPC_DRSOL_e, fpcNm_NPC_SOLA_e, fpcNm_NPC_SOLDIERa_e}},
    {Cue::Person, "Great Fairy", {fpcNm_NPC_FAIRY_e, fpcNm_NPC_FAIRY_SEIREI_e}},
    {Cue::Person, "Ganondorf", {fpcNm_NPC_GND_e}},
    {Cue::Person, "Goron", {fpcNm_NPC_GRA_e}},
    {Cue::Person, "Goron child", {fpcNm_NPC_GRC_e}},
    {Cue::Person, "Gor Coron", {fpcNm_NPC_GRD_e}},
    {Cue::Person, "Goron shopkeeper", {fpcNm_NPC_GRM_e, fpcNm_NPC_GRMC_e}},
    {Cue::Person, "Gor Ebizo", {fpcNm_NPC_GRO_e}},
    {Cue::Person, "Gor Liggs", {fpcNm_NPC_GRR_e}},
    {Cue::Person, "Gor Amoto", {fpcNm_NPC_GRS_e}},
    {Cue::Person, "Darbus", {fpcNm_NPC_GRZ_e}},
    {Cue::Person, "Golden Wolf", {fpcNm_NPC_GWOLF_e}},
    {Cue::Person, "Hanch", {fpcNm_NPC_HANJO_e}},
    {Cue::Person, "Hena", {fpcNm_NPC_HENNA_e}},
    {Cue::Person, "Iza", {fpcNm_NPC_HOZ_e}},
    {Cue::Person, "Impaz", {fpcNm_NPC_IMPAL_e}},
    {Cue::Person, "Agitha", {fpcNm_NPC_INS_e}},
    {Cue::Person, "Jaggle", {fpcNm_NPC_JAGAR_e}},
    {Cue::Person, "Scarecrow", {fpcNm_NPC_KAKASHI_e}},
    {Cue::Person, "Hannah", {fpcNm_NPC_KASIHANA_e}},
    {Cue::Person, "Kili", {fpcNm_NPC_KASIKYU_e}},
    {Cue::Person, "Misha", {fpcNm_NPC_KASIMICH_e}},
    {Cue::Person, "Coro", {fpcNm_NPC_KKRI_e}},
    {Cue::Person, "Hero's Shade", {fpcNm_NPC_KN_e}},
    {Cue::Person, "Sage", {fpcNm_NPC_KNJ_e}},
    {Cue::Person, "Colin", {fpcNm_NPC_KOLIN_e, fpcNm_NPC_KOLINB_e}},
    {Cue::Person, "Monkey", {fpcNm_NPC_KS_e, fpcNm_NPC_SARU_e}},
    {Cue::Person, "Pergie", {fpcNm_NPC_KYURY_e}},
    {Cue::Person, "Renado", {fpcNm_NPC_LEN_e}},
    {Cue::Person, "Luda", {fpcNm_NPC_LUD_e}},
    {Cue::Person, "Malo", {fpcNm_NPC_MARO_e, fpcNm_NPC_PACHI_MARO_e}},
    {Cue::Person, "Midna", {fpcNm_NPC_MIDP_e}},
    {Cue::Person, "Rusl", {fpcNm_NPC_MOI_e, fpcNm_NPC_MOIR_e}},
    {Cue::Person, "Postman", {fpcNm_NPC_POST_e}},
    {Cue::Person, "Jovani", {fpcNm_NPC_POUYA_e}},
    {Cue::Person, "Charlo", {fpcNm_NPC_PRAYER_e}},
    {Cue::Person, "Falbi", {fpcNm_NPC_RACA_e}},
    {Cue::Person, "Auru", {fpcNm_NPC_RAFREL_e}},
    {Cue::Person, "Sera", {fpcNm_NPC_SEIRA_e, fpcNm_NPC_SERA2_e}},
    {Cue::Person, "Light spirit", {fpcNm_NPC_SEIREI_e}},
    {Cue::Person, "Shad", {fpcNm_NPC_SHAD_e}},
    {Cue::Person, "Fanadi", {fpcNm_NPC_SHAMAN_e}},
    {Cue::Person, "Soal", {fpcNm_NPC_SHOE_e}},
    {Cue::Person, "Talo", {fpcNm_NPC_TARO_e, fpcNm_NPC_PACHI_TARO_e}},
    {Cue::Person, "Telma", {fpcNm_NPC_THE_e, fpcNm_NPC_THEB_e}},
    {Cue::Person, "Ooccoo Junior", {fpcNm_NPC_TKC_e}},
    {Cue::Person, "Oocca", {fpcNm_NPC_TKJ_e, fpcNm_NPC_TKJ2_e}},
    {Cue::Person, "Ooccoo", {fpcNm_NPC_TKS_e}},
    {Cue::Person, "Fyer", {fpcNm_NPC_TOBY_e}},
    {Cue::Person, "Uli", {fpcNm_NPC_URI_e}},
    {Cue::Person, "Wrestler", {fpcNm_NPC_WRESTLER_e}},
    {Cue::Person, "Ilia", {fpcNm_NPC_YELIA_e}},
    {Cue::Person, "Yeto", {fpcNm_NPC_YKM_e}},
    {Cue::Person, "Yeta", {fpcNm_NPC_YKW_e}},
    {Cue::Person, "Zant", {fpcNm_NPC_ZANT_e}},
    {Cue::Person, "Zelda", {fpcNm_NPC_ZELR_e, fpcNm_NPC_ZELRO_e, fpcNm_NPC_ZELDA_e}},
    {Cue::Person, "Zora", {fpcNm_NPC_ZRA_e}},
    {Cue::Person, "Prince Ralis", {fpcNm_NPC_ZRC_e}},
    {Cue::Person, "Queen Rutela", {fpcNm_NPC_ZRZ_e}},
    {Cue::Person, "Louise the cat", {fpcNm_PERU_e}},
    {Cue::Person, "Trill", {fpcNm_MYNA_e}},
    {Cue::Person, "Plumm", {fpcNm_MYNA2_e}},
    {Cue::Epona, "Epona", {fpcNm_HORSE_e}},
    {Cue::Chest, "Chest", {fpcNm_TBOX_e, fpcNm_TBOX2_e, fpcNm_Obj_poTbox_e}},
    {Cue::Item, "Item", {fpcNm_ITEM_e}},
    {Cue::Item, "Heart piece", {fpcNm_Obj_LifeContainer_e}},
    {Cue::Item, "Small key", {fpcNm_Obj_SmallKey_e}},
    {Cue::Item, "Key", {fpcNm_OBJ_KEY_e}},
    {Cue::Item, "Tear of light", {fpcNm_Obj_Drop_e}},
    {Cue::Eye, "Crystal switch", {fpcNm_SWHIT0_e}},
    {Cue::Switch, "Floor switch", {fpcNm_Obj_Swpush_e, fpcNm_Obj_Swpush2_e, fpcNm_Obj_Swpush5_e}},
    {Cue::Switch, "Turning switch", {fpcNm_Obj_SwTurn_e, fpcNm_Obj_Lv6SwTurn_e}},
    {Cue::Switch, "Heavy switch", {fpcNm_Obj_HeavySw_e}},
    {Cue::Switch, "Chain switch", {fpcNm_Obj_SwChain_e}},
    {Cue::Switch, "Hanging switch", {fpcNm_Obj_SwHang_e}},
    {Cue::Switch, "Spinner switch", {fpcNm_Obj_SwSpinner_e}},
    {Cue::Switch, "Propeller switch", {fpcNm_Obj_Swpropeller_e}},
    {Cue::Switch, "Light switch", {fpcNm_Obj_SwLight_e}},
    {Cue::Switch,
     "Ball switch",
     {fpcNm_Obj_SwBallA_e, fpcNm_Obj_SwBallB_e, fpcNm_Obj_SwBallC_e, fpcNm_SwBall_e,
      fpcNm_SwLBall_e}},
    {Cue::Switch, "Keyhole", {fpcNm_OBJ_KEYHOLE_e}},
    {Cue::Switch,
     "Torch",
     {fpcNm_Obj_FireWood_e, fpcNm_Obj_FireWood2_e, fpcNm_Obj_Lv1Cdl00_e, fpcNm_Obj_Lv2Candle_e}},
    {Cue::Door,
     "Door",
     {fpcNm_DOOR20_e,           fpcNm_KNOB20_e,           fpcNm_PushDoor_e,
      fpcNm_SPIRAL_DOOR_e,      fpcNm_DBDOOR_e,           fpcNm_DSHUTTER_e,
      fpcNm_Obj_BkDoor_e,       fpcNm_Obj_CatDoor_e,      fpcNm_Obj_Cdoor_e,
      fpcNm_Obj_Cowdoor_e,      fpcNm_OBJ_NDOOR_e,        fpcNm_Obj_PushDoor_e,
      fpcNm_OBJ_SEKIDOOR_e,     fpcNm_Obj_SM_DOOR_e,      fpcNm_Obj_SmgDoor_e,
      fpcNm_Obj_TDoor_e,        fpcNm_OBJ_UDOOR_e,        fpcNm_Obj_ZDoor_e,
      fpcNm_Obj_Kshutter_e,     fpcNm_Obj_AmiShutter_e,   fpcNm_Obj_BoomShutter_e,
      fpcNm_Obj_Lv4EdShutter_e, fpcNm_Obj_Lv9SwShutter_e, fpcNm_Obj_SwallShutter_e}},
    {Cue::Door,
     "Boss door",
     {fpcNm_BOSS_DOOR_e, fpcNm_L1BOSS_DOOR_e, fpcNm_L5BOSS_DOOR_e, fpcNm_L1MBOSS_DOOR_e}},
    {Cue::Animal, "Goat", {fpcNm_COW_e}},
    {Cue::Animal, "Dog", {fpcNm_DO_e}},
    {Cue::Animal, "Cucco", {fpcNm_NI_e}},
    {Cue::Animal, "Frog", {fpcNm_FR_e}},
    {Cue::Animal, "Cat", {fpcNm_NPC_NE_e}},
    {Cue::Animal, "Squirrel", {fpcNm_SQ_e, fpcNm_NPC_SQ_e}},
    {Cue::Obstacle, "Block", {fpcNm_Obj_Movebox_e}},
    {Cue::Obstacle, "Ice block", {fpcNm_Obj_IceBlock_e}},
    {Cue::Obstacle, "Breakable wall", {fpcNm_BG_OBJ_e}, "Breakable wall broken"},
    {Cue::Obstacle, "Boulder", {fpcNm_Obj_Stone_e, fpcNm_Obj_GraRock_e}, "Boulder broken"},
    {Cue::Obstacle, "Hanging rock", {fpcNm_Obj_SyRock_e}, "Hanging rock broken", 1500.0f},
    {Cue::Obstacle, "Wooden fence", {fpcNm_Obj_TaFence_e}, "Wooden fence broken"},
    {Cue::Obstacle, "Weak floor", {fpcNm_Obj_Lv5FBoard_e}, "Weak floor broken"},
    {Cue::Obstacle, "Rock wall", {fpcNm_BkyRock_e}, "Rock wall broken"},
};

constexpr std::pair<int, const char*> kItemNames[] = {
    {dItemNo_HEART_e, "Heart"},
    {dItemNo_TRIPLE_HEART_e, "Three hearts"},
    {dItemNo_KAKERA_HEART_e, "Piece of heart"},
    {dItemNo_UTAWA_HEART_e, "Heart container"},
    {dItemNo_GREEN_RUPEE_e, "Green rupee"},
    {dItemNo_BLUE_RUPEE_e, "Blue rupee"},
    {dItemNo_YELLOW_RUPEE_e, "Yellow rupee"},
    {dItemNo_RED_RUPEE_e, "Red rupee"},
    {dItemNo_PURPLE_RUPEE_e, "Purple rupee"},
    {dItemNo_ORANGE_RUPEE_e, "Orange rupee"},
    {dItemNo_SILVER_RUPEE_e, "Silver rupee"},
    {dItemNo_ARROW_1_e, "1 arrow"},
    {dItemNo_ARROW_10_e, "10 arrows"},
    {dItemNo_ARROW_20_e, "20 arrows"},
    {dItemNo_ARROW_30_e, "30 arrows"},
    {dItemNo_PACHINKO_SHOT_e, "50 seeds"},
    {dItemNo_BOMB_5_e, "5 bombs"},
    {dItemNo_BOMB_10_e, "10 bombs"},
    {dItemNo_BOMB_20_e, "20 bombs"},
    {dItemNo_BOMB_30_e, "30 bombs"},
    {dItemNo_WATER_BOMB_5_e, "5 water bombs"},
    {dItemNo_WATER_BOMB_10_e, "10 water bombs"},
    {dItemNo_WATER_BOMB_20_e, "15 water bombs"},
    {dItemNo_WATER_BOMB_30_e, "3 water bombs"},
    {dItemNo_BOMB_INSECT_5_e, "5 bomblings"},
    {dItemNo_BOMB_INSECT_10_e, "10 bomblings"},
    {dItemNo_BOMB_INSECT_20_e, "3 bomblings"},
    {dItemNo_RECOVERY_FAILY_e, "Fairy"},
    {dItemNo_SMALL_KEY_e, "Small key"},
    {dItemNo_LIGHT_DROP_e, "Tear of light"},
};

constexpr auto kActorsByProc = [] {
    std::array<const ActorInfo*, fpcNm_MAX_NUM> actors{};
    for (const ActorInfo& info : kActors) {
        for (const s16 proc : info.procs) {
            actors[proc] = &info;
        }
    }
    return actors;
}();

bool isClosed(const daTbox2_c& chest);

template <u8 daTbox2_c::* Action, bool daTbox2_c::* IsHidden>
struct ChestReader {
    friend bool isClosed(const daTbox2_c& chest) {
        return !(chest.*IsHidden) && chest.*Action != daTbox2_c::ACTION_WAIT_e;
    }
};

template struct ChestReader<&daTbox2_c::mAction, &daTbox2_c::mNoDraw>;

int getSwitchNo(fopAc_ac_c& actor) {
    return fopAcM_GetParamBit(&actor, 0, 8);
}

bool isLit(fopAc_ac_c& torch) {
    if (fopAcM_GetName(&torch) == fpcNm_Obj_Lv2Candle_e) {
        return static_cast<daLv2Candle_c&>(torch).isSwitch();
    }
    const bool isOn = fopAcM_isSwitch(&torch, getSwitchNo(torch));
    const u8 type = fopAcM_GetParamBit(&torch, 8, 8);
    const bool hasType = fopAcM_GetName(&torch) != fpcNm_Obj_FireWood_e;
    return isOn != (hasType && type != 0 && type != 0xFF);
}

bool isFrozen(daObjIceBlk_c& block) {
    return block.getSwbit2() != 0xFF && !fopAcM_isSwitch(&block, block.getSwbit2());
}

bool isOpen(e_gb_class& plant) {
    return plant.flowerAction == 3 && plant.flowerMode != 0;
}

bool hasBomb() {
    fopAc_ac_c* held = fopAcM_SearchByID(daAlink_getAlinkActorClass()->getGrabActorID());
    return held && dBomb_c::checkBombActor(held);
}

}  // namespace

const ActorInfo* findActorInfo(fopAc_ac_c& actor) {
    return kActorsByProc[fopAcM_GetName(&actor)];
}

const char* itemName(int number) {
    const auto* item = std::ranges::find(kItemNames, number, &std::pair<int, const char*>::first);
    return item != std::end(kItemNames) ? item->second : nullptr;
}

const char* actorName(fopAc_ac_c& actor, const ActorInfo& info) {
    switch (fopAcM_GetName(&actor)) {
    case fpcNm_E_RD_e:
        return reinterpret_cast<e_rd_class&>(actor).actor_set != 0 ? "King Bulblin" : info.name;
    case fpcNm_NPC_KOLINB_e:
        return static_cast<daNpc_Kolinb_c&>(actor).getType() == kRalisInBed ? "Prince Ralis" :
                                                                              info.name;
    case fpcNm_ITEM_e:
    case fpcNm_Obj_LifeContainer_e: {
        const char* name = itemName(static_cast<daItemBase_c&>(actor).getItemNo());
        return name ? name : info.name;
    }
    case fpcNm_E_DF_e:
        return hasBomb() && static_cast<daE_DF_c&>(actor).mEatObjType != daE_DF_c::EAT_TYPE_BOMB ?
                   "Deku Like, mouth open" :
                   info.name;
    case fpcNm_E_GB_e:
        return hasBomb() && isOpen(reinterpret_cast<e_gb_class&>(actor)) ? "Big Baba, mouth open" :
                                                                           info.name;
    case fpcNm_Obj_FireWood_e:
    case fpcNm_Obj_FireWood2_e:
    case fpcNm_Obj_Lv1Cdl00_e:
    case fpcNm_Obj_Lv2Candle_e:
        return isLit(actor) ? "Lit torch" : info.name;
    case fpcNm_Obj_IceBlock_e:
        return isFrozen(static_cast<daObjIceBlk_c&>(actor)) ? "Block frozen in ice" : info.name;
    case fpcNm_Obj_Swpropeller_e:
        return isInBoomerangRange(actor) ? "Propeller switch in reach" : info.name;
    default:
        return info.name;
    }
}

bool isInBoomerangRange(fopAc_ac_c& actor) {
    daAlink_c& link = *daAlink_getAlinkActorClass();
    if (fopAcM_GetName(&actor) != fpcNm_Obj_Swpropeller_e || daPy_py_c::checkNowWolf() ||
        !checkItemGet(dItemNo_BOOMERANG_e, TRUE) ||
        link.eyePos.abs(actor.eyePos) > link.getBoomLockMax())
    {
        return false;
    }
    link.mBoomerangLinChk.Set(&link.eyePos, &actor.eyePos, &actor);
    return !dComIfG_Bgsp().LineCross(&link.mBoomerangLinChk);
}

bool isInactive(fopAc_ac_c& actor, const ActorInfo& info) {
    if (fpcM_IsCreating(fopAcM_GetID(&actor))) {
        return true;
    }
    switch (fopAcM_GetName(&actor)) {
    case fpcNm_B_DR_e:
    case fpcNm_B_DS_e:
    case fpcNm_B_YO_e:
    case fpcNm_E_FK_e:
    case fpcNm_E_VT_e:
        return actor.health <= 0 || dComIfGs_isStageBossEnemy();
    case fpcNm_B_GM_e:
    case fpcNm_B_OB_e:
    case fpcNm_E_FM_e:
        return dComIfGs_isStageBossEnemy();
    case fpcNm_E_HP_e:
    case fpcNm_E_PO_e: {
        const bool isShown = actor.attention_info.distances[fopAc_attn_BATTLE_e] != 0;
        const bool isDown = static_cast<fopEn_enemy_c&>(actor).checkDownFlg();
        return !isShown || (actor.health <= 0 && !isDown);
    }
    case fpcNm_E_GB_e:
        return (actor.attention_info.flags & kTargetFlags) == 0 &&
               !isOpen(reinterpret_cast<e_gb_class&>(actor));
    case fpcNm_E_WB_e:
        return daAlink_getAlinkActorClass()->checkBoarRideOwn(&actor);
    case fpcNm_HORSE_e:
        return daAlink_getAlinkActorClass()->checkHorseRide();
    case fpcNm_B_MGN_e:
        return !static_cast<daB_MGN_c&>(actor).isAppear();
    case fpcNm_B_BQ_e:
        return static_cast<b_bq_class&>(actor).mDisableDraw != 0;
    case fpcNm_Obj_Bemos_e:
        return fopAcM_isSwitch(&actor, static_cast<daObjBm_c&>(actor).getSwNo2());
    case fpcNm_Obj_Lv6bemos2_e:
        return fopAcM_isSwitch(&actor, static_cast<daObjLv6Bm_c&>(actor).getSwNo2());
    case fpcNm_NPC_KOLINB_e: {
        daNpc_Kolinb_c& person = static_cast<daNpc_Kolinb_c&>(actor);
        return person.checkHide() || person.mNoDraw;
    }
    case fpcNm_E_BEE_e: {
        const auto& bees = static_cast<e_bee_class&>(actor);
        return std::none_of(bees.mBees, bees.mBees + bees.mNumBees,
                            [](const bee_s& bee) { return bee.mAction == bee_s::ACT_FLY; });
    }
    case fpcNm_Obj_FireWood_e:
    case fpcNm_Obj_FireWood2_e:
    case fpcNm_Obj_Lv1Cdl00_e:
    case fpcNm_Obj_Lv2Candle_e:
        return getSwitchNo(actor) == 0xFF;
    case fpcNm_Obj_Movebox_e:
        return !static_cast<dBgS_MoveBgActor&>(actor).mpBgW->ChkPushPullOk();
    case fpcNm_Obj_IceBlock_e: {
        auto& block = static_cast<daObjIceBlk_c&>(actor);
        return !block.mpBgW->ChkPushPullOk() && !isFrozen(block);
    }
    case fpcNm_BG_OBJ_e: {
        auto& wall = static_cast<daBgObj_c&>(actor);
        return wall.mAction != 0 || !wall.checkDestroy();
    }
    case fpcNm_Obj_Stone_e:
        return static_cast<daObjStone_c&>(actor).getType() != OBJ_STONE_TYPE_BIG;
    case fpcNm_Obj_HeavySw_e:
    case fpcNm_Obj_Swpush5_e:
    case fpcNm_Obj_SyRock_e:
    case fpcNm_Obj_TaFence_e:
    case fpcNm_Obj_Lv5FBoard_e:
        return fopAcM_isSwitch(&actor, getSwitchNo(actor));
    case fpcNm_BkyRock_e: {
        auto& rock = static_cast<daBkyRock_c&>(actor);
        return fopAcM_isSwitch(&rock, rock.getSwBit0()) ||
               (rock.getNameNo() == 1 && !fopAcM_isSwitch(&rock, rock.getSwBit1()));
    }
    case fpcNm_COW_e:
        return daAlink_c::checkCowGame() && actor.current.pos.x <= kBarnDoor.x;
    case fpcNm_MYNA_e:
    case fpcNm_NPC_KS_e:
    case fpcNm_Obj_Lv6bemos_e:
        return false;
    case fpcNm_TBOX_e: {
        daTbox_c& chest = static_cast<daTbox_c&>(actor);
        return chest.checkOpen() || chest.flagCheck(kChestHidden) != 0;
    }
    case fpcNm_TBOX2_e:
        return !isClosed(static_cast<daTbox2_c&>(actor));
    case fpcNm_Obj_poTbox_e: {
        daPoTbox_c& chest = static_cast<daPoTbox_c&>(actor);
        return chest.getStat() != 0 || fopAcM_isSwitch(&chest, chest.getSw());
    }
    case fpcNm_ITEM_e:
    case fpcNm_Obj_LifeContainer_e:
    case fpcNm_Obj_SmallKey_e:
        return !static_cast<daItemBase_c&>(actor).chkDraw();
    case fpcNm_OBJ_KEY_e: {
        const bool isWorn = actor.field_0x560 != 0;
        return isWorn || reinterpret_cast<obj_key_class&>(actor).hide != 0;
    }
    case fpcNm_Obj_Drop_e: {
        const auto& tear = static_cast<daObjDrop_c&>(actor);
        const bool isTaken = tear.mModeAction >= 3 && tear.mModeAction <= 6;
        return tear.mMode != daObjDrop_c::MODE_WAIT_e || isTaken;
    }
    case fpcNm_SWHIT0_e: {
        daSwhit0_c& eye = static_cast<daSwhit0_c&>(actor);
        return eye.getType() == 0 && fopAcM_isSwitch(&eye, eye.getSwNo());
    }
    case fpcNm_Obj_Swpush_e:
        return static_cast<daObjSwpush::Act_c&>(actor).mMode == daObjSwpush::Act_c::MODE_LOWER;
    case fpcNm_OBJ_KEYHOLE_e:
        return reinterpret_cast<obj_keyhole_class&>(actor).checkOpenEnd();
    case fpcNm_DSHUTTER_e:
    case fpcNm_Obj_AmiShutter_e:
    case fpcNm_Obj_BoomShutter_e:
    case fpcNm_Obj_Cdoor_e:
    case fpcNm_Obj_Kshutter_e:
    case fpcNm_Obj_Lv4EdShutter_e:
    case fpcNm_Obj_Lv9SwShutter_e:
    case fpcNm_Obj_SwallShutter_e: {
        const auto& shutter = static_cast<dBgS_MoveBgActor&>(actor);
        const Mtx& place = shutter.mBgMtx;
        const bool isMoved = shutter.home.pos != cXyz(place[0][3], place[1][3], place[2][3]);
        return isMoved || !shutter.mpBgW->ChkUsed();
    }
    default: {
        const bool isTarget = (actor.attention_info.flags & kTargetFlags) != 0;
        return (info.cue == Cue::Enemy || info.cue == Cue::Person) && !isTarget;
    }
    }
}

}  // namespace cr::accessibility::places
