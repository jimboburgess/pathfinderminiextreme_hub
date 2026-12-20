//
// Created by james on 7/13/2026.
//



#ifndef PATHFINDERMINIEXTREME_025_MONSTERS_H
#define PATHFINDERMINIEXTREME_025_MONSTERS_H


#include "characters/characters.h"
#include "characters/items.h"
#include "characters/abilities.h"

struct ActionSprite;

enum ChallengeRating
{
    CR_ONE_EIGHTH,
    CR_ONE_QUARTER,
    CR_ONE_THIRD,
    CR_ONE_HALF,

    CR_ONE,
    CR_TWO,
    CR_THREE,
    CR_FOUR,
    CR_FIVE,
    CR_SIX,
    CR_SEVEN,
    CR_EIGHT,
    CR_NINE,
    CR_TEN,
    CR_ELEVEN,
    CR_TWELVE,
    CR_THIRTEEN,
    CR_FOURTEEN,
    CR_FIFTEEN,
    CR_SIXTEEN,
    CR_SEVENTEEN,
    CR_EIGHTEEN,
    CR_NINETEEN,
    CR_TWENTY,
    CR_TWENTY_ONE,
    CR_TWENTY_TWO,
    CR_TWENTY_THREE,
    CR_TWENTY_FOUR,
    CR_TWENTY_FIVE,

    CR_COUNT
};

static_assert(CR_ONE_EIGHTH == 0 && CR_FIVE == 8 && CR_SIX == 9 &&
              CR_TWENTY == 23,
              "Existing challenge rating values must remain serialized-stable.");

// enum AbilityID
// {
//     ABILITY_NONE,
//
//     // Basic attacks
//     ABILITY_MELEE_ATTACK,
//     ABILITY_RANGED_ATTACK,
//
//     // Status effects
//     ABILITY_POISON,
//     ABILITY_PARALYZE,
//     ABILITY_TRIP,
//     ABILITY_GRAPPLE,
//
//     // Future magic
//     ABILITY_MAGIC_MISSILE,
//     ABILITY_RAISE_DEAD,
//     ABILITY_FEAR,
//
//     ABILITY_COUNT
// };


enum LootTableID
{
    LOOT_NONE,

    LOOT_POOR,
    LOOT_COMMON,
    LOOT_UNCOMMON,
    LOOT_RARE,
    LOOT_BOSS,
    LOOT_MONSTER,
    LOOT_HUMANOID,
    LOOT_BEAST,
    LOOT_UNDEAD,
    LOOT_ABERRATION,


    LOOT_CHEST_SMALL,
    LOOT_CHEST_MEDIUM,
    LOOT_CHEST_LARGE,

    // Dedicated one-item boss drop: Gold Ring or Pearl.
    LOOT_SKELETON_MAGE,

    LOOT_COUNT
};

enum MonsterID
{
    MONSTER_NONE,

    MONSTER_GOBLIN_SCIMITAR,
    MONSTER_GOBLIN_ARCHER,
    MONSTER_BUGBEAR,

    MONSTER_SKELETON,
    MONSTER_ZOMBIE,
    MONSTER_GHOUL,
    MONSTER_WIGHT,

    MONSTER_GIANT_SPIDER,
    MONSTER_GRAY_OOZE,
    MONSTER_VIOLET_FUNGUS,
    MONSTER_CHOKER,
    MONSTER_SPECTATOR,

    // Appended so existing serialized MonsterIDs remain stable.
    MONSTER_SKELETON_MAGE,

    // Dedicated themed bosses. Keep new IDs appended for persistence safety.
    MONSTER_GOBLIN_CHIEFTAIN,
    MONSTER_GIANT_SPIDER_QUEEN,

    // Appended so existing serialized MonsterIDs remain stable.
    MONSTER_MEDIUM_SPIDER,

