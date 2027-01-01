#include "dungeon/flight.h"

#include "characters/conditions.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/traps.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "map/activemap.h"
#include "map/movement.h"

namespace {
struct MonsterMovementDefinition { MonsterID id; uint8_t capabilities; };
// Flash-resident companion metadata for the existing monster definitions.
const MonsterMovementDefinition movementDefinitions[] = {
    {MONSTER_GIANT_SPIDER, MOVEMENT_NATURAL_CLIMB},
    {MONSTER_MEDIUM_SPIDER, MOVEMENT_NATURAL_CLIMB},
    {MONSTER_GIANT_SPIDER_QUEEN, MOVEMENT_NATURAL_CLIMB},
    {MONSTER_PHASE_SPIDER, MOVEMENT_NATURAL_CLIMB},
    {MONSTER_ETTERCAP, MOVEMENT_NATURAL_CLIMB},
    {MONSTER_DRIDER, MOVEMENT_NATURAL_CLIMB},
    {MONSTER_CHOKER, MOVEMENT_NATURAL_CLIMB},
    {MONSTER_DARKMANTLE, MOVEMENT_NATURAL_FLY},
    {MONSTER_SPECTATOR, MOVEMENT_NATURAL_FLY},
    {MONSTER_BEHOLDER, MOVEMENT_NATURAL_FLY},
    {MONSTER_ELDER_BEHOLDER, MOVEMENT_NATURAL_FLY},
    {MONSTER_CLOAKER, MOVEMENT_NATURAL_FLY},
    {MONSTER_MANTICORE, MOVEMENT_NATURAL_FLY},
    {MONSTER_CHIMERA, MOVEMENT_NATURAL_FLY},
    {MONSTER_WRAITH, MOVEMENT_NATURAL_FLY}
};

const RoomMap* currentMap()
{
    return gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount
        ? &dungeon.rooms[dungeon.currentRoom].map : nullptr;
}

int terrainLevel(const RoomMap& map, int x, int y)
{
    ElevationTile tile;
    return getTileElevation(map, x, y, tile) ? tile.level : -1;
}

int highestFloor(const Entity& entity, const RoomMap& map, int x, int y)
{
    int level = -1;
    for (int dy = 0; dy < getEntityTileHeight(entity); ++dy)
        for (int dx = 0; dx < getEntityTileWidth(entity); ++dx) {
            const int tile = terrainLevel(map, x + dx, y + dy);
            if (tile < 0) return -1;
            if (tile > level) level = tile;
        }
    return level;
}

bool fitsCeiling(const Entity& entity, const RoomMap& map,
                 int x, int y, int relativeAltitude)
{
    const int floor = highestFloor(entity, map, x, y);
    const int height = getEntityTileHeight(entity) > getEntityTileWidth(entity)
        ? getEntityTileHeight(entity) : getEntityTileWidth(entity);
    return floor >= 0 && relativeAltitude >= 0 &&
           floor + relativeAltitude + height <= map.ceilingLevel;
}

bool safeLanding(const Entity& entity, const RoomMap& map)
{
    if (highestFloor(entity, map, entity.x, entity.y) < 0) return false;
    const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    for (int dy = 0; dy < getEntityTileHeight(entity); ++dy)
        for (int dx = 0; dx < getEntityTileWidth(entity); ++dx) {
            const int x = entity.x + dx, y = entity.y + dy;
            if (!isDungeonFloorTerrain(map.tiles[y][x]) ||
                (isTerrainGap(room, x, y) &&
                 (getEntityTileWidth(entity) != 1 || getEntityTileHeight(entity) != 1 ||
                  !hasTerrainPlank(room, x, y)))) return false;
        }
    return true;
}

bool spendFlightMovement(Entity& entity, uint8_t cost, bool inCombat)
{
    if (!inCombat) return true;
    if (!canAffordMovementCost(entity, cost)) return false;
    spendMovementCost(entity, cost);
    entity.turn.moveActionUsed = true;
    return true;
}
}

uint8_t getMovementCapabilities(const Entity& entity)
{
    uint8_t flags = MOVEMENT_GROUND;
    if (entity.monsterID != MONSTER_NONE)
        for (const MonsterMovementDefinition& definition : movementDefinitions)
            if (definition.id == entity.monsterID) {
                flags |= definition.capabilities;
                break;
            }
    const Condition* flight = getCondition(entity.character, CONDITION_FLYING);
    if (flight && flight->roundsRemaining > 0)
        flags |= MOVEMENT_MAGICAL_FLY;
    return flags;
}

