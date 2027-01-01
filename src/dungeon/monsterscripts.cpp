//
// Created by james on 8/1/2026.
//

#include "monsterscripts.h"
#include "classicabilities.h"
#include "tarrasque.h"

#include "map/activemap.h"
#include "abilityresolver.h"
#include "battlecry.h"
#include "characters/conditions.h"
#include "characters/items.h"
#include "dungeon.h"
#include "monsters.h"
#include "map/movement.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/forcedmovement.h"
#include "map/mapeffects.h"
#include "graphics/messagelog.h"
#include "combat.h"
#include "aberrationabilities.h"
#include "corrosion.h"
#include "actioneconomy.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/dice.h"
#include "data/game.h"
#include "graphics/display.h"
#include "graphics/actionpose.h"
#include "audio/audio.h"

namespace
{
constexpr uint8_t PATH_MAP_WIDTH = ROOM_WIDTH;
constexpr uint8_t PATH_MAP_HEIGHT = ROOM_HEIGHT;
constexpr uint16_t PATH_NODE_COUNT =
    PATH_MAP_WIDTH * PATH_MAP_HEIGHT;
constexpr uint8_t CONTROL_CASTER_LOW_HP_PERCENT = 40;
constexpr int CONTROL_CASTER_PREFERRED_DISTANCE = 3;
constexpr int SPELLCASTER_MINIMUM_DISTANCE = 3;
constexpr int SPELLCASTER_PREFERRED_DISTANCE = 4;

struct PathNode
{
    int8_t x;
    int8_t y;
    int8_t firstStepX;
    int8_t firstStepY;
};

const int8_t pathDirections[][2] =
{
    { 0, -1 },
    { 1,  0 },
    { 0,  1 },
    {-1,  0 },
    { 1, -1 },
    { 1,  1 },
    {-1,  1 },
    {-1, -1 }
};

static MonsterScript getMonsterScript(const Entity* monster)
{
    return monster != nullptr && monster->monster != nullptr
        ? monster->monster->script
        : SCRIPT_NONE;
}

static bool isMonsterWalkableTile(TileType tile)
{
    if (gameState == GAME_FOREST)
    {
        // Forest terrain is open unless a tree occupies the square.
        return tile != TILE_TREE;
    }

    if (gameState == GAME_DUNGEON)
    {
        // Doors change rooms for the player, so monsters must not attempt
        // to traverse them.  They navigate around walls on floor tiles.
        return isDungeonFloorTerrain(tile);
    }

    return false;
}

static int intervalDistance(
    int firstStart,
    int firstEnd,
    int secondStart,
    int secondEnd)
{
    if (firstEnd < secondStart)
        return secondStart - firstEnd;

    if (secondEnd < firstStart)
        return firstStart - secondEnd;

    return 0;
}

static int footprintDistanceAt(
    const Entity& first,
    int firstX,
    int firstY,
    const Entity& second,
    int secondX,
    int secondY)
{
    int firstRight = firstX + getEntityTileWidth(first) - 1;
    int firstBottom = firstY + getEntityTileHeight(first) - 1;
    int secondRight = secondX + getEntityTileWidth(second) - 1;
    int secondBottom = secondY + getEntityTileHeight(second) - 1;

    int horizontalDistance = intervalDistance(
        firstX, firstRight, secondX, secondRight);
    int verticalDistance = intervalDistance(
        firstY, firstBottom, secondY, secondBottom);

    return horizontalDistance > verticalDistance
        ? horizontalDistance
        : verticalDistance;
}

static bool areFootprintsAdjacentAt(
    const Entity& first,
    int firstX,
    int firstY,
    const Entity& second,
    int secondX,
    int secondY)
{
    int distance = footprintDistanceAt(
        first, firstX, firstY, second, secondX, secondY);

    if (distance == 0)
        return false;

    return distance == 1;
}

static const Weapon* getMonsterRangedWeapon(const Entity* monster)
{
    if (monster == nullptr)
        return nullptr;

    const Weapon* weapon = getEquippedRangedWeapon(monster->character);

    if (weapon != nullptr && weapon->type == WEAPON_RANGED)
        return weapon;

    // Supports creatures created before the ranged equipment slot existed.
    weapon = getEquippedMeleeWeapon(monster->character);

    return weapon != nullptr && weapon->type == WEAPON_RANGED
        ? weapon
        : nullptr;
}

static int getPreferredRangedDistance(const Entity* monster)
{
    const Weapon* weapon = getMonsterRangedWeapon(monster);

    if (weapon == nullptr || weapon->rangeIncrement == 0)
        return 1;

    // Map squares represent five feet.  Round up so an unusual range value
    // never produces a zero-square preferred distance.
    return (weapon->rangeIncrement + 4) / 5;
}

static const Ability* getSupportedMonsterAbility(
    const Entity* monster,
    bool requireAffordable)
{
    if (monster == nullptr || monster->monster == nullptr)
        return nullptr;

    for (uint8_t i = 0;
         i < sizeof(monster->monster->specialAbilities) /
                 sizeof(monster->monster->specialAbilities[0]);
         i++)
    {
        AbilityID abilityID = monster->monster->specialAbilities[i];
        const Ability* ability = getAbility(abilityID);

        if (ability == nullptr || !isAbilitySupported(abilityID))
            continue;

        if (requireAffordable &&
            monster->character.magic.currentMP < ability->mpCost)
        {
            continue;
        }

        return ability;
    }

    return nullptr;
}

static Entity* getMonsterAbilityTarget(
    Entity* monster,
    Entity* enemy,
    const Ability& ability)
{
    return ability.target == TARGET_SELF ? monster : enemy;
}

static const Ability* getValidMonsterAbility(
    Entity* monster,
    Entity* enemy)
{
    if (monster == nullptr || monster->monster == nullptr)
        return nullptr;

    for (uint8_t i = 0;
         i < sizeof(monster->monster->specialAbilities) /
                 sizeof(monster->monster->specialAbilities[0]);
         i++)
    {
        const Ability* ability = getAbility(
            monster->monster->specialAbilities[i]);

        if (ability == nullptr || !isAbilitySupported(ability->id))
            continue;

        if (enemy != nullptr &&
            isMonsterControlAbilityRedundant(*ability, enemy->character))
        {
            continue;
        }

        Entity* target = getMonsterAbilityTarget(
            monster, enemy, *ability);

        if (validateAbility(*monster, target, ability->id) ==
            ABILITY_RESULT_SUCCESS)
        {
            return ability;
        }
    }

    return nullptr;
}

static bool canPerformRangedAttack(
    const Entity* monster,
    const Entity* target)
{
    return getMonsterRangedWeapon(monster) != nullptr &&
           target != nullptr &&
           canSee(*monster) &&
           target->active &&
           target->character.state == STATE_ALIVE &&
           hasLineOfSightBetweenFootprintsAt(
               *monster, monster->x, monster->y, *target) &&
           getCoverBetween(*monster, *target) != COVER_TOTAL;
}

static uint8_t countNewWebTilesAt(int centerX, int centerY)
{
    uint8_t count = 0;
    for (int y = centerY - 1; y <= centerY + 1; y++)
    {
        for (int x = centerX - 1; x <= centerX + 1; x++)
        {
            if (isInsideActiveMap(x, y) &&
                !isTileBlockingSight(getActiveMapTile(x, y)) &&
                !hasMapEffectAt(MAP_EFFECT_WEB, x, y))
            {
                count++;
            }
        }
    }
    return count;
}

static bool tryMonsterEscapeWeb(Entity* monster)
{
    if (monster == nullptr || !canAttemptEscapeWeb(*monster) ||
        monster->turn.standardActionUsed)
    {
        return false;
    }

    const int total = rollDie(20) +
        getSkillBonus(monster->character, SKILL_ACROBATICS);
    const bool escaped = attemptEscapeWeb(*monster, total);
    char message[48];
    snprintf(message, sizeof(message), escaped
        ? "%s breaks free of the web."
        : "%s struggles in the web.", getEntityName(monster));
    setGameMessage(message);
    monster->turn.standardActionUsed = true;
    return true;
}

static bool canTakePathStep(
    Entity* monster,
    int fromX,
    int fromY,
    int toX,
    int toY)
{
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount &&
        !isAirborne(*monster)) {
        const auto& room = dungeon.rooms[dungeon.currentRoom];
        const bool bridge = getEntityTileWidth(*monster) == 1 &&
            getEntityTileHeight(*monster) == 1 &&
            canTraverseTerrainPlank(room, fromX, fromY, toX, toY);
        for (int y = 0; y < getEntityTileHeight(*monster); ++y)
            for (int x = 0; x < getEntityTileWidth(*monster); ++x)
                if ((isTerrainGap(room, toX + x, toY + y) ||
                     hasTerrainPlank(room, fromX + x, fromY + y)) && !bridge)
                    return false;
    }
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount &&
        !canEntityTraverseElevation(*monster,
            dungeon.rooms[dungeon.currentRoom].map,
            fromX, fromY, toX, toY)) return false;
    int deltaX = toX - fromX;
    int deltaY = toY - fromY;

    if (deltaX != 0 && deltaY != 0)
    {
        // A diagonal step cannot squeeze through the corner of a tree,
        // wall, or another creature.
        if (!canMonsterMoveTo(monster, fromX + deltaX, fromY) ||
            !canMonsterMoveTo(monster, fromX, fromY + deltaY))
        {
            return false;
        }
    }

    return canMonsterMoveTo(monster, toX, toY);
}

static int pathAttackDistance(const Entity& monster, int x, int y,
                              const Entity& target)
{
    const int horizontal = footprintDistanceAt(monster, x, y,
                                               target, target.x, target.y);
    return max(horizontal, abs(getEffectiveElevationLevel(monster, x, y) -
        getEffectiveElevationLevel(target, target.x, target.y)));
}