    MONSTER_HOBGOBLIN_SOLDIER,
    MONSTER_HOBGOBLIN_CAPTAIN,
    MONSTER_BUGBEAR_BRUTE,
    MONSTER_HOBGOBLIN_COMMANDER,
    MONSTER_GOBLIN_SHAMAN,
    MONSTER_GOBLIN_SORCERER,
    MONSTER_HOBGOBLIN_WARLORD,
    MONSTER_BUGBEAR_CHAMPION,
    MONSTER_GOBLIN_ARCHMAGE,
    MONSTER_LEGENDARY_WARLORD,

    MONSTER_SKELETON_ARCHER,
    MONSTER_SKELETAL_WARRIOR,
    MONSTER_SKELETAL_CHAMPION,

    MONSTER_GHAST,
    MONSTER_MUMMY,
    MONSTER_WRAITH,
    MONSTER_VAMPIRE,
    MONSTER_MUMMY_LORD,
    MONSTER_DEATH_KNIGHT,
    MONSTER_LICH,
    MONSTER_ANCIENT_LICH,

    MONSTER_LESSER_GRAY_OOZE,
    MONSTER_LESSER_CHOKER,
    MONSTER_DARKMANTLE,

    MONSTER_GIBBERING_MOUTHER,
    MONSTER_CARRION_CRAWLER,
    MONSTER_RUST_MONSTER,
    MONSTER_OTYUGH,
    MONSTER_CHUUL,
    MONSTER_CLOAKER,
    MONSTER_INTELLECT_DEVOURER,
    MONSTER_BEHOLDER,
    MONSTER_ABOLETH,
    MONSTER_ELDER_BEHOLDER,
    MONSTER_ANCIENT_ABOLETH,
    MONSTER_ELDRITCH_HORROR,

    MONSTER_ETTERCAP,
    MONSTER_OWLBEAR,
    MONSTER_ANKHEG,
    MONSTER_MIMIC,
    MONSTER_BASILISK,
    MONSTER_PHASE_SPIDER,
    MONSTER_BULETTE,
    MONSTER_DRIDER,
    MONSTER_MANTICORE,
    MONSTER_CHIMERA,
    MONSTER_GORGON,
    MONSTER_HYDRA,
    MONSTER_TARRASQUE,

    MONSTER_COUNT
};

static_assert(MONSTER_SKELETON_MAGE == 13,
              "Existing serialized MonsterID values must remain stable.");
static_assert(MONSTER_GOBLIN_CHIEFTAIN == MONSTER_SKELETON_MAGE + 1 &&
              MONSTER_GIANT_SPIDER_QUEEN == MONSTER_GOBLIN_CHIEFTAIN + 1,
              "New MonsterIDs must remain appended.");
static_assert(MONSTER_MEDIUM_SPIDER == MONSTER_GIANT_SPIDER_QUEEN + 1,
              "Medium Spider must remain appended for persistence safety.");
static_assert(MONSTER_HOBGOBLIN_SOLDIER == 17 &&
              MONSTER_HOBGOBLIN_CAPTAIN == 18 &&
              MONSTER_BUGBEAR_BRUTE == 19 &&
              MONSTER_HOBGOBLIN_COMMANDER == 20,
              "New goblinoid IDs must remain appended.");
static_assert(MONSTER_GOBLIN_SHAMAN == 21 && MONSTER_GOBLIN_SORCERER == 22 &&
              MONSTER_HOBGOBLIN_WARLORD == 23 &&
              MONSTER_LEGENDARY_WARLORD == 26,
              "B4 MonsterIDs must remain appended.");
static_assert(MONSTER_SKELETON_ARCHER == 27 &&
              MONSTER_SKELETAL_WARRIOR == 28 &&
              MONSTER_SKELETAL_CHAMPION == 29,
              "C1 skeleton IDs must follow existing serialized IDs.");
static_assert(MONSTER_GHAST == 30 && MONSTER_MUMMY == 31 &&
              MONSTER_WRAITH == 32, "C2 IDs must remain appended.");
static_assert(MONSTER_VAMPIRE == 33 && MONSTER_MUMMY_LORD == 34,
              "C3 IDs must remain appended.");
static_assert(MONSTER_DEATH_KNIGHT == 35 && MONSTER_LICH == 36 &&
              MONSTER_ANCIENT_LICH == 37,
              "C4 IDs must remain appended.");
