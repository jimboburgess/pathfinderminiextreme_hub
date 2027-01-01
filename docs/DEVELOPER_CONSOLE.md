# Developer Console

The browser Developer Console uses the existing authenticated WebSocket session.
It is available only in private Serve/Cloudflare party mode. The ordinary
development secret and browser controls cannot authorize it.

Grant access by adding the account **login** to the optional `admins` array in
the root-owned admission policy. The login must also appear in `users`; no
username or secret is embedded in the game. For example:

```json
{
  "version": 1,
  "revision": 2,
  "users": [{"login": "operator@example.com", "principal": "operator-id"}],
  "admins": ["operator@example.com"]
}
```

Increment `revision` whenever changing the policy. The server checks the
root-owned policy again before each privileged request, so removing a login
from `admins` revokes reads and edits without changing the user's ordinary
game admission. Missing, malformed, or unreadable policy data denies access.
The browser panel is shown only after the server reports an admin grant.

Batch A supports a connected character's current HP, current mana, and gold.
HP and mana are bounded by their existing maxima. An alive character cannot
be set to zero HP through this console because that would bypass combat defeat
processing. Edits to a character with an active save slot are flushed through
the existing account save path. A newly created character without a save slot
continues to use the game's normal first-save workflow. Successful edits emit
`ADMIN_CHARACTER_EDIT` records containing the verified principal, target,
field, old value, and new value. Logs should be retained with the server's
normal access controls.

The console currently shares the regular browser connection and therefore
requires the administrator to occupy a normal connected character slot. It
does not inspect offline saved characters. Those are separate future scopes.

## Batch B: progression, abilities, and items

The console now shows cumulative XP, the next Medium progression threshold,
base ability scores, derived combat values, carried item instances, equipped
items, and a paginated picker of existing item definitions. Administrators can
set total XP, raise level, set base STR/DEX/CON/INT/WIS/CHA, add or remove
items, change stack counts, and equip or unequip through the normal equipment
rules. Item mutations validate the selected slot and exact item properties on
the server, so stale selections cannot modify a different enhanced item.

Setting a higher level raises cumulative XP to at least that level's threshold
and uses the normal `awardExperience` path. Setting XP across a level threshold
also uses that path. A lower XP value within the current level is allowed.
Level decreases and XP values that would require deleveling are rejected:
there is no reverse progression path that can safely undo milestone ability
increases or learned features. These edits are also rejected during combat to
avoid changing active combatants mid-turn. Level 20 retains cumulative XP and
shows MAX LEVEL instead of a next threshold.

Ability controls edit permanent base scores. Effective scores and derived
values continue to use the game's equipment and temporary effect rules. CON
updates maximum HP and clamps current HP when needed; caster ability changes
refresh maximum MP without restoring spent MP. These edits do not reroll or
remove learned spells, class choices, or equipment.

The existing account save path persists successful mutations for characters
with save slots. A character without one still follows the normal first-save
workflow. Each successful mutation produces an `ADMIN_CHARACTER_EDIT` record
with the verified administrator principal, target, operation, and before and
after values. The same policy authorization applies to catalog, inspection,
and mutation requests; revocation takes effect on the next request.

## Batch C: dungeon map and positioning

The Map tab reads the selected character's authoritative dungeon world. Rooms
are **15 by 14** tiles in this checkout. The selector lists initialized rooms;
the inspector shows coordinates, room type, terrain, walkability, trap,
furniture, fountain, door, and occupying entities. Inspecting a room does not
initialize it or start an encounter.

Teleportation moves only the selected character. Cross-room moves are allowed
among initialized rooms when the existing party cohesion rules permit them.
The server validates the character's previous room and coordinates, target
terrain, occupants, furniture, traps, fountain, and destination capacity before
changing its resident room and observer view. Monster relocation validates its
entity slot, ID, old coordinates, full sprite footprint, and destination.
Combat positioning is rejected with `CombatBusy` to preserve initiative and
pending attacks. Map edits are also rejected while the selected player has an
open menu or item interaction that could retain an entity reference.

