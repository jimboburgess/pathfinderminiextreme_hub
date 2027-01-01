//
// Created by james on 7/12/2026.
//

#ifndef PATHFINDERMINIEXTREME_025_ITEMS_H
#define PATHFINDERMINIEXTREME_025_ITEMS_H

#include <stddef.h>
#include <stdint.h>
#include "abilities.h"

struct Character;


//==================================================
// Items IDs
//==================================================

enum ItemID : uint8_t
{
    ITEM_NONE = 0,

    //======================================================
    // Simple Melee Weapons
    //======================================================

    ITEM_CLUB,
    ITEM_DAGGER,
    ITEM_GREATCLUB,
    ITEM_LIGHT_HAMMER,
    ITEM_MACE,
    ITEM_MORNINGSTAR,
    ITEM_QUARTERSTAFF,
    ITEM_SHORTSPEAR,
    ITEM_SICKLE,
    ITEM_SPEAR,

    //======================================================
    // Martial Melee Weapons
    //======================================================

    ITEM_BATTLEAXE,
    ITEM_FALCHION,
    ITEM_FLAIL,
    ITEM_GREATAXE,
    ITEM_GREATSWORD,
    ITEM_HEAVY_PICK,
    ITEM_LANCE,
    ITEM_LONGSWORD,
    ITEM_RAPIER,
    ITEM_SCIMITAR,
    ITEM_TRIDENT,
    ITEM_WARHAMMER,

    //======================================================
    // Ranged Weapons
    //======================================================

    ITEM_SHORTBOW,
    ITEM_LONGBOW,
    ITEM_COMPOSITE_LONGBOW,
    ITEM_LIGHT_CROSSBOW,
    ITEM_HEAVY_CROSSBOW,
    ITEM_SLING,

    //======================================================
    // Natural Weapons
    //======================================================

    ITEM_BITE,
    ITEM_CLAWS,
    ITEM_SLAM,
    ITEM_TENTACLE,
    ITEM_PSEUDOPOD,

    //======================================================
    // Armor
    //======================================================

    ITEM_PADDED_ARMOR,
    ITEM_QUILTED_ARMOR,
    ITEM_LEATHER_ARMOR,
    ITEM_STUDDED_LEATHER,
    ITEM_CHAIN_SHIRT,

    ITEM_HIDE_ARMOR,
    ITEM_SCALE_MAIL,
    ITEM_BREASTPLATE,
    ITEM_CHAINMAIL,

    ITEM_SPLINT_MAIL,
    ITEM_BANDED_MAIL,
    ITEM_HALF_PLATE,
    ITEM_FULL_PLATE,

    //======================================================
    // Natural Armor
    //======================================================

    ITEM_NATURAL_ARMOR_1,
    ITEM_NATURAL_ARMOR_2,
    ITEM_NATURAL_ARMOR_3,
    ITEM_NATURAL_ARMOR_4,
    ITEM_NATURAL_ARMOR_5,

    //======================================================
    // Shields
    //======================================================

    ITEM_BUCKLER,
    ITEM_LIGHT_WOODEN_SHIELD,
    ITEM_LIGHT_STEEL_SHIELD,
    ITEM_HEAVY_WOODEN_SHIELD,
    ITEM_HEAVY_STEEL_SHIELD,
    ITEM_TOWER_SHIELD,

    //======================================================
    // Potions
    //======================================================

    ITEM_POTION_CURE_LIGHT_WOUNDS,
    ITEM_POTION_CURE_MODERATE_WOUNDS,
    ITEM_POTION_CURE_SERIOUS_WOUNDS,
    ITEM_POTION_CURE_CRITICAL_WOUNDS,

    ITEM_POTION_BULLS_STRENGTH,
    ITEM_POTION_CATS_GRACE,
    ITEM_POTION_BEARS_ENDURANCE,
    ITEM_POTION_FOXS_CUNNING,
    ITEM_POTION_OWLS_WISDOM,
    ITEM_POTION_EAGLES_SPLENDOR,

