#include <Arduino.h>
#include <unity.h>

#include "../../src/data/entityspawn.h"
#include "../../src/graphics/monstersprites.h"
#include "../actionpose_stubs.h"

// Lightweight sprite definitions keep this embedded unit focused on monster
// data and spawning rather than linking the production bitmap assets.
const uint16_t goblinSprite16x16r1[SPRITE_W * SPRITE_H] = {};
const uint16_t goblinSprite16x16r2[SPRITE_W * SPRITE_H] = {};
const uint16_t goblinChieftain16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t hobgoblinSoldier16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t hobgoblinCaptain16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t bugbearBrute16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t hobgoblinCommander16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t goblinShaman16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t goblinSorcerer16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t hobgoblinWarlord16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t bugbearChampion16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t goblinArchmage16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t legendaryWarlord16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t goblinArcher16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t bugbear16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t skeleton16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t skeletonArcher16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t skeletalWarrior16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t skeletalChampion16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t ghast16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t mummy16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t wraith16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t vampire16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t mummyLord16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t deathKnight16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t lich16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t ancientLich16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t skeletonMage16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t zombie16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t ghoul16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t wight16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t choker16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t mediumSpider16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t giantspider32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t spiderQueen32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t spectator32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t grayOoze16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t lesserGrayOoze16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t lesserChoker16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t darkmantle16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t gibberingMouther16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t carrionCrawler16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t rustMonster16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t otyugh16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t chuul16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t cloaker16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t intellectDevourer16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t beholder32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t aboleth32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t elderBeholder32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t ancientAboleth32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t eldritchHorror32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t ettercap16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t owlbear32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t ankheg32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t mimic16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t basilisk32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t phaseSpider32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t bulette32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t drider32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t manticore32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t chimera32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t gorgon32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t hydraBody32x32[LRGSPRITE_W * LRGSPRITE_H] = {};
const uint16_t tarrasque64x64[START_W * START_H] = {};
const uint16_t violetFungus16x16[SPRITE_W * SPRITE_H] = {};
const uint16_t spectator16x16[SPRITE_W * SPRITE_H] = {};

static int nextHitPointRoll = 0;
static uint8_t hitPointRollCount = 0;
static int lastHitDieCount = 0;
static int lastHitDieSides = 0;

int rollDice(int count, int sides)
{
    hitPointRollCount++;
    lastHitDieCount = count;
    lastHitDieSides = sides;
    return nextHitPointRoll;
}

int getAbilityModifier(int score)
{
    return score >= 10 ? (score - 10) / 2 : (score - 11) / 2;
}

const Weapon* getWeapon(ItemID)
{
    return nullptr;
}

bool addCondition(Character&, ConditionType, int, int) { return true; }

// spawnMonster() stocks explicitly configured monster consumables through the
// normal Character inventory. Keep this unit self-contained while preserving
// the production call boundary.
bool addItem(Character& character, ItemID item, uint8_t quantity)
{
    if (quantity == 0)
        return true;

    for (uint8_t i = 0; i < character.inventory.itemCount; i++)
    {
        InventorySlot& slot = character.inventory.slots[i];

        if (slot.item.itemID == item)
        {
            slot.quantity += quantity;
            return true;
        }
    }

    if (character.inventory.itemCount >= MAX_INVENTORY)
        return false;

    InventorySlot& slot =
        character.inventory.slots[character.inventory.itemCount++];
    slot.item = makeItemInstance(item);
    slot.quantity = quantity;
    return true;
}

#include "../../src/dungeon/monsters.cpp"
// This isolated fixture exercises ground monsters. Flight is covered in the native runtime.
void initializeNaturalFlight(Entity&) {}
#include "../../src/data/entityspawn.cpp"

static void useHitPointRoll(int total)
{
    nextHitPointRoll = total;
    hitPointRollCount = 0;
    lastHitDieCount = 0;
    lastHitDieSides = 0;
}