static bool searchMeleePath(
    Entity* monster,
    Entity* target,
    int& nextX,
    int& nextY,
    uint8_t directionOffset,
    int8_t avoidedFirstDirection,
    bool reliableOnly)
{
    if (monster == nullptr || target == nullptr)
        return false;

    const int mapWidth = getActiveMapWidth();
    const int mapHeight = getActiveMapHeight();
    PathNode frontier[PATH_NODE_COUNT];
    bool visited[PATH_MAP_HEIGHT][PATH_MAP_WIDTH] = {};
    uint16_t first = 0;
    uint16_t last = 0;

    frontier[last++] = {
        static_cast<int8_t>(monster->x),
        static_cast<int8_t>(monster->y),
        static_cast<int8_t>(monster->x),
        static_cast<int8_t>(monster->y)
    };
    visited[monster->y][monster->x] = true;

    while (first < last)
    {
        PathNode current = frontier[first++];

        const int attackDistance = pathAttackDistance(
            *monster, current.x, current.y, *target);
        if (attackDistance >= 1 && attackDistance <=
                (monster->monster != nullptr &&
                 monster->monster->naturalReachTiles > 1 ?
                    monster->monster->naturalReachTiles : 1) &&
            (attackDistance == 1 || hasLineOfSightBetweenFootprintsAt(
                *monster, current.x, current.y, *target)))
        {
            if (current.x == monster->x && current.y == monster->y)
                return false;

            nextX = current.firstStepX;
            nextY = current.firstStepY;
            return true;
        }

        for (uint8_t directionIndex = 0;
             directionIndex < sizeof(pathDirections) / sizeof(pathDirections[0]);
             directionIndex++)
        {
            const uint8_t direction = static_cast<uint8_t>(
                (directionIndex + directionOffset) % 8);
            const bool isFirstStep = current.x == monster->x &&
                                     current.y == monster->y;
            if (isFirstStep && direction == avoidedFirstDirection)
                continue;

            int candidateX = current.x + pathDirections[direction][0];
            int candidateY = current.y + pathDirections[direction][1];

            if (candidateX < 0 || candidateX >= mapWidth ||
                candidateY < 0 || candidateY >= mapHeight ||
                visited[candidateY][candidateX] ||
                !canTakePathStep(
                    monster, current.x, current.y,
                    candidateX, candidateY))
            {
                continue;
            }
            if (isFirstStep && !canAffordMovementCost(
                    *monster, candidateX, candidateY)) continue;
            if (reliableOnly && gameState == GAME_DUNGEON &&
                !isAirborne(*monster) && !canNaturallyClimb(*monster)) {
                const auto plan = planElevationStep(
                    dungeon.rooms[dungeon.currentRoom].map, current.x,
                    current.y, candidateX, candidateY);
                if (plan.needsCheck || plan.cost > 1) continue;
            }

            visited[candidateY][candidateX] = true;

            frontier[last++] = {
                static_cast<int8_t>(candidateX),
                static_cast<int8_t>(candidateY),
                static_cast<int8_t>(
                    isFirstStep ? candidateX : current.firstStepX),
                static_cast<int8_t>(
                    isFirstStep ? candidateY : current.firstStepY)
            };
        }
    }

    return false;
}

static bool findMeleePathStep(Entity* monster, Entity* target, int& nextX,
                              int& nextY, uint8_t directionOffset = 0,
                              int8_t avoidedFirstDirection = -1)
{
    if (!monster || !target || canMonsterReachTarget(*monster, *target))
        return false;
    if (gameState == GAME_DUNGEON &&
        searchMeleePath(monster, target, nextX, nextY, directionOffset,
                        avoidedFirstDirection, true))
        return true;
    return searchMeleePath(monster, target, nextX, nextY, directionOffset,
                           avoidedFirstDirection, false);
}

static bool findRangedPathStep(
    Entity* monster,
    Entity* target,
    int preferredDistance,
    int& nextX,
    int& nextY)
{
    if (monster == nullptr || target == nullptr)
        return false;

    const int mapWidth = getActiveMapWidth();
    const int mapHeight = getActiveMapHeight();
    PathNode frontier[PATH_NODE_COUNT];
    bool visited[PATH_MAP_HEIGHT][PATH_MAP_WIDTH] = {};
    uint16_t first = 0;
    uint16_t last = 0;
    bool hasBestPosition = false;
    PathNode bestPosition = {};
    int bestDistanceError = 0;

    frontier[last++] = {
        static_cast<int8_t>(monster->x),
        static_cast<int8_t>(monster->y),
        static_cast<int8_t>(monster->x),
        static_cast<int8_t>(monster->y)
    };
    visited[monster->y][monster->x] = true;

    while (first < last)
    {
        PathNode current = frontier[first++];
        const int distance = pathAttackDistance(
            *monster, current.x, current.y, *target);
        const bool highGround =
            getEffectiveElevationLevel(*monster, current.x, current.y) >
            getEffectiveElevationLevel(*target, target->x, target->y);
        const int distanceError =
            abs(distance - preferredDistance) * 2 - (highGround ? 1 : 0);

        if (hasLineOfSightBetweenFootprintsAt(
                *monster, current.x, current.y, *target) &&
            (!hasBestPosition || distanceError < bestDistanceError))
        {
            bestPosition = current;
            bestDistanceError = distanceError;
            hasBestPosition = true;

            // Breadth-first traversal guarantees the first exact range
            // square is reached by the shortest available route.
            if (distanceError == (gameState == GAME_DUNGEON ? -1 : 0))
                break;
        }

        for (uint8_t direction = 0;
             direction < sizeof(pathDirections) / sizeof(pathDirections[0]);
             direction++)
        {
            int candidateX = current.x + pathDirections[direction][0];
            int candidateY = current.y + pathDirections[direction][1];

            if (candidateX < 0 || candidateX >= mapWidth ||
                candidateY < 0 || candidateY >= mapHeight ||
                visited[candidateY][candidateX] ||
                !canTakePathStep(
                    monster, current.x, current.y,
                    candidateX, candidateY))
            {
                continue;
            }

            visited[candidateY][candidateX] = true;

            bool isFirstStep = current.x == monster->x &&
                               current.y == monster->y;

            frontier[last++] = {
                static_cast<int8_t>(candidateX),
                static_cast<int8_t>(candidateY),
                static_cast<int8_t>(
                    isFirstStep ? candidateX : current.firstStepX),
                static_cast<int8_t>(
                    isFirstStep ? candidateY : current.firstStepY)
            };
        }
    }

    if (!hasBestPosition ||
        (bestPosition.x == monster->x && bestPosition.y == monster->y))
    {
        return false;
    }

    nextX = bestPosition.firstStepX;
    nextY = bestPosition.firstStepY;
    return true;
}

static bool moveMonsterTo(Entity* monster, int newX, int newY)
{
    if (monster == nullptr ||
        (monster->x == newX && monster->y == newY) ||
        !canMonsterMoveTo(monster, newX, newY) ||
        !canAffordMovementCost(*monster, newX, newY))
    {
        return false;
    }

    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount) {
        const ElevationAttemptResult elevation = attemptElevationMove(
            *monster, dungeon.rooms[dungeon.currentRoom].map,
            newX, newY, combat.active);
        if (elevation != ELEVATION_ATTEMPT_ALLOWED)
            return elevation == ELEVATION_ATTEMPT_FORCED_MOVE;
    }

    const uint8_t resolvedMovementCost =
        getMovementCost(*monster, newX, newY);
    int oldX = monster->x;
    int oldY = monster->y;

    markEntityFootprintDirtyAt(*monster, oldX, oldY);

    monster->x = newX;
    monster->y = newY;
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount)
        finishFlightStep(*monster, dungeon.rooms[dungeon.currentRoom].map,
                         oldX, oldY, newX, newY);
    triggerEntityWalkPose(*monster, MONSTER_WALK_POSE_DURATION_MS);

    spendMovementCost(*monster, resolvedMovementCost);
    bool trapTriggered = false;
    ConditionType enteredCondition = handleEnteredTile(
        *monster, newX, newY, &trapTriggered);

    markEntityFootprintDirty(*monster);

    if (!trapTriggered)
    {
        char message[32];
        snprintf(
            message,
            sizeof(message),
            enteredCondition == CONDITION_PRONE
                ? "%s falls prone!"
                : enteredCondition == CONDITION_GRAPPLED
                    ? "%s is grappled by the web!"
                    : "%s moves.",
            getEntityName(monster));
        setGameMessage(message);
    }

    return true;
}

static bool ascendForFiringPosition(Entity& monster, const Entity& target)
{
    if (!canNaturallyFly(monster) || !monster.turn.movementRemaining ||
        getEffectiveElevationLevel(monster, monster.x, monster.y) >
            getEffectiveElevationLevel(target, target.x, target.y))
        return false;
    Condition* flight = getCondition(monster.character, CONDITION_FLYING);
    if (!flight) return false;
    const int altitude = flight->value;
    ++flight->value;
    const bool clear = hasLineOfSightBetweenFootprintsAt(
        monster, monster.x, monster.y, target);
    flight->value = altitude;
    return clear && changeFlightAltitude(monster, 1, true);
}

static Direction directionFromStep(int deltaX, int deltaY)
{
    if (deltaX == 0 && deltaY < 0) return DIR_NORTH;
    if (deltaX > 0 && deltaY < 0) return DIR_NORTHEAST;
    if (deltaX > 0 && deltaY == 0) return DIR_EAST;
    if (deltaX > 0 && deltaY > 0) return DIR_SOUTHEAST;
    if (deltaX == 0 && deltaY > 0) return DIR_SOUTH;
    if (deltaX < 0 && deltaY > 0) return DIR_SOUTHWEST;
    if (deltaX < 0 && deltaY == 0) return DIR_WEST;
    return DIR_NORTHWEST;
}

static uint8_t pathDirectionIndex(Direction direction)
{
    static constexpr uint8_t directionToPathIndex[] =
        {0, 4, 1, 5, 2, 6, 3, 7};
    return directionToPathIndex[static_cast<uint8_t>(direction) % 8];
}

static bool isMediumSpider(const Entity* monster)
{
    return monster != nullptr &&
           monster->monsterID == MONSTER_MEDIUM_SPIDER;
}

static void rememberMonsterStep(Entity& monster, int oldX, int oldY)
{
    monster.idleDirection = directionFromStep(
        static_cast<int>(monster.x) - oldX,
        static_cast<int>(monster.y) - oldY);
}

