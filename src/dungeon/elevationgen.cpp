#include "dungeon/elevationgen.h"

#include "dungeon/dungeon.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/roomgen.h"

namespace {
constexpr int AxisCount = ROOM_WIDTH > ROOM_HEIGHT ? ROOM_WIDTH : ROOM_HEIGHT;
constexpr Direction Directions[] = {DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST};
constexpr int8_t Dx[] = {0, 1, 0, -1};
constexpr int8_t Dy[] = {-1, 0, 1, 0};
static_assert(ELEVATION_LAYOUT_WEIGHTS[0] + ELEVATION_LAYOUT_WEIGHTS[1] +
              ELEVATION_LAYOUT_WEIGHTS[2] + ELEVATION_LAYOUT_WEIGHTS[3] +
              ELEVATION_LAYOUT_WEIGHTS[4] == 100, "Layout weights total 100%");

bool inside(int x, int y)
{ return x >= 0 && x < ROOM_WIDTH && y >= 0 && y < ROOM_HEIGHT; }

int axis(Direction uphill, int x, int y)
{
    switch (uphill) {
        case DIR_NORTH: return ROOM_HEIGHT - 1 - y;
        case DIR_WEST: return ROOM_WIDTH - 1 - x;
        case DIR_SOUTH: return y;
        default: return x;
    }
}

struct Bounds {
    int low = AxisCount;
    int high = -1;
    int sideLow = AxisCount;
    int sideHigh = -1;
};

Bounds boundsOf(const DungeonRoom& room, Direction uphill)
{
    Bounds result;
    const auto side = Directions[(static_cast<int>(uphill) / 2 + 1) % 4];
    for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
        for (int x = 1; x < ROOM_WIDTH - 1; ++x) {
            if (!isRoomGeometryWalkable(room.map.tiles[y][x])) continue;
            const int u = axis(uphill, x, y), v = axis(side, x, y);
            if (u < result.low) result.low = u;
            if (u > result.high) result.high = u;
            if (v < result.sideLow) result.sideLow = v;
            if (v > result.sideHigh) result.sideHigh = v;
        }
    return result;
}

int clampPercent(int value)
{ return value < 0 ? 0 : value > 100 ? 100 : value; }

uint8_t bandHeight(ElevationLayout layout, int u, int v, uint8_t feature,
                   bool simple)
{
    if (layout == ElevationLayout::Raised) {
        if (simple || feature % 4 == 0) return u >= 65 ? 3 : 0;
        if (feature % 4 == 1) return u >= 27 && u <= 76 && v >= 27 && v <= 76 ? 3 : 0;
        if (feature % 4 == 2) return v >= 38 && v <= 64 ? 2 : 0;
        return u >= 72 || (u >= 45 && v >= 79) ? 4 : 0;
    }
    if (simple || feature % 2 == 1) return u < 30 ? 0 : u < 66 ? 2 : 4;
    return u >= 30 && u <= 70 && v >= 30 && v <= 70 ? 0 : 2;
}

bool paint(DungeonRoom& room, ElevationLayout layout, Direction uphill,
           ElevationTransition slope, uint8_t feature, bool simple)
{
    const Bounds bounds = boundsOf(room, uphill);
    if (bounds.high <= bounds.low) return false;
    const auto side = Directions[(static_cast<int>(uphill) / 2 + 1) % 4];
    uint8_t levels = 0;
    for (int y = 1; y < ROOM_HEIGHT - 1; ++y) {
        for (int x = 1; x < ROOM_WIDTH - 1; ++x) {
            const bool walkable = isRoomGeometryWalkable(room.map.tiles[y][x]);
            if (!walkable && !getDungeonFurnitureAt(room, x, y)) continue;
            const int u = clampPercent((axis(uphill, x, y) - bounds.low) * 100 /
                                       (bounds.high - bounds.low));
            const int v = bounds.sideHigh > bounds.sideLow
                ? clampPercent((axis(side, x, y) - bounds.sideLow) * 100 /
                               (bounds.sideHigh - bounds.sideLow)) : 50;
            uint8_t level = 0;
            auto transition = ELEVATION_FLAT;
            if (layout == ElevationLayout::FullSlope ||
                (layout == ElevationLayout::PartialSlope && u > 25)) {
                const int grade = layout == ElevationLayout::FullSlope
                    ? u : (u - 25) * 100 / 75;
                level = static_cast<uint8_t>(grade * 4 / 100);
                transition = slope;
            } else if (layout == ElevationLayout::Raised ||
                       layout == ElevationLayout::Sunken) {
                level = bandHeight(layout, u, v, feature, simple);
            }
            setTileElevation(room.map, x, y, level, transition,
                             transition == ELEVATION_FLAT ? DIR_NORTH : uphill);
            if (walkable) levels |= static_cast<uint8_t>(1u << level);
        }
    }
    return (levels & (levels - 1)) != 0;
}

void connectTerraces(DungeonRoom& room, Direction direction,
                     ElevationTransition access, bool broad)
{
    const int primary = direction / 2;
    for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
        for (int x = 1; x < ROOM_WIDTH - 1; ++x) {
            if (!isRoomGeometryWalkable(room.map.tiles[y][x])) continue;
            ElevationTile upper;
            getTileElevation(room.map, x, y, upper);
            if (!upper.level) continue;
            for (int i = 0; i < (broad ? 4 : 2); ++i) {
                const int d = (primary + (i == 1 ? 2 : i == 2 ? 1 : i == 3 ? 3 : 0)) % 4;
                const int nx = x - Dx[d], ny = y - Dy[d];
                ElevationTile lower;
                if (!inside(nx, ny) || !isRoomGeometryWalkable(room.map.tiles[ny][nx]) ||
                    !getTileElevation(room.map, nx, ny, lower) || lower.level >= upper.level)
                    continue;
                setTileElevation(room.map, x, y, upper.level, access, Directions[d]);
                break;
            }
        }
}

void bringDoorsToLanding(DungeonRoom& room)
{
    for (uint8_t i = 0; i < room.connectionCount && i < MAX_ROOM_CONNECTIONS; ++i) {
        const auto& door = room.connections[i];
        const int d = door.direction / 2;
        ElevationTile landing;
        if (getTileElevation(room.map, door.x - Dx[d], door.y - Dy[d], landing))
            setTileElevation(room.map, door.x, door.y, landing.level,
                             landing.transition, landing.uphill);
    }
}

bool repairEncounterFooting(DungeonRoom& room)
{
    const auto* theme = getDungeonThemeDefinition(room.encounterTheme);
    bool repaired = false;
    for (int y = 1; y < ROOM_HEIGHT - 2; ++y)
        for (int x = 1; x < ROOM_WIDTH - 2; ++x) {
            const auto marker = room.map.tiles[y][x];
            if (marker != TILE_GIANT_SPIDER_START &&
                !(marker == TILE_ENEMY_START && theme && theme->placementFootprint == 2))
                continue;
            if (hasElevationFootprintSupport(room.map, x, y, 2, 2)) continue;
            ElevationTile tile;
            getTileElevation(room.map, x, y, tile);
            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx)
                    setTileElevation(room.map, x + dx, y + dy, tile.level);
            repaired = true;
        }
    return repaired;
}

