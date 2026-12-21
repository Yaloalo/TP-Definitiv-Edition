"""CTest gate for machine-checked Lean 4 formal proofs (formal/OverhaulProofs.lean).

Runs `lake build` when Lean 4 / Lake is installed (PATH or ~/.elan/bin) and checks via
`#print axioms` that zero theorems depend on `sorryAx`.
"""
from pathlib import Path
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
FORMAL_DIR = ROOT / "formal"

THEOREMS = [
    "OverhaulProofs.contact_duplicate_noop",
    "OverhaulProofs.contact_parry_upgrade_equiv",
    "OverhaulProofs.contact_break_resets",
    "OverhaulProofs.contact_locked_during_recovery",
    "OverhaulProofs.tick_preserves_valid",
    "OverhaulProofs.idle_decay_converges",
    "OverhaulProofs.reconcile_fresh_grants_eight",
    "OverhaulProofs.reconcile_preserves_cap14",
    "OverhaulProofs.reconcile_idempotent",
    "OverhaulProofs.visualBeads_properties",
    "OverhaulProofs.flash_index_in_bounds",
    "OverhaulProofs.blessing_conservation",
    "OverhaulProofs.runGrowthTrace_preserves_valid",
    "OverhaulProofs.exchange_reversible",
    "OverhaulProofs.director_cap_arbitrary_pack",
    "OverhaulProofs.ineligible_never_reserved",
    "OverhaulProofs.king_bulblin_no_premature_kill",
    "OverhaulProofs.zora_mitigation_bounds",
    "OverhaulProofs.medallion_set_slot_valid",
    "OverhaulProofs.blizzeta_icicle_revival_preserved",
    "OverhaulProofs.field_patrol_story_isolation",
    "OverhaulProofs.field_bounty_idempotent",
]


def find_tool(name: str) -> str | None:
    found = shutil.which(name)
    if found:
        return found
    elan_bin = Path.home() / ".elan" / "bin" / name
    return str(elan_bin) if elan_bin.is_file() else None


def main() -> int:
    lake = find_tool("lake")
    if not lake:
        print("SKIP: Lean 4 (lake) not installed on this machine; Z3 SMT proofs cover CI.")
        return 0

    subprocess.run([lake, "build"], cwd=FORMAL_DIR, check=True)

    axiom_script = "import OverhaulProofs\n" + "\n".join(f"#print axioms {thm}" for thm in THEOREMS) + "\n"
    proc = subprocess.run(
        [lake, "env", "lean", "--stdin"],
        cwd=FORMAL_DIR,
        input=axiom_script,
        text=True,
        capture_output=True,
        check=True,
    )
    output = proc.stdout + "\n" + proc.stderr
    if "sorryAx" in output:
        raise AssertionError(f"Lean 4 proof depends on sorryAx!\n{output}")

    print(f"LEAN 4 FORMAL PROOFS: ALL {len(THEOREMS)} THEOREMS KERNEL-CHECKED (0 sorryAx)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
