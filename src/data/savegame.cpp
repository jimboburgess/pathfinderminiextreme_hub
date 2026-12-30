#include "savegame.h"

#include <Preferences.h>

#include <cstring>

#include "progression.h"
#include "town/merchant_demand.h"
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "character_saves.h"
#endif

namespace
{
constexpr uint32_t SAVE_MAGIC = 0x50464D45; // PFME
constexpr uint8_t SAVE_VERSION = 11;
constexpr uint8_t PREVIOUS_NAMED_SAVE_VERSION = 10;
constexpr uint8_t NATIVE_SAVE_VERSION = 12;
constexpr uint8_t PREVIOUS_NATIVE_SAVE_VERSION = 11;
constexpr uint8_t PREVIOUS_SAVE_WITHOUT_NAME_VERSION = 9;
constexpr uint8_t PREVIOUS_ITEM_PROPERTY_SAVE_VERSION = 8;
constexpr uint8_t FIGHTER_WEAPON_GROUP_SAVE_VERSION = 7;
constexpr uint8_t PREVIOUS_MAGIC_SAVE_VERSION = 6;
constexpr uint8_t CURRENT_MP_SAVE_VERSION = 5;
constexpr uint8_t PREVIOUS_SAVE_VERSION = 4;
constexpr uint8_t ITEM_INSTANCE_SAVE_VERSION = 3;
constexpr uint8_t ITEM_SLOT_SAVE_VERSION = 2;
constexpr uint8_t LEGACY_SAVE_VERSION = 1;

struct SavedCharacter
{
    uint32_t magic;
    uint8_t version;
    char characterName[CHARACTER_NAME_SIZE];
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
    int16_t currentMP;
    uint8_t knownAbilityCount;
    AbilityID knownAbilities[MAX_KNOWN_ABILITIES];
    SpellLearningData learning;
    uint32_t trainedWeaponGroup;
    MerchantDemandData merchantDemand;
};

// Version 10 is the same named character layout without merchant demand.
struct PreviousNamedSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    char characterName[CHARACTER_NAME_SIZE];
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
    int16_t currentMP;
    uint8_t knownAbilityCount;
    AbilityID knownAbilities[MAX_KNOWN_ABILITIES];
    SpellLearningData learning;
    uint32_t trainedWeaponGroup;
};

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
// Native account saves retain conditions and spent class resources. ESP32's
// version-10 layout and migration remain byte-for-byte unchanged.
struct NativeSavedCharacter {
    SavedCharacter base;
    ConditionData conditions;
    ClassAbilityData classAbilities;
};
struct PreviousNativeSavedCharacter {
    PreviousNamedSavedCharacter base;
    ConditionData conditions;
    ClassAbilityData classAbilities;
};
#endif
// Version 9 had the current item/property layout but no character name.
struct UnnamedSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
    int16_t currentMP;
    uint8_t knownAbilityCount;
    AbilityID knownAbilities[MAX_KNOWN_ABILITIES];
    SpellLearningData learning;
    uint32_t trainedWeaponGroup;
};

// Version 7 added persistent spell study but predates Fighter weapon-group
// selection. Older Fighters migrate to the former Blades default.
struct FighterDefaultSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
    int16_t currentMP;
    uint8_t knownAbilityCount;
    AbilityID knownAbilities[MAX_KNOWN_ABILITIES];
    SpellLearningData learning;
};

// Version 6 used the former 16-entry spellbook and predates persistent study.
// Keep its exact layout so existing saves remain loadable after the expansion.
struct PreviousMagicSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
    int16_t currentMP;
    uint8_t knownAbilityCount;
    AbilityID knownAbilities[16];
};

// Version 5 added current MP but still reconstructed every known spell from
// class/level. Preserve its exact layout for backward-compatible loading.
struct CurrentMPSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
    int16_t currentMP;
};

// Version 4 introduced persistent gold but predates persisted magic data.
struct PreviousSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
};

static_assert(
    sizeof(SavedCharacter) != sizeof(PreviousNamedSavedCharacter) &&
    sizeof(SavedCharacter) != sizeof(UnnamedSavedCharacter) &&
    sizeof(UnnamedSavedCharacter) != sizeof(FighterDefaultSavedCharacter) &&
    sizeof(FighterDefaultSavedCharacter) != sizeof(CurrentMPSavedCharacter) &&
    sizeof(CurrentMPSavedCharacter) != sizeof(PreviousSavedCharacter),
    "Persisted magic versions must have distinct save layouts.");

