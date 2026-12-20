//
// Created by james on 7/25/2026.
//

#include "conditions.h"

#include "characters.h"
#include "data/dice.h"
#include "dungeon/aberrationabilities.h"

namespace {
bool isSuppressibleMagicalBuff(ConditionType type) {
    switch (type) {
        case CONDITION_BLESSED: case CONDITION_HASTED:
        case CONDITION_BLUR: case CONDITION_MAGE_ARMOR:
        case CONDITION_BARKSKIN: case CONDITION_BUFF_AC:
        case CONDITION_BUFF_ATTACK: case CONDITION_BUFF_SAVE:
        case CONDITION_BULLS_STRENGTH: case CONDITION_CATS_GRACE:
        case CONDITION_EAGLES_SPLENDOR: case CONDITION_OWLS_WISDOM:
        case CONDITION_DIVINE_FAVOR: case CONDITION_SHIELD_OF_FAITH:
        case CONDITION_HEROISM: case CONDITION_SHIELD:
        case CONDITION_BEARS_ENDURANCE: case CONDITION_FOXS_CUNNING:
        case CONDITION_PROTECTION_FROM_EVIL:
        case CONDITION_POTION_INVISIBLE: case CONDITION_WATER_BREATHING:
            return true;
        default: return false;
    }
}
}

namespace
{
ConditionModifiers getLegacyModifiers(ConditionType type, int value)
{
    ConditionModifiers modifiers;
    switch (type)
    {
        case CONDITION_BLESSED:
        case CONDITION_BUFF_ATTACK: modifiers.attackBonus = value; break;
        case CONDITION_BUFF_AC:
        case CONDITION_MAGE_ARMOR:
        case CONDITION_SHIELD:
        case CONDITION_BARKSKIN:
        case CONDITION_SHIELD_OF_FAITH: modifiers.acBonus = value; break;
        case CONDITION_HASTED:
            modifiers.attackBonus = 1;
            modifiers.acBonus = 1;
            modifiers.speedBonus = 6;
            modifiers.bonusAttacks = 1;
            break;
        case CONDITION_BULLS_STRENGTH: modifiers.strBonus = value; break;
        case CONDITION_CATS_GRACE: modifiers.dexBonus = value; break;
        case CONDITION_BEARS_ENDURANCE: modifiers.conBonus = value; break;
        case CONDITION_FOXS_CUNNING: modifiers.intBonus = value; break;
        case CONDITION_EAGLES_SPLENDOR: modifiers.chaBonus = value; break;
        case CONDITION_OWLS_WISDOM: modifiers.wisBonus = value; break;
        case CONDITION_DIVINE_FAVOR:
            modifiers.attackBonus = value;
            modifiers.damageBonus = value;
            break;
        case CONDITION_HEROISM:
            modifiers.attackBonus = value;
            modifiers.saveBonus = value;
            break;
        case CONDITION_BANE:
            modifiers.attackBonus = -value;
            modifiers.saveBonus = -value;
            break;
        case CONDITION_ENFEEBLED: modifiers.strBonus = -value; break;
        case CONDITION_BUFF_SAVE: modifiers.saveBonus = value; break;
        case CONDITION_POISONED: modifiers.attackBonus = -value; break;
        case CONDITION_SICKENED:
            modifiers.attackBonus = -2;
            modifiers.damageBonus = -2;
            modifiers.saveBonus = -2;
            break;
        case CONDITION_LIFE_DRAIN:
            modifiers.attackBonus = -2;
            modifiers.saveBonus = -2;
            break;
        case CONDITION_PARTIAL_PETRIFICATION:
            modifiers.attackBonus = -2;
            break;
        case CONDITION_BLINDED: modifiers.attackBonus = -2; modifiers.acBonus = -2; break;
        case CONDITION_GRAPPLED:
            modifiers.attackBonus = -2;
            modifiers.dexBonus = -4;
            break;
        default: break;
    }
    return modifiers;
}

ConditionModifiers slowingVenomModifiers(const Character& character,
                                         uint8_t stage)
{
    ConditionModifiers modifiers;
    const int baseSpeed = character.speed > 0 ? character.speed : 30;
    modifiers.speedBonus = static_cast<int8_t>(stage >= 2
        ? -(baseSpeed / 2) : -(baseSpeed / 4));
    return modifiers;
}

void accumulateModifiers(ConditionModifiers& result,
                         const ConditionModifiers& value)
{
    result.attackBonus += value.attackBonus; result.damageBonus += value.damageBonus;
    result.acBonus += value.acBonus; result.saveBonus += value.saveBonus;
    result.strBonus += value.strBonus; result.dexBonus += value.dexBonus;
    result.conBonus += value.conBonus; result.intBonus += value.intBonus;
    result.wisBonus += value.wisBonus; result.chaBonus += value.chaBonus;
    result.speedBonus += value.speedBonus; result.bonusAttacks += value.bonusAttacks;
}

void logPoisonApplied(int rounds)
{
    Serial.print("POISONED applied: ");
    Serial.print(rounds);
    Serial.println(" rounds");
}
}

