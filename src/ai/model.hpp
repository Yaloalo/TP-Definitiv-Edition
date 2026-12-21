#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

// Pure header-only shared enemy AI encounter model (zero game headers).
// Coordinates multi-enemy attack reservations, lateral flank spacing, commitment
// windows that eliminate frame-by-frame jitter, and delayed punish windows strictly
// from observable world state.
namespace remaster::ai {

enum class Role : uint8_t {
    None,
    Vanguard,
    FlankerLeft,
    FlankerRight,
    Support,
};

enum class Intent : uint8_t {
    NativeFallback,
    Approach,
    Pressure,
    FlankLeft,
    FlankRight,
    Attack,
    PunishHeal,
    Defend,
    Recover,
};

struct CapabilityProfile {
    int profileName = 0;
    float engageRange = 1400.0f;
    float attackRangeMin = 160.0f;
    float attackRangeMax = 400.0f;
    float flankPreferredRange = 460.0f;
    float supportPreferredRange = 620.0f;
    int commitTicks = 18;
    int reservationDurationTicks = 45;
    int attackCooldownTicks = 34;
    bool canFlank = true;
    bool canGuard = false;
    bool canPunishHeal = true;
    int basePriority = 10;
};

struct PlayerSnapshot {
    bool valid = false;
    bool wolf = false;
    bool attacking = false;
    bool guarding = false;
    int healingVisibleTicks = 0;
};

struct EnemyObservation {
    uint32_t actorId = 0;
    uintptr_t generation = 0;
    int profileName = 0;
    float distanceToPlayer = 9999.0f;
    int16_t relativeAngleToPlayer = 0;
    bool alive = false;
    bool alert = false;
    bool hasLineOfSight = false;
    bool inCommittedAttack = false;
    bool inDamageOrDown = false;
    bool inScriptedOrTransition = false;
};

struct Decision {
    Role role = Role::None;
    Intent intent = Intent::NativeFallback;
    bool hasAttackReservation = false;
    int16_t steerOffsetAngle = 0;
};

struct DirectorConfig {
    int maxSimultaneousAttackers = 2;
    int healReactionDelayTicks = 14;
};

class DirectorModel {
public:
    static constexpr int16_t kFlankSteerAngle = 0x2C00;
    static constexpr uint32_t kStaleObservationTicks = 3;

    void reset() {
        m_entries.clear();
        m_tick = 0;
    }

    void remove(uint32_t actorId) {
        m_entries.erase(
            std::remove_if(m_entries.begin(), m_entries.end(),
                           [actorId](const Tracked& e) { return e.obs.actorId == actorId; }),
            m_entries.end());
    }

    void observe(const EnemyObservation& obs, const CapabilityProfile& profile) {
        if (obs.actorId == 0 || obs.generation == 0) return;

        Tracked* target = nullptr;
        for (auto& entry : m_entries) {
            if (entry.obs.actorId == obs.actorId) {
                target = &entry;
                break;
            }
        }
        if (!target) {
            m_entries.push_back({});
            target = &m_entries.back();
            target->preferredFlankSide = (obs.actorId & 1U) == 0 ? Role::FlankerLeft : Role::FlankerRight;
        } else if (target->obs.generation != obs.generation) {
            *target = {};
            target->preferredFlankSide = (obs.actorId & 1U) == 0 ? Role::FlankerLeft : Role::FlankerRight;
        }

        const bool finishedAttack = target->wasCommittedAttack && !obs.inCommittedAttack;
        target->obs = obs;
        target->profile = profile;
        target->lastSeenTick = m_tick;
        target->wasCommittedAttack = obs.inCommittedAttack;

        if (!obs.alive || obs.inDamageOrDown || obs.inScriptedOrTransition ||
            !obs.alert || !obs.hasLineOfSight) {
            target->reservationTicks = 0;
            if (obs.inDamageOrDown || obs.inScriptedOrTransition) {
                target->holdTicks = 0;
            }
        } else if (finishedAttack) {
            target->reservationTicks = 0;
            target->cooldownTicks = std::max(target->cooldownTicks, profile.attackCooldownTicks);
            target->holdTicks = 0;
        }
    }

