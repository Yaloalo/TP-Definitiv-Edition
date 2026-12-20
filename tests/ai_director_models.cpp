#include <cassert>
#include <cstdint>

#include "ai/model.hpp"

namespace {

using namespace remaster::ai;

CapabilityProfile make_profile(int id = 1, int priority = 20, bool canGuard = true) {
    CapabilityProfile p{};
    p.profileName = id;
    p.engageRange = 1400.0f;
    p.attackRangeMin = 160.0f;
    p.attackRangeMax = 420.0f;
    p.flankPreferredRange = 460.0f;
    p.supportPreferredRange = 600.0f;
    p.commitTicks = 8;
    p.reservationDurationTicks = 12;
    p.attackCooldownTicks = 10;
    p.canFlank = true;
    p.canGuard = canGuard;
    p.canPunishHeal = true;
    p.basePriority = priority;
    return p;
}

EnemyObservation make_obs(uint32_t id, uintptr_t gen, float dist = 300.0f) {
    EnemyObservation o{};
    o.actorId = id;
    o.generation = gen;
    o.profileName = 1;
    o.distanceToPlayer = dist;
    o.relativeAngleToPlayer = 0;
    o.alive = true;
    o.alert = true;
    o.hasLineOfSight = true;
    o.inCommittedAttack = false;
    o.inDamageOrDown = false;
    o.inScriptedOrTransition = false;
    return o;
}

void test_bounded_reservations_and_pack_roles() {
    DirectorModel model;
    const auto prof = make_profile();
    const DirectorConfig cfg{.maxSimultaneousAttackers = 2, .healReactionDelayTicks = 14};
    const PlayerSnapshot player{.valid = true};

    // Five alert enemies in strike range: at most two receive Attack reservations;
    // two spread to opposite flanks; the fifth stays in Support spacing.
    for (uint32_t i = 1; i <= 5; ++i) {
        model.observe(make_obs(i, 0x1000 + i, 260.0f + float(i) * 15.0f), prof);
    }
    model.step(player, cfg);

    assert(model.active_reservation_count() == 2);
    const auto d1 = model.decision_for(1, 0x1001);
    const auto d2 = model.decision_for(2, 0x1002);
    const auto d3 = model.decision_for(3, 0x1003);
    const auto d4 = model.decision_for(4, 0x1004);
    const auto d5 = model.decision_for(5, 0x1005);

    assert(d1.role == Role::Vanguard && d1.intent == Intent::Attack && d1.hasAttackReservation);
    assert(d2.role == Role::Vanguard && d2.intent == Intent::Attack && d2.hasAttackReservation);
    assert(!d3.hasAttackReservation && !d4.hasAttackReservation && !d5.hasAttackReservation);
    assert((d3.role == Role::FlankerLeft && d4.role == Role::FlankerRight) ||
           (d3.role == Role::FlankerRight && d4.role == Role::FlankerLeft));
    assert(d3.steerOffsetAngle == -d4.steerOffsetAngle && d3.steerOffsetAngle != 0);
    assert(d5.role == Role::Support && d5.intent == Intent::Pressure);
}

void test_reservation_release_and_rotation() {
    DirectorModel model;
    const auto prof = make_profile();
    const DirectorConfig cfg{.maxSimultaneousAttackers = 1, .healReactionDelayTicks = 14};
    const PlayerSnapshot player{.valid = true};

    auto e1 = make_obs(1, 0x2001, 280.0f);
    auto e2 = make_obs(2, 0x2002, 310.0f);
    model.observe(e1, prof);
    model.observe(e2, prof);
    model.step(player, cfg);
    assert(model.decision_for(1, 0x2001).hasAttackReservation);
    assert(!model.decision_for(2, 0x2002).hasAttackReservation);

    // Enemy 1 commits to native attack animation, then finishes it -> enters cooldown,
    // immediately rotating Enemy 2 into Vanguard Attack reservation!
    e1.inCommittedAttack = true;
    model.observe(e1, prof);
    model.observe(e2, prof);
    model.step(player, cfg);
    assert(model.decision_for(1, 0x2001).intent == Intent::Attack);

    e1.inCommittedAttack = false;
    model.observe(e1, prof);
    model.observe(e2, prof);
    model.step(player, cfg);
    assert(!model.decision_for(1, 0x2001).hasAttackReservation);
    assert(model.decision_for(2, 0x2002).hasAttackReservation);
    assert(model.decision_for(2, 0x2002).intent == Intent::Attack);

    // Knockdown / damage immediately drops Enemy 2's reservation.
    e2.inDamageOrDown = true;
    model.observe(e1, prof);
    model.observe(e2, prof);
    model.step(player, cfg);
    assert(model.decision_for(2, 0x2002).intent == Intent::Recover);
    assert(!model.decision_for(2, 0x2002).hasAttackReservation);

    // Actor-pointer generation recycling never inherits an old reservation.
    auto recycled = make_obs(2, 0x9999, 900.0f);
    model.observe(recycled, prof);
    model.step(player, cfg);
    assert(model.decision_for(2, 0x2002).intent == Intent::NativeFallback);
    assert(!model.decision_for(2, 0x9999).hasAttackReservation);

    // Explicit deletion and stale-tick pruning clean up entries cleanly.
    model.remove(1);
    assert(model.tracked_count() == 1);
    for (int i = 0; i < 5; ++i) model.step(player, cfg);
    assert(model.tracked_count() == 0);
}

void test_delayed_observable_heal_punish() {
    DirectorModel model;
    const auto prof = make_profile();
    const DirectorConfig cfg{.maxSimultaneousAttackers = 1, .healReactionDelayTicks = 14};

    // Enemy outside ordinary strike range (650 units), player begins healing animation.
    auto e1 = make_obs(1, 0x3001, 650.0f);
    PlayerSnapshot player{.valid = true, .healingVisibleTicks = 5};

    // Before reaction delay expires: approaches normally, does NOT prematurely punish heal.
    model.observe(e1, prof);
    model.step(player, cfg);
    assert(model.decision_for(1, 0x3001).intent == Intent::Approach);
    assert(!model.decision_for(1, 0x3001).hasAttackReservation);

    // Without line of sight, cannot punish heal even past reaction delay.
    player.healingVisibleTicks = 16;
    e1.hasLineOfSight = false;
    model.observe(e1, prof);
    model.step(player, cfg);
    assert(model.decision_for(1, 0x3001).intent != Intent::PunishHeal);

    // Visible healing past reaction delay with line of sight triggers PunishHeal reservation.
    e1.hasLineOfSight = true;
    model.observe(e1, prof);
    model.step(player, cfg);
    assert(model.decision_for(1, 0x3001).intent == Intent::PunishHeal);
    assert(model.decision_for(1, 0x3001).hasAttackReservation);
}

void test_commitment_window_prevents_jitter() {
    DirectorModel model;
    auto prof = make_profile(1, 20, true);
    prof.commitTicks = 6;
    const DirectorConfig cfg{.maxSimultaneousAttackers = 1, .healReactionDelayTicks = 14};
    const PlayerSnapshot player{.valid = true};

    // Enemy 1 holds the sole attack slot so Enemy 2 is in non-attack movement.
    auto e1 = make_obs(1, 0x4001, 260.0f);
    auto e2 = make_obs(2, 0x4002, 430.0f);
    auto e3 = make_obs(3, 0x4003, 440.0f);
    auto e4 = make_obs(4, 0x4004, 760.0f); // Support at boundary of 600 + 140 = 740

    model.observe(e1, prof);
    model.observe(e2, prof);
    model.observe(e3, prof);
    model.observe(e4, prof);
    model.step(player, cfg);
    assert(model.decision_for(4, 0x4004).intent == Intent::Approach);

    // Small boundary oscillation (760 -> 735) within commitTicks holds Approach instead of jittering.
    e4.distanceToPlayer = 735.0f;
    model.observe(e1, prof);
    model.observe(e2, prof);
    model.observe(e3, prof);
    model.observe(e4, prof);
    model.step(player, cfg);
    assert(model.decision_for(4, 0x4004).intent == Intent::Approach);

    // Emergency transition (taking damage) preempts commitment window immediately.
    e4.inDamageOrDown = true;
    model.observe(e1, prof);
    model.observe(e2, prof);
    model.observe(e3, prof);
    model.observe(e4, prof);
    model.step(player, cfg);
    assert(model.decision_for(4, 0x4004).intent == Intent::Recover);
}

}  // namespace

int main() {
    test_bounded_reservations_and_pack_roles();
    test_reservation_release_and_rotation();
    test_delayed_observable_heal_punish();
    test_commitment_window_prevents_jitter();
    return 0;
}