bool isValidConditionType(ConditionType type)
{
    return type > CONDITION_NONE && type < CONDITION_MAX;
}

bool canReceiveCondition(
    const Character& character,
    ConditionType type)
{
    if (!isValidConditionType(type))
        return false;

    if ((character.creatureType == CREATURE_SKELETON ||
         character.creatureType == CREATURE_ZOMBIE ||
         character.creatureType == CREATURE_UNDEAD) &&
        (type == CONDITION_SLEEPING || type == CONDITION_POISONED ||
         type == CONDITION_SLOWING_VENOM || type == CONDITION_DISEASED ||
         type == CONDITION_PARALYZED || type == CONDITION_SICKENED ||
         type == CONDITION_LIFE_DRAIN || type == CONDITION_FRIGHTENED ||
         type == CONDITION_CONFUSED ||
         type == CONDITION_MENTAL_IMPAIRMENT))
    {
        return false;
    }

    if (character.creatureType == CREATURE_OOZE &&
        (type == CONDITION_SLEEPING || type == CONDITION_POISONED ||
         type == CONDITION_SLOWING_VENOM || type == CONDITION_DISEASED ||
         type == CONDITION_PARALYZED || type == CONDITION_STUNNED ||
         type == CONDITION_SICKENED || type == CONDITION_FRIGHTENED ||
         type == CONDITION_BLINDED || type == CONDITION_BANE ||
         type == CONDITION_CONFUSED ||
         type == CONDITION_MENTAL_IMPAIRMENT))
        return false;

    if (character.creatureType == CREATURE_TARRASQUE &&
        (type == CONDITION_SLEEPING || type == CONDITION_POISONED ||
         type == CONDITION_SLOWING_VENOM || type == CONDITION_DISEASED ||
         type == CONDITION_PARALYZED || type == CONDITION_STUNNED ||
         type == CONDITION_FRIGHTENED || type == CONDITION_CONFUSED ||
         type == CONDITION_MENTAL_IMPAIRMENT || type == CONDITION_BANE ||
         type == CONDITION_ENFEEBLED ||
         type == CONDITION_PARTIAL_PETRIFICATION ||
         type == CONDITION_FULL_PETRIFICATION))
        return false;

    return true;
}

bool hasCondition(const Character& character, ConditionType type)
{
    return getCondition(character, type) != nullptr;
}

Condition* getCondition(Character& character, ConditionType type)
{
    if (!isValidConditionType(type))
        return nullptr;

    for (uint8_t i = 0; i < character.conditions.count; i++)
    {
        Condition& condition = character.conditions.conditions[i];

        if (condition.type == type)
            return &condition;
    }

    return nullptr;
}

const Condition* getCondition(const Character& character,
                              ConditionType type)
{
    if (!isValidConditionType(type))
        return nullptr;

    for (uint8_t i = 0; i < character.conditions.count; i++)
    {
        const Condition& condition = character.conditions.conditions[i];

        if (condition.type == type)
            return &condition;
    }

    return nullptr;
}

