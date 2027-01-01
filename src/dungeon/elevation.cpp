#include "elevation.h"
#include "dungeon.h"
#include <string.h>

namespace {
bool valid(int x, int y) { return x >= 0 && y >= 0 && x < ROOM_WIDTH && y < ROOM_HEIGHT; }
bool cardinal(Direction direction) {
    return direction == DIR_NORTH || direction == DIR_EAST ||
           direction == DIR_SOUTH || direction == DIR_WEST;
}
uint8_t directionBits(Direction direction) {
    switch (direction) {
        case DIR_EAST: return 1;
        case DIR_SOUTH: return 2;
        case DIR_WEST: return 3;
        default: return 0;
    }
}
Direction fromBits(uint8_t bits) {
    static const Direction directions[] = {DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST};
    return directions[bits];
}
bool edgeDirection(int fromX, int fromY, int toX, int toY, Direction& direction) {
    if (toX == fromX && toY == fromY - 1) direction = DIR_NORTH;
    else if (toX == fromX + 1 && toY == fromY) direction = DIR_EAST;
    else if (toX == fromX && toY == fromY + 1) direction = DIR_SOUTH;
    else if (toX == fromX - 1 && toY == fromY) direction = DIR_WEST;
    else return false;
    return true;
}
Direction opposite(Direction direction) { return fromBits((directionBits(direction) + 2u) & 3u); }
bool edge(const RoomMap& map, int fromX, int fromY, int toX, int toY,
          ElevationTile& from, ElevationTile& to, Direction& direction) {
    return valid(fromX, fromY) && valid(toX, toY) &&
           edgeDirection(fromX, fromY, toX, toY, direction) &&
           getTileElevation(map, fromX, fromY, from) &&
           getTileElevation(map, toX, toY, to);
}
bool aligned(const ElevationTile& tile, Direction ascent) {
    return tile.transition != ELEVATION_FLAT && tile.uphill == ascent;
}
}

bool setTileElevation(RoomMap& map, int x, int y, uint8_t level,
                      ElevationTransition transition, Direction uphill) {
    if (!valid(x, y) || level > 4 || transition > ELEVATION_VERTICAL_FACE ||
        !cardinal(uphill) || (transition == ELEVATION_FLAT && uphill != DIR_NORTH)) return false;
    map.elevation[y][x] = static_cast<uint8_t>(level |
        (static_cast<uint8_t>(transition) << 3) | (directionBits(uphill) << 6));
    return true;
}

bool getTileElevation(const RoomMap& map, int x, int y, ElevationTile& result) {
    if (!valid(x, y)) return false;
    const uint8_t packed = map.elevation[y][x];
    ElevationTile decoded;
    decoded.level = packed & 7u;
    decoded.transition = static_cast<ElevationTransition>((packed >> 3) & 7u);
    decoded.uphill = fromBits(packed >> 6);
    if (decoded.level > 4 || decoded.transition > ELEVATION_VERTICAL_FACE ||
        (decoded.transition == ELEVATION_FLAT && decoded.uphill != DIR_NORTH)) return false;
    result = decoded;
    return true;
}

bool getTileElevationFeet(const RoomMap& map, int x, int y, uint8_t& feet) {
    ElevationTile tile;
    if (!getTileElevation(map, x, y, tile)) return false;
    feet = static_cast<uint8_t>(tile.level * 5u);
    return true;
}

bool getElevationDifferenceFeet(const RoomMap& map, int fromX, int fromY,
                                int toX, int toY, int8_t& difference) {
    ElevationTile from, to;
    if (!getTileElevation(map, fromX, fromY, from) ||
        !getTileElevation(map, toX, toY, to)) return false;
    difference = static_cast<int8_t>((static_cast<int>(to.level) - from.level) * 5);
    return true;
}

