#include "supernaturalundead.h"

#include "characters/conditions.h"
#include "data/dice.h"
#include "data/entitytraits.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/monstervariants.h"
#include "map/activemap.h"

namespace {
bool livingHostile(const Entity& source, const Entity& target)
{
    return target.active && target.character.state == STATE_ALIVE &&
        source.character.team != target.character.team &&
        target.character.team != TEAM_NEUTRAL &&
        !isUndeadCreature(target);
}

bool failedSave(const Entity& target, SaveType type, int dc, int roll)
{
    return roll != 20 && (roll == 1 ||
        roll + getEntitySavingThrowBonus(target, type) < dc);
}
}

UndeadEffectResult resolveUndeadContact(Entity& attacker, Entity& target,
    int damagingHit, int saveRoll)
{
    if (damagingHit <= 0 || !attacker.active ||
        target.character.state != STATE_ALIVE) return UNDEAD_EFFECT_NONE;
    ConditionType condition = CONDITION_NONE;
    switch (attacker.monsterID) {
        case MONSTER_GHOUL:
        case MONSTER_GHAST:
        case MONSTER_LICH:
        case MONSTER_ANCIENT_LICH:
            condition = CONDITION_PARALYZED; break;
        case MONSTER_WIGHT:
        case MONSTER_WRAITH:
        case MONSTER_VAMPIRE:
        case MONSTER_DEATH_KNIGHT:
            condition = CONDITION_LIFE_DRAIN; break;
        default: return UNDEAD_EFFECT_NONE;
    }
    if (!livingHostile(attacker, target) ||
        !canReceiveCondition(target.character, condition))
        return UNDEAD_EFFECT_IMMUNE;
    // Repeated hits do not indefinitely refresh either temporary effect.
    if ((condition == CONDITION_PARALYZED ||
         condition == CONDITION_LIFE_DRAIN) &&
        hasCondition(target.character, condition)) return UNDEAD_EFFECT_NONE;
    if (!failedSave(target, SAVE_FORTITUDE,
            getUndeadContactSaveDC(attacker), saveRoll))
        return UNDEAD_EFFECT_RESISTED;
    const int rounds = condition == CONDITION_PARALYZED ? rollDie(3) : 3;
    return addCondition(target.character, condition, 0, rounds)
        ? UNDEAD_EFFECT_APPLIED : UNDEAD_EFFECT_NONE;
}

int getUndeadContactSaveDC(const Entity& attacker)
{
    int dc = 0;
    switch (attacker.monsterID) {
        case MONSTER_GHOUL: dc = 13; break;
        case MONSTER_GHAST: dc = 15; break;
        case MONSTER_WIGHT: dc = 14; break;
        case MONSTER_WRAITH: dc = 17; break;
        case MONSTER_VAMPIRE: dc = 20; break;
        case MONSTER_DEATH_KNIGHT: dc = 22; break;
        case MONSTER_LICH: dc = 23; break;
        case MONSTER_ANCIENT_LICH: dc = 26; break;
        default: return 0;
    }
    if (isUndeadVariantMonster(attacker.monsterID))
        dc += attacker.monsterVariant == MONSTER_VETERAN ? 2 :
            attacker.monsterVariant == MONSTER_ELITE ? 4 :
            attacker.monsterVariant == MONSTER_LEGENDARY ? 6 : 0;
    return dc;
}

bool hasUndeadFearAura(MonsterID id)
{
    return id == MONSTER_MUMMY || id == MONSTER_MUMMY_LORD ||
        id == MONSTER_DEATH_KNIGHT || id == MONSTER_LICH ||
        id == MONSTER_ANCIENT_LICH;
}

UndeadEffectResult resolveGhastStench(Entity& ghast, Entity& target,
    uint8_t sourceSlot, int saveRoll)
{
    if (ghast.monsterID != MONSTER_GHAST || sourceSlot >= 16 ||
        !target.active || target.character.state != STATE_ALIVE ||
        ghast.character.team == target.character.team ||
        target.character.team == TEAM_NEUTRAL ||
        getCombatDistanceTiles(ghast, target) > 2)
        return UNDEAD_EFFECT_NONE;
    if (isUndeadCreature(target) ||
        !canReceiveCondition(target.character, CONDITION_SICKENED))
        return UNDEAD_EFFECT_IMMUNE;
    if (hasUndeadSourceSave(target.character, CONDITION_STENCH_RESOLVED,
            sourceSlot))
        return UNDEAD_EFFECT_NONE;
    const Condition* previous = getCondition(target.character,
        CONDITION_STENCH_RESOLVED);
    const uint16_t mask = previous ? static_cast<uint16_t>(previous->value) : 0;
    if (!addCondition(target.character, CONDITION_STENCH_RESOLVED,
            static_cast<int>(mask | (1u << sourceSlot)), 0))
        return UNDEAD_EFFECT_NONE;
    if (!failedSave(target, SAVE_FORTITUDE, 15, saveRoll))
        return UNDEAD_EFFECT_RESISTED;
    return addCondition(target.character, CONDITION_SICKENED, 0, 3)
        ? UNDEAD_EFFECT_APPLIED : UNDEAD_EFFECT_NONE;
}