static bool moveMediumSpiderStep(
    Entity* monster,
    Entity* target,
    bool retreat)
{
    if (monster == nullptr || target == nullptr)
        return false;

    const int currentDistance = footprintDistanceAt(
        *monster, monster->x, monster->y,
        *target, target->x, target->y);
    const Direction reverseDirection = static_cast<Direction>(
        (static_cast<uint8_t>(monster->idleDirection) + 4) % 8);
    int bestScore = -32768;
    int bestX = monster->x;
    int bestY = monster->y;

    for (uint8_t direction = 0; direction < 8; direction++)
    {
        const int candidateX = monster->x + pathDirections[direction][0];
        const int candidateY = monster->y + pathDirections[direction][1];
        if (!canTakePathStep(
                monster, monster->x, monster->y, candidateX, candidateY) ||
            !canAffordMovementCost(*monster, candidateX, candidateY))
        {
            continue;
        }

        const int candidateDistance = footprintDistanceAt(
            *monster, candidateX, candidateY,
            *target, target->x, target->y);
        if (retreat && candidateDistance <= currentDistance)
            continue;
        if (!retreat && candidateDistance < 2)
            continue;

        const bool diagonal = pathDirections[direction][0] != 0 &&
                              pathDirections[direction][1] != 0;
        const Direction candidateDirection = directionFromStep(
            pathDirections[direction][0], pathDirections[direction][1]);
        int score = retreat
            ? candidateDistance * 16
            : (candidateDistance == currentDistance ? 24 : 12) -
              abs(candidateDistance - currentDistance) * 4;
        if (diagonal)
            score += 4;
        if (candidateDirection == reverseDirection)
            score -= 12;
        score += static_cast<int>(random(4));

        if (score > bestScore)
        {
            bestScore = score;
            bestX = candidateX;
            bestY = candidateY;
        }
    }

    if (bestScore == -32768)
        return false;

    const int oldX = monster->x;
    const int oldY = monster->y;
    if (!moveMonsterTo(monster, bestX, bestY))
        return false;

    rememberMonsterStep(*monster, oldX, oldY);
    monster->turn.moveActionUsed = true;
    return true;
}

static bool moveMediumSpider(Entity* monster)
{
    Entity* target = chooseTarget(monster);
    if (monster == nullptr || target == nullptr)
        return false;

    if (isMonsterSkirmishRetreating(monster->turn))
    {
        if (!moveMediumSpiderStep(monster, target, true))
        {
            monster->turn.monsterRuntimeFlags &= static_cast<uint8_t>(
                ~(MONSTER_SKIRMISH_RETREAT |
                  MONSTER_SKIRMISH_REPOSITION));
            return false;
        }

        if (footprintDistanceAt(
                *monster, monster->x, monster->y,
                *target, target->x, target->y) >= 3)
        {
            monster->turn.monsterRuntimeFlags = static_cast<uint8_t>(
                (monster->turn.monsterRuntimeFlags &
                 ~MONSTER_SKIRMISH_RETREAT) |
                MONSTER_SKIRMISH_REPOSITION);
        }
        return true;
    }

    if (isMonsterSkirmishRepositioning(monster->turn))
    {
        monster->turn.monsterRuntimeFlags &=
            static_cast<uint8_t>(~MONSTER_SKIRMISH_REPOSITION);
        return moveMediumSpiderStep(monster, target, false);
    }

    if (isAdjacent(monster, target))
        return false;

    int nextX = monster->x;
    int nextY = monster->y;
    const uint8_t offset = static_cast<uint8_t>(random(8));
    const int8_t avoidedDirection = static_cast<int8_t>(
        pathDirectionIndex(static_cast<Direction>(
            (static_cast<uint8_t>(monster->idleDirection) + 4) % 8)));
    bool foundPath = findMeleePathStep(
        monster, target, nextX, nextY, offset, avoidedDirection);
    if (!foundPath)
        foundPath = findMeleePathStep(monster, target, nextX, nextY, offset);
    if (!foundPath)
        return false;

    const int oldX = monster->x;
    const int oldY = monster->y;
    if (!moveMonsterTo(monster, nextX, nextY))
        return false;

    rememberMonsterStep(*monster, oldX, oldY);
    monster->turn.moveActionUsed = true;
    if (monster->turn.movementRemaining == 0 &&
        !canMonsterReachTarget(*monster, *target))
    {
        tryBeginDoubleMove(
            monster->turn, getEffectiveSpeed(monster->character));
    }
    return true;
}

static bool isControlSpellcaster(const Entity* monster)
{
    return getMonsterScript(monster) == SCRIPT_CONTROL_SPELLCASTER;
}

static bool hasEligibleBattleCryRecipient(const Entity& chieftain)
{
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    for (uint8_t i = 0; entities != nullptr && i < entityCount; i++)
    {
        if (isBattleCryEligibleRecipient(chieftain, entities[i]))
            return true;
    }
    return false;
}

static bool tryBattleCry(Entity* chieftain)
{
    if (chieftain == nullptr ||
        !monsterDefinitionHasBattleCry(chieftain->monster) ||
        !canCharacterAct(chieftain->character))
        return false;

    const bool hasRecipient = hasEligibleBattleCryRecipient(*chieftain);
    if (!shouldUseBattleCry(*chieftain, hasRecipient) ||
        !isBattleCryEligibleRecipient(*chieftain, *chieftain) ||
        !applyBattleCryCondition(*chieftain, *chieftain))
    {
        return false;
    }

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    for (uint8_t i = 0; entities != nullptr && i < entityCount; i++)
    {
        Entity& recipient = entities[i];
        if (&recipient != chieftain &&
            isBattleCryEligibleRecipient(*chieftain, recipient))
        {
            applyBattleCryCondition(*chieftain, recipient);
        }
    }

    chieftain->turn.oncePerCombatAbilityUsed = true;
    chieftain->turn.standardActionUsed = true;
    char message[64];
    snprintf(message, sizeof(message), "%s lets out a battle cry!",
             chieftain->monster->name);
    setGameMessage(message);
    playSound(SoundEffect::GOBLIN_ALERT);
    triggerEntityActionPose(*chieftain);
    markEntityFootprintDirty(*chieftain);
    return true;
}

static bool isControlTargetImpaired(const Entity& target)
{
    return hasCondition(target.character, CONDITION_PRONE) ||
           hasCondition(target.character, CONDITION_STUNNED) ||
           hasCondition(target.character, CONDITION_BLINDED);
}

static const Ability* getControlAbility(
    const Entity* monster,
    AbilityID abilityID)
{
    if (monster == nullptr || monster->monster == nullptr ||
        !monsterHasSpecialAbility(*monster->monster, abilityID) ||
        !isAbilitySupported(abilityID))
    {
        return nullptr;
    }

    return getAbility(abilityID);
}

static bool findControlColorSprayDirection(
    const Entity& monster,
    const Entity& target,
    Direction& direction)
{
    const Ability* ability = getControlAbility(&monster, ABILITY_COLOR_SPRAY);

    if (ability == nullptr ||
        !hasLineOfSightBetweenFootprintsAt(monster, monster.x, monster.y, target))
    {
        return false;
    }

    const Direction directions[] = { DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST };

    for (Direction candidate : directions)
    {
        for (uint8_t y = target.y;
             y < target.y + getEntityTileHeight(target);
             y++)
        {
            for (uint8_t x = target.x;
                 x < target.x + getEntityTileWidth(target);
                 x++)
            {
                if (isTileInDirectionalAbilityArea(
                        monster, ability->id, candidate, x, y))
                {
                    direction = candidate;
                    return true;
                }
            }
        }
    }

    return false;
}

static AbilityResult getControlGreaseValidation(
    const Entity& monster,
    const Entity& target)
{
    const Ability* ability = getControlAbility(&monster, ABILITY_GREASE);
    if (!shouldPlaceControlMapEffectAtTarget(
            hasMapEffectAt(MAP_EFFECT_GREASE, target.x, target.y)))
        return ABILITY_RESULT_INVALID_TARGET;
    return ability != nullptr
        ? validateAbilityAt(monster, target.x, target.y, ability->id)
        : ABILITY_RESULT_UNSUPPORTED;
}

static AbilityResult getControlTargetAbilityValidation(
    const Entity& monster,
    const Entity& target,
    AbilityID abilityID)
{
    const Ability* ability = getControlAbility(&monster, abilityID);
    return ability != nullptr
        ? validateAbility(monster, &target, ability->id)
        : ABILITY_RESULT_UNSUPPORTED;
}

static bool canControlCastGrease(const Entity& monster, const Entity& target)
{
    AbilityResult result = getControlGreaseValidation(monster, target);
    return result == ABILITY_RESULT_SUCCESS ||
           result == ABILITY_RESULT_NOT_ENOUGH_MP;
}

static bool hasControlPotion(const Entity& monster, ItemID item);

static bool canControlPrepareAbility(
    const Entity& monster,
    const Ability* ability)
{
    return ability != nullptr &&
           (monster.character.magic.currentMP >= ability->mpCost ||
            hasControlPotion(monster, ITEM_MANA_POTION));
}

static bool hasControlSpellPlan(const Entity& monster, const Entity& target)
{
    const bool targetImpaired = isControlTargetImpaired(target);
    Direction direction = DIR_NORTH;
    const Ability* colorSpray = getControlAbility(
        &monster, ABILITY_COLOR_SPRAY);

    if (!targetImpaired &&
        findControlColorSprayDirection(monster, target, direction) &&
        canControlPrepareAbility(monster, colorSpray))
    {
        return true;
    }

    const Ability* grease = getControlAbility(&monster, ABILITY_GREASE);
    if (!targetImpaired && canControlCastGrease(monster, target) &&
        canControlPrepareAbility(monster, grease))
    {
        return true;
    }

    const Ability* magicMissile = getControlAbility(
        &monster, ABILITY_MAGIC_MISSILE);
    const AbilityResult magicMissileResult = getControlTargetAbilityValidation(
        monster, target, ABILITY_MAGIC_MISSILE);
    return (magicMissileResult == ABILITY_RESULT_SUCCESS ||
            magicMissileResult == ABILITY_RESULT_NOT_ENOUGH_MP) &&
           canControlPrepareAbility(monster, magicMissile);
}

static bool hasControlPotion(const Entity& monster, ItemID item)
{
    return hasItem(monster.character, item);
}

static bool isControlCasterLowHealth(const Entity& monster)
{
    const HealthData& health = monster.character.health;
    return health.maxHP > 0 &&
           health.currentHP * 100 <=
               static_cast<int>(health.maxHP) * CONTROL_CASTER_LOW_HP_PERCENT;
}

static void presentMonsterPotionUse(Entity& monster, const char* message)
{
    monster.turn.standardActionUsed = true;
    setGameMessage(message);
    playSound(SoundEffect::POTION);
    markEntityFootprintDirty(monster);
}

static bool useControlHealingPotion(Entity& monster)
{
    int restored = 0;

    if (!useCureLightWoundsPotion(monster.character, restored))
        return false;

    char message[48];
    snprintf(message, sizeof(message), "%s drinks a potion (+%d HP).",
             getEntityName(&monster), restored);
    presentMonsterPotionUse(monster, message);
    return true;
}

