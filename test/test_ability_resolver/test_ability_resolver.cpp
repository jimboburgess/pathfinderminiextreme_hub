#include <Arduino.h>
#include <unity.h>

#include "../../src/data/entities.h"
#include "../../src/dungeon/abilityresolver.h"
#include "../../src/dungeon/battlecry.h"
#include "../../src/dungeon/combat.h"
#include "../../src/dungeon/dungeon.h"
#include "../../src/dungeon/monsterscripts.h"
#include "../../src/dungeon/traps.h"
#include "../../src/map/mapeffects.h"
#include "../../src/map/movement.h"
#include "../../src/data/game.h"
#include "../../src/graphics/display.h"

static int controlledDistance = 1;
static bool controlledLineOfSight = true;
static int controlledBlockedLOSX = -1;
static int controlledBlockedLOSY = -1;
static int controlledSaveRoll = 10;
static int controlledRangedTouchBonus = 0;
static int controlledMeleeTouchBonus = 0;
static int controlledTouchArmorClass = 10;
static uint8_t damageApplicationCount = 0;
static DamageType lastDamageType = DAMAGE_NONE;
static uint8_t saveRollCount = 0;
static uint8_t dirtyTileMarkCount = 0;
static bool controlledBaseTerrainDifficult = false;
static Entity activeTestEntities[4];
static uint8_t activeTestEntityCount = 0;

Combat combat;
GameState gameState = GAME_START;
Dungeon dungeon{};

// The isolated resolver links no monster database. Its Battle Cry fixture
// needs the same family boundary as the production themed registry.
bool isGoblinoidMonster(MonsterID id)
{
    return id == MONSTER_GOBLIN_SCIMITAR ||
           id == MONSTER_GOBLIN_ARCHER || id == MONSTER_BUGBEAR ||
           id == MONSTER_GOBLIN_CHIEFTAIN ||
           (id >= MONSTER_HOBGOBLIN_SOLDIER &&
            id <= MONSTER_LEGENDARY_WARLORD);
}

DungeonFurnitureInstance* getDungeonFurnitureAt(
    DungeonRoom&, int, int)
{
    return nullptr;
}

DungeonFurnitureDamageResult damageCurrentDungeonFurniture(
    int, int, int, DamageType)
{
    return {};
}

void setGameMessage(const char*)
{
}

const TrapInstance* getTriggeredCollapsingPitAt(
    const DungeonRoom&, int, int)
{
    return nullptr;
}

CollapsingPitTile getCollapsingPitTile(const TrapInstance&, int, int)
{
    return COLLAPSING_PIT_OUTSIDE;
}

void triggerEntityActionPose(Entity&) {}

bool triggerTrapForEntityAt(Entity&, int, int)
{
    return false;
}

extern const DirectionOffset directionOffsets[] =
{
    {  0, -1 },
    {  1, -1 },
    {  1,  0 },
    {  1,  1 },
    {  0,  1 },
    { -1,  1 },
    { -1,  0 },
    { -1, -1 }
};

DirtyTile dirtyTiles[MAX_DIRTY_TILES];
uint8_t dirtyTileCount = 0;
bool backgroundNeedsRedraw = false;
RedrawType redrawType = REDRAW_NONE;
bool needsRedraw = false;

void playAreaDamageFlash(
    DamageType,
    const AreaFlashTile*,
    uint8_t)
{
}

void playAbilityImpactFlash(
    AbilityImpactVisual,
    DamageType,
    int,
    int)
{
}

void playAbilityProjectile(AbilityAnimation, DamageType, int, int, int, int)
{
}

void playProtectiveSpellVisual(AbilityID, int, int)
{
}

int getAbilityModifier(int score)
{
    return score >= 10 ? (score - 10) / 2 : (score - 11) / 2;
}

int getAbilityModifier(const Character& character, AbilityScore ability)
{
    int score = 10;

    switch (ability)
    {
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

    return getAbilityModifier(score);
}

int getRangedTouchAttackBonus(const Character&)
{
    return controlledRangedTouchBonus;
}

int getMeleeTouchAttackBonus(const Character&)
{
    return controlledMeleeTouchBonus;
}

int getTouchArmorClass(const Character&, int)
{
    return controlledTouchArmorClass;
}

bool isConscious(const Character& character)
{
    return character.state == STATE_ALIVE;
}

int rollDie(int sides)
{
    if (sides == 20)
    {
        saveRollCount++;
        return controlledSaveRoll;
    }

    return 1;
}

int rollDice(int count, int)
{
    return count;
}

int healCharacter(Character& character, int healing)
{
    if (healing <= 0 ||
        character.health.currentHP >= character.health.maxHP)
    {
        return 0;
    }

    int missing = character.health.maxHP - character.health.currentHP;
    int restored = healing < missing ? healing : missing;
    character.health.currentHP += restored;
    return restored;
}

int getEntityGridDistance(const Entity&, const Entity&)
{
    return controlledDistance;
}

bool hasLineOfSightBetweenFootprintsAt(
    const Entity&,
    int,
    int,
    const Entity&)
{
    return controlledLineOfSight;
}

int getEntityGridDistanceToTile(const Entity&, int, int)
{
    return controlledDistance;
}

bool hasLineOfSightFromFootprintAt(
    const Entity&,
    int,
    int,
    int targetX,
    int targetY)
{
    return controlledLineOfSight &&
           (targetX != controlledBlockedLOSX ||
            targetY != controlledBlockedLOSY);
}

bool hasLineOfSight(int, int, int targetX, int targetY, bool)
{
    return controlledLineOfSight &&
           (targetX != controlledBlockedLOSX || targetY != controlledBlockedLOSY);
}

int getActiveMapWidth()
{
    return 10;
}

int getActiveMapHeight()
{
    return 10;
}

bool isInsideActiveMap(int x, int y)
{
    return x >= 0 && x < getActiveMapWidth() &&
           y >= 0 && y < getActiveMapHeight();
}

TileType getActiveMapTile(int x, int y)
{
    return isInsideActiveMap(x, y) ? TILE_FLOOR : TILE_WALL;
}

bool isBaseTerrainDifficultAt(int x, int y)
{
    return isInsideActiveMap(x, y) &&
           controlledBaseTerrainDifficult;
}

Entity* getActiveMapEntities(uint8_t& entityCount)
{
    entityCount = activeTestEntityCount;
    return activeTestEntityCount > 0 ? activeTestEntities : nullptr;
}

bool isBertramRiddleman(const Entity& entity)
{
    return entity.active && entity.type == ENTITY_NPC &&
        entity.npcID == NPC_BERTRAM_RIDDLEMAN;
}

uint8_t getEntityTileWidth(const Entity& entity)
{
    return entity.monsterID == MONSTER_GIANT_SPIDER ||
           entity.monsterID == MONSTER_GIANT_SPIDER_QUEEN ? 2 : 1;
}

uint8_t getEntityTileHeight(const Entity& entity)
{
    return getEntityTileWidth(entity);
}

bool entityOccupiesTile(const Entity& entity, int tileX, int tileY)
{
    return tileX >= entity.x &&
           tileX < entity.x + getEntityTileWidth(entity) &&
           tileY >= entity.y &&
           tileY < entity.y + getEntityTileHeight(entity);
}

void markTileDirty(int, int)
{
    dirtyTileMarkCount++;

    if (dirtyTileCount < MAX_DIRTY_TILES)
        dirtyTileCount++;
}

void markEntityFootprintDirty(const Entity&)
{
    dirtyTileMarkCount++;
}

int getEffectiveSpeed(const Character& character)
{
    return character.speed;
}

CombatDamageResult applyCombatDamage(
    Entity& target,
    int damage,
    DamageType damageType,
    bool)
{
    CombatDamageResult result;

    if (damage <= 0 || !target.active ||
        target.character.state != STATE_ALIVE)
    {
        return result;
    }

    damageApplicationCount++;
    lastDamageType = damageType;
    target.character.health.currentHP -= damage;
    updateConditionsAfterDamage(target.character, damage);
    result.applied = true;
    result.damageApplied = damage;

    if (target.character.health.currentHP <= 0)
    {
        target.character.health.currentHP = 0;
        target.character.state = STATE_DEAD;
        result.defeated = true;
    }

    return result;
}

int getMaxHP(const Character& character)
{
    return character.health.maxHP;
}

#include "../../src/characters/abilities.cpp"
#include "../../src/characters/combat_rules.cpp"
#include "../../src/data/progression.cpp"

int getFortitudeSave(const Character& character)
{
    return getBaseSave(
               character.characterClass,
               SAVE_FORTITUDE,
               character.level) +
           getAbilityModifier(character, ABILITY_CONSTITUTION);
}

int getReflexSave(const Character& character)
{
    return getBaseSave(
               character.characterClass,
               SAVE_REFLEX,
               character.level) +
           getAbilityModifier(character, ABILITY_DEXTERITY);
}

int getWillSave(const Character& character)
{
    return getBaseSave(
               character.characterClass,
               SAVE_WILL,
               character.level) +
           getAbilityModifier(character, ABILITY_WISDOM);
}

bool isCharacterInBeholderAntimagic(const Character&) { return false; }
bool isEntityInBeholderAntimagic(const Entity&) { return false; }
const Monster* getMonster(MonsterID) { return nullptr; }

#include "../../src/characters/conditions.cpp"
#include "../../src/data/entitytraits.cpp"
#include "../../src/dungeon/abilityresolver.cpp"
#include "../../src/map/mapeffects.cpp"
#include "../../src/map/movement.cpp"

// The isolated spell fixture controls distance and LOS and has flat ground.
// Elevation, flight and Bull Rush use the real runtime in the native tests.
int getCombatDistanceTiles(const Entity& attacker, const Entity& target)
{ return getEntityGridDistance(attacker, target); }
int getCombatDistanceToTile(const Entity& attacker, int x, int y)
{ return getEntityGridDistanceToTile(attacker, x, y); }
int getElevationAttackModifier(const Entity&, const Entity&) { return 0; }
int getElevationLedgeCover(const Entity&, const Entity&) { return 0; }
bool canCombatMeleeReach(const Entity& attacker, const Entity& target, int reach)
{
    const int distance = getCombatDistanceTiles(attacker, target);
    return distance >= 1 && distance <= reach &&
        hasLineOfSightBetweenFootprintsAt(attacker, attacker.x, attacker.y, target);
}
ElevationStepPlan planEntityElevationStep(const Entity&, const RoomMap&, int, int, int, int)
{
    ElevationStepPlan plan;
    plan.valid = true;
    return plan;
}
void clearElevationTraversal(const Entity&) {}
bool hasTerrainPlank(const DungeonRoom&, int, int) { return false; }
bool isTerrainGap(const DungeonRoom&, int, int) { return false; }
bool canTraverseTerrainPlank(const DungeonRoom&, int, int, int, int) { return false; }
bool canNaturallyClimb(const Entity&) { return false; }
bool canBeginFlight(const Entity&) { return false; }
bool isAirborne(const Entity&) { return false; }
uint8_t planFlightStep(const Entity&, const RoomMap&, int, int, int, int, uint8_t&)
{ return 0; }
bool canBullRush(const Entity&, const Entity&) { return false; }
BullRushResult resolveBullRush(Entity&, Entity&, int) { return BullRushResult{}; }
MultiplayerSession multiplayerSession;
bool MultiplayerSession::isHost() const { return false; }
bool isMultiplayerExplorationActive() { return false; }
void noticeNearbySecret(Dungeon&, Entity&) {}

static void initializeEntity(
    Entity& entity,
    EntityType type,
    Team team,
    int hitPoints = 20)
{
    entity = Entity{};
    entity.active = true;
    entity.type = type;
    entity.character.team = team;
    entity.character.state = STATE_ALIVE;
    entity.character.creatureType = type == ENTITY_PLAYER
        ? CREATURE_PLAYER
        : CREATURE_GOBLIN;
    entity.character.level = 1;
    entity.character.abilities = {10, 10, 10, 10, 10, 10};
    entity.character.health.currentHP = hitPoints;
    entity.character.health.maxHP = hitPoints;
    entity.character.magic.currentMP = 10;
    entity.character.magic.maxMP = 10;
}

static void resetResolverControls()
{
    clearMapEffects();
    controlledDistance = 1;
    controlledLineOfSight = true;
    controlledBlockedLOSX = -1;
    controlledBlockedLOSY = -1;
    controlledSaveRoll = 10;
    controlledRangedTouchBonus = 0;
    controlledMeleeTouchBonus = 0;
    controlledTouchArmorClass = 10;
    damageApplicationCount = 0;
    lastDamageType = DAMAGE_NONE;
    saveRollCount = 0;
    dirtyTileMarkCount = 0;
    dirtyTileCount = 0;
    backgroundNeedsRedraw = false;
    redrawType = REDRAW_NONE;
    needsRedraw = false;
    controlledBaseTerrainDifficult = false;
    activeTestEntityCount = 0;
}

void test_wizard_magic_initialization_learns_magic_missile()
{
    Character wizard = {};
    wizard.characterClass = CLASS_WIZARD;
    wizard.level = 1;

    initializeCharacterMagic(wizard);

    TEST_ASSERT_TRUE(wizard.magic.arcaneCaster);
    TEST_ASSERT_FALSE(wizard.magic.divineCaster);
    TEST_ASSERT_EQUAL_INT(6, wizard.magic.maxMP);
    TEST_ASSERT_EQUAL_INT(6, wizard.magic.currentMP);
    TEST_ASSERT_EQUAL_UINT8(4, wizard.magic.knownAbilityCount);
    TEST_ASSERT_EQUAL(
        ABILITY_MAGIC_MISSILE, wizard.magic.knownAbilities[0]);
    TEST_ASSERT_TRUE(knowsAbility(wizard, ABILITY_SLEEP));
    TEST_ASSERT_TRUE(knowsAbility(wizard, ABILITY_GREASE));
    TEST_ASSERT_TRUE(knowsAbility(wizard, ABILITY_COLOR_SPRAY));

    const Ability* magicMissile = getAbility(ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_NOT_NULL(magicMissile);
    TEST_ASSERT_EQUAL(TARGET_ENEMY, magicMissile->target);
    TEST_ASSERT_EQUAL(DELIVERY_TARGET, magicMissile->delivery);
    TEST_ASSERT_EQUAL_UINT8(6, magicMissile->rangeTiles);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_MAGIC_MISSILE));
}

