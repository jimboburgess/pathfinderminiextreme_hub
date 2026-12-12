#ifndef PATHFINDERMINIEXTREME_025_COMBATPOLICY_H
#define PATHFINDERMINIEXTREME_025_COMBATPOLICY_H

#include <stdint.h>

#include "characters/combat_rules.h"
#include "characters/conditions.h"
#include "data/entities.h"

inline uint8_t getIterativeAttackCount(int bab)
{
    return calculateIterativeAttackCount(bab);
}

inline int getIterativeBAB(int bab, uint8_t attackIndex)
{
    return calculateIterativeAttackBAB(bab, attackIndex);
}

inline int getSequenceAttackBAB(int bab, uint8_t attackIndex,
                                uint8_t bonusAttackCount)
{
    return calculateSequenceAttackBAB(bab, attackIndex, bonusAttackCount);
}

inline bool isNaturalWeaponItem(ItemID itemID)
{
    return (itemID >= ITEM_BITE && itemID <= ITEM_PSEUDOPOD) ||
           itemID == ITEM_SMALL_BITE || itemID == ITEM_SPECTRAL_TOUCH;
}

inline bool canMakeFullAttack(const Entity& attacker)
{
    return !attacker.turn.moveActionUsed &&
           (attacker.turn.fiveFootStepUsed ||
            attacker.turn.movementRemaining >= getEffectiveSpeed(attacker.character));
}

inline bool shouldContinueIterativeAttack(
    uint8_t attackIndex,
    uint8_t attackCount,
    bool targetActive,
    bool targetAlive)
{
    return targetActive && targetAlive && attackIndex + 1 < attackCount;
}

inline bool isHostileMonsterForCombat(const Entity& entity)
{
    return entity.active && entity.type == ENTITY_MONSTER &&
           entity.character.team == TEAM_MONSTER &&
             !((entity.monsterID == MONSTER_ABOLETH ||
                entity.monsterID == MONSTER_ANCIENT_ABOLETH) &&
             hasCondition(entity.character, CONDITION_ABOLETH_IMAGE));
}

inline bool isLivingHostileForCombat(const Entity& entity)
{
    return isHostileMonsterForCombat(entity) &&
           entity.character.state == STATE_ALIVE;
}

inline bool shouldMonsterJoinCombatRoster(const Entity& entity)
{
    return isLivingHostileForCombat(entity);
}

inline bool reinforcementMayAct(
    const Entity& entity,
    uint8_t combatRound)
{
    return entity.reinforcementJoinedRound == 0 ||
           combatRound > entity.reinforcementJoinedRound;
}

inline bool shouldMonsterRunCombatAI(const Entity& entity)
{
    return isLivingHostileForCombat(entity) && entity.awareOfPlayer;
}

inline uint8_t buildCombatRoster(
    Entity entities[],
    uint8_t entityCount,
    Entity* player,
    Entity* roster[],
    uint8_t rosterCapacity)
{
    if (entities == nullptr || roster == nullptr || rosterCapacity == 0)
        return 0;

    uint8_t rosterCount = 0;

    for (uint8_t i = 0; i < entityCount && rosterCount < rosterCapacity; ++i)
    {
        Entity& entity = entities[i];
        if (entity.active && entity.type == ENTITY_PLAYER &&
            entity.character.team == TEAM_PLAYER &&
            entity.character.state == STATE_ALIVE)
        {
            roster[rosterCount++] = &entity;
        }
    }

    bool playerIncluded = false;
    for (uint8_t i = 0; i < rosterCount; ++i)
        if (roster[i] == player) playerIncluded = true;
    if (!playerIncluded && player != nullptr && player->active &&
        player->type == ENTITY_PLAYER &&
        player->character.team == TEAM_PLAYER &&
        player->character.state == STATE_ALIVE &&
        rosterCount < rosterCapacity)
    {
        roster[rosterCount++] = player;
    }

    for (uint8_t i = 0; i < entityCount && rosterCount < rosterCapacity; i++)
    {
        if (&entities[i] == player ||
            !shouldMonsterJoinCombatRoster(entities[i]))
        {
            continue;
        }

        roster[rosterCount++] = &entities[i];
    }

    return rosterCount;
}

inline uint8_t countLivingHostilesInCombatRoster(
    Entity* const roster[],
    uint8_t rosterCount)
{
    uint8_t enemyCount = 0;

    for (uint8_t i = 0; i < rosterCount; i++)
    {
        if (roster[i] != nullptr && isLivingHostileForCombat(*roster[i]))
            enemyCount++;
    }

    return enemyCount;
}

inline bool combatRosterHasBoss(
    Entity* const roster[],
    uint8_t rosterCount)
{
    if (roster == nullptr)
        return false;

    for (uint8_t i = 0; i < rosterCount; i++)
    {
        const Entity* entity = roster[i];
        if (entity != nullptr && isLivingHostileForCombat(*entity) &&
            entity->monster != nullptr && entity->monster->isBoss)
        {
            return true;
        }
    }

    return false;
}

inline void resetCombatAbilityUsage(
    Entity* const roster[],
    uint8_t rosterCount)
{
    if (roster == nullptr)
        return;

    for (uint8_t i = 0; i < rosterCount; i++)
    {
        if (roster[i] != nullptr)
        {
            roster[i]->turn.oncePerCombatAbilityUsed = false;
            roster[i]->turn.monsterRuntimeFlags = 0;
        }
    }
}

inline bool shouldContinueCombatAfterOpeningAttack(
    bool wasAmbush,
    bool targetDefeated,
    bool anotherMonsterDetectedPlayer,
    uint8_t livingEnemiesInRoster = 0)
{
    return livingEnemiesInRoster > 0 || !wasAmbush || !targetDefeated ||
           anotherMonsterDetectedPlayer;
}

inline bool qualifiesForSneakAttack(
    const Entity& attacker,
    const Entity& target)
{
    return attacker.active && target.active &&
           attacker.character.state == STATE_ALIVE &&
           target.character.state == STATE_ALIVE &&
           target.character.creatureType != CREATURE_OOZE &&
           attacker.character.characterClass == CLASS_ROGUE &&
           attacker.character.team != TEAM_NEUTRAL &&
           target.character.team != TEAM_NEUTRAL &&
           attacker.character.team != target.character.team &&
           hasCondition(target.character, CONDITION_FLAT_FOOTED);
}

inline bool isImmuneToCriticalHits(const Entity& target)
{
    return target.character.creatureType == CREATURE_OOZE;
}

#endif