bool canNaturallyClimb(const Entity& entity)
{ return (getMovementCapabilities(entity) & MOVEMENT_NATURAL_CLIMB) != 0; }
bool canNaturallyFly(const Entity& entity)
{ return (getMovementCapabilities(entity) & MOVEMENT_NATURAL_FLY) != 0; }
bool canFly(const Entity& entity)
{ return (getMovementCapabilities(entity) &
          (MOVEMENT_NATURAL_FLY | MOVEMENT_MAGICAL_FLY)) != 0; }

void initializeNaturalFlight(Entity& entity)
{
    if (!canNaturallyFly(entity)) return;
    const RoomMap* map = currentMap();
    const int altitude = map && fitsCeiling(entity, *map,
        entity.x, entity.y, 1) ? 1 : 0;
    addCondition(entity.character, CONDITION_FLYING, altitude, 0);
}

bool canBeginFlight(const Entity& entity)
{
    const RoomMap* map = currentMap();
    return map && fitsCeiling(entity, *map, entity.x, entity.y, 1);
}

void fitFlightToRoom(Entity& entity, const RoomMap& map)
{
    Condition* flight = getCondition(entity.character, CONDITION_FLYING);
    if (!flight) return;
    int altitude = getFlightAltitudeLevels(entity);
    while (altitude > 0 &&
           !fitsCeiling(entity, map, entity.x, entity.y, altitude))
        --altitude;
    flight->value = altitude;
}

uint8_t getFlightAltitudeLevels(const Entity& entity)
{
    const Condition* flight = getCondition(entity.character, CONDITION_FLYING);
    return flight && flight->value > 0 && flight->value <= 12
        ? static_cast<uint8_t>(flight->value) : 0;
}

bool isAirborne(const Entity& entity) { return getFlightAltitudeLevels(entity) != 0; }

int getEffectiveElevationLevel(const Entity& entity, int x, int y)
{
    const RoomMap* map = currentMap();
    if (!map) return 0;
    int height = terrainLevel(*map, x, y) + getFlightAltitudeLevels(entity);
    if (const auto* pit = getCondition(entity.character, CONDITION_PIT_BOTTOM))
        if (x == entity.x && y == entity.y && !isAirborne(entity))
            height -= pit->value / 5;
    return height;
}

int getEffectiveElevationFeet(const Entity& entity, int x, int y)
{ return getEffectiveElevationLevel(entity, x, y) * 5; }

uint8_t planFlightStep(const Entity& entity, const RoomMap& map,
                       int fromX, int fromY, int toX, int toY,
                       uint8_t& targetAltitude)
{
    targetAltitude = 0;
    if (!isAirborne(entity) ||
        (fromX == toX && fromY == toY) ||
        (fromX - toX > 1 || toX - fromX > 1 ||
         fromY - toY > 1 || toY - fromY > 1)) return 0;
    const int fromFloor = highestFloor(entity, map, fromX, fromY);
    const int toFloor = highestFloor(entity, map, toX, toY);
    if (fromFloor < 0 || toFloor < 0) return 0;
    for (int dy = 0; dy < getEntityTileHeight(entity); ++dy)
        for (int dx = 0; dx < getEntityTileWidth(entity); ++dx)
            if (!isDungeonFloorTerrain(map.tiles[toY + dy][toX + dx]))
                return 0;
    if (&map == currentMap()) {
        const auto& room = dungeon.rooms[dungeon.currentRoom];
        for (int dy = 0; dy < getEntityTileHeight(entity); ++dy)
            for (int dx = 0; dx < getEntityTileWidth(entity); ++dx) {
                const int x = toX + dx, y = toY + dy;
                if (isTerrainGap(room, x, y) && !isOpenCollapsingPitTile(room, x, y) &&
                    !hasTerrainPlank(room, x, y)) return 0;
            }
    }
    const int oldAbsolute = fromFloor + getFlightAltitudeLevels(entity);
    const int nextAbsolute = oldAbsolute > toFloor ? oldAbsolute : toFloor + 1;
    const int relative = nextAbsolute - toFloor;
    if (!fitsCeiling(entity, map, toX, toY, relative)) return 0;
    targetAltitude = static_cast<uint8_t>(relative);
    const int ascent = nextAbsolute - oldAbsolute;
    return static_cast<uint8_t>(ascent > 1 ? ascent : 1);
}

void finishFlightStep(Entity& entity, const RoomMap& map,
                      int fromX, int fromY, int toX, int toY)
{
    uint8_t targetAltitude = 0;
    if (planFlightStep(entity, map, fromX, fromY, toX, toY,
                       targetAltitude) != 0) {
        Condition* flight = getCondition(entity.character, CONDITION_FLYING);
        if (flight) flight->value = targetAltitude;
    }
}

