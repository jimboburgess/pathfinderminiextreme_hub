//
// Created by james on 7/13/2026.
//

#ifndef PATHFINDERMINIEXTREME_025_ABILITIES_H
#define PATHFINDERMINIEXTREME_025_ABILITIES_H

#include <stdint.h>

#include "conditions.h"

struct Character;

//--------------------------------------------------
// Ability IDs
//--------------------------------------------------

enum AbilityID
{
    ABILITY_NONE,

    //------------------------------------------------
    // Universal Abilities
    //------------------------------------------------

    ABILITY_FIRE_BREATH,
    ABILITY_HEAL,
    ABILITY_PARALYZE,
    ABILITY_POISON,
    ABILITY_REGENERATION,
    ABILITY_SUMMON,
    ABILITY_MELEE_ATTACK,
    ABILITY_RANGED_ATTACK,

    //------------------------------------------------
    // Class Features
    //------------------------------------------------

    ABILITY_CHANNEL_ENERGY,
    ABILITY_TURN_UNDEAD,
    ABILITY_POWER_ATTACK,


    //------------------------------------------------
    // Cantrips
    //------------------------------------------------

    ABILITY_ACID_SPLASH,
    ABILITY_DISRUPT_UNDEAD,
    ABILITY_GUIDANCE,
    ABILITY_JOLT,
    ABILITY_LIGHT,
    ABILITY_RAY_OF_FROST,
    ABILITY_RESISTANCE,
    ABILITY_SPARK,

    //------------------------------------------------
    // Level 1
    //------------------------------------------------

    ABILITY_BANE,
    ABILITY_BLESS,
    ABILITY_BURNING_HANDS,
    ABILITY_CAUSE_FEAR,
    ABILITY_COLOR_SPRAY,
    ABILITY_CURE_LIGHT_WOUNDS,
    ABILITY_DOOM,
    ABILITY_ENLARGE_PERSON,
    ABILITY_EXPEDITIOUS_RETREAT,
    ABILITY_GREASE,
    ABILITY_MAGE_ARMOR,
    ABILITY_MAGIC_MISSILE,
    ABILITY_OBSCURING_MIST,
    ABILITY_RAY_OF_ENFEEBLEMENT,
    ABILITY_REDUCE_PERSON,
    ABILITY_REMOVE_FEAR,
    ABILITY_SHIELD,
    ABILITY_SHOCKING_GRASP,
    ABILITY_SLEEP,
    ABILITY_SNOWBALL,

    //------------------------------------------------
    // Level 2
    //------------------------------------------------

    ABILITY_ACID_ARROW,
    ABILITY_BEARS_ENDURANCE,
    ABILITY_BLINDNESS,
    ABILITY_BLUR,
    ABILITY_BULLS_STRENGTH,
    ABILITY_CATS_GRACE,
    ABILITY_CURE_MODERATE_WOUNDS,
    ABILITY_EAGLES_SPLENDOR,
    ABILITY_FLAMING_SPHERE,
    ABILITY_GLITTERDUST,
    ABILITY_HOLD_PERSON,
    ABILITY_LESSER_RESTORATION,
    ABILITY_OWLS_WISDOM,
    ABILITY_RESIST_ENERGY,
    ABILITY_SCORCHING_RAY,
    ABILITY_SHATTER,
    ABILITY_TOUCH_OF_IDIOCY,
    ABILITY_WEB,

    //------------------------------------------------
    // Level 3
    //------------------------------------------------

    ABILITY_BESTOW_CURSE,
    ABILITY_CURE_SERIOUS_WOUNDS,
    ABILITY_DEEP_SLUMBER,
    ABILITY_FIREBALL,
    ABILITY_HASTE,
    ABILITY_HEROISM,
    ABILITY_LIGHTNING_BOLT,
    ABILITY_MAGIC_CIRCLE,
    ABILITY_PROTECTION_FROM_ENERGY,
    ABILITY_REMOVE_DISEASE,
    ABILITY_SEARING_LIGHT,
    ABILITY_SLOW,
    ABILITY_STINKING_CLOUD,
    ABILITY_VAMPIRIC_TOUCH,

    //------------------------------------------------
    // Level 4
    //------------------------------------------------

