#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "native_rooms.h"
#endif
//
// Created by james on 7/12/2026.
//

#include "map/playermovement.h"
#include "dungeon/dungeon.h"
#include "audio/audio.h"
#include "data/game.h"
#include <Adafruit_ST7789.h>
#include "config.h"
#include <Arduino.h>

#include "dungeon/combat.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/furniture.h"
#include "dungeon/mimic.h"
#include "dungeon/npcs.h"
#include "dungeon/riddlepuzzle.h"
#include "dungeon/bellpuzzle.h"
#include "dungeon/numbertilepuzzle.h"
#include "dungeon/brazierpuzzle.h"
#include "dungeon/abilityresolver.h"
#include "../audio/audio.h"
#include "forest/forest.h"
#include "map/movement.h"
#include "map/worlditems.h"
#include "map/activemap.h"
#include "map/mapeffects.h"
#include "dungeon/turns.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "graphics/display.h"
#include "graphics/actionpose.h"
#include "graphics/messagelog.h"
#include "multiplayer/multiplayer_activity.h"

extern Adafruit_ST7789 tft;

static bool tryMoveForestPlayer(Entity* player, Direction direction);

namespace
{
bool handlePlayerStandAttempt(Entity& player, bool& handled)
{
    StandForMovementResult result = tryStandForMovement(
        player, combat.active);
    handled = result != STAND_NOT_PRONE;

    if (result == STAND_NOT_PRONE)
        return true;

    if (result == STAND_NO_MOVEMENT)
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    setGameMessage("You stand up.");
    markEntityFootprintDirty(player);

    if (combat.active)
        checkEndPlayerTurn();

    return true;
}

void finishPlayerMovement(
    Entity& player,
    int targetX,
    int targetY,
    uint8_t resolvedMovementCost)
{
    bool trapTriggered = false;
    ConditionType enteredCondition = handleEnteredTile(
        player, targetX, targetY, &trapTriggered);

    if (combat.active)
    {
        spendMovementCost(player, resolvedMovementCost);
        player.turn.moveActionUsed = true;

        if (player.turn.movementRemaining == 0)
        {
            if (!isMultiplayerCombatActive())
                checkEndPlayerTurn();
        }
    }
    else
    {
        uint8_t entityCount = 0;
        Entity* entities = getActiveMapEntities(entityCount);
        for (uint8_t index = 0; entities != nullptr && index < entityCount;
             ++index)
        {
            if (entities[index].active &&
                entities[index].character.state == STATE_ALIVE) {
                const uint8_t priorAltitude =
                    getFlightAltitudeLevels(entities[index]);
                tickConditions(entities[index].character);
                settleExpiredFlight(entities[index], priorAltitude);
            }
        }
        tickMapEffects();
    }

    if (trapTriggered)
        return;

    if (enteredCondition == CONDITION_PRONE)
        setGameMessage("You fall prone!");
    else if (enteredCondition == CONDITION_GRAPPLED)
        setGameMessage("You are grappled by the web!");
}

uint8_t resolvePlayerMovementAttemptCost(
    const Entity& player,
    int targetX,
    int targetY,
    TileType terrain)
{
    if (terrain != TILE_RUBBLE)
        return getMovementCost(player, targetX, targetY);

    const int acrobaticsTotal = rollDice(1, 20) +
        getSkillBonus(player.character, SKILL_ACROBATICS);
    const bool succeeded = acrobaticsTotal >= RUBBLE_ACROBATICS_DC;

    setGameMessage(succeeded
        ? "With fleet foot you are able to move across the rough ground easily."
        : "The rubble slows your movement.");

    return getMovementCostWithTerrainCheck(
        player, targetX, targetY, TILE_RUBBLE, succeeded);
}

// Direct controls cannot pause inside another character. Plan the entire
// straight run first, then let the normal landing/interaction code commit it.
// No actor is ever assigned an allied coordinate, even between frames.
bool resolveFriendlyPassThrough(Entity& mover, Direction direction,
                                int& targetX, int& targetY, unsigned& extraCost)
{
    extraCost = 0;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    auto friendly = [&](int x, int y) {
        const Entity* e = getEntityAt(entities, count, x, y);
        return e && e != &mover && e->type == ENTITY_PLAYER &&
            e->character.team == mover.character.team;
    };
    if (!friendly(targetX, targetY)) return true;
    auto blocked = []() {
        setGameMessage("No clear square beyond your ally.");
        playSound(SoundEffect::BUMP);
        return false;
    };
    const int dx = directionOffsets[direction].dx;
    const int dy = directionOffsets[direction].dy;
    int x = targetX, y = targetY;
    while (isInsideActiveMap(x, y) && friendly(x, y))
    {
        if (gameState == GAME_DUNGEON &&
            dungeon.currentRoom < dungeon.roomCount &&
            (isAirborne(mover) ||
             dungeon.rooms[dungeon.currentRoom].map.elevation[y][x] != 0 ||
             dungeon.rooms[dungeon.currentRoom].map.elevation[mover.y][mover.x] != 0))
            return blocked();
        const TileType tile = getActiveMapTile(x, y);
        if (gameState == GAME_DUNGEON && !isDungeonFloorTerrain(tile))
            return blocked();
        if (tile == TILE_TREE || getMovementCost(mover, x, y) == 0)
            return blocked();
        // A hazard which can stop/defeat the mover cannot be crossed safely
        // while another actor owns its square. It must be cleared first.
        for (const auto& effect : activeMapEffects)
            if (effect.active && mapEffectAffectsEntityAt(effect, mover, x, y) &&
                (effect.conditionType != CONDITION_NONE || effect.damageDiceCount || effect.flatDamage))
                return blocked();
        if (gameState == GAME_DUNGEON)
        {
            const TrapInstance* trap = getTrapAt(dungeon.rooms[dungeon.currentRoom], x, y);
            if (trap != nullptr && isTrapActive(*trap)) return blocked();
        }
        x += dx; y += dy;
    }
    if (!isInsideActiveMap(x, y)) return blocked();
    const Entity* landingEntity = getEntityAt(entities, count, x, y);
    if (landingEntity && !(gameState == GAME_DUNGEON &&
        ((landingEntity->type == ENTITY_MONSTER && landingEntity->character.state != STATE_ALIVE) ||
         landingEntity->type == ENTITY_PUZZLE_KEY))) return blocked();
    const TileType landing = getActiveMapTile(x, y);
    if (gameState == GAME_DUNGEON && !isDungeonFloorTerrain(landing) &&
        landing != TILE_DOOR && landing != TILE_BELL_LISTEN_RUNE &&
        landing != TILE_NUMBER_PUZZLE && landing != TILE_NUMBER_CLUE_PLAQUE)
        return blocked();
    if (landing == TILE_TREE) return blocked();
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount &&
        dungeon.rooms[dungeon.currentRoom].map.elevation[y][x] != 0)
        return blocked();
    for (int sx = targetX, sy = targetY; sx != x || sy != y; sx += dx, sy += dy)
        extraCost += gameState == GAME_DUNGEON
            ? resolvePlayerMovementAttemptCost(mover, sx, sy, getActiveMapTile(sx, sy))
            : getMovementCost(mover, sx, sy);
    if (combat.active && extraCost >= mover.turn.movementRemaining) return blocked();
    targetX = x; targetY = y;
    return true;
}