bool addCondition(Character& character,
                  ConditionType type,
                  int value,
                  int rounds)
{
    if (!addCondition(character, type, getLegacyModifiers(type, value), rounds))
        return false;

    Condition* condition = getCondition(character, type);
    if (condition != nullptr)
        condition->value = value;
    return condition != nullptr;
}

bool addCondition(Character& character,
                  ConditionType type,
                  const ConditionModifiers& modifiers,
                  int rounds)
{
    if (!canReceiveCondition(character, type) || rounds < 0)
        return false;

    int duration = rounds;
    Condition* existing = getCondition(character, type);

    if (existing != nullptr)
    {
        existing->value = 0;
        existing->modifiers = modifiers;

        // A zero duration represents a condition that must be explicitly
        // removed. Otherwise, retain the longer of the two durations.
        if (existing->roundsRemaining == 0 || duration == 0)
            existing->roundsRemaining = 0;
        else if (duration > existing->roundsRemaining)
            existing->roundsRemaining = duration;

        if (type == CONDITION_POISONED)
            logPoisonApplied(rounds);

        return true;
    }

    if (character.conditions.count >= MAX_CONDITIONS_PER_CHARACTER)
        return false;

    Condition& condition =
        character.conditions.conditions[character.conditions.count++];
    condition.type = type;
    condition.value = 0;
    condition.roundsRemaining = duration;
    condition.modifiers = modifiers;

    if (type == CONDITION_BEARS_ENDURANCE && modifiers.conBonus > 0)
    {
        const int bonusHP = (modifiers.conBonus / 2) *
            (character.level > 0 ? character.level : 1);
        character.health.maxHP += bonusHP;
        character.health.currentHP += bonusHP;
    }

    if (type == CONDITION_POISONED)
        logPoisonApplied(rounds);

    return true;
}

bool removeCondition(Character& character, ConditionType type)
{
    if (!isValidConditionType(type))
        return false;

    for (uint8_t i = 0; i < character.conditions.count; i++)
    {
        if (character.conditions.conditions[i].type != type)
            continue;

        if (type == CONDITION_BEARS_ENDURANCE)
        {
            const int bonusHP =
                (character.conditions.conditions[i].modifiers.conBonus / 2) *
                (character.level > 0 ? character.level : 1);
            character.health.maxHP -= bonusHP;
            character.health.currentHP -= bonusHP;
            if (character.health.currentHP < 0)
                character.health.currentHP = 0;
        }

        for (uint8_t j = i; j + 1 < character.conditions.count; j++)
        {
            character.conditions.conditions[j] =
                character.conditions.conditions[j + 1];
        }

        character.conditions.count--;
        character.conditions.conditions[character.conditions.count] =
            Condition{};

        if (type == CONDITION_POISONED)
            Serial.println("POISON removed");

        return true;
    }

    return false;
}

bool curePoison(Character& character)
{
    const bool poisoned = hasCondition(character, CONDITION_POISONED) ||
        hasCondition(character, CONDITION_SLOWING_VENOM) ||
        getPoisonAffliction(character) != nullptr;
    if (!poisoned)
        return false;

    removeCondition(character, CONDITION_POISONED);
    removeCondition(character, CONDITION_SLOWING_VENOM);
    character.conditions.poison = PoisonAffliction{};
    return true;
}

bool applySlowingVenom(Character& character, uint8_t saveDC)
{
    if (saveDC == 0 || !canReceiveCondition(character, CONDITION_SLOWING_VENOM))
        return false;
    PoisonAffliction& poison = character.conditions.poison;
    poison.type = POISON_SLOWING_VENOM;
    poison.stage = 1;
    poison.roundsUntilSave = 10;
    poison.saveDC = saveDC;
    return addCondition(character, CONDITION_SLOWING_VENOM,
                        slowingVenomModifiers(character, poison.stage), 0);
}

const PoisonAffliction* getPoisonAffliction(const Character& character)
{
    return character.conditions.poison.type == POISON_NONE
        ? nullptr : &character.conditions.poison;
}