// Version 3 introduced ItemInstance storage but predates persistent gold.
struct ItemInstanceInventoryData
{
    InventorySlot slots[MAX_INVENTORY];
    uint8_t itemCount;
};

struct ItemInstanceSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    ItemInstanceInventoryData inventory;
};

// Version 2 stored compact ItemID-based equipment and inventory slots.
// Preserve its exact layout so ordinary existing saves can be migrated to
// ItemInstance values.
struct ItemSlotEquipmentData
{
    ItemID equipped[NUM_EQUIPMENT_SLOTS];
};

struct ItemSlotInventorySlot
{
    ItemID item;
    uint8_t quantity;
};

static_assert(sizeof(ItemSlotInventorySlot) == 2,
              "Version 2 inventory slot layout changed.");

struct ItemSlotInventoryData
{
    ItemSlotInventorySlot slots[MAX_INVENTORY];
    uint8_t itemCount;
};

struct ItemSlotSavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    ItemSlotEquipmentData equipment;
    ItemSlotInventoryData inventory;
};

// Version 1 wrote the old enum-based ItemID arrays directly. Keep this
// layout only for migration.
struct LegacyEquipmentData
{
    uint32_t equipped[NUM_EQUIPMENT_SLOTS];
};

struct LegacyInventoryData
{
    uint32_t items[MAX_INVENTORY];
    uint8_t itemCount;
};

struct LegacySavedCharacter
{
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    LegacyEquipmentData equipment;
    LegacyInventoryData inventory;
};

static_assert(
    sizeof(SavedCharacter) != sizeof(CurrentMPSavedCharacter) &&
    sizeof(SavedCharacter) != sizeof(PreviousSavedCharacter) &&
    sizeof(SavedCharacter) != sizeof(ItemInstanceSavedCharacter) &&
    sizeof(SavedCharacter) != sizeof(ItemSlotSavedCharacter) &&
    sizeof(SavedCharacter) != sizeof(LegacySavedCharacter) &&
    sizeof(CurrentMPSavedCharacter) !=
        sizeof(ItemInstanceSavedCharacter) &&
    sizeof(CurrentMPSavedCharacter) != sizeof(ItemSlotSavedCharacter) &&
    sizeof(CurrentMPSavedCharacter) != sizeof(LegacySavedCharacter),
    "Persisted save layouts must remain distinguishable by size.");

bool isValidCharacterData(CharacterClass characterClass,
                          uint8_t level,
                          const HealthData& health)
{
    return characterClass >= CLASS_FIGHTER &&
           characterClass <= CLASS_CLERIC &&
           level > 0 && health.maxHP > 0 && health.currentHP >= 0 &&
           health.currentHP <= health.maxHP;
}

bool isValidSavedWeaponGroup(CharacterClass characterClass, uint32_t rawGroup)
{
    if (characterClass != CLASS_FIGHTER)
        return rawGroup == WEAPON_GROUP_NONE;

    return rawGroup == WEAPON_GROUP_BLADES ||
           rawGroup == WEAPON_GROUP_AXES ||
           rawGroup == WEAPON_GROUP_BLUDGEONS;
}

bool isValidKnownAbilityData(
    const AbilityID knownAbilities[],
    uint8_t knownAbilityCount)
{
    if (knownAbilityCount > MAX_KNOWN_ABILITIES)
        return false;

    for (uint8_t i = 0; i < knownAbilityCount; i++)
    {
        if (!isValidAbility(knownAbilities[i]))
            return false;

        for (uint8_t previous = 0; previous < i; previous++)
        {
            if (knownAbilities[previous] == knownAbilities[i])
                return false;
        }
    }

    return true;
}

uint8_t copyKnownAbilitiesForSave(
    const Character& character,
    AbilityID destination[MAX_KNOWN_ABILITIES])
{
    uint8_t sourceCount = character.magic.knownAbilityCount;
    if (sourceCount > MAX_KNOWN_ABILITIES)
        sourceCount = MAX_KNOWN_ABILITIES;

    uint8_t savedCount = 0;

    for (uint8_t i = 0; i < sourceCount; i++)
    {
        AbilityID abilityID = character.magic.knownAbilities[i];
        if (!isValidAbility(abilityID))
            continue;

        bool duplicate = false;
        for (uint8_t savedIndex = 0;
             savedIndex < savedCount;
             savedIndex++)
        {
            if (destination[savedIndex] == abilityID)
            {
                duplicate = true;
                break;
            }
        }

        if (!duplicate)
            destination[savedCount++] = abilityID;
    }

    return savedCount;
}

