# H5 dungeon climbing and flight

Natural climb and flight are definition traits. The movement table in
`src/dungeon/flight.cpp` lists every enabled monster. Giant, medium, queen
and phase spiders, ettercaps, driders and chokers climb. Darkmantles,
spectators, beholders, elder beholders, cloakers, manticores, chimeras and
wraiths fly. Climbing uses the creature's existing movement allowance.

Flight stores clearance above the floor in five-foot increments in the
existing Flying condition. The default ceiling is 30 feet above room
datum. Creature size counts toward ceiling clearance. Moving across a
level or downward boundary preserves height. Rising over higher terrain
costs movement according to ascent. Closed doors, solid terrain and
occupied footprints still block movement. Open pits can be crossed in
flight. Grease, acid puddles and selected pressure traps are ground
effects. Web and area magic can still affect airborne targets.

Use Skill offers Ascend, Descend and Land when available. These spend
movement in combat. The character sheet shows effective height and
remaining rounds. Fly is a third-level Wizard spell available through
scroll study and normal casting from level five. It costs 6 MP, targets
self or a willing ally in touch range, and lasts 10 rounds per caster
level. The spell uses the existing buff animation. PFME has no spell
school field or Dispel Magic implementation.

Controlled expiry settles onto safe floor. A fall uses H3 damage and
prone rules. Incapacitating effects such as paralysis, sleep and full
petrification can cause a fall. A defeated creature loses airborne
state. Arrival in a lower room reduces altitude where needed. Standing
on elevated floor and hovering remain distinct in combat geometry and
presentation.

Melee routing first searches paths without costly or risky elevation
checks, then considers the remaining legal paths. Ranged positioning
scores a clear shot and preferred distance with a high-ground preference.
Airborne combat uses H4 distance, visibility, elevation cover and attack
modifiers. Searches use the existing bounded room frontier. Flight path
planning uses approximate altitude for candidate tiles and validates
each committed step. Two creatures cannot occupy one footprint at
different heights.

The ceiling adds one byte of data per room, or 12 bytes across the room
array before alignment. Altitude and duration use existing condition
storage. Monster snapshots add three bytes per transmitted non-player
entity and room detail adds one byte for the ceiling. The authoritative
position packet optionally appends three bytes for player altitude and
flight duration. The readers accept older snapshot and position formats.
Existing character saves retain their layout and serialized IDs.
Physical firmware memory and live airborne reconnect were outside the
focused verification.