void test_magic_missile_success_uses_cost_action_and_damage()
{
    resetResolverControls();
    Entity wizard;
    Entity monster;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);

    AbilityResolution result = resolveAbility(
        wizard, &monster, ABILITY_MAGIC_MISSILE);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL(
        SAVE_RESULT_NOT_REQUIRED, result.savingThrow.result);
    TEST_ASSERT_EQUAL_INT(5, result.damage);
    TEST_ASSERT_EQUAL_INT(15, monster.character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(8, wizard.character.magic.currentMP);
    TEST_ASSERT_TRUE(wizard.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(1, damageApplicationCount);
}

void test_wizard_supported_spell_filter_exposes_current_spells()
{
    Character wizard = {};
    wizard.characterClass = CLASS_WIZARD;
    wizard.level = 7;
    initializeCharacterMagic(wizard);

    uint8_t supportedCount = 0;

    for (uint8_t i = 0; i < wizard.magic.knownAbilityCount; i++)
    {
        if (isAbilitySupported(wizard.magic.knownAbilities[i]))
            supportedCount++;
    }

    TEST_ASSERT_EQUAL_UINT8(13, wizard.magic.knownAbilityCount);
    TEST_ASSERT_EQUAL_UINT8(5, supportedCount);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_MAGIC_MISSILE));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_SLEEP));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_GREASE));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_COLOR_SPRAY));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_WEB));
    TEST_ASSERT_FALSE(isAbilitySupported(ABILITY_FIREBALL));
    TEST_ASSERT_FALSE(isAbilitySupported(ABILITY_ICE_STORM));
}

void test_sleep_metadata_save_dc_and_will_bonus()
{
    resetResolverControls();
    const Ability* sleep = getAbility(ABILITY_SLEEP);
    const Ability* grease = getAbility(ABILITY_GREASE);

    TEST_ASSERT_NOT_NULL(sleep);
    TEST_ASSERT_EQUAL_UINT8(2, sleep->mpCost);
    TEST_ASSERT_EQUAL(TARGET_ENEMY, sleep->target);
    TEST_ASSERT_EQUAL(DELIVERY_TARGET, sleep->delivery);
    TEST_ASSERT_EQUAL(DURATION_ROUNDS, sleep->duration);
    TEST_ASSERT_EQUAL_UINT8(6, sleep->rangeTiles);
    TEST_ASSERT_EQUAL(SAVE_WILL, sleep->saveType);
    TEST_ASSERT_EQUAL(
        CONDITION_SLEEPING, sleep->effects[0].conditionType);
    TEST_ASSERT_EQUAL_INT(3, sleep->effects[0].duration);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_SLEEP));
    TEST_ASSERT_NOT_NULL(grease);
    TEST_ASSERT_EQUAL(TARGET_AREA, grease->target);
    TEST_ASSERT_EQUAL(DELIVERY_AREA, grease->delivery);
    TEST_ASSERT_EQUAL(DURATION_ROUNDS, grease->duration);
    TEST_ASSERT_EQUAL_UINT8(6, grease->rangeTiles);
    TEST_ASSERT_EQUAL(SAVE_REFLEX, grease->saveType);
    TEST_ASSERT_EQUAL_UINT8(1, grease->areaRadiusTiles);
    TEST_ASSERT_EQUAL(MAP_EFFECT_GREASE, grease->mapEffectType);
    TEST_ASSERT_EQUAL_UINT8(3, grease->mapEffectDurationRounds);
    TEST_ASSERT_EQUAL(
        CONDITION_PRONE, grease->effects[0].conditionType);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_GREASE));

    Entity wizard;
    Entity target;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_MONSTER, TEAM_MONSTER);
    wizard.character.abilities.intelligence = 18;
    target.character.characterClass = CLASS_WIZARD;
    target.character.level = 3;
    target.character.abilities.wisdom = 14;
    controlledSaveRoll = 9;

    AbilitySavingThrow savingThrow = resolveAbilitySavingThrow(
        wizard, target, *sleep);

    TEST_ASSERT_EQUAL_INT(15, getAbilitySaveDC(wizard, *sleep));
    TEST_ASSERT_EQUAL_INT(5, getAbilitySaveBonus(
        target.character, SAVE_WILL));
    TEST_ASSERT_EQUAL_INT(9, savingThrow.roll);
    TEST_ASSERT_EQUAL_INT(5, savingThrow.bonus);
    TEST_ASSERT_EQUAL_INT(14, savingThrow.total);
    TEST_ASSERT_EQUAL_INT(15, savingThrow.dc);
    TEST_ASSERT_EQUAL(SAVE_RESULT_FAILURE, savingThrow.result);
}

void test_failed_sleep_save_applies_condition_and_spends_cast()
{
    resetResolverControls();
    Entity wizard;
    Entity monster;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    wizard.character.abilities.intelligence = 18;
    controlledSaveRoll = 1;

    AbilityResolution result = resolveAbility(
        wizard, &monster, ABILITY_SLEEP);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL(SAVE_RESULT_FAILURE, result.savingThrow.result);
    TEST_ASSERT_EQUAL(CONDITION_SLEEPING, result.conditionApplied);
    TEST_ASSERT_EQUAL_INT(3, result.conditionDuration);
    TEST_ASSERT_TRUE(hasCondition(
        monster.character, CONDITION_SLEEPING));
    TEST_ASSERT_EQUAL_INT(
        3,
        getCondition(
            monster.character,
            CONDITION_SLEEPING)->roundsRemaining);
    TEST_ASSERT_EQUAL_INT(
        0,
        getCondition(
            monster.character,
            CONDITION_SLEEPING)->value);
    TEST_ASSERT_EQUAL_INT(8, wizard.character.magic.currentMP);
    TEST_ASSERT_TRUE(wizard.turn.standardActionUsed);
}

void test_successful_sleep_save_resists_but_spends_cast()
{
    resetResolverControls();
    Entity wizard;
    Entity monster;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    wizard.character.abilities.intelligence = 18;
    controlledSaveRoll = 20;

    AbilityResolution result = resolveAbility(
        wizard, &monster, ABILITY_SLEEP);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL(SAVE_RESULT_SUCCESS, result.savingThrow.result);
    TEST_ASSERT_EQUAL(CONDITION_NONE, result.conditionApplied);
    TEST_ASSERT_FALSE(hasCondition(
        monster.character, CONDITION_SLEEPING));
    TEST_ASSERT_EQUAL_INT(8, wizard.character.magic.currentMP);
    TEST_ASSERT_TRUE(wizard.turn.standardActionUsed);
}

void test_invalid_and_undead_sleep_targets_spend_nothing()
{
    resetResolverControls();
    Entity wizard;
    Entity target;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_PLAYER, TEAM_PLAYER);

    AbilityResolution friendly = resolveAbility(
        wizard, &target, ABILITY_SLEEP);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_INVALID_TARGET, friendly.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);

    target.character.team = TEAM_MONSTER;
    target.character.creatureType = CREATURE_ZOMBIE;
    AbilityResolution undead = resolveAbility(
        wizard, &target, ABILITY_SLEEP);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_TARGET_IMMUNE, undead.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
    TEST_ASSERT_FALSE(hasCondition(
        target.character, CONDITION_SLEEPING));
}

void test_condition_capacity_failure_does_not_spend_cast()
{
    resetResolverControls();
    Entity wizard;
    Entity monster;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    controlledSaveRoll = 1;

    for (int rawType = CONDITION_NONE + 1;
         rawType < CONDITION_MAX &&
         monster.character.conditions.count <
             MAX_CONDITIONS_PER_CHARACTER;
         rawType++)
    {
        ConditionType type = static_cast<ConditionType>(rawType);
        if (type != CONDITION_SLEEPING)
        {
            TEST_ASSERT_TRUE(addCondition(
                monster.character, type, 0, 2));
        }
    }

    AbilityResolution result = resolveAbility(
        wizard, &monster, ABILITY_SLEEP);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_CONDITION_LIMIT, result.result);
    TEST_ASSERT_EQUAL_UINT8(
        MAX_CONDITIONS_PER_CHARACTER,
        monster.character.conditions.count);
    TEST_ASSERT_FALSE(hasCondition(
        monster.character, CONDITION_SLEEPING));
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
}

void test_actual_damage_wakes_sleeping_target()
{
    resetResolverControls();
    Entity wizard;
    Entity monster;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    TEST_ASSERT_TRUE(addCondition(
        monster.character, CONDITION_SLEEPING, 0, 3));
    TEST_ASSERT_TRUE(addCondition(
        monster.character, CONDITION_BLESSED, 1, 3));

    AbilityResolution result = resolveAbility(
        wizard, &monster, ABILITY_MAGIC_MISSILE);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_FALSE(hasCondition(
        monster.character, CONDITION_SLEEPING));
    TEST_ASSERT_TRUE(hasCondition(
        monster.character, CONDITION_BLESSED));
}

