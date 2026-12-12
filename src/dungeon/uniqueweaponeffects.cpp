#include "uniqueweaponeffects.h"

#include <stdio.h>

#include "characters/characters.h"
#include "characters/conditions.h"
#include "data/dice.h"
#include "data/entitytraits.h"
#include "dungeon/abilityresolver.h"

namespace {
constexpr uint8_t WIDOW_VENOM_SAVE_DC = 15;

bool isMagicalBuff(ConditionType type)
{
    switch (type) {
        case CONDITION_BLESSED:
        case CONDITION_HASTED:
        case CONDITION_BLUR:
        case CONDITION_MAGE_ARMOR:
        case CONDITION_BARKSKIN:
        case CONDITION_BUFF_AC:
        case CONDITION_BUFF_ATTACK:
        case CONDITION_BUFF_SAVE:
        case CONDITION_BULLS_STRENGTH:
        case CONDITION_CATS_GRACE:
        case CONDITION_EAGLES_SPLENDOR:
        case CONDITION_OWLS_WISDOM:
        case CONDITION_DIVINE_FAVOR:
        case CONDITION_SHIELD_OF_FAITH:
        case CONDITION_HEROISM:
        case CONDITION_SHIELD:
            return true;
        default:
            return false;
    }
}
}

bool hasActiveMagicalBuff(const Character& character)
{
    for (uint8_t i = 0; i < character.conditions.count; ++i)
        if (isMagicalBuff(character.conditions.conditions[i].type)) return true;
    return character.conditions.energyResistanceCount > 0 ||
           character.conditions.energyProtectionCount > 0;
}

UniqueWeaponHitResult resolveUniqueWeaponHit(const ItemInstance& weapon,
    Character& target, bool confirmedCritical)
{
    UniqueWeaponHitResult result{};
    if (!isValidItemInstance(weapon) || !isUniqueWeapon(weapon.itemID))
        return result;
    result.weaponID = weapon.itemID;
    switch (weapon.itemID) {
        case ITEM_SPELLBREAKER:
            if (hasActiveMagicalBuff(target)) result.bonusDamage = rollDice(1, 6);
            break;
        case ITEM_DAWNBRINGER:
            if (isUndead(target)) result.bonusDamage = rollDice(2, 6);
            break;
        case ITEM_WIDOWS_KISS:
            if (confirmedCritical && !isUndead(target) &&
                !hasCondition(target, CONDITION_POISONED)) {
                const AbilitySavingThrow save = resolveSavingThrow(
                    target, SAVE_FORTITUDE, WIDOW_VENOM_SAVE_DC);
                result.poisonResisted = save.result == SAVE_RESULT_SUCCESS;
                if (!result.poisonResisted)
                    result.poisonApplied = addCondition(
                        target, CONDITION_POISONED, 1, 3);
            }
            break;
        default:
            break;
    }
    return result;
}

void formatUniqueWeaponHit(const UniqueWeaponHitResult& result,
    char* buffer, size_t size)
{
    if (!buffer || size == 0) return;
    buffer[0] = '\0';
    if (result.bonusDamage > 0) {
        const char* reason = result.weaponID == ITEM_SPELLBREAKER
            ? " vs buffs" : " vs undead";
        snprintf(buffer, size, " (+%d%s)", result.bonusDamage, reason);
    } else if (result.poisonApplied)
        snprintf(buffer, size, " (venom applied)");
    else if (result.poisonResisted)
        snprintf(buffer, size, " (venom resisted)");
}