    void step(const PlayerSnapshot& player, const DirectorConfig& rawCfg) {
        ++m_tick;
        const int maxAttackers = std::clamp(rawCfg.maxSimultaneousAttackers, 1, 8);
        const int healDelay = std::max(1, rawCfg.healReactionDelayTicks);

        // Prune stale / unloaded room enemies and advance per-enemy timers.
        m_entries.erase(
            std::remove_if(m_entries.begin(), m_entries.end(),
                           [this](const Tracked& e) {
                               return (m_tick - e.lastSeenTick) > kStaleObservationTicks;
                           }),
            m_entries.end());

        for (auto& e : m_entries) {
            if (e.reservationTicks > 0 && !e.obs.inCommittedAttack) {
                --e.reservationTicks;
            }
            if (e.cooldownTicks > 0 && !e.obs.inCommittedAttack) {
                --e.cooldownTicks;
            }
            if (e.holdTicks > 0) {
                --e.holdTicks;
            }
        }

        // Count currently committed or reserved attackers first.
        int activeAttackers = 0;
        std::vector<size_t> activeIndices;
        activeIndices.reserve(m_entries.size());

        for (size_t i = 0; i < m_entries.size(); ++i) {
            auto& e = m_entries[i];
            const auto& o = e.obs;
            if (!o.alive || !o.alert || o.inScriptedOrTransition ||
                o.distanceToPlayer > e.profile.engageRange) {
                e.reservationTicks = 0;
                e.holdTicks = 0;
                e.decision = {Role::None, Intent::NativeFallback, false, 0};
                continue;
            }
            if (o.inDamageOrDown) {
                e.reservationTicks = 0;
                e.holdTicks = 0;
                e.decision = {Role::None, Intent::Recover, false, 0};
                continue;
            }
            if (!o.hasLineOfSight) {
                e.reservationTicks = 0;
            }
            if (o.inCommittedAttack || e.reservationTicks > 0) {
                ++activeAttackers;
            }
            activeIndices.push_back(i);
        }

        // Deterministically rank active pack members for vanguard slots.
        std::sort(activeIndices.begin(), activeIndices.end(), [this](size_t lhsIdx, size_t rhsIdx) {
            const auto& a = m_entries[lhsIdx];
            const auto& b = m_entries[rhsIdx];
            if (a.obs.inCommittedAttack != b.obs.inCommittedAttack) {
                return a.obs.inCommittedAttack > b.obs.inCommittedAttack;
            }
            const bool aReserved = a.reservationTicks > 0;
            const bool bReserved = b.reservationTicks > 0;
            if (aReserved != bReserved) return aReserved > bReserved;
            const bool aReady = a.cooldownTicks == 0 && a.obs.hasLineOfSight;
            const bool bReady = b.cooldownTicks == 0 && b.obs.hasLineOfSight;
            if (aReady != bReady) return aReady > bReady;
            const float aScore = static_cast<float>(a.profile.basePriority) * 45.0f - a.obs.distanceToPlayer;
            const float bScore = static_cast<float>(b.profile.basePriority) * 45.0f - b.obs.distanceToPlayer;
            if (aScore != bScore) return aScore > bScore;
            return a.obs.actorId < b.obs.actorId;
        });

        // Revoke any excess uncommitted reservation tokens (e.g. if maxSimultaneousAttackers was
        // lowered mid-encounter or another pack member entered an external committed attack).
        int committedAttackers = 0;
        for (size_t idx : activeIndices) {
            if (m_entries[idx].obs.inCommittedAttack) {
                ++committedAttackers;
            }
        }
        int allowedPending = std::max(0, maxAttackers - committedAttackers);
        activeAttackers = committedAttackers;
        for (size_t idx : activeIndices) {
            auto& e = m_entries[idx];
            if (!e.obs.inCommittedAttack && e.reservationTicks > 0) {
                if (allowedPending > 0) {
                    --allowedPending;
                    ++activeAttackers;
                } else {
                    e.reservationTicks = 0;
                }
            }
        }

        int vanguardsAssigned = 0;
        int leftFlankers = 0;
        int rightFlankers = 0;

        for (size_t idx : activeIndices) {
            auto& e = m_entries[idx];
            Role assigned = Role::Support;
            if (vanguardsAssigned < maxAttackers) {
                assigned = Role::Vanguard;
                ++vanguardsAssigned;
            } else if (e.profile.canFlank && (leftFlankers + rightFlankers) < 2) {
                if (leftFlankers < rightFlankers) {
                    assigned = Role::FlankerLeft;
                } else if (rightFlankers < leftFlankers) {
                    assigned = Role::FlankerRight;
                } else {
                    assigned = e.preferredFlankSide;
                }
                if (assigned == Role::FlankerLeft) ++leftFlankers;
                else ++rightFlankers;
                e.preferredFlankSide = assigned;
            }

            Intent desired = Intent::Pressure;
            bool reserved = e.obs.inCommittedAttack || e.reservationTicks > 0;

            if (e.obs.inCommittedAttack) {
                desired = Intent::Attack;
                reserved = true;
            } else {
                const bool canPunishHeal =
                    player.valid && player.healingVisibleTicks >= healDelay &&
                    e.profile.canPunishHeal && e.obs.hasLineOfSight &&
                    e.cooldownTicks == 0 && e.obs.distanceToPlayer <= e.profile.engageRange;

                if (canPunishHeal && (reserved || activeAttackers < maxAttackers)) {
                    if (!reserved) {
                        e.reservationTicks = std::max(1, e.profile.reservationDurationTicks);
                        reserved = true;
                        ++activeAttackers;
                    }
                    assigned = Role::Vanguard;
                    desired = Intent::PunishHeal;
                } else if (!reserved && e.profile.canGuard && player.valid && player.attacking &&
                           e.obs.distanceToPlayer <= e.profile.attackRangeMax + 90.0f) {
                    desired = Intent::Defend;
                } else if (assigned == Role::Vanguard) {
                    const bool inStrikeWindow =
                        e.obs.hasLineOfSight && e.cooldownTicks == 0 &&
                        e.obs.distanceToPlayer >= e.profile.attackRangeMin * 0.5f &&
                        e.obs.distanceToPlayer <= e.profile.attackRangeMax + 80.0f;

                    if (reserved || (inStrikeWindow && activeAttackers < maxAttackers)) {
                        if (!reserved) {
                            e.reservationTicks = std::max(1, e.profile.reservationDurationTicks);
                            reserved = true;
                            ++activeAttackers;
                        }
                        desired = Intent::Attack;
                    } else if (e.obs.distanceToPlayer > e.profile.attackRangeMax) {
                        desired = Intent::Approach;
                    } else {
                        desired = Intent::Pressure;
                    }
                } else if (assigned == Role::FlankerLeft) {
                    desired = Intent::FlankLeft;
                } else if (assigned == Role::FlankerRight) {
                    desired = Intent::FlankRight;
                } else {
                    desired = e.obs.distanceToPlayer > e.profile.supportPreferredRange + 140.0f
                                  ? Intent::Approach
                                  : Intent::Pressure;
                }
            }

            // Hold non-emergency movement intents across commitment windows so packs
            // never jitter between Approach/Flank/Pressure on boundary distances.
            if (!is_emergency_intent(desired) && !is_emergency_intent(e.decision.intent) &&
                e.holdTicks > 0 && e.decision.intent != desired) {
                desired = e.decision.intent;
            } else if (e.decision.intent != desired) {
                e.holdTicks = is_emergency_intent(desired) ? 0 : std::max(0, e.profile.commitTicks);
            }

            int16_t steer = 0;
            if (desired == Intent::FlankLeft) steer = kFlankSteerAngle;
            else if (desired == Intent::FlankRight) steer = -kFlankSteerAngle;

            e.decision = {assigned, desired, reserved, steer};
        }
    }

