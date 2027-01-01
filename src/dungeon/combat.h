#ifndef PATHFINDERMINIEXTREME_025_COMBAT_H
#define PATHFINDERMINIEXTREME_025_COMBAT_H

#include <Arduino.h>

#include "dungeon.h"
#include "uniqueweaponeffects.h"
#include "monsterpresentation.h"

struct Entity;
struct AbilityResolution;

struct CombatDamageResult
{
    bool applied = false;
    bool defeated = false;
    uint8_t levelReached = 0;
    int damageApplied = 0;
};

struct WeaponEnergyResult
{
    int total = 0;
    int damage[3] = {};
    bool burst[3] = {};
    int acidDamage = 0;
};
WeaponEnergyResult rollWeaponEnergyHit(const ItemInstance& weaponItem,
    Character& target, bool confirmedCritical, uint8_t criticalMultiplier);
void formatWeaponEnergySummary(const WeaponEnergyResult& result,
    char* buffer, size_t size);
void playWeaponEnergyVisual(const WeaponEnergyResult& result, int x, int y);
int rollWeaponEnergyDamage(
    const ItemInstance& weaponItem,
    Character& target);
int rollMonsterNaturalAcidDamage(const Monster& monster, ItemID weaponID,
    Character& target, int variantDamageBonus = 0);
// Returns the number of sighted creatures affected; zero means no action.
uint8_t tryDarkmantleShroud(Entity& source, Entity* entities, uint8_t count);
bool canMonsterReachTarget(const Entity& attacker, const Entity& target);

//==================================================
// Combat Constants
//==================================================

constexpr uint8_t COMBAT_DETECTION_RANGE = 6;
constexpr unsigned long COMBAT_MESSAGE_PAUSE_MS = 1200;

//==================================================
// Combat Phases
//==================================================

enum CombatPhase
{
    COMBAT_NONE,          // No combat active
    COMBAT_INITIATIVE,    // Determine turn order
    COMBAT_TURN,          // Combat is in progress
    COMBAT_END            // Cleanup combat
};

enum CombatAttackType
{
    COMBAT_ATTACK_NONE,
    COMBAT_ATTACK_MELEE,
    COMBAT_ATTACK_RANGED
};

enum MonsterAttackPhase
{
    MONSTER_ATTACK_NONE,
    MONSTER_ATTACK_ROLL_RESULT,
    MONSTER_ATTACK_DAMAGE_RESULT,
    MONSTER_ATTACK_POISON_RESULT,
    MONSTER_ATTACK_COMPLETE
};

enum TurnStartConditionMessagePhase
{
    TURN_START_CONDITION_NONE,
    TURN_START_CONDITION_DAMAGE_MESSAGE,
    TURN_START_CONDITION_EXPIRY_MESSAGE,
    TURN_START_CONDITION_ACTION_STATUS_MESSAGE
};

//==================================================
// Combat State
//==================================================

struct Combat
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    // Administrative removal of the last hostile ends combat without granting
    // dungeon completion credit for an enemy the players did not defeat.
    bool adminRemovedFinalHostile = false;
