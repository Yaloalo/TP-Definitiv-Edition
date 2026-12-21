"""Exercise expanded stance/parry adapters (Lizalfos, Dynalfos, Darknut), attack context, and AI director callbacks."""
from fixture import ROOT, function, run
import re

def extract(source, name):
    match = re.search(r'^[A-Za-z0-9_:&<>]+\s+' + re.escape(name) + r'\(', source, re.M)
    if not match:
        return function(source, name)
    start = match.start()
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end] + '\n'

attack_ctx_src = (ROOT / "src/combat/attack_context.cpp").read_text()
adapters_src = (ROOT / "src/combat/stance_adapters.cpp").read_text()
director_src = (ROOT / "src/ai/director.cpp").read_text()

# 1. Attack context observable healing & impact callbacks.
run(
    r"""
#include <cassert>
#include <cstdint>
struct daAlink_c;
namespace remaster::combat::techniques {
enum class Attack { Ordinary, Heavy, GuardCounter };
Attack g_cur = Attack::Ordinary;
uint64_t g_ser = 7;
Attack current_attack(const daAlink_c*) { return g_cur; }
uint64_t attack_serial() { return g_ser; }
}
struct daPy_py_c {
    enum {
        CUT_TYPE_DOWN, CUT_TYPE_GUARD_ATTACK, CUT_TYPE_HEAD_JUMP, CUT_TYPE_TWIRL,
        CUT_TYPE_MORTAL_DRAW_A, CUT_TYPE_MORTAL_DRAW_B, CUT_TYPE_LARGE_JUMP_INIT,
        CUT_TYPE_LARGE_JUMP, CUT_TYPE_LARGE_JUMP_FINISH, CUT_TYPE_JUMP,
        CUT_TYPE_LARGE_TURN_LEFT, CUT_TYPE_LARGE_TURN_RIGHT,
        CUT_TYPE_TURN_LEFT, CUT_TYPE_TURN_RIGHT, CUT_TYPE_NORMAL,
        CUT_TYPE_WOLF_LOCK, CUT_TYPE_WOLF_JUMP, CUT_TYPE_WOLF_JUMP_S_FINISH,
        CUT_TYPE_WOLF_TURN_LEFT, CUT_TYPE_WOLF_TURN_RIGHT, CUT_TYPE_WOLF_JUMP_S
    };
};
struct daAlink_c : daPy_py_c {
    enum {
        PROC_WAIT, PROC_BOTTLE_DRINK, PROC_HORSE_BOTTLE_DRINK,
        PROC_CANOE_BOTTLE_DRINK, PROC_WOLF_SIT, PROC_CUT_FINISH, PROC_CUT_JUMP,
        PROC_WOLF_JUMP_ATTACK, PROC_WOLF_WAIT_ATTACK, PROC_WOLF_ROLL_ATTACK, PROC_WOLF_LOCK_ATTACK
    };
    int mProcID = PROC_WAIT;
    int cut = CUT_TYPE_NORMAL;
    bool wolf = false;
    int cutAt = 0, charge = 0;
    bool checkWolf() { return wolf; }
    int getCutType() { return cut; }
    int getCutAtFlg() { return cutAt; }
    int checkCutCharge() { return charge; }
};
bool g_active = true, g_running = true, g_wolfBusy = false;
namespace remaster {
bool is_active() { return g_active; }
namespace player { bool gameplay_running() { return g_running; } }
namespace healing::wolf { bool busy() { return g_wolfBusy; } }
namespace progression::medallions { float posture_scale(bool) { return 1.0f; } }
namespace combat::wolf_combat { bool in_lunge_counter_window(const daAlink_c*) { return false; } }
namespace combat::attack_context {
using AttackKind = techniques::Attack;
int g_healingVisibleTicks = 0;
"""
    + "".join(
        extract(attack_ctx_src, name)
        for name in [
            "visibly_healing",
            "current_attack",
            "attack_serial",
            "melee_impact_for",
            "tick",
            "reset",
            "observable_healing_ticks",
            "player_visibly_attacking",
        ]
    )
    + r"""
}}
int main() {
    using namespace remaster::combat::attack_context;
    daAlink_c link;
    tick(&link);
    assert(observable_healing_ticks() == 0);

    // Human drinking increments strictly while visibly in PROC_BOTTLE_DRINK during active gameplay.
    link.mProcID = daAlink_c::PROC_BOTTLE_DRINK;
    for (int i = 0; i < 15; ++i) tick(&link);
    assert(observable_healing_ticks() == 15);
    g_running = false;
    tick(&link);
    assert(observable_healing_ticks() == 0);
    g_running = true;

    // Wolf idle sitting does NOT count as healing; active Wolf recovery channel DOES count.
    link.wolf = true;
    link.mProcID = daAlink_c::PROC_WOLF_SIT;
    g_wolfBusy = false;
    tick(&link);
    assert(observable_healing_ticks() == 0);
    g_wolfBusy = true;
    for (int i = 0; i < 10; ++i) tick(&link);
    assert(observable_healing_ticks() == 10);
    reset();
    assert(observable_healing_ticks() == 0);

    link.wolf = false;
    remaster::combat::techniques::g_cur = AttackKind::Heavy;
    assert(melee_impact_for(&link) == 35.0f);
    remaster::combat::techniques::g_cur = AttackKind::GuardCounter;
    assert(melee_impact_for(&link) == 40.0f);
    remaster::combat::techniques::g_cur = AttackKind::Ordinary;
    link.cut = daPy_py_c::CUT_TYPE_HEAD_JUMP;
    assert(melee_impact_for(&link) == 40.0f);
}
"""
)