bool isValidRawItemID(uint32_t rawItem, bool allowNone)
{
    if (rawItem == ITEM_NONE)
        return allowNone;

    return rawItem < ITEM_COUNT &&
           getItem(static_cast<ItemID>(rawItem)) != nullptr;
}

bool isValidItemInstanceData(const ItemInstance& item, bool allowNone)
{
    return isValidItemInstance(item, allowNone);
}

void migrateLegacyWeaponProperty(ItemInstance& item)
{
    // Save versions 3-8 stored one enum: 0 none, 1 flaming, 2 frost, 3 shock.
    // The first two values already match the new flags; only Shock moves.
    if (item.weaponProperties == 3)
        item.weaponProperties = WEAPON_PROPERTY_SHOCK;
}

void migrateLegacyItemProperties(EquipmentData& equipment,
                                 InventoryData& inventory)
{
    for (uint8_t i = 0; i < NUM_EQUIPMENT_SLOTS; i++)
        migrateLegacyWeaponProperty(equipment.equipped[i]);
    const uint8_t count = inventory.itemCount < MAX_INVENTORY
        ? inventory.itemCount : MAX_INVENTORY;
    for (uint8_t i = 0; i < count; i++)
        migrateLegacyWeaponProperty(inventory.slots[i].item);
}

void migrateLegacyItemProperties(EquipmentData& equipment)
{
    for (uint8_t i = 0; i < NUM_EQUIPMENT_SLOTS; i++)
        migrateLegacyWeaponProperty(equipment.equipped[i]);
}

void migrateLegacyItemProperties(ItemInstanceInventoryData& inventory)
{
    const uint8_t count = inventory.itemCount < MAX_INVENTORY
        ? inventory.itemCount : MAX_INVENTORY;
    for (uint8_t i = 0; i < count; i++)
        migrateLegacyWeaponProperty(inventory.slots[i].item);
}

bool isValidEquipment(const EquipmentData& equipment)
{
    for (uint8_t i = 0; i < NUM_EQUIPMENT_SLOTS; i++)
    {
        if (!isValidItemInstanceData(equipment.equipped[i], true))
            return false;
    }

    return true;
}

bool isValidInventory(const InventoryData& inventory)
{
    if (inventory.itemCount > MAX_INVENTORY)
        return false;

    for (uint8_t i = 0; i < inventory.itemCount; i++)
    {
        const InventorySlot& slot = inventory.slots[i];
        const Item* item = getItem(slot.item.itemID);

        if (!isValidItemInstanceData(slot.item, false) || item == nullptr ||
            slot.quantity == 0 ||
            (!item->stackable && slot.quantity != 1))
        {
            return false;
        }

        if (item->stackable || isUniqueWeapon(slot.item.itemID))
        {
            for (uint8_t previous = 0; previous < i; previous++)
            {
                if (inventory.slots[previous].item == slot.item)
                    return false;
            }
        }
    }

    return true;
}

bool convertLegacyEquipment(const LegacyEquipmentData& source,
                            EquipmentData& destination)
{
    for (uint8_t i = 0; i < NUM_EQUIPMENT_SLOTS; i++)
    {
        if (!isValidRawItemID(source.equipped[i], true))
            return false;

        destination.equipped[i] = makeItemInstance(
            static_cast<ItemID>(source.equipped[i]));
    }

    return true;
}

bool convertItemSlotEquipment(const ItemSlotEquipmentData& source,
                              EquipmentData& destination)
{
    for (uint8_t i = 0; i < NUM_EQUIPMENT_SLOTS; i++)
    {
        if (!isValidRawItemID(source.equipped[i], true))
            return false;

        destination.equipped[i] = makeItemInstance(source.equipped[i]);
    }

    return true;
}

