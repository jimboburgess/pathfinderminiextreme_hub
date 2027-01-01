# Dungeon elevation rendering (H2)

H2 consumes the H1 `RoomMap::elevation` byte without changing its encoding.
The source room is **15 x 14 tiles**; preserving that existing dimension keeps
movement, puzzles, snapshots, and the 240 x 240 display layout unchanged.
Ordinary generated rooms still contain only flat level-zero terrain.

The room painter prepares seven terrain bytes and a visibility flag for each
tile, then shades the existing 16 x 16 RGB565 stone art in its existing stack
tile buffer. The result passes through the existing localized torch/fountain
lighting function before the tile is drawn. Furniture, actors, doors, and
visual effects retain their normal later drawing order. Flat terrain without
an adjacent height difference takes the original bitmap path, pixel for pixel.
No terrain pixels, framebuffers, or per-room textures are persistently stored.

Height adds a restrained lift to the existing theme palette. Stairs use a
perpendicular tread pattern; gentle slopes use a shallow directional gradient;
steep slopes add stronger shade and rough footholds; vertical faces have a
dark cliff band and an upper lip. All four rotate from the packed uphill
direction. Neighbor height differences add edge lips and lower-tile shadows,
including corners, single-edge 20-foot faces, raised platforms, and sunken
floors. Wide slopes share a phase across their width rather than receiving a
separate bordered ramp on each tile. Search's ordinary-result message can
show a compact elevation/transition description without a permanent map HUD.
This is a visual inspection only and has no effect on Search rolls or actions.

Six deterministic room fixtures in `apps/runtime/elevation_render_tests.cpp`
cover a raised platform with stairs, gentle and steep slopes, a 20-foot face,
a sunken chamber, and a whole-room incline. Running the test with a directory
argument writes native framebuffer PPM previews there; optional PNG conversion
is outside the game build. Fixtures do not appear in procedural generation.
Local previews from this pass are under the wrapper workspace's
`build/pfme-game-debug/elevation-previews/` directory.

Incremental persistent RAM: **0 bytes beyond H1**. The tile descriptor is
eight stack bytes; the existing 512-byte RGB565 tile buffer is reused. The
new art translation unit measures 2,988 bytes of native `.text` and 1,313
bytes of ESP32 object `.text`, with zero `.data` and `.bss` in both. No new
sprite arrays or dynamic allocations are used. The full ESP32 image cannot
yet be measured: the current dirty checkout links 2,808 bytes over the
internal DRAM region. H2 itself adds no static RAM; this is a separate
whole-firmware memory issue to resolve before an embedded release.

Compatibility: H1's existing flat initialization and legacy room-snapshot
behavior remain in effect. The current room snapshot has no elevation field:
nonflat terrain must not be enabled in authoritative multiplayer generation
until a versioned elevation snapshot and reconnect path are added. H2 adds no
movement, line of sight, climbing, falling, or combat elevation rules.

Focused native CTest passed elevation, elevation rendering, dungeon lighting,
and textured stone (4/4). Browser viewer and server targets built. The ESP32
compiler accepted the H2 code, but full linking failed with internal DRAM
overflow of 2,808 bytes; hardware/flash usage therefore remains unverified.
