#include "dungeon/dungeon.h"
#include "dungeon/roomgen.h"
#include "dungeon/fountain.h"
#include "dungeon/dungeonthemes.h"
#include "graphics/torchflame.h"
#include "data/game.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/battlecry.h"
#include "dungeon/combatpolicy.h"
#include "dungeon/monsterscripts.h"
#include "dungeon/combat.h"
#include "dungeon/aberrationabilities.h"
#include "map/mapeffects.h"
#include "characters/conditions.h"
#include "graphics/actionpose.h"
#include "graphics/monstersprites.h"
#include <Arduino.h>
#include <iostream>
#include <stdexcept>
#include <cstring>

namespace {
void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

void testThemedEntrances()
{
    DungeonRoom baseline{};
    baseline.type = ROOM_ENTRANCE;
    baseline.east = 1;
    populateRoomConnections(baseline);
    generateRoom(baseline, 1);
    const EncounterTheme themes[] = {
        ENCOUNTER_GOBLIN, ENCOUNTER_UNDEAD,
        ENCOUNTER_ABERRATION, ENCOUNTER_SPIDER};
    for (EncounterTheme theme : themes) {
        check(encounterThemeForRoom(ROOM_ENTRANCE, theme) == theme &&
              dungeonEntranceMessage(theme)[0] != '\0' &&
              entranceTorchPalette(theme).outer != 0,
              "entrance theme, message and torch palette");
        bool varied = false;
        uint8_t firstMap[ROOM_WIDTH * ROOM_HEIGHT]{};
        for (uint8_t run = 0; run < 8; ++run) {
            DungeonRoom room = baseline;
            room.encounterTheme = theme;
            randomSeed(901u + run * 61u + static_cast<uint8_t>(theme));
            generateRoom(room, 1);
            unsigned markers = 0;
            for (uint8_t y = 0; y < ROOM_HEIGHT; ++y)
                for (uint8_t x = 0; x < ROOM_WIDTH; ++x) {
                    const TileType original = baseline.map.tiles[y][x];
                    const TileType decorated = room.map.tiles[y][x];
                    check(decorated == original ||
                          (original == TILE_WALL &&
                           decorated == TILE_ENTRANCE_DECOR_WALL),
                          "entrance decoration replaces only solid wall");
                    markers += decorated == TILE_ENTRANCE_DECOR_WALL;
                    const unsigned index = y * ROOM_WIDTH + x;
                    if (run == 0) firstMap[index] = decorated;
                    else varied |= firstMap[index] != decorated;
                }
            check(markers >= 3 && validateRoomConnectivity(room),
                  "themed entrance keeps connected hallway and doors");
            uint8_t spawnX = 0, spawnY = 0, eastX = 0, eastY = 0;
            check(getRoomEntryPosition(room, ENTRY_START, spawnX, spawnY) &&
                  spawnX == ENTRANCE_PLAYER_START_X &&
                  spawnY == ENTRANCE_PLAYER_START_Y &&
                  getRoomEntryPosition(room, ENTRY_EAST, eastX, eastY) &&
                  room.map.tiles[eastY][eastX] == TILE_FLOOR &&
                  placeHealingFountain(room) && room.fountain.active &&
                  room.map.tiles[ENTRANCE_FOUNTAIN_Y]
                                [ENTRANCE_FOUNTAIN_X] == TILE_FOUNTAIN &&
                  room.map.tiles[2][8] == TILE_FLOOR &&
                  room.map.tiles[2][11] == TILE_FLOOR,
                  "spawn, east door and healing fountain stay accessible");
            DungeonRoom replicated = room;
            check(std::memcmp(&replicated.map, &room.map,
                              sizeof(room.map)) == 0 &&
                  replicated.encounterTheme == theme,
                  "room state carries one authoritative decorative layout");
        }
        check(varied, "decorative layout varies between generated runs");
    }
}

void testClassicCavernMonsters()
{
    struct Expected {
        MonsterID id; const char* name; uint8_t scores[6];
        uint8_t hd, bab, ac, speed; int8_t fort, reflex, will;
        ChallengeRating cr; ItemID weapon; const uint16_t* sprite;
    };
    const Expected expected[] = {
        {MONSTER_ETTERCAP, "Ettercap", {16,17,15,6,14,8},
         4,3,15,6,3,4,6,CR_THREE,ITEM_BITE,ettercap16x16},
        {MONSTER_OWLBEAR, "Owlbear", {19,12,18,2,12,10},
         5,3,15,8,8,5,2,CR_FOUR,ITEM_CLAWS,owlbear32x32}
    };
    for (const Expected& entry : expected) {
        const Monster* m = getMonster(entry.id);
        check(m && std::strcmp(m->name, entry.name) == 0 &&
              m->hitDice == entry.hd && m->baseAttack == entry.bab &&
              m->armorClass == entry.ac && m->speed == entry.speed &&
              m->fortitude == entry.fort && m->reflex == entry.reflex &&
              m->will == entry.will && m->challengeRating == entry.cr &&
              m->weapon == entry.weapon && m->sprite == entry.sprite &&
              m->walkSprite && m->actionSprite && m->hitSprite &&
              m->script == SCRIPT_MELEE && !m->isBoss,
              "classic monster definition and action poses");
        const AbilityScores& a = m->abilities;
        check(a.strength == entry.scores[0] &&
              a.dexterity == entry.scores[1] &&
              a.constitution == entry.scores[2] &&
              a.intelligence == entry.scores[3] &&
              a.wisdom == entry.scores[4] &&
              a.charisma == entry.scores[5],
              "classic monster ability scores");
        Entity entities[1]{}; uint8_t count = 0;
        randomSeed(5300 + entry.id);
        const uint16_t expectedHP = getMonsterMaxHP(*m);
        randomSeed(5300 + entry.id);
        Entity* spawned = spawnMonster(entities, count, entry.id, 4, 4);
        check(spawned && count == 1 &&
              spawned->character.health.maxHP == expectedHP &&
              getEntityArmorClass(*spawned) == entry.ac &&
              spawned->spriteWidth == (entry.id == MONSTER_OWLBEAR ? 32 : 16),
              "classic monster uses shared spawn, HP, AC, and footprint");
        const int spriteWidth = spawned->spriteWidth;
        check(entry.sprite[0] == 0xF81F &&
              entry.sprite[spriteWidth * spriteWidth - 1] == 0xF81F &&
              entry.sprite[(spriteWidth / 2) * spriteWidth + spriteWidth / 2]
                  != 0xF81F &&
              getEntityWalkSprite(*spawned) == m->walkSprite &&
              getEntityActionSprite(*spawned) == m->actionSprite &&
              getEntityHitSprite(*spawned) == m->hitSprite,
              "distinct transparent art uses existing action pose dispatch");
        PersistentEntity saved{}; Entity restored{};
        check(packPersistentEntity(*spawned, saved) &&
              inflatePersistentEntity(saved, restored) &&
              restored.monsterID == entry.id && restored.monster == m &&
              restored.spriteWidth == spawned->spriteWidth,
              "classic monster identity survives room persistence");
    }
    const Monster* ettercap = getMonster(MONSTER_ETTERCAP);
    const Monster* owlbear = getMonster(MONSTER_OWLBEAR);
    check(MONSTER_ETTERCAP == 53 && MONSTER_OWLBEAR == 54 &&
          ettercap->poison.saveDC == 15 &&
          monsterHasSpecialAbility(*ettercap, ABILITY_POISON) &&
          monsterHasSpecialAbility(*ettercap, ABILITY_WEB) &&
          ettercap->webCastPriority > 0 && ettercap->maxMP > 0 &&
          ettercap->primaryNaturalDamageSides == 6 &&
          owlbear->primaryNaturalDamageSides == 6 &&
          owlbear->biteDamageSides == 8,
          "stable IDs and reused web, poison, claw, and bite data");

    const DungeonThemeDefinition* theme = getDungeonThemeDefinition(ENCOUNTER_SPIDER);
    check(theme && std::strcmp(theme->displayName,
              "Monster-Infested Caverns") == 0 &&
          theme->levelScaledEncounters &&
          dungeonThemeContainsMonster(ENCOUNTER_SPIDER, MONSTER_ETTERCAP) &&
          dungeonThemeContainsMonster(ENCOUNTER_SPIDER, MONSTER_OWLBEAR),
          "existing spider ID now describes expanded classic caverns");
    bool ettercapSeen = false, owlbearSeen = false, owlbearBossSeen = false;
    for (uint8_t level = 1; level <= 8; ++level) {
        for (uint32_t roll = 0; roll < 80; ++roll) {
            const MonsterID normal = getThemedMonster(ENCOUNTER_SPIDER,
                static_cast<uint8_t>(roll % 2), level,
                DUNGEON_ENCOUNTER_NORMAL, roll);
            const MonsterID ambush = getThemedMonster(ENCOUNTER_SPIDER,
                static_cast<uint8_t>(roll % 2), level,
                DUNGEON_ENCOUNTER_AMBUSH, roll);
            const MonsterID boss = getThemedBossMonster(ENCOUNTER_SPIDER,
                0, level, roll);
            check(normal != MONSTER_NONE && ambush != MONSTER_NONE &&
                  dungeonThemeContainsMonster(ENCOUNTER_SPIDER, normal) &&
                  dungeonThemeContainsMonster(ENCOUNTER_SPIDER, ambush) &&
                  getMonster(normal)->challengeRating <=
                      dungeonEncounterCRLimit(level,
                          DUNGEON_ENCOUNTER_NORMAL, false) &&
                  getMonster(ambush)->challengeRating <=
                      dungeonEncounterCRLimit(level,
                          DUNGEON_ENCOUNTER_AMBUSH, false),
                  "classic encounter respects theme and CR limit");
            check(boss != MONSTER_NONE &&
                  getMonster(boss)->challengeRating <=
                      dungeonEncounterCRLimit(level,
                          DUNGEON_ENCOUNTER_NORMAL, true),
                  "classic boss respects CR limit");
            check((normal != MONSTER_ETTERCAP && ambush != MONSTER_ETTERCAP) || level >= 3,
                  "Ettercap level gate");
            check((normal != MONSTER_OWLBEAR && ambush != MONSTER_OWLBEAR &&
                   boss != MONSTER_OWLBEAR) || level >= 5,
                  "Owlbear level gate");
            ettercapSeen |= normal == MONSTER_ETTERCAP || ambush == MONSTER_ETTERCAP;
            owlbearSeen |= normal == MONSTER_OWLBEAR || ambush == MONSTER_OWLBEAR;
            owlbearBossSeen |= boss == MONSTER_OWLBEAR;
            const MonsterID escort = getThemedBossMonster(
                ENCOUNTER_SPIDER, 1, level, roll);
            check(escort != MONSTER_NONE && escort != MONSTER_OWLBEAR &&
                  dungeonThemeContainsMonster(ENCOUNTER_SPIDER, escort) &&
                  getMonster(escort)->challengeRating <=
                      dungeonEncounterCRLimit(level,
                          DUNGEON_ENCOUNTER_NORMAL, true),
                  "boss has one leader and a budgeted classic escort");
        }
    }
    check(ettercapSeen && owlbearSeen && owlbearBossSeen,
          "new monsters enter regular and boss pools");

    gameState = GAME_DUNGEON;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
    dungeon.entityCount = 0;
    Entity* webber = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_ETTERCAP, 5, 5);
    Entity& target = dungeon.entities[dungeon.entityCount++];
    target = Entity{};
    target.active = true; target.type = ENTITY_PLAYER;
    target.x = 8; target.y = 5;
    target.character.team = TEAM_PLAYER;
    target.character.state = STATE_ALIVE;
    target.character.health.currentHP = 40;
    target.character.health.maxHP = 40;
    int webX = 0, webY = 0;
    check(webber && isImmuneToWeb(*webber) &&
          findUsefulMonsterWebTarget(*webber, target, webX, webY) &&
          webX == target.x && webY == target.y &&
          !canMonsterReachTarget(*webber, target),
          "Ettercap plans existing Web before closing to bite");
    const int mpBeforeWeb = webber->character.magic.currentMP;
    combat = Combat{};
    combat.active = true;
    runMeleeScript(webber);
    check(webber->turn.standardActionUsed &&
          webber->character.magic.currentMP ==
              mpBeforeWeb - getAbility(ABILITY_WEB)->mpCost &&
          hasMapEffectAt(MAP_EFFECT_WEB, webX, webY),
          "Ettercap spends a standard action and MP to place Web");
    clearMapEffects();
    combat = Combat{};