#endif
    bool active = false;

    CombatPhase phase = COMBAT_NONE;

    //--------------------------------------------------
    // Initiative
    //--------------------------------------------------

    Entity* initiativeOrder[MAX_COMBATANTS];

    uint8_t combatantCount = 0;
    uint8_t currentTurnIndex = 0;

    uint8_t combatRound = 0;
    // Transient server-side identity for stale administrative turn commands.
    uint32_t encounterSerial = 0;
    uint32_t turnSerial = 0;
    uint32_t turnStartedAt = 0;
    uint32_t defeatedMonsterExperience = 0;
    uint32_t experienceGained = 0;
    bool completionPending = false;
    bool victoryPending = false;
    bool currentTurnRemoved = false;

    //--------------------------------------------------
    // Player Input
    //--------------------------------------------------

    bool waitingForPlayer = false;
    bool endPlayerTurnAfterMessage = false;

    //--------------------------------------------------
    // Shared ability targeting and result timing
    //--------------------------------------------------

    AbilityID selectedAbility = ABILITY_NONE;
    bool selectedAbilityFromScroll = false;
    ItemInstance selectedAbilityScroll = { ITEM_NONE, 0, WEAPON_PROPERTY_NONE };
    int8_t selectedAbilityX = -1;
    int8_t selectedAbilityY = -1;
    Direction selectedAbilityDirection = DIR_NORTH;
    DamageType selectedAbilityDamageType = DAMAGE_NONE;
    bool abilityResolutionPending = false;
    Entity* abilityCaster = nullptr;
    bool abilityEndedCombat = false;
    bool openingAbilityInProgress = false;
    PlayerID openingAbilityPlayerID = INVALID_PLAYER_ID;
    unsigned long abilityResultTime = 0;

    //--------------------------------------------------
    // Phase Timing
    //--------------------------------------------------

    unsigned long phaseStartTime = 0;
    unsigned long nextMonsterStep = 0;
    EnemyTurnWatchdog enemyTurnWatchdog{};
    Entity* enemyTurnWatchdogActor = nullptr;
    bool initiativeMessageShown = false;

    //--------------------------------------------------
    // Player attack targeting and result timing
    //--------------------------------------------------

    CombatAttackType attackType = COMBAT_ATTACK_NONE;
    bool severHydraHead = false;
    bool cauterizeHydraStump = false;
    int8_t pendingHydraHead = -1;
    bool pendingHydraCauterized = false;
    int8_t selectedTargetIndex = -1;
    int8_t selectedFurnitureX = -1;
    int8_t selectedFurnitureY = -1;
    Entity* pendingAttackTarget = nullptr;
    int pendingDamage = 0;
    WeaponEnergyResult pendingEnergy{};
    UniqueWeaponHitResult pendingUnique{};
    bool pendingSneakAttack = false;
    int pendingSneakAttackDamage = 0;
    bool pendingPowerAttack = false;
    int pendingPowerAttackDamage = 0;
    unsigned long attackResultTime = 0;
    bool attackDamagePending = false;
    bool attackResolutionPending = false;
    bool openingAttackTargeting = false;
    bool openingAttackInProgress = false;
    bool openingAttackWasAmbush = false;
    bool iterativeAttackActive = false;
    uint8_t iterativeAttackIndex = 0;
    uint8_t iterativeAttackCount = 1;

    //--------------------------------------------------
    // Monster attack result timing
    //--------------------------------------------------

    MonsterAttackPhase monsterAttackPhase = MONSTER_ATTACK_NONE;
    Entity* attackingMonster = nullptr;
    Entity* monsterAttackTarget = nullptr;
    int monsterPendingDamage = 0;
    WeaponEnergyResult monsterPendingEnergy{};
    UniqueWeaponHitResult monsterPendingUnique{};
    bool monsterSneakAttack = false;
    int monsterPendingSneakAttackDamage = 0;
    bool monsterAttackHit = false;
    bool monsterAttackCritical = false;
    bool monsterBiteAttack = false;
    bool monsterPoisonousBite = false;
    CombatAttackType monsterAttackType = COMBAT_ATTACK_NONE;
    bool monsterDefeatedPlayer = false;
    bool monsterIterativeAttackActive = false;
    uint8_t monsterIterativeAttackIndex = 0;
    uint8_t monsterIterativeAttackCount = 1;
    bool buletteLeapActive = false;
    uint8_t buletteLeapStage = 0;
    unsigned long buletteLeapStartedAt = 0;
    Entity* buletteLeapTarget = nullptr;
    bool manticoreVolleyActive = false;
    bool manticoreExhaustedPending = false;
    uint8_t manticoreVolleyCount = 0;
    uint8_t manticoreVolleyIndex = 0;
    unsigned long manticoreVolleyStepAt = 0;
    Entity* manticoreVolleyTarget = nullptr;
    unsigned long monsterAttackTime = 0;

    //--------------------------------------------------
    // Start-of-turn condition message timing
    //--------------------------------------------------

    TurnStartConditionMessagePhase turnStartConditionPhase =
        TURN_START_CONDITION_NONE;
    Entity* turnStartEntity = nullptr;
    bool turnStartPoisonExpired = false;
    bool turnStartConditionDefeated = false;
    bool turnStartActionPrevented = false;

    //--------------------------------------------------
    // Entity inspection
    //--------------------------------------------------

    bool inspecting = false;
    int8_t inspectedEntityIndex = -1;
};

extern Combat combat;

//==================================================
// Combat Detection
//==================================================

void checkForCombat();

void findCombatants();
bool isCombatParticipant(const Entity& entity);
bool addCombatReinforcement(Entity& monster);
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
// Administrative roster changes are permitted only between resolutions.
bool adminCombatRosterChangeSafe();
bool adminRemoveCombatMonster(Entity& monster);
#endif

//==================================================
// Combat Startup
//==================================================

void startCombat();
bool prepareExplorationAbilityCombat(
    Entity& caster,
    Entity* selectedTarget,
    AbilityID abilityID,
    int targetX,
    int targetY,
    Direction direction);

void rollInitiative();

void sortInitiative();

//==================================================
// Turn Engine
//==================================================

