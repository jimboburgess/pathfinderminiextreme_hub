# Dungeon elevation movement (H3)

H3 uses H1's packed one-byte tile elevation and H2's rendering. The existing
room dimensions are 15 x 14. Generated rooms remain flat; nonflat terrain is
available to configured rooms and deterministic fixtures only.

`elevationmovement.h` is the shared traversal seam. Stairs cost one movement
point. A gentle ascent costs two; descending and lateral steps cost one. A
steep slope requires Climb when ascending and Acrobatics when descending or
crossing laterally (DC 15). An ordinary vertical face requires Climb DC 20 to
ascend. Descending it requires the existing Climb menu action while facing
the ledge, or the new explicit Jump Down menu action. Ordinary direction
input never jumps. Rough, steep, crumbling, and slippery surface DCs are
centralized as 10, 15, 20, and 25; a contextual DC modifier is accepted for
future rope, anchor, and hazard support. Surface subtype selection is not
stored on H1 tiles yet, so ordinary steep and face defaults apply.

Climb was already the last skill ID and already appeared on the sheet. H3
adds equipped armor and shield check penalties to Climb and Acrobatics via
the existing skill bonus function. No skill ID or character save format
changes were needed.

Successful checks are cached per actor, map, position, skill, DC, slope type,
direction, and combat turn. They can carry across adjacent matching slope
tiles. Outside combat a pause over 1.2 seconds breaks continuity; a failed
check blocks rapid retry for 0.8 seconds. Exhausting movement, falling,
explicit descent, room loading, and dungeon reset clear the cache. In combat,
the next turn uses a new combat turn serial. Failure by 1-4 stops movement;
5-9 slides or tumbles downhill; 10+ can descend the connected slope, with
one recovery check. Landing checks reject occupied, blocked, or out-of-room
tiles. Falling uses the actual vertical loss, one d6 per full 10 feet once
per descent, and applies the existing untimed Prone condition when damage is
taken. `resolveElevationFall` is reusable by later forced movement features.

Players and monsters use the same movement planner. Monster pathfinding
rejects inaccessible edges, and large monsters are confined to level, flat
footprints until H5 defines their climbing or flying behavior. Diagonal
nonflat crossing is conservatively blocked in H3 because a diagonal may
cross two different skill requirements. It does not change flat movement.

The host rolls checks and resolves damage. Room-detail snapshot version 4
adds a sparse list of nonzero packed elevation bytes (one count byte for a
flat room, two bytes per nonflat tile), while versions 2 and 3 remain
readable and default to flat. Exploration and combat descent requests use
the existing movement and combat command channels. Remote clients do not
predict nonflat movement. Character saves and existing serialized IDs are
unchanged. No elevation is added to normal procedural rooms yet.

Static H3 cache estimate: five entries, approximately 160 bytes on ESP32
and 200 bytes on a 64-bit native target. No heap allocation or new map
buffer is added. H2's full firmware linker previously exceeded internal
DRAM by 2,808 bytes; H3 did not run a firmware link in this focused batch.
