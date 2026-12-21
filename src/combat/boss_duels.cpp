#include "combat/boss_duels.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <vector>

#include "SSystem/SComponent/c_counter.h"
#include "Z2AudioLib/Z2SeMgr.h"
#include "combat/attack_context.hpp"
#include "combat/item_roles.hpp"
#include "combat/stance_model.hpp"
#include "combat/wolf_combat.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_b_gnd.h"
#include "d/actor/d_a_b_zant.h"
#include "d/actor/d_a_e_rdb.h"
#include "d/actor/d_a_e_vt.h"
#include "d/d_com_inf_game.h"
#include "d/d_vibration.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_ext.h"
#include "progression/medallions.hpp"
#include "services.hpp"

namespace remaster::combat::stance::boss_duels {
namespace {

DEFINE_HOOK_SYMBOL("src/d/actor/d_a_b_gnd.cpp#damage_check", void(b_gnd_class*), GanondorfDamage);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_b_gnd.cpp#daB_GND_Delete", int(b_gnd_class*), DeleteGanondorf);
DEFINE_HOOK(&daB_ZANT_c::damage_check, ZantDamage);
DEFINE_HOOK(&daB_ZANT_c::_delete, DeleteZant);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_rdb.cpp#damage_check", void(e_rdb_class*), KingBulblinDamage);
DEFINE_HOOK_SYMBOL("src/d/actor/d_a_e_rdb.cpp#daE_RDB_Delete", int(e_rdb_class*), DeleteKingBulblin);
DEFINE_HOOK(&daE_VA_c::_delete, DeleteDeathSword);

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
    bool blocked = false;
    roles::CombatItem item = roles::CombatItem::None;
};

std::vector<Contact> g_gndContacts;
std::vector<Contact> g_zantContacts;
std::vector<Contact> g_rdbContacts;
std::vector<Contact> g_vaContacts;

bool active() {
    return is_active() && tuning::get().bossDuels && tuning::get().hiddenStance;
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

// ============================================================================
// 1. Final Phase Sword Ganondorf (b_gnd_class, fpcNm_B_GND_e)
//    Turns the 1v1 Hyrule Field sword duel into an active posture & parry duel
//    (eliminating passive clash-waiting or fishing-rod gimmicks while preserving
//    native Chance sword locks, 3-knockdown progression, and Ending Blow!).
// ============================================================================

constexpr s16 kGndWait = 10;
constexpr s16 kGndAttack = 11;
constexpr s16 kGndDefence = 12;
constexpr s16 kGndJump = 13;
constexpr s16 kGndTuba = 19;
constexpr s16 kGndDamage = 20;
constexpr s16 kGndDown = 21;
constexpr s16 kGndEnd = 22;
constexpr int kGndBckDamageA = 0x21;
constexpr int kGndBckTubazeriLose = 0x58;

bool gnd_eligible(b_gnd_class* gnd) {
    if (!active() || !player::input_allowed() || !gnd || !gnd->mpModelMorf) {
        return false;
    }
    // Strictly final 1v1 on-foot duel (!checkRide()), never during Chance clashes (19),
    // knockdown/Ending Blow (21, 22), or scripted camera demos.
    if (gnd->checkRide() || gnd->mNoDrawTimer != 0 || gnd->mDemoCamMode != 0 || gnd->health <= 0) {
        return false;
    }
    return gnd->mActionMode >= kGndWait && gnd->mActionMode < kGndEnd &&
           gnd->mActionMode != kGndTuba && gnd->mActionMode != kGndDown &&
           !gnd->checkDownFlg();
}

bool gnd_attacking(b_gnd_class* gnd, const daAlink_c* link) {
    if (gnd->mActionMode == kGndAttack) return true;
    // If daB_GND_Execute ticked before Link on the final active frame of mAtSph, action() may
    // have just flipped mActionMode to ACTION_DEFENCE (12); verify via Link's shield hit object!
    if (link != nullptr) {
        for (int i = 0; i < 3; ++i) {
            if (const_cast<daAlink_c*>(link)->mTgCyls[i].ChkTgHit() &&
                const_cast<daAlink_c*>(link)->mTgCyls[i].GetTgHitGObj() == &gnd->mAtSph) {
                return true;
            }
        }
    }
    return gnd->mActionMode == kGndDefence && gnd->mMoveMode <= 1 &&
           gnd->mpModelMorf->getFrame() <= 1.0f;
}

float gnd_resistance() {
    return static_cast<float>(std::max<int64_t>(50, tuning::get().ganondorfStance));
}

void gnd_apply_stagger(b_gnd_class* gnd, bool fullBreak) {
    const int bck = fullBreak ? kGndBckTubazeriLose : kGndBckDamageA;
    if (auto* anm = static_cast<J3DAnmTransform*>(dComIfG_getObjectRes("B_gnd", bck))) {
        gnd->mAnmID = bck;
        gnd->mpModelMorf->setAnm(anm, J3DFrameCtrl::EMode_NONE, 3.0f,
                                 fullBreak ? 1.0f : 0.85f, 0.0f, -1.0f);
    }
    gnd->mActionMode = kGndJump;
    gnd->mMoveMode = 5;  // Native post-clash grounded vulnerable state (auto-guard disabled!)
    gnd->field_0xc44[0] = fullBreak ? 90 : 32;
    if (fullBreak) {
        if (gnd->field_0xc7c == 0) {
            gnd->field_0x1e0a = 0;
        }
        gnd->field_0xc7c = 1;  // 1 unlocks full 4-hit combo knockdown in damage_check
    } else {
        gnd->field_0xc7c = 0;
        gnd->field_0x1e0a = 2;
    }
    gnd->mDamageInvulnerabilityTimer = 0;
    gnd->field_0xc77 = 0;
    gnd->field_0xc78 = 0;
    gnd->field_0xc79 = 0;
    gnd->speedF = 0.0f;
    gnd->field_0xeb0 = fullBreak ? 30.0f : 24.0f;
    gnd->field_0xeac = gnd->shape_angle.y;
    gnd->setHeadLockPos(&gnd->eyePos);
    gnd->onHeadLockFlg();
}

HookAction before_gnd_damage(ModContext*, void* args, void*, void*) {
    auto* gnd = mods::arg<b_gnd_class*>(args, 0);
    g_gndContacts.push_back({});
    if (gnd && gnd->checkHeadLockFlg()) {
        if (gnd->mActionMode == kGndJump && gnd->mMoveMode == 5) {
            gnd->setHeadLockPos(&gnd->eyePos);
        } else {
            gnd->offHeadLockFlg();
        }
    }
    if (!gnd_eligible(gnd) || gnd->field_0xc7c != 0) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    bool blocked = false;
    if (gnd->mDamageInvulnerabilityTimer == 0) {
        for (int i = 0; i < 3; ++i) {
            if (gnd->mGndSph[i].ChkTgHit()) {
                collider = static_cast<dCcD_GObjInf*>(gnd->mGndSph[i].GetTgHitObj());
                owner = gnd->mGndSph[i].GetTgHitAc();
                break;
            }
        }
    }
    if (!collider && gnd->mDefSph.ChkTgHit()) {
        collider = static_cast<dCcD_GObjInf*>(gnd->mDefSph.GetTgHitObj());
        owner = gnd->mDefSph.GetTgHitAc();
        blocked = true;
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_gndContacts.back() = {
            gnd,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            gnd_attacking(gnd, nullptr),
            blocked,
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_gndContacts.back() = {
            gnd,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            gnd_attacking(gnd, nullptr),
            blocked,
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_gnd_damage(ModContext*, void* args, void*, void*) {
    if (g_gndContacts.empty()) return;
    const Contact hit = g_gndContacts.back();
    g_gndContacts.pop_back();
    auto* gnd = mods::arg<b_gnd_class*>(args, 0);
    if (!gnd_eligible(gnd) || gnd->field_0xc7c != 0 || hit.actor != gnd || hit.impact <= 0.0f) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool unblockedReaction = gnd->mActionMode == kGndDamage || gnd->mDamageInvulnerabilityTimer > 0;
    if (!hit.blocked && !unblockedReaction) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(gnd, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(gnd);
    const float effective = (hit.blocked && !(isItem && spec.breaksArmorGuard))
                                ? hit.impact * 0.75f
                                : hit.impact;
    if (entry.state.contact(serial, effective, gnd_resistance())) {
        gnd_apply_stagger(gnd, true);
    }
}

HookAction deleted_gnd(ModContext*, void* args, void*, void*) {
    auto* gnd = mods::arg<b_gnd_class*>(args, 0);
    if (gnd) {
        g_states.erase(fopAcM_GetID(gnd));
        item_roles::notify_deleted(gnd);
    }
    return HOOK_CONTINUE;
}

// ============================================================================
// 2. Zant — Final Twin-Blade Duel (daB_ZANT_c, PHASE_LAST, fpcNm_B_ZANT_e)
//    Timed parries counter his blade flurry / cyclone spin; breaking posture
//    forces ACT_LAST_TIRED exhaustion so Link earns a true multi-hit punish.
// ============================================================================

bool zant_eligible(daB_ZANT_c* zant) {
    if (!active() || !player::input_allowed() || !zant) return false;
    if (zant->mFightPhase != daB_ZANT_c::PHASE_LAST || zant->health <= 1 ||
        zant->mFightCycle >= 3) {
        return false;
    }
    return zant->mAction == daB_ZANT_c::ACT_LAST_ATTACK ||
           zant->mAction == daB_ZANT_c::ACT_LAST_TIRED ||
           zant->mAction == daB_ZANT_c::ACT_LAST_DAMAGE;
}

bool zant_spinning(const daB_ZANT_c* zant) {
    return zant->mAction == daB_ZANT_c::ACT_LAST_ATTACK &&
           (zant->mMode == 11 || zant->mMode == 31);
}

bool zant_attacking(const daB_ZANT_c* zant) {
    return zant->mAction == daB_ZANT_c::ACT_LAST_ATTACK &&
           (zant->mMode == 6 || zant->mMode == 11 || zant->mMode == 31);
}

float zant_resistance() {
    return static_cast<float>(std::max<int64_t>(45, tuning::get().zantStance));
}

void zant_break_stance(daB_ZANT_c* zant) {
    if (zant_spinning(zant)) {
        // Transition cleanly into native spin-down exhaustion (case 12 -> ACT_LAST_TIRED)!
        zant->mMode = 12;
        zant->field_0x6f8 = 0x0FFF;
        zant->speedF = 0.0f;
        return;
    }
    zant->mSwordCc[0].OffAtSetBit();
    zant->mSwordCc[1].OffAtSetBit();
    zant->mRollCc.OffAtSetBit();
    zant->mRollCc.OffTgSetBit();
    zant->mRollCc.OffCoSetBit();
    dComIfGs_offOneZoneSwitch(1, fopAcM_GetRoomNo(zant));
    zant->speedF = 0.0f;
    zant->setBck(daB_ZANT_c::BCK_ZAN_SW_FATIGUE, J3DFrameCtrl::EMode_LOOP, 5.0f, 1.0f);
    zant->mSound.startCreatureVoice(Z2SE_EN_ZAN_CTL_V_ZEIZEI, -1);
    zant->setActionMode(daB_ZANT_c::ACT_LAST_TIRED, 0);
    zant->field_0x702 = 0;
    zant->setTgType(0xD8FBFDFF);
    zant->setTgShield(FALSE);
    zant->setTgHitBit(TRUE);
    zant->field_0x6f0 = 60;
}

HookAction before_zant_damage(ModContext*, void* args, void*, void*) {
    auto* zant = mods::arg<daB_ZANT_c*>(args, 0);
    g_zantContacts.push_back({});
    if (zant && zant->checkHeadLockFlg()) {
        if (zant->mAction == daB_ZANT_c::ACT_LAST_TIRED ||
            (zant->mAction == daB_ZANT_c::ACT_LAST_DAMAGE && zant->mMode >= 20)) {
            zant->setHeadLockPos(&zant->eyePos);
        } else {
            zant->offHeadLockFlg();
        }
    }
    if (!zant_eligible(zant) || zant->mAction == daB_ZANT_c::ACT_LAST_TIRED) {
        return HOOK_CONTINUE;
    }
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    bool blocked = false;
    for (int i = 0; i < 2; ++i) {
        if (zant->mBodySphCc[i].ChkTgHit()) {
            collider = static_cast<dCcD_GObjInf*>(zant->mBodySphCc[i].GetTgHitObj());
            owner = zant->mBodySphCc[i].GetTgHitAc();
            blocked = zant->mBodySphCc[i].ChkTgShield() != 0;
            break;
        }
    }
    if (!collider && zant->mRollCc.ChkTgHit()) {
        collider = static_cast<dCcD_GObjInf*>(zant->mRollCc.GetTgHitObj());
        owner = zant->mRollCc.GetTgHitAc();
        blocked = true;
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_zantContacts.back() = {
            zant,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            zant_attacking(zant),
            blocked,
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_zantContacts.back() = {
            zant,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            zant_attacking(zant),
            blocked,
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_zant_damage(ModContext*, void* args, void*, void*) {
    if (g_zantContacts.empty()) return;
    const Contact hit = g_zantContacts.back();
    g_zantContacts.pop_back();
    auto* zant = mods::arg<daB_ZANT_c*>(args, 0);
    if (!zant_eligible(zant) || hit.actor != zant || hit.impact <= 0.0f) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool damaged = zant->mAction == daB_ZANT_c::ACT_LAST_DAMAGE;
    if (!hit.blocked && !damaged) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(zant, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(zant);
    const float effective = (hit.blocked && !(isItem && spec.breaksArmorGuard))
                                ? hit.impact * 0.70f
                                : hit.impact;
    if (entry.state.contact(serial, effective, zant_resistance())) {
        zant_break_stance(zant);
    }
}

HookAction deleted_zant(ModContext*, void* args, void*, void*) {
    auto* zant = mods::arg<daB_ZANT_c*>(args, 0);
    if (zant) {
        g_states.erase(fopAcM_GetID(zant));
        item_roles::notify_deleted(zant);
    }
    return HOOK_CONTINUE;
}

// ============================================================================
// 3. King Bulblin On-Foot Axe Duel (e_rdb_class, fpcNm_E_RDB_e)
//    Gerudo Camp & Hyrule Castle Courtyard axe duels: blocked frontal hits on
//    his giant axe build posture; Timed Parries counter his overhead cleave &
//    whirlwind spin; posture breaks floor him safely without premature kills.
// ============================================================================

constexpr s16 kRdbStart = 0;
constexpr s16 kRdbAttack = 3;
constexpr s16 kRdbSpinAttack = 4;
constexpr s16 kRdbDefence = 5;
constexpr s16 kRdbDamage = 6;
constexpr s16 kRdbEnd = 7;

bool rdb_eligible(e_rdb_class* rdb) {
    if (!active() || !player::input_allowed() || !rdb || !rdb->mpModelMorf) return false;
    if (rdb->enemy.health <= 1 || rdb->mDemoMode != 0 || rdb->field_0xfe6 != 0) return false;
    if (rdb->mAction <= kRdbStart || rdb->mAction >= kRdbEnd) return false;
    if (rdb->mAction == kRdbDamage && rdb->mMode >= 10 && rdb->mMode < 12) return false;
    return true;
}

bool rdb_attacking(const e_rdb_class* rdb) {
    return rdb->mAction == kRdbAttack || rdb->mAction == kRdbSpinAttack ||
           (rdb->mAction == kRdbDamage && rdb->mMode == 12);
}

float rdb_resistance() {
    return static_cast<float>(std::max<int64_t>(50, tuning::get().kingBulblinStance));
}

void rdb_break_stance(e_rdb_class* rdb) {
    if (auto* anm = static_cast<J3DAnmTransform*>(
            dComIfG_getObjectRes("E_rdb", e_rdb_class::BCK_RB_DOWN))) {
        rdb->mpModelMorf->setAnm(anm, J3DFrameCtrl::EMode_NONE, 5.0f, 1.0f, 0.0f, -1.0f);
        rdb->mAnm = e_rdb_class::BCK_RB_DOWN;
    }
    rdb->mAction = kRdbDamage;
    rdb->mMode = 10;
    rdb->field_0x6c0 = 20;
    rdb->field_0x6c4 = 0;
    rdb->field_0xe64.OffAtSetBit();
    const char* stage = dComIfGp_getStartStageName();
    const s8 maxDowns = (stage && std::strcmp(stage, "D_MN09") == 0) ? 6 : 4;
    if (rdb->field_0xfcc + 1 < maxDowns) {
        ++rdb->field_0xfcc;
    }
    rdb->mSound.startCreatureVoice(Z2SE_EN_RDB_V_DAMAGE, -1);
}

HookAction before_rdb_damage(ModContext*, void* args, void*, void*) {
    auto* rdb = mods::arg<e_rdb_class*>(args, 0);
    g_rdbContacts.push_back({});
    if (!rdb_eligible(rdb)) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    bool blocked = false;
    if (rdb->field_0x6c2 == 0 && rdb->field_0xe64.ChkTgHit() != 0 &&
        rdb->field_0xe64.ChkTgShield() != 0) {
        collider = static_cast<dCcD_GObjInf*>(rdb->field_0xe64.GetTgHitObj());
        owner = rdb->field_0xe64.GetTgHitAc();
        blocked = true;
    }
    if (!collider && rdb->field_0x6c0 == 0) {
        for (int i = 0; i < 3; ++i) {
            if (rdb->field_0x944[i].ChkTgHit() != 0) {
                collider = static_cast<dCcD_GObjInf*>(rdb->field_0x944[i].GetTgHitObj());
                owner = rdb->field_0x944[i].GetTgHitAc();
                break;
            }
        }
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_rdbContacts.back() = {
            &rdb->enemy,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            rdb_attacking(rdb),
            blocked,
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_rdbContacts.back() = {
            &rdb->enemy,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            rdb_attacking(rdb),
            blocked,
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_rdb_damage(ModContext*, void* args, void*, void*) {
    if (g_rdbContacts.empty()) return;
    const Contact hit = g_rdbContacts.back();
    g_rdbContacts.pop_back();
    auto* rdb = mods::arg<e_rdb_class*>(args, 0);
    if (!rdb_eligible(rdb) || hit.actor != &rdb->enemy || hit.impact <= 0.0f) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool unblocked = rdb->field_0x6c0 > 0 || rdb->mAction == kRdbDamage || rdb->mAction == kRdbDefence;
    if (!hit.blocked && !unblocked) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(&rdb->enemy, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(&rdb->enemy);
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    const float effective = (hit.blocked && !(isItem && spec.breaksArmorGuard))
                                ? hit.impact * 0.70f
                                : hit.impact;
    if (entry.state.contact(serial, effective, rdb_resistance())) {
        rdb_break_stance(rdb);
    } else if (!isItem && hit.bash && tuning::get().combatTechniques &&
               entry.lastParry != serial) {
        // Reserve Helm Splitter head-lock timer for an actual timed parry.
        rdb->field_0x6b8[3] = 0;
    }
}

HookAction deleted_rdb(ModContext*, void* args, void*, void*) {
    auto* rdb = mods::arg<e_rdb_class*>(args, 0);
    if (rdb) {
        g_states.erase(fopAcM_GetID(&rdb->enemy));
        item_roles::notify_deleted(&rdb->enemy);
    }
    return HOOK_CONTINUE;
}

// ============================================================================
// 4. Death Sword — Materialized Phase (daE_VA_c, fpcNm_E_VT_e)
//    Timed parries of his sweeping greatsword slam lower his sword guard;
//    breaking his posture crashes him into ACTION_OPACI_DOWN_e instead of
//    letting him laugh and fly back out of reach.
// ============================================================================

bool va_eligible(daE_VA_c* va) {
    if (!active() || !player::input_allowed() || !va || va->health <= 0) return false;
    if (va->mAlphaType != 2 || va->mRopesEnabled != 0 || va->field_0x1381 != 0) return false;
    // Exclude high-altitude ACTION_OPACI_FLY_e so Boss Hard Mode's 3-arrow shoot-down phase runs natively!
    return va->mAction == daE_VA_c::ACTION_OPACI_CHASE_e ||
           va->mAction == daE_VA_c::ACTION_OPACI_ATTACK_e ||
           va->mAction == daE_VA_c::ACTION_OPACI_DAMAGE_e ||
           va->mAction == daE_VA_c::ACTION_OPACI_FLIP_e;
}

bool va_attacking(const daE_VA_c* va) {
    return va->mAction == daE_VA_c::ACTION_OPACI_ATTACK_e;
}

float va_resistance() {
    return static_cast<float>(std::max<int64_t>(45, tuning::get().deathSwordStance));
}

void va_break_stance(daE_VA_c* va) {
    for (int i = 0; i < 4; ++i) {
        va->mAttackSphs[i].OffAtSetBit();
    }
    dComIfGp_getVibration().StopQuake(31);
    va->gravity = -5.0f;
    va->maxFallSpeed = -50.0f;
    if (va->speed.y > 0.0f) {
        va->speed.y = 0.0f;
    }
    va->setActionMode(daE_VA_c::ACTION_OPACI_DOWN_e, 0);
    va->field_0x1381 = 1;  // Set AFTER setActionMode (which zeroes field_0x1381), matching native line 808
}

HookAction before_va_damage(ModContext*, void* args, void*, void*) {
    auto* va = mods::arg<daE_VA_c*>(args, 0);
    g_vaContacts.push_back({});
    if (!va_eligible(va)) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || (link->checkWolf() && wolf_combat::is_wolf_latch_active(link))) return HOOK_CONTINUE;

    dCcD_GObjInf* collider = nullptr;
    fopAc_ac_c* owner = nullptr;
    bool blocked = false;
    if (va->mAttackSphIFrameTimer == 0) {
        for (int i = 0; i < 4; ++i) {
            if (va->mAttackSphs[i].ChkTgHit()) {
                collider = static_cast<dCcD_GObjInf*>(va->mAttackSphs[i].GetTgHitObj());
                owner = va->mAttackSphs[i].GetTgHitAc();
                blocked = true;
                break;
            }
        }
    }
    if (!collider && va->mBodyCylIFrameTimer == 0) {
        for (int i = 0; i < 3; ++i) {
            if (va->mBodyCyls[i].ChkTgHit()) {
                collider = static_cast<dCcD_GObjInf*>(va->mBodyCyls[i].GetTgHitObj());
                owner = va->mBodyCyls[i].GetTgHitAc();
                break;
            }
        }
    }
    if (owner == link && melee_sword_or_shield(collider)) {
        g_vaContacts.back() = {
            va,
            attack_context::attack_serial(),
            attack_context::melee_impact_for(link),
            collider->ChkAtType(AT_TYPE_SHIELD_ATTACK) != 0,
            va_attacking(va),
            blocked,
        };
        return HOOK_CONTINUE;
    }
    const roles::CombatItem item = item_roles::classify_collider(collider);
    if (item != roles::CombatItem::None) {
        g_vaContacts.back() = {
            va,
            0,
            roles::spec_for_item(item).stanceImpact,
            false,
            va_attacking(va),
            blocked,
            item,
        };
    }
    return HOOK_CONTINUE;
}

void after_va_damage(ModContext*, void* args, void*, void*) {
    if (g_vaContacts.empty()) return;
    const Contact hit = g_vaContacts.back();
    g_vaContacts.pop_back();
    auto* va = mods::arg<daE_VA_c*>(args, 0);
    if (!va_eligible(va) || hit.actor != va || hit.impact <= 0.0f) return;
    if (auto* link = daAlink_getAlinkActorClass(); link && link->checkWolf()) {
        if (wolf_combat::is_wolf_latch_active(link)) return;
        if (hit.attacking && wolf_combat::in_lunge_counter_window(link)) wolf_combat::on_lunge_counter_success();
    }

    const bool isItem = hit.item != roles::CombatItem::None;
    const roles::ItemSpec spec = roles::spec_for_item(hit.item);
    const bool bodyHit = va->mBodyCylIFrameTimer > 0 ||
                         va->mAction == daE_VA_c::ACTION_OPACI_DAMAGE_e;
    if (!hit.blocked && !bodyHit) return;

    uint64_t serial = hit.serial;
    if (isItem) {
        const auto eval = item_roles::consume_item(va, hit.item);
        if (!eval.accepted) return;
        serial = eval.syntheticSerial;
    }

    Entry& entry = entry_for(va);
    entry.attackingBash = 0;
    if (hit.bash && hit.attacking) {
        entry.attackingBash = serial;
        entry.bashFrame = g_Counter.mCounter0;
    }

    const float effective = (hit.blocked && !(isItem && spec.breaksArmorGuard))
                                ? hit.impact * 0.75f
                                : hit.impact;
    if (entry.state.contact(serial, effective, va_resistance())) {
        va_break_stance(va);
    }
}

HookAction deleted_va(ModContext*, void* args, void*, void*) {
    auto* va = mods::arg<daE_VA_c*>(args, 0);
    if (va) {
        g_states.erase(fopAcM_GetID(va));
        item_roles::notify_deleted(va);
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
    case fpcNm_B_GND_e:
    case fpcNm_B_ZANT_e:
    case fpcNm_E_RDB_e:
    case fpcNm_E_VT_e:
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
    case fpcNm_B_GND_e: {
        auto* gnd = static_cast<b_gnd_class*>(attacker);
        if (!gnd_eligible(gnd) || !gnd_attacking(gnd, link)) return false;
        Entry& entry = entry_for(gnd);
        if (entry.lastParry == serial) return false;
        entry.lastParry = serial;
        const bool broken = entry.state.contact(serial, 50.0f * pScale, gnd_resistance());
        gnd_apply_stagger(gnd, broken);
        return true;
    }
    case fpcNm_B_ZANT_e: {
        auto* zant = static_cast<daB_ZANT_c*>(attacker);
        if (!zant_eligible(zant) || !zant_attacking(zant)) return false;
        Entry& entry = entry_for(zant);
        if (entry.lastParry == serial) return false;
        entry.lastParry = serial;
        const bool broken = entry.state.contact(serial, 50.0f * pScale, zant_resistance());
        if (broken) {
            zant_break_stance(zant);
        } else if (zant_spinning(zant)) {
            zant->speedF = -25.0f;
            zant->speed.y = 25.0f;
            zant->field_0x6ec = std::max(0, zant->field_0x6ec - 120);
        } else {
            zant->mSwordCc[0].OffAtSetBit();
            zant->mSwordCc[1].OffAtSetBit();
            zant->setBck(daB_ZANT_c::BCK_ZAN_FAINT, J3DFrameCtrl::EMode_LOOP, 3.0f, 1.0f);
            zant->speed.y = 0.0f;
            zant->speedF = 0.0f;
            zant->setActionMode(daB_ZANT_c::ACT_LAST_DAMAGE, 21);
            zant->mModeTimer = 35;
            zant->field_0x702 = 0;
            zant->setTgShield(FALSE);
            zant->setTgType(0xD8FBFDFF);
            zant->setTgHitBit(TRUE);
            zant->field_0x6f0 = std::max(zant->field_0x6f0, 40);
            zant->setHeadLockPos(&zant->eyePos);
            zant->onHeadLockFlg();
        }
        return true;
    }
    case fpcNm_E_RDB_e: {
        auto* rdb = reinterpret_cast<e_rdb_class*>(attacker);
        if (!rdb_eligible(rdb)) return false;
        Entry& entry = entry_for(&rdb->enemy);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               rdb->mAction == kRdbDamage;
        if (!rdb_attacking(rdb) && !bashFirst) return false;
        entry.lastParry = serial;
        const bool broken = entry.state.contact(serial, 50.0f * pScale, rdb_resistance());
        if (broken) {
            rdb_break_stance(rdb);
        } else {
            rdb->mAction = kRdbDamage;
            rdb->mMode = 0;
            rdb->field_0x6b8[3] = 35;
            rdb->field_0x6c0 = 10;
            rdb->field_0x6c4 = 0;
            rdb->field_0xe64.OffAtSetBit();
            rdb->mSound.startCreatureVoice(Z2SE_EN_RDB_V_AWAKE, -1);
        }
        return true;
    }
    case fpcNm_E_VT_e: {
        auto* va = static_cast<daE_VA_c*>(attacker);
        if (!va_eligible(va)) return false;
        Entry& entry = entry_for(va);
        if (entry.lastParry == serial) return false;
        const bool bashFirst = entry.attackingBash == serial &&
                               entry.bashFrame == g_Counter.mCounter0 &&
                               va->mAction == daE_VA_c::ACTION_OPACI_DAMAGE_e;
        if (!va_attacking(va) && !bashFirst) return false;
        entry.lastParry = serial;
        const bool broken = entry.state.contact(serial, 55.0f * pScale, va_resistance());
        if (broken) {
            va_break_stance(va);
        } else {
            for (int i = 0; i < 4; ++i) {
                va->mAttackSphs[i].OffAtSetBit();
            }
            if (va->mAction == daE_VA_c::ACTION_OPACI_ATTACK_e && va->mMode == 1 &&
                va->mpMorf && va->mpMorf->getFrame() <= 33.0f) {
                va->mpMorf->setFrame(34.0f);
            }
            va->mOffTgTimer = 35;
            va->field_0x1386 = 1;
        }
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
    g_gndContacts.clear();
    g_zantContacts.clear();
    g_rdbContacts.clear();
    g_vaContacts.clear();
}

ModResult install() {
    ModResult r = mods::hook::add_pre<GanondorfDamage>(before_gnd_damage);
    if (r == MOD_OK) r = mods::hook::add_post<GanondorfDamage>(after_gnd_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteGanondorf>(deleted_gnd);
    if (r == MOD_OK) r = mods::hook::add_pre<ZantDamage>(before_zant_damage);
    if (r == MOD_OK) r = mods::hook::add_post<ZantDamage>(after_zant_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteZant>(deleted_zant);
    if (r == MOD_OK) r = mods::hook::add_pre<KingBulblinDamage>(before_rdb_damage);
    if (r == MOD_OK) r = mods::hook::add_post<KingBulblinDamage>(after_rdb_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteKingBulblin>(deleted_rdb);
    if (r == MOD_OK) r = mods::hook::add_pre<hooks::DeathSwordDamage>(before_va_damage);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::DeathSwordDamage>(after_va_damage);
    if (r == MOD_OK) r = mods::hook::add_pre<DeleteDeathSword>(deleted_va);
    if (r == MOD_OK) {
        r = svc_save->observe_saves(mod_ctx, on_save_loaded, on_save_loaded, nullptr, nullptr, nullptr);
    }
    return r;
}

}  // namespace remaster::combat::stance::boss_duels
