#include <cstdio>
#include <cstdlib>

#include "characters/conditions.h"
#include "data/entities.h"
#include "data/game.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/flight.h"
#include "dungeon/forcedmovement.h"
#include "multiplayer/network_protocol.h"

static void check(bool ok, const char* message)
{
    if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static Entity& actor(int slot, uint8_t x, uint8_t y, Team team)
{
    Entity& entity = dungeon.entities[slot];
    entity = Entity{};
    entity.active = true;
    entity.type = team == TEAM_PLAYER ? ENTITY_PLAYER : ENTITY_MONSTER;
    entity.x = x;
    entity.y = y;
    entity.spriteWidth = entity.spriteHeight = 16;
    entity.character.team = team;
    entity.character.state = STATE_ALIVE;
    entity.character.characterClass = CLASS_FIGHTER;
    entity.character.level = 5;
    entity.character.abilities = {18, 12, 12, 10, 10, 10};
    entity.character.health.currentHP = entity.character.health.maxHP = 100;
    entity.turn.movementRemaining = 6;
    return entity;
}

int main()
{
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 3;
    RoomMap& map = dungeon.rooms[0].map;
    for (auto& row : map.tiles) for (auto& tile : row) tile = TILE_FLOOR;
    gameState = GAME_DUNGEON;
    combat.active = true;

    Entity& fighter = actor(0, 2, 5, TEAM_PLAYER);
    Entity& target = actor(1, 3, 5, TEAM_MONSTER);
    dungeon.entities[2].active = false;
    check(combatManeuverBonus(fighter) == 9 &&
          combatManeuverDefense(fighter) == 20, "fighter CMB and CMD");
    check(combatManeuverBonus(fighter.character, 5, -1) == 8 &&
          combatManeuverDefense(fighter.character, 5, 1) == 21,
          "size modifiers apply to both formulas");
    auto rush = resolveBullRush(fighter, target, 1);
    check(rush.attempted && !rush.succeeded && target.x == 3 &&
          fighter.turn.standardActionUsed && fighter.turn.movementRemaining == 6,
          "failed attempt spends only the standard action");
    check(!resolveBullRush(fighter, target, 20).attempted,
          "no repeat action after failure");
    for (int roll : {11, 15, 16, 20}) {
        fighter.turn.standardActionUsed = false;
        target.x = 3;
        rush = resolveBullRush(fighter, target, roll);
        const int tiles = roll >= 16 ? 2 : 1;
        check(rush.succeeded && rush.movement.tiles == tiles &&
              target.x == 3 + tiles && fighter.x == 2 &&
              target.character.health.currentHP == 100 &&
              target.turn.movementRemaining == 6,
              "check margin scales displacement without weapon damage");
    }
    target.x = 3;
    target.spriteWidth = target.spriteHeight = 48;
    fighter.turn.standardActionUsed = false;
    check(!resolveBullRush(fighter, target, 20).attempted &&
          !fighter.turn.standardActionUsed, "huge target rejected");

    target.spriteWidth = target.spriteHeight = 32;
    Entity& blocker = actor(2, 5, 6, TEAM_MONSTER);
    ForcedMovement push;
    push.dx = 1;
    push.tiles = 2;
    check(forceMove(target, push).stop == ForceStop::Occupied && target.x == 3,
          "large footprint checks its far corner");
    blocker.active = false;
    map.tiles[6][6] = TILE_DOOR;
    const auto blocked = forceMove(target, push);
    check(blocked.tiles == 1 && blocked.stop == ForceStop::Blocked && target.x == 4,
          "closed door stops the push at the last valid position");
    map.tiles[6][6] = TILE_FLOOR;
    actor(1, 5, 5, TEAM_MONSTER);
    map.tiles[5][6] = TILE_WALL;
    check(forceMove(target, push).stop == ForceStop::Blocked && target.x == 5,
          "solid wall blocks forced movement");
    map.tiles[5][6] = TILE_FLOOR;
    ForcedMovement pull;
    pull.direction = ForceDirection::Toward;
    pull.source = &fighter;
    pull.tiles = 5;
    const auto pulled = forceMove(target, pull);
    check(pulled.tiles == 2 && pulled.stop == ForceStop::Occupied &&
          target.x == 3, "pull stops adjacent to the source");

    for (int level = 1; level <= 4; ++level) {
        clearRoomElevation(map);
        actor(1, 4, 5, TEAM_MONSTER);
        setTileElevation(map, 4, 5, level, ELEVATION_VERTICAL_FACE, DIR_WEST);
        const auto fall = forceMove(target, push);
        const int dice = level / 2;
        check(fall.tiles == 2 && fall.fallFeet == level * 5 &&
              fall.damage >= dice && fall.damage <= dice * 6 &&
              fall.prone == (dice > 0),
              "ledge damage is applied once from actual elevation loss");
    }
    clearRoomElevation(map);
    actor(1, 4, 5, TEAM_MONSTER);
    setTileElevation(map, 4, 5, 2);
    setTileElevation(map, 5, 5, 1);
    const auto continuousFall = forceMove(target, push);
    check(continuousFall.fallFeet == 10 && continuousFall.damage >= 1 &&
          continuousFall.damage <= 6 && continuousFall.prone,
          "two successive five-foot drops count as one descent");
    clearRoomElevation(map);
    actor(1, 4, 5, TEAM_MONSTER);
    setTileElevation(map, 5, 5, 2, ELEVATION_VERTICAL_FACE, DIR_EAST);
    check(forceMove(target, push).stop == ForceStop::Terrain && target.x == 4,
          "vertical ascent cannot be forced");
    setTileElevation(map, 5, 5, 1, ELEVATION_GENTLE_SLOPE, DIR_EAST);
    push.tiles = 1;
    check(forceMove(target, push).stop == ForceStop::Terrain && target.x == 4,
          "one square of force cannot push uphill on a gentle slope");
    push.tiles = 2;
    check(forceMove(target, push).tiles == 1 && target.x == 5,
          "sufficient force moves the target uphill");
    push.dx = -1;
    push.tiles = 1;
    check(forceMove(target, push).tiles == 1 && target.x == 4,
          "gentle downhill displacement needs no check");

    clearRoomElevation(map);
    for (uint8_t x = 4; x <= 8; ++x)
        setTileElevation(map, x, 5, 8 - x, ELEVATION_STEEP_SLOPE, DIR_WEST);
    actor(1, 4, 5, TEAM_MONSTER);
    push.dx = 1;
    push.acrobaticsRoll = 20;
    const auto controlled = forceMove(target, push);
    check(!controlled.tumbled && controlled.tiles == 1 &&
          controlled.damage == 0, "successful Acrobatics prevents tumbling");
    actor(1, 4, 5, TEAM_MONSTER);
    push.acrobaticsRoll = 1;
    push.recoveryRoll = 20;
    auto tumble = forceMove(target, push);
    check(tumble.tumbled && tumble.tiles == 2 && tumble.fallFeet == 10 &&
          target.x == 6, "recovery stops steep downhill tumble");
    actor(1, 4, 5, TEAM_MONSTER);
    push.recoveryRoll = 1;
    tumble = forceMove(target, push);
    check(tumble.tumbled && target.x >= 8 && tumble.fallFeet == 20 &&
          tumble.damage <= 12, "long tumble resolves one fall");

    clearRoomElevation(map);
    actor(1, 4, 5, TEAM_MONSTER);
    setTileElevation(map, 4, 5, 2, ELEVATION_VERTICAL_FACE, DIR_WEST);
    addCondition(target.character, CONDITION_FLYING, 1, 3);
    check(forceMove(target, push).damage == 0 && target.x == 5 &&
          getFlightAltitudeLevels(target) == 3, "flight preserves absolute altitude");
    setTileElevation(map, 6, 5, 4);
    check(forceMove(target, push).stop == ForceStop::Terrain && target.x == 5,
          "horizontal push cannot force an airborne creature up through terrain");
    setTileElevation(map, 6, 5, 0);
    actor(1, 4, 5, TEAM_MONSTER);
    target.monsterID = MONSTER_MEDIUM_SPIDER;
    check(canNaturallyClimb(target) && forceMove(target, push).fallFeet == 10,
          "natural climber can be knocked off a ledge");

    actor(0, 3, 5, TEAM_MONSTER).monsterID = MONSTER_BUGBEAR;
    actor(1, 4, 5, TEAM_PLAYER);
    setTileElevation(map, 3, 5, 2);
    check(prefersBullRush(fighter, target), "bugbear recognizes a ledge push");
    clearRoomElevation(map);
    check(!prefersBullRush(fighter, target), "bugbear prefers attacks on flat ground");
    check(resolveAbility(fighter, &target, ABILITY_BULL_RUSH).result ==
          ABILITY_RESULT_SUCCESS && fighter.turn.standardActionUsed,
          "combat ability routes through the common maneuver");

    MultiplayerCombatActionRequestPayload request{};
    request.activityID = 1;
    request.combatID = 1;
    request.action = MultiplayerCombatActionType::CAST_ABILITY;
    request.actor.kind = MultiplayerCombatantKind::PLAYER;
    request.actor.playerID = 0;
    request.actor.roomID = 0;
    request.target.kind = MultiplayerCombatantKind::MONSTER;
    request.target.entityID = 1;
    request.target.roomID = 0;
    request.abilityID = ABILITY_BULL_RUSH;
    uint8_t bytes[192]{};
    size_t size = 0;
    MultiplayerCombatActionRequestPayload decoded{};
    check(encodeMultiplayerCombatActionRequest(request, bytes, sizeof(bytes), size) &&
          decodeMultiplayerCombatActionRequest(bytes, size, decoded) &&
          decoded.abilityID == ABILITY_BULL_RUSH && decoded.target.entityID == 1,
          "Bull Rush uses the authoritative combat request format");
    MultiplayerCombatEventPayload event{};
    event.activityID = request.activityID;
    event.combatID = request.combatID;
    event.eventSequence = 1;
    event.eventType = MultiplayerCombatEventType::ACTION_RESULT;
    event.actor = request.actor;
    event.target = request.target;
    event.targetX = 6;
    event.targetY = 5;
    event.targetHP = 100 - continuousFall.damage;
    event.targetState = STATE_ALIVE;
    event.actionFlags = MULTIPLAYER_COMBAT_STANDARD_ACTION_USED |
                        MULTIPLAYER_COMBAT_ACTION_POSE;
    MultiplayerCombatEventPayload received{};
    check(encodeMultiplayerCombatEvent(event, bytes, sizeof(bytes), size) &&
          decodeMultiplayerCombatEvent(bytes, size, received) &&
          received.targetX == 6 && received.targetY == 5 &&
          received.targetHP == event.targetHP &&
          received.actionFlags == event.actionFlags,
          "combat event carries the pushed target position and fall damage");
    std::puts("Forced movement checks passed");
}
