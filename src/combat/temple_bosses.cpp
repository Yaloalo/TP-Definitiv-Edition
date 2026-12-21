#include "combat/temple_bosses.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "SSystem/SComponent/c_math.h"
#include "combat/attack_context.hpp"
#include "combat/temple_boss_model.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_b_bh.h"
#include "d/actor/d_a_b_bq.h"
#include "d/actor/d_a_b_dr.h"
#include "d/actor/d_a_b_ds.h"
#include "d/actor/d_a_b_gm.h"
#include "d/actor/d_a_b_mgn.h"
#include "d/actor/d_a_b_ob.h"
#include "d/actor/d_a_b_oh.h"
#include "d/actor/d_a_b_yo.h"
#include "d/actor/d_a_b_zant.h"
#include "d/actor/d_a_e_fm.h"
#include "d/actor/d_a_e_hzelda.h"
#include "d/actor/d_a_e_mb.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"
#include "services.hpp"

namespace remaster::combat::temple_bosses {
namespace {

#if defined(__APPLE__)
DEFINE_HOOK_SYMBOL("_ZL14daB_BH_ExecuteP10b_bh_class", int(b_bh_class*), BabaHandExecute);
DEFINE_HOOK_SYMBOL("_ZL14daE_MB_ExecuteP10e_mb_class", int(e_mb_class*), MonkeyBombExecute);
DEFINE_HOOK_SYMBOL("_ZL14daB_OB_ExecuteP10b_ob_class", int(b_ob_class*), MorpheelExecute);
DEFINE_HOOK_SYMBOL("_ZL14daB_OH_ExecuteP10b_oh_class", int(b_oh_class*), MorpheelTentacleExecute);
DEFINE_HOOK_SYMBOL("_ZL14daB_GM_ExecuteP10b_gm_class", int(b_gm_class*), ArmogohmaExecute);
DEFINE_HOOK_SYMBOL("_ZL18daE_HZELDA_ExecuteP14e_hzelda_class", int(e_hzelda_class*), PuppetZeldaExecute);
#else
DEFINE_HOOK_SYMBOL("daB_BH_Execute", int(b_bh_class*), BabaHandExecute);
DEFINE_HOOK_SYMBOL("daE_MB_Execute", int(e_mb_class*), MonkeyBombExecute);
DEFINE_HOOK_SYMBOL("daB_OB_Execute", int(b_ob_class*), MorpheelExecute);
DEFINE_HOOK_SYMBOL("daB_OH_Execute", int(b_oh_class*), MorpheelTentacleExecute);
DEFINE_HOOK_SYMBOL("daB_GM_Execute", int(b_gm_class*), ArmogohmaExecute);
DEFINE_HOOK_SYMBOL("daE_HZELDA_Execute", int(e_hzelda_class*), PuppetZeldaExecute);
#endif

DEFINE_HOOK(&daB_DS_c::execute, StallordExecute);
DEFINE_HOOK(&daB_YO_c::execute, BlizzetaExecute);
DEFINE_HOOK(&daB_DR_c::action, ArgorokAction);
DEFINE_HOOK(&daB_MGN_c::action, BeastGanonAction);
DEFINE_HOOK(&daB_ZANT_c::action, ZantEarlyPhasesAction);

bool active() {
    return is_active() && tuning::get().activeTempleBosses && player::gameplay_running();
}

struct BossTracker {
    fpc_ProcID fyrusId = fpcM_ERROR_PROCESS_ID_e;
    uint64_t fyrusLastSerial = 0;
    int fyrusBlindHeavyHits = 0;

    fpc_ProcID stallordId = fpcM_ERROR_PROCESS_ID_e;
    int stallordPrevMode = -1;

