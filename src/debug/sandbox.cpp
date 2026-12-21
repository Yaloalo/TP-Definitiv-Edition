#include "debug/sandbox.hpp"

#include <algorithm>
#include <cstring>

#include "combat/stamina.hpp"
#include "combat/ward.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2_info.h"
#include "d/d_stage.h"
#include "economy/merchant_model.hpp"
#include "f_op/f_op_overlap_mng.h"
#include "healing/flask.hpp"
#include "progression/growth.hpp"
#include "progression/rewards.hpp"
#include "progression/treasure_model.hpp"
#include "services.hpp"

namespace remaster::debug::sandbox {
namespace {

bool sandbox_ready() {
    if (!is_active() || dComIfGs_getSaveData() == nullptr) {
        return false;
    }
    const char* stage = dComIfGp_getStartStageName();
    return stage != nullptr && stage[0] != '\0' && std::strcmp(stage, "F_SP102") != 0;
}

void set_slot_item(u8 slot, u8 item) {
    dComIfGs_setItem(slot, item);
    dComIfGp_setItem(slot, item);
    if (item != dItemNo_NONE_e) {
        dComIfGs_onItemFirstBit(item);
    }
    for (int j = 0; j < 3; ++j) {
        if (dComIfGs_getSelectItemIndex(j) == slot) {
            dComIfGp_setSelectItem(j);
        }
    }
}

void equip_full_loadout(ModContext*, void*) {
    if (!sandbox_ready()) return;

    // 1. Swords, Shields, and all three Tunics (setting collect flags 0, 1, 2 so Pause Collection
    //    and Magic Armor's Arcane Ward recognize all three tunics immediately).
    dComIfGs_onItemFirstBit(dItemNo_SWORD_e);
    dComIfGs_onItemFirstBit(dItemNo_MASTER_SWORD_e);
    dComIfGs_setCollectSword(COLLECT_ORDON_SWORD);
    dComIfGs_setCollectSword(COLLECT_MASTER_SWORD);
    dMeter2Info_setSword(dItemNo_MASTER_SWORD_e, false);

    dComIfGs_onItemFirstBit(dItemNo_WOOD_SHIELD_e);
    dComIfGs_onItemFirstBit(dItemNo_HYLIA_SHIELD_e);
    dComIfGs_setCollectShield(COLLECT_ORDON_SHIELD);
    dComIfGs_setCollectShield(COLLECT_HYLIAN_SHIELD);
    dMeter2Info_setShield(dItemNo_HYLIA_SHIELD_e, false);
    if (auto* link = daAlink_getAlinkActorClass()) {
        link->setShieldChange();
    }

    dComIfGs_onItemFirstBit(dItemNo_WEAR_CASUAL_e);
    dComIfGs_onItemFirstBit(dItemNo_WEAR_KOKIRI_e);
    dComIfGs_onItemFirstBit(dItemNo_WEAR_ZORA_e);
    dComIfGs_onItemFirstBit(dItemNo_ARMOR_e);
    dComIfGs_setCollectClothes(KOKIRI_CLOTHES_FLAG);
    dComIfGs_setCollectClothes(1);  // Zora Armor
    dComIfGs_setCollectClothes(2);  // Magic Armor
    if (dComIfGs_getSelectEquipClothes() == dItemNo_WEAR_CASUAL_e) {
        dMeter2Info_setCloth(dItemNo_WEAR_KOKIRI_e, false);
        if (auto* py = daPy_getPlayerActorClass()) {
            py->setClothesChange(0);
        }
    }

    // 2. All 7 Hidden Skills + Midna Ride / Portal Warp / Free Transform + Temple clears for respec & Lake Hylia water.
    constexpr u16 kSkillFlags[] = {
        dSv_event_flag_c::F_0338,  // Shield Attack
        dSv_event_flag_c::F_0339,  // Ending Blow
        dSv_event_flag_c::F_0340,  // Back Slice
        dSv_event_flag_c::F_0341,  // Helm Splitter
        dSv_event_flag_c::F_0342,  // Mortal Draw
        dSv_event_flag_c::F_0343,  // Jump Strike
        dSv_event_flag_c::F_0344,  // Great Spin
    };
    for (u16 flag : kSkillFlags) {
        dComIfGs_onEventBit(flag);
    }
    dComIfGs_onEventBit(dSv_event_flag_c::M_021);  // First Portal Warp (enables World Map Z warp)
    dComIfGs_onEventBit(dSv_event_flag_c::M_067);  // First Midna Demo (enables Midna ride & transform)
    dComIfGs_onEventBit(dSv_event_flag_c::M_077);  // Free human <-> Wolf transform & human warp
    dComIfGs_onCollectCrystal(0);                  // Fused Shadow 1 (unlocks Ordon Spring respec)
    dComIfGs_onEventBit(0x0602);                   // Forest Temple clear
    dComIfGs_onEventBit(0x0904);                   // Lakebed Temple clear (fills Lake Hylia with water)
    auto& statusB = dComIfGs_getSaveData()->getPlayer().getPlayerStatusB();
    statusB.mTransformLevelFlag |= 0x0F;
    statusB.mDarkClearLevelFlag |= 0x07;

    // 3. Full Dungeon & Combat Item Wheel + Ammunition Capacities.
    set_slot_item(SLOT_0, dItemNo_BOOMERANG_e);
    set_slot_item(SLOT_1, dItemNo_KANTERA_e);
    set_slot_item(SLOT_2, dItemNo_SPINNER_e);
    set_slot_item(SLOT_3, dItemNo_HVY_BOOTS_e);
    set_slot_item(SLOT_4, dItemNo_BOW_e);
    set_slot_item(SLOT_5, dItemNo_HAWK_EYE_e);
    set_slot_item(SLOT_6, dItemNo_IRONBALL_e);
    set_slot_item(SLOT_8, dItemNo_COPY_ROD_e);
    set_slot_item(SLOT_9, dItemNo_NONE_e);         // Double Clawshots replace single Clawshot slot
    set_slot_item(SLOT_10, dItemNo_W_HOOKSHOT_e);
    set_slot_item(SLOT_15, dItemNo_NORMAL_BOMB_e);
    set_slot_item(SLOT_16, dItemNo_WATER_BOMB_e);
    set_slot_item(SLOT_17, dItemNo_POKE_BOMB_e);
    if (dComIfGs_getItem(SLOT_20, false) == dItemNo_NONE_e) {
        set_slot_item(SLOT_20, dItemNo_FISHING_ROD_1_e);
    }
    set_slot_item(SLOT_21, dItemNo_HORSE_FLUTE_e);
    set_slot_item(SLOT_23, dItemNo_PACHINKO_e);

    for (u8 slot : {u8(SLOT_11), u8(SLOT_12), u8(SLOT_13), u8(SLOT_14)}) {
        if (dComIfGs_getItem(slot, false) == dItemNo_NONE_e) {
            set_slot_item(slot, dItemNo_EMPTY_BOTTLE_e);
        }
    }
    dComIfGs_setLineUpItem();

    auto& itemMax = dComIfGs_getSaveData()->getPlayer().getItemMax();
    itemMax.mItemMax[0] = std::max<u8>(itemMax.mItemMax[0], 60);  // Arrows
    itemMax.mItemMax[1] = std::max<u8>(itemMax.mItemMax[1], 30);  // Normal Bombs
    itemMax.mItemMax[2] = std::max<u8>(itemMax.mItemMax[2], 15);  // Water Bombs
    itemMax.mItemMax[3] = std::max<u8>(itemMax.mItemMax[3], 10);  // Bomblings

    auto& rec = dComIfGs_getSaveData()->getPlayer().getItemRecord();
    rec.mArrowNum = itemMax.mItemMax[0];
    rec.mPachinkoNum = 50;
    dComIfGs_setBombNum(0, dComIfGs_getBombMax(dItemNo_NORMAL_BOMB_e));
    dComIfGs_setBombNum(1, dComIfGs_getBombMax(dItemNo_WATER_BOMB_e));
    dComIfGs_setBombNum(2, dComIfGs_getBombMax(dItemNo_POKE_BOMB_e));
    dComIfGs_setMaxOil(21600);
    dComIfGs_setOil(21600);

    // 4. Sacred Flask (bottleSlot is a raw inventory index in SLOT_11..SLOT_14, or 255 for auto-claim),
    //    Arcane Ward, and +3 Unassigned Growth Blessings.
    if (progression::ensure_session()) {
        progression::growth::ensure();
        auto& m = progression::model();
        if (m.bottleSlot < SLOT_11 || m.bottleSlot > SLOT_14) {
            m.bottleSlot = 255;
        }
        if (m.unassigned() < 3) {
            m.add_growth((3 - m.unassigned()) * 5);
        }
        progression::persist();
    }
    healing::normalize_bottles();
    healing::refill(true);
    combat::ward::refill();
}

void damage_link_two_hearts(ModContext*, void*) {
    if (!sandbox_ready()) return;
    const int cur = dComIfGs_getLife();
    dComIfGs_setLife(static_cast<u16>(std::max(4, cur - 8)));
}

void refill_all_resources(ModContext*, void*) {
    if (!sandbox_ready()) return;
    healing::refill(true);
    combat::ward::refill();
    combat::stamina::reset();
    auto& itemMax = dComIfGs_getSaveData()->getPlayer().getItemMax();
    auto& rec = dComIfGs_getSaveData()->getPlayer().getItemRecord();
    rec.mArrowNum = itemMax.mItemMax[0];
    rec.mPachinkoNum = 50;
    dComIfGs_setBombNum(0, dComIfGs_getBombMax(dItemNo_NORMAL_BOMB_e));
    dComIfGs_setBombNum(1, dComIfGs_getBombMax(dItemNo_WATER_BOMB_e));
    dComIfGs_setBombNum(2, dComIfGs_getBombMax(dItemNo_POKE_BOMB_e));
    dComIfGs_setOil(dComIfGs_getMaxOil());
}

void grant_two_blessings(ModContext*, void*) {
    if (!sandbox_ready() || !progression::ensure_session()) return;
    progression::growth::ensure();
    progression::model().add_growth(10);
    progression::persist();
}

void grant_economy_and_relics(ModContext*, void*) {
    if (!sandbox_ready() || !progression::ensure_session()) return;
    auto& m = progression::model();
    m.relics[0] = std::max<uint32_t>(m.relics[0], 12);  // Craft relics
    m.relics[1] = std::max<uint32_t>(m.relics[1], 12);  // Ancient runes
    m.relics[2] = std::max<uint32_t>(m.relics[2], 4);   // Gilded Thread
    m.rareRupees = std::max<uint32_t>(m.rareRupees, 300);
    m.claimed.insert(progression::treasures::kSunwardRelic);
    m.claimed.insert(progression::treasures::kMirrorRelic);
    for (const auto& r : economy::merchants::kRelics) {
        m.claimed.insert(r.check);
    }
    dComIfGs_onEventBit(0x2210);  // F_0281: Castle Town Malo Mart open
    progression::persist();
}

struct ArenaPreset {
    const char* label;
    const char* help;
    const char* stage;
    s16 point;
    s8 room;
    s8 layer = -1;
};

constexpr ArenaPreset kArenas[] = {
    {
        "Warp: Bokoblin Pack & Rest Stone (North Faron)",
        "Tests Bokoblin group AI flanking/reservations, Heavy Attack, Guard Counter, Timed Parry, and Faron Sacred Rest Stone.",
        "F_SP108",
        0,
        6,
    },
    {
        "Warp: Darknut 1v1 Duel (Temple of Time Arena)",
        "Tests Armored Phase 1 & Unarmored Phase 2 Darknut stance breaks, timed parries, and Ball & Chain / Bomb front-guard cracking.",
        "D_MN06B",
        0,
        51,
    },
    {
        "Warp: Lizalfos Duel Room (Cave of Ordeals Fl. 9)",
        "Tests dual Lizalfos AI attack reservations, flanking, stance knockdowns, and timed parries (ACTION_DRAWBACK + Helm Splitter).",
        "D_SB01",
        0,
        8,
    },
    {
        "Warp: Stalfos Crypt Arena (Arbiter's Grounds)",
        "Tests Stalfos posture crumble + shield parries and Bomb / Ball & Chain skeleton finisher roles.",
        "D_MN10",
        0,
        7,
    },
    {
        "Warp: ReDead Knight Arena (Cave of Ordeals)",
        "Tests ReDead Knight paralysis scream & broadsword hyper-armor stagger, timed parries, and multi-enemy AI reservations.",
        "D_SB01",
        0,
        32,
    },
    {
        "Warp: Chilfos Ice-Spear Arena (Cave of Ordeals)",
        "Tests Chilfos ice-spear shatter, timed parries, and 1500-range AI attack reservations.",
        "D_SB01",
        0,
        45,
    },
    {
        "Warp: Dynalfos & Lizalfos Pack Arena (City in the Sky)",
        "Tests Dynalfos shield-guard breaking (Ball & Chain / Clawshot), timed parries, and mixed-pack AI coordination.",
        "D_MN07",
        0,
        8,
    },
    {
        "Warp: Aeralfos Mini-Boss Duel (City in the Sky)",
        "Tests Aeralfos aerial swoop timed parries, grounded faint posture breaks, and Clawshot / item pressure.",
        "D_MN07B",
        0,
        51,
    },
    {
        "Warp: Multi-Darknut & King Bulblin Gauntlet (Hyrule Castle)",
        "Tests Shared Enemy AI Director simultaneous attacker caps and King Bulblin on-foot axe posture/parry duel.",
        "D_MN09",
        0,
        2,
    },
    {
        "Warp: Boss Duel — Death Sword (Arbiter's Grounds)",
        "Tests Death Sword greatsword slam timed parries and posture-break grounded knockdowns.",
        "D_MN10B",
        0,
        51,
    },
    {
        "Warp: Boss Duel — Final Zant (Twin-Blade Castle Phase)",
        "Tests Zant twin-blade flurry & cyclone spin timed parries and posture-break exhaustion punishes.",
        "D_MN08D",
        0,
        60,
    },
    {
        "Warp: Boss Duel — Final Sword Ganondorf (1v1 Field Duel)",
        "Tests Final Phase Sword Ganondorf frontal posture pressure, timed Shield Attack parries, and clash-stagger punish windows.",
        "D_MN09B",
        1,
        0,
    },
    {
        "Warp: Temple Boss — Stallord (Arbiter's Grounds)",
        "Tests active Stallord Phase 1 & Phase 2 Spinner rail closing and Bow/Bomb Arrow head shots.",
        "D_MN10A",
        0,
        50,
    },
    {
        "Warp: Temple Boss — Blizzeta (Snowpeak Ruins)",
        "Tests active Blizzeta Phase 1/2 pacing (preserving icicle regeneration while cutting ceiling hover waits).",
        "D_MN11A",
        0,
        50,
    },
    {
        "Warp: Temple Boss — Armogohma (Temple of Time)",
        "Tests guaranteed ceiling eye-beam cycles and active Ball & Chain / heavy grounded carapace smashes.",
        "D_MN06A",
        0,
        50,
    },
    {
        "Warp: Temple Boss — Argorok (City in the Sky)",
        "Tests tightened Phase 1/2 flight & fire-stream cycles without passive circling delays.",
        "D_MN07A",
        0,
        50,
    },
    {
        "Warp: Hyrule Field Night Elite Ambush (South Field)",
        "Sets night time (01:00) in Hyrule Field Room 6 to test dynamic Night Elite Patrol spawns and one-time sector bounties.",
        "F_SP121",
        0,
        6,
    },
    {
        "Warp: Zora Armor Swim & Mobility (Lake Hylia)",
        "Tests zero-stamina Zora Armor swim dash, Overworld Spinner cruise/boost, and unrestricted water items.",
        "F_SP115",
        0,
        0,
    },
    {
        "Warp: Ordon Spring Blessing Respec",
        "Tests Heart <-> Stamina blessing redistribution at the Ordonna Light Spirit spring.",
        "F_SP104",
        1,
        1,
    },
    {
        "Warp: Castle Town & Malo Mart Economy",
        "Tests rare-currency merchants, Charlo's Prayer, Agitha, Jovani, and full-speed indoor movement.",
        "F_SP116",
        0,
        0,
    },
};

int active_save_tbl() {
    auto* stagInfo = dComIfGp_getStageStagInfo();
    return stagInfo != nullptr ? dStage_stagInfo_GetSaveTbl(stagInfo) : -1;
}

void warp_to_arena(ModContext*, void* userData) {
    if (!sandbox_ready() || !userData) return;
    if (dComIfGp_isEnableNextStage() || fopOvlpM_IsDoingReq() != 0) return;
    const auto* arena = static_cast<const ArenaPreset*>(userData);
    const int curTbl = active_save_tbl();
    bool forceHumanForm = false;
    if (std::strcmp(arena->stage, "D_MN06B") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV6).getBit().offStageBossEnemy2();
        if (curTbl == dStage_SaveTbl_LV6) {
            dComIfGs_offStageMiddleBoss();
        }
    } else if (std::strcmp(arena->stage, "D_MN07B") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV7).getBit().offStageBossEnemy2();
        if (curTbl == dStage_SaveTbl_LV7) {
            dComIfGs_offStageMiddleBoss();
        }
    } else if (std::strcmp(arena->stage, "D_MN09") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV9).getBit().offStageBossEnemy2();
        if (curTbl == dStage_SaveTbl_LV9) {
            dComIfGs_offStageMiddleBoss();
        }
    } else if (std::strcmp(arena->stage, "D_MN10B") == 0) {
        forceHumanForm = true;
        auto& lv4Bits = dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV4).getBit();
        lv4Bits.offStageBossEnemy2();
        lv4Bits.offSwitch(26);
        if (curTbl == dStage_SaveTbl_LV4) {
            dComIfGs_offStageMiddleBoss();
            dComIfGs_offSwitch(26, 51);
        }
    } else if (std::strcmp(arena->stage, "D_MN08D") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV8).getBit().offStageBossEnemy();
        if (curTbl == dStage_SaveTbl_LV8) {
            dComIfGs_offStageBossEnemy();
        }
    } else if (std::strcmp(arena->stage, "D_MN10A") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV4).getBit().offStageBossEnemy();
        if (curTbl == dStage_SaveTbl_LV4) dComIfGs_offStageBossEnemy();
    } else if (std::strcmp(arena->stage, "D_MN11A") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV5).getBit().offStageBossEnemy();
        if (curTbl == dStage_SaveTbl_LV5) dComIfGs_offStageBossEnemy();
    } else if (std::strcmp(arena->stage, "D_MN06A") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV6).getBit().offStageBossEnemy();
        if (curTbl == dStage_SaveTbl_LV6) dComIfGs_offStageBossEnemy();
    } else if (std::strcmp(arena->stage, "D_MN07A") == 0) {
        forceHumanForm = true;
        dComIfGs_getSaveData()->getSave(dStage_SaveTbl_LV7).getBit().offStageBossEnemy();
        if (curTbl == dStage_SaveTbl_LV7) dComIfGs_offStageBossEnemy();
    } else if (std::strcmp(arena->stage, "F_SP121") == 0) {
        forceHumanForm = true;
        dComIfGs_setTime(15.0f);  // 01:00 AM night window for Night Elite Patrols
    } else if (std::strcmp(arena->stage, "D_MN09B") == 0) {
        forceHumanForm = true;
        // Pre-initialize LV9 mDan switch 1 so daB_GND_Create enters Phase 4 1v1 Sword Ganondorf directly.
        dComIfGs_initDan(dStage_SaveTbl_LV9);
        dComIfGs_onSaveDunSwitch(1);
    }
    if (forceHumanForm) {
        dComIfGs_setTransformStatus(0);
    }
    dComIfGp_setNextStage(arena->stage, arena->point, arena->room, arena->layer);
    if (forceHumanForm) {
        g_dComIfG_gameInfo.info.getRestart().mLastMode &= ~0x800000u;
    }
}

