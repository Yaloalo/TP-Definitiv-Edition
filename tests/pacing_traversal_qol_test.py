"""Exercise story-safe human portal warping, faster Midna interactive talk appear/exit, and full-speed indoor movement."""
from fixture import ROOT, function, run

portal_src = (ROOT / "src/pacing/portal_warp.cpp").read_text()
unrestricted_src = (ROOT / "src/items/unrestricted.cpp").read_text()

run(
    r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
using u8 = uint8_t;
struct ModContext {};
enum HookAction { HOOK_CONTINUE, HOOK_SKIP_ORIGINAL };
constexpr int MOD_OK = 0;
constexpr int WARP_STATUS_DECIDED_e = 3;
constexpr int dItemNo_IRONBALL_e = 66;
struct dSv_event_flag_c { static constexpr int M_077 = 77; };
struct cM3dGPla {};

bool g_active = true, g_m077 = true;
int g_warpStatus = WARP_STATUS_DECIDED_e;
int g_targetWarpPt = 6;
int g_playerStatus0 = 0x10;
bool g_origRoomOnly = true;

bool dComIfGs_isEventBit(int bit) { return bit == dSv_event_flag_c::M_077 && g_m077; }
int dComIfGp_checkPlayerStatus0(int, int mask) { return g_playerStatus0 & mask; }
int dMeter2Info_getWarpStatus() { return g_warpStatus; }
void dComIfGp_TargetWarpPt_set(u8 pt) { g_targetWarpPt = pt; }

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
    bool metaBase = true, metaEnable = true, portalRide = false, commandTalk = true;
    struct { bool talk = true; bool checkCommandTalk() const { return talk; } } eventInfo;
    bool checkMetamorphoseEnableBase() const { return metaBase; }
    bool checkMetamorphoseEnable() const { return metaEnable; }
    bool checkPortalObjRide() const { return portalRide; }
    bool checkSetAnime(int, daMidna_ANM a) const { return currentAnm == a; }
} g_midna;

daMidna_c* g_midnaPtr = &g_midna;
struct daPy_py_c { static void* getMidnaActor() { return g_midnaPtr; } };

struct daAlink_c : daPy_py_c {
    static constexpr int MODE_PLAYER_FLY = 0x100;
    static constexpr int FLG0_WATER_IN_MOVE = 0x200;
    struct { bool grounded = true; bool ChkGroundHit() const { return grounded; } } mLinkAcch;
    bool wolf = false, fly = false, water = false, slide = false, oldForest = false;
    bool cargo = false, ride = false, magne = false, field = true, castle = false;
    bool eventRun = false, demoMode = false, mode4 = true;
    int mEquipItem = 0x103;
    const char* stage = "F_SP121";
    bool checkWolf() const { return wolf; }
    bool checkModeFlg(int m) const { return (m == MODE_PLAYER_FLY && fly) || (m == 4 && mode4); }
    bool checkNoResetFlg0(int f) const { return f == FLG0_WATER_IN_MOVE && water; }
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
} g_link;

daAlink_c* daAlink_getAlinkActorClass() { return &g_link; }
namespace mods { template <class T> T arg(void* a, int) { return *static_cast<T*>(a); } }
struct CheckRoomOnly { static bool g_orig() { return g_origRoomOnly; } };
struct ConfigSvc { int get_bool(ModContext*, int, bool* out) { *out = false; return MOD_OK; } } g_cfgSvc;
ConfigSvc* svc_config = &g_cfgSvc;
ModContext* mod_ctx = nullptr;

namespace remaster {
bool is_active() { return g_active; }
namespace tuning {
struct Values {
    bool humanPortalWarp = true, fastMidnaExit = true, indoorFullSpeed = true, unrestrictedItems = true;
} v;
const Values& get() { return v; }
}
namespace pacing::portal_warp {
"""
    + "".join(
        function(portal_src, name)
        for name in [
            "can_human_portal_warp",
            "after_check_accept_warp",
            "before_check_warp_start",
            "after_midna_execute",
        ]
    )
    + r"""
}
namespace items::unrestricted {
int g_cvar_interior_normal_movement = 0;
"""
    + "".join(
        function(unrestricted_src, name)
        for name in [
            "unrestricted_items_enabled",
            "interior_normal_movement_enabled",
            "replace_check_room_only",
        ]
    )
    + r"""
}}