bool addTimedDamageEffect(Character& character,
                          const TimedDamageEffect& effect)
{
    if (effect.damageType == 0 || effect.diceCount == 0 ||
        effect.diceSides == 0 || effect.roundsRemaining == 0)
        return false;

    for (uint8_t i = 0; i < character.conditions.timedDamageCount; i++)
    {
        TimedDamageEffect& existing = character.conditions.timedDamage[i];
        if (existing.sourceAbility == effect.sourceAbility &&
            existing.damageType == effect.damageType)
        {
            existing = effect;
            return true;
        }
    }

    if (character.conditions.timedDamageCount >= MAX_TIMED_DAMAGE_EFFECTS)
        return false;

    character.conditions.timedDamage[
        character.conditions.timedDamageCount++] = effect;
    return true;
}

bool addEnergyResistance(Character& character,
                         uint8_t damageType,
                         int amount,
                         int rounds)
{
    if (damageType == 0 || amount <= 0 || rounds <= 0)
        return false;

    for (uint8_t i = 0; i < character.conditions.energyResistanceCount; i++)
    {
        EnergyResistance& existing = character.conditions.energyResistances[i];
        if (existing.damageType == damageType)
        {
            if (amount > existing.amount)
                existing.amount = amount;
            if (rounds > existing.roundsRemaining)
                existing.roundsRemaining = rounds;
            return true;
        }
    }

    if (character.conditions.energyResistanceCount >= MAX_ENERGY_RESISTANCES)
        return false;

    EnergyResistance& resistance = character.conditions.energyResistances[
        character.conditions.energyResistanceCount++];
    resistance.damageType = damageType;
    resistance.amount = amount;
    resistance.roundsRemaining = rounds;
    return true;
}

int getEnergyResistance(const Character& character, uint8_t damageType)
{
    int highest = 0;
    for (uint8_t i = 0; i < character.conditions.energyResistanceCount; i++)
    {
        const EnergyResistance& resistance =
            character.conditions.energyResistances[i];
        if (resistance.damageType == damageType && resistance.amount > highest)
            highest = resistance.amount;
    }
    return highest;
}

bool addEnergyProtection(Character& character,
                         uint8_t damageType,
                         int amount,
                         int rounds)
{
    if (damageType == 0 || amount <= 0 || rounds <= 0)
        return false;

    for (uint8_t i = 0; i < character.conditions.energyProtectionCount; i++)
    {
        EnergyProtection& existing = character.conditions.energyProtections[i];
        if (existing.damageType == damageType)
        {
            if (amount > existing.remainingAbsorption)
                existing.remainingAbsorption = amount;
            if (rounds > existing.roundsRemaining)
                existing.roundsRemaining = rounds;
            return true;
        }
    }

    if (character.conditions.energyProtectionCount >= MAX_ENERGY_PROTECTIONS)
        return false;

    EnergyProtection& protection = character.conditions.energyProtections[
        character.conditions.energyProtectionCount++];
    protection.damageType = damageType;
    protection.remainingAbsorption = amount;
    protection.roundsRemaining = rounds;
    return true;
}

int getEnergyProtection(const Character& character, uint8_t damageType)
{
    for (uint8_t i = 0; i < character.conditions.energyProtectionCount; i++)
    {
        const EnergyProtection& protection =
            character.conditions.energyProtections[i];
        if (protection.damageType == damageType)
            return protection.remainingAbsorption;
    }
    return 0;
}

int absorbEnergyProtection(Character& character,
                           uint8_t damageType,
                           int incomingDamage)
{
    if (incomingDamage <= 0 || damageType == 0)
        return 0;

    for (uint8_t i = 0; i < character.conditions.energyProtectionCount; i++)
    {
        EnergyProtection& protection = character.conditions.energyProtections[i];
        if (protection.damageType != damageType)
            continue;

        const int absorbed = incomingDamage < protection.remainingAbsorption
            ? incomingDamage : protection.remainingAbsorption;
        protection.remainingAbsorption -= absorbed;
        if (protection.remainingAbsorption == 0)
        {
            for (uint8_t j = i;
                 j + 1 < character.conditions.energyProtectionCount; j++)
            {
                character.conditions.energyProtections[j] =
                    character.conditions.energyProtections[j + 1];
            }
            character.conditions.energyProtectionCount--;
            character.conditions.energyProtections[
                character.conditions.energyProtectionCount] = {};
        }
        return absorbed;
    }
    return 0;
}

