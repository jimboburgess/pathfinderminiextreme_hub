#ifndef PFME_DUNGEON_STONE_H
#define PFME_DUNGEON_STONE_H

#include <stdint.h>

struct Dungeon;
struct DungeonRoom;
enum EncounterTheme : uint8_t;

// The immutable, generated graph is the visual seed. No texture state needs
// to be saved or sent separately from the existing multiplayer graph.
uint32_t dungeonStoneSeed(const Dungeon& world);
uint32_t dungeonStoneRoomKey(const DungeonRoom& room);
uint8_t dungeonFloorStoneVariant(uint32_t seed, uint32_t roomKey,
                                uint8_t x, uint8_t y);
uint8_t dungeonWallStoneVariant(uint32_t seed, uint32_t roomKey,
                               uint8_t x, uint8_t y);
// Prefer the run's authoritative theme: puzzle rooms can have ENCOUNTER_NONE.
uint8_t dungeonStoneThemeIndex(EncounterTheme dungeonTheme,
                               EncounterTheme roomTheme);

#endif
