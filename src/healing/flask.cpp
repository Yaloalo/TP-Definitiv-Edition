#include "hud/draw_context.hpp"
#include "hud/stamina_bar.hpp"
#include "hud/style.hpp"
#include "d/d_pane_class.h"
#include "healing/flask.hpp"
#include "combat/ward.hpp"
#include "healing/wolf.hpp"
#include "healing/rest_stones.hpp"
#include "hud/idle_fade.hpp"
#include "healing/snowpeak_hearts.hpp"
#include "resources/ammo.hpp"
#include "economy/merchants.hpp"
#include "resources/recharge_model.hpp"
#include "progression/rewards.hpp"
#include "progression/treasure_model.hpp"
#include "presentation/controller_ui.hpp"
#include "core/tuning.hpp"
#include "core/player.hpp"
#include "core/difficulty.hpp"
#include "core/hooks.hpp"
#include "services.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_obj_yousei.h"
#include "d/actor/d_a_obj_item.h"
#include "d/actor/d_a_shop_item.h"
#include "d/actor/d_a_tag_shop_item.h"
#include "d/d_shop_system.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2_draw.h"
#include "d/d_meter2_info.h"
#include "f_op/f_op_actor_iter.h"
#include "JSystem/JUtility/JUTFont.h"
#include "JSystem/J2DGraph/J2DPicture.h"
#include "d/d_menu_ring.h"
#include "JSystem/J2DGraph/J2DGrafContext.h"
#include "m_Do/m_Do_ext.h"
#include <algorithm>
#include <cstring>
#include <fmt/format.h>