uint32_t mix(uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

ElevationLayout selectThemedLayout(uint8_t roll, EncounterTheme theme)
{
    int raised = ELEVATION_LAYOUT_WEIGHTS[1];
    int sunken = ELEVATION_LAYOUT_WEIGHTS[2];
    int partial = ELEVATION_LAYOUT_WEIGHTS[3];
    // Shift two points between mixed layouts. Flat and fully sloped weights
    // stay fixed independently of theme.
    constexpr int bias = 2;
    switch (theme) {
        case ENCOUNTER_GOBLIN: raised += bias; sunken -= bias; break;
        case ENCOUNTER_UNDEAD: raised -= bias; sunken += bias; break;
        case ENCOUNTER_ABERRATION: raised -= bias; partial += bias; break;
        case ENCOUNTER_SPIDER: raised += bias; partial -= bias; break;
        default: return selectElevationLayout(roll);
    }
    int limit = ELEVATION_LAYOUT_WEIGHTS[0];
    if (roll < limit) return ElevationLayout::Flat;
    if (roll < (limit += raised)) return ElevationLayout::Raised;
    if (roll < (limit += sunken)) return ElevationLayout::Sunken;
    if (roll < (limit += partial)) return ElevationLayout::PartialSlope;
    return ElevationLayout::FullSlope;
}
}

bool isProceduralElevationEligible(const DungeonRoom& room)
{
    return room.puzzleType == PUZZLE_NONE &&
        (room.type == ROOM_COMBAT || room.type == ROOM_AMBUSH ||
         room.type == ROOM_EMPTY || room.type == ROOM_BOSS ||
         room.type == ROOM_TREASURE);
}

ElevationLayout selectElevationLayout(uint8_t roll)
{
    unsigned limit = 0;
    for (uint8_t i = 0; i < ELEVATION_LAYOUT_COUNT; ++i) {
        limit += ELEVATION_LAYOUT_WEIGHTS[i];
        if (roll < limit) return static_cast<ElevationLayout>(i);
    }
    return ElevationLayout::FullSlope;
}

RoomTraversal classifyRoomTraversal(const DungeonRoom& room, int x, int y,
                                    int nx, int ny, const Entity* actor)
{
    if (!inside(x, y) || !inside(nx, ny) ||
        !((x == nx && (ny == y - 1 || ny == y + 1)) ||
          (y == ny && (nx == x - 1 || nx == x + 1))) ||
        !isRoomGeometryWalkable(room.map.tiles[y][x]) ||
        !isRoomGeometryWalkable(room.map.tiles[ny][nx])) return RoomTraversal::Blocked;
    if (actor && isAirborne(*actor)) {
        uint8_t altitude = 0;
        if (planFlightStep(*actor, room.map, x, y, nx, ny, altitude))
            return RoomTraversal::Capability;
    }
    if (isTerrainGap(room, x, y) || isTerrainGap(room, nx, ny))
        return canTraverseTerrainPlank(room, x, y, nx, ny)
            ? RoomTraversal::Equipment : RoomTraversal::Blocked;
    if (room.map.elevation[y][x] == 0 && room.map.elevation[ny][nx] == 0)
        return room.map.tiles[ny][nx] == TILE_RUBBLE
            ? RoomTraversal::Difficult : RoomTraversal::Level;
    const auto plan = planElevationStep(room.map, x, y, nx, ny);
    if (!plan.valid) return RoomTraversal::Blocked;
    if (plan.needsCheck || plan.explicitDescent)
        return actor && canNaturallyClimb(*actor) ? RoomTraversal::Capability :
                                                   RoomTraversal::Skill;
    return plan.cost > 1 || room.map.tiles[ny][nx] == TILE_RUBBLE
        ? RoomTraversal::Difficult : RoomTraversal::Level;
}