    fpc_ProcID armogohmaId = fpcM_ERROR_PROCESS_ID_e;
    s16 armogohmaPrevAction = -1;
    s16 armogohmaPrevMode = -1;
    int armogohmaBeamSkips = 0;
    int armogohmaGroundHeavyHits = 0;
    uint64_t armogohmaLastSerial = 0;
};

BossTracker g_tracker{};

// --- 1. Diababa Baba Hands & Phase 2 Ook ---

void on_baba_hand_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* bh = mods::arg<b_bh_class*>(args, 0);
    if (!bh || bh->health <= 0) return;
    // Action 0 (Phase 1 wait) and Action 20 (Phase 2 wait): cut 350..700f hover down to <= 150f.
    if (bh->mAction == 0 || bh->mAction == 20) {
        bh->mTimers[1] = temple_boss_model::clamp_baba_hand_wait(bh->mTimers[1]);
    }
}

void on_monkey_bomb_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* mb = mods::arg<e_mb_class*>(args, 0);
    if (!mb) return;
    // Action 0 (ACTION_STANDBY), Mode 5: cut 250..350f Bombling respawn pause down to <= 75f.
    if (mb->mAction == 0 && mb->mMode == 5) {
        mb->mTimers[0] = temple_boss_model::clamp_ook_bombling_wait(mb->mTimers[0]);
    }
}

// --- 3. Morpheel & Tentacles ---

void on_morpheel_tentacle_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* oh = mods::arg<b_oh_class*>(args, 0);
    if (!oh) return;
    if (oh->mAction == OH_ACTION_WAIT && oh->mTimers[0] > 45) {
        oh->mTimers[0] = 45;
    }
}

void on_morpheel_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* ob = mods::arg<b_ob_class*>(args, 0);
    if (!ob || ob->mDemoAction != 0 || ob->health <= 0) return;

    // Phase 1: nudge eye travel along tentacles so it reaches Clawshot range briskly.
    if (ob->mCoreBattleMode != 0 && ob->mAction == 1 &&
        ob->field_0x4798 > 0.05f && ob->field_0x4798 < 0.90f) {
        ob->field_0x4798 = std::min(0.92f, ob->field_0x4798 + 0.004f);
    }

    // Phase 2: eliminate 3-random-waypoint aimless swimming (OB_ACTION_FISH_NORMAL = 100, mode 1).
    auto* link = daAlink_getAlinkActorClass();
    if (ob->mFishBattleMode != 0 && link != nullptr && ob->field_0x4756 == 0) {
        if (ob->mAction == 100 && ob->mMode == 1 &&
            ob->mTimers[3] == 0 && ob->mAttnOffTimer == 0) {
            ob->field_0x47b4 = std::max(ob->field_0x47b4, 3);
            if (ob->mDistToPlayer > 1500.0f) {
                ob->mTargetMovePos.x = link->current.pos.x;
                ob->mTargetMovePos.y = std::max(link->current.pos.y + 180.0f, ob->current.pos.y);
                ob->mTargetMovePos.z = link->current.pos.z;
            }
        }
        // Active Water Bomb / Arrow counter into Morpheel's eye/mouth during suction (101).
        if (ob->mAction == 101 && (ob->mCoreSph.ChkTgHit() || ob->mFishHeadSph.ChkTgHit())) {
            auto* col = static_cast<dCcD_GObjInf*>(
                ob->mCoreSph.ChkTgHit() ? ob->mCoreSph.GetTgHitObj()
                                        : ob->mFishHeadSph.GetTgHitObj());
            if (col && col->ChkAtType(AT_TYPE_BOMB | AT_TYPE_ARROW)) {
                ob->mAction = 100;
                ob->mMode = 1;
                ob->mTimers[1] = 45;
            }
        }
    }
}

// --- 4. Stallord (Phase 1 & Phase 2 Spinner Rail Duel) ---