    ITEM_POTION_BARKSKIN,
    ITEM_POTION_SHIELD_OF_FAITH,
    ITEM_POTION_RESIST_ENERGY,
    ITEM_POTION_PROTECTION_FROM_EVIL,
    ITEM_POTION_REMOVE_FEAR,

    ITEM_POTION_INVISIBILITY,
    ITEM_POTION_HASTE,
    ITEM_POTION_HEROISM,
    ITEM_POTION_FLY,
    ITEM_POTION_WATER_BREATHING,

    //======================================================
    // Adventuring Gear
    //======================================================

    ITEM_TORCH,
    ITEM_ROPE,
    ITEM_BEDROLL,
    ITEM_RATIONS,
    ITEM_WATERSKIN,
    ITEM_CROWBAR,
    ITEM_FLINT_AND_STEEL,
    ITEM_GRAPPLING_HOOK,
    ITEM_THIEVES_TOOLS,
    ITEM_SHOVEL,
    ITEM_HAMMER,
    ITEM_IRON_SPIKES,

    //======================================================
    // Treasure
    //======================================================

    ITEM_SILVER_RING,
    ITEM_GOLD_RING,
    ITEM_PEARL,
    ITEM_RUBY,
    ITEM_EMERALD,
    ITEM_SAPPHIRE,
    ITEM_DIAMOND,
    ITEM_SILVER_GOBLET,
    ITEM_GOLDEN_IDOL,
    ITEM_JEWELED_CROWN,

    //======================================================
    // Quest Items
    //======================================================

    ITEM_DRAGON_EGG,
    ITEM_ANCIENT_RELIC,
    ITEM_ROYAL_SEAL,
    ITEM_GOBLIN_KINGS_CROWN,
    ITEM_LOST_NECKLACE,
    ITEM_SACRED_CHALICE,
    ITEM_MYSTERIOUS_CRYSTAL,
    ITEM_KINGS_LETTER,

    // Appended so every previously persisted ItemID keeps its numeric value.
    ITEM_SCROLL_MAGIC_MISSILE,
    ITEM_SCROLL_SLEEP,
    ITEM_SCROLL_GREASE,

    // Appended so every previously persisted ItemID keeps its numeric value.
    ITEM_MANA_POTION,

    // Appended so every previously persisted ItemID keeps its numeric value.
    ITEM_SCYTHE,

    // Appended so every previously persisted ItemID keeps its numeric value.
    ITEM_MASTERWORK_THIEVES_TOOLS,

    // Appended so every previously persisted ItemID keeps its numeric value.
    ITEM_SCROLL_CURE_LIGHT_WOUNDS,

    // Appended so every previously persisted ItemID keeps its numeric value.
    ITEM_ANTIDOTE,

    // Appended natural weapon for the Medium Spider's weaker bite.
    ITEM_SMALL_BITE,

    // Stable IDs appended after all persisted items. Never reorder.
    ITEM_SHORTSWORD,
    ITEM_SPELLBREAKER,
    ITEM_EMBERFANG,
    ITEM_WINTERS_WHISPER,
    ITEM_STORMCALLER,
    ITEM_WIDOWS_KISS,
    ITEM_DAWNBRINGER,

    ITEM_SPECTRAL_TOUCH,

    // Q1B mundane gear and trade goods. Append after every persisted ItemID.
    ITEM_SILK_ROPE,
    ITEM_FLASK_OIL,
    ITEM_CANDLE,
    ITEM_CHALK,
    ITEM_SACK,
    ITEM_BELL,
    ITEM_SMALL_MIRROR,
    ITEM_WHETSTONE,
    ITEM_BALL_OF_WAX,
    ITEM_JAR_OF_HONEY,
    ITEM_SOAP,
    ITEM_TWINE,
    ITEM_NEEDLE_AND_THREAD,
    ITEM_FLASK_OF_INK,
    ITEM_GARLIC,
    ITEM_INCENSE,
    ITEM_PARCHMENT,
    ITEM_EMPTY_GLASS_FLASK,
    ITEM_FISHING_POLE,
    ITEM_FISHING_TACKLE,

