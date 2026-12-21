#include <cstdlib>
#include <cstring>
#include <fmt/format.h>

#include "ai/director.hpp"
#include "combat/attack_context.hpp"
#include "combat/damage.hpp"
#include "combat/ward.hpp"
#include "progression/treasures.hpp"
#include "combat/dodge.hpp"
#include "combat/manual_shield.hpp"
#include "combat/enemy_slow_motion.hpp"
#include "combat/boss_hard_mode.hpp"
#include "combat/temple_bosses.hpp"
#include "combat/field_elites.hpp"
#include "combat/stamina.hpp"
#include "combat/techniques.hpp"
#include "combat/stance.hpp"
#include "combat/wolf_combat.hpp"
#include "core/difficulty.hpp"
#include "debug/auto_playtest.hpp"
#include "debug/sandbox.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/d_com_inf_game.h"
#include "hud/stamina_bar.hpp"
#include "hud/style.hpp"
#include "hud/layout.hpp"
#include "hud/prompt.hpp"
#include "hud/idle_fade.hpp"
#include "hud/damage_feedback.hpp"
#include "movement/responsiveness.hpp"
#include "movement/crawl.hpp"
#include "movement/horse.hpp"
#include "movement/sprint.hpp"
#include "movement/quality.hpp"
#include "pacing/audio_qol.hpp"
#include "pacing/ordon_streamline.hpp"
#include "pacing/portal_warp.hpp"
#include "pacing/quality.hpp"
#include "pacing/transition_diagnostics.hpp"
#include "pacing/tears.hpp"
#include "input/mouse_controls.hpp"
#include "presentation/texture_packs.hpp"
#include "presentation/controller_ui.hpp"
#include "presentation/compass_module.hpp"
#include "presentation/compass.hpp"
#include "items/quick_swap.hpp"
#include "items/spinner_rod.hpp"
#include "items/unrestricted.hpp"
#include "services.hpp"
#include "progression/rewards.hpp"
#include "progression/growth.hpp"
#include "progression/medallions.hpp"
#include "progression/pause.hpp"
#include "progression/spring.hpp"
#include "progression/collections.hpp"
#include "healing/flask.hpp"
#include "healing/rest_stones.hpp"
#include "economy/currency.hpp"
#include "economy/rare.hpp"
#include "economy/conversations.hpp"
#include "economy/dialogue.hpp"
#include "economy/merchants.hpp"
#include "resources/ammo.hpp"
#include "healing/wolf.hpp"
#include "healing/snowpeak_hearts.hpp"

DEFINE_MOD();

IMPORT_SERVICE(LogService, svc_log);
IMPORT_SERVICE(HookService, svc_hook);
IMPORT_SERVICE(ConfigService, svc_config);
IMPORT_SERVICE(UiService, svc_ui);
IMPORT_SERVICE(GameModeService, svc_game_mode);
IMPORT_SERVICE(HostService, svc_host);
IMPORT_SERVICE(ResourceService, svc_resource);
IMPORT_SERVICE(SaveService, svc_save);
IMPORT_SERVICE(ItemService, svc_item);
IMPORT_SERVICE(MessageService, svc_message);
IMPORT_SERVICE(ActorService, svc_actor);

