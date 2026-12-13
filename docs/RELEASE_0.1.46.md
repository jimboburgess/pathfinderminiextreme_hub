# Pathfinder Mini EXTREME 0.1.46 — combat recovery and potions

Monster turns now start their existing three-second inactivity watchdog as soon as the monster enters initiative. An unaware monster or one whose AI never selects an action can no longer stall combat indefinitely. Valid movement and attack completion count as progress; a 20-second whole-turn ceiling handles persistent loops. Player turns remain unlimited.

The browser now offers **Emergency Exit** beside the connection controls. Confirming abandons the current dungeon, removes only that player from multiplayer combat, returns the character to Town, and saves account-backed character progress. Remaining party members continue. If the server does not confirm recovery, the client offers reconnection without claiming the exit succeeded.

The inventory now supports all 22 defined potions, including Cure Moderate Wounds. Potions use their defined effects without MP or spell knowledge, consume a standard action in combat, and leave the item intact when use fails. Existing consumable, save, and equipment identifiers remain unchanged.

Automated native and browser/server regression tests cover potion effects, the Choker/Spectator/Lesser Gray Ooze turn stall, Emergency Exit in combat and exploration, and two-player recovery. Live production play and hardware execution require follow-up after deployment.
