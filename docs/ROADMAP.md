# Remaining gameplay roadmap

Updated 2026-12-20 (`0.19.0`). This compares the owner's
[design vision](DESIGN_VISION.md) with the actual
[implemented modules](INTEGRATION.md). Status is stated per item below.
Graphics remain a separate track.

## Implemented through 0.19.0 (automated QA & host ABI verified; runtime playtesting active)

- **UI, HUD & Launcher (`0.14.3`–`0.19.0`)**: Clean widescreen HUD corner layout, 7-tab `Overhaul` F1 settings window (including `Playtest` 1-click loadout & 13 enemy/boss/mobility arena warps), Rofi launcher entry, Ordon Spring `OVERLAP3` black-screen fix, and C-Stick Free Camera preservation.
- **Core Combat, Stamina & Wolf Parity (`0.13.0`–`0.14.3`, audited in `0.18.0`)**: Stamina management, manual shield (`R`) + untargeted `R+X`/`R+Y` item combos, dedicated Heavy Attacks and Guard Counters (including sheathed auto-draw), Great Spin below full HP, and Wolf attack/dodge stamina + i-frames.
- **Shared Enemy AI Director & Full 8-Archetype Stance/Parry (`0.15.0` & `0.19.0`)**: Simultaneous-attacker reservation cap, lateral cliff-safe flanking, support spacing, observable heal-punish reactions, and hidden posture/timed-parry adapters across **Bokoblin**, **Lizalfos**, **Dynalfos**, **Darknut**, **Stalfos**, **Chilfos**, **Aeralfos**, and **ReDead Knight**.
- **Signature Boss Posture & Parry Duels (`0.19.0`)**: Active frontal posture pressure, timed Shield Attack parries, and skill-based stagger openings for **Final Phase Sword Ganondorf** (no passive clash-waiting or fishing-rod gimmick), **Final Twin-Blade Zant**, **On-Foot King Bulblin**, and **Materialized Death Sword**, alongside existing **Boss Hard Mode** updates.
- **Combat Item Roles, Spinner/Dominion Rod, Armor Identities & Live Quick-Swap (`0.16.0`–`0.19.0`)**: Player-owned collider roles with per-target anti-stunlock cooldowns for **Ball & Chain**, **Bombs**, **Clawshot**, **Bow**, **Gale Boomerang**, **Spinner**, and **Dominion Rod**; off-rail **Overworld Spinner** cruise & stamina boost; **Dominion Rod** arcane staff stagger; distinct **Hero's Clothes**, **Zora Armor**, and **Magic Armor** (Arcane Ward) roles; and in-fight **`L + D-Pad` Quick-Swap** (Tunic cycling, X/Y item cycling, and `Set 1 <-> Set 2` loadout pair hot-swap).
- **No-Grind Healing, Supplies & Economy (`0.11.0`–`0.12.0`, audited in `0.18.0`)**: Renewable Sacred Flask, Sacred Rest Stones, passive emergency recovery, out-of-combat ammo/oil regeneration, 278-location curated permanent rewards, Heart <-> Stamina growth blessings & Ordon Spring respec, and rare-treasure merchants/dialogue.
- **Pacing, 8-Tear Vessels, Veteran Ordon, Movement & Audio QoL (`0.17.0`–`0.19.0`)**: Curated **8-Tear Vessels** (`16 -> 8` per Vessel with paired-bead HUD and full Lanayru/Eldin sequence protection), **Veteran Ordon Pacing** (`10->3` / `20->5` goats, 1-fish cat quest, 2-hit slingshot drill, 1–2 strike scarecrow sword drill), post-Master Sword **Human Portal Warping**, faster Midna talk appear/exit, scoped **Full-Speed Indoor Movement**, **Fast Iron Boots**, **Faster Epona Mount & Dismount**, **Silenced Low-HP Beep**, and **Uninterrupted *Midna's Lament* BGM**.

## Smaller, contained improvements

