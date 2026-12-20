# Pathfinder MiniExtreme development context

The local Obsidian project notebook is at:
`F:/Obsidian/BurdenVault/Projects/Pathfinder MiniExtreme/`.

For development context, read `PFME Start Here.md` and
`PFME Current Work and Handoff.md` when this path is available.
`PFME CLion Guide.md`, `PFME Build and Test Commands.md`, and
`PFME Code Map.md` provide workflow and source navigation.

Verify notebook status against the current Git state and source. Historical
test results are not proof that the current working tree passes. Existing
uncommitted edits may belong to ongoing work; preserve them.

After meaningful project work, update the handoff and verification ledger with
the actual changes, commands, results, limitations, and next step when the
vault is available. If it is unavailable, include those details in the reply.

Build options and targets are authoritative in `CMakeLists.txt`,
`apps/*/CMakeLists.txt`, and `platformio.ini`. The root `CMakePresets.json`
offers separate quick-rules, full-game, and browser/server Debug builds.