namespace remaster::healing {
namespace {
DEFINE_HOOK(&daAlink_c::procBottleDrinkInit, DrinkInit);
DEFINE_HOOK(&daAlink_c::procBottleDrink, DrinkProc);
DEFINE_HOOK(&daAlink_c::commonBottleDrink, CommonDrink);
using LifeCount = hooks::LifeCount;
DEFINE_HOOK(&daAlink_c::procCoDeadInit, DeathInit);
DEFINE_HOOK(static_cast<void(*)()>(&dComIfGs_onStageBossEnemy), BossVictory);
DEFINE_HOOK(static_cast<void(*)(int)>(&dComIfGs_onStageBossEnemy), IndexedBossVictory);
DEFINE_HOOK(&daObjYOUSEI_c::create, FairyCreate);
DEFINE_HOOK(&fopAcM_createItem, DropCreate);
DEFINE_HOOK(&fopAcM_fastCreateItem2, FastDropCreate);
DEFINE_HOOK(&fopAcM_fastCreateItem, GeneralDropCreate);
DEFINE_HOOK(&daItem_c::_daItem_create, FieldItemCreate);
DEFINE_HOOK(&daAlink_c::procHorseBottleDrinkInit, HorseDrink);
DEFINE_HOOK(&daAlink_c::procCanoeBottleDrinkInit, CanoeDrink);
DEFINE_HOOK(&daShopItem_c::getShopArcname, ShopArc);
DEFINE_HOOK(&dShopSystem_c::isSoldOutItemFlag, ShopSoldOut);
DEFINE_HOOK(&dMenu_Ring_c::getItemNum, RingCount);
DEFINE_HOOK(&dMenu_Ring_c::getItemMaxNum, RingMaximum);
DEFINE_HOOK_SYMBOL("_ZN17dSv_player_item_c14setEmptyBottleEv", void(dSv_player_item_c*), AcquireEmptyBottle);
DEFINE_HOOK_SYMBOL("_ZN17dSv_player_item_c14setEmptyBottleEh", void(dSv_player_item_c*, u8), AcquireFilledBottle);

daAlink_c* g_drinking = nullptr;
bool g_healed = false, g_retry = false;
unsigned g_bottleDepth = 0;
uint32_t g_saveSlot = 255, g_retrySlot = 255;
UiElementHandle g_info = 0;
UiElementHandle g_infoHint = 0;

bool enabled() { return is_active() && tuning::get().flaskEnabled && progression::ready(); }
auto& progress() { return progression::model(); }
uint32_t capacity() { return progress().capacity(tuning::get().flaskStartingCharges, tuning::get().flaskMaximumCharges); }

bool healing_content(uint8_t item) {
    // Preserve Yellow Chu Jelly (0x7B = lantern fuel!), Rare Chu Jelly (2x sword buff),
    // and Great Fairy's Tears (FAIRY_DROP, 2x sword buff); convert only ordinary healing potions/milk/fairies/chus.
    return item == dItemNo_RED_BOTTLE_e || item == dItemNo_RED_BOTTLE_2_e || item == dItemNo_GREEN_BOTTLE_e ||
        item == dItemNo_BLUE_BOTTLE_e || item == dItemNo_MILK_BOTTLE_e || item == dItemNo_HALF_MILK_BOTTLE_e ||
        item == dItemNo_FAIRY_e || item == dItemNo_CHUCHU_RED_e || item == dItemNo_CHUCHU_BLUE_e ||
        item == dItemNo_CHUCHU_GREEN_e || item == dItemNo_CHUCHU_PURPLE_e;
}

void set_bottle(int slot, uint8_t item) {
    dComIfGs_setItem(slot, item);
    dComIfGp_setItem(slot, item);
    for (int j = 0; j < 3; ++j) {
        if (dComIfGs_getSelectItemIndex(j) == slot) {
            dComIfGp_setSelectItem(j);
        }
    }
}

HookAction drink_init(ModContext*, void* args, void* result, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    auto* link = mods::arg<daAlink_c*>(args, 0);
    const auto item = mods::arg<u16>(args, 1);
    if (!link) return HOOK_CONTINUE;
    const bool flask = item == dItemNo_RED_BOTTLE_e &&
        dComIfGs_getSelectItemIndex(link->mSelectItemId) == progress().bottleSlot;
    if (!flask) {
        // Scripted soup scenes retain their animations; positive healing is suppressed in CommonDrink.
        if (healing_content(item) && !dComIfGp_event_runCheck()) {
            *static_cast<int*>(result) = 0; return HOOK_SKIP_ORIGINAL;
        }
        return HOOK_CONTINUE;
    }
    *static_cast<int*>(result) = 0;
    if (!player::gameplay_running() || link->checkWolf() || link->checkModeFlg(0x400 | 0x40000) ||
        dComIfGs_getLife() >= dComIfGs_getMaxLifeGauge() ||
        !progress().spend(tuning::get().flaskStartingCharges, tuning::get().flaskMaximumCharges)) return HOOK_SKIP_ORIGINAL;
    // Native bottle animation and model, without compulsory events, camera ownership or invulnerability.
    link->commonProcInit(daAlink_c::PROC_BOTTLE_DRINK);
    link->current.angle.y = link->shape_angle.y;
    link->mNormalSpeed = 0.0f;
    link->field_0x2f98 = 4;
    link->setSingleAnimeParam(daAlink_c::ANM_BOTTLE_DRINK_START, &link->mpHIO->mItem.mBottle.m.mStartDrinkAnm);
    link->keepItemData(); link->setBottleModel(item);
    link->mProcVar0.field_0x3008 = 0; link->mProcVar2.field_0x300c = 0; link->mProcVar3.field_0x300e = 0;
    g_drinking = link; g_healed = false;
    progression::persist();
    *static_cast<int*>(result) = 1; return HOOK_SKIP_ORIGINAL;
}

HookAction drink_proc(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!enabled() || link != g_drinking) return HOOK_CONTINUE;
    if (link->mEquipItem == dItemNo_NONE_e || link->mEquipItem == dItemNo_KANTERA_e) {
        // Match d_a_alink_bottle.inc:318-321: reset upper anime for Lantern and only restore keepItemData when NONE.
        g_drinking = nullptr;
        link->resetUpperAnime(daAlink_c::UPPER_2, 3.0f);
        if (link->mEquipItem == dItemNo_NONE_e) link->returnKeepItemData();
        link->procWaitInit();
    } else if (link->commonBottleDrink(0)) {
        g_drinking = nullptr;
        link->procWaitInit();
    }
    *static_cast<int*>(result) = 1; return HOOK_SKIP_ORIGINAL;
}

HookAction common_pre(ModContext*, void*, void*, void*) { if (enabled()) ++g_bottleDepth; return HOOK_CONTINUE; }
void common_post(ModContext*, void*, void*, void*) { if (g_bottleDepth) --g_bottleDepth; }

HookAction life_pre(ModContext*, void* args, void*, void*) {
    if (is_active() && mods::arg<f32>(args, 0) < 0) {
        resources::ammo::damage_received();
        damage_interrupted(daAlink_getAlinkActorClass());
    }
    if (!enabled() || !g_bottleDepth || mods::arg<f32>(args, 0) <= 0) return HOOK_CONTINUE;
    auto* link = daAlink_getAlinkActorClass();
    if (!link || g_drinking != link || g_healed || link->mProcID != daAlink_c::PROC_BOTTLE_DRINK) return HOOK_SKIP_ORIGINAL;
    mods::arg_ref<f32>(args, 0) = progress().potency(tuning::get().flaskHealingHearts) * 4.0f;
    g_healed = true; return HOOK_CONTINUE;
}

void death_post(ModContext*, void*, void* result, void*) {
    if (is_active() && *static_cast<int*>(result)) { resources::ammo::death(); combat::ward::death(); }
    if (enabled() && *static_cast<int*>(result)) { g_retry = true; g_retrySlot = g_saveSlot; g_drinking = nullptr; }
}

void boss_victory_post(ModContext*, void*, void*, void*) {
    if (!is_active()) return;
    const char* stage = dComIfGp_getStartStageName();
    if (!stage || std::strncmp(stage, "D_MN", 4) != 0) return;
    combat::ward::boss_victory(stage);
    if (!enabled()) return;
    const auto check = std::string("victory:") + std::string(stage).substr(0, 6);
    if (progress().claim(check.c_str(), 0xff)) refill(true);
}

HookAction fairy_pre(ModContext*, void*, void* result, void*) {
    if (!is_active() || !tuning::get().flaskEnabled) return HOOK_CONTINUE;
    *static_cast<int*>(result) = cPhs_ERROR_e; return HOOK_SKIP_ORIGINAL;
}

bool forbidden(int item) {
    return (tuning::get().removeHeartDrops && (item == dItemNo_HEART_e || item == dItemNo_TRIPLE_HEART_e) && !snowpeak::allows_spawn()) ||
        (tuning::get().removeCurrency && item >= 1 && item <= 7) ||
        (tuning::get().flaskEnabled && item == dItemNo_RECOVERY_FAILY_e) ||
        resources::ammo::removes_pickup(item);
}

HookAction drop_pre(ModContext*, void* args, void* result, void*) {
    // Only permanent stage save bits (128..159) reach ItemService; temporary rock/pot/zone drops vanish.
    const int bit = mods::arg<int>(args, 2);
    if (!is_active() || progression::treasures::persistent_item_bit(bit) || !forbidden(mods::arg<int>(args, 1))) return HOOK_CONTINUE;
    *static_cast<fpc_ProcID*>(result) = fpcM_ERROR_PROCESS_ID_e; return HOOK_SKIP_ORIGINAL;
}

HookAction fast_drop_pre(ModContext*, void* args, void* result, void*) {
    const int bit = mods::arg<int>(args, 2);
    if (!is_active() || progression::treasures::persistent_item_bit(bit) || !forbidden(mods::arg<int>(args, 1))) return HOOK_CONTINUE;
    *static_cast<fopAc_ac_c**>(result) = nullptr; return HOOK_SKIP_ORIGINAL;
}

HookAction general_drop_pre(ModContext*, void* args, void* result, void*) {
    const int bit = mods::arg<int>(args, 7);
    if (!is_active() || progression::treasures::persistent_item_bit(bit) || !forbidden(mods::arg<int>(args, 1))) return HOOK_CONTINUE;
    *static_cast<fopAc_ac_c**>(result) = nullptr; return HOOK_SKIP_ORIGINAL;
}

HookAction field_item_pre(ModContext*, void* args, void* result, void*) {
    if (!is_active()) return HOOK_CONTINUE;
    auto* actor = mods::arg<daItem_c*>(args, 0); if (!actor) return HOOK_CONTINUE;
    const int item = daItem_prm::getItemNo(actor);
    if (item == dItemNo_HEART_e && snowpeak::allows_actor(actor)) return HOOK_CONTINUE;
    if (!forbidden(item)) return HOOK_CONTINUE;
    // Only true permanent stage coins/ammo (bit 128..159) convert via ItemService during create().
    if (((item >= 1 && item <= 7) || resources::ammo::removes_pickup(item)) &&
        progression::treasures::persistent_item_bit(daItem_prm::getItemBitNo(actor))) return HOOK_CONTINUE;
    // Construct daItem_c (and its mSound vtable) before returning cPhs_ERROR_e, because
    // daItem_c::_daItem_delete() calls mSound.deleteObject() unconditionally!
    fopAcM_ct(actor, daItem_c);
    *static_cast<int*>(result) = cPhs_ERROR_e; return HOOK_SKIP_ORIGINAL;
}

HookAction mounted_drink_pre(ModContext*, void* args, void* result, void*) {
    if (!enabled()) return HOOK_CONTINUE;
    const auto item = mods::arg<u16>(args, 1);
    if (!healing_content(item) || dComIfGp_event_runCheck()) return HOOK_CONTINUE;
    *static_cast<int*>(result) = 0; return HOOK_SKIP_ORIGINAL;
}

HookAction shop_arc_before(ModContext*, void* args, void*, void*) {
    if (!enabled() && !economy::merchants::enabled() && !resources::ammo::enabled()) return HOOK_CONTINUE;
    auto* stock = mods::arg<daShopItem_c*>(args, 0);
    if (stock && (economy::merchants::enabled() || (enabled() && healing_content(stock->m_itemNo)) || resources::ammo::removes_pickup(stock->m_itemNo))) {
        stock->m_itemNo = dItemNo_NONE_e;
    }
    // Native NONE creates the shop's sold-out sign, preserving shelf indices and equipment stock.
    return HOOK_CONTINUE;
}

HookAction shop_sold_out_before(ModContext*, void* args, void* result, void*) {
    if (!enabled() && !economy::merchants::enabled() && !resources::ammo::enabled()) return HOOK_CONTINUE;
    auto* shop = mods::arg<dShopSystem_c*>(args, 0);
    const int index = mods::arg<int>(args, 1);
    if (index < 0) {
        // Guard against mCursorPos == 0 -> isSoldOutItemFlag(-1) undefined bitshift (1 << -1).
        *static_cast<BOOL*>(result) = FALSE;
        return HOOK_SKIP_ORIGINAL;
    }
    if (!shop || index >= dShopSystem_c::ITEM_MAX_e) return HOOK_CONTINUE;
    auto* actor = fopAcM_SearchByID(shop->getShopItemCtrlP()->getItemIndex(index));
    if (actor && fopAcM_GetName(actor) == fpcNm_TAG_SHOPITM_e) {
        actor = fopAcM_SearchByID(static_cast<daTag_ShopItem_c*>(actor)->getProcessID());
    }
    if (!actor || fopAcM_GetName(actor) != fpcNm_ShopItem_e || static_cast<daShopItem_c*>(actor)->m_itemNo != dItemNo_NONE_e) {
        return HOOK_CONTINUE;
    }
    *static_cast<BOOL*>(result) = TRUE;
    return HOOK_SKIP_ORIGINAL;
}

HookAction acquire_bottle_pre(ModContext*, void*, void*, void*) {
    // If all 4 bottle slots are currently occupied because our virtual flask claimed slot 14 from NONE,
    // record that a real 4th bottle was legitimately earned so disabling the flask leaves EMPTY_BOTTLE.
    if (!enabled() || progress().bottleSlot < 11 || progress().bottleSlot > 14) return HOOK_CONTINUE;
    bool anyEmpty = false;
    for (int i = 11; i <= 14; ++i) {
        if (dComIfGs_getItem(i, false) == dItemNo_NONE_e) anyEmpty = true;
    }
    if (!anyEmpty && progress().claim("bottle:real-slot-claimed", 0xff)) {
        progression::persist();
    }
    return HOOK_CONTINUE;
}

HookAction ring_count(ModContext*, void* args, void* result, void*) {
    if (!enabled() || mods::arg<u8>(args, 1) != progress().bottleSlot) return HOOK_CONTINUE;
    *static_cast<u8*>(result) = progress().charges; return HOOK_SKIP_ORIGINAL;
}

HookAction ring_max(ModContext*, void* args, void* result, void*) {
    if (!enabled() || mods::arg<u8>(args, 1) != progress().bottleSlot) return HOOK_CONTINUE;
    *static_cast<u8*>(result) = capacity(); return HOOK_SKIP_ORIGINAL;
}

void hud_post(ModContext*, void* args, void*, void*) {
    if (!enabled() || !player::input_allowed() || dComIfGp_isEnableNextStage()) return;
    auto* meter = mods::arg<dMeter2Draw_c*>(args, 0);
    if (!meter || !meter->mpLifeParent || meter->mpLifeParent->getAlphaRate() <= 0.0f) return;

    float leftX = 0.0f, topY = 0.0f, scale = 1.0f;
    if (!hud::stamina_bar::top_left_cursor(meter, leftX, topY, scale)) return;

    const u8 alpha = static_cast<u8>(std::clamp(
        hud::idle_fade::opacity() * meter->mpLifeParent->getAlphaRate() * 255.0f, 0.0f, 255.0f));
    if (alpha == 0) return;

    hud::DrawContext context;
    const uint32_t cap = capacity();
    const uint32_t cur = progress().charges;
    const JUtility::TColor goldBorder(196, 170, 108, alpha);
    const JUtility::TColor emptyBorder(92, 86, 68, static_cast<u8>((static_cast<unsigned>(alpha) * 190u) / 255u));
    const JUtility::TColor rubyFill(206, 52, 48, alpha);

    float x = leftX;
    const float y = topY + 2.0f * scale;
    const float pipW = 7.5f * scale;
    const float pipH = 10.5f * scale;
    const float stepX = 10.0f * scale;

    if (auto* font = hud::ui_font()) {
        const char* tag = "FLASK";
        hud::draw_text(font, x, y + 9.5f * scale, 10.0f * scale, 12.0f * scale, tag,
                       cur > 0 ? JUtility::TColor(238, 220, 172, alpha) : JUtility::TColor(168, 120, 112, alpha), true);
        x += hud::measure_text(font, tag, 10.0f * scale) + 6.0f * scale;
    }

    for (uint32_t i = 0; i < cap; ++i) {
        const bool lit = i < cur;
        hud::draw_pip(x + static_cast<float>(i) * stepX, y, pipW, pipH, lit ? goldBorder : emptyBorder, rubyFill, lit);
    }
    hud::stamina_bar::advance_top_left_cursor(15.0f * scale);
}

bool rest_disabled(ModContext*, void*) {
    return !stones::rest_available(daAlink_getAlinkActorClass());
}

bool flask_text(ModContext*, const MessageOverrideContext* msg, MessageTextData* out, void*) {
    if (!enabled()) return false;
    static const char* name = "Sacred Flask";
    static const char* description = "Reusable healing. Assign to X or Y.\nRest or defeat a boss to refill.\nFour Flask Shards add one charge.";
    const char* text = msg->message_id == dItemNo_RED_BOTTLE_e + 0x165 ? name : description;
    *out = {reinterpret_cast<const uint8_t*>(text), std::strlen(text) + 1}; return true;
}

void rest_ui_pressed(ModContext*, void*) { stones::request_rest(daAlink_getAlinkActorClass()); }
}