| Change | Current gap | Relative scope |
|---|---|---|
| Full-speed indoor movement | Turning/crawl/sprint are integrated; indoor speed restrictions are a separate change | Small to medium; check narrow passages and scripted walking |
| Horse camera/manual camera persistence | Steering/acceleration/braking exist; camera behavior is native | Medium; preserve aiming, targeting, jumps and events |
| Faster Midna interaction cancellation | Quick transformation exists; repeated interaction waiting remains | Small to medium; preserve dialogue and quest callbacks |
| Human warping | Still separate from quick transformation | Medium; respect portal unlocks, restricted areas and story transitions |
| More flexible item assignments | Unrestricted item use exists; extra item sets/Z-slot controls are separate | Medium; preserve utility bottles, controller prompts and native actions |
| Additional safe cutscene skipping | Faster text/transitions exist; expanded skipping is incomplete | Medium to large; event completion must survive every supported skip |
| Polish refill sites and economy dialogue | Rest sites and quest/relic systems exist; positions, reachability and native price text need runtime checks | Medium; finish one region at a time |

## Main systems still to implement

| Order | Change | Deliverable and dependency |
|---|---|---|
| 1 | Validate first combat encounter | Link techniques and Bokoblin stance are implemented; independent reviews completed with correctness fixes; runtime feel and full controller routes remain pending |
| 2 | Shared enemy AI | Encounter director, utility decisions, capability profiles and native adapters; prove fair one-on-one and group behavior |
| 3 | Full Hidden Skill integration | All seven learned skills have distinct combat jobs; expand stance/contact/reaction support rather than add isolated bonuses |
| 4 | Wolf combat completeness | Appropriate attack/dodge stamina and recovery; preserve scripted abilities and required Wolf combat |
| 5 | Broader enemy behavior | Expand the shared AI through actor-specific adapters; variable combos, observable healing reactions, flanking and coordination without inflated HP |
| 6 | Combat item roles | Ball and Chain armor/posture breaking; Boomerang interrupts; Clawshot grappling; Bow weak points; tactical rechargeable bombs |
| 7 | Spinner and Dominion Rod usefulness | Off-rail movement/combat and statue interactions; new rails/puzzles require additional level/asset work |
| 8 | Validate and extend permanent rewards | The 278-location curated table, finite relic trades, growth/flask placements and save migration are implemented in 0.11.0; runtime pacing and additional combat/item capabilities remain |
| 9 | Finish the rare-economy world | Rework price text, merchant interactions and individual quest/minigame funding flows coherently; rare-currency purchases and main collection/merchant conversations are implemented; native fallback dialogue and secondary services remain |
| 10 | Shorten Ordon and repetitive Wolf pacing | Shorter mandatory chores/tutorials with character/story scenes preserved; milestone-specific event/flag patches |
| 11 | Reduce actual Tears of Light requirements | Existing collection is faster; fewer required tears needs regional completion/state changes and route testing |
| 12 | Armor identities and permanent upgrades | Rechargeable Magic Armor ward and its upgrade tiers are implemented in 0.11.0, replacing currency/stamina drain; Hero/Zora roles and runtime balance remain |
| 13 | Boss redesigns | One boss per milestone; current donor changes cover only selected bosses. Full Ganondorf duel redesign comes after parry/posture systems |
| 14 | Encounter/world design | Threatening overworld encounters, useful secrets, shortcuts and exploration rewards; Cave of Ordeals and Castle should test established combat systems |

## Validation comes with each milestone

Run the [QA gate](QA.md) after every major change and full build, then create a
focused commit and push it. Preserve prior candidates and keep the story-route
catalogue current. All fourteen full runtime routes remain pending; fixtures
cannot establish that every story flag or whole-game transition works.

For the next gameplay milestone, prioritize a verified playable
Ordon → Faron → Forest Temple slice alongside parry work. Confirm flask/rest
reachability, quest equipment, bottle interactions and Epona handling before
expanding the same changes across the entire game.

## Separate graphics track and exclusions

Textures, lighting/shadows/reflections, distance, ultrawide presentation and
renderer-level HDR need their own compatibility/performance evaluation. HDR is
not established as available through this mod's current interfaces.

Keep Flurry Rush, enemy/boss HP bars, damage numbers, XP/levels, durability,
farmable progression and inflated enemy HP excluded. Preserve the original
story, music, art direction and atmosphere. Zora Swim/Dark Morpheel remains the
approved standalone gameplay exception.
