// Ported from Dusklight v2.0.3 src/d/actor/d_a_obj_drop.cpp.
#include "pacing/tears.hpp"

#include <algorithm>
#include <cstring>

#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_e_ym.h"
#include "d/actor/d_a_obj_drop.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter2.h"
#include "d/d_meter2_draw.h"
#include "d/d_meter2_info.h"
#include "d/d_pane_class.h"
#include "d/d_s_play.h"
#include "d/d_save.h"
#include "m_Do/m_Do_mtx.h"
#include "services.hpp"

namespace remaster::pacing::tears {
namespace {

DEFINE_HOOK(&daObjDrop_c::modeParentWait, ParentWait);
DEFINE_HOOK(&daObjDrop_c::modeWait, DropWait);
DEFINE_HOOK(&daObjDrop_c::modeNoParent, DropNoParent);
DEFINE_HOOK(&daE_YM_c::bckSet, InsectAnimation);
DEFINE_HOOK(&daE_YM_c::execute, InsectExecute);
DEFINE_HOOK(&dSv_light_drop_c::onLightDropGetFlag, VesselAcquire);
DEFINE_HOOK(&daObjDrop_c::create, DropCreate);
DEFINE_HOOK(&daE_YM_c::create, InsectCreate);
DEFINE_HOOK(&dMeter2_c::moveLightDrop, MeterMoveLightDrop);
DEFINE_HOOK(&dMeter2Draw_c::drawLightDrop, MeterDrawLightDrop);
DEFINE_HOOK(&dMeter2Draw_c::present, MeterPresent);

struct FillerTear {
    u8 saveTbl;
    u8 tbox;
    u8 sw;
};

// Curated 8 filler Tears per region (Faron=0, Eldin=1, Lanayru=2).
// Pre-marking these 8 redundant Tears leaves 8 story/route-preserving Tears per Vessel:
//  - Faron: preserves tutorial tear, Coro's House x2 (sw 104 cutscene), Mist crossing, and Forest Temple gate x2.
//  - Eldin: preserves Inn fireplace, Barnes shop + storage explosion x3, Kakariko Sanctuary (M_027), and Death Mountain climb/portal.
//  - Lanayru: caps pre-thaw Tears at 5/8 (requiring Death Mountain Magma Rock M_032), hits 15/16 on Tear #7 (firing F_0005 & M_085/M_086), and makes Twilit Bloat Tear #8 (16/16)!
constexpr FillerTear kFaronFiller[8] = {
    {0x02, 6, 101},   // Hallway to Coro #2
    {0x02, 11, 112},  // Between Lantern Cave & Gate #1
    {0x02, 5, 105},   // Between Lantern Cave & Gate #2
    {0x02, 23, 119},  // Mist South Entrance Dig #1
    {0x02, 8, 118},   // Mist South Entrance Dig #2
    {0x02, 14, 115},  // Mist Tree Trunk #1
    {0x02, 13, 114},  // Mist Tree Trunk #2
    {0x02, 18, 126},  // Mist North Exit Wall #1
};

constexpr FillerTear kEldinFiller[8] = {
    {0x03, 0, 0},    // Inn back room
    {0x03, 1, 1},    // Ant house
    {0x03, 9, 9},    // Malo Mart
    {0x03, 10, 10},  // Watchtower
    {0x03, 6, 6},    // Graveyard
    {0x03, 3, 3},    // Sanctuary basement #2
    {0x03, 12, 12},  // Sanctuary basement #3
    {0x03, 14, 14},  // Death Mountain base
};

constexpr FillerTear kLanayruFiller[8] = {
    {0x04, 48, 109},  // Lake Hylia southmost island
    {0x04, 49, 116},  // Lake Hylia east island
    {0x04, 50, 120},  // Lake Hylia behind Fyer's cannon
    {0x04, 54, 118},  // Zora's River Kargarok flight #2
    {0x04, 58, 122},  // Zora's River Kargarok flight #3
    {0x04, 57, 121},  // Zora's River Kargarok flight #4
    {0x04, 60, 124},  // Zora's Domain Midna-jumps
    {0x04, 46, 110},  // Zora's Domain post-melt water #2
};

const FillerTear* filler_table_for(u8 area) {
    switch (area) {
    case 0: return kFaronFiller;
    case 1: return kEldinFiller;
    case 2: return kLanayruFiller;
    default: return nullptr;
    }
}

bool eight_tears_enabled() {
    return is_active() && tuning::get().eightTearVessels && dComIfGs_getSaveData() != nullptr;
}

u8 visual_beads_for(u8 internalCount) {
    if (internalCount <= 8) return 0;
    return static_cast<u8>(std::min<int>((static_cast<int>(internalCount) - 8) * 2, 16));
}

void on_stage_tbox(u8 saveTbl, u8 tbox) {
    if (auto* stag = dComIfGp_getStageStagInfo();
        stag && saveTbl == dStage_stagInfo_GetSaveTbl(stag)) {
        dComIfGs_onTbox(tbox);
    }
    dComIfGs_getSaveData()->getSave(saveTbl).getBit().onTbox(tbox);
}

void sync_meter_light_drop(u8 area, u8 count) {
    if (area != dComIfGp_getStartStageDarkArea()) return;
    if (dMeter2_c* meter = dMeter2Info_getMeterClass()) {
        meter->mLightDropNum = count;
        if (meter->mpMeterDraw) {
            meter->mpMeterDraw->drawLightDrop(
                count, dComIfGp_getNeedLightDropNum(),
                meter->mVesselPosX, meter->mVesselPosY,
                meter->mVesselScale, meter->mVesselAlpha, 0);
        }
    }
}

void reconcile_eight_tear_vessel(u8 area) {
    if (!eight_tears_enabled() || area > 2) return;
    if (!dComIfGs_isLightDropGetFlag(area) || dComIfGs_isDarkClearLV(area)) return;

    const FillerTear* table = filler_table_for(area);
    if (!table) return;

    // Cap mid-save pre-marking at 14/16 so Tear #15 (Lanayru F_0005 Bloat trigger) and Tear #16
    // (regional completion warp) are always earned live even if toggled on mid-region.
    u8 count = dComIfGs_getLightDropNum(area);
    for (int i = 0; i < 8 && count < 14; ++i) {
        const FillerTear& entry = table[i];
        if (!dComIfGs_isStageTbox(entry.saveTbl, entry.tbox)) {
            on_stage_tbox(entry.saveTbl, entry.tbox);
            dComIfGs_onStageSwitch(entry.saveTbl, entry.sw);
            ++count;
        }
    }
    if (count != dComIfGs_getLightDropNum(area)) {
        dComIfGs_setLightDropNum(area, count);
        sync_meter_light_drop(area, count);
    }
}

bool is_premarked_filler_insect(u8 area, u8 saveTbl, u8 sw) {
    const FillerTear* table = filler_table_for(area);
    if (!table) return false;
    for (int i = 0; i < 8; ++i) {
        if (table[i].saveTbl == saveTbl && table[i].sw == sw &&
            dComIfGs_isStageTbox(table[i].saveTbl, table[i].tbox)) {
            return true;
        }
    }
    return false;
}

HookAction before_insect_execute(ModContext*, void* args, void* result, void*) {
    if (!eight_tears_enabled()) return HOOK_CONTINUE;
    auto* ym = mods::arg<daE_YM_c*>(args, 0);
    auto* stag = dComIfGp_getStageStagInfo();
    const u8 area = dComIfGp_getStartStageDarkArea();
    if (!ym || !stag || area > 2 || ym->mAction == daE_YM_c::ACT_DOWN ||
        !dComIfGs_isLightDropGetFlag(area) || dComIfGs_isDarkClearLV(area)) {
        return HOOK_CONTINUE;
    }
    const u8 curSaveTbl = static_cast<u8>(dStage_stagInfo_GetSaveTbl(stag));
    if (is_premarked_filler_insect(area, curSaveTbl, ym->getSwitchBit())) {
        fopAcM_delete(ym);
        if (result) *static_cast<int*>(result) = 1;
        return HOOK_SKIP_ORIGINAL;
    }
    return HOOK_CONTINUE;
}

HookAction before_modeNoParent(ModContext*, void* args, void* result, void*) {
    if (!eight_tears_enabled()) return HOOK_CONTINUE;
    auto* drop = mods::arg<daObjDrop_c*>(args, 0);
    if (drop && dComIfGs_isTbox(drop->getSave())) {
        drop->removeBodyEffect();
        fopAcM_delete(drop);
        if (result) *static_cast<int*>(result) = 1;
        return HOOK_SKIP_ORIGINAL;
    }
    return HOOK_CONTINUE;
}

void after_vessel_acquire(ModContext*, void* args, void*, void*) {
    const u8 area = mods::arg<u8>(args, 1);
    reconcile_eight_tear_vessel(area);
}

HookAction before_tear_actor_create(ModContext*, void*, void*, void*) {
    if (eight_tears_enabled()) {
        reconcile_eight_tear_vessel(dComIfGp_getStartStageDarkArea());
    }
    return HOOK_CONTINUE;
}

HookAction before_meter_move_light_drop(ModContext*, void*, void*, void*) {
    static bool s_lastEightTears = true;
    const bool nowEnabled = eight_tears_enabled();
    const u8 area = dComIfGp_getStartStageDarkArea();
    if (nowEnabled) {
        reconcile_eight_tear_vessel(area);
    }
    if (nowEnabled != s_lastEightTears) {
        s_lastEightTears = nowEnabled;
        if (area <= 2) {
            sync_meter_light_drop(area, dComIfGs_getLightDropNum(area));
        }
    }
    return HOOK_CONTINUE;
}

HookAction before_draw_light_drop(ModContext*, void* args, void*, void*) {
    if (!eight_tears_enabled()) return HOOK_CONTINUE;
    const u8 area = dComIfGp_getStartStageDarkArea();
    if (area > 2 || !dComIfGs_isLightDropGetFlag(area) || dComIfGs_isDarkClearLV(area)) {
        return HOOK_CONTINUE;
    }
    auto& num = mods::arg_ref<u8>(args, 1);
    num = visual_beads_for(num);
    if (num == 0) {
        // Prevent drawLightDrop(0, ..., param_6=1) from indexing field_0x620[2] outside field_0x62c[0..15]!
        mods::arg_ref<u8>(args, 7) = 0;
    }
    return HOOK_CONTINUE;
}

void after_draw_light_drop(ModContext*, void* args, void*, void*) {
    if (!eight_tears_enabled()) return;
    const u8 area = dComIfGp_getStartStageDarkArea();
    if (area > 2 || !dComIfGs_isLightDropGetFlag(area) || dComIfGs_isDarkClearLV(area)) {
        return;
    }
    auto* draw = mods::arg<dMeter2Draw_c*>(args, 0);
    const u8 visual = mods::arg<u8>(args, 1);
    const u8 animMode = mods::arg<u8>(args, 7);
    if (draw && animMode == 1 && visual >= 2 && draw->field_0x62c[visual - 2] == 0.0f) {
        draw->field_0x62c[visual - 2] = 18.0f;
    }
}

void after_meter_present(ModContext*, void* args, void*, void*) {
    if (!eight_tears_enabled()) return;
    const u8 area = dComIfGp_getStartStageDarkArea();
    if (area > 2 || !dComIfGs_isLightDropGetFlag(area) || dComIfGs_isDarkClearLV(area)) {
        return;
    }
    auto* draw = mods::arg<dMeter2Draw_c*>(args, 0);
    if (!draw || !draw->mpLightDropParent || !draw->mpSIParent[1]) return;

    const u8 visual = visual_beads_for(dComIfGs_getLightDropNum(area));
    const f32 si1 = draw->mpSIParent[1]->getAlphaRate();
    for (int i = 0; i < 16; ++i) {
        const f32 rate = i < visual ? si1 : si1 * 0.3f;
        if (draw->mpSIParts[i][1]) draw->mpSIParts[i][1]->setAlphaRate(rate);
        if (draw->mpSIParts[i][2]) draw->mpSIParts[i][2]->setAlphaRate(rate);
    }
}
static const u16 l_sizuku_app_effect_list[] = {0x8388, 0x8389};
static BOOL checkGetCargoRide() {
 return daPy_getPlayerActorClass()->checkCargoCarry() &&
 strcmp(dComIfGp_getStartStageName(), "F_SP112") == 0 &&
 dComIfGs_isLightDropGetFlag(dComIfGp_getStartStageDarkArea());
}
int owned_modeParentWait(daObjDrop_c* actor) {
    if (eight_tears_enabled() && dComIfGs_isTbox(actor->getSave())) {
        fopAcM_delete(actor);
        return 1;
    }
    fopAc_ac_c* pparent = fopAcM_SearchByID(actor->parentActorID);
    if (pparent != NULL) {
        if (fopAcM_GetProfName(pparent) == fpcNm_E_YM_e) {
            actor->current.pos = pparent->current.pos;
            return 1;
        }

        if (fopAcM_GetProfName(pparent) == fpcNm_E_YMB_e && !actor->mAppear) {
            return 1;
        }
    }

    if (daPy_getPlayerActorClass()->checkCargoCarry()) {
        actor->mModeAction = 50;
        actor->setMode(daObjDrop_c::MODE_WAIT_e);
        return 1;
    }

    switch (actor->mModeAction) {
    case 0:
        actor->current.angle.set(0, 0, 0);

        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 2; j++) {
                dComIfGp_particle_set(l_sizuku_app_effect_list[j], &actor->current.pos, &actor->current.angle,
                                      &actor->scale);
            }

            actor->current.angle.y += 0x5555;
        }

