# Playtest and gameplay tuning â€” 0.1.36

Baseline: `f18bd98` / 0.1.35. Conducted 2026-11-08/09. Production C++ game,
original handheld inputs and renderer; disposable characters and save directories.
No player accounts or real saves were used by the test fixtures.

## Findings and fixes

| Severity | Reproduction / symptom | Cause and result |
|---|---|---|
| P1 | Dungeon or Forest corridor: actor, one or several allies, empty square. Moving forward bumped forever unless another player moved. | Both authoritative movement paths treated every player as an impassable occupant. One ordinary encoder movement now traverses the consecutive allied squares in that direction and lands at the first legal unoccupied square. Fixed in `src/map/playermovement.cpp`. |
| P2 | In Dungeon combat, zero movement remaining, face a crate and try moving into it. Furniture could move while the actor stayed put. | Furniture/puzzle interaction preceded movement-payment validation. Validate payment before those side effects. Regression checks the crate remains in place. |
| QA | Four previously excluded combat checks failed after legitimate KO outcomes or used the wrong recovery menu. Additional seeds exposed corpse-loot context and turn changes while rotating. | Corrected test drivers, not game rules: accept explicit unconscious defeat, exercise existing recovery, close contextual inventory/look away, and respect current turn ownership. Victory still requires actual attacks/rewards; encounters must terminate. Full CTest no longer excludes these tests. |
| P3 / usability observation | A facing corpse makes A open loot rather than the general menu. | Existing intended contextual control. Look away to open the general menu; no new control mapping or UI redesign. |
| BALANCE | The simple ranged-attack driver can lose solo and boss encounters. | This is not a tuned player AI: casters do not use their full spell kit. Level advancement deliberately preserves current HP/MP; separately sampled fully healed characters. No AC, damage, HP, RNG, initiative or encounter-composition rebalance. |

No new P0 crash, save loss, ownership bypass or item duplication was reproduced
in the exercised checks. This is bounded evidence, not proof that none exist.

## Friendly movement contract

Planning is bounded by active-map dimensions. Validate the entire straight run
before changing coordinates; only the old and final position are ever assigned.
Allies keep their coordinates, character state and display. There is no transient
shared tile, ghost actor, client-side movement rule or independent world copy.

Every traversed square is charged, including the landing: one ordinary ally plus
landing costs two. Intermediate and final difficult terrain retain their existing
cost checks (including Dungeon rubble Acrobatics). Partial movement remains spent;
Double Move adds exactly one effective speed allowance and spends the standard
action. Enemy squares remain blocked; existing direct enemy Acrobatics traversal
and its reaction handling are unchanged. Out-of-turn ownership is still checked
by the authoritative entry point. Invalid direction values are rejected before
indexing direction offsets.

A blocked endpoint or insufficient movement leaves the actor in its original
square, with a bump/message. An occupied door approach can cross several allies
and perform the existing room transition. The new resident actor retains the
correct initiative reference and pays intermediate costs in addition to the
existing door step. Other room occupants do not move.

**Conservative boundary:** intermediate allied tiles containing traps, damaging or
condition-applying areas, or special puzzle/object mechanisms are not skipped.
They reject the run rather than bypassing effects or stranding a stopped/KO actor
on an ally. Clear the hazard or move the blocking ally first. Landing still uses
normal terrain, trap and puzzle hooks. This is not arbitrary pathfinding around
allies; a legal empty endpoint in the selected direction is required. No new AoO
system was introduced. Large player footprints beyond the game's current
single-tile characters were not added or certified.

## Executed scenario ledger

Counts distinguish test cases, subcases and exploratory runs; they are not unique
human play sessions. **96 targeted subcases/runs**: 24 collision subcases + 54 ordinary encounters + 18 boss encounters. These overlap the regression categories below. **94 Windows CTest cases** also pass; no tests excluded. **0 interactive browser cases**, six native framebuffer captures inspected (four controller views plus movement before/after).

