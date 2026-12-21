#include "combat/secondary_stance.hpp"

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
#include "d/actor/d_a_b_gg.h"
#include "d/actor/d_a_e_gi.h"
#include "d/actor/d_a_e_kk.h"
#include "d/actor/d_a_e_sf.h"
#include "d/d_com_inf_game.h"
#include "d/d_item.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_ext.h"
#include "progression/medallions.hpp"
#include "services.hpp"

namespace remaster::combat::stance::secondary {
namespace {

DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_sf.cpp#damage_check", void(e_sf_class*), StalfosDamage);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_sf.cpp#daE_SF_Delete", int(e_sf_class*), DeleteStalfos);
DEFINE_HOOK(&daE_KK_c::damage_check, ChilfosDamage);
DEFINE_HOOK(&daE_KK_c::_delete, DeleteChilfos);
DEFINE_HOOK(&daB_GG_c::Guard, AeralfosDamage);
DEFINE_HOOK(&daB_GG_c::Delete, DeleteAeralfos);
DEFINE_HOOK(&daE_GI_c::damage_check, RedeadDamage);
DEFINE_HOOK(&daE_GI_c::_delete, DeleteRedead);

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

std::vector<Contact> g_sfContacts;
std::vector<Contact> g_kkContacts;
std::vector<Contact> g_ggContacts;
std::vector<Contact> g_giContacts;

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

// --- 1. Stalfos (e_sf_class, fpcNm_E_SF_e) ---
constexpr s16 kSfAttack0 = 4;
constexpr s16 kSfAttack = 5;
constexpr s16 kSfGuard = 7;
constexpr s16 kSfDrawback = 8;
constexpr s16 kSfSmallDamage = 20;
constexpr s16 kSfCrash = 0x1E;

bool sf_attacking(s16 action) {
    return action == kSfAttack0 || action == kSfAttack;
}

bool sf_eligible(e_sf_class* sf) {
    return active() && player::input_allowed() && sf != nullptr && sf->mpModelMorf != nullptr &&
           sf->mDemoMode == 0 && sf->actor.health > 0 && sf->mAction >= 0 &&
           sf->mAction < kSfCrash && !sf->actor.checkCutDownHitFlg();
}

float sf_resistance() {
    return static_cast<float>(std::max<int64_t>(25, tuning::get().stalfosStance));
}

void sf_crumble(e_sf_class* sf) {
    // Cleanly triggers native ACTION_CRASH bone-pile collapse (0x1E), switching hurt spheres
    // to Bomb-only (0x400020) and preserving D_MN10 tutorial switch/camera and mSwBit!
    sf->mAction = kSfCrash;
    sf->mActionPhase = 0;
    sf->actor.health = 0;
    sf->mInvulnerabilityTimer = 10;
    sf->actor.offHeadLockFlg();
    entry_for(&sf->actor).state = {};
}

void sf_drawback(e_sf_class* sf) {
    sf->mAction = kSfDrawback;
    sf->mActionPhase = 0;
    sf->mInvulnerabilityTimer = 10;
    sf->actor.onHeadLockFlg();
}

HookAction before_sf_damage(ModContext*, void* args, void*, void*) {
    auto* sf = mods::arg<e_sf_class*>(args, 0);
    g_sfContacts.push_back({});
    if (sf && sf->mAction >= kSfCrash) {
        // Reset posture whenever crumbled or reassembling so a reassembled Stalfos starts fresh.
        if (auto it = g_states.find(fopAcM_GetID(&sf->actor)); it != g_states.end()) {
            it->second.state = {};
        }
        return HOOK_CONTINUE;
    }
    if (!sf_eligible(sf) ||
        (sf->mInvulnerabilityTimer != 0 &&
         !(sf->mAction == kSfGuard && sf->mTateSph.ChkTgHit() != 0 && sf->mUnkTimer2 == 0))) {
        return HOOK_CONTINUE;
    }
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    if (sf->mInvulnerabilityTimer == 0) {
        for (int i = 0; i < 3; ++i) {
            if (sf->mCcSphs[i].ChkTgHit() != 0) {
                collider = static_cast<dCcD_GObjInf*>(sf->mCcSphs[i].GetTgHitObj());
                owner = sf->mCcSphs[i].GetTgHitAc();
                break;
            }
        }
    }
    if (!collider && sf->mTateSph.ChkTgHit() != 0) {
        collider = static_cast<dCcD_GObjInf*>(sf->mTateSph.GetTgHitObj());
        owner = sf->mTateSph.GetTgHitAc();
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_sfContacts.back() = {
            &sf->actor,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            sf_attacking(sf->mAction),
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_sfContacts.back() = {
            &sf->actor,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            sf_attacking(sf->mAction),
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_sf_damage(ModContext*, void* args, void*, void*) {
    if (g_sfContacts.empty()) return;
    const Contact hit = g_sfContacts.back();
    g_sfContacts.pop_back();
    auto* sf = mods::arg<e_sf_class*>(args, 0);
    if (!active() || !sf || hit.actor != &sf->actor || hit.impact <= 0.0f) return;
    if (sf->mAction >= kSfCrash || sf->actor.health <= 0) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool shieldHit = sf->mAction == kSfGuard;
    const bool damageHit = sf->mInvulnerabilityTimer > 0 &&
                           (sf->mAction == kSfDrawback || sf->mAction == kSfSmallDamage || shieldHit);
    if (!damageHit && !(isItem && spec.breaksArmorGuard && shieldHit)) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(&sf->actor, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }
    if (shieldHit && isItem && spec.breaksArmorGuard) {
        sf->mTateSph.ClrTgHit();
    }

    Entry& entry = entry_for(&sf->actor);
    const float effective = (shieldHit && !(isItem && spec.breaksArmorGuard)) ? hit.impact * 0.65f : hit.impact;
    const bool broken = entry.state.contact(serial, effective, sf_resistance());
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    if (broken) {
        sf_crumble(sf);
    } else if (isItem && (spec.breaksArmorGuard || spec.grantsHeadLockOpening ||
                          (hit.attacking && spec.interruptsWindup))) {
        sf_drawback(sf);
    } else if (!isItem && hit.bash && tuning::get().combatTechniques &&
               entry.lastParry != serial && sf->mAction == kSfDrawback) {
        sf->mAction = kSfSmallDamage;
        sf->mActionPhase = 0;
        sf->actor.offHeadLockFlg();
    }
}

HookAction deleted_sf(ModContext*, void* args, void*, void*) {
    auto* sf = mods::arg<e_sf_class*>(args, 0);
    if (sf) {
        g_states.erase(fopAcM_GetID(&sf->actor));
        ai::director::notify_deleted(&sf->actor);
        item_roles::notify_deleted(&sf->actor);
    }
    return HOOK_CONTINUE;
}

// --- 2. Chilfos / Ice Spear Warrior (daE_KK_c, fpcNm_E_KK_e) ---

bool kk_attacking(const daE_KK_c* kk) {
    return kk->mActionMode == 8 || (kk->mActionMode == 3 && kk->mMoveMode <= 2);
}

bool kk_eligible(daE_KK_c* kk) {
    // Exclude child ice-javelin projectiles (field_0x679 == 1, mpMorfSO == nullptr) and dormant spawns!
    if (!active() || !player::input_allowed() || !kk || kk->field_0x679 == 1 ||
        !kk->mpMorfSO || !kk->mpWeaponMorfSO) {
        return false;
    }
    if (kk->field_0x679 == 2 && !checkItemGet(dItemNo_IRONBALL_e, 1)) {
        return false;
    }
    return kk->health > 1 && kk->mActionMode >= 0 && kk->mActionMode != 1 &&
           kk->mActionMode != 9 && kk->mActionMode < 10 && !kk->checkCutDownHitFlg();
}

float kk_resistance() {
    return static_cast<float>(std::max<int64_t>(25, tuning::get().chilfosStance));
}

void kk_break_stance(daE_KK_c* kk) {
    if (kk->field_0x67d == 0) {
        // Armed: shatter its ice spear cleanly!
        kk->setActionMode(7, 0);
    } else {
        // Disarmed: open full stagger + native Helm Splitter shatter lock!
        kk->setActionMode(5, 0);
        kk->onHeadLockFlg();
    }
}

HookAction before_kk_damage(ModContext*, void* args, void*, void*) {
    auto* kk = mods::arg<daE_KK_c*>(args, 0);
    g_kkContacts.push_back({});
    if (!kk_eligible(kk) || kk->mDamageTimer != 0 || !kk->mCyl.ChkTgHit()) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    auto* collider = static_cast<dCcD_GObjInf*>(kk->mCyl.GetTgHitObj());
    fopAc_ac_c* owner = kk->mCyl.GetTgHitAc();
    if (owner == link && melee_sword_or_shield(collider)) {
        g_kkContacts.back() = {
            kk,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            kk_attacking(kk),
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_kkContacts.back() = {
            kk,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            kk_attacking(kk),
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_kk_damage(ModContext*, void* args, void*, void*) {
    if (g_kkContacts.empty()) return;
    const Contact hit = g_kkContacts.back();
    g_kkContacts.pop_back();
    auto* kk = mods::arg<daE_KK_c*>(args, 0);
    if (!kk_eligible(kk) || hit.actor != kk || hit.impact <= 0.0f) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool guarded = kk->mActionMode == 6;
    const bool reacted = guarded || kk->mActionMode == 5 || kk->mActionMode == 7 || kk->mDamageTimer > 0;
    if (!reacted) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(kk, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(kk);
    const float effective = (guarded && !(isItem && spec.breaksArmorGuard)) ? hit.impact * 0.65f : hit.impact;
    const bool broken = entry.state.contact(serial, effective, kk_resistance());
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    if (broken || (isItem && spec.breaksArmorGuard && kk->field_0x67d == 0)) {
        kk_break_stance(kk);
    } else if (isItem && (spec.grantsHeadLockOpening || (hit.attacking && spec.interruptsWindup))) {
        kk->setActionMode(5, kk->field_0x67d == 0 ? 1 : 0);
        kk->onHeadLockFlg();
    } else if (!isItem && hit.bash && tuning::get().combatTechniques &&
               entry.lastParry != serial && kk->mActionMode == 5) {
        kk->offHeadLockFlg();
    }
}

HookAction deleted_kk(ModContext*, void* args, void*, void*) {
    auto* kk = mods::arg<daE_KK_c*>(args, 0);
    if (kk) {
        g_states.erase(fopAcM_GetID(kk));
        ai::director::notify_deleted(kk);
        item_roles::notify_deleted(kk);
    }
    return HOOK_CONTINUE;
}

// --- 3. Aeralfos (daB_GG_c, fpcNm_B_GG_e) ---

bool gg_attacking(const daB_GG_c* gg) {
    if (gg->mAction == 0 && gg->mSubAction == 2) return true;  // Aerial hover windup (10) or dive (0..2)
    if (gg->mAction == 1 && gg->mSubAction == 2) return true;  // Grounded sword slashes
    return false;
}

bool gg_eligible(daB_GG_c* gg) {
    if (!active() || !player::input_allowed() || !gg || !gg->mpModelMorf || gg->health <= 1) {
        return false;
    }
    // Never interrupt scripted flights/demos (mAction >= 2), death (mSubAction == 4), camera demos,
    // or an active Clawshot pull-down yank!
    if (gg->mAction >= 2 || gg->mSubAction == 4 || gg->mCamMode != 0 ||
        fopAcM_checkHookCarryNow(gg) || (gg->mSubAction == 3 && gg->mMode >= 10)) {
        return false;
    }
    return !gg->checkCutDownHitFlg();
}

float gg_resistance(const daB_GG_c* gg) {
    const float base = static_cast<float>(std::max<int64_t>(30, tuning::get().aeralfosStance));
    return gg->mType == 0 ? base * 1.15f : base;
}

void gg_break_or_stagger(daB_GG_c* gg) {
    if (gg->mAction == 0) {
        // Aerial stance break / timed swoop parry: trigger native post-Clawshot crash-fall (case 11),
        // which sets void-pit recovery floor field_0x648 and lands stunned on solid ground!
        if (!daPy_getPlayerActorClass() || !daPy_getPlayerActorClass()->checkHookshotReturnMode()) {
            gg->SetAction(0, 3, 11);
        }
    } else if (gg->mAction == 1) {
        // Grounded stance break / timed parry: initialize non-looping BCK_GGB_FAINT (0x16),
        // drop shield & sword colliders, zero velocity, and enable Helm Splitter head-lock!
        constexpr int kGgBckFaint = 0x16;
        if (auto* anm = static_cast<J3DAnmTransform*>(dComIfG_getObjectRes("B_gg", kGgBckFaint))) {
            gg->mpModelMorf->setAnm(anm, J3DFrameCtrl::EMode_NONE, 5.0f, 1.0f, 0.0f, -1.0f);
        }
        gg->mAnm = kGgBckFaint;
        gg->onHeadLockFlg();
        gg->mCcShieldSph.OffTgSetBit();
        gg->mCcCyl.OffTgShield();
        gg->mCcShieldSph.OffTgShield();
        for (int i = 0; i < 3; ++i) {
            gg->mCcSph[i].OffAtSetBit();
        }
        gg->speedF = 0.0f;
        gg->field_0x5bc = 0.0f;
        gg->field_0x5cc = 20;
        gg->SetAction(1, 3, 4);
    }
}

HookAction before_gg_damage(ModContext*, void* args, void*, void*) {
    auto* gg = mods::arg<daB_GG_c*>(args, 0);
    g_ggContacts.push_back({});
    if (!gg_eligible(gg) || gg->field_0x5cc != 0) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    if (gg->mCcShieldSph.ChkTgHit()) {
        collider = static_cast<dCcD_GObjInf*>(gg->mCcShieldSph.GetTgHitObj());
        owner = gg->mCcShieldSph.GetTgHitAc();
    } else if (gg->mCcCyl.ChkTgHit()) {
        collider = static_cast<dCcD_GObjInf*>(gg->mCcCyl.GetTgHitObj());
        owner = gg->mCcCyl.GetTgHitAc();
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_ggContacts.back() = {
            gg,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            gg_attacking(gg),
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None && item != roles::CombatItem::Clawshot) {
        // Native Clawshot pull-down owns mCcHookCyl directly; non-Clawshot items apply posture pressure.
        g_ggContacts.back() = {
            gg,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            gg_attacking(gg),
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_gg_damage(ModContext*, void* args, void*, void*) {
    if (g_ggContacts.empty()) return;
    const Contact hit = g_ggContacts.back();
    g_ggContacts.pop_back();
    auto* gg = mods::arg<daB_GG_c*>(args, 0);
    // Respect City in the Sky 50%-HP reinforcement demo (Guard() sets mAction = ACTION_DEMO = 3).
    if (!gg_eligible(gg) || hit.actor != gg || hit.impact <= 0.0f) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool guarded = gg->mAction == 1 && gg->mSubAction == 3 && gg->mMode <= 1;
    const bool reacted = gg->mSubAction == 3 || gg->field_0x5cc > 0;
    if (!reacted) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(gg, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(gg);
    const float effective = (guarded && !(isItem && spec.breaksArmorGuard)) ? hit.impact * 0.65f : hit.impact;
    const bool broken = entry.state.contact(serial, effective, gg_resistance(gg));
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    if (broken || (gg->mAction == 1 && isItem && spec.breaksArmorGuard && guarded)) {
        gg_break_or_stagger(gg);
    }
}

HookAction deleted_gg(ModContext*, void* args, void*, void*) {
    auto* gg = mods::arg<daB_GG_c*>(args, 0);
    if (gg) {
        g_states.erase(fopAcM_GetID(gg));
        ai::director::notify_deleted(gg);
        item_roles::notify_deleted(gg);
    }
    return HOOK_CONTINUE;
}

// --- 4. ReDead Knight (daE_GI_c, fpcNm_E_GI_e) ---

bool gi_attacking(const daE_GI_c* gi) {
    return (gi->mActionMode == 3 && gi->mMoveMode <= 1) ||
           (gi->mActionMode == 2 && gi->mMoveMode == 2);
}

bool gi_eligible(daE_GI_c* gi) {
    return active() && player::input_allowed() && gi != nullptr && gi->mpModelMorf != nullptr &&
           gi->health > 0 && !(gi->mActionMode == 0 && gi->mMoveMode < 2) &&
           !(gi->mActionMode == 4 && gi->mMoveMode >= 10) && gi->mActionMode != 5 &&
           !gi->checkCutDownHitFlg();
}

float gi_resistance() {
    return static_cast<float>(std::max<int64_t>(35, tuning::get().redeadStance));
}

void gi_release_scream_safely(daE_GI_c* gi) {
    // Match native damage_check() scream release so execute() cleanly calls ForceLockOff & clears m_cry_gi!
    if (gi->mPlayerStunTimer != 0) {
        gi->mPlayerStunTimer = 1;
        gi->mCryTimer = 20;
    }
}

void gi_stagger(daE_GI_c* gi, float animSpeed) {
    gi->field_0x6a0 = 0;  // Clear broadsword/scream hyper-armor
    gi_release_scream_safely(gi);
    for (int i = 0; i < 4; ++i) {
        gi->mAtSph[i].OffAtSetBit();
    }
    gi->setBck((gi->mDamageDirection & 1) ? 6 : 7, 0, 3.0f, animSpeed);
    gi->setActionMode(4, 2);
    // Must be called AFTER setActionMode(4, 2), which internally calls offHeadLockFlg()!
    gi->mIsOnHeadLock = TRUE;
    gi->onHeadLockFlg();
    gi->speedF = -12.0f;
    gi->mInvulnerabilityTimer = 12;
}

HookAction before_gi_damage(ModContext*, void* args, void*, void*) {
    auto* gi = mods::arg<daE_GI_c*>(args, 0);
    g_giContacts.push_back({});
    if (!gi_eligible(gi) || gi->mInvulnerabilityTimer != 0) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    for (int i = 0; i < 2; ++i) {
        if (gi->mCcSph[i].ChkTgHit()) {
            collider = static_cast<dCcD_GObjInf*>(gi->mCcSph[i].GetTgHitObj());
            owner = gi->mCcSph[i].GetTgHitAc();
        }
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_giContacts.back() = {
            gi,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            gi_attacking(gi),
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_giContacts.back() = {
            gi,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            gi_attacking(gi),
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_gi_damage(ModContext*, void* args, void*, void*) {
    if (g_giContacts.empty()) return;
    const Contact hit = g_giContacts.back();
    g_giContacts.pop_back();
    auto* gi = mods::arg<daE_GI_c*>(args, 0);
    if (!gi_eligible(gi) || hit.actor != gi || hit.impact <= 0.0f) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }
    if (gi->mInvulnerabilityTimer <= 0 && gi->mActionMode != 4) return;

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(gi, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(gi);
    const bool broken = entry.state.contact(serial, hit.impact, gi_resistance());
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    if (broken) {
        gi_stagger(gi, 0.65f);
    } else if (isItem && (spec.breaksArmorGuard || (hit.attacking && spec.interruptsWindup))) {
        gi_stagger(gi, 0.85f);
    } else if (!isItem && hit.bash && tuning::get().combatTechniques &&
               entry.lastParry != serial && gi->mActionMode == 4 && gi->mMoveMode < 10) {
        gi->mIsOnHeadLock = FALSE;
        gi->offHeadLockFlg();
    }
}

HookAction deleted_gi(ModContext*, void* args, void*, void*) {
    auto* gi = mods::arg<daE_GI_c*>(args, 0);
    if (gi) {
        g_states.erase(fopAcM_GetID(gi));
        ai::director::notify_deleted(gi);
        item_roles::notify_deleted(gi);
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
    case fpcNm_E_SF_e:
    case fpcNm_E_KK_e:
    case fpcNm_B_GG_e:
    case fpcNm_E_GI_e:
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
    const float pScale = progression::medallions::posture_scale(link->checkWolf());

    switch (fopAcM_GetName(attacker)) {
    case fpcNm_E_SF_e: {
        auto* sf = reinterpret_cast<e_sf_class*>(attacker);
        if (!sf_eligible(sf)) return false;
        Entry& entry = entry_for(&sf->actor);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               (sf->mAction == kSfDrawback || sf->mAction == kSfSmallDamage);
        if (!sf_attacking(sf->mAction) && !bashFirst) return false;
        entry.lastParry = serial;
        const bool broken = entry.state.contact(serial, 45.0f * pScale, sf_resistance());
        if (broken) sf_crumble(sf);
        else sf_drawback(sf);
        return true;
    }
    case fpcNm_E_KK_e: {
        auto* kk = static_cast<daE_KK_c*>(attacker);
        if (!kk_eligible(kk)) return false;
        Entry& entry = entry_for(kk);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               (kk->mActionMode == 5 || kk->mActionMode == 7);
        if (!kk_attacking(kk) && !bashFirst) return false;
        entry.lastParry = serial;
        const bool broken = entry.state.contact(serial, 45.0f * pScale, kk_resistance());
        if (broken) kk_break_stance(kk);
        else {
            kk->setActionMode(5, kk->field_0x67d == 0 ? 1 : 0);
            kk->onHeadLockFlg();
        }
        return true;
    }
    case fpcNm_B_GG_e: {
        auto* gg = static_cast<daB_GG_c*>(attacker);
        if (!gg_eligible(gg)) return false;
        Entry& entry = entry_for(gg);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               gg->mSubAction == 3;
        if (!gg_attacking(gg) && !bashFirst) return false;
        entry.lastParry = serial;
        entry.state.contact(serial, 50.0f * pScale, gg_resistance(gg));
        gg_break_or_stagger(gg);
        return true;
    }
    case fpcNm_E_GI_e: {
        auto* gi = static_cast<daE_GI_c*>(attacker);
        if (!gi_eligible(gi)) return false;
        Entry& entry = entry_for(gi);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               gi->mActionMode == 4;
        if (!gi_attacking(gi) && !bashFirst) return false;
        entry.lastParry = serial;
        const bool broken = entry.state.contact(serial, 45.0f * pScale, gi_resistance());
        gi_stagger(gi, broken ? 0.65f : 0.80f);
        return true;
    }
    default:
        break;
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
    g_sfContacts.clear();
    g_kkContacts.clear();
    g_ggContacts.clear();
    g_giContacts.clear();
}

ModResult install() {
    ModResult r = mods::hook::add_pre<StalfosDamage>(before_sf_damage);
    if (r == MOD_OK) r = mods::hook::add_post<StalfosDamage>(after_sf_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteStalfos>(deleted_sf);
    if (r == MOD_OK) r = mods::hook::add_pre<ChilfosDamage>(before_kk_damage);
    if (r == MOD_OK) r = mods::hook::add_post<ChilfosDamage>(after_kk_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteChilfos>(deleted_kk);
    if (r == MOD_OK) r = mods::hook::add_pre<AeralfosDamage>(before_gg_damage);
    if (r == MOD_OK) r = mods::hook::add_post<AeralfosDamage>(after_gg_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteAeralfos>(deleted_gg);
    if (r == MOD_OK) r = mods::hook::add_pre<RedeadDamage>(before_gi_damage);
    if (r == MOD_OK) r = mods::hook::add_post<RedeadDamage>(after_gi_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteRedead>(deleted_gi);
    if (r == MOD_OK) {
        r = svc_save->observe_saves(mod_ctx, on_save_loaded, on_save_loaded, nullptr, nullptr, nullptr);
    }
    return r;
}

}  // namespace remaster::combat::stance::secondary