bool resolveBrazierMovementAttempt(Entity& player, int targetX, int targetY)
{
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount)
    {
        const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
        if (getBrazierPuzzleIndexAt(room, targetX, targetY) >= 0 &&
            !isBrazierPuzzleLitAt(room, targetX, targetY))
        {
            playSound(SoundEffect::BUMP);
            setGameMessage("The cold brazier blocks the way.");
            return false;
        }
    }
    const AbilitySavingThrow savingThrow = resolveSavingThrow(
        player.character, SAVE_REFLEX, BRAZIER_REFLEX_DC);
    if (savingThrow.result == SAVE_RESULT_SUCCESS)
    {
        setGameMessage("You pull back from the flames.");
        return false;
    }

    const int fireDamage = rollDice(1, 6);
    applyCombatDamage(player, fireDamage, DAMAGE_FIRE);
    markEntityFootprintDirty(player);
    setGameMessage("The flames scorch you!");
    return false;
}

bool canPlayerTraverseEnemy(
    const Dungeon& dungeon,
    const Entity& player,
    int enemyX,
    int enemyY,
    int moveX,
    int moveY,
    int& beyondX,
    int& beyondY)
{
    // This is a two-square combat movement: into the occupied square and
    // immediately out the far side. Validate the landing square before any
    // Acrobatics roll so blocked destinations behave like normal movement.
    // A two-tile traversal at half speed costs four normal movement points.
    if (!combat.active || player.turn.movementRemaining < 4)
        return false;

    beyondX = enemyX + moveX;
    beyondY = enemyY + moveY;

    if (beyondX < 0 || beyondX >= ROOM_WIDTH ||
        beyondY < 0 || beyondY >= ROOM_HEIGHT ||
        dungeon.rooms[dungeon.currentRoom].map.tiles[beyondY][beyondX] !=
            TILE_FLOOR)
    {
        return false;
    }

    Entity* occupant = getEntityAt(
        dungeon.entities, dungeon.entityCount, beyondX, beyondY);
    return occupant == nullptr || occupant == &player;
}