void test_monster_sleep_uses_the_same_save_condition_resolver()
{
    resetResolverControls();
    Entity monsterCaster;
    Entity player;
    initializeEntity(monsterCaster, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(player, ENTITY_PLAYER, TEAM_PLAYER);
    monsterCaster.character.abilities.intelligence = 18;
    monsterCaster.character.magic.currentMP = 2;
    monsterCaster.character.magic.maxMP = 2;
    controlledSaveRoll = 1;

    AbilityResolution result = resolveAbility(
        monsterCaster, &player, ABILITY_SLEEP);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL(SAVE_RESULT_FAILURE, result.savingThrow.result);
    TEST_ASSERT_TRUE(hasCondition(
        player.character, CONDITION_SLEEPING));
    TEST_ASSERT_EQUAL_INT(0, monsterCaster.character.magic.currentMP);
    TEST_ASSERT_TRUE(monsterCaster.turn.standardActionUsed);
}

void test_sleeping_caster_is_rejected_by_generic_action_validation()
{
    resetResolverControls();
    Entity sleepingCaster;
    Entity target;
    initializeEntity(
        sleepingCaster, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(target, ENTITY_PLAYER, TEAM_PLAYER);
    TEST_ASSERT_TRUE(addCondition(
        sleepingCaster.character, CONDITION_SLEEPING, 0, 3));

    const int originalMP = sleepingCaster.character.magic.currentMP;
    const int originalHP = target.character.health.currentHP;
    AbilityResolution result = resolveAbility(
        sleepingCaster, &target, ABILITY_MAGIC_MISSILE);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_INVALID_CASTER, result.result);
    TEST_ASSERT_EQUAL_INT(
        originalMP, sleepingCaster.character.magic.currentMP);
    TEST_ASSERT_EQUAL_INT(originalHP, target.character.health.currentHP);
    TEST_ASSERT_FALSE(sleepingCaster.turn.standardActionUsed);
}

void test_failed_casts_do_not_mutate_state()
{
    Entity wizard;
    Entity monster;

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    wizard.character.magic.currentMP = 1;

    AbilityResolution noMP = resolveAbility(
        wizard, &monster, ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_NOT_ENOUGH_MP, noMP.result);
    TEST_ASSERT_EQUAL_INT(20, monster.character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(1, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(0, damageApplicationCount);

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    controlledDistance = 7;

    AbilityResolution outOfRange = resolveAbility(
        wizard, &monster, ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_OUT_OF_RANGE, outOfRange.result);
    TEST_ASSERT_EQUAL_INT(20, monster.character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    controlledLineOfSight = false;

    AbilityResolution noLOS = resolveAbility(
        wizard, &monster, ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_NO_LINE_OF_SIGHT, noLOS.result);
    TEST_ASSERT_EQUAL_INT(20, monster.character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
}

void test_invalid_friendly_dead_and_used_action_targets_are_rejected()
{
    resetResolverControls();
    Entity wizard;
    Entity target;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_PLAYER, TEAM_PLAYER);

    AbilityResolution friendly = resolveAbility(
        wizard, &target, ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_INVALID_TARGET, friendly.result);
    TEST_ASSERT_EQUAL_INT(20, target.character.health.currentHP);

    target.character.team = TEAM_MONSTER;
    target.character.state = STATE_DEAD;
    AbilityResolution dead = resolveAbility(
        wizard, &target, ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_INVALID_TARGET, dead.result);

    target.character.state = STATE_ALIVE;
    wizard.turn.standardActionUsed = true;
    AbilityResolution usedAction = resolveAbility(
        wizard, &target, ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_EQUAL(
        ABILITY_RESULT_NO_STANDARD_ACTION, usedAction.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_EQUAL_INT(20, target.character.health.currentHP);
    TEST_ASSERT_EQUAL_UINT8(0, damageApplicationCount);
}

void test_duration_effect_is_rejected_without_state_changes()
{
    resetResolverControls();
    Entity caster;
    initializeEntity(caster, ENTITY_MONSTER, TEAM_MONSTER, 10);
    caster.character.health.currentHP = 9;

    AbilityResolution result = resolveAbility(
        caster, nullptr, ABILITY_REGENERATION);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_UNSUPPORTED, result.result);
    TEST_ASSERT_EQUAL_INT(0, result.healing);
    TEST_ASSERT_EQUAL_INT(9, caster.character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(10, caster.character.magic.currentMP);
    TEST_ASSERT_FALSE(caster.turn.standardActionUsed);
}

void test_monster_magic_missile_uses_the_same_resolver()
{
    resetResolverControls();
    Entity spectator;
    Entity player;
    initializeEntity(spectator, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(player, ENTITY_PLAYER, TEAM_PLAYER);
    spectator.character.level = 4;
    spectator.character.magic.currentMP = 2;
    spectator.character.magic.maxMP = 2;

    AbilityResolution result = resolveAbility(
        spectator, &player, ABILITY_MAGIC_MISSILE);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL_INT(8, result.damage);
    TEST_ASSERT_EQUAL_INT(12, player.character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(0, spectator.character.magic.currentMP);
    TEST_ASSERT_TRUE(spectator.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(1, damageApplicationCount);
}

void test_battle_cry_definition_and_recipient_filtering()
{
    resetResolverControls();
    TEST_ASSERT_EQUAL_INT(
        ABILITY_BLADE_BARRIER + 1, ABILITY_BATTLE_CRY);
    const Ability* ability = getAbility(ABILITY_BATTLE_CRY);
    TEST_ASSERT_NOT_NULL(ability);
    TEST_ASSERT_EQUAL_STRING("Battle Cry", ability->name);
    TEST_ASSERT_EQUAL_STRING(
        "Nearby goblins gain +1 attack and damage for 2 rounds.",
        ability->description);
    TEST_ASSERT_EQUAL(ABILITY_CATEGORY_MONSTER, ability->category);
    TEST_ASSERT_EQUAL(ACTION_STANDARD, ability->action);
    TEST_ASSERT_EQUAL_UINT8(3, ability->rangeTiles);
    TEST_ASSERT_EQUAL(EFFECT_BUFF_ATTACK, ability->effects[0].effect);
    TEST_ASSERT_EQUAL(EFFECT_BUFF_DAMAGE, ability->effects[1].effect);
    TEST_ASSERT_EQUAL(
        CONDITION_BATTLE_CRY, ability->effects[0].conditionType);
    TEST_ASSERT_EQUAL_INT(2, ability->effects[0].duration);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_BATTLE_CRY));

    Entity chieftain;
    Entity goblin;
    Entity archer;
    Entity nonGoblin;
    Entity playerGoblin;
    initializeEntity(chieftain, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(goblin, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(archer, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(nonGoblin, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(playerGoblin, ENTITY_PLAYER, TEAM_PLAYER);
    chieftain.monsterID = MONSTER_GOBLIN_CHIEFTAIN;
    goblin.monsterID = MONSTER_GOBLIN_SCIMITAR;
    archer.monsterID = MONSTER_GOBLIN_ARCHER;
    nonGoblin.character.creatureType = CREATURE_SKELETON;
    playerGoblin.character.creatureType = CREATURE_GOBLIN;

    controlledDistance = 0;
    TEST_ASSERT_TRUE(isBattleCryEligibleRecipient(chieftain, chieftain));
    TEST_ASSERT_TRUE(applyBattleCryCondition(chieftain, chieftain));
    TEST_ASSERT_EQUAL_INT(
        1, getConditionAttackModifier(chieftain.character));
    TEST_ASSERT_EQUAL_INT(
        1, getConditionDamageModifier(chieftain.character));

    controlledDistance = 3;
    TEST_ASSERT_TRUE(isBattleCryEligibleRecipient(chieftain, goblin));
    TEST_ASSERT_TRUE(isBattleCryEligibleRecipient(chieftain, archer));
    TEST_ASSERT_TRUE(applyBattleCryCondition(chieftain, goblin));
    TEST_ASSERT_TRUE(applyBattleCryCondition(chieftain, archer));
    TEST_ASSERT_EQUAL_INT(1, getConditionAttackModifier(goblin.character));
    TEST_ASSERT_EQUAL_INT(1, getConditionDamageModifier(goblin.character));
    TEST_ASSERT_EQUAL_INT(1, getConditionAttackModifier(archer.character));
    TEST_ASSERT_EQUAL_INT(1, getConditionDamageModifier(archer.character));
    TEST_ASSERT_FALSE(isBattleCryEligibleRecipient(chieftain, nonGoblin));
    TEST_ASSERT_FALSE(isBattleCryEligibleRecipient(chieftain, playerGoblin));

    controlledDistance = 4;
    TEST_ASSERT_FALSE(isBattleCryEligibleRecipient(chieftain, goblin));
    controlledDistance = 3;
    goblin.character.state = STATE_DEAD;
    TEST_ASSERT_FALSE(isBattleCryEligibleRecipient(chieftain, goblin));
}

void test_battle_cry_once_per_combat_policy_is_ability_driven()
{
    Entity chieftain;
    initializeEntity(chieftain, ENTITY_MONSTER, TEAM_MONSTER);
    Monster chieftainDefinition = {};
    chieftainDefinition.specialAbilities[0] = ABILITY_BATTLE_CRY;
    chieftain.monster = &chieftainDefinition;

    TEST_ASSERT_TRUE(shouldUseBattleCry(chieftain, true));
    chieftain.turn.oncePerCombatAbilityUsed = true;
    TEST_ASSERT_FALSE(shouldUseBattleCry(chieftain, true));
    chieftain.turn.oncePerCombatAbilityUsed = false;
    chieftain.turn.standardActionUsed = true;
    TEST_ASSERT_FALSE(shouldUseBattleCry(chieftain, true));

    chieftain.turn.standardActionUsed = false;
    chieftainDefinition.specialAbilities[0] = ABILITY_MELEE_ATTACK;
    TEST_ASSERT_FALSE(shouldUseBattleCry(chieftain, true));
}

void test_battle_cry_weapon_modifier_does_not_increase_spell_damage()
{
    resetResolverControls();
    Entity caster;
    Entity player;
    initializeEntity(caster, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(player, ENTITY_PLAYER, TEAM_PLAYER);
    caster.character.level = 4;
    caster.character.magic.currentMP = 2;
    caster.character.magic.maxMP = 2;
    TEST_ASSERT_TRUE(applyBattleCryCondition(caster, caster));
    TEST_ASSERT_EQUAL_INT(1, getConditionDamageModifier(caster.character));

    AbilityResolution result = resolveAbility(
        caster, &player, ABILITY_MAGIC_MISSILE);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL_INT(8, result.damage);
    TEST_ASSERT_EQUAL_INT(12, player.character.health.currentHP);
}

void test_monster_spell_policy_skips_redundant_control_effects()
{
    const Ability* bane = getAbility(ABILITY_BANE);
    const Ability* ray = getAbility(ABILITY_RAY_OF_ENFEEBLEMENT);
    const Ability* missile = getAbility(ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_NOT_NULL(bane);
    TEST_ASSERT_NOT_NULL(ray);
    TEST_ASSERT_NOT_NULL(missile);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_BANE));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_RAY_OF_ENFEEBLEMENT));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_MAGIC_MISSILE));

    Character target = {};
    target.state = STATE_ALIVE;
    TEST_ASSERT_FALSE(isMonsterControlAbilityRedundant(*bane, target));
    TEST_ASSERT_FALSE(isMonsterControlAbilityRedundant(*ray, target));
    TEST_ASSERT_FALSE(isMonsterControlAbilityRedundant(*missile, target));

    target.conditions.count = 1;
    target.conditions.conditions[0].type = CONDITION_BANE;
    TEST_ASSERT_TRUE(isMonsterControlAbilityRedundant(*bane, target));
    TEST_ASSERT_FALSE(isMonsterControlAbilityRedundant(*ray, target));

    target.conditions.conditions[0].type = CONDITION_PARALYZED;
    TEST_ASSERT_TRUE(isMonsterControlAbilityRedundant(*bane, target));
    TEST_ASSERT_TRUE(isMonsterControlAbilityRedundant(*ray, target));
    TEST_ASSERT_FALSE(isMonsterControlAbilityRedundant(*missile, target));
}

void test_control_map_effect_policy_rejects_overlap()
{
    TEST_ASSERT_TRUE(shouldPlaceControlMapEffectAtTarget(false));
    TEST_ASSERT_FALSE(shouldPlaceControlMapEffectAtTarget(true));
}

void test_exhausted_monster_spell_validation_is_transactional()
{
    resetResolverControls();
    Entity caster;
    Entity player;
    initializeEntity(caster, ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(player, ENTITY_PLAYER, TEAM_PLAYER);
    caster.character.level = 4;
    caster.character.magic.currentMP = 0;
    caster.character.magic.maxMP = 6;
    const int startingHP = player.character.health.currentHP;

    TEST_ASSERT_EQUAL(
        ABILITY_RESULT_NOT_ENOUGH_MP,
        validateAbility(caster, &player, ABILITY_MAGIC_MISSILE));
    TEST_ASSERT_EQUAL_INT(startingHP, player.character.health.currentHP);
    TEST_ASSERT_EQUAL_INT(0, caster.character.magic.currentMP);
    TEST_ASSERT_FALSE(caster.turn.standardActionUsed);
}

void test_grease_cast_creates_area_and_trips_initial_occupant()
{
    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& wizard = activeTestEntities[0];
    Entity& monster = activeTestEntities[1];
    wizard.x = 0;
    wizard.y = 0;
    monster.x = 3;
    monster.y = 3;
    wizard.character.abilities.intelligence = 18;
    controlledSaveRoll = 1;

    AbilityResolution result = resolveAbilityAt(
        wizard, 3, 3, ABILITY_GREASE);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_TRUE(result.mapEffectCreated);
    TEST_ASSERT_EQUAL_UINT8(1, result.targetsAffected);
    TEST_ASSERT_EQUAL_UINT8(0, result.targetsResisted);
    TEST_ASSERT_TRUE(hasCondition(
        monster.character, CONDITION_PRONE));
    TEST_ASSERT_EQUAL_INT(8, wizard.character.magic.currentMP);
    TEST_ASSERT_TRUE(wizard.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_GREASE, 2, 2));
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_GREASE, 4, 4));
    TEST_ASSERT_FALSE(hasMapEffectAt(MAP_EFFECT_GREASE, 5, 5));
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(monster, 3, 3));
    TEST_ASSERT_GREATER_THAN_UINT8(0, dirtyTileMarkCount);
}

void test_grease_successful_reflex_save_resists_but_spends_cast()
{
    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& wizard = activeTestEntities[0];
    Entity& monster = activeTestEntities[1];
    wizard.x = 0;
    wizard.y = 0;
    monster.x = 3;
    monster.y = 3;
    controlledSaveRoll = 20;

    AbilityResolution result = resolveAbilityAt(
        wizard, 3, 3, ABILITY_GREASE);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL_UINT8(0, result.targetsAffected);
    TEST_ASSERT_EQUAL_UINT8(1, result.targetsResisted);
    TEST_ASSERT_FALSE(hasCondition(
        monster.character, CONDITION_PRONE));
    TEST_ASSERT_EQUAL_INT(8, wizard.character.magic.currentMP);
    TEST_ASSERT_TRUE(wizard.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);
}

void test_invalid_grease_casts_are_transactional()
{
    Entity wizard;

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    controlledDistance = 7;
    AbilityResolution range = resolveAbilityAt(
        wizard, 3, 3, ABILITY_GREASE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_OUT_OF_RANGE, range.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
    TEST_ASSERT_NULL(getMapEffectAt(3, 3));

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    controlledLineOfSight = false;
    AbilityResolution los = resolveAbilityAt(
        wizard, 3, 3, ABILITY_GREASE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_NO_LINE_OF_SIGHT, los.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
    TEST_ASSERT_NULL(getMapEffectAt(3, 3));

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    MapEffect effect;
    effect.active = true;
    effect.type = MAP_EFFECT_GREASE;
    effect.roundsRemaining = 3;

    for (uint8_t i = 0; i < MAX_MAP_EFFECTS; i++)
    {
        effect.x = static_cast<int8_t>(i);
        effect.y = 8;
        TEST_ASSERT_NOT_NULL(addMapEffect(effect));
    }

    AbilityResolution capacity = resolveAbilityAt(
        wizard, 3, 3, ABILITY_GREASE);
    TEST_ASSERT_EQUAL(
        ABILITY_RESULT_MAP_EFFECT_LIMIT, capacity.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
}

void test_movement_cost_and_grease_expiration_are_shared()
{
    resetResolverControls();
    Entity player;
    Entity monster;
    initializeEntity(player, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    TEST_ASSERT_EQUAL_UINT8(1, getMovementCost(player, 5, 5));
    TEST_ASSERT_EQUAL_UINT8(1, getMovementCost(monster, 5, 5));

    controlledBaseTerrainDifficult = true;
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(player, 5, 5));
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(monster, 5, 5));
    controlledBaseTerrainDifficult = false;

    MapEffect effect;
    effect.active = true;
    effect.type = MAP_EFFECT_GREASE;
    effect.x = 5;
    effect.y = 5;
    effect.radius = 1;
    effect.roundsRemaining = 3;
    TEST_ASSERT_NOT_NULL(addMapEffect(effect));
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(player, 5, 5));
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(monster, 5, 5));

    player.turn.movementRemaining = 1;
    TEST_ASSERT_FALSE(canAffordMovementCost(player, 5, 5));
    TEST_ASSERT_EQUAL_UINT8(1, player.turn.movementRemaining);
    player.turn.movementRemaining = 2;
    TEST_ASSERT_TRUE(canAffordMovementCost(player, 5, 5));
    spendMovementCost(player, 5, 5);
    TEST_ASSERT_EQUAL_UINT8(0, player.turn.movementRemaining);

    tickMapEffects();
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(monster, 5, 5));
    tickMapEffects();
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(monster, 5, 5));
    uint8_t dirtyMarksBeforeExpiration = dirtyTileMarkCount;
    tickMapEffects();
    TEST_ASSERT_EQUAL_UINT8(1, getMovementCost(player, 5, 5));
    TEST_ASSERT_EQUAL_UINT8(1, getMovementCost(monster, 5, 5));
    TEST_ASSERT_GREATER_THAN_UINT8(
        dirtyMarksBeforeExpiration, dirtyTileMarkCount);
}

void test_entering_grease_saves_once_and_prone_stands_without_moving()
{
    resetResolverControls();
    Entity monster;
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    monster.x = 5;
    monster.y = 5;
    monster.turn.movementRemaining = 3;
    controlledSaveRoll = 1;
    TEST_ASSERT_TRUE(addCondition(
        monster.character, CONDITION_BLESSED, 1, 3));

    MapEffect effect;
    effect.active = true;
    effect.type = MAP_EFFECT_GREASE;
    effect.x = 5;
    effect.y = 5;
    effect.radius = 1;
    effect.roundsRemaining = 3;
    effect.saveType = SAVE_REFLEX;
    effect.saveDC = 20;
    effect.conditionType = CONDITION_PRONE;
    TEST_ASSERT_NOT_NULL(addMapEffect(effect));

    TEST_ASSERT_EQUAL(
        CONDITION_PRONE, handleEnteredTile(monster, 5, 5));
    TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);
    TEST_ASSERT_TRUE(hasCondition(
        monster.character, CONDITION_PRONE));
    TEST_ASSERT_TRUE(hasCondition(
        monster.character, CONDITION_BLESSED));

    // Terrain queries and a round tick while stationary do not invoke the
    // movement-entry hook again.
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(monster, 5, 5));
    TEST_ASSERT_NOT_NULL(getMapEffectAt(5, 5));
    tickMapEffects();
    TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);

    uint8_t oldX = monster.x;
    uint8_t oldY = monster.y;
    TEST_ASSERT_EQUAL(
        STAND_COMPLETED, tryStandForMovement(monster, true));
    TEST_ASSERT_FALSE(hasCondition(
        monster.character, CONDITION_PRONE));
    TEST_ASSERT_TRUE(hasCondition(
        monster.character, CONDITION_BLESSED));
    TEST_ASSERT_EQUAL_UINT8(0, monster.turn.movementRemaining);
    TEST_ASSERT_TRUE(monster.turn.moveActionUsed);
    TEST_ASSERT_FALSE(monster.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(oldX, monster.x);
    TEST_ASSERT_EQUAL_UINT8(oldY, monster.y);

    TEST_ASSERT_TRUE(addCondition(
        monster.character, CONDITION_PRONE, 0, 0));
    monster.turn.moveActionUsed = true;
    monster.turn.movementRemaining = 3;
    TEST_ASSERT_EQUAL(
        STAND_NO_MOVEMENT, tryStandForMovement(monster, true));
    TEST_ASSERT_TRUE(hasCondition(monster.character, CONDITION_PRONE));

    monster.turn.moveActionUsed = false;
    TEST_ASSERT_EQUAL(
        STAND_COMPLETED, tryStandForMovement(monster, false));
    TEST_ASSERT_FALSE(hasCondition(monster.character, CONDITION_PRONE));
    TEST_ASSERT_FALSE(monster.turn.moveActionUsed);
    TEST_ASSERT_EQUAL_UINT8(3, monster.turn.movementRemaining);
}