bool convertItemSlotInventory(const ItemSlotInventoryData& source,
                              InventoryData& destination)
{
    if (source.itemCount > MAX_INVENTORY)
        return false;

    clearInventory(destination);

    for (uint8_t i = 0; i < source.itemCount; i++)
    {
        const ItemSlotInventorySlot& slot = source.slots[i];
        const Item* item = getItem(slot.item);

        if (!isValidRawItemID(slot.item, false) || item == nullptr ||
            slot.quantity == 0 ||
            (!item->stackable && slot.quantity != 1) ||
            !addInventoryItem(destination, slot.item, slot.quantity))
        {
            return false;
        }
    }

    return true;
}

bool convertItemInstanceInventory(
    const ItemInstanceInventoryData& source,
    InventoryData& destination)
{
    if (source.itemCount > MAX_INVENTORY)
        return false;

    clearInventory(destination);

    for (uint8_t i = 0; i < source.itemCount; i++)
    {
        const InventorySlot& slot = source.slots[i];

        if (!isValidItemInstanceData(slot.item, false) ||
            slot.quantity == 0 ||
            !addInventoryItem(destination, slot.item, slot.quantity))
        {
            return false;
        }
    }

    return true;
}

bool convertLegacyInventory(const LegacyInventoryData& source,
                            InventoryData& destination)
{
    if (source.itemCount > MAX_INVENTORY)
        return false;

    clearInventory(destination);

    for (uint8_t i = 0; i < source.itemCount; i++)
    {
        if (!isValidRawItemID(source.items[i], false) ||
            !addInventoryItem(
                destination,
                static_cast<ItemID>(source.items[i])))
        {
            return false;
        }
    }

    return true;
}

bool restoreCharacter(Character& character,
                       CharacterClass characterClass,
                      uint8_t level,
                      uint32_t xp,
                      const AbilityScores& abilities,
                      const HealthData& health,
                       const EquipmentData& equipment,
                       const InventoryData& inventory,
                       bool hasSavedCurrentMP = false,
                       int savedCurrentMP = 0,
                       const AbilityID* savedKnownAbilities = nullptr,
                       uint8_t savedKnownAbilityCount = 0,
                       const SpellLearningData* savedLearning = nullptr,
                       bool hasSavedWeaponGroup = false,
                       WeaponGroup savedWeaponGroup = WEAPON_GROUP_NONE,
                       const char* savedName = nullptr,
                       const MerchantDemandData* savedDemand = nullptr)
{
    if (!isValidCharacterData(characterClass, level, health) ||
        !isValidEquipment(equipment) ||
        !isValidInventory(inventory) ||
        (savedKnownAbilities != nullptr &&
         !isValidKnownAbilityData(
             savedKnownAbilities, savedKnownAbilityCount)))
    {
        return false;
    }

    // The save format intentionally contains only data that can be persisted
    // safely. Rebuild the runtime-only player identity and status here.
    Character loaded = {};
    setCharacterName(loaded, savedName);
    loaded.characterClass = characterClass;
    loaded.creatureType = CREATURE_PLAYER;
    loaded.team = TEAM_PLAYER;
    loaded.state = health.currentHP > 0
        ? STATE_ALIVE
        : STATE_UNCONSCIOUS;
    loaded.level = level;
    loaded.xp = xp;
    loaded.trainedWeaponGroup = characterClass == CLASS_FIGHTER
        ? (hasSavedWeaponGroup ? savedWeaponGroup : WEAPON_GROUP_BLADES)
        : WEAPON_GROUP_NONE;
    loaded.speed = 6;
    loaded.abilities = abilities;
    loaded.health = health;
    loaded.equipment = equipment;
    loaded.inventory = inventory;

    // Max MP remains derived. Current saves restore the bounded known-ability
    // list before merging mandatory class progression, preserving spells
    // learned from scrolls. Older saves reconstruct progression as before.
    if (hasSavedCurrentMP)
    {
        restoreCharacterMagic(
            loaded,
            savedCurrentMP,
            savedKnownAbilities,
            savedKnownAbilityCount);
    }
    else
        initializeCharacterMagic(loaded);

    if (loaded.characterClass == CLASS_FIGHTER)
        learnAbility(loaded, ABILITY_POWER_ATTACK);
    else if (loaded.characterClass == CLASS_CLERIC)
        learnAbility(loaded, ABILITY_CHANNEL_ENERGY);

    // Class ability resources are runtime data in the current save format.
    // Reconstruct valid values rather than leaving a loaded Cleric with an
    // uninitialized feature.
    restoreClassAbilityUses(loaded);

    if (savedLearning != nullptr && loaded.characterClass == CLASS_WIZARD &&
        savedLearning->active && isValidAbility(savedLearning->ability) &&
        getAbility(savedLearning->ability)->type == ABILITY_ARCANE &&
        !knowsAbility(loaded, savedLearning->ability))
    {
        loaded.magic.learning = *savedLearning;
        if (loaded.magic.learning.restsRemaining == 0)
            loaded.magic.learning.restsRemaining = 1;
    }

    if (savedDemand != nullptr)
    {
        loaded.merchantDemand = *savedDemand;
        for (uint8_t merchant = 0; merchant < MERCHANT_COUNT; ++merchant)
            if (!isMerchantDemandOfferValid(static_cast<MerchantKind>(merchant),
                                            loaded.merchantDemand.offers[merchant]))
                loaded.merchantDemand.offers[merchant] = MerchantDemandOffer{};
    }

    character = loaded;
    return true;
}
}