ModResult add_button(UiElementHandle pane, const char* label, const char* help,
                     void (*fn)(ModContext*, void*), void* userData = nullptr) {
    UiControlDesc btn = UI_CONTROL_DESC_INIT;
    btn.kind = UI_CONTROL_BUTTON;
    btn.label = label;
    btn.help_rml = help;
    btn.on_pressed = fn;
    btn.user_data = userData;
    return svc_ui->pane_add_control(mod_ctx, pane, &btn, nullptr);
}

}  // namespace

void apply_full_loadout() {
    equip_full_loadout(nullptr, nullptr);
}

bool warp_to_stage(const char* stage, int16_t point, int8_t room, int8_t layer) {
    if (!stage || !sandbox_ready() || dComIfGp_isEnableNextStage() || fopOvlpM_IsDoingReq() != 0) {
        return false;
    }
    ArenaPreset preset{"AutoPlaytest", "", stage, point, room, layer};
    warp_to_arena(nullptr, &preset);
    return dComIfGp_isEnableNextStage() != 0;
}

ModResult build_controls(UiElementHandle pane) {
    ModResult r = svc_ui->pane_add_section(mod_ctx, pane, "1-Click Playtest Loadout (Isolated Save)");
    if (r == MOD_OK) {
        r = add_button(
            pane,
            "Equip Full Combat & Item Test Loadout",
            "Grants Master Sword, Hylian Shield, all 3 Tunics, all 7 Hidden Skills, Bow, Boomerang, Clawshots, Ball & Chain, Spinner, 3 Bomb Bags, Sacred Flask, Free Wolf Transform, and +3 Growth Blessings.",
            equip_full_loadout);
    }
    if (r == MOD_OK) {
        r = add_button(
            pane,
            "Damage Link (-2 Hearts)",
            "Lowers current HP by 2 hearts so you can immediately test Sacred Flask drinking, Wolf R+X recovery, Sacred Rest Stones, and AI Heal Punish.",
            damage_link_two_hearts);
    }
    if (r == MOD_OK) {
        r = add_button(
            pane,
            "Refill Flask, Ward, Stamina & Supplies",
            "Restores full HP, Sacred Flask charges, Magic Armor Ward charges, stamina, arrows, bombs, seeds, and lantern oil.",
            refill_all_resources);
    }
    if (r == MOD_OK) {
        r = add_button(
            pane,
            "Grant +2 Growth Blessings (+10 Fragments)",
            "Adds 2 unassigned blessings. Open the Pause Collection screen and press Z to test allocating Hearts vs. Stamina.",
            grant_two_blessings);
    }
    if (r == MOD_OK) {
        r = add_button(
            pane,
            "Grant Artisan Relics & 300 Rare Rupees",
            "Unlocks Craft Relics, Ancient Runes, Gilded Thread, Sunward/Mirror Relics, Merchant Relics, Malo Mart Castle Town, and 300 Rare Rupees.",
            grant_economy_and_relics);
    }

    if (r == MOD_OK) {
        r = svc_ui->pane_add_section(mod_ctx, pane, "Playtest Arena Warps");
    }
    for (const ArenaPreset& arena : kArenas) {
        if (r != MOD_OK) break;
        r = add_button(pane, arena.label, arena.help, warp_to_arena,
                       const_cast<ArenaPreset*>(&arena));
    }
    return r;
}

}  // namespace remaster::debug::sandbox