Entity* getCurrentCombatant();

bool isPlayerTurn();

void formatCombatTurnMessage(const Entity& entity,
                             char* buffer, size_t bufferSize);
void formatConditionDamageMessage(const Entity& entity,
                                  const ConditionTurnResult& result,
                                  bool defeated,
                                  char* buffer, size_t bufferSize);

void announceTurn(Entity* entity);
void resetActions(Entity* entity);

void nextTurn();

void endPlayerTurn();
// Uses the normal completion path only when no hostile combatants remain.
bool finishCombatIfNoHostiles();

// This checks the class, team, target state, and flat-footed requirements.
// Weapon attack resolution calls it only after confirming a hit.
bool canSneakAttack(const Entity& attacker, const Entity& target);

//==================================================
// Player / Monster Turns
//==================================================

void runPlayerTurn(Entity* entity);

void runMonsterTurn(Entity* entity);

void checkEndPlayerTurn();

//==================================================
// Player Attacks
//==================================================

void beginPlayerAttack(CombatAttackType attackType);
void beginPlayerSeverHydraHead();
void beginPlayerCauterizeHydraStump();
void beginOutOfCombatAttack(CombatAttackType attackType);
bool canPlayerAttackOutsideCombat(CombatAttackType attackType);
bool isPlayerTargetingAttack();
bool isPlayerAttackResolving();
Entity* getSelectedAttackTarget();
bool getSelectedAttackFurniture(int& x, int& y);
void rotateAttackTarget(bool forward);
void confirmPlayerAttack();
void cancelPlayerAttack();

//==================================================
// Player Ability Targeting
//==================================================

void beginPlayerAbility(AbilityID abilityID);
void beginThrownHealingPotion();
void beginChannelEnergyPreview();
void beginPlayerScrollAbility(AbilityID abilityID, const ItemInstance& scroll);
void continuePlayerAbilityWithDamageType(DamageType damageType);
bool isPlayerTargetingAbility();
bool isPlayerTargetingGroundAbility();
bool isPlayerTargetingDirectionalAbility();
bool isPlayerTargetingCenteredAbility();
bool isAbilityResolving();
Entity* getSelectedAbilityTarget();
bool getSelectedAbilityGroundTarget(int& x, int& y);
void rotateAbilityTarget(bool forward);
bool moveGroundAbilityTarget();
void confirmPlayerAbility();
void cancelPlayerAbility();

//==================================================
// Monster Attacks
//==================================================

void beginMonsterAttack(
    Entity* monster,
    Entity* target,
    CombatAttackType attackType = COMBAT_ATTACK_MELEE);
bool isMonsterAttackResolving();

//==================================================
// Entity Inspection
//==================================================

void beginInspection();
bool isInspectingEntities();
Entity* getInspectedEntity();
void rotateInspectedEntity(bool forward);
void confirmInspection();
void cancelInspection();

//==================================================
// Player Combat Actions
//==================================================

void beginDoubleMove();
void beginTotalDefense();
bool canTogglePowerAttack(const Entity& fighter);
bool togglePowerAttack(Entity& fighter);
bool canUseChannelEnergy(const Entity& cleric);
bool useChannelEnergy(Entity& cleric);

// Applies damage through the existing one-time combat defeat/XP/loot path.
CombatDamageResult applyCombatDamage(Entity& target, int damage,
                                     DamageType damageType = DAMAGE_NONE,
                                     bool magicalSource = false);

// Shared player/monster feedback and combat pacing after a successful
// resolveAbility() call.
void presentAbilityResolution(
    Entity& caster,
    Entity& target,
    AbilityID abilityID,
    const AbilityResolution& resolution);

// Shared feedback/pacing for successful ground and directional resolver calls.
// Player targeting and reusable monster scripts both use these helpers.
void presentGroundAbilityResolution(
    Entity& caster,
    AbilityID abilityID,
    const AbilityResolution& resolution);
void applyEnvironmentalDamage(Entity& target, int damage);
void presentDirectionalAbilityResolution(
    Entity& caster,
    AbilityID abilityID,
    const AbilityResolution& resolution);

//==================================================
// Combat Update
//==================================================

void updateCombat();
bool checkEnemyTurnWatchdog();
void emergencyRemovePlayerCombatant(Entity& player);

void endCombat();

// Stops an encounter without running victory/reward handling. Character
// state is preserved; only combat bookkeeping and transient TurnState data
// are discarded.
void abortCombat();

// Spend a standard action to identify and dismiss Aboleth images.
bool dismissAbolethImages();

bool isCombatActive();

#endif // PATHFINDERMINIEXTREME_025_COMBAT_H
