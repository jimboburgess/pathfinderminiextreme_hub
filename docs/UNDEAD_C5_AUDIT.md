# Undead Crypts Batch C5 audit

## Method

The headless production generator created 80,000 Undead Crypts dungeons: 1,000 for each dungeon level 1-20 and party-size label 1-4. The final run used mixed deterministic seed inputs (`0xC5000000`, level, party and sample, followed by a 32-bit finalizer); the accepted theme seed is recorded for the highest-XP encounter in each cell. All combat, ambush and boss rooms were loaded. The run produced **344,236 encounters** and **80,000 boss rooms**. An earlier independent 80,000-run linear-seed sweep produced 343,655 encounters and similar distributions.

Party size does **not** enter `generateDungeon`; the four party columns are independent seed samples, not four different generator budgets. Multiplayer scaling happens later. The generator has a per-monster CR ceiling and spawn/entity capacity, but no aggregate encounter XP budget. The diagnostic reference in the CSV is `enemy count * XP(per-monster CR ceiling)`; exceeding or falling below it is not a gameplay budget violation.

The audit asserts theme membership, minimum level, variant eligibility, effective CR ceiling, exactly one designated boss and two escorts in each boss room, at most one spellcaster in ordinary rooms, entity capacity and authored spawn-marker capacity. All assertions passed. Maximum encounter size was **3**; mean was about **2.23**. No encounter exceeded the diagnostic reference; **327,740/344,236** fell below half of it, showing that the reference is very loose at high levels.

## Encounter statistics

Average XP and HP are per encounter; P1-P4 are independently seeded party labels. Detailed maxima, defense counts, selection counts, variant counts and reproduction seeds are in `c5_full_encounters.csv`.

| Level | P1 XP | P2 XP | P3 XP | P4 XP | Avg enemies | Avg total HP | Control encounters |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 467 | 467 | 467 | 466 | 2.23 | 18.9 | 0.0% |
| 2 | 462 | 461 | 462 | 462 | 2.23 | 18.6 | 0.0% |
| 3 | 612 | 623 | 612 | 619 | 2.23 | 22.3 | 15.1% |
| 4 | 639 | 641 | 643 | 640 | 2.23 | 22.9 | 17.8% |
| 5 | 1,169 | 1,171 | 1,166 | 1,173 | 2.23 | 28.5 | 22.8% |
| 6 | 854 | 853 | 858 | 871 | 2.23 | 23.3 | 18.3% |
| 7 | 1,010 | 1,017 | 1,009 | 1,014 | 2.23 | 26.0 | 37.0% |
| 8 | 1,186 | 1,202 | 1,185 | 1,177 | 2.23 | 28.0 | 42.0% |
| 9 | 1,187 | 1,201 | 1,181 | 1,204 | 2.23 | 27.6 | 43.3% |
| 10 | 5,376 | 5,399 | 5,419 | 5,316 | 2.23 | 84.4 | 32.1% |
| 11 | 3,653 | 3,634 | 3,677 | 3,630 | 2.23 | 78.8 | 39.2% |
| 12 | 6,958 | 6,901 | 6,907 | 6,884 | 2.23 | 91.9 | 40.2% |
| 13 | 8,369 | 8,513 | 8,271 | 8,448 | 2.23 | 112.2 | 35.3% |
| 14 | 13,408 | 13,528 | 13,576 | 13,606 | 2.23 | 129.4 | 71.4% |
| 15 | 15,728 | 15,970 | 15,678 | 15,989 | 2.23 | 131.2 | 31.6% |
| 16 | 10,330 | 10,443 | 10,455 | 10,444 | 2.23 | 118.9 | 33.9% |
| 17 | 49,711 | 50,468 | 51,030 | 50,984 | 2.23 | 179.3 | 58.7% |
| 18 | 37,876 | 37,830 | 37,532 | 36,786 | 2.23 | 162.5 | 32.8% |
| 19 | 42,312 | 42,936 | 41,930 | 42,531 | 2.23 | 174.7 | 62.8% |
| 20 | 62,411 | 62,887 | 61,801 | 62,957 | 2.24 | 189.0 | 46.2% |

The level 5-to-6, 10-to-11, 15-to-16 and 17-to-18 XP/HP drops repeated under both seed schedules. They are selection-pool and variant-frequency concerns, not evidence of a budget breach. No broad pool-weight change was made without tactical outcome data.

## Monster, boss, variant and defense frequency

