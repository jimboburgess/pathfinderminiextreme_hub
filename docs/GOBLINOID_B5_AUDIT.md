# Goblinoid Warrens Batch B5 audit

## Method and coverage

The native audit generated **80,000 production dungeons**: 1,000 Goblinoid Warrens runs at each level 1â€“20 and party-size label 1â€“4. It loaded every combat, ambush, and boss room, yielding **343,487 encounters**. Non-goblin theme rolls were retried with the next seed; the accepted seed is reproducible from `0xB5000000 + level*1000000 + party*100000 + sample*71`, incremented until Goblinoid Warrens was selected. Party size does not currently enter `generateDungeon`; separate party columns use independent seeds and only reflect sampling variation. Multiplayer combat scaling occurs later. The audit checked theme membership, minimum level, variant eligibility, effective per-monster CR limits, exactly one boss with two escorts, at most one caster in ordinary rooms, entity capacity, and spawn markers.

The generation code has **no aggregate encounter XP budget**. The audit's reference ceiling is `spawned monster count Ã— XP at the room's per-monster CR limit`. Above/below-reference counts are diagnostic comparisons, not violations of a gameplay budget. Full per-level and party-size data are in the adjacent CSV files.

## Encounter statistics

| Level | P1 avg XP | P2 avg XP | P3 avg XP | P4 avg XP | Avg enemies | Avg HP | Below half reference |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 456 | 455 | 457 | 458 | 2.23 | 17 | 100.0% |
| 2 | 456 | 458 | 454 | 456 | 2.23 | 17 | 100.0% |
| 3 | 929 | 910 | 916 | 924 | 2.23 | 29 | 32.5% |
| 4 | 959 | 960 | 962 | 959 | 2.23 | 30 | 69.2% |
| 5 | 1,517 | 1,557 | 1,546 | 1,527 | 2.23 | 42 | 43.3% |
| 6 | 1,374 | 1,375 | 1,369 | 1,354 | 2.23 | 39 | 87.2% |
| 7 | 1,681 | 1,678 | 1,678 | 1,682 | 2.23 | 50 | 88.9% |
| 8 | 2,173 | 2,145 | 2,162 | 2,121 | 2.23 | 60 | 99.1% |
| 9 | 2,128 | 2,144 | 2,130 | 2,133 | 2.23 | 59 | 100.0% |
| 10 | 9,511 | 9,546 | 9,520 | 9,514 | 2.23 | 149 | 43.8% |
| 11 | 11,994 | 11,966 | 11,993 | 12,005 | 2.23 | 167 | 56.7% |
| 12 | 14,340 | 14,216 | 14,294 | 14,307 | 2.23 | 180 | 78.9% |
| 13 | 26,713 | 26,920 | 26,677 | 26,514 | 2.24 | 232 | 47.3% |
| 14 | 35,249 | 35,363 | 35,346 | 35,209 | 2.23 | 241 | 52.3% |
| 15 | 46,941 | 47,498 | 48,122 | 47,164 | 2.23 | 259 | 53.6% |
| 16 | 47,692 | 47,784 | 47,829 | 48,224 | 2.23 | 258 | 86.8% |
| 17 | 109,741 | 111,348 | 113,237 | 113,511 | 2.23 | 316 | 56.7% |
| 18 | 144,423 | 145,070 | 146,607 | 143,833 | 2.23 | 328 | 62.9% |
| 19 | 164,562 | 162,938 | 165,600 | 164,601 | 2.23 | 342 | 78.6% |
| 20 | 181,580 | 181,138 | 182,395 | 180,873 | 2.23 | 346 | 88.9% |

Maximum enemies in any encounter: **3**. Encounters above the diagnostic reference: **0**. The complete 80-row data also includes maximum XP/HP, caster and variant counts, and the seed of each cell's highest-XP encounter.

## Selection and progression

| Designated boss | Selections |
|---|---:|
| Goblin Chieftain | 21,645 |
| Hobgoblin Warlord | 14,689 |
| Bugbear Champion | 11,353 |
| Hobgoblin Commander | 11,217 |
| Goblin Archmage | 7,575 |
| Legendary Warlord | 7,166 |
| Hobgoblin Captain | 6,355 |

Every boss type was selected. The 80,000 boss rooms each had one leader and two same-theme escorts. Top escorts by leader:

| Boss | Escort types and counts |
|---|---|
| Goblin Chieftain | Goblin Archer 13,259, Goblin 11,142, Goblin Shaman 7,398, Goblin Sorcerer 4,868 |
| Hobgoblin Warlord | Goblin Shaman 7,096, Bugbear Brute 6,404, Goblin Sorcerer 3,654, Bugbear 3,546 |
| Bugbear Champion | Bugbear Brute 5,124, Goblin Shaman 4,901, Goblin Sorcerer 3,148, Goblin 3,147 |
| Hobgoblin Commander | Goblin Sorcerer 5,079, Bugbear 4,115, Goblin Shaman 3,813, Goblin Archer 3,178 |
| Goblin Archmage | Goblin Sorcerer 2,976, Goblin Shaman 2,917, Bugbear Brute 2,374, Hobgoblin Soldier 1,971 |
| Legendary Warlord | Bugbear Brute 3,186, Goblin Shaman 3,076, Goblin Sorcerer 2,296, Bugbear 1,626 |
| Hobgoblin Captain | Goblin 4,594, Hobgoblin Soldier 3,968, Goblin Shaman 3,385, Goblin Sorcerer 763 |

| Monster | All selections |
|---|---:|
| Goblin | 129,272 |
| Goblin Archer | 120,452 |
| Goblin Shaman | 86,654 |
| Bugbear | 86,439 |
| Hobgoblin Captain | 71,383 |
| Bugbear Brute | 66,082 |
| Hobgoblin Soldier | 62,618 |
| Goblin Sorcerer | 47,777 |
| Hobgoblin Commander | 33,869 |
| Goblin Chieftain | 21,645 |
| Hobgoblin Warlord | 14,689 |
| Bugbear Champion | 11,353 |
| Goblin Archmage | 7,575 |
| Legendary Warlord | 7,166 |

| Variant | Enemy instances |
|---|---:|
| Standard | 403,285 |
| Veteran | 167,193 |
| Elite | 106,960 |
| Legendary | 89,536 |

The largest measured progression changes occur at levels 10 and 17, when Veteran and Legendary instances first become eligible. Regular room populations remain about 2.23 enemies per encounter rather than growing with level. All eligible goblinoid monster IDs appeared in the sample.

## Combat exchange sample

This separate deterministic sample used `resolveAttackRoll` and normal physical weapon damage for 5,000 full-attack exchanges per class at levels 1, 3, 5, 8, 10, 13, 15, 17, and 20 against the strongest eligible boss. It models representative Fighter, Rogue, Wizard, and Cleric ability scores and level-appropriate existing equipment. It is **an attack exchange model**, not full turn-resolved combat: it omits spells, critical damage, Power Attack, Battle Cry, movement, conditions, player spell defenses, and tactical targeting. Production multiplayer and spell tests provide separate integration coverage.

| Level | Boss | Fighter hit / DPR | Wizard hit / incoming DPR |
|---:|---|---:|---:|
| 1 | Goblin Chieftain | 54% / 4.1 | 35% / 5.2 |
| 3 | Goblin Chieftain | 63% / 4.7 | 38% / 5.2 |
| 5 | Hobgoblin Captain | 54% / 4.6 | 26% / 8.5 |
| 8 | Hobgoblin Commander | 57% / 12.1 | 35% / 14.3 |
| 10 | Hobgoblin Warlord | 48% / 10.0 | 20% / 41.9 |
| 13 | Bugbear Champion | 65% / 22.4 | 27% / 70.5 |
| 15 | Goblin Archmage | 87% / 29.8 | 53% / 4.7 |
| 17 | Legendary Warlord | 39% / 20.8 | 10% / 79.6 |
| 20 | Legendary Warlord | 57% / 33.1 | 18% / 79.6 |

The level-17 Legendary Warlord is a notable melee spike in the exchange model: it hits the unbuffed representative Wizard on about 95% of attacks and deals about 80 damage per stationary full attack. The sample does not measure actual spell defenses or positioning. The Archmage has weak melee output; its spell threat is covered only by existing spell integration tests.

## CR and reward assessment

Variant progression adds 6/10/14 CR enum steps. Spawned examples in `b5_full_variants.csv` show large HD, BAB, save, AC, gear, and caster-resource gains, so the tiers represent real combat progression. The same increment does not fit every base chassis equally. A Legendary Goblin sampled at 143 HP, BAB 16, AC 19, and 25,600 XP; the CR 13 Bugbear Champion had 147 HP, BAB 16, AC 23, and the same XP but a much stronger weapon. This suggests the upgraded Goblin may pay too much XP for its threat. The level-10 and level-17 XP steps should be checked in human fights before changing the shared CR increments. No broad balance constants were changed in B5.

## Recommended follow-up balance checks

- Playtest solo level-1 Wizard and Rogue boss fights. The Chieftain has three enemies in its room, and the unbuffed Wizard profile is hit by the Chieftain about 80% of the time in the exchange model.
- Compare real turns-to-defeat and XP for Legendary Goblin versus Bugbear Champion and other CR 13 opponents before reducing a chassis-specific variant CR. Avoid a shared tier-wide adjustment based only on this sample.
- Playtest level-17 Legendary Warlord against one to four characters with spells, movement and buffs enabled. If the observed full-turn damage spike persists, review its attack/damage tuning separately from variant progression.

## Regression and limitations

- Native full build and final CTest: 93/93 passed, including the new combat audit. The outdated Town scene expectation now checks the open Shady Fellow alley and passed.
- Browser/server full build and CTest: 116/116 passed. The final audit-only target change was rebuilt and passed its focused CTest. Cloudflare JWT tests remain unavailable because the configured Python environment lacks `cryptography`.
- ESP32 firmware build passed: RAM 292,560 / 327,680 bytes (89.3%); flash 1,250,337 / 4,128,768 bytes (30.3%). These match the Batch B4 baseline, so B5 added no production binary memory. All 26 isolated ESP32 test programs compiled; no device upload or on-device Unity execution was performed.
- Multiplayer native/browser tests cover shared theme and room state, high-level parties of 1â€“4, variant state, action/combat resolution, and reconnection protocol. An active encounter was not physically disconnected and rejoined across live clients. Full tactical combat balance, spell damage/healing rates, saves under repeated combat, and human playability remain to be tested.

## Artifacts

`b5_full_encounters.csv`, `b5_full_monsters.csv`, `b5_full_bosses.csv`, `b5_full_escorts.csv`, `b5_full_combat.csv`, and `b5_full_variants.csv` contain the raw audit results.
