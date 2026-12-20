#include "entitytraits.h"

#include "entities.h"
#include "characters/conditions.h"

uint8_t getEffectiveHitDice(const Entity& entity)
{
    if (entity.type == ENTITY_MONSTER && entity.monster != nullptr &&
        entity.monster->hitDice > 0)
    {
        return getMonsterVariantHitDice(*entity.monster,
            entity.monsterVariant);
    }

    return entity.character.level > 0 ? entity.character.level : 1;
}

int getEntityArmorClass(const Entity& entity, int dodgeBonus)
{
    if (entity.type == ENTITY_MONSTER && entity.monster != nullptr)
    {
        const Armor* armor = getEquippedArmor(entity.character);
        const int worn = armor != nullptr ? armor->armorBonus : 0;
        const int magic = getConditionArmorBonus(entity.character);
        const int progressionAC = monsterVariantProgressionFor(
            *entity.monster, entity.monsterVariant).armorClass;
        const Condition* charge = getCondition(entity.character,
            CONDITION_BULETTE_CHARGING);
        return entity.monster->armorClass + progressionAC + dodgeBonus +
            (magic > worn ? magic - worn : 0) +
            (charge ? charge->modifiers.acBonus : 0);
    }

    return getArmorClass(entity.character, dodgeBonus);
}

int getEntitySavingThrowBonus(const Entity& entity, SaveType saveType)
{
    const Character& character = entity.character;
    if (saveType == SAVE_NONE) return 0;
    if (entity.type == ENTITY_MONSTER && entity.monster != nullptr &&
        (entity.monsterVariant != MONSTER_STANDARD ||
         entity.monsterID >= MONSTER_HOBGOBLIN_WARLORD))
    {
        const int base = saveType == SAVE_FORTITUDE
            ? entity.monster->fortitude
            : saveType == SAVE_REFLEX
                ? entity.monster->reflex : entity.monster->will;
        return base + monsterVariantProgressionFor(*entity.monster,
            entity.monsterVariant).savingThrow +
            getConditionSaveModifier(character) -
            (saveType == SAVE_REFLEX && hasCondition(character,
                CONDITION_PARTIAL_PETRIFICATION) ? 2 : 0) -
            (saveType == SAVE_WILL &&
             hasCondition(character, CONDITION_MENTAL_IMPAIRMENT) ? 2 : 0);
    }
    const int base = saveType == SAVE_FORTITUDE
        ? getFortitudeSave(character)
        : saveType == SAVE_REFLEX
            ? getReflexSave(character) : getWillSave(character);
    return base + getConditionSaveModifier(character);
}

bool canSee(const Entity& entity)
{
    if (entity.type == ENTITY_MONSTER && entity.monster != nullptr &&
        entity.monster->sightless)
    {
        return false;
    }

    return !hasCondition(entity.character, CONDITION_BLINDED);
}

bool isImmuneToWeb(const Entity& entity)
{
    return entity.type == ENTITY_MONSTER &&
           (entity.monsterID == MONSTER_GIANT_SPIDER ||
            entity.monsterID == MONSTER_GIANT_SPIDER_QUEEN ||
            entity.monsterID == MONSTER_ETTERCAP ||
            entity.monsterID == MONSTER_DRIDER);
}

bool isUndeadCreature(const Entity& entity)
{
    return isUndead(entity.character);
}

bool isUndead(const Character& character)
{
    return isUndeadCreatureType(character.creatureType);
}

bool isUndeadCreatureType(CreatureType creatureType)
{
    switch (creatureType)
    {
        case CREATURE_SKELETON:
        case CREATURE_ZOMBIE:
        case CREATURE_UNDEAD:
            return true;

        default:
            return false;
    }
}
