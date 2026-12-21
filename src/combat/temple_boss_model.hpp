#pragma once

#include <algorithm>
#include <cstdint>

// Pure, engine-independent active-combat pacing & counter invariants for the 8 Temple Bosses.
// Designed for formal verification (Lean 4 / Z3) and adversarial stress testing:
//  - Never underflows timers below 1 when active countdowns expect positive values.
//  - Preserves exact frame-triggered engine events (e.g., Blizzeta's frame-150 icicle revival).
//  - Caps consecutive passive ceiling/portal stalls deterministically.
namespace remaster::combat::temple_boss_model {

// Diababa: Baba Hand idle wait (vanilla 350..700 -> <= 150) & global hand lock (200..350 -> <= 95).
constexpr int16_t clamp_baba_hand_wait(int16_t timer) {
    return timer > 150 ? int16_t(150) : timer;
}

constexpr int16_t clamp_diababa_hand_lock(int16_t timer) {
    return timer > 95 ? int16_t(95) : timer;
}

constexpr int16_t clamp_ook_bombling_wait(int16_t timer) {
    return timer > 75 ? int16_t(75) : timer;
}

// Blizzeta Phase 2 ceiling hover (vanilla 180 -> 0):
// CRITICAL INVARIANT: frame 150 runs createIcecleRevival() in daB_YO_c::executeJump!
// Never skip 150: clamp ONLY once timer has ticked strictly below 150 (85 < timer <= 149 -> 55).
constexpr int clamp_blizzeta_ceiling_timer(int timer) {
    if (timer >= 150) return timer;
    if (timer > 85) return 55;
    return timer;
}

constexpr int clamp_blizzeta_yose_timer(int timer) {
    return timer > 45 ? 45 : timer;
}

// Stallord Phase 2 central-rail lead angle (vanilla starts at 0x4800, tires near <= 0x0C00).
// Active arrow hits or fireball cycles step the lead angle down without ever dropping below 0x0900.
constexpr int16_t shave_stallord_lead_angle(int16_t currentLead, int16_t shaveAmount) {
    if (currentLead <= 0x0900 || shaveAmount <= 0) return currentLead;
    const int next = int(currentLead) - int(shaveAmount);
    return static_cast<int16_t>(next < 0x0900 ? 0x0900 : next);
}

// Armogohma ceiling crawl: prevent 50% coin-flip from stalling across > 1 skipped corner.
constexpr bool should_force_armogohma_beam(int consecutiveSkips) {
    return consecutiveSkips >= 1;
}

// Argorok Phase 1/2 wait & fire-stream timers and Glider spiral radius.
constexpr int clamp_argorok_fly_wait(int timer) {
    return timer > 75 ? 75 : timer;
}

constexpr float clamp_argorok_spiral_radius(float radius) {
    return radius > 9200.0f ? 9200.0f : radius;
}

constexpr int clamp_argorok_breath2_timer(int timer) {
    return timer > 195 ? 195 : timer;
}

// Puppet Zelda wait timer & Dead Man's Volley lockout cap (vanilla 3 -> <= 1, 0 on dive parry).
constexpr int16_t clamp_puppet_zelda_wait(int16_t timer) {
    return timer > 65 ? int16_t(65) : timer;
}

constexpr uint8_t clamp_puppet_zelda_noball(uint8_t count, bool diveDeflected) {
    if (diveDeflected) return 0u;
    return count > 1u ? uint8_t(1u) : count;
}

// Beast Ganon portal roulette: vanilla requires 3..10 fake portals; guaranteeing mGdgateNum >= 2
// caps empty-room fake portals to at most 1..2 before Ganon charges out!
constexpr uint8_t clamp_beast_ganon_gate_count(uint8_t gateNum) {
    return gateNum < 2u ? uint8_t(2u) : gateNum;
}

constexpr int clamp_beast_ganon_wait(int timer, int cap) {
    return timer > cap ? cap : timer;
}

}  // namespace remaster::combat::temple_boss_model
