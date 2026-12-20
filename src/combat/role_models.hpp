#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Pure header-only combat item role & armor identity models (zero game headers).
namespace remaster::combat::roles {

enum class CombatItem : uint8_t {
    None,
    BallAndChain,
    Boomerang,
    Clawshot,
    Bow,
    Bomb,
    Spinner,
    DominionRod,
};

struct ItemSpec {
    CombatItem item = CombatItem::None;
    float stanceImpact = 0.0f;
    int cooldownTicks = 0;  // Per-target anti-stunlock cooldown for renewable ranged items.
    bool breaksArmorGuard = false;
    bool interruptsWindup = false;
    bool grantsHeadLockOpening = false;
};

inline constexpr ItemSpec spec_for_item(CombatItem item) {
    switch (item) {
    case CombatItem::BallAndChain:
        // Heavy close-mid range commitment: full posture pressure per distinct swing, cracks armor.
        return {item, 65.0f, 12, true, true, false};
    case CombatItem::Bomb:
        return {item, 45.0f, 90, true, true, false};
    case CombatItem::Bow:
        return {item, 26.0f, 75, false, true, false};
    case CombatItem::Clawshot:
        return {item, 22.0f, 75, true, true, true};
    case CombatItem::Boomerang:
        return {item, 16.0f, 75, false, true, false};
    case CombatItem::Spinner:
        return {item, 24.0f, 45, false, true, false};
    case CombatItem::DominionRod:
        return {item, 32.0f, 30, false, true, false};
    case CombatItem::None:
        break;
    }
    return {};
}

// Per-target cooldown tracker preventing renewable ranged spam from infinitely
// stunlocking or posture-farming enemies (docs/COMBAT_AND_ENEMY_AI.md).
class ItemPressureTracker {
public:
    void reset() {
        m_targets.clear();
        m_serialCounter = 0x4000000000000000ULL;
    }

    void remove(uint32_t actorId) {
        m_targets.erase(
            std::remove_if(m_targets.begin(), m_targets.end(),
                           [actorId](const TargetWindow& t) { return t.actorId == actorId; }),
            m_targets.end());
    }

    void tick() {
        for (auto& t : m_targets) {
            for (int& cd : t.cooldownByItem) {
                if (cd > 0) --cd;
            }
        }
        m_targets.erase(
            std::remove_if(m_targets.begin(), m_targets.end(),
                           [](const TargetWindow& t) {
                               for (int cd : t.cooldownByItem) {
                                   if (cd > 0) return false;
                               }
                               return true;
                           }),
            m_targets.end());
    }

    struct Evaluation {
        bool accepted = false;
        uint64_t syntheticSerial = 0;
        ItemSpec spec{};
    };

    Evaluation try_apply(uint32_t actorId, uintptr_t generation, CombatItem item) {
        const ItemSpec spec = spec_for_item(item);
        if (item == CombatItem::None || actorId == 0 || generation == 0 || spec.stanceImpact <= 0.0f) {
            return {};
        }

        const size_t slot = static_cast<size_t>(item);
        TargetWindow* win = nullptr;
        for (auto& entry : m_targets) {
            if (entry.actorId == actorId) {
                win = &entry;
                break;
            }
        }
        if (!win) {
            m_targets.push_back({actorId, generation, {}});
            win = &m_targets.back();
        } else if (win->generation != generation) {
            *win = {actorId, generation, {}};
        }

        if (slot >= TargetWindow::kSlots || win->cooldownByItem[slot] > 0) {
            return {};
        }

        win->cooldownByItem[slot] = spec.cooldownTicks;
        return {true, ++m_serialCounter, spec};
    }

    int remaining_cooldown(uint32_t actorId, uintptr_t generation, CombatItem item) const {
        const size_t slot = static_cast<size_t>(item);
        if (slot >= TargetWindow::kSlots) return 0;
        for (const auto& entry : m_targets) {
            if (entry.actorId == actorId && entry.generation == generation) {
                return entry.cooldownByItem[slot];
            }
        }
        return 0;
    }

private:
    struct TargetWindow {
        static constexpr size_t kSlots = 8;
        uint32_t actorId = 0;
        uintptr_t generation = 0;
        int cooldownByItem[kSlots]{};
    };

    std::vector<TargetWindow> m_targets;
    uint64_t m_serialCounter = 0x4000000000000000ULL;
};

// --- Distinct Armor Identities (docs/DESIGN_VISION.md §10) ---

enum class TunicRole : uint8_t {
    Casual,
    HerosClothes,  // Agile Duelist: faster stamina regen & lighter dodge stamina cost.
    ZoraArmor,     // Aquatic & Elemental Mobility: free swim dash & physical chip resistance (retains fire/ice weakness).
    MagicArmor,    // Arcane Bulwark: rechargeable Arcane Ward (owned by combat/ward.cpp).
};

struct ArmorModifiers {
    TunicRole role = TunicRole::Casual;
    float staminaRegenScale = 1.0f;
    float dodgeCostScale = 1.0f;
    float swimDashCostScale = 1.0f;
    float nonElementalDamageScale = 1.0f;
};

inline constexpr ArmorModifiers modifiers_for_tunic(TunicRole role, bool enabled = true) {
    if (!enabled) {
        return {role, 1.0f, 1.0f, 1.0f, 1.0f};
    }
    switch (role) {
    case TunicRole::HerosClothes:
        return {
            .role = role,
            .staminaRegenScale = 1.20f,
            .dodgeCostScale = 0.80f,
            .swimDashCostScale = 1.0f,
            .nonElementalDamageScale = 1.0f,
        };
    case TunicRole::ZoraArmor:
        return {
            .role = role,
            .staminaRegenScale = 1.0f,
            .dodgeCostScale = 1.0f,
            .swimDashCostScale = 0.0f,
            .nonElementalDamageScale = 0.85f,
        };
    case TunicRole::MagicArmor:
    case TunicRole::Casual:
        break;
    }
    return {role, 1.0f, 1.0f, 1.0f, 1.0f};
}

inline int64_t scaled_dodge_cost(int64_t baseCost, const ArmorModifiers& mods) {
    if (baseCost <= 0) return 0;
    return std::max<int64_t>(1, static_cast<int64_t>(std::lround(static_cast<float>(baseCost) * mods.dodgeCostScale)));
}

inline const char* summary_for_tunic(TunicRole role) {
    switch (role) {
    case TunicRole::HerosClothes:
        return "Hero's Clothes (+20% stamina regen, -20% dodge cost)";
    case TunicRole::ZoraArmor:
        return "Zora Armor (0 swim-dash stamina, -15% physical dmg; fire/ice weak)";
    case TunicRole::MagicArmor:
        return "Magic Armor (rechargeable Arcane Ward; no rupee drain)";
    case TunicRole::Casual:
        break;
    }
    return "Ordon Clothes (standard movement & defense)";
}

}  // namespace remaster::combat::roles