bool applyElevationLayout(DungeonRoom& room, ElevationLayout layout,
                          Direction uphill, ElevationTransition slope, uint8_t feature,
                          ElevationGenerationStatistics* stats)
{
    if (!isProceduralElevationEligible(room) ||
        layout >= ElevationLayout::Count || uphill > DIR_WEST ||
        (static_cast<uint8_t>(uphill) & 1) ||
        (slope != ELEVATION_GENTLE_SLOPE && slope != ELEVATION_STEEP_SLOPE))
        return false;
    const auto index = static_cast<uint8_t>(layout);
    if (stats) ++stats->selected[index];
    if (layout == ElevationLayout::Flat) {
        clearRoomElevation(room.map);
        if (stats) ++stats->accepted[index];
        return true;
    }
    const ElevationSurface surface = room.map.slopeSurface;
    const bool terraces = layout == ElevationLayout::Raised ||
                          layout == ElevationLayout::Sunken;
    // Bound repair work. Keep the selected family and use broader access
    // edges before substituting a simpler feature in the same family.
    for (int attempt = 0; attempt < 3; ++attempt) {
        clearRoomElevation(room.map);
        room.map.slopeSurface = surface;
        const Direction facing = attempt == 2
            ? Directions[(uphill / 2 + 1) % 4] : uphill;
        if (!paint(room, layout, facing, slope, feature, attempt > 0)) {
            if (stats) ++stats->insufficientSpan;
            continue;
        }
        const bool repairedFooting = terraces && repairEncounterFooting(room);
        if (terraces) {
            const auto access = attempt == 0 && (feature & 4)
                ? ELEVATION_GENTLE_SLOPE : ELEVATION_STAIRS;
            connectTerraces(room, facing, access, attempt > 0);
        }
        bringDoorsToLanding(room);
        if (!validateRoomConnectivity(room)) {
            if (stats) ++stats->disconnected;
            continue;
        }
        if (!validateRoomConnectivity(room, false)) {
            if (stats) ++stats->cliffOnlyAccess;
            if (!terraces || attempt != 0) continue;
            connectTerraces(room, facing, ELEVATION_STAIRS, true);
            bringDoorsToLanding(room);
            if (!validateRoomConnectivity(room, false)) continue;
            if (stats) ++stats->repairs;
        } else if (stats && (attempt > 0 || repairedFooting)) {
            ++stats->repairs;
        }
        if (stats) ++stats->accepted[index];
        return true;
    }
    clearRoomElevation(room.map);
    if (stats) {
        ++stats->fallbacks;
        ++stats->accepted[0];
    }
    return false;
}

void generateRoomElevation(DungeonRoom& room, uint32_t seed,
                           ElevationGenerationStatistics* stats)
{
    if (!isProceduralElevationEligible(room)) return;
    const uint32_t roll = mix(seed);
    const auto layout = selectThemedLayout(roll % 100, room.encounterTheme);
    const Direction uphill = Directions[(roll >> 8) & 3];
    const unsigned grade = (roll >> 12) % 100;
    // Natural themes favor steep inclines. Goblinoid and crypt rooms favor
    // constructed gentle grades and stairs; every theme keeps every family.
    const unsigned steepChance = room.encounterTheme == ENCOUNTER_SPIDER ? 70 :
        room.encounterTheme == ENCOUNTER_ABERRATION ? 60 :
        room.encounterTheme == ENCOUNTER_GOBLIN ? 50 : 35;
    const auto slope = grade < steepChance ? ELEVATION_STEEP_SLOPE : ELEVATION_GENTLE_SLOPE;
    // Required steep terrain uses the ordinary retryable DC 15. A gentle
    // themed slope may still carry its surface for authored hazards/checks.
    if (slope == ELEVATION_GENTLE_SLOPE)
        room.map.slopeSurface = room.encounterTheme == ENCOUNTER_ABERRATION
            ? ELEVATION_SLIPPERY_STONE : room.encounterTheme == ENCOUNTER_UNDEAD
            ? ELEVATION_CRUMBLING_STONE : ELEVATION_STEEP_ROCK;
    if (applyElevationLayout(room, layout, uphill, slope,
                             static_cast<uint8_t>(roll >> 20), stats) &&
        layout != ElevationLayout::Flat)
        populateElevationEquipmentSites(room, mix(seed ^ 0xe7500u));
}
