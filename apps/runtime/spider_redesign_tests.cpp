#include "characters/abilities.h"
#include "characters/conditions.h"
#include "characters/items.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/combatpolicy.h"
#include "dungeon/dungeon.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monsters.h"
#include "dungeon/monsterscripts.h"
#include "dungeon/roomgen.h"
#include "graphics/monstersprites.h"
#include "map/activemap.h"
#include "map/mapeffects.h"
#include "multiplayer/multiplayer_activity.h"

#include <cstring>
#include <iostream>
#include <stdexcept>

namespace
{
void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

void resetRoom(TileType interior = TILE_FLOOR)
{
    gameState = GAME_DUNGEON;
    combat = Combat{};
    clearMapEffects();
    dungeon.currentRoom = 0;
    dungeon.loadedRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    const DungeonRoom emptyRoom{};
    dungeon.rooms[0] = emptyRoom;
    for (int y = 0; y < ROOM_HEIGHT; y++)
        for (int x = 0; x < ROOM_WIDTH; x++)
            dungeon.rooms[0].map.tiles[y][x] =
                x == 0 || y == 0 || x == ROOM_WIDTH - 1 ||
                y == ROOM_HEIGHT - 1 ? TILE_WALL : interior;
}

Entity* addPlayer(uint8_t x, uint8_t y)
{
    Entity* player = spawnEntity(
        dungeon.entities, dungeon.entityCount, ENTITY_PLAYER, x, y);
    check(player != nullptr, "player fixture");
    player->character.team = TEAM_PLAYER;
    player->character.state = STATE_ALIVE;
    player->character.health.currentHP = 100;
    player->character.health.maxHP = 100;
    return player;
}

Entity* addMonster(MonsterID id, uint8_t x, uint8_t y)
{
    Entity* monster = spawnMonster(
        dungeon.entities, dungeon.entityCount, id, x, y);
    check(monster != nullptr, "monster fixture");
    monster->awareOfPlayer = true;
    return monster;
}

int distance(const Entity& first, const Entity& second)
{
    return getEntityGridDistance(first, second);
}

void testDefinitionsAndFootprints()
{
    const Monster* large = getMonster(MONSTER_GIANT_SPIDER);
    const Monster* medium = getMonster(MONSTER_MEDIUM_SPIDER);
    check(large != nullptr && std::strcmp(large->name, "Large Spider") == 0,
          "existing spider renamed Large Spider");
    check(medium != nullptr &&
              std::strcmp(medium->name, "Medium Spider") == 0,
          "Medium Spider definition");
    check(medium->script == SCRIPT_SKIRMISHER && medium->speed > large->speed,
          "Medium Spider is the faster skirmisher");
    check(medium->hitDice < large->hitDice &&
              medium->challengeRating == CR_ONE_QUARTER,
          "Medium Spider is less durable and lower CR");
    check(medium->lootTable == LOOT_POOR,
          "mixed encounter loot remains low tier");

    resetRoom();
    Entity* largeEntity = addMonster(MONSTER_GIANT_SPIDER, 2, 2);
    Entity* mediumEntity = addMonster(MONSTER_MEDIUM_SPIDER, 7, 2);
    check(getEntityTileWidth(*largeEntity) == 2 &&
              getEntityTileHeight(*largeEntity) == 2,
          "Large Spider occupies 2x2 tiles");
    check(getEntityTileWidth(*mediumEntity) == 1 &&
              getEntityTileHeight(*mediumEntity) == 1,
          "Medium Spider occupies one tile");
    check(largeEntity->sprite == giantspider32x32 &&
              mediumEntity->sprite == mediumSpider16x16 &&
              largeEntity->sprite != mediumEntity->sprite,
          "spider types use distinct correctly sized sprites");

    for (int y = 1; y < ROOM_HEIGHT - 1; y++)
        for (int x = 1; x < ROOM_WIDTH - 1; x++)
            dungeon.rooms[0].map.tiles[y][x] = TILE_WALL;
    for (int x = 1; x < ROOM_WIDTH - 1; x++)
        dungeon.rooms[0].map.tiles[6][x] = TILE_FLOOR;
    dungeon.rooms[0].map.tiles[7][1] = TILE_FLOOR;
    dungeon.rooms[0].map.tiles[7][2] = TILE_FLOOR;
    largeEntity->x = 1;
    largeEntity->y = 6;
    mediumEntity->x = 4;
    mediumEntity->y = 6;
    check(!canMonsterMoveTo(largeEntity, 2, 6),
          "Large Spider cannot enter one-tile corridor");
    check(canMonsterMoveTo(mediumEntity, 5, 6),
          "Medium Spider can enter one-tile corridor");
}

void testAttacksPoisonAndAntidote()
{
    const Monster& large = *getMonster(MONSTER_GIANT_SPIDER);
    const Monster& medium = *getMonster(MONSTER_MEDIUM_SPIDER);
    const Weapon* bite = getWeapon(medium.weapon);
    const Ability* web = getAbility(ABILITY_WEB);
    check(bite != nullptr && bite->damageDice == 1 && bite->damageSides == 4,
          "Medium Spider bite deals 1d4 base damage");
    check(isNaturalWeaponItem(medium.weapon),
          "Medium Spider bite follows natural attack limits");
    check(monsterHasSpecialAbility(medium, ABILITY_POISON) &&
              !monsterHasSpecialAbility(medium, ABILITY_WEB) &&
              medium.maxMP == 0 && medium.webCastPriority == 0,
          "Medium Spider has poison but no web capability");
    check(medium.poison.saveDC < large.poison.saveDC &&
              medium.poison.rounds < large.poison.rounds,
          "Medium Spider poison is weaker and shorter");
    check(web != nullptr && large.maxMP == web->mpCost &&
              large.webCastPriority == 1,
          "Large Spider retains one opening web resource");
    check(!shouldUseWebCoverage(1, true, 8, false),
          "Large Spider does not repeat web on covered target");

    for (MonsterID id : {MONSTER_GIANT_SPIDER, MONSTER_MEDIUM_SPIDER})
    {
        Character character{};
        character.state = STATE_ALIVE;
        character.health.currentHP = 12;
        character.health.maxHP = 20;
        check(addItem(character, ITEM_ANTIDOTE, 1),
              "spider poison antidote fixture");
        const Monster& spider = *getMonster(id);
        check(addCondition(
                  character, CONDITION_POISONED, 0, spider.poison.rounds),
              "spider poison applies through shared condition");
        check(useAntidote(character, makeItemInstance(ITEM_ANTIDOTE)) ==
                  ANTIDOTE_USE_SUCCESS,
              "Antidote cures either spider poison");
        check(!hasCondition(character, CONDITION_POISONED) &&
                  character.health.currentHP == 12,
              "Antidote stops poison without restoring damage");
    }
}

void testCorridorPursuitAndZigzag()
{
    resetRoom(TILE_WALL);
    for (int x = 1; x < ROOM_WIDTH - 1; x++)
        dungeon.rooms[0].map.tiles[6][x] = TILE_FLOOR;
    Entity* player = addPlayer(12, 6);
    Entity* medium = addMonster(MONSTER_MEDIUM_SPIDER, 2, 6);
    medium->turn.movementRemaining = medium->character.speed;
    randomSeed(7);
    for (int step = 0; step < 6; step++)
        performMovementPhase(medium);
    check(medium->x > 2 && medium->y == 6 && distance(*medium, *player) < 10,
          "Medium Spider purposefully pursues through long corridor");

    resetRoom();
    player = addPlayer(12, 10);
    medium = addMonster(MONSTER_MEDIUM_SPIDER, 2, 2);
    randomSeed(19);
    Direction previous = DIR_NORTH;
    bool hasPrevious = false;
    bool variedDirection = false;
    uint8_t steps = 0;
    while (!isAdjacent(medium, player) && steps < 24)
    {
        if (medium->turn.movementRemaining == 0)
        {
            medium->turn.movementRemaining = medium->character.speed;
            medium->turn.moveActionUsed = false;
            medium->turn.standardActionUsed = false;
        }
        const uint8_t oldX = medium->x;
        const uint8_t oldY = medium->y;
        performMovementPhase(medium);
        if (medium->x == oldX && medium->y == oldY)
            break;
        if (hasPrevious && medium->idleDirection != previous)
            variedDirection = true;
        previous = medium->idleDirection;
        hasPrevious = true;
        steps++;
    }
    check(isAdjacent(medium, player) && steps < 24,
          "Medium Spider reaches target without movement loop");
    check(variedDirection,
          "Medium Spider varies its open-room approach direction");
}

void testHitAndRunActionEconomy()
{
    resetRoom();
    Entity* player = addPlayer(7, 7);
    Entity* medium = addMonster(MONSTER_MEDIUM_SPIDER, 6, 7);
    medium->turn.movementRemaining = medium->character.speed;
    combat = Combat{};
    randomSeed(31);
    performStandardAction(medium);
    check(medium->turn.standardActionUsed &&
              isMonsterSkirmishRetreating(medium->turn) &&
              hasMonsterSkirmishAttacked(medium->turn),
          "bite starts the retreat phase and spends standard action");
    const uint8_t movementBefore = medium->turn.movementRemaining;
    const int distanceBefore = distance(*medium, *player);
    performMovementPhase(medium);
    check(distance(*medium, *player) > distanceBefore &&
              medium->turn.movementRemaining < movementBefore &&
              medium->turn.moveActionUsed,
          "Medium Spider retreats using remaining normal movement");
    check(medium->turn.standardActionUsed,
          "retreat does not grant another standard action");

    uint8_t movementSteps = 1;
    while ((isMonsterSkirmishRetreating(medium->turn) ||
            isMonsterSkirmishRepositioning(medium->turn)) &&
           movementSteps < 20 && medium->turn.movementRemaining > 0)
    {
        const uint8_t oldX = medium->x;
        const uint8_t oldY = medium->y;
        performMovementPhase(medium);
        if (medium->x == oldX && medium->y == oldY)
            break;
        movementSteps++;
    }
    check(movementSteps < 20,
          "retreat and reposition phases terminate without a loop");

    resetRoom(TILE_WALL);
    dungeon.rooms[0].map.tiles[5][4] = TILE_FLOOR;
    dungeon.rooms[0].map.tiles[5][5] = TILE_FLOOR;
    player = addPlayer(5, 5);
    medium = addMonster(MONSTER_MEDIUM_SPIDER, 4, 5);
    medium->turn.movementRemaining = medium->character.speed;
    beginMonsterSkirmishRetreat(medium->turn);
    performMovementPhase(medium);
    check(medium->x == 4 && medium->y == 5 &&
              !isMonsterSkirmishRetreating(medium->turn) &&
              medium->turn.movementRemaining == 0,
          "cornered Medium Spider abandons impossible retreat");
    medium->turn.standardActionUsed = false;
    medium->turn.movementRemaining = medium->character.speed;
    clearMonsterSkirmishAttacked(medium->turn);
    check(isMonsterReadyForAction(medium),
          "cornered Medium Spider remains ready to fight in melee");
}

void testMixedEncounterGeneration()
{
    DungeonRoom base{};
    base.type = ROOM_COMBAT;
    base.encounterTheme = ENCOUNTER_SPIDER;
    fillRoom(base, TILE_FLOOR);
    DungeonRoom first = base;
    DungeonRoom second = base;
    check(placeMixedSpiderEncounter(first, false) == 4,
          "mixed encounter places four Medium Spiders");
    check(placeMixedSpiderEncounter(second, false) == 4 &&
              std::memcmp(first.map.tiles, second.map.tiles,
                          sizeof(first.map.tiles)) == 0,
          "mixed spider placement is deterministic");

    int largeCount = 0;
    int mediumCount = 0;
    int largeX = -1;
    int largeY = -1;
    for (int y = 0; y < ROOM_HEIGHT; y++)
        for (int x = 0; x < ROOM_WIDTH; x++)
        {
            if (first.map.tiles[y][x] == TILE_GIANT_SPIDER_START)
            {
                largeCount++;
                largeX = x;
                largeY = y;
            }
            else if (first.map.tiles[y][x] == TILE_MEDIUM_SPIDER_START)
            {
                mediumCount++;
            }
        }
    check(largeCount == 1 && mediumCount == 4,
          "two Large Spiders replaced by one Large and four Medium");
    for (int y = largeY; y < largeY + 2; y++)
        for (int x = largeX; x < largeX + 2; x++)
            check(first.map.tiles[y][x] != TILE_MEDIUM_SPIDER_START,
                  "Medium Spider never overlaps Large footprint");
    check(getExperienceAward(CR_ONE) +
              4 * getExperienceAward(CR_ONE_QUARTER) ==
              2 * getExperienceAward(CR_ONE),
          "mixed encounter preserves original XP budget");

    DungeonRoom production{};
    production.type = ROOM_COMBAT;
    production.encounterTheme = ENCOUNTER_SPIDER;
    production.shape = SHAPE_SQUARE;
    generateRoom(production, 1);
    largeCount = 0;
    mediumCount = 0;
    for (int y = 0; y < ROOM_HEIGHT; y++)
        for (int x = 0; x < ROOM_WIDTH; x++)
        {
            largeCount += production.map.tiles[y][x] ==
                TILE_GIANT_SPIDER_START;
            mediumCount += production.map.tiles[y][x] ==
                TILE_MEDIUM_SPIDER_START;
        }
    check(largeCount == 1 && mediumCount == 4,
          "production combat generation uses mixed spider encounter");

    DungeonRoom expanded{};
    expanded.type = ROOM_COMBAT;
    expanded.encounterTheme = ENCOUNTER_SPIDER;
    expanded.shape = SHAPE_SQUARE;
    generateRoom(expanded, 5);
    int genericMarkers = 0;
    int authoredSpiderMarkers = 0;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x) {
            genericMarkers += expanded.map.tiles[y][x] == TILE_ENEMY_START;
            authoredSpiderMarkers += expanded.map.tiles[y][x] ==
                TILE_GIANT_SPIDER_START ||
                expanded.map.tiles[y][x] == TILE_MEDIUM_SPIDER_START;
        }
    check(genericMarkers == 2 && authoredSpiderMarkers == 0,
          "level-five caverns use budgeted classic monster anchors");