void test_web_is_combat_duration_and_traps_non_spiders_on_failed_reflex()
{
    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& wizard = activeTestEntities[0];
    Entity& monster = activeTestEntities[1];
    wizard.x = 0;
    wizard.y = 0;
    monster.x = 3;
    monster.y = 3;
    monster.turn.movementRemaining = 6;
    controlledSaveRoll = 1;

    const Ability* web = getAbility(ABILITY_WEB);
    TEST_ASSERT_NOT_NULL(web);
    TEST_ASSERT_EQUAL_UINT8(2, web->level);
    TEST_ASSERT_EQUAL(MAP_EFFECT_WEB, web->mapEffectType);
    TEST_ASSERT_EQUAL_UINT8(1, web->areaRadiusTiles);
    TEST_ASSERT_EQUAL(CONDITION_GRAPPLED, web->effects[0].conditionType);

    AbilityResolution result = resolveAbilityAt(
        wizard, 3, 3, ABILITY_WEB);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_WEB, 2, 2));
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_WEB, 4, 4));
    TEST_ASSERT_TRUE(hasCondition(monster.character, CONDITION_GRAPPLED));
    TEST_ASSERT_EQUAL_UINT8(0, monster.turn.movementRemaining);
    TEST_ASSERT_EQUAL_UINT8(0, getMovementCost(monster, 3, 3));

    tickMapEffects();
    tickMapEffects();
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_WEB, 3, 3));
    clearMapEffects();
    TEST_ASSERT_FALSE(hasMapEffectAt(MAP_EFFECT_WEB, 3, 3));
    TEST_ASSERT_FALSE(hasCondition(monster.character, CONDITION_GRAPPLED));
}

void test_spider_ignores_web_and_successful_entry_save_allows_movement()
{
    resetResolverControls();
    MapEffect effect;
    effect.active = true;
    effect.type = MAP_EFFECT_WEB;
    effect.sourceAbility = ABILITY_WEB;
    effect.x = 5;
    effect.y = 5;
    effect.radius = 1;
    effect.expiresWithCombat = true;
    effect.saveType = SAVE_REFLEX;
    effect.saveDC = 20;
    effect.conditionType = CONDITION_GRAPPLED;
    TEST_ASSERT_NOT_NULL(addMapEffect(effect));

    Entity spider;
    initializeEntity(spider, ENTITY_MONSTER, TEAM_MONSTER);
    spider.monsterID = MONSTER_GIANT_SPIDER;
    spider.x = 5;
    spider.y = 5;
    TEST_ASSERT_EQUAL(CONDITION_NONE, handleEnteredTile(spider, 5, 5));
    TEST_ASSERT_FALSE(hasCondition(spider.character, CONDITION_GRAPPLED));
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);

    Entity queen;
    initializeEntity(queen, ENTITY_MONSTER, TEAM_MONSTER);
    queen.monsterID = MONSTER_GIANT_SPIDER_QUEEN;
    queen.x = 5;
    queen.y = 5;
    TEST_ASSERT_EQUAL(CONDITION_NONE, handleEnteredTile(queen, 5, 5));
    TEST_ASSERT_FALSE(hasCondition(queen.character, CONDITION_GRAPPLED));
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);

    Entity creature;
    initializeEntity(creature, ENTITY_MONSTER, TEAM_MONSTER);
    creature.x = 5;
    creature.y = 5;
    controlledSaveRoll = 20;
    TEST_ASSERT_EQUAL(CONDITION_NONE, handleEnteredTile(creature, 5, 5));
    TEST_ASSERT_FALSE(hasCondition(creature.character, CONDITION_GRAPPLED));
    TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);
    TEST_ASSERT_EQUAL_UINT8(2, getMovementCost(creature, 5, 5));
}

void test_monster_web_dc_is_definition_derived_and_captured()
{
    resetResolverControls();
    Monster normal{};
    normal.hitDice = 2;
    normal.abilitySaveDCBonus = 0;
    Monster queen{};
    queen.hitDice = 5;
    queen.abilitySaveDCBonus = 1;

    Entity caster;
    initializeEntity(caster, ENTITY_MONSTER, TEAM_MONSTER);
    caster.character.abilities.constitution = 12;
    caster.monster = &normal;
    TEST_ASSERT_EQUAL_INT(12,
        getMonsterAbilitySaveDC(caster, ABILITY_WEB));

    caster.character.abilities.constitution = 16;
    caster.monster = &queen;
    TEST_ASSERT_EQUAL_INT(16,
        getMonsterAbilitySaveDC(caster, ABILITY_WEB));
    TEST_ASSERT_EQUAL_INT(4,
        getMonsterAbilitySaveDC(caster, ABILITY_WEB) - 12);

    activeTestEntityCount = 2;
    activeTestEntities[0] = caster;
    activeTestEntities[0].x = 0;
    activeTestEntities[0].y = 0;
    activeTestEntities[1] = Entity{};
    initializeEntity(activeTestEntities[1], ENTITY_PLAYER, TEAM_PLAYER);
    activeTestEntities[1].x = 3;
    activeTestEntities[1].y = 3;
    controlledSaveRoll = 1;
    AbilityResolution result = resolveAbilityAt(
        activeTestEntities[0], 3, 3, ABILITY_WEB);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    const MapEffect* created = getMapEffectAt(3, 3);
    TEST_ASSERT_NOT_NULL(created);
    TEST_ASSERT_EQUAL_INT(16, created->saveDC);
    TEST_ASSERT_TRUE(hasCondition(
        activeTestEntities[1].character, CONDITION_GRAPPLED));
}

void test_web_cover_counts_only_tiles_on_the_attack_line()
{
    resetResolverControls();
    Entity attacker;
    Entity target;
    initializeEntity(attacker, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_MONSTER, TEAM_MONSTER);
    attacker.x = 0; attacker.y = 2;
    target.x = 2; target.y = 2;

    MapEffect web;
    web.active = true;
    web.type = MAP_EFFECT_WEB;
    web.x = 1; web.y = 2;
    web.expiresWithCombat = true;
    web.tileCount = 1;
    web.tiles[0].x = 1; web.tiles[0].y = 2;
    TEST_ASSERT_NOT_NULL(addMapEffect(web));
    TEST_ASSERT_EQUAL(COVER_PARTIAL, getCoverBetween(attacker, target));
    TEST_ASSERT_EQUAL_INT(4, getCoverArmorClassBonus(COVER_PARTIAL));
    TEST_ASSERT_EQUAL_INT(2,
        getCoverSavingThrowBonus(COVER_PARTIAL, SAVE_REFLEX));
    TEST_ASSERT_EQUAL_INT(0,
        getCoverSavingThrowBonus(COVER_PARTIAL, SAVE_FORTITUDE));
    TEST_ASSERT_EQUAL_INT(0,
        getCoverSavingThrowBonus(COVER_PARTIAL, SAVE_WILL));

    clearMapEffects();
    target.x = 5;
    web.tileCount = 4;
    for (uint8_t i = 0; i < 4; i++)
    {
        web.tiles[i].x = i + 1;
        web.tiles[i].y = 2;
    }
    TEST_ASSERT_NOT_NULL(addMapEffect(web));
    TEST_ASSERT_EQUAL(COVER_TOTAL, getCoverBetween(attacker, target));
    TEST_ASSERT_EQUAL(ABILITY_RESULT_NO_LINE_OF_SIGHT,
        validateAbility(attacker, &target, ABILITY_MAGIC_MISSILE));

    clearMapEffects();
    web.tileCount = 3;
    for (uint8_t i = 0; i < 3; i++)
    {
        web.tiles[i].x = i + 1;
        web.tiles[i].y = 2;
    }
    TEST_ASSERT_NOT_NULL(addMapEffect(web));
    TEST_ASSERT_EQUAL(COVER_PARTIAL, getCoverBetween(attacker, target));
    clearMapEffects();
    web.tileCount = 1;
    web.tiles[0].x = 2; web.tiles[0].y = 3;
    TEST_ASSERT_NOT_NULL(addMapEffect(web));
    TEST_ASSERT_EQUAL(COVER_NONE, getCoverBetween(attacker, target));
}