    // H5 scroll appended after every existing saved ItemID.
    ITEM_SCROLL_FLY,
    ITEM_CLIMBERS_KIT,
    ITEM_PITON,
    ITEM_LADDER,
    ITEM_WOODEN_PLANK,

    ITEM_COUNT
};

static_assert(ITEM_COUNT <= UINT8_MAX,
              "ItemID no longer fits in its compact storage type.");

// Existing potion rows use effect indices 0-19. This names the appended
// definition's opaque index even though restoration strength is kept in its
// own rule constant below.
constexpr uint16_t MANA_POTION_EFFECT_INDEX = 20;
constexpr int MANA_POTION_RESTORE_AMOUNT = 4;
constexpr uint16_t ANTIDOTE_EFFECT_INDEX = 21;

// Weapon database indices are independent from ItemID values.  Keep this
// appended entry named so later item additions cannot accidentally shift it.
constexpr uint16_t SCYTHE_WEAPON_EFFECT_INDEX = 33;
constexpr uint16_t SMALL_BITE_WEAPON_EFFECT_INDEX = 34;
constexpr uint16_t SHORTSWORD_WEAPON_EFFECT_INDEX = 35;
constexpr uint16_t SPECTRAL_TOUCH_WEAPON_EFFECT_INDEX = 36;

// Per-instance weapon quality.  These are flags so one generated weapon can
// combine properties (for example Flaming + Keen) without adding ItemIDs.
// Existing bit values are persisted. Burst abilities use the remaining bits.
// Masterwork applies to manufactured armor/shields too; magic implies it.
enum WeaponProperty : uint8_t
{
    WEAPON_PROPERTY_NONE       = 0,
    WEAPON_PROPERTY_FLAMING    = 1 << 0,
    WEAPON_PROPERTY_FROST      = 1 << 1,
    WEAPON_PROPERTY_SHOCK      = 1 << 2,
    WEAPON_PROPERTY_KEEN       = 1 << 3,
    WEAPON_PROPERTY_MASTERWORK = 1 << 4,
    WEAPON_PROPERTY_FLAMING_BURST = 1 << 5,
    WEAPON_PROPERTY_ICY_BURST = 1 << 6,
    WEAPON_PROPERTY_SHOCKING_BURST = 1 << 7
};

constexpr uint8_t WEAPON_MAGICAL_PROPERTY_MASK =
    WEAPON_PROPERTY_FLAMING | WEAPON_PROPERTY_FROST |
    WEAPON_PROPERTY_SHOCK | WEAPON_PROPERTY_KEEN |
    WEAPON_PROPERTY_FLAMING_BURST | WEAPON_PROPERTY_ICY_BURST |
    WEAPON_PROPERTY_SHOCKING_BURST;
constexpr uint8_t WEAPON_PROPERTY_MASK =
    WEAPON_MAGICAL_PROPERTY_MASK | WEAPON_PROPERTY_MASTERWORK;

struct ItemInstance
{
    ItemID itemID;
    int8_t enhancementBonus;
    uint8_t weaponProperties;
};

static_assert(sizeof(ItemInstance) == 3,
              "ItemInstance must remain compact for entity storage.");

// Keep this constructor inline for the portable headless targets.
inline ItemInstance makeItemInstance(ItemID itemID)
{
    switch (itemID) {
        case ITEM_SPELLBREAKER: return {itemID, 2, WEAPON_PROPERTY_NONE};
        case ITEM_EMBERFANG: return {itemID, 2, WEAPON_PROPERTY_FLAMING_BURST};
        case ITEM_WINTERS_WHISPER: return {itemID, 1, WEAPON_PROPERTY_FROST};
        case ITEM_STORMCALLER: return {itemID, 3, WEAPON_PROPERTY_SHOCKING_BURST};
        case ITEM_WIDOWS_KISS: return {itemID, 1, WEAPON_PROPERTY_NONE};
        case ITEM_DAWNBRINGER: return {itemID, 3, WEAPON_PROPERTY_NONE};
        default: return {itemID, 0, WEAPON_PROPERTY_NONE};
    }
}

