#include "characters/characters.h"
#include "characters/conditions.h"
#include "characters/items.h"
#include "data/entities.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/elevationmovement.h"
#include "map/movement.h"
#include "multiplayer/network_protocol.h"
#include <cstdio>
#include <cstdlib>

static void check(bool value, const char* message) {
    if (!value) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static bool validLanding(void* context, int x, int y) {
    const int blockedX = *static_cast<const int*>(context);
    return x != blockedX && y > 0 && y < ROOM_HEIGHT - 1;
}

int main() {
    static RoomMap map{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            map.tiles[y][x] = TILE_FLOOR;

    check(elevationSkillDC(ELEVATION_ROUGH_STONE, SKILL_CLIMB) == 10 &&
          elevationSkillDC(ELEVATION_STEEP_ROCK, SKILL_ACROBATICS) == 15 &&
          elevationSkillDC(ELEVATION_CRUMBLING_STONE, SKILL_CLIMB) == 20 &&
          elevationSkillDC(ELEVATION_SLIPPERY_STONE, SKILL_CLIMB) == 25,
          "surface DC table");
    ElevationStepPlan plan = planElevationStep(map, 4, 7, 4, 6);
    check(plan.valid && !plan.needsCheck && plan.cost == 1, "flat movement");
    check(!planElevationStep(map, -1, 7, 0, 7).valid &&
          !planElevationStep(map, 4, 7, 6, 7).valid, "invalid movement");

    setTileElevation(map, 4, 7, 0, ELEVATION_STAIRS, DIR_NORTH);
    setTileElevation(map, 4, 6, 4);
    plan = planElevationStep(map, 4, 7, 4, 6);
    check(plan.valid && !plan.needsCheck && plan.cost == 1,
          "20-foot stairs cost normal movement");

    clearRoomElevation(map);
    setTileElevation(map, 4, 7, 0, ELEVATION_GENTLE_SLOPE, DIR_NORTH);
    setTileElevation(map, 4, 6, 1, ELEVATION_GENTLE_SLOPE, DIR_NORTH);
    plan = planElevationStep(map, 4, 7, 4, 6);
    check(plan.valid && plan.cost == 2 && !plan.needsCheck,
          "gentle uphill difficult terrain");
    check(planElevationStep(map, 4, 6, 4, 7).cost == 1,
          "gentle downhill normal movement");
    check(planElevationStep(map, 4, 7, 5, 7).cost == 1,
          "gentle lateral normal movement");

    clearRoomElevation(map);
    setTileElevation(map, 4, 8, 0, ELEVATION_STEEP_SLOPE, DIR_NORTH);
    setTileElevation(map, 4, 7, 1, ELEVATION_STEEP_SLOPE, DIR_NORTH);
    setTileElevation(map, 4, 6, 2, ELEVATION_STEEP_SLOPE, DIR_NORTH);
    setTileElevation(map, 4, 5, 3, ELEVATION_STEEP_SLOPE, DIR_NORTH);
    setTileElevation(map, 5, 7, 1, ELEVATION_STEEP_SLOPE, DIR_NORTH);
    plan = planElevationStep(map, 4, 8, 4, 7);
    check(plan.needsCheck && plan.skill == SKILL_CLIMB && plan.dc == 15 &&
          plan.continuousSlope, "steep uphill Climb");
    check(resolveElevationCheck(plan, 15) == ELEVATION_CHECK_SUCCESS &&
          resolveElevationCheck(plan, 14) == ELEVATION_CHECK_STOP &&
          resolveElevationCheck(plan, 10) == ELEVATION_CHECK_SLIDE &&
          resolveElevationCheck(plan, 5) == ELEVATION_CHECK_TUMBLE,
          "Climb failure bands");
    plan = planElevationStep(map, 4, 7, 4, 8);
    check(plan.needsCheck && plan.skill == SKILL_ACROBATICS &&
          plan.movement == ELEVATION_DOWNHILL, "steep downhill Acrobatics");
    plan = planElevationStep(map, 4, 7, 5, 7);
    check(plan.needsCheck && plan.skill == SKILL_ACROBATICS &&
          plan.movement == ELEVATION_LATERAL, "steep lateral Acrobatics");
    check(!planElevationStep(map, 4, 7, 5, 6).valid,
          "diagonal cannot skip slope checks");

    int blockedX = -1;
    ElevationTumbleResult tumble = resolveElevationTumble(
        map, 4, 5, 3, -100, 15, validLanding, &blockedX);
    check(tumble.steps == 3 && tumble.y == 8 && tumble.dropFeet == 15,
          "long tumble follows downhill elevation");
    tumble = resolveElevationTumble(map, 4, 5, 3, 20, 15,
                                    validLanding, &blockedX);
    check(tumble.steps == 1 && tumble.recovered && tumble.dropFeet == 5,
          "one recovery check catches a tumble");
    blockedX = 4;
    tumble = resolveElevationTumble(map, 4, 5, 3, -100, 15,
                                    validLanding, &blockedX);
    check(tumble.steps == 0, "occupied landing blocks tumble");

    check(elevationFallDice(5, 0) == 0 && elevationFallDice(10, 0) == 1 &&
          elevationFallDice(15, 0) == 1 && elevationFallDice(20, 0) == 2 &&
          elevationFallDice(10, 10) == 0, "fall dice use vertical drop");

    clearRoomElevation(map);
    setTileElevation(map, 4, 5, 4, ELEVATION_VERTICAL_FACE, DIR_NORTH);
    plan = planElevationStep(map, 4, 5, 4, 6);
    check(plan.valid && plan.explicitDescent && plan.dropFeet == 20,
          "vertical drop requires explicit descent");
    plan = planElevationStep(map, 4, 6, 4, 5);
    check(plan.valid && plan.needsCheck && plan.skill == SKILL_CLIMB &&
          plan.dc == 20, "vertical ascent Climb DC20");

    Character fighter{};
    fighter.level = 5;
    fighter.characterClass = CLASS_FIGHTER;
    fighter.abilities = {16, 14, 12, 10, 10, 10};
    const int climb = getSkillBonus(fighter, SKILL_CLIMB);
    const int acrobatics = getSkillBonus(fighter, SKILL_ACROBATICS);
    fighter.equipment.equipped[SLOT_ARMOR] = makeItemInstance(ITEM_CHAINMAIL);
    fighter.equipment.equipped[SLOT_SHIELD] = makeItemInstance(ITEM_HEAVY_STEEL_SHIELD);
    const int penalty = getItemArmorCheckPenalty(
        fighter.equipment.equipped[SLOT_ARMOR]) +
        getItemArmorCheckPenalty(fighter.equipment.equipped[SLOT_SHIELD]);
    check(penalty < 0 && getSkillBonus(fighter, SKILL_CLIMB) == climb + penalty &&
          getSkillBonus(fighter, SKILL_ACROBATICS) == acrobatics + penalty,
          "armor and shield penalties applied exactly once");

    // The production movement cost and check cache use the same map metadata.
    dungeon.roomCount = 1;
    dungeon.currentRoom = 0;
    dungeon.rooms[0].map = map;
    gameState = GAME_DUNGEON;
    Entity actor{};
    actor.active = true;
    actor.type = ENTITY_PLAYER;
    actor.x = 4;
    actor.y = 6;
    actor.character = fighter;
    actor.character.state = STATE_ALIVE;
    actor.character.health = {100, 100};
    check(getMovementCost(actor, 4, 5) == 1,
          "vertical ascent retains movement cost");
    check(attemptElevationMove(actor, dungeon.rooms[0].map, 4, 5,
                               false, 25) == ELEVATION_ATTEMPT_ALLOWED,
          "successful ascent");
    check(attemptElevationMove(actor, dungeon.rooms[0].map, 4, 5,
                               false, 19) == ELEVATION_ATTEMPT_BLOCKED,
          "failed ascent remains in place");

    actor.x = 4;
    actor.y = 5;
    check(attemptElevationMove(actor, dungeon.rooms[0].map, 4, 6,
                               false, 30) == ELEVATION_ATTEMPT_BLOCKED,
          "directional input cannot jump a vertical face");
    check(attemptExplicitElevationDescent(actor, dungeon.rooms[0].map,
                                           4, 6, false, false, 19) &&
          actor.y == 5, "failed climb down remains on ledge");
    check(attemptExplicitElevationDescent(actor, dungeon.rooms[0].map,
                                           4, 6, false, false, 25) &&
          actor.y == 6 && actor.character.health.currentHP == 100,
          "controlled climb down has no falling damage");
    actor.y = 5;
    check(attemptExplicitElevationDescent(actor, dungeon.rooms[0].map,
                                           4, 6, true, false) &&
          actor.y == 6 && actor.character.health.currentHP <= 98 &&
          actor.character.health.currentHP >= 88 &&
          hasCondition(actor.character, CONDITION_PRONE),
          "deliberate 20-foot jump damages once and causes prone");

    clearRoomElevation(dungeon.rooms[0].map);
    setTileElevation(dungeon.rooms[0].map, 4, 7, 0,
                     ELEVATION_GENTLE_SLOPE, DIR_NORTH);
    setTileElevation(dungeon.rooms[0].map, 4, 6, 1,
                     ELEVATION_GENTLE_SLOPE, DIR_NORTH);
    actor.y = 7;
    actor.turn.movementRemaining = 1;
    check(getMovementCost(actor, 4, 6) == 2 &&
          attemptElevationMove(actor, dungeon.rooms[0].map, 4, 6,
                               true) == ELEVATION_ATTEMPT_BLOCKED,
          "gentle uphill respects combat movement allowance");
    actor.turn.movementRemaining = 2;
    check(attemptElevationMove(actor, dungeon.rooms[0].map, 4, 6,
                               true) == ELEVATION_ATTEMPT_ALLOWED,
          "gentle uphill permits sufficient combat movement");

    clearRoomElevation(dungeon.rooms[0].map);
    for (int y = 5; y <= 8; ++y)
        setTileElevation(dungeon.rooms[0].map, 4, y, 8 - y,
                         ELEVATION_STEEP_SLOPE, DIR_NORTH);
    actor.y = 8;
    check(attemptElevationMove(actor, dungeon.rooms[0].map, 4, 7,
                               false, 30) == ELEVATION_ATTEMPT_ALLOWED,
          "first continuous slope check");
    actor.y = 7;
    check(attemptElevationMove(actor, dungeon.rooms[0].map, 4, 6,
                               false, -100) == ELEVATION_ATTEMPT_ALLOWED,
          "continuous slope reuses successful check");
    clearElevationTraversal(actor);
    check(attemptElevationMove(actor, dungeon.rooms[0].map, 4, 6,
                               false, 14) == ELEVATION_ATTEMPT_BLOCKED,
          "interrupted slope requires another check");

    uint8_t packet[64]{};
    size_t packetSize = 0;
    PlayerMoveRequestPayload descent{};
    descent.activityID = 7;
    descent.direction = DIR_EAST + 16; // explicit jump down, facing east
    descent.clientMovementSequence = 19;
    PlayerMoveRequestPayload decodedDescent{};
    check(encodePlayerMoveRequest(descent, packet, sizeof(packet), packetSize) &&
          decodePlayerMoveRequest(packet, packetSize, decodedDescent) &&
          decodedDescent.direction == descent.direction &&
          decodedDescent.clientMovementSequence == 19,
          "multiplayer exploration descent command round trip");
    MultiplayerCombatActionRequestPayload action{};
    action.activityID = 7;
    action.combatID = 2;
    action.actionSequence = 20;
    action.action = MultiplayerCombatActionType::CLIMB_DOWN;
    action.direction = DIR_SOUTH;
    action.actor.kind = MultiplayerCombatantKind::PLAYER;
    action.actor.playerID = 0;
    action.actor.roomID = 0;
    MultiplayerCombatActionRequestPayload decodedAction{};
    check(encodeMultiplayerCombatActionRequest(
              action, packet, sizeof(packet), packetSize) &&
          decodeMultiplayerCombatActionRequest(
              packet, packetSize, decodedAction) &&
          decodedAction.action == MultiplayerCombatActionType::CLIMB_DOWN,
          "multiplayer combat descent action round trip");

    std::puts("Elevation movement checks passed");
}