int getEnemyCombatManeuverDefense(const Entity& enemy)
{
    const int baseAttack = enemy.monster != nullptr
        ? getMonsterVariantBAB(*enemy.monster, enemy.monsterVariant)
        : 0;

    return 10 + baseAttack +
        getAbilityModifier(enemy.character, ABILITY_STRENGTH) +
        getAbilityModifier(enemy.character, ABILITY_DEXTERITY);
}

bool tryPlayerAcrobaticsTraversal(
    Dungeon& dungeon,
    Entity& player,
    Entity& enemy,
    int oldX,
    int oldY,
    Direction oldDirection,
    int moveX,
    int moveY)
{
    int beyondX = 0;
    int beyondY = 0;

    if (!canPlayerTraverseEnemy(
            dungeon, player, enemy.x, enemy.y, moveX, moveY, beyondX, beyondY))
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    const int acrobaticsDC = getEnemyCombatManeuverDefense(enemy) + 5;
    const int acrobaticsRoll = rollDice(1, 20) +
        getSkillBonus(player.character, SKILL_ACROBATICS);

    if (acrobaticsRoll < acrobaticsDC)
    {
        player.turn.movementRemaining = 0;
        player.turn.moveActionUsed = true;
        checkEndPlayerTurn();

        // Use the normal monster melee resolver for the AoO. The player never
        // occupies the enemy square, so this remains a normal adjacent attack.
        beginMonsterAttack(&enemy, &player, COMBAT_ATTACK_MELEE);
        setGameMessage("Acrobatics check failed!");
        playSound(SoundEffect::ERROR);
        return false;
    }

    // A successful Acrobatics traversal avoids an attack of opportunity. The
    // project has no AoO system yet, so no combat reaction is triggered here.
    player.x = beyondX;
    player.y = beyondY;
    triggerEntityWalkPose(player);
    player.turn.movementRemaining -= 4;
    player.turn.moveActionUsed = true;
    bool trapTriggered = false;
    handleEnteredTile(player, beyondX, beyondY, &trapTriggered);

    if (player.turn.movementRemaining == 0)
    {
        if (!isMultiplayerCombatActive())
            checkEndPlayerTurn();
    }

    markTileDirty(oldX, oldY);
    markTileDirty(enemy.x, enemy.y);
    markTileDirty(player.x, player.y);
    markTileDirty(oldX + directionOffsets[oldDirection].dx,
                  oldY + directionOffsets[oldDirection].dy);
    markTileDirty(player.x + directionOffsets[moveDirection].dx,
                  player.y + directionOffsets[moveDirection].dy);
    if (!trapTriggered)
        setGameMessage("Acrobatics successful!");
    checkForCombat();
    return true;
}
}



//--------------------------------------------------
// TODO:
// tryMovePlayer() and tryMoveForestPlayer() now
// share most of their logic. Once combat movement
// is finalized, move the shared code into common
// helper functions to avoid duplication.
//--------------------------------------------------

bool tryMovePlayer(Dungeon &dungeon)
{
    bool multiplayerMoved = false;
    if (handleMultiplayerLocalMove(
            static_cast<uint8_t>(moveDirection), multiplayerMoved))
        return multiplayerMoved;

    bool roomChanged = false;
    PlayerID owner=SINGLE_PLAYER_ID;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive())owner=pfme::runtime::selectedController();
#endif
    return tryMovePlayerAuthoritative(
        dungeon, owner, moveDirection, true, roomChanged);
}