inline bool operator==(const ItemInstance& left,
                       const ItemInstance& right)
{
    return left.itemID == right.itemID &&
           left.enhancementBonus == right.enhancementBonus &&
           left.weaponProperties == right.weaponProperties;
}

inline bool operator!=(const ItemInstance& left,
                       const ItemInstance& right)
{
    return !(left == right);
}

enum ItemIcon
{
    ICON_NONE,

    //========================
    // Weapons
    //========================

    ICON_SWORD,
    ICON_AXE,
    ICON_DAGGER,
    ICON_MACE,
    ICON_CLUB,
    ICON_HAMMER,
    ICON_SPEAR,
    ICON_BOW,
    ICON_CROSSBOW,
    ICON_STAFF,

    //========================
    // Equipment
    //========================

    ICON_ARMOR,
    ICON_SHIELD,

    //========================
    // Magic
    //========================

    ICON_POTION,
    ICON_SCROLL,
    ICON_WAND,

    //========================
    // Adventuring Gear
    //========================

    ICON_TORCH,
    ICON_ROPE,
    ICON_LANTERN,
    ICON_TOOLS,
    ICON_KEY,
    ICON_BAG,

    //========================
    // Treasure
    //========================

    ICON_GOLD,
    ICON_GEM,
    ICON_RING,
    ICON_GOBLET,
    ICON_CROWN,
    ICON_IDOL,

    //========================
    // Quest Items
    //========================

    ICON_EGG,
    ICON_RELIC,
    ICON_LETTER,
    ICON_CRYSTAL,

    //========================
    // Misc
    //========================

    ICON_MISC,

    ICON_MAX
};

enum ItemType
{
    ITEMTYPE_NONE,

    ITEMTYPE_WEAPON,
    ITEMTYPE_ARMOR,
    ITEMTYPE_SHIELD,

    ITEMTYPE_POTION,
    ITEMTYPE_SCROLL,
    ITEMTYPE_WAND,
    ITEMTYPE_ROD,

    ITEMTYPE_RING,
    ITEMTYPE_HEAD,
    ITEMTYPE_HEADBAND,
    ITEMTYPE_NECK,
    ITEMTYPE_CHEST,
    ITEMTYPE_BODY,
    ITEMTYPE_BELT,
    ITEMTYPE_HANDS,
    ITEMTYPE_FEET,
    ITEMTYPE_SHOULDERS,
    ITEMTYPE_WRISTS,

    ITEMTYPE_ADVENTURING_GEAR,

    ITEMTYPE_TREASURE,

    ITEMTYPE_QUEST,

    ITEMTYPE_MISC,
    ITEMTYPE_TRADE_GOOD
};


enum EquipmentSlot
{
    SLOT_MELEE_WEAPON,
    SLOT_RANGED_WEAPON,
    SLOT_SHIELD,
    SLOT_ARMOR,

    SLOT_BELT,
    SLOT_BODY,
    SLOT_CHEST,
    SLOT_EYES,
    SLOT_HANDS,
    SLOT_HEAD,
    SLOT_HEADBAND,
    SLOT_NECK,

    SLOT_RING_1,
    SLOT_RING_2,

    SLOT_SHOULDERS,
    SLOT_WRISTS,

    NUM_EQUIPMENT_SLOTS
};

enum Rarity
{
    RARITY_COMMON,
    RARITY_UNCOMMON,
    RARITY_RARE,
    RARITY_EPIC,
    RARITY_LEGENDARY
};

enum DungeonTheme
{
    THEME_ANY,
    THEME_GENERAL,

