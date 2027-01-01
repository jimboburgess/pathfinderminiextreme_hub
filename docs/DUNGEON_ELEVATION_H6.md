# H6 Bull Rush and forced movement

Bull Rush is available to all player classes in the combat menu. It uses
the existing hostile target cursor and spends one standard action on a
valid attempt, including a failed roll or a successful roll stopped by
an obstruction. The attacker stays in place. The maneuver does no
weapon damage and uses no MP. Every full five points above CMD adds one
tile of push. The current grid models a diagonal push as one tile per
step. Size caps a target at one category larger than the attacker.

`forcedmovement.cpp` owns the general CMB and CMD calculations. It uses
effective Strength and Dexterity, class or variant BAB, the maneuver
size modifier, general condition attack modifiers for CMB, and dodge
and deflection bonuses for CMD. Equipment armor and weapon training
bonuses do not apply directly to maneuvers. PFME's registry lacks a
general size field, so monster footprints supply the default size with
explicit exceptions for goblins, Medium Spiders and the Tarrasque. The
character sheet displays both values. Existing Grab, Escape,
Constriction and Acrobatics pass-through retain their own checks.

The forced-movement request accepts a direction or a push or pull
relative to another creature. Results report distance, obstruction,
elevation change, fall height, damage, tumbling and prone status.
Collision checks cover every occupied square and both corners on a
diagonal. Stairs allow ordinary displacement, gentle uphill slopes
absorb one extra tile of push per step, and steep slopes and vertical
walls block an uphill push. Downhill steep slopes check Acrobatics
with ordinary armor penalties. A failed check can extend displacement
using H3's tumble and recovery rules. Continuous drops use the shared
falling resolver once. Airborne creatures keep their height and are
blocked if their footprint would meet higher ground at that height.
Ordinary tile effects resolve at the final landing. Open pits stop
ground displacement and add their depth to the fall. H3's restrictions
on diagonal elevation transitions remain in force.

Bugbears, Bugbear Brutes, Bugbear Champions, Bulettes, and Gorgons
consider Bull Rush when the next tile is an accessible downhill steep
slope or ledge. They retain their usual attack choices on flat terrain.

The standard combat ability request carries the appended ability ID.
The server validates turn ownership and executes the shared resolver.
Existing combat events transmit resulting coordinates, HP, combatant
state, and action poses. The changed room refresh carries character
conditions and a monster prone bit in the existing flags byte. The
browser uses the shared native combat state. No character save fields,
network packet growth, new permanent allocations, or changes to
initiative IDs are required. Work is bounded by movement distance and
the room size, with footprint and occupancy validation on each step.

Implementation files include `src/dungeon/forcedmovement.*`,
`abilityresolver.cpp`, `combat.cpp`, `monsterscripts.cpp`,
`src/characters/abilities.*`, `sheet.cpp`, `src/input/menu.*`,
and `src/multiplayer/multiplayer_activity.cpp`. Focused fixtures are in
`apps/runtime/forced_movement_tests.cpp` and the runtime CMake target
`pfme_forced_movement_tests`.