bool saveGameWithKey(const Character& character, const char* key)
{
    SavedCharacter saved = {};
    saved.magic = SAVE_MAGIC;
    saved.version = SAVE_VERSION;
    std::strncpy(saved.characterName, getCharacterName(character),
                 CHARACTER_NAME_SIZE - 1);
    saved.characterClass = character.characterClass;
    saved.level = character.level;
    saved.xp = character.xp;
    saved.abilities = character.abilities;
    saved.health = character.health;
    saved.equipment = character.equipment;
    saved.inventory = character.inventory;
    saved.currentMP = static_cast<int16_t>(clampCurrentMPForCharacter(
        character, character.magic.currentMP));
    saved.knownAbilityCount = copyKnownAbilitiesForSave(
        character, saved.knownAbilities);
    saved.learning = character.magic.learning;
    saved.trainedWeaponGroup = character.characterClass == CLASS_FIGHTER
        ? static_cast<uint32_t>(getFighterTrainedWeaponGroup(character))
        : static_cast<uint32_t>(WEAPON_GROUP_NONE);
    saved.merchantDemand = character.merchantDemand;

    Preferences preferences;

    if (!preferences.begin("pathfinder", false))
        return false;

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::accountCharactersEnabled()){
        NativeSavedCharacter native{};native.base=saved;native.base.version=NATIVE_SAVE_VERSION;
        native.conditions=character.conditions;native.classAbilities=character.classAbilities;
        const auto bytes=preferences.putBytes(key,&native,sizeof(native));preferences.end();
        return bytes==sizeof(native);
    }
#endif
    size_t bytesWritten = preferences.putBytes(
        key, &saved, sizeof(saved));
    preferences.end();

    return bytesWritten == sizeof(saved);
}