    DungeonRoom boss{};
    boss.type = ROOM_BOSS;
    boss.encounterTheme = ENCOUNTER_SPIDER;
    boss.shape = SHAPE_SQUARE;
    generateRoom(boss, 1);
    int bossMarkers = 0;
    mediumCount = 0;
    for (int y = 0; y < ROOM_HEIGHT; y++)
        for (int x = 0; x < ROOM_WIDTH; x++)
        {
            bossMarkers += boss.map.tiles[y][x] == TILE_ENEMY_START;
            mediumCount += boss.map.tiles[y][x] ==
                TILE_MEDIUM_SPIDER_START;
        }
    check(bossMarkers == 2 && mediumCount == 0,
          "spider boss encounters remain unchanged");

    DungeonRoom cramped{};
    cramped.type = ROOM_COMBAT;
    cramped.encounterTheme = ENCOUNTER_SPIDER;
    fillRoom(cramped, TILE_WALL);
    for (int y = 5; y < 7; y++)
        for (int x = 5; x < 7; x++)
            cramped.map.tiles[y][x] = TILE_FLOOR;
    check(placeMixedSpiderEncounter(cramped, false) == 0,
          "insufficient room gracefully reduces Medium Spider count");
    largeCount = 0;
    mediumCount = 0;
    for (int y = 0; y < ROOM_HEIGHT; y++)
        for (int x = 0; x < ROOM_WIDTH; x++)
        {
            largeCount += cramped.map.tiles[y][x] ==
                TILE_GIANT_SPIDER_START;
            mediumCount += cramped.map.tiles[y][x] ==
                TILE_MEDIUM_SPIDER_START;
        }
    check(largeCount == 1 && mediumCount == 0,
          "cramped encounter keeps only valid spawn markers");
}