    ABILITY_BLACK_TENTACLES,
    ABILITY_CONFUSION,
    ABILITY_CURE_CRITICAL_WOUNDS,
    ABILITY_FEAR,
    ABILITY_FIRE_SHIELD,
    ABILITY_FREEDOM_OF_MOVEMENT,
    ABILITY_GREATER_INVISIBILITY,
    ABILITY_ICE_STORM,
    ABILITY_RESTORATION,
    ABILITY_STONESKIN,
    ABILITY_WALL_OF_FIRE,

    //------------------------------------------------
    // Level 5+
    //------------------------------------------------

    ABILITY_CHAIN_LIGHTNING,
    ABILITY_CLOUDKILL,
    ABILITY_CONE_OF_COLD,
    ABILITY_DOMINATE_PERSON,
    ABILITY_FLAME_STRIKE,
    ABILITY_GREATER_HEROISM,
    ABILITY_HOLD_MONSTER,
    ABILITY_MASS_CURE_LIGHT_WOUNDS,
    ABILITY_MIND_BLANK,
    ABILITY_REGENERATE,
    ABILITY_TRUE_SEEING,
    ABILITY_WALL_OF_STONE,

    // Appended so existing persisted AbilityID values remain stable.
    ABILITY_SOUND_BURST,
    ABILITY_DIVINE_FAVOR,
    ABILITY_SHIELD_OF_FAITH,
    // Separate tradition row keeps scroll compatibility data-driven while
    // both versions share the same generic resistance resolver.
    ABILITY_RESIST_ENERGY_ARCANE,
    // Appended so existing persisted AbilityID values remain stable.
    ABILITY_INFLICT_LIGHT_WOUNDS,
    ABILITY_INFLICT_MODERATE_WOUNDS,
    ABILITY_INFLICT_SERIOUS_WOUNDS,
    ABILITY_PROTECTION_FROM_ENERGY_ARCANE,
    ABILITY_ACID_FOG,
    ABILITY_BLADE_BARRIER,
    // Appended so existing persisted AbilityID values remain stable.
    ABILITY_BATTLE_CRY,

    ABILITY_THROW_HEALING_POTION,

    // H5 spell appended after every existing serialized AbilityID.
    ABILITY_FLY,
    ABILITY_BULL_RUSH,

    ABILITY_MAX
};

enum AbilityType
{
    ABILITY_ARCANE,
    ABILITY_DIVINE,
    ABILITY_MONSTER,
    ABILITY_MARTIAL
};

// Saving-throw metadata shared by class progression and ability resolution.
// SAVE_NONE remains zero so existing aggregate ability rows require no edits.
enum SaveType : uint8_t
{
    SAVE_NONE,
    SAVE_FORTITUDE,
    SAVE_REFLEX,
    SAVE_WILL
};

// What kind of gameplay ability this is. AbilityType remains the ability's
// tradition (arcane, divine, martial, and so on).
enum AbilityCategory : uint8_t
{
    // Kept at zero so existing spell rows can use aggregate
    // zero-initialization for the final Ability field.
    ABILITY_CATEGORY_SPELL = 0,
    ABILITY_CATEGORY_ATTACK,
    ABILITY_CATEGORY_CLASS_FEATURE,
    ABILITY_CATEGORY_MONSTER,
    ABILITY_CATEGORY_NONE
};

//--------------------------------------------------
// Actions
//--------------------------------------------------

enum AbilityAction
{
    ACTION_STANDARD,
    ACTION_MOVE,
    ACTION_SWIFT,
    ACTION_FULL_ROUND,
    ACTION_FREE
};

//--------------------------------------------------
// Delivery
//--------------------------------------------------

enum AbilityDelivery
{
    DELIVERY_AUTOMATIC,
    DELIVERY_TOUCH,
    DELIVERY_RANGED_TOUCH,
    DELIVERY_TARGET,
    DELIVERY_CONE,
    DELIVERY_AREA,
    DELIVERY_LINE,
    DELIVERY_SAVING_THROW
};

//--------------------------------------------------
// Targeting
//--------------------------------------------------

enum AbilityTarget
{
    TARGET_SELF,
    TARGET_ALLY,
    TARGET_ENEMY,
    TARGET_AREA,
    TARGET_ALL_ALLIES,
    TARGET_ALL_ALLIES_AREA,
    TARGET_ALL_ENEMIES,
    TARGET_EMPTY_TILE,
    TARGET_ALL_ENEMIES_AREA
};

//--------------------------------------------------
// Duration
//--------------------------------------------------