bool loadGameWithKey(Character& character, const char* key)
{
    Preferences preferences;

    if (!preferences.begin("pathfinder", true))
        return false;

    size_t savedSize = preferences.getBytesLength(key);

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(savedSize==sizeof(NativeSavedCharacter)){
        NativeSavedCharacter native{};const auto bytes=preferences.getBytes(key,&native,sizeof(native));preferences.end();
        const auto& s=native.base;const auto& c=native.conditions;
        if(bytes!=sizeof(native)||s.magic!=SAVE_MAGIC||s.version!=NATIVE_SAVE_VERSION||s.characterName[CHARACTER_NAME_SIZE-1]!='\0'||
           !isValidSavedWeaponGroup(s.characterClass,s.trainedWeaponGroup)||
           c.count>MAX_CONDITIONS_PER_CHARACTER||c.timedDamageCount>MAX_TIMED_DAMAGE_EFFECTS||
           c.energyResistanceCount>MAX_ENERGY_RESISTANCES||c.energyProtectionCount>MAX_ENERGY_PROTECTIONS||
           c.poison.type>POISON_SLOWING_VENOM)return false;
        for(unsigned i=0;i<c.count;++i)if(!isValidConditionType(c.conditions[i].type))return false;
        Character loaded{};
        if(!restoreCharacter(loaded,s.characterClass,s.level,s.xp,s.abilities,s.health,s.equipment,s.inventory,true,
            s.currentMP,s.knownAbilities,s.knownAbilityCount,&s.learning,true,static_cast<WeaponGroup>(s.trainedWeaponGroup),s.characterName,&s.merchantDemand))return false;
        loaded.conditions=c;
        loaded.classAbilities.channelEnergyCurrent=native.classAbilities.channelEnergyCurrent>loaded.classAbilities.channelEnergyMax?
            loaded.classAbilities.channelEnergyMax:native.classAbilities.channelEnergyCurrent;
        character=loaded;return true;
    }
    if(savedSize==sizeof(PreviousNativeSavedCharacter)){
        PreviousNativeSavedCharacter native{};
        const auto bytes=preferences.getBytes(key,&native,sizeof(native));preferences.end();
        const auto& s=native.base;const auto& c=native.conditions;
        if(bytes!=sizeof(native)||s.magic!=SAVE_MAGIC||
           s.version!=PREVIOUS_NATIVE_SAVE_VERSION||
           s.characterName[CHARACTER_NAME_SIZE-1]!='\0'||
           !isValidSavedWeaponGroup(s.characterClass,s.trainedWeaponGroup)||
           c.count>MAX_CONDITIONS_PER_CHARACTER||
           c.timedDamageCount>MAX_TIMED_DAMAGE_EFFECTS||
           c.energyResistanceCount>MAX_ENERGY_RESISTANCES||
           c.energyProtectionCount>MAX_ENERGY_PROTECTIONS||
           c.poison.type>POISON_SLOWING_VENOM)return false;
        for(unsigned i=0;i<c.count;++i)
            if(!isValidConditionType(c.conditions[i].type))return false;
        Character loaded{};
        if(!restoreCharacter(loaded,s.characterClass,s.level,s.xp,s.abilities,
            s.health,s.equipment,s.inventory,true,s.currentMP,
            s.knownAbilities,s.knownAbilityCount,&s.learning,true,
            static_cast<WeaponGroup>(s.trainedWeaponGroup),s.characterName))return false;
        loaded.conditions=c;
        loaded.classAbilities.channelEnergyCurrent=
            native.classAbilities.channelEnergyCurrent>loaded.classAbilities.channelEnergyMax?
            loaded.classAbilities.channelEnergyMax:native.classAbilities.channelEnergyCurrent;
        character=loaded;return true;
    }
#endif
    if (savedSize == sizeof(SavedCharacter))
    {
        SavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        if (bytesRead != sizeof(saved) ||
            saved.magic != SAVE_MAGIC ||
            saved.version != SAVE_VERSION ||
            saved.characterName[CHARACTER_NAME_SIZE - 1] != '\0' ||
            !isValidSavedWeaponGroup(
                saved.characterClass, saved.trainedWeaponGroup))
        {
            return false;
        }

        return restoreCharacter(
            character,
            saved.characterClass,
            saved.level,
            saved.xp,
            saved.abilities,
            saved.health,
            saved.equipment,
            saved.inventory,
            true,
            saved.currentMP,
            saved.knownAbilities,
            saved.knownAbilityCount,
            &saved.learning,
            true,
            static_cast<WeaponGroup>(saved.trainedWeaponGroup),
            saved.characterName,
            &saved.merchantDemand);
    }

    if (savedSize == sizeof(PreviousNamedSavedCharacter))
    {
        PreviousNamedSavedCharacter saved = {};
        const size_t bytesRead = preferences.getBytes(key, &saved, sizeof(saved));
        preferences.end();
        if (bytesRead != sizeof(saved) || saved.magic != SAVE_MAGIC ||
            saved.version != PREVIOUS_NAMED_SAVE_VERSION ||
            saved.characterName[CHARACTER_NAME_SIZE - 1] != '\0' ||
            !isValidSavedWeaponGroup(saved.characterClass,
                                     saved.trainedWeaponGroup)) return false;
        return restoreCharacter(character, saved.characterClass, saved.level,
            saved.xp, saved.abilities, saved.health, saved.equipment,
            saved.inventory, true, saved.currentMP, saved.knownAbilities,
            saved.knownAbilityCount, &saved.learning, true,
            static_cast<WeaponGroup>(saved.trainedWeaponGroup),
            saved.characterName);
    }

    if (savedSize == sizeof(UnnamedSavedCharacter))
    {
        UnnamedSavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        const bool legacyProperties =
            saved.version == PREVIOUS_ITEM_PROPERTY_SAVE_VERSION;
        if (bytesRead != sizeof(saved) ||
            saved.magic != SAVE_MAGIC ||
            (saved.version != PREVIOUS_SAVE_WITHOUT_NAME_VERSION &&
             !legacyProperties) ||
            !isValidSavedWeaponGroup(
                saved.characterClass, saved.trainedWeaponGroup))
        {
            return false;
        }

        if (legacyProperties)
            migrateLegacyItemProperties(saved.equipment, saved.inventory);

        return restoreCharacter(
            character,
            saved.characterClass,
            saved.level,
            saved.xp,
            saved.abilities,
            saved.health,
            saved.equipment,
            saved.inventory,
            true,
            saved.currentMP,
            saved.knownAbilities,
            saved.knownAbilityCount,
            &saved.learning,
            true,
            static_cast<WeaponGroup>(saved.trainedWeaponGroup));
    }

    if (savedSize == sizeof(FighterDefaultSavedCharacter))
    {
        FighterDefaultSavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        if (bytesRead != sizeof(saved) || saved.magic != SAVE_MAGIC ||
            saved.version != FIGHTER_WEAPON_GROUP_SAVE_VERSION)
        {
            return false;
        }

        migrateLegacyItemProperties(saved.equipment, saved.inventory);

        return restoreCharacter(
            character, saved.characterClass, saved.level, saved.xp,
            saved.abilities, saved.health, saved.equipment, saved.inventory,
            true, saved.currentMP, saved.knownAbilities,
            saved.knownAbilityCount, &saved.learning);
    }

    if (savedSize == sizeof(PreviousMagicSavedCharacter))
    {
        PreviousMagicSavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(key, &saved, sizeof(saved));
        preferences.end();
        if (bytesRead != sizeof(saved) || saved.magic != SAVE_MAGIC ||
            saved.version != PREVIOUS_MAGIC_SAVE_VERSION)
            return false;
        migrateLegacyItemProperties(saved.equipment, saved.inventory);
        return restoreCharacter(character, saved.characterClass, saved.level,
            saved.xp, saved.abilities, saved.health, saved.equipment,
            saved.inventory, true, saved.currentMP, saved.knownAbilities,
            saved.knownAbilityCount);
    }

    if (savedSize == sizeof(CurrentMPSavedCharacter))
    {
        CurrentMPSavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        if (bytesRead != sizeof(saved) ||
            saved.magic != SAVE_MAGIC ||
            saved.version != CURRENT_MP_SAVE_VERSION)
        {
            return false;
        }

        migrateLegacyItemProperties(saved.equipment, saved.inventory);

        return restoreCharacter(
            character,
            saved.characterClass,
            saved.level,
            saved.xp,
            saved.abilities,
            saved.health,
            saved.equipment,
            saved.inventory,
            true,
            saved.currentMP);
    }

    if (savedSize == sizeof(PreviousSavedCharacter))
    {
        PreviousSavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        if (bytesRead != sizeof(saved) ||
            saved.magic != SAVE_MAGIC ||
            saved.version != PREVIOUS_SAVE_VERSION)
        {
            return false;
        }

        migrateLegacyItemProperties(saved.equipment, saved.inventory);

        return restoreCharacter(
            character,
            saved.characterClass,
            saved.level,
            saved.xp,
            saved.abilities,
            saved.health,
            saved.equipment,
            saved.inventory);
    }

    if (savedSize == sizeof(ItemInstanceSavedCharacter))
    {
        ItemInstanceSavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        if (bytesRead != sizeof(saved) ||
            saved.magic != SAVE_MAGIC ||
            saved.version != ITEM_INSTANCE_SAVE_VERSION ||
            !isValidCharacterData(
                saved.characterClass, saved.level, saved.health))
        {
            return false;
        }

        migrateLegacyItemProperties(saved.equipment);
        migrateLegacyItemProperties(saved.inventory);

        InventoryData inventory = {};

        if (!convertItemInstanceInventory(saved.inventory, inventory))
            return false;

        return restoreCharacter(
            character,
            saved.characterClass,
            saved.level,
            saved.xp,
            saved.abilities,
            saved.health,
            saved.equipment,
            inventory);
    }

    if (savedSize == sizeof(ItemSlotSavedCharacter))
    {
        ItemSlotSavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        if (bytesRead != sizeof(saved) ||
            saved.magic != SAVE_MAGIC ||
            saved.version != ITEM_SLOT_SAVE_VERSION ||
            !isValidCharacterData(
                saved.characterClass, saved.level, saved.health))
        {
            return false;
        }

        EquipmentData equipment = {};
        InventoryData inventory = {};

        if (!convertItemSlotEquipment(saved.equipment, equipment) ||
            !convertItemSlotInventory(saved.inventory, inventory))
        {
            return false;
        }

        return restoreCharacter(
            character,
            saved.characterClass,
            saved.level,
            saved.xp,
            saved.abilities,
            saved.health,
            equipment,
            inventory);
    }

    if (savedSize == sizeof(LegacySavedCharacter))
    {
        LegacySavedCharacter saved = {};
        size_t bytesRead = preferences.getBytes(
            key, &saved, sizeof(saved));
        preferences.end();

        if (bytesRead != sizeof(saved) ||
            saved.magic != SAVE_MAGIC ||
            saved.version != LEGACY_SAVE_VERSION ||
            !isValidCharacterData(
                saved.characterClass, saved.level, saved.health))
        {
            return false;
        }

        EquipmentData equipment = {};
        InventoryData inventory = {};

        if (!convertLegacyEquipment(saved.equipment, equipment) ||
            !convertLegacyInventory(saved.inventory, inventory))
        {
            return false;
        }

        return restoreCharacter(
            character,
            saved.characterClass,
            saved.level,
            saved.xp,
            saved.abilities,
            saved.health,
            equipment,
            inventory);
    }

    preferences.end();
    return false;
}

