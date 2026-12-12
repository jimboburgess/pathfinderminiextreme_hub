# Pathfinder Mini EXTREME 0.1.43 — Monster expansion

This release expands the existing themed dungeon system across Goblinoid Warrens, Undead Crypts, and Aberration Depths, alongside the existing spider theme. It adds level-dependent encounter pools, progression variants, bosses, supernatural abilities, sprites, and multiplayer persistence for the new monster roster. Equipment enhancements, named magic weapons, and the Shady Fellow merchant are also included in the release candidate.

## Verification

- Windows native build and 108/108 native tests passed.
- Browser/server Release build and 131/131 tests passed, including automated multiplayer and browser client checks.
- Deterministic D5a Aberration Depths audit covered 80,000 dungeons; detailed results are retained in the local verification artifacts.
- All 26 ESP32 isolated test fixture compilations passed; the normal ESP32 firmware build succeeded. Internal RAM: 292,632 / 327,680 bytes; flash: 1,308,693 / 4,128,768 bytes.

## Known limits

- Generator party-size cohorts use independent seeds; party size is applied later in multiplayer combat, not to dungeon generation.
- Encounter generation uses per-monster CR ceilings rather than a total encounter XP budget.
- Level 10 variant eligibility creates a sharp XP step. Advanced aberration boss frequency and solo counterplay need live playtesting before balance changes.
- Hardware play and live multiplayer reconnection during high-level supernatural combat require manual verification.

Production deployment must use the exact tagged revision, preserve the existing accounts and friends services, and follow the mole-rat backup and rollback procedure.