bool tryMovePlayerAuthoritative(
    Dungeon& dungeon,
    PlayerID ownerPlayerID,
    Direction direction,
    bool allowRoomTransition,
    bool& roomChanged)
{
    roomChanged = false;
    if (static_cast<unsigned>(direction) >= 8) return false;
    if (gameState == GAME_FOREST)
    {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
        if(pfme::runtime::nativeRoomsActive() && combat.active &&
           (!getCurrentCombatant() || getCurrentCombatant()->nativeControllerID!=ownerPlayerID || getCurrentCombatant()->type!=ENTITY_PLAYER))return false;
#endif
        Entity* forestPlayer =
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            pfme::runtime::nativeRoomsActive()?getPlayerEntityByController(forestEntities,forestEntityCount,ownerPlayerID):
#endif
            getPlayerEntityByOwner(
            forestEntities, forestEntityCount, ownerPlayerID);
        if (forestPlayer == nullptr && ownerPlayerID == SINGLE_PLAYER_ID)
            forestPlayer = getPlayerEntity(forestEntities, forestEntityCount);
        return tryMoveForestPlayer(forestPlayer, direction);
    }

    //--------------------------------------------------
    // Find the player.
    //--------------------------------------------------

    Entity* player =
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
        pfme::runtime::nativeRoomsActive()?getPlayerEntityByController(dungeon.entities,dungeon.entityCount,ownerPlayerID):
#endif
        getPlayerEntityByOwner(
        dungeon.entities, dungeon.entityCount, ownerPlayerID);
    if (player == nullptr && ownerPlayerID == SINGLE_PLAYER_ID)
        player = getPlayerEntity(dungeon.entities, dungeon.entityCount);

    if (player == nullptr)
        return false;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && combat.active && getCurrentCombatant()!=player)return false;
