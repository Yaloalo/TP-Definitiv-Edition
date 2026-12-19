"""Exercise production shield callbacks, untargeted R guard, combos and stamina gating without game assets."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "src/combat/manual_shield.cpp").read_text()
source = re.sub(r'^#include.*\n', '', source, flags=re.M)
shared_aliases = set(re.findall(r'remaster::hooks::(\w+)', source))
shared_fixture = 'namespace remaster::hooks { ' + ''.join(f'struct {name}{{}};' for name in shared_aliases) + ' }\n'
stamina = (root / "src/combat/stamina.cpp").read_text()
begin = stamina.index('HookAction on_guard_attack_pre(')
end = stamina.index('bool exhausted_human(', begin)
gate = stamina[begin:end]
fixture = r'''
#include <cassert>
#include <cstdint>
#include <iostream>
using u8=uint8_t; using u16=uint16_t; using BOOL=int;
constexpr int FALSE=0, BUTTON_STATUS_SHIELD_ATTACK=1, PAD_1=0, dItemNo_IRONBALL_e=2, fopAc_NPC_e=4;
constexpr u16 PAD_BUTTON_X=0x0400, PAD_BUTTON_Y=0x0800;
struct ModContext{};
enum HookAction{HOOK_CONTINUE,HOOK_SKIP_ORIGINAL};
enum ModResult{MOD_OK};
#define DEFINE_HOOK(target,name) struct name{}
#define DEFINE_HOOK_SYMBOL(sym,sig,name) struct name{}
bool active=true, running=true, shieldOwned=true, learned=true, m077=false, rHeld=false, staminaReady=true;
struct fopAc_ac_c { int group = 2; };
int fopAcM_GetGroup(fopAc_ac_c* a) { return a->group; }
struct daAlink_c;
namespace remaster {
namespace combat::techniques { bool try_action(daAlink_c*, int&) { return false; } }
bool is_active(){return active;}
namespace player {bool gameplay_running(){return running;} bool hold_r(){return rHeld;}}
namespace tuning {struct Values{bool manualShield=true, combatTechniques=true, hiddenStance=true, quickTransform=true;} values; const Values& get(){return values;}}
}
struct daPy_py_c {
 static constexpr int FLG3_TRANING_SHIELD_ATTACK=3,FLG2_UNK_8000000=4;
 static bool checkShieldGet(){return shieldOwned;}
};
struct dSv_event_flag_c {static constexpr int F_0338=1, M_077=2;};
bool dComIfGs_isEventBit(int bit){return bit==dSv_event_flag_c::M_077 ? m077 : learned;}
struct PadState { u16 mPressedButtonFlags=0, mButtonFlags=0; } padState;
struct mDoCPd_c {static PadState& getCpadInfo(int){return padState;}};
struct daAlink_c {
 static constexpr int PROC_GUARD_SLIP=1,BTN_B=2;
 int mProcID=0,mEquipItem=0,bStatus=0,guardFlag=0,charges=0;
 bool wolf=false,bTrigger=false,recovering=false,context=true,locked=false,eventRun=false,demoMode=false;
 fopAc_ac_c* mTargetedActor=nullptr;
 struct Ground {bool ChkGroundHit(){return true;}} mLinkAcch;
 bool checkWolf(){return wolf;}
 bool checkEventRun(){return eventRun;}
 bool checkPlayerDemoMode(){return demoMode;}
 bool checkNoResetFlg3(int){return false;}
 bool checkNoResetFlg2(int){return guardFlag!=0;}
 bool checkAttentionLock(){return locked;}
 bool checkIronBallWaitAnime(){return false;}
 bool checkCopyRodControllAnime(){return false;}
 bool checkSpecialNpc(fopAc_ac_c*){return false;}
 bool checkUpperReadyThrowAnime(){return false;}
 bool checkModeFlg(int){return false;}
 static bool checkNotBattleStage(){return false;}
 bool checkMagneBootsOn(){return false;}
 bool checkSmallUpperGuardAnime(){return recovering;}
 bool checkGuardAccept(){return context;}
 bool checkGrabAnime(){return false;}
 bool checkDkCaught2Anime(){return false;}
 bool checkKandelaarSwingAnime(){return false;}
 bool checkCutDashAnime(){return false;}
 bool checkCutDashChargeAnime(){return false;}
 bool checkEquipAnime(){return false;}
 bool checkUpperGuardAnime(){return false;}
 bool checkRideOn(){return false;}
 void onNoResetFlg2(int){guardFlag=1;}
 void offNoResetFlg2(int){guardFlag=0;}
 void setBStatus(int s){bStatus=s;}
 bool itemTriggerCheck(int){return bTrigger;}
 int procGuardAttackInit();
} g_link;
daAlink_c* daAlink_getAlinkActorClass(){return &g_link;}
namespace mods {
 template<class T>T arg(void* args,int){return *static_cast<T*>(args);}
 namespace hook {
 template<class T,class F>ModResult add_pre(F){return MOD_OK;}
 template<class T,class F>ModResult add_post(F){return MOD_OK;}
 }
}
'''
checks = r'''
namespace remaster::combat::stamina {
bool can_act(){return staminaReady;}
GATE
}
int daAlink_c::procGuardAttackInit(){
 void* args=this; int result=0;
 if(remaster::combat::stamina::on_guard_attack_pre(nullptr,&args,&result,nullptr)==HOOK_SKIP_ORIGINAL) return result;
 ++charges; return 1;
}
int main(){
 using namespace remaster::combat::manual_shield;
 daAlink_c& link=g_link; daAlink_c* args=&link; BOOL result=1;
 // Untargeted R alone shields (locked == false); no L-targeting is needed.
 rHeld=true; link.locked=false;
 after_shield_guard(nullptr,&args,nullptr,nullptr); assert(link.guardFlag==1);
 assert(before_sword_trigger(nullptr,&args,&result,nullptr)==HOOK_SKIP_ORIGINAL && !result);
 // Without B pressed, X/Y items pass through (HOOK_CONTINUE) while keeping Shield Attack prompt.
 link.bTrigger=false;
 assert(before_item_action(nullptr,&args,&result,nullptr)==HOOK_CONTINUE && link.bStatus==BUTTON_STATUS_SHIELD_ATTACK);
 // R+X and R+Y (before M_077) are preserved across processGameCombos while human shielding.
 padState={static_cast<u16>(PAD_BUTTON_X|PAD_BUTTON_Y), static_cast<u16>(PAD_BUTTON_X|PAD_BUTTON_Y)};
 before_game_combos(nullptr,nullptr,nullptr,nullptr);
 padState={0,0}; // simulate processGameCombos consuming X and Y
 after_game_combos(nullptr,nullptr,nullptr,nullptr);
 assert(padState.mPressedButtonFlags==(PAD_BUTTON_X|PAD_BUTTON_Y));
 // Once Quick Transform is unlocked (M_077), R+Y is allowed to consume Y while R+X still preserves X.
 m077=true;
 padState={static_cast<u16>(PAD_BUTTON_X|PAD_BUTTON_Y), static_cast<u16>(PAD_BUTTON_X|PAD_BUTTON_Y)};
 before_game_combos(nullptr,nullptr,nullptr,nullptr);
 padState={0,0};
 after_game_combos(nullptr,nullptr,nullptr,nullptr);
 assert(padState.mPressedButtonFlags==PAD_BUTTON_X);
 // R + B triggers Shield Attack.
 link.bTrigger=true; result=0;
 assert(before_item_action(nullptr,&args,&result,nullptr)==HOOK_SKIP_ORIGINAL && result && link.charges==1);
 assert(!allow_guard_attack(&link)); // automatic bashes stay disabled
 staminaReady=false; result=1;
 before_item_action(nullptr,&args,&result,nullptr); assert(!result && link.charges==1);
 // Cutscene/tutorial demo Shield Attack never softlocks even if stamina is exhausted.
 link.demoMode=true; assert(link.procGuardAttackInit()==1 && link.charges==2); link.demoMode=false;
 staminaReady=true; rHeld=false;
 after_shield_guard(nullptr,&args,nullptr,nullptr); assert(!link.guardFlag);
 assert(before_sword_trigger(nullptr,&args,&result,nullptr)==HOOK_CONTINUE);
 // Early-game parry: allowed when hiddenStance+combatTechniques are active, gated on F_0338 otherwise.
 learned=false; rHeld=true;
 assert(before_item_action(nullptr,&args,&result,nullptr)==HOOK_SKIP_ORIGINAL && link.charges==3);
 remaster::tuning::values.hiddenStance=false;
 assert(before_item_action(nullptr,&args,&result,nullptr)==HOOK_CONTINUE);
 remaster::tuning::values.hiddenStance=true;
 // Targeting a friendly NPC suppresses shielding/bashing just like vanilla.
 fopAc_ac_c npc{fopAc_NPC_e}; link.locked=true; link.mTargetedActor=&npc;
 after_shield_guard(nullptr,&args,nullptr,nullptr); assert(!link.guardFlag);
 link.locked=false; link.mTargetedActor=nullptr;
 learned=true; shieldOwned=false;
 after_shield_guard(nullptr,&args,nullptr,nullptr); assert(!link.guardFlag);
 // Holding R without a shield does not eat B sword swings!
 assert(before_sword_trigger(nullptr,&args,&result,nullptr)==HOOK_CONTINUE);
 shieldOwned=true; link.wolf=true;
 assert(before_item_action(nullptr,&args,&result,nullptr)==HOOK_CONTINUE && allow_guard_attack(&link));
 link.wolf=false; active=false; link.guardFlag=7;
 after_shield_guard(nullptr,&args,nullptr,nullptr); assert(link.guardFlag==7);
 assert(before_sword_trigger(nullptr,&args,&result,nullptr)==HOOK_CONTINUE && allow_guard_attack(&link));
 active=true; running=false;
 assert(before_item_action(nullptr,&args,&result,nullptr)==HOOK_CONTINUE);
 std::cout<<"Manual shield: untargeted R guard, X/Y item preservation, early parry, stamina, demo safety and mode checks passed\n";
}
'''.replace('GATE', gate)
with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / "shield.cpp"
    binary = Path(directory) / "shield"
    cpp.write_text(fixture + shared_fixture + source + checks)
    subprocess.run(['c++', '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