    dungeon.entityCount = 0;
    Entity* grasping = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_OWLBEAR, 5, 5);
    Entity& victim = dungeon.entities[dungeon.entityCount++];
    victim = Entity{};
    victim.active = true; victim.type = ENTITY_PLAYER;
    victim.x = 7; victim.y = 5;
    victim.character.team = TEAM_PLAYER;
    victim.character.state = STATE_ALIVE;
    victim.character.health.currentHP = 40;
    victim.character.health.maxHP = 40;
    check(grasping && canMonsterReachTarget(*grasping, victim) &&
          resolveAberrationContact(*grasping, victim, 4, false, 20, 20)
              == ABERRATION_APPLIED &&
          getValidGrabber(victim) == grasping,
          "Owlbear claw uses shared source-tracked Grab");
    const int hp = victim.character.health.currentHP;
    check(applyAberrationConstriction(*grasping) > 0 &&
          victim.character.health.currentHP < hp &&
          attemptEscapeAberrationGrab(victim, 100) &&
          !hasCondition(victim.character, CONDITION_ABERRATION_GRABBED),
          "Owlbear constricts once and victim can escape");
    dungeon.entityCount = 0;
    gameState = GAME_TOWN;
}

void testMartialDefinitions()
{
    struct Expected {
        MonsterID id; const char* name;
        uint8_t scores[6]; uint8_t hd, bab, ac;
        int8_t fort, reflex, will; uint8_t speed;
        ItemID weapon, armor, shield; ChallengeRating cr;
        MonsterScript script; const uint16_t* sprite;
    };
    const Expected expected[] = {
        {MONSTER_HOBGOBLIN_SOLDIER, "Hobgoblin Soldier",
         {15,14,14,10,10,9}, 3,3,17, 5,3,1,6,
         ITEM_LONGSWORD,ITEM_CHAINMAIL,ITEM_HEAVY_STEEL_SHIELD,
         CR_TWO,SCRIPT_GUARD,hobgoblinSoldier16x16},
        {MONSTER_HOBGOBLIN_CAPTAIN, "Hobgoblin Captain",
         {17,14,15,12,12,13}, 5,5,19, 6,4,3,6,
         ITEM_GREATSWORD,ITEM_BREASTPLATE,ITEM_NONE,
         CR_FOUR,SCRIPT_MELEE,hobgoblinCaptain16x16},
        {MONSTER_BUGBEAR_BRUTE, "Bugbear Brute",
         {21,12,16,9,10,8}, 7,7,16, 8,3,3,8,
         ITEM_GREATCLUB,ITEM_HIDE_ARMOR,ITEM_NONE,
         CR_FIVE,SCRIPT_MELEE,bugbearBrute16x16},
        {MONSTER_HOBGOBLIN_COMMANDER, "Hobgoblin Commander",
         {18,14,16,14,12,14}, 8,8,21, 9,4,5,6,
         ITEM_LONGSWORD,ITEM_SPLINT_MAIL,ITEM_HEAVY_STEEL_SHIELD,
         CR_SIX,SCRIPT_MELEE,hobgoblinCommander16x16}
    };
    for (const Expected& entry : expected)
    {
        const Monster* monster = getMonster(entry.id);
        check(monster && std::strcmp(monster->name, entry.name) == 0 &&
              monster->sprite == entry.sprite &&
              monster->hitDice == entry.hd &&
              monster->baseAttack == entry.bab &&
              monster->armorClass == entry.ac &&
              monster->fortitude == entry.fort &&
              monster->reflex == entry.reflex &&
              monster->will == entry.will &&
              monster->speed == entry.speed &&
              monster->weapon == entry.weapon &&
              monster->armor == entry.armor &&
              monster->shield == entry.shield &&
              monster->challengeRating == entry.cr &&
              monster->script == entry.script &&
              monster->lootTable == LOOT_HUMANOID &&
              !monster->isBoss,
              "martial monster has supplied stats and reusable equipment");
        const AbilityScores& a = monster->abilities;
        check(a.strength == entry.scores[0] &&
              a.dexterity == entry.scores[1] &&
              a.constitution == entry.scores[2] &&
              a.intelligence == entry.scores[3] &&
              a.wisdom == entry.scores[4] &&
              a.charisma == entry.scores[5],
              "martial ability scores");
        check(entry.sprite[0] == 0xF81F &&
              entry.sprite[SPRITE_W * SPRITE_H - 1] == 0xF81F &&
              monster->walkSprite && monster->actionSprite &&
              monster->hitSprite, "transparent art and three poses");

        Entity entities[1]{};
        uint8_t count = 0;
        randomSeed(901);
        const uint16_t expectedHP = getMonsterMaxHP(*monster);
        randomSeed(901);
        Entity* spawned = spawnMonster(entities, count, entry.id, 4, 4);
        check(spawned && count == 1 &&
              spawned->character.health.maxHP == expectedHP &&
              spawned->character.health.currentHP == expectedHP &&
              getEntityArmorClass(*spawned) == entry.ac &&
              spawned->character.equipment.equipped[SLOT_MELEE_WEAPON].itemID ==
                  entry.weapon &&
              spawned->character.equipment.equipped[SLOT_ARMOR].itemID ==
                  entry.armor &&
              spawned->character.equipment.equipped[SLOT_SHIELD].itemID ==
                  entry.shield,
              "spawn uses existing HP and final AC without double counting gear");
        check(getEntityWalkSprite(*spawned) == monster->walkSprite &&
              getEntityActionSprite(*spawned) == monster->actionSprite &&
              getEntityHitSprite(*spawned) == monster->hitSprite,
              "walk, action, hit pose dispatch");
        PersistentEntity saved{};
        Entity restored{};
        check(packPersistentEntity(*spawned, saved) &&
              inflatePersistentEntity(saved, restored) &&
              restored.monsterID == entry.id &&
              restored.monster == monster &&
              restored.character.equipment.equipped[SLOT_SHIELD].itemID ==
                  entry.shield &&
              getEntityArmorClass(restored) == entry.ac,
              "new MonsterID and equipment survive room persistence");
    }
    check(getIterativeAttackCount(getMonster(MONSTER_HOBGOBLIN_CAPTAIN)->baseAttack) == 1 &&
          getIterativeAttackCount(getMonster(MONSTER_BUGBEAR_BRUTE)->baseAttack) == 2 &&
          getIterativeAttackCount(getMonster(MONSTER_HOBGOBLIN_COMMANDER)->baseAttack) == 2 &&
          getSequenceAttackBAB(8, 1, 0) == 3,
          "existing iterative attack sequence handles new BAB values");
    check(getWeapon(ITEM_GREATCLUB)->damageSides >
          getWeapon(ITEM_MORNINGSTAR)->damageSides &&
          getMonster(MONSTER_BUGBEAR_BRUTE)->abilities.strength >
          getMonster(MONSTER_BUGBEAR)->abilities.strength,
          "Brute has heavier melee damage than existing Bugbear");

    Entity allies[2]{};
    uint8_t count = 0;
    Entity* commander = spawnMonster(
        allies, count, MONSTER_HOBGOBLIN_COMMANDER, 4, 4);
    Entity* brute = spawnMonster(
        allies, count, MONSTER_BUGBEAR_BRUTE, 5, 4);
    check(commander && brute &&
          monsterDefinitionHasBattleCry(commander->monster) &&
          isBattleCryEligibleRecipient(*commander, *commander) &&
          isBattleCryEligibleRecipient(*commander, *brute) &&
          shouldUseBattleCry(*commander, true) &&
          applyBattleCryCondition(*commander, *brute) &&
          getConditionAttackModifier(brute->character) == 1 &&
          getConditionDamageModifier(brute->character) == 1,
          "Commander Battle Cry reaches goblinoid allies without changing race");
    commander->turn.standardActionUsed = true;
    check(!shouldUseBattleCry(*commander, true),
          "Battle Cry respects standard action use");
    check(!isGoblinoidMonster(MONSTER_GIANT_SPIDER) &&
          isGoblinoidMonster(MONSTER_BUGBEAR) &&
          getMonster(MONSTER_BUGBEAR)->creatureType == CREATURE_ORC,
          "goblinoid ability membership leaves existing creature tag intact");
    const Monster* shaman = getMonster(MONSTER_GOBLIN_SHAMAN);
    const Monster* sorcerer = getMonster(MONSTER_GOBLIN_SORCERER);
    check(shaman && sorcerer && shaman->hitDice == 3 &&
          shaman->baseAttack == 2 && shaman->armorClass == 13 &&
          shaman->maxMP == 10 && shaman->casterLevel == 3 &&
          shaman->abilities.wisdom == 16 &&
          sorcerer->hitDice == 5 && sorcerer->baseAttack == 2 &&
          sorcerer->armorClass == 14 && sorcerer->maxMP == 16 &&
          sorcerer->casterLevel == 5 &&
          sorcerer->abilities.charisma == 18 &&
          sorcerer->arcaneUsesCharisma &&
          shaman->sprite != sorcerer->sprite,
          "two distinct goblin caster definitions");
    Entity casters[2]{};
    uint8_t casterCount = 0;
    Entity* shamanEntity = spawnMonster(casters, casterCount,
        MONSTER_GOBLIN_SHAMAN, 3, 3);
    Entity* sorcererEntity = spawnMonster(casters, casterCount,
        MONSTER_GOBLIN_SORCERER, 4, 3);
    check(shamanEntity && sorcererEntity &&
          getAbilitySaveDC(*shamanEntity, *getAbility(ABILITY_BANE)) == 14 &&
          getAbilitySaveDC(*sorcererEntity,
              *getAbility(ABILITY_FIREBALL)) == 17 &&
          shamanEntity->character.magic.currentMP == 10 &&
          sorcererEntity->character.magic.currentMP == 16,
          "Wisdom and Charisma spell DCs and finite MP");
    check(getThemedMonster(ENCOUNTER_GOBLIN, 1, 2,
              DUNGEON_ENCOUNTER_NORMAL, 0) != MONSTER_GOBLIN_SHAMAN &&
          getThemedMonster(ENCOUNTER_GOBLIN, 1, 3,
              DUNGEON_ENCOUNTER_NORMAL, 0) == MONSTER_GOBLIN_SHAMAN &&
          getThemedMonster(ENCOUNTER_GOBLIN, 1, 5,
              DUNGEON_ENCOUNTER_NORMAL, 6) == MONSTER_GOBLIN_SORCERER &&
          getThemedMonster(ENCOUNTER_GOBLIN, 0, 5,
              DUNGEON_ENCOUNTER_NORMAL, 6) != MONSTER_GOBLIN_SORCERER,
          "caster level gates and one protected caster slot");

    dungeon.entityCount = 0;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    gameState = GAME_DUNGEON;
    commander = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_HOBGOBLIN_COMMANDER, 4, 4);
    brute = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_BUGBEAR_BRUTE, 5, 4);
    Entity* spider = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_MEDIUM_SPIDER, 5, 5);
    check(commander && brute && spider &&
          !isBattleCryEligibleRecipient(*commander, *spider),
          "production Battle Cry roster excludes other families");
    runMeleeScript(commander);
    check(commander->turn.oncePerCombatAbilityUsed &&
          commander->turn.standardActionUsed &&
          getConditionAttackModifier(commander->character) == 1 &&
          getConditionAttackModifier(brute->character) == 1 &&
          getConditionAttackModifier(spider->character) == 0,
          "production melee AI spends one action on Commander Battle Cry");

    dungeon.entityCount = 0;
    for (uint8_t y = 0; y < ROOM_HEIGHT; ++y)
        for (uint8_t x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
    Entity* playerActor = spawnEntity(dungeon.entities,
        dungeon.entityCount, ENTITY_PLAYER, 8, 4);
    shamanEntity = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_GOBLIN_SHAMAN, 4, 4);
    Entity* wounded = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_HOBGOBLIN_SOLDIER, 5, 4);
    check(playerActor && shamanEntity && wounded, "caster AI fixture");
    playerActor->character.team = TEAM_PLAYER;
    playerActor->character.state = STATE_ALIVE;
    playerActor->character.health.maxHP = 30;
    playerActor->character.health.currentHP = 30;
    wounded->character.health.currentHP = 1;
    runSpellcasterScript(shamanEntity);
    check(wounded->character.health.currentHP > 1 &&
          shamanEntity->character.magic.currentMP == 8 &&
          shamanEntity->turn.standardActionUsed,
          "Shaman heals a wounded ally with one paid standard action");

    dungeon.entityCount = 0;
    playerActor = spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_PLAYER, 8, 4);
    sorcererEntity = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_GOBLIN_SORCERER, 4, 4);
    check(playerActor && sorcererEntity, "Sorcerer AI fixture");
    playerActor->character.team = TEAM_PLAYER;
    playerActor->character.state = STATE_ALIVE;
    playerActor->character.health.maxHP = 30;
    playerActor->character.health.currentHP = 30;
    runSpellcasterScript(sorcererEntity);
    check(hasCondition(sorcererEntity->character, CONDITION_MAGE_ARMOR) &&
          getEntityArmorClass(*sorcererEntity) == 18 &&
          sorcererEntity->character.magic.currentMP == 14 &&
          sorcererEntity->turn.standardActionUsed,
          "Sorcerer pays for Mage Armor and gains effective AC");
}

