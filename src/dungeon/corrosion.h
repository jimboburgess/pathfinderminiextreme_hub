#ifndef PFME_D2_CORROSION_H
#define PFME_D2_CORROSION_H

#include "data/entities.h"

enum CorrosionResult : uint8_t {
    CORROSION_UNAVAILABLE, CORROSION_MISSED,
    CORROSION_RESISTED, CORROSION_APPLIED
};

inline bool isMetallicEquipment(ItemID id) {
    switch (id) {
        case ITEM_DAGGER: case ITEM_LIGHT_HAMMER: case ITEM_MACE:
        case ITEM_MORNINGSTAR: case ITEM_SHORTSPEAR: case ITEM_SICKLE:
        case ITEM_SPEAR: case ITEM_BATTLEAXE: case ITEM_FALCHION:
        case ITEM_FLAIL: case ITEM_GREATAXE: case ITEM_GREATSWORD:
        case ITEM_HEAVY_PICK: case ITEM_LANCE: case ITEM_LONGSWORD:
        case ITEM_RAPIER: case ITEM_SCIMITAR: case ITEM_TRIDENT:
        case ITEM_WARHAMMER: case ITEM_SCYTHE: case ITEM_SHORTSWORD:
        case ITEM_SPELLBREAKER: case ITEM_EMBERFANG:
        case ITEM_WINTERS_WHISPER: case ITEM_WIDOWS_KISS:
        case ITEM_DAWNBRINGER: case ITEM_CHAIN_SHIRT:
        case ITEM_SCALE_MAIL: case ITEM_BREASTPLATE:
        case ITEM_CHAINMAIL: case ITEM_SPLINT_MAIL:
        case ITEM_BANDED_MAIL: case ITEM_HALF_PLATE:
        case ITEM_FULL_PLATE: case ITEM_BUCKLER:
        case ITEM_LIGHT_STEEL_SHIELD: case ITEM_HEAVY_STEEL_SHIELD:
            return true;
        default: return false;
    }
}

inline ConditionType corrosionConditionForSlot(EquipmentSlot slot) {
    switch (slot) {
        case SLOT_MELEE_WEAPON: return CONDITION_CORRODED_MELEE;
        case SLOT_RANGED_WEAPON: return CONDITION_CORRODED_RANGED;
        case SLOT_ARMOR: return CONDITION_CORRODED_ARMOR;
        case SLOT_SHIELD: return CONDITION_CORRODED_SHIELD;
        default: return CONDITION_NONE;
    }
}

inline uint16_t corrosionSignature(const ItemInstance& item) {
    return static_cast<uint16_t>((
        static_cast<unsigned>(item.itemID) * 257u ^
        static_cast<unsigned>(static_cast<uint8_t>(item.enhancementBonus)) * 73u ^
        static_cast<unsigned>(item.weaponProperties) * 131u) & 0x3fffu);
}

inline int getEquipmentCorrosionPenalty(const Character& character,
    EquipmentSlot slot) {
    const ConditionType type = corrosionConditionForSlot(slot);
    if (type == CONDITION_NONE) return 0;
    const ItemInstance& item = character.equipment.equipped[slot];
    if (!isMetallicEquipment(item.itemID)) return 0;
    for (uint8_t i = 0; i < character.conditions.count; ++i) {
        const Condition& condition = character.conditions.conditions[i];
        if (condition.type != type) continue;
        const uint16_t packed = static_cast<uint16_t>(condition.value);
        return (packed & 0x3fffu) == corrosionSignature(item)
            ? packed >> 14 : 0;
    }
    return 0;
}
CorrosionResult tryRustAntennae(Entity& rustMonster, Entity& target,
    int attackRoll, int saveRoll, EquipmentSlot* affectedSlot = nullptr);
void clearCombatCorrosion(Character& character);

#endif
