#include "pacing/audio_qol.hpp"

#include "Z2AudioLib/Z2SeqMgr.h"
#include "Z2AudioLib/Z2SoundObjMgr.h"
#include "Z2AudioLib/Z2StatusMgr.h"
#include "core/tuning.hpp"
#include "services.hpp"

namespace remaster::pacing::audio_qol {
namespace {

DEFINE_HOOK(&Z2StatusMgr::processHeartGaugeSound, HeartGaugeSound);
DEFINE_HOOK(&Z2SoundObjMgr::searchEnemy, SearchEnemyBgm);

HookAction before_heart_gauge_sound(ModContext*, void*, void*, void*) {
    if (!is_active() || !tuning::get().noLowHealthBeep) {
        return HOOK_CONTINUE;
    }
    return HOOK_SKIP_ORIGINAL;
}

HookAction before_search_enemy(ModContext*, void* args, void*, void*) {
    if (!is_active() || !tuning::get().protectMidnasLament) {
        return HOOK_CONTINUE;
    }
    auto* mgr = mods::arg<Z2SoundObjMgr*>(args, 0);
    Z2SeqMgr* seq = Z2GetSeqMgr();
    if (!mgr || !seq || !seq->checkBgmIDPlaying(Z2BGM_MIDNA_SOS)) {
        return HOOK_CONTINUE;
    }
    mgr->twilightBattle_ = 0;
    seq->changeSubBgmStatus(0);
    return HOOK_SKIP_ORIGINAL;
}

}  // namespace

ModResult install() {
    ModResult r = mods::hook::add_pre<HeartGaugeSound>(before_heart_gauge_sound);
    if (r == MOD_OK) r = mods::hook::add_pre<SearchEnemyBgm>(before_search_enemy);
    return r;
}

}  // namespace remaster::pacing::audio_qol