void testHighLevelGoblinoids()
{
    struct BossFixture {
        MonsterID id; uint8_t minimumLevel, hd, bab, ac;
        ChallengeRating cr; ItemID weapon; const uint16_t* sprite;
    };
    const BossFixture bosses[] = {
        {MONSTER_HOBGOBLIN_WARLORD,10,12,12,25,CR_TEN,
         ITEM_GREATSWORD,hobgoblinWarlord16x16},
        {MONSTER_BUGBEAR_CHAMPION,13,16,16,23,CR_THIRTEEN,
         ITEM_GREATAXE,bugbearChampion16x16},
        {MONSTER_GOBLIN_ARCHMAGE,15,16,8,19,CR_FIFTEEN,
         ITEM_QUARTERSTAFF,goblinArchmage16x16},
        {MONSTER_LEGENDARY_WARLORD,17,20,20,32,CR_EIGHTEEN,
         ITEM_GREATSWORD,legendaryWarlord16x16}
    };
    for (const BossFixture& fixture : bosses)
    {
        const Monster* definition = getMonster(fixture.id);
        check(definition && definition->hitDice == fixture.hd &&
              definition->baseAttack == fixture.bab &&
              definition->armorClass == fixture.ac &&
              definition->challengeRating == fixture.cr &&
              definition->weapon == fixture.weapon &&
              definition->sprite == fixture.sprite &&
              definition->isBoss && definition->lootTable == LOOT_BOSS &&
              definition->walkSprite && definition->actionSprite &&
              definition->hitSprite &&
              fixture.sprite[0] == 0xF81F &&
              fixture.sprite[SPRITE_W * SPRITE_H - 1] == 0xF81F,
              "B4 boss definition, loot, and poses");
        Entity entities[1]{};
        uint8_t count = 0;
        Entity* boss = spawnMonster(entities, count, fixture.id, 4, 4);
        check(boss && getEntityArmorClass(*boss) == fixture.ac &&
              getEffectiveHitDice(*boss) == fixture.hd &&
              getEntitySavingThrowBonus(*boss, SAVE_FORTITUDE) ==
                  definition->fortitude &&
              boss->character.equipment.equipped[SLOT_MELEE_WEAPON]
                  .enhancementBonus ==
                  (fixture.id == MONSTER_HOBGOBLIN_WARLORD ? 2 :
                   fixture.id == MONSTER_BUGBEAR_CHAMPION ? 3 :
                   fixture.id == MONSTER_LEGENDARY_WARLORD ? 5 : 0) &&
              boss->character.equipment.equipped[SLOT_ARMOR]
                  .enhancementBonus ==
                  (fixture.id == MONSTER_HOBGOBLIN_WARLORD ? 2 :
                   fixture.id == MONSTER_BUGBEAR_CHAMPION ? 3 :
                   fixture.id == MONSTER_LEGENDARY_WARLORD ? 5 : 0),
              "boss effective stats and weapon enhancement");
        if (fixture.id == MONSTER_GOBLIN_ARCHMAGE)
            check(boss->character.level == 15 &&
                  boss->character.magic.maxMP == 50 &&
                  definition->arcaneUsesCharisma &&
                  getAbilitySaveDC(*boss,
                      *getAbility(ABILITY_FIREBALL)) == 21 &&
                  monsterHasSpecialAbility(*definition, ABILITY_HASTE) &&
                  monsterHasSpecialAbility(*definition,
                      ABILITY_LIGHTNING_BOLT),
                  "Archmage uses supported Charisma spells and MP");
    }
    check(calculatePowerAttackPenalty(CLASS_FIGHTER, 16, 16) == -5 &&
          calculatePowerAttackDamageBonus(-5, WEAPON_MELEE,
              getWeapon(ITEM_GREATAXE)->properties) == 15,
          "Champion reuses the existing two-handed Power Attack rule");
    for (uint8_t level = 1; level <= 20; ++level)
    {
        bool seen[4]{};
        for (uint32_t roll = 0; roll < 128; ++roll)
        {
            const MonsterID boss = getThemedBossMonster(
                ENCOUNTER_GOBLIN, 0, level, roll);
            check(boss != MONSTER_NONE &&
                  getMonster(boss)->challengeRating <=
                      dungeonEncounterCRLimit(level,
                          DUNGEON_ENCOUNTER_NORMAL, true),
                  "boss level and difficulty budget");
            for (unsigned i = 0; i < 4; ++i)
                if (boss == bosses[i].id) seen[i] = true;
        }
        for (unsigned i = 0; i < 4; ++i)
            check(seen[i] == (level >= bosses[i].minimumLevel &&
                  (i != 0 || level <= 16) &&
                  (i != 1 || level <= 19)),
                  "B4 boss availability across levels one through twenty");
    }
    check(!monsterVariantEligible(MONSTER_GOBLIN_SCIMITAR,
              MONSTER_VETERAN, 9) &&
          monsterVariantEligible(MONSTER_GOBLIN_SCIMITAR,
              MONSTER_VETERAN, 10) &&
          !monsterVariantEligible(MONSTER_GOBLIN_SHAMAN,
              MONSTER_ELITE, 12) &&
          monsterVariantEligible(MONSTER_GOBLIN_SHAMAN,
              MONSTER_ELITE, 13) &&
          monsterVariantEligible(MONSTER_BUGBEAR_BRUTE,
              MONSTER_LEGENDARY, 17) &&
          !monsterVariantEligible(MONSTER_GOBLIN_ARCHMAGE,
              MONSTER_LEGENDARY, 20),
          "variant tier gates and boss exclusion");
    const Monster* base = getMonster(MONSTER_HOBGOBLIN_SOLDIER);
    check(getMonsterVariantCR(*base, MONSTER_VETERAN) == CR_EIGHT &&
          getMonsterVariantCR(*base, MONSTER_ELITE) == CR_TWELVE &&
          getMonsterVariantCR(*base, MONSTER_LEGENDARY) == CR_SIXTEEN &&
          getExperienceAward(getMonsterVariantCR(*base,
              MONSTER_LEGENDARY)) == 76800 &&
          getMonsterVariantBAB(*base, MONSTER_LEGENDARY) == 18 &&
          getIterativeAttackCount(getMonsterVariantBAB(*base,
              MONSTER_LEGENDARY)) == 4,
          "variant CR, XP, BAB, and iterative attacks");
    Entity entities[1]{};
    uint8_t count = 0;
    Entity* veteran = spawnMonster(entities, count,
        MONSTER_HOBGOBLIN_SOLDIER, 3, 4, MONSTER_VETERAN);
    check(veteran && veteran->monsterVariant == MONSTER_VETERAN &&
          getEffectiveHitDice(*veteran) == 11 &&
          veteran->character.health.maxHP >= 11 &&
          veteran->character.health.maxHP < 32767 &&
          veteran->character.health.currentHP ==
              veteran->character.health.maxHP &&
          getEntityArmorClass(*veteran) == 20 &&
          getEntitySavingThrowBonus(*veteran, SAVE_FORTITUDE) == 8 &&
          veteran->character.equipment.equipped[SLOT_MELEE_WEAPON]
              .enhancementBonus == 1 &&
          std::strstr(getEntityName(veteran), "Veteran") != nullptr &&
          base->hitDice == 3 && base->armorClass == 17,
          "instance progression leaves static definition unchanged");
    const int originalHP = veteran->character.health.maxHP;
    PersistentEntity packed{};
    Entity restored{};
    check(packPersistentEntity(*veteran, packed) &&
          inflatePersistentEntity(packed, restored) &&
          restored.monsterVariant == MONSTER_VETERAN &&
          restored.character.health.maxHP == originalHP &&
          getEntityArmorClass(restored) == 20 &&
          restored.character.equipment.equipped[SLOT_MELEE_WEAPON]
              .enhancementBonus == 1,
          "variant persists without rerolling or reapplying progression");
    Entity casterEntities[1]{};
    uint8_t casterCount = 0;
    Entity* eliteShaman = spawnMonster(casterEntities, casterCount,
        MONSTER_GOBLIN_SHAMAN, 3, 4, MONSTER_ELITE);
    check(eliteShaman && eliteShaman->character.level == 13 &&
          eliteShaman->character.magic.maxMP == 40 &&
          eliteShaman->character.magic.currentMP == 40 &&
          eliteShaman->character.abilities.wisdom == 22 &&
          getEntitySavingThrowBonus(*eliteShaman, SAVE_WILL) == 10 &&
          getMonsterVariantCR(*eliteShaman->monster,
              eliteShaman->monsterVariant) == CR_TWELVE,
          "caster variant progresses spell ability, MP, saves, and CR");

    dungeon.entityCount = 0;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    gameState = GAME_DUNGEON;
    for (uint8_t y = 0; y < ROOM_HEIGHT; ++y)
        for (uint8_t x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
    Entity* playerTarget = spawnEntity(dungeon.entities,
        dungeon.entityCount, ENTITY_PLAYER, 8, 4);
    Entity* archmage = spawnMonster(dungeon.entities,
        dungeon.entityCount, MONSTER_GOBLIN_ARCHMAGE, 4, 4);
    Entity* escort = spawnMonster(dungeon.entities,
        dungeon.entityCount, MONSTER_HOBGOBLIN_SOLDIER, 4, 5);
    check(playerTarget && archmage && escort, "Archmage AI fixture");
    playerTarget->character.team = TEAM_PLAYER;
    playerTarget->character.state = STATE_ALIVE;
    playerTarget->character.health.maxHP = 100;
    playerTarget->character.health.currentHP = 100;
    runSpellcasterScript(archmage);
    check(hasCondition(archmage->character, CONDITION_MAGE_ARMOR) &&
          getEntityArmorClass(*archmage) == 23 &&
          archmage->character.magic.currentMP == 48 &&
          archmage->turn.standardActionUsed,
          "Archmage spends standard action and MP for Mage Armor");
    archmage->turn.standardActionUsed = false;
    runSpellcasterScript(archmage);
    check(hasCondition(escort->character, CONDITION_HASTED) &&
          archmage->turn.standardActionUsed &&
          archmage->character.magic.currentMP == 42,
          "Archmage strengthens a martial ally with Haste");
    archmage->turn.standardActionUsed = false;
    runSpellcasterScript(archmage);
    check(archmage->turn.standardActionUsed &&
          archmage->character.magic.currentMP == 36 &&
          playerTarget->character.health.currentHP < 100 &&
          hasCondition(escort->character, CONDITION_HASTED),
          "Archmage avoids redundant buffs and uses a safe Lightning Bolt");

    dungeon.entityCount = 0;
    Entity* warlord = spawnMonster(dungeon.entities,
        dungeon.entityCount, MONSTER_HOBGOBLIN_WARLORD, 4, 4);
    escort = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_BUGBEAR_BRUTE, 5, 4);
    check(warlord && escort &&
          isBattleCryEligibleRecipient(*warlord, *escort),
          "high-level boss Battle Cry includes goblinoid escorts");
    runMeleeScript(warlord);
    check(warlord->turn.standardActionUsed &&
          getConditionAttackModifier(escort->character) == 1,
          "Warlord spends one action for Battle Cry");
}
}

