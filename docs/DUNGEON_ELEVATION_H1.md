# Dungeon elevation foundation (H1)

The current dungeon room is **15 x 14 tiles**, not 15 x 15. H1 preserves the
existing dimensions, tile IDs, collision rules, generation, and rendering.

`RoomMap::elevation` is one byte per tile, separate from `RoomMap::tiles`:

- Bits 0-2: discrete elevation 0-4 (0-20 feet in 5-foot steps).
- Bits 3-5: flat, stairs, gentle slope, steep slope, or vertical face.
- Bits 6-7: cardinal uphill direction (north, east, south, west).

All-zero bytes describe flat ground. A transition is metadata on either tile
adjoining an edge; its direction points from lower to higher ground. A single
edge can span 20 feet. An unmarked elevation difference is a vertical face,
which also represents an isolated ledge or raised platform. Adjacent slope
tiles with matching type and uphill direction form a continuous slope; equal
height movement across those tiles can be lateral. A whole room can use slope
metadata without additional tiles. Sunken floors use lower elevation values
than adjacent terrain.

`elevation.h` provides checked, platform-independent queries. Height
differences accept any two room tiles. Edge queries accept cardinal adjacency;
future diagonal movement can evaluate its two component edges. They report
elevation, feet, signed difference, transition,
movement direction, slope continuity, boundary crossing, and potential drop.
Invalid coordinates or packed values fail without returning plausible terrain.
No movement, combat, AI, or rendering mechanic consumes these values in H1.

Memory: 210 raw bytes per room; measured `DungeonRoom` alignment makes the
increase 212 bytes per room, at most 2,544 bytes per 12-room dungeon. There
are no dynamic allocations or duplicate map buffers. Generated and reset
rooms clear the metadata to zero. Existing character saves contain no dungeon
terrain and remain unchanged. Existing dungeon-graph and room-snapshot wire
formats remain unchanged. The host owns terrain; legacy room snapshots clear
client elevation to flat. Before any nonflat room is enabled in multiplayer,
a versioned room-snapshot elevation extension and reconnect test are required.

Later batches must decide climb/fall rules, vertical reach and sight, forced
movement, slope check boundaries, temporary modifications, and visuals. H1
does not silently treat a vertical face as climbable or blocked.
