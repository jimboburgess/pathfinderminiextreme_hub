//
// Created by james on 7/12/2026.
//

#include "characters.h"
#include "dungeon/corrosion.h"
#include "combat_rules.h"
#include "data/progression.h"
#include "graphics/sprites.h"
#include "dungeon/aberrationabilities.h"

#include <cstring>

bool isSupportedCharacterNameCharacter(char character)
{
    return (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z') ||
           (character >= '0' && character <= '9') ||
           character == ' ';
}

void setCharacterName(Character& character, const char* name)
{
    char sanitized[CHARACTER_NAME_SIZE] = {};
    uint8_t length = 0;
    uint8_t consumed = 0;
    bool hasVisibleCharacter = false;

    if (name != nullptr)
    {
        while (*name != '\0' && consumed + 1 < CHARACTER_NAME_SIZE)
        {
            consumed++;
            if (isSupportedCharacterNameCharacter(*name))
            {
                sanitized[length++] = *name;
                if (*name != ' ')
                    hasVisibleCharacter = true;
            }
            name++;
        }
    }

    const char* source = hasVisibleCharacter
        ? sanitized : DEFAULT_CHARACTER_NAME;
#if defined(ARDUINO_ARCH_ESP32)
    character.name = source;
#else
    std::strncpy(character.name, source, CHARACTER_NAME_SIZE - 1);
    character.name[CHARACTER_NAME_SIZE - 1] = '\0';
#endif
}

bool hasFighterFeature(const Character& character, FighterFeature feature)
{
    return hasFighterFeatureAtLevel(
        character.characterClass, character.level, feature);
}

WeaponGroup getFighterTrainedWeaponGroup(const Character& character)
{
    if (character.characterClass != CLASS_FIGHTER)
        return WEAPON_GROUP_NONE;

    switch (character.trainedWeaponGroup)
    {
        case WEAPON_GROUP_BLADES:
        case WEAPON_GROUP_AXES:
        case WEAPON_GROUP_BLUDGEONS:
            return character.trainedWeaponGroup;

        default:
            return WEAPON_GROUP_NONE;
    }
}

void setFighterTrainedWeaponGroup(Character& character, WeaponGroup group)
{
    character.trainedWeaponGroup = WEAPON_GROUP_NONE;
    if (character.characterClass != CLASS_FIGHTER)
        return;

    switch (group)
    {
        case WEAPON_GROUP_BLADES:
        case WEAPON_GROUP_AXES:
        case WEAPON_GROUP_BLUDGEONS:
            character.trainedWeaponGroup = group;
            break;
        default:
            character.trainedWeaponGroup = WEAPON_GROUP_BLADES;
            break;
    }
}

bool isFighterTrainedWeapon(const Character& character, const Weapon& weapon)
{
    const WeaponGroup trainedGroup = getFighterTrainedWeaponGroup(character);
    return trainedGroup != WEAPON_GROUP_NONE && weapon.group == trainedGroup;
}

int getFighterWeaponTrainingBonus(const Character& character)
{
    return calculateFighterWeaponTrainingBonus(
        character.characterClass, character.level);
}

int getFighterWeaponAttackBonus(const Character& character,
                                const Weapon& weapon)
{
    return calculateFighterWeaponAttackBonus(
        character.characterClass,
        character.level,
        getFighterTrainedWeaponGroup(character),
        weapon.group);
}

int getFighterWeaponDamageBonus(const Character& character,
                                const Weapon& weapon)
{
    return calculateFighterWeaponDamageBonus(
        character.characterClass,
        character.level,
        getFighterTrainedWeaponGroup(character),
        weapon.group);
}

int getFighterBonusMaxHP(const Character& character)
{
    return calculateFighterBonusMaxHP(
        character.characterClass, character.level);
}

uint8_t getWeaponCriticalThreatMinimum(const Character& character,
                                       const Weapon& weapon,
                                       const ItemInstance* weaponItem)
{
    const bool improvedCritical =
        isFighterTrainedWeapon(character, weapon) &&
        hasFighterFeature(character, FIGHTER_IMPROVED_CRITICAL);
    const bool keen = weaponItem != nullptr &&
        hasWeaponProperty(*weaponItem, WEAPON_PROPERTY_KEEN);
    return calculateCriticalThreatMinimum(
        weapon.criticalThreat, improvedCritical, keen);
}

bool fighterAutomaticallyConfirmsCritical(const Character& character,
                                           const Weapon& weapon)
{
    return calculateAutomaticCriticalConfirmation(
        character.characterClass,
        character.level,
        isFighterTrainedWeapon(character, weapon));
}

void assignAbilityScoresForClass(Character& character,
                                 CharacterClass characterClass,
                                 const int scores[6])
{
    if (scores == nullptr)
        return;

    switch (characterClass)
    {
        case CLASS_FIGHTER:
            character.abilities.strength     = scores[0];
            character.abilities.constitution = scores[1];
            character.abilities.dexterity    = scores[2];
            character.abilities.wisdom       = scores[3];
            character.abilities.intelligence = scores[4];
            character.abilities.charisma     = scores[5];
            character.abilities.strength += 2;
            break;

        case CLASS_ROGUE:
            character.abilities.dexterity    = scores[0];
            character.abilities.intelligence = scores[1];
            character.abilities.wisdom       = scores[2];
            character.abilities.charisma     = scores[3];
            character.abilities.constitution = scores[4];
            character.abilities.strength     = scores[5];
            character.abilities.dexterity += 2;
            break;

        case CLASS_WIZARD:
            character.abilities.intelligence = scores[0];
            character.abilities.dexterity    = scores[1];
            character.abilities.wisdom       = scores[2];
            character.abilities.constitution = scores[3];
            character.abilities.charisma     = scores[4];
            character.abilities.strength     = scores[5];
            character.abilities.intelligence += 2;
            break;

        case CLASS_CLERIC:
            character.abilities.wisdom       = scores[0];
            character.abilities.constitution = scores[1];
            character.abilities.strength     = scores[2];
            character.abilities.charisma     = scores[3];
            character.abilities.dexterity    = scores[4];
            character.abilities.intelligence = scores[5];
            character.abilities.wisdom += 2;
            break;
    }
}

ItemID getFighterStartingMeleeWeapon(WeaponGroup group)
{
    switch (group)
    {
        case WEAPON_GROUP_AXES:
            return ITEM_BATTLEAXE;
        case WEAPON_GROUP_BLUDGEONS:
            return ITEM_WARHAMMER;
        case WEAPON_GROUP_BLADES:
        default:
            return ITEM_LONGSWORD;
    }
}

ItemID getFighterStartingRangedWeapon()
{
    return ITEM_SHORTBOW;
}

const uint16_t* getPlayerSprite(CharacterClass characterClass)
{
    switch (characterClass)
    {
        case CLASS_FIGHTER:
            return fighter16x16;

        case CLASS_ROGUE:
            return rogue16x16;

        case CLASS_CLERIC:
            return cleric16x16;

        case CLASS_WIZARD:
            return wizard16x16;

        default:
            return fighter16x16;
    }
}

int getAbilityModifier(int score)
{
  return calculateAbilityModifier(score);
}

int getEffectiveAbilityScore(const Character& character, AbilityScore ability) {
  int score = 10;

  switch (ability) {
    case ABILITY_STRENGTH:
      score = character.abilities.strength;
      break;

    case ABILITY_DEXTERITY:
      score = character.abilities.dexterity;
      break;

    case ABILITY_CONSTITUTION:
      score = character.abilities.constitution;
      break;

    case ABILITY_INTELLIGENCE:
      score = character.abilities.intelligence;
      break;

    case ABILITY_WISDOM:
      score = character.abilities.wisdom;
      break;

    case ABILITY_CHARISMA:
      score = character.abilities.charisma;
      break;
  }
  const ConditionModifiers modifiers = getActiveConditionModifiers(character);
  switch (ability) {
    case ABILITY_STRENGTH: score += modifiers.strBonus; break;
    case ABILITY_DEXTERITY: score += modifiers.dexBonus; break;
    case ABILITY_CONSTITUTION: score += modifiers.conBonus; break;
    case ABILITY_INTELLIGENCE: score += modifiers.intBonus; break;
    case ABILITY_WISDOM: score += modifiers.wisBonus; break;
    case ABILITY_CHARISMA: score += modifiers.chaBonus; break;
  }
  return score;
}

int getAbilityModifier(const Character& character, AbilityScore ability) {
  return getAbilityModifier(getEffectiveAbilityScore(character, ability));
}

int getEffectiveSpeed(const Character& character)
{
  int speed = character.speed + getActiveConditionModifiers(character).speedBonus;
  if (hasCondition(character, CONDITION_FULL_PETRIFICATION)) return 0;
  if (hasCondition(character, CONDITION_PARTIAL_PETRIFICATION))
    speed = speed > 0 ? (speed + 1) / 2 : 0;
  return speed < 0 ? 0 : speed;
}

int getMaxHP(const Character& character)
{
  return getBaseHitPoints(
      character.characterClass,
      character.level)
      + getAbilityModifier(character, ABILITY_CONSTITUTION)
      + getFighterBonusMaxHP(character);
}

int damageCharacter(Character& character, int damage)
{
    if (damage <= 0 || character.state != STATE_ALIVE)
        return 0;

    character.health.currentHP -= damage;
    updateConditionsAfterDamage(character, damage);
    return damage;
}

void updateCharacterStateFromHP(Character& character)
{
    if (character.health.currentHP < 0)
        character.health.currentHP = 0;
    else if (character.health.currentHP > character.health.maxHP)
        character.health.currentHP = character.health.maxHP;

    if (character.state == STATE_UNCONSCIOUS &&
        character.health.currentHP > 0)
    {
        character.state = STATE_ALIVE;
    }
}

int healCharacter(Character& character, int healing)
{
    if (healing <= 0 ||
        (character.state != STATE_ALIVE &&
         character.state != STATE_UNCONSCIOUS) ||
        character.health.currentHP >= character.health.maxHP)
    {
        return 0;
    }

    int missingHP =
        character.health.maxHP - character.health.currentHP;
    int restored = healing < missingHP ? healing : missingHP;

    character.health.currentHP += restored;
    updateCharacterStateFromHP(character);
    return restored;
}

uint8_t getMaxChannelEnergyUses(const Character& character)
{
    if (character.characterClass != CLASS_CLERIC)
        return 0;

    int uses = 3 + getAbilityModifier(
        character, ABILITY_CHARISMA);

    if (uses < 1)
        uses = 1;

    return static_cast<uint8_t>(uses);
}

uint8_t getChannelEnergyDice(const Character& character)
{
    if (character.characterClass != CLASS_CLERIC || character.level == 0)
        return 0;

    uint8_t dice = (character.level + 1) / 2;

    return dice > 10 ? 10 : dice;
}

void restoreClassAbilityUses(Character& character)
{
    character.classAbilities.channelEnergyMax =
        getMaxChannelEnergyUses(character);
    character.classAbilities.channelEnergyCurrent =
        character.classAbilities.channelEnergyMax;
}

const Weapon* getEquippedMeleeWeapon(const Character& character)
{
    const ItemInstance& item =
        character.equipment.equipped[SLOT_MELEE_WEAPON];

    if (item.itemID == ITEM_NONE)
        return nullptr;

    return getWeapon(item.itemID);
}

const Weapon* getEquippedRangedWeapon(const Character& character)
{
    const ItemInstance& item =
        character.equipment.equipped[SLOT_RANGED_WEAPON];

    if (item.itemID == ITEM_NONE)
        return nullptr;

    return getWeapon(item.itemID);
}

const Armor* getEquippedArmor(const Character& character)
{
    const ItemInstance& item = character.equipment.equipped[SLOT_ARMOR];

    if (item.itemID == ITEM_NONE)
        return nullptr;

    return getArmor(item.itemID);
}

const Shield* getEquippedShield(const Character& character)
{
    const ItemInstance& item = character.equipment.equipped[SLOT_SHIELD];

    if (item.itemID == ITEM_NONE)
        return nullptr;

    return getShield(item.itemID);
}

int getArmorClass(const Character& character, int dodgeBonus)
{
    const bool antimagic = isCharacterInBeholderAntimagic(character);
    const Armor* armor = getEquippedArmor(character);
    const Shield* shield = getEquippedShield(character);
    int armorBonus = armor ? armor->armorBonus +
        (antimagic ? 0 : character.equipment.equipped[SLOT_ARMOR].enhancementBonus) -
        getEquipmentCorrosionPenalty(character, SLOT_ARMOR) : 0;
    int shieldBonus = shield ? shield->shieldBonus +
        (antimagic ? 0 : character.equipment.equipped[SLOT_SHIELD].enhancementBonus) -
        getEquipmentCorrosionPenalty(character, SLOT_SHIELD) : 0;
    const int magicalArmor = getConditionArmorBonus(character);
    const int magicalShield = getConditionShieldBonus(character);
    if (magicalArmor > armorBonus) armorBonus = magicalArmor;
    if (magicalShield > shieldBonus) shieldBonus = magicalShield;
    int naturalArmor = getConditionNaturalArmorBonus(character);
    int deflectionBonus = getConditionDeflectionBonus(character);
    int sizeModifier = 0;

    return calculateArmorClass(
        getAbilityModifier(character, ABILITY_DEXTERITY),
        armorBonus,
        shieldBonus,
        naturalArmor,
        deflectionBonus,
        dodgeBonus + getConditionDodgeArmorClassModifier(character),
        sizeModifier);
}

int getTouchArmorClass(const Character& character, int dodgeBonus)
{
    const int deflectionBonus = getConditionDeflectionBonus(character);
    const int sizeModifier = 0;

    return calculateTouchArmorClass(
        getAbilityModifier(character, ABILITY_DEXTERITY),
        deflectionBonus,
        dodgeBonus + getConditionDodgeArmorClassModifier(character),
        sizeModifier,
        0);
}

int getMeleeAttackBonus(const Character& character)
{
    const ItemInstance& weapon =
        character.equipment.equipped[SLOT_MELEE_WEAPON];
    const Weapon* weaponData = getWeapon(weapon.itemID);
    int weaponEnhancement = weaponData != nullptr
        ? getItemWeaponAttackBonus(weapon) : 0;
    if (isCharacterInBeholderAntimagic(character) &&
        weapon.enhancementBonus > 0) {
        ItemInstance mundane = weapon;
        mundane.enhancementBonus = 0;
        weaponEnhancement = getItemWeaponAttackBonus(mundane);
    }
    int fighterBonus = weaponData != nullptr
        ? getFighterWeaponAttackBonus(character, *weaponData) : 0;

    return calculateAttackBonus(
        getBaseAttackBonus(character.characterClass, character.level),
        getAbilityModifier(character, ABILITY_STRENGTH),
        weaponEnhancement - getEquipmentCorrosionPenalty(character,
            SLOT_MELEE_WEAPON),
        fighterBonus,
        getConditionAttackModifier(character));
}

int getRangedAttackBonus(const Character& character)
{
    const ItemInstance& weapon =
        character.equipment.equipped[SLOT_RANGED_WEAPON];
    const Weapon* weaponData = getWeapon(weapon.itemID);
    int weaponEnhancement = weaponData != nullptr
        ? getItemWeaponAttackBonus(weapon) : 0;
    if (isCharacterInBeholderAntimagic(character) &&
        weapon.enhancementBonus > 0) {
        ItemInstance mundane = weapon;
        mundane.enhancementBonus = 0;
        weaponEnhancement = getItemWeaponAttackBonus(mundane);
    }
    int fighterBonus = weaponData != nullptr
        ? getFighterWeaponAttackBonus(character, *weaponData) : 0;

    return calculateAttackBonus(
        getBaseAttackBonus(character.characterClass, character.level),
        getAbilityModifier(character, ABILITY_DEXTERITY),
        weaponEnhancement - getEquipmentCorrosionPenalty(character,
            SLOT_RANGED_WEAPON),
        fighterBonus,
        getConditionAttackModifier(character));
}

int getRangedTouchAttackBonus(const Character& character)
{
    return calculateAttackBonus(
        getBaseAttackBonus(character.characterClass, character.level),
        getAbilityModifier(character, ABILITY_DEXTERITY),
        0,
        0,
        getConditionAttackModifier(character));
}

int getMeleeTouchAttackBonus(const Character& character)
{
    return calculateAttackBonus(
        getBaseAttackBonus(character.characterClass, character.level),
        getAbilityModifier(character, ABILITY_STRENGTH),
        0,
        0,
        getConditionAttackModifier(character));
}

uint8_t getSneakAttackDice(const Character& character)
{
    if (character.characterClass != CLASS_ROGUE || character.level == 0)
        return 0;

    uint8_t dice = (character.level + 1) / 2;

    return dice > 10 ? 10 : dice;
}

int getPowerAttackPenalty(const Character& character)
{
    int baseAttackBonus = getBaseAttackBonus(
        character.characterClass, character.level);
    return calculatePowerAttackPenalty(
        character.characterClass, character.level, baseAttackBonus);
}

int getPowerAttackDamageBonus(const Character& character,
                              const Weapon& weapon)
{
    return calculatePowerAttackDamageBonus(
        getPowerAttackPenalty(character), weapon.type, weapon.properties);
}

int getMovementSpeed(const Character& character)
{
    return getEffectiveSpeed(character) * 5;
}

uint32_t getExperienceToNextLevel(const Character& character)
{
    if (character.level >= MAX_CHARACTER_LEVEL)
        return 0;

    uint32_t nextLevelExperience =
        getExperienceForLevel(character.level + 1);

    return character.xp < nextLevelExperience
        ? nextLevelExperience - character.xp
        : 0;
}

//==================================================
// Skills
//==================================================

SkillAptitude getSkillAptitude(CharacterClass characterClass,
                               Skill skill)
{
    switch (characterClass)
    {
        case CLASS_FIGHTER:
            switch (skill)
            {
                case SKILL_CLIMB:
                case SKILL_INTIMIDATE:
                    return SKILL_EXCELLENT;

                case SKILL_PERCEPTION:
                    return SKILL_GOOD;

                default:
                    return SKILL_POOR;
            }

        case CLASS_ROGUE:
            switch (skill)
            {
                case SKILL_STEALTH:
                case SKILL_ACROBATICS:
                case SKILL_DISABLE_DEVICE:
                    return SKILL_EXCELLENT;

                case SKILL_CLIMB:
                    return SKILL_GOOD;

                case SKILL_DIPLOMACY:
                case SKILL_PERCEPTION:
                    return SKILL_GOOD;

                default:
                    return SKILL_AVERAGE;
            }

        case CLASS_WIZARD:
            switch (skill)
            {
                case SKILL_PERCEPTION:
                    return SKILL_GOOD;

                default:
                    return SKILL_POOR;
            }

        case CLASS_CLERIC:
            switch (skill)
            {
                case SKILL_DIPLOMACY:
                case SKILL_PERCEPTION:
                    return SKILL_GOOD;

                case SKILL_CLIMB:
                    return SKILL_AVERAGE;

                default:
                    return SKILL_AVERAGE;
            }
    }

    return SKILL_POOR;
}

int getSkillRank(SkillAptitude aptitude,
                 uint8_t level)
{
    switch (aptitude)
    {
        case SKILL_NONE:
            return 0;

        case SKILL_POOR:
            return level / 4;

        case SKILL_AVERAGE:
            return level / 2;

        case SKILL_GOOD:
            return level;

        case SKILL_EXCELLENT:
            return level + 2;
    }

    return 0;
}

static AbilityScore getSkillAbility(Skill skill)
{
    switch (skill)
    {
        case SKILL_ACROBATICS:
        case SKILL_STEALTH:
            return ABILITY_DEXTERITY;

        case SKILL_DIPLOMACY:
        case SKILL_INTIMIDATE:
            return ABILITY_CHARISMA;

        case SKILL_DISABLE_DEVICE:
            return ABILITY_INTELLIGENCE;

        case SKILL_CLIMB:
            return ABILITY_STRENGTH;

        case SKILL_PERCEPTION:
            return ABILITY_WISDOM;
    }

    return ABILITY_INTELLIGENCE;
}

int getSkillBonus(const Character& character,
                  Skill skill)
{
    AbilityScore ability = getSkillAbility(skill);

    // Pathfinder armor check penalties apply to physical traversal skills.
    // ItemInstance preserves masterwork adjustments; both worn slots count.
    const int armorCheckPenalty =
        (skill == SKILL_CLIMB || skill == SKILL_ACROBATICS)
            ? getItemArmorCheckPenalty(character.equipment.equipped[SLOT_ARMOR]) +
              getItemArmorCheckPenalty(character.equipment.equipped[SLOT_SHIELD])
            : 0;

    SkillAptitude aptitude =
        getSkillAptitude(character.characterClass,
                         skill);

    return getSkillRank(aptitude,
                        character.level)
         + getAbilityModifier(character,
                              ability)
         + armorCheckPenalty
         - (hasCondition(character, CONDITION_SICKENED) ? 2 : 0)
         - (ability == ABILITY_INTELLIGENCE &&
            hasCondition(character, CONDITION_MENTAL_IMPAIRMENT) ? 2 : 0)
         + (skill == SKILL_STEALTH &&
            character.equipment.equipped[SLOT_MELEE_WEAPON].itemID == ITEM_WINTERS_WHISPER
                ? 2 : 0)
         + (skill == SKILL_STEALTH &&
            hasCondition(character, CONDITION_POTION_INVISIBLE) &&
            !isCharacterInBeholderAntimagic(character) ? 20 : 0);
}

//==================================================
// Saving Throws
//==================================================

int getFortitudeSave(const Character& character)
{
    return calculateSavingThrowBonus(
        getBaseSave(
            character.characterClass,
            SAVE_FORTITUDE,
            character.level),
        getAbilityModifier(character, ABILITY_CONSTITUTION));
}

int getReflexSave(const Character& character)
{
    return calculateSavingThrowBonus(
        getBaseSave(
            character.characterClass,
            SAVE_REFLEX,
            character.level),
        getAbilityModifier(character, ABILITY_DEXTERITY)) -
        (hasCondition(character, CONDITION_PARTIAL_PETRIFICATION) ? 2 : 0);
}

int getWillSave(const Character& character)
{
    return calculateSavingThrowBonus(
        getBaseSave(
            character.characterClass,
            SAVE_WILL,
            character.level),
        getAbilityModifier(character, ABILITY_WISDOM)) -
        (hasCondition(character, CONDITION_MENTAL_IMPAIRMENT) ? 2 : 0);
}

//==================================================
// Status
//==================================================

bool isAlive(const Character& character)
{
    return character.state == STATE_ALIVE;
}

bool isDead(const Character& character)
{
    return character.state == STATE_DEAD ||
           character.state == STATE_TURNED;
}

bool isConscious(const Character& character)
{
    return character.state == STATE_ALIVE;
}

bool canAct(const Character& character)
{
    return canCharacterAct(character);
}

bool isLootable(const Character& character)
{
    // STATE_TURNED is retained for compatibility with dungeon state created
    // before Turn Undead began using the normal monster-defeat pipeline.
    return character.state == STATE_DEAD ||
           character.state == STATE_TURNED;
}

const char* getCharacterClassName(CharacterClass characterClass)
{
    switch (characterClass)
    {
        case CLASS_FIGHTER:
            return "Fighter";

        case CLASS_ROGUE:
            return "Rogue";

        case CLASS_WIZARD:
            return "Wizard";

        case CLASS_CLERIC:
            return "Cleric";

        default:
            return "Unknown";
    }
}

//==================================================
// Inventory & Equipment
//==================================================

bool canEquip(ItemID item)
{
    const Item* itemInfo = getItem(item);

    if (itemInfo == nullptr)
        return false;

    switch (itemInfo->type)
    {
        case ITEMTYPE_WEAPON:
        case ITEMTYPE_ARMOR:
        case ITEMTYPE_SHIELD:

        case ITEMTYPE_RING:
        case ITEMTYPE_HEAD:
        case ITEMTYPE_HEADBAND:
        case ITEMTYPE_NECK:
        case ITEMTYPE_CHEST:
        case ITEMTYPE_BODY:
        case ITEMTYPE_BELT:
        case ITEMTYPE_HANDS:
        case ITEMTYPE_FEET:
        case ITEMTYPE_SHOULDERS:
        case ITEMTYPE_WRISTS:
            return true;

        default:
            return false;
    }
}

EquipmentSlot getEquipmentSlot(ItemID item)
{
    const Item* itemInfo = getItem(item);

    if (itemInfo == nullptr)
        return NUM_EQUIPMENT_SLOTS;

    switch (itemInfo->type)
    {
        case ITEMTYPE_WEAPON:
        {
            const Weapon* weapon = getWeapon(item);

            if (weapon == nullptr)
                return NUM_EQUIPMENT_SLOTS;

            return (weapon->type == WEAPON_MELEE)
                 ? SLOT_MELEE_WEAPON
                 : SLOT_RANGED_WEAPON;
        }

        case ITEMTYPE_ARMOR:
            return SLOT_ARMOR;

        case ITEMTYPE_SHIELD:
            return SLOT_SHIELD;

        default:
            return NUM_EQUIPMENT_SLOTS;
    }
}

bool isSupportedEquipmentSlot(EquipmentSlot slot)
{
    return slot == SLOT_MELEE_WEAPON || slot == SLOT_RANGED_WEAPON ||
           slot == SLOT_ARMOR || slot == SLOT_SHIELD;
}

bool isItemCompatibleWithEquipmentSlot(const ItemInstance& item,
                                       EquipmentSlot slot)
{
    return isSupportedEquipmentSlot(slot) &&
           getEquipmentSlot(item.itemID) == slot;
}

EquipResult getEquipmentCompatibility(const Character& character,
                                      const ItemInstance& item)
{
    EquipmentSlot slot = getEquipmentSlot(item.itemID);

    if (!isSupportedEquipmentSlot(slot))
        return EQUIP_INVALID_ITEM;

    if (slot == SLOT_MELEE_WEAPON)
    {
        const Weapon* weapon = getWeapon(item.itemID);
        if (weapon != nullptr &&
            (weapon->properties & WEAPON_PROP_TWO_HANDED) != 0 &&
            character.equipment.equipped[SLOT_SHIELD].itemID != ITEM_NONE)
        {
            return EQUIP_TWO_HANDED_CONFLICT;
        }
    }
    else if (slot == SLOT_SHIELD)
    {
        const ItemInstance& melee =
            character.equipment.equipped[SLOT_MELEE_WEAPON];
        const Weapon* weapon = getWeapon(melee.itemID);
        if (weapon != nullptr &&
            (weapon->properties & WEAPON_PROP_TWO_HANDED) != 0)
        {
            return EQUIP_TWO_HANDED_CONFLICT;
        }
    }

    return EQUIP_SUCCESS;
}

EquipResult equipItemWithResult(Character& character,
                               const ItemInstance& selectedItem)
{
    const ItemInstance item = selectedItem;
    if (!hasItem(character, item))
        return EQUIP_NOT_OWNED;

    EquipResult compatibility = getEquipmentCompatibility(character, item);
    if (compatibility != EQUIP_SUCCESS)
        return compatibility;

    EquipmentSlot slot = getEquipmentSlot(item.itemID);
    const InventoryData originalInventory = character.inventory;
    const ItemInstance oldItem = character.equipment.equipped[slot];

    // Remove the incoming instance first. This creates room for the outgoing
    // instance and permits a valid one-for-one swap in a full inventory.
    if (!removeItem(character, item))
        return EQUIP_NOT_OWNED;

    if (oldItem.itemID != ITEM_NONE)
    {
        if (!addItem(character, oldItem))
        {
            character.inventory = originalInventory;
            return EQUIP_INVENTORY_ERROR;
        }
    }

    character.equipment.equipped[slot] = item;
    return EQUIP_SUCCESS;
}

bool equipItem(Character& character, const ItemInstance& item)
{
    return equipItemWithResult(character, item) == EQUIP_SUCCESS;
}

bool equipItem(Character& character, ItemID item)
{
    for (uint8_t i = 0; i < character.inventory.itemCount; i++)
    {
        const ItemInstance& instance = character.inventory.slots[i].item;

        if (instance.itemID == item)
        {
            const ItemInstance selected = instance;
            return equipItem(character, selected);
        }
    }

    return false;
}

bool unequipItem(Character& character, EquipmentSlot slot)
{
    if (!isSupportedEquipmentSlot(slot))
        return false;

    ItemInstance item = character.equipment.equipped[slot];

    if (item.itemID == ITEM_NONE)
        return false;

    if (!addItem(character, item))
        return false;

    character.equipment.equipped[slot] = makeItemInstance(ITEM_NONE);

    return true;
}

static bool isValidInventoryItem(const ItemInstance& item)
{
    return isValidItemInstance(item);
}

static bool isStackableItem(const ItemInstance& item)
{
    const Item* itemInfo = getItem(item.itemID);

    return itemInfo != nullptr && itemInfo->stackable;
}

void clearInventory(InventoryData& inventory)
{
    for (uint8_t i = 0; i < MAX_INVENTORY; i++)
    {
        inventory.slots[i].item = makeItemInstance(ITEM_NONE);
        inventory.slots[i].quantity = 0;
    }

    inventory.itemCount = 0;
    inventory.gold = 0;
}

const InventorySlot* getInventorySlot(
    const InventoryData& inventory,
    uint8_t index)
{
    return index < inventory.itemCount ? &inventory.slots[index] : nullptr;
}

InventorySlot* getInventorySlot(InventoryData& inventory, uint8_t index)
{
    return index < inventory.itemCount ? &inventory.slots[index] : nullptr;
}

uint16_t getItemQuantity(const InventoryData& inventory, ItemID item)
{
    return getItemQuantity(inventory.slots, inventory.itemCount, item);
}

uint16_t getItemQuantity(
    const InventoryData& inventory,
    const ItemInstance& item)
{
    return getItemQuantity(inventory.slots, inventory.itemCount, item);
}

uint16_t getItemQuantity(
    const InventorySlot slots[],
    uint8_t itemCount,
    ItemID item)
{
    uint16_t quantity = 0;

    for (uint8_t i = 0; i < itemCount; i++)
    {
        const InventorySlot& slot = slots[i];

        if (slot.item.itemID == item)
            quantity += slot.quantity;
    }

    return quantity;
}

uint16_t getItemQuantity(
    const InventorySlot slots[],
    uint8_t itemCount,
    const ItemInstance& item)
{
    uint16_t quantity = 0;

    for (uint8_t i = 0; i < itemCount; i++)
    {
        const InventorySlot& slot = slots[i];

        if (slot.item == item)
            quantity += slot.quantity;
    }

    return quantity;
}

bool inventoryFull(const InventoryData& inventory)
{
    return inventory.itemCount >= MAX_INVENTORY;
}

bool addInventoryItem(
    InventoryData& inventory,
    const ItemInstance& item,
    uint8_t quantity)
{
    return addItemToSlots(
        inventory.slots,
        inventory.itemCount,
        MAX_INVENTORY,
        item,
        quantity);
}

bool addInventoryItem(
    InventoryData& inventory,
    ItemID item,
    uint8_t quantity)
{
    return addInventoryItem(inventory, makeItemInstance(item), quantity);
}

bool addItemToSlots(
    InventorySlot slots[],
    uint8_t& itemCount,
    uint8_t capacity,
    const ItemInstance& item,
    uint8_t quantity)
{
    if (!isValidInventoryItem(item) || quantity == 0 ||
        itemCount > capacity)
    {
        return false;
    }

    if (isUniqueWeapon(item.itemID)) {
        if (quantity != 1) return false;
        for (uint8_t i = 0; i < itemCount; ++i)
            if (slots[i].item.itemID == item.itemID) return false;
    }

    if (isStackableItem(item))
    {
        for (uint8_t i = 0; i < itemCount; i++)
        {
            InventorySlot& slot = slots[i];

            if (slot.item != item)
                continue;

            if (quantity > UINT8_MAX - slot.quantity)
                return false;

            slot.quantity += quantity;
            return true;
        }

        if (itemCount >= capacity)
            return false;

        InventorySlot& slot = slots[itemCount++];
        slot.item = item;
        slot.quantity = quantity;
        return true;
    }

    if (quantity > capacity - itemCount)
        return false;

    for (uint8_t i = 0; i < quantity; i++)
    {
        InventorySlot& slot = slots[itemCount++];
        slot.item = item;
        slot.quantity = 1;
    }

    return true;
}

bool addItemToSlots(
    InventorySlot slots[],
    uint8_t& itemCount,
    uint8_t capacity,
    ItemID item,
    uint8_t quantity)
{
    return addItemToSlots(
        slots,
        itemCount,
        capacity,
        makeItemInstance(item),
        quantity);
}

bool removeInventoryItem(
    InventoryData& inventory,
    const ItemInstance& item,
    uint8_t quantity)
{
    return removeItemFromSlots(
        inventory.slots,
        inventory.itemCount,
        MAX_INVENTORY,
        item,
        quantity);
}

bool removeInventoryItem(
    InventoryData& inventory,
    ItemID item,
    uint8_t quantity)
{
    return removeItemFromSlots(
        inventory.slots,
        inventory.itemCount,
        MAX_INVENTORY,
        item,
        quantity);
}

static bool removeItemFromSlotsInternal(
    InventorySlot slots[],
    uint8_t& itemCount,
    uint8_t capacity,
    const ItemInstance& selectedItem,
    bool matchExactInstance,
    uint8_t quantity)
{
    const ItemInstance item = selectedItem;
    if (!isValidInventoryItem(item) || quantity == 0 || itemCount > capacity)
    {
        return false;
    }

    uint16_t available = matchExactInstance
        ? getItemQuantity(slots, itemCount, item)
        : getItemQuantity(slots, itemCount, item.itemID);

    if (available < quantity)
        return false;

    for (uint8_t i = 0; i < itemCount && quantity > 0;)
    {
        InventorySlot& slot = slots[i];

        bool matches = matchExactInstance
            ? slot.item == item
            : slot.item.itemID == item.itemID;

        if (!matches)
        {
            i++;
            continue;
        }

        uint8_t removed = slot.quantity < quantity
            ? slot.quantity
            : quantity;
        slot.quantity -= removed;
        quantity -= removed;

        if (slot.quantity > 0)
        {
            i++;
            continue;
        }

        for (uint8_t j = i; j + 1 < itemCount; j++)
            slots[j] = slots[j + 1];

        itemCount--;
        slots[itemCount].item = makeItemInstance(ITEM_NONE);
        slots[itemCount].quantity = 0;
    }

    return true;
}

bool removeItemFromSlots(
    InventorySlot slots[],
    uint8_t& itemCount,
    uint8_t capacity,
    const ItemInstance& item,
    uint8_t quantity)
{
    return removeItemFromSlotsInternal(
        slots, itemCount, capacity, item, true, quantity);
}

bool removeItemFromSlots(
    InventorySlot slots[],
    uint8_t& itemCount,
    uint8_t capacity,
    ItemID item,
    uint8_t quantity)
{
    return removeItemFromSlotsInternal(
        slots,
        itemCount,
        capacity,
        makeItemInstance(item),
        false,
        quantity);
}

bool addItem(Character& character,
             const ItemInstance& item,
             uint8_t quantity)
{
    return addInventoryItem(character.inventory, item, quantity);
}

bool addItem(Character& character, ItemID item, uint8_t quantity)
{
    return addInventoryItem(character.inventory, item, quantity);
}

bool removeItem(Character& character,
                const ItemInstance& item,
                uint8_t quantity)
{
    return removeInventoryItem(character.inventory, item, quantity);
}

bool removeItem(Character& character, ItemID item, uint8_t quantity)
{
    return removeInventoryItem(character.inventory, item, quantity);
}

bool hasItem(const Character& character, const ItemInstance& item)
{
    return getItemQuantity(character.inventory, item) > 0;
}

bool hasItem(const Character& character, ItemID item)
{
    return getItemQuantity(character.inventory, item) > 0;
}

uint16_t getItemQuantity(const Character& character,
                         const ItemInstance& item)
{
    return getItemQuantity(character.inventory, item);
}

uint16_t getItemQuantity(const Character& character, ItemID item)
{
    return getItemQuantity(character.inventory, item);
}

bool inventoryFull(const Character& character)
{
    return inventoryFull(character.inventory);
}

ItemID getEquippedItem(const Character& character, EquipmentSlot slot)
{
    return character.equipment.equipped[slot].itemID;
}

const char* getEquippedItemName(const Character& character,
                                EquipmentSlot slot)
{
    static char name[40];
    formatItemInstanceName(character.equipment.equipped[slot],
                           name, sizeof(name), true);
    return name;
}