int main()
{
    try
    {
        testThemedEntrances();
        testMartialDefinitions();
        testClassicCavernMonsters();
        testHighLevelGoblinoids();
        const auto* goblins = getDungeonThemeDefinition(ENCOUNTER_GOBLIN);
        const auto* spiders = getDungeonThemeDefinition(ENCOUNTER_SPIDER);
        check(goblins && spiders, "active themes registered");
        check(std::strcmp(goblins->displayName, "Goblinoid Warrens") == 0 &&
              std::strcmp(spiders->displayName, "Monster-Infested Caverns") == 0,
              "theme display names");
        check(goblins->common.count && goblins->elite.count && goblins->boss.count &&
              spiders->common.count && spiders->elite.count && spiders->boss.count,
              "encounter pools registered");
        check(goblins->common.entries[0].id == MONSTER_GOBLIN_SCIMITAR &&
              goblins->common.entries[0].minimumLevel == 1 &&
              goblins->common.entries[0].role == DUNGEON_MONSTER_NORMAL &&
              goblins->common.entries[1].id == MONSTER_GOBLIN_ARCHER &&
              goblins->common.entries[1].minimumLevel == 1 &&
              goblins->elite.entries[0].id == MONSTER_BUGBEAR &&
              goblins->elite.entries[0].minimumLevel == 3 &&
              goblins->elite.entries[0].role == DUNGEON_MONSTER_ELITE,
              "goblin role and level metadata");
        check(goblins->boss.entries[0].id == MONSTER_GOBLIN_CHIEFTAIN &&
              goblins->boss.entries[0].role == DUNGEON_MONSTER_BOSS &&
              goblins->bossSupportCount == 2 &&
              goblins->supporting.entries[0].role == DUNGEON_MONSTER_SUPPORT,
              "one introductory boss with supporting goblins");
        check(goblins->common.entries[2].id == MONSTER_HOBGOBLIN_SOLDIER &&
              goblins->common.entries[2].minimumLevel == 3 &&
              goblins->elite.entries[1].id == MONSTER_HOBGOBLIN_CAPTAIN &&
              goblins->elite.entries[1].minimumLevel == 5 &&
              goblins->elite.entries[2].id == MONSTER_BUGBEAR_BRUTE &&
              goblins->elite.entries[2].minimumLevel == 7 &&
              goblins->elite.entries[3].id == MONSTER_HOBGOBLIN_COMMANDER &&
              goblins->elite.entries[3].minimumLevel == 8,
              "new martial monster roles and level gates");
        for (uint8_t level = 1; level <= 2; ++level)
            for (uint32_t roll = 0; roll < 64; ++roll)
                for (DungeonEncounterDifficulty difficulty :
                     {DUNGEON_ENCOUNTER_NORMAL, DUNGEON_ENCOUNTER_AMBUSH})
                    check(getThemedMonster(ENCOUNTER_GOBLIN,
                              static_cast<uint8_t>(roll % 2), level,
                              difficulty, roll) != MONSTER_BUGBEAR,
                          "bugbear excluded below level three");
        for (uint8_t level : {uint8_t(3), uint8_t(10), uint8_t(20)})
        {
            bool bugbear = false, scimitar = false, archer = false;
            for (uint32_t roll = 0; roll < 128; ++roll)
            {
                const MonsterID id = getThemedMonster(
                    ENCOUNTER_GOBLIN, static_cast<uint8_t>(roll % 2),
                    level, DUNGEON_ENCOUNTER_NORMAL, roll);
                bugbear |= id == MONSTER_BUGBEAR;
                scimitar |= id == MONSTER_GOBLIN_SCIMITAR;
                archer |= id == MONSTER_GOBLIN_ARCHER;
                check(dungeonThemeContainsMonster(ENCOUNTER_GOBLIN, id),
                      "level-scaled monster belongs to theme");
            }
            check(bugbear && scimitar && archer,
                  "elite and supporting goblins remain eligible");
        }
        check(getThemedMonster(ENCOUNTER_GOBLIN, 0, 3,
                  DUNGEON_ENCOUNTER_AMBUSH, 8) == MONSTER_BUGBEAR,
              "ambush weights include eligible elite");
        for (uint8_t level = 1; level <= 8; ++level)
        {
            bool seenSoldier = false, seenCaptain = false;
            bool seenBrute = false, seenCommander = false;
            for (uint32_t roll = 0; roll < 256; ++roll)
            {
                const MonsterID id = getThemedMonster(ENCOUNTER_GOBLIN,
                    static_cast<uint8_t>(roll % 2), level,
                    DUNGEON_ENCOUNTER_NORMAL, roll);
                seenSoldier |= id == MONSTER_HOBGOBLIN_SOLDIER;
                seenCaptain |= id == MONSTER_HOBGOBLIN_CAPTAIN;
                seenBrute |= id == MONSTER_BUGBEAR_BRUTE;
                seenCommander |= id == MONSTER_HOBGOBLIN_COMMANDER;
                check(id != MONSTER_NONE &&
                      getMonster(id)->challengeRating <=
                          static_cast<ChallengeRating>(
                              CR_ONE + (level > 1 ? level - 2 : 0)),
                      "normal encounter respects level CR limit");
            }
            check(seenSoldier == (level >= 3) &&
                  seenCaptain == (level >= 5) &&
                  seenBrute == (level >= 7) &&
                  seenCommander == (level >= 8),
                  "each martial monster unlocks at its minimum level");
            const MonsterID boss = getThemedBossMonster(
                ENCOUNTER_GOBLIN, 0, level);
            check(boss != MONSTER_NONE &&
                  dungeonThemeContainsMonster(ENCOUNTER_GOBLIN, boss) &&
                  getMonster(boss)->challengeRating <=
                      dungeonEncounterCRLimit(level,
                          DUNGEON_ENCOUNTER_NORMAL, true) &&
                  (level >= 5 || boss == MONSTER_GOBLIN_CHIEFTAIN) &&
                  (level < 8 || boss != MONSTER_GOBLIN_CHIEFTAIN),
                  "boss eligibility and encounter budget");
            for (uint8_t escort = 1; escort < 3; ++escort)
            {
                const MonsterID id = getThemedBossMonster(
                    ENCOUNTER_GOBLIN, escort, level, escort * 31);
                check(id != MONSTER_NONE &&
                      id != MONSTER_GOBLIN_CHIEFTAIN &&
                      id != MONSTER_HOBGOBLIN_CAPTAIN &&
                      id != MONSTER_HOBGOBLIN_COMMANDER &&
                      dungeonThemeContainsMonster(ENCOUNTER_GOBLIN, id),
                      "boss escorts never select another boss");
            }
        }
        check(getThemedBossMonster(ENCOUNTER_GOBLIN, 0) ==
                  MONSTER_GOBLIN_CHIEFTAIN &&
              getThemedBossMonster(ENCOUNTER_GOBLIN, 1) ==
                  MONSTER_GOBLIN_SCIMITAR &&
              getThemedBossMonster(ENCOUNTER_GOBLIN, 2) ==
                  MONSTER_GOBLIN_ARCHER &&
              getThemedBossMonsterCount(ENCOUNTER_GOBLIN) == 3,
              "chieftain is the sole boss with original escorts");
        check(getThemedMonster(ENCOUNTER_ABERRATION, 0, 20) == MONSTER_GRAY_OOZE &&
              getThemedBossMonster(ENCOUNTER_SPIDER, 0, 1) ==
                  MONSTER_GIANT_SPIDER_QUEEN &&
              getThemedBossMonster(ENCOUNTER_SPIDER, 1, 20) ==
                  MONSTER_GIANT_SPIDER,
              "introductory spider composition and low-level aberrations");
        for (uint32_t roll = 0; roll < 64; ++roll) {
            const MonsterID highBoss = getThemedBossMonster(
                ENCOUNTER_SPIDER, 0, 20, roll);
            check(highBoss == MONSTER_GORGON || highBoss == MONSTER_HYDRA,
                  "high-level Caverns boss is from the strongest available pool");
            const MonsterID second = getThemedMonster(ENCOUNTER_SPIDER, 1,
                4, DUNGEON_ENCOUNTER_NORMAL, roll);
            check(second != MONSTER_ETTERCAP,
                  "second Caverns anchor cannot duplicate Web control");
        }
        static constexpr uint32_t expectedXP[] = {
            50, 100, 135, 200, 400, 600, 800, 1200, 1600,
            2400, 3200, 4800, 6400, 9600, 12800, 19200,
            25600, 38400, 51200, 76800, 102400, 153600,
            204800, 307200, 409600, 614400, 819200,
            1228800, 1638400};
        static_assert(sizeof(expectedXP) / sizeof(expectedXP[0]) == CR_COUNT,
                      "XP fixture must cover every challenge rating");
        for (uint8_t cr = 0; cr < CR_COUNT; ++cr)
            check(getExperienceAward(static_cast<ChallengeRating>(cr)) ==
                      expectedXP[cr], "Pathfinder total XP award");
        check(getExperienceAward(CR_COUNT) == 0 &&
              MONSTER_GOBLIN_SCIMITAR == 1 &&
              MONSTER_GOBLIN_CHIEFTAIN == 14 &&
              MONSTER_MEDIUM_SPIDER == 16 && CR_FIVE == 8,
              "serialized identifiers and invalid CR guard");
        check(selectDungeonEncounterTheme(0) == ENCOUNTER_GOBLIN &&
              selectDungeonEncounterTheme(1) == ENCOUNTER_SPIDER &&
              selectDungeonEncounterTheme(2) == ENCOUNTER_UNDEAD &&
              selectDungeonEncounterTheme(3) == ENCOUNTER_ABERRATION,
              "weighted theme selection");
        check(!dungeonThemeContainsMonster(ENCOUNTER_GOBLIN, MONSTER_MEDIUM_SPIDER) &&
              !dungeonThemeContainsMonster(ENCOUNTER_SPIDER, MONSTER_BUGBEAR),
              "families do not overlap");
        check(getDungeonThemeDefinition(ENCOUNTER_UNDEAD)->generationWeight == 1 &&
              getDungeonThemeDefinition(ENCOUNTER_ABERRATION)->generationWeight == 1,
              "undead and aberration themes active");

        bool seenGoblin = false, seenSpider = false, seenUndead = false;
        bool seenAberration = false;
        bool seenMixedSpiders = false;
        bool seenGeneratedBugbear = false;
        bool seenGeneratedVariant = false;
        unsigned enemyCount = 0, bossCount = 0;
        player = Character{};
        player.level = 2;
        gameState = GAME_TOWN;
        for (uint32_t seed = 1; seed <= 32; ++seed)
        {
            player.level = seed % 4 == 0 ? 20 : (seed % 3 == 0 ? 3 : 2);
            const uint8_t generatingLevel = player.level;
            randomSeed(seed * 107u);
            generateDungeon(dungeon);
            check(dungeon.runActive, "production dungeon generated");
            check(dungeon.encounterLevel == generatingLevel,
                  "generation captures existing character level");
            const EncounterTheme theme = dungeon.encounterTheme;
            check(theme == ENCOUNTER_GOBLIN || theme == ENCOUNTER_SPIDER ||
                  theme == ENCOUNTER_UNDEAD || theme == ENCOUNTER_ABERRATION,
                  "only registered active themes generated");
            seenGoblin |= theme == ENCOUNTER_GOBLIN;
            seenSpider |= theme == ENCOUNTER_SPIDER;
            seenUndead |= theme == ENCOUNTER_UNDEAD;
            seenAberration |= theme == ENCOUNTER_ABERRATION;
            const uint8_t generatedRoomCount = dungeon.roomCount;
            const uint8_t generatedBossRoom = dungeon.bossRoom;
            unsigned dungeonBosses = 0;
            for (uint8_t roomIndex = 0; roomIndex < generatedRoomCount; ++roomIndex)
            {
                DungeonRoom& room = dungeon.rooms[roomIndex];
                check(room.encounterTheme ==
                      encounterThemeForRoom(room.type, theme),
                      "theme is inherited by every encounter room");
                dungeon.currentRoom = roomIndex;
                check(loadRoom(dungeon, ENTRY_START), "production room loads");
                check(dungeon.encounterTheme == theme &&
                      dungeon.roomCount == generatedRoomCount &&
                      dungeon.bossRoom == generatedBossRoom,
                      "room travel preserves dungeon state");
                bool large = false, medium = false;
                unsigned roomBosses = 0;
                unsigned roomSupports = 0;
                for (uint8_t i = 0; i < dungeon.entityCount; ++i)
                {
                    const Entity& entity = dungeon.entities[i];
                    if (!entity.active || entity.type != ENTITY_MONSTER)
                        continue;
                    check(dungeonThemeContainsMonster(theme, entity.monsterID),
                          "every spawned enemy belongs to dungeon theme");
                    if (theme == ENCOUNTER_GOBLIN &&
                        entity.monsterVariant != MONSTER_STANDARD)
                    {
                        seenGeneratedVariant = true;
                        const auto difficulty = room.type == ROOM_AMBUSH
                            ? DUNGEON_ENCOUNTER_AMBUSH
                            : DUNGEON_ENCOUNTER_NORMAL;
                        check(monsterVariantEligible(entity.monsterID,
                                  entity.monsterVariant, generatingLevel) &&
                              getMonsterVariantCR(*entity.monster,
                                  entity.monsterVariant) <=
                                  dungeonEncounterCRLimit(generatingLevel,
                                      difficulty, room.type == ROOM_BOSS),
                              "generated variant respects level and CR budget");
                    }
                    if (theme == ENCOUNTER_GOBLIN && generatingLevel < 3)
                        check(entity.monsterID != MONSTER_BUGBEAR,
                              "production low-level dungeon has no bugbear");
                    seenGeneratedBugbear |= theme == ENCOUNTER_GOBLIN &&
                                            generatingLevel >= 3 &&
                                            entity.monsterID == MONSTER_BUGBEAR;
                    large |= entity.monsterID == MONSTER_GIANT_SPIDER;
                    medium |= entity.monsterID == MONSTER_MEDIUM_SPIDER;
                    ++enemyCount;
                    if (room.type == ROOM_BOSS)
                    {
                        check(dungeonThemeContainsMonster(theme, entity.monsterID),
                              "boss encounter belongs to theme");
                        bool designated = theme == ENCOUNTER_SPIDER &&
                            roomBosses + roomSupports == 0;
                        if (theme == ENCOUNTER_GOBLIN)
                            for (uint8_t bossIndex = 0;
                                 bossIndex < goblins->boss.count; ++bossIndex)
                                designated |= goblins->boss.entries[bossIndex].id ==
                                    entity.monsterID;
                        if (theme == ENCOUNTER_UNDEAD ||
                            theme == ENCOUNTER_ABERRATION) {
                            const DungeonThemeDefinition* definition =
                                getDungeonThemeDefinition(theme);
                            for (uint8_t bossIndex = 0;
                                 definition != nullptr &&
                                 bossIndex < definition->boss.count; ++bossIndex)
                                designated |= definition->boss.entries[bossIndex].id ==
                                    entity.monsterID;
                        }
                        // Gray Ooze is an introductory boss and a later escort.
                        // The generated boss is the first monster instance.
                        if (theme == ENCOUNTER_ABERRATION)
                            designated = roomBosses + roomSupports == 0;
                        if (designated) ++roomBosses;
                        else ++roomSupports;
                        ++dungeonBosses;
                        ++bossCount;
                    }
                }
                if (room.type == ROOM_BOSS)
                {
                    if (roomBosses != 1 ||
                        roomSupports + 1 != getThemedBossMonsterCount(theme))
                        std::cerr << "boss fixture seed=" << seed
                                  << " theme=" << int(theme)
                                  << " level=" << int(generatingLevel)
                                  << " leaders=" << roomBosses
                                  << " supports=" << roomSupports << '\n';
                    check(roomBosses == 1 &&
                          roomSupports + 1 == getThemedBossMonsterCount(theme),
                          "production boss has one leader and themed support");
                }
                if (room.type == ROOM_COMBAT || room.type == ROOM_AMBUSH)
                    seenMixedSpiders |= theme == ENCOUNTER_SPIDER &&
                                        large && medium;
            }
            check(dungeonBosses == getThemedBossMonsterCount(theme),
                  "boss composition and count preserved");
            check(suspendDungeonRun(dungeon), "dungeon can suspend");
            check(dungeon.encounterTheme == theme,
                  "suspend does not reroll theme");
            check(dungeon.encounterLevel == generatingLevel,
                  "suspend keeps dungeon level");
            dungeon.currentRoom = generatedBossRoom;
            check(loadRoom(dungeon, ENTRY_START), "boss room resumes");
            check(dungeon.encounterTheme == theme,
                  "resume does not reroll theme");
            check(dungeon.encounterLevel == generatingLevel,
                  "resume keeps dungeon level");
        }
        check(seenGoblin && seenSpider && seenUndead && seenAberration,
              "all four active themes generated");
        check(seenMixedSpiders, "large and medium spider composition preserved");
        check(seenGeneratedBugbear, "eligible bugbears spawn in production rooms");
        check(seenGeneratedVariant,
              "high-level production goblin rooms generate variants");
        check(enemyCount > 0 && bossCount >= 32, "production enemies checked");
        std::cout << "PASS dungeon theme registry and production rooms: "
                  << enemyCount << " enemies, " << bossCount
                  << " boss-room enemies across 32 dungeons\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
