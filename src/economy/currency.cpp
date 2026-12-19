#include "economy/currency.hpp"
#include "progression/rewards.hpp"
#include "combat/ward.hpp"
#include "core/tuning.hpp"
#include "core/hooks.hpp"
#include "services.hpp"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_draw.h"
#include "d/d_msg_class.h"
#include "d/d_msg_object.h"
#include "d/d_msg_flow.h"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_npc_henna.h"
#include "d/d_pane_class.h"
#include <algorithm>
#include <array>

namespace remaster::economy {
namespace {
DEFINE_HOOK(&dComIfGs_getRupee, RupeeRead);
DEFINE_HOOK(&dComIfGs_setRupee, RupeeWrite);
DEFINE_HOOK(&dComIfGp_setItemRupeeCount, RupeeDelta);
DEFINE_HOOK(&dMsgFlow_c::query004, PriceCheck);
DEFINE_HOOK(&dMsgFlow_c::event041, PrayerOffering);
DEFINE_HOOK(&jmessage_tReference::inputNumber, DonationInput);
DEFINE_HOOK_SYMBOL("daNpc_Henna_Execute", int(npc_henna_class*), HenaExecute);
DEFINE_HOOK(&daAlink_c::checkMagicArmorHeavy, ArmorHeavy);
DEFINE_HOOK(&daAlink_c::checkMagicArmorNoDamage, ArmorInvulnerability);
unsigned g_feeScope = 0;

struct RupeeHudSnapshot {
    dMeter2Draw_c* meter = nullptr;
    std::array<bool, 3> parentVis{};
    std::array<std::array<bool, 2>, 4> digitVis{};
};
RupeeHudSnapshot g_rupeeHud{};

bool enabled() { return is_active() && tuning::get().removeCurrency; }

HookAction read(ModContext*, void*, void* result, void*) {
    if (enabled() && g_feeScope) {
        *static_cast<u16*>(result) = 65535;
        return HOOK_SKIP_ORIGINAL;
    }
    if (combat::ward::visual_rupees(*static_cast<u16*>(result))) return HOOK_SKIP_ORIGINAL;
    if (!enabled()) return HOOK_CONTINUE;
    // Only Hena's native minigame fee checks see a virtual affordability value.
    // The actual balance, HUD, save data and every other caller see zero currency.
    *static_cast<u16*>(result) = g_feeScope ? 65535 : 0;
    return HOOK_SKIP_ORIGINAL;
}

HookAction write(ModContext*, void* args, void*, void*) {
    if (enabled()) mods::arg_ref<u16>(args, 0) = 0;
    return HOOK_CONTINUE;
}

HookAction delta(ModContext*, void*, void*, void*) { return enabled() ? HOOK_SKIP_ORIGINAL : HOOK_CONTINUE; }

HookAction price(ModContext*, void* args, void* result, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    auto* node = mods::arg<mesg_flow_node_branch*>(args, 1);
    // Zero is a wallet-space query (space available); positive params are prices (never unaffordable).
    *static_cast<u16*>(result) = node && node->param == 0 ? 1 : 0;
    return HOOK_SKIP_ORIGINAL;
}

HookAction offering(ModContext*, void*, void* result, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    // Complete Charlo's 1,000-rupee Castle Town prayer threshold in one sincere prayer.
    dMsgObject_addOffering(1000);
    if (result) *static_cast<int*>(result) = 1;
    return HOOK_SKIP_ORIGINAL;
}

HookAction donation(ModContext*, void* args, void*, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    auto* reference = mods::arg<jmessage_tReference*>(args, 0);
    if (!reference) return HOOK_CONTINUE;
    // Native donation event callbacks still run and set the bridge/Malo/prayer quest flags.
    // A single confirmation funds the quest; no wallet, collection or repeated numeric input.
    reference->getObjectPtr()->setInputValue(9999);
    return HOOK_SKIP_ORIGINAL;
}

HookAction fee_pre(ModContext*, void*, void*, void*) { if (enabled()) ++g_feeScope; return HOOK_CONTINUE; }
void fee_post(ModContext*, void*, void*, void*) { if (g_feeScope) --g_feeScope; }

HookAction armor(ModContext*, void*, void* result, void*) {
    if (!is_active() || (!tuning::get().magicWard && !tuning::get().removeCurrency)) return HOOK_CONTINUE;
    // Armor protection is handled by our rechargeable ward module. Empty wallets cannot immobilize Link.
    *static_cast<BOOL*>(result) = FALSE;
    return HOOK_SKIP_ORIGINAL;
}

HookAction meter_pre(ModContext*, void* args, void*, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    auto* meter = mods::arg<dMeter2Draw_c*>(args, 0);
    if (!meter) return HOOK_CONTINUE;
    // Render the rare balance with TP's original icon/digits. Do not expose it
    // to native wallet/price/armor logic, or force visibility during cutscenes.
    if (progression::ready()) {
        const int count = static_cast<int>(std::min<uint32_t>(9999, progression::model().rareRupees));
        meter->drawRupee(count);
    }
    return HOOK_CONTINUE;
}

HookAction rupee_visibility_pre(ModContext*, void* args, void*, void*) {
    g_rupeeHud = {};
    if (!enabled() || !progression::ready()) return HOOK_CONTINUE;
    auto* meter = mods::arg<dMeter2Draw_c*>(args, 0);
    if (!meter) return HOOK_CONTINUE;
    const uint32_t count = std::min<uint32_t>(9999, progression::model().rareRupees);
    g_rupeeHud.meter = meter;
    for (int i = 0; i < 3; ++i) {
        if (meter->mpRupeeParent[i] && meter->mpRupeeParent[i]->getPanePtr()) {
            g_rupeeHud.parentVis[i] = meter->mpRupeeParent[i]->getPanePtr()->isVisible();
            if (count == 0) meter->mpRupeeParent[i]->getPanePtr()->hide();
        }
    }
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 2; ++j) {
            if (meter->mpRupeeTexture[i][j] && meter->mpRupeeTexture[i][j]->getPanePtr()) {
                g_rupeeHud.digitVis[i][j] = meter->mpRupeeTexture[i][j]->getPanePtr()->isVisible();
                const bool leadingZero = (count == 0) || (i == 2 && count < 100) || (i == 1 && count < 10) || (i == 3 && count < 1000);
                if (leadingZero) meter->mpRupeeTexture[i][j]->getPanePtr()->hide();
            }
        }
    }
    return HOOK_CONTINUE;
}

