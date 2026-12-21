# Formal Verification Suite (Lean 4 + Z3 SMT)

This directory contains machine-checked formal proofs of the core **TP Definitive Overhaul (`1.0.0`)** state machines and arithmetic rules, complemented by automated Z3 SMT equivalence/safety proofs in [`tests/formal_z3_proofs.py`](../tests/formal_z3_proofs.py) and 160,000+ randomized adversarial state-transition stress tests in [`tests/overhaul_stress_test.cpp`](../tests/overhaul_stress_test.cpp).

## What Is Formally Proved (`formal/OverhaulProofs.lean` & `tests/formal_z3_proofs.py`)

All 22 theorems in [`OverhaulProofs.lean`](OverhaulProofs.lean) are constructively verified by the **Lean 4 kernel with zero `sorry` axioms**:

1. **Stance & Timed-Parry Automaton (`src/combat/stance_model.hpp`)**
   - `contact_duplicate_noop`: Multi-sphere collider hits sharing the same swing serial (`impact ≤ lastImpact`) never double-count posture pressure or refresh recovery.
   - `contact_parry_upgrade_equiv`: A Shield Attack bash (`B`) upgraded on the same swing serial by a Timed Parry (`P > B`) produces the exact same break/pressure state as a single contact of `P`.
   - `contact_break_resets` & `contact_locked_during_recovery`: Every posture break resets pressure to `0` and enforces a `60`-tick recovery lock during which no attack can accumulate pressure or chain-stunlock.
   - `tick_preserves_valid` & `idle_decay_converges`: Pressure is strictly non-negative, timers remain bounded, and idle enemies converge back to `0` pressure in finite ticks.

2. **Curated 8-Tear Vessels & Paired-Bead HUD (`src/pacing/tears.cpp`)**
   - `reconcile_fresh_grants_eight`: Acquiring a fresh Vessel pre-marks all 8 curated filler Tears (`0 → 8`), leaving 8 Tears to collect live.
   - `reconcile_preserves_cap14`: Mid-save reconciliation never exceeds `14/16`, proving Tear #15 (Lanayru `F_0005` Twilit Bloat trigger) and Tear #16 (regional completion) are never skipped.
   - `reconcile_idempotent`: Reconciliation is strictly idempotent (`reconcile (reconcile s) = reconcile s`) across room reloads, stage warps, and save loads.
   - `visualBeads_properties` & `flash_index_in_bounds`: The paired-bead HUD maps `8..16 → 0..16` in exact `+2` steps and prevents out-of-bounds `field_0x62c[0..15]` flash writes when `visual = 0`.

3. **Shared Heart/Stamina Blessings & Ordon Spring Respec (`src/progression/model.hpp`)**
   - `blessing_conservation` & `runGrowthTrace_preserves_valid`: Across arbitrary-length sequences (`List GrowthOp`) of fragment pickups, Heart/Stamina allocations, and Ordon Spring exchanges, `health + stamina + unassigned = fragments / 5`, `health ≤ 17`, `stamina ≤ 5`, and `15 ≤ nativeMaxLife ≤ 100`.
   - `exchange_reversible`: Every successful Ordon Spring Heart ↔ Stamina exchange has an exact lossless inverse.

4. **Shared Enemy AI Director Over Unbounded N-Enemy Packs (`src/ai/model.hpp`)**
   - `director_cap_arbitrary_pack`: Proved by induction over arbitrary-length `List EnemySlot` packs (`∀ N`), active attack reservations never exceed `max(maxSimultaneousAttackers, committedCount)`, even when `maxSimultaneousAttackers` is lowered mid-encounter.
   - `ineligible_never_reserved`: Dead, unalert, out-of-range, damaged/downed, or cutscene-locked enemies never hold an attack reservation.

5. **Boss Duel & Zora Armor Arithmetic Bounds (`src/combat/boss_duels.cpp`, `src/combat/damage.cpp`)**
   - `king_bulblin_no_premature_kill`: Posture breaks on King Bulblin strictly preserve `field_0xfcc < maxDowns` (`4` in Desert, `6` in Castle), never triggering premature fight-end cutscenes.
   - `zora_mitigation_bounds`: For all unbounded positive incoming damages (`dmg ≥ 1`) and difficulty multipliers (`≥ 1.0x`), Zora Armor's 15% physical resistance satisfies `1 ≤ mitigated ≤ scaled` (no 0-damage immortality bug on 1-quarter-heart hits).

6. **Relic Medallions 2-Slot Buildcraft (`src/progression/medallion_model.hpp`)**
   - `medallion_slot_invariants`: Across all unlock masks, equipped bitmasks, slot indices, and choices, `popcount ≤ 2`, unowned medallions can never be equipped, and Slot 1 & Slot 2 never hold duplicates.

7. **Active Temple Boss Safety (`src/combat/temple_boss_model.hpp`)**
   - `blizzeta_icicle_revival_preserved`: Blizzeta Phase 2 ceiling hover clamping strictly preserves frame `150` (`createIcecleRevival`) while compressing post-revival dead hover (`86..149 → 55`).

8. **Hyrule Field Night Elite Patrols & Non-Farmable Bounties (`src/combat/field_elite_model.hpp`)**
   - `field_patrol_story_and_room_safety`: Night patrols never spawn during Telma's Wagon Escort, Midna's Desperate Hour, Twilight, King Bulblin's bridge/field duel, or excluded/bridge rooms (`0, 7, 8, ≥16`).
   - `field_bounty_non_farmable`: Sector bounties award Rare Rupees and Growth Fragments at most once per sector across unbounded repeat night victories.

9. **Wolf Lunge Counter & Twilight Flash Safety (`src/combat/wolf_combat.cpp`)**
   - `wolf_combat_and_twilight_flash_safety`: Wolf Lunge Counters never fire while Wolf Link is latched onto an enemy (`PROC_WOLF_BITE_DAMAGE` / hang-bite), and `R + Y` Twilight Flash never fires before `M_077` (Master Sword) or without `EventManager::isOrderOK()`.

## Scope & Honest Boundary

- **Formally proved (Lean 4 + Z3)**: Pure state-transition automata, conservation laws, idempotence, array-index bounds, and integer/rational damage/posture formulas over unbounded domains.
- **Runtime-verified (CTest + Exact-Host ABI Audit + 20-Check Live Dusklight Engine Playtest)**: Symbol linkage against Dusklight `v2.0.3`, GameCube/PC actor vtable/field interactions, J3D animation state transitions, and live 3D stage execution against `TP_GZ2P01_Europe.rvz`.

## Running Locally

```bash
# 1. Lean 4 kernel verification (22 theorems, zero sorrys)
~/.elan/bin/lake --dir formal build

# 2. Z3 SMT formal proof suite + 160,000-transition C++ stress fuzzer (also part of CTest / tools/qa.py)
ctest --test-dir build -R "formal_lean4_proofs|formal_z3_proofs|overhaul_stress" --output-on-failure
```