void damage_interrupted(daAlink_c* link) {
    stones::damage_received();
    wolf::interrupt(link);
    if (link && link == g_drinking) {
        g_drinking = nullptr;
        if (link->mProcID == daAlink_c::PROC_BOTTLE_DRINK) {
            link->returnKeepItemData();
            link->procWaitInit();
        }
    }
}

void reset() {
    wolf::reset();
    auto* link = daAlink_getAlinkActorClass();
    if (g_drinking == link && link && link->mProcID == daAlink_c::PROC_BOTTLE_DRINK) damage_interrupted(link);
    g_drinking = nullptr; g_healed = false; g_bottleDepth = 0;
}

void save_slot_changed(uint32_t slot, bool fresh) {
    stones::reset();
    snowpeak::reset();
    g_saveSlot = slot;
    resources::ammo::slot_changed(slot, fresh);
    if (fresh || slot != g_retrySlot) g_retry = false;
    reset();
}

void normalize_bottles() {
    if (!is_active() || !progression::ready()) return;
    auto& m = progress();
    if (!tuning::get().flaskEnabled) {
        // Cleanly release a virtual flask slot when the user disables Sacred Flask.
        if (m.bottleSlot >= 11 && m.bottleSlot <= 14 && dComIfGs_getItem(m.bottleSlot, false) == dItemNo_RED_BOTTLE_e) {
            const uint8_t restore = m.claimed.contains("bottle:real-slot-claimed") ? dItemNo_EMPTY_BOTTLE_e : dItemNo_NONE_e;
            set_bottle(int(m.bottleSlot), restore);
            m.bottleSlot = 255;
            progression::persist();
        }
        return;
    }
    // Migration never overwrites water, oil, soup or other quest contents. Claim an unused/empty utility slot,
    // and self-heal any out-of-range bottleSlot index (< SLOT_11 or > SLOT_14).
    if (m.bottleSlot < 11 || m.bottleSlot > 14) {
        m.bottleSlot = 255;
        for (int i = 14; i >= 11; --i) {
            const auto item = dComIfGs_getItem(i, false);
            if (item == dItemNo_NONE_e || item == dItemNo_EMPTY_BOTTLE_e || item == dItemNo_RED_BOTTLE_e) {
                if (item == dItemNo_EMPTY_BOTTLE_e) m.claim("bottle:real-slot-claimed", 0xff);
                m.bottleSlot = i;
                progression::persist();
                break;
            }
        }
    }
    for (int i = 11; i <= 14; ++i) {
        if (i == int(m.bottleSlot)) {
            if (dComIfGs_getItem(i, false) != dItemNo_RED_BOTTLE_e) set_bottle(i, dItemNo_RED_BOTTLE_e);
        } else if (healing_content(dComIfGs_getItem(i, false))) {
            set_bottle(i, dItemNo_EMPTY_BOTTLE_e);
        }
    }
}