void test_low_constitution_hp_never_wraps()
{
    const MonsterID noConstitutionMonsters[] =
    {
        MONSTER_SKELETON,
        MONSTER_ZOMBIE,
        MONSTER_GHOUL,
        MONSTER_WIGHT,
        MONSTER_GRAY_OOZE,
        MONSTER_VIOLET_FUNGUS
    };

    for (uint8_t i = 0;
         i < sizeof(noConstitutionMonsters) /
                 sizeof(noConstitutionMonsters[0]);
         i++)
    {
        const Monster* monster = getMonster(noConstitutionMonsters[i]);
        TEST_ASSERT_NOT_NULL(monster);

        // This is the minimum possible total for hitDice d8. A missing
        // Constitution score applies no modifier rather than an implicit -5.
        useHitPointRoll(monster->hitDice);
        TEST_ASSERT_EQUAL_UINT16(
            monster->hitDice, getMonsterMaxHP(*monster));
        TEST_ASSERT_EQUAL_UINT8(1, hitPointRollCount);
    }

    const Monster* zombie = getMonster(MONSTER_ZOMBIE);
    TEST_ASSERT_NOT_NULL(zombie);
    useHitPointRoll(16);
    TEST_ASSERT_EQUAL_UINT16(16, getMonsterMaxHP(*zombie));
}

void test_zombie_database_fields_and_id_lookup_are_aligned()
{
    TEST_ASSERT_NULL(getMonster(MONSTER_NONE));
    TEST_ASSERT_NULL(getMonster(MONSTER_COUNT));

    for (uint8_t id = MONSTER_GOBLIN_SCIMITAR; id < MONSTER_COUNT; id++)
    {
        TEST_ASSERT_EQUAL_PTR(
            &monsterDatabase[id],
            getMonster(static_cast<MonsterID>(id)));
    }

    const Monster& zombie = monsterDatabase[MONSTER_ZOMBIE];
    TEST_ASSERT_EQUAL_STRING("Zombie", zombie.name);
    TEST_ASSERT_EQUAL_UINT8(2, zombie.hitDice);
    TEST_ASSERT_EQUAL_UINT8(0, zombie.abilities.constitution);
    TEST_ASSERT_EQUAL_UINT8(1, zombie.baseAttack);
    TEST_ASSERT_EQUAL_UINT8(10, zombie.armorClass);
    TEST_ASSERT_EQUAL_INT8(3, zombie.fortitude);
    TEST_ASSERT_EQUAL_INT8(0, zombie.reflex);
    TEST_ASSERT_EQUAL_INT8(3, zombie.will);
    TEST_ASSERT_EQUAL_UINT8(4, zombie.speed);
    TEST_ASSERT_EQUAL(ITEM_SLAM, zombie.weapon);
    TEST_ASSERT_EQUAL(ITEM_NATURAL_ARMOR_2, zombie.armor);
    TEST_ASSERT_EQUAL(CR_ONE_HALF, zombie.challengeRating);
    TEST_ASSERT_EQUAL(LOOT_UNDEAD, zombie.lootTable);
    TEST_ASSERT_EQUAL(SCRIPT_MELEE, zombie.script);
    TEST_ASSERT_EQUAL(CREATURE_ZOMBIE, zombie.creatureType);
    TEST_ASSERT_EQUAL(IDLE_WANDER, zombie.idleBehavior);

    const Monster& spectator = monsterDatabase[MONSTER_SPECTATOR];
    TEST_ASSERT_EQUAL(ABILITY_BANE, spectator.specialAbilities[0]);
    TEST_ASSERT_EQUAL(
        ABILITY_RAY_OF_ENFEEBLEMENT, spectator.specialAbilities[1]);
    TEST_ASSERT_EQUAL(
        ABILITY_MAGIC_MISSILE, spectator.specialAbilities[2]);
    TEST_ASSERT_EQUAL(ABILITY_NONE, spectator.specialAbilities[3]);
    TEST_ASSERT_EQUAL(SCRIPT_SPELLCASTER, spectator.script);
    TEST_ASSERT_TRUE(spectator.isBoss);
    TEST_ASSERT_EQUAL(CR_FOUR, spectator.challengeRating);
    TEST_ASSERT_EQUAL_UINT8(6, spectator.maxMP);
    TEST_ASSERT_EQUAL_UINT8(4, spectator.casterLevel);
    TEST_ASSERT_EQUAL(CREATURE_BEHOLDER, spectator.creatureType);

    const Monster& spider = monsterDatabase[MONSTER_GIANT_SPIDER];
    TEST_ASSERT_EQUAL(ABILITY_WEB, spider.specialAbilities[2]);
    TEST_ASSERT_EQUAL_UINT8(4, spider.maxMP);
    TEST_ASSERT_EQUAL_UINT8(2, spider.casterLevel);
    TEST_ASSERT_EQUAL_INT8(0, spider.abilitySaveDCBonus);
    TEST_ASSERT_EQUAL_UINT8(1, spider.webCastPriority);

    const Monster& skeletonMage = monsterDatabase[MONSTER_SKELETON_MAGE];
    TEST_ASSERT_EQUAL_STRING("Skeleton Mage", skeletonMage.name);
    TEST_ASSERT_EQUAL_PTR(skeletonMage16x16, skeletonMage.sprite);
    TEST_ASSERT_EQUAL_UINT8(3, skeletonMage.hitDice);
    TEST_ASSERT_EQUAL_UINT8(1, skeletonMage.baseAttack);
    TEST_ASSERT_EQUAL_UINT8(14, skeletonMage.armorClass);
    TEST_ASSERT_EQUAL_INT8(5, skeletonMage.fortitude);
    TEST_ASSERT_EQUAL_INT8(1, skeletonMage.reflex);
    TEST_ASSERT_EQUAL_INT8(5, skeletonMage.will);
    TEST_ASSERT_EQUAL_UINT8(6, skeletonMage.speed);
    TEST_ASSERT_EQUAL(ITEM_SCYTHE, skeletonMage.weapon);
    TEST_ASSERT_EQUAL(ITEM_NATURAL_ARMOR_3, skeletonMage.armor);
    TEST_ASSERT_EQUAL(ABILITY_COLOR_SPRAY, skeletonMage.specialAbilities[0]);
    TEST_ASSERT_EQUAL(ABILITY_GREASE, skeletonMage.specialAbilities[1]);
    TEST_ASSERT_EQUAL(
        ABILITY_MAGIC_MISSILE, skeletonMage.specialAbilities[2]);
    TEST_ASSERT_EQUAL(ABILITY_NONE, skeletonMage.specialAbilities[3]);
    TEST_ASSERT_EQUAL(SCRIPT_CONTROL_SPELLCASTER, skeletonMage.script);
    TEST_ASSERT_EQUAL(IDLE_STATIONARY, skeletonMage.idleBehavior);
    TEST_ASSERT_TRUE(skeletonMage.isBoss);
    TEST_ASSERT_EQUAL(CR_TWO, skeletonMage.challengeRating);
    TEST_ASSERT_EQUAL_UINT8(8, skeletonMage.maxMP);
    TEST_ASSERT_EQUAL_UINT8(3, skeletonMage.casterLevel);
    TEST_ASSERT_EQUAL(CREATURE_SKELETON, skeletonMage.creatureType);
}

