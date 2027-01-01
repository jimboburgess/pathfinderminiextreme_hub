# Dungeon elevation and exploration

## Player rules

- Floors can sit at 0, 5, 10, 15, or 20 feet. A stair, slope, or ledge can bridge several elevations in one tile. Edge shading and directional textures show which way is uphill. Search can inspect the nearby terrain.
- Stairs use ordinary movement. Gentle slopes cost extra movement uphill. Steep slopes use Climb uphill and Acrobatics downhill or sideways. Vertical faces use Climb. Choose Jump Down to deliberately drop from a ledge.
- Climb uses Strength, ranks, class skill bonuses, and armor and shield check penalties. Acrobatics uses Dexterity and its applicable armor and shield penalties. Ordinary steep slopes start at DC 15 and vertical faces at DC 20. The same successful check can carry you through compatible terrain until traversal is interrupted.
- An uncontrolled fall deals 1d6 bludgeoning damage per full 10 feet lost. A fall that deals damage can leave you prone. The game resolves a continuous tumble as one fall.
- Melee, ranged, natural, and spell attack rolls gain +1 when attacking from above and take −1 when attacking from below. Damage and save DCs are independent of these modifiers. Combat range includes vertical separation. Ledges and pit rims may provide cover. Walls and closed doors still block attacks.
- Wizard Fly is a third-level spell available through the normal spell selection and scroll system. Flight uses the existing movement allowance. Ascend, Descend, and Land are contextual actions. Ceiling clearance, walls, doors, and puzzle restrictions still apply.
- Bull Rush is a standard action. Roll against the target's CMD to push it one tile, plus one tile per five points by which the roll exceeds CMD. Bull Rush can push an opponent downhill or off a ledge. Your character sheet shows CMB and CMD.
- Rope, grappling hooks, pitons, ladders, and planks support shared traversal. Climber's Kits give an automatic circumstance bonus. Crowbars, wedges, chalk, and fishing poles have contextual uses. Equipment installed in an active dungeon is unavailable in carried inventory until recovered. Recover it before abandoning the dungeon if you want to keep it.
- Nearby movement may reveal secret discoveries. Search gives a separate attempt and allows a short retry interval. Search a revealed entrance again to open it. Some mechanisms require Strength or Disable Device, and a crowbar helps with applicable Strength checks. Secret branches are optional.
- A concealed pit grants a Reflex save when the floor gives way. Pits range from 5 to 20 feet deep. Spiked pits add piercing damage. Use Climb, a secured route, or flight to escape when available.

## Generation and persistence

Eligible rooms target 40% flat, 30% raised, 15% sunken or terraced, 10% partial slopes, and 5% full slopes. The H9 targets are 35% of dungeons with a secret branch and 15% / 15% / 10% of eligible rooms with a cache, pit, or other surprise. Full dungeons can run out of room slots for branches. Environmental placement may also reject cells near spawn markers, doors, or required routes.

Rooms use the existing 15×14 map. Elevation stores one byte per tile, or 210 bytes of tile metadata per room. Secret records use eight bytes per room and placed terrain gear uses four three-byte entries. Pit state uses an existing trap slot and a pit-depth condition while occupied. Flight uses an existing condition slot for altitude and duration. Secret and deployed equipment state last for the active dungeon instance. Character saves retain the existing item and skill identifiers. New items append to the registry.

The ESP-NOW multiplayer protocol is version 10 for this release candidate. The room and world snapshot payloads are version 8. The map snapshot only sends H9 features after public revelation. The browser Developer Console Map tab uses the existing administrator authorization to inspect secrets, pits, and depths. It provides read-only inspection for these features.

## Known limits

- Player weapons use the existing one-tile reach. Extended monster reach is supported. The game has no general attacks-of-opportunity system.
- Climbing and flying use grid-scale rules. There is no tabletop Fly skill, independent creature-size vertical clearance model, or rope physics simulation.
- Most hidden branches reuse existing room templates. Dedicated furniture and floor entrances, standalone hidden-lever puzzles, and administrator placement of test pits remain future work.
- Dungeon-instance state is available on reconnect while that instance survives. A new process does not restore discarded dungeon instances or abandoned equipment.
