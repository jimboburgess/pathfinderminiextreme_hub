#ifndef PFME_DUNGEON_ELEVATION_H
#define PFME_DUNGEON_ELEVATION_H

#include <stdint.h>
#include "data/direction.h"

struct RoomMap;

enum ElevationSurface : uint8_t {
    ELEVATION_ROUGH_STONE, ELEVATION_STEEP_ROCK,
    ELEVATION_CRUMBLING_STONE, ELEVATION_SLIPPERY_STONE
};

enum ElevationTransition : uint8_t {
    ELEVATION_FLAT = 0,
    ELEVATION_STAIRS = 1,
    ELEVATION_GENTLE_SLOPE = 2,
    ELEVATION_STEEP_SLOPE = 3,
    ELEVATION_VERTICAL_FACE = 4
};

enum ElevationMovement : uint8_t {
    ELEVATION_LEVEL,
    ELEVATION_UPHILL,
    ELEVATION_DOWNHILL,
    ELEVATION_LATERAL
};

struct ElevationTile {
    uint8_t level = 0;
    ElevationTransition transition = ELEVATION_FLAT;
    Direction uphill = DIR_NORTH;
};

// All queries return false for invalid coordinates or malformed tile metadata.
// Edge queries require cardinally adjacent tiles; height difference accepts
// any two valid tiles. Diagonal movement can compose two cardinal edges later.
bool setTileElevation(RoomMap& map, int x, int y, uint8_t level,
                      ElevationTransition transition = ELEVATION_FLAT,
                      Direction uphill = DIR_NORTH);
bool getTileElevation(const RoomMap& map, int x, int y, ElevationTile& result);
bool getTileElevationFeet(const RoomMap& map, int x, int y, uint8_t& feet);
bool getElevationDifferenceFeet(const RoomMap& map, int fromX, int fromY,
                                int toX, int toY, int8_t& difference);
bool getElevationTransition(const RoomMap& map, int fromX, int fromY,
                            int toX, int toY, ElevationTransition& result);
bool getElevationMovement(const RoomMap& map, int fromX, int fromY,
                          int toX, int toY, ElevationMovement& result);
bool isContinuousSlope(const RoomMap& map, int fromX, int fromY,
                       int toX, int toY, bool& result);
bool crossesElevationBoundary(const RoomMap& map, int fromX, int fromY,
                              int toX, int toY, bool& result);
bool getPotentialDropFeet(const RoomMap& map, int fromX, int fromY,
                          int toX, int toY, uint8_t& feet);
bool hasElevationFootprintSupport(const RoomMap& map, int x, int y,
                                  int width, int height);
void clearRoomElevation(RoomMap& map);

#endif