int main() {
    using namespace remaster;
    daAlink_c* linkArg = &g_link;

    // 1. Human portal warping allowed post-Master Sword (M_077) in valid overworld/town states.
    bool accepted = false;
    pacing::portal_warp::after_check_accept_warp(nullptr, &linkArg, &accepted, nullptr);
    assert(accepted);

    // Blocked before Master Sword (M_077 = false) and across all unsafe states.
    for (int gate = 0; gate < 9; ++gate) {
        g_link = daAlink_c{};
        g_midna = daMidna_c{};
        g_m077 = gate != 0;
        if (gate == 1) g_link.water = true;
        if (gate == 2) g_link.slide = true;
        if (gate == 3) g_link.oldForest = true;
        if (gate == 4) g_link.cargo = true;
        if (gate == 5) g_link.ride = true;
        if (gate == 6) g_link.mEquipItem = dItemNo_IRONBALL_e;
        if (gate == 7) g_link.stage = "R_SP161"; // STAR tent
        if (gate == 8) g_midna.metaEnable = false; // NPC witnesses nearby
        accepted = false;
        pacing::portal_warp::after_check_accept_warp(nullptr, &linkArg, &accepted, nullptr);
        assert(!accepted);
    }

    // 2. checkWarpStart clears stale TargetWarpPt to 0xFF unless Midna is warping a portal object.
    g_link = daAlink_c{};
    g_midna = daMidna_c{};
    g_m077 = true;
    g_targetWarpPt = 6;
    pacing::portal_warp::before_check_warp_start(nullptr, &linkArg, nullptr, nullptr);
    assert(g_targetWarpPt == 0xFF);

    g_targetWarpPt = 6;
    g_midna.portalRide = true;
    pacing::portal_warp::before_check_warp_start(nullptr, &linkArg, nullptr, nullptr);
    assert(g_targetWarpPt == 6);

    // 3. Faster Midna interactive talk appear (2.5x) and exit (3.5x), untouched in scripted demos.
    daMidna_c* midnaArg = &g_midna;
    g_midna.mpMorf = &g_midna.morf;
    g_midna.eventInfo.talk = true;
    g_midna.mDemoMode = 0;
    g_midna.morf.speed = 1.0f;
    g_midna.currentAnm = daMidna_c::ANM_S_APPEAR;
    pacing::portal_warp::after_midna_execute(nullptr, &midnaArg, nullptr, nullptr);
    assert(g_midna.morf.speed == 2.5f);

    g_midna.morf.speed = 1.0f;
    g_midna.currentAnm = daMidna_c::ANM_S_RETURN;
    pacing::portal_warp::after_midna_execute(nullptr, &midnaArg, nullptr, nullptr);
    assert(g_midna.morf.speed == 3.5f);

    g_midna.morf.speed = 1.0f;
    g_midna.mDemoMode = 2; // scripted cutscene demo untouched
    pacing::portal_warp::after_midna_execute(nullptr, &midnaArg, nullptr, nullptr);
    assert(g_midna.morf.speed == 1.0f);

    // 4. Full-speed indoor movement bypasses checkRoomOnly during free play, preserves scripted events.
    bool roomOnly = true;
    items::unrestricted::replace_check_room_only(nullptr, nullptr, &roomOnly, nullptr);
    assert(!roomOnly);

    g_link.eventRun = true;
    roomOnly = false;
    items::unrestricted::replace_check_room_only(nullptr, nullptr, &roomOnly, nullptr);
    assert(roomOnly);
}
"""
)

print("Human portal warping, faster Midna talk exit, and indoor full-speed movement passed")