void rupee_visibility_post(ModContext*, void*, void*, void*) {
    auto* meter = g_rupeeHud.meter;
    if (!meter) return;
    for (int i = 0; i < 3; ++i) {
        if (meter->mpRupeeParent[i] && meter->mpRupeeParent[i]->getPanePtr()) {
            if (g_rupeeHud.parentVis[i]) meter->mpRupeeParent[i]->getPanePtr()->show();
            else meter->mpRupeeParent[i]->getPanePtr()->hide();
        }
    }
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 2; ++j) {
            if (meter->mpRupeeTexture[i][j] && meter->mpRupeeTexture[i][j]->getPanePtr()) {
                if (g_rupeeHud.digitVis[i][j]) meter->mpRupeeTexture[i][j]->getPanePtr()->show();
                else meter->mpRupeeTexture[i][j]->getPanePtr()->hide();
            }
        }
    }
    g_rupeeHud = {};
}

}

ModResult install() {
    auto r = mods::hook::add_pre<RupeeRead>(read);
    if (r == MOD_OK) r = mods::hook::add_pre<RupeeWrite>(write);
    if (r == MOD_OK) r = mods::hook::add_pre<RupeeDelta>(delta);
    if (r == MOD_OK) r = mods::hook::add_pre<PriceCheck>(price);
    if (r == MOD_OK) r = mods::hook::add_pre<PrayerOffering>(offering);
    if (r == MOD_OK) r = mods::hook::add_pre<DonationInput>(donation);
    if (r == MOD_OK) r = mods::hook::add_pre<HenaExecute>(fee_pre);
    if (r == MOD_OK) r = mods::hook::add_post<HenaExecute>(fee_post);
    if (r == MOD_OK) r = mods::hook::add_pre<ArmorHeavy>(armor);
    if (r == MOD_OK) r = mods::hook::add_pre<ArmorInvulnerability>(armor);
    HookOptions preDraw = HOOK_OPTIONS_INIT, preVis = HOOK_OPTIONS_INIT, postVis = HOOK_OPTIONS_INIT;
    preDraw.priority = 12000;
    preVis.priority = 11000;
    postVis.priority = -12000;
    if (r == MOD_OK) r = mods::hook::add_pre<hooks::Shared1>(meter_pre, &preDraw);
    if (r == MOD_OK) r = mods::hook::add_pre<hooks::Shared1>(rupee_visibility_pre, &preVis);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::Shared1>(rupee_visibility_post, &postVis);
    return r;
}
}
