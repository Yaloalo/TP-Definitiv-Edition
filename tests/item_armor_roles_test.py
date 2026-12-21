"""Exercise combat item roles (Ball & Chain, Boomerang, Clawshot, Bow, Bombs) and distinct armor identities."""
from fixture import ROOT, function, run
import re

armor_src = (ROOT / "src/combat/armor_roles.cpp").read_text()
item_src = (ROOT / "src/combat/item_roles.cpp").read_text()
traversal_src = (ROOT / "src/movement/traversal.cpp").read_text()
adapters_src = (ROOT / "src/combat/stance_adapters.cpp").read_text()


def extract(source, name):
    match = re.search(r"^(?:const\s+)?[A-Za-z0-9_:&<>]+\*?\s+" + re.escape(name) + r"\(", source, re.M)
    if not match:
        return function(source, name)
    start = match.start()
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end] + "\n"


# 1. Pure item & armor role models + runtime armor_roles & traversal swim-dash integration.
run(
    r"""
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "combat/role_models.hpp"
using u16 = uint16_t;
using u8 = uint8_t;
constexpr u8 dItemNo_WEAR_CASUAL_e = 0, dItemNo_WEAR_KOKIRI_e = 0x2F, dItemNo_WEAR_ZORA_e = 0x31, dItemNo_ARMOR_e = 0x30;
u8 g_clothes = dItemNo_WEAR_KOKIRI_e;
u8 dComIfGs_getSelectEquipClothes() { return g_clothes; }
bool g_active = true, g_running = true;
float g_staminaCurrent = 100.0f, g_drained = 0.0f;

struct daPy_py_c { static constexpr int FLG2_UNK_80000 = 0x80000; };
struct daAlink_c : daPy_py_c {
    enum {
        PROC_WAIT, PROC_CLIMB_MOVE_UPDOWN, PROC_CLIMB_MOVE_SIDE, PROC_LADDER_MOVE,
        PROC_HANG_MOVE, PROC_ROOF_HANG_FRONT_MOVE, PROC_ROOF_HANG_SIDE_MOVE,
        PROC_WOLF_ROPE_MOVE, PROC_SWIM_MOVE, PROC_WOLF_SWIM_MOVE
    };
    u16 mProcID = PROC_SWIM_MOVE;
    bool wolf = false, sumo = false, swimDash = true, event = false, demo = false;
    bool checkWolf() { return wolf; }
    bool checkNoResetFlg2(int f) { return f == FLG2_UNK_80000 && sumo; }
    bool checkSwimDashMode() { return swimDash; }
    bool checkWolfSwimDashAnime() { return swimDash; }
    bool checkEventRun() { return event; }
    bool checkPlayerDemoMode() { return demo; }
};

namespace remaster {
bool is_active() { return g_active; }
namespace player { bool gameplay_running() { return g_running; } }
namespace tuning {
struct Values {
    bool armorRoles = true;
    int64_t climbCostPerSecond = 6, swimDashCostPerSecond = 15;
} v;
const Values& get() { return v; }
}
namespace combat::stamina {
struct State { float current; };
State state() { return {g_staminaCurrent}; }
void drain(float amount, const char*) { g_drained += amount; }
}
namespace progression::medallions {
float stamina_regen_scale() { return 1.0f; }
float dodge_sprint_cost_scale() { return 1.0f; }
}
namespace combat::armor_roles {
"""
    + "".join(
        extract(armor_src, name)
        for name in [
            "current_tunic_role",
            "active_modifiers",
            "stamina_regen_scale",
            "adjust_dodge_cost",
            "swim_dash_cost_scale",
            "damage_scale",
            "equipped_summary",
        ]
    )
    + r"""
}
namespace movement::traversal {
constexpr float kTickSeconds = 1.0f / 30.0f;
"""
    + "".join(extract(traversal_src, name) for name in ["is_climb_move", "is_swim_dash", "tick"])
    + r"""
}}

int main() {
    using namespace remaster::combat::roles;
    ItemPressureTracker tracker;
    // Renewable Boomerang applies once, then blocks spam stunlock on the same target for 75 ticks.
    auto first = tracker.try_apply(10, 0x1000, CombatItem::Boomerang);
    assert(first.accepted && first.spec.stanceImpact == 16.0f && first.spec.interruptsWindup);
    assert(!tracker.try_apply(10, 0x1000, CombatItem::Boomerang).accepted);
    // Different enemy is unaffected by target 10's cooldown.
    assert(tracker.try_apply(11, 0x1001, CombatItem::Boomerang).accepted);
    for (int i = 0; i < 74; ++i) tracker.tick();
    assert(!tracker.try_apply(10, 0x1000, CombatItem::Boomerang).accepted);
    tracker.tick();
    assert(tracker.try_apply(10, 0x1000, CombatItem::Boomerang).accepted);

    // Hero's Clothes: +20% stamina regen, -20% dodge cost (20 -> 16, 15 -> 12).
    daAlink_c link;
    g_clothes = dItemNo_WEAR_KOKIRI_e;
    assert(std::abs(remaster::combat::armor_roles::stamina_regen_scale(&link) - 1.20f) < 0.001f);
    assert(remaster::combat::armor_roles::adjust_dodge_cost(&link, 20) == 16);
    assert(remaster::combat::armor_roles::adjust_dodge_cost(&link, 15) == 12);
    assert(std::strstr(remaster::combat::armor_roles::equipped_summary(), "Hero's Clothes") != nullptr);
    g_drained = 0.0f;
    remaster::movement::traversal::tick(&link);
    assert(g_drained > 0.49f); // Hero's Clothes still pays normal swim-dash stamina

    // Wolf form and barechested sumo state never inherit human tunic bonuses.
    link.wolf = true;
    assert(remaster::combat::armor_roles::adjust_dodge_cost(&link, 20) == 20);
    link.wolf = false;
    link.sumo = true;
    assert(remaster::combat::armor_roles::adjust_dodge_cost(&link, 20) == 20);
    link.sumo = false;

    // Spinner (24 posture) and Dominion Rod (32 posture) item specs are registered cleanly.
    assert(spec_for_item(CombatItem::Spinner).stanceImpact == 24.0f && spec_for_item(CombatItem::Spinner).interruptsWindup);
    assert(spec_for_item(CombatItem::DominionRod).stanceImpact == 32.0f && spec_for_item(CombatItem::DominionRod).interruptsWindup);

    // Zora Armor: zero swim-dash stamina drain, -15% physical damage, full 1.0f scale on fire/ice hits!
    g_clothes = dItemNo_WEAR_ZORA_e;
    g_drained = 0.0f;
    remaster::movement::traversal::tick(&link);
    assert(g_drained == 0.0f);
    assert(std::abs(remaster::combat::armor_roles::damage_scale(&link, false) - 0.85f) < 0.001f);
    assert(std::abs(remaster::combat::armor_roles::damage_scale(&link, true) - 1.0f) < 0.001f);
}
"""
)