| Area | Actual evidence | Limits / observations |
|---|---|---|
| Friendly occupancy | 13 Dungeon + 11 Forest subcases with four original created characters and numeric-code party joining. Narrow corridor, several allies, blocked endpoint, enemy, budget, rubble, partial move + **executed** Double Move, non-acting owner, Web, original encoder input; Dungeon also unpaid crate and crowded room transition. Pairwise occupancy checked after movement attempts; transition checks room ownership and initiative. | Does not certify every arrangement around every object. |
| Character creation / controls | Native original-input flows create Fighter, Rogue, Wizard, Cleric; production text-input isolation, remapped keys, combined input batches and menu framebuffer tests. | Browser OS key events, visual timing and human prompt comprehension were not interactively retested. |
| Saves | Existing account-character tests: three durable slots, overwrite/load, owner isolation, switching while peers retain their world; account-image integration also tests saves/reconnect. | Temporary data only; live saves preserved and backed up before rollout. |
| Town | Original Stay Home/rest, save/load selectors, character sheet, Shop buy/sell, Bulletin Board, create/join/cancel/leave, Forest/Dungeon, back navigation, independent return/resume and completed-run reset. | Every pricing/equipment combination is not exhaustively explored. |
| Party / exploration | Party sizes 1â€“4; separate parties and capacity 1/4/8/12/16/20 fixtures; independent rooms, shared world/messages, repeated entry/exit and ownership. Four original 240Ã—240 framebuffer captures visually inspected. | No real remote group joined during this pass. |
| Combat / reconnect | Production awareness, generated enemies, different-room initiative, actual ranged attacks, per-owner turns, disconnect grace/turn yield, retained character and recovery to Town. | Combat autoplay is intentionally basic. |
| Action economy | Existing runtime checks for Moveâ†’Attack, Attackâ†’Move, Full Attack, Double Move and eligibility, plus the new pass-through cost cases. | No rule changes. |
| Spells / class actions | Runtime spell-usability and action-economy fixtures: exploration/combat, target/shape previews, cancel/resource preservation, hostile cast, Channel Energy and Turn Undead previews; shared geometry/world-effect checks. | Not every spell/class combination played through a complete human encounter. |
| Items / trade | Production item and party-authority fixtures: potion use/throw, corpse loot, drop/pickup, trade accept/decline, ownership/capacity/stale-item validation. Rest regression checks HP/MP/poison. | Real players racing every inventory combination remain a manual follow-up. |
| Puzzles | Bell visuals/timed replay including reconnect and muted-view semantics; physical Rogue bypass for Bell/Number/Brazier/Bertram with failure/retry/ownership; original entry instructions; production Number movement/solution/persistence and multiplayer ownership. | A blind human Number-clue test and end-to-end human solves of all four puzzles remain outstanding. |
| Monster AI / bosses | Generated encounters terminate through real production turns; nine generated level-three boss fixtures with solo/mixed-two/full-four actors, separately repeated at full HP/MP. | Boss fixture places actors via original room-loading seam; it is not a complete campaign. No minion redesign. No subjective AI pacing or boss difficulty claim. |
| Browser / protocol | Authenticated production WebSocket party tests 1â€“4, frame/audio protocol, disconnect/reconnect, browser codec/input/audio/reconnection logic tests. | **Zero interactive browser scenarios completed:** the browser automation origin approval gate denied access to the disposable loopback page. No alternate browser/CDP workaround used. Native frames and wire tests are not a substitute for browser observation. |
| Softlock search | Corridors, blocked landing, monster beyond allies, insufficient movement, Web plus allies, crowded door, independent room changes, KO/recovery, disconnect during turn, full inventory and unsafe character loads through existing regressions. | Hazard-bearing allied intermediate squares deliberately remain blocked. |

### Deterministic encounters and generation

Reproducible ordinary encounter driver:

```text
pfme_town_party_tests <1|2|4> combat <2|11|23> <1|2|3> mixed
```

27 combinations drive original creation/party/input/combat/Town paths. Levels 2/3
are awarded through production progression; HP/MP remain at their actual prior
values. A separate 27-run exploratory fixture sets current HP/MP to the derived
maxima, representing fully rested characters. Two-player mix is Fighter/Rogue;
four-player mix also includes Wizard/Cleric. These drivers use ranged attacks,
not tactical spellcasting. Nine boss runs use the actual generated boss contents
and room-loading seam at level 3, with a separate nine-run fully healed repeat.
All **72 encounter runs** completed in valid victory or defeat/recovery states. In the fully healed ordinary samples, solo survival was 1/3 at level 1, 1/3 at level 2 and 3/3 at level 3; both mixed-two and full-four samples retained survivors in all nine cases each. Fully healed boss samples retained survivors in 0/3 solo, 2/3 mixed-two and 3/3 full-four cases. These are driver outcomes, not estimated human win rates.

Structural validation: **1,000 sequential portable graph seeds**, plus **640
production dungeons** (80 seeds Ã— eight level bands). Physical doors, map bounds,
reciprocal neighbor links and cardinal connectivity after solving mechanisms are
checked in every generated room. The structural flood treats movable furniture
and solved mechanisms as traversable; it does not prove every dynamic spawn or
pushing sequence is solvable. Actual actor entry/collision is exercised by the
party/capacity tests, not exhaustive spawn fuzzing. Number generation additionally
checks **5,120** level/direction/seed combinations, valid digits, cardinal solutions
and bounded fallback. This does not constitute 640 completed adventures.

## Verification and release

- Fresh native Release builds include `pfme_headless`, playable runtime and online server.
- Windows: **94/94 full CTest**, zero exclusions; 278.43 seconds.
- Ubuntu NUC: VERIFY_UBUNTU.
- Native generation, movement, action economy, combat, spell, item, puzzle,
  capacity, authenticated wire and browser-logic tests included above.
- ESP32 release compilation passed; **26/26 embedded compile targets** passed
  (`--without-uploading --without-testing`; no hardware tests claimed).
- RAM **292,704 / 327,680 bytes**, unchanged. Flash **1,073,549 / 4,128,768**,
  **+988 bytes** from 0.1.35 (1,072,561). Final 0.1.36 firmware also rebuilt.
- Candidate-image headless/account/save/reconnect integration and scoped rollout
  are separate mandatory deployment gates, recorded in the release evidence.
- `git diff --check` must be clean before staging and publication.

Firmware/source behavior outside these movement fixes, ESP-NOW protocol, save
formats, account authentication, original graphics, audio and browser mappings
were preserved. No firmware upload or serial access. No networking, firewall,
DNS, Cloudflare, Tailscale or unrelated NUC service configuration changes.

Release 0.1.36 uses the established game-only image replacement, verified binary
checksums, isolated runtime and pre-update Samsung HDD save backup. Account/save
volumes and the other 12 container identities/start times must remain unchanged.
The in-memory adventure resets when replacing the game process. Publication and
rollout evidence are recorded in the release report and NUC `game-release.json`.

## Remaining player checks / deliberate deferrals

- Human browser keyboard/focus/keyup, audible playback, animation timing and
  refresh/reconnect through the hosted login path; this pass could not automate it.
- Blind clue comprehension, all puzzle solves, four friends maneuvering around
  chests/corpses/puzzle objects, and subjective bottom-message clarity.
- More tactical class-aware encounter and boss samples before changing balance;
  do not infer win rates from the basic bow driver.
- Intermediate hazard/puzzle pass-through would need explicit stopping/effect
  semantics; do not suppress hazards or permit final overlap to hide this limit.
- Larger monsters/minions, new HUDs, new controls and generator redesign were
  deliberately not implemented.
