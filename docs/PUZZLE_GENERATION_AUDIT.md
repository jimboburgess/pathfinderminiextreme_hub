# Puzzle generation audit

## Implemented puzzle registry

| Puzzle | Complete | Regular registry | Selection | Level requirements | Themes | Layout requirements | Failure behavior |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Bell sequence | Yes | Yes | 34/100 base weight | All levels; sequence length remains 3 at levels 1-3, 4 at 4-6, 5 at 7-10, 6 at 11-15, and 7 at 16+ | Goblin, Undead, Aberration, Spider | Square puzzle room, valid locked exit, three bell placements, replay rune, key tile, and connected walkable geometry | Invalid random sequences use the deterministic low/mid/high sequence. Placement failure is transactional and tries another registered regular puzzle. |
| Number Tile | Yes | Yes | 33/100 base weight | All levels; digit ranges remain 1-6 at 1-4, 0-7 at 5-9, and 0-9 at 10+. Stateful rules begin at 10 with the existing 25/40/50 percent scaling. | Goblin, Undead, Aberration, Spider | Square puzzle room with exactly two doors: one locked exit and one safe near-side approach. Opposite and validated turn layouts are supported. The field, clue, generated solution, Rogue perimeter approach, and every door must remain connected. | Rule/seed generation keeps deterministic bounded fallbacks. Invalid geometry or path generation is transactional; another regular puzzle is attempted. |
| Brazier toggle | Yes | Yes | 33/100 base weight | All levels; existing four/five-brazier scramble difficulty is unchanged | Goblin, Undead, Aberration, Spider | Square puzzle room, valid locked exit, placeable brazier row, reward chest tile, and connected walkable geometry | Scramble generation retains its proven-reachable fallback. Placement failure is transactional and tries another registered regular puzzle. |
| Bertram riddle chamber | Yes | No; intentionally separate | Mandatory once per generated dungeon on the boss route | All levels; existing retry cost and lock difficulty scale with level | Goblin, Undead, Aberration, Spider | Dedicated square study, boss-facing locked exit, Bertram placement, and valid shuffled answers | Configuration failure aborts that dungeon generation attempt; Bertram is never substituted into or out of the regular pool. |

All three regular puzzles retain their existing completion, rewards, bypass, persistence, multiplayer, and entry-instruction paths. No puzzle-room count or middle-room category weight changed.

## Root cause

Number Tile was fully implemented and registered. The imbalance came from geometry assignment and fallback behavior, not its 33 percent weight:

1. Number Tile requires a two-door crossing room. Puzzle types were selected after an arbitrary room had already become a puzzle room, so junctions and dead ends rejected Number even when a suitable two-door room existed elsewhere in the same dungeon.
2. Planning was sequential. A Bell or Brazier selected earlier could consume a compatible two-door puzzle slot, leaving a later Number request unable to use it.
3. The old rotating fallback order commonly converted a rejected Number request into Brazier, producing the observed Brazier excess.

## Correction

Generation now separates weighted selection from physical assignment:

- The unchanged 34/33/33 weighted choices are collected for the whole dungeon first.
- Compatible existing puzzle slots are reserved for Number before Bell/Brazier consume them.
- If needed, a regular puzzle designation is exchanged with a compatible ordinary two-door graph room. This changes neither graph connectivity nor the total number of puzzle rooms.
- A perpendicular two-door approach is aligned to the near side before room rendering and independently rejected if it cannot produce a safe, connected crossing. The opposing-door requirement therefore remains preferred, while the alternative turn layout is genuinely traversable and validated.
- Compatible multi-puzzle dungeons that would otherwise contain only the Bell+Brazier pair reserve one Number slot, improving within-dungeon variety while leaving the base weights unchanged.
- Dispatcher fallback order is randomized across remaining registered types and tries types already used in the dungeon last. It no longer has a fixed Brazier successor.
- If every configurator rejects a room, the existing safe fallback clears puzzle state and leaves a connected `ROOM_EMPTY`. No such failure occurred in the 10,000-dungeon run.