void refill(bool heal) {
    resources::ammo::refill();
    combat::ward::refill();
    if (!enabled()) return;
    progress().refill(tuning::get().flaskStartingCharges, tuning::get().flaskMaximumCharges);
    if (heal) {
        const int missing = dComIfGs_getMaxLifeGauge() - dComIfGs_getLife();
        if (missing > 0) dComIfGp_setItemLifeCount(missing, 0);
    }
    progression::persist();
}

void refresh_panel() {
    if (!svc_ui) return;
    if (!enabled()) {
        if (g_info) svc_ui->elem_set_text(mod_ctx, g_info, "Start or load a Definitive Overhaul save file to inspect Sacred Flask charges.");
        if (g_infoHint) svc_ui->elem_set_text(mod_ctx, g_infoHint, "");
        return;
    }
    using Btn = presentation::controller_ui::GcButton;
    if (g_info) {
        const auto text = fmt::format("Sacred Flask: {}/{} charges ({} hearts each)  |  Flask Shards: {}/4  |  Growth Fragments: {}/5",
            progress().charges, capacity(), progress().potency(tuning::get().flaskHealingHearts),
            progress().flaskShards % 4, progress().growthFragments % 5);
        svc_ui->elem_set_text(mod_ctx, g_info, text.c_str());
    }
    if (g_infoHint) {
        const auto hint = progress().bottleSlot == 255
            ? std::string("Empty one utility bottle to make room for the Sacred Flask.")
            : fmt::format("Rest at Sacred Rest Stones (hold {} + {}). Wolf recovery: {} + {}.",
                presentation::controller_ui::button_label(Btn::L),
                presentation::controller_ui::button_label(Btn::R),
                presentation::controller_ui::button_label(Btn::R),
                presentation::controller_ui::button_label(Btn::X));
        svc_ui->elem_set_text(mod_ctx, g_infoHint, hint.c_str());
    }
}