void test_monster_idle_behaviors_match_exploration_roles()
{
    TEST_ASSERT_EQUAL(IDLE_PATROL,
        monsterDatabase[MONSTER_GOBLIN_SCIMITAR].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_PATROL,
        monsterDatabase[MONSTER_GOBLIN_ARCHER].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_PATROL,
        monsterDatabase[MONSTER_BUGBEAR].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_STATIONARY,
        monsterDatabase[MONSTER_SKELETON].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_WANDER,
        monsterDatabase[MONSTER_ZOMBIE].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_PATROL,
        monsterDatabase[MONSTER_GHOUL].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_PATROL,
        monsterDatabase[MONSTER_WIGHT].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_HIDE,
        monsterDatabase[MONSTER_GIANT_SPIDER].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_HIDE,
        monsterDatabase[MONSTER_GRAY_OOZE].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_STATIONARY,
        monsterDatabase[MONSTER_VIOLET_FUNGUS].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_HIDE,
        monsterDatabase[MONSTER_CHOKER].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_STATIONARY,
        monsterDatabase[MONSTER_SPECTATOR].idleBehavior);
    TEST_ASSERT_EQUAL(IDLE_STATIONARY,
        monsterDatabase[MONSTER_SKELETON_MAGE].idleBehavior);
}

