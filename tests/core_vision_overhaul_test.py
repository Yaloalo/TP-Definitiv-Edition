"""Exercise all five 0.19.0 core-vision overhaul systems:
1. Curated 8-Tear Vessels & paired-bead HUD (tears.cpp)
2. Veteran Ordon Intro Streamlining (ordon_streamline.cpp)
3. Secondary Enemy Stance & Timed-Parry Adapters (Stalfos, Chilfos, Aeralfos, ReDead Knight)
4. Signature Boss Posture & Timed-Parry Duels (Sword Ganondorf, Zant, King Bulblin, Death Sword)
5. Live L + D-Pad Tunic & X/Y Loadout Quick-Swap (quick_swap.cpp)
"""
from fixture import ROOT, function, run
import re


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


tears_src = (ROOT / "src/pacing/tears.cpp").read_text()
ordon_src = (ROOT / "src/pacing/ordon_streamline.cpp").read_text()
sec_src = (ROOT / "src/combat/secondary_stance.cpp").read_text()
boss_src = (ROOT / "src/combat/boss_duels.cpp").read_text()
qswap_src = (ROOT / "src/items/quick_swap.cpp").read_text()

# ---------------------------------------------------------------------------
# 1 & 2. 8-Tear Vessels (curated filler table + paired-bead HUD) & Veteran Ordon
# ---------------------------------------------------------------------------
run(
    r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <set>
#include <utility>
using u8 = uint8_t;
using u16 = uint16_t;
using f32 = float;
struct ModContext {};
enum HookAction { HOOK_CONTINUE, HOOK_SKIP_ORIGINAL };

bool g_active = true;
u8 g_darkArea = 0;
bool g_vesselOwned[3]{false, false, false};
bool g_darkCleared[3]{false, false, false};
u8 g_dropNums[3]{0, 0, 0};
std::set<std::pair<u8, u8>> g_tboxes, g_switches;

struct StageBit { u8 tbl; void onTbox(int bit) { g_tboxes.insert({tbl, static_cast<u8>(bit)}); } };
struct StageSave { u8 tbl; StageBit bit{tbl}; StageBit& getBit() { bit.tbl = tbl; return bit; } };
struct SaveData { StageSave s{0}; StageSave& getSave(int tbl) { s.tbl = static_cast<u8>(tbl); return s; } } g_saveDummy;
SaveData* dComIfGs_getSaveData() { return &g_saveDummy; }
void* dComIfGp_getStageStagInfo() { return nullptr; }
int dStage_stagInfo_GetSaveTbl(void*) { return -1; }
void dComIfGs_onTbox(int) {}
bool dComIfGs_isTbox(int) { return false; }
u8 dComIfGp_getNeedLightDropNum() { return 16; }
void fopAcM_delete(void*) {}

u8 dComIfGp_getStartStageDarkArea() { return g_darkArea; }
bool dComIfGs_isLightDropGetFlag(u8 a) { return a < 3 && g_vesselOwned[a]; }
bool dComIfGs_isDarkClearLV(u8 a) { return a < 3 && g_darkCleared[a]; }
u8 dComIfGs_getLightDropNum(u8 a) { return a < 3 ? g_dropNums[a] : 0; }
void dComIfGs_setLightDropNum(u8 a, u8 v) { if (a < 3) g_dropNums[a] = v; }
bool dComIfGs_isStageTbox(u8 tbl, u8 bit) { return g_tboxes.contains({tbl, bit}); }
void dComIfGs_onStageSwitch(u8 tbl, u8 bit) { g_switches.insert({tbl, bit}); }

struct daE_YM_c { enum { ACT_DOWN = 7 }; u8 mAction = 0, sw = 0; u8 getSwitchBit() const { return sw; } };
struct daObjDrop_c { int save = 0; int getSave() const { return save; } void removeBodyEffect() {} };

struct CPaneMgr { float alpha = 1.0f; float getAlphaRate() const { return alpha; } void setAlphaRate(float a) { alpha = a; } };
struct dMeter2Draw_c {
    CPaneMgr parent, si0, si1;
    CPaneMgr parts[16][3];
    CPaneMgr* mpLightDropParent = &parent;
    CPaneMgr* mpSIParent[2]{&si0, &si1};
    CPaneMgr* mpSIParts[16][3]{};
    f32 field_0x62c[16]{};
    u8 lastDrawnNum = 255, lastDrawnMode = 255;
    dMeter2Draw_c() {
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 3; ++j) mpSIParts[i][j] = &parts[i][j];
    }
    void drawLightDrop(u8 num, u8, f32, f32, f32, f32, u8 mode) { lastDrawnNum = num; lastDrawnMode = mode; }
};
struct dMeter2_c {
    dMeter2Draw_c draw;
    dMeter2Draw_c* mpMeterDraw = &draw;
    u8 mLightDropNum = 0;
    f32 mVesselPosX = 0, mVesselPosY = 0, mVesselScale = 1, mVesselAlpha = 1;
} g_meter2;
dMeter2_c* dMeter2Info_getMeterClass() { return &g_meter2; }

// Ordon mocks
int g_layer = 4;
u8 g_maxCount = 0;
std::set<u16> g_eventBits;
u8 g_tmpRegs[0x10000]{};
u8 g_swStep = 2;
bool g_swStage = true, g_swResult = false;
struct dComIfG_play_c { static int getLayerNo(int) { return g_layer; } };
u8 dMeter2Info_getMaxCount() { return g_maxCount; }
bool dComIfGs_isEventBit(u16 b) { return g_eventBits.contains(b); }
void dComIfGs_onEventBit(u16 b) { g_eventBits.insert(b); }
u8 dComIfGs_getTmpReg(u16 r) { return g_tmpRegs[r]; }
void dComIfGs_setTmpReg(u16 r, u8 v) { g_tmpRegs[r] = v; }
bool daNpcKakashi_chkSwdTutorialStage() { return g_swStage; }
u8 daNpcKakashi_getSwdTutorialStep() { return g_swStep; }
void daNpcKakashi_setSwdTutorialStep(u8 s) { g_swStep = s; }
void daNpcKakashi_setSwdTutorialResult(bool r) { g_swResult = r; }
void daNpcKakashi_clrSuccessCount() {}

