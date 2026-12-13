# Pathfinder Mini EXTREME 0.1.45 — Bertram door fix

Correctly answering Bertram's riddle now completes the boss chamber door animation and restores exploration. The browser/server multiplayer world clock advances the opening once per room, and only the authoritative host commits the permanently open state. Room loading preserves the door timer and one-time sound and message flags; revisiting or reconnecting does not replay a completed opening.

The existing riddle, door animation, sound, graphics, and boss access are retained. No save or wire identifiers changed.

Verification: Windows native debug and browser/server release builds passed. Related native regressions passed 12/12; focused browser/server tests passed 5/5, with the party wire regression passing in a prior 6/6 run on the same production code. Live hosted play remains to be checked after deployment.
