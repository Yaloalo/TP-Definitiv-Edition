#pragma once

#include <cstdint>

#include "mods/api.h"
#include "mods/svc/ui.h"

// Player-tunable balance values. Each value is a ConfigService var (persisted in Dusklight's
// config.json as mod.dev_yaloalo_tp__remaster.<name>) and is cached here so hot paths never
// call into the host. Stamina amounts are in points; a full bar is staminaMax points.
namespace remaster::tuning {

enum class Group : uint8_t {
    Combat,
    Movement,
    PacingAndCamera,
    HealingAndEconomy,
    HudAndPresentation,
    Debug,
};

struct Values {
    // --- Damage ---
    int64_t enemyDamagePercent = 200;
    int64_t postHitInvincibilityPercent = 40;
    bool difficultyCurve = true;

    // --- Stamina ---
    bool staminaEnabled = true;
    int64_t staminaMax = 100;
    int64_t staminaRegenPerSecond = 40;
    int64_t staminaRegenDelayMs = 600;
    int64_t exhaustionRecoverPercent = 30;
    int64_t costRoll = 20;
    int64_t costSidestep = 15;  // also backflip & wolf dodge
    int64_t costSwing = 12;
    int64_t costSpin = 30;
    int64_t costTechnique = 25;  // jump attack, helm splitter, back slice, ending blow
    int64_t costShieldAttack = 15;

    // --- Movement ---
    bool sprintEnabled = true;
    int64_t sprintSpeedPercent = 100;  // 100 % = Roll-and-Sprint's tuned sprint speed
    int64_t sprintCostPerSecond = 20;
    int64_t climbCostPerSecond = 6;
    int64_t swimDashCostPerSecond = 15;
    bool fastClimbing = true;
    bool noMissClimbing = true;
    bool quickTransform = true;
    bool indoorFullSpeed = true;
    bool fastIronBoots = true;
    bool humanTurning = true, wolfTurning = true, quickPivots = true;
    int64_t humanTurnSpeedPercent = 200, wolfTurnSpeedPercent = 200;
    bool fastCrawling = true;
    int64_t crawlSpeedPercent = 175;
    bool horseHandling = true;
    bool fastHorseMount = true;
    int64_t horseTurnSpeedPercent = 150, horseAccelerationPercent = 140, horseBrakingPercent = 150;
    int64_t hudPromptScalePercent = 100;
    bool idleHudFade = true;
    int64_t hudIdleDelayMs = 5000, hudFadeDurationMs = 800, hudIdleOpacityPercent = 0;
    bool damageFeedback = true;
    int64_t damageFeedbackOpacityPercent = 25, damageFeedbackDurationMs = 500;

    // Pacing features are implemented here; no host preset enables them.
    bool instantText = true;
    bool fastTransitions = true;
    bool instantSaves = true;
    bool fastTears = true;
    bool skipRupeeCutscenes = true;
    bool noRupeeReturns = true;
    bool humanPortalWarp = true;
    bool fastMidnaExit = true;
    bool eightTearVessels = true;
    bool streamlinedOrdon = true;
    bool noLowHealthBeep = true;
    bool protectMidnasLament = true;

    bool aimingReticle = true;
    bool mouseAim = true;
    bool mouseCamera = true;
    bool invertMouseY = false;
    int64_t mouseAimSensitivityPercent = 100;
    int64_t mouseCameraSensitivityPercent = 100;

    // --- Dodge ---
    int64_t dodgeInvincibilityTicks = 8;

    // --- Combat depth ---
    bool manualShield = true;
    bool combatTechniques = true;
    bool hiddenStance = true;
    bool bossDuels = true;
    bool activeTempleBosses = true;
    bool wolfCombatOverhaul = true;
    bool hyruleFieldNightElites = true;
    bool combatItemRoles = true;
    bool armorRoles = true;
    int64_t bokoblinStance = 55, lizalfosStance = 65, dynalfosStance = 85, darknutStance = 100;
    int64_t stalfosStance = 70, chilfosStance = 75, aeralfosStance = 85, redeadStance = 95;
    int64_t ganondorfStance = 120, zantStance = 95, kingBulblinStance = 110, deathSwordStance = 95;
    int64_t parryWindowTicks = 6;
    int64_t heavyControllerButton = 9; // SDL3: Xbox LB=9, RB=10, L3=7, R3=8
    int64_t costHeavy = 28, costGuardCounter = 25, costBlock = 18, costGreatSpin = 40;
    bool sharedEnemyAi = true;
    int64_t maxSimultaneousAttackers = 2;
    int64_t aiHealReactionMs = 450;
    bool enemyHardMode = true;
    bool bossHardMode = true;

    bool unrestrictedItems = true;
    bool quickSwapLoadout = true;
    bool overworldSpinner = true;
    bool dominionRodStagger = true;
    bool controllerUi = true;
    bool compassMirrorMode = false;

    // Renewable healing and permanent exploration rewards.
    bool flaskEnabled = true;
    bool removeHeartDrops = true;
    bool removeCurrency = true;
    int64_t flaskStartingCharges = 3;
    int64_t flaskMaximumCharges = 8;
    int64_t flaskHealingHearts = 3;
    bool restStones = true;
    int64_t restNoHitDelayMs = 10000, restChannelMs = 3000;
    bool passiveFlaskRecovery = true;
    int64_t passiveFlaskDelayMs = 90000, passiveFlaskRestMs = 30000;

    int64_t wolfHealingWindupMs = 2000;
    bool ammoRecharge = true;
    bool removeConsumableDrops = true;
    int64_t arrowRechargeDelayMs = 12000, arrowRechargeIntervalMs = 4000;
    int64_t seedRechargeDelayMs = 10000, seedRechargeIntervalMs = 3000;
    int64_t bombRechargeDelayMs = 20000, bombRechargeIntervalMs = 12000;
    int64_t waterBombRechargeDelayMs = 25000, waterBombRechargeIntervalMs = 15000;
    int64_t bomblingRechargeDelayMs = 25000, bomblingRechargeIntervalMs = 18000;
    int64_t oilRechargeDelayMs = 10000, oilRechargeIntervalMs = 3000;
    int64_t baitRechargeDelayMs = 15000, baitRechargeIntervalMs = 10000;
    bool merchantRewards = true;
    bool economyDialogue = true;
    bool magicWard = true;
    bool relicMedallions = true;
    int64_t wardRecoveryDelayMs = 12000, wardRecoveryIntervalMs = 6000;

    // --- Debug ---
    bool debugLog = false;
};

// Current values. Updated on config changes; read freely from the game thread.
const Values& get();

// Registers the config vars. Call once from mod_initialize.
ModResult register_vars();

// Adds all controls (or a specific category group) to a UI pane.
ModResult build_controls(UiElementHandle pane);
ModResult build_group_controls(UiElementHandle pane, Group group);
ModResult build_quick_toggles(UiElementHandle pane);

}  // namespace remaster::tuning
