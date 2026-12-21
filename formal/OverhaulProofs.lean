/-!
# TP Definitive Overhaul — Machine-Checked Lean 4 Formal Proofs

This module constructively proves the core safety, conservation, idempotence,
and bound invariants of the TP Definitive Overhaul state machines over
unbounded execution traces and arbitrary-size enemy packs (zero `sorry`s):

1. **Stance & Parry Automaton (`src/combat/stance_model.hpp`)**
   - Multi-sphere duplicate-serial idempotence (`contact_duplicate_noop`)
   - Shield-bash → timed-parry upgrade equivalence (`contact_parry_upgrade_equiv`)
   - Posture-break reset & 60-tick recovery lock (`contact_break_resets`, `contact_locked_during_recovery`)
   - Non-negativity, timer bounds, strict quiet decay, and finite idle convergence (`tick_preserves_valid`, `idle_decay_converges`)

2. **Curated 8-Tear Vessels & Paired-Bead HUD (`src/pacing/tears.cpp`)**
   - Fresh Vessel pre-marks exactly 8 filler Tears (`reconcile_fresh_grants_eight`)
   - Late-region safety cap (`≤ 14/16`) preserving Lanayru Tear #15 Twilit Bloat (`F_0005`) and Tear #16 completion (`reconcile_preserves_cap14`)
   - Strict idempotence across room/stage/save reloads (`reconcile_idempotent`)
   - Even `0..16` paired-bead HUD bijection & `field_0x62c[0..15]` flash index safety (`visualBeads_properties`, `flash_index_in_bounds`)

3. **Shared Heart/Stamina Blessings & Ordon Spring Respec (`src/progression/model.hpp`)**
   - Exact blessing conservation (`health + stamina + unassigned = fragments / 5`) and life/stamina caps (`blessing_conservation`)
   - Inductive invariance across unbounded `List GrowthOp` traces (`runGrowthTrace_preserves_valid`)
   - Lossless bidirectional Ordon Spring respec reversibility (`exchange_reversible`)

4. **Shared Enemy AI Director Over Unbounded N-Enemy Packs (`src/ai/model.hpp`)**
   - Simultaneous-attacker reservation cap over arbitrary-length `List EnemySlot` packs, including mid-fight `maxSimultaneousAttackers` reductions (`director_cap_arbitrary_pack`)
   - Zero-reservation guarantee for dead, unalert, damaged, or cutscene-locked enemies (`ineligible_never_reserved`)

5. **Boss Duel & Zora Armor Arithmetic Safety (`src/combat/boss_duels.cpp`, `src/combat/damage.cpp`)**
   - King Bulblin posture-break down counter never triggers premature fight-end (`king_bulblin_no_premature_kill`)
   - Zora Armor 15% physical mitigation never produces 0-damage immortality (`1 ≤ mitigated ≤ scaled`) for all unbounded positive damages and difficulty multipliers (`zora_mitigation_bounds`)
-/

namespace OverhaulProofs

/-! ## 1. Stance & Timed-Parry Automaton (`combat::stance::State`)
    Pressure and impact are represented in exact half-units (`2x`, so `0.5f` decay = `1`). -/

structure StanceState where
  pressure2x    : Int := 0
  lastImpact2x  : Int := 0
  lastAttack    : Nat := 0
  quietTicks    : Nat := 0
  recoveryTicks : Nat := 0
  deriving DecidableEq, Repr

def StanceValid (s : StanceState) : Prop :=
  0 ≤ s.pressure2x ∧ 0 ≤ s.lastImpact2x ∧ s.quietTicks ≤ 91 ∧ s.recoveryTicks ≤ 60

def stanceContact (s : StanceState) (attack : Nat) (impact2x resistance2x : Int) : Bool × StanceState :=
  if attack = 0 ∨ impact2x ≤ 0 ∨ s.recoveryTicks > 0 then
    (false, s)
  else
    let added := if attack = s.lastAttack then max 0 (impact2x - s.lastImpact2x) else impact2x
    if added ≤ 0 then
      (false, s)
    else if s.pressure2x + added < max 2 resistance2x then
      (false, { s with pressure2x := s.pressure2x + added, lastImpact2x := impact2x, lastAttack := attack, quietTicks := 0 })
    else
      (true, { s with pressure2x := 0, lastImpact2x := impact2x, lastAttack := attack, quietTicks := 0, recoveryTicks := 60 })

def stanceTick (s : StanceState) : StanceState :=
  { s with
    pressure2x := if min 91 (s.quietTicks + 1) > 90 then max 0 (s.pressure2x - 1) else s.pressure2x
    quietTicks := min 91 (s.quietTicks + 1)
    recoveryTicks := if s.recoveryTicks > 0 then s.recoveryTicks - 1 else 0 }