static bool useControlManaPotion(Entity& monster)
{
    int restored = 0;
    ManaPotionUseResult result = useManaPotion(
        monster.character, makeItemInstance(ITEM_MANA_POTION), restored);

    if (result != MANA_POTION_USE_SUCCESS)
        return false;

    char message[48];
    snprintf(message, sizeof(message), "%s drinks a mana potion (+%d MP).",
             getEntityName(&monster), restored);
    presentMonsterPotionUse(monster, message);
    return true;
}

static bool tryControlColorSpray(Entity& monster, Entity& target)
{
    const Ability* ability = getControlAbility(&monster, ABILITY_COLOR_SPRAY);
    Direction direction = DIR_NORTH;

    if (ability == nullptr ||
        monster.character.magic.currentMP < ability->mpCost ||
        !findControlColorSprayDirection(monster, target, direction))
    {
        return false;
    }

    AbilityResolution resolution = resolveAbilityInDirection(
        monster, direction, ability->id);

    if (resolution.result != ABILITY_RESULT_SUCCESS)
        return false;

    presentDirectionalAbilityResolution(monster, ability->id, resolution);
    return true;
}

static bool tryControlGrease(Entity& monster, Entity& target)
{
    const Ability* ability = getControlAbility(&monster, ABILITY_GREASE);

    if (ability == nullptr ||
        monster.character.magic.currentMP < ability->mpCost ||
        getControlGreaseValidation(monster, target) != ABILITY_RESULT_SUCCESS)
    {
        return false;
    }

    AbilityResolution resolution = resolveAbilityAt(
        monster, target.x, target.y, ability->id);

    if (resolution.result != ABILITY_RESULT_SUCCESS)
        return false;

    presentGroundAbilityResolution(monster, ability->id, resolution);
    return true;
}

static bool tryControlTargetAbility(
    Entity& monster,
    Entity& target,
    AbilityID abilityID)
{
    const Ability* ability = getControlAbility(&monster, abilityID);
    if (ability == nullptr ||
        monster.character.magic.currentMP < ability->mpCost ||
        getControlTargetAbilityValidation(monster, target, abilityID) !=
            ABILITY_RESULT_SUCCESS)
    {
        return false;
    }

    AbilityResolution resolution = resolveAbility(
        monster, &target, abilityID);
    if (resolution.result != ABILITY_RESULT_SUCCESS)
        return false;

    presentAbilityResolution(monster, target, abilityID, resolution);
    return true;
}

static bool moveControlCasterToSpellDistance(Entity* monster)
{
    Entity* target = chooseTarget(monster);

    if (monster == nullptr || target == nullptr)
        return false;

    int nextX = monster->x;
    int nextY = monster->y;

    return findRangedPathStep(
               monster, target, CONTROL_CASTER_PREFERRED_DISTANCE,
               nextX, nextY) &&
           moveMonsterTo(monster, nextX, nextY);
}

static bool isControlCasterReadyForAction(Entity* monster)
{
    Entity* target = chooseTarget(monster);

    if (monster == nullptr || target == nullptr)
        return true;

    const bool hasSpellPlan = hasControlSpellPlan(*monster, *target);
    return isAdjacent(monster, target) ? !hasSpellPlan : hasSpellPlan;
}
}

bool diagnoseMonsterMeleePath(Entity* monster,Entity* target)
{
    if (!monster || !target) return false;
    if (canMonsterReachTarget(*monster,*target)) return true;
    int x=0,y=0;
    return findMeleePathStep(monster,target,x,y);
}

void runMonsterScript(Entity* monster)
{
    if (tryMonsterEscapeWeb(monster))
        return;

    if (monster == nullptr || monster->monster == nullptr ||
        !monster->active || !canCharacterAct(monster->character))
        return;

    Entity* rushTarget = chooseTarget(monster);
    if (rushTarget && prefersBullRush(*monster, *rushTarget)) {
        const auto result = resolveAbility(*monster, rushTarget, ABILITY_BULL_RUSH);
        if (result.result == ABILITY_RESULT_SUCCESS) {
            presentAbilityResolution(*monster, *rushTarget, ABILITY_BULL_RUSH, result);
            return;
        }
    }
    switch (monster->monster->script)
    {
        case SCRIPT_RANGED:
            runRangedScript(monster);
            break;

        case SCRIPT_COWARD:
            runCowardScript(monster);
            break;

        case SCRIPT_GUARD:
            runGuardScript(monster);
            break;

        case SCRIPT_SPELLCASTER:
            runSpellcasterScript(monster);
            break;

        case SCRIPT_CONTROL_SPELLCASTER:
            runControlSpellcasterScript(monster);
            break;

        case SCRIPT_SKIRMISHER:
            runSkirmisherScript(monster);
            break;

        case SCRIPT_MELEE:
        default:
            runMeleeScript(monster);
            break;
    }
}

void runMeleeScript(Entity* monster)
{
    if (tryBattleCry(monster))
        return;

    Entity* target = chooseTarget(monster);
    if (monster != nullptr && target != nullptr &&
        (monster->monsterID == MONSTER_MANTICORE ||
         monster->monsterID == MONSTER_TARRASQUE) &&
        (monster->monsterID != MONSTER_TARRASQUE ||
         getEntityGridDistance(*monster,*target) > 4) &&
        canManticoreSpikeTarget(*monster,*target)) {
        const uint8_t count = beginManticoreVolley(*monster,*target);
        if (count > 0) {
            combat.manticoreVolleyActive = true;
            combat.manticoreVolleyCount = count;
            combat.manticoreVolleyIndex = 0;
            combat.manticoreVolleyStepAt = millis();
            combat.manticoreVolleyTarget = target;
            setGameMessage(monster->monsterID == MONSTER_TARRASQUE
                ? "Tarrasque uses Spines!"
                : "Manticore uses Tail Spike Volley!");
            return;
        }
    }
    const Ability* web = getAbility(ABILITY_WEB);

    int webTargetX = 0;
    int webTargetY = 0;
    if (monster != nullptr && target != nullptr && web != nullptr &&
        canMonsterUseWeb(monster->turn) &&
        monster->character.magic.currentMP >= web->mpCost &&
        findUsefulMonsterWebTarget(
            *monster, *target, webTargetX, webTargetY))
    {
        AbilityResolution resolution = resolveAbilityAt(
            *monster, webTargetX, webTargetY, web->id);
        if (resolution.result == ABILITY_RESULT_SUCCESS)
        {
            commitMonsterWebCooldown(monster->turn);
            presentGroundAbilityResolution(*monster, web->id, resolution);
            return;
        }
    }

    performStandardAction(monster);
}

void runSkirmisherScript(Entity* monster)
{
    performStandardAction(monster);
}

bool findUsefulMonsterWebTarget(
    const Entity& monster,
    const Entity& target,
    int& targetX,
    int& targetY)
{
    if (monster.monster == nullptr ||
        monster.monster->webCastPriority == 0 ||
        !canMonsterUseWeb(monster.turn) ||
        !monsterHasSpecialAbility(*monster.monster, ABILITY_WEB) ||
        !isImmuneToWeb(monster))
    {
        return false;
    }

    const Ability* web = getAbility(ABILITY_WEB);
    if (web == nullptr)
        return false;

    if (monster.monster->webCastPriority == 1)
    {
        targetX = target.x;
        targetY = target.y;
        return shouldUseWebCoverage(
                   monster.monster->webCastPriority,
                   hasMapEffectAt(MAP_EFFECT_WEB, targetX, targetY),
                   countNewWebTilesAt(targetX, targetY),
                   false) &&
            validateAbilityAt(monster, targetX, targetY, web->id) ==
                ABILITY_RESULT_SUCCESS;
    }

    // A grappled adjacent victim is a better bite opportunity. Otherwise the
    // Queen considers distinct centers around the victim and chooses the one
    // that adds the most new battlefield coverage.
    if (isAdjacent(&monster, &target) &&
        hasCondition(target.character, CONDITION_GRAPPLED))
    {
        return false;
    }

    static const int8_t offsets[][2] =
    {
        { 0, 0 }, { 0,-2 }, { 2, 0 }, { 0, 2 }, {-2, 0 },
        { 2,-2 }, { 2, 2 }, {-2, 2 }, {-2,-2 }
    };
    uint8_t bestCoverage = 0;
    for (const auto& offset : offsets)
    {
        const int candidateX = target.x + offset[0];
        const int candidateY = target.y + offset[1];
        const uint8_t coverage = countNewWebTilesAt(
            candidateX, candidateY);
        if (!shouldUseWebCoverage(
                monster.monster->webCastPriority,
                hasMapEffectAt(MAP_EFFECT_WEB, target.x, target.y),
                coverage,
                false) ||
            coverage <= bestCoverage ||
            validateAbilityAt(monster, candidateX, candidateY, web->id) !=
                ABILITY_RESULT_SUCCESS)
        {
            continue;
        }

        bestCoverage = coverage;
        targetX = candidateX;
        targetY = candidateY;
    }
    return bestCoverage > 0;
}

void runRangedScript(Entity* monster)
{
    performRangedAttack(monster);
}

void runCowardScript(Entity* monster)
{
    performStandardAction(monster);
}

void runGuardScript(Entity* monster)
{
    performStandardAction(monster);
}