Every eligible undead type appeared. Enemy-instance counts: Zombie 160,021; Skeleton 143,863; Skeleton Archer 108,210; Skeletal Warrior 76,707; Ghoul 62,075; Wight 49,959; Skeletal Champion 42,051; Mummy 23,571; Skeleton Mage 22,559; Wraith 20,101; Vampire 15,809; Ghast 13,588; Death Knight 8,784; Mummy Lord 7,635; Lich 6,771; Ancient Lich 6,768. Boss selections: Skeleton Mage 22,559; Skeletal Champion 10,825; Mummy 10,572; Death Knight 8,784; Mummy Lord 7,635; Lich 6,771; Ancient Lich 6,768; Vampire 6,086. `c5_full_escorts.csv` lists every boss-escort pairing; common escorts are Skeletons, Skeleton Archers, Zombies and Skeletal Warriors. All 80,000 boss rooms had exactly one designated boss and two same-theme escorts.

Variant instances: Standard **420,219** (54.7%), Veteran **147,007** (19.1%), Elite **97,811** (12.7%), Legendary **103,435** (13.5%). Effective CR and XP were used in selection and reward checks. The seeded sample of a Legendary Skeleton was 67 HP/BAB 14/AC 20/6,400 XP versus a B5 Legendary Goblin at 143 HP/BAB 16/AC 19/25,600 XP. A Legendary Wraith sampled 71 HP/BAB 12/AC 24/51,200 XP, with half damage from magical corporeal attacks and full force/positive damage. These stat snapshots support separate role increments but cannot validate exact XP fairness without full combat outcomes.

Counts of enemy instances with defenses/effects: physical DR **408,963**; incorporeal **20,101**; paralysis **89,202**; fear **53,529**; Life Drain **94,653**. At least one action-denial enemy appeared in **117,154** encounters (34.0%); a healing-capable enemy appeared in **30,212** (8.8%). These categories overlap. Spellcasters appeared in **68,326** encounters (19.8%); ordinary rooms never exceeded one. High-level ordinary encounters retained small groups, but low-tier undead remain frequent as variant-bearing escorts.

## Combat evidence and practical damage paths

`c5_full_combat.csv` contains 5,000 deterministic stationary full-attack exchanges for each of six equipment profiles at levels 1, 3, 5, 7, 8, 10, 12, 13, 15, 17 and 20. These are **actual sampled attack and physical-damage rolls** using existing attack/damage and undead mitigation rules. They omit spells, movement, critical damage, Sneak Attack positioning, monster AI and conditions. The CSV's rounds-to-defeat columns are **theoretical quotients**, not simulated fight durations.

| Level | Strongest eligible boss | Fighter DPR | Rogue DPR | Wizard DPR | Cleric DPR |
|---:|---|---:|---:|---:|---:|
| 1 | Skeleton Mage | 1.5 | 0.1 | 1.2 | 2.9 |
| 3 | Skeleton Mage | 1.6 | 0.1 | 1.3 | 3.6 |
| 5 | Skeletal Champion | 1.7 | 0.3 | 1.0 | 2.6 |
| 7 | Mummy | 8.2 | 2.5 | 1.1 | 3.3 |
| 8 | Mummy | 13.1 | 7.2 | 2.6 | 8.9 |
| 10 | Mummy Lord | 12.1 | 5.5 | 2.0 | 7.0 |
| 12 | Vampire | 18.9 | 8.2 | 3.5 | 9.8 |
| 13 | Death Knight | 13.8 | 4.6 | 1.5 | 5.6 |
| 15 | Lich | 3.9 | 0.0 | 4.1 | 14.2 |
| 17 | Ancient Lich | 0.7 | 0.0 | 2.9 | 11.1 |
| 20 | Ancient Lich | 1.9 | 0.0 | 5.8 | 20.3 |

The baseline Fighter uses a longsword and Rogue a dagger. The ordinary town shop sells a mace. A magical mace in the same sampled profiles increased level-15 Lich physical DPR from 3.9 to 24.2 (Fighter) and 0 to 14.2 (Rogue); at level 17 against Ancient Lich, from 0.7 to 25.4 and 0 to 11.5. Correctly enhanced bludgeoning weapons therefore provide a practical physical bypass, but the default Rogue dagger is ineffective against Lich DR. The stationary level-13 Death Knight dealt 41-68 sampled physical DPR across the four unbuffed class profiles, a potential solo spike. This is not a tactical win-rate estimate.

