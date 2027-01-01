#pragma once

#include <stdint.h>
#include "characters/items.h"

struct Character;
struct DungeonRoom;
struct Entity;
struct RoomMap;

enum class TerrainGearKind : uint8_t {
    Empty, Hemp, Silk, HempHook, SilkHook, Ladder, Plank, Piton, Chalk,
    Anchor, DifficultAnchor, Gap, DoorSocket, Wedge, FishingTarget
};

struct TerrainGear {
    TerrainGearKind kind = TerrainGearKind::Empty;
    uint8_t first = 0;
    uint8_t second = 0;
};
constexpr uint8_t MAX_TERRAIN_GEAR = 4;
static_assert(sizeof(TerrainGear) == 3, "Compact room gear record");

enum class TerrainGearAction : uint8_t {
    Hemp, Silk, Hook, Piton, Ladder, Plank, Chalk, Fish, Recover, Rescue, Wedge, Count
};
enum class TerrainGearResult : uint8_t { Invalid, Failed, Success };
constexpr uint16_t TERRAIN_GEAR_COMMAND_BASE = 0xffd0;

bool isTerrainGearCommand(uint16_t command);
bool getItemTerrainAction(ItemID item, TerrainGearAction& action);
bool useFacingTerrainGear(TerrainGearAction action);
TerrainGearResult useTerrainGear(Entity& actor, TerrainGearAction action,
    int x, int y, bool inCombat, int roll = 0);
const char* terrainGearResultMessage(TerrainGearAction action, TerrainGearResult result);

int terrainRopeLengthFeet(ItemID item);
bool terrainRopeReaches(ItemID item, unsigned horizontalFeet, unsigned verticalFeet);
int carriedClimbingBonus(const Character& character);
int terrainClimbingBonus(const Character& character, bool securedRope);
bool isTerrainRope(TerrainGearKind kind);
bool terrainGearCoversTile(const TerrainGear& gear, int x, int y);
TerrainGearKind terrainRoute(const RoomMap& map, int fromX, int fromY,
                             int toX, int toY);
bool hasTerrainPlank(const DungeonRoom& room, int x, int y);
bool isTerrainGap(const DungeonRoom& room, int x, int y);
bool canCloseTerrainDoor(const DungeonRoom& room, int x, int y);
bool hasPitRescueRoute(const DungeonRoom& room, int x, int y);
bool canTraverseTerrainPlank(const DungeonRoom& room, int fromX, int fromY,
                             int toX, int toY);
bool validTerrainGearRecord(const TerrainGear& gear);
bool encodeVisibleTerrainGear(const DungeonRoom& room,
                             uint8_t (&bytes)[1 + 3 * MAX_TERRAIN_GEAR]);
bool decodeVisibleTerrainGear(DungeonRoom& room, const uint8_t* bytes,
                              uint8_t size);