    Decision decision_for(uint32_t actorId, uintptr_t generation) const {
        for (const auto& e : m_entries) {
            if (e.obs.actorId == actorId && e.obs.generation == generation) {
                return e.decision;
            }
        }
        return {};
    }

    int active_reservation_count() const {
        int total = 0;
        for (const auto& e : m_entries) {
            if (e.decision.hasAttackReservation) ++total;
        }
        return total;
    }

    size_t tracked_count() const { return m_entries.size(); }

private:
    struct Tracked {
        EnemyObservation obs{};
        CapabilityProfile profile{};
        Decision decision{};
        Role preferredFlankSide = Role::FlankerLeft;
        uint32_t lastSeenTick = 0;
        int reservationTicks = 0;
        int cooldownTicks = 0;
        int holdTicks = 0;
        bool wasCommittedAttack = false;
    };

    static bool is_emergency_intent(Intent intent) {
        switch (intent) {
        case Intent::NativeFallback:
        case Intent::Attack:
        case Intent::PunishHeal:
        case Intent::Defend:
        case Intent::Recover:
            return true;
        case Intent::Approach:
        case Intent::Pressure:
        case Intent::FlankLeft:
        case Intent::FlankRight:
            return false;
        }
        return true;
    }

    std::vector<Tracked> m_entries;
    uint32_t m_tick = 0;
};

}  // namespace remaster::ai
