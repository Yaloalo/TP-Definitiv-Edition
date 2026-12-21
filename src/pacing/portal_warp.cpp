#include "pacing/portal_warp.hpp"

#include <algorithm>

#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_midna.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "m_Do/m_Do_ext.h"
#include "services.hpp"

namespace remaster::pacing::portal_warp {
namespace {

DEFINE_HOOK(&daAlink_c::checkWarpStart, CheckWarpStart);
DEFINE_HOOK(&daAlink_c::skipPortalObjWarp, SkipPortalObjWarp);
DEFINE_HOOK(&daMidna_c::execute, MidnaExecute);

bool can_human_portal_warp(daAlink_c* link) {
    if (!is_active() || !tuning::get().humanPortalWarp || !link || link->checkWolf()) {
        return false;
    }
    // Never bypass story gates before free transformation (Master Sword / M_077).
    if (!dComIfGs_isEventBit(dSv_event_flag_c::M_077)) {
        return false;
    }
    auto* midna = static_cast<daMidna_c*>(daPy_py_c::getMidnaActor());
    if (!link->checkMidnaRide() || !midna || !midna->checkMetamorphoseEnableBase() ||
        midna->checkPortalObjRide()) {
        // Object-transport warps (Kakariko/Eldin bridges, Volcano rock, Sky Cannon) stay native.
        return false;
    }
    cM3dGPla plane;
    if (!link->mLinkAcch.ChkGroundHit() ||
        link->checkModeFlg(daAlink_c::MODE_PLAYER_FLY) ||
        link->checkNoResetFlg0(daAlink_c::FLG0_WATER_IN_MOVE) ||
        link->getSlidePolygon(&plane) ||
        link->checkForestOldCentury() ||
        link->checkCargoCarry() ||
        link->checkRideOn() ||
        link->checkMagneBootsOn() ||
        link->mEquipItem == dItemNo_IRONBALL_e) {
        return false;
    }
    if ((!link->checkField() && !link->checkCastleTown()) || link->checkStageName("R_SP161")) {
        return false;
    }
    return (link->checkEventRun() || midna->checkMetamorphoseEnable()) &&
           (link->checkModeFlg(4) || dComIfGp_checkPlayerStatus0(0, 0x10) != 0);
}

HookAction before_check_warp_start(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!can_human_portal_warp(link) || dMeter2Info_getWarpStatus() != WARP_STATUS_DECIDED_e) {
        return HOOK_CONTINUE;
    }
    // Native POTAL_WARPIN STB forces DEMO_METAMORPHOSE_UNK1_e (Human -> Wolf). Instead, enter
    // Link's native Human Twilight dissolve (procCoWarpInit(0, 1)) directly!
    if (!dComIfGp_event_compulsory(link, 0, 0xFFFF)) {
        return HOOK_CONTINUE;
    }
    link->onNoResetFlg0(daAlink_c::FLG0_UNK_4000);
    dComIfGp_TargetWarpPt_set(0xFF);
    link->mDemo.setSpecialDemoType();
    dMeter2Info_resetWarpStatus();
    link->procCoWarpInit(0, 1);
    return HOOK_SKIP_ORIGINAL;
}

HookAction before_skip_portal_obj_warp(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!is_active() || !tuning::get().humanPortalWarp || !link || link->checkWolf() ||
        !link->checkMidnaRide() || dComIfGp_TargetWarpPt_get() != 0xFF ||
        link->checkNoResetFlg3(daAlink_c::FLG3_WARP_OBJ_DEMO)) {
        return HOOK_CONTINUE;
    }
    if (link->mProcID == daAlink_c::PROC_WARP && link->mProcVar3.field_0x300e <= 0) {
        return HOOK_SKIP_ORIGINAL;
    }
    // Native skipPortalObjWarp passes startPoint = -4, which makes daAlink_c::create() force
    // FLG1_IS_WOLF on arrival. Pass the portal's actual PLYR spawn ID with startMode = 8
    // (Twilight portal materialization demo 0xD4) so Link arrives in Human form!
    const s8 roomNo = dMeter2Info_getWarpRoomNo();
    const u8 playerNo = dMeter2Info_getWarpPlayerNo();
    const u32 param = daPy_py_c::setParamData(roomNo, 8, 0xFF, 0);
    dComIfGs_setTurnRestart(dMeter2Info_getWarpPos(), link->shape_angle.y, roomNo, param);
    dComIfGs_setRestartRoomParam(param);
    dComIfGp_setNextStage(dMeter2Info_getWarpStageName(), static_cast<s16>(playerNo), roomNo, -1,
                          0.0f, 8, 1, 0, link->shape_angle.y, 1, 0);
    if (link->mProcID == daAlink_c::PROC_WARP) {
        link->mProcVar3.field_0x300e = -1;
    }
    return HOOK_SKIP_ORIGINAL;
}

void after_midna_execute(ModContext*, void* args, void*, void*) {
    if (!is_active() || !tuning::get().fastMidnaExit) {
        return;
    }
    auto* midna = mods::arg<daMidna_c*>(args, 0);
    if (!midna || !midna->mpMorf || midna->mDemoMode != 0 ||
        !midna->eventInfo.checkCommandTalk()) {
        return;
    }
    if (midna->checkSetAnime(0, daMidna_c::ANM_S_RETURN)) {
        midna->mpMorf->setPlaySpeed(std::max(midna->mpMorf->getPlaySpeed(), 3.5f));
    } else if (midna->checkSetAnime(0, daMidna_c::ANM_S_APPEAR) ||
               midna->checkSetAnime(0, daMidna_c::ANM_S_APPEARBL)) {
        midna->mpMorf->setPlaySpeed(std::max(midna->mpMorf->getPlaySpeed(), 2.5f));
    }
}

}  // namespace

ModResult install() {
    ModResult r = mods::hook::add_pre<CheckWarpStart>(before_check_warp_start);
    if (r == MOD_OK) r = mods::hook::add_pre<SkipPortalObjWarp>(before_skip_portal_obj_warp);
    if (r == MOD_OK) r = mods::hook::add_post<MidnaExecute>(after_midna_execute);
    return r;
}

}  // namespace remaster::pacing::portal_warp
