"""Exercise story-safe human portal warping, faster Midna talk exit, scoped indoor speed, Spinner/Dominion Rod, Fast Iron Boots, Epona mount, and Audio QoL."""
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

portal_src = (ROOT / "src/pacing/portal_warp.cpp").read_text()
unrestricted_src = (ROOT / "src/items/unrestricted.cpp").read_text()
spinner_src = (ROOT / "src/items/spinner_rod.cpp").read_text()
audio_src = (ROOT / "src/pacing/audio_qol.cpp").read_text()
quality_src = (ROOT / "src/movement/quality.cpp").read_text()
horse_src = (ROOT / "src/movement/horse.cpp").read_text()

run(
    r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
using u8 = uint8_t;
using u32 = uint32_t;
using s8 = int8_t;
using s16 = int16_t;
using f32 = float;
using BOOL = int;
constexpr BOOL FALSE = 0;
struct ModContext {};
enum HookAction { HOOK_CONTINUE, HOOK_SKIP_ORIGINAL };
constexpr int MOD_OK = 0;
constexpr int WARP_STATUS_DECIDED_e = 3;
constexpr int dItemNo_IRONBALL_e = 66;
constexpr int fpcNm_SPINNER_e = 0x0F2;
constexpr u32 Z2BGM_MIDNA_SOS = 0x100005F;
struct dSv_event_flag_c { static constexpr int M_077 = 77; };
struct cM3dGPla {};
struct cXyz { float x = 0, y = 0, z = 0; };

bool g_active = true, g_m077 = true;
int g_warpStatus = WARP_STATUS_DECIDED_e;
int g_targetWarpPt = 6;
int g_playerStatus0 = 0x10;
bool g_origRoomOnly = true;
bool g_compulsoryOk = true;
std::string g_nextStage;
s16 g_nextPoint = -99;
s8 g_nextRoom = -1;
int g_nextStartMode = -1;

bool dComIfGs_isEventBit(int bit) { return bit == dSv_event_flag_c::M_077 && g_m077; }
int dComIfGp_checkPlayerStatus0(int, int mask) { return g_playerStatus0 & mask; }
int dMeter2Info_getWarpStatus() { return g_warpStatus; }
void dMeter2Info_resetWarpStatus() { g_warpStatus = 0; }
s8 dMeter2Info_getWarpRoomNo() { return 4; }
u8 dMeter2Info_getWarpPlayerNo() { return 11; }
cXyz dMeter2Info_getWarpPos() { return {}; }
const char* dMeter2Info_getWarpStageName() { return "F_SP121"; }
int dComIfGp_TargetWarpPt_get() { return g_targetWarpPt; }
void dComIfGp_TargetWarpPt_set(u8 pt) { g_targetWarpPt = pt; }
bool dComIfGp_event_compulsory(void*, int, u32) { return g_compulsoryOk; }
void dComIfGs_setTurnRestart(const cXyz&, s16, s8, u32) {}
void dComIfGs_setRestartRoomParam(u32) {}
void dComIfGp_setNextStage(const char* st, s16 pt, s8 rm, s8, f32, u32 mode, int, u8, s16, int, int) {
    g_nextStage = st;
    g_nextPoint = pt;
    g_nextRoom = rm;
    g_nextStartMode = static_cast<int>(mode);
}

struct fopAc_ac_c { int name = 0; };
int fopAcM_GetName(fopAc_ac_c* a) { return a->name; }

struct daSpinner_c : fopAc_ac_c {
    static constexpr u8 TAG_NONE = 0;
    struct Bck { bool stopped = true; bool isStop() const { return stopped; } } mBck;
    void* mpPathMove = nullptr;
    u8 mSpinnerTag = TAG_NONE, mTrigJump = 0;
    s16 mRideMoveTime = 30;
    f32 speedF = 26.0f;
    void* checkPathMoveNow() { return mpPathMove; }
};

struct daHorse_c : fopAc_ac_c {
    bool rodeo = false;
    u32 checkRodeoMode() const { return rodeo ? 1 : 0; }
};

struct daMidna_c {
    enum daMidna_ANM { ANM_WAITA = 0, ANM_S_APPEAR = 0x10, ANM_S_APPEARBL = 0x11, ANM_S_RETURN = 0x12 };
    struct Morph {
        float speed = 1.0f;
        float getPlaySpeed() const { return speed; }
        void setPlaySpeed(float s) { speed = s; }
    } morf;
    Morph* mpMorf = &morf;
    int mDemoMode = 0;
    int currentAnm = ANM_WAITA;
    bool metaBase = true, metaEnable = true, portalRide = false;
    struct { bool talk = true; bool checkCommandTalk() const { return talk; } } eventInfo;
    bool checkMetamorphoseEnableBase() const { return metaBase; }
    bool checkMetamorphoseEnable() const { return metaEnable; }
    bool checkPortalObjRide() const { return portalRide; }
    bool checkSetAnime(int, daMidna_ANM a) const { return currentAnm == a; }
} g_midna;

daMidna_c* g_midnaPtr = &g_midna;
struct daPy_py_c : fopAc_ac_c {
    static void* getMidnaActor() { return g_midnaPtr; }
    static u32 setParamData(int room, int mode, int ev, int t) { return (room & 0x3F) | ((mode & 0xF) << 12) | ((ev & 0xFF) << 16) | t; }
};

struct daAlink_c : daPy_py_c {
    static constexpr int MODE_PLAYER_FLY = 0x100;
    static constexpr int FLG0_WATER_IN_MOVE = 0x200;
    static constexpr int FLG0_HEAVY_STATE = 0x1000;
    static constexpr int FLG0_UNK_4000 = 0x4000;
    static constexpr int FLG3_WARP_OBJ_DEMO = 0x10;
    static constexpr int PROC_WAIT = 0, PROC_WARP = 99;
    struct { bool grounded = true; bool ChkGroundHit() const { return grounded; } } mLinkAcch;
    struct { bool special = false; void setSpecialDemoType() { special = true; } } mDemo;
    struct { s16 field_0x300e = 2; } mProcVar3;
    struct { s16 y = 0x1234; } shape_angle;
    struct Keep { fopAc_ac_c* ac = nullptr; fopAc_ac_c* getActor() { return ac; } } mItemAcKeep, mRideAcKeep;
    struct Frame { float rate = 1.0f; float getRate() const { return rate; } void setRate(float r) { rate = r; } } mUnderFrameCtrl[1];
    struct Cps { int atp = 0; void SetAtAtp(int v) { atp = v; } } mAtCps[1];
    fopAc_ac_c* rideActor = nullptr;
    bool wolf = false, fly = false, water = false, slide = false, oldForest = false;
    bool cargo = false, ride = false, magne = false, field = true, castle = false;
    bool eventRun = false, demoMode = false, mode4 = true, warpObjDemo = false, midnaRide = true;
    bool coWarpCalled = false, lv4Boss = false, topUse = false;
    bool heavyBoots = false, dkCaught = false, ironBallWait = false, ironBallAnm = false;
    bool magicHeavy = false, heavyState = false, horseRide = false;
    int mProcID = PROC_WAIT;
    int mEquipItem = 0x103;
    float mStickValue = 0.5f, mHeavySpeedMultiplier = 1.0f, mSinkShapeOffset = 0.0f;
    const char* stage = "F_SP121";
    bool checkWolf() const { return wolf; }
    bool checkMidnaRide() const { return midnaRide; }
    bool checkModeFlg(int m) const { return (m == MODE_PLAYER_FLY && fly) || (m == 4 && mode4); }
    bool checkNoResetFlg0(int f) const {
        return (f == FLG0_WATER_IN_MOVE && water) || (f == FLG0_HEAVY_STATE && heavyState);
    }
    bool checkNoResetFlg3(int f) const { return f == FLG3_WARP_OBJ_DEMO && warpObjDemo; }
    void onNoResetFlg0(int) {}
    void procCoWarpInit(int, int) { coWarpCalled = true; mProcID = PROC_WARP; }
    bool getSlidePolygon(cM3dGPla*) const { return slide; }
    bool checkForestOldCentury() const { return oldForest; }
    bool checkCargoCarry() const { return cargo; }
    bool checkRideOn() const { return ride; }
    bool checkMagneBootsOn() const { return magne; }
    bool checkField() const { return field; }
    bool checkCastleTown() const { return castle; }
    bool checkStageName(const char* s) const { return std::strcmp(stage, s) == 0; }
    bool checkEventRun() const { return eventRun; }
    bool checkPlayerDemoMode() const { return demoMode; }
    bool checkLv4BossRoom() const { return lv4Boss; }
    bool checkCopyRodTopUse() const { return topUse; }
    bool checkEquipHeavyBoots() const { return heavyBoots; }
    bool checkDkCaught2Anime() const { return dkCaught; }
    bool checkIronBallWaitAnime() const { return ironBallWait; }
    bool checkIronBallAnime() const { return ironBallAnm; }
    bool checkMagicArmorHeavy() const { return magicHeavy; }
    bool checkHorseRide() const { return horseRide; }
    fopAc_ac_c* getRideActor() { return rideActor; }
} g_link;

daAlink_c* daAlink_getAlinkActorClass() { return &g_link; }
namespace mods {
template <class T> T arg(void* a, int idx) {
    return *static_cast<T*>(static_cast<void**>(a)[idx]);
}
}
struct CheckRoomOnly { static bool g_orig() { return g_origRoomOnly; } };
struct ConfigSvc { int get_bool(ModContext*, int, bool* out) { *out = false; return MOD_OK; } } g_cfgSvc;
ConfigSvc* svc_config = &g_cfgSvc;
ModContext* mod_ctx = nullptr;

struct Z2SeqMgr {
    bool midnaSos = false;
    int lastSubStatus = -1;
    bool checkBgmIDPlaying(u32 id) { return id == Z2BGM_MIDNA_SOS && midnaSos; }
    void changeSubBgmStatus(int s) { lastSubStatus = s; }
} g_seq;
Z2SeqMgr* Z2GetSeqMgr() { return &g_seq; }
struct Z2SoundObjMgr { u8 twilightBattle_ = 1; };

float g_stamina = 100.0f, g_drained = 0.0f;

namespace remaster {
bool is_active() { return g_active; }
namespace tuning {
struct Values {
    bool humanPortalWarp = true, fastMidnaExit = true, indoorFullSpeed = true, unrestrictedItems = true;
    bool overworldSpinner = true, dominionRodStagger = true, fastIronBoots = true, fastHorseMount = true;
    bool noLowHealthBeep = true, protectMidnasLament = true;
} v;
const Values& get() { return v; }
}
namespace combat::stamina {
struct State { float current; float maximum; bool exhausted; };
State state() { return {g_stamina, 100.0f, g_stamina <= 0.0f}; }
void drain(float a, const char*) { g_drained += a; g_stamina = std::max(0.0f, g_stamina - a); }
}
namespace pacing::portal_warp {
"""
    + "".join(
        function(portal_src, name)
        for name in [
            "can_human_portal_warp",
            "before_check_warp_start",
            "before_skip_portal_obj_warp",
            "after_midna_execute",
        ]
    )
    + r"""
}
namespace items::unrestricted {
int g_cvar_interior_normal_movement = 0;
thread_local unsigned g_indoor_speed_depth = 0;
"""
    + "".join(
        function(unrestricted_src, name)
        for name in [
            "unrestricted_items_enabled",
            "interior_normal_movement_enabled",
            "indoor_speed_bypass_active",
            "replace_check_room_only",
            "on_set_normal_speed_pre",
            "on_set_normal_speed_post",
        ]
    )
    + r"""
}
namespace items::spinner_rod {
constexpr s16 kOffRailMoveTicks = 240, kBoostRefreshTicks = 150;
constexpr f32 kOffRailCruiseSpeed = 38.0f, kBoostStaminaCost = 10.0f;
std::vector<bool> g_offRailSpouts;
"""
    + "".join(
        extract(spinner_src, name)
        for name in [
            "spinner_overworld_active",
            "active_spinner_for",
            "after_spinner_move_time",
            "after_spinner_speed",
            "after_spinner_rot_angle",
            "before_spinner_set_anm",
            "after_spinner_set_anm",
            "after_copy_rod_swing_init",
            "after_init_lock_at",
        ]
    )
    + r"""
}
namespace pacing::audio_qol {
"""
    + "".join(
        function(audio_src, name)
        for name in ["before_heart_gauge_sound", "before_search_enemy"]
    )
    + r"""
}
namespace movement::quality {
"""
    + "".join(
        function(quality_src, name)
        for name in ["has_non_boot_heavy_penalty", "boots_equip_after", "boots_move_anime_after", "stick_data_after"]
    )
    + r"""
}
namespace movement::horse {
"""
    + "".join(
        function(horse_src, name)
        for name in ["horse_ride_init_post", "horse_getoff_init_post"]
    )
    + r"""
}}

int main() {
    using namespace remaster;
    daAlink_c* linkPtr = &g_link;
    void* linkArgs[] = {&linkPtr};

    // 1. Human portal warping enters Human Twilight dissolve (procCoWarpInit(0, 1)) post-M_077,
    //    and arrives via PLYR spawn ID with startMode = 8 (never startPoint = -4 Wolf force!).
    assert(pacing::portal_warp::before_check_warp_start(nullptr, linkArgs, nullptr, nullptr) == HOOK_SKIP_ORIGINAL);
    assert(g_link.coWarpCalled && g_targetWarpPt == 0xFF);
    assert(pacing::portal_warp::before_skip_portal_obj_warp(nullptr, linkArgs, nullptr, nullptr) == HOOK_SKIP_ORIGINAL);
    assert(g_nextStage == "F_SP121" && g_nextPoint == 11 && g_nextRoom == 4 && g_nextStartMode == 8);

    // Blocked before Master Sword (M_077 = false) and when transporting a portal object.
    g_link = daAlink_c{};
    g_midna = daMidna_c{}; g_midna.mpMorf = &g_midna.morf;
    g_warpStatus = WARP_STATUS_DECIDED_e;
    g_m077 = false;
    assert(pacing::portal_warp::before_check_warp_start(nullptr, linkArgs, nullptr, nullptr) == HOOK_CONTINUE);
    g_m077 = true;
    g_midna.portalRide = true;
    assert(pacing::portal_warp::before_check_warp_start(nullptr, linkArgs, nullptr, nullptr) == HOOK_CONTINUE);
    // Sky Cannon / Bridge object warp skip (!midnaRide or TargetWarpPt != 0xFF) stays native!
    g_midna.portalRide = false;
    g_link.midnaRide = false;
    g_targetWarpPt = 8;
    assert(pacing::portal_warp::before_check_warp_start(nullptr, linkArgs, nullptr, nullptr) == HOOK_CONTINUE);
    assert(pacing::portal_warp::before_skip_portal_obj_warp(nullptr, linkArgs, nullptr, nullptr) == HOOK_CONTINUE);
    g_link.midnaRide = true;

    // 2. Faster Midna interactive talk appear (2.5x) and exit (3.5x), untouched in scripted demos.
    daMidna_c* midnaPtr = &g_midna;
    void* midnaArgs[] = {&midnaPtr};
    g_midna.portalRide = false;
    g_midna.morf.speed = 1.0f;
    g_midna.currentAnm = daMidna_c::ANM_S_APPEAR;
    pacing::portal_warp::after_midna_execute(nullptr, midnaArgs, nullptr, nullptr);
    assert(g_midna.morf.speed == 2.5f);

    g_midna.morf.speed = 1.0f;
    g_midna.currentAnm = daMidna_c::ANM_S_RETURN;
    pacing::portal_warp::after_midna_execute(nullptr, midnaArgs, nullptr, nullptr);
    assert(g_midna.morf.speed == 3.5f);

    // 3. Scoped indoor full-speed movement ONLY bypasses checkRoomOnly inside setNormalSpeedF!
    bool roomOnly = false;
    items::unrestricted::replace_check_room_only(nullptr, nullptr, &roomOnly, nullptr);
    assert(roomOnly); // Outside setNormalSpeedF, checkRoomOnly stays true (preserving indoor A: Put Away & stairs)!
    items::unrestricted::on_set_normal_speed_pre(nullptr, nullptr, nullptr, nullptr);
    items::unrestricted::replace_check_room_only(nullptr, nullptr, &roomOnly, nullptr);
    items::unrestricted::on_set_normal_speed_post(nullptr, nullptr, nullptr, nullptr);
    assert(!roomOnly);

    // 4. Overworld Spinner cruise (240 ticks, 38 speed off-rail, vanilla 26 speed on rails, stamina boost) & Dominion Rod Atp!
    daSpinner_c spinner; spinner.name = fpcNm_SPINNER_e;
    g_link.mRideAcKeep.ac = &spinner;
    s16 moveTicks = 30;
    f32 speed = 26.0f;
    items::spinner_rod::after_spinner_move_time(nullptr, linkArgs, &moveTicks, nullptr);
    items::spinner_rod::after_spinner_speed(nullptr, linkArgs, &speed, nullptr);
    assert(moveTicks == 240 && speed == 38.0f);

    // On a dungeon rail (mpPathMove != nullptr), rail speed remains exact vanilla 26.0f!
    spinner.mpPathMove = reinterpret_cast<void*>(1);
    speed = 26.0f;
    items::spinner_rod::after_spinner_speed(nullptr, linkArgs, &speed, nullptr);
    assert(speed == 26.0f);

    spinner.mpPathMove = nullptr;
    spinner.mTrigJump = 1;
    spinner.mRideMoveTime = 20;
    spinner.speedF = 20.0f;
    daSpinner_c* spinnerPtr = &spinner;
    void* spinnerArgs[] = {&spinnerPtr};
    items::spinner_rod::before_spinner_set_anm(nullptr, spinnerArgs, nullptr, nullptr);
    items::spinner_rod::after_spinner_set_anm(nullptr, spinnerArgs, nullptr, nullptr);
    assert(g_drained == 10.0f && spinner.mRideMoveTime == 150 && spinner.speedF == 38.0f);

    int rodInitOk = 1;
    g_link.topUse = true;
    items::spinner_rod::after_copy_rod_swing_init(nullptr, linkArgs, &rodInitOk, nullptr);
    assert(g_link.mAtCps[0].atp == 2);
    // Aiming raycast initLockAt resets Atp back to 0 so 1500-unit raycasts never deal melee hits!
    items::spinner_rod::after_init_lock_at(nullptr, linkArgs, nullptr, nullptr);
    assert(g_link.mAtCps[0].atp == 0);

    // 5. Fast Iron Boots (1.75x equip, normal walk/run blend, 1.0f stick multiplier) & Faster Epona Mount!
    g_link.heavyBoots = true;
    int bootsOk = 1;
    g_link.mUnderFrameCtrl[0].rate = 1.0f;
    movement::quality::boots_equip_after(nullptr, linkArgs, &bootsOk, nullptr);
    assert(g_link.mUnderFrameCtrl[0].rate == 1.75f);

    int mode1 = 1;
    void* bootsMoveArgs[] = {&linkPtr, &mode1};
    BOOL heavyWalk = 1;
    movement::quality::boots_move_anime_after(nullptr, bootsMoveArgs, &heavyWalk, nullptr);
    assert(heavyWalk == FALSE);

    g_link.mStickValue = 0.4f;
    g_link.mHeavySpeedMultiplier = 0.4f;
    movement::quality::stick_data_after(nullptr, linkArgs, nullptr, nullptr);
    assert(g_link.mHeavySpeedMultiplier == 1.0f && g_link.mStickValue > 0.99f);

    // Depleted Magic Armor / deep sink still preserves heavy movement penalty even with Iron Boots on!
    g_link.magicHeavy = true;
    g_link.mStickValue = 0.4f;
    g_link.mHeavySpeedMultiplier = 0.4f;
    heavyWalk = 1;
    movement::quality::boots_move_anime_after(nullptr, bootsMoveArgs, &heavyWalk, nullptr);
    movement::quality::stick_data_after(nullptr, linkArgs, nullptr, nullptr);
    assert(heavyWalk == 1 && g_link.mHeavySpeedMultiplier == 0.4f);
    g_link.magicHeavy = false;

    daHorse_c horse;
    g_link.horseRide = true;
    g_link.rideActor = &horse;
    g_link.mUnderFrameCtrl[0].rate = 1.0f;
    int mountOk = 1;
    movement::horse::horse_ride_init_post(nullptr, linkArgs, &mountOk, nullptr);
    assert(g_link.mUnderFrameCtrl[0].rate == 1.5f);

    // 6. Audio QoL: silences low-HP beep and protects Midna's Lament from battle BGM interruption!
    assert(pacing::audio_qol::before_heart_gauge_sound(nullptr, nullptr, nullptr, nullptr) == HOOK_SKIP_ORIGINAL);
    Z2SoundObjMgr soundMgr;
    Z2SoundObjMgr* soundMgrPtr = &soundMgr;
    void* soundArgs[] = {&soundMgrPtr};
    g_seq.midnaSos = false;
    assert(pacing::audio_qol::before_search_enemy(nullptr, soundArgs, nullptr, nullptr) == HOOK_CONTINUE);
    g_seq.midnaSos = true;
    assert(pacing::audio_qol::before_search_enemy(nullptr, soundArgs, nullptr, nullptr) == HOOK_SKIP_ORIGINAL);
    assert(soundMgr.twilightBattle_ == 0 && g_seq.lastSubStatus == 0);
}
"""
)

print("Portal warp, Midna exit, indoor speed, Spinner/Rod, Fast Iron Boots, Epona mount, and Audio QoL passed")
