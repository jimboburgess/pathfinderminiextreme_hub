#ifndef PFME_MAP_SEARCHDESCRIPTIONS_H
#define PFME_MAP_SEARCHDESCRIPTIONS_H

#include <stdint.h>
#include "graphics/tiles.h"

struct Dungeon;
struct DungeonRoom;

// Visual categories follow the same tile/decor decisions as roomdraw.cpp.
// Selection is cosmetic and never consumes gameplay random numbers.
enum class SearchScene : uint8_t {
    PLAIN_STONE, CRACKED_STONE, WORN_STONE, STAINED_STONE,
    MOSSY_STONE, UNEVEN_STONE, MASONRY, CRACKED_MASONRY,
    WEATHERED_MASONRY, RUBBLE, RUBBLE_CHIPPED, RUBBLE_DUSTY,
    CRATE, BARREL, BARREL_DEBRIS,
    CHAIR, DRAWERS, COFFIN, SARCOPHAGUS, URN, SKULL, BONES,
    WEB, EGG_SAC, CLAW_MARKS, GROWTH, GROWTH_EYE, SLIME,
    JUNK, WEAPON_RACK, SHIELD, BANNER, CRYSTAL, TORCH,
    FOUNTAIN, DOOR, PILLAR, STATUE, BRAZIER, CHEST,
    REMAINS, REVEALED_TRAP, DISARMED_TRAP, KNOWN_MIMIC,
    GRASS, TREE, MUD, BRUSH, FOREST_STONE, WATER,
    BOOKSHELF, FIREPLACE, HEARTH, RUG, DESK, STUDY_CLUTTER,
    PUZZLE, UNKNOWN, COUNT
};

SearchScene dungeonSearchSceneAt(const Dungeon& world,
                                 const DungeonRoom& room, int x, int y);
SearchScene forestSearchScene(TileType tile);
const char* searchSceneDescription(SearchScene scene, uint32_t cosmeticSeed,
                                   uint8_t sequence);

#endif
