#pragma once

#include <cstdint>
#include <string>

#include "progression/model.hpp"

// Pure, engine-independent Hyrule Field (F_SP121) Night Elite Patrol state & reward model.
// Enforces story-event non-interference, room exclusions, cooldown pacing, and non-farmable
// one-time sector bounties (zero grind).
namespace remaster::combat::field_elite_model {

enum class PatrolKind : uint8_t {
    None = 0,
    MountedBulblinRaiders = 1,  // 2x Bulblin outriders (safe while Link rides Epona/Boar)
    EliteBokoblinVanguard = 2,  // 2x Red Elite Bokoblins (220 HP) + 1x Bulblin Archer
    StalfosNightGuard = 3,      // 2x Stalfos warriors (excluded from Room 7)
    DarknutCaptain = 4,         // 1x Zako Darknut Captain (mType=1, mSwitchNo=0xFF) + 1x Red Bokoblin
};

inline constexpr int kPostEncounterCooldownTicks = 2700;  // 90 seconds at 30 Hz
inline constexpr uint32_t kBountyRareRupees = 25;
inline constexpr uint32_t kBountyGrowthFragments = 2;

struct GateInput {
    bool isHyruleField = false;      // stage == "F_SP121"
    bool isNight = false;            // dKy_daynight_check() != 0
    bool gameplayRunning = false;
    int layer = -1;                  // must be 0 or 6
    int room = -1;                   // valid open rooms: 1..6, 9..15 (excludes 0 Eldin Bridge, 7, 8)
    int dungeonsCleared = 0;         // must be >= 1
    bool escortActive = false;       // Telma wagon escort flags or NPC_COACH present
    bool midnaDesperateHour = false; // M_071..M_107 or Z2BGM_MIDNA_SOS
    bool twilightRoom = false;       // dKy_darkworld_stage_check
    bool specialHorseBattle = false; // checkSpecialHorseRide (King Bulblin joust / Horse Zelda)
    bool isMounted = false;          // checkHorseRide || checkBoarRide
    int cooldownTicks = 0;
    int activeCount = 0;
};

constexpr bool valid_open_field_room(int room) {
    return (room >= 1 && room <= 6) || (room >= 9 && room <= 15);
}

constexpr bool valid_field_layer(int layer) {
    return layer == 0 || layer == 6;
}

constexpr bool can_spawn_patrol(const GateInput& g) {
    if (!g.isHyruleField || !g.isNight || !g.gameplayRunning) return false;
    if (!valid_field_layer(g.layer) || !valid_open_field_room(g.room)) return false;
    if (g.dungeonsCleared < 1) return false;
    if (g.escortActive || g.midnaDesperateHour || g.twilightRoom || g.specialHorseBattle) {
        return false;
    }
    return g.cooldownTicks <= 0 && g.activeCount == 0;
}

constexpr PatrolKind select_patrol_kind(const GateInput& g) {
    if (!can_spawn_patrol(g)) return PatrolKind::None;
    if (g.isMounted) {
        return PatrolKind::MountedBulblinRaiders;
    }
    if (g.dungeonsCleared >= 3 && (g.room % 2 == 1)) {
        return PatrolKind::DarknutCaptain;
    }
    if (g.dungeonsCleared >= 2 && g.room != 7 && (g.room % 2 == 0)) {
        return PatrolKind::StalfosNightGuard;
    }
    return PatrolKind::EliteBokoblinVanguard;
}

inline std::string bounty_claim_key(int room) {
    return "field_bounty:F_SP121:" + std::to_string(room);
}

struct BountyOutcome {
    bool firstClearInSector = false;
    uint32_t rareRupeesGranted = 0;
    uint32_t growthFragmentsGranted = 0;
    bool emergencyFlaskRestored = false;
};

// Strictly idempotent per sector: first clear grants +25 Rare Rupees & +2 Growth Fragments;
// repeat clears never grant farmable currency/growth, only +1 Flask charge if below capacity.
inline BountyOutcome award_patrol_bounty(progression::Model& m, int room, int flaskStart, int flaskMax) {
    BountyOutcome out{};
    if (!valid_open_field_room(room)) return out;
    const std::string key = bounty_claim_key(room);
    if (m.claim(key.c_str(), 0xFF)) {
        out.firstClearInSector = true;
        const uint32_t beforeRupees = m.rareRupees;
        m.rareRupees = std::min<uint32_t>(10000u, m.rareRupees + kBountyRareRupees);
        out.rareRupeesGranted = m.rareRupees - beforeRupees;
        if (m.growthReady) {
            const uint32_t beforeGrowth = m.growthFragments;
            m.add_growth(kBountyGrowthFragments);
            out.growthFragmentsGranted = m.growthFragments - beforeGrowth;
        }
    }
    const uint32_t cap = m.capacity(flaskStart, flaskMax);
    if (m.charges < cap) {
        m.charges = std::min<uint32_t>(cap, m.charges + 1u);
        out.emergencyFlaskRestored = true;
    }
    return out;
}

}  // namespace remaster::combat::field_elite_model
