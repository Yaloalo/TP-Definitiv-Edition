#include "progression/pause.hpp"
#include "hud/draw_context.hpp"
#include "hud/style.hpp"
#include "presentation/controller_ui.hpp"
#include "progression/rewards.hpp"
#include "progression/growth.hpp"
#include "progression/collections.hpp"
#include "economy/merchant_model.hpp"
#include "economy/merchants.hpp"
#include "economy/guild_model.hpp"
#include "progression/treasure_model.hpp"
#include "combat/ward_model.hpp"
#include "core/tuning.hpp"
#include "core/hooks.hpp"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "m_Do/m_Do_controller_pad.h"
#include "m_Do/m_Do_ext.h"
#include "JSystem/JUtility/JUTFont.h"
#include "JSystem/J2DGraph/J2DGrafContext.h"
#include "JSystem/J2DGraph/J2DOrthoGraph.h"
#include <cmath>
#include <fmt/format.h>

namespace remaster::progression::pause {
namespace {
DEFINE_HOOK(&dMenu_Collect2D_c::wait_proc, CollectWait);
DEFINE_HOOK(&dMenu_Collect2DTop_c::draw, CollectTopDraw);
DEFINE_HOOK(&dMenu_Collect2D_c::_delete, CollectDelete);

bool g_open = false;
int g_page = 0;
int g_stickLatch = 0;
dMenu_Collect2D_c* g_owner = nullptr;

using Btn = presentation::controller_ui::GcButton;
const char* btn(Btn b) { return presentation::controller_ui::button_label(b); }

void reset(ModContext*, uint32_t, void*) {
    g_open = false;
    g_page = 0;
    g_stickLatch = 0;
    g_owner = nullptr;
}

bool available(dMenu_Collect2D_c* menu) {
    bool ui = true;
    return menu && is_active() && ready() && menu->getSubWindowOpenCheck() == 0 &&
        svc_ui->is_any_document_visible(mod_ctx, &ui) == MOD_OK && !ui;
}

HookAction wait_pre(ModContext*, void* args, void*, void*) {
    auto* menu = mods::arg<dMenu_Collect2D_c*>(args, 0);
    if (!available(menu)) {
        g_open = false;
        g_stickLatch = 0;
        return HOOK_CONTINUE;
    }
    if (g_owner != menu) {
        g_owner = menu;
        g_open = false;
        g_page = 0;
        g_stickLatch = 0;
    }
    if (mDoCPd_c::getTrigZ(PAD_1)) {
        g_open = !g_open;
        g_page = 0;
        g_stickLatch = 0;
        return HOOK_SKIP_ORIGINAL;
    }
    if (!g_open) return HOOK_CONTINUE;

    const float stickX = mDoCPd_c::getStickX(PAD_1);
    int stickStep = 0;
    if (stickX > 0.55f) {
        if (g_stickLatch <= 0) stickStep = 1;
        g_stickLatch = 1;
    } else if (stickX < -0.55f) {
        if (g_stickLatch >= 0) stickStep = -1;
        g_stickLatch = -1;
    } else if (std::abs(stickX) < 0.25f) {
        g_stickLatch = 0;
    }

    if (mDoCPd_c::getTrigRight(PAD_1) || stickStep > 0) {
        g_page = (g_page + 1) % 4;
        return HOOK_SKIP_ORIGINAL;
    }
    if (mDoCPd_c::getTrigLeft(PAD_1) || stickStep < 0) {
        g_page = (g_page + 3) % 4;
        return HOOK_SKIP_ORIGINAL;
    }
    if (mDoCPd_c::getTrigB(PAD_1)) {
        g_open = false;
    } else if (g_page == 0 && mDoCPd_c::getTrigA(PAD_1)) {
        growth::allocate(false);
    } else if (g_page == 0 && mDoCPd_c::getTrigX(PAD_1)) {
        growth::allocate(true);
    }
    return HOOK_SKIP_ORIGINAL;
}

HookAction close_pre(ModContext*, void*, void*, void*) {
    g_open = false;
    g_page = 0;
    g_stickLatch = 0;
    g_owner = nullptr;
    return HOOK_CONTINUE;
}

void draw_post(ModContext*, void* args, void*, void*) {
    auto* top = mods::arg<dMenu_Collect2DTop_c*>(args, 0);
    auto* menu = top ? top->mpCollect2D : nullptr;
    if (!available(menu) || !growth::ensure()) return;
    auto* port = dComIfGp_getCurrentGrafPort();
    auto* font = hud::ui_font();
    if (!port || !font) return;

    const auto& m = model();
    const auto& cfg = tuning::get();
    hud::DrawContext context(true);

    if (g_open && g_owner == menu) {
        // Dim the full widescreen ortho canvas so native Collection icons, cursor and 3D models do not bleed around edges.
        hud::reset_2d();
        J2DFillBox(context.min_x(), context.min_y(), context.width(), context.height(),
                   JUtility::TColor(8, 10, 14, 224));
        hud::draw_panel(20.0f, 16.0f, 568.0f, 380.0f, 250);
        // Header divider.
        J2DFillBox(32.0f, 58.0f, 544.0f, 1.0f, JUtility::TColor(152, 130, 82, 165));

        if (m.equipmentUpgrades & 2) {
            hud::reset_2d();
            J2DFillBox(518.0f, 25.0f, 20.0f, 20.0f, JUtility::TColor(188, 149, 38, 255));
            J2DDrawFrame(518.0f, 25.0f, 20.0f, 20.0f, JUtility::TColor(245, 224, 150, 255), 1);
            hud::draw_text(font, 523.0f, 41.0f, 12.0f, 14.0f, "G", JUtility::TColor(255, 250, 230, 255), true);
        }
        if (m.equipmentUpgrades & 4) {
            hud::reset_2d();
            J2DFillBox(544.0f, 25.0f, 20.0f, 20.0f, JUtility::TColor(88, 138, 162, 255));
            J2DDrawFrame(544.0f, 25.0f, 20.0f, 20.0f, JUtility::TColor(195, 230, 245, 255), 1);
            hud::draw_text(font, 549.0f, 41.0f, 12.0f, 14.0f, "S", JUtility::TColor(245, 252, 255, 255), true);
        }

        const JUtility::TColor titleCol(244, 228, 178, 255);
        const JUtility::TColor hintCol(194, 184, 156, 255);
        const JUtility::TColor bodyCol(234, 226, 202, 255);
        const JUtility::TColor subCol(182, 198, 176, 255);

        hud::draw_text(font, 34.0f, 36.0f, 13.0f, 16.0f,
            fmt::format("GROWTH & EQUIPMENT   [{}/4]   Left / Right: pages", g_page + 1).c_str(), titleCol);
        hud::draw_text(font, 34.0f, 52.0f, 11.0f, 13.0f,
            fmt::format("{} / {}: return   {}: +1 heart   {}: +20 stamina (page 1)",
                btn(Btn::B), btn(Btn::Z), btn(Btn::A), btn(Btn::X)).c_str(), hintCol);

        float y = 76.0f;
        const auto line = [&](const std::string& text, JUtility::TColor col = JUtility::TColor(234, 226, 202, 255), float step = 18.0f) {
            hud::draw_text(font, 34.0f, y, 12.0f, 14.0f, text.c_str(), col);
            y += step;
        };

        if (g_page == 0) {
            line(fmt::format("Health: {} hearts (+{})   Stamina: {} (+{})",
                3 + m.healthPoints, m.healthPoints, cfg.staminaMax + m.stamina_bonus(), m.stamina_bonus()), titleCol);
            line(fmt::format("Growth: {}/5 fragments   Unassigned blessings: {}", m.growthFragments % 5, m.unassigned()));
            line(fmt::format("{}: add one heart   {}: add 20 stamina   (Respec at Ordon Spring after Forest Temple)",
                btn(Btn::A), btn(Btn::X)), subCol);
            line(fmt::format("Sacred Flask: {}/{} charges, {} hearts per charge",
                m.charges, m.capacity(cfg.flaskStartingCharges, cfg.flaskMaximumCharges), m.potency(cfg.flaskHealingHearts)));
            line(fmt::format("Flask shards: {}/4   Capacity upgrades: {}",
                m.flaskShards % 4, m.capacity(cfg.flaskStartingCharges, cfg.flaskMaximumCharges) - std::min(cfg.flaskStartingCharges, cfg.flaskMaximumCharges)));
            line(fmt::format("Hylian Shield: {}   Hawkeye: {}",
                dComIfGs_isCollectShield(COLLECT_HYLIAN_SHIELD) ? "owned" : "not acquired",
                dComIfGs_getItem(SLOT_5, false) == dItemNo_HAWK_EYE_e ? "owned" : "obtain Bow"));
            line(fmt::format("Bomb capacities: {} / {} / {}",
                dComIfGs_getBombMax(dItemNo_NORMAL_BOMB_e), dComIfGs_getBombMax(dItemNo_WATER_BOMB_e), dComIfGs_getBombMax(dItemNo_POKE_BOMB_e)));
            line(fmt::format("Magic Armor: {}",
                dComIfGs_isCollectClothes(2) ? "rechargeable ward; no currency cost" : "not acquired"));
            if (dComIfGs_isCollectClothes(2)) {
                line(fmt::format("Ward: {}/{} charges   Damage reduction: {}%",
                    m.wardCharges, combat::ward::capacity(m), int((1.0f - combat::ward::damage_scale(m)) * 100 + 0.5f)), subCol);
            }
            line(fmt::format("Rare rupees: {}   Agitha: {}/12 pairs   Jovani: {}/60 souls",
                m.rareRupees, collections::pairs(), collections::souls()));
            if (m.equipmentUpgrades & treasures::kScoutStitch) line("Scout's Stitch: sprint uses 10% less stamina", subCol, 16.0f);
            if (m.equipmentUpgrades & treasures::kFletching) line("Bow Fletching: arrow refill interval reduced 25%", subCol, 16.0f);
            if (m.equipmentUpgrades & treasures::kBombHarness) line("Bomb Harness: bomb refill intervals reduced 25%", subCol, 16.0f);
        } else if (g_page == 1) {
            line(fmt::format("Craft relics: {}   Ancient runes: {}   Gilded Thread: {}",
                m.relics[0], m.relics[1], m.relics[2]), titleCol, 17.0f);
            line(fmt::format("Sunward Emblem: {}   Mirror Heart: {}",
                m.claimed.contains(treasures::kSunwardRelic) ? "found" : "not found",
                m.claimed.contains(treasures::kMirrorRelic) ? "found" : "not found"), bodyCol, 17.0f);
            line("Artisans — Sera: Stitch | Malo: Fletching | Barnes: Harness | Malo Mart: Ward", hintCol, 17.0f);
            for (const auto& recipe : economy::guild::kRecipes) {
                if (!recipe.honor) {
                    const char* state = (m.equipmentUpgrades & recipe.benefit) ? "Complete"
                        : (economy::guild::eligible(m, recipe) ? "Ready at artisan" : "Needs components");
                    line(fmt::format("{} — {}", recipe.label, state),
                        (m.equipmentUpgrades & recipe.benefit) ? subCol : bodyCol, 16.0f);
                }
            }
            // Render owned quest/legacy relics in a clean two-column grid so all items fit well inside the panel.
            float rx = 34.0f;
            int colIdx = 0;
            for (const auto& relic : economy::merchants::kRelics) {
                if (!economy::merchants::owns_relic(m, relic)) continue;
                const char* st = economy::merchants::redeemed(m, relic) ? "complete"
                    : (economy::merchants::reward_owned(relic) ? "equipment owned" : "ready to exchange");
                hud::draw_text(font, rx, y, 11.0f, 13.0f, fmt::format("{}: {}", relic.name, st).c_str(), subCol);
                if (colIdx == 0) {
                    rx = 312.0f;
                    colIdx = 1;
                } else {
                    rx = 34.0f;
                    colIdx = 0;
                    y += 16.0f;
                }
            }
            if (colIdx == 1) y += 16.0f;
        } else if (g_page == 2) {
            line("RELIC HONORS — optional keepsakes, no combat requirements", titleCol);
            line(fmt::format("Craft relics: {}   Ancient runes: {}", m.relics[0], m.relics[1]));
            line("Malo preserves craft relics; Malo Mart restores ancient relics.", hintCol);
            for (const auto& recipe : economy::guild::kRecipes) {
                if (recipe.honor) {
                    line(recipe.label);
                    line((m.honors & recipe.honor) ? "  Honor earned"
                        : (economy::guild::eligible(m, recipe) ? "  Components ready; speak to the artisan"
                                                               : "  Collect components and prior honors"), subCol, 17.0f);
                }
            }
            line("Honors appear on the next page; original collection crests stay yours.", hintCol);
        } else {
            line(fmt::format("Exploration treasures recorded: {}/{}", treasures::found(m), treasures::kFinds.size()), titleCol);
            line("HONORS OF HYRULE", hintCol);
            if (m.equipmentUpgrades & 2) line("Agitha's Golden Crest: twelve pairs welcomed", subCol, 16.0f);
            if (m.equipmentUpgrades & 4) line("Jovani's Spirit Crest: sixty souls returned", subCol, 16.0f);
            const char* names[] = {
                "Wayfarer Crest: forty treasures", "Archivist Crest: 160 treasures",
                "STAR Champion", "Snowpeak Champion", "River Keeper", "Cave of Ordeals Crest",
                "Craft Crest", "Ancient Crest", "Hyrule Keeper Crest", "Fishing Trial Crest"
            };
            for (unsigned i = 0; i < 10; ++i) {
                if (m.honors & (1u << i)) line(names[i], bodyCol, 16.0f);
            }
            line("Original permanent side-quest prizes remain yours.", hintCol, 16.0f);
        }
    } else {
        // Place compact summary strip in the bottom margin below the equipment slots,
        // NEVER covering the native "Collection" header banner at the top of the screen.
        hud::draw_panel(38.0f, 408.0f, 532.0f, 24.0f, 220);
        const auto text = fmt::format("{} hearts  |  Stamina {}  |  Flask {}/{}  |  {}: Growth & Equipment",
            3 + m.healthPoints, cfg.staminaMax + m.stamina_bonus(),
            m.charges, m.capacity(cfg.flaskStartingCharges, cfg.flaskMaximumCharges), btn(Btn::Z));
        const float tw = hud::measure_text(font, text, 11.5f);
        hud::draw_text(font, 304.0f - tw * 0.5f, 425.0f, 11.5f, 14.0f, text.c_str(),
                       JUtility::TColor(240, 226, 184, 255), true);
    }
}
}

ModResult install() {
    auto r = mods::hook::add_pre<CollectWait>(wait_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<CollectDelete>(close_pre);
    HookOptions late = HOOK_OPTIONS_INIT;
    late.priority = -20000;
    if (r == MOD_OK) r = mods::hook::add_post<CollectTopDraw>(draw_post, &late);
    if (r == MOD_OK) r = svc_save->observe_saves(mod_ctx, reset, reset, nullptr, nullptr, nullptr);
    return r;
}
}