enum AbilityDuration
{
    DURATION_INSTANT,
    DURATION_ROUNDS,
    DURATION_COMBAT,
    DURATION_PERMANENT
};

//--------------------------------------------------
// Persistent map effects
//--------------------------------------------------

// This identifies the temporary map overlay created by an ability.  The
// runtime storage lives in the active-map effect system; ordinary abilities
// leave this as MAP_EFFECT_NONE through aggregate zero-initialization.
enum MapEffectType : uint8_t
{
    MAP_EFFECT_NONE,
    MAP_EFFECT_GREASE,
    MAP_EFFECT_WEB,
    MAP_EFFECT_WALL_OF_FIRE,
    MAP_EFFECT_ACID_FOG,
    MAP_EFFECT_BLADE_BARRIER,
    MAP_EFFECT_CHURNED_GROUND,
    MAP_EFFECT_ACID_PUDDLE
};

//--------------------------------------------------
// Effects
//--------------------------------------------------

enum AbilityEffect
{
    EFFECT_NONE,
    EFFECT_DAMAGE,
    EFFECT_DAMAGE_OVER_TIME,
    EFFECT_HEAL,

    EFFECT_BUFF_AC,
    EFFECT_BUFF_ATTACK,
    EFFECT_BUFF_DAMAGE,
    EFFECT_BUFF_SPEED,
    EFFECT_BUFF_STR,
    EFFECT_BUFF_DEX,
    EFFECT_BUFF_CON,
    EFFECT_BUFF_SAVE,
    EFFECT_BUFF_INT,
    EFFECT_BUFF_WIS,
    EFFECT_BUFF_CHA,
    EFFECT_BUFF_BONUS_ATTACK,
    EFFECT_BUFF_MISS_CHANCE,
    EFFECT_DAMAGE_RESISTANCE,
    EFFECT_ENERGY_PROTECTION,

    EFFECT_DEBUFF_ATTACK,
    EFFECT_DEBUFF_DAMAGE,
    EFFECT_DEBUFF_SPEED,
    EFFECT_DEBUFF_AC,
    EFFECT_DEBUFF_STR,
    EFFECT_DEBUFF_DEX,
    EFFECT_DEBUFF_SAVE,

    EFFECT_SLEEP,
    EFFECT_BLIND,
    EFFECT_STUN,
    EFFECT_PARALYZE,
    EFFECT_CONFUSE,
    EFFECT_FEAR,
    EFFECT_PRONE,
    EFFECT_ENTANGLED,
    EFFECT_INVISIBLE,

    EFFECT_TEMP_HP,
    EFFECT_REMOVE_CONDITION,

    EFFECT_BURN,
    EFFECT_POISON,

    EFFECT_SUMMON
};

enum DamageType
{
    DAMAGE_NONE,

    DAMAGE_PHYSICAL,
    DAMAGE_FIRE,
    DAMAGE_COLD,
    DAMAGE_ACID,
    DAMAGE_ELECTRIC,
    DAMAGE_FORCE,
    DAMAGE_POSITIVE,
    DAMAGE_NEGATIVE,
    DAMAGE_SONIC,
    DAMAGE_BLUDGEONING,
    DAMAGE_PIERCING,
    DAMAGE_SLASHING
};

enum AbilityFlags
{
    FLAG_NONE          = 0,
    FLAG_REQUIRES_HIT  = 1 << 0,
    FLAG_ALLOW_SAVE    = 1 << 1,
    FLAG_FRIENDLY_FIRE = 1 << 2,
    FLAG_CONCENTRATION = 1 << 3,
    FLAG_IGNORE_ARMOR  = 1 << 4
};

enum AbilityAnimation
{
    ANIM_NONE,

    ANIM_MAGIC_MISSILE,
    ANIM_FIREBALL,
    ANIM_ACID_SPLASH,
    ANIM_LIGHTNING,

    ANIM_HEAL,
    ANIM_BLESS,

    ANIM_SLEEP,
    ANIM_BLUR,

    ANIM_SLASH,
    ANIM_BITE,
    ANIM_POISON,
    ANIM_FEAR,
    ANIM_BREATH,
    ANIM_EYE_RAY,
    ANIM_EYE_RAY_DISINTEGRATE,
    ANIM_ABOLETH_PSYCHIC,
    ANIM_ANKHEG_SPRAY,
    ANIM_MIMIC_REVEAL,
    ANIM_PETRIFYING_GAZE,
    ANIM_STONE_CRACK,
    ANIM_PHASE_SHIFT,
    ANIM_BULETTE_LEAP,
    ANIM_MANTICORE_VOLLEY,
    ANIM_CHIMERA_BREATH,
    ANIM_GORGON_BREATH,
    ANIM_HYDRA_SEVER,
    ANIM_HYDRA_REGROW,
    ANIM_HYDRA_CAUTERIZE
};