static_assert(MONSTER_LESSER_GRAY_OOZE == 38 &&
              MONSTER_LESSER_CHOKER == 39 && MONSTER_DARKMANTLE == 40,
              "D1 IDs must remain appended.");
static_assert(MONSTER_GIBBERING_MOUTHER == 41 &&
              MONSTER_CARRION_CRAWLER == 42 &&
              MONSTER_RUST_MONSTER == 43 && MONSTER_OTYUGH == 44,
              "D2 IDs must remain appended.");
static_assert(MONSTER_CHUUL == 45, "Chuul must append its serialized ID.");
static_assert(MONSTER_CLOAKER == 46, "Cloaker must append its serialized ID.");
static_assert(MONSTER_INTELLECT_DEVOURER == 47,
              "Intellect Devourer must append its serialized ID.");
static_assert(MONSTER_BEHOLDER == 48,
              "Beholder must append its serialized ID.");
static_assert(MONSTER_ABOLETH == 49,
              "Aboleth must append its serialized ID.");
static_assert(MONSTER_ELDER_BEHOLDER == 50,
              "Elder Beholder must append its serialized ID.");
static_assert(MONSTER_ANCIENT_ABOLETH == 51 &&
              MONSTER_ELDRITCH_HORROR == 52,
              "High-level aberration IDs must remain appended.");
static_assert(MONSTER_ETTERCAP == 53 && MONSTER_OWLBEAR == 54,
              "Classic monster IDs must remain appended.");
static_assert(MONSTER_ANKHEG == 55,
              "Ankheg must append its serialized MonsterID.");
static_assert(MONSTER_MIMIC == 56,
              "Mimic must append its serialized MonsterID.");
static_assert(MONSTER_BASILISK == 57,
              "Basilisk must append its serialized MonsterID.");
static_assert(MONSTER_PHASE_SPIDER == 58,
              "Phase Spider must append its serialized MonsterID.");
static_assert(MONSTER_BULETTE == 59,
              "Bulette must append its serialized MonsterID.");
static_assert(MONSTER_DRIDER == 60 && MONSTER_MANTICORE == 61,
              "Classic monster IDs must remain appended.");
static_assert(MONSTER_CHIMERA == 62 && MONSTER_GORGON == 63,
              "Breath monster IDs must remain appended.");
static_assert(MONSTER_HYDRA == 64,
              "Hydra must append its serialized MonsterID.");
static_assert(MONSTER_TARRASQUE == 65,
              "Tarrasque must append its serialized MonsterID.");

enum MonsterScript
{
    SCRIPT_NONE,

    SCRIPT_MELEE,         // Close with the enemy and fight in melee.
    SCRIPT_RANGED,        // Keep distance and attack from range.
    SCRIPT_COWARD,        // Retreat and heal when wounded.
    SCRIPT_GUARD,         // Hold a position until an enemy is spotted.
    SCRIPT_WANDER,        // Roam when idle.
    SCRIPT_SUPPORT,       // Heal or assist allies.
    SCRIPT_SPELLCASTER,   // Cast spells based on the situation.
    SCRIPT_CONTROL_SPELLCASTER, // Control magic, potions, retreat, then melee.

    SCRIPT_BOSS,          // Uses multiple attacks and special abilities.
    SCRIPT_PASSIVE,       // Will not attack unless provoked.
    SCRIPT_DEBUG,         // For testing combat behavior.

    // Appended so any compact script values remain stable.
    SCRIPT_SKIRMISHER     // Bite, retreat, reposition, and approach again.
};

// Exploration movement is deliberately independent from MonsterScript.
// Awareness decides when combat begins; MonsterScript becomes authoritative
// only after that transition.
enum MonsterIdleBehavior : uint8_t
{
    IDLE_STATIONARY,
    IDLE_PATROL,
    IDLE_WANDER,
    IDLE_HIDE
};

// Poison is attack metadata only.  The active condition itself remains in
// Character::conditions and is resolved by the shared condition system.
struct MonsterPoisonData
{
    uint8_t saveDC;
    uint8_t rounds;
};

