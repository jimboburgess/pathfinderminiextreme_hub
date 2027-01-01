#ifndef PFME_DUNGEON_ELEVATION_ART_H
#define PFME_DUNGEON_ELEVATION_ART_H

#include <stdint.h>

struct RoomMap;

struct DungeonElevationArtTile {
    uint8_t level = 0;
    uint8_t transition = 0;
    uint8_t uphill = 0;
    uint8_t north = 0;
    uint8_t east = 0;
    uint8_t south = 0;
    uint8_t west = 0;
    bool needed = false;
};

// Pure RGB565 terrain painter. Applied before existing per-pixel dungeon light.
// Flat legacy tiles pass through unchanged; no sprite or framebuffer is stored.
bool dungeonElevationArtNeeded(const RoomMap& map, int x, int y);
DungeonElevationArtTile prepareDungeonElevationArt(const RoomMap& map, int x, int y);
uint16_t dungeonElevationArtPixel(const DungeonElevationArtTile& tile,
                                  int x, int y, int px, int py,
                                  uint16_t base, bool wall);
uint16_t dungeonElevationArtPixel(const RoomMap& map, int x, int y,
                                  int px, int py, uint16_t base, bool wall);

#endif
