#include "ai/director.hpp"

#include <algorithm>
#include <cstring>
#include <string>

#include "SSystem/SComponent/c_math.h"
#include "ai/profiles.hpp"
#include "combat/attack_context.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_b_tn.h"
#include "d/actor/d_a_e_dn.h"
#include "d/actor/d_a_e_mf.h"
#include "d/actor/d_a_e_oc.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "services.hpp"

namespace remaster::ai::director {
namespace {

DEFINE_HOOK(&daE_OC_c::action, BokoblinAction);
DEFINE_HOOK(&daE_OC_c::executeFind, BokoblinFind);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_dn.cpp#action", void(e_dn_class*), LizalfosAction);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_mf.cpp#action", void(e_mf_class*), DynalfosAction);
DEFINE_HOOK(&daB_TN_c::action, DarknutAction);

DirectorModel g_model;
std::string g_stage;
int g_room = -1;

void sync_scene() {
    const char* rawStage = dComIfGp_getStartStageName();
    const std::string stage = rawStage ? rawStage : "";
    const int room = dComIfGp_getStartStageRoomNo();
    if (stage != g_stage || room != g_room) {
        g_model.reset();
        g_stage = stage;
        g_room = room;
    }
}

bool enabled_in_gameplay() {
    if (!is_active() || !tuning::get().sharedEnemyAi || !player::gameplay_running() ||
        dComIfGp_event_runCheck()) {
        return false;
    }
    sync_scene();
    return true;
}

bool line_of_sight(fopAc_ac_c* enemy) {
    fopAc_ac_c* pl = dComIfGp_getPlayer(0);
    return pl != nullptr && enemy != nullptr && !fopAcM_otherBgCheck(pl, enemy);
}

bool safe_ground_at_heading(const fopAc_ac_c* actor, s16 heading, float distance) {
    dBgS_ObjGndChk gndChk;
    cXyz probe(actor->current.pos.x + distance * cM_ssin(heading),
               actor->current.pos.y + 100.0f,
               actor->current.pos.z + distance * cM_scos(heading));
    gndChk.SetPos(&probe);
    const float groundY = dComIfG_Bgsp().GroundCross(&gndChk);
    return groundY != -G_CM3D_F_INF && groundY >= actor->current.pos.y - 120.0f;
}

// --- Bokoblin (daE_OC_c) ---
// Native E_OC_ACTION: WAIT=0, WALK=1, TALK=2, FIND=3, ATTACK=4, DAMAGE=5, BIG_DAMAGE=6, DEATH=9.
HookAction bokoblin_action_pre(ModContext*, void* args, void*, void*) {
    auto* actor = mods::arg<daE_OC_c*>(args, 0);
    if (!enabled_in_gameplay() || !actor || !actor->mpMorf) return HOOK_CONTINUE;

    EnemyObservation obs{};
    obs.actorId = static_cast<uint32_t>(fopAcM_GetID(actor));
    obs.generation = reinterpret_cast<uintptr_t>(actor);
    obs.profileName = fpcNm_E_OC_e;
    obs.distanceToPlayer = fopAcM_searchPlayerDistanceXZ(actor);
    obs.relativeAngleToPlayer =
        static_cast<int16_t>(fopAcM_searchPlayerAngleY(actor) - actor->shape_angle.y);
    obs.alive = actor->health > 0 && actor->mActionMode != 9 && actor->mActionMode != 10 &&
                actor->mActionMode != 13;
    obs.alert = actor->mActionMode >= 3 && actor->mActionMode <= 6;
    obs.hasLineOfSight = line_of_sight(actor);
    obs.inCommittedAttack = actor->mActionMode == 4;
    obs.inDamageOrDown = actor->mActionMode == 5 || actor->mActionMode == 6 ||
                         actor->field_0x6cc > 0 || actor->checkCutDownHitFlg();
    obs.inScriptedOrTransition = actor->mActionMode >= 11;

    g_model.observe(obs, profiles::kBokoblin);
    const Decision d = g_model.decision_for(obs.actorId, obs.generation);

    if (actor->mActionMode == 3 && actor->mOcState == 4) {
        if (!d.hasAttackReservation) {
            actor->field_0x6c2 = std::max<s16>(actor->field_0x6c2, 12);
        } else if (d.intent == Intent::PunishHeal) {
            actor->field_0x6c2 = 0;
        } else if (d.intent == Intent::Attack && actor->field_0x6c2 > 8) {
            actor->field_0x6c2 = 8;
        }
    }
    return HOOK_CONTINUE;
}

// Steer inside executeFind post-hook BEFORE daE_OC_c::action() integrates position & collision!
void bokoblin_find_post(ModContext*, void* args, void*, void*) {
    auto* actor = mods::arg<daE_OC_c*>(args, 0);
    if (!enabled_in_gameplay() || !actor || !actor->mpMorf) return;
    if (actor->mActionMode != 3 || actor->mOcState != 4 ||
        actor->field_0x6ce != 0 || actor->field_0x6e3 != 0 || actor->checkWaterSurface()) {
        return;
    }

    const Decision d = g_model.decision_for(
        static_cast<uint32_t>(fopAcM_GetID(actor)), reinterpret_cast<uintptr_t>(actor));
    if (d.intent == Intent::FlankLeft || d.intent == Intent::FlankRight) {
        const s16 flankHeading =
            static_cast<s16>(fopAcM_searchPlayerAngleY(actor) + d.steerOffsetAngle);
        if (safe_ground_at_heading(actor, flankHeading, 180.0f)) {
            actor->current.angle.y = flankHeading;
            actor->speedF = std::clamp(actor->speedF, 8.0f, 13.0f);
        }
    } else if (d.role == Role::Support && d.intent == Intent::Pressure) {
        const float dist = fopAcM_searchPlayerDistanceXZ(actor);
        if (dist < profiles::kBokoblin.supportPreferredRange - 80.0f) {
            const s16 backHeading = static_cast<s16>(actor->shape_angle.y + 0x8000);
            if (safe_ground_at_heading(actor, backHeading, 160.0f)) {
                actor->speedF = std::min(actor->speedF, -2.5f);
            } else {
                actor->speedF = 0.0f;
            }
        } else if (dist < profiles::kBokoblin.supportPreferredRange + 40.0f) {
            actor->speedF = std::min(actor->speedF, 0.0f);
        }
    }
}

// --- Lizalfos (e_dn_class) ---
HookAction lizalfos_action_pre(ModContext*, void* args, void*, void*) {
    auto* dn = mods::arg<e_dn_class*>(args, 0);
    if (!enabled_in_gameplay() || !dn || !dn->anm_p) return HOOK_CONTINUE;
    fopEn_enemy_c* enemy = &dn->actor;

    EnemyObservation obs{};
    obs.actorId = static_cast<uint32_t>(fopAcM_GetID(enemy));
    obs.generation = reinterpret_cast<uintptr_t>(enemy);
    obs.profileName = fpcNm_E_DN_e;
    obs.distanceToPlayer = fopAcM_searchPlayerDistanceXZ(enemy);
    obs.relativeAngleToPlayer =
        static_cast<int16_t>(fopAcM_searchPlayerAngleY(enemy) - enemy->shape_angle.y);
    obs.alive = enemy->health > 0 && dn->death_flag == 0;
    obs.alert = dn->action == 3 || (dn->action >= 4 && dn->action <= 8) ||
                dn->action == 12 || dn->action == 20 || dn->action == 21;
    obs.hasLineOfSight = line_of_sight(enemy);
    obs.inCommittedAttack =
        dn->action == 4 || dn->action == 5 || dn->action == 6 || dn->action == 8;
    obs.inDamageOrDown = dn->action == 12 || dn->action == 13 || dn->action == 20 ||
                         dn->action == 21 || dn->invulnerability_timer > 0 ||
                         enemy->checkCutDownHitFlg();
    obs.inScriptedOrTransition = dn->action >= 23 || dn->status != 0;

    g_model.observe(obs, profiles::kLizalfos);
    const Decision d = g_model.decision_for(obs.actorId, obs.generation);

    if (dn->action == 3 && dn->mode >= 0) {
        if (!d.hasAttackReservation) {
            dn->timer[2] = std::max<s16>(dn->timer[2], 12);
        } else if (d.intent == Intent::PunishHeal) {
            dn->timer[2] = 0;
        } else if (d.intent == Intent::Attack && dn->timer[2] > 10) {
            dn->timer[2] = 10;
        }
    }
    return HOOK_CONTINUE;
}

// Steer inside e_dn_fight_run post-hook BEFORE action() integrates velocity & collision!
void lizalfos_fight_run_post(ModContext*, void* args, void*, void*) {
    auto* dn = mods::arg<e_dn_class*>(args, 0);
    if (!enabled_in_gameplay() || !dn || !dn->anm_p) return;
    fopEn_enemy_c* enemy = &dn->actor;
    if (dn->action != 3 || dn->mode != 1 || dn->objacch.ChkWallHit() != 0) return;

    const Decision d = g_model.decision_for(
        static_cast<uint32_t>(fopAcM_GetID(enemy)), reinterpret_cast<uintptr_t>(enemy));
    if (d.intent == Intent::FlankLeft || d.intent == Intent::FlankRight) {
        const s16 flankHeading = static_cast<s16>(dn->search_angle_y + d.steerOffsetAngle);
        if (safe_ground_at_heading(enemy, flankHeading, 180.0f)) {
            enemy->current.angle.y = flankHeading;
            enemy->speedF = std::clamp(enemy->speedF, 9.0f, 14.0f);
        }
    } else if (d.role == Role::Support && d.intent == Intent::Pressure &&
               dn->pl_dir < profiles::kLizalfos.supportPreferredRange) {
        enemy->speedF = std::min(enemy->speedF, 3.0f);
    }
}

// --- Dynalfos (e_mf_class) ---
HookAction dynalfos_action_pre(ModContext*, void* args, void*, void*) {
    auto* mf = mods::arg<e_mf_class*>(args, 0);
    if (!enabled_in_gameplay() || !mf || !mf->mpModelMorf) return HOOK_CONTINUE;
    fopEn_enemy_c* enemy = &mf->actor;

    EnemyObservation obs{};
    obs.actorId = static_cast<uint32_t>(fopAcM_GetID(enemy));
    obs.generation = reinterpret_cast<uintptr_t>(enemy);
    obs.profileName = fpcNm_E_MF_e;
    obs.distanceToPlayer = fopAcM_searchPlayerDistanceXZ(enemy);
    obs.relativeAngleToPlayer =
        static_cast<int16_t>(fopAcM_searchPlayerAngleY(enemy) - enemy->shape_angle.y);
    obs.alive = enemy->health > 0 && mf->field_0x6a4 == 0;
    obs.alert = mf->mAction == 3 || (mf->mAction >= 5 && mf->mAction <= 8) ||
                mf->mAction == 12 || mf->mAction == 20 || mf->mAction == 21;
    obs.hasLineOfSight = line_of_sight(enemy);
    obs.inCommittedAttack = mf->mAction == 5 || mf->mAction == 6 || mf->mAction == 8;
    obs.inDamageOrDown = mf->mAction == 12 || mf->mAction == 13 || mf->mAction == 20 ||
                         mf->mAction == 21 || mf->field_0x6c8 > 0 ||
                         enemy->checkCutDownHitFlg();
    obs.inScriptedOrTransition = mf->mAction >= 23 || mf->field_0x728 != 0;

    g_model.observe(obs, profiles::kDynalfos);
    const Decision d = g_model.decision_for(obs.actorId, obs.generation);

    if (mf->mAction == 3 && mf->field_0x5b4 >= 0) {
        if (!d.hasAttackReservation) {
            mf->field_0x6c0[2] = std::max<s16>(mf->field_0x6c0[2], 12);
        } else if (d.intent == Intent::PunishHeal) {
            mf->field_0x6c0[2] = 0;
        } else if (d.intent == Intent::Attack && mf->field_0x6c0[2] > 10) {
            mf->field_0x6c0[2] = 10;
        }
    }
    return HOOK_CONTINUE;
}

void dynalfos_fight_run_post(ModContext*, void* args, void*, void*) {
    auto* mf = mods::arg<e_mf_class*>(args, 0);
    if (!enabled_in_gameplay() || !mf || !mf->mpModelMorf) return;
    fopEn_enemy_c* enemy = &mf->actor;
    if (mf->mAction != 3 || mf->field_0x5b4 != 1 || mf->mObjAcch.ChkWallHit() != 0) return;

    const Decision d = g_model.decision_for(
        static_cast<uint32_t>(fopAcM_GetID(enemy)), reinterpret_cast<uintptr_t>(enemy));
    if (d.intent == Intent::FlankLeft || d.intent == Intent::FlankRight) {
        const s16 flankHeading = static_cast<s16>(mf->mYAngleToPlayer + d.steerOffsetAngle);
        if (safe_ground_at_heading(enemy, flankHeading, 180.0f)) {
            enemy->current.angle.y = flankHeading;
            enemy->speedF = std::clamp(enemy->speedF, 9.0f, 14.0f);
        }
    } else if (d.role == Role::Support && d.intent == Intent::Pressure &&
               mf->mPlayerDistance < profiles::kDynalfos.supportPreferredRange) {
        enemy->speedF = std::min(enemy->speedF, 3.0f);
    }
}

// --- Darknut (daB_TN_c) ---
HookAction darknut_action_pre(ModContext*, void* args, void*, void*) {
    auto* tn = mods::arg<daB_TN_c*>(args, 0);
    if (!enabled_in_gameplay() || !tn || !tn->mpModelMorf1 || !tn->mpModelMorf2) {
        return HOOK_CONTINUE;
    }

    const int act = tn->mActionMode1;
    EnemyObservation obs{};
    obs.actorId = static_cast<uint32_t>(fopAcM_GetID(tn));
    obs.generation = reinterpret_cast<uintptr_t>(tn);
    obs.profileName = fpcNm_B_TN_e;
    obs.distanceToPlayer = fopAcM_searchPlayerDistanceXZ(tn);
    obs.relativeAngleToPlayer =
        static_cast<int16_t>(fopAcM_searchPlayerAngleY(tn) - tn->shape_angle.y);
    obs.alive = tn->health > 0 && act != daB_TN_c::ACT_ENDING && !tn->mDisappear;
    obs.alert = (act >= daB_TN_c::ACT_CHASEH && act <= daB_TN_c::ACT_DAMAGEH) ||
                (act >= daB_TN_c::ACT_CHASEL && act <= daB_TN_c::ACT_DAMAGEL) ||
                act == daB_TN_c::ACT_YOROKE;
    obs.hasLineOfSight = line_of_sight(tn);
    obs.inCommittedAttack = act == daB_TN_c::ACT_ATTACKH || act == daB_TN_c::ACT_ATTACKSHIELDH ||
                            act == daB_TN_c::ACT_ATTACKL || act == daB_TN_c::ACT_ATTACKSHIELDL;
    obs.inDamageOrDown = act == daB_TN_c::ACT_DAMAGEH || act == daB_TN_c::ACT_DAMAGEL ||
                         act == daB_TN_c::ACT_YOROKE || tn->mInvincibilityTimer > 0;
    obs.inScriptedOrTransition = act == daB_TN_c::ACT_ROOMDEMO || act == daB_TN_c::ACT_OPENING ||
                                 act == daB_TN_c::ACT_CHANGEDEMO || act == daB_TN_c::ACT_ENDING ||
                                 tn->mInactive;

    g_model.observe(obs, profiles::kDarknut);
    const Decision d = g_model.decision_for(obs.actorId, obs.generation);

    if (act == daB_TN_c::ACT_CHASEH || act == daB_TN_c::ACT_CHASEL) {
        if (!d.hasAttackReservation) {
            tn->mTimer3 = std::max(tn->mTimer3, 18);
            // Keep unreserved multi-Darknut teammates out of the < 250 close-range shield-bash
            // trigger zone by encouraging native backstep / lateral strafe spacing.
            if (obs.distanceToPlayer < 270.0f && act == daB_TN_c::ACT_CHASEH &&
                tn->mActionMode2 != daB_TN_c::ACTION2_3_e &&
                tn->mActionMode2 != daB_TN_c::ACTION2_4_e &&
                tn->mActionMode2 < daB_TN_c::ACTION2_100_e) {
                tn->mActionMode2 = daB_TN_c::ACTION2_3_e;
            }
        } else if (d.intent == Intent::PunishHeal) {
            tn->mTimer3 = 0;
        } else if (d.intent == Intent::Attack && tn->mTimer3 > 12) {
            tn->mTimer3 = 12;
        }
    }
    return HOOK_CONTINUE;
}

void on_save_loaded(ModContext*, uint32_t, void*) {
    reset();
}

}  // namespace

void tick(const daAlink_c* link) {
    if (!is_active() || !tuning::get().sharedEnemyAi) {
        reset();
        return;
    }
    sync_scene();

    if (!player::gameplay_running() || dComIfGp_event_runCheck()) {
        g_model.reset();
        return;
    }

    PlayerSnapshot snapshot{};
    snapshot.valid = link != nullptr && dComIfGs_getLife() > 0;
    if (snapshot.valid) {
        auto* mutableLink = const_cast<daAlink_c*>(link);
        snapshot.wolf = mutableLink->checkWolf() != 0;
        snapshot.attacking = combat::attack_context::player_visibly_attacking(link);
        snapshot.guarding = !snapshot.wolf &&
                            (link->mProcID == daAlink_c::PROC_GUARD_SLIP ||
                             mutableLink->checkUpperGuardAnime() != 0);
        snapshot.healingVisibleTicks = combat::attack_context::observable_healing_ticks();
    }

    DirectorConfig cfg{};
    cfg.maxSimultaneousAttackers =
        static_cast<int>(std::clamp<int64_t>(tuning::get().maxSimultaneousAttackers, 1, 4));
    cfg.healReactionDelayTicks =
        std::max(1, static_cast<int>((tuning::get().aiHealReactionMs * 30 + 999) / 1000));

    g_model.step(snapshot, cfg);
}

void reset() {
    g_model.reset();
    g_stage.clear();
    g_room = -1;
}

void notify_deleted(const fopAc_ac_c* actor) {
    if (!actor) return;
    g_model.remove(static_cast<uint32_t>(fopAcM_GetID(const_cast<fopAc_ac_c*>(actor))));
}

bool manages(const fopAc_ac_c* actor) {
    if (!enabled_in_gameplay() || !actor) return false;
    const int name = fopAcM_GetName(const_cast<fopAc_ac_c*>(actor));
    return profiles::profile_for(name) != nullptr;
}

Decision decision_for(const fopAc_ac_c* actor) {
    if (!enabled_in_gameplay() || !actor) return {};
    return g_model.decision_for(
        static_cast<uint32_t>(fopAcM_GetID(const_cast<fopAc_ac_c*>(actor))),
        reinterpret_cast<uintptr_t>(actor));
}

ModResult install() {
    ModResult r = mods::hook::add_pre<BokoblinAction>(bokoblin_action_pre);
    if (r == MOD_OK) r = mods::hook::add_post<BokoblinFind>(bokoblin_find_post);
    if (r == MOD_OK) r = mods::hook::add_pre<LizalfosAction>(lizalfos_action_pre);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::LizalfosFightRun>(lizalfos_fight_run_post);
    if (r == MOD_OK) r = mods::hook::add_pre<DynalfosAction>(dynalfos_action_pre);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::DynalfosFightRun>(dynalfos_fight_run_post);
    if (r == MOD_OK) r = mods::hook::add_pre<DarknutAction>(darknut_action_pre);
    if (r == MOD_OK) {
        r = svc_save->observe_saves(mod_ctx, on_save_loaded, on_save_loaded, nullptr, nullptr, nullptr);
    }
    return r;
}

}  // namespace remaster::ai::director