Item placement uses the existing dropped-item entity and pickup flow. Stacks
are permitted only for stackable definitions. Console-created drops are tagged
in the existing room persistence flag byte; removal rejects ordinary loot and
stale item identities. Picking up a placed stack transfers its full quantity.
Successful map mutations emit `ADMIN_MAP_EDIT` audit records. The dungeon's
resident room state survives room transitions and live reconnection under the
existing runtime model. Character save files do not store dungeon positions
or room contents; a server restart follows the game's existing dungeon reset
behavior. This batch does not add persistent dungeon saves.

## Batch D: combat inspection and safe recovery

The Combat tab reads the selected character's authoritative party world. It
shows encounter and turn tokens, round, initiative, HP, coordinates, connection
and action status, the existing enemy-turn watchdog, and a bounded history of
recent combat events. Monster inspection reports the actual turn state,
awareness flag, generic AI target selection, line of sight, existing melee
pathfinder result, actions, conditions, available definition attacks/spells,
and the last script attempt and outcome. The engine does not retain every
special-ability targeting choice or the exact reason inside every monster
script; these fields are reported only at the resolution currently exposed.

Force End Turn requires the current encounter, actor, and turn tokens. The
server rechecks all three and rejects pending attack, spell, condition, and
multi-attack sequences. A player turn requires explicit confirmation. The
operation uses the normal turn completion path, so a repeated command or a
watchdog race returns `StaleTurn`. Resynchronize redraws and republishes the
same authoritative state to party clients. Complete Empty Encounter invokes
the normal combat completion path only when no living hostile remains and no
resolution is pending. It does not delete monsters or award extra XP.

The event history is a fixed 16-entry ring per native world, stored only in
server memory. It and the current dungeon encounter are lost on server
restart, consistent with existing live dungeon state. Successful recovery
commands emit attributed `ADMIN_COMBAT_ACTION` server audit records. Ordinary
players cannot invoke the diagnostic endpoints, and admin-policy revocation
applies to the next request.

## Batch E: existing monsters and encounters

The Monsters tab reads paginated definitions from the authoritative monster
registry. It includes theme, CR, encounter role, footprint and only variants
supported by the existing progression rules. Search and filters operate on
that server-provided list. An administrator can choose an initialized room and
floor tile, spawn one to five copies, remove a specific live entity, or start
combat with all living monsters in the selected player's room. The initial
tile must be valid; the rest of a group is placed on nearby valid tiles. The
server checks the whole group, entity capacity and initiative capacity before
spawning. Variant tiers still require their minimum dungeon level. Standard
boss definitions can be spawned regardless of ordinary random-generation
eligibility. The safe entrance rejects spawns.

Every native monster instance has a live serial in its administrative ID, so
reusing an entity slot does not make a stale remove request valid. The normal
monster initializer supplies combat statistics, equipment, spells, HP, sprites
and variant progression. Active encounter reinforcements can join only in the
encounter room between resolutions; they wait until the next round and do not
change the current actor. The server rejects combat roster changes during open
interactions or pending attacks and spells. Normal monster awareness may start
an encounter after spawning even before the administrator presses Start.

Administrative removal uses no defeat path: it creates no corpse loot or XP.
Removing the final hostile ends combat through the existing completion path
while suppressing dungeon-room completion credit from that removal. Removing a
revealed Mimic restores its original guarded reward chest unopened, without
generating treasure. Monsters later defeated by ordinary combat continue to
use the normal reward rules. The Monsters tab's Complete Empty Encounter
button reuses Batch D's safe completion action and rejects living hostiles.
Each successful mutation emits `ADMIN_MONSTER_ACTION` with the verified
administrator, target controller, operation, room, monster definition and
instance coordinates. All state is live and server authoritative. Room contents
still follow the existing process-resident dungeon model, so a server restart
does not restore administrator-created monsters.
