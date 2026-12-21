#include "core/tuning.hpp"

#include "services.hpp"
#include <algorithm>
#include <cstring>

namespace remaster::tuning {
namespace {

Values g_values;
ConfigVarHandle g_hudSchemaHandle = 0;

// One entry per config var, in panel order. Exactly one of intTarget/boolTarget is set.
// Every control uses Dusklight's native UiControlDesc widgets (TOGGLE / NUMBER / DROPDOWN),
// ensuring full gamepad D-pad/stick navigation, keyboard input, modified indicators, and
// identical styling in both prelaunch and in-game F1 windows.
struct VarSpec {
    Group group;
    const char* section;
    const char* name;
    const char* label;
    int64_t* intTarget;
    bool* boolTarget;
    int64_t min, max, step;
    const char* suffix;
    ConfigVarHandle handle = 0;
    bool quickToggle = false;
    bool heavyDropdown = false;
};

#define INT_VAR(grp, section, field, label, min, max, step, suffix) \
    {Group::grp, section, #field, label, &g_values.field, nullptr, min, max, step, suffix, 0, false, false}
#define SLIDER_VAR(grp, section, field, label, min) \
    {Group::grp, section, #field, label, &g_values.field, nullptr, min, 60000, 100, " ms", 0, false, false}
#define LONG_SLIDER_VAR(grp, section, field, label, min) \
    {Group::grp, section, #field, label, &g_values.field, nullptr, min, 300000, 1000, " ms", 0, false, false}
#define PERCENT_SLIDER(grp, section, field, label, min, max, step) \
    {Group::grp, section, #field, label, &g_values.field, nullptr, min, max, step, "%", 0, false, false}
#define BOOL_VAR(grp, section, field, label) \
    {Group::grp, section, #field, label, nullptr, &g_values.field, 0, 0, 0, nullptr, 0, false, false}
#define QUICK_BOOL_VAR(grp, section, field, label) \
    {Group::grp, section, #field, label, nullptr, &g_values.field, 0, 0, 0, nullptr, 0, true, false}

VarSpec g_specs[] = {
    // --- Combat ---
    INT_VAR(Combat, "Damage & Difficulty", enemyDamagePercent, "Enemy damage", 25, 1000, 25, "%"),
    INT_VAR(Combat, nullptr, postHitInvincibilityPercent, "Post-hit invincibility", 0, 100, 10, "%"),
    QUICK_BOOL_VAR(Combat, nullptr, difficultyCurve, "Progressive difficulty curve"),
    INT_VAR(Combat, "Dodge", dodgeInvincibilityTicks, "Dodge invincibility", 0, 30, 1, " ticks"),

    QUICK_BOOL_VAR(Combat, "Stamina", staminaEnabled, "Stamina system"),
    INT_VAR(Combat, nullptr, staminaMax, "Base maximum stamina", 25, 500, 5, nullptr),
    INT_VAR(Combat, nullptr, staminaRegenPerSecond, "Regeneration per second", 5, 200, 5, nullptr),
    INT_VAR(Combat, nullptr, staminaRegenDelayMs, "Regeneration delay", 0, 3000, 100, " ms"),
    INT_VAR(Combat, nullptr, exhaustionRecoverPercent, "Exhaustion recovery threshold", 0, 100, 5, "%"),
    INT_VAR(Combat, nullptr, costRoll, "Cost: roll", 0, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costSidestep, "Cost: sidestep / backflip", 0, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costSwing, "Cost: sword swing", 0, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costSpin, "Cost: spin attack", 0, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costTechnique, "Cost: jump / hidden skills", 0, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costShieldAttack, "Cost: shield attack", 0, 100, 1, nullptr),

    QUICK_BOOL_VAR(Combat, "Combat Techniques & Stance", manualShield, "Manual shield (hold R; R + B parry/bash)"),
    QUICK_BOOL_VAR(Combat, nullptr, combatTechniques, "Heavy attacks, guard counters & Great Spin"),
    QUICK_BOOL_VAR(Combat, nullptr, hiddenStance, "Hidden enemy stance & timed parries"),
    QUICK_BOOL_VAR(Combat, nullptr, bossDuels, "Signature boss posture & parry duels (Ganondorf, Zant, Bulblin, Death Sword)"),
    QUICK_BOOL_VAR(Combat, nullptr, activeTempleBosses, "Active Temple Boss mechanics (Spinner Stallord, Morpheel, Blizzeta, Armogohma, Argorok)"),
    QUICK_BOOL_VAR(Combat, nullptr, wolfCombatOverhaul, "Wolf posture pressure, lunge counters & Twilight Flash (R + Y)"),
    QUICK_BOOL_VAR(Combat, nullptr, hyruleFieldNightElites, "Hyrule Field night elite ambush patrols"),
    QUICK_BOOL_VAR(Combat, nullptr, combatItemRoles, "Combat item posture & armor-breaking roles"),
    QUICK_BOOL_VAR(Combat, nullptr, armorRoles, "Distinct Hero, Zora & Magic Armor roles"),
    INT_VAR(Combat, nullptr, bokoblinStance, "Sturdy Bokoblin stance", 25, 150, 5, nullptr),
    INT_VAR(Combat, nullptr, lizalfosStance, "Lizalfos stance", 25, 180, 5, nullptr),
    INT_VAR(Combat, nullptr, dynalfosStance, "Dynalfos stance", 30, 220, 5, nullptr),
    INT_VAR(Combat, nullptr, darknutStance, "Darknut stance", 40, 250, 5, nullptr),
    INT_VAR(Combat, nullptr, stalfosStance, "Stalfos stance", 30, 200, 5, nullptr),
    INT_VAR(Combat, nullptr, chilfosStance, "Chilfos stance", 30, 200, 5, nullptr),
    INT_VAR(Combat, nullptr, aeralfosStance, "Aeralfos stance", 35, 220, 5, nullptr),
    INT_VAR(Combat, nullptr, redeadStance, "ReDead Knight stance", 40, 240, 5, nullptr),
    INT_VAR(Combat, nullptr, ganondorfStance, "Sword Ganondorf duel stance", 60, 300, 5, nullptr),
    INT_VAR(Combat, nullptr, zantStance, "Final Zant duel stance", 50, 260, 5, nullptr),
    INT_VAR(Combat, nullptr, kingBulblinStance, "King Bulblin duel stance", 50, 280, 5, nullptr),
    INT_VAR(Combat, nullptr, deathSwordStance, "Death Sword duel stance", 50, 260, 5, nullptr),
    INT_VAR(Combat, nullptr, parryWindowTicks, "Timed parry window", 2, 12, 1, " ticks"),
    {Group::Combat, nullptr, "heavyControllerButton", "Heavy / Guard Counter button", &g_values.heavyControllerButton, nullptr, 7, 10, 1, nullptr, 0, false, true},
    INT_VAR(Combat, nullptr, costHeavy, "Cost: heavy attack", 1, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costGuardCounter, "Cost: guard counter", 1, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costBlock, "Cost: blocked impact", 1, 100, 1, nullptr),
    INT_VAR(Combat, nullptr, costGreatSpin, "Cost: Great Spin", 1, 100, 1, nullptr),
    QUICK_BOOL_VAR(Combat, "Enemy & Boss AI", sharedEnemyAi, "Shared Enemy AI Director (group roles & heal punish)"),
    INT_VAR(Combat, nullptr, maxSimultaneousAttackers, "Max simultaneous attackers", 1, 4, 1, nullptr),
    INT_VAR(Combat, nullptr, aiHealReactionMs, "AI heal punish reaction delay", 200, 1500, 50, " ms"),
    QUICK_BOOL_VAR(Combat, nullptr, enemyHardMode, "Enemy Hard Mode"),
    QUICK_BOOL_VAR(Combat, nullptr, bossHardMode, "Boss Hard Mode"),

    // --- Movement ---
    QUICK_BOOL_VAR(Movement, "Sprint & Traversal", sprintEnabled, "Sprint (hold A after roll / wolf dash)"),
    INT_VAR(Movement, nullptr, sprintSpeedPercent, "Sprint speed", 80, 200, 5, "%"),
    INT_VAR(Movement, nullptr, sprintCostPerSecond, "Sprint stamina per second", 0, 100, 1, nullptr),
    INT_VAR(Movement, nullptr, climbCostPerSecond, "Climbing stamina per second", 0, 100, 1, nullptr),
    INT_VAR(Movement, nullptr, swimDashCostPerSecond, "Fast swim stamina per second", 0, 100, 1, nullptr),
    BOOL_VAR(Movement, nullptr, fastClimbing, "Faster climbing and ladders"),
    BOOL_VAR(Movement, nullptr, noMissClimbing, "Remove climbing slip animations"),
    BOOL_VAR(Movement, nullptr, quickTransform, "Quick transform (after Master Sword)"),
    QUICK_BOOL_VAR(Movement, nullptr, indoorFullSpeed, "Full-speed movement in houses & shops"),
    QUICK_BOOL_VAR(Movement, nullptr, fastIronBoots, "Fast Iron Boots movement & equip"),

    BOOL_VAR(Movement, "Turning & Crawling", humanTurning, "Responsive human turning"),
    PERCENT_SLIDER(Movement, nullptr, humanTurnSpeedPercent, "Human turn speed", 100, 500, 25),
    BOOL_VAR(Movement, nullptr, wolfTurning, "Responsive Wolf turning"),
    PERCENT_SLIDER(Movement, nullptr, wolfTurnSpeedPercent, "Wolf turn speed", 100, 500, 25),
    BOOL_VAR(Movement, nullptr, quickPivots, "Quick pivots on direction reversal"),
    BOOL_VAR(Movement, nullptr, fastCrawling, "Faster human & Wolf crawling"),
    PERCENT_SLIDER(Movement, nullptr, crawlSpeedPercent, "Crawl speed", 50, 250, 5),

    BOOL_VAR(Movement, "Epona", horseHandling, "Responsive Epona handling"),
    BOOL_VAR(Movement, nullptr, fastHorseMount, "Faster Epona mount & dismount"),
    PERCENT_SLIDER(Movement, nullptr, horseTurnSpeedPercent, "Epona steering", 100, 300, 5),
    PERCENT_SLIDER(Movement, nullptr, horseAccelerationPercent, "Epona acceleration", 100, 300, 5),
    PERCENT_SLIDER(Movement, nullptr, horseBrakingPercent, "Epona braking", 100, 300, 5),

    // --- Pacing & Camera ---
    QUICK_BOOL_VAR(PacingAndCamera, "Pacing", fastTransitions, "Faster scene transitions"),
    BOOL_VAR(PacingAndCamera, nullptr, instantText, "Hold B for instant dialogue text"),
    BOOL_VAR(PacingAndCamera, nullptr, instantSaves, "Instant save & memory card prompts"),
    BOOL_VAR(PacingAndCamera, nullptr, fastTears, "Faster Tears of Light collection"),
    QUICK_BOOL_VAR(PacingAndCamera, nullptr, eightTearVessels, "8 Tears of Light per Vessel (instead of 16)"),
    QUICK_BOOL_VAR(PacingAndCamera, nullptr, streamlinedOrdon, "Veteran Ordon pacing (fewer goats, 1 fish, fast drills)"),
    BOOL_VAR(PacingAndCamera, nullptr, skipRupeeCutscenes, "Skip rupee pickup explanations"),
    BOOL_VAR(PacingAndCamera, nullptr, noRupeeReturns, "Never return rupees to chests"),
    QUICK_BOOL_VAR(PacingAndCamera, nullptr, humanPortalWarp, "Human portal warping (after Master Sword)"),
    BOOL_VAR(PacingAndCamera, nullptr, fastMidnaExit, "Faster Midna talk appear & exit"),
    BOOL_VAR(PacingAndCamera, "Audio Friction", noLowHealthBeep, "Silence continuous low-health beep"),
    BOOL_VAR(PacingAndCamera, nullptr, protectMidnasLament, "Never interrupt Midna's Lament with battle BGM"),
    QUICK_BOOL_VAR(PacingAndCamera, "Items", unrestrictedItems, "Unrestricted Items"),
    QUICK_BOOL_VAR(PacingAndCamera, nullptr, quickSwapLoadout, "In-fight L + D-Pad Tunic & X/Y quick-swap"),
    QUICK_BOOL_VAR(PacingAndCamera, nullptr, overworldSpinner, "Overworld Spinner cruise & stamina boost"),
    BOOL_VAR(PacingAndCamera, nullptr, dominionRodStagger, "Dominion Rod arcane staff stagger"),

    BOOL_VAR(PacingAndCamera, "Camera & Aiming", aimingReticle, "Bow and slingshot reticle"),
    BOOL_VAR(PacingAndCamera, nullptr, mouseAim, "Mouse / touchpad aiming"),
    BOOL_VAR(PacingAndCamera, nullptr, mouseCamera, "Mouse / touchpad camera"),
    BOOL_VAR(PacingAndCamera, nullptr, invertMouseY, "Invert vertical mouse axis"),
    INT_VAR(PacingAndCamera, nullptr, mouseAimSensitivityPercent, "Mouse aim sensitivity", 10, 300, 10, "%"),
    INT_VAR(PacingAndCamera, nullptr, mouseCameraSensitivityPercent, "Mouse camera sensitivity", 10, 300, 10, "%"),

    // --- Healing & Economy ---
    QUICK_BOOL_VAR(HealingAndEconomy, "Sacred Flask & Economy", flaskEnabled, "Sacred Flask (renewable healing)"),
    BOOL_VAR(HealingAndEconomy, nullptr, removeHeartDrops, "Remove disposable heart drops"),
    QUICK_BOOL_VAR(HealingAndEconomy, nullptr, removeCurrency, "Overhauled rare-treasure economy"),
    INT_VAR(HealingAndEconomy, nullptr, flaskStartingCharges, "Starting flask charges", 1, 8, 1, nullptr),
    INT_VAR(HealingAndEconomy, nullptr, flaskMaximumCharges, "Maximum flask charges", 1, 12, 1, nullptr),
    INT_VAR(HealingAndEconomy, nullptr, flaskHealingHearts, "Base healing per charge", 1, 10, 1, " hearts"),
    SLIDER_VAR(HealingAndEconomy, nullptr, wolfHealingWindupMs, "Wolf recovery windup (R + X)", 500),

    BOOL_VAR(HealingAndEconomy, "Sacred Rest Stones", restStones, "Visible refill stones (hold L + R)"),
    SLIDER_VAR(HealingAndEconomy, nullptr, restNoHitDelayMs, "No-damage delay before resting", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, restChannelMs, "Rest channel duration", 500),
    BOOL_VAR(HealingAndEconomy, "Emergency Recovery", passiveFlaskRecovery, "Overworld 1-charge emergency recovery"),
    LONG_SLIDER_VAR(HealingAndEconomy, nullptr, passiveFlaskDelayMs, "Safe overworld delay", 10000),
    LONG_SLIDER_VAR(HealingAndEconomy, nullptr, passiveFlaskRestMs, "Stillness duration", 5000),

    BOOL_VAR(HealingAndEconomy, "Magic Armor & Merchants", magicWard, "Rechargeable Magic Armor ward"),
    QUICK_BOOL_VAR(HealingAndEconomy, nullptr, relicMedallions, "Relic Medallions (equip up to 2 at Sacred Rest Stones)"),
    SLIDER_VAR(HealingAndEconomy, nullptr, wardRecoveryDelayMs, "Ward recovery delay", 1000),
    SLIDER_VAR(HealingAndEconomy, nullptr, wardRecoveryIntervalMs, "Time per ward charge", 1000),
    BOOL_VAR(HealingAndEconomy, nullptr, economyDialogue, "Rewritten merchant & donation dialogue"),
    BOOL_VAR(HealingAndEconomy, nullptr, merchantRewards, "Quest equipment & relic upgrades"),

    BOOL_VAR(HealingAndEconomy, "Supply Regeneration", ammoRecharge, "Regenerate owned supplies"),
    BOOL_VAR(HealingAndEconomy, nullptr, removeConsumableDrops, "Remove disposable ammo drops"),
    SLIDER_VAR(HealingAndEconomy, "Arrows", arrowRechargeDelayMs, "No-hit delay", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, arrowRechargeIntervalMs, "Refill interval", 100),
    SLIDER_VAR(HealingAndEconomy, "Slingshot Seeds", seedRechargeDelayMs, "No-hit delay", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, seedRechargeIntervalMs, "Refill interval", 100),
    SLIDER_VAR(HealingAndEconomy, "Regular Bombs", bombRechargeDelayMs, "No-hit delay", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, bombRechargeIntervalMs, "Refill interval", 100),
    SLIDER_VAR(HealingAndEconomy, "Water Bombs", waterBombRechargeDelayMs, "No-hit delay", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, waterBombRechargeIntervalMs, "Refill interval", 100),
    SLIDER_VAR(HealingAndEconomy, "Bomblings", bomblingRechargeDelayMs, "No-hit delay", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, bomblingRechargeIntervalMs, "Refill interval", 100),
    SLIDER_VAR(HealingAndEconomy, "Lantern Oil (1% / tick)", oilRechargeDelayMs, "No-hit delay", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, oilRechargeIntervalMs, "Refill interval", 100),
    SLIDER_VAR(HealingAndEconomy, "Bee Bait", baitRechargeDelayMs, "No-hit delay", 0),
    SLIDER_VAR(HealingAndEconomy, nullptr, baitRechargeIntervalMs, "Refill interval", 100),

    // --- HUD & Presentation ---
    QUICK_BOOL_VAR(HudAndPresentation, "HUD & Controller Prompts", controllerUi, "Modern Controller UI"),
    PERCENT_SLIDER(HudAndPresentation, nullptr, hudPromptScalePercent, "HUD cluster scale", 50, 100, 5),
    BOOL_VAR(HudAndPresentation, nullptr, compassMirrorMode, "Mirror compass orientation"),
    BOOL_VAR(HudAndPresentation, "Idle HUD Fade", idleHudFade, "Fade HUD while safely idle"),
    SLIDER_VAR(HudAndPresentation, nullptr, hudIdleDelayMs, "Idle delay before fade", 500),
    SLIDER_VAR(HudAndPresentation, nullptr, hudFadeDurationMs, "Fade duration", 100),
    PERCENT_SLIDER(HudAndPresentation, nullptr, hudIdleOpacityPercent, "Idle minimum opacity", 0, 75, 5),
    BOOL_VAR(HudAndPresentation, "Damage Feedback", damageFeedback, "Red screen-edge damage pulse"),
    PERCENT_SLIDER(HudAndPresentation, nullptr, damageFeedbackOpacityPercent, "Damage pulse opacity", 0, 60, 5),
    SLIDER_VAR(HudAndPresentation, nullptr, damageFeedbackDurationMs, "Damage pulse duration", 100),

    // --- Debug ---
    BOOL_VAR(Debug, "Diagnostics", debugLog, "Log damage and stamina events"),
};

#undef QUICK_BOOL_VAR
#undef SLIDER_VAR
#undef LONG_SLIDER_VAR
#undef PERCENT_SLIDER
#undef INT_VAR
#undef BOOL_VAR

void on_changed(ModContext*, ConfigVarHandle, const ConfigVarValue* value, const ConfigVarValue*, void* userData) {
    auto* spec = static_cast<VarSpec*>(userData);
    if (spec->intTarget != nullptr) {
        *spec->intTarget = value->int_value;
    } else {
        *spec->boolTarget = value->bool_value;
    }
}

void heavy_dropdown_get(ModContext*, void* userData, UiControlValue* out) {
    auto* spec = static_cast<VarSpec*>(userData);
    out->int_value = std::clamp<int64_t>(*spec->intTarget - 7, 0, 3);
}

void heavy_dropdown_set(ModContext*, void* userData, const UiControlValue* val) {
    auto* spec = static_cast<VarSpec*>(userData);
    const int64_t mapped = std::clamp<int64_t>(val->int_value, 0, 3) + 7;
    if (svc_config && spec->handle) svc_config->set_int(mod_ctx, spec->handle, mapped);
    else *spec->intTarget = mapped;
}

ModResult add_spec_control(UiElementHandle pane, VarSpec& spec, bool emitSection) {
    if (emitSection && spec.section != nullptr) {
        if (ModResult result = svc_ui->pane_add_section(mod_ctx, pane, spec.section); result != MOD_OK) {
            return result;
        }
    }
    UiControlDesc control = UI_CONTROL_DESC_INIT;
    control.label = spec.label;
    if (spec.heavyDropdown) {
        static const char* const kHeavyButtons[] = {
            "L3 (Left Stick Click)",
            "R3 (Right Stick Click)",
            "LB / L1 (Default)",
            "RB / R1",
        };
        control.kind = UI_CONTROL_DROPDOWN;
        control.binding = UI_BINDING_CALLBACKS;
        control.user_data = &spec;
        control.get = heavy_dropdown_get;
        control.set = heavy_dropdown_set;
        control.options = kHeavyButtons;
        control.option_count = 4;
        control.help_rml = "Controller button for committed Heavy Attacks and Guard Counters (Keyboard: F or Middle Mouse). Must not conflict with an existing native GameCube binding.";
        return svc_ui->pane_add_control(mod_ctx, pane, &control, nullptr);
    }
    control.binding = UI_BINDING_CONFIG_VAR;
    control.config_var = spec.handle;
    if (spec.intTarget != nullptr) {
        control.kind = UI_CONTROL_NUMBER;
        control.min = spec.min;
        control.max = spec.max;
        control.step = spec.step;
        control.suffix = spec.suffix;
    } else {
        control.kind = UI_CONTROL_TOGGLE;
    }
    return svc_ui->pane_add_control(mod_ctx, pane, &control, nullptr);
}

}  // namespace

const Values& get() {
    return g_values;
}

ModResult register_vars() {
    for (VarSpec& spec : g_specs) {
        ConfigVarDesc desc = CONFIG_VAR_DESC_INIT;
        desc.name = spec.name;
        if (spec.intTarget != nullptr) {
            desc.type = CONFIG_VAR_INT;
            desc.default_int = *spec.intTarget;
        } else {
            desc.type = CONFIG_VAR_BOOL;
            desc.default_bool = *spec.boolTarget;
        }
        ModResult result = svc_config->register_var(mod_ctx, &desc, &spec.handle);
        if (result != MOD_OK) {
            return result;
        }
        if (spec.intTarget != nullptr) {
            svc_config->get_int(mod_ctx, spec.handle, spec.intTarget);
        } else {
            svc_config->get_bool(mod_ctx, spec.handle, spec.boolTarget);
        }
        result = svc_config->subscribe(mod_ctx, spec.handle, on_changed, &spec, nullptr);
        if (result != MOD_OK) {
            return result;
        }
    }
    // One-time migration: recover un-shrunk 100% HUD cluster scale for configs that persisted the old 75% default.
    ConfigVarDesc schemaDesc = CONFIG_VAR_DESC_INIT;
    schemaDesc.name = "hudLayoutSchemaVersion";
    schemaDesc.type = CONFIG_VAR_INT;
    schemaDesc.default_int = 0;
    if (svc_config->register_var(mod_ctx, &schemaDesc, &g_hudSchemaHandle) == MOD_OK) {
        int64_t schema = 0;
        if (svc_config->get_int(mod_ctx, g_hudSchemaHandle, &schema) == MOD_OK && schema < 2) {
            for (VarSpec& spec : g_specs) {
                if (std::strcmp(spec.name, "hudPromptScalePercent") == 0 && *spec.intTarget == 75) {
                    svc_config->set_int(mod_ctx, spec.handle, 100);
                    *spec.intTarget = 100;
                }
            }
            svc_config->set_int(mod_ctx, g_hudSchemaHandle, 2);
        }
    }
    return MOD_OK;
}

ModResult build_controls(UiElementHandle pane) {
    for (VarSpec& spec : g_specs) {
        if (ModResult r = add_spec_control(pane, spec, true); r != MOD_OK) return r;
    }
    return MOD_OK;
}

ModResult build_group_controls(UiElementHandle pane, Group group) {
    for (VarSpec& spec : g_specs) {
        if (spec.group != group) continue;
        if (ModResult r = add_spec_control(pane, spec, true); r != MOD_OK) return r;
    }
    return MOD_OK;
}

ModResult build_quick_toggles(UiElementHandle pane) {
    if (ModResult r = svc_ui->pane_add_section(mod_ctx, pane, "Core Modules"); r != MOD_OK) return r;
    for (VarSpec& spec : g_specs) {
        if (!spec.quickToggle) continue;
        if (ModResult r = add_spec_control(pane, spec, false); r != MOD_OK) return r;
    }
    return MOD_OK;
}

}  // namespace remaster::tuning