        actor->mModeAction = 1;

#if TARGET_PC
        actor->mModeTimer = tuning::get().fastTears ? 0 : 40;
        if (tuning::get().fastTears) {
            actor->current.pos.y += 100.0f;
        } else {
            actor->current.pos.y += 300.0f;
        }
#else
        actor->mModeTimer = 40;
        actor->current.pos.y += 300.0f;
#endif
        actor->mSound.startSound(Z2SE_OBJ_LIGHTDROP_APPEAR, 0, -1);
        break;
    case 1:
        if (cLib_calcTimer<s8>(&actor->mModeTimer) == 0) {
            actor->mModeAction = 2;
        }
        break;
    case 2:
        actor->createBodyEffect();
#if TARGET_PC
        actor->mModeTimer = tuning::get().fastTears ? 0 : 45;
#else
        actor->mModeTimer = 45;
#endif
        actor->mModeAction = 0;
        actor->setMode(daObjDrop_c::MODE_WAIT_e);
        break;
    }

    return 1;
}
HookAction before_modeParentWait(ModContext*, void* args, void* result, void*) {
 if (!is_active()) return HOOK_CONTINUE;
 auto* actor = mods::arg<daObjDrop_c*>(args,0);
 if (!actor || !daPy_getPlayerActorClass()) return HOOK_CONTINUE;
 *static_cast<int*>(result) = owned_modeParentWait(actor);
 return HOOK_SKIP_ORIGINAL;
}
int owned_modeWait(daObjDrop_c* actor) {
    if (eight_tears_enabled() && dComIfGs_isTbox(actor->getSave())) {
        actor->removeBodyEffect();
        fopAcM_delete(actor);
        return 1;
    }
    daPy_py_c* pplayer = daPy_getPlayerActorClass();

    cXyz collect_pos(pplayer->current.pos);
    cXyz spF0;
    mDoMtx_stack_c::copy(pplayer->getWolfBackbone2Matrix());
    mDoMtx_stack_c::multVecZero(&collect_pos);

    switch (actor->mModeAction) {
    case 0:
        if (actor->mModeTimer > 0) {
            actor->mModeTimer--;
        } else {
            actor->mTargetPos = actor->home.pos;
            actor->speedF = 0.0f;
            actor->mModeAction = 1;
        }
        break;
    case 1:
    case 2:
    case 50:
        #if TARGET_PC
        if (tuning::get().fastTears) {
            f32 player_dist = actor->current.pos.abs(daPy_getPlayerActorClass()->current.pos);
            f32 home_dist = actor->current.pos.abs(actor->home.pos);

            if (checkGetCargoRide() && player_dist < 1000.0f) {
                actor->mTargetPos = pplayer->current.pos;
                actor->mTargetPos.y += 100.0f;

                f32 temp = 3000.0f - home_dist;
                if (temp < 0.0f) {
                    temp = 0.0f;
                }

                cLib_chaseF(&actor->speedF, (temp / 3000.0f) * 10.0f * (temp / 3000.0f), 1.0f);
            } else {
                actor->mTargetPos = actor->home.pos;
                cLib_chaseF(&actor->speedF, 2.0f, 0.5f);
            }
        } else {
            cLib_chaseF(&actor->speedF, 7.5f, 0.4f);
        }
        #else
        cLib_chaseF(&actor->speedF, 7.5f, 0.4f);
        #endif

        if (actor->mModeAction == 1) {
            cLib_chasePos(&actor->current.pos, actor->mTargetPos, actor->speedF);
        }

        actor->speed.y = -cM_scos((KREG_S(3) + 1000) * actor->mCounter) * 2.5f;
        actor->current.pos.y += actor->speed.y;

        if (actor->mTargetPos.abs(actor->current.pos) < 30.0f) {
            actor->mModeAction = 2;
        }

        if (actor->checkGetArea()) {
            for (int i = 0; i < 3; i++) {
                actor->mLinePos[i] = actor->current.pos;
                actor->mLineMovePos[i] = cXyz::Zero;
                actor->mTargetAngle[i] = csXyz::Zero;
            }

            actor->createLineEffect();
            actor->mModeAction = 3;
        }
        break;
    case 3: {
        actor->removeBodyEffect();

        static const s16 target_rel_angle[] = {-0x4000, 0x0000, 0x4000};
        static const s16 target_angle_x[] = {0x0000, 0x2000, 0x0000};

        for (int i = 0; i < 3; i++) {
            actor->mTargetAngle[i].x = target_angle_x[i];
            actor->mTargetRelAngle[i] = target_rel_angle[i];
        }

        actor->mModeAction = 4;
        actor->mDrawInTimer = 60;
        actor->mSound.startSound(Z2SE_OBJ_LIGHTDROP_DRAW_IN, 0, -1);
    } break;
    case 4: {
        actor->mDrawInTimer--;
        for (int i = 0; i < 3; i++) {
            actor->speedF = 60.0f;
            if (daPy_getPlayerActorClass()->checkCargoCarry()) {
                actor->speedF = 250.0f;
            }

            f32 var_f25 = cM_scos(actor->mTargetAngle[i].x) * actor->speedF;
            f32 var_f24 = cM_ssin(actor->mTargetAngle[i].x) * actor->speedF;

            s16 sp150 = cM_atan2s(collect_pos.x - actor->mLinePos[i].x, collect_pos.z - actor->mLinePos[i].z);
            sp150 += actor->mTargetRelAngle[i];

            cXyz target;
            target.x = var_f25 * cM_ssin(sp150);
            target.y = var_f24;
            target.z = var_f25 * cM_scos(sp150);

            f32 step_scale = KREG_F(10) + 0.5f;
            f32 step_max = KREG_F(11) + 5.0f;
            f32 step_min = KREG_F(12) + 1.0f;

            cLib_addCalc(&actor->mLineMovePos[i].x, target.x, step_scale, step_max, step_min);
            cLib_addCalc(&actor->mLineMovePos[i].y, target.y, step_scale, step_max, step_min);
            cLib_addCalc(&actor->mLineMovePos[i].z, target.z, step_scale, step_max, step_min);
            cLib_addCalcAngleS(&actor->mTargetRelAngle[i], 0, 10, 900, 200);

            cXyz prev_line_pos(actor->mLinePos[i]);
            actor->mLinePos[i].x += actor->mLineMovePos[i].x;
            actor->mLinePos[i].y += actor->mLineMovePos[i].y;
            actor->mLinePos[i].z += actor->mLineMovePos[i].z;

            cM3dGLin line;
            cM3dGSph sph;
            line.SetStartEnd(prev_line_pos, actor->mLinePos[i]);
            sph.Set(collect_pos, KREG_F(17) + 50.0f);

            Vec sp114;
            if (cM3d_Cross_LinSph(&line, &sph, &sp114)) {
                actor->mLinePos[i] = collect_pos;
                actor->mLineIsCross[i] = true;
            }

            cLib_addCalcAngleS(
                &actor->mTargetAngle[i].x,
                cM_atan2s(collect_pos.y - actor->mLinePos[i].y, actor->mLinePos[i].absXZ(collect_pos)), 5, 1500,
                500);
        }

        if (actor->mLineIsCross[0] || actor->mLineIsCross[1] || actor->mLineIsCross[2] || actor->mDrawInTimer == 0) {
            pplayer->onWolfLightDropGet();
            actor->removeLineEffect();
            actor->mDeleteTimer = 70;
            actor->checkCompleteDemo();
            actor->mModeAction = 5;
        }
    } break;
    case 5:
        if (cLib_calcTimer<u8>(&actor->mDeleteTimer) == 0) {
            actor->mModeAction = 6;

            if (actor->chkDemoMode() == daObjDrop_c::DEMOMODE_COMPLETE_WAIT_e) {
                fopAcM_delete(actor);
            }
        }
        break;
    case 6:
        break;
    }

    if (actor->mModeAction == 0 || actor->mModeAction == 1 || actor->mModeAction == 2 || actor->mModeAction == 3) {
        actor->mSound.startLevelSound(Z2SE_OBJ_LIGHTDROP_FLOAT, 0, -1);
    }

    if (actor->mModeAction == 2) {
        if (actor->mTargetPos.absXZ(actor->current.pos) < (KREG_F(4) + 500.0f) && pplayer->getSpeedF() != 0.0f) {
            actor->mCcSph.SetC(actor->current.pos);
            dComIfG_Ccsp()->Set(&actor->mCcSph);
        }

        cXyz* cc_movep = actor->mCcStts.GetCCMoveP();
        if (cc_movep != NULL) {
            cXyz move_vec;
            cXyz sp12C;

            if (!cc_movep->isZero()) {
                actor->current.angle.y = cM_atan2s(cc_movep->x, cc_movep->z);
                actor->speedF = 5.0f;
                sp12C = cXyz::Zero;
            } else {
                f32 var_f26 = KREG_F(2) + 1.0f;
                if (actor->current.pos.absXZ(actor->mTargetPos) < 10.0f) {
                    var_f26 = 0.0f;
                    actor->speedF = 0.0f;
                }

                s16 sp154 = cM_atan2s(actor->mTargetPos.x - actor->current.pos.x, actor->mTargetPos.z - actor->current.pos.z);
                sp12C.set(cM_ssin(sp154) * var_f26, 0.0f, cM_scos(sp154) * var_f26);
            }

            move_vec.set(cM_ssin(actor->current.angle.y) * actor->speedF, 0.0f,
                         cM_scos(actor->current.angle.y) * actor->speedF);
            move_vec += sp12C;
            actor->speedF = std::sqrt(move_vec.x * move_vec.x + move_vec.z * move_vec.z);
            if (actor->speedF > 5.0f) {
                actor->speedF = 5.0f;
            }

            actor->current.pos.x += move_vec.x;
            actor->current.pos.z += move_vec.z;
            *cc_movep = cXyz::Zero;
        }
    }

    return 1;
}
HookAction before_modeWait(ModContext*, void* args, void* result, void*) {
 if (!is_active()) return HOOK_CONTINUE;
 auto* actor = mods::arg<daObjDrop_c*>(args,0);
 if (!actor || !daPy_getPlayerActorClass()) return HOOK_CONTINUE;
 *static_cast<int*>(result) = owned_modeWait(actor);
 return HOOK_SKIP_ORIGINAL;
}
HookAction insect_before(ModContext*, void* args, void*, void*) {
 if (is_active() && tuning::get().fastTears && mods::arg<int>(args,1)==6)
  mods::arg_ref<float>(args,4) = 2.0f;
 return HOOK_CONTINUE;
}
}
ModResult install() {
 auto r=mods::hook::add_pre<ParentWait>(before_modeParentWait);
 if(r==MOD_OK) r=mods::hook::add_pre<DropWait>(before_modeWait);
 if(r==MOD_OK) r=mods::hook::add_pre<DropNoParent>(before_modeNoParent);
 if(r==MOD_OK) r=mods::hook::add_pre<InsectAnimation>(insect_before);
 if(r==MOD_OK) r=mods::hook::add_pre<InsectExecute>(before_insect_execute);
 if(r==MOD_OK) r=mods::hook::add_post<VesselAcquire>(after_vessel_acquire);
 if(r==MOD_OK) r=mods::hook::add_pre<DropCreate>(before_tear_actor_create);
 if(r==MOD_OK) r=mods::hook::add_pre<InsectCreate>(before_tear_actor_create);
 if(r==MOD_OK) r=mods::hook::add_pre<MeterMoveLightDrop>(before_meter_move_light_drop);
 if(r==MOD_OK) r=mods::hook::add_pre<MeterDrawLightDrop>(before_draw_light_drop);
 if(r==MOD_OK) r=mods::hook::add_post<MeterDrawLightDrop>(after_draw_light_drop);
 if(r==MOD_OK) r=mods::hook::add_post<MeterPresent>(after_meter_present);
 return r;
}
}