struct daPy_py_c {
    enum { CUT_TYPE_NM_VERTICAL = 1, CUT_TYPE_JUMP = 10, CUT_TYPE_LARGE_JUMP_INIT, CUT_TYPE_LARGE_JUMP, CUT_TYPE_LARGE_JUMP_FINISH };
};
struct daCow_c {
    bool chase = true;
    u8 mPrm0 = 0;
    struct Pos { int pos = 0; } current;
    int eyePos = 0;
    struct Sound {
        bool inited = false;
        void init(void*, void*, u8, u8) { inited = true; }
    } mSound;
    bool isChaseCowGame() const { return chase; }
};
struct npc_ne_class { int8_t mWantsFish = 1; };
struct daNpc_Pachi_Taro_c { u8 getBitSW() { return 11; } u8 getBitSW2() { return 12; } };
void fopAcM_onSwitch(void*, u8 sw) { g_switches.insert({0xFF, sw}); }
struct daNpc_Kakashi_c { u8 mType = 0, field_0x138e = 0, field_0x1390 = 1, field_0x1391 = 0; int mCutType = 0; u16 mEvtNo = 0; };

namespace mods {
template <class T> T arg(void* a, int idx) { return *static_cast<T*>(static_cast<void**>(a)[idx]); }
template <class T> T& arg_ref(void* a, int idx) { return *static_cast<T*>(static_cast<void**>(a)[idx]); }
}

namespace remaster {
bool is_active() { return g_active; }
namespace tuning {
struct Values { bool eightTearVessels = true, streamlinedOrdon = true; } v;
const Values& get() { return v; }
}
namespace pacing::tears {
struct FillerTear { u8 saveTbl, tbox, sw; };
"""
    + tears_src[tears_src.index("constexpr FillerTear kFaronFiller") : tears_src.index("static const u16 l_sizuku_app_effect_list")]
    + r"""
}
namespace pacing::ordon {
"""
    + "".join(
        extract(ordon_src, n)
        for n in [
            "enabled",
            "is_jump_cut",
            "before_cow_initialize",
            "before_cat_execute",
            "before_slingshot_target_check",
            "after_scarecrow_hit_check",
            "before_scarecrow_sword_tutorial",
        ]
    )
    + r"""
}}