int applyEnergyMitigation(Character& character,
                          uint8_t damageType,
                          int incomingDamage)
{
    if (incomingDamage <= 0)
        return 0;
    if (character.creatureType == CREATURE_TARRASQUE &&
        (damageType == DAMAGE_FIRE || damageType == DAMAGE_ACID))
        return 0;

    incomingDamage -= absorbEnergyProtection(
        character, damageType, incomingDamage);
    incomingDamage -= getEnergyResistance(character, damageType);
    return incomingDamage > 0 ? incomingDamage : 0;
}

void clearConditions(Character& character)
{
    character.conditions = ConditionData{};
}

void updateConditionsAfterDamage(Character& character, int damage)
{
    if (damage > 0)
        removeCondition(character, CONDITION_SLEEPING);
}

void tickConditions(Character& character)
{
    for (uint8_t i = 0; i < character.conditions.count;)
    {
        Condition& condition = character.conditions.conditions[i];

        if (condition.type == CONDITION_PARTIAL_PETRIFICATION ||
            condition.type == CONDITION_FULL_PETRIFICATION) {
            ++i;
            continue;
        }

        if (condition.roundsRemaining > 0)
        {
            condition.roundsRemaining--;

            if (condition.type == CONDITION_POISONED)
            {
                Serial.print("POISON tick: ");
                Serial.print(condition.roundsRemaining);
                Serial.println(" rounds remaining");
            }

            if (condition.roundsRemaining == 0)
            {
                removeCondition(character, condition.type);
                continue;
            }
        }

        i++;
    }

    for (uint8_t i = 0; i < character.conditions.energyResistanceCount;)
    {
        EnergyResistance& resistance =
            character.conditions.energyResistances[i];
        if (--resistance.roundsRemaining == 0)
        {
            for (uint8_t j = i; j + 1 < character.conditions.energyResistanceCount; j++)
                character.conditions.energyResistances[j] =
                    character.conditions.energyResistances[j + 1];
            character.conditions.energyResistanceCount--;
            character.conditions.energyResistances[
                character.conditions.energyResistanceCount] = {};
            continue;
        }
        i++;
    }

    for (uint8_t i = 0; i < character.conditions.energyProtectionCount;)
    {
        EnergyProtection& protection =
            character.conditions.energyProtections[i];
        if (--protection.roundsRemaining == 0)
        {
            for (uint8_t j = i;
                 j + 1 < character.conditions.energyProtectionCount; j++)
            {
                character.conditions.energyProtections[j] =
                    character.conditions.energyProtections[j + 1];
            }
            character.conditions.energyProtectionCount--;
            character.conditions.energyProtections[
                character.conditions.energyProtectionCount] = {};
            continue;
        }
        i++;
    }
}

PetrificationTurnResult resolvePetrificationTurn(Character& character,
                                                int saveRoll)
{
    PetrificationTurnResult result{};
    Condition* full = getCondition(character, CONDITION_FULL_PETRIFICATION);
    Condition* partial = getCondition(character,
        CONDITION_PARTIAL_PETRIFICATION);
    if (full == nullptr && partial == nullptr) return result;
    result.wasFull = full != nullptr;
    const int recoveryDC = (full != nullptr ? full->value : partial->value) > 0
        ? (full != nullptr ? full->value : partial->value) : 17;
    if (saveRoll + getFortitudeSave(character) +
        getConditionSaveModifier(character) >= recoveryDC) {
        removeCondition(character, CONDITION_FULL_PETRIFICATION);
        removeCondition(character, CONDITION_PARTIAL_PETRIFICATION);
        result.recovered = true;
        return result;
    }
    result.actionPrevented = result.wasFull;
    Condition* active = result.wasFull ? full : partial;
    if (active->roundsRemaining > 0 && --active->roundsRemaining == 0) {
        removeCondition(character, result.wasFull ?
            CONDITION_FULL_PETRIFICATION : CONDITION_PARTIAL_PETRIFICATION);
        result.recovered = true;
    }
    return result;
}

