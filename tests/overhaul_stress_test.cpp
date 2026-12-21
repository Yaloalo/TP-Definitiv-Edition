#include <cassert>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "ai/model.hpp"
#include "combat/field_elite_model.hpp"
#include "combat/role_models.hpp"
#include "combat/stance_model.hpp"
#include "combat/temple_boss_model.hpp"
#include "progression/medallion_model.hpp"
#include "progression/model.hpp"

int main() {
    std::mt19937_64 rng(0x5450444546323032ULL);

    // 1. 50,000-step Stance Automaton adversarial fuzzing
    {
        remaster::combat::stance::State st;
        uint64_t serial = 1;
        for (int step = 0; step < 50000; ++step) {
            const uint64_t op = rng() % 5;
            const float resistance = static_cast<float>(20 + (rng() % 120));
            if (op == 0) {
                // Distinct swing
                ++serial;
                const float impact = static_cast<float>(1 + (rng() % 95));
                const int prevRecovery = st.recoveryTicks;
                const bool broke = st.contact(serial, impact, resistance);
                if (prevRecovery > 0) {
                    assert(!broke);
                }
                if (broke) {
                    assert(st.pressure == 0.0f && st.recoveryTicks == 60);
                }
            } else if (op == 1) {
                // Duplicate multi-sphere contact with same or smaller impact
                const float dupImpact = st.lastImpact * 0.5f;
                const float before = st.pressure;
                const bool broke = st.contact(st.lastAttack, dupImpact, resistance);
                assert(!broke && st.pressure == before);
            } else if (op == 2) {
                // Parry upgrade on same serial
                const float upImpact = st.lastImpact + static_cast<float>(10 + (rng() % 45));
                const int prevRecovery = st.recoveryTicks;
                const bool broke = st.contact(st.lastAttack, upImpact, resistance);
                if (prevRecovery > 0) {
                    assert(!broke);
                }
                if (broke) {
                    assert(st.pressure == 0.0f && st.recoveryTicks == 60);
                }
            } else {
                st.tick();
            }
            assert(st.pressure >= 0.0f);
            assert(st.recoveryTicks >= 0 && st.recoveryTicks <= 60);
            assert(st.quietTicks >= 0 && st.quietTicks <= 91);
        }
        // Finite convergence to 0 pressure and 0 recoveryTicks when idle
        for (int i = 0; i < 600; ++i) {
            st.tick();
        }
        assert(st.pressure == 0.0f && st.recoveryTicks == 0);
    }

    // 2. 25,000-step Shared Enemy AI Director multi-pack fuzzing
    {
        using namespace remaster::ai;
        DirectorModel director;
        CapabilityProfile profs[4]{};
        for (int i = 0; i < 4; ++i) {
            profs[i].profileName = i + 1;
            profs[i].engageRange = 1600.0f;
            profs[i].attackRangeMin = 140.0f;
            profs[i].attackRangeMax = 550.0f;
            profs[i].commitTicks = 12 + i * 3;
            profs[i].reservationDurationTicks = 35 + i * 5;
            profs[i].attackCooldownTicks = 24 + i * 4;
            profs[i].canFlank = (i % 2) == 0;
            profs[i].canGuard = (i % 2) == 1;
            profs[i].canPunishHeal = true;
            profs[i].basePriority = 10 + i * 10;
        }

        bool committed[8]{};
        uintptr_t gens[8]{1, 1, 1, 1, 1, 1, 1, 1};
        for (int step = 0; step < 25000; ++step) {
            const int maxAttackers = 1 + static_cast<int>(rng() % 3);
            DirectorConfig cfg{maxAttackers, 14};
            PlayerSnapshot player{
                .valid = (rng() % 20) != 0,
                .wolf = (rng() % 6) == 0,
                .attacking = (rng() % 4) == 0,
                .guarding = (rng() % 4) == 0,
                .healingVisibleTicks = (rng() % 10) == 0 ? 20 : 0,
            };

            if ((rng() % 200) == 0) {
                director.reset();
                for (bool& c : committed) c = false;
            }

            int externallyCommitted = 0;
            for (uint32_t id = 1; id <= 7; ++id) {
                if ((rng() % 50) == 0) {
                    ++gens[id];
                    committed[id] = false;
                }
                if ((rng() % 30) == 0) {
                    director.remove(id);
                    committed[id] = false;
                    continue;
                }
                // Enemy only starts a committed attack if it previously held a reservation
                const Decision prev = director.decision_for(id, gens[id]);
                if (committed[id] && (rng() % 4) == 0) {
                    committed[id] = false;
                } else if (!committed[id] && prev.hasAttackReservation && (rng() % 3) == 0) {
                    committed[id] = true;
                }

                EnemyObservation obs{};
                obs.actorId = id;
                obs.generation = gens[id];
                obs.profileName = profs[id % 4].profileName;
                obs.distanceToPlayer = 120.0f + static_cast<float>(rng() % 1700);
                obs.relativeAngleToPlayer = static_cast<int16_t>(rng() & 0xFFFF);
                obs.alive = (rng() % 25) != 0;
                obs.alert = (rng() % 10) != 0;
                obs.hasLineOfSight = (rng() % 8) != 0;
                obs.inDamageOrDown = (rng() % 12) == 0;
                obs.inScriptedOrTransition = (rng() % 20) == 0;
                if (!obs.alive || !obs.alert || obs.inDamageOrDown || obs.inScriptedOrTransition ||
                    obs.distanceToPlayer > profs[id % 4].engageRange) {
                    committed[id] = false;
                }
                obs.inCommittedAttack = committed[id];
                if (obs.inCommittedAttack) ++externallyCommitted;
                director.observe(obs, profs[id % 4]);

                if (obs.inDamageOrDown || obs.inScriptedOrTransition || !obs.alive) {
                    committed[id] = false;
                }
            }

            director.step(player, cfg);
            const int activeRes = director.active_reservation_count();
            // Active reservations can never exceed max(maxAttackers, already-committed)!
            assert(activeRes <= std::max(maxAttackers, externallyCommitted));
        }
    }

    // 3. 25,000-step ItemPressureTracker anti-stunlock cooldown & generation-reset fuzzing
    {
        using namespace remaster::combat::roles;
        ItemPressureTracker tracker;
        uintptr_t gens[6]{1, 1, 1, 1, 1, 1};
        uint64_t lastSerial = 0;
        for (int step = 0; step < 25000; ++step) {
            const uint32_t id = 1 + static_cast<uint32_t>(rng() % 5);
            const auto item = static_cast<CombatItem>(1 + (rng() % 7));
            if ((rng() % 80) == 0) {
                ++gens[id];  // respawned actor sharing slot ID
            }
            const int cdBefore = tracker.remaining_cooldown(id, gens[id], item);
            const auto eval = tracker.try_apply(id, gens[id], item);
            if (cdBefore > 0) {
                assert(!eval.accepted);
            } else {
                assert(eval.accepted);
                assert(eval.syntheticSerial > lastSerial);
                lastSerial = eval.syntheticSerial;
                assert(tracker.remaining_cooldown(id, gens[id], item) == spec_for_item(item).cooldownTicks);
            }
            if ((rng() % 3) == 0) {
                tracker.tick();
            }
        }
    }

    // 4. 20,000-step Progression Conservation & TDF3 Binary Encode/Decode Round-Trip Fuzzing
    {
        remaster::progression::Model m;
        m.migrate_growth(15);
        for (int step = 0; step < 20000; ++step) {
            switch (rng() % 7) {
            case 0:
                m.add_growth(static_cast<uint32_t>(rng() % 7));
                break;
            case 1:
                m.allocate((rng() & 1U) != 0);
                break;
            case 2:
                m.exchange((rng() & 1U) != 0);
                break;
            case 3: {
                const std::string check = "chk_" + std::to_string(rng() % 120);
                const uint8_t item = (rng() & 1U) ? 0x13 : 0x14;
                const bool first = !m.claimed.contains(check);
                const bool ok = m.claim(check.c_str(), item);
                assert(ok == first);
                break;
            }
            case 4:
                m.refill(3, 8);
                break;
            case 5:
                m.spend(3, 8);
                break;
            default: {
                m.bottleSlot = (rng() & 1U) ? 255u : static_cast<uint32_t>(11 + (rng() % 4));
                m.rareRupees = static_cast<uint32_t>(rng() % 5000);
                m.relics[0] = static_cast<uint32_t>(rng() % 64);
                m.relics[1] = static_cast<uint32_t>(rng() % 64);
                m.relics[2] = static_cast<uint32_t>(rng() % 16);
                m.wardCharges = static_cast<uint32_t>(rng() % 4);
                m.wardReady = (rng() & 1U) != 0;
                const int slot = static_cast<int>(rng() & 1U);
                const auto med = remaster::progression::medallion_model::from_index(
                    static_cast<int>(rng() % 5));
                remaster::progression::medallion_model::set_slot(m, slot, med);
                assert(remaster::progression::medallion_model::valid_mask(m.equippedMedallions));
                const auto bytes = remaster::progression::encode(m);
                remaster::progression::Model decoded;
                assert(remaster::progression::decode(bytes, decoded));
                assert(decoded.growthFragments == m.growthFragments);
                assert(decoded.healthPoints == m.healthPoints);
                assert(decoded.staminaPoints == m.staminaPoints);
                assert(decoded.bottleSlot == m.bottleSlot);
                assert(decoded.claimed == m.claimed);
                assert(decoded.rareRupees == m.rareRupees);
                assert(decoded.relics == m.relics);
                assert(decoded.equippedMedallions == m.equippedMedallions);
                break;
            }
            }
            assert(m.healthPoints <= 17 && m.staminaPoints <= 5);
            assert(m.healthPoints + m.staminaPoints + m.unassigned() == m.growth_points());
            assert(m.native_max_life() >= 15 && m.native_max_life() <= 100);
        }

        // Verify corrupt TDF4 medallion bitmask (> 2 bits set) is strictly rejected by decode()!
        remaster::progression::Model corruptSrc;
        corruptSrc.equippedMedallions = 0x03;  // 2 bits -> valid TDF4
        auto raw = remaster::progression::encode(corruptSrc);
        raw[raw.size() - 4] = 0x07;  // 3 bits -> invalid!
        remaster::progression::Model rejected;
        assert(!remaster::progression::decode(raw, rejected));
    }

    // 5. 40,000-step Temple Boss Pacing & Hyrule Field Night Elite Isolation/Bounty Fuzzing
    {
        using namespace remaster::combat::temple_boss_model;
        using namespace remaster::combat::field_elite_model;

        remaster::progression::Model bountySave;
        bountySave.migrate_growth(15);
        for (int step = 0; step < 40000; ++step) {
            const int timer = static_cast<int>(rng() % 260);
            const int clampedBliz = clamp_blizzeta_ceiling_timer(timer);
            if (timer == 150) assert(clampedBliz == 150);
            if (timer > 85 && timer < 150) assert(clampedBliz == 55);

            const int16_t lead = static_cast<int16_t>(0x0900 + (rng() % 0x4000));
            const int16_t shaved = shave_stallord_lead_angle(lead, static_cast<int16_t>(rng() % 0x1000));
            assert(shaved >= 0x0900 && shaved <= lead);
            assert(clamp_beast_ganon_gate_count(static_cast<uint8_t>(rng() % 8)) >= 2);
            assert(clamp_puppet_zelda_noball(static_cast<uint8_t>(rng() % 6), false) <= 1);
            assert(clamp_puppet_zelda_noball(static_cast<uint8_t>(rng() % 6), true) == 0);

            GateInput g{};
            g.isHyruleField = (rng() % 4) != 0;
            g.isNight = (rng() & 1U) != 0;
            g.gameplayRunning = (rng() % 5) != 0;
            g.layer = static_cast<int>(rng() % 16);
            g.room = static_cast<int>(rng() % 17);
            g.dungeonsCleared = static_cast<int>(rng() % 8);
            g.escortActive = (rng() % 7) == 0;
            g.midnaDesperateHour = (rng() % 9) == 0;
            g.twilightRoom = (rng() % 8) == 0;
            g.specialHorseBattle = (rng() % 11) == 0;
            g.isMounted = (rng() % 3) == 0;
            g.cooldownTicks = (rng() % 3 == 0) ? 0 : static_cast<int>(rng() % 500);
            g.activeCount = (rng() % 4 == 0) ? 0 : 1;

            const PatrolKind kind = select_patrol_kind(g);
            if (kind != PatrolKind::None) {
                assert(g.isHyruleField && g.isNight && g.gameplayRunning);
                assert(!g.escortActive && !g.midnaDesperateHour && !g.twilightRoom && !g.specialHorseBattle);
                assert((g.layer == 0 || g.layer == 6) && g.room != 0 && g.room != 7 && g.room != 8);
                assert(g.dungeonsCleared >= 1);
                if (g.isMounted) assert(kind == PatrolKind::MountedBulblinRaiders);
                if (kind == PatrolKind::DarknutCaptain) assert(g.dungeonsCleared >= 3);
                if (kind == PatrolKind::StalfosNightGuard) assert(g.dungeonsCleared >= 2 && g.room != 7);
            }

            const int sector = static_cast<int>(rng() % 17);
            const bool alreadyClaimed = bountySave.claimed.contains(bounty_claim_key(sector));
            const uint32_t rupeesBefore = bountySave.rareRupees;
            const auto res = award_patrol_bounty(bountySave, sector, 3, 8);
            if (!valid_open_field_room(sector) || alreadyClaimed) {
                assert(!res.firstClearInSector && res.rareRupeesGranted == 0 && res.growthFragmentsGranted == 0);
                assert(bountySave.rareRupees == rupeesBefore);
            } else {
                assert(res.firstClearInSector && res.rareRupeesGranted == kBountyRareRupees);
            }
        }
    }

    return 0;
}
