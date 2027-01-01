# H8 procedural elevation

The production generator paints elevation after geometry, doors, content
markers, traps, and furniture. Entrance and puzzle rooms retain their existing
layouts. Combat, ambush, empty, boss and treasure rooms are eligible when
they have no puzzle blueprint. The existing map is 15 columns by 14 rows.

The starting weights are 40% flat, 30% raised, 15% sunken or terraced,
10% partial slope, and 5% full slope. Themes exchange two percentage points
between the middle three families and influence the choice of gentle or steep
grades. A separate roll derived from one post-content seed keeps earlier
encounter and puzzle rolls in their existing order.

Raised layouts include shelves, islands, walkways and perimeter platforms.
Sunken layouts include basins and multiple terraces. These designs combine
stairs or inclined access with cliff edges. A full slope uses a single
direction and surface across all walkable interior tiles. Its quantized
height runs from zero to 20 feet. There are repeats within elevation bands
and no required flat corridor. Door elevations match the interior landing.

Connectivity checks use the same elevation edge queries as movement and
distinguish level, difficult, check-based, gear, and creature-specific routes.
Required positions must connect without gear, flight or reliance on a sheer
face. A steep route can meet that requirement. The generator can widen access
on a terrace or substitute a simpler feature in the same family. It attempts
at most three layouts, with a flat fallback recorded in diagnostics.

Thin corridors can grow connected 2×2 encounter alcoves where actual
footprints demand them. Mixed terraces can adjust individual encounter
footings. Coherent grades support large footprints directly. Placement
checks the real footprint, gaps, solid tiles, other entities and door
landings. Ranged monsters may take a nearby higher square, and oozes prefer
a lower square. AI, climbing and forced movement use the existing rules.

Some elevated rooms have rope anchors on usable edges. Optional one-tile
gaps leave both banks and all required positions connected without equipment.
Stairs and short edges can accept the existing traversal equipment where
appropriate. No free gear is placed with these features.

Room detail v7 compresses elevation along the shorter of two scan orders
and carries the slope surface. Its decoder still accepts earlier sparse
payloads. The later world snapshot preserves the already received terrain.
The room adds one surface byte before alignment. Layout diagnostics are
caller-owned, and generation reuses existing room storage and bounded
connectivity queues.

## Files

- `src/dungeon/elevationgen.h/.cpp` and `roomgen.h/.cpp` implement the
  layout selection, validation, repair and environmental sites.
- `src/dungeon/dungeon.h/.cpp` and `dungeonthemes.cpp` connect production
  generation, real monster footprints and door landings.
- `src/dungeon/elevation.h/.cpp`, `elevationmovement.h/.cpp`,
  `forcedmovement.cpp` and `src/map/movement.cpp` share slope traversal
  and footprint support.
- `src/multiplayer/multiplayer_activity.h/.cpp` handles compressed
  terrain snapshots and their verification hooks.
- `apps/runtime/elevation_generation_tests.cpp` and `CMakeLists.txt`
  provide the deterministic sample, fixtures and rendered previews.

H9 can reuse the optional gap and anchor placement hooks for optional
objectives. Required steep grades use the existing DC 15. Crumbling and
slippery checks are exercised by fixtures without requiring them as
mandatory routes in ordinary generation.

## Focused verification

The production generator sample covered 240 seeded dungeons at levels
1–20 and all four themes. Each layout's accepted count matched its
selected count.

| Layout | Selected | Accepted | Share |
| --- | ---: | ---: | ---: |
| Flat | 547 | 547 | 39.1% |
| Raised | 413 | 413 | 29.5% |
| Sunken or terraced | 230 | 230 | 16.5% |
| Partial slope | 131 | 131 | 9.4% |
| Full slope | 77 | 77 | 5.5% |

Of 1,398 eligible rooms, 851 had meaningful elevation, or 60.9%.
There were 185 accepted layouts with repairs and zero flat fallbacks.
The first-pass and retry diagnostics counted 136 cliff-only access
findings, one incompatible connection and one insufficient span.
The sample verified required routes and doorway landings, loaded every
elevated room, and found zero invalid placements among 1,392 monsters.
Full slopes contained 121 of those monsters. The sample generated 201
anchors and 97 optional gaps. All tested elevated room details fit in
the existing 384-byte buffer, with a maximum of 287 bytes. Total native
generation time was 2.19 seconds, about 9.1 ms per dungeon, excluding
room loads and validation performed by the test.

Eight focused native tests and two browser/server tests passed.
Deterministic fixtures cover all four orientations, 20-foot slope
ranges, slippery and crumbling surfaces, reachable door landings,
slope combat geometry, ropes and tumbling. Tests exercise an actual
sloped door transition with active flight and the production detail
and world snapshot sequence. The two-player wire test checks ordinary
session behavior. A live radio reconnect on an elevated room remains
unverified.

Previews and the sample log are in the native wrapper build at
`build/pfme-game-debug/elevation-h8/`.

The ESP32-S3 source compiled. Firmware linking still reports the
3,440-byte internal DRAM overflow already measured in H7. The Xtensa
elevation generation object measured 2,983 bytes of text and read-only
data and zero bytes of data or BSS. A linked flash total is unavailable.