#endif

    // A defeated player may open the recovery menu, but cannot move or
    // interact with the dungeon until Return to Town restores them.
    if (player->character.health.currentHP <= 0 ||
        player->character.state != STATE_ALIVE)
    {
        return false;
    }

    //--------------------------------------------------
    // Save current position.
    //--------------------------------------------------

    int oldX = player->x;
    int oldY = player->y;
    Direction oldDirection = direction;

    int targetX =
        player->x + directionOffsets[direction].dx;

    int targetY =
        player->y + directionOffsets[direction].dy;

    if (combat.active &&
        (!combat.waitingForPlayer ||
         !canCharacterAct(player->character)))
    {
        return false;
    }

    bool standHandled = false;
    if (!handlePlayerStandAttempt(*player, standHandled))
        return false;

    if (standHandled)
        return true;

    unsigned friendlyCost = 0;
    if (!resolveFriendlyPassThrough(*player, direction, targetX, targetY, friendlyCost)) return false;

    DungeonRoom& room =
        dungeon.rooms[dungeon.currentRoom];

    //--------------------------------------------------
    // Stay inside the room.
    //--------------------------------------------------

    if (targetX < 0 || targetX >= ROOM_WIDTH ||
        targetY < 0 || targetY >= ROOM_HEIGHT)
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    const int stepX = directionOffsets[direction].dx;
    const int stepY = directionOffsets[direction].dy;
    if (isRiddlemanPuzzleRoom(room) && stepX != 0 && stepY != 0 &&
        (room.map.tiles[oldY][targetX] == TILE_WALL ||
         room.map.tiles[targetY][oldX] == TILE_WALL))
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    TileType tile =
        room.map.tiles[targetY][targetX];

    const bool atPitBottom =
        hasCondition(player->character, CONDITION_PIT_BOTTOM);
    const bool flying = isAirborne(*player);
    const TrapInstance* currentPit =
        getTriggeredCollapsingPitAt(room, player->x, player->y);
    const TrapInstance* targetPit =
        getTriggeredCollapsingPitAt(room, targetX, targetY);
    if (atPitBottom && !flying &&
        (currentPit == nullptr || targetPit != currentPit ||
         getCollapsingPitTile(*currentPit, targetX, targetY) !=
             COLLAPSING_PIT_OPEN))
    {
        setGameMessage("The pit wall is too steep. Use Climb.");
        playSound(SoundEffect::BUMP);
        return false;
    }

    if (isCurrentRiddlemanDoorOpening())
    {
        setGameMessage("The chamber trembles as the doors open.");
        return false;
    }
    if (!atPitBottom && !flying &&
        (isTerrainGap(room, targetX, targetY) || hasTerrainPlank(room, player->x, player->y)) &&
        !canTraverseTerrainPlank(room, player->x, player->y, targetX, targetY))
    {
        setGameMessage("The open pit blocks the way.");
        playSound(SoundEffect::BUMP);
        return false;
    }

    // Forest movement blocks an occupied monster square before the player
    // moves. Do the same in rooms, including every square of a large
    // creature's footprint.
    Entity* targetEntity = getEntityAt(
        dungeon.entities,
        dungeon.entityCount,
        targetX,
        targetY);

    if (revealDungeonMimicAt(dungeon, *player, targetX, targetY))
        return false;

    if (isMultiplayerExplorationActive())
    {
        if (targetEntity != nullptr &&
            collectMimicRewardChest(*targetEntity, *player))
            return false;
        if (targetEntity != nullptr && targetEntity != player &&
            targetEntity->type != ENTITY_MONSTER)
        {
            setGameMessage("That interaction is unavailable in multiplayer.");
            playSound(SoundEffect::BUMP);
            return false;
        }

        const bool ordinaryTerrain = isDungeonFloorTerrain(tile);
        const bool safeDoor = tile == TILE_DOOR && allowRoomTransition;
        const TrapInstance* exactTrap = getTrapAt(room, targetX, targetY);
        if ((!ordinaryTerrain && !safeDoor) ||
            (ordinaryTerrain && exactTrap != nullptr &&
             !isEnvironmentalPit(*exactTrap) &&
             !(isCollapsingPit(*exactTrap) && exactTrap->triggered)))
        {
            setGameMessage("That interaction is unavailable in multiplayer.");
            playSound(SoundEffect::BUMP);
            return false;
        }
    }

    if (targetEntity != nullptr && targetEntity != player &&
        targetEntity->type == ENTITY_PUZZLE_KEY)
    {
        if (!collectCurrentRiddleKey(*targetEntity) &&
            !collectCurrentBellKey(*targetEntity)) return false;
        targetEntity = nullptr;
    }

    if (targetEntity != nullptr && targetEntity != player &&
        isBertramRiddleCat(*targetEntity))
    {
        const RiddleCatCatchResult catchResult =
            attemptCatchCurrentRiddleCat(
                *player, *targetEntity, static_cast<uint8_t>(random(100)));
        if (catchResult == RIDDLE_CAT_ESCAPED ||
            catchResult == RIDDLE_CAT_CAUGHT)
        {
            // The old cat square is now free, so this movement attempt may
            // continue normally onto it.
            targetEntity = nullptr;
        }
        else
        {
            playSound(SoundEffect::BUMP);
            return false;
        }
    }

    if (targetEntity != nullptr && targetEntity != player &&
        targetEntity->type == ENTITY_MONSTER &&
        targetEntity->character.state == STATE_ALIVE)
    {
        if (isMultiplayerExplorationActive())
        {
            targetEntity->revealedToPlayer = true;
            targetEntity->awareOfPlayer = true;
            markEntityFootprintDirty(*targetEntity);
            startCombat();
            playSound(SoundEffect::BUMP);
            return false;
        }
        if (!targetEntity->revealedToPlayer)
        {
            targetEntity->revealedToPlayer = true;
            targetEntity->awareOfPlayer = true;
            markEntityFootprintDirty(*targetEntity);
            startCombat();
            return false;
        }
        return tryPlayerAcrobaticsTraversal(
            dungeon,
            *player,
            *targetEntity,
            oldX,
            oldY,
            oldDirection,
            directionOffsets[direction].dx,
            directionOffsets[direction].dy);
    }

    if (targetEntity != nullptr && targetEntity != player &&
        targetEntity->type == ENTITY_PLAYER)
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    if (targetEntity != nullptr && targetEntity != player &&
        isDroppedWorldItem(*targetEntity))
    {
        setGameMessage("Press A to pick up the item.");
        playSound(SoundEffect::BUMP);
        return false;
    }

    if (targetEntity != nullptr && targetEntity != player &&
        isBlockingNeutralNPC(*targetEntity))
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    switch (tile)
    {
        //--------------------------------------------------
        // Floor
        //--------------------------------------------------

        case TILE_FLOOR:
        case TILE_RUBBLE:
        case TILE_BARREL_DEBRIS:
        case TILE_BELL_LISTEN_RUNE:
        case TILE_NUMBER_PUZZLE:
        case TILE_NUMBER_CLUE_PLAQUE:
        case TILE_BARREL:
        case TILE_CRATE:
        {
            if (combat.active && tile != TILE_RUBBLE &&
                tile != TILE_BARREL_DEBRIS &&
                !canAffordMovementCost(*player, static_cast<uint8_t>(
                    friendlyCost + getMovementCost(*player, targetX, targetY))))
            {
                playSound(SoundEffect::BUMP);
                setGameMessage("Not enough movement.");
                return false;
            }
            // The ally-corridor preflight has already checked each flat step.
            // The elevation resolver accepts only a single adjacent step.
            if (friendlyCost) clearElevationTraversal(*player);
            const ElevationAttemptResult elevation = friendlyCost
                ? ELEVATION_ATTEMPT_ALLOWED
                : attemptElevationMove(*player, room.map, targetX, targetY, combat.active);
            if (elevation == ELEVATION_ATTEMPT_BLOCKED) {
                playSound(SoundEffect::BUMP);
                return false;
            }
            if (elevation == ELEVATION_ATTEMPT_FORCED_MOVE)
                return true;
            if (tile == TILE_NUMBER_PUZZLE &&
                !tryEnterCurrentNumberPuzzleTile(*player, targetX, targetY))
            {
                playSound(SoundEffect::BUMP);
                return false;
            }
            if (tile == TILE_BARREL || tile == TILE_CRATE)
            {
                const int strengthTotal = rollDie(20) + getAbilityModifier(
                    player->character, ABILITY_STRENGTH);
                const FurniturePushResult pushResult = tryPushDungeonFurniture(
                    dungeon,
                    *player,
                    targetX,
                    targetY,
                    directionOffsets[direction].dx,
                    directionOffsets[direction].dy,
                    strengthTotal);

                if (pushResult != FURNITURE_PUSH_SUCCEEDED)
                {
                    if (pushResult == FURNITURE_PUSH_FAILED_STRENGTH)
                        setGameMessage(tile == TILE_CRATE
                            ? "The crate won't budge."
                            : "The barrel won't budge.");
                    else
                        playSound(SoundEffect::BUMP);
                    return false;
                }

                const DungeonFurnitureType furnitureType =
                    getDungeonFurnitureTypeForTile(tile);
                setGameMessage(furnitureType == FURNITURE_CRATE
                    ? "You push the crate."
                    : "You push the barrel.");
                markTileDirty(targetX, targetY);
                markTileDirty(
                    targetX + directionOffsets[direction].dx,
                    targetY + directionOffsets[direction].dy);
                tile = TILE_FLOOR;
            }

            const uint8_t resolvedMovementCost =
                friendlyCost + resolvePlayerMovementAttemptCost(
                    *player, targetX, targetY, tile);

            //--------------------------------------------------
            // Combat movement restrictions.
            //--------------------------------------------------

            if (combat.active)
            {
                if (!combat.waitingForPlayer ||
                    !canCharacterAct(player->character))
                    return false;

                if (player->turn.movementRemaining == 0) {
                    playSound(SoundEffect::BUMP);
                    return false;
                }
            }

            if (combat.active &&
                !canAffordMovementCost(*player, resolvedMovementCost))
            {
                playSound(SoundEffect::BUMP);
                return false;
            }

            //--------------------------------------------------
            // Move the player.
            //--------------------------------------------------

            player->x = targetX;
            player->y = targetY;
            finishFlightStep(*player, room.map, oldX, oldY,
                             targetX, targetY);
            triggerEntityWalkPose(*player);
            handleCurrentBellListeningRuneMovement(
                *player, oldX, oldY, targetX, targetY);
            handleCurrentNumberPuzzleMovement(*player, oldX, oldY);

            //--------------------------------------------------
            // Consume one square of movement.
            //--------------------------------------------------

            finishPlayerMovement(
                *player, targetX, targetY, resolvedMovementCost);

            revealNearbyDungeonMimic(dungeon, *player);

            //--------------------------------------------------
            // Redraw affected tiles.
            //--------------------------------------------------

            markTileDirty(oldX, oldY);
            markTileDirty(player->x, player->y);

            markTileDirty(
                oldX + directionOffsets[oldDirection].dx,
                oldY + directionOffsets[oldDirection].dy);

            markTileDirty(
                player->x + directionOffsets[direction].dx,
                player->y + directionOffsets[direction].dy);

            // This detector reads the active map, so the dungeon now uses
            // the same range and line-of-sight rules as the forest.
            if (!isMultiplayerExplorationActive()) checkForCombat();

            return true;
        }

        //--------------------------------------------------
        // Wall
        //--------------------------------------------------

        case TILE_WALL:
        case TILE_ENTRANCE_DECOR_WALL:
        case TILE_PILLAR:
        case TILE_STATUE:
        case TILE_WOODEN_CHAIR:
        case TILE_WOODEN_DRAWERS:
        case TILE_BELL_LOW:
        case TILE_BELL_MID:
        case TILE_BELL_HIGH:

            playSound(SoundEffect::BUMP);
            return false;

        case TILE_BRAZIER:
            return resolveBrazierMovementAttempt(*player, targetX, targetY);

        //--------------------------------------------------
        // Door
        //--------------------------------------------------

        case TILE_DOOR:
        {
            if (combat.active && friendlyCost + 1 > player->turn.movementRemaining)
                return false;
            if (!allowRoomTransition)
            {
                playSound(SoundEffect::BUMP);
                return false;
            }
            // Leaving the room while combat owns the current entity list
            // would discard its combatants. Forest exploration has no room
            // transition escape route, so keep dungeon combat locked to the
            // active map until it ends.
            if (combat.active
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
                && !pfme::runtime::nativeRoomsActive()
#endif
            )
            {
                playSound(SoundEffect::BUMP);
                return false;
            }

            uint8_t nextRoom = 255;
            Direction doorDirection = DIR_NORTH;

            if (targetY == 0)
            {
                nextRoom = room.north;
                doorDirection = DIR_NORTH;
            }
            else if (targetY == ROOM_HEIGHT - 1)
            {
                nextRoom = room.south;
                doorDirection = DIR_SOUTH;
            }
            else if (targetX == 0)
            {
                nextRoom = room.west;
                doorDirection = DIR_WEST;
            }
            else if (targetX == ROOM_WIDTH - 1)
            {
                nextRoom = room.east;
                doorDirection = DIR_EAST;
            }

            if (nextRoom != 255)
            {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
                if (pfme::runtime::nativeRoomsActive() &&
                    !pfme::runtime::allowNativeRoomTransition(
                        dungeon, nextRoom))
                {
                    playSound(SoundEffect::BUMP);
                    return false;
                }
#endif
                if (!tryUnlockCurrentRiddleExit(doorDirection))
                {
                    playSound(SoundEffect::BUMP);
                    return false;
                }
                if (!tryUnlockCurrentBellExit(doorDirection))
                {
                    playSound(SoundEffect::BUMP);
                    return false;
                }
                if (!tryUnlockCurrentNumberPuzzleExit(doorDirection))
                {
                    playSound(SoundEffect::BUMP);
                    return false;
                }
                if (!tryUnlockCurrentBrazierPuzzleExit(doorDirection))
                {
                    playSound(SoundEffect::BUMP);
                    return false;
                }
                if (dungeon.currentRoom == dungeon.bossRoom &&
                    nextRoom == dungeon.treasureRoom &&
                    !dungeon.rooms[dungeon.bossRoom].completed)
                {
                    setGameMessage("Defeat the enemies first!");
                    playSound(SoundEffect::BUMP);
                    return false;
                }
                // The player Character remains global while loadRoom() swaps
                // the active view to the destination room's persistent
                // occupants. Preserve all runtime character changes first.
                ::player = player->character;

                dungeon.currentRoom = nextRoom;
                bool roomLoaded = false;
                if (targetY == 0)
                    roomLoaded = loadRoom(dungeon, ENTRY_SOUTH);
                else if (targetY == ROOM_HEIGHT - 1)
                    roomLoaded = loadRoom(dungeon, ENTRY_NORTH);
                else if (targetX == 0)
                    roomLoaded = loadRoom(dungeon, ENTRY_EAST);
                else if (targetX == ROOM_WIDTH - 1)
                    roomLoaded = loadRoom(dungeon, ENTRY_WEST);

                if (!roomLoaded)
                {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
                    if (!pfme::runtime::consumeNativeCohesionRejection())
#endif
                        setGameMessage("Could not leave room.");
                    playSound(SoundEffect::BUMP);
                    return false;
                }

                if (combat.active && friendlyCost)
                {
                    Entity* arrived = getActiveMapPlayer();
                    if (arrived) spendMovementCost(*arrived, static_cast<uint8_t>(friendlyCost));
                }
                // Repaint the destination map, otherwise the old player's
                // transparent sprite can remain visible beneath the room.
                backgroundNeedsRedraw = true;
                redrawType = REDRAW_FULL;
                needsRedraw = true;

                roomChanged = true;

                return true;
            }

            break;
        }

        //--------------------------------------------------
        // Unknown tile.
        //--------------------------------------------------

        default:
            return false;
    }

    return false;
}