void test_burning_web_uses_typed_damage_once_and_releases_grapple()
{
    resetResolverControls();
    activeTestEntityCount = 1;
    Entity& queen = activeTestEntities[0];
    initializeEntity(queen, ENTITY_MONSTER, TEAM_MONSTER);
    queen.monsterID = MONSTER_GIANT_SPIDER_QUEEN;
    queen.x = 2; queen.y = 2;
    TEST_ASSERT_TRUE(addCondition(
        queen.character, CONDITION_GRAPPLED, 0, 0));

    MapEffect web;
    web.active = true;
    web.type = MAP_EFFECT_WEB;
    web.x = 2; web.y = 2;
    web.expiresWithCombat = true;
    web.tileCount = 4;
    web.tiles[0].x = 2; web.tiles[0].y = 2;
    web.tiles[1].x = 3; web.tiles[1].y = 2;
    web.tiles[2].x = 2; web.tiles[2].y = 3;
    web.tiles[3].x = 3; web.tiles[3].y = 3;
    TEST_ASSERT_NOT_NULL(addMapEffect(web));

    AreaFlashTile fireTiles[4] = {
        {2, 2}, {3, 2}, {2, 3}, {3, 3} };
    const WebBurnResult result = burnWebAtTiles(fireTiles, 4);
    TEST_ASSERT_EQUAL_UINT8(4, result.tilesCleared);
    TEST_ASSERT_EQUAL_UINT8(1, result.creaturesDamaged);
    TEST_ASSERT_EQUAL_UINT8(1, damageApplicationCount);
    TEST_ASSERT_EQUAL(DAMAGE_FIRE, lastDamageType);
    TEST_ASSERT_FALSE(hasMapEffectAt(MAP_EFFECT_WEB, 2, 2));
    TEST_ASSERT_FALSE(hasCondition(
        queen.character, CONDITION_GRAPPLED));
    TEST_ASSERT_GREATER_THAN_UINT8(0, dirtyTileMarkCount);
}

void test_web_escape_uses_stored_dc_and_is_not_a_free_retry_loop()
{
    resetResolverControls();
    activeTestEntityCount = 1;
    Entity& creature = activeTestEntities[0];
    initializeEntity(creature, ENTITY_MONSTER, TEAM_MONSTER);
    creature.x = 4; creature.y = 4;
    creature.character.speed = 6;
    creature.turn.movementRemaining = 0;
    creature.turn.moveActionUsed = false;
    TEST_ASSERT_TRUE(addCondition(
        creature.character, CONDITION_GRAPPLED, 0, 0));
    MapEffect web;
    web.active = true; web.type = MAP_EFFECT_WEB;
    web.x = 4; web.y = 4; web.expiresWithCombat = true;
    web.saveDC = 16;
    TEST_ASSERT_NOT_NULL(addMapEffect(web));
    TEST_ASSERT_FALSE(attemptEscapeWeb(creature, 15));
    TEST_ASSERT_TRUE(hasCondition(
        creature.character, CONDITION_GRAPPLED));
    TEST_ASSERT_EQUAL_UINT8(0, creature.turn.movementRemaining);
    TEST_ASSERT_TRUE(attemptEscapeWeb(creature, 16));
    TEST_ASSERT_FALSE(canAttemptEscapeWeb(creature));
    TEST_ASSERT_EQUAL_UINT8(6, creature.turn.movementRemaining);
}

void test_web_cooldown_is_per_monster_and_skips_three_turns()
{
    TurnState spiderA{};
    TurnState spiderB{};

    TEST_ASSERT_TRUE(canMonsterUseWeb(spiderA));
    TEST_ASSERT_TRUE(canMonsterUseWeb(spiderB));
    commitMonsterWebCooldown(spiderA);
    TEST_ASSERT_FALSE(canMonsterUseWeb(spiderA));
    TEST_ASSERT_TRUE(canMonsterUseWeb(spiderB));

    advanceMonsterWebCooldown(spiderA);
    TEST_ASSERT_EQUAL_UINT8(3, getMonsterWebCooldownTurns(spiderA));
    for (uint8_t turn = 0; turn < 3; turn++)
    {
        TEST_ASSERT_FALSE(canMonsterUseWeb(spiderA));
        advanceMonsterWebCooldown(spiderA);
    }
    TEST_ASSERT_TRUE(canMonsterUseWeb(spiderA));

    TurnState failedWeb{};
    TEST_ASSERT_TRUE(canMonsterUseWeb(failedWeb));
    TEST_ASSERT_EQUAL_UINT8(0, getMonsterWebCooldownTurns(failedWeb));
}

void test_queen_web_priority_expands_coverage_without_changing_normal_spider()
{
    TEST_ASSERT_TRUE(shouldUseWebCoverage(1, false, 9, false));
    TEST_ASSERT_FALSE(shouldUseWebCoverage(1, true, 6, false));
    TEST_ASSERT_TRUE(shouldUseWebCoverage(3, true, 6, false));
    TEST_ASSERT_FALSE(shouldUseWebCoverage(3, true, 3, false));
    TEST_ASSERT_FALSE(shouldUseWebCoverage(3, false, 9, true));
    TEST_ASSERT_FALSE(shouldUseWebCoverage(0, false, 9, false));
}

void test_color_spray_metadata_and_shared_cone_geometry()
{
    resetResolverControls();
    const Ability* colorSpray = getAbility(ABILITY_COLOR_SPRAY);

    TEST_ASSERT_NOT_NULL(colorSpray);
    TEST_ASSERT_EQUAL_UINT8(2, colorSpray->mpCost);
    TEST_ASSERT_EQUAL(TARGET_AREA, colorSpray->target);
    TEST_ASSERT_EQUAL(DELIVERY_CONE, colorSpray->delivery);
    TEST_ASSERT_EQUAL(DURATION_INSTANT, colorSpray->duration);
    TEST_ASSERT_EQUAL_UINT8(3, colorSpray->rangeTiles);
    TEST_ASSERT_EQUAL(SAVE_WILL, colorSpray->saveType);
    TEST_ASSERT_EQUAL_UINT8(2, colorSpray->effectCount);
    TEST_ASSERT_EQUAL(
        CONDITION_STUNNED, colorSpray->effects[0].conditionType);
    TEST_ASSERT_EQUAL_INT(2, colorSpray->effects[0].duration);
    TEST_ASSERT_EQUAL(
        CONDITION_BLINDED, colorSpray->effects[1].conditionType);
    TEST_ASSERT_EQUAL_INT(4, colorSpray->effects[1].duration);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_COLOR_SPRAY));
    TEST_ASSERT_TRUE(isDirectionalAbility(ABILITY_COLOR_SPRAY));

    Entity caster;
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    caster.x = 5;
    caster.y = 5;

    uint8_t northTileCount = 0;
    for (int y = 0; y < getActiveMapHeight(); y++)
    {
        for (int x = 0; x < getActiveMapWidth(); x++)
        {
            if (isTileInDirectionalAbilityArea(
                    caster, ABILITY_COLOR_SPRAY, DIR_NORTH, x, y))
            {
                northTileCount++;
            }
        }
    }

    // Length three uses rows 1, 3, and 5 tiles wide: nine tiles total.
    TEST_ASSERT_EQUAL_UINT8(9, northTileCount);
    TEST_ASSERT_TRUE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_NORTH, 5, 4));
    TEST_ASSERT_TRUE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_NORTH, 4, 3));
    TEST_ASSERT_TRUE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_NORTH, 7, 2));
    TEST_ASSERT_FALSE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_NORTH, 2, 2));
    TEST_ASSERT_FALSE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_NORTH, 5, 6));

    TEST_ASSERT_TRUE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_EAST, 6, 5));
    TEST_ASSERT_TRUE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_EAST, 8, 7));
    TEST_ASSERT_FALSE(isTileInDirectionalAbilityArea(
        caster, ABILITY_COLOR_SPRAY, DIR_EAST, 5, 4));
}

void test_color_spray_failed_saves_use_effective_hd_tiers()
{
    const uint8_t hitDice[] = { 2, 4, 5 };
    const int expectedStun[] = { 2, 1, 1 };
    const int expectedBlind[] = { 4, 2, 0 };

    for (uint8_t tier = 0; tier < 3; tier++)
    {
        resetResolverControls();
        activeTestEntityCount = 2;
        initializeEntity(
            activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
        initializeEntity(
            activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
        Entity& caster = activeTestEntities[0];
        Entity& target = activeTestEntities[1];
        Monster definition = {};
        definition.hitDice = hitDice[tier];
        target.monster = &definition;
        caster.x = 5;
        caster.y = 5;
        target.x = 5;
        target.y = 3;
        caster.character.abilities.intelligence = 18;
        controlledSaveRoll = 1;

        AbilityResolution result = resolveAbilityInDirection(
            caster, DIR_NORTH, ABILITY_COLOR_SPRAY);

        TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
        TEST_ASSERT_EQUAL(SAVE_RESULT_FAILURE, result.savingThrow.result);
        TEST_ASSERT_EQUAL_INT(15, result.savingThrow.dc);
        TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);
        TEST_ASSERT_EQUAL_UINT8(1, result.targetsAffected);
        TEST_ASSERT_EQUAL_UINT8(0, result.targetsResisted);
        TEST_ASSERT_EQUAL_UINT8(0, result.targetsImmune);
        TEST_ASSERT_EQUAL_INT(8, caster.character.magic.currentMP);
        TEST_ASSERT_TRUE(caster.turn.standardActionUsed);
        TEST_ASSERT_TRUE(hasCondition(
            target.character, CONDITION_STUNNED));
        TEST_ASSERT_EQUAL_INT(
            expectedStun[tier],
            getCondition(
                target.character,
                CONDITION_STUNNED)->roundsRemaining);

        if (expectedBlind[tier] > 0)
        {
            TEST_ASSERT_TRUE(hasCondition(
                target.character, CONDITION_BLINDED));
            TEST_ASSERT_EQUAL_INT(
                expectedBlind[tier],
                getCondition(
                    target.character,
                    CONDITION_BLINDED)->roundsRemaining);
        }
        else
        {
            TEST_ASSERT_FALSE(hasCondition(
                target.character, CONDITION_BLINDED));
        }
    }
}

void test_color_spray_save_wall_team_and_area_filters_are_shared()
{
    resetResolverControls();
    activeTestEntityCount = 3;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(
        activeTestEntities[2], ENTITY_PLAYER, TEAM_PLAYER);
    Entity& caster = activeTestEntities[0];
    Entity& enemy = activeTestEntities[1];
    Entity& ally = activeTestEntities[2];
    caster.x = 5;
    caster.y = 5;
    enemy.x = 5;
    enemy.y = 3;
    ally.x = 4;
    ally.y = 3;
    controlledSaveRoll = 20;

    AbilityResolution resisted = resolveAbilityInDirection(
        caster, DIR_NORTH, ABILITY_COLOR_SPRAY);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, resisted.result);
    TEST_ASSERT_EQUAL(SAVE_RESULT_SUCCESS, resisted.savingThrow.result);
    TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);
    TEST_ASSERT_EQUAL_UINT8(0, resisted.targetsAffected);
    TEST_ASSERT_EQUAL_UINT8(1, resisted.targetsResisted);
    TEST_ASSERT_FALSE(hasCondition(
        enemy.character, CONDITION_STUNNED));
    TEST_ASSERT_FALSE(hasCondition(
        ally.character, CONDITION_STUNNED));

    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& wallCaster = activeTestEntities[0];
    Entity& blockedEnemy = activeTestEntities[1];
    wallCaster.x = 5;
    wallCaster.y = 5;
    blockedEnemy.x = 5;
    blockedEnemy.y = 2;
    controlledBlockedLOSX = 5;
    controlledBlockedLOSY = 2;
    controlledSaveRoll = 1;

    AbilityResolution blocked = resolveAbilityInDirection(
        wallCaster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, blocked.result);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);
    TEST_ASSERT_EQUAL_UINT8(0, blocked.targetsAffected);
    TEST_ASSERT_FALSE(hasCondition(
        blockedEnemy.character, CONDITION_STUNNED));

    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& areaCaster = activeTestEntities[0];
    Entity& outsideEnemy = activeTestEntities[1];
    areaCaster.x = 5;
    areaCaster.y = 5;
    outsideEnemy.x = 2;
    outsideEnemy.y = 2;
    controlledSaveRoll = 1;

    AbilityResolution outside = resolveAbilityInDirection(
        areaCaster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, outside.result);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);
    TEST_ASSERT_EQUAL_UINT8(0, outside.targetsAffected);
}

