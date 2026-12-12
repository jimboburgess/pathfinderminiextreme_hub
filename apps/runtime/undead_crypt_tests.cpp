#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "graphics/actionpose.h"
#include "graphics/monstersprites.h"
#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

void testDefinitions()
{
    struct Expected { MonsterID id; const char* name; uint8_t scores[6];
        uint8_t hd, bab, ac; int8_t fort, reflex, will; ItemID weapon,
        armor, shield; ChallengeRating cr; MonsterScript script;
        const uint16_t* sprite; };
    const Expected rows[] = {
        {MONSTER_SKELETON_ARCHER,"Skeleton Archer",{12,16,0,0,10,0},
         1,1,13,0,3,2,ITEM_SHORTBOW,ITEM_NONE,ITEM_NONE,
         CR_ONE_THIRD,SCRIPT_RANGED,skeletonArcher16x16},
        {MONSTER_SKELETAL_WARRIOR,"Skeletal Warrior",{16,14,0,0,10,0},
         3,3,17,1,3,3,ITEM_LONGSWORD,ITEM_CHAINMAIL,
         ITEM_HEAVY_STEEL_SHIELD,CR_TWO,SCRIPT_GUARD,skeletalWarrior16x16},
        {MONSTER_SKELETAL_CHAMPION,"Skeletal Champion",{20,14,0,10,12,14},
         5,5,20,3,4,5,ITEM_GREATSWORD,ITEM_FULL_PLATE,ITEM_NONE,
         CR_FOUR,SCRIPT_MELEE,skeletalChampion16x16}
    };
    for (const auto& expected : rows) {
        const Monster* definition = getMonster(expected.id);
        check(definition && std::strcmp(definition->name, expected.name) == 0 &&
            definition->sprite == expected.sprite &&
            definition->hitDice == expected.hd &&
            definition->baseAttack == expected.bab &&
            definition->armorClass == expected.ac &&
            definition->fortitude == expected.fort &&
            definition->reflex == expected.reflex &&
            definition->will == expected.will && definition->speed == 6 &&
            definition->weapon == expected.weapon &&
            definition->armor == expected.armor &&
            definition->shield == expected.shield &&
            definition->challengeRating == expected.cr &&
            definition->script == expected.script &&
            definition->creatureType == CREATURE_SKELETON &&
            definition->lootTable == LOOT_UNDEAD,
            "skeletal definition");
        const auto& a = definition->abilities;
        check(a.strength == expected.scores[0] &&
            a.dexterity == expected.scores[1] &&
            a.constitution == expected.scores[2] &&
            a.intelligence == expected.scores[3] &&
            a.wisdom == expected.scores[4] &&
            a.charisma == expected.scores[5], "skeletal ability scores");
        Entity entities[1]{};
        uint8_t count = 0;
        randomSeed(910 + expected.id);
        Entity* spawned = spawnMonster(entities, count, expected.id, 4, 4);
        check(spawned && count == 1 && getEntityArmorClass(*spawned) ==
            expected.ac && spawned->character.health.maxHP >= expected.hd &&
            spawned->character.health.maxHP <= expected.hd * 8 &&
            isUndeadCreature(*spawned), "skeletal spawn, HP and effective AC");
        check(!canReceiveCondition(spawned->character, CONDITION_POISONED) &&
            !addCondition(spawned->character, CONDITION_POISONED, 1, 3) &&
            !addCondition(spawned->character, CONDITION_SLEEPING, 1, 3) &&
            !addCondition(spawned->character, CONDITION_PARALYZED, 1, 3) &&
            !applySlowingVenom(spawned->character, 12),
            "undead biological condition immunity");
        PersistentEntity saved{};
        Entity restored{};
        check(packPersistentEntity(*spawned, saved) &&
            inflatePersistentEntity(saved, restored) &&
            restored.monsterID == expected.id &&
            getEntityArmorClass(restored) == expected.ac,
            "stable ID and room persistence");
    }
    check(skeletonArcher16x16[0] == 0xF81F &&
        skeletalWarrior16x16[0] == 0xF81F &&
        skeletalChampion16x16[0] == 0xF81F &&
        skeletonArcher16x16 != skeletalWarrior16x16 &&
        skeletalWarrior16x16 != skeletalChampion16x16,
        "distinct transparent skeletal art");
    check(getWeapon(ITEM_SHORTBOW)->type == WEAPON_RANGED &&
        getMonster(MONSTER_SKELETON_ARCHER)->actionSprite->style ==
            ACTION_SPRITE_RANGED,
        "Archer uses existing ranged action and pose");
}