void runSpellcasterScript(Entity* monster)
{
    if (monster == nullptr || monster->monster == nullptr ||
        monster->turn.standardActionUsed)
    {
        return;
    }

    Entity* enemy = chooseTarget(monster);

    if (enemy == nullptr)
        return;

    if (monster->monsterID == MONSTER_DRIDER ||
        monster->monsterID == MONSTER_GOBLIN_SHAMAN ||
        monster->monsterID == MONSTER_GOBLIN_SORCERER ||
        monster->monsterID == MONSTER_GOBLIN_ARCHMAGE ||
        monster->monsterID == MONSTER_VAMPIRE ||
        monster->monsterID == MONSTER_MUMMY_LORD ||
        monster->monsterID == MONSTER_DEATH_KNIGHT ||
        monster->monsterID == MONSTER_LICH ||
        monster->monsterID == MONSTER_ANCIENT_LICH)
    {
        auto cast = [&](Entity* target, AbilityID id) {
            const Ability* spell = getAbility(id);
            if (spell == nullptr || !isAbilitySupported(id) ||
                !monsterHasSpecialAbility(*monster->monster, id) ||
                monster->character.magic.currentMP < spell->mpCost ||
                validateAbility(*monster, target, id) != ABILITY_RESULT_SUCCESS)
                return false;
            AbilityResolution result = resolveAbility(*monster, target, id);
            if (result.result != ABILITY_RESULT_SUCCESS) return false;
            monster->turn.standardActionUsed = true;
            presentAbilityResolution(*monster, *target, id, result);
            return true;
        };
        uint8_t count = 0;
        Entity* actors = getActiveMapEntities(count);
        if (monster->monsterID == MONSTER_DRIDER) {
            if (!hasCondition(monster->character,CONDITION_MAGE_ARMOR) &&
                cast(monster,ABILITY_MAGE_ARMOR)) return;
            const Ability* web = getAbility(ABILITY_WEB);
            int webX = 0, webY = 0;
            if (web != nullptr &&
                !hasCondition(monster->character,
                    CONDITION_DRIDER_WEB_COOLDOWN) &&
                canMonsterUseWeb(monster->turn) &&
                monster->character.magic.currentMP >= web->mpCost &&
                getEntityGridDistance(*monster,*enemy) >= 2 &&
                findUsefulMonsterWebTarget(*monster,*enemy,webX,webY)) {
                const AbilityResolution result = resolveAbilityAt(
                    *monster,webX,webY,ABILITY_WEB);
                if (result.result == ABILITY_RESULT_SUCCESS) {
                    monster->turn.standardActionUsed=true;
                    addCondition(monster->character,
                        CONDITION_DRIDER_WEB_COOLDOWN,0,4);
                    presentGroundAbilityResolution(*monster,ABILITY_WEB,result);
                    return;
                }
            }
            if (!hasCondition(enemy->character,CONDITION_SLOWED) &&
                cast(enemy,ABILITY_SLOW)) return;
            const Ability* lightning = getAbility(ABILITY_LIGHTNING_BOLT);
            if (lightning != nullptr && monster->character.magic.currentMP >=
                    lightning->mpCost && validateDirectionalAbility(*monster,
                    ABILITY_LIGHTNING_BOLT) == ABILITY_RESULT_SUCCESS) {
                for (int direction=DIR_NORTH; direction<=DIR_NORTHWEST;
                     ++direction) {
                    bool hitsPlayer=false, hitsAlly=false;
                    for (uint8_t i=0; actors != nullptr && i<count; ++i) {
                        Entity& actor=actors[i];
                        if (!actor.active || actor.character.state!=STATE_ALIVE ||
                            &actor==monster || !isEntityInSpatialAbilityArea(
                                *monster,actor,ABILITY_LIGHTNING_BOLT,0,0,
                                static_cast<Direction>(direction))) continue;
                        if (actor.character.team==TEAM_PLAYER) hitsPlayer=true;
                        else if (actor.character.team==TEAM_MONSTER)
                            hitsAlly=true;
                    }
                    if (hitsPlayer && !hitsAlly) {
                        const AbilityResolution result =
                            resolveAbilityInDirection(*monster,
                                static_cast<Direction>(direction),
                                ABILITY_LIGHTNING_BOLT);
                        if (result.result == ABILITY_RESULT_SUCCESS) {
                            monster->turn.standardActionUsed=true;
                            setGameMessage("Drider casts Lightning Bolt!");
                            presentDirectionalAbilityResolution(*monster,
                                ABILITY_LIGHTNING_BOLT,result);
                            return;
                        }
                    }
                }
            }
            if (cast(enemy,ABILITY_MAGIC_MISSILE)) return;
            if (getEntityGridDistance(*monster,*enemy)>=2 &&
                canPerformRangedAttack(monster,enemy)) {
                performRangedAttack(monster);
                return;
            }
            performStandardAction(monster);
            return;
        }
        if (monster->monsterID == MONSTER_VAMPIRE) {
            if (monster->character.health.currentHP * 2 <
                    monster->character.health.maxHP &&
                cast(monster, ABILITY_INFLICT_MODERATE_WOUNDS)) return;
            if (!hasCondition(enemy->character, CONDITION_BANE) &&
                cast(enemy, ABILITY_BANE)) return;
            if (!hasCondition(enemy->character, CONDITION_ENFEEBLED) &&
                cast(enemy, ABILITY_RAY_OF_ENFEEBLEMENT)) return;
            if (!hasCondition(enemy->character, CONDITION_SLOWED) &&
                cast(enemy, ABILITY_SLOW)) return;
            if (cast(enemy, ABILITY_INFLICT_MODERATE_WOUNDS)) return;
            performStandardAction(monster);
            return;
        }
        if (monster->monsterID == MONSTER_MUMMY_LORD) {
            Entity* wounded = nullptr;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                Entity& ally = actors[i];
                if (!ally.active || ally.character.team != TEAM_MONSTER ||
                    ally.character.state != STATE_ALIVE ||
                    !isUndeadCreature(ally) ||
                    ally.character.health.currentHP * 2 >=
                        ally.character.health.maxHP) continue;
                if (wounded == nullptr ||
                    ally.character.health.currentHP *
                        wounded->character.health.maxHP <
                    wounded->character.health.currentHP *
                        ally.character.health.maxHP) wounded = &ally;
            }
            if (wounded != nullptr &&
                cast(wounded, ABILITY_INFLICT_SERIOUS_WOUNDS)) return;
            if (!hasCondition(monster->character, CONDITION_DIVINE_FAVOR) &&
                cast(monster, ABILITY_DIVINE_FAVOR)) return;
            if (!hasCondition(enemy->character, CONDITION_BANE) &&
                cast(enemy, ABILITY_BANE)) return;
            bool allyNearby = false;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i)
                if (actors[i].active && actors[i].character.team == TEAM_MONSTER &&
                    abs(actors[i].x - enemy->x) <= 1 &&
                    abs(actors[i].y - enemy->y) <= 1)
                    allyNearby = true;
            const Ability* burst = getAbility(ABILITY_SOUND_BURST);
            if (!allyNearby && burst != nullptr &&
                monster->character.magic.currentMP >= burst->mpCost &&
                validateAbilityAt(*monster, enemy->x, enemy->y,
                    ABILITY_SOUND_BURST) == ABILITY_RESULT_SUCCESS) {
                AbilityResolution result = resolveAbilityAt(*monster,
                    enemy->x, enemy->y, ABILITY_SOUND_BURST);
                if (result.result == ABILITY_RESULT_SUCCESS) {
                    monster->turn.standardActionUsed = true;
                    presentAbilityResolution(*monster, *enemy,
                        ABILITY_SOUND_BURST, result);
                    return;
                }
            }
            if (cast(enemy, ABILITY_INFLICT_SERIOUS_WOUNDS)) return;
            performStandardAction(monster);
            return;
        }
        if (monster->monsterID == MONSTER_DEATH_KNIGHT) {
            if (!hasCondition(monster->character, CONDITION_DIVINE_FAVOR) &&
                cast(monster, ABILITY_DIVINE_FAVOR)) return;
            if (monster->character.health.currentHP * 2 <
                    monster->character.health.maxHP &&
                cast(monster, ABILITY_INFLICT_SERIOUS_WOUNDS)) return;
            if (getEntityGridDistance(*monster, *enemy) > 1 &&
                !hasCondition(enemy->character, CONDITION_BANE) &&
                cast(enemy, ABILITY_BANE)) return;
            bool allyNearby = false;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i)
                if (actors[i].active && actors[i].character.team == TEAM_MONSTER &&
                    abs(actors[i].x - enemy->x) <= 1 &&
                    abs(actors[i].y - enemy->y) <= 1)
                    allyNearby = true;
            if (!allyNearby && getEntityGridDistance(*monster,*enemy) > 1 &&
                validateAbilityAt(*monster,enemy->x,enemy->y,
                    ABILITY_SOUND_BURST) == ABILITY_RESULT_SUCCESS) {
                const AbilityResolution result = resolveAbilityAt(*monster,
                    enemy->x,enemy->y,ABILITY_SOUND_BURST);
                if (result.result == ABILITY_RESULT_SUCCESS) {
                    monster->turn.standardActionUsed = true;
                    presentAbilityResolution(*monster,*enemy,
                        ABILITY_SOUND_BURST,result);
                    return;
                }
            }
            performStandardAction(monster);
            return;
        }
        if (monster->monsterID == MONSTER_GOBLIN_SHAMAN)
        {
            Entity* wounded = nullptr;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i)
            {
                Entity& ally = actors[i];
                if (!ally.active || ally.character.team != TEAM_MONSTER ||
                    ally.character.state != STATE_ALIVE ||
                    ally.character.health.maxHP <= 0 ||
                    ally.character.health.currentHP * 2 >=
                        ally.character.health.maxHP) continue;
                if (wounded == nullptr ||
                    ally.character.health.currentHP *
                        wounded->character.health.maxHP <
                    wounded->character.health.currentHP *
                        ally.character.health.maxHP) wounded = &ally;
            }
            if (wounded != nullptr && cast(wounded, ABILITY_CURE_LIGHT_WOUNDS))
                return;
            unsigned unblessed = 0;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i)
                if (actors[i].active && actors[i].character.team == TEAM_MONSTER &&
                    actors[i].character.state == STATE_ALIVE &&
                    getConditionAttackModifier(actors[i].character) == 0)
                    ++unblessed;
            if (unblessed >= 2 && cast(monster, ABILITY_BLESS)) return;
            if (!hasCondition(enemy->character, CONDITION_BANE) &&
                cast(enemy, ABILITY_BANE)) return;
            const Ability* burst = getAbility(ABILITY_SOUND_BURST);
            if (burst != nullptr &&
                monster->character.magic.currentMP >= burst->mpCost &&
                validateAbilityAt(*monster, enemy->x, enemy->y,
                    ABILITY_SOUND_BURST) == ABILITY_RESULT_SUCCESS)
            {
                AbilityResolution result = resolveAbilityAt(*monster,
                    enemy->x, enemy->y, ABILITY_SOUND_BURST);
                if (result.result == ABILITY_RESULT_SUCCESS)
                {
                    monster->turn.standardActionUsed = true;
                    presentAbilityResolution(*monster, *enemy,
                        ABILITY_SOUND_BURST, result);
                    return;
                }
            }
        }
        else
        {
            if (monster->monsterID != MONSTER_ANCIENT_LICH &&
                !hasCondition(monster->character, CONDITION_MAGE_ARMOR) &&
                cast(monster, ABILITY_MAGE_ARMOR)) return;
            if (monster->monsterID == MONSTER_GOBLIN_ARCHMAGE ||
                monster->monsterID == MONSTER_ANCIENT_LICH)
            {
                Entity* hasteTarget = nullptr;
                for (uint8_t i = 0; actors != nullptr && i < count; ++i)
                {
                    Entity& ally = actors[i];
                    if (!ally.active || ally.monster == nullptr ||
                        ally.character.team != TEAM_MONSTER ||
                        ally.character.state != STATE_ALIVE ||
                        hasCondition(ally.character, CONDITION_HASTED) ||
                        &ally == monster) continue;
                    if (hasteTarget == nullptr ||
                        getMonsterVariantBAB(*ally.monster,
                            ally.monsterVariant) >
                        getMonsterVariantBAB(*hasteTarget->monster,
                            hasteTarget->monsterVariant))
                        hasteTarget = &ally;
                }
                if (hasteTarget != nullptr &&
                    cast(hasteTarget, ABILITY_HASTE)) return;
            }
            if (monster->monsterID == MONSTER_ANCIENT_LICH) {
                Entity* wounded = nullptr;
                for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                    Entity& ally = actors[i];
                    if (!ally.active || ally.character.team != TEAM_MONSTER ||
                        ally.character.state != STATE_ALIVE ||
                        !isUndeadCreature(ally) ||
                        ally.character.health.currentHP * 2 >=
                            ally.character.health.maxHP) continue;
                    if (wounded == nullptr ||
                        ally.character.health.currentHP *
                            wounded->character.health.maxHP <
                        wounded->character.health.currentHP *
                            ally.character.health.maxHP) wounded = &ally;
                }
                if (wounded != nullptr &&
                    cast(wounded, ABILITY_INFLICT_SERIOUS_WOUNDS)) return;
            }
            unsigned players = 0;
            bool allyNearby = false;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i)
            {
                Entity& actor = actors[i];
                if (!actor.active || actor.character.state != STATE_ALIVE)
                    continue;
                const int dx = abs(actor.x - enemy->x);
                const int dy = abs(actor.y - enemy->y);
                if (dx <= 1 && dy <= 1)
                {
                    if (actor.character.team == TEAM_PLAYER) ++players;
                    if (actor.character.team == TEAM_MONSTER) allyNearby = true;
                }
            }
            if (players >= 2 && !allyNearby)
            {
                const Ability* fireball = getAbility(ABILITY_FIREBALL);
                if (fireball != nullptr &&
                    monster->character.magic.currentMP >= fireball->mpCost &&
                    validateAbilityAt(*monster, enemy->x, enemy->y,
                        ABILITY_FIREBALL) == ABILITY_RESULT_SUCCESS)
                {
                    AbilityResolution result = resolveAbilityAt(*monster,
                        enemy->x, enemy->y, ABILITY_FIREBALL);
                    if (result.result == ABILITY_RESULT_SUCCESS)
                    {
                        monster->turn.standardActionUsed = true;
                        presentAbilityResolution(*monster, *enemy,
                            ABILITY_FIREBALL, result);
                        return;
                    }
                }
            }
            if (monster->monsterID == MONSTER_GOBLIN_ARCHMAGE ||
                monster->monsterID == MONSTER_LICH ||
                monster->monsterID == MONSTER_ANCIENT_LICH)
            {
                const Ability* lightning = getAbility(ABILITY_LIGHTNING_BOLT);
                if (lightning != nullptr &&
                    monster->character.magic.currentMP >= lightning->mpCost &&
                    validateDirectionalAbility(*monster,
                        ABILITY_LIGHTNING_BOLT) == ABILITY_RESULT_SUCCESS)
                {
                    Direction bestDirection = DIR_NORTH;
                    unsigned bestPlayers = 0;
                    for (int direction = DIR_NORTH;
                         direction <= DIR_NORTHWEST;
                         ++direction)
                    {
                        unsigned hitPlayers = 0;
                        bool allyHit = false;
                        for (uint8_t i = 0; actors != nullptr && i < count; ++i)
                        {
                            Entity& actor = actors[i];
                            if (!actor.active || actor.character.state !=
                                STATE_ALIVE || &actor == monster ||
                                !isEntityInSpatialAbilityArea(*monster, actor,
                                    ABILITY_LIGHTNING_BOLT, 0, 0,
                                    static_cast<Direction>(direction))) continue;
                            if (actor.character.team == TEAM_PLAYER)
                                ++hitPlayers;
                            else if (actor.character.team == TEAM_MONSTER)
                                allyHit = true;
                        }
                        if (!allyHit && hitPlayers > bestPlayers)
                        {
                            bestDirection = static_cast<Direction>(direction);
                            bestPlayers = hitPlayers;
                        }
                    }
                    if (bestPlayers > 0)
                    {
                        AbilityResolution result = resolveAbilityInDirection(
                            *monster, bestDirection, ABILITY_LIGHTNING_BOLT);
                        if (result.result == ABILITY_RESULT_SUCCESS)
                        {
                            monster->turn.standardActionUsed = true;
                            presentDirectionalAbilityResolution(*monster,
                                ABILITY_LIGHTNING_BOLT, result);
                            return;
                        }
                    }
                }
            }
            if (monster->monsterID == MONSTER_LICH &&
                !hasCondition(enemy->character, CONDITION_SLOWED) &&
                cast(enemy, ABILITY_SLOW)) return;
            if (monster->monsterID == MONSTER_ANCIENT_LICH) {
                if (cast(enemy, ABILITY_INFLICT_SERIOUS_WOUNDS)) return;
            }
            if (cast(enemy, ABILITY_SCORCHING_RAY) ||
                cast(enemy, ABILITY_MAGIC_MISSILE)) return;
        }
        performStandardAction(monster);
        return;
    }

    const Ability* ability = getValidMonsterAbility(monster, enemy);

    if (ability != nullptr)
    {
        Entity* target = getMonsterAbilityTarget(
            monster, enemy, *ability);
        AbilityResolution resolution = resolveAbility(
            *monster, target, ability->id);

        if (resolution.result == ABILITY_RESULT_SUCCESS)
        {
            presentAbilityResolution(
                *monster, *target, ability->id, resolution);
            return;
        }
    }

    // With no legal supported spell, retain the existing adjacent melee
    // action as the deliberately simple first-version fallback.
    performStandardAction(monster);
}