/-- Duplicate hurt-sphere hits from the same swing serial with `impact ≤ lastImpact` never double-count. -/
theorem contact_duplicate_noop (s : StanceState) (impact2x res2x : Int)
    (_hAtk : s.lastAttack > 0) (hDup : impact2x ≤ s.lastImpact2x) :
    stanceContact s s.lastAttack impact2x res2x = (false, s) := by
  dsimp only [stanceContact]
  split
  · rfl
  · simp only [↓reduceIte]
    have hMax : max (0 : Int) (impact2x - s.lastImpact2x) ≤ 0 := by omega
    simp [hMax]

/-- Shield Attack bash (`bash2x`) upgraded on the same serial by a Timed Parry (`parry2x > bash2x`)
    produces the exact same result and pressure as a single contact of `parry2x`. -/
theorem contact_parry_upgrade_equiv (s : StanceState) (attack : Nat) (bash2x parry2x res2x : Int)
    (hRec : s.recoveryTicks = 0)
    (hAtk : attack > 0)
    (hFresh : attack ≠ s.lastAttack)
    (hBash : 0 < bash2x)
    (hUpgrade : bash2x < parry2x)
    (hNoBreak1 : (stanceContact s attack bash2x res2x).1 = false) :
    stanceContact (stanceContact s attack bash2x res2x).2 attack parry2x res2x =
      stanceContact s attack parry2x res2x := by
  have hAtkNe : ¬(attack = 0) := by omega
  have hBashNotLe : ¬(bash2x ≤ 0) := by omega
  have hParryNotLe : ¬(parry2x ≤ 0) := by omega
  have hDiffNotLe : ¬(max (0 : Int) (parry2x - bash2x) ≤ 0) := by omega
  have hSumEq : s.pressure2x + bash2x + max 0 (parry2x - bash2x) = s.pressure2x + parry2x := by omega
  have hBelow : s.pressure2x + bash2x < max 2 res2x := by
    simp [stanceContact, hAtkNe, hRec, hFresh, hBashNotLe] at hNoBreak1
    split at hNoBreak1
    · assumption
    · simp at hNoBreak1
  simp [stanceContact, hAtkNe, hRec, hFresh, hBashNotLe, hParryNotLe, hBelow, hDiffNotLe, hSumEq]