ConditionTurnResult processConditionsAtTurnStart(Character& character)
{
    ConditionTurnResult result;

    if (character.state != STATE_ALIVE)
        return result;

    const PetrificationTurnResult petrification =
        resolvePetrificationTurn(character,
            hasCondition(character, CONDITION_PARTIAL_PETRIFICATION) ||
            hasCondition(character, CONDITION_FULL_PETRIFICATION)
                ? rollDie(20) : 0);

    PoisonAffliction& poison = character.conditions.poison;
    if (poison.type == POISON_SLOWING_VENOM && poison.roundsUntilSave > 0 &&
        --poison.roundsUntilSave == 0)
    {
        const int total = rollDie(20) + getFortitudeSave(character);
        if (total >= poison.saveDC)
        {
            removeCondition(character, CONDITION_SLOWING_VENOM);
            poison = PoisonAffliction{};
            result.poisonRecovered = true;
        }
        else if (poison.stage < 2)
        {
            poison.stage = 2;
            poison.roundsUntilSave = 10;
            addCondition(character, CONDITION_SLOWING_VENOM,
                         slowingVenomModifiers(character, poison.stage), 0);
            result.poisonStageAdvanced = poison.stage;
        }
        else
        {
            poison.roundsUntilSave = 10;
        }
    }

    // Capture action eligibility before durations advance. A one-round
    // disabling condition therefore prevents exactly one turn even though it
    // expires during that turn's start processing.
    result.actionPrevented = petrification.actionPrevented ||
        !canCharacterAct(character);
    // Confusion is brief and never authorizes inventory or travel actions.
    // A one-in-three hesitation consumes this turn; other rolls act normally.
    if (hasCondition(character, CONDITION_CONFUSED) && rollDie(3) == 1)
        result.actionPrevented = true;

    for (uint8_t i = 0; i < character.conditions.timedDamageCount;)
    {
        TimedDamageEffect& effect = character.conditions.timedDamage[i];
        if (result.timedDamageCount < MAX_TIMED_DAMAGE_EFFECTS)
            result.timedDamage[result.timedDamageCount++] = effect;

        effect.roundsRemaining--;
        if (effect.roundsRemaining == 0)
        {
            for (uint8_t j = i; j + 1 < character.conditions.timedDamageCount; j++)
                character.conditions.timedDamage[j] = character.conditions.timedDamage[j + 1];
            character.conditions.timedDamageCount--;
            character.conditions.timedDamage[character.conditions.timedDamageCount] = {};
            continue;
        }
        i++;
    }

    if (hasCondition(character, CONDITION_POISONED))
    {
        result.damage = rollDie(4);
        result.poisonDamage = result.damage;
        result.damageCondition = CONDITION_POISONED;
        character.health.currentHP -= result.damage;
        updateConditionsAfterDamage(character, result.damage);
    }

    bool wasPoisoned = hasCondition(character, CONDITION_POISONED);
    tickConditions(character);
    result.petrificationRecovered = petrification.recovered;
    if (petrification.wasFull && petrification.recovered)
        addCondition(character, CONDITION_PETRIFICATION_IMMUNE, 0, 3);
    result.poisonExpired = wasPoisoned &&
                           !hasCondition(character, CONDITION_POISONED);

    return result;
}

bool canCharacterAct(const Character& character)
{
    if (!isConscious(character))
        return false;

    return !hasCondition(character, CONDITION_FULL_PETRIFICATION) &&
           !hasCondition(character, CONDITION_STUNNED) &&
           !hasCondition(character, CONDITION_PARALYZED) &&
           !hasCondition(character, CONDITION_SLEEPING) &&
           !hasCondition(character, CONDITION_FRIGHTENED);
}

int getConditionAttackModifier(const Character& character)
{
    return getActiveConditionModifiers(character).attackBonus;
}

int getConditionDamageModifier(const Character& character)
{
    return getActiveConditionModifiers(character).damageBonus;
}