    // Common dungeon types
    THEME_GOBLIN,
    THEME_SPIDER,
    THEME_UNDEAD,
    THEME_DARK_MAGIC,
    THEME_OOZE,
    THEME_SWARM,
    THEME_DRAGON,

    // Environment
    THEME_CAVE,
    THEME_MINE,
    THEME_CRYPT,
    THEME_TEMPLE,
    THEME_CASTLE,
    THEME_FOREST,
    THEME_RUINS,

    // Rare / Special
    THEME_TREASURE,
    THEME_BOSS
};

struct Item
{
    const char* name;

    ItemType type;

    uint16_t effectIndex;

    uint16_t value; // Base shop buy price; zero means not normally tradable.
    uint16_t weight;

    ItemIcon icon;

    bool stackable;
    bool consumable;

    Rarity rarity;
    DungeonTheme theme;

    const char* description;
};

//==================================================
// Damage Types
//==================================================

//==================================================
// Weapon
//==================================================

enum WeaponType
{
    WEAPON_MELEE,
    WEAPON_RANGED
};

// Broad weapon families used by class features.  Groups deliberately describe
// technique rather than a single ItemID, so a trained character can replace or
// upgrade a weapon without losing specialization.
enum WeaponGroup : uint8_t
{
    WEAPON_GROUP_NONE,
    WEAPON_GROUP_BLADES,
    WEAPON_GROUP_AXES,
    WEAPON_GROUP_BLUDGEONS,
    WEAPON_GROUP_POLEARMS,
    WEAPON_GROUP_BOWS,
    WEAPON_GROUP_CROSSBOWS,
    WEAPON_GROUP_SLINGS,
    WEAPON_GROUP_NATURAL
};

enum WeaponProperties
{
    WEAPON_PROP_NONE            = 0,

    WEAPON_PROP_FINESSE         = 1 << 0,
    WEAPON_PROP_THROWN          = 1 << 1,
    WEAPON_PROP_REACH           = 1 << 2,
    WEAPON_PROP_TWO_HANDED      = 1 << 3,
    WEAPON_PROP_LIGHT           = 1 << 4,
    WEAPON_PROP_TRIP            = 1 << 5,
    WEAPON_PROP_DISARM          = 1 << 6,
    WEAPON_PROP_BRACE           = 1 << 7,
    WEAPON_PROP_DOUBLE          = 1 << 8,
    WEAPON_PROP_NONLETHAL       = 1 << 9,
};


//==================================================
// Armor
//==================================================

enum ArmorCategory
{
    ARMOR_LIGHT,
    ARMOR_MEDIUM,
    ARMOR_HEAVY
};


//==================================================
// Item Stucts
//==================================================

struct Weapon
{
    WeaponType type;

    DamageType damageType;

    uint8_t damageDice;
    uint8_t damageSides;

    uint8_t criticalThreat;      // Lowest die roll that threatens a crit (18,19,20)
    uint8_t criticalMultiplier;  // 2,3,4

    uint8_t rangeIncrement;      // 0 for melee

    uint32_t properties;

    WeaponGroup group;
};

inline bool hasWeaponProperty(const ItemInstance& item,
                              WeaponProperty property)
{
    return (item.weaponProperties & static_cast<uint8_t>(property)) != 0;
}

struct UniqueWeaponTemplate
{
    ItemID id;
    ItemID baseWeapon;
    uint8_t enhancement;
    uint8_t properties;
    uint32_t marketValue;
};
const UniqueWeaponTemplate* getUniqueWeaponTemplate(ItemID itemID);
bool isUniqueWeapon(ItemID itemID);
// Future quest scripts grant by stable ID; a character cannot receive it twice.
bool grantUniqueWeapon(Character& character, ItemID itemID);

bool isManufacturedWeapon(ItemID itemID);
bool isKeenEligibleWeapon(ItemID itemID);
bool isValidItemInstance(const ItemInstance& item, bool allowNone = false);