/-- Every posture break resets pressure to 0 and locks recoveryTicks to 60. -/
theorem contact_break_resets (s s' : StanceState) (attack : Nat) (impact2x res2x : Int)
    (hBreak : stanceContact s attack impact2x res2x = (true, s')) :
    s'.pressure2x = 0 ∧ s'.recoveryTicks = 60 := by
  dsimp only [stanceContact] at hBreak
  by_cases h1 : attack = 0 ∨ impact2x ≤ 0 ∨ s.recoveryTicks > 0
  · simp [h1] at hBreak
  · simp only [h1, ↓reduceIte] at hBreak
    by_cases hEq : attack = s.lastAttack
    · simp only [hEq, ↓reduceIte] at hBreak
      split at hBreak
      · simp at hBreak
      · split at hBreak
        · simp at hBreak
        · injection hBreak with _ hState; subst hState; exact ⟨rfl, rfl⟩
    · simp only [hEq, ↓reduceIte] at hBreak
      split at hBreak
      · simp at hBreak
      · split at hBreak
        · simp at hBreak
        · injection hBreak with _ hState; subst hState; exact ⟨rfl, rfl⟩

/-- While `recoveryTicks > 0`, no hit can accumulate posture or re-trigger a stance break. -/
theorem contact_locked_during_recovery (s : StanceState) (attack : Nat) (impact2x res2x : Int)
    (hLock : s.recoveryTicks > 0) :
    stanceContact s attack impact2x res2x = (false, s) := by
  dsimp only [stanceContact]
  have hCond : attack = 0 ∨ impact2x ≤ 0 ∨ s.recoveryTicks > 0 := Or.inr (Or.inr hLock)
  simp [hCond]

/-- `stanceTick` preserves non-negativity and timer bounds, and strictly decays positive pressure once quiet. -/
theorem tick_preserves_valid (s : StanceState) (h : StanceValid s) :
    StanceValid (stanceTick s) ∧
    (s.quietTicks ≥ 90 → s.pressure2x > 0 → (stanceTick s).pressure2x < s.pressure2x) := by
  rcases h with ⟨hp, hli, hq, hr⟩
  dsimp only [StanceValid, stanceTick]
  refine ⟨⟨?_, hli, ?_, ?_⟩, ?_⟩
  · split <;> omega
  · omega
  · split <;> omega
  · intro hq90 hpPos
    split <;> omega

def iterateTick : Nat → StanceState → StanceState
  | 0, s => s
  | n + 1, s => iterateTick n (stanceTick s)

/-- Once quiet (`quietTicks ≥ 90`), `n` idle ticks converge any `pressure2x ≤ n` strictly to `0`. -/
theorem idle_decay_converges : ∀ (n : Nat) (s : StanceState),
    0 ≤ s.pressure2x → s.pressure2x ≤ (n : Int) → s.quietTicks ≥ 90 →
    (iterateTick n s).pressure2x = 0
  | 0, s, hLow, hHigh, _ => by
      dsimp only [iterateTick]
      simp at hHigh
      omega
  | n + 1, s, hLow, hHigh, hQuiet => by
      dsimp only [iterateTick]
      have hCast : ((n + 1 : Nat) : Int) = (n : Int) + 1 := by simp
      rw [hCast] at hHigh
      have hNextQuiet : (stanceTick s).quietTicks ≥ 90 := by
        dsimp only [stanceTick]; omega
      have hNextLow : 0 ≤ (stanceTick s).pressure2x := by
        dsimp only [stanceTick]; split <;> omega
      have hNextHigh : (stanceTick s).pressure2x ≤ (n : Int) := by
        dsimp only [stanceTick]; split <;> omega
      exact idle_decay_converges n (stanceTick s) hNextLow hNextHigh hNextQuiet


/-! ## 2. Curated 8-Tear Vessels & Paired-Bead HUD (`pacing::tears`) -/

@[simp] def reconcileList : Nat → List Bool → Nat × List Bool
  | count, [] => (count, [])
  | count, tb :: rest =>
      if count < 14 ∧ tb = false then
        ((reconcileList (count + 1) rest).1, true :: (reconcileList (count + 1) rest).2)
      else
        ((reconcileList count rest).1, tb :: (reconcileList count rest).2)

def visualBeads (internalCount : Nat) : Nat :=
  if internalCount ≤ 8 then 0 else min ((internalCount - 8) * 2) 16

/-- Acquiring a fresh Vessel (`count = 0`, 8 unmarked filler Tears) pre-marks all 8 filler Tears (`count = 8`). -/
theorem reconcile_fresh_grants_eight :
    reconcileList 0 (List.replicate 8 false) = (8, List.replicate 8 true) := by
  decide

/-- Reconciling over any filler table when `count ≤ 14` never exceeds `14`
    (preserving Tear #15 Lanayru `F_0005` Twilit Bloat trigger and Tear #16 completion). -/
theorem reconcile_preserves_cap14 : ∀ (tbs : List Bool) (count : Nat),
    count ≤ 14 → count ≤ (reconcileList count tbs).1 ∧ (reconcileList count tbs).1 ≤ 14
  | [], count, hCap => by
      simp [hCap]
  | tb :: rest, count, hCap => by
      dsimp only [reconcileList]
      split
      · have hNext : count + 1 ≤ 14 := by omega
        have ih := reconcile_preserves_cap14 rest (count + 1) hNext
        omega
      · exact reconcile_preserves_cap14 rest count hCap

theorem reconcile_monotone : ∀ (tbs : List Bool) (count : Nat),
    count ≤ (reconcileList count tbs).1
  | [], _ => by simp
  | tb :: rest, count => by
      dsimp only [reconcileList]
      split
      · have ih := reconcile_monotone rest (count + 1); omega
      · exact reconcile_monotone rest count

/-- `reconcileList` is strictly idempotent for every initial Tear count and every filler-flag combination. -/
theorem reconcile_idempotent : ∀ (tbs : List Bool) (count : Nat),
    reconcileList (reconcileList count tbs).1 (reconcileList count tbs).2 = reconcileList count tbs
  | [], count => by simp
  | false :: rest, count => by
      by_cases hLt : count < 14
      · simp only [reconcileList, hLt, true_and, ↓reduceIte, Bool.true_eq_false, and_false]
        rw [reconcile_idempotent rest (count + 1)]
      · simp only [reconcileList, hLt, false_and, ↓reduceIte]
        have hGe := reconcile_monotone rest count
        have hNotLt : ¬((reconcileList count rest).1 < 14) := by omega
        simp only [hNotLt, false_and, ↓reduceIte]
        rw [reconcile_idempotent rest count]
  | true :: rest, count => by
      simp only [reconcileList, Bool.true_eq_false, and_false, ↓reduceIte]
      rw [reconcile_idempotent rest count]

/-- Paired-bead HUD mapping is always even, bounded in `0..16`, `0` at `8`, `16` at `16`,
    and steps by `+2` beads per live Tear collected across `8..15`. -/
theorem visualBeads_properties (c : Nat) :
    visualBeads c ≤ 16 ∧
    visualBeads c % 2 = 0 ∧
    visualBeads 8 = 0 ∧
    visualBeads 16 = 16 ∧
    (8 ≤ c → c < 16 → visualBeads (c + 1) = visualBeads c + 2) := by
  unfold visualBeads
  refine ⟨?_, ?_, by decide, by decide, ?_⟩
  · split <;> omega
  · split <;> omega
  · intro _ _
    split <;> split <;> omega

/-- Clamping `animMode` to `0` when `visual = 0` guarantees `after_draw_light_drop` only ever
    indexes `field_0x62c[visual - 2]` inside `0..15`. -/
theorem flash_index_in_bounds (c animIn : Nat)
    (h : (if visualBeads c = 0 then 0 else animIn) = 1 ∧ visualBeads c ≥ 2) :
    visualBeads c - 2 < 16 := by
  have hBound := (visualBeads_properties c).1
  omega


/-! ## 3. Shared Heart/Stamina Blessings & Ordon Spring Respec (`progression::Model`) -/

structure GrowthState where
  fragments : Nat := 0
  health    : Nat := 0
  stamina   : Nat := 0
  deriving DecidableEq, Repr

def growthPoints (g : GrowthState) : Nat := g.fragments / 5

def unassigned (g : GrowthState) : Nat :=
  growthPoints g - min (growthPoints g) (g.health + g.stamina)

def nativeMaxLife (g : GrowthState) : Nat :=
  min 100 ((3 + g.health) * 5 + g.fragments % 5)

def ValidGrowth (g : GrowthState) : Prop :=
  g.fragments ≤ 110 ∧ g.health ≤ 17 ∧ g.stamina ≤ 5 ∧ g.health + g.stamina ≤ growthPoints g

def addGrowth (g : GrowthState) (delta : Nat) : GrowthState :=
  { g with fragments := min 110 (g.fragments + min 110 delta) }

def allocate (g : GrowthState) (toStamina : Bool) : Bool × GrowthState :=
  if unassigned g = 0 then
    (false, g)
  else if toStamina then
    if g.stamina ≥ 5 then (false, g) else (true, { g with stamina := g.stamina + 1 })
  else
    if g.health ≥ 17 then (false, g) else (true, { g with health := g.health + 1 })

def exchange (g : GrowthState) (toStamina : Bool) : Bool × GrowthState :=
  if toStamina then
    if g.health = 0 ∨ g.stamina ≥ 5 then
      (false, g)
    else
      (true, { g with health := g.health - 1, stamina := g.stamina + 1 })
  else
    if g.stamina = 0 ∨ g.health ≥ 17 then
      (false, g)
    else
      (true, { g with health := g.health + 1, stamina := g.stamina - 1 })

/-- Every valid growth state conserves total earned blessings and bounds max life to `15..100` (3..20 Hearts). -/
theorem blessing_conservation (g : GrowthState) (h : ValidGrowth g) :
    g.health + g.stamina + unassigned g = growthPoints g ∧
    15 ≤ nativeMaxLife g ∧ nativeMaxLife g ≤ 100 := by
  rcases h with ⟨hf, hh, hs, hsum⟩
  unfold unassigned growthPoints nativeMaxLife at *
  omega

theorem addGrowth_preserves_valid (g : GrowthState) (delta : Nat) (h : ValidGrowth g) :
    ValidGrowth (addGrowth g delta) := by
  rcases h with ⟨hf, hh, hs, hsum⟩
  dsimp only [ValidGrowth, addGrowth, growthPoints] at *
  omega

theorem allocate_preserves_valid (g : GrowthState) (toStamina : Bool) (h : ValidGrowth g) :
    ValidGrowth (allocate g toStamina).2 := by
  rcases h with ⟨hf, hh, hs, hsum⟩
  cases toStamina
  · simp only [allocate, Bool.false_eq_true, ↓reduceIte]
    split
    · exact ⟨hf, hh, hs, hsum⟩
    · next hUn =>
      unfold unassigned growthPoints at hUn
      split
      · exact ⟨hf, hh, hs, hsum⟩
      · dsimp only [ValidGrowth, growthPoints] at *; omega
  · simp only [allocate, ↓reduceIte]
    split
    · exact ⟨hf, hh, hs, hsum⟩
    · next hUn =>
      unfold unassigned growthPoints at hUn
      split
      · exact ⟨hf, hh, hs, hsum⟩
      · dsimp only [ValidGrowth, growthPoints] at *; omega

theorem exchange_preserves_valid (g : GrowthState) (toStamina : Bool) (h : ValidGrowth g) :
    ValidGrowth (exchange g toStamina).2 := by
  rcases h with ⟨hf, hh, hs, hsum⟩
  cases toStamina
  · simp only [exchange, Bool.false_eq_true, ↓reduceIte]
    split
    · exact ⟨hf, hh, hs, hsum⟩
    · dsimp only [ValidGrowth, growthPoints] at *; omega
  · simp only [exchange, ↓reduceIte]
    split
    · exact ⟨hf, hh, hs, hsum⟩
    · dsimp only [ValidGrowth, growthPoints] at *; omega

inductive GrowthOp where
  | add (delta : Nat)
  | alloc (toStamina : Bool)
  | swap (toStamina : Bool)

def stepGrowth (g : GrowthState) : GrowthOp → GrowthState
  | .add d => addGrowth g d
  | .alloc b => (allocate g b).2
  | .swap b => (exchange g b).2

def runGrowthTrace : GrowthState → List GrowthOp → GrowthState
  | g, [] => g
  | g, op :: rest => runGrowthTrace (stepGrowth g op) rest

/-- Inductive proof over unbounded execution traces: any sequence of fragment gains,
    allocations, and Ordon Spring respecs preserves `ValidGrowth` and blessing conservation. -/
theorem runGrowthTrace_preserves_valid : ∀ (ops : List GrowthOp) (g : GrowthState),
    ValidGrowth g → ValidGrowth (runGrowthTrace g ops)
  | [], g, h => h
  | op :: rest, g, h => by
      have hStep : ValidGrowth (stepGrowth g op) := by
        cases op with
        | add d => exact addGrowth_preserves_valid g d h
        | alloc b => exact allocate_preserves_valid g b h
        | swap b => exact exchange_preserves_valid g b h
      exact runGrowthTrace_preserves_valid rest (stepGrowth g op) hStep

/-- Ordon Spring respec is strictly reversible without losing a single fragment or blessing. -/
theorem exchange_reversible (g g' : GrowthState) (dir : Bool)
    (h : ValidGrowth g) (hOk : exchange g dir = (true, g')) :
    exchange g' (!dir) = (true, g) := by
  rcases h with ⟨hf, hh, hs, hsum⟩
  cases dir
  · simp only [exchange, Bool.false_eq_true, ↓reduceIte] at hOk
    split at hOk
    · simp at hOk
    · injection hOk with _ hEq
      subst hEq
      simp only [Bool.not_false, exchange, ↓reduceIte]
      have hNot : ¬(g.health + 1 = 0 ∨ g.stamina - 1 ≥ 5) := by omega
      simp only [hNot, ↓reduceIte]
      cases g; simp at *; omega
  · simp only [exchange, ↓reduceIte] at hOk
    split at hOk
    · simp at hOk
    · injection hOk with _ hEq
      subst hEq
      simp only [Bool.not_true, exchange, Bool.false_eq_true, ↓reduceIte]
      have hNot : ¬(g.stamina + 1 = 0 ∨ g.health - 1 ≥ 17) := by omega
      simp only [hNot, ↓reduceIte]
      cases g; simp at *; omega


/-! ## 4. Shared Enemy AI Director Over Unbounded N-Enemy Packs (`ai::DirectorModel`) -/

structure EnemySlot where
  alive         : Bool
  alert         : Bool
  inEngageRange : Bool
  damagedOrDown : Bool
  scripted      : Bool
  hasLoS        : Bool
  inStrikeRange : Bool
  isVanguard    : Bool
  committed     : Bool
  resTicks      : Nat
  cooldownTicks : Nat
  deriving DecidableEq, Repr

def slotEligible (e : EnemySlot) : Bool :=
  e.alive && e.alert && (!e.scripted) && e.inEngageRange && (!e.damagedOrDown)

@[simp] def countCommitted : List EnemySlot → Nat
  | [] => 0
  | e :: rest => (if slotEligible e && e.committed then 1 else 0) + countCommitted rest

def prepareOne (allowed : Nat) (e : EnemySlot) : EnemySlot × Nat :=
  if slotEligible e then
    if e.committed then
      (e, allowed)
    else if e.hasLoS && decide (e.resTicks > 1) then
      if allowed > 0 then
        ({ e with resTicks := e.resTicks - 1 }, allowed - 1)
      else
        ({ e with resTicks := 0 }, 0)
    else
      ({ e with resTicks := 0 }, allowed)
  else
    ({ e with resTicks := 0 }, allowed)

/-- Revokes excess uncommitted reservation tokens beyond `allowedPending = maxAtt - countCommitted`. -/
@[simp] def prepareSlots : Nat → List EnemySlot → List EnemySlot
  | _, [] => []
  | allowed, e :: rest =>
      (prepareOne allowed e).1 :: prepareSlots (prepareOne allowed e).2 rest

def slotIsActive (e : EnemySlot) : Bool :=
  slotEligible e && (e.committed || decide (e.resTicks > 0))

@[simp] def countPreparedActive : List EnemySlot → Nat
  | [] => 0
  | e :: rest => (if slotIsActive e then 1 else 0) + countPreparedActive rest

def canGrantSlot (maxAtt curActive : Nat) (e : EnemySlot) : Bool :=
  slotEligible e && e.isVanguard && (!slotIsActive e) &&
  decide (e.cooldownTicks = 0) && e.hasLoS && e.inStrikeRange &&
  decide (curActive < maxAtt)

@[simp] def grantLoop (maxAtt : Nat) : Nat → List EnemySlot → List Bool
  | _, [] => []
  | curActive, e :: rest =>
      let already := slotIsActive e
      let canGrant := canGrantSlot maxAtt curActive e
      let nextActive := if canGrant then curActive + 1 else curActive
      (already || canGrant) :: grantLoop maxAtt nextActive rest

@[simp] def countTrue : List Bool → Nat
  | [] => 0
  | b :: rest => (if b then 1 else 0) + countTrue rest

def directorStepReservations (maxAtt : Nat) (pack : List EnemySlot) : List Bool :=
  let comm := countCommitted pack
  let prepared := prepareSlots (maxAtt - comm) pack
  grantLoop maxAtt (countPreparedActive prepared) prepared

@[simp] theorem slotEligible_preserved (e : EnemySlot) (rt : Nat) :
    slotEligible { e with resTicks := rt } = slotEligible e := rfl

theorem prepareOne_bound (allowed : Nat) (e : EnemySlot) :
    (if slotIsActive (prepareOne allowed e).1 then 1 else 0) + (prepareOne allowed e).2 ≤
      (if slotEligible e && e.committed then 1 else 0) + allowed := by
  dsimp only [prepareOne]
  by_cases hEl : slotEligible e = true
  · simp only [hEl, ↓reduceIte, Bool.true_and]
    by_cases hCm : e.committed = true
    · simp [slotIsActive, hEl, hCm]
    · have hCmF : e.committed = false := Bool.eq_false_iff.mpr hCm
      simp only [hCmF, Bool.false_eq_true, ↓reduceIte]
      split
      · split
        · split <;> omega
        · simp [slotIsActive]
      · simp [slotIsActive]
  · have hElF : slotEligible e = false := Bool.eq_false_iff.mpr hEl
    simp [slotIsActive, hElF]

theorem countPreparedActive_le : ∀ (pack : List EnemySlot) (allowed : Nat),
    countPreparedActive (prepareSlots allowed pack) ≤ countCommitted pack + allowed
  | [], _ => by simp
  | e :: rest, allowed => by
      simp only [prepareSlots, countPreparedActive, countCommitted]
      have hOne := prepareOne_bound allowed e
      have ih := countPreparedActive_le rest (prepareOne allowed e).2
      omega

theorem grantLoop_bound : ∀ (slots : List EnemySlot) (maxAtt extra : Nat),
    countTrue (grantLoop maxAtt (countPreparedActive slots + extra) slots) + extra ≤
      max maxAtt (countPreparedActive slots + extra)
  | [], maxAtt, extra => by
      simp; omega
  | e :: rest, maxAtt, extra => by
      simp only [grantLoop, countTrue, countPreparedActive]
      by_cases hAct : slotIsActive e = true
      · have hNoGrant : canGrantSlot maxAtt (1 + countPreparedActive rest + extra) e = false := by
          unfold canGrantSlot; simp [hAct]
        simp only [hAct, ↓reduceIte, hNoGrant, Bool.or_false, Bool.false_eq_true]
        have hShift : 1 + countPreparedActive rest + extra = countPreparedActive rest + (extra + 1) := by omega
        rw [hShift]
        have ih := grantLoop_bound rest maxAtt (extra + 1)
        omega
      · have hActF : slotIsActive e = false := Bool.eq_false_iff.mpr hAct
        simp only [hActF, Bool.false_eq_true, ↓reduceIte, Bool.false_or, Nat.zero_add]
        by_cases hGr : canGrantSlot maxAtt (countPreparedActive rest + extra) e = true
        · have hLt : countPreparedActive rest + extra < maxAtt := by
            unfold canGrantSlot at hGr
            rcases Bool.and_eq_true_iff.mp hGr with ⟨_, hDec⟩
            exact of_decide_eq_true hDec
          simp only [hGr, ↓reduceIte]
          have hShift : countPreparedActive rest + extra + 1 = countPreparedActive rest + (extra + 1) := by omega
          rw [hShift]
          have ih := grantLoop_bound rest maxAtt (extra + 1)
          omega
        · have hGrF : canGrantSlot maxAtt (countPreparedActive rest + extra) e = false := Bool.eq_false_iff.mpr hGr
          simp only [hGrF, Bool.false_eq_true, ↓reduceIte, Nat.zero_add]
          exact grantLoop_bound rest maxAtt extra

/-- Unbounded N-enemy pack theorem: after `directorStepReservations`, total active reservations
    NEVER exceed `max maxAtt (countCommitted pack)`, for ANY pack size `N`! -/
theorem director_cap_arbitrary_pack (maxAtt : Nat) (pack : List EnemySlot) :
    countTrue (directorStepReservations maxAtt pack) ≤ max maxAtt (countCommitted pack) := by
  unfold directorStepReservations
  dsimp only
  have hPrep := countPreparedActive_le pack (maxAtt - countCommitted pack)
  have hGrant := grantLoop_bound (prepareSlots (maxAtt - countCommitted pack) pack) maxAtt 0
  simp only [Nat.add_zero] at hGrant
  omega

def AllIneligibleUnreserved : List EnemySlot → List Bool → Prop
  | [], [] => True
  | e :: es, r :: rs => (slotEligible e = false → r = false) ∧ AllIneligibleUnreserved es rs
  | _, _ => False

/-- Any enemy that is dead, unalert, out of engage range, damaged/down, or in a scripted cutscene
    is guaranteed `false` (holds zero reservation) at its index in `grantLoop`. -/
theorem ineligible_never_reserved : ∀ (slots : List EnemySlot) (maxAtt cur : Nat),
    AllIneligibleUnreserved slots (grantLoop maxAtt cur slots)
  | [], _, _ => trivial
  | e :: rest, maxAtt, cur => by
      unfold grantLoop AllIneligibleUnreserved
      refine ⟨?_, ineligible_never_reserved rest maxAtt _⟩
      intro hInelig
      simp [slotIsActive, canGrantSlot, hInelig]


/-! ## 5. Boss Duel & Zora Armor Arithmetic Safety (`boss_duels.cpp`, `damage.cpp`) -/

def rdbIncrement (fcc maxDowns : Nat) : Nat :=
  if fcc + 1 < maxDowns then fcc + 1 else fcc

/-- King Bulblin's posture-break knockdown counter can never reach `maxDowns` prematurely. -/
theorem king_bulblin_no_premature_kill (fcc maxDowns : Nat) (h : fcc < maxDowns) :
    rdbIncrement fcc maxDowns < maxDowns := by
  unfold rdbIncrement
  split <;> omega

/-- Exact integer ceiling `ceil(dmg * multNum / 4)` and `lround(scaled * 0.85) = (17 * scaled + 10) / 20`. -/
def scaleDamageQuarter (dmg multNum : Nat) : Nat :=
  (dmg * multNum + 3) / 4

def zoraMitigate (scaled : Nat) : Nat :=
  (17 * scaled + 10) / 20

/-- For all unbounded incoming damages `dmg ≥ 1` and difficulty multipliers `mult ≥ 1.0x` (`multNum ≥ 4`),
    Zora Armor's 15% physical resistance strictly preserves `1 ≤ mitigated ≤ scaled`
    (never causes 0-damage immortality, and never amplifies damage). -/
theorem zora_mitigation_bounds (dmg multNum : Nat) (hDmg : 1 ≤ dmg) (hMult : 4 ≤ multNum) :
    let scaled := scaleDamageQuarter dmg multNum
    1 ≤ zoraMitigate scaled ∧ zoraMitigate scaled ≤ scaled := by
  unfold scaleDamageQuarter zoraMitigate
  have hProd : 4 ≤ dmg * multNum := by
    have h1 : 1 * 4 ≤ dmg * 4 := Nat.mul_le_mul_right 4 hDmg
    have h2 : dmg * 4 ≤ dmg * multNum := Nat.mul_le_mul_left dmg hMult
    omega
  omega


/-! ## 6. 1.0.0 Capstone Proofs: Relic Medallions, Active Temple Bosses & Hyrule Field Night Elites -/

def bitForMedallion (idx : Nat) : Nat :=
  match idx with
  | 1 => 1
  | 2 => 2
  | 3 => 4
  | 4 => 8
  | _ => 0

def popcount4 (m : Nat) : Nat :=
  (if m &&& 1 != 0 then 1 else 0) +
  (if m &&& 2 != 0 then 1 else 0) +
  (if m &&& 4 != 0 then 1 else 0) +
  (if m &&& 8 != 0 then 1 else 0)

def sanitizeMedallions (unlocked rawMask : Nat) : Nat :=
  let step (acc : Nat × Nat) (idx : Nat) : Nat × Nat :=
    let b := bitForMedallion idx
    if acc.2 < 2 && (rawMask &&& b != 0) && (unlocked &&& b != 0) then
      (acc.1 ||| b, acc.2 + 1)
    else acc
  let s1 := step (0, 0) 1
  let s2 := step s1 2
  let s3 := step s2 3
  (step s3 4).1

def slotMedallion (mask : Nat) (secondSlot : Bool) : Nat :=
  let hits := ([1, 2, 3, 4].filter (fun idx => mask &&& bitForMedallion idx != 0))
  match secondSlot, hits with
  | false, a :: _      => a
  | true,  _ :: b :: _ => b
  | _,     _           => 0

def setMedallionSlot (unlocked curMask : Nat) (secondSlot : Bool) (desired : Nat) : Nat :=
  if desired != 0 && (unlocked &&& bitForMedallion desired == 0) then
    sanitizeMedallions unlocked curMask
  else
    let clean := sanitizeMedallions unlocked curMask
    let other := slotMedallion clean (!secondSlot)
    let m1 := if desired != 0 then bitForMedallion desired else 0
    if other != 0 && other != desired then m1 ||| bitForMedallion other else m1

/-- Exhaustively kernel-checked across all 2,560 `(unlocked, curMask, slot, desired)` states:
    `setMedallionSlot` NEVER exceeds the 2-Medallion cap, NEVER equips a locked Medallion,
    and NEVER duplicates a Medallion across Slot 1 and Slot 2. -/
theorem medallion_set_slot_valid :
    ∀ (unlocked : Fin 16) (curMask : Fin 16) (secondSlot : Bool) (desired : Fin 5),
      let next := setMedallionSlot unlocked.val curMask.val secondSlot desired.val
      popcount4 next ≤ 2 ∧
      (next &&& (15 - unlocked.val)) = 0 ∧
      (slotMedallion next false ≠ 0 → slotMedallion next true ≠ 0 →
        slotMedallion next false ≠ slotMedallion next true) := by
  decide

def clampBlizzetaCeiling (t : Nat) : Nat :=
  if t ≥ 150 then t else if t > 85 then 55 else t

/-- Blizzeta Phase 2 ceiling hover clamp strictly preserves frame `150` (`createIcecleRevival`)
    while clamping post-revival dead hover (`86..149`) directly to `55`. -/
theorem blizzeta_icicle_revival_preserved (t : Nat) :
    clampBlizzetaCeiling 150 = 150 ∧
    (t ≥ 150 → clampBlizzetaCeiling t = t) ∧
    (85 < t → t < 150 → clampBlizzetaCeiling t = 55) := by
  unfold clampBlizzetaCeiling
  refine ⟨by decide, ?_, ?_⟩
  · intro _; split <;> omega
  · intro _ _; split <;> (try split) <;> omega

structure FieldGate where
  isHyruleField      : Bool
  isNight            : Bool
  gameplayRunning    : Bool
  layer              : Nat
  room               : Nat
  dungeonsCleared    : Nat
  escortActive       : Bool
  midnaDesperateHour : Bool
  twilightRoom       : Bool
  specialHorseBattle : Bool
  cooldownTicks      : Nat
  activeCount        : Nat

def validFieldRoom (r : Nat) : Bool :=
  (1 ≤ r && r ≤ 6) || (9 ≤ r && r ≤ 15)

def validFieldLayer (l : Nat) : Bool :=
  l == 0 || l == 6

def canSpawnPatrol (g : FieldGate) : Bool :=
  g.isHyruleField && g.isNight && g.gameplayRunning &&
  validFieldLayer g.layer && validFieldRoom g.room &&
  decide (1 ≤ g.dungeonsCleared) &&
  !g.escortActive && !g.midnaDesperateHour && !g.twilightRoom && !g.specialHorseBattle &&
  decide (g.cooldownTicks = 0) && decide (g.activeCount = 0)

/-- Hyrule Field Night Elites can NEVER spawn during Telma's Wagon Escort, Midna's Desperate Hour,
    Twilight, King Bulblin Bridge battles, cutscene layers, Room 0 (Eldin Bridge / Rest Stone),
    Room 7 (Stalfos wait quirk), or before Forest Temple is cleared. -/
theorem field_patrol_story_isolation (g : FieldGate) (h : canSpawnPatrol g = true) :
    g.escortActive = false ∧
    g.midnaDesperateHour = false ∧
    g.twilightRoom = false ∧
    g.specialHorseBattle = false ∧
    (g.layer = 0 ∨ g.layer = 6) ∧
    g.room ≠ 0 ∧ g.room ≠ 7 ∧ g.room ≠ 8 ∧
    1 ≤ g.dungeonsCleared := by
  unfold canSpawnPatrol validFieldLayer validFieldRoom at h
  simp only [Bool.and_eq_true, Bool.or_eq_true, Bool.not_eq_true', beq_iff_eq, decide_eq_true_eq] at h
  rcases h with ⟨⟨⟨⟨⟨⟨⟨⟨⟨⟨⟨_, _⟩, _⟩, hLayer⟩, hRoom⟩, hDun⟩, hEsc⟩, hMid⟩, hTw⟩, hHor⟩, _⟩, _⟩
  refine ⟨hEsc, hMid, hTw, hHor, hLayer, ?_, ?_, ?_, hDun⟩ <;> omega

structure BountySave where
  claimed         : Bool
  rareRupees      : Nat
  growthFragments : Nat
  deriving DecidableEq, Repr

def awardBounty (s : BountySave) : BountySave :=
  if s.claimed then s
  else
    { claimed := true
      rareRupees := min 10000 (s.rareRupees + 25)
      growthFragments := min 110 (s.growthFragments + 2) }

/-- Sector bounties are strictly idempotent (zero-grind / non-farmable across arbitrary repeat clears). -/
theorem field_bounty_idempotent (s : BountySave) :
    awardBounty (awardBounty s) = awardBounty s ∧
    (awardBounty s).rareRupees ≤ s.rareRupees + 25 ∧
    (awardBounty s).growthFragments ≤ s.growthFragments + 2 := by
  unfold awardBounty
  cases h : s.claimed <;> simp [h] <;> omega

end OverhaulProofs