void test_color_spray_sight_immunity_precedes_saving_throw()
{
    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& caster = activeTestEntities[0];
    Entity& sightlessTarget = activeTestEntities[1];
    Monster sightlessDefinition = {};
    sightlessDefinition.hitDice = 3;
    sightlessDefinition.sightless = true;
    sightlessTarget.monster = &sightlessDefinition;
    caster.x = 5;
    caster.y = 5;
    sightlessTarget.x = 5;
    sightlessTarget.y = 3;
    controlledSaveRoll = 1;

    TEST_ASSERT_FALSE(canSee(sightlessTarget));
    AbilityResolution sightless = resolveAbilityInDirection(
        caster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, sightless.result);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);
    TEST_ASSERT_EQUAL_UINT8(1, sightless.targetsImmune);
    TEST_ASSERT_FALSE(hasCondition(
        sightlessTarget.character, CONDITION_STUNNED));

    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& secondCaster = activeTestEntities[0];
    Entity& blindTarget = activeTestEntities[1];
    secondCaster.x = 5;
    secondCaster.y = 5;
    blindTarget.x = 5;
    blindTarget.y = 3;
    TEST_ASSERT_TRUE(addCondition(
        blindTarget.character, CONDITION_BLINDED, 0, 2));

    TEST_ASSERT_FALSE(canSee(blindTarget));
    AbilityResolution blind = resolveAbilityInDirection(
        secondCaster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, blind.result);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);
    TEST_ASSERT_EQUAL_UINT8(1, blind.targetsImmune);
    TEST_ASSERT_EQUAL_INT(
        2,
        getCondition(
            blindTarget.character,
            CONDITION_BLINDED)->roundsRemaining);
    TEST_ASSERT_FALSE(hasCondition(
        blindTarget.character, CONDITION_STUNNED));
}

void test_color_spray_conditions_expire_independently_and_preserve_others()
{
    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(
        activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& caster = activeTestEntities[0];
    Entity& target = activeTestEntities[1];
    Monster definition = {};
    definition.hitDice = 2;
    target.monster = &definition;
    caster.x = 5;
    caster.y = 5;
    target.x = 5;
    target.y = 3;
    controlledSaveRoll = 1;
    TEST_ASSERT_TRUE(addCondition(
        target.character, CONDITION_BLESSED, 1, 5));

    AbilityResolution result = resolveAbilityInDirection(
        caster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_FALSE(canCharacterAct(target.character));
    TEST_ASSERT_FALSE(canSee(target));
    TEST_ASSERT_EQUAL_INT(-1, getConditionAttackModifier(target.character));
    TEST_ASSERT_EQUAL_INT(-2, getConditionArmorClassModifier(target.character));

    ConditionTurnResult first = processConditionsAtTurnStart(
        target.character);
    TEST_ASSERT_TRUE(first.actionPrevented);
    TEST_ASSERT_EQUAL_INT(
        1,
        getCondition(
            target.character,
            CONDITION_STUNNED)->roundsRemaining);
    TEST_ASSERT_EQUAL_INT(
        3,
        getCondition(
            target.character,
            CONDITION_BLINDED)->roundsRemaining);

    ConditionTurnResult second = processConditionsAtTurnStart(
        target.character);
    TEST_ASSERT_TRUE(second.actionPrevented);
    TEST_ASSERT_FALSE(hasCondition(
        target.character, CONDITION_STUNNED));
    TEST_ASSERT_TRUE(canCharacterAct(target.character));
    TEST_ASSERT_TRUE(hasCondition(
        target.character, CONDITION_BLINDED));

    ConditionTurnResult third = processConditionsAtTurnStart(
        target.character);
    TEST_ASSERT_FALSE(third.actionPrevented);
    TEST_ASSERT_TRUE(hasCondition(
        target.character, CONDITION_BLINDED));
    ConditionTurnResult fourth = processConditionsAtTurnStart(
        target.character);
    TEST_ASSERT_FALSE(fourth.actionPrevented);
    TEST_ASSERT_FALSE(hasCondition(
        target.character, CONDITION_BLINDED));
    TEST_ASSERT_TRUE(hasCondition(
        target.character, CONDITION_BLESSED));
}

void test_entity_traits_and_blinded_visual_targeting_are_generic()
{
    resetResolverControls();
    Entity wizard;
    Entity monster;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER);
    wizard.character.level = 7;
    Monster definition = {};
    definition.hitDice = 4;
    monster.monster = &definition;

    TEST_ASSERT_EQUAL_UINT8(7, getEffectiveHitDice(wizard));
    TEST_ASSERT_EQUAL_UINT8(4, getEffectiveHitDice(monster));
    TEST_ASSERT_TRUE(canSee(wizard));
    TEST_ASSERT_TRUE(addCondition(
        wizard.character, CONDITION_BLINDED, 0, 2));
    TEST_ASSERT_FALSE(canSee(wizard));

    AbilityResolution result = resolveAbility(
        wizard, &monster, ABILITY_MAGIC_MISSILE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_NO_LINE_OF_SIGHT, result.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_INT(20, monster.character.health.currentHP);
}

void test_directional_cast_validation_is_transactional_and_stun_blocks_casting()
{
    Entity caster;

    resetResolverControls();
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    caster.character.magic.currentMP = 1;
    AbilityResolution noMP = resolveAbilityInDirection(
        caster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_NOT_ENOUGH_MP, noMP.result);
    TEST_ASSERT_EQUAL_INT(1, caster.character.magic.currentMP);
    TEST_ASSERT_FALSE(caster.turn.standardActionUsed);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);

    resetResolverControls();
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    caster.turn.standardActionUsed = true;
    AbilityResolution usedAction = resolveAbilityInDirection(
        caster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(
        ABILITY_RESULT_NO_STANDARD_ACTION, usedAction.result);
    TEST_ASSERT_EQUAL_INT(10, caster.character.magic.currentMP);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);

    resetResolverControls();
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    TEST_ASSERT_TRUE(addCondition(
        caster.character, CONDITION_STUNNED, 0, 1));
    TEST_ASSERT_FALSE(canCharacterAct(caster.character));
    AbilityResolution stunned = resolveAbilityInDirection(
        caster, DIR_NORTH, ABILITY_COLOR_SPRAY);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_INVALID_CASTER, stunned.result);
    TEST_ASSERT_EQUAL_INT(10, caster.character.magic.currentMP);
    TEST_ASSERT_FALSE(caster.turn.standardActionUsed);
}

void test_monster_caster_uses_the_same_directional_resolver()
{
    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(
        activeTestEntities[0], ENTITY_MONSTER, TEAM_MONSTER);
    initializeEntity(
        activeTestEntities[1], ENTITY_PLAYER, TEAM_PLAYER);
    Entity& caster = activeTestEntities[0];
    Entity& player = activeTestEntities[1];
    caster.x = 5;
    caster.y = 5;
    player.x = 5;
    player.y = 3;
    caster.character.abilities.intelligence = 18;
    controlledSaveRoll = 1;

    AbilityResolution result = resolveAbilityInDirection(
        caster, DIR_NORTH, ABILITY_COLOR_SPRAY);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_EQUAL_UINT8(1, saveRollCount);
    TEST_ASSERT_EQUAL_UINT8(1, result.targetsAffected);
    TEST_ASSERT_TRUE(hasCondition(
        player.character, CONDITION_STUNNED));
    TEST_ASSERT_TRUE(hasCondition(
        player.character, CONDITION_BLINDED));
    TEST_ASSERT_EQUAL_INT(8, caster.character.magic.currentMP);
    TEST_ASSERT_TRUE(caster.turn.standardActionUsed);
}

void test_resist_energy_selection_scaling_and_cast_source_are_generic()
{
    const DamageType types[] = {
        DAMAGE_FIRE, DAMAGE_COLD, DAMAGE_ELECTRIC, DAMAGE_ACID
    };

    for (DamageType type : types)
    {
        resetResolverControls();
        Entity cleric;
        Entity ally;
        initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
        initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
        cleric.character.level = 7;

        AbilityResolution result = resolveAbility(
            cleric, &ally, ABILITY_RESIST_ENERGY,
            AbilityCastSource::NORMAL, type);

        TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
        TEST_ASSERT_EQUAL(type, result.resistanceType);
        TEST_ASSERT_EQUAL_INT(20, result.resistanceAmount);
        TEST_ASSERT_EQUAL_INT(20, getEnergyResistance(
            ally.character, static_cast<uint8_t>(type)));
        TEST_ASSERT_EQUAL_INT(6, cleric.character.magic.currentMP);
    }

    TEST_ASSERT_EQUAL_INT(10, getEnergyResistanceAmountForCasterLevel(1));
    TEST_ASSERT_EQUAL_INT(10, getEnergyResistanceAmountForCasterLevel(6));
    TEST_ASSERT_EQUAL_INT(20, getEnergyResistanceAmountForCasterLevel(7));
    TEST_ASSERT_EQUAL_INT(20, getEnergyResistanceAmountForCasterLevel(10));
    TEST_ASSERT_EQUAL_INT(30, getEnergyResistanceAmountForCasterLevel(11));

    resetResolverControls();
    Entity wizard;
    Entity ally;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
    wizard.character.level = 11;
    wizard.character.magic.currentMP = 0;
    AbilityResolution scrollResult = resolveAbility(
        wizard, &ally, ABILITY_RESIST_ENERGY_ARCANE,
        AbilityCastSource::SCROLL, DAMAGE_FIRE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, scrollResult.result);
    TEST_ASSERT_EQUAL_INT(30, scrollResult.resistanceAmount);
    TEST_ASSERT_EQUAL_INT(0, wizard.character.magic.currentMP);

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
    AbilityResolution noSelection = resolveAbility(
        wizard, &ally, ABILITY_RESIST_ENERGY_ARCANE,
        AbilityCastSource::NORMAL, DAMAGE_NONE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_INVALID_TARGET, noSelection.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
}

void test_protection_from_energy_uses_selected_type_scaling_and_cast_source()
{
    const DamageType types[] = {
        DAMAGE_FIRE, DAMAGE_COLD, DAMAGE_ELECTRIC, DAMAGE_ACID
    };

    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_PROTECTION_FROM_ENERGY));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_PROTECTION_FROM_ENERGY_ARCANE));
    TEST_ASSERT_EQUAL_INT(12, getEnergyProtectionAmountForCasterLevel(1));
    TEST_ASSERT_EQUAL_INT(60, getEnergyProtectionAmountForCasterLevel(5));
    TEST_ASSERT_EQUAL_INT(120, getEnergyProtectionAmountForCasterLevel(10));
    TEST_ASSERT_EQUAL_INT(120, getEnergyProtectionAmountForCasterLevel(20));

    for (DamageType type : types)
    {
        resetResolverControls();
        Entity cleric;
        Entity ally;
        initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
        initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
        cleric.character.level = 5;

        AbilityResolution result = resolveAbility(
            cleric, &ally, ABILITY_PROTECTION_FROM_ENERGY,
            AbilityCastSource::NORMAL, type);

        TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
        TEST_ASSERT_EQUAL(type, result.protectionType);
        TEST_ASSERT_EQUAL_INT(60, result.protectionAmount);
        TEST_ASSERT_EQUAL_INT(60, getEnergyProtection(
            ally.character, static_cast<uint8_t>(type)));
        TEST_ASSERT_EQUAL_INT(4, cleric.character.magic.currentMP);
        TEST_ASSERT_TRUE(cleric.turn.standardActionUsed);
    }

    resetResolverControls();
    Entity wizard;
    Entity ally;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
    wizard.character.level = 7;
    wizard.character.magic.currentMP = 0;
    AbilityResolution scrollResult = resolveAbility(
        wizard, &ally, ABILITY_PROTECTION_FROM_ENERGY_ARCANE,
        AbilityCastSource::SCROLL, DAMAGE_ACID);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, scrollResult.result);
    TEST_ASSERT_EQUAL_INT(84, scrollResult.protectionAmount);
    TEST_ASSERT_EQUAL_INT(0, wizard.character.magic.currentMP);

    resetResolverControls();
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
    AbilityResolution canceledSelection = resolveAbility(
        wizard, &ally, ABILITY_PROTECTION_FROM_ENERGY_ARCANE,
        AbilityCastSource::NORMAL, DAMAGE_NONE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_INVALID_TARGET, canceledSelection.result);
    TEST_ASSERT_EQUAL_INT(10, wizard.character.magic.currentMP);
    TEST_ASSERT_FALSE(wizard.turn.standardActionUsed);
}

void test_ranged_touch_miss_spends_cast_but_applies_no_effects()
{
    resetResolverControls();
    Entity caster;
    Entity target;
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_MONSTER, TEAM_MONSTER);
    controlledSaveRoll = 2;
    controlledTouchArmorClass = 15;

    AbilityResolution acid = resolveAbility(
        caster, &target, ABILITY_ACID_ARROW);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, acid.result);
    TEST_ASSERT_TRUE(acid.attackRoll.required);
    TEST_ASSERT_FALSE(acid.attackRoll.hit);
    TEST_ASSERT_EQUAL_INT(0, acid.damage);
    TEST_ASSERT_EQUAL_UINT8(0, damageApplicationCount);
    TEST_ASSERT_EQUAL_UINT8(0,
        target.character.conditions.timedDamageCount);
    TEST_ASSERT_EQUAL_INT(6, caster.character.magic.currentMP);
    TEST_ASSERT_TRUE(caster.turn.standardActionUsed);
}