void runControlSpellcasterScript(Entity* monster)
{
    if (monster == nullptr || monster->monster == nullptr ||
        monster->turn.standardActionUsed)
    {
        return;
    }

    Entity* target = chooseTarget(monster);

    if (target == nullptr)
        return;

    // Priority 1: stay alive. A potion is a normal standard action and is
    // removed from this individual monster's normal inventory on success.
    if (isControlCasterLowHealth(*monster) &&
        hasControlPotion(*monster, ITEM_POTION_CURE_LIGHT_WOUNDS) &&
        useControlHealingPotion(*monster))
    {
        return;
    }

    // Avoid spending another control spell on an already-impaired target.
    const bool targetImpaired = isControlTargetImpaired(*target);

    // Priority 3: after the movement phase has tried to retreat, use the
    // short control cone when its exact shared geometry includes the player.
    Direction direction = DIR_NORTH;
    const Ability* colorSpray = getControlAbility(
        monster, ABILITY_COLOR_SPRAY);

    if (!targetImpaired && colorSpray != nullptr &&
        findControlColorSprayDirection(*monster, *target, direction))
    {
        if (monster->character.magic.currentMP < colorSpray->mpCost)
        {
            if (hasControlPotion(*monster, ITEM_MANA_POTION))
                useControlManaPotion(*monster);
            return;
        }

        if (tryControlColorSpray(*monster, *target))
            return;
    }

    // Priority 4: Grease controls a standing target outside the useful cone.
    const Ability* grease = getControlAbility(monster, ABILITY_GREASE);

    if (!targetImpaired && grease != nullptr &&
        canControlCastGrease(*monster, *target))
    {
        if (monster->character.magic.currentMP < grease->mpCost)
        {
            if (hasControlPotion(*monster, ITEM_MANA_POTION))
                useControlManaPotion(*monster);
            return;
        }

        if (tryControlGrease(*monster, *target))
            return;
    }

    // Priority 5: preserve pressure when control is redundant or unavailable.
    const Ability* magicMissile = getControlAbility(
        monster, ABILITY_MAGIC_MISSILE);
    if (magicMissile != nullptr)
    {
        const AbilityResult validation = getControlTargetAbilityValidation(
            *monster, *target, ABILITY_MAGIC_MISSILE);
        if (validation == ABILITY_RESULT_NOT_ENOUGH_MP &&
            hasControlPotion(*monster, ITEM_MANA_POTION))
        {
            useControlManaPotion(*monster);
            return;
        }

        if (tryControlTargetAbility(
                *monster, *target, ABILITY_MAGIC_MISSILE))
        {
            return;
        }
    }

    // If retreat was impossible or spells are unavailable, the normal melee
    // action remains the final fallback and uses the equipped scythe.
    performStandardAction(monster);
}

Entity* chooseTarget(Entity* monster)
{
    (void)monster;

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    return entities != nullptr
        ? getPlayerEntity(entities, entityCount)
        : nullptr;
}