# 2. Expanded Stance & Parry Adapters (Lizalfos, Dynalfos, Darknut).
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
constexpr int AT_TYPE_NORMAL_SWORD = 1, AT_TYPE_MASTER_SWORD = 2, AT_TYPE_SHIELD_ATTACK = 4;

struct fopAc_ac_c { int id = 1, name = 0; };
struct fopEn_enemy_c : fopAc_ac_c {
    int health = 120;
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
int fopAcM_searchPlayerAngleY(fopAc_ac_c*) { return 0x1234; }
std::map<int, fopAc_ac_c*> g_live;
fopAc_ac_c* fopAcM_SearchByID(int id) { return g_live.contains(id) ? g_live[id] : nullptr; }

struct dCcD_GObjInf { int type = AT_TYPE_NORMAL_SWORD; bool ChkAtType(int t) { return (type & t) != 0; } } g_col;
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

struct e_dn_class {
    fopEn_enemy_c actor;
    void* anm_p = reinterpret_cast<void*>(1);
    s8 death_flag = 0, snap_angle_y_flag = 0;
    u8 status = 0;
    s16 action = 5, mode = 0, invulnerability_timer = 0, unk_timer_4 = 0;
    s16 field_0x750 = 0, field_0x70e = 0, field_0x70c = 0;
    s8 field_0x710 = 0;
    float field_0x74c = 0, field_0x704 = 0, field_0x708 = 0;
    struct { s16 y = 0; } field_0x724;
    struct { struct { s16 y = 0; } mHitDirection; } at_info;
    Sphere cc_sph[3];
    Sphere tate_sph;
};
struct e_mf_class {
    fopEn_enemy_c actor;
    void* mpModelMorf = reinterpret_cast<void*>(1);
    s8 field_0x6a4 = 0, field_0x80e = 0, field_0x6f0 = 0;
    u8 field_0x728 = 0;
    s16 mAction = 5, field_0x5b4 = 0, field_0x6c8 = 0, field_0x808 = 0;
    s16 field_0x730 = 0, field_0x6ee = 0, field_0x6ec = 0;
    float field_0x72c = 0, field_0x6e4 = 0, field_0x6e8 = 0;
    struct { s16 y = 0; } field_0x704;
    struct { struct { s16 y = 0; } mHitDirection; } mAtInfo;
    Sphere field_0xa7c[3];
    Sphere field_0xf5c;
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
    int mActionMode1 = ACT_ATTACKH, mActionMode2 = 0, mTimer9 = 0;
    s16 mInvincibilityTimer = 0;
    u8 mTimer12 = 0;
    Sphere mSphA[3], mSphB[3], mSphC;
    void setActionMode(int a1, int a2) { mActionMode1 = a1; mActionMode2 = a2; }
};

namespace mods { template <class T> T arg(void* a, int) { return *static_cast<T*>(a); } }
bool g_mode = true, g_allowed = true;
uint64_t g_serial = 1;
float g_impact = 35.0f;
std::vector<int> g_deletedIds;
namespace remaster {
bool is_active() { return g_mode; }
namespace player { bool input_allowed() { return g_allowed; } }
namespace tuning {
struct Values {
    bool hiddenStance = true, combatTechniques = true;
    int64_t lizalfosStance = 65, dynalfosStance = 85, darknutStance = 100;
} v;
const Values& get() { return v; }
}
namespace ai::director { void notify_deleted(const fopAc_ac_c* a) { if (a) g_deletedIds.push_back(a->id); } }
namespace combat::item_roles {
roles::CombatItem classify_collider(dCcD_GObjInf*) { return roles::CombatItem::None; }
roles::ItemPressureTracker::Evaluation consume_item(const fopAc_ac_c*, roles::CombatItem) { return {}; }
void notify_deleted(const fopAc_ac_c*) {}
}
namespace combat::attack_context {
uint64_t attack_serial() { return g_serial; }
float melee_impact_for(daAlink_c*) { return g_impact; }
}
namespace progression::medallions { float posture_scale(bool) { return 1.0f; } }
namespace combat::wolf_combat {
bool is_wolf_latch_active(const daAlink_c*) { return false; }
bool valid_wolf_melee_collider(const daAlink_c*, dCcD_GObjInf*) { return false; }
bool in_lunge_counter_window(const daAlink_c*) { return false; }
void on_lunge_counter_success() {}
}
namespace combat::stance::adapters {
constexpr s16 kLizardAttack0 = 4, kLizardAttack = 5, kLizardTailAttack = 6, kLizardJump = 8;
constexpr s16 kLizardDrawback = 12, kLizardWolfBite = 13, kLizardSmallDamage = 20, kLizardBigDamage = 21, kLizardFirstTransition = 23;
struct Entry { fopAc_ac_c* actor = nullptr; State state; uint64_t lastParry = 0, attackingBash = 0; uint32_t bashFrame = 0; };
std::map<fpc_ProcID, Entry> g_states;
struct Contact { fopAc_ac_c* actor = nullptr; uint64_t serial = 0; float impact = 0; bool bash = false, attacking = false; roles::CombatItem item = roles::CombatItem::None; };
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
            "deleted_dn",
            "mf_attacking_action",
            "mf_eligible",
            "mf_resistance",
            "mf_break_stance",
            "mf_force_flinch",
            "mf_parry_drawback",
            "before_mf_damage",
            "after_mf_damage",
            "deleted_mf",
            "tn_combat_phase",
            "tn_attacking_action",
            "tn_eligible",
            "tn_resistance",
            "tn_break_stance",
            "before_tn_damage",
            "after_tn_damage",
            "deleted_tn",
            "owns",
            "parry",
            "tick",
            "reset",
        ]
    )
    + r"""
}}
int main() {
    using namespace remaster::combat::stance::adapters;
    // Lizalfos: first heavy (35 / 65) suppresses native knockdown into flinch (20);
    // second heavy breaks stance into full knockdown (21).
    e_dn_class dn;
    dn.actor.id = 10;
    dn.actor.name = fpcNm_E_DN_e;
    dn.cc_sph[0].hit = true;
    dn.cc_sph[0].owner = &g_link;
    g_live[10] = &dn.actor;
    e_dn_class* dnArg = &dn;

    g_impact = 35.0f;
    g_serial = 1;
    before_dn_damage(nullptr, &dnArg, nullptr, nullptr);
    dn.action = 21;
    dn.invulnerability_timer = 1000;
    after_dn_damage(nullptr, &dnArg, nullptr, nullptr);
    assert(dn.action == 20 && dn.invulnerability_timer == 10);

    ++g_serial;
    dn.invulnerability_timer = 0;
    before_dn_damage(nullptr, &dnArg, nullptr, nullptr);
    dn.action = 20;
    dn.invulnerability_timer = 10;
    after_dn_damage(nullptr, &dnArg, nullptr, nullptr);
    assert(dn.action == 21 && dn.invulnerability_timer == 1000);

    // Lizalfos timed parry enters ACTION_DRAWBACK (12) and opens native Helm Splitter head-lock.
    reset();
    dn.action = 5;
    dn.invulnerability_timer = 0;
    ++g_serial;
    assert(parry(reinterpret_cast<fopAc_ac_c*>(&dn), &g_link));
    assert(dn.action == 12 && dn.actor.headLock);
    assert(!parry(reinterpret_cast<fopAc_ac_c*>(&dn), &g_link)); // duplicate parry rejected

    // Dynalfos timed parry + heavy follow-up breaks 85 stance into full knockdown (21).
    e_mf_class mf;
    mf.actor.id = 11;
    mf.actor.name = fpcNm_E_MF_e;
    mf.field_0xa7c[0].hit = true;
    mf.field_0xa7c[0].owner = &g_link;
    g_live[11] = &mf.actor;
    e_mf_class* mfArg = &mf;
    ++g_serial;
    assert(parry(reinterpret_cast<fopAc_ac_c*>(&mf), &g_link));
    assert(mf.mAction == 12 && mf.actor.headLock);

    ++g_serial;
    g_impact = 40.0f; // GuardCounter / Helm Splitter impact (45 + 40 >= 85)
    mf.field_0x6c8 = 0;
    before_mf_damage(nullptr, &mfArg, nullptr, nullptr);
    mf.mAction = 20;
    mf.field_0x6c8 = 10;
    after_mf_damage(nullptr, &mfArg, nullptr, nullptr);
    assert(mf.mAction == 21 && mf.field_0x6c8 == 1000);

    // Darknut Phase 1 Armored: timed parry opens mTimer12 >= 45 & ACT_GUARDH + field_0xaa8;
    // Phase 2 Unarmored: stance break enters ACT_YOROKE; ACT_CHANGEDEMO is never interrupted!
    daB_TN_c tn;
    tn.id = 12;
    tn.name = fpcNm_B_TN_e;
    tn.mSphA[0].hit = true;
    tn.mSphA[0].owner = &g_link;
    g_live[12] = &tn;
    daB_TN_c* tnArg = &tn;

    ++g_serial;
    tn.mActionMode1 = daB_TN_c::ACT_ATTACKH;
    assert(parry(&tn, &g_link));
    assert(tn.mActionMode1 == daB_TN_c::ACT_GUARDH && tn.field_0xaa8 && tn.mTimer12 >= 45);

    // Transition into ACT_CHANGEDEMO must never be overwritten by after_tn_damage.
    ++g_serial;
    tn.mActionMode1 = daB_TN_c::ACT_CHASEH;
    tn.mInvincibilityTimer = 0;
    g_impact = 100.0f;
    before_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    tn.mActionMode1 = daB_TN_c::ACT_CHANGEDEMO;
    tn.mInvincibilityTimer = 15;
    after_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    assert(tn.mActionMode1 == daB_TN_c::ACT_CHANGEDEMO);

    // Phase 2 Unarmored break enters ACT_YOROKE.
    reset();
    ++g_serial;
    tn.mActionMode1 = daB_TN_c::ACT_CHASEL;
    tn.mInvincibilityTimer = 0;
    g_impact = 90.0f; // >= 100 * 0.85
    before_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    tn.mActionMode1 = daB_TN_c::ACT_DAMAGEL;
    tn.mInvincibilityTimer = 15;
    after_tn_damage(nullptr, &tnArg, nullptr, nullptr);
    assert(tn.mActionMode1 == daB_TN_c::ACT_YOROKE);

    // Delete hooks purge stance state and notify AI director immediately.
    deleted_dn(nullptr, &dnArg, nullptr, nullptr);
    deleted_mf(nullptr, &mfArg, nullptr, nullptr);
    deleted_tn(nullptr, &tnArg, nullptr, nullptr);
    assert(g_states.empty() && g_deletedIds.size() == 3);
}
"""
)