void test_dedicated_boss_ids_and_definitions_are_appended_and_complete()
{
    TEST_ASSERT_EQUAL_INT(
        MONSTER_SKELETON_MAGE + 1, MONSTER_GOBLIN_CHIEFTAIN);
    TEST_ASSERT_EQUAL_INT(
        MONSTER_GOBLIN_CHIEFTAIN + 1, MONSTER_GIANT_SPIDER_QUEEN);
    TEST_ASSERT_EQUAL_INT(
        MONSTER_ANCIENT_LICH + 1, MONSTER_COUNT);

    const Monster* chieftain = getMonster(MONSTER_GOBLIN_CHIEFTAIN);
    const Monster* goblin = getMonster(MONSTER_GOBLIN_SCIMITAR);
    TEST_ASSERT_NOT_NULL(chieftain);
    TEST_ASSERT_NOT_NULL(goblin);
    TEST_ASSERT_EQUAL_STRING("Goblin Chieftain", chieftain->name);
    TEST_ASSERT_EQUAL_PTR(goblinChieftain16x16, chieftain->sprite);
    TEST_ASSERT_TRUE(chieftain->sprite != goblin->sprite);
    TEST_ASSERT_EQUAL(SCRIPT_MELEE, chieftain->script);
    TEST_ASSERT_EQUAL(IDLE_PATROL, chieftain->idleBehavior);
    TEST_ASSERT_EQUAL(CREATURE_GOBLIN, chieftain->creatureType);
    TEST_ASSERT_EQUAL(CR_THREE, chieftain->challengeRating);
    TEST_ASSERT_EQUAL(ITEM_SCIMITAR, chieftain->weapon);
    TEST_ASSERT_EQUAL(ITEM_HIDE_ARMOR, chieftain->armor);
    TEST_ASSERT_EQUAL_INT8(4, chieftain->perceptionBonus);
    TEST_ASSERT_EQUAL_INT8(3, chieftain->stealthBonus);
    TEST_ASSERT_TRUE(chieftain->isBoss);
    TEST_ASSERT_EQUAL(
        ABILITY_BATTLE_CRY, chieftain->specialAbilities[0]);
    TEST_ASSERT_TRUE(monsterHasSpecialAbility(
        *chieftain, ABILITY_MELEE_ATTACK));
    TEST_ASSERT_FALSE(monsterHasSpecialAbility(
        monsterDatabase[MONSTER_GOBLIN_SCIMITAR], ABILITY_BATTLE_CRY));
    TEST_ASSERT_FALSE(monsterHasSpecialAbility(
        monsterDatabase[MONSTER_GOBLIN_ARCHER], ABILITY_BATTLE_CRY));

    const Monster* queen = getMonster(MONSTER_GIANT_SPIDER_QUEEN);
    const Monster* spider = getMonster(MONSTER_GIANT_SPIDER);
    TEST_ASSERT_NOT_NULL(queen);
    TEST_ASSERT_NOT_NULL(spider);
    TEST_ASSERT_EQUAL_STRING("Spider Queen", queen->name);
    TEST_ASSERT_EQUAL_PTR(spiderQueen32x32, queen->sprite);
    TEST_ASSERT_TRUE(queen->sprite != spider->sprite);
    TEST_ASSERT_EQUAL(SCRIPT_MELEE, queen->script);
    TEST_ASSERT_EQUAL(IDLE_HIDE, queen->idleBehavior);
    TEST_ASSERT_EQUAL(CREATURE_MONSTER, queen->creatureType);
    TEST_ASSERT_EQUAL(CR_THREE, queen->challengeRating);
    TEST_ASSERT_EQUAL(ITEM_BITE, queen->weapon);
    TEST_ASSERT_TRUE(monsterHasSpecialAbility(*queen, ABILITY_MELEE_ATTACK));
    TEST_ASSERT_TRUE(monsterHasSpecialAbility(*queen, ABILITY_POISON));
    TEST_ASSERT_TRUE(monsterHasSpecialAbility(*queen, ABILITY_WEB));
    TEST_ASSERT_TRUE(queen->poison.saveDC > spider->poison.saveDC);
    TEST_ASSERT_TRUE(queen->poison.rounds > spider->poison.rounds);
    TEST_ASSERT_TRUE(queen->stealthBonus > spider->stealthBonus);
    TEST_ASSERT_EQUAL_INT8(6, queen->perceptionBonus);
    TEST_ASSERT_EQUAL_INT8(8, queen->stealthBonus);
    TEST_ASSERT_TRUE(queen->isBoss);
    TEST_ASSERT_EQUAL_INT8(1, queen->abilitySaveDCBonus);
    TEST_ASSERT_EQUAL_UINT8(3, queen->webCastPriority);
    TEST_ASSERT_EQUAL_UINT8(12, queen->maxMP);

    const int spiderWebDC = 10 +
        getAbilityModifier(spider->abilities.constitution) +
        spider->hitDice / 2 + spider->abilitySaveDCBonus;
    const int queenWebDC = 10 +
        getAbilityModifier(queen->abilities.constitution) +
        queen->hitDice / 2 + queen->abilitySaveDCBonus;
    TEST_ASSERT_EQUAL_INT(12, spiderWebDC);
    TEST_ASSERT_EQUAL_INT(16, queenWebDC);
    TEST_ASSERT_EQUAL_INT(4, queenWebDC - spiderWebDC);

    for (uint8_t id = MONSTER_GOBLIN_SCIMITAR; id < MONSTER_COUNT; id++)
    {
        const bool expectedBoss = id == MONSTER_GOBLIN_CHIEFTAIN ||
                                  id == MONSTER_GIANT_SPIDER_QUEEN ||
                                  id == MONSTER_SKELETON_MAGE ||
                                  id == MONSTER_SPECTATOR ||
                                  id == MONSTER_HOBGOBLIN_WARLORD ||
                                  id == MONSTER_BUGBEAR_CHAMPION ||
                                  id == MONSTER_GOBLIN_ARCHMAGE ||
                                  id == MONSTER_LEGENDARY_WARLORD ||
                                  id == MONSTER_MUMMY_LORD ||
                                  id == MONSTER_DEATH_KNIGHT ||
                                  id == MONSTER_LICH ||
                                  id == MONSTER_ANCIENT_LICH;
        TEST_ASSERT_EQUAL(expectedBoss, monsterDatabase[id].isBoss);
    }
}

