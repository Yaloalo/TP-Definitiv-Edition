#include "combat/ward.hpp"
#include "combat/ward_model.hpp"
#include "hud/draw_context.hpp"
#include "hud/idle_fade.hpp"
#include "hud/stamina_bar.hpp"
#include "hud/style.hpp"
#include "progression/rewards.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_draw.h"
#include "d/d_pane_class.h"
#include "f_op/f_op_actor_iter.h"
#include "m_Do/m_Do_ext.h"
#include "JSystem/JUtility/JUTFont.h"
#include "JSystem/J2DGraph/J2DGrafContext.h"
#include <algorithm>
#include <string>
#include <vector>
#include <fmt/format.h>

namespace remaster::combat::ward {
namespace {
DEFINE_HOOK(&daAlink_c::createHeap, CreateHeap);

resources::Recharge g_clock;
daAlink_c* g_owner = nullptr;
std::string g_stage;
int g_room = -1, g_lastLife = -1;
bool g_retry = false;
uint32_t g_retrySlot = 255;
std::vector<bool> g_visualScopes;

HookAction execute_pre(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    g_visualScopes.push_back(enabled() && progression::ready() && link &&
                             link == daAlink_getAlinkActorClass() && link->checkMagicArmorWearAbility());
    return HOOK_CONTINUE;
}

void execute_post(ModContext*, void*, void*, void*) {
    if (!g_visualScopes.empty()) g_visualScopes.pop_back();
}

void sync_visual(daAlink_c* link) {
    if (!link || !link->checkMagicArmorWearAbility() || link->mClothesChangeWaitTimer != 0 ||
        !link->mMagicArmorBodyBrk || !link->mMagicArmorHeadBrk) return;
    const int powered = progression::model().wardCharges > 0;
    if (link->field_0x2fd7 == powered) return;
    link->setMagicArmorBrk(powered);
    link->seStartOnlyReverb(powered ? Z2SE_AL_M_ARMER_RECOVER : Z2SE_AL_M_ARMER_TURNOFF);
    link->mZ2Link.setLinkState(powered ? 4 : 5);
}

bool ensure() {
    if (!enabled() || !progression::ready() || !dComIfGs_isCollectClothes(2)) return false;
    if (initialize(progression::model())) progression::persist();
    return true;
}

void clear_clock() { g_clock = {}; g_owner = nullptr; g_stage.clear(); g_room = g_lastLife = -1; }
void new_save(ModContext*, uint32_t, void*) { reset(); }
void loaded(ModContext*, uint32_t slot, void*) { if (slot != g_retrySlot) g_retry = false; clear_clock(); }

void* threat(void* ptr, void* data) {
    auto* actor = static_cast<fopAc_ac_c*>(ptr);
    auto* link = static_cast<daAlink_c*>(data);
    return actor && actor->health > 0 && fopAcM_GetGroup(actor) == fopAc_ENEMY_e &&
        actor->current.pos.abs(link->current.pos) < 3000 ? actor : nullptr;
}

void hud_post(ModContext*, void* args, void*, void*) {
    auto* link = daAlink_getAlinkActorClass();
    if (!enabled() || !progression::ready() || !link || !link->checkMagicArmorWearAbility() ||
        !player::input_allowed() || dComIfGp_isEnableNextStage()) return;
    auto* meter = args ? mods::arg<dMeter2Draw_c*>(args, 0) : nullptr;
    if (!meter || !meter->mpLifeParent || meter->mpLifeParent->getAlphaRate() <= 0.0f) return;

    float leftX = 0.0f, topY = 0.0f, scale = 1.0f;
    if (!hud::stamina_bar::top_left_cursor(meter, leftX, topY, scale)) return;

    const u8 alpha = static_cast<u8>(std::clamp(
        hud::idle_fade::opacity() * meter->mpLifeParent->getAlphaRate() * 255.0f, 0.0f, 255.0f));
    if (alpha == 0) return;

    hud::DrawContext context;
    const auto& m = progression::model();
    const uint32_t cap = capacity(m);
    const JUtility::TColor border(136, 190, 232, alpha);
    const JUtility::TColor fill(72, 162, 224, alpha);

    // Compact ward emblem + charge pips aligned cleanly below hearts/stamina/flask.
    const float pipW = 8.0f * scale;
    const float pipH = 10.0f * scale;
    const float stepX = 10.5f * scale;
    float x = leftX;
    const float y = topY + 2.0f * scale;

    if (auto* font = hud::ui_font()) {
        const char* tag = "WARD";
        hud::draw_text(font, x, y + 9.5f * scale, 10.0f * scale, 12.0f * scale, tag,
                       JUtility::TColor(175, 218, 248, alpha), true);
        x += hud::measure_text(font, tag, 10.0f * scale) + 6.0f * scale;
    }
    for (uint32_t i = 0; i < cap; ++i) {
        hud::draw_pip(x + static_cast<float>(i) * stepX, y, pipW, pipH, border, fill, i < m.wardCharges);
    }
    hud::stamina_bar::advance_top_left_cursor(15.0f * scale);
}
}

bool enabled() { return is_active() && tuning::get().magicWard; }

bool visual_rupees(uint16_t& value) {
    if (!enabled() || !progression::ready() || g_visualScopes.empty() || !g_visualScopes.back()) return false;
    value = progression::model().wardCharges > 0 ? 1 : 0;
    return true;
}

void reset() { clear_clock(); g_retry = false; g_retrySlot = 255; }
void damage_received() { g_clock.hit(); }

float absorb(daAlink_c* link) {
    if (!link || !link->checkMagicArmorWearAbility() || !ensure()) return 1.0f;
    auto& m = progression::model();
    if (!spend(m)) return 1.0f;
    progression::persist();
    return damage_scale(m);
}

void refill() {
    if (!ensure()) return;
    auto& m = progression::model();
    m.wardCharges = capacity(m);
    clear_clock();
    progression::persist();
}

void death() {
    if (enabled()) {
        g_retry = true;
        g_retrySlot = dComIfGs_getDataNum();
        g_clock.hit();
    }
}

void boss_victory(const char* stage) {
    if (!stage || std::string_view(stage).substr(0, 4) != "D_MN" || !ensure()) return;
    const auto name = std::string("ward:victory:") + std::string(stage).substr(0, 6);
    if (progression::model().claim(name.c_str(), 0xff)) refill();
}

void tick(daAlink_c* link) {
    if (!link || !ensure()) { clear_clock(); return; }
    const std::string stage = dComIfGp_getStartStageName();
    const auto room = fopAcM_GetRoomNo(link);
    if (link != g_owner || stage != g_stage || room != g_room) {
        clear_clock();
        g_owner = link;
        g_stage = stage;
        g_room = room;
    }
    sync_visual(link);
    if (!player::input_allowed() || link->mProcID == daAlink_c::PROC_DEAD || dComIfGs_getLife() == 0) {
        g_clock.hit();
        return;
    }
    const int life = dComIfGs_getLife();
    if (g_lastLife >= 0 && life < g_lastLife) damage_received();
    g_lastLife = life;
    if (g_retry) {
        g_retry = false;
        if (g_retrySlot == dComIfGs_getDataNum()) refill();
    }
    if (fopAcIt_Judge(threat, link)) { g_clock.hit(); return; }
    auto& m = progression::model();
    const auto& cfg = tuning::get();
    const auto gained = g_clock.tick(
        m.wardCharges, capacity(m),
        resources::ticks_for_ms(recovery_time(m, cfg.wardRecoveryDelayMs)),
        resources::ticks_for_ms(recovery_time(m, cfg.wardRecoveryIntervalMs)));
    if (gained) {
        m.wardCharges += gained;
        progression::persist();
    }
}

ModResult install() {
    auto r = mods::hook::add_pre<CreateHeap>(execute_pre);
    if (r == MOD_OK) r = mods::hook::add_post<CreateHeap>(execute_post);
    if (r == MOD_OK) r = mods::hook::add_pre<hooks::LinkExecute>(execute_pre);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::LinkExecute>(execute_post);
    HookOptions hudOpts = HOOK_OPTIONS_INIT;
    hudOpts.priority = -5000; // Draw below Stamina (5000) and Sacred Flask (0).
    if (r == MOD_OK) r = mods::hook::add_post<hooks::Shared1>(hud_post, &hudOpts);
    if (r == MOD_OK) r = svc_save->observe_saves(mod_ctx, new_save, loaded, nullptr, nullptr, nullptr);
    return r;
}
}
