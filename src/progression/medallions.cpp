#include "progression/medallions.hpp"

#include <algorithm>

#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "healing/rest_stones.hpp"
#include "progression/rewards.hpp"
#include "services.hpp"

namespace remaster::progression::medallions {
namespace {

const char* medallion_name(Medallion id) {
    switch (id) {
    case Medallion::DuelistSeal: return "Duelist's Seal (+25% Posture)";
    case Medallion::GalePlume: return "Gale Plume (-25% Dodge Cost, +20% Regen)";
    case Medallion::SunwardCrest: return "Sunward Crest (+1 Flask Heart, Fast Ward)";
    case Medallion::ShadowFang: return "Shadow Fang (+30% Wolf Posture, +1 Ward on Counter)";
    default: return "None";
    }
}

const char* short_name(Medallion id) {
    switch (id) {
    case Medallion::DuelistSeal: return "Duelist's Seal";
    case Medallion::GalePlume: return "Gale Plume";
    case Medallion::SunwardCrest: return "Sunward Crest";
    case Medallion::ShadowFang: return "Shadow Fang";
    default: return nullptr;
    }
}

bool attune_disabled(ModContext*, void*) {
    if (!is_active() || !tuning::get().relicMedallions || !progression::ready()) {
        return true;
    }
    return !healing::stones::medallion_attune_available(daAlink_getAlinkActorClass());
}

void slot_get(ModContext*, void* userData, UiControlValue* out) {
    const int slot = static_cast<int>(reinterpret_cast<intptr_t>(userData));
    if (!is_active() || !progression::ready()) {
        out->int_value = 0;
        return;
    }
    const uint8_t clean = medallion_model::sanitize_mask(
        progression::model(), progression::model().equippedMedallions);
    out->int_value = static_cast<int64_t>(medallion_model::slot_medallion(clean, slot));
}

void slot_set(ModContext*, void* userData, const UiControlValue* val) {
    const int slot = static_cast<int>(reinterpret_cast<intptr_t>(userData));
    if (attune_disabled(mod_ctx, nullptr) || !val) return;
    const Medallion desired = medallion_model::from_index(
        static_cast<int>(std::clamp<int64_t>(val->int_value, 0, 4)));
    if (medallion_model::set_slot(progression::model(), slot, desired)) {
        progression::persist();
    }
}

}  // namespace

uint8_t active_mask() {
    if (!is_active() || !tuning::get().relicMedallions || !progression::ready()) {
        return 0u;
    }
    return medallion_model::sanitize_mask(
        progression::model(), progression::model().equippedMedallions);
}

bool has_active(Medallion id) {
    return medallion_model::has(active_mask(), id);
}

float posture_scale(bool isWolf) {
    return medallion_model::posture_scale(active_mask(), isWolf);
}

float dodge_sprint_cost_scale() {
    return medallion_model::dodge_sprint_cost_scale(active_mask());
}

float stamina_regen_scale() {
    return medallion_model::stamina_regen_scale(active_mask());
}

float wolf_stamina_cost_scale() {
    return medallion_model::wolf_stamina_cost_scale(active_mask());
}

uint32_t flask_potency(int baseHearts) {
    if (!progression::ready()) {
        return static_cast<uint32_t>(std::max(1, baseHearts));
    }
    return medallion_model::flask_potency_with_medallions(
        progression::model(), baseHearts, active_mask());
}

int64_t ward_recovery_ms(int64_t baseMs) {
    return medallion_model::ward_recovery_with_medallions(baseMs, active_mask());
}

std::string active_summary() {
    const uint8_t mask = active_mask();
    if (mask == 0) return {};
    const char* a = short_name(medallion_model::slot_medallion(mask, 0));
    const char* b = short_name(medallion_model::slot_medallion(mask, 1));
    if (a && b) return std::string(a) + " + " + b;
    if (a) return std::string(a);
    return {};
}

ModResult build_controls(UiElementHandle pane) {
    static const char* const kOptions[] = {
        "None",
        "Duelist's Seal (+25% Posture)",
        "Gale Plume (-25% Dodge Cost, +20% Regen)",
        "Sunward Crest (+1 Flask Heart, Fast Ward)",
        "Shadow Fang (+30% Wolf Posture, +1 Ward on Counter)",
    };
    ModResult r = svc_ui->pane_add_section(mod_ctx, pane, "Relic Medallions (Attune at Sacred Rest Stones)");
    for (int slot = 0; slot < 2 && r == MOD_OK; ++slot) {
        UiControlDesc desc = UI_CONTROL_DESC_INIT;
        desc.kind = UI_CONTROL_DROPDOWN;
        desc.binding = UI_BINDING_CALLBACKS;
        desc.label = slot == 0 ? "Medallion Slot 1" : "Medallion Slot 2";
        desc.help_rml = "Unlocked automatically from Artisan Relics, Guild upgrades, and milestones (zero extra grind). Stand safely at a Sacred Rest Stone to attune up to 2 Medallions.";
        desc.user_data = reinterpret_cast<void*>(static_cast<intptr_t>(slot));
        desc.get = slot_get;
        desc.set = slot_set;
        desc.is_disabled = attune_disabled;
        desc.options = kOptions;
        desc.option_count = 5;
        r = svc_ui->pane_add_control(mod_ctx, pane, &desc, nullptr);
    }
    return r;
}

}  // namespace remaster::progression::medallions
