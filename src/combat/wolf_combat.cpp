#include "combat/wolf_combat.hpp"

#include <algorithm>
#include <cmath>

#include "combat/attack_context.hpp"
#include "combat/dodge.hpp"
#include "combat/stamina.hpp"
#include "combat/stance.hpp"
#include "combat/ward_model.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_e_oc.h"
#include "d/actor/d_a_midna.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_kankyo.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_controller_pad.h"
#include "progression/medallions.hpp"
#include "progression/rewards.hpp"
#include "services.hpp"

namespace remaster::combat::wolf_combat {
namespace {

int g_wolfLungeTicks = 999;
uint64_t g_lastCounterSerial = 0;
bool g_flashTransforming = false;
int g_flashCooldownTicks = 0;

bool active() {
    return is_active() && tuning::get().wolfCombatOverhaul;
}

bool eligible_flash_proc(const daAlink_c* link) {
    if (!link) return false;
    const float frame = link->mUnderFrameCtrl[0].getFrame();
    const bool pastStartup = frame >= 5.0f || !link->checkResetFlg0(daAlink_c::RFLG0_UNK_2);
    if (!pastStartup) return false;

    if (!const_cast<daAlink_c*>(link)->checkWolf()) {
        switch (link->mProcID) {
        case daAlink_c::PROC_CUT_NORMAL:
        case daAlink_c::PROC_CUT_FINISH:
        case daAlink_c::PROC_CUT_TURN:
        case daAlink_c::PROC_CUT_JUMP_LAND:
        case daAlink_c::PROC_CUT_LARGE_JUMP_LAND:
        case daAlink_c::PROC_CUT_HEAD_LAND:
        case daAlink_c::PROC_CUT_FINISH_JUMP_UP_LAND:
        case daAlink_c::PROC_GUARD_ATTACK:
        case daAlink_c::PROC_FRONT_ROLL:
        case daAlink_c::PROC_SIDE_ROLL:
        case daAlink_c::PROC_TURN_MOVE:
        case daAlink_c::PROC_SIDESTEP_LAND:
        case daAlink_c::PROC_BACK_JUMP_LAND:
            return true;
        default:
            return false;
        }
    }

    switch (link->mProcID) {
    case daAlink_c::PROC_WOLF_WAIT_ATTACK:
    case daAlink_c::PROC_WOLF_ROLL_ATTACK:
    case daAlink_c::PROC_WOLF_JUMP_AT_NORMAL_LAND:
    case daAlink_c::PROC_WOLF_JUMP_AT_SLIDE_LAND:
    case daAlink_c::PROC_WOLF_SIDESTEP_LAND:
    case daAlink_c::PROC_WOLF_BACKJUMP_LAND:
        return true;
    default:
        return false;
    }
}

bool can_safely_metamorphose(daAlink_c* link) {
    if (!active() || !tuning::get().quickTransform || !link || g_flashCooldownTicks > 0) {
        return false;
    }
    if (!player::input_allowed() || link->checkEventRun() || link->checkPlayerDemoMode()) {
        return false;
    }
    auto* evt = dComIfGp_getEvent();
    if (!evt || !evt->isOrderOK()) {
        return false;
    }
    const auto st = stamina::state();
    if (st.exhausted || st.current <= 0.0f) {
        return false;
    }

    // Story, Twilight, Midna, NPC line-of-sight, and stage lockouts.
    if (!dComIfGs_isEventBit(dSv_event_flag_c::M_077) ||
        !dComIfGs_isEventBit(dSv_event_flag_c::M_067) ||
        dComIfGs_isEventBit(0x6140) ||
        dKy_darkworld_check() != 0) {
        return false;
    }
    auto* midna = static_cast<daMidna_c*>(daPy_py_c::getMidnaActor());
    if (!midna || !link->checkMidnaRide() ||
        !midna->checkMetamorphoseEnableBase() ||
        !midna->checkMetamorphoseEnable() ||
        midna->checkPortalObjRide()) {
        return false;
    }
    if (daAlink_c::checkNotBattleStage() ||
        link->checkStageName("R_SP161") ||
        link->checkStageName("D_MN08A") ||
        (link->checkStageName("F_SP116") && dComIfGs_isSaveDunSwitch(60)) ||
        (link->checkStageName("D_MN09A") &&
         ((fopAcM_GetRoomNo(link) == 50 && dComIfG_play_c::getLayerNo(0) == 0) ||
          fopAcM_GetRoomNo(link) == 51)) ||
        link->checkCloudSea() || link->checkHorseZelda() ||
        dComIfGp_checkPlayerStatus0(0, 0x8000000)) {
        return false;
    }

    // DVD model heap & active item safety.
    const u8 swWait = link->getSwordChangeWaitTimer();
    if (link->getClothesChangeWaitTimer() != 0 ||
        link->getShieldChangeWaitTimer() != 0 ||
        (swWait != 0 && swWait < 30)) {
        return false;
    }
    if (link->mEquipItem == dItemNo_IRONBALL_e ||
        link->checkIronBallWaitAnime() || link->checkIronBallAnime() ||
        link->checkEquipHeavyBoots() || link->checkMagneBootsOn() ||
        (link->getThrowBoomerangAcKeep() && link->getThrowBoomerangAcKeep()->getActor() != nullptr) ||
        link->getCopyRodControllActor() != nullptr || link->checkCopyRodControllAnime() ||
        link->checkHookshotAnime() || link->checkBowAnime() ||
        daAlink_c::checkFishingRodItem(link->mEquipItem) ||
        link->checkSpinnerRide() || link->checkCargoCarry() ||
        link->checkGrabAnime() || link->checkWolfGrabAnime() ||
        link->mGrabItemAcKeep.getActor() != nullptr || link->checkRideOn() ||
        is_wolf_latch_active(link) ||
        link->mWolfLockNum != 0 || link->mEquipItem == 0x109 || link->mEquipItem == 0x10A) {
        return false;
    }

    // Grounded, dry, non-sliding physics check.
    if (dComIfGs_getLife() <= 0 || !link->mLinkAcch.ChkGroundHit() ||
        link->checkModeFlg(daAlink_c::MODE_PLAYER_FLY | 0x40000 | 0x70C52) ||
        !link->checkNoResetFlg0(daAlink_c::FLG0_SWIM_UP) ||
        link->checkNoResetFlg0(daAlink_c::FLG0_WATER_IN_MOVE)) {
        return false;
    }
    cM3dGPla plane;
    if (link->getSlidePolygon(&plane)) {
        return false;
    }
    return true;
}

struct FlashPulseCtx {
    daAlink_c* link = nullptr;
    uint64_t serial = 0;
    float impact = 0.0f;
};

int flash_pulse_cb(void* rawActor, void* rawCtx) {
    auto* actor = static_cast<fopAc_ac_c*>(rawActor);
    auto* ctx = static_cast<FlashPulseCtx*>(rawCtx);
    if (!actor || !ctx || !ctx->link) return 1;
    if (fopAcM_GetGroup(actor) != fopAc_ENEMY_e || actor->health <= 1) return 1;
    if (actor->current.pos.abs(ctx->link->current.pos) > 300.0f) return 1;
    if (fopAcM_GetName(actor) == fpcNm_E_OC_e) {
        stance::apply_item_pressure(static_cast<daE_OC_c*>(actor), ctx->serial, ctx->impact, true);
    }
    return 1;
}

}  // namespace

void notify_wolf_lunge_started() {
    g_wolfLungeTicks = 0;
}

void reset() {
    g_wolfLungeTicks = 999;
    g_lastCounterSerial = 0;
    g_flashTransforming = false;
    g_flashCooldownTicks = 0;
}

bool in_lunge_counter_window(const daAlink_c* link) {
    if (!active() || !tuning::get().hiddenStance || !link) return false;
    if (!const_cast<daAlink_c*>(link)->checkWolf() ||
        link->mProcID != daAlink_c::PROC_WOLF_JUMP_ATTACK ||
        is_wolf_latch_active(link)) {
        return false;
    }
    return g_wolfLungeTicks < tuning::get().parryWindowTicks;
}

bool is_wolf_latch_active(const daAlink_c* link) {
    if (!link) return false;
    return link->checkNoResetFlg2(daPy_py_c::daPy_FLG2(
               daPy_py_c::FLG2_WOLF_ENEMY_HANG_BITE |
               daPy_py_c::FLG2_UNK_10 |
               daPy_py_c::FLG2_UNK_8)) != 0 ||
           link->mProcID == daAlink_c::PROC_WOLF_ENEMY_HANG_BITE ||
           link->mProcID == daAlink_c::PROC_WOLF_ENEMY_THROW;
}

bool valid_wolf_melee_collider(const daAlink_c* link, dCcD_GObjInf* collider) {
    if (!active() || !link || !collider || !const_cast<daAlink_c*>(link)->checkWolf()) {
        return false;
    }
    return collider->ChkAtType(AT_TYPE_WOLF_ATTACK | AT_TYPE_WOLF_CUT_TURN | AT_TYPE_MIDNA_LOCK) != 0;
}

void on_lunge_counter_success() {
    const uint64_t serial = attack_context::attack_serial();
    if (serial != 0 && serial == g_lastCounterSerial) return;
    g_lastCounterSerial = serial;
    dodge::grant_invincibility(10);

    if (progression::medallions::has_active(
            progression::medallions::Medallion::ShadowFang) &&
        progression::ready() && tuning::get().magicWard) {
        auto& m = progression::model();
        ward::initialize(m);
        const uint32_t cap = ward::capacity(m);
        if (m.wardCharges < cap) {
            m.wardCharges = std::min<uint32_t>(cap, m.wardCharges + 1u);
            progression::persist();
        }
    }
}

bool try_twilight_flash(daAlink_c* link, bool chordAlreadyConfirmed) {
    if (!link || !eligible_flash_proc(link) || !can_safely_metamorphose(link)) {
        return false;
    }
    if (!chordAlreadyConfirmed) {
        const auto& pad = mDoCPd_c::getCpadInfo(PAD_1);
        if (!player::hold_r() || (pad.mPressedButtonFlags & PAD_BUTTON_Y) == 0) {
            return false;
        }
    }

    const float cost = 16.0f * progression::medallions::wolf_stamina_cost_scale();
    stamina::drain(cost, "twilight_flash");
    link->resetCombo(TRUE);
    if (!link->procCoMetamorphoseInit()) {
        return false;
    }

    g_flashTransforming = true;
    g_flashCooldownTicks = 24;
    dodge::grant_invincibility(12);

    static uint64_t s_flashSerial = 0x5457464C00000000ULL;
    const float basePulse = progression::medallions::has_active(
                                progression::medallions::Medallion::ShadowFang)
                                ? 30.0f
                                : 22.0f;
    FlashPulseCtx pulse{link, ++s_flashSerial, basePulse};
    fopAcIt_Executor(flash_pulse_cb, &pulse);
    return true;
}

void tick(daAlink_c* link) {
    if (!link) return;
    if (g_flashCooldownTicks > 0 && player::gameplay_running()) {
        --g_flashCooldownTicks;
    }

    if (link->mProcID == daAlink_c::PROC_METAMORPHOSE) {
        // Never touch mClothesChangeWaitTimer (loadModelDVD owns the 4-tick DVD heap swap);
        // accelerate only the outer metamorphosis animation frames once DVD swap has finished.
        if (g_flashTransforming && link->getClothesChangeWaitTimer() == 0) {
            if (link->mUnderFrameCtrl[0].getRate() > 0.0f &&
                link->mUnderFrameCtrl[0].getRate() < 1.6f) {
                link->mUnderFrameCtrl[0].setRate(1.75f);
            }
        }
    } else {
        g_flashTransforming = false;
    }

    if (link->checkWolf() && link->mProcID == daAlink_c::PROC_WOLF_JUMP_ATTACK) {
        if (player::gameplay_running() && g_wolfLungeTicks < 999) {
            ++g_wolfLungeTicks;
        }
    } else {
        g_wolfLungeTicks = 999;
    }

    try_twilight_flash(link);
}

}  // namespace remaster::combat::wolf_combat