namespace
{
const char* getSlotKey(uint8_t slot)
{
    static const char* const keys[SAVE_SLOT_COUNT] =
    {
        "player0", "player1", "player2"
    };
    return slot < SAVE_SLOT_COUNT ? keys[slot] : nullptr;
}

size_t getStoredSize(const char* key)
{
    Preferences preferences;
    if (key == nullptr || !preferences.begin("pathfinder", true))
        return 0;
    const size_t size = preferences.getBytesLength(key);
    preferences.end();
    return size;
}
}

bool saveGameToSlot(const Character& character, uint8_t slot)
{
    const char* key = getSlotKey(slot);
    return key != nullptr && saveGameWithKey(character, key);
}

bool loadGameFromSlot(Character& character, uint8_t slot)
{
    const char* key = getSlotKey(slot);
    if (key == nullptr)
        return false;

    if (getStoredSize(key) != 0)
        return loadGameWithKey(character, key);

    if (slot != 0 || getStoredSize("player") == 0)
        return false;

    Character migrated = {};
    if (!loadGameWithKey(migrated, "player"))
        return false;

    // Keep the legacy record until the new Slot 1 write succeeds.
    if (!saveGameWithKey(migrated, key))
        return false;

    Preferences preferences;
    if (preferences.begin("pathfinder", false))
    {
        preferences.remove("player");
        preferences.end();
    }

    character = migrated;
    return true;
}

