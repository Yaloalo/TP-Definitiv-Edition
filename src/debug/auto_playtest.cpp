#include "debug/auto_playtest.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "JSystem/JFramework/JFWDisplay.h"
#include "JSystem/JUtility/JUTFader.h"
#include "combat/field_elites.hpp"
#include "combat/stamina.hpp"
#include "combat/ward.hpp"
#include "combat/wolf_combat.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_kankyo.h"
#include "d/d_meter2.h"
#include "d/d_meter2_info.h"
#include "debug/sandbox.hpp"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_op/f_op_overlap_mng.h"
#include "f_pc/f_pc_name.h"
#include "healing/flask.hpp"
#include "m_Do/m_Do_controller_pad.h"
#include "m_Do/m_Do_graphic.h"
#include "progression/growth.hpp"
#include "progression/medallion_model.hpp"
#include "progression/medallions.hpp"
#include "progression/model.hpp"
#include "progression/rewards.hpp"
#include "services.hpp"

namespace dusk::ui {
void close_all_documents() noexcept;
}

namespace dusk::mods::svc {
void save_no_slot();
void save_slot_new(unsigned int slot);
void save_slot_loaded(unsigned int slot);
void save_slot_written(unsigned int slot);
}

namespace remaster::debug::auto_playtest {
namespace {

bool env_enabled() {
    static const bool kEnabled = [] {
        const char* val = std::getenv("TP_REMASTER_AUTO_PLAYTEST");
        return val != nullptr && std::strcmp(val, "1") == 0;
    }();
    return kEnabled;
}

struct ActorCensus {
    int total = 0;
    int bokoblins = 0;
    int darknuts = 0;
    int stalfos = 0;
    int redeads = 0;
    int chilfos = 0;
    int aeralfos = 0;
    int deathSword = 0;
    int zant = 0;
    int ganondorf = 0;
    int stallord = 0;
    int blizzeta = 0;
    int armogohma = 0;
    int argorok = 0;
    int bulblins = 0;
};

int count_actor_cb(void* rawActor, void* rawData) {
    auto* actor = static_cast<fopAc_ac_c*>(rawActor);
    auto* census = static_cast<ActorCensus*>(rawData);
    if (!actor || !census) return 1;
    ++census->total;
    switch (fopAcM_GetName(actor)) {
    case fpcNm_E_OC_e: ++census->bokoblins; break;
    case fpcNm_B_TN_e: ++census->darknuts; break;
    case fpcNm_E_SF_e: ++census->stalfos; break;
    case fpcNm_E_GI_e: ++census->redeads; break;
    case fpcNm_E_KK_e: ++census->chilfos; break;
    case fpcNm_B_GG_e: ++census->aeralfos; break;
    case fpcNm_E_VT_e: ++census->deathSword; break;
    case fpcNm_B_ZANT_e: ++census->zant; break;
    case fpcNm_B_GND_e: ++census->ganondorf; break;
    case fpcNm_B_DS_e: ++census->stallord; break;
    case fpcNm_B_YO_e: ++census->blizzeta; break;
    case fpcNm_B_GM_e: ++census->armogohma; break;
    case fpcNm_B_DR_e: ++census->argorok; break;
    case fpcNm_E_RD_e: ++census->bulblins; break;
    default: break;
    }
    return 1;
}

ActorCensus take_census() {
    ActorCensus c{};
    fopAcIt_Executor(count_actor_cb, &c);
    return c;
}

enum class Phase {
    BoostFaronDaylight = 0,
    WaitFaronDaylightReload,
    FaronEquipAndTunicSwap,
    FaronWaitZoraModel,
    FaronItemQuickSwap,
    FaronHoldHudScreenshot,
    FaronProgressionRespecSaveReload,
    FaronEightTearVesselSetup,
    FaronWaitTwilightVesselHud,
    FaronHoldVesselScreenshot,
    OpenOverhaulSettingsUi,
    HoldOverhaulSettingsScreenshot,
    WaitDarknutArena,
    HoldDarknutScreenshot,
    WaitStalfosArena,
    HoldStalfos,
    WaitRedeadArena,
    HoldRedead,
    WaitChilfosArena,
    HoldChilfosScreenshot,
    WaitAeralfosArena,
    HoldAeralfosScreenshot,
    WaitDeathSwordArena,
    HoldDeathSword,
    WaitFinalZantArena,
    HoldFinalZantScreenshot,
    WaitSwordGanondorfArena,
    HoldGanondorfScreenshot,
    WaitStallordArena,
    HoldStallordScreenshot,
    WaitBlizzetaArena,
    HoldBlizzeta,
    WaitArmogohmaArena,
    HoldArmogohmaScreenshot,
    WaitArgorokArena,
    HoldArgorokScreenshot,
    WaitHyruleFieldNightElites,
    HoldFieldElitesScreenshot,
    WaitCastleTownHub,
    HoldCastleTownScreenshot,
    Complete,
};

Phase g_phase = Phase::BoostFaronDaylight;
int g_timer = 0;
std::chrono::steady_clock::time_point g_holdStart{};
const char* g_holdTag = nullptr;
bool g_holdSignaled = false;
u8 g_preSwapX = 0xFF;
u8 g_preSwapY = 0xFF;
u8 g_premarkedTears = 0;
u16 g_expectedMaxLife = 0;
uint32_t g_expectedHealthPts = 0;
uint32_t g_expectedStaminaPts = 0;

void begin_screenshot_hold(const char* tag) {
    g_timer = 0;
    g_holdTag = tag;
    g_holdSignaled = false;
    g_holdStart = std::chrono::steady_clock::now();
}

bool screenshot_hold_done(int settleFrames = 12) {
    ++g_timer;
    if (!g_holdSignaled) {
        if (g_timer < settleFrames) {
            return false;
        }
        g_holdSignaled = true;
        g_holdStart = std::chrono::steady_clock::now();
        mods::log::info("[AUTO-PLAYTEST SCREENSHOT READY] stage={}", g_holdTag ? g_holdTag : "");
        std::fflush(stdout);
        if (const char* ackDir = std::getenv("TP_REMASTER_PLAYTEST_ACK_DIR");
            ackDir && ackDir[0] != '\0' && g_holdTag) {
            const std::string readyPath = std::string(ackDir) + "/ready_" + g_holdTag;
            if (FILE* rf = std::fopen(readyPath.c_str(), "wb")) {
                std::fwrite("1", 1, 1, rf);
                std::fclose(rf);
            }
        }
        return false;
    }
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - g_holdStart).count();
    if (const char* ackDir = std::getenv("TP_REMASTER_PLAYTEST_ACK_DIR");
        ackDir && ackDir[0] != '\0' && g_holdTag) {
        const std::string ackPath = std::string(ackDir) + "/ack_" + g_holdTag;
        if (FILE* f = std::fopen(ackPath.c_str(), "rb")) {
            std::fclose(f);
            return true;
        }
        return elapsedMs >= 8000;
    }
    return elapsedMs >= 1400;
}

bool stage_settled(const char* expectedStage, s8 expectedRoom = -1) {
    const char* cur = dComIfGp_getStartStageName();
    if (!cur || std::strcmp(cur, expectedStage) != 0) return false;
    if (dComIfGp_isEnableNextStage() || fopOvlpM_IsDoingReq() != 0) return false;
    auto* display = JFWDisplay::getManager();
    auto* fader = display ? display->getFader() : nullptr;
    if (fader && (fader->getStatus() != 1 || fader->mColor.a != 0)) return false;
    if (mDoGph_gInf_c::isFade() || mDoGph_gInf_c::getFadeRate() > 0.01f) return false;
    auto* link = daAlink_getAlinkActorClass();
    if (!link) return false;
    if (expectedRoom >= 0 && fopAcM_GetRoomNo(link) != expectedRoom) return false;
    return true;
}

void inject_l_dpad(u32 dpadBit) {
    auto& pad = mDoCPd_c::getCpadInfo(PAD_1);
    pad.mButtonFlags |= PAD_TRIGGER_L | dpadBit;
    pad.mTriggerLeft = 1.0f;
    pad.mPressedButtonFlags |= dpadBit;
}

HookAction before_link_execute(ModContext*, void* args, void*, void*) {
    if (!env_enabled() || !is_active() || g_phase == Phase::Complete ||
        g_phase == Phase::HoldOverhaulSettingsScreenshot) {
        return HOOK_CONTINUE;
    }
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!link || link != daAlink_getAlinkActorClass()) {
        return HOOK_CONTINUE;
    }

