# H7 adventuring equipment

Face a tile and open **Use Skill → Terrain Gear**, or select **Use** on
the corresponding inventory item. The hook scans along the facing
direction for a visible elevated anchor. The fishing pole looks for
an explicit retrieval location. Use **Climb** while facing a secured
vertical descent to rappel. Party members below a pit bank can use
**Climb Rescue Rope**.

| Equipment | Interaction |
| --- | --- |
| Hemp and silk rope | Each existing inventory item supplies 50 feet. One whole length is reserved when secured. The span allows for horizontal distance and height. |
| Grappling hook | Dexterity check against DC 10 or 15, up to 30 feet. A missed throw spends the action and keeps both items. A successful throw reserves the hook and one rope together. |
| Climber's kit | New shop item. Carried kit adds +2 to Climb. Identical kits do not stack. |
| Piton and hammer | A new piton is consumed to make an anchor on a suitable slope, ledge, or pit bank. The existing hammer is reusable. Explicit anchors and nearby pillars also work. |
| Ladder | New 10-foot ladder. When both endpoints are suitable and within its length, crossing the edge costs one movement point and requires no check. |
| Wooden plank | New 10-foot plank. Bridges one open square between two level banks. Movement may only enter or leave from those banks. |
| Crowbar | Retains the existing +2 bonus on manual chest force-open attempts. |
| Iron spikes | An explicit open-door socket accepts a removable wedge. One existing bundle is reserved and returned on recovery. Room exits and puzzle locks retain their original behavior. |
| Chalk | Consumes one piece for a removable shared mark. |
| Fishing pole | Retrieves the lightweight gear assigned to an explicit inaccessible target. Rewards survive a full inventory and are collected once. |

Steep routes with a rope add +5 to Climb or Acrobatics. Vertical rope
ascent uses Climb DC 10 and a rappel uses Acrobatics DC 5. Armor and
shield penalties remain in the ordinary skill calculation. A rope
catches a failed climber on the current tile. A rope lowered from a
secured pit bank is shared and a trapped ally can climb it once the
anchor tile is free. Unassisted pit escape remains available.

Deployment, a hook throw, chalk, retrieval, wedging, and recovery cost
a standard action during combat. Planks, ladders and pitons spend both
the standard and movement allowance. Traversing established routes
and climbing a rescue rope use movement. The same checks run on the
native host and the browser server. Native radio commands use existing
sequenced exploration and combat action packets. Deployments are
separate from loot and stay with the active dungeon when players leave
a room or reconnect. Discarding the instance discards equipment left
behind. No character save records were added.

Each room has four three-byte records shared by anchors, routes,
markers, and explicit fixtures. That is 12 bytes per room and 144 bytes
across the 12-room array before surrounding alignment. Room detail
snapshot v6 adds one count byte and up to 12 bytes of visible records.
Earlier snapshots load with no terrain gear. Hidden fishing rewards
stay on the server. Rendering uses small primitives on existing dirty
tiles and needs no new sprite buffers.

Explicit gap, fishing and wedgeable-door fixtures exercise the feature
hooks. Ordinary generation still creates no new anchor, door, or gap
layouts. Ropes and ladders connect adjacent endpoints, and planks span
one tile. Large footprints cannot use planks or ladders. Unconscious
hauling, door closing behavior for future room fixtures, and permanent
equipment damage are outside H7.

## Files

- `src/dungeon/terraingear.h/.cpp` defines placement, retrieval, room
  records, action validation and snapshot encoding.
- `src/characters/items.h/.cpp` and `src/town/shop.h/.cpp` append four
  items and add them to the ordinary shop.
- `src/dungeon/dungeon.h/.cpp`, `roomgen.cpp`, and `roomdraw.cpp`
  integrate room storage, reset and art.
- `src/dungeon/elevationmovement.cpp`, `flight.cpp`,
  `forcedmovement.cpp`, `monsterscripts.cpp`, and the movement and
  skill action files in `src/map/` integrate traversal.
- `src/input/menu.h/.cpp` and `inventorymenu.cpp` expose gear actions.
- `src/multiplayer/multiplayer_activity.h/.cpp` and
  `network_protocol.h/.cpp` carry commands and room state.
- `apps/runtime/terrain_gear_tests.cpp` and `apps/runtime/CMakeLists.txt`
  provide deterministic fixtures and the focused build target.

## Verification

The native terrain gear, elevation movement, forced movement and
two-player combat tests passed. The browser/server build, browser
client test and two-player wire test passed. Gear-specific reconnect
coverage is a round trip of the production room record codec. The
two-player wire test covers the standard session path.

The ESP32-S3 source compiled. Firmware linking hit the existing
internal DRAM limit and overflowed `dram0_0_seg` by 3,440 bytes in
this checkout. The standalone Xtensa gear object measured 7,712 bytes
of text and read-only data, with zero data or BSS. This is an object
measurement rather than a linked firmware flash delta.
