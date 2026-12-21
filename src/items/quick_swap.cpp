#include "items/quick_swap.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Z2AudioLib/Z2AudioMgr.h"
#include "Z2AudioLib/Z2SeMgr.h"
#include "combat/armor_roles.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2_info.h"
#include "hud/prompt.hpp"
#include "m_Do/m_Do_controller_pad.h"
#include "services.hpp"

namespace remaster::items::quick_swap {
namespace {

struct LoadoutPair {
    u8 xSlot = dItemNo_NONE_e;
    u8 ySlot = dItemNo_NONE_e;
    u8 xMix = dItemNo_NONE_e;
    u8 yMix = dItemNo_NONE_e;
};

LoadoutPair g_altPair{};
int g_activeSet = 1;
std::string g_toastText;
int g_toastTicks = 0;

constexpr int kToastDurationTicks = 50;

void show_toast(std::string text) {
    g_toastText = std::move(text);
    g_toastTicks = kToastDurationTicks;
}

const char* item_label_for(u8 itemNo) {
    switch (itemNo) {
    case dItemNo_BOOMERANG_e: return "Gale Boomerang";
    case dItemNo_KANTERA_e: return "Lantern";
    case dItemNo_SPINNER_e: return "Spinner";
    case dItemNo_HVY_BOOTS_e: return "Iron Boots";
    case dItemNo_BOW_e: return "Hero's Bow";
    case dItemNo_BOMB_ARROW_e: return "Bomb Arrows";
    case dItemNo_HAWK_ARROW_e: return "Hawkeye Bow";
    case dItemNo_HAWK_EYE_e: return "Hawkeye";
    case dItemNo_IRONBALL_e: return "Ball & Chain";
    case dItemNo_COPY_ROD_e:
    case dItemNo_COPY_ROD_2_e: return "Dominion Rod";
    case dItemNo_HOOKSHOT_e: return "Clawshot";
    case dItemNo_W_HOOKSHOT_e: return "Double Clawshots";
    case dItemNo_NORMAL_BOMB_e: return "Bombs";
    case dItemNo_WATER_BOMB_e: return "Water Bombs";
    case dItemNo_POKE_BOMB_e: return "Bomblings";
    case dItemNo_RED_BOTTLE_e: return "Sacred Flask";
    case dItemNo_EMPTY_BOTTLE_e: return "Empty Bottle";
    case dItemNo_WATER_BOTTLE_e: return "Water Bottle";
    case dItemNo_OIL_BOTTLE_e:
    case dItemNo_CHUCHU_YELLOW_e: return "Lantern Oil";
    case dItemNo_FAIRY_DROP_e: return "Great Fairy's Tears";
    case dItemNo_CHUCHU_RARE_e: return "Rare Chu Jelly";
    case dItemNo_HORSE_FLUTE_e: return "Horse Call";
    case dItemNo_PACHINKO_e: return "Slingshot";
    case dItemNo_FISHING_ROD_1_e:
    case dItemNo_BEE_ROD_e:
    case dItemNo_WORM_ROD_e:
    case dItemNo_JEWEL_ROD_e:
    case dItemNo_JEWEL_BEE_ROD_e:
    case dItemNo_JEWEL_WORM_ROD_e: return "Fishing Rod";
    default: return "Item";
    }
}

bool owns_tunic(u8 itemNo) {
    switch (itemNo) {
    case dItemNo_WEAR_KOKIRI_e:
        return dComIfGs_isItemFirstBit(dItemNo_WEAR_KOKIRI_e) != 0 ||
               dComIfGs_isCollectClothes(KOKIRI_CLOTHES_FLAG) != 0;
    case dItemNo_WEAR_ZORA_e:
        return dComIfGs_isItemFirstBit(dItemNo_WEAR_ZORA_e) != 0 ||
               dComIfGs_isCollectClothes(1) != 0;
    case dItemNo_ARMOR_e:
        return dComIfGs_isItemFirstBit(dItemNo_ARMOR_e) != 0 ||
               dComIfGs_isCollectClothes(2) != 0;
    default:
        return false;
    }
}

bool can_swap_tunic(daAlink_c* link) {
    if (!link || link->checkWolf() || dComIfGs_getLife() <= 0 || link->checkEventRun()) {
        return false;
    }
    if (dComIfGs_getSelectEquipClothes() == dItemNo_WEAR_CASUAL_e ||
        link->checkNoResetFlg2(daPy_py_c::FLG2_UNK_80000)) {
        return false;
    }
    // Block while any model DVD load is in flight or Wooden Sword (in mpArcHeap) is equipped.
    // Note: mSwordChangeWaitTimer == 100 (>= 30) is daAlink_c's sentinel when no sword is owned.
    const u8 swordWait = link->getSwordChangeWaitTimer();
    if (link->getClothesChangeWaitTimer() != 0 || (swordWait != 0 && swordWait < 30) ||
        link->getShieldChangeWaitTimer() != 0 || daPy_py_c::checkWoodSwordEquip()) {
        return false;
    }
    if (link->mProcID == daAlink_c::PROC_METAMORPHOSE ||
        link->mProcID == daAlink_c::PROC_METAMORPHOSE_ONLY ||
        link->mProcID == daAlink_c::PROC_BOOTS_EQUIP ||
        link->mProcID == daAlink_c::PROC_DIVE_JUMP ||
        link->mProcID == daAlink_c::PROC_SWIM_DIVE ||
        link->mProcID == daAlink_c::PROC_SWIM_HOOKSHOT_MOVE ||
        link->mProcID == daAlink_c::PROC_MAGNE_BOOTS_FLY) {
        return false;
    }
    // Never swap tunics while swimming or underwater (protects Zora mask field_0x06e4 load window).
    if (link->checkModeFlg(0x40000) || link->checkNoResetFlg0(daAlink_c::FLG0_WATER_IN_MOVE) ||
        link->checkMagneBootsOn() || link->checkModeFlg(0x70C50) ||
        link->checkGrabAnime() || link->checkCargoCarry()) {
        return false;
    }
    if (link->checkDamageAction() || link->mDamageTimer != 0 || link->checkModeFlg(0x8000000)) {
        return false;
    }
    return !link->checkEquipAnime() && !link->checkHookshotAnime() &&
           !link->checkIronBallWaitAnime() && !link->checkCopyRodControllAnime();
}

bool button_locks_iron_boots(daAlink_c* link, int btnIdx) {
    const u8 slot = dComIfGs_getSelectItemIndex(btnIdx);
    if (slot >= 24 || dComIfGs_getItem(slot, false) != dItemNo_HVY_BOOTS_e) {
        return false;
    }
    return link->checkEquipHeavyBoots() != 0 || link->checkMagneBootsOn() != 0 ||
           link->mProcID == daAlink_c::PROC_BOOTS_EQUIP ||
           link->mProcID == daAlink_c::PROC_MAGNE_BOOTS_FLY;
}

bool can_swap_items(daAlink_c* link) {
    if (!link || link->checkWolf() || dComIfGs_getLife() <= 0 || link->checkEventRun()) {
        return false;
    }
    if (link->getClothesChangeWaitTimer() != 0 || dMeter2Info_getMiniGameItemSetFlag() != 0 ||
        daAlink_c::checkFishingRodItem(link->mEquipItem)) {
        return false;
    }
    if (link->checkEquipAnime() || link->getThrowBoomerangAcKeep()->getActor() != nullptr ||
        link->getCopyRodControllActor() != nullptr || link->checkCopyRodControllAnime() ||
        link->checkHookshotAnime() || link->checkIronBallWaitAnime() ||
        link->checkSpinnerRide() || link->checkBowAnime()) {
        return false;
    }
    // Block mid-action item states when holding a wheel item outside neutral wait (mode flag 4).
    if (link->mEquipItem != dItemNo_NONE_e && link->mEquipItem != 0x103 &&
        link->mEquipItem != 0x102 && link->mEquipItem != 0x10B && !link->checkModeFlg(4)) {
        return false;
    }
    switch (link->mProcID) {
    case daAlink_c::PROC_PICK_PUT:
    case daAlink_c::PROC_HOOKSHOT_FLY:
    case daAlink_c::PROC_HOOKSHOT_WALL_SHOOT:
    case daAlink_c::PROC_SWIM_HOOKSHOT_MOVE:
    case daAlink_c::PROC_BOTTLE_DRINK:
    case daAlink_c::PROC_BOTTLE_SWING:
    case daAlink_c::PROC_BOTTLE_OPEN:
    case daAlink_c::PROC_BOTTLE_GET:
    case daAlink_c::PROC_KANDELAAR_POUR:
    case daAlink_c::PROC_KANDELAAR_SWING:
    case daAlink_c::PROC_DUNGEON_WARP_READY:
    case daAlink_c::PROC_DUNGEON_WARP:
        return false;
    default:
        return true;
    }
}

void sync_held_select_item_id(daAlink_c* link, u8 prevHeldSlot) {
    if (!link || link->mEquipItem == dItemNo_NONE_e || link->mEquipItem == 0x103 ||
        link->mEquipItem == 0x102 || link->mEquipItem == 0x10B) {
        return;
    }
    if (prevHeldSlot != dItemNo_NONE_e) {
        if (dComIfGs_getSelectItemIndex(SELECT_ITEM_X) == prevHeldSlot) {
            link->mSelectItemId = SELECT_ITEM_X;
            return;
        }
        if (dComIfGs_getSelectItemIndex(SELECT_ITEM_Y) == prevHeldSlot) {
            link->mSelectItemId = SELECT_ITEM_Y;
            return;
        }
    }
    const int btn = link->checkItemSetButton(link->mEquipItem);
    if (btn == SELECT_ITEM_X || btn == SELECT_ITEM_Y) {
        link->mSelectItemId = static_cast<u8>(btn);
    }
}

bool valid_wheel_slot(u8 slotNo) {
    if (slotNo >= 24) return false;
    const u8 item = dComIfGs_getItem(slotNo, false);
    return item != dItemNo_NONE_e && item != dItemNo_BOMB_BAG_LV1_e;
}

std::vector<u8> collect_owned_slots() {
    dComIfGs_setLineUpItem();
    std::vector<u8> slots;
    slots.reserve(24);
    for (int i = 0; i < 24; ++i) {
        const u8 slot = dComIfGs_getLineUpItem(i);
        if (slot == dItemNo_NONE_e) break;
        if (valid_wheel_slot(slot)) {
            slots.push_back(slot);
        }
    }
    return slots;
}

void cycle_tunic(daAlink_c* link) {
    if (!can_swap_tunic(link)) return;
    static constexpr std::array<u8, 3> kOrder = {
        dItemNo_WEAR_KOKIRI_e,
        dItemNo_WEAR_ZORA_e,
        dItemNo_ARMOR_e,
    };
    const u8 current = dComIfGs_getSelectEquipClothes();
    size_t startIdx = 0;
    for (size_t i = 0; i < kOrder.size(); ++i) {
        if (kOrder[i] == current) {
            startIdx = i;
            break;
        }
    }
    u8 next = current;
    for (size_t step = 1; step <= kOrder.size(); ++step) {
        const u8 candidate = kOrder[(startIdx + step) % kOrder.size()];
        if (candidate != current && owns_tunic(candidate)) {
            next = candidate;
            break;
        }
    }
    if (next == current) return;

    dMeter2Info_setCloth(next, false);
    link->setClothesChange(0);
    if (Z2GetAudioMgr()) {
        Z2GetAudioMgr()->seStart(Z2SE_SY_ITEM_SET_X, nullptr, 0, 0, 1.0f, 1.0f, -1.0f, -1.0f, 0);
    }
    show_toast(std::string("Tunic: ") + combat::armor_roles::equipped_summary());
}

void cycle_button_item(daAlink_c* link, int btnIdx) {
    if (!can_swap_items(link) || button_locks_iron_boots(link, btnIdx)) return;
    const std::vector<u8> slots = collect_owned_slots();
    if (slots.empty()) return;

    const int otherBtn = btnIdx == SELECT_ITEM_X ? SELECT_ITEM_Y : SELECT_ITEM_X;
    const u8 curSlot = dComIfGs_getSelectItemIndex(btnIdx);
    const u8 otherSlot = dComIfGs_getSelectItemIndex(otherBtn);
    const u8 otherMix = dComIfGs_getMixItemIndex(otherBtn);

    size_t startIdx = slots.size();
    for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i] == curSlot) {
            startIdx = i;
            break;
        }
    }

    u8 nextSlot = dItemNo_NONE_e;
    for (size_t step = 1; step <= slots.size(); ++step) {
        const size_t idx = startIdx < slots.size() ? (startIdx + step) % slots.size() : (step - 1);
        const u8 candidate = slots[idx];
        if (candidate != curSlot && candidate != otherSlot && candidate != otherMix) {
            nextSlot = candidate;
            break;
        }
    }
    if (nextSlot == dItemNo_NONE_e) return;

    const u8 prevHeldSlot =
        link->mSelectItemId < 2 ? dComIfGs_getSelectItemIndex(link->mSelectItemId) : dItemNo_NONE_e;
    // Clear mix index BEFORE setting select item index so stale Bow/Rod combos never leak!
    dComIfGs_setMixItemIndex(btnIdx, dItemNo_NONE_e);
    dComIfGs_setSelectItemIndex(btnIdx, nextSlot);
    sync_held_select_item_id(link, prevHeldSlot);
    if (Z2GetAudioMgr()) {
        Z2GetAudioMgr()->seStart(Z2SE_SY_ITEM_SET_X, nullptr, 0, 0, 1.0f, 1.0f, -1.0f, -1.0f, 0);
    }
    const char* prefix = btnIdx == SELECT_ITEM_X ? "Quick X: " : "Quick Y: ";
    show_toast(std::string(prefix) + item_label_for(dComIfGp_getSelectItem(btnIdx)));
}