void performStandardAction(Entity* monster)
{
    Entity* target = chooseTarget(monster);

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_ABOLETH) {
        if (tryAbolethIllusions(*monster) == 2) {
            setGameMessage("Aboleth creates two illusory doubles!");
            return;
        }
        const int controlled=tryAbolethDomination(*monster,*target,
            rollDie(20));
        if (controlled >= 0) {
            setGameMessage(controlled > 0
                ? "Aboleth dominates its target!"
                : "The target resists Aboleth domination.");
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_ANCIENT_ABOLETH) {
        if (tryAbolethIllusions(*monster) == 3) {
            setGameMessage("Ancient Aboleth creates three illusions!");
            return;
        }
        const int assault=tryIntellectMentalAssault(*monster,*target,
            rollDie(20),rollDice(5,6));
        if (assault>=0) {
            if (assault>0) triggerEntityHitPose(*target);
            if (target->character.health.currentHP<=0) {
                target->character.health.currentHP=0;
                target->character.state=STATE_UNCONSCIOUS;
                abortCombat();
            }
            setGameMessage("Ancient Aboleth assaults the mind!");
            return;
        }
        const int controlled=tryAbolethDomination(*monster,*target,
            rollDie(20));
        if (controlled>=0) {
            setGameMessage(controlled>0
                ? "Ancient Aboleth dominates its target!"
                : "The target resists Ancient Aboleth domination.");
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_ELDRITCH_HORROR) {
        const int assault=tryIntellectMentalAssault(*monster,*target,
            rollDie(20),rollDice(6,6));
        if (assault>=0) {
            if (assault>0) triggerEntityHitPose(*target);
            if (target->character.health.currentHP<=0) {
                target->character.health.currentHP=0;
                target->character.state=STATE_UNCONSCIOUS;
                abortCombat();
            }
            setGameMessage("Eldritch Horror assaults the mind!");
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        (monster->monsterID == MONSTER_BEHOLDER ||
         monster->monsterID == MONSTER_ELDER_BEHOLDER)) {
        const BeholderRayResult ray=tryBeholderRay(*monster,*target,
            rollDie(20),rollDice(3,6));
        if(ray.cast) {
            if(ray.damage>0) triggerEntityHitPose(*target);
            if(target->character.health.currentHP<=0) {
                target->character.health.currentHP=0;
                target->character.state=STATE_UNCONSCIOUS;
                abortCombat();
            }
            char message[80];
            formatBeholderRayMessage(ray,message,sizeof(message),
                monster->monster->name);
            setGameMessage(message);
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_INTELLECT_DEVOURER) {
        const int assault = tryIntellectMentalAssault(*monster, *target,
            rollDie(20), rollDice(3, 6));
        if (assault >= 0) {
            if (assault > 0) triggerEntityHitPose(*target);
            if (target->character.health.currentHP <= 0) {
                target->character.health.currentHP = 0;
                target->character.state = STATE_UNCONSCIOUS;
                abortCombat();
            }
            setGameMessage("Intellect Devourer assaults the mind!");
            return;
        }
        const int control = tryIntellectMindControl(*monster, *target,
            rollDie(20));
        if (control >= 0) {
            setGameMessage(control > 0
                ? "Intellect Devourer confuses its target!"
                : "The target resists mind control.");
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_CLOAKER) {
        uint8_t count = 0;
        Entity* actors = getActiveMapEntities(count);
        if (tryCloakerMoan(*monster, actors, count) >= 0) {
            setGameMessage("Cloaker emits a terrifying moan!");
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_RUST_MONSTER &&
        !monster->turn.standardActionUsed) {
        EquipmentSlot affected = NUM_EQUIPMENT_SLOTS;
        const CorrosionResult rust = tryRustAntennae(*monster, *target,
            rollDie(20), rollDie(20), &affected);
        if (rust != CORROSION_UNAVAILABLE) {
            const char* slot = affected == SLOT_ARMOR ? "armor" :
                affected == SLOT_SHIELD ? "shield" : "weapon";
            char message[64];
            snprintf(message, sizeof(message),
                rust == CORROSION_APPLIED
                    ? "Rust antennae corrode %s (-1)!" :
                  rust == CORROSION_RESISTED
                    ? "%s resists rust!" : "Rust antennae miss %s!",
                slot);
            setGameMessage(message);
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_BASILISK) {
        const BasiliskGazeResult gaze = tryBasiliskGaze(*monster, *target,
            rollDie(20));
        if (gaze.attempted) {
            setGameMessage(gaze.full ? "Basilisk gaze petrifies its target!" :
                gaze.partial ? "Basilisk gaze starts turning its target to stone!" :
                "The target resists the Basilisk's gaze.");
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        (monster->monsterID == MONSTER_CHIMERA ||
         monster->monsterID == MONSTER_GORGON)) {
        uint8_t count = 0;
        Entity* actors = getActiveMapEntities(count);
        const int direction = selectMonsterBreathDirection(*monster,
            actors, count);
        if (direction >= 0 &&
            beginMonsterBreath(*monster, static_cast<uint8_t>(direction))) {
            const bool fire = monster->monsterID == MONSTER_CHIMERA;
            setGameMessage(fire ? "Chimera uses Fire Breath!" :
                "Gorgon uses Petrifying Breath!");
            const int rolledDamage = fire ?
                rollClassicVariantDamage(*monster, 6, 8) : 0;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                Entity& victim = actors[i];
                const BreathTargetResult result = resolveMonsterBreathTarget(
                    *monster, victim, static_cast<uint8_t>(direction),
                    rollDie(20), rolledDamage);
                if (!result.affected) continue;
                char message[96];
                if (fire) snprintf(message, sizeof(message),
                    "%s takes %d fire damage%s", getEntityName(&victim),
                    result.damage, result.saved ? " (Reflex half)." : ".");
                else snprintf(message, sizeof(message), "%s %s",
                    getEntityName(&victim), result.saved ?
                        "resists petrifying breath." : result.full ?
                        "is fully petrified!" : result.partial ?
                        "is partially petrified!" :
                        "is temporarily immune to petrification.");
                setGameMessage(message);
                if (victim.type == ENTITY_PLAYER &&
                    victim.character.health.currentHP <= 0) {
                    victim.character.health.currentHP = 0;
                    victim.character.state = STATE_UNCONSCIOUS;
                    abortCombat();
                }
            }
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_ANKHEG) {
        const AnkhegSprayResult spray = tryAnkhegAcidSpray(
            *monster, *target, rollDie(20),
            rollClassicVariantDamage(*monster, 2, 6));
        if (spray.attempted) {
            if (spray.damage > 0) triggerEntityHitPose(*target);
            if (target->character.health.currentHP <= 0) {
                target->character.health.currentHP = 0;
                target->character.state = STATE_UNCONSCIOUS;
                abortCombat();
            }
            char message[80];
            snprintf(message, sizeof(message),
                !spray.hit ? "Ankheg's acid spray misses!" :
                "Ankheg sprays acid for %d damage%s",
                spray.damage,
                spray.puddleCreated ? " and leaves a puddle!" : "!");
            setGameMessage(message);
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        monster->monsterID == MONSTER_GIBBERING_MOUTHER &&
        !monster->turn.standardActionUsed) {
        if (getEntityGridDistance(*monster, *target) <= 2 &&
            tryMoutherGround(*monster)) {
            setGameMessage("Mouther churns the ground!");
            return;
        }
        const int acid = tryMoutherAcidSpit(*monster, *target,
            rollDie(20), rollDie(6));
        if (acid >= 0) {
            if (acid > 0) {
                WeaponEnergyResult effect{};
                effect.acidDamage = acid;
                playWeaponEnergyVisual(effect, target->x, target->y);
                triggerEntityHitPose(*target);
            }
            if (target->character.health.currentHP <= 0) {
                target->character.health.currentHP = 0;
                target->character.state = STATE_UNCONSCIOUS;
                abortCombat();
            }
            char message[64];
            snprintf(message, sizeof(message),
                acid > 0 ? "Mouther spits acid for %d damage!" :
                    "Mouther's acid spit misses (%d).", acid);
            setGameMessage(message);
            return;
        }
    }

    if (monster != nullptr && target != nullptr &&
        !monster->turn.standardActionUsed) {
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        if (tryDarkmantleShroud(*monster, entities, count) > 0) {
            setGameMessage("Darkmantle releases a blinding shadow!");
            return;
        }
    }

    if (monster == nullptr || target == nullptr ||
        monster->turn.standardActionUsed ||
        !canMonsterReachTarget(*monster, *target))
    {
        return;
    }

    beginMonsterAttack(monster, target, COMBAT_ATTACK_MELEE);
    if (isMediumSpider(monster) && monster->turn.standardActionUsed)
        beginMonsterSkirmishRetreat(monster->turn);
}

void performRangedAttack(Entity* monster)
{
    Entity* target = chooseTarget(monster);

    if (monster == nullptr || target == nullptr ||
        monster->turn.standardActionUsed ||
        !canPerformRangedAttack(monster, target))
    {
        return;
    }

    beginMonsterAttack(monster, target, COMBAT_ATTACK_RANGED);
}

bool isAdjacent(const Entity* first, const Entity* second)
{
    if (first == nullptr || second == nullptr)
        return false;

    return areFootprintsAdjacentAt(
        *first, first->x, first->y,
        *second, second->x, second->y);
}

bool canMonsterMoveTo(Entity* monster, int x, int y)
{
    if (monster == nullptr)
        return false;

    uint8_t footprintWidth = getEntityTileWidth(*monster);
    uint8_t footprintHeight = getEntityTileHeight(*monster);

    if (x < 0 || x + footprintWidth > getActiveMapWidth() ||
        y < 0 || y + footprintHeight > getActiveMapHeight())
    {
        return false;
    }

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (entities == nullptr)
        return false;

    for (uint8_t offsetY = 0; offsetY < footprintHeight; offsetY++)
    {
        for (uint8_t offsetX = 0; offsetX < footprintWidth; offsetX++)
        {
            int tileX = x + offsetX;
            int tileY = y + offsetY;

            if (!isMonsterWalkableTile(getActiveMapTile(tileX, tileY)))
                return false;

            for (uint8_t i = 0; i < entityCount; i++)
            {
                Entity& entity = entities[i];

                if (!entity.active || &entity == monster)
                    continue;

                if (entityOccupiesTile(entity, tileX, tileY))
                    return false;
            }
        }
    }

    return true;
}

bool moveMonsterForCombatTarget(Entity& monster, Entity& target,
                                bool allowRangedPosition)
{
    if (!monster.turn.movementRemaining || !canCharacterAct(monster.character))
        return false;
    if (attemptEnvironmentalPitEscape(monster, true)) return true;
    const Weapon* ranged = allowRangedPosition
        ? getMonsterRangedWeapon(&monster) : nullptr;
    int x = monster.x, y = monster.y;
    if (ranged) {
        const int preferred = getPreferredRangedDistance(&monster);
        if (pathAttackDistance(monster, x, y, target) <= preferred &&
            ascendForFiringPosition(monster, target))
            return true;
        if (findRangedPathStep(&monster, &target, preferred, x, y))
            return moveMonsterTo(&monster, x, y);
        if (hasLineOfSightBetweenFootprintsAt(monster, x, y, target) &&
            pathAttackDistance(monster, x, y, target) <= preferred)
            return false;
    }
    if (canMonsterReachTarget(monster, target)) return false;
    if (isAirborne(monster) &&
        getEffectiveElevationLevel(monster, x, y) >
            getEffectiveElevationLevel(target, target.x, target.y) + 1 &&
        footprintDistanceAt(monster, x, y, target, target.x, target.y) <= 1) {
        return getFlightAltitudeLevels(monster) == 1
            ? landFlyingEntity(monster, true)
            : changeFlightAltitude(monster, -1, true);
    }
    if (findMeleePathStep(&monster, &target, x, y))
        return moveMonsterTo(&monster, x, y);
    return canNaturallyFly(monster) && !isAirborne(monster) &&
        changeFlightAltitude(monster, 1, true);
}

void moveMonsterTowardsPlayer(Entity* monster)
{
    Entity* target = chooseTarget(monster);

    if (monster == nullptr || target == nullptr ||
        canMonsterReachTarget(*monster, *target))
        return;

    moveMonsterForCombatTarget(*monster, *target, false);
}

bool keepDistance(Entity* monster)
{
    Entity* target = chooseTarget(monster);

    if (monster == nullptr || target == nullptr ||
        getMonsterRangedWeapon(monster) == nullptr)
    {
        return false;
    }

    const int preferred = getPreferredRangedDistance(monster);
    if (pathAttackDistance(*monster, monster->x, monster->y, *target) <=
        preferred && ascendForFiringPosition(*monster, *target))
        return true;
    int nextX = monster->x;
    int nextY = monster->y;
    return findRangedPathStep(monster, target, preferred, nextX, nextY) &&
           moveMonsterTo(monster, nextX, nextY);
}

static bool moveMonsterForAbility(Entity* monster)
{
    Entity* target = chooseTarget(monster);
    const Ability* ability = getSupportedMonsterAbility(monster, true);

    if (monster == nullptr || target == nullptr || ability == nullptr ||
        ability->target != TARGET_ENEMY)
    {
        return false;
    }

    int nextX = monster->x;
    int nextY = monster->y;

    if (pathAttackDistance(*monster, nextX, nextY, *target) <=
        SPELLCASTER_PREFERRED_DISTANCE && ascendForFiringPosition(*monster, *target))
        return true;
    return findRangedPathStep(
               monster,
               target,
               SPELLCASTER_PREFERRED_DISTANCE,
               nextX,
               nextY) &&
           moveMonsterTo(monster, nextX, nextY);
}

bool isMonsterReadyForAction(Entity* monster)
{
    Entity* target = chooseTarget(monster);

    if (monster == nullptr || monster->monster == nullptr || target == nullptr)
        return true;

    if (isMediumSpider(monster))
    {
        if ((isMonsterSkirmishRetreating(monster->turn) ||
             isMonsterSkirmishRepositioning(monster->turn)) &&
            monster->turn.movementRemaining > 0)
        {
            return false;
        }
        if (hasMonsterSkirmishAttacked(monster->turn))
            return true;
        if (monster->turn.standardActionUsed &&
            monster->turn.movementRemaining > 0 &&
            !isAdjacent(monster, target))
        {
            return false;
        }
    }

    if (monsterDefinitionHasBattleCry(monster->monster) &&
        shouldUseBattleCry(
            *monster, hasEligibleBattleCryRecipient(*monster)))
    {
        return true;
    }

    const Ability* web = getAbility(ABILITY_WEB);
    int webTargetX = 0;
    int webTargetY = 0;
    if (web != nullptr &&
        monster->character.magic.currentMP >= web->mpCost &&
        findUsefulMonsterWebTarget(
            *monster, *target, webTargetX, webTargetY))
    {
        return true;
    }

    if (monster->monsterID == MONSTER_ANKHEG &&
        canAnkhegAcidSpray(*monster, *target))
        return true;
    if (monster->monsterID == MONSTER_BASILISK &&
        canBasiliskGaze(*monster, *target))
        return true;
    if ((monster->monsterID == MONSTER_MANTICORE ||
         monster->monsterID == MONSTER_TARRASQUE) &&
        (monster->monsterID == MONSTER_TARRASQUE ||
         !hasCondition(monster->character,
            CONDITION_MANTICORE_VOLLEY_COOLDOWN)) &&
        manticoreSpikesRemaining(*monster) > 0 &&
        canManticoreSpikeTarget(*monster,*target)) return true;

    if (getMonsterScript(monster) == SCRIPT_RANGED)
    {
        return canPerformRangedAttack(monster, target) &&
               footprintDistanceAt(
                   *monster, monster->x, monster->y,
                   *target, target->x, target->y) ==
                   getPreferredRangedDistance(monster);
    }

    if (getMonsterScript(monster) == SCRIPT_SPELLCASTER)
    {
        if (monster->monsterID == MONSTER_DRIDER) {
            if (canPerformRangedAttack(monster,target) &&
                getEntityGridDistance(*monster,*target) >= 2) return true;
            return isAdjacent(monster,target);
        }
        if (monster->monsterID == MONSTER_GOBLIN_SHAMAN ||
            monster->monsterID == MONSTER_GOBLIN_SORCERER ||
            monster->monsterID == MONSTER_GOBLIN_ARCHMAGE ||
            monster->monsterID == MONSTER_LICH ||
            monster->monsterID == MONSTER_ANCIENT_LICH)
            return monster->character.magic.currentMP >= 2
                ? footprintDistanceAt(*monster, monster->x, monster->y,
                    *target, target->x, target->y) >=
                      SPELLCASTER_MINIMUM_DISTANCE
                : isAdjacent(monster, target);
        if (getValidMonsterAbility(monster, target) != nullptr)
        {
            return footprintDistanceAt(
                       *monster, monster->x, monster->y,
                       *target, target->x, target->y) >=
                   SPELLCASTER_MINIMUM_DISTANCE;
        }

        // Out of MP or unable to establish a cast: become ready for the
        // existing melee fallback only after closing to adjacency.
        return isAdjacent(monster, target);
    }

    if (isControlSpellcaster(monster))
        return isControlCasterReadyForAction(monster);

    return canMonsterReachTarget(*monster, *target);
}

void performMovementPhase(Entity* monster)
{
    if (monster == nullptr || !monster->active ||
        !canCharacterAct(monster->character) ||
        monster->turn.movementRemaining == 0)
    {
        return;
    }

    StandForMovementResult standResult = tryStandForMovement(
        *monster, true);

    if (standResult == STAND_COMPLETED)
    {
        char message[32];
        snprintf(message, sizeof(message), "%s stands up.",
                 getEntityName(monster));
        setGameMessage(message);
        markEntityFootprintDirty(*monster);
        return;
    }

    if (monster->monsterID == MONSTER_TARRASQUE &&
        standResult != STAND_NO_MOVEMENT) {
        Entity* target = chooseTarget(monster);
        if (target != nullptr && beginTarrasqueRush(*monster,
                getEntityGridDistance(*monster, *target)))
            setGameMessage("Tarrasque uses Rush!");
    }

    if (standResult != STAND_NO_MOVEMENT &&
        monster->monsterID == MONSTER_PHASE_SPIDER) {
        Entity* target = chooseTarget(monster);
        if (target != nullptr &&
            tryPhaseSpiderShift(*monster, *target,
                static_cast<uint32_t>(random(100))).shifted) {
            setGameMessage("Phase Spider slips through reality!");
            return;
        }
    }

    if (standResult != STAND_NO_MOVEMENT &&
        (monster->monsterID == MONSTER_BULETTE ||
         monster->monsterID == MONSTER_TARRASQUE)) {
        Entity* target = chooseTarget(monster);
        if (target != nullptr &&
            getEntityGridDistance(*monster, *target) > 1 &&
            !hasCondition(monster->character,
                CONDITION_BULETTE_LEAP_COOLDOWN)) {
            const BuletteLeapResult leap = tryBuletteLeap(*monster,
                *target, rollDie(20));
            if (leap.outcome == BULETTE_LEAP_LANDED) {
                if (monster->monsterID == MONSTER_BULETTE) {
                    combat.buletteLeapActive = true;
                    combat.buletteLeapStage = 1;
                    combat.buletteLeapStartedAt = millis();
                    combat.buletteLeapTarget = target;
                }
                setGameMessage(monster->monsterID == MONSTER_TARRASQUE
                    ? "Tarrasque uses Powerful Leaper!"
                    : "Bulette uses Leap!");
                return;
            }
            if (leap.outcome == BULETTE_LEAP_CHARGED) {
                setGameMessage("Bulette fails its Leap and charges instead!");
                // The 240-pixel message bar needs two lines for this result.
                combat.nextMonsterStep = millis() + 2800;
                return;
            }
            if (leap.outcome == BULETTE_LEAP_FAILED) {
                setGameMessage("Bulette fails its Leap!");
                return;
            }
        }
    }

    if (standResult == STAND_NO_MOVEMENT ||
        isMonsterReadyForAction(monster))
    {
        return;
    }

    int oldX = monster->x;
    int oldY = monster->y;

    if (isMediumSpider(monster))
    {
        if (!moveMediumSpider(monster))
            monster->turn.movementRemaining = 0;
    }
    else if (isControlSpellcaster(monster))
    {
        Entity* target = chooseTarget(monster);
        const bool hasSpellPlan = target != nullptr &&
            hasControlSpellPlan(*monster, *target);

        if (target != nullptr && isAdjacent(monster, target) && hasSpellPlan)
            moveControlCasterToSpellDistance(monster);
        else if (target != nullptr && !hasSpellPlan)
            moveMonsterTowardsPlayer(monster);
        else
            moveControlCasterToSpellDistance(monster);
    }
    else if (getMonsterScript(monster) == SCRIPT_RANGED)
    {
        keepDistance(monster);
    }
    else if (getMonsterScript(monster) == SCRIPT_SPELLCASTER &&
             monster->monsterID == MONSTER_DRIDER &&
             getMonsterRangedWeapon(monster) != nullptr)
    {
        keepDistance(monster);
    }
    else if (getMonsterScript(monster) == SCRIPT_SPELLCASTER &&
             (monster->monsterID == MONSTER_GOBLIN_SHAMAN ||
              monster->monsterID == MONSTER_GOBLIN_SORCERER ||
              monster->monsterID == MONSTER_LICH ||
              monster->monsterID == MONSTER_ANCIENT_LICH) &&
             monster->character.magic.currentMP >= 2)
    {
        Entity* target = chooseTarget(monster);
        int nextX = monster->x, nextY = monster->y;
        if (target != nullptr && findRangedPathStep(monster, target,
                SPELLCASTER_PREFERRED_DISTANCE, nextX, nextY))
            moveMonsterTo(monster, nextX, nextY);
    }
    else if (getMonsterScript(monster) == SCRIPT_SPELLCASTER &&
             getSupportedMonsterAbility(monster, true) != nullptr)
    {
        moveMonsterForAbility(monster);
    }
    else
    {
        moveMonsterTowardsPlayer(monster);
    }

    if (monster->x == oldX && monster->y == oldY)
    {
        // No route is available.  Stop moving so the monster can take any
        // legal action instead of consuming a full turn bumping a wall.
        monster->turn.movementRemaining = 0;
        return;
    }

}
