"""Verify Playtest Sandbox isolation (strictly inert outside active Definitive Overhaul save stages) and loadout/arena actions."""
from fixture import ROOT, function, run

src = (ROOT / "src/debug/sandbox.cpp").read_text()

run(
    r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include "progression/model.hpp"
#include "economy/merchant_model.hpp"
#include "progression/treasure_model.hpp"

using u8 = uint8_t;
using u16 = uint16_t;
using s8 = int8_t;
using s16 = int16_t;
struct ModContext {};

constexpr u8 COLLECT_ORDON_SWORD = 0, COLLECT_MASTER_SWORD = 1;
constexpr u8 COLLECT_ORDON_SHIELD = 1, COLLECT_HYLIAN_SHIELD = 2, KOKIRI_CLOTHES_FLAG = 0;
constexpr u8 dItemNo_NONE_e = 0xFF, dItemNo_SWORD_e = 1, dItemNo_MASTER_SWORD_e = 2;
constexpr u8 dItemNo_WOOD_SHIELD_e = 3, dItemNo_HYLIA_SHIELD_e = 4;
constexpr u8 dItemNo_WEAR_CASUAL_e = 5, dItemNo_WEAR_KOKIRI_e = 6, dItemNo_WEAR_ZORA_e = 7, dItemNo_ARMOR_e = 8;
constexpr u8 dItemNo_BOOMERANG_e = 10, dItemNo_KANTERA_e = 11, dItemNo_SPINNER_e = 12, dItemNo_HVY_BOOTS_e = 13;
constexpr u8 dItemNo_BOW_e = 14, dItemNo_HAWK_EYE_e = 15, dItemNo_IRONBALL_e = 16, dItemNo_COPY_ROD_e = 17;
constexpr u8 dItemNo_HOOKSHOT_e = 18, dItemNo_W_HOOKSHOT_e = 19, dItemNo_NORMAL_BOMB_e = 20;
constexpr u8 dItemNo_WATER_BOMB_e = 21, dItemNo_POKE_BOMB_e = 22, dItemNo_FISHING_ROD_1_e = 23;
constexpr u8 dItemNo_HORSE_FLUTE_e = 24, dItemNo_PACHINKO_e = 25, dItemNo_RED_BOTTLE_e = 26, dItemNo_EMPTY_BOTTLE_e = 27;
enum {
    SLOT_0, SLOT_1, SLOT_2, SLOT_3, SLOT_4, SLOT_5, SLOT_6, SLOT_7,
    SLOT_8, SLOT_9, SLOT_10, SLOT_11, SLOT_12, SLOT_13, SLOT_14, SLOT_15,
    SLOT_16, SLOT_17, SLOT_18, SLOT_19, SLOT_20, SLOT_21, SLOT_22, SLOT_23
};
struct dSv_event_flag_c {
    static constexpr u16 F_0338 = 338, F_0339 = 339, F_0340 = 340, F_0341 = 341, F_0342 = 342, F_0343 = 343, F_0344 = 344;
    static constexpr u16 M_021 = 21, M_067 = 67, M_077 = 77;
};
constexpr int dStage_SaveTbl_LV4 = 4, dStage_SaveTbl_LV5 = 5, dStage_SaveTbl_LV6 = 6, dStage_SaveTbl_LV7 = 7, dStage_SaveTbl_LV8 = 8, dStage_SaveTbl_LV9 = 9;

bool g_active = true, g_hasSave = true;
int g_activeSaveTbl = -1;
u8 g_transformStatus = 1;
std::string g_stage = "F_SP108";
int g_life = 20;
u8 g_clothes = dItemNo_WEAR_CASUAL_e, g_sword = 0, g_shield = 0;
u8 g_slots[24];
std::set<u16> g_events;
std::string g_warpedStage;
int g_warpedRoom = -1, g_warpedPoint = -1;

struct {
    struct {
        struct { uint32_t mLastMode = 0x800000u; } restart;
        auto& getRestart() { return restart; }
    } info;
} g_dComIfG_gameInfo;

struct SaveData {
    struct StatusB { u8 mTransformLevelFlag = 0, mDarkClearLevelFlag = 0; } statusB;
    struct ItemMax { u8 mItemMax[8]{}; } itemMax;
    struct ItemRec { u8 mArrowNum = 0, mPachinkoNum = 0; } itemRec;
    struct StageBit {
        bool middleBossCleared = true, bossCleared = true, sw26 = true;
        void offStageBossEnemy2() { middleBossCleared = false; }
        void offStageBossEnemy() { bossCleared = false; }
        void offSwitch(int sw) { if (sw == 26) sw26 = false; }
    } lv6Bit;
    struct StageSave { StageBit* bit; StageBit& getBit() { return *bit; } } lv6Save{&lv6Bit};
    struct Player {
        SaveData* self;
        StatusB& getPlayerStatusB() { return self->statusB; }
        ItemMax& getItemMax() { return self->itemMax; }
        ItemRec& getItemRecord() { return self->itemRec; }
    } player{this};
    Player& getPlayer() { return player; }
    StageSave& getSave(int) { return lv6Save; }
} g_save;

SaveData* dComIfGs_getSaveData() { return g_hasSave ? &g_save : nullptr; }
void* dComIfGp_getStageStagInfo() { return g_activeSaveTbl >= 0 ? &g_activeSaveTbl : nullptr; }
int dStage_stagInfo_GetSaveTbl(void* p) { return *static_cast<int*>(p); }
const char* dComIfGp_getStartStageName() { return g_stage.c_str(); }
void dComIfGs_setItem(int s, u8 i) { g_slots[s] = i; }
void dComIfGp_setItem(int s, u8 i) { g_slots[s] = i; }
u8 dComIfGs_getItem(int s, bool) { return g_slots[s]; }
void dComIfGs_setLineUpItem() {}
u8 dComIfGs_getSelectItemIndex(int) { return 255; }
void dComIfGp_setSelectItem(int) {}
void dComIfGs_onItemFirstBit(u8) {}
void dComIfGs_setCollectSword(u8) {}
void dComIfGs_setCollectShield(u8) {}
void dComIfGs_setCollectClothes(u8) {}
void dComIfGs_onCollectCrystal(u8) {}
void dMeter2Info_setSword(u8 i, bool) { g_sword = i; }
void dMeter2Info_setShield(u8 i, bool) { g_shield = i; }
void dMeter2Info_setCloth(u8 i, bool) { g_clothes = i; }
u8 dComIfGs_getSelectEquipClothes() { return g_clothes; }
struct AlinkActor { bool shieldChanged = false; void setShieldChange() { shieldChanged = true; } } g_alink;
AlinkActor* daAlink_getAlinkActorClass() { return &g_alink; }
struct PlayerActor { void setClothesChange(int) {} } g_py;
PlayerActor* daPy_getPlayerActorClass() { return &g_py; }
void dComIfGs_onEventBit(u16 f) { g_events.insert(f); }
u8 dComIfGs_getBombMax(u8) { return 30; }
void dComIfGs_setBombNum(int, u8) {}
void dComIfGs_setMaxOil(u16) {}
u16 dComIfGs_getMaxOil() { return 21600; }
void dComIfGs_setOil(u16) {}
int dComIfGs_getLife() { return g_life; }
void dComIfGs_setLife(u16 v) { g_life = v; }
bool dComIfGp_isEnableNextStage() { return false; }
int fopOvlpM_IsDoingReq() { return 0; }
void dComIfGs_offStageMiddleBoss() { g_save.lv6Bit.middleBossCleared = false; }
void dComIfGs_offStageBossEnemy() { g_save.lv6Bit.bossCleared = false; }
void dComIfGs_offSwitch(int sw, int) { if (sw == 26) g_save.lv6Bit.sw26 = false; }
void dComIfGs_setTransformStatus(u8 s) { g_transformStatus = s; }
void dComIfGs_setTime(float) {}
s8 g_initedDanStage = -1;
bool g_ganonPhase4Sw = false;
void dComIfGs_initDan(s8 st) { g_initedDanStage = st; }
void dComIfGs_onSaveDunSwitch(int sw) { if (sw == 1) g_ganonPhase4Sw = true; }
void dComIfGp_setNextStage(const char* st, s16 pt, s8 rm, s8) { g_warpedStage = st; g_warpedPoint = pt; g_warpedRoom = rm; }

namespace remaster {
bool is_active() { return g_active; }
namespace progression {
Model g_m;
bool ready() { return g_active && g_hasSave; }
bool ensure_session() { return ready(); }
Model& model() { return g_m; }
void persist() {}
namespace growth { bool ensure() { g_m.migrate_growth(15); return true; } }
}
namespace healing { void normalize_bottles() {} void refill(bool) { g_life = 20; } }
namespace combat::ward { void refill() { progression::g_m.wardCharges = 3; } }
namespace combat::stamina { void reset() {} }
namespace debug::sandbox {
struct ArenaPreset { const char* label; const char* help; const char* stage; s16 point; s8 room; s8 layer = -1; };
"""
    + "".join(
        function(src, name)
        for name in [
            "sandbox_ready",
            "set_slot_item",
            "equip_full_loadout",
            "damage_link_two_hearts",
            "refill_all_resources",
            "grant_two_blessings",
            "grant_economy_and_relics",
            "active_save_tbl",
            "warp_to_arena",
        ]
    )
    + r"""
}}

int main() {
    using namespace remaster::debug::sandbox;
    std::memset(g_slots, 0xFF, sizeof(g_slots));

    // Strictly inert when Definitive Overhaul mode is inactive or on title screen F_SP102!
    g_active = false;
    equip_full_loadout(nullptr, nullptr);
    assert(g_sword == 0 && g_events.empty());

    g_active = true;
    g_stage = "F_SP102";
    ArenaPreset testArena{"Test", "Help", "D_MN06B", 0, 51};
    warp_to_arena(nullptr, &testArena);
    assert(g_warpedStage.empty());

    // Active loaded save stage: grants full loadout, self-heals corrupted bottleSlot=0 -> 255, blessings, relics, and warps cleanly.
    g_stage = "F_SP108";
    remaster::progression::g_m.bottleSlot = 0; // simulate corrupted 0.17.1 slot
    equip_full_loadout(nullptr, nullptr);
    assert(g_sword == dItemNo_MASTER_SWORD_e && g_shield == dItemNo_HYLIA_SHIELD_e && g_alink.shieldChanged);
    assert(g_clothes == dItemNo_WEAR_KOKIRI_e && g_events.contains(dSv_event_flag_c::M_077));
    assert(g_events.contains(dSv_event_flag_c::M_021) && g_events.contains(dSv_event_flag_c::M_067));
    assert(g_events.contains(dSv_event_flag_c::F_0344) && g_slots[SLOT_6] == dItemNo_IRONBALL_e);
    assert(g_slots[SLOT_0] == dItemNo_BOOMERANG_e && remaster::progression::g_m.bottleSlot == 255);
    assert(remaster::progression::g_m.unassigned() == 3);

    g_life = 20;
    damage_link_two_hearts(nullptr, nullptr);
    assert(g_life == 12);
    refill_all_resources(nullptr, nullptr);
    assert(g_life == 20);

    grant_economy_and_relics(nullptr, nullptr);
    assert(remaster::progression::g_m.rareRupees >= 300 && remaster::progression::g_m.relics[0] >= 12);

    g_transformStatus = 1;
    g_dComIfG_gameInfo.info.restart.mLastMode = 0x800000u;
    warp_to_arena(nullptr, &testArena);
    assert(g_warpedStage == "D_MN06B" && g_warpedRoom == 51 && g_warpedPoint == 0 && !g_save.lv6Bit.middleBossCleared);
    assert(g_transformStatus == 0 && (g_dComIfG_gameInfo.info.restart.mLastMode & 0x800000u) == 0);

    ArenaPreset deathSwordArena{"Death Sword", "Help", "D_MN10B", 0, 51};
    g_save.lv6Bit.middleBossCleared = true;
    g_save.lv6Bit.sw26 = true;
    warp_to_arena(nullptr, &deathSwordArena);
    assert(g_warpedStage == "D_MN10B" && !g_save.lv6Bit.middleBossCleared && !g_save.lv6Bit.sw26);

    ArenaPreset zantArena{"Zant", "Help", "D_MN08D", 0, 60};
    g_save.lv6Bit.bossCleared = true;
    warp_to_arena(nullptr, &zantArena);
    assert(g_warpedStage == "D_MN08D" && g_warpedRoom == 60 && !g_save.lv6Bit.bossCleared);

    ArenaPreset ganonArena{"Ganon", "Help", "D_MN09B", 1, 0};
    warp_to_arena(nullptr, &ganonArena);
    assert(g_warpedStage == "D_MN09B" && g_warpedPoint == 1 && g_initedDanStage == dStage_SaveTbl_LV9 && g_ganonPhase4Sw);
}
"""
)

print("Playtest sandbox loadout, arena warps, and mode/title isolation passed")