// Natural weapons/armor retain legacy save support but cannot be crafted.
bool isEnhanceableEquipment(ItemID itemID);
bool isMasterworkEquipment(const ItemInstance& item);
ItemInstance makeMasterworkEquipment(ItemID itemID);
ItemInstance makeMasterworkWeapon(ItemID itemID);

// Strict crafting API: actual enhancement 1..5, effective bonus <=10.
// Failure leaves output untouched. A bitset cannot store duplicate abilities;
// adding an already present ability is explicitly rejected by the mutator.
bool tryMakeMagicEquipment(ItemID itemID, uint8_t enhancement,
                           uint8_t properties, ItemInstance& output);
bool tryAddWeaponSpecialAbility(ItemInstance& item, WeaponProperty property);

// gp, including base + masterwork in market value; magic value is only the
// squared effective-bonus surcharge. Invalid instances have value zero.
uint32_t getItemMagicalValue(const ItemInstance& item);
uint32_t getItemMarketValue(const ItemInstance& item);
// Same base item, no downgrades/removals (elemental -> burst is permitted).
// Success quotes only new magical value minus old; failure sets cost to zero.
bool getEquipmentUpgradeCost(const ItemInstance& existing,
                             const ItemInstance& upgraded, uint32_t& cost);
int getItemArmorCheckPenalty(const ItemInstance& item);

// Legacy loot builder uses an effective budget capped at five and chooses
// affordable properties. Crafting callers should use the strict API above.
ItemInstance makeMagicWeapon(ItemID itemID,
                             uint8_t effectiveEnhancement,
                             uint8_t desiredProperties = WEAPON_PROPERTY_NONE);

uint8_t getEffectiveEnhancementBonus(const ItemInstance& item);
int getItemWeaponAttackBonus(const ItemInstance& item);
int getItemWeaponDamageBonus(const ItemInstance& item);
uint8_t getWeaponBurstCriticalDice(const ItemInstance& item, DamageType damageType,
                                   uint8_t criticalMultiplier, bool confirmed);
uint8_t getWeaponElementalDamageDice(const ItemInstance& item,
                                     DamageType damageType);

// Writes the complete generated name. Compact mode abbreviates only quality
// words so the base weapon remains visible on the 240x240 inventory rows.
void formatItemInstanceName(const ItemInstance& item,
                            char* buffer,
                            size_t bufferSize,
                            bool compact = false);

const char* getWeaponGroupName(WeaponGroup group);

struct Armor
{
    uint8_t armorBonus;
    int8_t maxDexBonus;
    int8_t armorCheckPenalty;
    uint8_t speed30;
    uint8_t speed20;
    uint8_t arcaneSpellFailure;
};

struct Shield
{
    uint8_t shieldBonus;
    int8_t maxDexBonus;
    int8_t armorCheckPenalty;
    uint8_t arcaneSpellFailure;
};

struct Scroll
{
    AbilityID taughtAbility;
    uint8_t casterLevel;
};

enum ScrollID : uint8_t
{
    SCROLL_MAGIC_MISSILE,
    SCROLL_SLEEP,
    SCROLL_GREASE,
    SCROLL_CURE_LIGHT_WOUNDS,
    SCROLL_FLY,
    SCROLL_COUNT
};

enum ScrollLearnResult : uint8_t
{
    SCROLL_LEARN_SUCCESS,
    SCROLL_LEARN_ALREADY_KNOWN,
    SCROLL_LEARN_NOT_ARCANE_CASTER,
    SCROLL_LEARN_INVALID_SCROLL,
    SCROLL_LEARN_SPELLBOOK_FULL,
    SCROLL_LEARN_CANNOT_LEARN
};

enum ManaPotionUseResult : uint8_t
{
    MANA_POTION_USE_SUCCESS,
    MANA_POTION_USE_INVALID_ITEM,
    MANA_POTION_USE_NO_MANA_POOL,
    MANA_POTION_USE_MANA_FULL,
    MANA_POTION_USE_INVENTORY_ERROR
};

