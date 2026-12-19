#include "core/hooks.hpp"
// Ported from Dawnlight src/manual_shield_hooks.cpp and lazytweaks-modapi
// src/hooks.cpp. Adapted for R shielding without targeting and shared stamina.
#include "combat/manual_shield.hpp"
#include "combat/techniques.hpp"

#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"
#include "m_Do/m_Do_controller_pad.h"
#include "services.hpp"

namespace remaster::combat::manual_shield {
namespace {
DEFINE_HOOK(&daAlink_c::swordSwingTrigger, SwordSwingTrigger);
DEFINE_HOOK(&daAlink_c::setShieldGuard, SetShieldGuard);
DEFINE_HOOK_SYMBOL("dusk::processGameCombos", void(), ProcessGameCombos);
using CheckItemAction = remaster::hooks::Shared0;

thread_local daAlink_c* g_guardAttackOwner = nullptr;
bool g_comboGuardActive = false;
u16 g_savedComboPressed = 0;
u16 g_savedComboHeld = 0;

bool enabled(daAlink_c* link) {
    return is_active() && tuning::get().manualShield && link != nullptr &&
           !link->checkWolf() && player::gameplay_running();
}

bool held(daAlink_c* link) {
    return enabled(link) && player::hold_r();
}

// Vanilla checkGuardActionChange() requires checkAttentionLock() (L-targeting),
// which prevented untargeted R from raising the shield or bashing. Preserve the
// non-targeting item/NPC guards while allowing untargeted R shielding.
bool can_guard_state(daAlink_c* link) {
    if (link->checkIronBallWaitAnime() || link->checkGrabAnime() ||
        link->checkCopyRodControllAnime()) {
        return false;
    }
    if (link->checkAttentionLock() && link->mTargetedActor != nullptr &&
        !link->checkSpecialNpc(link->mTargetedActor)) {
        const auto group = fopAcM_GetGroup(link->mTargetedActor);
        if (group == 3 || group == fopAc_NPC_e) return false;
    }
    return true;
}

bool can_bash(daAlink_c* link) {
    const bool unlocked = dComIfGs_isEventBit(dSv_event_flag_c::F_0338) ||
        link->checkNoResetFlg3(daPy_py_c::FLG3_TRANING_SHIELD_ATTACK) ||
        (tuning::get().combatTechniques && tuning::get().hiddenStance);
    return unlocked && can_guard_state(link) && !link->checkUpperReadyThrowAnime() &&
           !link->checkModeFlg(0x70C52) && daPy_py_c::checkShieldGet() &&
           !daAlink_c::checkNotBattleStage() &&
           (link->mLinkAcch.ChkGroundHit() || link->checkMagneBootsOn());
}

HookAction before_game_combos(ModContext*, void*, void*, void*) {
    g_comboGuardActive = false;
    auto* link = daAlink_getAlinkActorClass();
    if (!held(link)) return HOOK_CONTINUE;
    const auto& pad = mDoCPd_c::getCpadInfo(PAD_1);
    g_savedComboPressed = pad.mPressedButtonFlags;
    g_savedComboHeld = pad.mButtonFlags;
    g_comboGuardActive = true;
    return HOOK_CONTINUE;
}

void after_game_combos(ModContext*, void*, void*, void*) {
    if (!g_comboGuardActive) return;
    g_comboGuardActive = false;
    auto& pad = mDoCPd_c::getCpadInfo(PAD_1);
    // Human Link never wolf-howls on R+X; preserve X item usage while shielding.
    u16 restoreMask = PAD_BUTTON_X;
    // Only let R+Y consume Y when Quick Transform is actually active and unlocked.
    if (!(tuning::get().quickTransform && dComIfGs_isEventBit(dSv_event_flag_c::M_077))) {
        restoreMask |= PAD_BUTTON_Y;
    }
    pad.mPressedButtonFlags |= static_cast<u16>(g_savedComboPressed & restoreMask);
    pad.mButtonFlags |= static_cast<u16>(g_savedComboHeld & restoreMask);
}

HookAction before_sword_trigger(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!held(link)) return HOOK_CONTINUE;
    if (!link->checkNoResetFlg2(daPy_py_c::FLG2_UNK_8000000) && !can_bash(link)) {
        return HOOK_CONTINUE;
    }
    *static_cast<BOOL*>(result) = FALSE;
    return HOOK_SKIP_ORIGINAL;
}

void after_shield_guard(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!enabled(link)) return;
    const bool recovering = (link->mProcID == daAlink_c::PROC_GUARD_SLIP &&
                             link->mEquipItem != dItemNo_IRONBALL_e) ||
                            link->checkSmallUpperGuardAnime();
    const bool accepting = held(link) && daPy_py_c::checkShieldGet() &&
        link->checkGuardAccept() && !link->checkGrabAnime() &&
        !link->checkUpperReadyThrowAnime() && !link->checkDkCaught2Anime() &&
        !link->checkKandelaarSwingAnime() && !link->checkCutDashAnime() &&
        !link->checkCutDashChargeAnime() &&
        (!link->checkEquipAnime() || link->checkUpperGuardAnime()) &&
        !link->checkRideOn() && can_guard_state(link);
    if (recovering || accepting) link->onNoResetFlg2(daPy_py_c::FLG2_UNK_8000000);
    else link->offNoResetFlg2(daPy_py_c::FLG2_UNK_8000000);
    if (held(link) && can_bash(link)) link->setBStatus(BUTTON_STATUS_SHIELD_ATTACK);
}

HookAction before_item_action(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    int techniqueResult = 0;
    if (techniques::try_action(link, techniqueResult)) {
        *static_cast<BOOL*>(result) = techniqueResult;
        return HOOK_SKIP_ORIGINAL;
    }
    if (!held(link) || !can_bash(link)) return HOOK_CONTINUE;
    link->setBStatus(BUTTON_STATUS_SHIELD_ATTACK);
    if (!link->itemTriggerCheck(daAlink_c::BTN_B)) {
        // Keep X/Y items (Sacred Flask, Boomerang, Bombs) usable while shielding.
        return HOOK_CONTINUE;
    }
    g_guardAttackOwner = link;
    *static_cast<BOOL*>(result) = link->procGuardAttackInit();
    g_guardAttackOwner = nullptr;
    return HOOK_SKIP_ORIGINAL;
}
}

bool allow_guard_attack(daAlink_c* link) {
    return !enabled(link) || g_guardAttackOwner == link;
}

ModResult install() {
    ModResult result = mods::hook::add_pre<SwordSwingTrigger>(before_sword_trigger);
    if (result == MOD_OK) result = mods::hook::add_post<SetShieldGuard>(after_shield_guard);
    if (result == MOD_OK) result = mods::hook::add_pre<CheckItemAction>(before_item_action);
    if (result == MOD_OK) result = mods::hook::add_pre<ProcessGameCombos>(before_game_combos);
    if (result == MOD_OK) result = mods::hook::add_post<ProcessGameCombos>(after_game_combos);
    return result;
}
}