void testRegistryAndRooms()
{
    const auto* theme = getDungeonThemeDefinition(ENCOUNTER_UNDEAD);
    check(theme && theme->generationWeight && theme->levelScaledEncounters &&
        std::strcmp(theme->displayName, "Undead Crypts") == 0,
        "undead theme active");
    bool seenGhoul = false, seenWarrior = false, seenWight = false;
    bool seenChampion = false, seenArcher = false;
    for (uint8_t level : {1, 3, 5}) {
        for (uint32_t roll = 0; roll < 256; ++roll) {
            for (uint8_t spawn = 0; spawn < 2; ++spawn) {
                const MonsterID id = getThemedMonster(ENCOUNTER_UNDEAD,
                    spawn, level, DUNGEON_ENCOUNTER_NORMAL, roll);
                check(dungeonThemeContainsMonster(ENCOUNTER_UNDEAD, id),
                    "ordinary enemy belongs to undead theme");
                check(level >= 3 || (id != MONSTER_GHOUL &&
                    id != MONSTER_SKELETAL_WARRIOR), "level-three gate");
                check(level >= 5 || (id != MONSTER_WIGHT &&
                    id != MONSTER_SKELETAL_CHAMPION), "level-five gate");
                seenGhoul |= id == MONSTER_GHOUL;
                seenWarrior |= id == MONSTER_SKELETAL_WARRIOR;
                seenWight |= id == MONSTER_WIGHT;
                seenChampion |= id == MONSTER_SKELETAL_CHAMPION;
                seenArcher |= id == MONSTER_SKELETON_ARCHER;
            }
            const MonsterID boss = getThemedBossMonster(
                ENCOUNTER_UNDEAD, 0, level, roll);
            check(level >= 5 || boss == MONSTER_SKELETON_MAGE,
                "Skeleton Mage remains introductory boss");
            seenChampion |= boss == MONSTER_SKELETAL_CHAMPION;
            for (uint8_t escort = 1; escort < 3; ++escort)
                check(dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,
                    getThemedBossMonster(ENCOUNTER_UNDEAD, escort, level, roll)),
                    "boss escorts are undead");
        }
    }
    check(seenGhoul && seenWarrior && seenWight && seenChampion && seenArcher,
        "all level-gated undead have selection opportunity");
    unsigned generated = 0;
    for (uint32_t seed = 1; seed <= 90; ++seed) {
        player = Character{};
        player.level = seed % 3 == 0 ? 5 : (seed % 2 ? 3 : 1);
        gameState = GAME_TOWN;
        randomSeed(seed * 113u);
        generateDungeon(dungeon);
        if (dungeon.encounterTheme != ENCOUNTER_UNDEAD) continue;
        ++generated;
        unsigned bosses = 0;
        for (uint8_t room = 0; room < dungeon.roomCount; ++room) {
            dungeon.currentRoom = room;
            check(loadRoom(dungeon, ENTRY_START), "undead room load");
            for (uint8_t i = 0; i < dungeon.entityCount; ++i)
                if (dungeon.entities[i].active &&
                    dungeon.entities[i].type == ENTITY_MONSTER) {
                    check(dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,
                        dungeon.entities[i].monsterID), "generated family");
                    if (dungeon.rooms[room].type == ROOM_BOSS) ++bosses;
                }
        }
        check(bosses == 3, "one boss and two undead escorts generated");
    }
    check(generated > 0, "new dungeons roll Undead Crypts");
}

void testDamageReduction()
{
    Entity entities[1]{};
    uint8_t count = 0;
    Entity* target = spawnMonster(entities, count, MONSTER_SKELETAL_WARRIOR,
                                  4, 4);
    check(target != nullptr, "DR target");
    target->character.health.currentHP = 30;
    target->character.health.maxHP = 30;
    check(applyCombatDamage(*target, 4, DAMAGE_SLASHING).damageApplied == 0 &&
          target->character.health.currentHP == 30,
          "slashing below DR deals zero");
    check(applyCombatDamage(*target, 9, DAMAGE_PIERCING).damageApplied == 4 &&
          target->character.health.currentHP == 26,
          "piercing reduced by five");
    check(applyCombatDamage(*target, 9, DAMAGE_BLUDGEONING).damageApplied == 9 &&
          target->character.health.currentHP == 17,
          "bludgeoning bypasses skeletal DR");
}
}

int main()
{
    try {
        testDefinitions();
        testRegistryAndRooms();
        testDamageReduction();
        std::cout << "PASS Undead Crypts definitions, levels, rooms, immunity, DR and persistence\n";
    } catch (const std::exception& error) {
        std::cerr << "FAILED " << error.what() << '\n';
        return 1;
    }
}
