//
// Created by james on 7/13/2026.
//

#include "monsters.h"

#include "data/dice.h"
#include "characters/characters.h"
#include "graphics/actionpose.h"
#include "graphics/monstersprites.h"


const Monster monsterDatabase[MONSTER_COUNT] =
{
    //======================================================
    // None
    //======================================================
    {
        "None",
        nullptr,
        {0,0,0,0,0,0},
        0,
        0,
        0,
        0,0,0,
        6,
        ITEM_NONE,
        ITEM_NONE,
        CR_ONE_EIGHTH,
        LOOT_NONE,
        { ABILITY_NONE, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_NONE,
        { 0, 0 }, 0, 0, CREATURE_PLAYER, false, 0, 0, 0, 0,
        IDLE_STATIONARY, false, 0, 0, nullptr, nullptr, nullptr
    },

    //======================================================
    // Goblins
    //======================================================
    {
        "Goblin",
        goblinSprite16x16r1,
        {11,15,12,10,9,6},
        1,
        1,
        12,
        3,3,-1,6,
        ITEM_SCIMITAR,
        ITEM_LEATHER_ARMOR,
        CR_ONE_THIRD,
        LOOT_HUMANOID,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_GOBLIN, false, 0, 0, 2, 2,
        IDLE_PATROL, false, 0, 0,
        &goblinWalkSprite, &goblinActionSprite, &goblinHitSprite
    },

    {
        "Goblin Archer",
        goblinArcher16x16,
        {11,15,12,10,9,6},
        1,
        1,
        13,
        3,3,-1,
        6,
        ITEM_SHORTBOW,
        ITEM_NONE,
        CR_ONE_THIRD,
        LOOT_HUMANOID,
        { ABILITY_RANGED_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_RANGED,
        { 0, 0 }, 0, 0, CREATURE_GOBLIN, false, 0, 0, 3, 2,
        IDLE_PATROL, false, 0, 0,
        &goblinArcherWalkSprite, &goblinArcherActionSprite,
        &goblinArcherHitSprite
    },

    {
        "Bugbear",
        bugbear16x16,
        {15,14,13,10,10,9},
        3,
        3,
        14,
        4,3,1,
        8,
        ITEM_MORNINGSTAR,
        ITEM_HIDE_ARMOR,
        CR_TWO,
        LOOT_HUMANOID,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_ORC, false, 0, 0, 2, 1,
        IDLE_PATROL, false, 0, 0,
        &bugbearWalkSprite, &bugbearActionSprite, &bugbearHitSprite
    },

    //======================================================
    // Undead
    //======================================================
    {
        "Skeleton",
        skeleton16x16,
        {12,14,0,0,10,0},
        1,
        1,
        13,
        2,2,0,
        6,
        ITEM_LONGSWORD,
        ITEM_NATURAL_ARMOR_1,
        CR_ONE_THIRD,
        LOOT_UNDEAD,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_SKELETON, false, 0, 0, 1, -2,
        IDLE_STATIONARY, false, 0, 0,
        &skeletonWalkSprite, &skeletonActionSprite, &skeletonHitSprite
    },

    {
        "Zombie",
        zombie16x16,
        {13,8,0,0,10,0},
        2,
        1,
        10,
        3,0,3,
        4,
        ITEM_SLAM,
        ITEM_NATURAL_ARMOR_2,
        CR_ONE_HALF,
        LOOT_UNDEAD,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_ZOMBIE, false, 0, 0, 0, -3,
        IDLE_WANDER, false, 0, 0,
        &zombieWalkSprite, &zombieActionSprite, &zombieHitSprite
    },

    {
        "Ghoul",
        ghoul16x16,
        {13,15,0,13,14,14},
        2,
        2,
        12,
        3,5,5,
        6,
        ITEM_CLAWS,
        ITEM_NATURAL_ARMOR_1,
        CR_ONE,
        LOOT_UNDEAD,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_ZOMBIE, false, 0, 0, 3, 1,
        IDLE_PATROL, false, 0, 0,
        &ghoulWalkSprite, &ghoulActionSprite, &ghoulHitSprite
    },

    {
        "Wight",
        wight16x16,
        {12,12,0,11,13,15},
        4,
        4,
        13,
        4,4,6,
        6,
        ITEM_SLAM,
        ITEM_NATURAL_ARMOR_3,
        CR_THREE,
        LOOT_UNDEAD,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_ZOMBIE, false, 0, 0, 4, 2,
        IDLE_PATROL, false, 0, 0,
        &wightWalkSprite, &wightActionSprite, &wightHitSprite
    },

    //======================================================
    // General Monsters
    //======================================================
    {
        "Large Spider",
        giantspider32x32,
        {13,15,12,0,10,2},
        2,
        2,
        14,
        3,5,1,
        8,
        ITEM_BITE,
        ITEM_NATURAL_ARMOR_2,
        CR_ONE,
        LOOT_BEAST,
        { ABILITY_MELEE_ATTACK, ABILITY_POISON, ABILITY_WEB, ABILITY_NONE }, SCRIPT_MELEE,
        { 12, 3 }, 4, 2, CREATURE_MONSTER, false, 0, 0, 4, 6,
        IDLE_HIDE,
        false,
        0,
        1,
        &giantSpiderWalkSprite,
        &giantSpiderActionSprite,
        &giantSpiderHitSprite
    },

    {
        "Gray Ooze",
        grayOoze16x16,
        {12,1,0,0,1,1},
        3,
        3,
        10,
        5,0,0,
        4,
        ITEM_PSEUDOPOD,
        ITEM_NATURAL_ARMOR_4,
        CR_TWO,
        LOOT_MONSTER,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_MONSTER, true, 0, 0, 1, 1,
        IDLE_HIDE, false, 0, 0,
        &grayOozeWalkSprite, &grayOozeActionSprite, &grayOozeHitSprite
    },

    {
        "Violet Fungus",
        violetFungus16x16,
        {10,5,0,0,10,1},
        4,
        3,
        12,
        6,1,4,
        0,
        ITEM_TENTACLE,
        ITEM_NATURAL_ARMOR_3,
        CR_THREE,
        LOOT_MONSTER,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_SUPPORT,
        { 0, 0 }, 0, 0, CREATURE_MONSTER, false, 0, 0, 1, -1,
        IDLE_STATIONARY, false, 0, 0,
        nullptr, &violetFungusActionSprite, &violetFungusHitSprite
    },

    {
        "Choker",
        choker16x16,
        {16,14,13,4,13,7},
        3,
        3,
        15,
        3,5,2,6,
        ITEM_TENTACLE,
        ITEM_NATURAL_ARMOR_2,
        CR_TWO,
        LOOT_ABERRATION,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_MONSTER, false, 0, 0, 3, 4,
        IDLE_HIDE, false, 0, 0,
        &chokerWalkSprite, &chokerActionSprite, &chokerHitSprite
    },

    {
        "Spectator",
        spectator32x32,
        {14,20,16,16,14,14},
        4,
        3,
        16,
        6,8,5,
        4,
        ITEM_TENTACLE,
        ITEM_NATURAL_ARMOR_2,
        CR_FOUR,
        LOOT_ABERRATION,
        { ABILITY_BANE, ABILITY_RAY_OF_ENFEEBLEMENT,
          ABILITY_MAGIC_MISSILE, ABILITY_NONE }, SCRIPT_SPELLCASTER,
        { 0, 0 },
        6,
        4,
        CREATURE_BEHOLDER, false, 0, 0, 6, 2,
        IDLE_STATIONARY,
        true,
        0,
        0,
        &spectatorWalkSprite,
        &spectatorActionSprite,
        &spectatorHitSprite
    },

    {
        "Skeleton Mage",
        skeletonMage16x16,
        // The existing hit-point helper derives HP from d8 HD plus Constitution.
        // Three HD with CON 18 averages 25 HP, keeping this a modest boss-capable
        // spellcaster without adding a separate fixed-HP path.
        {10,14,18,16,14,12},
        3,
        1,
        14,
        5,1,5,
        6,
        ITEM_SCYTHE,
        ITEM_NATURAL_ARMOR_3,
        CR_TWO,
        LOOT_SKELETON_MAGE,
        { ABILITY_COLOR_SPRAY, ABILITY_GREASE,
          ABILITY_MAGIC_MISSILE, ABILITY_NONE }, SCRIPT_CONTROL_SPELLCASTER,
        { 0, 0 },
        // Current spells cost 2 MP, allowing four casts before melee fallback.
        8,
        3,
        CREATURE_SKELETON,
        false,
        2,
        2,
        5,
        1,
        IDLE_STATIONARY,
        true,
        0,
        0,
        &skeletonMageWalkSprite,
        &skeletonMageActionSprite,
        &skeletonMageHitSprite
    },

    //======================================================
    // Dedicated themed bosses (appended MonsterIDs)
    //======================================================
    {
        "Goblin Chieftain",
        goblinChieftain16x16,
        {16,16,14,10,11,12},
        4,
        4,
        14,
        5,5,2,
        6,
        ITEM_SCIMITAR,
        ITEM_HIDE_ARMOR,
        CR_THREE,
        LOOT_BOSS,
        { ABILITY_BATTLE_CRY, ABILITY_MELEE_ATTACK,
          ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_GOBLIN, false, 0, 0, 4, 3,
        IDLE_PATROL,
        true,
        0,
        0,
        &goblinChieftainWalkSprite,
        &goblinChieftainActionSprite,
        &goblinChieftainHitSprite
    },

    {
        "Spider Queen",
        spiderQueen32x32,
        {17,17,16,0,12,4},
        5,
        4,
        15,
        6,6,3,
        8,
        ITEM_BITE,
        ITEM_NATURAL_ARMOR_3,
        CR_THREE,
        LOOT_BOSS,
        { ABILITY_MELEE_ATTACK, ABILITY_POISON, ABILITY_WEB, ABILITY_NONE }, SCRIPT_MELEE,
        { 14, 4 }, 12, 5, CREATURE_MONSTER, false, 0, 0, 6, 8,
        IDLE_HIDE,
        true,
        1,
        3,
        &spiderQueenWalkSprite,
        &spiderQueenActionSprite,
        &spiderQueenHitSprite
    },

    {
        "Medium Spider",
        mediumSpider16x16,
        {10,17,10,0,10,2},
        1,
        1,
        13,
        1,4,0,
        10,
        ITEM_SMALL_BITE,
        ITEM_NATURAL_ARMOR_1,
        CR_ONE_QUARTER,
        LOOT_POOR,
        { ABILITY_MELEE_ATTACK, ABILITY_POISON,
          ABILITY_NONE, ABILITY_NONE }, SCRIPT_SKIRMISHER,
        { 10, 2 }, 0, 1, CREATURE_MONSTER, false, 0, 0, 4, 8,
        IDLE_HIDE,
        false,
        0,
        0,
        &mediumSpiderWalkSprite,
        &mediumSpiderActionSprite,
        &mediumSpiderHitSprite
    },
};

static_assert(
    MONSTER_COUNT == (sizeof(monsterDatabase) / sizeof(monsterDatabase[0])),
    "MonsterID enum and monsterDatabase[] are out of sync."
);

const Monster* getMonster(MonsterID id)
{
    if (id <= MONSTER_NONE || id >= MONSTER_COUNT)
        return nullptr;

    return &monsterDatabase[id];
}

bool monsterHasSpecialAbility(const Monster& monster, AbilityID ability)
{
    if (ability == ABILITY_NONE)
        return false;

    for (uint8_t i = 0;
         i < sizeof(monster.specialAbilities) /
                 sizeof(monster.specialAbilities[0]);
         i++)
    {
        if (monster.specialAbilities[i] == ability)
            return true;
    }

    return false;
}

uint16_t getMonsterMaxHP(const Monster& monster)
{
    // A zero score represents a creature without Constitution, not an
    // ordinary score with a -5 modifier. Such monsters retain their rolled
    // hit dice so durability comes from HD rather than inflated AC.
    const int constitutionModifier = monster.abilities.constitution == 0
        ? 0
        : getAbilityModifier(monster.abilities.constitution);
    int hp = rollDice(monster.hitDice, 8) +
             monster.hitDice * constitutionModifier;

    if (hp < monster.hitDice)
        hp = monster.hitDice;

    return static_cast<uint16_t>(hp);
}

uint32_t getExperienceAward(ChallengeRating challengeRating)
{
    // Pathfinder Table: Experience Point Awards, Total XP column.
    switch (challengeRating)
    {
        case CR_ONE_EIGHTH: return 50;
        case CR_ONE_QUARTER: return 100;
        case CR_ONE_THIRD:   return 135;
        case CR_ONE_HALF:    return 200;
        case CR_ONE:         return 400;
        case CR_TWO:         return 600;
        case CR_THREE:       return 800;
        case CR_FOUR:        return 1200;
        case CR_FIVE:        return 1600;
        default:             return 0;
    }
}