# 3. Live AI Director adapter callbacks (attack reservation gating & lateral flank steering).
run(
    r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <string>
#include "ai/model.hpp"
using s16 = short;
using s8 = signed char;
using u8 = unsigned char;
struct ModContext {};
enum HookAction { HOOK_CONTINUE, HOOK_SKIP_ORIGINAL };
constexpr int fpcNm_E_OC_e = 1, fpcNm_E_DN_e = 2, fpcNm_E_MF_e = 3, fpcNm_B_TN_e = 4;
namespace remaster::ai::profiles {
constexpr CapabilityProfile kBokoblin{.profileName = fpcNm_E_OC_e, .basePriority = 10};
constexpr CapabilityProfile kLizalfos{.profileName = fpcNm_E_DN_e, .canGuard = true, .basePriority = 20};
constexpr CapabilityProfile kDynalfos{.profileName = fpcNm_E_MF_e, .canGuard = true, .basePriority = 25};
constexpr CapabilityProfile kDarknut{.profileName = fpcNm_B_TN_e, .canGuard = true, .basePriority = 40};
inline const CapabilityProfile* profile_for(int n) {
    if (n == 1) return &kBokoblin;
    if (n == 2) return &kLizalfos;
    if (n == 3) return &kDynalfos;
    if (n == 4) return &kDarknut;
    return nullptr;
}
}
struct cXyz { float x = 0, y = 0, z = 0; cXyz() = default; cXyz(float a, float b, float c) : x(a), y(b), z(c) {} };
constexpr float G_CM3D_F_INF = 1e9f;
float cM_ssin(s16) { return 0.5f; }
float cM_scos(s16) { return 0.866f; }
float g_probeGroundY = 0.0f;
struct dBgS_ObjGndChk { void SetPos(const cXyz*) {} };
struct Bgsp { float GroundCross(dBgS_ObjGndChk*) { return g_probeGroundY; } } g_bgsp;
Bgsp& dComIfG_Bgsp() { return g_bgsp; }

struct fopAc_ac_c {
    int id = 1, name = 1;
    float dist = 300.0f;
    s16 plAng = 0x2000;
    struct { cXyz pos{0, 0, 0}; struct { s16 y = 0x2000; } angle; } current;
};
struct fopEn_enemy_c : fopAc_ac_c {
    int health = 80;
    struct { s16 y = 0x2000; } shape_angle;
    float speedF = 12.0f;
    bool checkCutDownHitFlg() { return false; }
};
int fopAcM_GetID(fopAc_ac_c* a) { return a->id; }
int fopAcM_GetName(fopAc_ac_c* a) { return a->name; }
float fopAcM_searchPlayerDistanceXZ(fopAc_ac_c* a) { return a->dist; }
s16 fopAcM_searchPlayerAngleY(fopAc_ac_c* a) { return a->plAng; }
bool g_blockedLos = false;
bool fopAcM_otherBgCheck(fopAc_ac_c*, fopAc_ac_c*) { return g_blockedLos; }

struct daAlink_c : fopAc_ac_c {
    enum { PROC_WAIT, PROC_GUARD_SLIP };
    int mProcID = PROC_WAIT;
    bool checkWolf() { return false; }
    int checkUpperGuardAnime() { return 0; }
} g_player;
fopAc_ac_c* dComIfGp_getPlayer(int) { return &g_player; }
std::string g_stageName = "F_SP121";
int g_roomNo = 0, g_life = 12;
bool g_eventRun = false;
const char* dComIfGp_getStartStageName() { return g_stageName.c_str(); }
int dComIfGp_getStartStageRoomNo() { return g_roomNo; }
bool dComIfGp_event_runCheck() { return g_eventRun; }
int dComIfGs_getLife() { return g_life; }

struct daE_OC_c : fopEn_enemy_c {
    void* mpMorf = reinterpret_cast<void*>(1);
    int mActionMode = 3, mOcState = 4;
    s16 field_0x6c2 = 0, field_0x6cc = 0, field_0x6ce = 0;
    u8 field_0x6e3 = 0;
    bool water = false;
    bool checkWaterSurface() { return water; }
};
struct e_dn_class {
    fopEn_enemy_c actor;
    void* anm_p = reinterpret_cast<void*>(1);
    s8 death_flag = 0;
    u8 status = 0;
    s16 action = 3, mode = 1, timer[4]{0, 0, 0, 0}, invulnerability_timer = 0, search_angle_y = 0x2000;
    float pl_dir = 300.0f;
    struct { int ChkWallHit() { return 0; } } objacch;
};
struct e_mf_class {
    fopEn_enemy_c actor;
    void* mpModelMorf = reinterpret_cast<void*>(1);
    s8 field_0x6a4 = 0;
    u8 field_0x728 = 0;
    s16 mAction = 3, field_0x5b4 = 1, field_0x6c0[4]{0, 0, 0, 0}, field_0x6c8 = 0, mYAngleToPlayer = 0x2000;
    float mPlayerDistance = 300.0f;
    struct { int ChkWallHit() { return 0; } } mObjAcch;
};
struct daB_TN_c : fopEn_enemy_c {
    enum {
        ACT_ROOMDEMO, ACT_OPENING, ACT_WAITH, ACT_CHASEH, ACT_ATTACKH, ACT_ATTACKSHIELDH,
        ACT_GUARDH, ACT_DAMAGEH, ACT_CHANGEDEMO, ACT_CHASEL, ACT_ATTACKL, ACT_ATTACKSHIELDL,
        ACT_GUARDL, ACT_DAMAGEL, ACT_ENDING, ACT_YOROKE
    };
    enum { ACTION2_0_e = 0, ACTION2_3_e = 3, ACTION2_4_e = 4, ACTION2_100_e = 100 };
    void* mpModelMorf1 = reinterpret_cast<void*>(1);
    void* mpModelMorf2 = reinterpret_cast<void*>(1);
    int mActionMode1 = ACT_CHASEH, mActionMode2 = ACTION2_0_e, mTimer3 = 0;
    s16 mInvincibilityTimer = 0;
    bool mDisappear = false, mInactive = false;
};

namespace mods { template <class T> T arg(void* a, int) { return *static_cast<T*>(a); } }
bool g_active = true, g_running = true;
int g_healTicks = 0;
namespace remaster {
bool is_active() { return g_active; }
namespace player { bool gameplay_running() { return g_running; } }
namespace combat::attack_context {
bool player_visibly_attacking(const daAlink_c*) { return false; }
int observable_healing_ticks() { return g_healTicks; }
}
namespace tuning {
struct Values {
    bool sharedEnemyAi = true;
    int64_t maxSimultaneousAttackers = 1, aiHealReactionMs = 450;
} v;
const Values& get() { return v; }
}
namespace ai::director {
DirectorModel g_model;
std::string g_stage;
int g_room = -1;
void reset();
"""
    + "".join(
        extract(director_src, name)
        for name in [
            "sync_scene",
            "enabled_in_gameplay",
            "line_of_sight",
            "safe_ground_at_heading",
            "bokoblin_action_pre",
            "bokoblin_find_post",
            "lizalfos_action_pre",
            "lizalfos_fight_run_post",
            "dynalfos_action_pre",
            "dynalfos_fight_run_post",
            "darknut_action_pre",
            "tick",
            "reset",
            "notify_deleted",
            "manages",
            "decision_for",
        ]
    )
    + r"""
}}
int main() {
    using namespace remaster::ai::director;
    daB_TN_c tn; tn.id = 1; tn.name = fpcNm_B_TN_e; tn.dist = 320.0f; tn.mTimer3 = 25;
    daE_OC_c oc; oc.id = 2; oc.name = fpcNm_E_OC_e; oc.dist = 330.0f; oc.field_0x6c2 = 0;
    daB_TN_c* tnArg = &tn;
    daE_OC_c* ocArg = &oc;

    // Observe both, step with maxSimultaneousAttackers = 1: Darknut outranks Bokoblin!
    darknut_action_pre(nullptr, &tnArg, nullptr, nullptr);
    bokoblin_action_pre(nullptr, &ocArg, nullptr, nullptr);
    tick(&g_player);

    // Next action frame: Darknut holds reservation (mTimer3 clamped <= 12), Bokoblin is gated
    // (field_0x6c2 raised >= 12) and steered laterally as a flanker!
    tn.mTimer3 = 25;
    oc.field_0x6c2 = 0;
    oc.current.angle.y = 0x2000;
    darknut_action_pre(nullptr, &tnArg, nullptr, nullptr);
    bokoblin_action_pre(nullptr, &ocArg, nullptr, nullptr);
    bokoblin_find_post(nullptr, &ocArg, nullptr, nullptr);
    assert(tn.mTimer3 == 12);
    assert(oc.field_0x6c2 >= 12);
    assert(oc.current.angle.y != 0x2000);

    // Cliff/drop probe blocks unsafe flank steering off ledges!
    oc.current.angle.y = 0x2000;
    g_probeGroundY = -500.0f;
    bokoblin_find_post(nullptr, &ocArg, nullptr, nullptr);
    assert(oc.current.angle.y == 0x2000);
    g_probeGroundY = 0.0f;

    // Observable heal punish zeroes Darknut's attack timer immediately once heal delay is met.
    g_healTicks = 20;
    tick(&g_player);
    tn.mTimer3 = 40;
    darknut_action_pre(nullptr, &tnArg, nullptr, nullptr);
    assert(tn.mTimer3 == 0);

    // Cutscene / event immediately suspends & clears reservations.
    g_eventRun = true;
    tick(&g_player);
    g_eventRun = false;
    assert(decision_for(&tn).intent == remaster::ai::Intent::NativeFallback);
}
"""
)

print("Expanded stance adapters, attack context, and AI director callbacks passed")