void on_stallord_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* ds = mods::arg<daB_DS_c*>(args, 0);
    // CRITICAL: arg0 == 1, 3, 4 are fireball sub-actors sharing daB_DS_c!
    if (!ds || (ds->arg0 != 0 && ds->arg0 != 2) || ds->mIsDemo || ds->mDead ||
        ds->health <= 1 || ds->mBossPhase == 100) {
        return;
    }
    const fpc_ProcID id = fopAcM_GetID(ds);
    if (g_tracker.stallordId != id) {
        g_tracker.stallordId = id;
        g_tracker.stallordPrevMode = -1;
    }

    if (ds->arg0 == 0 && ds->mBossPhase == 0) {
        // Phase 1: cut long idle/circle pauses before hand swipes & fire breath.
        if ((ds->mAction == 0 || ds->mAction == 2) && ds->mModeTimer > 95) {
            ds->mModeTimer = 95;
        }
        // Active Ball & Chain shock against spine staggers Stallord's next action delay.
        if (ds->mDamageTimer == 0 && ds->mBackboneCyl.ChkTgHit()) {
            if (auto* col = static_cast<dCcD_GObjInf*>(ds->mBackboneCyl.GetTgHitObj());
                col && col->ChkAtType(AT_TYPE_IRON_BALL)) {
                ds->mModeTimer = std::min(ds->mModeTimer, 15);
            }
        }
    } else {
        // Phase 2 (ACT_B2_F_MOVE == 2): eliminate 30-second passive rail chase wait!
        if (ds->mAction == 2) {
            if ((ds->mMode == 1 || ds->mMode == 2) && ds->mModeTimer > 45) {
                ds->mModeTimer = 45;
            }
            if (ds->mMode == 4 && g_tracker.stallordPrevMode != 4) {
                ds->field_0x7ce = temple_boss_model::shave_stallord_lead_angle(ds->field_0x7ce, 0x0680);
            }
            // Active marksmanship: shooting Stallord's flying head with Bow/Bomb Arrows on the rail closes distance!
            for (int i = 0; i < 5; ++i) {
                if (ds->mHeadSph[i].ChkTgHit()) {
                    if (auto* col = static_cast<dCcD_GObjInf*>(ds->mHeadSph[i].GetTgHitObj());
                        col && col->ChkAtType(AT_TYPE_ARROW | AT_TYPE_BOMB)) {
                        ds->field_0x7ce = temple_boss_model::shave_stallord_lead_angle(ds->field_0x7ce, 0x0700);
                        ds->mBh2AttackAngleF = temple_boss_model::shave_stallord_lead_angle(ds->mBh2AttackAngleF, 0x0500);
                        ds->mHeadSph[i].ClrTgHit();
                        break;
                    }
                }
            }
        }
        g_tracker.stallordPrevMode = ds->mMode;
    }
}

// --- 5. Blizzeta ---

void on_blizzeta_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* yo = mods::arg<daB_YO_c*>(args, 0);
    if (!yo || yo->health <= 0 || yo->mIsInactive != 0) return;

    // Phase 1 (ACT_CHASE == 1): shorten passive slide recovery.
    if (yo->mAction == 1 && yo->mFreezardTimer > 75) {
        yo->mFreezardTimer = 75;
    }
    // Phase 2 (ACT_JUMP == 3, mode 2): preserve frame-150 icicle revival, cut remaining hover!
    if (yo->mAction == 3 && yo->mMode == 2) {
        yo->mActionTimer = temple_boss_model::clamp_blizzeta_ceiling_timer(yo->mActionTimer);
    }
    // Phase 2 (ACT_ATTACK_YOSE == 5, mode 1): faster icicle ring drop.
    if (yo->mAction == 5 && yo->mMode == 1) {
        yo->mActionTimer = temple_boss_model::clamp_blizzeta_yose_timer(yo->mActionTimer);
    }
}

// --- 6. Armogohma ---