void test_ranged_touch_hit_applies_acid_arrow_and_natural_rules()
{
    resetResolverControls();
    Entity caster;
    Entity target;
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_MONSTER, TEAM_MONSTER);
    controlledSaveRoll = 15;
    controlledTouchArmorClass = 15;

    AbilityResolution acid = resolveAbility(
        caster, &target, ABILITY_ACID_ARROW);
    TEST_ASSERT_TRUE(acid.attackRoll.hit);
    TEST_ASSERT_EQUAL_INT(2, acid.damage);
    TEST_ASSERT_EQUAL_UINT8(1, damageApplicationCount);
    TEST_ASSERT_EQUAL_UINT8(1,
        target.character.conditions.timedDamageCount);
    TEST_ASSERT_EQUAL_UINT8(2,
        target.character.conditions.timedDamage[0].roundsRemaining);

    resetResolverControls();
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_MONSTER, TEAM_MONSTER);
    controlledSaveRoll = 1;
    controlledRangedTouchBonus = 99;
    controlledTouchArmorClass = 10;
    TEST_ASSERT_FALSE(resolveAbility(
        caster, &target, ABILITY_SCORCHING_RAY).attackRoll.hit);

    resetResolverControls();
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(target, ENTITY_MONSTER, TEAM_MONSTER);
    controlledSaveRoll = 20;
    controlledRangedTouchBonus = -99;
    controlledTouchArmorClass = 30;
    AbilityResolution searing = resolveAbility(
        caster, &target, ABILITY_SEARING_LIGHT);
    TEST_ASSERT_TRUE(searing.attackRoll.required);
    TEST_ASSERT_TRUE(searing.attackRoll.hit);
}

void test_friendly_touch_never_rolls_an_attack()
{
    resetResolverControls();
    Entity cleric;
    Entity ally;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
    ally.character.health.currentHP = 5;
    controlledSaveRoll = 1;

    AbilityResolution cure = resolveAbility(
        cleric, &ally, ABILITY_CURE_LIGHT_WOUNDS);

    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, cure.result);
    TEST_ASSERT_FALSE(cure.attackRoll.required);
    TEST_ASSERT_TRUE(cure.healing > 0);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);
}

void test_hostile_melee_touch_requires_adjacency_and_spends_on_miss()
{
    resetResolverControls();
    Entity cleric;
    Entity enemy;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(enemy, ENTITY_MONSTER, TEAM_MONSTER);
    controlledDistance = 2;

    AbilityResolution distant = resolveAbility(
        cleric, &enemy, ABILITY_INFLICT_LIGHT_WOUNDS);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_OUT_OF_RANGE, distant.result);
    TEST_ASSERT_EQUAL_INT(10, cleric.character.magic.currentMP);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);

    controlledDistance = 1;
    controlledSaveRoll = 1;
    controlledMeleeTouchBonus = 99;
    AbilityResolution miss = resolveAbility(
        cleric, &enemy, ABILITY_INFLICT_LIGHT_WOUNDS);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, miss.result);
    TEST_ASSERT_TRUE(miss.attackRoll.required);
    TEST_ASSERT_FALSE(miss.attackRoll.hit);
    TEST_ASSERT_EQUAL_INT(0, miss.damage);
    TEST_ASSERT_EQUAL_UINT8(0, damageApplicationCount);
    TEST_ASSERT_EQUAL_INT(8, cleric.character.magic.currentMP);
}

void test_inflict_wounds_batch_uses_generic_melee_touch_damage()
{
    const AbilityID spells[] = {
        ABILITY_INFLICT_LIGHT_WOUNDS,
        ABILITY_INFLICT_MODERATE_WOUNDS,
        ABILITY_INFLICT_SERIOUS_WOUNDS
    };
    const int expectedDamage[] = {2, 4, 6};

    for (uint8_t i = 0; i < 3; i++)
    {
        resetResolverControls();
        Entity cleric;
        Entity enemy;
        initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
        initializeEntity(enemy, ENTITY_MONSTER, TEAM_MONSTER, 30);
        cleric.character.level = static_cast<uint8_t>(i + 1);
        controlledSaveRoll = 2;
        controlledMeleeTouchBonus = 99;
        controlledTouchArmorClass = 99;

        const Ability* ability = getAbility(spells[i]);
        TEST_ASSERT_NOT_NULL(ability);
        TEST_ASSERT_EQUAL(ABILITY_DIVINE, ability->type);
        TEST_ASSERT_EQUAL(DELIVERY_TOUCH, ability->delivery);
        TEST_ASSERT_EQUAL(TARGET_ENEMY, ability->target);
        TEST_ASSERT_TRUE(isAbilitySupported(spells[i]));

        AbilityResolution result = resolveAbility(
            cleric, &enemy, spells[i]);
        TEST_ASSERT_TRUE(result.attackRoll.hit);
        TEST_ASSERT_EQUAL_INT(expectedDamage[i], result.damage);
        TEST_ASSERT_EQUAL_INT(30 - expectedDamage[i],
                              enemy.character.health.currentHP);
        TEST_ASSERT_EQUAL_UINT8(1, damageApplicationCount);
    }
}

void test_positive_negative_energy_interactions_use_creature_type()
{
    TEST_ASSERT_EQUAL(
        static_cast<int>(EnergyInteraction::HEAL),
        static_cast<int>(getEnergyInteraction(
            DAMAGE_POSITIVE, CREATURE_PLAYER)));
    TEST_ASSERT_EQUAL(
        static_cast<int>(EnergyInteraction::DAMAGE),
        static_cast<int>(getEnergyInteraction(
            DAMAGE_POSITIVE, CREATURE_UNDEAD)));
    TEST_ASSERT_EQUAL(
        static_cast<int>(EnergyInteraction::DAMAGE),
        static_cast<int>(getEnergyInteraction(
            DAMAGE_NEGATIVE, CREATURE_GOBLIN)));
    TEST_ASSERT_EQUAL(
        static_cast<int>(EnergyInteraction::HEAL),
        static_cast<int>(getEnergyInteraction(
            DAMAGE_NEGATIVE, CREATURE_ZOMBIE)));

    Character genericUndead = {};
    genericUndead.creatureType = CREATURE_UNDEAD;
    TEST_ASSERT_TRUE(isUndead(genericUndead));
}

void test_cure_energy_heals_living_and_damages_undead_with_one_save()
{
    resetResolverControls();
    Entity cleric;
    Entity ally;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER);
    ally.character.health.currentHP = 1;
    AbilityResolution healing = resolveAbility(
        cleric, &ally, ABILITY_CURE_LIGHT_WOUNDS);
    TEST_ASSERT_FALSE(healing.attackRoll.required);
    TEST_ASSERT_EQUAL_INT(9, healing.healing);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);

    resetResolverControls();
    Entity skeleton;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(skeleton, ENTITY_MONSTER, TEAM_MONSTER, 20);
    skeleton.character.creatureType = CREATURE_UNDEAD;
    controlledSaveRoll = 2;
    controlledMeleeTouchBonus = 99;
    controlledTouchArmorClass = 99;
    AbilityResolution full = resolveAbility(
        cleric, &skeleton, ABILITY_CURE_LIGHT_WOUNDS);
    TEST_ASSERT_TRUE(full.attackRoll.hit);
    TEST_ASSERT_EQUAL(SAVE_RESULT_FAILURE, full.savingThrow.result);
    TEST_ASSERT_EQUAL_INT(9, full.damage);

    resetResolverControls();
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(skeleton, ENTITY_MONSTER, TEAM_MONSTER, 20);
    skeleton.character.creatureType = CREATURE_SKELETON;
    controlledSaveRoll = 20;
    controlledMeleeTouchBonus = -99;
    controlledTouchArmorClass = 99;
    AbilityResolution half = resolveAbility(
        cleric, &skeleton, ABILITY_CURE_LIGHT_WOUNDS);
    TEST_ASSERT_TRUE(half.attackRoll.hit);
    TEST_ASSERT_EQUAL(SAVE_RESULT_SUCCESS, half.savingThrow.result);
    TEST_ASSERT_EQUAL_INT(4, half.damage);
}

void test_all_cure_levels_heal_living_without_touch_attacks()
{
    const AbilityID cures[] = {
        ABILITY_CURE_LIGHT_WOUNDS,
        ABILITY_CURE_MODERATE_WOUNDS,
        ABILITY_CURE_SERIOUS_WOUNDS
    };
    const int expected[] = {9, 20, 33};
    for (uint8_t i = 0; i < 3; i++)
    {
        resetResolverControls();
        Entity cleric;
        Entity ally;
        initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER, 100);
        initializeEntity(ally, ENTITY_PLAYER, TEAM_PLAYER, 100);
        cleric.character.level = static_cast<uint8_t>(i + 1);
        ally.character.health.currentHP = 1;
        AbilityResolution result = resolveAbility(cleric, &ally, cures[i]);
        TEST_ASSERT_FALSE(result.attackRoll.required);
        TEST_ASSERT_EQUAL_INT(expected[i], result.healing);
        TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);
    }
}

void test_cure_undead_miss_and_inflict_undead_healing_are_generic()
{
    resetResolverControls();
    Entity cleric;
    Entity skeleton;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(skeleton, ENTITY_MONSTER, TEAM_MONSTER, 20);
    skeleton.character.creatureType = CREATURE_SKELETON;
    controlledSaveRoll = 1;
    controlledMeleeTouchBonus = 99;
    AbilityResolution miss = resolveAbility(
        cleric, &skeleton, ABILITY_CURE_LIGHT_WOUNDS);
    TEST_ASSERT_FALSE(miss.attackRoll.hit);
    TEST_ASSERT_EQUAL_INT(0, miss.damage);
    TEST_ASSERT_EQUAL_UINT8(0, damageApplicationCount);

    resetResolverControls();
    Entity undeadAlly;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(undeadAlly, ENTITY_NPC, TEAM_PLAYER, 20);
    undeadAlly.character.creatureType = CREATURE_ZOMBIE;
    undeadAlly.character.health.currentHP = 19;
    AbilityResolution restored = resolveAbility(
        cleric, &undeadAlly, ABILITY_INFLICT_LIGHT_WOUNDS);
    TEST_ASSERT_FALSE(restored.attackRoll.required);
    TEST_ASSERT_EQUAL_INT(1, restored.healing);
    TEST_ASSERT_EQUAL_INT(20, undeadAlly.character.health.currentHP);
    TEST_ASSERT_EQUAL_UINT8(0, saveRollCount);
}

void test_inflict_living_will_save_halves_after_touch_hit()
{
    resetResolverControls();
    Entity cleric;
    Entity living;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(living, ENTITY_MONSTER, TEAM_MONSTER, 20);
    controlledSaveRoll = 20;
    controlledMeleeTouchBonus = -99;
    controlledTouchArmorClass = 99;
    AbilityResolution half = resolveAbility(
        cleric, &living, ABILITY_INFLICT_LIGHT_WOUNDS);
    TEST_ASSERT_TRUE(half.attackRoll.hit);
    TEST_ASSERT_EQUAL(SAVE_RESULT_SUCCESS, half.savingThrow.result);
    TEST_ASSERT_EQUAL_INT(1, half.damage);

    resetResolverControls();
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(living, ENTITY_MONSTER, TEAM_MONSTER, 20);
    controlledSaveRoll = 2;
    controlledMeleeTouchBonus = 99;
    controlledTouchArmorClass = 99;
    AbilityResolution full = resolveAbility(
        cleric, &living, ABILITY_INFLICT_LIGHT_WOUNDS);
    TEST_ASSERT_EQUAL(SAVE_RESULT_FAILURE, full.savingThrow.result);
    TEST_ASSERT_EQUAL_INT(2, full.damage);
}

void test_energy_scroll_uses_identical_resolution_without_mp()
{
    resetResolverControls();
    Entity cleric;
    Entity undead;
    initializeEntity(cleric, ENTITY_PLAYER, TEAM_PLAYER);
    initializeEntity(undead, ENTITY_MONSTER, TEAM_MONSTER, 20);
    undead.character.creatureType = CREATURE_UNDEAD;
    cleric.character.magic.currentMP = 0;
    controlledSaveRoll = 2;
    controlledMeleeTouchBonus = 99;
    controlledTouchArmorClass = 99;

    AbilityResolution result = resolveAbility(
        cleric, &undead, ABILITY_CURE_LIGHT_WOUNDS,
        AbilityCastSource::SCROLL);
    TEST_ASSERT_TRUE(result.attackRoll.hit);
    TEST_ASSERT_EQUAL_INT(9, result.damage);
    TEST_ASSERT_EQUAL_INT(0, cleric.character.magic.currentMP);
}

