#include "combat/stance_adapters.hpp"

#include <algorithm>
#include <map>
#include <vector>

#include "SSystem/SComponent/c_counter.h"
#include "ai/director.hpp"
#include "combat/attack_context.hpp"
#include "combat/item_roles.hpp"
#include "combat/stance_model.hpp"
#include "combat/wolf_combat.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_b_tn.h"
#include "d/actor/d_a_e_dn.h"
#include "d/actor/d_a_e_mf.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "progression/medallions.hpp"
#include "services.hpp"

namespace remaster::combat::stance::adapters {
namespace {

DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_dn.cpp#damage_check", void(e_dn_class*), LizalfosDamage);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_dn.cpp#daE_DN_Delete", int(e_dn_class*), DeleteLizalfos);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_mf.cpp#damage_check", void(e_mf_class*), DynalfosDamage);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_mf.cpp#daE_MF_Delete", int(e_mf_class*), DeleteDynalfos);
DEFINE_HOOK(&daB_TN_c::damage_check, DarknutDamage);
DEFINE_HOOK(&daB_TN_c::_delete, DeleteDarknut);

// Shared Lizalfos / Dynalfos native action constants.
constexpr s16 kLizardAttack0 = 4;
constexpr s16 kLizardAttack = 5;
constexpr s16 kLizardTailAttack = 6;
constexpr s16 kLizardJump = 8;
constexpr s16 kLizardDrawback = 12;
constexpr s16 kLizardWolfBite = 13;
constexpr s16 kLizardSmallDamage = 20;
constexpr s16 kLizardBigDamage = 21;
constexpr s16 kLizardFirstTransition = 23;

struct Entry {
    fopAc_ac_c* actor = nullptr;
    State state;
    uint64_t lastParry = 0;
    uint64_t attackingBash = 0;
    uint32_t bashFrame = 0;
};

std::map<fpc_ProcID, Entry> g_states;

struct Contact {
    fopAc_ac_c* actor = nullptr;
    uint64_t serial = 0;
    float impact = 0.0f;
    bool bash = false;
    bool attacking = false;
    roles::CombatItem item = roles::CombatItem::None;
};

std::vector<Contact> g_dnContacts;
std::vector<Contact> g_mfContacts;
std::vector<Contact> g_tnContacts;

bool active() {
    return is_active() && tuning::get().hiddenStance;
}

Entry& entry_for(fopAc_ac_c* actor) {
    auto& entry = g_states[fopAcM_GetID(actor)];
    if (entry.actor != actor) {
        entry = {actor, {}};
    }
    return entry;
}

bool melee_sword_or_shield(dCcD_GObjInf* collider) {
    if (!collider) return false;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        return !wolf_combat::is_wolf_latch_active(link) &&
               wolf_combat::valid_wolf_melee_collider(link, collider);
    }
    return collider->ChkAtType(AT_TYPE_NORMAL_SWORD | AT_TYPE_MASTER_SWORD | AT_TYPE_SHIELD_ATTACK) != 0;
}

// --- Lizalfos (e_dn_class) ---

bool dn_attacking_action(s16 action) {
    return action == kLizardAttack0 || action == kLizardAttack ||
           action == kLizardTailAttack || action == kLizardJump;
}

bool dn_eligible(e_dn_class* dn) {
    return active() && player::input_allowed() && dn != nullptr && dn->anm_p != nullptr &&
           dn->actor.health > 1 && dn->death_flag == 0 && dn->status == 0 &&
           dn->action >= 0 && dn->action < kLizardFirstTransition &&
           dn->action != kLizardBigDamage && dn->action != kLizardWolfBite &&
           !dn->actor.checkCutDownHitFlg();
}

float dn_resistance() {
    return static_cast<float>(std::max<int64_t>(20, tuning::get().lizalfosStance));
}

void dn_break_stance(e_dn_class* dn) {
    fopEn_enemy_c* actor = &dn->actor;
    dn->field_0x750 = static_cast<s16>((actor->shape_angle.y - 0x8000) - dn->at_info.mHitDirection.y);
    dn->field_0x74c = 150.0f;
    dn->action = kLizardBigDamage;
    dn->mode = 0;
    dn->field_0x724.y = dn->at_info.mHitDirection.y;
    actor->speed.y = 25.0f;
    actor->speedF = 0.0f;
    dn->field_0x704 = -20.0f;
    dn->unk_timer_4 = 50;
    dn->field_0x70e = 0;
    dn->field_0x710 = 0;
    dn->invulnerability_timer = 1000;
}

void dn_force_flinch(e_dn_class* dn) {
    fopEn_enemy_c* actor = &dn->actor;
    dn->action = kLizardSmallDamage;
    dn->mode = 0;
    dn->unk_timer_4 = 50;
    if (dn->snap_angle_y_flag != 0) {
        actor->current.angle.y = actor->shape_angle.y;
    }
    dn->field_0x750 = static_cast<s16>((actor->shape_angle.y - 0x8000) - dn->at_info.mHitDirection.y);
    dn->field_0x74c = 150.0f;
    dn->field_0x704 = 0.0f;
    dn->field_0x708 = 25.0f;
    dn->field_0x70c = dn->at_info.mHitDirection.y;
    actor->speed.y = 0.0f;
    actor->speedF = 0.0f;
    dn->invulnerability_timer = 10;
    actor->offHeadLockFlg();
}

void dn_parry_drawback(e_dn_class* dn) {
    fopEn_enemy_c* actor = &dn->actor;
    dn->action = kLizardDrawback;
    dn->mode = 0;
    if (dn->snap_angle_y_flag != 0) {
        actor->current.angle.y = actor->shape_angle.y;
    }
    dn->field_0x750 = static_cast<s16>((actor->shape_angle.y - 0x8000) - dn->at_info.mHitDirection.y);
    dn->field_0x74c = 100.0f;
    dn->invulnerability_timer = 10;
    actor->onHeadLockFlg();
}

HookAction before_dn_damage(ModContext*, void* args, void*, void*) {
    auto* dn = mods::arg<e_dn_class*>(args, 0);
    g_dnContacts.push_back({});
    if (!dn_eligible(dn) ||
        (dn->invulnerability_timer != 0 && !(dn->action == 7 && dn->tate_sph.ChkTgHit() != 0))) {
        return HOOK_CONTINUE;
    }
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    if (dn->invulnerability_timer == 0) {
        for (int i = 0; i <= 2; ++i) {
            if (dn->cc_sph[i].ChkTgHit() != 0) {
                collider = static_cast<dCcD_GObjInf*>(dn->cc_sph[i].GetTgHitObj());
                owner = dn->cc_sph[i].GetTgHitAc();
                break;
            }
        }
    }
    if (!collider && dn->tate_sph.ChkTgHit() != 0) {
        collider = static_cast<dCcD_GObjInf*>(dn->tate_sph.GetTgHitObj());
        owner = dn->tate_sph.GetTgHitAc();
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_dnContacts.back() = {
            &dn->actor,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            dn_attacking_action(dn->action),
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_dnContacts.back() = {
            &dn->actor,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            dn_attacking_action(dn->action),
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_dn_damage(ModContext*, void* args, void*, void*) {
    if (g_dnContacts.empty()) return;
    const Contact hit = g_dnContacts.back();
    g_dnContacts.pop_back();
    auto* dn = mods::arg<e_dn_class*>(args, 0);
    if (!active() || !dn || hit.actor != &dn->actor || hit.impact <= 0.0f || dn->actor.health <= 1) {
        return;
    }
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) {
            wolf_combat::on_lunge_counter_success();
        }
    }
    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool dnShieldSmash = isItem && spec.breaksArmorGuard && dn->action == 7;
    if (!dnShieldSmash && (dn->invulnerability_timer <= 0 ||
        (dn->action != kLizardDrawback && dn->action != kLizardSmallDamage &&
         dn->action != kLizardBigDamage))) {
        return;
    }

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(&dn->actor, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }
    if (dnShieldSmash) {
        dn->tate_sph.ClrTgHit();
    }

    Entry& entry = entry_for(&dn->actor);
    const bool broken = entry.state.contact(serial, hit.impact, dn_resistance());
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    if (broken) {
        dn_break_stance(dn);
    } else if (isItem && (dnShieldSmash || spec.grantsHeadLockOpening ||
                          (hit.attacking && spec.interruptsWindup))) {
        dn->at_info.mHitDirection.y = fopAcM_searchPlayerAngleY(&dn->actor);
        dn_parry_drawback(dn);
    } else if (!isItem && hit.bash && tuning::get().combatTechniques &&
               entry.lastParry != serial) {
        // Reserve the Helm Splitter drawback opening for an actual timed parry.
        dn_force_flinch(dn);
    } else if (!isItem && dn->action == kLizardBigDamage) {
        // Stance owns knockdown on non-lethal sword finishers.
        dn_force_flinch(dn);
    }
}

HookAction deleted_dn(ModContext*, void* args, void*, void*) {
    auto* dn = mods::arg<e_dn_class*>(args, 0);
    if (dn) {
        g_states.erase(fopAcM_GetID(&dn->actor));
        ai::director::notify_deleted(&dn->actor);
        item_roles::notify_deleted(&dn->actor);
    }
    return HOOK_CONTINUE;
}

// --- Dynalfos (e_mf_class) ---

bool mf_attacking_action(s16 action) {
    return action == kLizardAttack || action == kLizardTailAttack || action == kLizardJump;
}

bool mf_eligible(e_mf_class* mf) {
    return active() && player::input_allowed() && mf != nullptr && mf->mpModelMorf != nullptr &&
           mf->actor.health > 1 && mf->field_0x6a4 == 0 && mf->field_0x728 == 0 &&
           mf->mAction >= 0 && mf->mAction < kLizardFirstTransition &&
           mf->mAction != kLizardBigDamage && mf->mAction != kLizardWolfBite &&
           !mf->actor.checkCutDownHitFlg();
}

float mf_resistance() {
    return static_cast<float>(std::max<int64_t>(25, tuning::get().dynalfosStance));
}

void mf_break_stance(e_mf_class* mf) {
    fopEn_enemy_c* actor = &mf->actor;
    mf->field_0x730 = static_cast<s16>((actor->shape_angle.y - 0x8000) - mf->mAtInfo.mHitDirection.y);
    mf->field_0x72c = 150.0f;
    mf->mAction = kLizardBigDamage;
    mf->field_0x5b4 = 0;
    mf->field_0x704.y = mf->mAtInfo.mHitDirection.y;
    actor->speed.y = 25.0f;
    actor->speedF = 0.0f;
    mf->field_0x6e4 = -20.0f;
    mf->field_0x808 = 50;
    mf->field_0x6ee = 0;
    mf->field_0x6f0 = 0;
    mf->field_0x6c8 = 1000;
}

void mf_force_flinch(e_mf_class* mf) {
    fopEn_enemy_c* actor = &mf->actor;
    mf->mAction = kLizardSmallDamage;
    mf->field_0x5b4 = 0;
    mf->field_0x808 = 50;
    if (mf->field_0x80e != 0) {
        actor->current.angle.y = actor->shape_angle.y;
    }
    mf->field_0x730 = static_cast<s16>((actor->shape_angle.y - 0x8000) - mf->mAtInfo.mHitDirection.y);
    mf->field_0x72c = 150.0f;
    mf->field_0x6e4 = 0.0f;
    mf->field_0x6e8 = 25.0f;
    mf->field_0x6ec = mf->mAtInfo.mHitDirection.y;
    actor->speed.y = 0.0f;
    actor->speedF = 0.0f;
    mf->field_0x6c8 = 10;
    actor->offHeadLockFlg();
}

void mf_parry_drawback(e_mf_class* mf) {
    fopEn_enemy_c* actor = &mf->actor;
    mf->mAction = kLizardDrawback;
    mf->field_0x5b4 = 0;
    if (mf->field_0x80e != 0) {
        actor->current.angle.y = actor->shape_angle.y;
    }
    mf->field_0x730 = static_cast<s16>((actor->shape_angle.y - 0x8000) - mf->mAtInfo.mHitDirection.y);
    mf->field_0x72c = 100.0f;
    mf->field_0x6c8 = 10;
    actor->onHeadLockFlg();
}

HookAction before_mf_damage(ModContext*, void* args, void*, void*) {
    auto* mf = mods::arg<e_mf_class*>(args, 0);
    g_mfContacts.push_back({});
    if (!mf_eligible(mf) ||
        (mf->field_0x6c8 != 0 && !(mf->mAction == 7 && mf->field_0xf5c.ChkTgHit() != 0))) {
        return HOOK_CONTINUE;
    }
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    if (mf->field_0x6c8 == 0) {
        for (int i = 0; i <= 2; ++i) {
            if (mf->field_0xa7c[i].ChkTgHit() != 0) {
                collider = static_cast<dCcD_GObjInf*>(mf->field_0xa7c[i].GetTgHitObj());
                owner = mf->field_0xa7c[i].GetTgHitAc();
                break;
            }
        }
    }
    if (!collider && mf->field_0xf5c.ChkTgHit() != 0) {
        collider = static_cast<dCcD_GObjInf*>(mf->field_0xf5c.GetTgHitObj());
        owner = mf->field_0xf5c.GetTgHitAc();
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_mfContacts.back() = {
            &mf->actor,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            mf_attacking_action(mf->mAction),
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_mfContacts.back() = {
            &mf->actor,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            mf_attacking_action(mf->mAction),
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_mf_damage(ModContext*, void* args, void*, void*) {
    if (g_mfContacts.empty()) return;
    const Contact hit = g_mfContacts.back();
    g_mfContacts.pop_back();
    auto* mf = mods::arg<e_mf_class*>(args, 0);
    if (!active() || !mf || hit.actor != &mf->actor || hit.impact <= 0.0f || mf->actor.health <= 1) {
        return;
    }
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) {
            wolf_combat::on_lunge_counter_success();
        }
    }
    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool mfShieldSmash = isItem && spec.breaksArmorGuard && mf->mAction == 7;
    if (!mfShieldSmash && (mf->field_0x6c8 <= 0 ||
        (mf->mAction != kLizardDrawback && mf->mAction != kLizardSmallDamage &&
         mf->mAction != kLizardBigDamage))) {
        return;
    }

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(&mf->actor, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }
    if (mfShieldSmash) {
        mf->field_0xf5c.ClrTgHit();
    }

    Entry& entry = entry_for(&mf->actor);
    const bool broken = entry.state.contact(serial, hit.impact, mf_resistance());
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    if (broken) {
        mf_break_stance(mf);
    } else if (isItem && (mfShieldSmash || spec.grantsHeadLockOpening ||
                          (hit.attacking && spec.interruptsWindup))) {
        mf->mAtInfo.mHitDirection.y = fopAcM_searchPlayerAngleY(&mf->actor);
        mf_parry_drawback(mf);
    } else if (!isItem && hit.bash && tuning::get().combatTechniques &&
               entry.lastParry != serial) {
        mf_force_flinch(mf);
    } else if (!isItem && mf->mAction == kLizardBigDamage) {
        mf_force_flinch(mf);
    }
}

HookAction deleted_mf(ModContext*, void* args, void*, void*) {
    auto* mf = mods::arg<e_mf_class*>(args, 0);
    if (mf) {
        g_states.erase(fopAcM_GetID(&mf->actor));
        ai::director::notify_deleted(&mf->actor);
        item_roles::notify_deleted(&mf->actor);
    }
    return HOOK_CONTINUE;
}

// --- Darknut (daB_TN_c) ---

bool tn_combat_phase(int act) {
    return (act >= daB_TN_c::ACT_WAITH && act < daB_TN_c::ACT_CHANGEDEMO) ||
           (act >= daB_TN_c::ACT_CHASEL && act != daB_TN_c::ACT_ENDING);
}

bool tn_attacking_action(int act) {
    return act == daB_TN_c::ACT_ATTACKH || act == daB_TN_c::ACT_ATTACKSHIELDH ||
           act == daB_TN_c::ACT_ATTACKL || act == daB_TN_c::ACT_ATTACKSHIELDL;
}

bool tn_eligible(daB_TN_c* tn) {
    return active() && player::input_allowed() && tn != nullptr &&
           tn->mpModelMorf1 != nullptr && tn->mpModelMorf2 != nullptr &&
           tn->health > 1 && !tn->mDisappear && !tn->mInactive &&
           tn_combat_phase(tn->mActionMode1);
}

float tn_resistance(const daB_TN_c* tn) {
    const float base = static_cast<float>(std::max<int64_t>(30, tuning::get().darknutStance));
    return tn->mActionMode1 >= daB_TN_c::ACT_CHASEL ? base * 0.85f : base;
}

void tn_break_stance(daB_TN_c* tn) {
    if (tn->mActionMode1 < daB_TN_c::ACT_CHANGEDEMO) {
        // Phase 1 Armored: open armor shield (mTimer12) and force native guard-damage stagger
        // with native Helm Splitter head-lock.
        tn->mTimer12 = std::max<u8>(tn->mTimer12, 75);
        tn->field_0xaa8 = true;
        tn->setActionMode(daB_TN_c::ACT_GUARDH, daB_TN_c::ACTION2_0_e);
    } else if (tn->mActionMode1 != daB_TN_c::ACT_ENDING) {
        // Phase 2 Unarmored: full off-balance stagger (BCK_TNB_DOWN_SIPPU) with sword guard lowered.
        tn->setActionMode(daB_TN_c::ACT_YOROKE, daB_TN_c::ACTION2_0_e);
    }
}

HookAction before_tn_damage(ModContext*, void* args, void*, void*) {
    auto* tn = mods::arg<daB_TN_c*>(args, 0);
    g_tnContacts.push_back({});
    if (!tn_eligible(tn) || tn->mInvincibilityTimer != 0) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    if (tn->mSphC.ChkTgHit()) {
        collider = static_cast<dCcD_GObjInf*>(tn->mSphC.GetTgHitObj());
        owner = tn->mSphC.GetTgHitAc();
    }
    for (int i = 0; i < 3 && !collider; ++i) {
        if (tn->mSphA[i].ChkTgHit()) {
            collider = static_cast<dCcD_GObjInf*>(tn->mSphA[i].GetTgHitObj());
            owner = tn->mSphA[i].GetTgHitAc();
        }
    }
    for (int i = 0; i < 3 && !collider; ++i) {
        if (tn->mSphB[i].ChkTgHit()) {
            collider = static_cast<dCcD_GObjInf*>(tn->mSphB[i].GetTgHitObj());
            owner = tn->mSphB[i].GetTgHitAc();
        }
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_tnContacts.back() = {
            tn,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            tn_attacking_action(tn->mActionMode1),
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_tnContacts.back() = {
            tn,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            tn_attacking_action(tn->mActionMode1),
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_tn_damage(ModContext*, void* args, void*, void*) {
    if (g_tnContacts.empty()) return;
    const Contact hit = g_tnContacts.back();
    g_tnContacts.pop_back();
    auto* tn = mods::arg<daB_TN_c*>(args, 0);
    if (!active() || !tn || hit.actor != tn || hit.impact <= 0.0f || tn->health <= 1) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) {
            wolf_combat::on_lunge_counter_success();
        }
    }
    // Never interrupt armor-shedding transition or lethal death sequence.
    if (tn->mActionMode1 == daB_TN_c::ACT_CHANGEDEMO ||
        tn->mActionMode1 == daB_TN_c::ACT_ENDING ||
        !tn_combat_phase(tn->mActionMode1)) {
        return;
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool damagedReaction = tn->mActionMode1 == daB_TN_c::ACT_DAMAGEH ||
                                 tn->mActionMode1 == daB_TN_c::ACT_DAMAGEL ||
                                 tn->mActionMode1 == daB_TN_c::ACT_YOROKE ||
                                 tn->mInvincibilityTimer > 0;
    const bool syntheticItemGuard =
        isItem && !damagedReaction &&
        (hit.item == roles::CombatItem::DominionRod ||
         (tn->mActionMode1 < daB_TN_c::ACT_CHANGEDEMO && hit.attacking && spec.interruptsWindup) ||
         (tn->mActionMode1 >= daB_TN_c::ACT_CHANGEDEMO && spec.breaksArmorGuard));
    const bool guardedReaction = tn->mActionMode1 == daB_TN_c::ACT_GUARDH ||
                                 tn->mActionMode1 == daB_TN_c::ACT_GUARDL ||
                                 tn->mTimer9 > 0 ||
                                 syntheticItemGuard;
    if (!guardedReaction && !damagedReaction) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(tn, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(tn);
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    // Blocked sword strikes apply 65% posture pressure; armor-breaking items (Ball & Chain,
    // Bombs, Clawshot) deal full 100% posture pressure and force guard openings!
    const float effectiveImpact =
        (guardedReaction && !(isItem && spec.breaksArmorGuard)) ? hit.impact * 0.65f : hit.impact;
    const bool broken = entry.state.contact(serial, effectiveImpact, tn_resistance(tn));
    if (broken) {
        tn_break_stance(tn);
    } else if (isItem && spec.breaksArmorGuard) {
        if (tn->mActionMode1 < daB_TN_c::ACT_CHANGEDEMO) {
            tn->mTimer12 = std::max<u8>(tn->mTimer12, 60);
            tn->field_0xaa8 = true;
            tn->setActionMode(daB_TN_c::ACT_GUARDH, daB_TN_c::ACTION2_0_e);
        } else {
            tn->setActionMode(daB_TN_c::ACT_GUARDL, daB_TN_c::ACTION2_10_e);
        }
    } else if (isItem && hit.attacking && spec.interruptsWindup &&
               tn->mActionMode1 < daB_TN_c::ACT_CHANGEDEMO) {
        tn->mTimer12 = std::max<u8>(tn->mTimer12, 35);
        tn->mTimer9 = std::max<u8>(tn->mTimer9, 15);
    } else if (hit.item == roles::CombatItem::DominionRod) {
        if (tn->mActionMode1 < daB_TN_c::ACT_CHANGEDEMO) {
            tn->mTimer9 = std::max<u8>(tn->mTimer9, 15);
        } else {
            tn->setActionMode(daB_TN_c::ACT_GUARDL, daB_TN_c::ACTION2_10_e);
        }
    } else if (!isItem && hit.bash && tuning::get().combatTechniques &&
               entry.lastParry != serial &&
               tn->mActionMode1 == daB_TN_c::ACT_GUARDH) {
        // Reserve the Armored Darknut guard-damage Helm Splitter lock for timed parries.
        tn->field_0xaa8 = false;
    }
}

HookAction deleted_tn(ModContext*, void* args, void*, void*) {
    auto* tn = mods::arg<daB_TN_c*>(args, 0);
    if (tn) {
        g_states.erase(fopAcM_GetID(tn));
        ai::director::notify_deleted(tn);
        item_roles::notify_deleted(tn);
    }
    return HOOK_CONTINUE;
}

void on_save_loaded(ModContext*, uint32_t, void*) {
    reset();
}

}  // namespace

bool owns(fopAc_ac_c* actor) {
    if (!active() || !actor) return false;
    switch (fopAcM_GetName(actor)) {
    case fpcNm_E_DN_e:
    case fpcNm_E_MF_e:
    case fpcNm_B_TN_e:
        return true;
    default:
        return false;
    }
}

bool parry(fopAc_ac_c* attacker, daAlink_c* link) {
    if (!tuning::get().combatTechniques || !owns(attacker) || !link ||
        (link->checkWolf() && !wolf_combat::in_lunge_counter_window(link)) ||
        !player::input_allowed()) {
        return false;
    }
    const uint64_t serial = attack_context::attack_serial();
    if (!serial) return false;
    const float parryImpact = 45.0f * progression::medallions::posture_scale(link->checkWolf());

    const int name = fopAcM_GetName(attacker);
    if (name == fpcNm_E_DN_e) {
        auto* dn = reinterpret_cast<e_dn_class*>(attacker);
        if (!dn->anm_p || dn->actor.health <= 1 || dn->death_flag != 0 ||
            dn->actor.checkCutDownHitFlg()) {
            return false;
        }
        Entry& entry = entry_for(&dn->actor);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               (dn->action == kLizardSmallDamage || dn->action == kLizardBigDamage ||
                                dn->action == kLizardDrawback);
        if (!dn_attacking_action(dn->action) && !bashFirst) return false;
        entry.lastParry = serial;
        if (bashFirst && dn->action == kLizardBigDamage) return true;

        dn->at_info.mHitDirection.y = fopAcM_searchPlayerAngleY(&dn->actor);
        const bool broken = entry.state.contact(serial, parryImpact, dn_resistance());
        if (broken) dn_break_stance(dn);
        else dn_parry_drawback(dn);
        return true;
    }

    if (name == fpcNm_E_MF_e) {
        auto* mf = reinterpret_cast<e_mf_class*>(attacker);
        if (!mf->mpModelMorf || mf->actor.health <= 1 || mf->field_0x6a4 != 0 ||
            mf->actor.checkCutDownHitFlg()) {
            return false;
        }
        Entry& entry = entry_for(&mf->actor);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               (mf->mAction == kLizardSmallDamage || mf->mAction == kLizardBigDamage ||
                                mf->mAction == kLizardDrawback);
        if (!mf_attacking_action(mf->mAction) && !bashFirst) return false;
        entry.lastParry = serial;
        if (bashFirst && mf->mAction == kLizardBigDamage) return true;

        mf->mAtInfo.mHitDirection.y = fopAcM_searchPlayerAngleY(&mf->actor);
        const bool broken = entry.state.contact(serial, parryImpact, mf_resistance());
        if (broken) mf_break_stance(mf);
        else mf_parry_drawback(mf);
        return true;
    }

    if (name == fpcNm_B_TN_e) {
        auto* tn = static_cast<daB_TN_c*>(attacker);
        if (!tn_eligible(tn)) return false;
        Entry& entry = entry_for(tn);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               (tn->mActionMode1 == daB_TN_c::ACT_GUARDH ||
                                tn->mActionMode1 == daB_TN_c::ACT_GUARDL ||
                                tn->mActionMode1 == daB_TN_c::ACT_YOROKE);
        if (!tn_attacking_action(tn->mActionMode1) && !bashFirst) return false;
        entry.lastParry = serial;
        if (bashFirst && tn->mActionMode1 == daB_TN_c::ACT_YOROKE) return true;

        const bool broken = entry.state.contact(serial, parryImpact, tn_resistance(tn));
        if (broken) {
            tn_break_stance(tn);
        } else if (tn->mActionMode1 < daB_TN_c::ACT_CHANGEDEMO) {
            // Timed parry against Armored Darknut opens armor guard briefly and triggers
            // native BCK_TNA_GUARD_DAMAGE + Helm Splitter head-lock.
            tn->mTimer12 = std::max<u8>(tn->mTimer12, 45);
            tn->field_0xaa8 = true;
            tn->setActionMode(daB_TN_c::ACT_GUARDH, daB_TN_c::ACTION2_0_e);
        } else {
            // Timed parry against Unarmored Darknut triggers BCK_TNB_DOWN recoil step-back
            // with sword guard lowered (field_0xa91 = false).
            tn->setActionMode(daB_TN_c::ACT_GUARDL, daB_TN_c::ACTION2_10_e);
        }
        return true;
    }

    return false;
}

void tick() {
    if (!active()) {
        g_states.clear();
        return;
    }
    if (!player::input_allowed()) return;
    for (auto it = g_states.begin(); it != g_states.end();) {
        if (fopAcM_SearchByID(it->first) != it->second.actor) {
            it = g_states.erase(it);
        } else {
            it->second.state.tick();
            ++it;
        }
    }
}

void reset() {
    g_states.clear();
    g_dnContacts.clear();
    g_mfContacts.clear();
    g_tnContacts.clear();
}

ModResult install() {
    ModResult r = mods::hook::add_pre<LizalfosDamage>(before_dn_damage);
    if (r == MOD_OK) r = mods::hook::add_post<LizalfosDamage>(after_dn_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteLizalfos>(deleted_dn);
    if (r == MOD_OK) r = mods::hook::add_pre<DynalfosDamage>(before_mf_damage);
    if (r == MOD_OK) r = mods::hook::add_post<DynalfosDamage>(after_mf_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteDynalfos>(deleted_mf);
    if (r == MOD_OK) r = mods::hook::add_pre<DarknutDamage>(before_tn_damage);
    if (r == MOD_OK) r = mods::hook::add_post<DarknutDamage>(after_tn_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteDarknut>(deleted_tn);
    if (r == MOD_OK) {
        r = svc_save->observe_saves(mod_ctx, on_save_loaded, on_save_loaded, nullptr, nullptr, nullptr);
    }
    return r;
}

}  // namespace remaster::combat::stance::adapters
