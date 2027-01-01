#include <cstdio>
#include <cstdlib>

#include "data/entities.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/terraingear.h"
#include "map/dungeontools.h"
#include "map/movement.h"
#include "map/playermovement.h"
#include "multiplayer/network_protocol.h"

namespace {
using Action = TerrainGearAction;
using Kind = TerrainGearKind;
using Result = TerrainGearResult;

void expect(bool value, const char* error)
{
    if (!value) { std::fprintf(stderr, "%s\n", error); std::exit(1); }
}

uint8_t tile(int x, int y) { return y * ROOM_WIDTH + x; }

void fixture(int roomID)
{
    dungeon.currentRoom = roomID;
    auto& room = dungeon.rooms[roomID];
    room = DungeonRoom{};
    for (auto& row : room.map.tiles) for (auto& square : row) square = TILE_FLOOR;
}

Entity& playerAt(int slot, uint8_t x, uint8_t y)
{
    Entity& actor = dungeon.entities[slot];
    actor = Entity{};
    actor.active = true;
    actor.type = ENTITY_PLAYER;
    actor.ownerPlayerID = slot;
    actor.x = x;
    actor.y = y;
    actor.spriteHeight = actor.spriteWidth = 16;
    actor.character.state = STATE_ALIVE;
    actor.character.team = TEAM_PLAYER;
    actor.character.characterClass = CLASS_FIGHTER;
    actor.character.health.currentHP = actor.character.health.maxHP = 50;
    actor.character.abilities = {10, 10, 10, 10, 10, 10};
    actor.turn.turnActive = true;
    actor.turn.movementRemaining = 6;
    return actor;
}

void marker(DungeonRoom& room, int slot, Kind kind, int x, int y, uint8_t data = 0)
{
    room.terrainGear[slot].kind = kind;
    room.terrainGear[slot].first = tile(x, y);
    room.terrainGear[slot].second = data;
    expect(validTerrainGearRecord(room.terrainGear[slot]), "valid fixture gear record");
}
}