bool getElevationTransition(const RoomMap& map, int fromX, int fromY,
                            int toX, int toY, ElevationTransition& result) {
    ElevationTile from, to; Direction direction;
    if (!edge(map, fromX, fromY, toX, toY, from, to, direction)) return false;
    if (from.level == to.level) {
        if (from.transition != ELEVATION_FLAT &&
            to.transition != ELEVATION_FLAT &&
            (from.transition != to.transition || from.uphill != to.uphill)) {
            // Different stair runs can meet on the same landing.
            if (from.transition != ELEVATION_STAIRS &&
                to.transition != ELEVATION_STAIRS) return false;
            result = ELEVATION_FLAT;
            return true;
        }
        result = from.transition != ELEVATION_FLAT
            ? from.transition : to.transition;
        return true;
    }
    const Direction ascent = to.level > from.level ? direction : opposite(direction);
    const bool fromAligned = aligned(from, ascent), toAligned = aligned(to, ascent);
    if (fromAligned && toAligned && from.transition != to.transition) return false;
    result = fromAligned ? from.transition : toAligned ? to.transition : ELEVATION_VERTICAL_FACE;
    return true;
}

bool getElevationMovement(const RoomMap& map, int fromX, int fromY,
                          int toX, int toY, ElevationMovement& result) {
    ElevationTile from, to; Direction direction;
    if (!edge(map, fromX, fromY, toX, toY, from, to, direction)) return false;
    if (to.level > from.level) result = ELEVATION_UPHILL;
    else if (to.level < from.level) result = ELEVATION_DOWNHILL;
    else if (from.transition != ELEVATION_FLAT || to.transition != ELEVATION_FLAT) {
        const Direction uphill = from.transition != ELEVATION_FLAT
            ? from.uphill : to.uphill;
        result = direction == uphill ? ELEVATION_UPHILL :
            direction == opposite(uphill) ? ELEVATION_DOWNHILL : ELEVATION_LATERAL;
    }
    else result = ELEVATION_LEVEL;
    return true;
}

bool isContinuousSlope(const RoomMap& map, int fromX, int fromY,
                       int toX, int toY, bool& result) {
    ElevationTile from, to; Direction direction;
    if (!edge(map, fromX, fromY, toX, toY, from, to, direction)) return false;
    result = (from.transition == ELEVATION_GENTLE_SLOPE ||
              from.transition == ELEVATION_STEEP_SLOPE) &&
             from.transition == to.transition && from.uphill == to.uphill;
    return true;
}

bool crossesElevationBoundary(const RoomMap& map, int fromX, int fromY,
                              int toX, int toY, bool& result) {
    Direction direction;
    if (!edgeDirection(fromX, fromY, toX, toY, direction)) return false;
    int8_t difference;
    if (!getElevationDifferenceFeet(map, fromX, fromY, toX, toY, difference)) return false;
    result = difference != 0;
    return true;
}

bool getPotentialDropFeet(const RoomMap& map, int fromX, int fromY,
                          int toX, int toY, uint8_t& feet) {
    Direction direction;
    if (!edgeDirection(fromX, fromY, toX, toY, direction)) return false;
    int8_t difference;
    if (!getElevationDifferenceFeet(map, fromX, fromY, toX, toY, difference)) return false;
    feet = difference < 0 ? static_cast<uint8_t>(-difference) : 0;
    return true;
}

bool hasElevationFootprintSupport(const RoomMap& map, int x, int y,
                                  int width, int height)
{
    if (!valid(x, y) || !valid(x + width - 1, y + height - 1) ||
        width < 1 || height < 1) return false;
    for (int dy = 0; dy < height; ++dy)
        for (int dx = 0; dx < width; ++dx) {
            const auto edgeSupports = [&](int nx, int ny) {
                ElevationTransition transition;
                return getElevationTransition(map, x + dx, y + dy, nx, ny, transition) &&
                       transition != ELEVATION_VERTICAL_FACE;
            };
            if ((dx + 1 < width && !edgeSupports(x + dx + 1, y + dy)) ||
                (dy + 1 < height && !edgeSupports(x + dx, y + dy + 1))) return false;
        }
    return true;
}

void clearRoomElevation(RoomMap& map) {
    memset(map.elevation, 0, sizeof(map.elevation));
    map.ceilingLevel = 6;
    map.slopeSurface = ELEVATION_STEEP_ROCK;
}
