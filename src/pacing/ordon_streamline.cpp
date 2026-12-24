#include "pacing/ordon_streamline.hpp"

#include "core/tuning.hpp"
#include "d/actor/d_a_cow.h"
#include "d/actor/d_a_npc_kakashi.h"
#include "d/actor/d_a_npc_ne.h"
#include "d/actor/d_a_npc_pachi_taro.h"
#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"
#include "d/d_com_static.h"
#include "d/d_meter2_info.h"
#include "f_op/f_op_actor_mng.h"
#include "services.hpp"

namespace remaster::pacing::ordon {
namespace {

DEFINE_HOOK(&daCow_c::initialize, CowInitialize);
DEFINE_HOOK_SYMBOL("daNpc_Ne_Execute", int(npc_ne_class*), CatExecute);
DEFINE_HOOK(&daNpc_Pachi_Taro_c::chkTarget, SlingshotTargetCheck);
DEFINE_HOOK(&daNpc_Kakashi_c::hitChk, ScarecrowHitCheck);
DEFINE_HOOK(&daNpc_Kakashi_c::swdTutorial, ScarecrowSwordTutorial);

bool enabled() {
    return is_active() && tuning::get().streamlinedOrdon && dComIfGs_getSaveData() != nullptr;
}

bool is_jump_cut(int cutType) {
    return cutType == daPy_py_c::CUT_TYPE_JUMP ||
           cutType == daPy_py_c::CUT_TYPE_LARGE_JUMP_INIT ||
           cutType == daPy_py_c::CUT_TYPE_LARGE_JUMP ||
           cutType == daPy_py_c::CUT_TYPE_LARGE_JUMP_FINISH;
}

// 1. Ordon Ranch Goat Herding: Day 1 (10 -> 3 goats), Day 3 (20 -> 5 goats).
//    Strictly preserves the post-Twilight timed 20-goat Piece of Heart minigame (M_002 = 0x1580).
HookAction before_cow_initialize(ModContext*, void* args, void* result, void*) {
    if (!enabled() || !result) return HOOK_CONTINUE;
    auto* cow = mods::arg<daCow_c*>(args, 0);
    if (!cow || !cow->isChaseCowGame() || cow->mPrm0 != 0 || dComIfGs_isEventBit(0x1580)) {
        return HOOK_CONTINUE;
    }
    const u8 quota = (dComIfG_play_c::getLayerNo(0) == 4) ? 3 : 5;
    if (dMeter2Info_getMaxCount() >= quota) {
        // CreateHeap() already ran before initialize(), so daCow_c::Delete() unconditionally calls
        // mSound.deleteObject() when heap != NULL. Initialize mSound before returning false!
        cow->mSound.init(&cow->current.pos, &cow->eyePos, 3, 1);
        *static_cast<bool*>(result) = false;
        return HOOK_SKIP_ORIGINAL;
    }
    return HOOK_CONTINUE;
}

// 2. Day 1 Sera's Cat Fishing: first caught fish satisfies Sera's cat (2 fish -> 1 fish).
HookAction before_cat_execute(ModContext*, void* args, void*, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    auto* cat = mods::arg<npc_ne_class*>(args, 0);
    if (cat && cat->mWantsFish != 0 && !dComIfGs_isEventBit(0x1001)) {
        // F_0470 (0x3902): marks first-fish prerequisite so the cat snatches the very first fish landed.
        dComIfGs_onEventBit(0x3902);
    }
    return HOOK_CONTINUE;
}

// 3. Day 2 Talo Slingshot Target Drill: 2 hits complete the drill (7 targets -> 2 targets),
//    preserving Hit #1's praise reaction and spawning the Wooden Sword chest on Hit #2.
HookAction before_slingshot_target_check(ModContext*, void* args, void*, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    auto* taro = mods::arg<daNpc_Pachi_Taro_c*>(args, 0);
    if (taro && dComIfGs_getTmpReg(0xF4FF) >= 2 && dComIfGs_getTmpReg(0xF4FF) < 7) {
        fopAcM_onSwitch(taro, taro->getBitSW());
        fopAcM_onSwitch(taro, taro->getBitSW2());
        dComIfGs_setTmpReg(0xF4FF, 7);
    }
    return HOOK_CONTINUE;
}

// 4. Day 2 Scarecrow Wooden Sword Training: opening with a Jump Attack chops the pumpkin head in 1 strike;
//    otherwise any normal slash advances straight to Talo's Jump-Attack finale (2 strikes max).
void after_scarecrow_hit_check(ModContext*, void* args, void*, void*) {
    if (!enabled()) return;
    auto* scarecrow = mods::arg<daNpc_Kakashi_c*>(args, 0);
    if (!scarecrow || scarecrow->mType != 0 || !daNpcKakashi_chkSwdTutorialStage() ||
        scarecrow->field_0x1390 == 0) {
        return;
    }
    if (daNpcKakashi_getSwdTutorialStep() >= 2 && is_jump_cut(scarecrow->mCutType)) {
        daNpcKakashi_setSwdTutorialStep(6);
    }
}

HookAction before_scarecrow_sword_tutorial(ModContext*, void* args, void* result, void*) {
    if (!enabled() || !result) return HOOK_CONTINUE;
    auto* scarecrow = mods::arg<daNpc_Kakashi_c*>(args, 0);
    if (!scarecrow || scarecrow->mType != 0 || !daNpcKakashi_chkSwdTutorialStage() ||
        scarecrow->field_0x1390 == 0 || scarecrow->mCutType == 0) {
        return HOOK_CONTINUE;
    }
    const u8 step = daNpcKakashi_getSwdTutorialStep();
    if (step >= 2 && step < 5) {
        daNpcKakashi_setSwdTutorialStep(5);
        daNpcKakashi_setSwdTutorialResult(true);
        daNpcKakashi_clrSuccessCount();
        scarecrow->field_0x1390 = 0;
        scarecrow->field_0x138e = 1;
        scarecrow->mEvtNo = 16;  // SWDTUTORIAL_KAITENGIRI_CLEAR -> prompts final Jump Attack (step 5 -> 6)
        scarecrow->field_0x1391 = 1;
        *static_cast<int*>(result) = 1;
        return HOOK_SKIP_ORIGINAL;
    }
    return HOOK_CONTINUE;
}

}  // namespace

ModResult install() {
    ModResult r = mods::hook::add_pre<CowInitialize>(before_cow_initialize);
    if (r == MOD_OK) r = mods::hook::add_pre<CatExecute>(before_cat_execute);
    if (r == MOD_OK) r = mods::hook::add_pre<SlingshotTargetCheck>(before_slingshot_target_check);
    if (r == MOD_OK) r = mods::hook::add_post<ScarecrowHitCheck>(after_scarecrow_hit_check);
    if (r == MOD_OK) r = mods::hook::add_pre<ScarecrowSwordTutorial>(before_scarecrow_sword_tutorial);
    return r;
}

}  // namespace remaster::pacing::ordon