Development diagnostics are returned through optional `DungeonPuzzleGenerationStatistics` storage, so normal runtime objects do not grow. Each requested regular puzzle records its initially selected type, geometry-aware planned type, generated type, Number eligibility, doorway direction mask, failure reason, and fallback use.

## Distribution

The before sample is the reported 640-dungeon production run. The after sample uses the actual production generator for 10,000 dungeons: levels 1-20, 500 seeds per level, and all four supported encounter themes.

| Regular puzzle | Before occurrences | Before share | After occurrences | After share |
| --- | ---: | ---: | ---: | ---: |
| Bell | 337 | 32.6% | 5,682 | 34.4% |
| Number Tile | 28 | 2.7% | 5,223 | 31.7% |
| Brazier | 670 | 64.7% | 5,591 | 33.9% |
| **Regular total** | **1,035** | **100%** | **16,496** | **100%** |

Initial weighted selections were Bell 5,573 (33.8%), Number 5,440 (33.0%), and Brazier 5,483 (33.2%). Final observed shares are all within the requested 30-36 percent range.

After-sample diagnostics:

- 16,496 requested and configured regular puzzle rooms; 0 failed rooms.
- 1,105 planning/configuration fallback selections, 1,847 Number-room relocations, and 888 geometry-aware Number reservations in multi-puzzle dungeons.
- 10,000 mandatory Bertram chambers; boss and Bertram placement checks passed.
- 5,223 Number rooms, including 1,174 stateful rooms; all 25 existing rules appeared.
- Theme counts: Goblin 2,533; Undead 2,489; Aberration 2,505; Spider 2,473.
- 5,128 dungeons had multiple regular puzzle rooms. 1,175 contained a repeated type, totaling 1,443 repeated rooms; repeats remain possible only when distinct usable choices are exhausted.
- Every generated room retained reciprocal graph doors and physical door reachability. Every Number room had exactly two doors and a validated solution.

## Visual and instruction verification

Number stones now use a high-contrast custom 3x5 carved digit instead of the small text cursor. Each stone has a dark inset, pale border, and white digit. Cyan marks the starting edge and gold marks the destination edge without identifying safe tiles. Failed and active traversal feedback remains red/green only after an attempted crossing.

The clue is now an outlined stone tablet on a pedestal with an engraved question mark and mathematical marks. The entry message is `Read the plaque. Cross the numbered stones.` Interacting with the plaque continues to show the selected rule repeatedly through the existing message system.

Actual 240x240 production framebuffer captures are in `artifacts/number-tile-visuals/`. Levels 1, 12, and 20 each include `entered`, `rule`, `failed`, `crossing`, and `complete` PNG and RGB565-derived PPM frames.

The deterministic inspection command is:

```powershell
pfme_puzzle_pass_tests.exe visual artifacts/number-tile-visuals
```

The existing development entry executable also accepts `bell`, `number`, `brazier`, or `riddleman` to inspect each puzzle directly without repeated random generation.

## Regression and platform results

- Windows native full build: passed.
- Windows native CTest: 84/84 passed, including the 10,000-dungeon generator, production Number solve, entry, bypass, Bertram, and multiplayer tests.
- Browser/server Debug build: passed; framebuffer title reference remained 0 differing pixels.
- Browser/server focused CTest: 20/20 passed, including all puzzle tests, playable service, server lifetime, browser pixels/audio/input/reconnect, and interaction service.
- ESP32 release firmware: passed; RAM 292,704/327,680 bytes, flash 1,111,849/4,128,768 bytes.
- ESP32 compile-only suite: all 26 programs built; no upload or hardware execution.
- Ubuntu/Linux native execution was not available on this workstation: WSL has no installed distribution and Docker/Podman are absent. The shared C++ browser/server build and ESP32 GCC build passed, but this run does not claim a native Ubuntu execution result.
- `git diff --check`: passed.
- No deployment to mole-rat or any other service was performed.