UndeadEffectResult resolveMummyDespair(Entity& mummy, Entity& target,
    uint8_t sourceSlot, int saveRoll)
{
    if (!hasUndeadFearAura(mummy.monsterID) || sourceSlot >= 16 ||
        !target.active || target.character.state != STATE_ALIVE ||
        mummy.character.team == target.character.team ||
        target.character.team == TEAM_NEUTRAL ||
        !hasLineOfSightBetweenFootprintsAt(mummy, mummy.x, mummy.y, target))
        return UNDEAD_EFFECT_NONE;
    if (isUndeadCreature(target) ||
        !canReceiveCondition(target.character, CONDITION_FRIGHTENED))
        return UNDEAD_EFFECT_IMMUNE;
    if (hasUndeadSourceSave(target.character, CONDITION_DESPAIR_RESOLVED,
            sourceSlot))
        return UNDEAD_EFFECT_NONE;
    const Condition* previous = getCondition(target.character,
        CONDITION_DESPAIR_RESOLVED);
    const uint16_t mask = previous ? static_cast<uint16_t>(previous->value) : 0;
    if (!addCondition(target.character, CONDITION_DESPAIR_RESOLVED,
            static_cast<int>(mask | (1u << sourceSlot)), 0))
        return UNDEAD_EFFECT_NONE;
    const int dc = mummy.monsterID == MONSTER_MUMMY ? 16 :
        mummy.monsterID == MONSTER_MUMMY_LORD ? 20 :
        mummy.monsterID == MONSTER_DEATH_KNIGHT ? 22 :
        mummy.monsterID == MONSTER_LICH ? 23 : 26;
    if (!failedSave(target, SAVE_WILL, dc, saveRoll))
        return UNDEAD_EFFECT_RESISTED;
    return addCondition(target.character, CONDITION_FRIGHTENED, 0, rollDie(3))
        ? UNDEAD_EFFECT_APPLIED : UNDEAD_EFFECT_NONE;
}

int modifySupernaturalUndeadDamage(const Entity& target, DamageType type,
    int damage, bool magicalSource)
{
    if (damage <= 0) return 0;
    if ((target.monsterID == MONSTER_LICH ||
         target.monsterID == MONSTER_ANCIENT_LICH) &&
        (type == DAMAGE_COLD || type == DAMAGE_ELECTRIC)) return 0;
    if ((target.monsterID == MONSTER_MUMMY ||
         target.monsterID == MONSTER_MUMMY_LORD) && type == DAMAGE_FIRE)
        return damage + damage / 2;
    if (target.monsterID != MONSTER_WRAITH) return damage;
    if (type == DAMAGE_FORCE || type == DAMAGE_POSITIVE) return damage;
    return magicalSource ? damage / 2 : 0;
}

int supernaturalAttackTargetAC(const Entity& attacker, const Entity& target,
    int dodgeBonus)
{
    return attacker.monsterID == MONSTER_WRAITH ||
        attacker.monsterID == MONSTER_LICH ||
        attacker.monsterID == MONSTER_ANCIENT_LICH
        ? getTouchArmorClass(target.character, dodgeBonus)
        : getEntityArmorClass(target, dodgeBonus);
}

void resetUndeadEncounterImmunities(Entity& entity)
{
    removeCondition(entity.character, CONDITION_STENCH_RESOLVED);
    removeCondition(entity.character, CONDITION_DESPAIR_RESOLVED);
    removeCondition(entity.character, CONDITION_VAMPIRE_BLOOD_USED);
}

