#include "characters/abilities.h"
#include "characters/characters.h"
#include "characters/items.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/monsterscripts.h"
#include "multiplayer/network_protocol.h"
#include "map/activemap.h"
#include "map/mapeffects.h"
#include "map/playermovement.h"
#include <cstdio>
#include <cstdlib>

static void check(bool value, const char* message)
{
    if (!value) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static void clearFixture()
{
    dungeon.roomCount = 1;
    dungeon.currentRoom = 0;
    dungeon.rooms[0] = DungeonRoom{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
    gameState = GAME_DUNGEON;
    combat.active = false;
    clearMapEffects();
}

static Entity creature(int x, int y, Team team = TEAM_PLAYER)
{
    Entity entity{};
    entity.active = true;
    entity.type = ENTITY_PLAYER;
    entity.x = static_cast<uint8_t>(x);
    entity.y = static_cast<uint8_t>(y);
    entity.spriteWidth = 16;
    entity.spriteHeight = 16;
    entity.character.state = STATE_ALIVE;
    entity.character.team = team;
    entity.character.characterClass = CLASS_WIZARD;
    entity.character.level = 5;
    entity.character.abilities = {10, 16, 12, 18, 12, 10};
    entity.character.health = {100, 100};
    entity.character.magic = MagicData{};
    entity.character.magic.currentMP = 40;
    entity.character.magic.maxMP = 40;
    return entity;
}

int main()
{
    clearFixture();
    RoomMap& map = dungeon.rooms[0].map;
    Entity attacker = creature(2, 5);
    Entity target = creature(3, 5, TEAM_MONSTER);
    check(getCombatDistanceTiles(attacker, target) == 1 &&
          getElevationAttackModifier(attacker, target) == 0 &&
          canCombatMeleeReach(attacker, target, 1) &&
          hasLineOfSightBetweenFootprintsAt(attacker, 2, 5, target) &&
          getCoverBetween(attacker, target) == COVER_NONE,
          "flat room combat unchanged");

    check(setTileElevation(map, 2, 5, 1, ELEVATION_STAIRS, DIR_WEST),
          "raised source");
    check(getCombatDistanceTiles(attacker, target) == 1 &&
          getElevationAttackModifier(attacker, target) == 1 &&
          getElevationAttackModifier(target, attacker) == -1 &&
          canCombatMeleeReach(attacker, target, 1),
          "high and low ground cap at one");
    check(setTileElevation(map, 2, 5, 4, ELEVATION_STAIRS, DIR_WEST),
          "20-foot stair fixture");
    check(getElevationAttackModifier(attacker, target) == 1 &&
          getCombatDistanceTiles(attacker, target) == 4 &&
          !canCombatMeleeReach(attacker, target, 1),
          "vertical distance limits ordinary melee and preserves capped bonus");

    clearRoomElevation(map);
    setTileElevation(map, 2, 5, 2);
    check(getCombatDistanceTiles(attacker, target) == 2 &&
          canCombatMeleeReach(attacker, target, 2),
          "extended natural reach spans ten vertical feet");
    check(getCombatDistanceToTile(attacker, 3, 5) == 2,
          "projectile distance includes height");

    clearRoomElevation(map);
    attacker.x = 4; attacker.y = 4;
    attacker.spriteWidth = 32; attacker.spriteHeight = 32;
    target.x = 6; target.y = 4;
    check(getCombatDistanceTiles(attacker, target) == 1 &&
          canCombatMeleeReach(attacker, target, 1),
          "large footprint uses nearest occupied square");
    setTileElevation(map, 6, 4, 2);
    check(getCombatDistanceTiles(attacker, target) == 2 &&
          canCombatMeleeReach(attacker, target, 2),
          "large creature height and extended reach");

    clearFixture();
    attacker = creature(2, 5);
    target = creature(6, 5, TEAM_MONSTER);
    RoomMap& sightMap = dungeon.rooms[0].map;
    setTileElevation(sightMap, 4, 5, 2);
    check(!hasLineOfSight(2, 5, 6, 5) &&
          !hasLineOfSightBetweenFootprintsAt(attacker, 2, 5, target),
          "raised platform blocks a ground-level firing path");
    setTileElevation(sightMap, 2, 5, 4);
    check(hasLineOfSightBetweenFootprintsAt(attacker, 2, 5, target),
          "elevated creature sees over lower terrain");
    sightMap.tiles[5][4] = TILE_WALL;
    check(!hasLineOfSightBetweenFootprintsAt(attacker, 2, 5, target),
          "elevation does not reveal through walls");
    sightMap.tiles[5][4] = TILE_DOOR;
    check(!hasLineOfSight(2, 5, 6, 5, true) &&
          !hasLineOfSightBetweenFootprintsAt(attacker, 2, 5, target),
          "closed-door sight blocker remains effective");

    clearFixture();
    attacker = creature(3, 5);
    target = creature(4, 5, TEAM_MONSTER);
    RoomMap& ledgeMap = dungeon.rooms[0].map;
    setTileElevation(ledgeMap, 4, 5, 1);
    check(hasLineOfSightBetweenFootprintsAt(attacker, 3, 5, target) &&
          getCoverBetween(attacker, target) == COVER_PARTIAL &&
          getCoverArmorClassBonus(getCoverBetween(attacker, target)) == 4,
          "five-foot vertical lip provides partial cover");
    setTileElevation(ledgeMap, 4, 5, 2);
    check(!hasLineOfSightBetweenFootprintsAt(attacker, 3, 5, target) &&
          getCoverBetween(attacker, target) == COVER_TOTAL,
          "tall vertical face obstructs attacks from below");
    setTileElevation(ledgeMap, 3, 5, 0, ELEVATION_STAIRS, DIR_EAST);
    check(hasLineOfSightBetweenFootprintsAt(attacker, 3, 5, target) &&
          getCoverBetween(attacker, target) == COVER_NONE,
          "stairs avoid automatic ledge cover");

    clearFixture();
    attacker = creature(3, 5);
    target = creature(4, 5, TEAM_MONSTER);
    RoomMap& spellMap = dungeon.rooms[0].map;
    setTileElevation(spellMap, 3, 5, 1, ELEVATION_STAIRS, DIR_WEST);
    attacker.character.magic.knownAbilities[0] = ABILITY_RAY_OF_ENFEEBLEMENT;
    attacker.character.magic.knownAbilityCount = 1;
    const Ability* ray = getAbility(ABILITY_RAY_OF_ENFEEBLEMENT);
    check(ray != nullptr, "ranged touch spell available");
    const int saveDC = getAbilitySaveDC(attacker, *ray);
    AbilityResolution spell = resolveAbility(attacker, &target,
                                              ABILITY_RAY_OF_ENFEEBLEMENT);
    check(spell.attackRoll.required &&
          spell.attackRoll.bonus ==
              getRangedTouchAttackBonus(attacker.character) + 1 &&
          getAbilitySaveDC(attacker, *ray) == saveDC,
          "spell attack gains high ground without changing save DC");
    check(target.character.health.currentHP == 100,
          "elevation attack modifier does not alter damage");

    clearFixture();
    attacker = creature(3, 5);
    target = creature(4, 5, TEAM_MONSTER);
    RoomMap& lowGroundMap = dungeon.rooms[0].map;
    setTileElevation(lowGroundMap, 4, 5, 1, ELEVATION_STAIRS, DIR_EAST);
    const int lowSaveDC = getAbilitySaveDC(attacker, *ray);
    spell = resolveAbility(attacker, &target, ABILITY_RAY_OF_ENFEEBLEMENT);
    check(spell.attackRoll.required &&
          spell.attackRoll.bonus ==
              getRangedTouchAttackBonus(attacker.character) - 1 &&
          getAbilitySaveDC(attacker, *ray) == lowSaveDC,
          "spell attack takes low-ground penalty without changing save DC");

    clearFixture();
    attacker = creature(3, 5);
    target = creature(4, 5, TEAM_MONSTER);
    RoomMap& flightMap = dungeon.rooms[0].map;
    const Ability* fly = getAbility(ABILITY_FLY);
    check(fly && fly->level == 3 && getScroll(ITEM_SCROLL_FLY),
          "Fly is registered as a third-level scroll spell");
    spell = resolveAbility(attacker, &attacker, ABILITY_FLY);
    check(spell.result == ABILITY_RESULT_SUCCESS &&
          attacker.character.magic.currentMP == 34 &&
          getFlightAltitudeLevels(attacker) == 1 &&
          getCondition(attacker.character, CONDITION_FLYING)->roundsRemaining == 50,
          "level-five Fly costs six MP and lasts fifty rounds");
    attacker.turn.movementRemaining = 3;
    check(changeFlightAltitude(attacker, 1, true) &&
          attacker.turn.movementRemaining == 2 &&
          !attacker.turn.standardActionUsed &&
          getEffectiveElevationFeet(attacker, 3, 5) == 10,
          "ascent spends movement and preserves the standard action");
    check(getElevationAttackModifier(attacker, target) == 1 &&
          !canCombatMeleeReach(target, attacker, 1) &&
          canCombatMeleeReach(target, attacker, 2),
          "airborne height affects reach and attack rolls");
    flightMap.ceilingLevel = 3;
    check(!changeFlightAltitude(attacker, 1, true) &&
          attacker.turn.movementRemaining == 2,
          "ceiling rejection preserves movement");
    flightMap.tiles[5][4] = TILE_DOOR;
    uint8_t nextAltitude = 0;
    check(planFlightStep(attacker, flightMap, 3, 5, 4, 5, nextAltitude) == 0,
          "flight cannot cross a closed door");
    flightMap.tiles[5][4] = TILE_FLOOR;
    check(changeFlightAltitude(attacker, -1, true) &&
          landFlyingEntity(attacker, true) &&
          !isAirborne(attacker) && canFly(attacker) &&
          attacker.turn.movementRemaining == 0,
          "descent and landing consume movement and preserve Fly duration");
    check(changeFlightAltitude(attacker, 1, false), "exploration takeoff");
    getCondition(attacker.character, CONDITION_FLYING)->roundsRemaining = 1;
    tickMultiplayerFlight(attacker);
    check(!canFly(attacker) && attacker.character.health.currentHP == 100,
          "authoritative spell expiry settles safely on open ground");

    clearFixture();
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 1;
    Entity& pilot = dungeon.entities[0];
    pilot = creature(3, 5);
    pilot.ownerPlayerID = 0;
    addCondition(pilot.character, CONDITION_FLYING, 1, 10);
    setTileElevation(flightMap, 3, 5, 2, ELEVATION_VERTICAL_FACE, DIR_WEST);
    bool roomChanged = false;
    check(tryMovePlayerAuthoritative(dungeon, 0, DIR_EAST, false, roomChanged) &&
          !roomChanged && pilot.x == 4 && getFlightAltitudeLevels(pilot) == 3 &&
          getEffectiveElevationFeet(pilot, 4, 5) == 15,
          "the authoritative dungeon move preserves height over a ledge");
    clearFixture();
    target.monsterID = MONSTER_MEDIUM_SPIDER;
    setTileElevation(flightMap, 4, 5, 4, ELEVATION_VERTICAL_FACE, DIR_EAST);
    check(canNaturallyClimb(target) &&
          attemptElevationMove(target, flightMap, 3, 5, false, -20) ==
              ELEVATION_ATTEMPT_ALLOWED,
          "natural climbers descend vertical stone without a check");
    target.monsterID = MONSTER_SPECTATOR;
    clearRoomElevation(flightMap);
    initializeNaturalFlight(target);
    check(canNaturallyFly(target) && isAirborne(target) &&
          !canNaturallyClimb(target), "natural flight is independent of climbing");

    attacker = creature(3, 5);
    addCondition(attacker.character, CONDITION_FLYING, 4, 5);
    addCondition(attacker.character, CONDITION_PARALYZED, 0, 1);
    dropIncapacitatedFlight(attacker);
    check(!isAirborne(attacker) && canFly(attacker) &&
          attacker.character.health.currentHP <= 98 &&
          hasCondition(attacker.character, CONDITION_PRONE),
          "incapacitation resolves the actual twenty-foot fall");

    clearFixture();
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    Entity* soldier = spawnMonster(dungeon.entities, dungeon.entityCount,
                                  MONSTER_GOBLIN_SCIMITAR, 2, 5);
    check(soldier != nullptr, "spawn ground monster fixture");
    target = creature(5, 5);
    soldier->turn.movementRemaining = 6;
    setTileElevation(flightMap, 3, 5, 4, ELEVATION_VERTICAL_FACE, DIR_EAST);
    check(moveMonsterForCombatTarget(*soldier, target, false) &&
          !(soldier->x == 3 && soldier->y == 5),
          "melee path prefers reliable ground over a nearby vertical face");

    clearFixture();
    dungeon.entityCount = 0;
    Entity* archer = spawnMonster(dungeon.entities, dungeon.entityCount,
                                 MONSTER_GOBLIN_ARCHER, 1, 5);
    check(archer != nullptr, "spawn ranged monster fixture");
    archer->turn.movementRemaining = 6;
    target = creature(13, 5);
    setTileElevation(flightMap, 1, 4, 1, ELEVATION_STAIRS, DIR_NORTH);
    check(moveMonsterForCombatTarget(*archer, target, true) &&
          archer->x == 1 && archer->y == 4 &&
          getElevationAttackModifier(*archer, target) == 1,
          "ranged monster chooses reachable high ground with a clear shot");

    PlayerMoveRequestPayload request{};
    request.activityID = 1;
    request.direction = 40;
    uint8_t bytes[32]{};
    size_t size = 0;
    PlayerMoveRequestPayload decoded{};
    check(encodePlayerMoveRequest(request, bytes, sizeof(bytes), size) &&
          decodePlayerMoveRequest(bytes, size, decoded) &&
          decoded.direction == 40, "exploration landing command round trips");
    PlayerPositionPayload position{};
    position.activityID = 1;
    position.playerID = 0;
    position.hasFlightState = true;
    position.flightAltitude = 3;
    position.flightRounds = 17;
    PlayerPositionPayload remote{};
    check(encodePlayerPosition(position, bytes, sizeof(bytes), size) &&
          decodePlayerPosition(bytes, size, remote) &&
          remote.hasFlightState && remote.flightAltitude == 3 &&
          remote.flightRounds == 17,
          "authoritative player altitude and duration round trip");
    position.hasFlightState = false;
    check(encodePlayerPosition(position, bytes, sizeof(bytes), size) &&
          decodePlayerPosition(bytes, size, remote) && !remote.hasFlightState,
          "legacy position messages remain readable");

    std::puts("Elevation combat and flight checks passed");
}
