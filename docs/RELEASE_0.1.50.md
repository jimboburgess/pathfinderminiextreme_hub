# Pathfinder Mini EXTREME 0.1.50 — Merchants and exploration

Town's shopkeeper and the Mysterious Alley merchant now make independent,
character-specific requests. The requested item earns a Charisma-based bonus
over its ordinary selling price. Offers rotate after one to three completed
dungeon expeditions and persist with the character. The Alley merchant requests
only weapons and armor. Buying an item and reselling it cannot yield a profit.

The item registry adds mundane adventuring gear, trade goods, a fishing pole,
and fishing tackle. Town stocks appropriate supplies, and themed monster
remains and searchable environments can yield modest mundane loot. Fishing
mechanics are not part of this release.

Search can inspect any adjacent dungeon or forest tile, including diagonals.
Dungeon crates, barrels, rubble, remains, and occasional floor tiles may hide
loot. Perception checks separately discover loot, concealed traps, and disguised
Mimics. Discovered traps can be targeted with Disable Device; failed attempts
can trigger the existing trap. Search descriptions reflect the visible terrain
and decorations. Searching or disarming in combat uses one standard action.

Search contents and discoveries are shared through the authoritative dungeon
state. Previously issued character saves and item IDs remain compatible; older
characters receive merchant demand state when loaded. The engine API and
multiplayer protocol versions are unchanged. Existing gameplay, equipment,
monster rewards, and dungeon themes remain available.

Live multiplayer playtesting and physical ESP32 display review remain useful
follow-up checks after this automated release verification.