void on_armogohma_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* gm = mods::arg<b_gm_class*>(args, 0);
    if (!gm || gm->mDemoMode != 0 || gm->mIsDisappear != 0 || gm->health <= 0) return;

    const fpc_ProcID id = fopAcM_GetID(gm);
    if (g_tracker.armogohmaId != id) {
        g_tracker.armogohmaId = id;
        g_tracker.armogohmaPrevAction = -1;
        g_tracker.armogohmaPrevMode = -1;
        g_tracker.armogohmaBeamSkips = 0;
        g_tracker.armogohmaGroundHeavyHits = 0;
        g_tracker.armogohmaLastSerial = 0;
    }

    if (gm->mAction == 0 && gm->mTimers[0] > 35) {
        gm->mTimers[0] = 35;
    }
    if (gm->mAction == 1) {
        if (gm->mTimers[1] > 20) gm->mTimers[1] = 20;
        if (gm->mTimers[2] > 85) gm->mTimers[2] = 85;
        // If Armogohma reached a ceiling stop (mode 3) and flipped back to crawling (mode 4)
        // instead of opening her eye (ACTION_BEAM == 5), prevent back-to-back coin-flip stalls!
        if (g_tracker.armogohmaPrevAction == 1 && g_tracker.armogohmaPrevMode == 3 && gm->mMode == 4) {
            if (temple_boss_model::should_force_armogohma_beam(g_tracker.armogohmaBeamSkips)) {
                gm->mAction = 5;  // ACTION_BEAM
                gm->mMode = 0;
                g_tracker.armogohmaBeamSkips = 0;
            } else {
                ++g_tracker.armogohmaBeamSkips;
            }
        }
    } else if (gm->mAction == 5) {
        g_tracker.armogohmaBeamSkips = 0;
    }

    // Grounded away from statues (ACTION_DROP == 11, mode 2): allow Ball & Chain or 2 heavy/bomb/rod
    // smashes on mBodySph[0..1] to trigger native carapace smash progression!
    if (gm->mAction == 11 && gm->mMode == 2 && gm->mHitCount < 3) {
        auto* link = daAlink_getAlinkActorClass();
        for (int i = 0; i < 2; ++i) {
            if (!gm->mBodySph[i].ChkTgHit()) continue;
            auto* col = static_cast<dCcD_GObjInf*>(gm->mBodySph[i].GetTgHitObj());
            if (!col) continue;
            int points = 0;
            if (col->ChkAtType(AT_TYPE_IRON_BALL)) {
                points = 2;
            } else if (col->ChkAtType(AT_TYPE_BOMB | AT_TYPE_COPY_ROD)) {
                points = 1;
            } else if (link && col->ChkAtType(AT_TYPE_NORMAL_SWORD | AT_TYPE_MASTER_SWORD) &&
                       attack_context::melee_impact_for(link) >= 34.0f) {
                const uint64_t ser = attack_context::attack_serial();
                if (ser != 0 && ser != g_tracker.armogohmaLastSerial) {
                    g_tracker.armogohmaLastSerial = ser;
                    points = 1;
                }
            }
            gm->mBodySph[i].ClrTgHit();
            if (points > 0) {
                g_tracker.armogohmaGroundHeavyHits += points;
                if (g_tracker.armogohmaGroundHeavyHits >= 2) {
                    g_tracker.armogohmaGroundHeavyHits = 0;
                    ++gm->mHitCount;
                    gm->mMode = gm->mHitCount >= 3 ? 20 : 10;
                    gm->mDemoMode = gm->mHitCount >= 3 ? 30 : 20;
                    gm->mDemoModeTimer = 0;
                    break;
                }
            }
        }
    } else if (gm->mAction != 11) {
        g_tracker.armogohmaGroundHeavyHits = 0;
    }

    g_tracker.armogohmaPrevAction = gm->mAction;
    g_tracker.armogohmaPrevMode = gm->mMode;
}

// --- 7. Argorok (daB_DR_c::action runs ONLY on main dragon, never fireballs/armor parts) ---

void on_argorok_action_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* dr = mods::arg<daB_DR_c*>(args, 0);
    if (!dr || dr->health <= 0 || dr->mActionMode >= 11) return;

    if (dr->mActionMode == 0 || dr->mActionMode == 1) {
        dr->mTimer[2] = temple_boss_model::clamp_argorok_fly_wait(dr->mTimer[2]);
    } else if (dr->mActionMode == 7 && dr->mMoveMode == 11) {
        dr->field_0x73c = temple_boss_model::clamp_argorok_spiral_radius(dr->field_0x73c);
    } else if (dr->mActionMode == 6 && (dr->mMoveMode == 4 || dr->mMoveMode == 20)) {
        dr->mTimer[2] = temple_boss_model::clamp_argorok_breath2_timer(dr->mTimer[2]);
    }
}