void testPersistenceAndCombatRoster()
{
    resetRoom();
    Entity* player = addPlayer(1, 1);
    addPlayer(2, 1);
    addPlayer(3, 1);
    addPlayer(4, 1);
    Entity* large = addMonster(MONSTER_GIANT_SPIDER, 5, 5);
    Entity* medium[4] = {
        addMonster(MONSTER_MEDIUM_SPIDER, 9, 3),
        addMonster(MONSTER_MEDIUM_SPIDER, 10, 5),
        addMonster(MONSTER_MEDIUM_SPIDER, 9, 8),
        addMonster(MONSTER_MEDIUM_SPIDER, 5, 9)};
    Entity* roster[MAX_COMBATANTS]{};
    check(buildCombatRoster(
              dungeon.entities, dungeon.entityCount, player,
              roster, MAX_COMBATANTS) == 9,
          "full party and five spiders independently join room combat");
    check(4 + ROOM_WIDTH * ROOM_HEIGHT + 5 * 10 + 1 <=
              MULTIPLAYER_SNAPSHOT_BUFFER_SIZE,
          "mixed encounter fits the authoritative world snapshot buffer");
    check(large != medium[0] && medium[0] != medium[1],
          "each spider owns independent runtime state");

    medium[0]->character.health.currentHP = 3;
    addCondition(medium[0]->character, CONDITION_POISONED, 0, 2);
    PersistentEntity packed{};
    Entity inflated{};
    check(packPersistentEntity(*medium[0], packed) &&
              inflatePersistentEntity(packed, inflated),
          "Medium Spider state round-trips through authoritative persistence");
    check(inflated.monsterID == MONSTER_MEDIUM_SPIDER &&
              inflated.character.health.currentHP == 3 &&
              hasCondition(inflated.character, CONDITION_POISONED),
          "synchronized Medium Spider identity HP and conditions survive");
}
}

int main()
{
    try
    {
        testDefinitionsAndFootprints();
        testAttacksPoisonAndAntidote();
        testCorridorPursuitAndZigzag();
        testHitAndRunActionEconomy();
        testMixedEncounterGeneration();
        testPersistenceAndCombatRoster();
        std::cout << "PASS spider redesign regression suite\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