void tick(daAlink_c* link) {
    wolf::tick(link);
    stones::tick(link);
    if (is_active() && progression::ready() && !tuning::get().flaskEnabled) {
        normalize_bottles();
        reset();
        return;
    }
    if (!enabled()) { reset(); return; }
    if (progress().charges > capacity()) { progress().charges = capacity(); progression::persist(); }
    normalize_bottles();
    if (g_drinking && (g_drinking != link || link->mProcID != daAlink_c::PROC_BOTTLE_DRINK)) g_drinking = nullptr;
    if (g_saveSlot == 255) g_saveSlot = dComIfGs_getDataNum();
    const uint32_t bosses = difficulty::dungeons_cleared();
    if (bosses > progress().bosses) { progress().bosses = std::min<uint32_t>(9, bosses); refill(true); }
    if (g_retry && player::gameplay_running() && link->mProcID != daAlink_c::PROC_DEAD && dComIfGs_getLife() > 0) {
        g_retry = false; refill(true);
    }
}

ModResult build_controls(UiElementHandle pane) {
    g_info = 0;
    g_infoHint = 0;
    auto result = svc_ui->pane_add_section(mod_ctx, pane, "Sacred Flask");
    if (result == MOD_OK) result = svc_ui->pane_add_text(mod_ctx, pane, "Select Definitive Overhaul to inspect your flask.", &g_info);
    if (result == MOD_OK) result = svc_ui->pane_add_text(mod_ctx, pane, "", &g_infoHint);
    UiControlDesc control = UI_CONTROL_DESC_INIT;
    control.label = "Rest at nearby stone (close menu to begin)";
    control.on_pressed = rest_ui_pressed;
    control.is_disabled = rest_disabled;
    if (result == MOD_OK) result = svc_ui->pane_add_control(mod_ctx, pane, &control, nullptr);
    refresh_panel();
    return result;
}

