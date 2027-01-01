#include "corrosion.h"

#include "characters/conditions.h"
#include "data/entitytraits.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/monstervariants.h"
#include "map/activemap.h"
#include "map/mapeffects.h"

CorrosionResult tryRustAntennae(Entity& rustMonster, Entity& target,
    int attackRoll, int saveRoll, EquipmentSlot* affectedSlot) {
    if (rustMonster.monsterID != MONSTER_RUST_MONSTER ||
        rustMonster.turn.standardActionUsed || !rustMonster.active ||
        !target.active || target.character.state != STATE_ALIVE ||
        rustMonster.character.team == target.character.team ||
        !canCombatMeleeReach(rustMonster, target, 1))
        return CORROSION_UNAVAILABLE;
    const EquipmentSlot priorities[] = {SLOT_ARMOR, SLOT_SHIELD,
        SLOT_MELEE_WEAPON, SLOT_RANGED_WEAPON};
    EquipmentSlot chosen = NUM_EQUIPMENT_SLOTS;
    const int armorPenalty = getEquipmentCorrosionPenalty(target.character,
        SLOT_ARMOR) + getEquipmentCorrosionPenalty(target.character,
        SLOT_SHIELD);
    for (EquipmentSlot slot : priorities) {
        const ItemInstance& item = target.character.equipment.equipped[slot];
        if (!isMetallicEquipment(item.itemID) ||
            getEquipmentCorrosionPenalty(target.character, slot) >= 2 ||
            ((slot == SLOT_ARMOR || slot == SLOT_SHIELD) &&
             armorPenalty >= 2)) continue;
        chosen = slot; break;
    }
    if (chosen == NUM_EQUIPMENT_SLOTS)
        return CORROSION_UNAVAILABLE;
    rustMonster.turn.standardActionUsed = true;
    if (affectedSlot) *affectedSlot = chosen;
    const int attackBonus = getMonsterVariantBAB(*rustMonster.monster,
        rustMonster.monsterVariant) +
        getAbilityModifier(rustMonster.character, ABILITY_DEXTERITY) +
        getConditionAttackModifier(rustMonster.character) +
        getElevationAttackModifier(rustMonster, target);
    if (attackRoll == 1 || (attackRoll != 20 &&
        attackRoll + attackBonus < getTouchArmorClass(target.character) +
            getCoverArmorClassBonus(static_cast<CoverLevel>(
                getElevationLedgeCover(rustMonster, target)))))
        return CORROSION_MISSED;
    if (saveRoll == 20 || (saveRoll != 1 &&
        saveRoll + getEntitySavingThrowBonus(target, SAVE_REFLEX) >=
            16 + monsterVariantSpecialDCBonus(rustMonster.monsterVariant)))
        return CORROSION_RESISTED;
    const int penalty = getEquipmentCorrosionPenalty(target.character,
        chosen) + 1;
    const uint16_t packed = static_cast<uint16_t>(
        (penalty << 14) | corrosionSignature(
            target.character.equipment.equipped[chosen]));
    return addCondition(target.character, corrosionConditionForSlot(chosen),
        static_cast<int16_t>(packed), 0)
        ? CORROSION_APPLIED : CORROSION_UNAVAILABLE;
}

void clearCombatCorrosion(Character& character) {
    removeCondition(character, CONDITION_CORRODED_MELEE);
    removeCondition(character, CONDITION_CORRODED_RANGED);
    removeCondition(character, CONDITION_CORRODED_ARMOR);
    removeCondition(character, CONDITION_CORRODED_SHIELD);
}