void swap_loadout_pair(daAlink_c* link) {
    if (!can_swap_items(link) ||
        button_locks_iron_boots(link, SELECT_ITEM_X) ||
        button_locks_iron_boots(link, SELECT_ITEM_Y)) {
        return;
    }

    const std::vector<u8> slots = collect_owned_slots();
    if (slots.size() < 2) return;

    const LoadoutPair current{
        dComIfGs_getSelectItemIndex(SELECT_ITEM_X),
        dComIfGs_getSelectItemIndex(SELECT_ITEM_Y),
        dComIfGs_getMixItemIndex(SELECT_ITEM_X),
        dComIfGs_getMixItemIndex(SELECT_ITEM_Y),
    };

    if (!valid_wheel_slot(g_altPair.xSlot) && !valid_wheel_slot(g_altPair.ySlot)) {
        // Auto-seed Set 2 with the first two owned wheel slots not currently assigned to Set 1.
        for (u8 s : slots) {
            if (s == current.xSlot || s == current.ySlot ||
                s == current.xMix || s == current.yMix) {
                continue;
            }
            if (g_altPair.xSlot == dItemNo_NONE_e) {
                g_altPair.xSlot = s;
            } else if (g_altPair.ySlot == dItemNo_NONE_e && s != g_altPair.xSlot) {
                g_altPair.ySlot = s;
                break;
            }
        }
        if (g_altPair.xSlot == dItemNo_NONE_e) g_altPair.xSlot = current.ySlot;
        if (g_altPair.ySlot == dItemNo_NONE_e && g_altPair.xSlot != current.xSlot) {
            g_altPair.ySlot = current.xSlot;
        }
    }

    LoadoutPair target = g_altPair;
    if (!valid_wheel_slot(target.xSlot)) target.xSlot = current.xSlot;
    if (!valid_wheel_slot(target.ySlot) || target.ySlot == target.xSlot) {
        for (u8 s : slots) {
            if (s != target.xSlot) {
                target.ySlot = s;
                target.yMix = dItemNo_NONE_e;
                break;
            }
        }
    }
    if (target.xMix != dItemNo_NONE_e && !valid_wheel_slot(target.xMix)) target.xMix = dItemNo_NONE_e;
    if (target.yMix != dItemNo_NONE_e && !valid_wheel_slot(target.yMix)) target.yMix = dItemNo_NONE_e;
    if (target.xSlot == current.xSlot && target.ySlot == current.ySlot &&
        target.xMix == current.xMix && target.yMix == current.yMix) {
        return;
    }

    const u8 prevHeldSlot =
        link->mSelectItemId < 2 ? dComIfGs_getSelectItemIndex(link->mSelectItemId) : dItemNo_NONE_e;
    g_altPair = current;
    g_activeSet = g_activeSet == 1 ? 2 : 1;

    dComIfGs_setMixItemIndex(SELECT_ITEM_X, target.xMix);
    dComIfGs_setSelectItemIndex(SELECT_ITEM_X, target.xSlot);
    dComIfGs_setMixItemIndex(SELECT_ITEM_Y, target.yMix);
    dComIfGs_setSelectItemIndex(SELECT_ITEM_Y, target.ySlot);
    sync_held_select_item_id(link, prevHeldSlot);
    if (Z2GetAudioMgr()) {
        Z2GetAudioMgr()->seStart(Z2SE_SY_ITEM_SET_X, nullptr, 0, 0, 1.0f, 1.0f, -1.0f, -1.0f, 0);
    }
    show_toast("Loadout Set " + std::to_string(g_activeSet) + ": " +
               item_label_for(dComIfGp_getSelectItem(SELECT_ITEM_X)) + " + " +
               item_label_for(dComIfGp_getSelectItem(SELECT_ITEM_Y)));
}

