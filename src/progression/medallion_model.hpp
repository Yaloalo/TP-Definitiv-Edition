#pragma once

#include <algorithm>
#include <cstdint>

#include "progression/model.hpp"
#include "progression/treasure_model.hpp"

// Pure, engine-independent Relic Medallion loadout model (zero extra grind: unlocked
// automatically from existing Artisan Relics, Upgrades, and Milestones; max 2 equipped).
namespace remaster::progression::medallion_model {

enum class Medallion : uint8_t {
    None = 0,
    DuelistSeal = 1,   // Bit 0 (0x01): +25% melee & timed-parry posture impact
    GalePlume = 2,     // Bit 1 (0x02): -25% dodge/sprint stamina cost, +20% stamina regen
    SunwardCrest = 3,  // Bit 2 (0x04): +1 heart Sacred Flask/Wolf heal, 25% faster Ward regen
    ShadowFang = 4,    // Bit 3 (0x08): +30% Wolf posture, -25% Wolf/Flash cost, +1 Ward on counter
};

inline constexpr uint8_t kBitDuelistSeal = 1u << 0;
inline constexpr uint8_t kBitGalePlume = 1u << 1;
inline constexpr uint8_t kBitSunwardCrest = 1u << 2;
inline constexpr uint8_t kBitShadowFang = 1u << 3;
inline constexpr uint8_t kAllMedallionsMask = 0x0Fu;
inline constexpr int kMaxEquippedSlots = 2;

constexpr uint8_t bit_for(Medallion id) {
    switch (id) {
    case Medallion::DuelistSeal: return kBitDuelistSeal;
    case Medallion::GalePlume: return kBitGalePlume;
    case Medallion::SunwardCrest: return kBitSunwardCrest;
    case Medallion::ShadowFang: return kBitShadowFang;
    default: return 0u;
    }
}

constexpr Medallion from_index(int index) {
    switch (index) {
    case 1: return Medallion::DuelistSeal;
    case 2: return Medallion::GalePlume;
    case 3: return Medallion::SunwardCrest;
    case 4: return Medallion::ShadowFang;
    default: return Medallion::None;
    }
}

constexpr int popcount_mask(uint8_t mask) {
    int c = 0;
    for (int b = 0; b < 4; ++b) {
        if ((mask & (1u << b)) != 0) ++c;
    }
    return c;
}

constexpr bool valid_mask(uint8_t mask) {
    return (mask & ~kAllMedallionsMask) == 0 && popcount_mask(mask) <= kMaxEquippedSlots;
}

inline bool is_unlocked(const Model& m, Medallion id) {
    switch (id) {
    case Medallion::None:
        return true;
    case Medallion::DuelistSeal:
        return m.claimed.contains("legacy:forge") ||
               m.claimed.contains("trade:forge") ||
               (m.equipmentUpgrades & treasures::kFletching) != 0 ||
               m.relics[0] >= 3 ||
               m.bosses >= 1;
    case Medallion::GalePlume:
        return (m.equipmentUpgrades & treasures::kScoutStitch) != 0 ||
               m.claimed.contains("collection:bugs:3") ||
               m.claimed.contains("trade:craft") ||
               m.relics[2] >= 1 ||
               m.staminaPoints >= 1;
    case Medallion::SunwardCrest:
        return m.claimed.contains(treasures::kSunwardRelic) ||
               (m.equipmentUpgrades & treasures::kSunward) != 0 ||
               m.relics[1] >= 3 ||
               m.flaskShards >= 4;
    case Medallion::ShadowFang:
        return m.claimed.contains("collection:poes:20") ||
               m.claimed.contains("trade:sigil") ||
               m.claimed.contains(treasures::kMirrorRelic) ||
               (m.equipmentUpgrades & (1u | treasures::kMirrorWard)) != 0 ||
               m.bosses >= 2;
    }
    return false;
}

inline uint8_t unlocked_mask(const Model& m) {
    uint8_t mask = 0;
    for (int idx = 1; idx <= 4; ++idx) {
        const Medallion id = from_index(idx);
        if (is_unlocked(m, id)) mask |= bit_for(id);
    }
    return mask;
}

inline uint8_t sanitize_mask(const Model& m, uint8_t rawMask) {
    uint8_t clean = 0;
    int count = 0;
    const uint8_t allowed = unlocked_mask(m);
    for (int idx = 1; idx <= 4 && count < kMaxEquippedSlots; ++idx) {
        const uint8_t bit = bit_for(from_index(idx));
        if ((rawMask & bit) != 0 && (allowed & bit) != 0) {
            clean |= bit;
            ++count;
        }
    }
    return clean;
}

// Deterministic slot projection: Slot 0 holds the lowest-index equipped Medallion,
// Slot 1 holds the second equipped Medallion (or None if < 2 are equipped).
constexpr Medallion slot_medallion(uint8_t mask, int slot) {
    if (slot < 0 || slot >= kMaxEquippedSlots) return Medallion::None;
    int seen = 0;
    for (int idx = 1; idx <= 4; ++idx) {
        const Medallion id = from_index(idx);
        if ((mask & bit_for(id)) != 0) {
            if (seen == slot) return id;
            ++seen;
        }
    }
    return Medallion::None;
}

inline bool set_slot(Model& m, int slot, Medallion desired) {
    if (slot < 0 || slot >= kMaxEquippedSlots) return false;
    if (desired != Medallion::None && !is_unlocked(m, desired)) return false;

    const uint8_t cur = sanitize_mask(m, m.equippedMedallions);
    const Medallion other = slot_medallion(cur, slot == 0 ? 1 : 0);

    uint8_t next = 0;
    if (desired != Medallion::None) {
        next |= bit_for(desired);
    }
    if (other != Medallion::None && other != desired) {
        next |= bit_for(other);
    }
    m.equippedMedallions = next;
    return true;
}

constexpr bool has(uint8_t mask, Medallion id) {
    return (mask & bit_for(id)) != 0;
}

constexpr float posture_scale(uint8_t activeMask, bool isWolf) {
    float scale = 1.0f;
    if (has(activeMask, Medallion::DuelistSeal)) scale *= 1.25f;
    if (isWolf && has(activeMask, Medallion::ShadowFang)) scale *= 1.30f;
    return scale;
}

constexpr float dodge_sprint_cost_scale(uint8_t activeMask) {
    return has(activeMask, Medallion::GalePlume) ? 0.75f : 1.0f;
}

constexpr float stamina_regen_scale(uint8_t activeMask) {
    return has(activeMask, Medallion::GalePlume) ? 1.20f : 1.0f;
}

constexpr float wolf_stamina_cost_scale(uint8_t activeMask) {
    return has(activeMask, Medallion::ShadowFang) ? 0.75f : 1.0f;
}

inline uint32_t flask_potency_with_medallions(const Model& m, int baseHearts, uint8_t activeMask) {
    const uint32_t base = m.potency(baseHearts);
    return has(activeMask, Medallion::SunwardCrest) ? std::min<uint32_t>(20u, base + 1u) : base;
}

constexpr int64_t ward_recovery_with_medallions(int64_t baseMs, uint8_t activeMask) {
    return has(activeMask, Medallion::SunwardCrest) ? std::max<int64_t>(100, (baseMs * 3) / 4) : baseMs;
}

}  // namespace remaster::progression::medallion_model