static bool tryMoveForestPlayer(Entity* player, Direction direction)
{
    if (player == nullptr)
        return false;

    if (player->character.health.currentHP <= 0 ||
        player->character.state != STATE_ALIVE)
    {
        return false;
    }

    //--------------------------------------------------
    // Redraw facing tiles.
    //--------------------------------------------------

    markTileDirty(
        player->x + directionOffsets[direction].dx,
        player->y + directionOffsets[direction].dy);

    markTileDirty(
        player->x + directionOffsets[direction].dx,
        player->y + directionOffsets[direction].dy);

    int oldX = player->x;
    int oldY = player->y;
    Direction oldDirection = direction;

    int targetX =
        player->x + directionOffsets[direction].dx;

    int targetY =
        player->y + directionOffsets[direction].dy;

    if (combat.active &&
        (!combat.waitingForPlayer ||
         !canCharacterAct(player->character)))
    {
        return false;
    }

    bool standHandled = false;
    if (!handlePlayerStandAttempt(*player, standHandled))
        return false;

    if (standHandled)
        return true;

    //--------------------------------------------------
    // Stay inside the map.
    //--------------------------------------------------

    if (targetX < 0 || targetX >= FOREST_WIDTH ||
        targetY < 0 || targetY >= FOREST_HEIGHT)
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    unsigned friendlyCost = 0;
    if (!resolveFriendlyPassThrough(*player, direction, targetX, targetY, friendlyCost)) return false;

    //--------------------------------------------------
    // Collision check.
    //--------------------------------------------------

    if (!canPlayerMoveTo(targetX, targetY))
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    //--------------------------------------------------
    // Combat movement restrictions.
    //--------------------------------------------------

    if (combat.active)
    {
        if (!combat.waitingForPlayer ||
            !canCharacterAct(player->character))
            return false;

        if (player->turn.movementRemaining == 0) {
            playSound(SoundEffect::BUMP);
            return false;
        }
    }

    const uint8_t resolvedMovementCost =
        friendlyCost + getMovementCost(*player, targetX, targetY);

    if (combat.active &&
        !canAffordMovementCost(*player, resolvedMovementCost))
    {
        playSound(SoundEffect::BUMP);
        return false;
    }

    //--------------------------------------------------
    // Move player.
    //--------------------------------------------------

    player->x = targetX;
    player->y = targetY;
    triggerEntityWalkPose(*player);

    //--------------------------------------------------
    // Consume one square of movement.
    //--------------------------------------------------

    finishPlayerMovement(
        *player, targetX, targetY, resolvedMovementCost);

    //--------------------------------------------------
    // Redraw tiles.
    //--------------------------------------------------

    markTileDirty(oldX, oldY);
    markTileDirty(player->x, player->y);

    markTileDirty(
        oldX + directionOffsets[oldDirection].dx,
        oldY + directionOffsets[oldDirection].dy);

    markTileDirty(
        player->x + directionOffsets[direction].dx,
        player->y + directionOffsets[direction].dy);

    Serial.print("Player moved to: ");
    Serial.print(player->x);
    Serial.print(", ");
    Serial.println(player->y);

    //--------------------------------------------------
    // Enter combat if enemies are nearby.
    //--------------------------------------------------

    if (!isMultiplayerExplorationActive()) checkForCombat();

    return true;
}

bool canPlayerMoveTo(int x, int y)
{
    //--------------------------------------------------
    // Stay inside the map.
    //--------------------------------------------------

    if (x < 0 || x >= FOREST_WIDTH ||
        y < 0 || y >= FOREST_HEIGHT)
    {
        return false;
    }

    //--------------------------------------------------
    // Trees block movement.
    //--------------------------------------------------

    if (getForestTile(x, y) == TILE_TREE)
    {
        return false;
    }

    //--------------------------------------------------
    // Monsters block movement.
    //--------------------------------------------------

    Entity* entity = getEntityAt(
    forestEntities,
    forestEntityCount,
    x,
    y);

    if (entity != nullptr &&
        (entity->type == ENTITY_MONSTER || entity->type == ENTITY_PLAYER ||
         isDroppedWorldItem(*entity)))
    {
        return false;
    }

    return true;
}