HookAction before_link_execute(ModContext*, void* args, void*, void*) {
    if (!is_active()) return HOOK_CONTINUE;
    if (g_toastTicks > 0) {
        --g_toastTicks;
        if (player::gameplay_running()) {
            hud::draw_prompt(g_toastText);
        }
    }
    if (!tuning::get().quickSwapLoadout) return HOOK_CONTINUE;

    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!link || link != daAlink_getAlinkActorClass() || !player::input_allowed() ||
        link->checkWolf() || dComIfGs_getLife() <= 0 || link->checkEventRun() ||
        daAlink_c::checkFishingRodItem(link->mEquipItem) || !player::hold_l()) {
        return HOOK_CONTINUE;
    }

    constexpr u32 kDpadMask = PAD_BUTTON_UP | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT;
    auto& pad = mDoCPd_c::getCpadInfo(PAD_1);
    const u32 trig = pad.mPressedButtonFlags & kDpadMask;
    if (trig == 0) return HOOK_CONTINUE;

    // Strip consumed D-Pad bits in Process List 5 so List 12 (Item Wheel & Minimap/Area Map)
    // never opens when using L + D-Pad quick-swaps!
    pad.mPressedButtonFlags &= ~trig;
    pad.mButtonFlags &= ~trig;

    if (trig & PAD_BUTTON_UP) {
        cycle_tunic(link);
    } else if (trig & PAD_BUTTON_LEFT) {
        cycle_button_item(link, SELECT_ITEM_X);
    } else if (trig & PAD_BUTTON_RIGHT) {
        cycle_button_item(link, SELECT_ITEM_Y);
    } else if (trig & PAD_BUTTON_DOWN) {
        swap_loadout_pair(link);
    }
    return HOOK_CONTINUE;
}

void on_save_loaded(ModContext*, uint32_t, void*) {
    reset();
}

}  // namespace

void reset() {
    g_altPair = {};
    g_activeSet = 1;
    g_toastText.clear();
    g_toastTicks = 0;
}

ModResult install() {
    ModResult r = mods::hook::add_pre<hooks::LinkExecute>(before_link_execute);
    if (r == MOD_OK) {
        r = svc_save->observe_saves(mod_ctx, on_save_loaded, on_save_loaded, nullptr, nullptr, nullptr);
    }
    return r;
}

}  // namespace remaster::items::quick_swap