// --- 8. Hyrule Castle Finale (Puppet Zelda & Beast Ganon) + Early Zant Phases ---

void on_puppet_zelda_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* hz = mods::arg<e_hzelda_class*>(args, 0);
    if (!hz || hz->mDemoMode != 0 || hz->health <= 0 || (hz->mAction == 5 && hz->mMode >= 10)) {
        return;
    }
    if (hz->mAction == 0) {
        hz->mTimers[0] = temple_boss_model::clamp_puppet_zelda_wait(hz->mTimers[0]);
    }
    const bool deflectedDive = hz->mAction == 1 && hz->mSphAt.ChkAtShieldHit();
    hz->mNoBallCount = temple_boss_model::clamp_puppet_zelda_noball(hz->mNoBallCount, deflectedDive);
    if (deflectedDive && hz->mTimers[0] > 12) {
        hz->mTimers[0] = 12;
    }
}

void on_beast_ganon_action_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* mgn = mods::arg<daB_MGN_c*>(args, 0);
    if (!mgn || mgn->health <= 0 || mgn->mActionMode == 0 ||
        mgn->mActionMode == 3 || mgn->mActionMode == 9) {
        return;
    }
    if (mgn->mActionMode == 1) {  // ACTION_CIRCLE_e
        mgn->field_0xa9c = temple_boss_model::clamp_beast_ganon_wait(mgn->field_0xa9c, 95);
    } else if (mgn->mActionMode == 7) {  // ACTION_WARP_e
        mgn->field_0xa9c = temple_boss_model::clamp_beast_ganon_wait(mgn->field_0xa9c, 40);
    } else if (mgn->mActionMode == 2) {  // ACTION_DASH_e
        if (mgn->mMoveMode == 12) {
            mgn->field_0xa9c = temple_boss_model::clamp_beast_ganon_wait(mgn->field_0xa9c, 25);
        } else if (mgn->mMoveMode == 20) {
            mgn->mGdgateNum = temple_boss_model::clamp_beast_ganon_gate_count(mgn->mGdgateNum);
        }
    }
}

void on_zant_early_action_post(ModContext*, void* args, void*, void*) {
    if (!active()) return;
    auto* zant = mods::arg<daB_ZANT_c*>(args, 0);
    if (!zant || zant->health <= 1 || zant->mFightPhase >= daB_ZANT_c::PHASE_LAST) {
        return;
    }
    if (zant->mAction == daB_ZANT_c::ACT_SIMA_JUMP && zant->mMode == 1 && zant->mModeTimer > 55) {
        zant->mModeTimer = 55;
    } else if (zant->mAction == daB_ZANT_c::ACT_WATER && zant->mMode == 30 && zant->mModeTimer > 45) {
        zant->mModeTimer = 45;
    } else if (zant->mAction == daB_ZANT_c::ACT_ICE_JUMP && zant->mMode == 4 && zant->mModeTimer > 45) {
        zant->mModeTimer = 45;
    }
}

}  // namespace

void after_diababa_execute(b_bq_class& boss) {
    if (!active() || boss.mDemoMode != 0 || boss.mDisableDraw != 0 || boss.health <= 0) {
        return;
    }
    if (boss.mAction == 1) {  // ACTION_WAIT
        boss.field_0x6fe = temple_boss_model::clamp_diababa_hand_lock(boss.field_0x6fe);
        // Remove mandatory 2-block passive wait before Phase 2 Ook brings Bomblings.
        if (boss.field_0x6ec > 0) {
            boss.field_0x6ec = 0;
        }
    }
}