void test_persistent_damage_spell_metadata_and_geometry()
{
    resetResolverControls();
    const Ability* wall = getAbility(ABILITY_WALL_OF_FIRE);
    const Ability* fog = getAbility(ABILITY_ACID_FOG);
    const Ability* blades = getAbility(ABILITY_BLADE_BARRIER);
    TEST_ASSERT_NOT_NULL(wall);
    TEST_ASSERT_NOT_NULL(fog);
    TEST_ASSERT_NOT_NULL(blades);
    TEST_ASSERT_EQUAL(MAP_EFFECT_WALL_OF_FIRE, wall->mapEffectType);
    TEST_ASSERT_EQUAL(DELIVERY_LINE, wall->delivery);
    TEST_ASSERT_EQUAL(MAP_EFFECT_ACID_FOG, fog->mapEffectType);
    TEST_ASSERT_EQUAL(DELIVERY_AREA, fog->delivery);
    TEST_ASSERT_EQUAL(MAP_EFFECT_BLADE_BARRIER, blades->mapEffectType);
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_WALL_OF_FIRE));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_ACID_FOG));
    TEST_ASSERT_TRUE(isAbilitySupported(ABILITY_BLADE_BARRIER));

    Entity wizard;
    initializeEntity(wizard, ENTITY_PLAYER, TEAM_PLAYER, 30);
    wizard.x = 2;
    wizard.y = 2;
    wizard.character.magic.currentMP = 20;
    AbilityResolution result = resolveAbilityInDirection(
        wizard, DIR_EAST, ABILITY_WALL_OF_FIRE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_TRUE(result.mapEffectCreated);
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_WALL_OF_FIRE, 3, 2));
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_WALL_OF_FIRE, 8, 2));
    TEST_ASSERT_FALSE(hasMapEffectAt(MAP_EFFECT_WALL_OF_FIRE, 2, 2));
}

void test_persistent_damage_triggers_once_on_entry_and_start_turn()
{
    resetResolverControls();
    MapEffect effect;
    effect.active = true;
    effect.type = MAP_EFFECT_ACID_FOG;
    effect.x = 5;
    effect.y = 5;
    effect.radius = 1;
    effect.roundsRemaining = 3;
    effect.damageType = DAMAGE_ACID;
    effect.damageDiceCount = 2;
    effect.damageDiceSides = 6;
    TEST_ASSERT_NOT_NULL(addMapEffect(effect));

    Entity monster;
    initializeEntity(monster, ENTITY_MONSTER, TEAM_MONSTER, 20);
    monster.x = 5;
    monster.y = 5;
    MapEffectTriggerResult entered = handleEnteredMapEffects(monster, 5, 5);
    TEST_ASSERT_EQUAL_UINT8(1, entered.damageTriggers);
    TEST_ASSERT_EQUAL_INT(18, monster.character.health.currentHP);
    TEST_ASSERT_EQUAL_UINT8(1, damageApplicationCount);

    MapEffectTriggerResult started = handleStartingTurnMapEffects(monster);
    TEST_ASSERT_EQUAL_UINT8(1, started.damageTriggers);
    TEST_ASSERT_EQUAL_INT(16, monster.character.health.currentHP);
    TEST_ASSERT_EQUAL_UINT8(2, damageApplicationCount);
}

void test_overlapping_persistent_damage_and_expiration_are_independent()
{
    resetResolverControls();
    MapEffect fire;
    fire.active = true;
    fire.type = MAP_EFFECT_WALL_OF_FIRE;
    fire.x = 4;
    fire.y = 4;
    fire.roundsRemaining = 1;
    fire.damageType = DAMAGE_FIRE;
    fire.flatDamage = 3;
    TEST_ASSERT_NOT_NULL(addMapEffect(fire));
    MapEffect blades = fire;
    blades.type = MAP_EFFECT_BLADE_BARRIER;
    blades.roundsRemaining = 2;
    blades.damageType = DAMAGE_SLASHING;
    blades.flatDamage = 4;
    TEST_ASSERT_NOT_NULL(addMapEffect(blades));

    Entity player;
    initializeEntity(player, ENTITY_PLAYER, TEAM_PLAYER, 20);
    player.x = 4;
    player.y = 4;
    MapEffectTriggerResult result = handleStartingTurnMapEffects(player);
    TEST_ASSERT_EQUAL_UINT8(2, result.damageTriggers);
    TEST_ASSERT_EQUAL_INT(13, player.character.health.currentHP);

    const uint8_t dirtyBefore = dirtyTileMarkCount;
    tickMapEffects();
    TEST_ASSERT_FALSE(hasMapEffectAt(MAP_EFFECT_WALL_OF_FIRE, 4, 4));
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_BLADE_BARRIER, 4, 4));
    TEST_ASSERT_GREATER_THAN_UINT8(dirtyBefore, dirtyTileMarkCount);
}

void test_environmental_adapter_uses_explicit_dc_and_spends_no_resources()
{
    resetResolverControls();
    activeTestEntityCount = 1;
    initializeEntity(activeTestEntities[0], ENTITY_MONSTER, TEAM_MONSTER);
    Entity& target = activeTestEntities[0];
    target.x = 3; target.y = 3;
    target.character.magic.currentMP = 7;
    target.turn.standardActionUsed = false;
    controlledSaveRoll = 1;

    EnvironmentalAbilityContext context;
    context.sourceX = 3; context.sourceY = 3;
    context.effectiveLevel = 9; context.saveDC = 27;
    AbilityResolution result = resolveEnvironmentalAbility(context, ABILITY_GREASE);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, result.result);
    TEST_ASSERT_TRUE(result.mapEffectCreated);
    TEST_ASSERT_EQUAL_INT(27, result.savingThrow.dc);
    TEST_ASSERT_EQUAL_INT(7, target.character.magic.currentMP);
    TEST_ASSERT_FALSE(target.turn.standardActionUsed);
    TEST_ASSERT_TRUE(hasMapEffectAt(MAP_EFFECT_GREASE, 3, 3));
    TEST_ASSERT_TRUE(canResolveEnvironmentally(ABILITY_WEB));
    TEST_ASSERT_TRUE(canResolveEnvironmentally(ABILITY_SLEEP));
    TEST_ASSERT_TRUE(canResolveEnvironmentally(ABILITY_COLOR_SPRAY));
    TEST_ASSERT_FALSE(canResolveEnvironmentally(ABILITY_MAGIC_MISSILE));
}

void test_bertram_is_rejected_directly_and_skipped_by_areas()
{
    resetResolverControls();
    activeTestEntityCount = 2;
    initializeEntity(activeTestEntities[0], ENTITY_NPC, TEAM_NEUTRAL, 20);
    Entity& bertram = activeTestEntities[0];
    bertram.npcID = NPC_BERTRAM_RIDDLEMAN;
    bertram.x = 4;
    bertram.y = 4;
    initializeEntity(activeTestEntities[1], ENTITY_MONSTER, TEAM_MONSTER, 20);
    Entity& monster = activeTestEntities[1];
    monster.x = 4;
    monster.y = 5;

    Entity caster;
    initializeEntity(caster, ENTITY_PLAYER, TEAM_PLAYER, 20);
    caster.x = 2;
    caster.y = 2;
    caster.character.level = 8;
    caster.character.magic.currentMP = 50;
    TEST_ASSERT_EQUAL(
        ABILITY_RESULT_INVALID_TARGET,
        validateAbility(caster, &bertram, ABILITY_MAGIC_MISSILE));

    const int bertramHP = bertram.character.health.currentHP;
    AbilityResolution fireball = resolveAbilityAt(
        caster, 4, 4, ABILITY_FIREBALL);
    TEST_ASSERT_EQUAL(ABILITY_RESULT_SUCCESS, fireball.result);
    TEST_ASSERT_EQUAL(bertramHP, bertram.character.health.currentHP);
    TEST_ASSERT_LESS_THAN(20, monster.character.health.currentHP);

    MapEffect web;
    web.active = true;
    web.type = MAP_EFFECT_WEB;
    web.x = 4;
    web.y = 4;
    web.conditionType = CONDITION_GRAPPLED;
    web.saveType = SAVE_REFLEX;
    web.saveDC = 99;
    TEST_ASSERT_EQUAL_UINT8(
        0, applyMapEffectToEntity(web, bertram).conditionsApplied);
    TEST_ASSERT_FALSE(hasCondition(bertram.character, CONDITION_GRAPPLED));
}

void setup()
{
    Serial.begin(115200);
    delay(2000);

    UNITY_BEGIN();
    RUN_TEST(test_wizard_magic_initialization_learns_magic_missile);
    RUN_TEST(test_magic_missile_success_uses_cost_action_and_damage);
    RUN_TEST(test_wizard_supported_spell_filter_exposes_current_spells);
    RUN_TEST(test_sleep_metadata_save_dc_and_will_bonus);
    RUN_TEST(test_failed_sleep_save_applies_condition_and_spends_cast);
    RUN_TEST(test_successful_sleep_save_resists_but_spends_cast);
    RUN_TEST(test_invalid_and_undead_sleep_targets_spend_nothing);
    RUN_TEST(test_condition_capacity_failure_does_not_spend_cast);
    RUN_TEST(test_actual_damage_wakes_sleeping_target);
    RUN_TEST(test_monster_sleep_uses_the_same_save_condition_resolver);
    RUN_TEST(test_sleeping_caster_is_rejected_by_generic_action_validation);
    RUN_TEST(test_failed_casts_do_not_mutate_state);
    RUN_TEST(test_invalid_friendly_dead_and_used_action_targets_are_rejected);
    RUN_TEST(test_duration_effect_is_rejected_without_state_changes);
    RUN_TEST(test_monster_magic_missile_uses_the_same_resolver);
    RUN_TEST(test_battle_cry_definition_and_recipient_filtering);
    RUN_TEST(test_battle_cry_once_per_combat_policy_is_ability_driven);
    RUN_TEST(test_battle_cry_weapon_modifier_does_not_increase_spell_damage);
    RUN_TEST(test_monster_spell_policy_skips_redundant_control_effects);
    RUN_TEST(test_control_map_effect_policy_rejects_overlap);
    RUN_TEST(test_exhausted_monster_spell_validation_is_transactional);
    RUN_TEST(test_grease_cast_creates_area_and_trips_initial_occupant);
    RUN_TEST(test_grease_successful_reflex_save_resists_but_spends_cast);
    RUN_TEST(test_invalid_grease_casts_are_transactional);
    RUN_TEST(test_movement_cost_and_grease_expiration_are_shared);
    RUN_TEST(test_entering_grease_saves_once_and_prone_stands_without_moving);
    RUN_TEST(test_web_is_combat_duration_and_traps_non_spiders_on_failed_reflex);
    RUN_TEST(test_spider_ignores_web_and_successful_entry_save_allows_movement);
    RUN_TEST(test_monster_web_dc_is_definition_derived_and_captured);
    RUN_TEST(test_web_cover_counts_only_tiles_on_the_attack_line);
    RUN_TEST(test_burning_web_uses_typed_damage_once_and_releases_grapple);
    RUN_TEST(test_web_escape_uses_stored_dc_and_is_not_a_free_retry_loop);
    RUN_TEST(test_web_cooldown_is_per_monster_and_skips_three_turns);
    RUN_TEST(test_queen_web_priority_expands_coverage_without_changing_normal_spider);
    RUN_TEST(test_color_spray_metadata_and_shared_cone_geometry);
    RUN_TEST(test_color_spray_failed_saves_use_effective_hd_tiers);
    RUN_TEST(test_color_spray_save_wall_team_and_area_filters_are_shared);
    RUN_TEST(test_color_spray_sight_immunity_precedes_saving_throw);
    RUN_TEST(
        test_color_spray_conditions_expire_independently_and_preserve_others);
    RUN_TEST(test_entity_traits_and_blinded_visual_targeting_are_generic);
    RUN_TEST(
        test_directional_cast_validation_is_transactional_and_stun_blocks_casting);
    RUN_TEST(test_monster_caster_uses_the_same_directional_resolver);
    RUN_TEST(test_resist_energy_selection_scaling_and_cast_source_are_generic);
    RUN_TEST(test_protection_from_energy_uses_selected_type_scaling_and_cast_source);
    RUN_TEST(test_ranged_touch_miss_spends_cast_but_applies_no_effects);
    RUN_TEST(test_ranged_touch_hit_applies_acid_arrow_and_natural_rules);
    RUN_TEST(test_friendly_touch_never_rolls_an_attack);
    RUN_TEST(test_hostile_melee_touch_requires_adjacency_and_spends_on_miss);
    RUN_TEST(test_inflict_wounds_batch_uses_generic_melee_touch_damage);
    RUN_TEST(test_positive_negative_energy_interactions_use_creature_type);
    RUN_TEST(test_cure_energy_heals_living_and_damages_undead_with_one_save);
    RUN_TEST(test_all_cure_levels_heal_living_without_touch_attacks);
    RUN_TEST(test_cure_undead_miss_and_inflict_undead_healing_are_generic);
    RUN_TEST(test_inflict_living_will_save_halves_after_touch_hit);
    RUN_TEST(test_energy_scroll_uses_identical_resolution_without_mp);
    RUN_TEST(test_persistent_damage_spell_metadata_and_geometry);
    RUN_TEST(test_persistent_damage_triggers_once_on_entry_and_start_turn);
    RUN_TEST(test_overlapping_persistent_damage_and_expiration_are_independent);
    RUN_TEST(test_environmental_adapter_uses_explicit_dc_and_spends_no_resources);
    RUN_TEST(test_bertram_is_rejected_directly_and_skipped_by_areas);
    UNITY_END();
}

void loop()
{
}