struct Monster
{
    const char* name;

    const uint16_t* sprite;

    AbilityScores abilities;

    uint8_t hitDice;
    uint8_t baseAttack;
    // Base normal AC used by authoritative entity attack resolution. Armor
    // equipment remains descriptive/loot metadata for monster identity.
    uint8_t armorClass;

    int8_t fortitude;
    int8_t reflex;
    int8_t will;

    uint8_t speed;
    //uint8_t perception;

    ItemID weapon;
    ItemID armor;

    ChallengeRating challengeRating;

    LootTableID lootTable;

    AbilityID specialAbilities[4];

    MonsterScript script;

    MonsterPoisonData poison;

    // Static spellcasting data copied into the runtime Character on spawn.
    // Existing non-casters omit these trailing fields and receive zero.
    uint8_t maxMP;
    uint8_t casterLevel;

    // Runtime creature identity used by generic condition immunities.
    CreatureType creatureType;

    // Visual abilities query this trait instead of hardcoding MonsterIDs.
    // Omitted trailing aggregate fields are false for ordinary monsters.
    bool sightless;

    // Optional per-monster combat consumables. Spawn copies these normal item
    // counts into the monster's own inventory; ordinary definitions default
    // to zero and never use potions.
    uint8_t healingPotionCount;
    uint8_t manaPotionCount;

    // Awareness bonuses are static monster traits; Entity owns mutable state.
    int8_t perceptionBonus;
    int8_t stealthBonus;

    // Appended so older aggregate initializers remain aligned and default to
    // stationary until an explicit exploration behavior is assigned.
    MonsterIdleBehavior idleBehavior;

    // Metadata only; normal MonsterScript behavior remains authoritative.
    // Omitted aggregate fields default ordinary monsters to false.
    bool isBoss;

    // Compact, definition-driven tuning for natural monster abilities. Web
    // uses Constitution and HD, then adds this bonus to its captured save DC.
    int8_t abilitySaveDCBonus;

    // Zero means no Web plan, one preserves the ordinary spider's single
    // target-centered cast, and higher values allow broader repeat coverage.
    uint8_t webCastPriority;

    // Flash-resident presentation metadata. A null alternate frame safely
    // falls back to the normal sprite.
    const ActionSprite* walkSprite;
    const ActionSprite* actionSprite;
    const ActionSprite* hitSprite;

    // Optional worn shield. Monster::armorClass already includes its protection.
    ItemID shield;
    // Arcane monster spells otherwise use Intelligence.
    bool arcaneUsesCharisma;
    // Zero for existing definitions. Undead bosses gain explicit durability
    // without assigning a Constitution score.
    uint8_t bonusHPPerHitDie;
    // Only eligible nonboss undead use this definition-driven variant table.
    // Zero preserves the existing goblinoid profile and older definitions.
    uint8_t undeadVariantProfile;
    // Acid dice on a successful natural hit. Zero for all other monsters.
    uint8_t naturalAcidSides;
    // Zero keeps ordinary adjacency and the shared weapon's normal dice.
    // Only designated natural attacks may strike from two tiles away.
    uint8_t naturalReachTiles;
    uint8_t primaryNaturalDamageSides;
    uint8_t biteDamageSides;
    // Defaults to one die for all existing natural attacks.
    uint8_t primaryNaturalDamageDice;
    uint8_t hitDieSides; // zero retains the existing d8 default
    int8_t acrobaticsBonus;
    ItemID rangedWeapon; // Optional secondary weapon; older definitions use none.
};

const Monster* getMonster(MonsterID id);
bool isGoblinoidMonster(MonsterID id);

bool monsterHasSpecialAbility(const Monster& monster, AbilityID ability);

uint16_t getMonsterMaxHP(const Monster& monster);

// Pathfinder Table: Experience Point Awards, Total XP column.
uint32_t getExperienceAward(ChallengeRating challengeRating);

extern const Monster monsterDatabase[MONSTER_COUNT];

#endif //PATHFINDERMINIEXTREME_025_MONSTERS_H