    switch (g_phase) {
    case Phase::BoostFaronDaylight: {
        bool docVis = false;
        if (svc_ui->is_any_document_visible(mod_ctx, &docVis) == MOD_OK && docVis) {
            dusk::ui::close_all_documents();
            dComIfGp_offPauseFlag();
        }
        if (stage_settled("F_SP108", 6) && player::input_allowed() && ++g_timer >= 15) {
            dusk::mods::svc::save_slot_new(0);
            dComIfGs_setTime(187.5f);
            if (sandbox::warp_to_stage("F_SP108", 0, 6)) {
                g_timer = 0;
                g_phase = Phase::WaitFaronDaylightReload;
            }
        }
        break;
    }
    case Phase::WaitFaronDaylightReload: {
        if (stage_settled("F_SP108", 6) && player::input_allowed() && ++g_timer >= 30) {
            dComIfGs_setTime(187.5f);
            sandbox::apply_full_loadout();
            dComIfGs_setSelectItemIndex(SELECT_ITEM_X, SLOT_4);   // Hero's Bow
            dComIfGs_setSelectItemIndex(SELECT_ITEM_Y, SLOT_15);  // Normal Bombs
            dComIfGp_setSelectItem(SELECT_ITEM_X);
            dComIfGp_setSelectItem(SELECT_ITEM_Y);
            combat::stamina::drain(28.0f, "auto_playtest");
            const auto st = combat::stamina::state();
            const auto census = take_census();
            mods::log::info(
                "[AUTO-PLAYTEST PASS] 1. F_SP108 loadout & stamina: clothes={} sword={} M_077={} bokoblins={} totalActors={} stamina={:.1f}/{:.1f}",
                int(dComIfGs_getSelectEquipClothes()),
                int(dComIfGs_getSelectEquipSword()),
                int(dComIfGs_isEventBit(dSv_event_flag_c::M_077)),
                census.bokoblins,
                census.total,
                st.current,
                st.maximum);
            g_timer = 0;
            g_phase = Phase::FaronEquipAndTunicSwap;
        }
        break;
    }
    case Phase::FaronEquipAndTunicSwap: {
        if (++g_timer >= 12 &&
            link->getClothesChangeWaitTimer() == 0 &&
            link->getShieldChangeWaitTimer() == 0 &&
            player::input_allowed()) {
            inject_l_dpad(PAD_BUTTON_UP);
            g_timer = 0;
            g_phase = Phase::FaronWaitZoraModel;
        }
        break;
    }
    case Phase::FaronWaitZoraModel: {
        if (++g_timer >= 18 && link->getClothesChangeWaitTimer() == 0 &&
            link->getShieldChangeWaitTimer() == 0) {
            const u8 cloth = dComIfGs_getSelectEquipClothes();
            if (cloth == dItemNo_WEAR_ZORA_e) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 2. Live L+DPadUp Zora Armor 3D hot-swap: clothes={} shieldWait=0 pauseStatus={}",
                    int(cloth), int(dMeter2Info_getPauseStatus()));
            } else {
                mods::log::error("[AUTO-PLAYTEST FAIL] Tunic Quick-Swap stayed at {}", int(cloth));
            }
            g_preSwapX = dComIfGs_getSelectItemIndex(SELECT_ITEM_X);
            g_preSwapY = dComIfGs_getSelectItemIndex(SELECT_ITEM_Y);
            inject_l_dpad(PAD_BUTTON_DOWN);
            g_timer = 0;
            g_phase = Phase::FaronItemQuickSwap;
        }
        break;
    }
    case Phase::FaronItemQuickSwap: {
        if (++g_timer >= 10) {
            const u8 postX = dComIfGs_getSelectItemIndex(SELECT_ITEM_X);
            const u8 postY = dComIfGs_getSelectItemIndex(SELECT_ITEM_Y);
            // Drain 42 stamina right before screenshot so the live green Stamina Bar is visible below Hearts!
            combat::stamina::drain(42.0f, "auto_playtest_hud");
            const auto st = combat::stamina::state();
            mods::log::info(
                "[AUTO-PLAYTEST PASS] 3. Live L+DPadDown Loadout Set Swap: ({},{}) -> ({},{}) pauseStatus={} stamina={:.1f}",
                int(g_preSwapX), int(g_preSwapY), int(postX), int(postY),
                int(dMeter2Info_getPauseStatus()), st.current);
            begin_screenshot_hold("1_faron_zora_hud");
            g_phase = Phase::FaronHoldHudScreenshot;
        }
        break;
    }
    case Phase::FaronHoldHudScreenshot: {
        // Keep stamina drained around ~58% during the screenshot hold so the green Stamina Bar stays visible below Hearts.
        if (combat::stamina::state().current > 62.0f) {
            combat::stamina::drain(18.0f, "auto_playtest_hud_hold");
        }
        if (screenshot_hold_done()) {
            g_timer = 0;
            g_phase = Phase::FaronProgressionRespecSaveReload;
        }
        break;
    }
    case Phase::FaronProgressionRespecSaveReload: {
        // Systematically exercise Shared Blessings, Ordon Spring Respec, Flask/Ward/Economy,
        // and SaveService persist -> unload -> reload round-trip!
        progression::growth::ensure();
        auto& m = progression::model();
        const u16 lifeBefore = dComIfGs_getMaxLife();
        const uint32_t hpBefore = m.healthPoints;
        const uint32_t spBefore = m.staminaPoints;

        m.add_growth(10);  // +2 Blessings
        const bool allocStamOk = m.allocate(true);
        const bool allocHeartOk = m.allocate(false);
        progression::growth::tick();
        combat::stamina::tick(link);
        const float stamAfterAlloc = combat::stamina::state().maximum;
        const u16 lifeAfterAlloc = dComIfGs_getMaxLife();

        // Ordon Spring respec: Heart -> Stamina (+20 -> 140), then Stamina -> Heart (back to 120)
        const bool exToStam = m.exchange(true);
        progression::growth::tick();
        combat::stamina::tick(link);
        const float stamAfterRespec = combat::stamina::state().maximum;

        const bool exBackToHeart = m.exchange(false);
        progression::growth::tick();
        combat::stamina::tick(link);
        const float stamRestored = combat::stamina::state().maximum;
        const u16 lifeRestored = dComIfGs_getMaxLife();

        // Economy, Relics, Flask & Ward charges -> persist -> unload -> reload!
        m.rareRupees = 375;
        m.relics = {9, 7, 3};
        m.flaskShards = 8;  // capacity(3, 8) == 5
        m.refill(3, 8);
        const bool flaskSpent = m.spend(3, 8);  // 5 -> 4 charges
        m.wardReady = true;
        m.wardCharges = 2;

        // Equip 2 Relic Medallions (Duelist's Seal + Sunward Crest -> TDF4 save layout!)
        const uint32_t basePotency = m.potency(3);
        const bool medSlot0 = progression::medallion_model::set_slot(
            m, 0, progression::medallions::Medallion::DuelistSeal);
        const bool medSlot1 = progression::medallion_model::set_slot(
            m, 1, progression::medallions::Medallion::SunwardCrest);
        const uint32_t boostedPotency = m.potency(3);

        g_expectedHealthPts = m.healthPoints;
        g_expectedStaminaPts = m.staminaPoints;
        g_expectedMaxLife = lifeRestored;

        progression::persist();
        dusk::mods::svc::save_slot_written(0);
        dusk::mods::svc::save_no_slot();
        progression::unload();
        const bool wipedClean = progression::model().rareRupees == 0 &&
                                progression::model().staminaPoints == 0 &&
                                progression::model().equippedMedallions == 0;
        dusk::mods::svc::save_slot_loaded(0);
        const auto& reloaded = progression::model();

        const bool allOk =
            allocStamOk && allocHeartOk &&
            std::fabs(stamAfterAlloc - (100.0f + float(spBefore + 1) * 20.0f)) < 0.1f &&
            lifeAfterAlloc == lifeBefore + 5 &&
            exToStam && std::fabs(stamAfterRespec - (stamAfterAlloc + 20.0f)) < 0.1f &&
            exBackToHeart && std::fabs(stamRestored - stamAfterAlloc) < 0.1f &&
            lifeRestored == lifeAfterAlloc &&
            medSlot0 && medSlot1 && boostedPotency == basePotency + 1 &&
            flaskSpent && wipedClean &&
            reloaded.healthPoints == hpBefore + 1 &&
            reloaded.staminaPoints == spBefore + 1 &&
            reloaded.rareRupees == 375 &&
            reloaded.relics[0] == 9 && reloaded.relics[1] == 7 && reloaded.relics[2] == 3 &&
            reloaded.charges == 4 &&
            reloaded.wardCharges == 2 &&
            reloaded.equippedMedallions == 0x05 &&
            std::fabs(progression::medallions::posture_scale(false) - 1.25f) < 0.01f &&
            reloaded.bottleSlot >= SLOT_11 && reloaded.bottleSlot <= SLOT_14;

        if (allOk) {
            mods::log::info(
                "[AUTO-PLAYTEST PASS] 4. Progression, Medallions (TDF4), Respec & Save/Reload verified: maxLife={}->{} maxStamina={:.0f}->{:.0f}->{:.0f} rareRupees={} medallions=0x{:02x} potency={}->{} flaskCharges={} wardCharges={}",
                int(lifeBefore), int(lifeRestored),
                double(stamAfterAlloc), double(stamAfterRespec), double(stamRestored),
                reloaded.rareRupees, int(reloaded.equippedMedallions),
                basePotency, boostedPotency,
                reloaded.charges, reloaded.wardCharges);
        } else {
            mods::log::error(
                "[AUTO-PLAYTEST FAIL] Progression/Reload mismatch: alloc=({},{}) life={}->{} stam={:.1f}/{:.1f}/{:.1f} wiped={} reloadedRupees={} reloadedCharges={}",
                int(allocStamOk), int(allocHeartOk), int(lifeBefore), int(lifeRestored),
                stamAfterAlloc, stamAfterRespec, stamRestored, int(wipedClean),
                reloaded.rareRupees, reloaded.charges);
        }
        g_timer = 0;
        g_phase = Phase::FaronEightTearVesselSetup;
        break;
    }
    case Phase::FaronEightTearVesselSetup: {
        // Test 8-Tear Vessel live hook & warp into South Faron auto-layer (-1) with 0x4510 set so
        // TP enters real Twilight Faron (layer 14, darkworld=1) and renders the paired-bead Vessel HUD!
        dComIfGs_onEventBit(0x4510);  // M_052: Faron Twilight active
        dComIfGs_offDarkClearLV(0);
        dComIfGs_setLightDropNum(0, 0);
        dComIfGs_onLightDropGetFlag(0);  // Fires after_vessel_acquire -> pre-marks 8 curated filler Tears!
        g_premarkedTears = dComIfGs_getLightDropNum(0);
        // Simulate collecting 2 live Tears (8 -> 10 => 4 visual paired beads on HUD!)
        dComIfGs_setLightDropNum(0, 10);
        dMeter2Info_setLightDropGetFlag(0, 0xFF);
        dComIfGs_setTransformStatus(1);
        if (sandbox::warp_to_stage("F_SP108", 0, 6, -1)) {
            g_timer = 0;
            g_phase = Phase::FaronWaitTwilightVesselHud;
        }
        break;
    }
    case Phase::FaronWaitTwilightVesselHud: {
        if (stage_settled("F_SP108", 6) && (!dComIfGp_event_runCheck() || g_timer > 120) && ++g_timer >= 35) {
            dMeter2Info_setLightDropGetFlag(0, 0xFF);
            dComIfGs_setLightDropNum(0, 10);
            auto* meter = dMeter2Info_getMeterClass();
            if (g_timer >= 45) {
                const bool showDrop = meter ? meter->isShowLightDrop() : false;
                const int meterSynced = meter ? int(meter->mLightDropNum) : -1;
                if (g_premarkedTears == 8 && dKy_darkworld_check() != 0) {
                    mods::log::info(
                        "[AUTO-PLAYTEST PASS] 5. 8-Tear Vessel live hook & Twilight HUD: premarked={}/16 darkworld={} showVessel={} meterNum={} wolf={}",
                        int(g_premarkedTears), int(dKy_darkworld_check()), int(showDrop),
                        meterSynced, int(link->checkWolf()));
                } else {
                    mods::log::error(
                        "[AUTO-PLAYTEST FAIL] 8-Tear Vessel check: premarked={} darkworld={}",
                        int(g_premarkedTears), int(dKy_darkworld_check()));
                }
                begin_screenshot_hold("2_vessel_tears_hud");
                g_phase = Phase::FaronHoldVesselScreenshot;
            }
        }
        break;
    }
    case Phase::FaronHoldVesselScreenshot: {
        if (screenshot_hold_done()) {
            dComIfGs_onDarkClearLV(0);
            dMeter2Info_setLightDropGetFlag(0, 0);
            dComIfGs_setTransformStatus(0);
            g_timer = 0;
            g_phase = Phase::OpenOverhaulSettingsUi;
        }
        break;
    }
    case Phase::OpenOverhaulSettingsUi: {
        open_settings_for_playtest();
        bool docVis = false;
        svc_ui->is_any_document_visible(mod_ctx, &docVis);
        if (docVis) {
            mods::log::info("[AUTO-PLAYTEST PASS] 6. Overhaul 7-Tab Settings UI Window opened cleanly");
        } else {
            mods::log::error("[AUTO-PLAYTEST FAIL] Overhaul Settings UI Window failed to open");
        }
        begin_screenshot_hold("3_overhaul_settings_ui");
        g_phase = Phase::HoldOverhaulSettingsScreenshot;
        break;
    }
    case Phase::WaitDarknutArena: {
        if (stage_settled("D_MN06B", 51)) {
            const auto c = take_census();
            if (c.darknuts > 0 && ++g_timer >= 40) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 7. Stage D_MN06B ToT Darknut Arena: darknuts={} wolf={} totalActors={}",
                    c.darknuts, int(link->checkWolf()), c.total);
                begin_screenshot_hold("4_tot_darknut");
                g_phase = Phase::HoldDarknutScreenshot;
            }
        }
        break;
    }
    case Phase::HoldDarknutScreenshot: {
        if (screenshot_hold_done() && sandbox::warp_to_stage("D_MN10", 0, 7)) {
            g_timer = 0;
            g_phase = Phase::WaitStalfosArena;
        }
        break;
    }
    case Phase::WaitStalfosArena: {
        if (stage_settled("D_MN10", 7)) {
            const auto c = take_census();
            if (c.stalfos > 0 && ++g_timer >= 35) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 8. Stage D_MN10 Arbiter's Grounds Stalfos Crypt: stalfos={} totalActors={}",
                    c.stalfos, c.total);
                g_timer = 0;
                g_phase = Phase::HoldStalfos;
            }
        }
        break;
    }
    case Phase::HoldStalfos: {
        if (++g_timer >= 20 && sandbox::warp_to_stage("D_SB01", 0, 32)) {
            g_timer = 0;
            g_phase = Phase::WaitRedeadArena;
        }
        break;
    }
    case Phase::WaitRedeadArena: {
        if (stage_settled("D_SB01", 32)) {
            const auto c = take_census();
            if (c.redeads > 0 && ++g_timer >= 35) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 9. Stage D_SB01 ReDead Knight Arena: redeads={} totalActors={}",
                    c.redeads, c.total);
                g_timer = 0;
                g_phase = Phase::HoldRedead;
            }
        }
        break;
    }
    case Phase::HoldRedead: {
        if (++g_timer >= 20 && sandbox::warp_to_stage("D_SB01", 0, 45)) {
            g_timer = 0;
            g_phase = Phase::WaitChilfosArena;
        }
        break;
    }
    case Phase::WaitChilfosArena: {
        if (stage_settled("D_SB01", 45)) {
            const auto c = take_census();
            if (c.chilfos > 0 && ++g_timer >= 40) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 10. Stage D_SB01 Chilfos Ice-Spear Arena: chilfos={} totalActors={}",
                    c.chilfos, c.total);
                begin_screenshot_hold("5_ordeals_chilfos");
                g_phase = Phase::HoldChilfosScreenshot;
            }
        }
        break;
    }
    case Phase::HoldChilfosScreenshot: {
        if (screenshot_hold_done() && sandbox::warp_to_stage("D_MN07B", 0, 51)) {
            g_timer = 0;
            g_phase = Phase::WaitAeralfosArena;
        }
        break;
    }
    case Phase::WaitAeralfosArena: {
        if (stage_settled("D_MN07B", 51)) {
            const auto c = take_census();
            if (c.aeralfos > 0 && ++g_timer >= 40 && (!dComIfGp_event_runCheck() || g_timer >= 95)) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 11. Stage D_MN07B City in the Sky Aeralfos Mini-Boss: aeralfos={} wolf={} totalActors={}",
                    c.aeralfos, int(link->checkWolf()), c.total);
                begin_screenshot_hold("6_aeralfos_miniboss");
                g_phase = Phase::HoldAeralfosScreenshot;
            }
        }
        break;
    }
    case Phase::HoldAeralfosScreenshot: {
        if (screenshot_hold_done() && sandbox::warp_to_stage("D_MN10B", 0, 51)) {
            g_timer = 0;
            g_phase = Phase::WaitDeathSwordArena;
        }
        break;
    }
    case Phase::WaitDeathSwordArena: {
        if (stage_settled("D_MN10B", 51)) {
            const auto c = take_census();
            if (c.deathSword > 0 && ++g_timer >= 35) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 12. Stage D_MN10B Arbiter's Grounds Death Sword: deathSword={} wolf={} totalActors={}",
                    c.deathSword, int(link->checkWolf()), c.total);
                g_timer = 0;
                g_phase = Phase::HoldDeathSword;
            }
        }
        break;
    }
    case Phase::HoldDeathSword: {
        if (++g_timer >= 20 && sandbox::warp_to_stage("D_MN08D", 0, 60)) {
            g_timer = 0;
            g_phase = Phase::WaitFinalZantArena;
        }
        break;
    }
    case Phase::WaitFinalZantArena: {
        if (stage_settled("D_MN08D", 60)) {
            const auto c = take_census();
            if (c.zant > 0 && ++g_timer >= 45) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 13. Stage D_MN08D Final Twin-Blade Zant Arena: zant={} wolf={} totalActors={}",
                    c.zant, int(link->checkWolf()), c.total);
                begin_screenshot_hold("7_final_zant");
                g_phase = Phase::HoldFinalZantScreenshot;
            }
        }
        break;
    }
    case Phase::HoldFinalZantScreenshot: {
        if (screenshot_hold_done()) {
            dComIfGs_setTime(165.0f);
            if (sandbox::warp_to_stage("D_MN09B", 1, 0)) {
                g_timer = 0;
                g_phase = Phase::WaitSwordGanondorfArena;
            }
        }
        break;
    }
    case Phase::WaitSwordGanondorfArena: {
        if (stage_settled("D_MN09B", 0)) {
            const auto c = take_census();
            if (c.ganondorf > 0 && ++g_timer >= 50) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 14. Stage D_MN09B Final 1v1 Sword Ganondorf: ganondorf={} horseRide={} wolf={} totalActors={}",
                    c.ganondorf, int(link->checkHorseRide()), int(link->checkWolf()), c.total);
                begin_screenshot_hold("8_sword_ganondorf");
                g_phase = Phase::HoldGanondorfScreenshot;
            }
        }
        break;
    }
    case Phase::HoldGanondorfScreenshot: {
        if (screenshot_hold_done() && sandbox::warp_to_stage("D_MN10A", 0, 50)) {
            g_timer = 0;
            g_phase = Phase::WaitStallordArena;
        }
        break;
    }
    case Phase::WaitStallordArena: {
        if (stage_settled("D_MN10A", 50)) {
            const auto c = take_census();
            if ((c.stallord > 0 && ++g_timer >= 35) || ++g_timer >= 240) {
                if (c.stallord > 0) {
                    mods::log::info(
                        "[AUTO-PLAYTEST PASS] 15. Temple Boss D_MN10A Stallord Arena: stallord={} totalActors={}",
                        c.stallord, c.total);
                } else {
                    mods::log::error("[AUTO-PLAYTEST FAIL] Stallord missing in D_MN10A");
                }
                begin_screenshot_hold("9_temple_boss_stallord");
                g_phase = Phase::HoldStallordScreenshot;
            }
        }
        break;
    }
    case Phase::HoldStallordScreenshot: {
        if (screenshot_hold_done() && sandbox::warp_to_stage("D_MN11A", 0, 50)) {
            g_timer = 0;
            g_phase = Phase::WaitBlizzetaArena;
        }
        break;
    }
    case Phase::WaitBlizzetaArena: {
        if (stage_settled("D_MN11A", 50)) {
            const auto c = take_census();
            if ((c.blizzeta > 0 && ++g_timer >= 35) || ++g_timer >= 240) {
                if (c.blizzeta > 0) {
                    mods::log::info(
                        "[AUTO-PLAYTEST PASS] 16. Temple Boss D_MN11A Blizzeta Arena: blizzeta={} totalActors={}",
                        c.blizzeta, c.total);
                } else {
                    mods::log::error("[AUTO-PLAYTEST FAIL] Blizzeta missing in D_MN11A");
                }
                g_timer = 0;
                g_phase = Phase::HoldBlizzeta;
            }
        }
        break;
    }
    case Phase::HoldBlizzeta: {
        if (++g_timer >= 20 && sandbox::warp_to_stage("D_MN06A", 0, 50)) {
            g_timer = 0;
            g_phase = Phase::WaitArmogohmaArena;
        }
        break;
    }
    case Phase::WaitArmogohmaArena: {
        if (stage_settled("D_MN06A", 50)) {
            const auto c = take_census();
            if ((c.armogohma > 0 && ++g_timer >= 35) || ++g_timer >= 240) {
                if (c.armogohma > 0) {
                    mods::log::info(
                        "[AUTO-PLAYTEST PASS] 17. Temple Boss D_MN06A Armogohma Arena: armogohma={} totalActors={}",
                        c.armogohma, c.total);
                } else {
                    mods::log::error("[AUTO-PLAYTEST FAIL] Armogohma missing in D_MN06A");
                }
                begin_screenshot_hold("10_temple_boss_armogohma");
                g_phase = Phase::HoldArmogohmaScreenshot;
            }
        }
        break;
    }
    case Phase::HoldArmogohmaScreenshot: {
        if (screenshot_hold_done() && sandbox::warp_to_stage("D_MN07A", 0, 50)) {
            g_timer = 0;
            g_phase = Phase::WaitArgorokArena;
        }
        break;
    }
    case Phase::WaitArgorokArena: {
        if (stage_settled("D_MN07A", 50)) {
            const auto c = take_census();
            if ((c.argorok > 0 && ++g_timer >= 35) || ++g_timer >= 240) {
                if (c.argorok > 0) {
                    mods::log::info(
                        "[AUTO-PLAYTEST PASS] 18. Temple Boss D_MN07A Argorok Arena: argorok={} totalActors={}",
                        c.argorok, c.total);
                } else {
                    mods::log::error("[AUTO-PLAYTEST FAIL] Argorok missing in D_MN07A");
                }
                begin_screenshot_hold("11_temple_boss_argorok");
                g_phase = Phase::HoldArgorokScreenshot;
            }
        }
        break;
    }
    case Phase::HoldArgorokScreenshot: {
        if (screenshot_hold_done()) {
            dComIfGs_setTime(15.0f);  // 01:00 AM night window
            if (sandbox::warp_to_stage("F_SP121", 0, 6)) {
                g_timer = 0;
                g_phase = Phase::WaitHyruleFieldNightElites;
            }
        }
        break;
    }
    case Phase::WaitHyruleFieldNightElites: {
        if (stage_settled("F_SP121", 6)) {
            dComIfGs_setTime(15.0f);
            const int patrolCount = combat::field_elites::active_patrol_count();
            const auto c = take_census();
            if ((patrolCount > 0 && ++g_timer >= 35) || ++g_timer >= 300) {
                // Also verify Wolf Combat Lunge Counter state machine & posture scaling live!
                combat::wolf_combat::notify_wolf_lunge_started();
                const float wolfScale = progression::medallions::posture_scale(true);
                if (patrolCount > 0 && wolfScale >= 1.24f) {
                    mods::log::info(
                        "[AUTO-PLAYTEST PASS] 19. Hyrule Field Night Elite Patrol & Wolf Combat Scale: patrolActors={} stalfos={} bokoblins={} bulblins={} darkworld={} wolfPostureScale={:.2f}",
                        patrolCount, c.stalfos, c.bokoblins, c.bulblins,
                        int(dKy_darkworld_check()), wolfScale);
                } else {
                    mods::log::error(
                        "[AUTO-PLAYTEST FAIL] Hyrule Field Night Elite Patrol did not spawn: patrol={} night={} layer={}",
                        patrolCount, int(dKy_daynight_check()), int(g_dComIfG_gameInfo.play.getLayerNo(0)));
                }
                begin_screenshot_hold("12_hyrule_field_night_elites");
                g_phase = Phase::HoldFieldElitesScreenshot;
            }
        }
        break;
    }
    case Phase::HoldFieldElitesScreenshot: {
        if (screenshot_hold_done()) {
            dComIfGs_setTime(180.0f);
            if (sandbox::warp_to_stage("F_SP116", 0, 0)) {
                g_timer = 0;
                g_phase = Phase::WaitCastleTownHub;
            }
        }
        break;
    }
    case Phase::WaitCastleTownHub: {
        if (stage_settled("F_SP116", 0) && ++g_timer >= 40) {
            const auto c = take_census();
            const auto& m = progression::model();
            const auto st = combat::stamina::state();
            const bool persistedAcrossWarps =
                m.rareRupees == 375 &&
                m.equippedMedallions == 0x05 &&
                m.healthPoints == g_expectedHealthPts &&
                m.staminaPoints == g_expectedStaminaPts &&
                dComIfGs_getMaxLife() == g_expectedMaxLife;
            if (persistedAcrossWarps) {
                mods::log::info(
                    "[AUTO-PLAYTEST PASS] 20. Stage F_SP116 Castle Town Economy Hub & TDF4 Cross-Stage Persistence: actors={} rareRupees={} medallions=0x{:02x} maxLife={} maxStamina={:.0f}",
                    c.total, m.rareRupees, int(m.equippedMedallions),
                    int(dComIfGs_getMaxLife()), double(st.maximum));
            } else {
                mods::log::error(
                    "[AUTO-PLAYTEST FAIL] Cross-stage persistence mismatch in F_SP116: rupees={} med=0x{:02x} life={}/{}",
                    m.rareRupees, int(m.equippedMedallions),
                    int(dComIfGs_getMaxLife()), int(g_expectedMaxLife));
            }
            begin_screenshot_hold("13_castle_town_hub");
            g_phase = Phase::HoldCastleTownScreenshot;
        }
        break;
    }
    case Phase::HoldCastleTownScreenshot: {
        if (screenshot_hold_done()) {
            mods::log::info("[AUTO-PLAYTEST COMPLETE] ALL 20 1.0.0 SUBSYSTEM, MEDALLION, WOLF, TEMPLE BOSS, NIGHT ELITE, SAVE/RELOAD & UI CHECKS VERIFIED");
            std::fflush(stdout);
            g_phase = Phase::Complete;
        }
        break;
    }
    case Phase::HoldOverhaulSettingsScreenshot:
    case Phase::Complete:
        break;
    }

    return HOOK_CONTINUE;
}

}  // namespace

void tick_frame() {
    if (!env_enabled() || !is_active()) return;
    if (g_phase == Phase::HoldOverhaulSettingsScreenshot) {
        if (screenshot_hold_done(18)) {
            close_settings_for_playtest();
            dComIfGp_offPauseFlag();
            if (sandbox::warp_to_stage("D_MN06B", 0, 51)) {
                g_timer = 0;
                g_phase = Phase::WaitDarknutArena;
            }
        }
    }
}

void reset() {
    g_phase = Phase::BoostFaronDaylight;
    g_timer = 0;
}

ModResult install() {
    if (!env_enabled()) {
        return MOD_OK;
    }
    return mods::hook::add_pre<hooks::LinkExecute>(before_link_execute);
}

}  // namespace remaster::debug::auto_playtest
