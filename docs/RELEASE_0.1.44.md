# Pathfinder Mini EXTREME 0.1.44 — combat turn watchdog

This hotfix prevents a stalled enemy AI turn from blocking combat. A monster turn that makes no progress for three seconds forfeits its remaining actions and advances initiative. Attack, spell, and condition presentation phases receive bounded time to complete. Player turns are not timed. The authoritative multiplayer host applies the same guard.

Focused regression coverage includes a Choker/Gray Ooze encounter, unaware and stalled monsters, normal turn completion, and player turns. No save or network identifiers changed.
