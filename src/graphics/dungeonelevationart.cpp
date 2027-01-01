#include "dungeonelevationart.h"

#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"

namespace {
uint16_t shade(uint16_t base, int amount)
{
    int r = (base >> 11) & 31, g = (base >> 5) & 63, b = base & 31;
    r += amount; g += amount * 2; b += amount;
    if (r < 0) r = 0; else if (r > 31) r = 31;
    if (g < 0) g = 0; else if (g > 63) g = 63;
    if (b < 0) b = 0; else if (b > 31) b = 31;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

struct Neighbors {
    int north = 0, east = 0, south = 0, west = 0;
};

Neighbors neighborLevels(const RoomMap& map, int x, int y, int own)
{
    Neighbors result;
    result.north = result.east = result.south = result.west = own;
    ElevationTile tile;
    if (getTileElevation(map, x, y - 1, tile)) result.north = tile.level;
    if (getTileElevation(map, x + 1, y, tile)) result.east = tile.level;
    if (getTileElevation(map, x, y + 1, tile)) result.south = tile.level;
    if (getTileElevation(map, x - 1, y, tile)) result.west = tile.level;
    return result;
}

int ascentCoordinate(Direction uphill, int px, int py)
{
    switch (uphill) {
        case DIR_NORTH: return 15 - py;
        case DIR_EAST: return px;
        case DIR_SOUTH: return py;
        case DIR_WEST: return 15 - px;
        default: return 0;
    }
}

int crossCoordinate(Direction uphill, int px, int py)
{
    return uphill == DIR_NORTH || uphill == DIR_SOUTH ? px : py;
}
}

bool dungeonElevationArtNeeded(const RoomMap& map, int x, int y)
{
    return prepareDungeonElevationArt(map, x, y).needed;
}

DungeonElevationArtTile prepareDungeonElevationArt(const RoomMap& map, int x, int y)
{
    DungeonElevationArtTile result;
    ElevationTile tile;
    if (!getTileElevation(map, x, y, tile)) return result;
    const Neighbors adjacent = neighborLevels(map, x, y, tile.level);
    result.level = tile.level;
    result.transition = static_cast<uint8_t>(tile.transition);
    result.uphill = static_cast<uint8_t>(tile.uphill);
    result.north = adjacent.north;
    result.east = adjacent.east;
    result.south = adjacent.south;
    result.west = adjacent.west;
    // Height changes within one continuous incline are not cliff edges.
    bool continuous = false;
    if (isContinuousSlope(map, x, y, x, y - 1, continuous) && continuous)
        result.north = tile.level;
    if (isContinuousSlope(map, x, y, x + 1, y, continuous) && continuous)
        result.east = tile.level;
    if (isContinuousSlope(map, x, y, x, y + 1, continuous) && continuous)
        result.south = tile.level;
    if (isContinuousSlope(map, x, y, x - 1, y, continuous) && continuous)
        result.west = tile.level;
    result.needed = tile.level != 0 || tile.transition != ELEVATION_FLAT ||
        adjacent.north != tile.level || adjacent.east != tile.level ||
        adjacent.south != tile.level || adjacent.west != tile.level;
    return result;
}

uint16_t dungeonElevationArtPixel(const RoomMap& map, int x, int y,
                                  int px, int py, uint16_t base, bool wall)
{
    return dungeonElevationArtPixel(prepareDungeonElevationArt(map, x, y),
                                    x, y, px, py, base, wall);
}

uint16_t dungeonElevationArtPixel(const DungeonElevationArtTile& tile,
                                  int x, int y, int px, int py,
                                  uint16_t base, bool wall)
{
    if (!tile.needed || px < 0 || px >= TILE_SIZE ||
        py < 0 || py >= TILE_SIZE) return base;
    int amount = static_cast<int>(tile.level) * 2; // Slight lift, retains the theme palette.
    if (!wall) {
        const Direction uphill = static_cast<Direction>(tile.uphill);
        const int along = ascentCoordinate(uphill, px, py);
        const int across = crossCoordinate(uphill, px, py);
        switch (static_cast<ElevationTransition>(tile.transition)) {
            case ELEVATION_STAIRS: {
                // Step treads are perpendicular to ascent. Lateral neighbors
                // share the same phase, making wide staircases read as one.
                const int phase = along & 3;
                amount += phase == 0 ? -6 : phase == 1 ? 3 : phase == 2 ? 1 : -2;
                if ((across & 7) == 1 && phase == 2) amount -= 1;
                break;
            }
            case ELEVATION_GENTLE_SLOPE:
                amount += (along - 8) / 8;
                // Faint diagonal stone grain crosses tile seams in a broad
                // incline instead of framing every tile as its own ramp.
                {
                    const int globalAlong = (uphill == DIR_NORTH ? -y * 16 :
                        uphill == DIR_SOUTH ? y * 16 :
                        uphill == DIR_EAST ? x * 16 : -x * 16) + along;
                    const int globalAcross =
                        (uphill == DIR_NORTH || uphill == DIR_SOUTH ? x : y) * 16 + across;
                    if (((globalAlong + globalAcross / 3) & 15) < 2)
                        amount -= 2;
                }
                if (((x * 17 + y * 11 + px * 3 + py * 5) & 31) == 0) amount += 2;
                break;
            case ELEVATION_STEEP_SLOPE:
                amount += (along - 8) / 4;
                if (((across * 7 + along * 3 + x * 5 + y * 11) & 15) < 3)
                    amount -= 3; // Scattered footholds and exposed rock.
                break;
            case ELEVATION_VERTICAL_FACE:
                amount += along < 3 ? -8 : along < 6 ? -5 : along > 13 ? 3 : -2;
                break;
            default: break;
        }

        // Both sides of a height boundary are drawn within their existing
        // tiles. Corners naturally combine two edges without extra map cells.
        const int edge = tile.transition == ELEVATION_VERTICAL_FACE ? 3 : 2;
        if (tile.north < tile.level && py < edge) amount += py == 0 ? 5 : -3;
        if (tile.east < tile.level && px >= 16 - edge) amount += px == 15 ? 4 : -3;
        if (tile.south < tile.level && py >= 16 - edge) amount += py == 15 ? -8 : 4;
        if (tile.west < tile.level && px < edge) amount += px == 0 ? 5 : -3;
        if (tile.north > tile.level && py < 3) amount -= 3 + tile.north - tile.level;
        if (tile.east > tile.level && px >= 13) amount -= 3 + tile.east - tile.level;
        if (tile.south > tile.level && py >= 13) amount -= 3 + tile.south - tile.level;
        if (tile.west > tile.level && px < 3) amount -= 3 + tile.west - tile.level;
    }
    return amount == 0 ? base : shade(base, amount);
}
