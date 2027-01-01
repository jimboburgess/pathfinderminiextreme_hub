#include "tarrasque.h"

#include "characters/conditions.h"
#include "audio/audio.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "dungeon/elevationcombat.h"
#include "graphics/display.h"
#include "map/activemap.h"

int beginTarrasqueTurn(Entity& source)
{
    if (source.monsterID != MONSTER_TARRASQUE || !source.active ||
        source.character.state != STATE_ALIVE ||
        source.character.health.currentHP <= 0)
        return 0;
    if (!hasCondition(source.character, CONDITION_TARRASQUE_ROARED) &&
        addCondition(source.character,CONDITION_TARRASQUE_ROARED,0,0))
        playSound(SoundEffect::TARRASQUE_ROAR);
    const int healed = healCharacter(source.character, 40);
    if (healed > 0)
        playAbilityProjectile(ANIM_HEAL, DAMAGE_NONE,
            source.x, source.y, source.x, source.y);
    return healed;
}

int mitigateTarrasquePhysicalDamage(const Entity& target,
    DamageType type, int damage)
{
    if (target.monsterID != MONSTER_TARRASQUE || damage <= 0 ||
        (type != DAMAGE_BLUDGEONING && type != DAMAGE_PIERCING &&
         type != DAMAGE_SLASHING))
        return damage;
    // No item carries an epic bypass property yet. The existing resistance
    // path can still let sufficiently strong attacks deal damage.
    return damage > 15 ? damage - 15 : 0;
}

bool resolveTarrasquePresence(Entity& source, Entity& target,
    uint8_t sourceSlot, int saveRoll)
{
    if (source.monsterID != MONSTER_TARRASQUE || sourceSlot >= 16 ||
        !source.active || !target.active ||
        source.character.state != STATE_ALIVE ||
        target.character.state != STATE_ALIVE ||
        source.character.team == target.character.team ||
        getCombatDistanceTiles(source, target) > 12 ||
        !canReceiveCondition(target.character, CONDITION_FRIGHTENED))
        return false;
    Condition* resolved = getCondition(target.character,
        CONDITION_TARRASQUE_FEAR_RESOLVED);
    const uint16_t mask = resolved != nullptr
        ? static_cast<uint16_t>(resolved->value) : 0;
    if ((mask & (1u << sourceSlot)) != 0 ||
        !addCondition(target.character,
            CONDITION_TARRASQUE_FEAR_RESOLVED,
            mask | (1u << sourceSlot), 0))
        return false;
    const bool failed = saveRoll != 20 && (saveRoll == 1 ||
        saveRoll + getEntitySavingThrowBonus(target, SAVE_WILL) < 27);
    return failed && !hasCondition(target.character, CONDITION_FRIGHTENED) &&
        addCondition(target.character, CONDITION_FRIGHTENED, 0, 3);
}

bool beginTarrasqueRush(Entity& source, int targetDistance)
{
    if (source.monsterID != MONSTER_TARRASQUE || !source.active ||
        source.character.state != STATE_ALIVE ||
        source.turn.moveActionUsed || source.turn.standardActionUsed ||
        targetDistance <= source.character.speed ||
        hasCondition(source.character, CONDITION_TARRASQUE_RUSH_COOLDOWN) ||
        !addCondition(source.character,
            CONDITION_TARRASQUE_RUSH_COOLDOWN, 0, 11))
        return false;
    source.turn.movementRemaining = 30;
    playAbilityProjectile(ANIM_BULETTE_LEAP, DAMAGE_NONE,
        source.x, source.y, source.x, source.y);
    return true;
}

TarrasqueAttackProfile tarrasqueAttackProfile(uint8_t strike)
{
    switch (strike) {
        case 0: return {"Bite", ITEM_BITE, 4, 8, 15, 3, 2};
        case 1:
        case 2: return {"Claw", ITEM_CLAWS, 1, 12, 20, 2, 2};
        case 3:
        case 4: return {"Gore", ITEM_BITE, 1, 10, 20, 2, 2};
        default: return {"Tail Slap", ITEM_SLAM, 3, 8, 20, 2, 4};
    }
}
