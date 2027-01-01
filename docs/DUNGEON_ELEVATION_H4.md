# Dungeon elevation combat (H4)

H4 applies to configured nonflat dungeon rooms. Ordinary generated rooms
remain flat and keep their prior combat geometry. It adds no saved fields,
network packet fields, persistent buffers, or new gameplay entity state.

The shared `elevationcombat` helpers measure distance in 5-foot cells using
the maximum of horizontal, diagonal-grid, and vertical separation. For large
creatures they use the closest pair of occupied squares. One point of higher
ground grants +1 to an attack roll; lower ground gives -1, capped regardless
of height difference. The modifier applies once to weapon, natural, ranged,
and touch-spell attacks in native and authoritative multiplayer resolution.
Damage, saving throw DCs, and automatic-hit spells are unaffected. This is an
intentional PFME house rule.

Melee reach uses the same three-dimensional distance plus line of sight.
Existing monster natural reach remains two tiles where specified. Ranged
weapon increments and hostile spell ranges use the three-dimensional tile
distance. The existing Bresenham sight walk interpolates an integer-height
ray across intermediate terrain. Solid walls and closed door tiles still
block combat sight. A low attacker may see a creature behind a five-foot
ledge, but the ledge grants the existing +4 AC partial cover. A taller face
can completely block the shot. Stairs and slopes do not grant ledge cover
solely because the target is higher. Existing web and ledge cover combine by
maximum, never by addition.

The geometry is calculated on demand from H1's one-byte-per-tile elevation
map and existing entity footprints. No additional persistent RAM is used.
Each query traces at most the existing 15 by 14 room line and the small
occupied-square pairs. H4 does not change combat visuals or action timing.

Limits: the current weapon registry has no player reach-weapon metadata, so
all existing player melee weapons retain their one-tile reach. The engine
does not currently support attacks of opportunity. H5 can use the shared
geometry for monster positioning, but H4 does not add elevation-seeking AI.