int main()
{
    gameState = GAME_DUNGEON;
    dungeon.roomCount = 2;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 2;
    fixture(0);
    auto& room = dungeon.rooms[0];
    auto& owner = playerAt(0, 4, 4);
    auto& ally = playerAt(1, 3, 4);

    expect(terrainRopeLengthFeet(ITEM_ROPE) == 50 &&
           terrainRopeLengthFeet(ITEM_SILK_ROPE) == 50 &&
           terrainRopeLengthFeet(ITEM_TWINE) == 0 &&
           terrainRopeReaches(ITEM_ROPE, 20, 30) &&
           !terrainRopeReaches(ITEM_SILK_ROPE, 20, 31) &&
           getItem(ITEM_CLIMBERS_KIT)->type == ITEMTYPE_ADVENTURING_GEAR,
           "existing ropes remain distinct 50-foot items");
    expect(getMovementCost(ally, 3, 5) == 1, "ordinary flat movement is unchanged");
    expect(addItem(owner.character, ITEM_ROPE) &&
           addItem(owner.character, ITEM_HAMMER) &&
           addItem(owner.character, ITEM_PITON), "tools fit inventory");
    setTileElevation(room.map, 4, 4, 4, ELEVATION_VERTICAL_FACE, DIR_EAST);
    expect(useTerrainGear(owner, Action::Hemp, 3, 4, false) == Result::Invalid &&
        getItemQuantity(owner.character, ITEM_ROPE) == 1, "loose rope needs an anchor");
    expect(useTerrainGear(owner, Action::Piton, 4, 4, true) == Result::Success &&
        owner.turn.standardActionUsed && owner.turn.moveActionUsed &&
        owner.turn.movementRemaining == 0 && hasItem(owner.character, ITEM_HAMMER) &&
        !hasItem(owner.character, ITEM_PITON), "piton consumes a full turn and no hammer");
    expect(useTerrainGear(owner, Action::Hemp, 3, 4, true) == Result::Invalid,
           "spent combat action rejects a second deployment");
    expect(useTerrainGear(owner, Action::Hemp, 3, 4, false) == Result::Success &&
        !hasItem(owner.character, ITEM_ROPE), "deployment reserves one complete rope");
    expect(useTerrainGear(owner, Action::Hemp, 3, 4, false) == Result::Invalid,
        "duplicate placement is rejected");
    expect(terrainRoute(room.map, 3, 4, 4, 4) == Kind::Hemp, "ally sees shared rope route");
    expect(attemptElevationMove(ally, room.map, 4, 4, true, 1) ==
           ELEVATION_ATTEMPT_BLOCKED && ally.x == 3 &&
           ally.character.health.currentHP == 50, "failed rope climb stays on safe tile");
    clearElevationTraversal(ally);
    expect(addItem(ally.character, ITEM_CLIMBERS_KIT) &&
           carriedClimbingBonus(ally.character) == 2, "kit grants a single +2 bonus");
    ally.character.equipment.equipped[SLOT_ARMOR] = makeItemInstance(ITEM_CHAINMAIL);
    expect(getSkillBonus(ally.character, SKILL_CLIMB) < 0 &&
           terrainClimbingBonus(ally.character, true) == 7, "armor penalty stays separate from gear");
    ally.turn.movementRemaining = 6;
    expect(attemptElevationMove(ally, room.map, 4, 4, true, 8) ==
           ELEVATION_ATTEMPT_ALLOWED, "kit reaches the rope climb DC of ten");
    fixture(1);
    expect(terrainRoute(room.map, 3, 4, 4, 4) == Kind::Empty, "other room cannot use the rope");
    dungeon.currentRoom = 0;
    expect(terrainRoute(room.map, 3, 4, 4, 4) == Kind::Hemp,
           "returning to room restores the equipment route");
    ally.x = 2;
    owner.turn.movementRemaining = 6;
    expect(attemptExplicitElevationDescent(owner, room.map, 3, 4, false, true, 5) &&
           owner.x == 3 && owner.turn.movementRemaining == 5,
           "DC 5 rappel spends movement without falling");
    expect(useTerrainGear(ally, Action::Recover, 3, 4, false) == Result::Success &&
        getItemQuantity(ally.character, ITEM_ROPE) == 1 &&
        useTerrainGear(ally, Action::Recover, 3, 4, false) == Result::Invalid,
        "party recovery returns only one rope");

    fixture(0);
    playerAt(0, 2, 4);
    ally.active = false;
    marker(room, 0, Kind::DifficultAnchor, 4, 4);
    setTileElevation(room.map, 4, 4, 2, ELEVATION_VERTICAL_FACE, DIR_EAST);
    expect(addItem(owner.character, ITEM_SILK_ROPE) &&
           addItem(owner.character, ITEM_GRAPPLING_HOOK), "hook fixtures added");
    expect(useTerrainGear(owner, Action::Hook, 4, 4, true, 14) == Result::Failed &&
           owner.turn.standardActionUsed && hasItem(owner.character, ITEM_SILK_ROPE) &&
           hasItem(owner.character, ITEM_GRAPPLING_HOOK), "failed hook spends action only");
    owner.turn.standardActionUsed = false;
    expect(useTerrainGear(owner, Action::Hook, 4, 4, true, 15) == Result::Success &&
        terrainRoute(room.map, 3, 4, 4, 4) == Kind::SilkHook &&
        !hasItem(owner.character, ITEM_SILK_ROPE) &&
        !hasItem(owner.character, ITEM_GRAPPLING_HOOK), "hook creates shared silk route from range");
    for (int i = 0; i < MAX_INVENTORY - 1; ++i)
        expect(addItem(owner.character, ITEM_LONGSWORD), "fill inventory for recovery test");
    expect(useTerrainGear(owner, Action::Recover, 3, 4, false) == Result::Invalid &&
           !hasItem(owner.character, ITEM_SILK_ROPE) &&
           !hasItem(owner.character, ITEM_GRAPPLING_HOOK) &&
           terrainRoute(room.map, 3, 4, 4, 4) == Kind::SilkHook,
           "failed recovery rolls back both item changes");
    expect(removeItem(owner.character, ITEM_LONGSWORD), "free another inventory slot");
    expect(useTerrainGear(owner, Action::Recover, 3, 4, false) == Result::Success &&
           hasItem(owner.character, ITEM_GRAPPLING_HOOK) &&
           hasItem(owner.character, ITEM_SILK_ROPE), "recover both deployed objects");
    expect(useTerrainGear(owner, Action::Hook, 10, 4, false, 20) == Result::Invalid,
           "out-of-range hook cannot place gear");

    fixture(0);
    playerAt(0, 3, 4);
    setTileElevation(room.map, 4, 4, 1, ELEVATION_VERTICAL_FACE, DIR_EAST);
    expect(addItem(owner.character, ITEM_LADDER) &&
           useTerrainGear(owner, Action::Ladder, 4, 4, false) == Result::Success &&
           attemptElevationMove(owner, room.map, 4, 4, false, -20) ==
              ELEVATION_ATTEMPT_ALLOWED, "ladder needs no Climb check");

    fixture(0);
    playerAt(0, 3, 4);
    marker(room, 0, Kind::Gap, 4, 4);
    marker(room, 1, Kind::FishingTarget, 4, 4, ITEM_CHALK);
    uint8_t snapshot[1 + 3 * MAX_TERRAIN_GEAR]{};
    expect(encodeVisibleTerrainGear(room, snapshot) && snapshot[0] == 1 &&
           decodeVisibleTerrainGear(dungeon.rooms[1], snapshot, 4) &&
           isTerrainGap(dungeon.rooms[1], 4, 4) &&
           dungeon.rooms[1].terrainGear[1].kind == Kind::Empty,
           "reconnect restores visible room records and omits hidden fishing rewards");
    snapshot[1] = static_cast<uint8_t>(Kind::FishingTarget);
    expect(!decodeVisibleTerrainGear(dungeon.rooms[1], snapshot, 4) &&
           isTerrainGap(dungeon.rooms[1], 4, 4), "malformed reconnect data is atomic");
    expect(getMovementCost(owner, 4, 4) == 0, "unsupported gap is blocked");
    expect(addItem(owner.character, ITEM_FISHING_POLE) &&
           useTerrainGear(owner, Action::Fish, 4, 4, false) == Result::Success &&
           useTerrainGear(owner, Action::Fish, 4, 4, false) == Result::Invalid,
           "fishing retrieves an explicit reward once");
    expect(addItem(owner.character, ITEM_WOODEN_PLANK) &&
           useTerrainGear(owner, Action::Plank, 4, 4, false) == Result::Success &&
           getMovementCost(owner, 4, 4) == 1, "plank bridges one gap tile");
    bool changed = false;
    expect(tryMovePlayerAuthoritative(dungeon, 0, DIR_EAST, false, changed) &&
           owner.x == 4 && getMovementCost(owner, 4, 5) == 0 &&
           useTerrainGear(owner, Action::Recover, 4, 4, false) == Result::Invalid,
           "only the banks connect and occupied planks cannot be recovered");
    expect(tryMovePlayerAuthoritative(dungeon, 0, DIR_EAST, false, changed) &&
           owner.x == 5 &&
           useTerrainGear(owner, Action::Recover, 4, 4, false) == Result::Success,
           "walking off the plank allows recovery");
    expect(useTerrainGear(owner, Action::Chalk, 5, 5, false) == Result::Success &&
           useTerrainGear(owner, Action::Recover, 5, 5, false) == Result::Success &&
           !hasItem(owner.character, ITEM_CHALK), "chalk leaves a removable mark");
    marker(room, 1, Kind::DoorSocket, 5, 5);
    expect(addItem(owner.character, ITEM_IRON_SPIKES) &&
           useTerrainGear(owner, Action::Wedge, 5, 5, false) == Result::Success &&
           !canCloseTerrainDoor(room, 5, 5) &&
           useTerrainGear(owner, Action::Recover, 5, 5, false) == Result::Success &&
           canCloseTerrainDoor(room, 5, 5), "explicit open-door hook supports a removable wedge");
    expect(addItem(owner.character, ITEM_CROWBAR) &&
           getForceOpenToolModifier(owner.character) == 2,
           "existing crowbar bonus remains available");

    fixture(0);
    playerAt(0, 2, 4);
    playerAt(1, 3, 4);
    room.traps[0].id = TRAP_COLLAPSING_PIT;
    room.traps[0].x = 4;
    room.traps[0].y = 4;
    room.traps[0].triggered = true;
    marker(room, 0, Kind::Anchor, 2, 4);
    addCondition(ally.character, CONDITION_PIT_BOTTOM, 10, 0);
    expect(addItem(owner.character, ITEM_ROPE) &&
           useTerrainGear(owner, Action::Hemp, 3, 4, false) == Result::Success &&
           hasPitRescueRoute(room, 3, 4), "rope is lowered to a stranded party member");
    expect(useTerrainGear(owner, Action::Recover, 3, 4, false) == Result::Invalid,
           "occupied rescue rope cannot be removed");
    owner.y = 5;
    expect(useTerrainGear(ally, Action::Rescue, 3, 4, true, 10) == Result::Success &&
           ally.x == 2 && ally.y == 4 && ally.turn.movementRemaining == 5 &&
           !ally.turn.standardActionUsed && !hasCondition(ally.character, CONDITION_PIT_BOTTOM),
           "stranded ally climbs to the saved anchor using movement");

    ExplorationAbilityCommandPayload request{};
    request.activityID = 1;
    request.abilityID = TERRAIN_GEAR_COMMAND_BASE + static_cast<uint8_t>(Action::Plank);
    request.targetX = 4;
    request.targetY = 4;
    request.damageType = 0;
    uint8_t bytes[32]{};
    size_t size = 0;
    ExplorationAbilityCommandPayload decoded{};
    expect(encodeExplorationAbilityCommand(request, bytes, sizeof(bytes), size) &&
           decodeExplorationAbilityCommand(bytes, size, decoded) &&
           isTerrainGearCommand(decoded.abilityID) &&
           decoded.targetX == 4 && decoded.targetY == 4 && decoded.damageType == 0,
           "authoritative exploration command preserves room and target");
    resetDungeonRun(dungeon);
    expect(room.terrainGear[0].kind == Kind::Empty &&
           room.terrainGear[1].kind == Kind::Empty,
           "discarding the dungeon clears room equipment");
    std::puts("Terrain gear checks passed");
}