VampireBloodDrainResult resolveVampireBloodDrain(Entity& vampire,
    Entity& target, int damagingHit, int saveRoll)
{
    VampireBloodDrainResult result{};
    if (vampire.monsterID != MONSTER_VAMPIRE || damagingHit <= 0 ||
        !livingHostile(vampire, target) ||
        hasCondition(vampire.character, CONDITION_VAMPIRE_BLOOD_USED))
        return result;
    if (!failedSave(target, SAVE_FORTITUDE, 18, saveRoll)) {
        result.save = UNDEAD_EFFECT_RESISTED;
        return result;
    }
    const int hp = target.character.health.currentHP;
    result.damage = hp < 6 ? hp : 6;
    const int roll = rollDie(6);
    if (result.damage > roll) result.damage = roll;
    if (result.damage <= 0) return result;
    if (!addCondition(vampire.character,
            CONDITION_VAMPIRE_BLOOD_USED, 0, 0)) {
        result.damage = 0;
        return result;
    }
    damageCharacter(target.character, result.damage);
    result.healing = healCharacter(vampire.character, result.damage);
    result.save = UNDEAD_EFFECT_APPLIED;
    return result;
}

int beginVampireTurn(Entity& vampire)
{
    if (vampire.monsterID != MONSTER_VAMPIRE || !vampire.active ||
        vampire.character.state != STATE_ALIVE ||
        vampire.character.health.currentHP <= 0) return 0;
    removeCondition(vampire.character, CONDITION_VAMPIRE_BLOOD_USED);
    const bool suppressed = removeCondition(vampire.character,
        CONDITION_VAMPIRE_HEAL_SUPPRESSED);
    return suppressed ? 0 : healCharacter(vampire.character, 5);
}

void suppressVampireFastHealing(Entity& vampire)
{
    if (vampire.monsterID == MONSTER_VAMPIRE && vampire.active &&
        vampire.character.state == STATE_ALIVE &&
        vampire.character.health.currentHP > 0)
        addCondition(vampire.character,
            CONDITION_VAMPIRE_HEAL_SUPPRESSED, 0, 0);
}

int mitigateVampirePhysicalDamage(const Entity& target, DamageType type,
    int damage, bool magicalSource)
{
    return mitigateUndeadBossPhysicalDamage(target, type, damage,
        magicalSource);
}

int mitigateUndeadBossPhysicalDamage(const Entity& target, DamageType type,
    int damage, bool magicalSource)
{
    if (damage <= 0 || (type != DAMAGE_PHYSICAL &&
        type != DAMAGE_BLUDGEONING && type != DAMAGE_PIERCING &&
        type != DAMAGE_SLASHING)) return damage;
    int reduction = 0;
    bool bypass = magicalSource;
    switch (target.monsterID) {
        case MONSTER_VAMPIRE: reduction = 5; break;
        case MONSTER_DEATH_KNIGHT: reduction = 10; break;
        case MONSTER_LICH: reduction = 10;
            bypass = magicalSource && type == DAMAGE_BLUDGEONING; break;
        case MONSTER_ANCIENT_LICH: reduction = 15;
            bypass = magicalSource && type == DAMAGE_BLUDGEONING; break;
        default: return damage;
    }
    return bypass ? damage : damage > reduction ? damage - reduction : 0;
}

bool hasUndeadSourceSave(const Character& target, ConditionType type,
    uint8_t sourceSlot)
{
    if (sourceSlot >= 16) return false;
    const Condition* condition = getCondition(target, type);
    return condition &&
        (static_cast<uint16_t>(condition->value) & (1u << sourceSlot)) != 0;
}

bool advanceSupernaturalConditionsAtTurnStart(Character& character)
{
    const PetrificationTurnResult petrification =
        resolvePetrificationTurn(character,
            hasCondition(character, CONDITION_PARTIAL_PETRIFICATION) ||
            hasCondition(character, CONDITION_FULL_PETRIFICATION)
                ? rollDie(20) : 0);
    const bool actionPrevented = petrification.actionPrevented ||
        !canCharacterAct(character) ||
        (hasCondition(character, CONDITION_CONFUSED) && rollDie(3) == 1);
    const ConditionType effects[] = {CONDITION_PARALYZED,
        CONDITION_FRIGHTENED, CONDITION_SICKENED, CONDITION_LIFE_DRAIN,
        CONDITION_CONFUSED, CONDITION_PETRIFICATION_IMMUNE};
    for (ConditionType type : effects) {
        Condition* condition = getCondition(character, type);
        if (condition == nullptr || condition->roundsRemaining <= 0) continue;
        if (--condition->roundsRemaining == 0)
            removeCondition(character, type);
    }
    if (petrification.wasFull && petrification.recovered)
        addCondition(character, CONDITION_PETRIFICATION_IMMUNE, 0, 3);
    return actionPrevented;
}