void after_fyrus_execute(e_fm_class& boss) {
    if (!active() || boss.mDemoCamMode != 0 || boss.health <= 1) {
        return;
    }
    const fpc_ProcID id = fopAcM_GetID(&boss);
    if (g_tracker.fyrusId != id) {
        g_tracker.fyrusId = id;
        g_tracker.fyrusLastSerial = 0;
        g_tracker.fyrusBlindHeavyHits = 0;
    }

    if (boss.mAction == 1) {  // ACTION_FIGHT_RUN
        if (boss.mTimers[0] > 14) boss.mTimers[0] = 14;
        if (boss.mTimers[2] > 100) boss.mTimers[2] = 100;
        g_tracker.fyrusBlindHeavyHits = 0;
    } else if (boss.mAction == 4 && boss.mDownCnt < 3) {
        // ACTION_DAMAGE_RUN (blinded stumble): allow Ball & Chain, Bombs, or 2 Heavy strikes on his
        // legs/body to trigger native ACTION_A_DOWN (10) knockdown without slow Iron-Boots chain pulling!
        auto* link = daAlink_getAlinkActorClass();
        for (int i = 0; i < 8; ++i) {
            if (!boss.mCcSph[i].ChkTgHit()) continue;
            auto* col = static_cast<dCcD_GObjInf*>(boss.mCcSph[i].GetTgHitObj());
            if (!col) continue;
            int points = 0;
            if (col->ChkAtType(AT_TYPE_IRON_BALL | AT_TYPE_BOMB)) {
                points = 2;
            } else if (col->ChkAtType(AT_TYPE_SPINNER)) {
                points = 1;
            } else if (link && col->ChkAtType(AT_TYPE_NORMAL_SWORD | AT_TYPE_MASTER_SWORD) &&
                       attack_context::melee_impact_for(link) >= 34.0f) {
                const uint64_t ser = attack_context::attack_serial();
                if (ser != 0 && ser != g_tracker.fyrusLastSerial) {
                    g_tracker.fyrusLastSerial = ser;
                    points = 1;
                }
            }
            if (points > 0) {
                g_tracker.fyrusBlindHeavyHits += points;
                if (g_tracker.fyrusBlindHeavyHits >= 2) {
                    g_tracker.fyrusBlindHeavyHits = 0;
                    ++boss.mDownCnt;
                    boss.mAction = 10;  // Native ACTION_A_DOWN
                    boss.mMode = 0;
                    boss.mDemoCamMode = 20;
                    break;
                }
            }
        }
    } else if (boss.mAction != 4) {
        g_tracker.fyrusBlindHeavyHits = 0;
    }
}

void reset() {
    g_tracker = {};
}

ModResult install() {
    ModResult r = mods::hook::add_post<BabaHandExecute>(on_baba_hand_post);
    if (r == MOD_OK) r = mods::hook::add_post<MonkeyBombExecute>(on_monkey_bomb_post);
    if (r == MOD_OK) r = mods::hook::add_post<MorpheelTentacleExecute>(on_morpheel_tentacle_post);
    if (r == MOD_OK) r = mods::hook::add_post<MorpheelExecute>(on_morpheel_post);
    if (r == MOD_OK) r = mods::hook::add_post<StallordExecute>(on_stallord_post);
    if (r == MOD_OK) r = mods::hook::add_post<BlizzetaExecute>(on_blizzeta_post);
    if (r == MOD_OK) r = mods::hook::add_post<ArmogohmaExecute>(on_armogohma_post);
    if (r == MOD_OK) r = mods::hook::add_post<ArgorokAction>(on_argorok_action_post);
    if (r == MOD_OK) r = mods::hook::add_post<PuppetZeldaExecute>(on_puppet_zelda_post);
    if (r == MOD_OK) r = mods::hook::add_post<BeastGanonAction>(on_beast_ganon_action_post);
    if (r == MOD_OK) r = mods::hook::add_post<ZantEarlyPhasesAction>(on_zant_early_action_post);
    return r;
}

}  // namespace remaster::combat::temple_bosses