The shared damage-path regression confirms skeletal slashing/piercing DR and bludgeoning bypass; Wraith mundane immunity, magical half damage, force/positive full damage; Mummy fire vulnerability; Vampire DR 5/magic; Death Knight DR 10/magic; Lich/Ancient dual magic+bludgeoning bypass; Lich cold/electric immunity; and that physical DR does not reduce fire/electric energy. Existing C2-C4 tests cover weapon elemental dice, negative-energy undead ally healing, positive-energy damage, Vampire Fast Healing/Blood Drain caps and suppression, MP costs, Turn Undead preview/targeting, variant persistence and multiplayer condition encoding.

## Action denial, healing and multiplayer

`c5_full_conditions.csv` contains 1,000 seeded 10-turn trials per eligible class, level and supernatural scenario. Contact trials sample actual monster hit rolls against representative equipped class AC, then use the production save/condition resolvers; they assume the monster attempts one contact attack each round and omit movement, spells and AI priorities. These are **upper-pressure condition trials**, not live encounter turn-loss rates. At level 5, Ghast paralysis cost the Rogue 3.78 turns and Cleric 2.07 turns per 10-turn trial. At level 17, repeated Lich contact cost the Rogue 6.78 turns; Ancient Lich 8.90. The largest consecutive loss observed was 10 turns, caused by fresh paralysis after a prior application expired. Fear and Stench each caused only one save per source/trial. Before the C5 fix, Wight and high-level Life Drain hits repeatedly refreshed an active three-round timer; after the fix, **zero active-condition refreshes** occurred across the audit. The condition audit now fails if that or duplicate aura saves regress.

Vampire Fast Healing is capped at 5/turn, suppressed for the next turn by positive energy, and cannot revive a defeated monster; Blood Drain is limited to one successful activation per turn and heals only actual extra damage. Mummy Lord and Ancient Lich negative-energy healing consume finite MP and target injured undead in the existing resolver/AI tests. The physical-only level-12 Wizard exchange produced 3.5 DPR against Vampire, below unsuppressed Fast Healing; spell and positive-energy tactics are necessary. No headless full-turn spellcasting battle simulation exists, so endless-fight rates and Cleric spell advantage were not quantified. Do not weaken Cleric abilities on these data.

Production controller tests completed generated level-1 undead combat for solo, two- and four-Fighter parties. In an exploratory scan of 128 deterministic seeds, 47 selected Undead Crypts and 31 opened a first-room fight that the solo level-1 Fighter fixture finished: **8 wins and 23 defeats**. Two wins returned a nonzero fixture result after combat because the fixture's post-victory town-menu assumption failed; the combat outcome and XP were recorded before that failure. The other 16 undead seeds opened rooms without a completed first-room fight and are excluded. This fixture uses automatic attacks without tactical item or healing choices, so 8/31 is a difficulty signal, not a general player win rate. The two-player party finished its sampled fight with one survivor and the four-player party with three. The two- and four-player fixtures disconnect and reconnect a controller during the active combat turn, preserve its actor/inventory, complete combat and award XP. New level-17 two- and four-player fixtures verify shared undead theme, eligible boss, room transition and retained monster IDs/variant/HP/MP/AC across controller swaps. Existing snapshot and supernatural condition tests cover restored variant and per-source state. A live two-client reconnection into an active **supernatural** fight, shared combat-message comparison, and runtime peak embedded memory measurement remain unverified.

## Corrections, builds and next checks

Only one gameplay correction was made: `resolveUndeadContact` now declines to reapply Life Drain while its condition is active, matching the existing paralysis rule. The pre-fix condition audit measured thousands of active Life Drain refreshes; the post-fix run measured zero. No monster stats, pools, spells, equipment or graphics changed.

The final full native build passed and CTest passed **107/107**. The full browser/server build passed; its complete CTest run passed **125/125** before the final fixture additions, and the rebuilt focused browser/server selection passed **21/21** afterward. All **26/26** isolated ESP32 fixture programs compiled without upload or execution, and the normal firmware built. C5 firmware RAM is **292,624/327,680 bytes**, unchanged from C3/C4. Flash is **1,268,481/4,128,768 bytes**, +5,124 versus C3 and 12 bytes below C4. No production structures or snapshot fields were added, so static entity and condition storage did not increase. Hardware runtime peak allocations cannot be measured without a device trace.

Recommended next checks: tactical solo fights at levels 1, 5, 13 and 17 with spell use and available mace upgrades; live multiplayer supernatural combat reconnect; on-device high-level encounter memory and turn responsiveness. Reassess the repeated XP/HP progression dips and party-size-independent encounter generation after those outcomes. No broader balance change was justified by the current partial combat model.