enum AntidoteUseResult : uint8_t
{
    ANTIDOTE_USE_SUCCESS,
    ANTIDOTE_USE_INVALID_ITEM,
    ANTIDOTE_USE_NOT_POISONED,
    ANTIDOTE_USE_INVENTORY_ERROR
};

struct RationRecoveryResult
{
    int hpRestored = 0;
    int mpRestored = 0;
};

enum RationUseResult : uint8_t
{
    RATION_USE_SUCCESS,
    RATION_USE_NOT_AVAILABLE,
    RATION_USE_RESOURCES_FULL,
    RATION_USE_INVENTORY_ERROR
};

struct Wand
{
    AbilityID ability;
    uint8_t casterLevel;
    uint8_t maxCharges;
};
//==================================================
// Databases
//==================================================

// Master item database
extern const Item itemDatabase[];

// Specialized databases
extern const Weapon weaponDatabase[];

extern const Armor armorDatabase[];

extern const Shield shieldDatabase[];

extern const Scroll scrollDatabase[];

const Item* getItem(ItemID item);

const Weapon* getWeapon(ItemID item);

const Armor* getArmor(ItemID item);

const Shield* getShield(ItemID item);

const Scroll* getScroll(ItemID item);

ScrollLearnResult learnSpellFromScroll(
    Character& character,
    AbilityID abilityID);

ScrollLearnResult useSpellScroll(
    Character& character,
    const ItemInstance& scrollItem);

// Completes one town-rest unit of an active Wizard study project.  Returns
// false when no study was active.  Completion permanently adds the spell.
bool advanceSpellLearning(Character& character, bool& completed);

// Clears the one active Wizard study project and adds its spell if it was not
// already known.  Used both by rest completion and level-up completion.
bool completeSpellLearning(Character& character, AbilityID& completedAbility);

// Restores HP with the normal Cure Light Wounds potion effect and consumes one
// potion only on success.  This is shared by player inventory use and any
// explicitly configured monster that carries the same normal item.
bool useCureLightWoundsPotion(Character& character, int& amountRestored);

enum PotionUseResult : uint8_t
{
    POTION_USE_SUCCESS,
    POTION_USE_INVALID_ITEM,
    POTION_USE_NO_EFFECT,
    POTION_USE_ANTIMAGIC,
    POTION_USE_CONDITION_LIMIT,
    POTION_USE_INVENTORY_ERROR
};

struct PotionUseOutcome
{
    int hpRestored = 0;
    int mpRestored = 0;
    int durationRounds = 0;
    int bonus = 0;
    DamageType energyType = DAMAGE_NONE;
};

// Applies the item's fixed caster-level effect and consumes exactly one item
// only when its effect succeeds. A selected energy type is used for Resist Energy.
PotionUseResult usePotion(Character& character, const ItemInstance& potion,
                          PotionUseOutcome& outcome,
                          DamageType energyType = DAMAGE_FIRE);

// Applies the shared flying traversal condition and consumes one potion.
// Reusing the condition lets spells and future items grant identical pit
// protection without a separate movement path.
bool useFlyPotion(Character& character, int rounds = 10);

int calculateCureLightWoundsPotionHealing(int naturalRoll);

// Restores MP and consumes exactly the selected potion as one transaction.
// amountRestored is set to zero on every failure.
ManaPotionUseResult useManaPotion(
    Character& character,
    const ItemInstance& potionItem,
    int& amountRestored);

AntidoteUseResult useAntidote(
    Character& character,
    const ItemInstance& antidoteItem);

// Restores one quarter of each missing resource (minimum one point), then
// consumes exactly one carried ration. Conditions and class resources are not
// part of this item-use rule.
RationUseResult useRation(
    Character& character,
    RationRecoveryResult& result);

#endif // PATHFINDERMINIEXTREME_025_ITEMS_H