int main() {
    using namespace remaster;
    // 1. Fresh Lanayru Vessel (area = 2): pre-marks 8 curated filler Tears (0 -> 8),
    //    syncs mLightDropNum = 8 silently (mode 0, no spurious pickup SFX!), and leaves
    //    Twilit Bloat (tbox 53) & Mother-and-Child Isles (tbox 45) untouched!
    g_vesselOwned[2] = true;
    g_darkArea = 2;
    pacing::tears::reconcile_eight_tear_vessel(2);
    assert(g_dropNums[2] == 8 && g_meter2.mLightDropNum == 8 && g_meter2.draw.lastDrawnMode == 0);
    assert(!g_tboxes.contains({0x04, 53}) && !g_tboxes.contains({0x04, 45}));
    // Idempotent on repeat reconcile:
    pacing::tears::reconcile_eight_tear_vessel(2);
    assert(g_dropNums[2] == 8);
    // Paired-bead HUD maps 8 -> 0 beads (with animMode clamped to 0!), 9 -> 2 beads, 12 -> 8, 15 -> 14, 16 -> 16!
    assert(pacing::tears::visual_beads_for(8) == 0);
    assert(pacing::tears::visual_beads_for(9) == 2);
    assert(pacing::tears::visual_beads_for(12) == 8);
    assert(pacing::tears::visual_beads_for(15) == 14);
    assert(pacing::tears::visual_beads_for(16) == 16);

    dMeter2Draw_c meter;
    dMeter2Draw_c* meterPtr = &meter;
    u8 zeroNum = 8, zeroMode = 1;
    void* zeroArgs[8]{&meterPtr, &zeroNum, nullptr, nullptr, nullptr, nullptr, nullptr, &zeroMode};
    pacing::tears::before_draw_light_drop(nullptr, zeroArgs, nullptr, nullptr);
    assert(zeroNum == 0 && zeroMode == 0); // prevents out-of-bounds field_0x620[2] write!

    u8 rawNum = 9, animMode = 1;
    void* drawArgs[8]{&meterPtr, &rawNum, nullptr, nullptr, nullptr, nullptr, nullptr, &animMode};
    pacing::tears::before_draw_light_drop(nullptr, drawArgs, nullptr, nullptr);
    assert(rawNum == 2 && animMode == 1);
    pacing::tears::after_draw_light_drop(nullptr, drawArgs, nullptr, nullptr);
    assert(meter.field_0x62c[0] == 18.0f); // paired lower bead flashes too!

    // 2. Veteran Ordon Intro: Day 1 caps at 3 goats, Day 3 at 5 goats, post-Twilight (M_002=0x1580) keeps all 20!
    daCow_c cow; daCow_c* cowPtr = &cow; void* cowArgs[]{&cowPtr};
    bool cowOk = true;
    g_layer = 4; g_maxCount = 2;
    assert(pacing::ordon::before_cow_initialize(nullptr, cowArgs, &cowOk, nullptr) == HOOK_CONTINUE);
    g_maxCount = 3;
    assert(pacing::ordon::before_cow_initialize(nullptr, cowArgs, &cowOk, nullptr) == HOOK_SKIP_ORIGINAL && !cowOk && cow.mSound.inited);
    g_layer = 5; g_maxCount = 4;
    assert(pacing::ordon::before_cow_initialize(nullptr, cowArgs, &cowOk, nullptr) == HOOK_CONTINUE);
    g_eventBits.insert(0x1580); g_maxCount = 19; // Post-Twilight PoH minigame untouched!
    assert(pacing::ordon::before_cow_initialize(nullptr, cowArgs, &cowOk, nullptr) == HOOK_CONTINUE);

    // Cat 1-fish flag (0x3902), 2-hit Slingshot drill (TmpReg 0xF4FF -> 7), and 1-2 strike Scarecrow!
    npc_ne_class cat; npc_ne_class* catPtr = &cat; void* catArgs[]{&catPtr};
    pacing::ordon::before_cat_execute(nullptr, catArgs, nullptr, nullptr);
    assert(g_eventBits.contains(0x3902));

    daNpc_Pachi_Taro_c taro; daNpc_Pachi_Taro_c* taroPtr = &taro; void* taroArgs[]{&taroPtr};
    g_tmpRegs[0xF4FF] = 2;
    pacing::ordon::before_slingshot_target_check(nullptr, taroArgs, nullptr, nullptr);
    assert(g_tmpRegs[0xF4FF] == 7);

    daNpc_Kakashi_c kak; daNpc_Kakashi_c* kakPtr = &kak; void* kakArgs[]{&kakPtr};
    g_swStep = 2; kak.mCutType = daPy_py_c::CUT_TYPE_NM_VERTICAL;
    int tutRes = 0;
    assert(pacing::ordon::before_scarecrow_sword_tutorial(nullptr, kakArgs, &tutRes, nullptr) == HOOK_SKIP_ORIGINAL);
    assert(g_swStep == 5 && kak.mEvtNo == 16);
    g_swStep = 2; kak.field_0x1390 = 1; kak.mCutType = daPy_py_c::CUT_TYPE_JUMP;
    pacing::ordon::after_scarecrow_hit_check(nullptr, kakArgs, nullptr, nullptr);
    assert(g_swStep == 6); // 1-strike Jump Attack instant clear!
}
"""
)

# ---------------------------------------------------------------------------
# 3 & 4. Secondary Enemy Stance Adapters & Signature Boss Posture/Parry Duels
# ---------------------------------------------------------------------------
run(
    r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>
#include "combat/role_models.hpp"
#include "combat/stance_model.hpp"

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using s8 = int8_t;
using s16 = int16_t;
using f32 = float;
using BOOL = int;
using fpc_ProcID = int;
constexpr BOOL TRUE = 1, FALSE = 0;
struct ModContext {};
enum HookAction { HOOK_CONTINUE, HOOK_SKIP_ORIGINAL };
struct { uint32_t mCounter0 = 1; } g_Counter;

constexpr int fpcNm_E_SF_e = 1, fpcNm_E_KK_e = 2, fpcNm_B_GG_e = 3, fpcNm_E_GI_e = 4;
constexpr int fpcNm_B_GND_e = 5, fpcNm_B_ZANT_e = 6, fpcNm_E_RDB_e = 7, fpcNm_E_VT_e = 8;
constexpr int AT_TYPE_NORMAL_SWORD = 1, AT_TYPE_MASTER_SWORD = 2, AT_TYPE_SHIELD_ATTACK = 4;
constexpr int dItemNo_IRONBALL_e = 16;
constexpr int Z2SE_EN_ZAN_CTL_V_ZEIZEI = 1, Z2SE_EN_RDB_V_DAMAGE = 2, Z2SE_EN_RDB_V_AWAKE = 3;

struct cXyz { float x = 0, y = 0, z = 0; };
struct J3DAnmTransform {};
struct J3DFrameCtrl { enum { EMode_NONE = 0, EMode_LOOP = 2 }; };
J3DAnmTransform g_dummyAnm;
void* dComIfG_getObjectRes(const char*, int) { return &g_dummyAnm; }
void dComIfGs_offOneZoneSwitch(int, int) {}
struct Vib { void StopQuake(int) {} } g_vib;
Vib& dComIfGp_getVibration() { return g_vib; }
bool checkItemGet(u8, int) { return true; }
const char* dComIfGp_getStartStageName() { return "D_MN09"; }

struct fopAc_ac_c { int id = 1, name = 0; int room = 0; };
int fopAcM_GetID(fopAc_ac_c* a) { return a->id; }
int fopAcM_GetName(fopAc_ac_c* a) { return a->name; }
int fopAcM_GetRoomNo(fopAc_ac_c* a) { return a->room; }
bool fopAcM_checkHookCarryNow(fopAc_ac_c*) { return false; }
std::map<int, fopAc_ac_c*> g_live;
fopAc_ac_c* fopAcM_SearchByID(int id) { return g_live.contains(id) ? g_live[id] : nullptr; }

struct fopEn_enemy_c : fopAc_ac_c {
    int health = 200;
    cXyz eyePos{};
    struct { s16 y = 0; } shape_angle;
    struct { float y = 0; } speed;
    float speedF = 0, gravity = 0, maxFallSpeed = 0;
    bool downFlg = false, downHit = false, headLock = false;
    bool checkDownFlg() const { return downFlg; }
    bool checkCutDownHitFlg() const { return downHit; }
    bool checkHeadLockFlg() const { return headLock; }
    void onHeadLockFlg() { headLock = true; }
    void offHeadLockFlg() { headLock = false; }
    void setHeadLockPos(cXyz*) {}
};

struct dCcD_GObjInf {
    int type = AT_TYPE_MASTER_SWORD;
    bool ChkAtType(int t) const { return (type & t) != 0; }
} g_col;

struct Sphere {
    bool hit = false, shield = false, atSet = true, tgSet = true, coSet = true;
    dCcD_GObjInf* obj = &g_col;
    fopAc_ac_c* owner = nullptr;
    void* gobj = nullptr;
    int ChkTgHit() const { return hit ? 1 : 0; }
    int ChkTgShield() const { return shield ? 1 : 0; }
    void ClrTgHit() { hit = false; }
    void OffAtSetBit() { atSet = false; }
    void OffTgSetBit() { tgSet = false; }
    void OffTgShield() { shield = false; }
    void OffCoSetBit() { coSet = false; }
    dCcD_GObjInf* GetTgHitObj() { return obj; }
    fopAc_ac_c* GetTgHitAc() { return owner; }
    void* GetTgHitGObj() { return gobj; }
};

struct Morf {
    float frame = 0.0f;
    float getFrame() const { return frame; }
    void setFrame(float f) { frame = f; }
    void setAnm(J3DAnmTransform*, int, float, float, float, float) {}
} g_morf;

struct daPy_py_c : fopAc_ac_c { bool checkHookshotReturnMode() const { return false; } };
struct daAlink_c : daPy_py_c {
    bool wolf = false;
    Sphere mTgCyls[3];
    bool checkWolf() const { return wolf; }
} g_link;
daAlink_c* daAlink_getAlinkActorClass() { return &g_link; }
daPy_py_c* daPy_getPlayerActorClass() { return &g_link; }

// Secondary Enemy Structs
struct e_sf_class {
    fopEn_enemy_c actor;
    Morf* mpModelMorf = &g_morf;
    s16 mAction = 5, mActionPhase = 0, mDemoMode = 0, mInvulnerabilityTimer = 0, mUnkTimer2 = 0;
    Sphere mCcSphs[3], mTateSph;
};
struct daE_KK_c : fopEn_enemy_c {
    Morf* mpMorfSO = &g_morf;
    Morf* mpWeaponMorfSO = &g_morf;
    int mActionMode = 8, mMoveMode = 2;
    u8 mDamageTimer = 0, field_0x679 = 0, field_0x67d = 0;
    Sphere mCyl;
    void setActionMode(int a, int m) { mActionMode = a; mMoveMode = m; }
};
struct daB_GG_c : fopEn_enemy_c {
    Morf* mpModelMorf = &g_morf;
    int mAnm = 0;
    u8 mType = 1, mAction = 0, mSubAction = 2, mMode = 1, mCamMode = 0;
    f32 field_0x5bc = 0.0f;
    s16 field_0x5cc = 0;
    Sphere mCcCyl, mCcShieldSph, mCcSph[3];
    void SetAction(u8 a, u8 s, u8 m) { mAction = a; mSubAction = s; mMode = m; }
};
struct daE_GI_c : fopEn_enemy_c {
    Morf* mpModelMorf = &g_morf;
    int mActionMode = 2, mMoveMode = 2, mInvulnerabilityTimer = 0, mPlayerStunTimer = 30, mCryTimer = 60;
    u8 mDamageDirection = 0, field_0x6a0 = 3, mIsOnHeadLock = 0;
    Sphere mCcSph[2], mAtSph[4];
    void setBck(int, u8, f32, f32) {}
    void setActionMode(int a, int m) { mActionMode = a; mMoveMode = m; offHeadLockFlg(); }
};

// Boss Duel Structs
struct b_gnd_class : fopEn_enemy_c {
    Morf* mpModelMorf = &g_morf;
    int mDrawHorse = 0, mAnmID = 0;
    u8 mNoDrawTimer = 0, field_0xc77 = 1, field_0xc78 = 0, field_0xc79 = 1, field_0xc7c = 0;
    s16 mDemoCamMode = 0, mActionMode = 12, mMoveMode = 0, mDamageInvulnerabilityTimer = 15, field_0xeac = 0;
    s16 field_0xc44[10]{};
    u16 field_0x1e0a = 0, field_0x1e0c = 0;
    f32 field_0xeb0 = 0;
    Sphere mGndSph[3], mAtSph, mDefSph;
    bool checkRide() const { return mDrawHorse != 0; }
};
struct daB_ZANT_c : fopEn_enemy_c {
    enum { PHASE_LAST = 6 };
    enum { ACT_LAST_START_DEMO = 17, ACT_LAST_ATTACK = 18, ACT_LAST_TIRED = 19, ACT_LAST_DAMAGE = 20, ACT_LAST_END_DEMO = 21 };
    enum { BCK_ZAN_FAINT = 0x10, BCK_ZAN_SW_FATIGUE = 0x3A };
    u8 mFightPhase = PHASE_LAST, mFightCycle = 0, field_0x702 = 1;
    int mAction = ACT_LAST_ATTACK, mMode = 11, mModeTimer = 0, field_0x6ec = 200, field_0x6f0 = 0;
    s16 field_0x6f8 = 0x2000;
    struct { void startCreatureVoice(int, int) {} } mSound;
    Sphere mBodySphCc[2], mRollCc, mSwordCc[2];
    void setBck(int, u8, f32, f32) {}
    void setActionMode(int a, int m) { mAction = a; mMode = m; }
    void setTgHitBit(int) {}
    void setTgShield(int) {}
    void setTgType(u32) {}
};
struct e_rdb_class {
    enum { BCK_RB_DOWN = 0x11 };
    fopEn_enemy_c enemy;
    Morf* mpModelMorf = &g_morf;
    struct { void startCreatureVoice(int, int) {} } mSound;
    int mAnm = 0;
    s16 mAction = 5, mMode = 0, mDemoMode = 0, field_0x6c0 = 0, field_0x6c2 = 0;
    s16 field_0x6b8[4]{};
    s8 field_0x6c4 = 1, field_0xfcc = 5, field_0xfe6 = 0;
    Sphere field_0x944[3], field_0xe64;
};
struct daE_VA_c : fopEn_enemy_c {
    enum {
        ACTION_OPACI_WAIT_e = 11, ACTION_OPACI_FLY_e = 12, ACTION_OPACI_DOWN_e = 13,
        ACTION_OPACI_DOWN_DAMAGE_e = 14, ACTION_OPACI_CHASE_e = 15, ACTION_OPACI_ATTACK_e = 16,
        ACTION_OPACI_DAMAGE_e = 17, ACTION_OPACI_FLIP_e = 18, ACTION_OPACI_FADE_AWAY_e = 19, ACTION_OPACI_DEATH_e = 20
    };
    Morf* mpMorf = &g_morf;
    int mAction = ACTION_OPACI_ATTACK_e, mMode = 1, mAlphaType = 2;
    s16 mAttackSphIFrameTimer = 0, mBodyCylIFrameTimer = 0, mOffTgTimer = 0;
    u8 field_0x1381 = 0, field_0x1386 = 0, mRopesEnabled = 0;
    Sphere mBodyCyls[3], mAttackSphs[4];
    void setActionMode(int a, int m) { mAction = a; mMode = m; field_0x1381 = 0; }
};

namespace mods { template <class T> T arg(void* a, int) { return *static_cast<T*>(a); } }
uint64_t g_serial = 1;
float g_impact = 80.0f;

namespace remaster {
bool is_active() { return true; }
namespace player { bool input_allowed() { return true; } }
namespace tuning {
struct Values {
    bool hiddenStance = true, bossDuels = true, combatTechniques = true;
    int64_t stalfosStance = 70, chilfosStance = 75, aeralfosStance = 85, redeadStance = 95;
    int64_t ganondorfStance = 100, zantStance = 90, kingBulblinStance = 100, deathSwordStance = 90;
} v;
const Values& get() { return v; }
}
namespace ai::director { void notify_deleted(const fopAc_ac_c*) {} }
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
namespace combat::stance::secondary {
struct Entry { fopAc_ac_c* actor = nullptr; State state; uint64_t lastParry = 0, attackingBash = 0; uint32_t bashFrame = 0; };
std::map<fpc_ProcID, Entry> g_states;
struct Contact { fopAc_ac_c* actor = nullptr; uint64_t serial = 0; float impact = 0; bool bash = false, attacking = false; roles::CombatItem item = roles::CombatItem::None; };
std::vector<Contact> g_sfContacts, g_kkContacts, g_ggContacts, g_giContacts;
constexpr s16 kSfAttack0 = 4, kSfAttack = 5, kSfGuard = 7, kSfDrawback = 8, kSfSmallDamage = 20, kSfCrash = 0x1E;
"""
    + "".join(
        extract(sec_src, n)
        for n in [
            "active", "entry_for", "melee_sword_or_shield",
            "sf_attacking", "sf_eligible", "sf_resistance", "sf_crumble", "sf_drawback", "before_sf_damage", "after_sf_damage",
            "kk_attacking", "kk_eligible", "kk_resistance", "kk_break_stance", "before_kk_damage", "after_kk_damage",
            "gg_attacking", "gg_eligible", "gg_resistance", "gg_break_or_stagger", "before_gg_damage", "after_gg_damage",
            "gi_attacking", "gi_eligible", "gi_resistance", "gi_release_scream_safely", "gi_stagger", "before_gi_damage", "after_gi_damage",
            "owns", "parry", "reset",
        ]
    )
    + r"""
}
namespace combat::stance::boss_duels {
struct Entry { fopAc_ac_c* actor = nullptr; State state; uint64_t lastParry = 0, attackingBash = 0; uint32_t bashFrame = 0; };
std::map<fpc_ProcID, Entry> g_states;
struct Contact { fopAc_ac_c* actor = nullptr; uint64_t serial = 0; float impact = 0; bool bash = false, attacking = false, blocked = false; roles::CombatItem item = roles::CombatItem::None; };
std::vector<Contact> g_gndContacts, g_zantContacts, g_rdbContacts, g_vaContacts;
constexpr s16 kGndWait = 10, kGndAttack = 11, kGndDefence = 12, kGndJump = 13, kGndTuba = 19, kGndDamage = 20, kGndDown = 21, kGndEnd = 22;
constexpr int kGndBckDamageA = 0x21, kGndBckTubazeriLose = 0x58;
constexpr s16 kRdbStart = 0, kRdbAttack = 3, kRdbSpinAttack = 4, kRdbDefence = 5, kRdbDamage = 6, kRdbEnd = 7;
"""
    + "".join(
        extract(boss_src, n)
        for n in [
            "active", "entry_for", "melee_sword_or_shield",
            "gnd_eligible", "gnd_attacking", "gnd_resistance", "gnd_apply_stagger", "before_gnd_damage", "after_gnd_damage",
            "zant_eligible", "zant_spinning", "zant_attacking", "zant_resistance", "zant_break_stance", "before_zant_damage", "after_zant_damage",
            "rdb_eligible", "rdb_attacking", "rdb_resistance", "rdb_break_stance", "before_rdb_damage", "after_rdb_damage",
            "va_eligible", "va_attacking", "va_resistance", "va_break_stance", "before_va_damage", "after_va_damage",
            "owns", "parry", "reset",
        ]
    )
    + r"""
}}

int main() {
    using namespace remaster::combat::stance;
    // --- Secondary Enemies ---
    // 1. Stalfos posture break crumbles into bone pile (0x1E, health = 0)!
    e_sf_class sf; sf.actor.id = 1; sf.actor.name = fpcNm_E_SF_e;
    sf.mCcSphs[0].hit = true; sf.mCcSphs[0].owner = &g_link;
    e_sf_class* sfArg = &sf;
    g_impact = 75.0f; ++g_serial;
    secondary::before_sf_damage(nullptr, &sfArg, nullptr, nullptr);
    sf.mAction = 20; sf.mInvulnerabilityTimer = 10;
    secondary::after_sf_damage(nullptr, &sfArg, nullptr, nullptr);
    assert(sf.mAction == 0x1E && sf.actor.health == 0);

    // 2. Chilfos: child javelin (field_0x679 == 1) is rejected; armed Chilfos posture break shatters spear (7, 0)!
    daE_KK_c javelin; javelin.id = 2; javelin.name = fpcNm_E_KK_e; javelin.field_0x679 = 1; javelin.mpMorfSO = nullptr;
    assert(!secondary::parry(&javelin, &g_link));
    daE_KK_c kk; kk.id = 3; kk.name = fpcNm_E_KK_e; kk.mCyl.hit = true; kk.mCyl.owner = &g_link;
    daE_KK_c* kkArg = &kk; ++g_serial;
    secondary::before_kk_damage(nullptr, &kkArg, nullptr, nullptr);
    kk.mActionMode = 6; // blocked with ice spear
    secondary::after_kk_damage(nullptr, &kkArg, nullptr, nullptr);
    assert(!kk.headLock); // 75 * 0.65 = 48.75 < 75 first blocked hit builds posture
    ++g_serial;
    secondary::before_kk_damage(nullptr, &kkArg, nullptr, nullptr);
    secondary::after_kk_damage(nullptr, &kkArg, nullptr, nullptr);
    assert(kk.mActionMode == 7 && kk.mMoveMode == 0); // second blocked heavy shatters ice spear!

    // 3. Aeralfos aerial swoop timed parry knocks it into pit-safe crash-fall (0, 3, 11),
    //    and grounded break initializes BCK_GGB_FAINT (0x16) before SetAction(1, 3, 4)!
    daB_GG_c gg; gg.id = 4; gg.name = fpcNm_B_GG_e; ++g_serial;
    assert(secondary::parry(&gg, &g_link));
    assert(gg.mAction == 0 && gg.mSubAction == 3 && gg.mMode == 11);
    gg.mAction = 1; gg.mSubAction = 2; gg.mMode = 0; ++g_serial;
    assert(secondary::parry(&gg, &g_link));
    assert(gg.mAnm == 0x16 && gg.mAction == 1 && gg.mSubAction == 3 && gg.mMode == 4 && gg.headLock);

    // 4. ReDead Knight timed parry during paralysis scream clears hyper-armor, disables mAtSph[0..3],
    //    keeps headLock active even though setActionMode(4, 2) calls offHeadLockFlg(), & unwinds scream!
    daE_GI_c gi; gi.id = 5; gi.name = fpcNm_E_GI_e; ++g_serial;
    assert(secondary::parry(&gi, &g_link));
    assert(gi.field_0x6a0 == 0 && gi.mPlayerStunTimer == 1 && gi.mCryTimer == 20 && gi.headLock && !gi.mAtSph[0].atSet);

    // --- Signature Boss Duels ---
    // 5. Final Phase Sword Ganondorf: horseback phase is ignored; on-foot blocked frontal strikes break posture
    //    into B_GND_BCK_EGND_TUBAZERI_LOSE (0x58, ACTION_JUMP=13, mMoveMode=5, field_0xc7c=1)!
    b_gnd_class gnd; gnd.id = 10; gnd.name = fpcNm_B_GND_e;
    gnd.mDrawHorse = 1; gnd.mActionMode = 11; ++g_serial;
    assert(!boss_duels::parry(&gnd, &g_link)); // Horseback phase untouched!

    gnd.mDrawHorse = 0; gnd.mActionMode = 12; gnd.mDefSph.hit = true; gnd.mDefSph.owner = &g_link;
    b_gnd_class* gndArg = &gnd;
    g_impact = 80.0f; // 80 * 0.75 = 60 posture per blocked frontal strike (2 strikes break 100!)
    ++g_serial;
    boss_duels::before_gnd_damage(nullptr, &gndArg, nullptr, nullptr);
    boss_duels::after_gnd_damage(nullptr, &gndArg, nullptr, nullptr);
    assert(gnd.mActionMode == 12);
    ++g_serial;
    boss_duels::before_gnd_damage(nullptr, &gndArg, nullptr, nullptr);
    boss_duels::after_gnd_damage(nullptr, &gndArg, nullptr, nullptr);
    assert(gnd.mActionMode == 13 && gnd.mMoveMode == 5 && gnd.mAnmID == 0x58 && gnd.field_0xc7c == 1 && gnd.headLock);

    // Timed parry on Ganondorf's sword swing (even if mActionMode just flipped to 12 on frame 0!) opens counter window!
    boss_duels::reset();
    gnd.mActionMode = 12; gnd.mMoveMode = 0; g_morf.frame = 0.0f;
    g_link.mTgCyls[0].hit = true; g_link.mTgCyls[0].gobj = &gnd.mAtSph;
    ++g_serial;
    assert(boss_duels::parry(&gnd, &g_link));
    assert(gnd.mActionMode == 13 && gnd.mMoveMode == 5 && gnd.mAnmID == 0x21 && gnd.field_0x1e0a == 2);
    g_link.mTgCyls[0].hit = false;

    // 6. Final Zant spinning cyclone posture break transitions into spin-down exhaustion (mMode = 12 -> ACT_LAST_TIRED)!
    daB_ZANT_c zant; zant.id = 11; zant.name = fpcNm_B_ZANT_e;
    zant.mRollCc.hit = true; zant.mRollCc.owner = &g_link;
    daB_ZANT_c* zantArg = &zant;
    g_impact = 140.0f; ++g_serial;
    boss_duels::before_zant_damage(nullptr, &zantArg, nullptr, nullptr);
    boss_duels::after_zant_damage(nullptr, &zantArg, nullptr, nullptr);
    assert(zant.mMode == 12 && zant.speedF == 0.0f);

    // 7. King Bulblin frontal axe posture break floors him (BCK_RB_DOWN) without overflowing field_0xfcc >= 6!
    e_rdb_class rdb; rdb.enemy.id = 12; rdb.enemy.name = fpcNm_E_RDB_e;
    rdb.field_0xe64.hit = true; rdb.field_0xe64.shield = true; rdb.field_0xe64.owner = &g_link;
    rdb.field_0xfcc = 5; // 1 away from D_MN09 maxDowns = 6!
    e_rdb_class* rdbArg = &rdb;
    g_impact = 160.0f; ++g_serial;
    boss_duels::before_rdb_damage(nullptr, &rdbArg, nullptr, nullptr);
    boss_duels::after_rdb_damage(nullptr, &rdbArg, nullptr, nullptr);
    assert(rdb.mAction == 6 && rdb.mMode == 10 && rdb.field_0xfcc == 5); // never prematurely kills!

    // 8. Death Sword ignores high-altitude ACTION_OPACI_FLY_e (preserving 3-arrow shoot-down),
    //    advances frame past 33 on non-break timed parry, and enforces gravity = -5.0f on posture break!
    daE_VA_c va; va.id = 13; va.name = fpcNm_E_VT_e;
    va.mAction = daE_VA_c::ACTION_OPACI_FLY_e;
    assert(!boss_duels::va_eligible(&va));
    va.mAction = daE_VA_c::ACTION_OPACI_ATTACK_e;
    g_morf.frame = 31.0f; ++g_serial;
    assert(boss_duels::parry(&va, &g_link) && g_morf.frame == 34.0f);
    va.mAttackSphs[0].hit = true; va.mAttackSphs[0].owner = &g_link;
    daE_VA_c* vaArg = &va;
    g_impact = 140.0f; ++g_serial;
    boss_duels::before_va_damage(nullptr, &vaArg, nullptr, nullptr);
    boss_duels::after_va_damage(nullptr, &vaArg, nullptr, nullptr);
    assert(va.mAction == daE_VA_c::ACTION_OPACI_DOWN_e && va.field_0x1381 == 1 && va.gravity == -5.0f);
}
"""
)