SaveSlotState getSaveSlotSummary(uint8_t slot, SaveSlotSummary& summary)
{
    summary = {};
    const char* key = getSlotKey(slot);
    if (key == nullptr)
    {
        summary.state = SaveSlotState::Corrupt;
        return summary.state;
    }

    const bool useLegacy = slot == 0 && getStoredSize(key) == 0 &&
                           getStoredSize("player") != 0;
    const char* sourceKey = useLegacy ? "player" : key;
    if (getStoredSize(sourceKey) == 0)
        return summary.state;

    Character loaded = {};
    if (!loadGameWithKey(loaded, sourceKey))
    {
        summary.state = SaveSlotState::Corrupt;
        return summary.state;
    }

    summary.state = SaveSlotState::Occupied;
    std::strncpy(summary.characterName, getCharacterName(loaded),
                 CHARACTER_NAME_SIZE - 1);
    summary.characterClass = loaded.characterClass;
    summary.level = loaded.level;
    return summary.state;
}

bool deleteSaveSlot(uint8_t slot)
{
    const char* key = getSlotKey(slot);
    if (key == nullptr)
        return false;

    Preferences preferences;
    if (!preferences.begin("pathfinder", false))
        return false;
    const bool removed = preferences.remove(key);
    preferences.end();
    return removed;
}

bool saveGame(const Character& character)
{
    return saveGameToSlot(character, 0);
}

bool loadGame(Character& character)
{
    return loadGameFromSlot(character, 0);
}
