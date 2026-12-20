#include "core/player.hpp"
#include "core/hooks.hpp"

#include "ai/director.hpp"
#include "combat/attack_context.hpp"
#include "combat/dodge.hpp"
#include "combat/ward.hpp"
#include "combat/stamina.hpp"
#include "d/actor/d_a_alink.h"
#include "movement/sprint.hpp"
#include "movement/traversal.hpp"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "d/d_msg_object.h"
#include "f_op/f_op_overlap_mng.h"
#include "m_Do/m_Do_controller_pad.h"
#include "services.hpp"
#include "healing/flask.hpp"
#include "resources/ammo.hpp"
#include "economy/merchants.hpp"
#include "hud/idle_fade.hpp"
#include "hud/damage_feedback.hpp"
#include "progression/growth.hpp"
#include <cstring>

namespace remaster::player {
namespace {

using LinkExecute = hooks::LinkExecute;

void on_execute_post(ModContext*, void* args, void*, void*) {
    if (!is_active()) {
        return;
    }
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (link == nullptr) {
        return;
    }
    progression::growth::tick();
    healing::tick(link);
    combat::attack_context::tick(link);
    ai::director::tick(link);
    resources::ammo::tick(link);
    combat::ward::tick(link);
    economy::merchants::tick();
    // Drains first, so stamina::tick sees this tick's spending before it regenerates.
    movement::sprint::tick(link);
    movement::traversal::tick(link);
    combat::stamina::tick(link);
    combat::dodge::tick(link);
    hud::idle_fade::tick(link);
    hud::damage_feedback::tick(link);
}

}  // namespace

ModResult install() {
    return mods::hook::add_post<LinkExecute>(on_execute_post);
}

bool input_allowed() {
    bool visible = true;
    return gameplay_running() && svc_ui->is_any_document_visible(mod_ctx, &visible) == MOD_OK && !visible;
}

bool gameplay_running() {
    const char* stage = dComIfGp_getStartStageName();
    if (!stage || stage[0] == '\0' || std::strcmp(stage, "F_SP102") == 0) {
        return false;
    }
    auto* link = daAlink_getAlinkActorClass();
    if (!link || link->checkPlayerDemoMode()) {
        return false;
    }
    if (dComIfGp_isEnableNextStage() || fopOvlpM_IsDoingReq() != 0) {
        return false;
    }
    return dMeter2Info_getWindowStatus() == 0 && dMeter2Info_getPauseStatus() == 0 && !dComIfGp_isPauseFlag() &&
           !dComIfGp_event_runCheck() && !dMeter2Info_isShopTalkFlag() && !dMsgObject_isTalkNowCheck();
}

bool hold_l() {
    return mDoCPd_c::getHoldL(PAD_1) || mDoCPd_c::getHoldLockL(PAD_1) || mDoCPd_c::getAnalogL(PAD_1) > 0.5f;
}

bool hold_r() {
    return mDoCPd_c::getHoldR(PAD_1) || mDoCPd_c::getHoldLockR(PAD_1) || mDoCPd_c::getAnalogR(PAD_1) > 0.5f;
}

}  // namespace remaster::player