bool changeFlightAltitude(Entity& entity, int deltaLevels, bool inCombat)
{
    const RoomMap* map = currentMap();
    if (!map || !canFly(entity) ||
        !canCharacterAct(entity.character) ||
        (deltaLevels != 1 && deltaLevels != -1)) return false;
    const auto* pit = getCondition(entity.character, CONDITION_PIT_BOTTOM);
    if (pit && deltaLevels < 0) return false;
    const uint8_t cost = pit ? uint8_t(1 + pit->value / 5) : 1;
    const int next = static_cast<int>(getFlightAltitudeLevels(entity)) +
                     deltaLevels;
    if (next <= 0 || !fitsCeiling(entity, *map, entity.x, entity.y, next) ||
        (inCombat && !canAffordMovementCost(entity, cost))) return false;
    Condition* flight = getCondition(entity.character, CONDITION_FLYING);
    if (!flight) {
        if (!canNaturallyFly(entity) ||
            !addCondition(entity.character, CONDITION_FLYING, next, 0))
            return false;
    } else flight->value = next;
    removeCondition(entity.character, CONDITION_PIT_BOTTOM);
    spendFlightMovement(entity, cost, inCombat);
    markEntityFootprintDirty(entity);
    setSharedGameMessage(pit ? "Flies clear of the pit." :
        deltaLevels > 0 ? "Ascends 5 feet." : "Descends 5 feet.");
    return true;
}

bool landFlyingEntity(Entity& entity, bool inCombat)
{
    const RoomMap* map = currentMap();
    const uint8_t altitude = getFlightAltitudeLevels(entity);
    if (!map || !altitude || !canCharacterAct(entity.character) ||
        !safeLanding(entity, *map) ||
        !spendFlightMovement(entity, altitude, inCombat)) return false;
    Condition* flight = getCondition(entity.character, CONDITION_FLYING);
    if (flight) flight->value = 0;
    markEntityFootprintDirty(entity);
    setSharedGameMessage("Lands safely.");
    handleEnteredTile(entity, entity.x, entity.y);
    return true;
}

void settleExpiredFlight(Entity& entity, uint8_t priorAltitude)
{
    if (!priorAltitude || entity.character.state != STATE_ALIVE) return;
    if (canNaturallyFly(entity)) {
        addCondition(entity.character, CONDITION_FLYING, priorAltitude, 0);
        return;
    }
    if (hasCondition(entity.character, CONDITION_FLYING)) return;
    const RoomMap* map = currentMap();
    if (map && safeLanding(entity, *map)) {
        markEntityFootprintDirty(entity);
        setSharedGameMessage("Flight ends; you descend safely.");
        handleEnteredTile(entity, entity.x, entity.y);
        return;
    }
    int dropFeet = priorAltitude * 5;
    if (map) {
        const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
        const TrapInstance* pit = getTriggeredCollapsingPitAt(
            room, entity.x, entity.y);
        if (pit && isOpenCollapsingPitTile(room, entity.x, entity.y)) {
            const int depth = getCollapsingPitDepthFeet(*pit);
            addCondition(entity.character, CONDITION_PIT_BOTTOM, depth, 0);
            dropFeet += depth;
        }
    }
    resolveElevationFall(entity, dropFeet, 0);
}

void tickMultiplayerFlight(Entity& entity)
{
    Condition* flight = getCondition(entity.character, CONDITION_FLYING);
    if (!flight || flight->roundsRemaining <= 0) return;
    const uint8_t priorAltitude = getFlightAltitudeLevels(entity);
    if (--flight->roundsRemaining == 0) {
        removeCondition(entity.character, CONDITION_FLYING);
        settleExpiredFlight(entity, priorAltitude);
    }
}

void dropIncapacitatedFlight(Entity& entity)
{
    const uint8_t altitude = getFlightAltitudeLevels(entity);
    const Character& character = entity.character;
    if (!altitude || (character.state == STATE_ALIVE &&
        !hasCondition(character, CONDITION_PARALYZED) &&
        !hasCondition(character, CONDITION_SLEEPING) &&
        !hasCondition(character, CONDITION_FULL_PETRIFICATION))) return;
    getCondition(entity.character, CONDITION_FLYING)->value = 0;
    markEntityFootprintDirty(entity);
    if (entity.character.state != STATE_DEAD)
        resolveElevationFall(entity, altitude * 5, 0);
}