void test_spider_queen_spawns_with_large_footprint_and_normal_monster_state()
{
    Entity entities[MAX_ENTITIES] = {};
    uint8_t entityCount = 0;
    const Monster* definition = getMonster(MONSTER_GIANT_SPIDER_QUEEN);
    TEST_ASSERT_NOT_NULL(definition);
    useHitPointRoll(30);

    Entity* queen = spawnMonster(
        entities, entityCount, MONSTER_GIANT_SPIDER_QUEEN, 10, 9);

    TEST_ASSERT_NOT_NULL(queen);
    TEST_ASSERT_EQUAL(MONSTER_GIANT_SPIDER_QUEEN, queen->monsterID);
    TEST_ASSERT_EQUAL_PTR(definition, queen->monster);
    TEST_ASSERT_EQUAL_UINT8(LRGSPRITE_W, queen->spriteWidth);
    TEST_ASSERT_EQUAL_UINT8(LRGSPRITE_H, queen->spriteHeight);
    TEST_ASSERT_EQUAL_UINT8(5, lastHitDieCount);
    TEST_ASSERT_EQUAL_UINT16(45, queen->character.health.maxHP);
    TEST_ASSERT_EQUAL_INT(12, queen->character.magic.maxMP);
}

void test_reused_entity_gets_one_fresh_monster_hp_roll()
{
    Entity entities[MAX_ENTITIES] = {};
    uint8_t entityCount = 1;
    Entity& oldEntity = entities[0];

    oldEntity.active = false;
    oldEntity.type = ENTITY_PLAYER;
    oldEntity.character.health.maxHP = 64000;
    oldEntity.character.health.currentHP = 63000;
    oldEntity.character.team = TEAM_PLAYER;
    oldEntity.character.state = STATE_LOOTED;
    oldEntity.character.magic.maxMP = 99;
    oldEntity.character.magic.currentMP = 88;
    oldEntity.character.level = 99;
    oldEntity.monsterID = MONSTER_SPECTATOR;
    oldEntity.monster = getMonster(MONSTER_SPECTATOR);
    oldEntity.loot.generated = true;
    oldEntity.turn.standardActionUsed = true;

    useHitPointRoll(2);
    Entity* zombie = spawnMonster(
        entities, entityCount, MONSTER_ZOMBIE, 4, 5);

    TEST_ASSERT_EQUAL_PTR(&oldEntity, zombie);
    TEST_ASSERT_EQUAL_UINT8(1, entityCount);
    TEST_ASSERT_TRUE(zombie->active);
    TEST_ASSERT_EQUAL(ENTITY_MONSTER, zombie->type);
    TEST_ASSERT_EQUAL_UINT8(4, zombie->x);
    TEST_ASSERT_EQUAL_UINT8(5, zombie->y);
    TEST_ASSERT_EQUAL(TEAM_MONSTER, zombie->character.team);
    TEST_ASSERT_EQUAL(STATE_ALIVE, zombie->character.state);
    TEST_ASSERT_EQUAL(
        CREATURE_ZOMBIE, zombie->character.creatureType);
    TEST_ASSERT_EQUAL_UINT16(2, zombie->character.health.maxHP);
    TEST_ASSERT_EQUAL_UINT16(2, zombie->character.health.currentHP);
    TEST_ASSERT_EQUAL(MONSTER_ZOMBIE, zombie->monsterID);
    TEST_ASSERT_EQUAL_PTR(getMonster(MONSTER_ZOMBIE), zombie->monster);
    TEST_ASSERT_EQUAL_INT(0, zombie->character.magic.maxMP);
    TEST_ASSERT_EQUAL_INT(0, zombie->character.magic.currentMP);
    TEST_ASSERT_EQUAL_UINT8(0, zombie->character.level);
    TEST_ASSERT_FALSE(zombie->loot.generated);
    TEST_ASSERT_FALSE(zombie->turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(1, hitPointRollCount);
    TEST_ASSERT_EQUAL_INT(2, lastHitDieCount);
    TEST_ASSERT_EQUAL_INT(8, lastHitDieSides);
}

void test_spellcaster_spawn_receives_definition_mp_pool()
{
    Entity entities[MAX_ENTITIES] = {};
    uint8_t entityCount = 0;
    const Monster* spectatorDefinition = getMonster(MONSTER_SPECTATOR);
    TEST_ASSERT_NOT_NULL(spectatorDefinition);

    useHitPointRoll(spectatorDefinition->hitDice);
    Entity* spectator = spawnMonster(
        entities, entityCount, MONSTER_SPECTATOR, 3, 4);

    TEST_ASSERT_NOT_NULL(spectator);
    TEST_ASSERT_EQUAL_PTR(spectatorDefinition, spectator->monster);
    TEST_ASSERT_EQUAL(MONSTER_SPECTATOR, spectator->monsterID);
    TEST_ASSERT_EQUAL_INT(
        spectatorDefinition->maxMP, spectator->character.magic.maxMP);
    TEST_ASSERT_EQUAL_INT(
        spectatorDefinition->maxMP, spectator->character.magic.currentMP);
    TEST_ASSERT_EQUAL_UINT8(
        spectatorDefinition->casterLevel, spectator->character.level);
    TEST_ASSERT_EQUAL(
        CREATURE_BEHOLDER, spectator->character.creatureType);
    TEST_ASSERT_EQUAL_UINT8(1, hitPointRollCount);
}

void test_skeleton_mage_spawns_from_normal_monster_data()
{
    Entity entities[MAX_ENTITIES] = {};
    uint8_t entityCount = 0;
    const Monster* definition = getMonster(MONSTER_SKELETON_MAGE);
    TEST_ASSERT_NOT_NULL(definition);

    useHitPointRoll(12);
    Entity* skeletonMage = spawnMonster(
        entities, entityCount, MONSTER_SKELETON_MAGE, 7, 8);

    TEST_ASSERT_NOT_NULL(skeletonMage);
    TEST_ASSERT_EQUAL_PTR(definition, skeletonMage->monster);
    TEST_ASSERT_EQUAL(MONSTER_SKELETON_MAGE, skeletonMage->monsterID);
    TEST_ASSERT_EQUAL_PTR(skeletonMage16x16, skeletonMage->sprite);
    TEST_ASSERT_EQUAL_UINT8(SPRITE_W, skeletonMage->spriteWidth);
    TEST_ASSERT_EQUAL_UINT8(SPRITE_H, skeletonMage->spriteHeight);
    TEST_ASSERT_EQUAL(TEAM_MONSTER, skeletonMage->character.team);
    TEST_ASSERT_EQUAL(STATE_ALIVE, skeletonMage->character.state);
    TEST_ASSERT_EQUAL(CREATURE_SKELETON, skeletonMage->character.creatureType);
    TEST_ASSERT_EQUAL_UINT16(24, skeletonMage->character.health.maxHP);
    TEST_ASSERT_EQUAL_UINT16(24, skeletonMage->character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(8, skeletonMage->character.magic.maxMP);
    TEST_ASSERT_EQUAL_INT(8, skeletonMage->character.magic.currentMP);
    TEST_ASSERT_EQUAL_UINT8(3, skeletonMage->character.level);
    TEST_ASSERT_EQUAL_UINT8(2, skeletonMage->character.inventory.itemCount);
    TEST_ASSERT_EQUAL(
        ITEM_POTION_CURE_LIGHT_WOUNDS,
        skeletonMage->character.inventory.slots[0].item.itemID);
    TEST_ASSERT_EQUAL_UINT8(2, skeletonMage->character.inventory.slots[0].quantity);
    TEST_ASSERT_EQUAL(
        ITEM_MANA_POTION,
        skeletonMage->character.inventory.slots[1].item.itemID);
    TEST_ASSERT_EQUAL_UINT8(2, skeletonMage->character.inventory.slots[1].quantity);
    TEST_ASSERT_EQUAL(
        ITEM_SCYTHE,
        skeletonMage->character.equipment.equipped[SLOT_MELEE_WEAPON].itemID);
}

void test_invalid_monster_does_not_consume_entity_slot()
{
    Entity entities[MAX_ENTITIES] = {};
    uint8_t entityCount = 0;

    TEST_ASSERT_NULL(spawnMonster(
        entities, entityCount, MONSTER_NONE, 0, 0));
    TEST_ASSERT_EQUAL_UINT8(0, entityCount);
    TEST_ASSERT_FALSE(entities[0].active);
}

void test_spawned_monster_idle_runtime_starts_unscheduled()
{
    Entity entities[MAX_ENTITIES] = {};
    uint8_t entityCount = 0;
    useHitPointRoll(8);

    Entity* goblin = spawnMonster(
        entities, entityCount, MONSTER_GOBLIN_SCIMITAR, 3, 4);

    TEST_ASSERT_NOT_NULL(goblin);
    TEST_ASSERT_EQUAL(DIR_NORTH, goblin->idleDirection);
    TEST_ASSERT_EQUAL_UINT8(0, goblin->idleStepsRemaining);
    TEST_ASSERT_EQUAL_UINT32(0, goblin->nextIdleActionTime);
}

void setup()
{
    Serial.begin(115200);
    delay(2000);

    UNITY_BEGIN();
    RUN_TEST(test_low_constitution_hp_never_wraps);
    RUN_TEST(test_zombie_database_fields_and_id_lookup_are_aligned);
    RUN_TEST(test_monster_idle_behaviors_match_exploration_roles);
    RUN_TEST(test_dedicated_boss_ids_and_definitions_are_appended_and_complete);
    RUN_TEST(test_spider_queen_spawns_with_large_footprint_and_normal_monster_state);
    RUN_TEST(test_reused_entity_gets_one_fresh_monster_hp_roll);
    RUN_TEST(test_spellcaster_spawn_receives_definition_mp_pool);
    RUN_TEST(test_skeleton_mage_spawns_from_normal_monster_data);
    RUN_TEST(test_invalid_monster_does_not_consume_entity_slot);
    RUN_TEST(test_spawned_monster_idle_runtime_starts_unscheduled);
    UNITY_END();
}

void loop()
{
}
