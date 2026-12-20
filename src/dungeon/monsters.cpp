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
        &skeletonWalkSprite, &skeletonActionSprite, &skeletonHitSprite,
        ITEM_NONE,false,0,1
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
        &zombieWalkSprite, &zombieActionSprite, &zombieHitSprite,
        ITEM_NONE,false,0,3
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
          { ABILITY_MELEE_ATTACK, ABILITY_PARALYZE, ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_ZOMBIE, false, 0, 0, 3, 1,
        IDLE_PATROL, false, 0, 0,
        &ghoulWalkSprite, &ghoulActionSprite, &ghoulHitSprite,
        ITEM_NONE,false,0,4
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
        &wightWalkSprite, &wightActionSprite, &wightHitSprite,
        ITEM_NONE,false,0,4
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
        { 0, 0 }, 0, 0, CREATURE_OOZE, true, 0, 0, 1, 1,
        IDLE_HIDE, false, 0, 0,
        &grayOozeWalkSprite, &grayOozeActionSprite, &grayOozeHitSprite,
        ITEM_NONE, false, 0, 0, 6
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
        &chokerWalkSprite, &chokerActionSprite, &chokerHitSprite,
        ITEM_NONE,false,0,0,0,2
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

    // New goblinoid MonsterIDs are appended after every existing record.
    {
        "Hobgoblin Soldier", hobgoblinSoldier16x16,
        {15,14,14,10,10,9}, 3, 3, 17, 5,3,1, 6,
        ITEM_LONGSWORD, ITEM_CHAINMAIL, CR_TWO, LOOT_HUMANOID,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE },
        SCRIPT_GUARD,
        { 0, 0 }, 0, 0, CREATURE_GOBLIN, false, 0, 0, 3, 1,
        IDLE_STATIONARY, false, 0, 0,
        &hobgoblinSoldierWalkSprite, &hobgoblinSoldierActionSprite,
        &hobgoblinSoldierHitSprite, ITEM_HEAVY_STEEL_SHIELD
    },
    {
        "Hobgoblin Captain", hobgoblinCaptain16x16,
        {17,14,15,12,12,13}, 5, 5, 19, 6,4,3, 6,
        ITEM_GREATSWORD, ITEM_BREASTPLATE, CR_FOUR, LOOT_HUMANOID,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE },
        SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_GOBLIN, false, 0, 0, 4, 2,
        IDLE_PATROL, false, 0, 0,
        &hobgoblinCaptainWalkSprite, &hobgoblinCaptainActionSprite,
        &hobgoblinCaptainHitSprite, ITEM_NONE
    },
    {
        "Bugbear Brute", bugbearBrute16x16,
        {21,12,16,9,10,8}, 7, 7, 16, 8,3,3, 8,
        ITEM_GREATCLUB, ITEM_HIDE_ARMOR, CR_FIVE, LOOT_HUMANOID,
        { ABILITY_MELEE_ATTACK, ABILITY_NONE, ABILITY_NONE, ABILITY_NONE },
        SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_ORC, false, 0, 0, 3, 1,
        IDLE_PATROL, false, 0, 0,
        &bugbearBruteWalkSprite, &bugbearBruteActionSprite,
        &bugbearBruteHitSprite, ITEM_NONE
    },
    {
        "Hobgoblin Commander", hobgoblinCommander16x16,
        {18,14,16,14,12,14}, 8, 8, 21, 9,4,5, 6,
        ITEM_LONGSWORD, ITEM_SPLINT_MAIL, CR_SIX, LOOT_HUMANOID,
        { ABILITY_BATTLE_CRY, ABILITY_MELEE_ATTACK,
          ABILITY_NONE, ABILITY_NONE }, SCRIPT_MELEE,
        { 0, 0 }, 0, 0, CREATURE_GOBLIN, false, 0, 0, 5, 3,
        IDLE_PATROL, false, 0, 0,
        &hobgoblinCommanderWalkSprite, &hobgoblinCommanderActionSprite,
        &hobgoblinCommanderHitSprite, ITEM_HEAVY_STEEL_SHIELD
    },
    {
        "Goblin Shaman", goblinShaman16x16,
        {8,14,12,10,16,10}, 3,2,13, 3,3,5,6,
        ITEM_QUARTERSTAFF, ITEM_NONE, CR_TWO, LOOT_HUMANOID,
        {ABILITY_BLESS, ABILITY_CURE_LIGHT_WOUNDS,
         ABILITY_BANE, ABILITY_SOUND_BURST}, SCRIPT_SPELLCASTER,
        {0,0},10,3,CREATURE_GOBLIN,false,0,0,3,2,
        IDLE_PATROL,false,0,0,
        &goblinShamanWalkSprite,&goblinShamanActionSprite,
        &goblinShamanHitSprite,ITEM_NONE,false
    },
    {
        "Goblin Sorcerer", goblinSorcerer16x16,
        {8,16,12,12,10,18}, 5,2,14, 3,4,5,6,
        ITEM_DAGGER, ITEM_NONE, CR_FOUR, LOOT_HUMANOID,
        {ABILITY_MAGE_ARMOR, ABILITY_MAGIC_MISSILE,
         ABILITY_SCORCHING_RAY, ABILITY_FIREBALL}, SCRIPT_SPELLCASTER,
        {0,0},16,5,CREATURE_GOBLIN,false,0,0,4,3,
        IDLE_PATROL,false,0,0,
        &goblinSorcererWalkSprite,&goblinSorcererActionSprite,
        &goblinSorcererHitSprite,ITEM_NONE,true
    },
    {
        "Hobgoblin Warlord", hobgoblinWarlord16x16,
        {22,14,18,14,12,16}, 12,12,25, 12,6,8,6,
        ITEM_GREATSWORD, ITEM_FULL_PLATE, CR_TEN, LOOT_BOSS,
        {ABILITY_BATTLE_CRY,ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_GOBLIN,false,0,0,6,3,
        IDLE_PATROL,true,0,0,
        &hobgoblinWarlordWalkSprite,&hobgoblinWarlordActionSprite,
        &hobgoblinWarlordHitSprite
    },
    {
        "Bugbear Champion", bugbearChampion16x16,
        {28,14,20,10,12,10}, 16,16,23, 15,7,7,8,
        ITEM_GREATAXE, ITEM_HIDE_ARMOR, CR_THIRTEEN, LOOT_BOSS,
        {ABILITY_MELEE_ATTACK,ABILITY_POWER_ATTACK,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_ORC,false,0,0,6,3,
        IDLE_PATROL,true,0,0,
        &bugbearChampionWalkSprite,&bugbearChampionActionSprite,
        &bugbearChampionHitSprite
    },
    {
        "Goblin Archmage", goblinArchmage16x16,
        {10,18,14,14,14,26}, 16,8,19, 8,9,14,6,
        ITEM_QUARTERSTAFF, ITEM_NONE, CR_FIFTEEN, LOOT_BOSS,
        {ABILITY_MAGE_ARMOR,ABILITY_HASTE,ABILITY_FIREBALL,
         ABILITY_LIGHTNING_BOLT}, SCRIPT_SPELLCASTER,
        {0,0},50,15,CREATURE_GOBLIN,false,0,0,7,5,
        IDLE_PATROL,true,0,0,
        &goblinArchmageWalkSprite,&goblinArchmageActionSprite,
        &goblinArchmageHitSprite,ITEM_NONE,true
    },
    {
        "Legendary Warlord", legendaryWarlord16x16,
        {28,16,20,16,16,20}, 20,20,32, 17,12,13,6,
        ITEM_GREATSWORD, ITEM_FULL_PLATE, CR_EIGHTEEN, LOOT_BOSS,
        {ABILITY_BATTLE_CRY,ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_GOBLIN,false,0,0,8,5,
        IDLE_PATROL,true,0,0,
        &legendaryWarlordWalkSprite,&legendaryWarlordActionSprite,
        &legendaryWarlordHitSprite
    },
    {
        "Skeleton Archer", skeletonArcher16x16,
        {12,16,0,0,10,0}, 1,1,13, 0,3,2,6,
        ITEM_SHORTBOW, ITEM_NONE, CR_ONE_THIRD, LOOT_UNDEAD,
        {ABILITY_RANGED_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_RANGED, {0,0},0,0,CREATURE_SKELETON,false,0,0,2,-2,
        IDLE_STATIONARY,false,0,0,
        &skeletonArcherWalkSprite,&skeletonArcherActionSprite,
        &skeletonArcherHitSprite,ITEM_NONE,false,0,2
    },
    {
        "Skeletal Warrior", skeletalWarrior16x16,
        {16,14,0,0,10,0}, 3,3,17, 1,3,3,6,
        ITEM_LONGSWORD, ITEM_CHAINMAIL, CR_TWO, LOOT_UNDEAD,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_GUARD, {0,0},0,0,CREATURE_SKELETON,false,0,0,2,-2,
        IDLE_STATIONARY,false,0,0,
        &skeletalWarriorWalkSprite,&skeletalWarriorActionSprite,
        &skeletalWarriorHitSprite,ITEM_HEAVY_STEEL_SHIELD,false,0,1
    },
    {
        "Skeletal Champion", skeletalChampion16x16,
        {20,14,0,10,12,14}, 5,5,20, 3,4,5,6,
        ITEM_GREATSWORD, ITEM_FULL_PLATE, CR_FOUR, LOOT_UNDEAD,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_SKELETON,false,0,0,4,1,
        IDLE_PATROL,false,0,0,
        &skeletalChampionWalkSprite,&skeletalChampionActionSprite,
        &skeletalChampionHitSprite
    },
    {
        "Ghast", ghast16x16,
        {17,17,0,13,14,16}, 4,3,16, 4,4,6,6,
        ITEM_CLAWS, ITEM_NONE, CR_THREE, LOOT_UNDEAD,
        {ABILITY_MELEE_ATTACK,ABILITY_PARALYZE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE,{0,0},0,0,CREATURE_UNDEAD,false,0,0,3,1,
        IDLE_PATROL,false,0,0,
        &ghastWalkSprite,&ghastActionSprite,&ghastHitSprite,
        ITEM_NONE,false,0,4
    },
    {
        "Mummy", mummy16x16,
        {24,10,0,6,15,15}, 8,6,20, 5,2,8,4,
        ITEM_SLAM, ITEM_NONE, CR_FIVE, LOOT_UNDEAD,
        {ABILITY_MELEE_ATTACK,ABILITY_FEAR,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE,{0,0},0,0,CREATURE_UNDEAD,false,0,0,5,2,
        IDLE_PATROL,false,0,0,
        &mummyWalkSprite,&mummyActionSprite,&mummyHitSprite,
        ITEM_NONE,false,0,5
    },
    {
        "Wraith", wraith16x16,
        {0,20,0,14,14,20}, 5,3,18, 6,6,7,8,
        ITEM_SPECTRAL_TOUCH, ITEM_NONE, CR_FIVE, LOOT_UNDEAD,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE,{0,0},0,0,CREATURE_UNDEAD,false,0,0,5,2,
        IDLE_PATROL,false,0,0,
        &wraithWalkSprite,&wraithActionSprite,&wraithHitSprite,
        ITEM_NONE,false,0,6
    },
    {
        "Vampire", vampire16x16,
        {22,20,0,16,14,22}, 12,9,24, 8,10,12,8,
        ITEM_SLAM, ITEM_NONE, CR_NINE, LOOT_UNDEAD,
        {ABILITY_BANE,ABILITY_RAY_OF_ENFEEBLEMENT,
         ABILITY_INFLICT_MODERATE_WOUNDS,ABILITY_SLOW}, SCRIPT_SPELLCASTER,
        {0,0},24,10,CREATURE_UNDEAD,false,0,0,6,4,
        IDLE_PATROL,false,0,0,
        &vampireWalkSprite,&vampireActionSprite,&vampireHitSprite,
        ITEM_NONE,true
    },
    {
        "Mummy Lord", mummyLord16x16,
        {26,12,0,14,20,18}, 10,7,23, 8,5,12,4,
        ITEM_SLAM, ITEM_NONE, CR_EIGHT, LOOT_BOSS,
        {ABILITY_INFLICT_SERIOUS_WOUNDS,ABILITY_BANE,
         ABILITY_SOUND_BURST,ABILITY_DIVINE_FAVOR}, SCRIPT_SPELLCASTER,
        {0,0},30,9,CREATURE_UNDEAD,false,0,0,6,4,
        IDLE_PATROL,true,0,0,
        &mummyLordWalkSprite,&mummyLordActionSprite,&mummyLordHitSprite
    },
    {
        "Death Knight", deathKnight16x16,
        {26,14,0,14,18,20}, 16,16,28, 10,7,13,6,
        ITEM_GREATSWORD, ITEM_FULL_PLATE, CR_TWELVE, LOOT_BOSS,
        {ABILITY_DIVINE_FAVOR,ABILITY_INFLICT_SERIOUS_WOUNDS,
         ABILITY_BANE,ABILITY_SOUND_BURST}, SCRIPT_SPELLCASTER,
        {0,0},20,10,CREATURE_UNDEAD,false,0,0,7,3,
        IDLE_PATROL,true,0,0,
        &deathKnightWalkSprite,&deathKnightActionSprite,
        &deathKnightHitSprite,ITEM_NONE,false,5
    },
    {
        "Lich", lich16x16,
        {10,16,0,26,16,22}, 15,7,24, 8,9,15,6,
        ITEM_QUARTERSTAFF, ITEM_NONE, CR_FOURTEEN, LOOT_BOSS,
        {ABILITY_MAGE_ARMOR,ABILITY_FIREBALL,
         ABILITY_LIGHTNING_BOLT,ABILITY_SLOW}, SCRIPT_SPELLCASTER,
        {0,0},50,15,CREATURE_UNDEAD,false,0,0,8,5,
        IDLE_PATROL,true,0,0,
        &lichWalkSprite,&lichActionSprite,&lichHitSprite,
        ITEM_NONE,false,6
    },
    {
        "Ancient Lich", ancientLich16x16,
        {12,18,0,30,20,26}, 20,10,30, 12,12,19,6,
        ITEM_QUARTERSTAFF, ITEM_NONE, CR_EIGHTEEN, LOOT_BOSS,
        {ABILITY_HASTE,ABILITY_FIREBALL,
         ABILITY_LIGHTNING_BOLT,ABILITY_INFLICT_SERIOUS_WOUNDS},
        SCRIPT_SPELLCASTER,
        {0,0},80,20,CREATURE_UNDEAD,false,0,0,10,7,
        IDLE_PATROL,true,0,0,
        &ancientLichWalkSprite,&ancientLichActionSprite,
        &ancientLichHitSprite,ITEM_NONE,false,8
    },
    {
        "Lesser Gray Ooze", lesserGrayOoze16x16,
        {10,1,10,0,1,1}, 1,0,9, 2,-3,-4,3,
        ITEM_PSEUDOPOD, ITEM_NONE, CR_ONE_THIRD, LOOT_MONSTER,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE,
        {0,0},0,0,CREATURE_OOZE,true,0,0,1,1,
        IDLE_HIDE,false,0,0,
        &lesserGrayOozeWalkSprite,&lesserGrayOozeActionSprite,
        &lesserGrayOozeHitSprite,ITEM_NONE,false,0,0,3
    },
    {
        "Lesser Choker", lesserChoker16x16,
        {12,14,12,4,12,7}, 1,1,12, 2,3,1,6,
        ITEM_TENTACLE, ITEM_NONE, CR_ONE_HALF, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE,
        {0,0},0,0,CREATURE_MONSTER,false,0,0,2,3,
        IDLE_HIDE,false,0,0,
        &lesserChokerWalkSprite,&lesserChokerActionSprite,
        &lesserChokerHitSprite
    },
    {
        "Darkmantle", darkmantle16x16,
        {16,14,13,2,12,7}, 2,1,14, 4,2,1,6,
        ITEM_TENTACLE, ITEM_NONE, CR_ONE, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE,
        {0,0},0,0,CREATURE_MONSTER,false,0,0,2,3,
        IDLE_HIDE,false,0,0,
        &darkmantleWalkSprite,&darkmantleActionSprite,
        &darkmantleHitSprite
    },
    {
        "Gibbering Mouther", gibberingMouther16x16,
        {10,13,16,4,13,12}, 4,3,15, 5,2,5,3,
        ITEM_BITE, ITEM_NONE, CR_THREE, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,3,1,
        IDLE_HIDE,false,0,0,
        &gibberingMoutherWalkSprite,&gibberingMoutherActionSprite,
        &gibberingMoutherHitSprite
    },
    {
        "Carrion Crawler", carrionCrawler16x16,
        {17,15,15,1,12,6}, 6,4,17, 6,4,3,8,
        ITEM_TENTACLE, ITEM_NONE, CR_FOUR, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,2,
        IDLE_PATROL,false,0,0,
        &carrionCrawlerWalkSprite,&carrionCrawlerActionSprite,
        &carrionCrawlerHitSprite,
        ITEM_NONE,false,0,0,0,2,0,8
    },
    {
        "Rust Monster", rustMonster16x16,
        {13,17,15,2,13,8}, 5,3,18, 5,5,4,8,
        ITEM_BITE, ITEM_NONE, CR_FOUR, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,2,
        IDLE_PATROL,false,0,0,
        &rustMonsterWalkSprite,&rustMonsterActionSprite,
        &rustMonsterHitSprite
    },
    {
        "Otyugh", otyugh16x16,
        {22,10,17,5,13,6}, 6,4,19, 7,2,6,4,
        ITEM_TENTACLE, ITEM_NONE, CR_FIVE, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,2,
        IDLE_PATROL,true,0,0,
        &otyughWalkSprite,&otyughActionSprite,&otyughHitSprite,
        ITEM_NONE,false,0,0,0,2,6,8
    },
    {
        "Chuul", chuul16x16,
        {24,12,19,10,14,5}, 10,7,22, 7,4,9,6,
        ITEM_CLAWS, ITEM_NONE, CR_SEVEN, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,2,
        IDLE_PATROL,true,0,0,
        &chuulWalkSprite,&chuulActionSprite,&chuulHitSprite,
        ITEM_NONE,false,0,0,0,2,6,0,2
    },
    {
        "Cloaker", cloaker16x16,
        {21,16,17,14,12,14}, 6,4,19, 5,5,6,6,
        ITEM_BITE, ITEM_NONE, CR_FIVE, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,3,
        IDLE_HIDE,false,0,0,
        &cloakerWalkSprite,&cloakerActionSprite,&cloakerHitSprite,
        ITEM_NONE,false,0,0,0,0,6,0,1
    },
    {
        "Intellect Devourer", intellectDevourer16x16,
        {12,20,16,18,14,16}, 8,6,22, 5,9,9,8,
        ITEM_CLAWS, ITEM_NONE, CR_EIGHT, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,4,
        IDLE_HIDE,false,0,0,
        &intellectDevourerWalkSprite,
        &intellectDevourerActionSprite,
        &intellectDevourerHitSprite,
        ITEM_NONE,false,0,0,0,0,6,0,1
    },
    {
        "Beholder", beholder32x32,
        {10,14,18,17,15,15}, 11,8,23, 8,5,9,4,
        ITEM_TENTACLE, ITEM_NONE, CR_NINE, LOOT_ABERRATION,
        {ABILITY_NONE,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_BEHOLDER,false,0,0,6,2,
        IDLE_STATIONARY,true,0,0,
        &beholderWalkSprite,&beholderActionSprite,&beholderHitSprite
    },
    {
        "Aboleth", aboleth32x32,
        {26,12,20,22,18,22}, 14,10,25, 9,5,14,4,
        ITEM_TENTACLE, ITEM_NONE, CR_ELEVEN, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,6,2,
        IDLE_PATROL,true,0,0,
        &abolethWalkSprite,&abolethActionSprite,&abolethHitSprite,
        ITEM_NONE,false,0,0,0,2,6,0,2
    },
    {
        "Elder Beholder", elderBeholder32x32,
        {14,18,24,22,20,22}, 16,12,29, 12,9,15,4,
        ITEM_TENTACLE, ITEM_NONE, CR_FOURTEEN, LOOT_ABERRATION,
        {ABILITY_NONE,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_BEHOLDER,false,0,0,8,2,
        IDLE_STATIONARY,true,0,0,
        &elderBeholderWalkSprite,&elderBeholderActionSprite,
        &elderBeholderHitSprite
    },
    {
        "Ancient Aboleth", ancientAboleth32x32,
        {30,14,24,28,22,28}, 20,15,30, 14,8,19,4,
        ITEM_TENTACLE, ITEM_NONE, CR_SEVENTEEN, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,8,2,
        IDLE_PATROL,true,0,0,
        &ancientAbolethWalkSprite,&ancientAbolethActionSprite,
        &ancientAbolethHitSprite,
        ITEM_NONE,false,0,0,0,2,6,0,3
    },
    {
        "Eldritch Horror", eldritchHorror32x32,
        {34,16,26,24,24,26}, 24,18,33, 16,12,20,6,
        ITEM_TENTACLE, ITEM_NONE, CR_TWENTY, LOOT_ABERRATION,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,8,2,
        IDLE_PATROL,true,0,0,
        &eldritchHorrorWalkSprite,&eldritchHorrorActionSprite,
        &eldritchHorrorHitSprite,
        ITEM_NONE,false,0,0,0,2,8,0,3
    },
    {
        "Ettercap", ettercap16x16,
        {16,17,15,6,14,8}, 4,3,15, 3,4,6,6,
        ITEM_BITE, ITEM_NONE, CR_THREE, LOOT_MONSTER,
        {ABILITY_MELEE_ATTACK,ABILITY_POISON,ABILITY_WEB,ABILITY_NONE},
        SCRIPT_MELEE, {15,3},6,4,CREATURE_MONSTER,false,0,0,4,4,
        IDLE_HIDE,false,0,1,
        &ettercapWalkSprite,&ettercapActionSprite,&ettercapHitSprite,
        ITEM_NONE,false,0,0,0,0,6
    },
    {
        "Owlbear", owlbear32x32,
        {19,12,18,2,12,10}, 5,3,15, 8,5,2,8,
        ITEM_CLAWS, ITEM_NONE, CR_FOUR, LOOT_BEAST,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,5,0,
        IDLE_PATROL,false,0,0,
        &owlbearWalkSprite,&owlbearActionSprite,&owlbearHitSprite,
        ITEM_NONE,false,0,0,0,0,6,8,1
    },
    {
        "Ankheg", ankheg32x32,
        {21,12,17,1,13,6}, 7,5,18, 8,4,3,6,
        ITEM_BITE, ITEM_NONE, CR_FIVE, LOOT_MONSTER,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_PATROL,false,0,0,
        &ankhegWalkSprite,&ankhegActionSprite,&ankhegHitSprite,
        ITEM_NONE,false,0,0,0,0,6,0,2
    },
    {
        "Mimic", mimic16x16,
        {19,12,17,10,13,10}, 7,5,15, 5,5,6,3,
        ITEM_SLAM, ITEM_NONE, CR_FOUR, LOOT_MONSTER,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_HIDE,false,0,0,
        &mimicWalkSprite,&mimicActionSprite,&mimicHitSprite,
        ITEM_NONE,false,0,0,0,0,8
    },
    {
        "Basilisk", basilisk32x32,
        {16,8,15,2,13,11}, 7,5,19, 7,1,6,4,
        ITEM_BITE, ITEM_NONE, CR_FIVE, LOOT_BEAST,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_PATROL,false,0,0,
        &basiliskWalkSprite,&basiliskActionSprite,&basiliskHitSprite,
        ITEM_NONE,false,0,0,0,0,8
    },
    {
        "Phase Spider", phaseSpider32x32,
        {18,17,16,7,13,10}, 7,5,18, 8,5,3,8,
        ITEM_BITE, ITEM_NONE, CR_FIVE, LOOT_BEAST,
        {ABILITY_MELEE_ATTACK,ABILITY_POISON,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {18,3},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_HIDE,false,0,0,
        &phaseSpiderWalkSprite,&phaseSpiderActionSprite,&phaseSpiderHitSprite,
        ITEM_NONE,false,0,0,0,0,8
    },
    {
        "Bulette", bulette32x32,
        {23,15,20,2,13,6}, 8,8,22, 11,8,5,8,
        ITEM_BITE, ITEM_NONE, CR_SEVEN, LOOT_BEAST,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_PATROL,false,0,0,
        &buletteWalkSprite,&buletteActionSprite,&buletteHitSprite,
        ITEM_NONE,false,0,0,0,0,8,0,2,10,9
    },
    {
        "Drider", drider32x32,
        {18,17,18,15,16,16}, 9,6,22, 7,6,9,6,
        ITEM_LONGSWORD, ITEM_NONE, CR_SEVEN, LOOT_MONSTER,
        {ABILITY_LIGHTNING_BOLT,ABILITY_MAGIC_MISSILE,
         ABILITY_MAGE_ARMOR,ABILITY_SLOW},
        SCRIPT_SPELLCASTER, {18,3},24,6,CREATURE_MONSTER,false,0,0,5,4,
        IDLE_PATROL,false,0,2,
        &driderWalkSprite,&driderActionSprite,&driderHitSprite,
        ITEM_NONE,true,0,0,0,0,0,0,0,0,0,ITEM_SHORTBOW
    },
    {
        "Manticore", manticore32x32,
        {20,15,16,7,12,9}, 6,6,17, 8,7,3,8,
        ITEM_BITE, ITEM_NONE, CR_FIVE, LOOT_BEAST,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_PATROL,false,0,0,
        &manticoreWalkSprite,&manticoreActionSprite,&manticoreHitSprite,
        ITEM_NONE,false,0,0,0,0,8,0,1,10,0,ITEM_NONE
    },
    {
        "Chimera", chimera32x32,
        {19,11,17,4,13,10}, 9,9,19, 9,6,6,6,
        ITEM_BITE, ITEM_NONE, CR_SEVEN, LOOT_BEAST,
        {ABILITY_MELEE_ATTACK,ABILITY_FIRE_BREATH,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_PATROL,false,0,0,
        &chimeraWalkSprite,&chimeraActionSprite,&chimeraHitSprite,
        ITEM_NONE,false,0,0,0,0,8,0,1,8
    },
    {
        "Gorgon", gorgon32x32,
        {23,10,21,2,12,9}, 12,12,20, 13,4,5,6,
        ITEM_BITE, ITEM_NONE, CR_EIGHT, LOOT_BEAST,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_PATROL,false,0,0,
        &gorgonWalkSprite,&gorgonActionSprite,&gorgonHitSprite,
        ITEM_NONE,false,0,0,0,0,8,0,2,6
    },
    {
        "Hydra", hydraBody32x32,
        {24,12,22,2,12,9}, 12,12,23, 14,9,5,6,
        ITEM_BITE, ITEM_NONE, CR_NINE, LOOT_BOSS,
        {ABILITY_MELEE_ATTACK,ABILITY_NONE,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_MELEE, {0,0},0,0,CREATURE_MONSTER,false,0,0,4,0,
        IDLE_PATROL,true,0,0,
        &hydraWalkSprite,&hydraActionSprite,&hydraHitSprite,
        ITEM_NONE,false,0,0,0,0,8,0,1,10
    },
    {
        "Tarrasque", tarrasque64x64,
        {41,16,34,3,15,14}, 30,30,40, 31,22,12,8,
        ITEM_BITE, ITEM_NONE, CR_TWENTY_FIVE, LOOT_NONE,
        {ABILITY_MELEE_ATTACK,ABILITY_REGENERATION,ABILITY_NONE,ABILITY_NONE},
        SCRIPT_BOSS, {0,0},0,0,CREATURE_TARRASQUE,false,0,0,0,0,
        IDLE_STATIONARY,true,0,0,
        &tarrasqueWalkSprite,&tarrasqueActionSprite,&tarrasqueHitSprite,
        ITEM_NONE,false,0,0,0,4,8,0,4,10,43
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

bool isGoblinoidMonster(MonsterID id)
{
    switch (id)
    {
        case MONSTER_GOBLIN_SCIMITAR:
        case MONSTER_GOBLIN_ARCHER:
        case MONSTER_BUGBEAR:
        case MONSTER_GOBLIN_CHIEFTAIN:
        case MONSTER_HOBGOBLIN_SOLDIER:
        case MONSTER_HOBGOBLIN_CAPTAIN:
        case MONSTER_BUGBEAR_BRUTE:
        case MONSTER_HOBGOBLIN_COMMANDER:
        case MONSTER_GOBLIN_SHAMAN:
        case MONSTER_GOBLIN_SORCERER:
        case MONSTER_HOBGOBLIN_WARLORD:
        case MONSTER_BUGBEAR_CHAMPION:
        case MONSTER_GOBLIN_ARCHMAGE:
        case MONSTER_LEGENDARY_WARLORD:
            return true;
        default:
            return false;
    }
}

bool monsterHasSpecialAbility(const Monster& monster, AbilityID ability)
{
    if (ability == ABILITY_NONE)
        return false;
    // Martial training is innate; all four Death Knight spell slots remain
    // available for actual spells.
    if (&monster == getMonster(MONSTER_DEATH_KNIGHT) &&
        ability == ABILITY_POWER_ATTACK) return true;
    // Poisonous Bite and Web are innate Drider traits, leaving all four
    // compact spell slots available for its requested spell selection.
    if (&monster == getMonster(MONSTER_DRIDER) &&
        (ability == ABILITY_POISON || ability == ABILITY_WEB)) return true;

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
    int hp = rollDice(monster.hitDice,
        monster.hitDieSides > 0 ? monster.hitDieSides : 8) +
             monster.hitDice * constitutionModifier +
             monster.hitDice * monster.bonusHPPerHitDie;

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
        case CR_SIX:         return 2400;
        case CR_SEVEN:       return 3200;
        case CR_EIGHT:       return 4800;
        case CR_NINE:        return 6400;
        case CR_TEN:         return 9600;
        case CR_ELEVEN:      return 12800;
        case CR_TWELVE:      return 19200;
        case CR_THIRTEEN:    return 25600;
        case CR_FOURTEEN:    return 38400;
        case CR_FIFTEEN:     return 51200;
        case CR_SIXTEEN:     return 76800;
        case CR_SEVENTEEN:   return 102400;
        case CR_EIGHTEEN:    return 153600;
        case CR_NINETEEN:    return 204800;
        case CR_TWENTY:      return 307200;
        case CR_TWENTY_ONE:  return 409600;
        case CR_TWENTY_TWO:  return 614400;
        case CR_TWENTY_THREE:return 819200;
        case CR_TWENTY_FOUR: return 1228800;
        case CR_TWENTY_FIVE: return 1638400;
        default:             return 0;
    }
}