# ---------------------------------------------------------------------------
# 5. Live L + D-Pad Quick-Swap Tunic & X/Y Loadout Cycling
# ---------------------------------------------------------------------------
run(
    r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
struct ModContext {};
enum HookAction { HOOK_CONTINUE, HOOK_SKIP_ORIGINAL };

constexpr u32 PAD_1 = 0, PAD_BUTTON_LEFT = 1, PAD_BUTTON_RIGHT = 2, PAD_BUTTON_DOWN = 4, PAD_BUTTON_UP = 8;
constexpr int SELECT_ITEM_X = 0, SELECT_ITEM_Y = 1, KOKIRI_CLOTHES_FLAG = 0, Z2SE_SY_ITEM_SET_X = 0x4F;
constexpr u8 dItemNo_NONE_e = 0xFF, dItemNo_BOMB_BAG_LV1_e = 0x50;
constexpr u8 dItemNo_WEAR_CASUAL_e = 1, dItemNo_WEAR_KOKIRI_e = 2, dItemNo_WEAR_ZORA_e = 3, dItemNo_ARMOR_e = 4;
constexpr u8 dItemNo_BOOMERANG_e = 10, dItemNo_KANTERA_e = 11, dItemNo_SPINNER_e = 12, dItemNo_HVY_BOOTS_e = 13;
constexpr u8 dItemNo_BOW_e = 14, dItemNo_BOMB_ARROW_e = 15, dItemNo_HAWK_ARROW_e = 16, dItemNo_HAWK_EYE_e = 17;
constexpr u8 dItemNo_IRONBALL_e = 18, dItemNo_COPY_ROD_e = 19, dItemNo_COPY_ROD_2_e = 20, dItemNo_HOOKSHOT_e = 21;
constexpr u8 dItemNo_W_HOOKSHOT_e = 22, dItemNo_NORMAL_BOMB_e = 23, dItemNo_WATER_BOMB_e = 24, dItemNo_POKE_BOMB_e = 25;
constexpr u8 dItemNo_RED_BOTTLE_e = 26, dItemNo_EMPTY_BOTTLE_e = 27, dItemNo_WATER_BOTTLE_e = 28, dItemNo_OIL_BOTTLE_e = 29;
constexpr u8 dItemNo_CHUCHU_YELLOW_e = 30, dItemNo_FAIRY_DROP_e = 31, dItemNo_CHUCHU_RARE_e = 32, dItemNo_HORSE_FLUTE_e = 33;
constexpr u8 dItemNo_PACHINKO_e = 34, dItemNo_FISHING_ROD_1_e = 35, dItemNo_BEE_ROD_e = 36, dItemNo_WORM_ROD_e = 37;
constexpr u8 dItemNo_JEWEL_ROD_e = 38, dItemNo_JEWEL_BEE_ROD_e = 39, dItemNo_JEWEL_WORM_ROD_e = 40;

struct PadInfo { u32 mPressedButtonFlags = 0, mButtonFlags = 0; } g_pad;
struct mDoCPd_c { static PadInfo& getCpadInfo(u32) { return g_pad; } };
struct AudioMgr { void seStart(int, void*, u32, int8_t, float, float, float, float, u8) {} } g_audio;
AudioMgr* Z2GetAudioMgr() { return &g_audio; }

u8 g_cloth = dItemNo_WEAR_KOKIRI_e;
bool g_ownedClothes[3]{true, true, true};
u8 g_slots[24];
u8 g_lineup[24];
u8 g_selIdx[2]{0, 4};
u8 g_mixIdx[2]{15, dItemNo_NONE_e}; // X initially has Bomb-Arrow mix attached!
int g_life = 20;
u8 g_minigame = 0;
std::string g_lastPrompt;

int dComIfGs_getLife() { return g_life; }
u8 dComIfGs_getSelectEquipClothes() { return g_cloth; }
void dMeter2Info_setCloth(u8 c, bool) { g_cloth = c; }
int dComIfGs_isItemFirstBit(u8) { return 0; }
int dComIfGs_isCollectClothes(u8 bit) { return bit < 3 && g_ownedClothes[bit] ? 1 : 0; }
u8 dMeter2Info_getMiniGameItemSetFlag() { return g_minigame; }
u8 dComIfGs_getItem(int s, bool) { return s >= 0 && s < 24 ? g_slots[s] : dItemNo_NONE_e; }
void dComIfGs_setLineUpItem() {
    int out = 0;
    for (int i = 0; i < 24; ++i) if (g_slots[i] != dItemNo_NONE_e) g_lineup[out++] = static_cast<u8>(i);
    while (out < 24) g_lineup[out++] = dItemNo_NONE_e;
}
u8 dComIfGs_getLineUpItem(int i) { return g_lineup[i]; }
u8 dComIfGs_getSelectItemIndex(int b) { return g_selIdx[b]; }
u8 dComIfGs_getMixItemIndex(int b) { return g_mixIdx[b]; }
void dComIfGs_setMixItemIndex(int b, u8 s) { g_mixIdx[b] = s; }
void dComIfGs_setSelectItemIndex(int b, u8 s) { g_selIdx[b] = s; }
u8 dComIfGp_getSelectItem(int b) { return g_slots[g_selIdx[b]]; }

bool g_woodSword = false;
struct daPy_py_c {
    static constexpr int FLG2_UNK_80000 = 0x80000;
    static bool checkWoodSwordEquip() { return g_woodSword; }
};
struct Keep { void* ac = nullptr; void* getActor() { return ac; } };
struct daAlink_c : daPy_py_c {
    enum {
        PROC_WAIT, PROC_PICK_PUT, PROC_METAMORPHOSE, PROC_METAMORPHOSE_ONLY, PROC_BOOTS_EQUIP,
        PROC_DIVE_JUMP, PROC_SWIM_DIVE, PROC_SWIM_HOOKSHOT_MOVE, PROC_MAGNE_BOOTS_FLY,
        PROC_HOOKSHOT_FLY, PROC_HOOKSHOT_WALL_SHOOT, PROC_BOTTLE_DRINK, PROC_BOTTLE_SWING,
        PROC_BOTTLE_OPEN, PROC_BOTTLE_GET, PROC_KANDELAAR_POUR, PROC_KANDELAAR_SWING,
        PROC_DUNGEON_WARP_READY, PROC_DUNGEON_WARP, FLG0_WATER_IN_MOVE = 0x200
    };
    int mProcID = PROC_WAIT, mEquipItem = 0x103, mDamageTimer = 0;
    u8 clothTimer = 0, mSelectItemId = 0xFF;
    bool wolf = false, eventRun = false, swim = false, water = false, sumo = false, heavyBoots = false, mode4 = true;
    Keep boomKeep;
    static bool checkFishingRodItem(int i) { return i == dItemNo_FISHING_ROD_1_e; }
    bool checkWolf() const { return wolf; }
    bool checkEventRun() const { return eventRun; }
    bool checkNoResetFlg2(int f) const { return f == FLG2_UNK_80000 && sumo; }
    bool checkNoResetFlg0(int f) const { return f == FLG0_WATER_IN_MOVE && water; }
    bool checkModeFlg(int m) const { return ((m & 0x40000) && swim) || ((m & 4) && mode4); }
    int checkItemSetButton(int itemNo) const {
        if (g_slots[g_selIdx[SELECT_ITEM_X]] == itemNo) return SELECT_ITEM_X;
        if (g_slots[g_selIdx[SELECT_ITEM_Y]] == itemNo) return SELECT_ITEM_Y;
        return 2;
    }
    u8 getClothesChangeWaitTimer() const { return clothTimer; }
    u8 getSwordChangeWaitTimer() const { return 0; }
    u8 getShieldChangeWaitTimer() const { return 0; }
    void setClothesChange(int arg) { assert(arg == 0); clothTimer = 4; }
    bool checkMagneBootsOn() const { return false; }
    bool checkGrabAnime() const { return false; }
    bool checkCargoCarry() const { return false; }
    bool checkDamageAction() const { return false; }
    bool checkEquipAnime() const { return false; }
    bool checkHookshotAnime() const { return false; }
    bool checkIronBallWaitAnime() const { return false; }
    bool checkCopyRodControllAnime() const { return false; }
    bool checkEquipHeavyBoots() const { return heavyBoots; }
    Keep* getThrowBoomerangAcKeep() { return &boomKeep; }
    void* getCopyRodControllActor() { return nullptr; }
    bool checkSpinnerRide() const { return false; }
    bool checkBowAnime() const { return false; }
} g_link;
daAlink_c* daAlink_getAlinkActorClass() { return &g_link; }
namespace mods { template <class T> T arg(void* a, int) { return *static_cast<T*>(a); } }

bool g_holdL = true;
namespace remaster {
bool is_active() { return true; }
namespace player {
bool gameplay_running() { return true; }
bool input_allowed() { return true; }
bool hold_l() { return g_holdL; }
}
namespace hud { void draw_prompt(std::string_view t) { g_lastPrompt = std::string(t); } }
namespace combat::armor_roles { const char* equipped_summary() { return "Zora Armor"; } }
namespace tuning { struct Values { bool quickSwapLoadout = true; } v; const Values& get() { return v; } }
namespace items::quick_swap {
struct LoadoutPair { u8 xSlot = dItemNo_NONE_e, ySlot = dItemNo_NONE_e, xMix = dItemNo_NONE_e, yMix = dItemNo_NONE_e; };
LoadoutPair g_altPair{};
int g_activeSet = 1;
std::string g_toastText;
int g_toastTicks = 0;
constexpr int kToastDurationTicks = 50;
"""
    + "".join(
        extract(qswap_src, n)
        for n in [
            "show_toast", "item_label_for", "owns_tunic", "can_swap_tunic",
            "button_locks_iron_boots", "can_swap_items", "sync_held_select_item_id",
            "valid_wheel_slot", "collect_owned_slots", "cycle_tunic", "cycle_button_item",
            "swap_loadout_pair", "before_link_execute", "reset",
        ]
    )
    + r"""
}}

int main() {
    using namespace remaster::items::quick_swap;
    std::fill(std::begin(g_slots), std::end(g_slots), dItemNo_NONE_e);
    g_slots[0] = dItemNo_BOW_e;
    g_slots[4] = dItemNo_NORMAL_BOMB_e;
    g_slots[6] = dItemNo_IRONBALL_e;
    g_slots[10] = dItemNo_W_HOOKSHOT_e;

    daAlink_c* linkArg = &g_link;

    // 1. L + D-Pad Up cycles Kokiri -> Zora Armor AND strips PAD_BUTTON_UP so Item Wheel never opens!
    g_pad.mPressedButtonFlags = PAD_BUTTON_UP;
    g_pad.mButtonFlags = PAD_BUTTON_UP;
    before_link_execute(nullptr, &linkArg, nullptr, nullptr);
    assert(g_cloth == dItemNo_WEAR_ZORA_e && g_link.clothTimer == 4);
    assert((g_pad.mPressedButtonFlags & PAD_BUTTON_UP) == 0 && (g_pad.mButtonFlags & PAD_BUTTON_UP) == 0);

    // Blocked while clothes load timer is active (clothTimer != 0) or while swimming underwater!
    g_pad.mPressedButtonFlags = PAD_BUTTON_UP;
    before_link_execute(nullptr, &linkArg, nullptr, nullptr);
    assert(g_cloth == dItemNo_WEAR_ZORA_e); // still Zora during 4-frame DVD load!
    g_link.clothTimer = 0;
    g_link.swim = true;
    g_pad.mPressedButtonFlags = PAD_BUTTON_UP;
    before_link_execute(nullptr, &linkArg, nullptr, nullptr);
    assert(g_cloth == dItemNo_WEAR_ZORA_e); // blocked underwater!
    g_link.swim = false;

    // 2. L + D-Pad Left cycles X-button item (0 -> 6, skipping slot 4 already on Y!) AND clears stale MixItemIndex!
    assert(g_mixIdx[SELECT_ITEM_X] == 15);
    g_pad.mPressedButtonFlags = PAD_BUTTON_LEFT;
    before_link_execute(nullptr, &linkArg, nullptr, nullptr);
    assert(g_selIdx[SELECT_ITEM_X] == 6 && g_mixIdx[SELECT_ITEM_X] == dItemNo_NONE_e);

    // 3. L + D-Pad Down hot-swaps Set 1 (6 + 4) <-> auto-seeded Set 2 (0 + 10) and back!
    g_pad.mPressedButtonFlags = PAD_BUTTON_DOWN;
    before_link_execute(nullptr, &linkArg, nullptr, nullptr);
    assert(g_selIdx[SELECT_ITEM_X] == 0 && g_selIdx[SELECT_ITEM_Y] == 10);
    g_pad.mPressedButtonFlags = PAD_BUTTON_DOWN;
    before_link_execute(nullptr, &linkArg, nullptr, nullptr);
    assert(g_selIdx[SELECT_ITEM_X] == 6 && g_selIdx[SELECT_ITEM_Y] == 4);
}
"""
)

print("All five 0.19.0 core-vision overhaul systems passed")