ModResult install() {
    auto r = mods::hook::add_pre<DrinkInit>(drink_init);
    if (r == MOD_OK) r = mods::hook::add_pre<DrinkProc>(drink_proc);
    if (r == MOD_OK) r = mods::hook::add_pre<CommonDrink>(common_pre);
    if (r == MOD_OK) r = mods::hook::add_post<CommonDrink>(common_post);
    if (r == MOD_OK) r = mods::hook::add_pre<LifeCount>(life_pre);
    if (r == MOD_OK) r = mods::hook::add_post<DeathInit>(death_post);
    if (r == MOD_OK) r = mods::hook::add_post<BossVictory>(boss_victory_post);
    if (r == MOD_OK) r = mods::hook::add_post<IndexedBossVictory>(boss_victory_post);
    if (r == MOD_OK) r = mods::hook::add_pre<FairyCreate>(fairy_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<DropCreate>(drop_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<FastDropCreate>(fast_drop_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<GeneralDropCreate>(general_drop_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<FieldItemCreate>(field_item_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<HorseDrink>(mounted_drink_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<CanoeDrink>(mounted_drink_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<ShopArc>(shop_arc_before);
    if (r == MOD_OK) r = mods::hook::add_pre<ShopSoldOut>(shop_sold_out_before);
    if (r == MOD_OK) r = mods::hook::add_pre<AcquireEmptyBottle>(acquire_bottle_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<AcquireFilledBottle>(acquire_bottle_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<RingCount>(ring_count);
    if (r == MOD_OK) r = mods::hook::add_pre<RingMaximum>(ring_max);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::Shared1>(hud_post);
    for (uint8_t language : {0, 1, 2, 3, 4, 6}) {
        for (uint16_t id : {uint16_t(dItemNo_RED_BOTTLE_e + 0x165), uint16_t(dItemNo_RED_BOTTLE_e + 0x265)}) {
            MessageOverrideHandle handle = 0;
            if (r == MOD_OK) r = svc_message->override_message_fn(mod_ctx, 0, id, language, flask_text, nullptr, &handle);
        }
    }
    return r;
}
}