# 2. Combat item roles on Bokoblin, Dynalfos shield guard, and Armored Darknut front guard.
run(
    r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <map>
#include <vector>
#include "combat/role_models.hpp"
#include "combat/stance_model.hpp"
using s16 = short;
using s8 = signed char;
using u8 = unsigned char;
using fpc_ProcID = int;
struct ModContext {};
enum HookAction { HOOK_CONTINUE, HOOK_SKIP_ORIGINAL };
struct { uint32_t mCounter0 = 1; } g_Counter;
constexpr int fpcNm_E_DN_e = 10, fpcNm_E_MF_e = 11, fpcNm_B_TN_e = 12;
constexpr int fpcNm_NBOMB_e = 20, fpcNm_ARROW_e = 21, fpcNm_BOOMERANG_e = 22, fpcNm_SPINNER_e = 23, fpcNm_Obj_Carry_e = 99;
constexpr int AT_TYPE_NORMAL_SWORD = 1, AT_TYPE_MASTER_SWORD = 2, AT_TYPE_SHIELD_ATTACK = 4;
constexpr int AT_TYPE_IRON_BALL = 8, AT_TYPE_BOMB = 16, AT_TYPE_ARROW = 32, AT_TYPE_HOOKSHOT = 64;
constexpr int AT_TYPE_BOOMERANG = 128, AT_TYPE_40 = 256, AT_TYPE_SPINNER = 512, AT_TYPE_COPY_ROD = 1024;

struct fopAc_ac_c { int id = 1, name = 0; };
struct fopEn_enemy_c : fopAc_ac_c {
    int health = 160;
    struct { int y = 0; } shape_angle;
    struct { struct { int y = 0; } angle; } current;
    struct { float y = 0; } speed;
    float speedF = 0;
    bool downHit = false, headLock = false;
    bool checkCutDownHitFlg() { return downHit; }
    void onHeadLockFlg() { headLock = true; }
    void offHeadLockFlg() { headLock = false; }
};
int fopAcM_GetID(fopAc_ac_c* a) { return a->id; }
int fopAcM_GetName(fopAc_ac_c* a) { return a->name; }
int fopAcM_searchPlayerAngleY(fopAc_ac_c*) { return 0x2222; }
std::map<int, fopAc_ac_c*> g_live;
fopAc_ac_c* fopAcM_SearchByID(int id) { return g_live.contains(id) ? g_live[id] : nullptr; }

struct dCcD_GObjInf {
    int type = AT_TYPE_IRON_BALL;
    fopAc_ac_c* ac = nullptr;
    bool ChkAtType(int t) { return (type & t) != 0; }
    fopAc_ac_c* GetAc() { return ac; }
} g_col;
struct Sphere {
    bool hit = false;
    dCcD_GObjInf* obj = &g_col;
    fopAc_ac_c* owner = nullptr;
    int ChkTgHit() { return hit ? 1 : 0; }
    void ClrTgHit() { hit = false; }
    dCcD_GObjInf* GetTgHitObj() { return obj; }
    fopAc_ac_c* GetTgHitAc() { return owner; }
};
struct daAlink_c : fopAc_ac_c { bool wolf = false; bool checkWolf() { return wolf; } } g_link;
daAlink_c* daAlink_getAlinkActorClass() { return &g_link; }

struct daE_OC_c : fopEn_enemy_c {
    void* mpMorf = reinterpret_cast<void*>(1);
    int mActionMode = 4, field_0x6cc = 0;
    Sphere mSphs_cc[2];
};
struct e_dn_class {
    fopEn_enemy_c actor;
    void* anm_p = reinterpret_cast<void*>(1);
    s8 death_flag = 0, snap_angle_y_flag = 0;
    u8 status = 0;
    s16 action = 7, mode = 0, invulnerability_timer = 0, unk_timer_4 = 0;
    s16 field_0x750 = 0, field_0x70e = 0, field_0x70c = 0;
    s8 field_0x710 = 0;
    float field_0x74c = 0, field_0x704 = 0, field_0x708 = 0;
    struct { s16 y = 0; } field_0x724;
    struct { struct { s16 y = 0; } mHitDirection; } at_info;
    Sphere cc_sph[3], tate_sph;
};
struct e_mf_class {
    fopEn_enemy_c actor;
    void* mpModelMorf = reinterpret_cast<void*>(1);
    s8 field_0x6a4 = 0, field_0x80e = 0, field_0x6f0 = 0;
    u8 field_0x728 = 0;
    s16 mAction = 7, field_0x5b4 = 0, field_0x6c8 = 0, field_0x808 = 0;
    s16 field_0x730 = 0, field_0x6ee = 0, field_0x6ec = 0;
    float field_0x72c = 0, field_0x6e4 = 0, field_0x6e8 = 0;
    struct { s16 y = 0; } field_0x704;
    struct { struct { s16 y = 0; } mHitDirection; } mAtInfo;
    Sphere field_0xa7c[3], field_0xf5c;
};
struct daB_TN_c : fopEn_enemy_c {
    enum {
        ACT_ROOMDEMO, ACT_OPENING, ACT_WAITH, ACT_CHASEH, ACT_ATTACKH, ACT_ATTACKSHIELDH,
        ACT_GUARDH, ACT_DAMAGEH, ACT_CHANGEDEMO, ACT_CHASEL, ACT_ATTACKL, ACT_ATTACKSHIELDL,
        ACT_GUARDL, ACT_DAMAGEL, ACT_ENDING, ACT_YOROKE
    };
    enum { ACTION2_0_e = 0, ACTION2_10_e = 10 };
    void* mpModelMorf1 = reinterpret_cast<void*>(1);
    void* mpModelMorf2 = reinterpret_cast<void*>(1);
    bool mDisappear = false, mInactive = false, field_0xaa8 = false;
    int mActionMode1 = ACT_CHASEH, mActionMode2 = 0, mTimer9 = 0;
    s16 mInvincibilityTimer = 0;
    u8 mTimer12 = 0;
    Sphere mSphA[3], mSphB[3], mSphC;
    void setActionMode(int a1, int a2) { mActionMode1 = a1; mActionMode2 = a2; }
};

namespace mods { template <class T> T arg(void* a, int) { return *static_cast<T*>(a); } }
float g_ocLastImpact = 0.0f;
bool g_ocLastHeadLock = false;

namespace remaster {
bool is_active() { return true; }
namespace player { bool input_allowed() { return true; } }
namespace tuning {
struct Values {
    bool hiddenStance = true, combatTechniques = true, combatItemRoles = true;
    int64_t lizalfosStance = 65, dynalfosStance = 85, darknutStance = 100;
} v;
const Values& get() { return v; }
}
namespace ai::director { void notify_deleted(const fopAc_ac_c*) {} }
namespace combat::attack_context {
uint64_t attack_serial() { return 1; }
float melee_impact_for(daAlink_c*) { return 10.0f; }
}
namespace progression::medallions { float posture_scale(bool) { return 1.0f; } }
namespace combat::wolf_combat {
bool is_wolf_latch_active(const daAlink_c*) { return false; }
bool valid_wolf_melee_collider(const daAlink_c*, dCcD_GObjInf*) { return false; }
bool in_lunge_counter_window(const daAlink_c*) { return false; }
void on_lunge_counter_success() {}
}
namespace combat::stance {
void apply_item_pressure(daE_OC_c*, uint64_t, float impact, bool headLock) {
    g_ocLastImpact = impact;
    g_ocLastHeadLock = headLock;
}
}
namespace combat::item_roles {
roles::ItemPressureTracker g_tracker;
struct BokoblinItemHit { daE_OC_c* actor = nullptr; roles::CombatItem item = roles::CombatItem::None; bool wasAttacking = false; };
std::vector<BokoblinItemHit> g_ocHits;
void reset();
roles::CombatItem classify_collider(dCcD_GObjInf*);
"""
    + "".join(
        extract(item_src, name)
        for name in [
            "enabled",
            "before_bokoblin_damage",
            "after_bokoblin_damage",
            "classify_collider",
            "consume_item",
            "evaluate_hit",
            "tick",
            "reset",
            "notify_deleted",
        ]
    )
    + r"""
}
namespace combat::stance::adapters {
constexpr s16 kLizardAttack0 = 4, kLizardAttack = 5, kLizardTailAttack = 6, kLizardJump = 8;
constexpr s16 kLizardDrawback = 12, kLizardWolfBite = 13, kLizardSmallDamage = 20, kLizardBigDamage = 21, kLizardFirstTransition = 23;
struct Entry { fopAc_ac_c* actor = nullptr; State state; uint64_t lastParry = 0, attackingBash = 0; uint32_t bashFrame = 0; };
std::map<fpc_ProcID, Entry> g_states;
struct Contact {
    fopAc_ac_c* actor = nullptr;
    uint64_t serial = 0;
    float impact = 0;
    bool bash = false, attacking = false;
    roles::CombatItem item = roles::CombatItem::None;
};
std::vector<Contact> g_dnContacts, g_mfContacts, g_tnContacts;
"""
    + "".join(
        extract(adapters_src, name)
        for name in [
            "active",
            "entry_for",
            "melee_sword_or_shield",
            "dn_attacking_action",
            "dn_eligible",
            "dn_resistance",
            "dn_break_stance",
            "dn_force_flinch",
            "dn_parry_drawback",
            "before_dn_damage",
            "after_dn_damage",
            "mf_attacking_action",
            "mf_eligible",
            "mf_resistance",
            "mf_break_stance",
            "mf_force_flinch",
            "mf_parry_drawback",
            "before_mf_damage",
            "after_mf_damage",
            "tn_combat_phase",
            "tn_attacking_action",
            "tn_eligible",
            "tn_resistance",
            "tn_break_stance",
            "before_tn_damage",
            "after_tn_damage",
        ]
    )
    + r"""
}}

int main() {
    using namespace remaster::combat;

    // 1. Gale Boomerang interrupts attacking Bokoblin once, then rejects spam during cooldown.
    fopAc_ac_c boomActor{50, fpcNm_BOOMERANG_e};
    fopAc_ac_c potActor{51, fpcNm_Obj_Carry_e};
    daE_OC_c oc; oc.id = 1; oc.mSphs_cc[0].hit = true; g_col.type = AT_TYPE_BOOMERANG; g_col.ac = &boomActor;
    daE_OC_c* ocArg = &oc;
    item_roles::before_bokoblin_damage(nullptr, &ocArg, nullptr, nullptr);
    oc.mActionMode = 5; oc.field_0x6cc = 10;
    item_roles::after_bokoblin_damage(nullptr, &ocArg, nullptr, nullptr);
    assert(g_ocLastImpact == 16.0f && g_ocLastHeadLock);

    // Thrown pots (daObjCarry_c with AT_TYPE_IRON_BALL) are rejected as non-player items!
    g_col.type = AT_TYPE_IRON_BALL; g_col.ac = &potActor;
    assert(item_roles::classify_collider(&g_col) == roles::CombatItem::None);

    g_col.type = AT_TYPE_BOOMERANG; g_col.ac = &boomActor;
    g_ocLastImpact = 0.0f; oc.mActionMode = 4; oc.field_0x6cc = 0;
    item_roles::before_bokoblin_damage(nullptr, &ocArg, nullptr, nullptr);
    oc.mActionMode = 5; oc.field_0x6cc = 10;
    item_roles::after_bokoblin_damage(nullptr, &ocArg, nullptr, nullptr);
    assert(g_ocLastImpact == 0.0f); // anti-stunlock cooldown blocked immediate spam

    // 2. Ball & Chain cracks Armored Darknut's front shield guard open (mTimer12 >= 60, field_0xaa8 = true)!
    daB_TN_c tn; tn.id = 2; tn.name = fpcNm_B_TN_e; tn.mSphA[0].hit = true;
    g_col.type = AT_TYPE_IRON_BALL; g_col.ac = &g_link;
    daB_TN_c* tnArg = &tn;
    stance::adapters::before_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    tn.mActionMode1 = daB_TN_c::ACT_GUARDH; // vanilla blocked from the front
    stance::adapters::after_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    assert(tn.mTimer12 >= 60 && tn.field_0xaa8 && tn.mActionMode1 == daB_TN_c::ACT_GUARDH);

    // Dominion Rod arcane swing staggers Armored Darknut windup (mTimer12 >= 35, mTimer9 >= 15)!
    tn.mTimer12 = 0; tn.mTimer9 = 0; tn.mActionMode1 = daB_TN_c::ACT_ATTACKH;
    tn.mSphA[0].hit = false; tn.mSphB[0].hit = true;
    g_col.type = AT_TYPE_COPY_ROD; g_col.ac = &g_link;
    stance::adapters::before_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    stance::adapters::after_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    assert(tn.mTimer12 >= 35 && tn.mTimer9 >= 15);

    // 3. Ball & Chain smashes through Dynalfos active shield guard EVEN when field_0x6c8 == 4!
    e_mf_class mf; mf.actor.id = 3; mf.actor.name = fpcNm_E_MF_e; mf.field_0xf5c.hit = true;
    mf.mAction = 7; mf.field_0x6c8 = 4; // active ACTION_GUARD sets field_0x6c8 = 5 -> ticks to 4
    g_col.type = AT_TYPE_IRON_BALL; g_col.ac = &g_link;
    e_mf_class* mfArg = &mf;
    stance::adapters::before_mf_damage(nullptr, &mfArg, nullptr, nullptr);
    stance::adapters::after_mf_damage(nullptr, &mfArg, nullptr, nullptr);
    assert(mf.mAction == 12 && mf.actor.headLock && !mf.field_0xf5c.hit);
}
"""
)

print("Combat item roles and distinct armor identities passed")