//--------------------------------------------------
// Ability Definition
//--------------------------------------------------

// Wizards retain learned spells permanently.  Keep this fixed and compact for
// entity storage while leaving room for scroll study beyond the starter book.
constexpr uint8_t MAX_KNOWN_ABILITIES = 32;
constexpr uint8_t MAX_ABILITY_EFFECTS = 4;
constexpr uint8_t FEET_PER_TILE = 5;

constexpr uint8_t feetToTiles(uint16_t feet)
{
    return static_cast<uint8_t>(feet / FEET_PER_TILE);
}

constexpr uint8_t THROWN_POTION_RANGE_FEET = 20;
constexpr uint8_t THROWN_POTION_RANGE_TILES =
    feetToTiles(THROWN_POTION_RANGE_FEET);


struct AbilityEffectData
{
    AbilityEffect effect;
    DamageType damageType;

    int baseValue;        // Base value
    int valuePerLevel;  // Scaling per caster level

    int duration;

    // CONDITION_NONE means this is not a condition-applying effect. Keeping
    // this explicit lets the resolver apply any supported ConditionType
    // without branching on an AbilityID.
    ConditionType conditionType;

    uint8_t diceCount;
    uint8_t diceSides;

    // Positive/negative energy reverses between damage and healing according
    // to creature type only when this flag is set. This keeps ordinary
    // positive-damage spells such as Searing Light unchanged.
    bool creatureTypeEnergy;
};

enum SaveEffect : uint8_t { SAVE_EFFECT_NONE, SAVE_EFFECT_NEGATES, SAVE_EFFECT_HALF };

struct Ability
{
    AbilityID id;
    const char* name;
    // Static, gameplay-focused text shown by spell-selection UIs. The pointer
    // lives only in the canonical definition; characters retain AbilityIDs.
    const char* description;

    AbilityType type;

    uint8_t level;
    uint8_t mpCost;

    AbilityAction action;
    AbilityDelivery delivery;
    AbilityTarget target;
    AbilityDuration duration;

    AbilityEffectData effects[MAX_ABILITY_EFFECTS];
    uint8_t effectCount;

    AbilityAnimation animation;

    // Arcane/divine spell rows usually omit this and therefore initialize to
    // ABILITY_CATEGORY_SPELL; non-spell rows specify it explicitly.
    AbilityCategory category;

    // Zero means no ranged entity/ground support in the current resolver.
    // Existing definitions keep zero through aggregate initialization.
    uint8_t rangeTiles;

    // SAVE_NONE means every otherwise-valid target receives the effect.
    SaveType saveType;

    // Ground/area abilities use these trailing fields. They deliberately
    // remain zero for every existing entity-target ability.
    uint8_t areaRadiusTiles;
    MapEffectType mapEffectType;
    uint8_t mapEffectDurationRounds;
    SaveEffect saveEffect;
};

extern const Ability abilityDatabase[];

const Ability* getAbility(AbilityID id);

// Converts a spell's canonical level-based duration to combat rounds. The
// configured value remains authoritative for fixed-duration effects.
int getAbilityDurationRounds(AbilityID id, int casterLevel,
                             int configuredRounds);

const char* getAbilityName(AbilityID id);

const char* getAbilityDescription(AbilityID id);

bool isValidAbility(AbilityID id);

bool knowsAbility(const Character& character, AbilityID id);
bool learnAbility(Character& character, AbilityID id);
bool forgetAbility(Character& character, AbilityID id);

// One-shot character creation initialization. Level refreshes use the
// idempotent progression helper instead of clearing known abilities.
void initializeCharacterMagic(Character& character);

// One-shot load initialization using persisted current MP and, for current
// saves, the bounded known-ability list. Class progression is merged afterward
// so mandatory class spells remain present without erasing scroll learning.
void restoreCharacterMagic(
    Character& character,
    int savedCurrentMP,
    const AbilityID* savedKnownAbilities = nullptr,
    uint8_t savedKnownAbilityCount = 0);

#endif