ConditionModifiers getActiveConditionModifiers(const Character& character)
{
    ConditionModifiers modifiers;
    const bool suppressed = isCharacterInBeholderAntimagic(character);
    uint8_t count = character.conditions.count;
    if (count > MAX_CONDITIONS_PER_CHARACTER)
        count = MAX_CONDITIONS_PER_CHARACTER;

    for (uint8_t i = 0; i < count; i++)
    {
        if (suppressed && isSuppressibleMagicalBuff(
            character.conditions.conditions[i].type)) continue;
        accumulateModifiers(modifiers, character.conditions.conditions[i].modifiers);
    }
    // Slow prevents temporary extra attacks while leaving ordinary iterative
    // attacks intact. Its normal attack/AC/save penalties still aggregate.
    if (hasCondition(character, CONDITION_SLOWED))
        modifiers.bonusAttacks = 0;
    if (hasCondition(character, CONDITION_FLAT_FOOTED))
    {
        const int dexterity = character.abilities.dexterity;
        const int dexterityModifier = dexterity >= 10
            ? (dexterity - 10) / 2 : (dexterity - 11) / 2;
        if (dexterityModifier > 0)
            modifiers.acBonus -= dexterityModifier;
    }
    return modifiers;
}

int getConditionArmorClassModifier(const Character& character)
{
    return getActiveConditionModifiers(character).acBonus;
}

namespace
{
int getTypedArmorClassBonus(const Character& character, ConditionType type)
{
    if (isCharacterInBeholderAntimagic(character) &&
        isSuppressibleMagicalBuff(type)) return 0;
    const Condition* condition = getCondition(character, type);
    return condition != nullptr ? condition->modifiers.acBonus : 0;
}
}

int getConditionArmorBonus(const Character& character)
{
    return getTypedArmorClassBonus(character, CONDITION_MAGE_ARMOR);
}

int getConditionShieldBonus(const Character& character)
{
    return getTypedArmorClassBonus(character, CONDITION_SHIELD);
}

int getConditionNaturalArmorBonus(const Character& character)
{
    return getTypedArmorClassBonus(character, CONDITION_BARKSKIN);
}

int getConditionDeflectionBonus(const Character& character)
{
    const int faith = getTypedArmorClassBonus(character,
                                             CONDITION_SHIELD_OF_FAITH);
    const int protection = getTypedArmorClassBonus(character,
                                                   CONDITION_PROTECTION_FROM_EVIL);
    return faith > protection ? faith : protection;
}

int getConditionDodgeArmorClassModifier(const Character& character)
{
    return getConditionArmorClassModifier(character) -
        getConditionArmorBonus(character) -
        getConditionShieldBonus(character) -
        getConditionNaturalArmorBonus(character) -
        getTypedArmorClassBonus(character, CONDITION_SHIELD_OF_FAITH) -
        getTypedArmorClassBonus(character, CONDITION_PROTECTION_FROM_EVIL);
}

int getConditionSaveModifier(const Character& character)
{
    return getActiveConditionModifiers(character).saveBonus;
}

const char* getActionAffectingConditionMessage(const Character& character)
{
    if (hasCondition(character, CONDITION_FULL_PETRIFICATION))
        return "You are petrified.";
    if (hasCondition(character, CONDITION_PARTIAL_PETRIFICATION))
        return "Stone slows you (-2 attack/Reflex).";
    if (hasCondition(character, CONDITION_PARALYZED))
        return "You are paralyzed.";
    if (hasCondition(character, CONDITION_FRIGHTENED))
        return "You are frightened.";
    if (hasCondition(character, CONDITION_SICKENED))
        return "You are sickened (-2).";
    if (hasCondition(character, CONDITION_LIFE_DRAIN))
        return "Life drain weakens you (-2).";
    const bool prone = hasCondition(character, CONDITION_PRONE);
    const bool webbed = hasCondition(character, CONDITION_GRAPPLED) ||
        hasCondition(character, CONDITION_WEBBED);

    if (prone && webbed)
        return "You are prone and stuck in the web.";
    if (prone)
        return "You are prone.";
    if (webbed)
        return "You are stuck in the web.";

    return nullptr;
}