namespace remaster {
namespace {

bool g_active = false;
UiElementHandle g_statusText = 0;
UiWindowHandle g_settingsWindow = 0;
UiMenuTabHandle g_menuTab = 0;

void reset_runtime_state() {
    movement::horse::reset();
    items::spinner_rod::reset();
    items::quick_swap::reset();
    movement::sprint::reset();
    movement::responsiveness::reset();
    healing::reset();
    healing::stones::reset();
    healing::snowpeak::reset();
    hud::idle_fade::reset();
    hud::damage_feedback::reset();
    hud::stamina_bar::reset();
    resources::ammo::reset();
    economy::merchants::reset();
    economy::conversations::reset_state();
    combat::stamina::reset();
    combat::dodge::reset();
    combat::attack_context::reset();
    combat::stance::reset();
    ai::director::reset();
    combat::ward::reset();
    combat::techniques::reset();
    combat::wolf_combat::reset();
    combat::temple_bosses::reset();
    combat::field_elites::reset();
    combat::enemies::reset_enemy_slow_motion();
    combat::enemies::reset_boss_hard_mode();
}

// Hooks are installed once in mod_initialize and stay inert unless the game mode is active, so
// vanilla saves are never affected. Do not call progression::load() on activation: SaveService
// has no selected slot on prelaunch/title screen (F_SP102); observe_saves loads when a slot opens.
ModResult on_activated(void*, ModError*) {
    g_active = true;
    progression::unload();
    reset_runtime_state();
    mods::log::info("Definitive Overhaul activated");
    return MOD_OK;
}

ModResult on_deactivated(void*, ModError*) {
    presentation::compass::set_compass_minimap_visibility(true);
    g_active = false;
    progression::unload();
    reset_runtime_state();
    input::mouse_controls::reset();
    mods::log::info("Definitive Overhaul deactivated");
    return MOD_OK;
}

ModResult on_game_reset(void*, ModError*) {
    progression::unload();
    reset_runtime_state();
    input::mouse_controls::reset();
    return MOD_OK;
}

struct Installer {
    ModResult (*install)();
    const char* name;
};

constexpr Installer kInstallers[] = {
    {progression::install, "permanent rewards and save state"},
    {progression::growth::install, "shared health and stamina growth"},
    {progression::pause::install, "equipment-menu growth and upgrades"},
    {progression::spring::install, "Ordonna growth redistribution"},
    {economy::rare::install, "rare Hylian currency"},
    {progression::treasures::install, "deliberate relic and exploration rewards"},
    {combat::ward::install, "Magic Armor rechargeable ward"},
    {progression::collections::install, "bug and Poe milestone gifts"},
    {economy::dialogue::install, "economy dialogue with native quest controls"},
    {economy::conversations::install, "character equipment conversations"},
    {resources::ammo::install, "renewable ammunition"},
    {economy::merchants::install, "quest and relic merchants"},
    {healing::wolf::install, "wolf recovery"},
    {healing::snowpeak::install, "Snowpeak ending hearts"},
    {healing::install, "renewable flask"},
    {healing::stones::install, "Sacred Rest Stones"},
    {economy::install, "currency removal"},
    {player::install, "player tick"},
    {combat::damage::install, "damage"},
    {combat::stamina::install, "stamina"},
    {combat::techniques::install, "heavy attacks and guard counters"},
    {combat::stance::install, "hidden enemy stance"},
    {ai::director::install, "shared enemy AI director"},
    {combat::dodge::install, "dodge"},
    {combat::manual_shield::install, "manual shield"},
    {combat::enemies::initialize_enemy_slow_motion, "enemy timing"},
    {combat::enemies::install_boss_hard_mode_hooks, "boss hard mode"},
    {combat::temple_bosses::install, "active temple boss mechanics"},
    {combat::field_elites::install, "Hyrule Field night elite patrols"},
    {movement::sprint::install, "sprint"},
    {movement::responsiveness::install, "turning and pivots"},
    {movement::crawl::install, "crawl speed"},
    {movement::horse::install, "Epona handling"},
    {movement::quality::install, "movement quality"},
    {pacing::diagnostics::install, "Transition diagnostics"},
    {pacing::quality::install, "owned pacing"},
    {pacing::portal_warp::install, "human portal warping and fast Midna exit"},
    {pacing::ordon::install, "veteran Ordon intro streamlining"},
    {pacing::audio_qol::install, "audio friction quality of life"},
    {pacing::tears::install, "Tears of Light"},
    {input::mouse_controls::install, "mouse controls"},
    {hud::install_prompts, "Shared interaction hints"},
    {hud::layout::install, "HUD corner layout"},
    {hud::stamina_bar::install, "stamina bar"},
    {hud::idle_fade::install, "HUD idle fade"},
    {hud::damage_feedback::install, "damage feedback"},
    {items::unrestricted::install, "unrestricted items"},
    {items::spinner_rod::install, "overworld Spinner and Dominion Rod roles"},
    {debug::auto_playtest::install, "opt-in automated live playtest runner"},
    {items::quick_swap::install, "live tunic and loadout quick-swap"},
    {presentation::controller_ui::install, "controller UI"},
    {presentation::compass::install, "compass"},
};

const GameModeDesc kGameMode = {
    .struct_size = sizeof(GameModeDesc),
    .game_mode_id = kGameModeId,
    .full_name = "Definitive Overhaul",
    .save_name = "tp_remaster",
    .user_data = nullptr,
    .on_activated = on_activated,
    .on_deactivated = on_deactivated,
    .on_play = nullptr,
    .on_save_loaded = nullptr,
    .on_new_save = nullptr,
    .on_new_save_select = nullptr,
    .on_game_reset = on_game_reset,
    .on_tick = nullptr,
};

ModResult build_combat_tab(ModContext*, UiWindowHandle, UiElementHandle left, UiElementHandle, void*, ModError*) {
    return tuning::build_group_controls(left, tuning::Group::Combat);
}

ModResult build_movement_tab(ModContext*, UiWindowHandle, UiElementHandle left, UiElementHandle, void*, ModError*) {
    ModResult r = tuning::build_group_controls(left, tuning::Group::Movement);
    if (r == MOD_OK) r = items::unrestricted::build_controls(left);
    return r;
}

ModResult build_pacing_tab(ModContext*, UiWindowHandle, UiElementHandle left, UiElementHandle, void*, ModError*) {
    return tuning::build_group_controls(left, tuning::Group::PacingAndCamera);
}

ModResult build_economy_tab(ModContext*, UiWindowHandle, UiElementHandle left, UiElementHandle, void*, ModError*) {
    ModResult r = progression::medallions::build_controls(left);
    if (r == MOD_OK) r = tuning::build_group_controls(left, tuning::Group::HealingAndEconomy);
    return r;
}

ModResult build_hud_tab(ModContext*, UiWindowHandle, UiElementHandle left, UiElementHandle, void*, ModError*) {
    ModResult r = tuning::build_group_controls(left, tuning::Group::HudAndPresentation);
    if (r == MOD_OK) r = presentation::compass::build_controls(left);
    return r;
}

ModResult build_input_tab(ModContext*, UiWindowHandle, UiElementHandle left, UiElementHandle, void*, ModError*) {
    svc_ui->pane_add_section(mod_ctx, left, "Graphics");
    ModResult r = presentation::texture_packs::build_controls(left);
    if (r == MOD_OK) r = presentation::controller_ui::build_controls(left);
    if (r == MOD_OK) r = tuning::build_group_controls(left, tuning::Group::Debug);
    return r;
}

ModResult build_playtest_tab(ModContext*, UiWindowHandle, UiElementHandle left, UiElementHandle, void*, ModError*) {
    return debug::sandbox::build_controls(left);
}

void on_settings_closed(ModContext*, UiWindowHandle, void*) {
    g_settingsWindow = 0;
}

void open_settings_window(ModContext*, void*) {
    if (g_settingsWindow != 0) {
        return;
    }
    static constexpr UiTabDesc kTabs[] = {
        {sizeof(UiTabDesc), "Combat", build_combat_tab, nullptr, nullptr},
        {sizeof(UiTabDesc), "Movement", build_movement_tab, nullptr, nullptr},
        {sizeof(UiTabDesc), "Pacing", build_pacing_tab, nullptr, nullptr},
        {sizeof(UiTabDesc), "Economy", build_economy_tab, nullptr, nullptr},
        {sizeof(UiTabDesc), "HUD", build_hud_tab, nullptr, nullptr},
        {sizeof(UiTabDesc), "Graphics", build_input_tab, nullptr, nullptr},
        {sizeof(UiTabDesc), "Playtest", build_playtest_tab, nullptr, nullptr},
    };
    UiWindowDesc window = UI_WINDOW_DESC_INIT;
    window.tabs = kTabs;
    window.tab_count = sizeof(kTabs) / sizeof(kTabs[0]);
    window.on_closed = on_settings_closed;
    if (svc_ui->window_push(mod_ctx, &window, &g_settingsWindow) != MOD_OK) {
        g_settingsWindow = 0;
    }
}

ModResult build_panel(ModContext*, UiElementHandle panel, void*, ModError*) {
    svc_ui->pane_add_section(mod_ctx, panel, "Definitive Overhaul");
    svc_ui->pane_add_text(mod_ctx, panel, "", &g_statusText);

    UiControlDesc openBtn = UI_CONTROL_DESC_INIT;
    openBtn.kind = UI_CONTROL_BUTTON;
    openBtn.label = "Open Overhaul Settings...";
    openBtn.help_rml = "Opens the categorized Definitive Overhaul settings window (also available from the Overhaul tab in the top menu bar).";
    openBtn.on_pressed = open_settings_window;
    if (ModResult result = svc_ui->pane_add_control(mod_ctx, panel, &openBtn, nullptr); result != MOD_OK) {
        return result;
    }

    svc_ui->pane_add_section(mod_ctx, panel, "Graphics");
    if (ModResult result = presentation::texture_packs::build_controls(panel); result != MOD_OK) {
        return result;
    }

    ModResult result = healing::build_controls(panel);
    if (result == MOD_OK) result = progression::medallions::build_controls(panel);
    if (result == MOD_OK) result = economy::merchants::build_controls(panel);
    if (result == MOD_OK) result = tuning::build_quick_toggles(panel);
    return result;
}

ModResult update_panel(ModContext*, void*, ModError*) {
    std::string status;
    if (g_active) {
        const combat::stamina::State st = combat::stamina::state();
        status = fmt::format("Game mode active. Difficulty tier: {} (x{:.2f}), dungeons cleared: {}. "
                             "Stamina {:.0f}/{:.0f}{}",
            difficulty::tier_name(), difficulty::multiplier(), difficulty::dungeons_cleared(), st.current,
            st.maximum, st.exhausted ? " (exhausted)" : "");
    } else {
        status = "Inactive. Choose 'Definitive Overhaul' as game mode on the title screen.";
    }
    healing::refresh_panel();
    economy::merchants::refresh_panel();
    return svc_ui->elem_set_text(mod_ctx, g_statusText, status.c_str());
}

}  // namespace

bool is_active() {
    return g_active;
}

void open_settings_for_playtest() {
    open_settings_window(mod_ctx, nullptr);
}

void close_settings_for_playtest() {
    if (g_settingsWindow != 0) {
        svc_ui->window_close(mod_ctx, g_settingsWindow);
        g_settingsWindow = 0;
    }
}

}  // namespace remaster

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError* error) {
    using namespace remaster;
    if (ModResult result = tuning::register_vars(); result != MOD_OK) {
        return mods::set_error(error, result, "failed to register config vars");
    }

    UiModsPanelDesc panel = UI_MODS_PANEL_DESC_INIT;
    panel.build = build_panel;
    panel.update = update_panel;
    if (ModResult result = svc_ui->register_mods_panel(mod_ctx, &panel); result != MOD_OK) {
        return mods::set_error(error, result, "failed to register mods panel");
    }

    UiMenuTabDesc menuTab = UI_MENU_TAB_DESC_INIT;
    menuTab.label = "Overhaul";
    menuTab.on_selected = open_settings_window;
    svc_ui->register_menu_tab(mod_ctx, &menuTab, &g_menuTab);

    for (const Installer& installer : kInstallers) {
        if (ModResult result = installer.install(); result != MOD_OK) {
            return mods::set_error(error, result, fmt::format("failed to install {} hooks", installer.name).c_str());
        }
    }

    if (ModResult result = svc_game_mode->register_game_mode(mod_ctx, &kGameMode); result != MOD_OK) {
        return mods::set_error(error, result, "failed to register game mode");
    }
    if (const char* autoPt = std::getenv("TP_REMASTER_AUTO_PLAYTEST");
        autoPt != nullptr && std::strcmp(autoPt, "1") == 0) {
        on_activated(nullptr, nullptr);
    }
    // After a hot-reload from the Mods window while already in a loaded save stage, recover state.
    bool active = false;
    if (!g_active && svc_game_mode->is_active(mod_ctx, kGameModeId, &active) == MOD_OK) {
        g_active = active;
        const char* stage = dComIfGp_getStartStageName();
        if (active && stage != nullptr && stage[0] != '\0' && std::strcmp(stage, "F_SP102") != 0) {
            progression::load();
        }
    }

    mods::log::info("TP Definitive Overhaul loaded");
    return MOD_OK;
}

MOD_EXPORT ModResult mod_update(ModError*) {
    if (!remaster::is_active()) {
        return MOD_OK;
    }
    remaster::debug::auto_playtest::tick_frame();
    remaster::progression::spring::tick();
    remaster::economy::rare::tick();
    remaster::progression::collections::tick();
    remaster::progression::treasures::tick();
    remaster::economy::conversations::tick();
    return MOD_OK;
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
    // Hooks, config vars, UI and the game mode registration are released by the loader.
    remaster::g_active = false;
    remaster::progression::unload();
    remaster::reset_runtime_state();
    remaster::healing::stones::shutdown();
    remaster::input::mouse_controls::reset();
    remaster::presentation::controller_ui::shutdown();
    remaster::presentation::compass::shutdown();
    remaster::items::unrestricted::shutdown();
    remaster::hud::release_ui_font();
    return MOD_OK;
}

}
