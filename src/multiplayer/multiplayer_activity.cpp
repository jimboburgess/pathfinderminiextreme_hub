#include "multiplayer_activity.h"

#include <Arduino.h>
#include <cstdio>
#include <string.h>

#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "data/progression.h"
#include "dungeon/combat.h"
#include "dungeon/combatpolicy.h"
#include "dungeon/supernaturalundead.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/classicabilities.h"
#include "dungeon/hydra.h"
#include "dungeon/tarrasque.h"
#include "dungeon/mimic.h"
#include "dungeon/corrosion.h"
#include "dungeon/uniqueweaponeffects.h"
#include "dungeon/actioneconomy.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/bellpuzzle.h"
#include "dungeon/brazierpuzzle.h"
#include "dungeon/dungeon.h"
#include "dungeon/roomgen.h"
#include "dungeon/elevation.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/forcedmovement.h"
#include "dungeon/furniture.h"
#include "dungeon/loot.h"
#include "dungeon/monsterscripts.h"
#include "dungeon/monsterpresentation.h"
#include "dungeon/numbertilepuzzle.h"
#include "dungeon/partycohesion.h"
#include "dungeon/puzzleroom.h"
#include "dungeon/riddlepuzzle.h"
#include "dungeon/traps.h"
#include "forest/forest.h"
#include "characters/combat_rules.h"
#include "characters/items.h"
#include "data/dice.h"
#include "graphics/display.h"
#include "graphics/actionpose.h"
#include "graphics/messagelog.h"
#include "graphics/npcsprites.h"
#include "graphics/sprites.h"
#include "graphics/tiles.h"
#include "input/menu.h"
#include "map/activemap.h"
#include "map/awareness.h"
#include "map/mapeffects.h"
#include "map/playermovement.h"
#include "map/search.h"
#include "multiplayer_session.h"

#ifndef MULTIPLAYER_DEBUG
#define MULTIPLAYER_DEBUG 0
#endif

#if MULTIPLAYER_DEBUG
#define MP_DEBUG(message) Serial.println(message)
#define MP_DEBUGF(...) Serial.printf(__VA_ARGS__)
#else
#define MP_DEBUG(message) do {} while (false)
#define MP_DEBUGF(...) do {} while (false)
#endif

namespace
{
// Reuse the reliable exploration command envelope for a non-spell Search.
// This value is outside the AbilityID registry and is intercepted by the host.
constexpr uint16_t EXPLORATION_SEARCH_ACTION_ID = 0xfffeu;
constexpr uint16_t EXPLORATION_DISABLE_ACTION_ID = 0xfffdu;
constexpr uint32_t INVITE_RETRY_MS = 750;
constexpr uint32_t INVITE_TIMEOUT_MS = 8000;
constexpr uint32_t TRAVEL_RESPONSE_RETRY_MS = 750;
constexpr uint32_t TRAVEL_RESPONSE_TIMEOUT_MS = 10000;
constexpr uint32_t RELIABLE_ACK_TIMEOUT_MS = 180;
constexpr uint32_t RELIABLE_SEND_GAP_MS = 15;
constexpr uint32_t ACTIVITY_LOAD_TIMEOUT_MS = 30000;
constexpr uint8_t RELIABLE_RETRY_LIMIT = 12;
constexpr uint32_t READY_RETRY_MS = 500;
constexpr uint32_t START_REPEAT_MS = 700;
constexpr uint8_t START_REPEAT_COUNT = 4;
constexpr uint32_t DEBUG_SUMMARY_INTERVAL_MS = 5000;
constexpr uint8_t WORLD_SNAPSHOT_VERSION = 8;
constexpr uint8_t DUNGEON_GRAPH_VERSION = 2;
constexpr uint8_t WORLD_ENTITY_RECORD_SIZE = 10;

enum class ActivityPhase : uint8_t
{
    NONE,
    WAITING_FOR_RESPONSES,
    LOADING,
    ACTIVE
};

enum class SyncStage : uint8_t
{
    PREPARE,
    BEGIN,
    CHARACTERS,
    GRAPH,
    DETAIL,
    WORLD,
    SPAWNS,
    COMPLETE
};

struct Participant
{
    bool invited = false;
    bool responded = false;
    bool participating = false;
    bool ready = false;
    bool characterReceived = false;
    bool spawnReceived = false;
    bool hasMoveSequence = false;
    bool startAcked = false;
    bool roomLoading = false;
    bool transferIncludesGraph = false;
    bool transitionPending = false;
    bool hasTransitionSequence = false;
    uint16_t lastMoveSequence = 0;
    uint16_t lastTransitionSequence = 0;
    uint16_t transferEpoch = 0;
    uint8_t transferRoom = NETWORK_NO_ROOM;
    uint8_t transitionEntry = 0;
    uint8_t pendingTransitionDirection = 0;
    uint8_t pendingTransitionSourceRoom = NETWORK_NO_ROOM;
    uint32_t lastTransitionRequestAt = 0;
    uint32_t roomLoadStartedAt = 0;
    PlayerSpawnPayload spawn{};
    SyncStage syncStage = SyncStage::PREPARE;
    uint8_t syncItem = 0;
    uint8_t retryCount = 0;
    bool awaitingAck = false;
    uint32_t lastSendAt = 0;
    ActivityAckPayload expectedAck{};
};

struct ActivityRuntime
{
    ActivityPhase phase = ActivityPhase::NONE;
    MultiplayerActivityType type = MultiplayerActivityType::NONE;
    uint32_t activityID = 0;
    uint16_t snapshotEpoch = 0;
    uint8_t participantMask = 0;
    uint8_t visiblePlayerMask = 0;
    PlayerID localPlayerID = INVALID_PLAYER_ID;
    uint8_t currentRoom = NETWORK_NO_ROOM;
    uint8_t partyAnchorRoom = NETWORK_NO_ROOM;
    uint8_t transitionEntry = 0;
    uint16_t localMovementSequence = 0;
    uint16_t nextSharedMessageSequence = 1;
    uint16_t lastSharedMessageSequence = 0;
    bool hasSharedMessageSequence = false;
    uint32_t phaseStartedAt = 0;
    uint32_t lastInviteAt = 0;
    uint32_t lastReadyAt = 0;
    uint32_t lastStartAt = 0;
    uint32_t lastReliableSendAt = 0;
    uint32_t travelResponseStartedAt = 0;
    uint32_t lastTravelResponseAt = 0;
    uint32_t lastLoadDebugAt = 0;
    uint32_t lastDebugSummaryAt = 0;
    uint8_t startRepeatsRemaining = 0;
    PlayerID nextTransferPlayer = 1;
    bool pendingInvite = false;
    bool pendingInviteAccepted = false;
    bool pendingInviteDeclined = false;
    bool graphApplied = false;
    bool detailApplied = false;
    bool worldApplied = false;
    bool beginReceived = false;
    bool clientRoomLoading = false;
    uint8_t expectedGraphChunks = 0;
    uint8_t expectedDetailChunks = 0;
    uint8_t expectedWorldChunks = 0;
    char pendingHostName[NETWORK_PLAYER_NAME_SIZE] = {};
    Participant participants[MAX_MULTIPLAYER_PLAYERS] = {};
    uint16_t roomRevisions[NETWORK_MAX_DUNGEON_ROOMS] = {};
    BoundedSnapshotReceiver snapshotReceiver{};
};

struct MultiplayerCombatSlot
{
    MultiplayerInitiativeEntry initiative{};
    uint8_t movementRemaining = 0;
    bool moveActionUsed = false;
    bool standardActionUsed = false;
    bool fullDefense = false;
    bool initialUnawareTurn = false;
    bool supernaturalProcessed = false;
};

struct ExplorationAbilityNetworkState
{
    uint16_t localSequence = 0;
    uint16_t pendingSequence = 0;
    uint16_t lastSequence[MAX_MULTIPLAYER_PLAYERS] = {};
    uint32_t lastCommandAt = 0;
    uint8_t hasSequenceMask = 0;
    uint8_t resultReadyMask = 0;
    uint8_t lastResult[MAX_MULTIPLAYER_PLAYERS] = {};
    uint8_t lastDetail[MAX_MULTIPLAYER_PLAYERS] = {};
    uint16_t lastActionEvent[MAX_MULTIPLAYER_PLAYERS] = {};
    uint8_t hasActionEventMask = 0;
    uint8_t retryCount = 0;
    uint8_t pendingSize = 0;
    uint8_t pendingBytes[EXPLORATION_ABILITY_COMMAND_PAYLOAD_SIZE] = {};
};

struct MultiplayerCombatRuntime
{
    bool active = false;
    bool ending = false;
    bool openingAbilityPending = false;
    PlayerID openingAbilityPlayerID = INVALID_PLAYER_ID;
    uint16_t combatID = 0;
    uint16_t nextEventSequence = 1;
    uint16_t lastEventSequence = 0;
    bool hasEventSequence = false;
    uint8_t combatantCount = 0;
    uint8_t currentTurnIndex = 0;
    EnemyTurnWatchdog enemyTurnWatchdog{};
    uint8_t watchdogTurnIndex = 255;
    uint16_t watchdogRound = 0;
    uint16_t removedCombatantsPending = 0;
    uint16_t round = 1;
    uint16_t localActionSequence = 0;
    uint16_t openingAbilitySequence = 0;
    PlayerID openingAbilitySender = INVALID_PLAYER_ID;
    MultiplayerCombatActionRequestPayload openingAbilityRequest{};
    uint16_t lastActionSequence[MAX_MULTIPLAYER_PLAYERS] = {};
    bool hasActionSequence[MAX_MULTIPLAYER_PLAYERS] = {};
    MultiplayerCombatSlot slots[MAX_COMBATANTS] = {};
    NetworkPacketType pendingPacketType = NetworkPacketType::ERROR_PACKET;
    uint16_t pendingEventSequence = 0;
    uint8_t pendingPlayerMask = 0;
    uint8_t retryCount = 0;
    uint32_t lastSendAt = 0;
    uint16_t pendingSize = 0;
    uint8_t pendingBytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    uint8_t pendingReinforcementRoom = NETWORK_NO_ROOM;
    ExplorationAbilityNetworkState explorationAbility{};
#if MULTIPLAYER_DEBUG
    uint8_t snapshotRetries = 0;
    uint8_t snapshotChunkDuplicates = 0;
    uint8_t snapshotChunkRejects = 0;
#endif
};

struct MultiplayerRoomEffectState
{
    bool initialized = false;
    MapEffect effects[MAX_MAP_EFFECTS] = {};
};

ActivityRuntime runtime;
NetworkCharacterState* participantCharacters = nullptr;
MultiplayerCombatRuntime* multiplayerCombat = nullptr;
MultiplayerRoomEffectState* multiplayerRoomEffects = nullptr;

void resetCombatRuntime()
{
    if (multiplayerCombat == nullptr) return;
    memset(multiplayerCombat, 0, sizeof(*multiplayerCombat));
    multiplayerCombat->openingAbilityPlayerID = INVALID_PLAYER_ID;
    multiplayerCombat->nextEventSequence = 1;
    multiplayerCombat->round = 1;
    multiplayerCombat->openingAbilitySender = INVALID_PLAYER_ID;
    multiplayerCombat->pendingPacketType = NetworkPacketType::ERROR_PACKET;
}

void resetCombatRuntimePreservingExplorationAbility()
{
    if (multiplayerCombat == nullptr) return;
    const ExplorationAbilityNetworkState explorationAbility =
        multiplayerCombat->explorationAbility;
    resetCombatRuntime();
    multiplayerCombat->explorationAbility = explorationAbility;
}

const MultiplayerCombatantRef* currentCombatRef();
Entity* resolveVisibleCombatant(const MultiplayerCombatantRef& reference);
void processExplorationAbilityCommand(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize);
void processExplorationAbilityResult(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize);
void processExplorationActionEvent(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize);

NetworkCharacterState& participantCharacter(PlayerID playerID)
{
    return participantCharacters[playerID];
}

class BufferWriter
{
public:
    BufferWriter(uint8_t* destination, size_t capacity)
        : destination(destination), capacity(capacity) {}

    bool u8(uint8_t value)
    {
        if (position >= capacity) return false;
        destination[position++] = value;
        return true;
    }

    bool u16(uint16_t value)
    {
        return u8(static_cast<uint8_t>(value)) &&
               u8(static_cast<uint8_t>(value >> 8));
    }

    size_t size() const { return position; }

private:
    uint8_t* destination;
    size_t capacity;
    size_t position = 0;
};

class BufferReader
{
public:
    BufferReader(const uint8_t* source, size_t size)
        : source(source), sizeValue(size) {}

    bool u8(uint8_t& value)
    {
        if (position >= sizeValue) return false;
        value = source[position++];
        return true;
    }

    bool u16(uint16_t& value)
    {
        uint8_t low = 0;
        uint8_t high = 0;
        if (!u8(low) || !u8(high)) return false;
        value = static_cast<uint16_t>(low) |
                (static_cast<uint16_t>(high) << 8);
        return true;
    }

    bool finished() const { return position == sizeValue; }

private:
    const uint8_t* source;
    size_t sizeValue;
    size_t position = 0;
};

uint8_t playerBit(PlayerID playerID)
{
    return isValidPlayerID(playerID)
        ? static_cast<uint8_t>(1u << playerID) : 0;
}

bool elapsed(uint32_t now, uint32_t then, uint32_t interval)
{
    return static_cast<uint32_t>(now - then) >= interval;
}

bool isParticipant(PlayerID playerID)
{
    return isValidPlayerID(playerID) &&
           (runtime.participantMask & playerBit(playerID)) != 0;
}

uint8_t getPlayersInRoomMask(uint8_t roomID)
{
    uint8_t result = 0;
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        if (isParticipant(playerID) &&
            runtime.participants[playerID].spawn.roomID == roomID)
            result |= playerBit(playerID);
    return result;
}

uint8_t getCurrentRoomID()
{
    return runtime.type == MultiplayerActivityType::DUNGEON
        ? dungeon.currentRoom : NETWORK_NO_ROOM;
}

uint8_t getCombatRoomID()
{
    return runtime.type == MultiplayerActivityType::FOREST
        ? 0 : getCurrentRoomID();
}

void resetActivityState()
{
    runtime = ActivityRuntime{};
    resetCombatRuntime();
    if (multiplayerRoomEffects != nullptr)
        memset(multiplayerRoomEffects, 0,
               sizeof(MultiplayerRoomEffectState) *
               NETWORK_MAX_DUNGEON_ROOMS);
}

void setFullMapRedraw()
{
    backgroundNeedsRedraw = true;
    redrawType = REDRAW_FULL;
    needsRedraw = true;
}

void copyCharacterToNetwork(
    PlayerID playerID,
    const Character& source,
    NetworkCharacterState& destination)
{
    destination = NetworkCharacterState{};
    destination.playerID = playerID;
    strncpy(destination.displayName,
            getCharacterName(source),
            NETWORK_PLAYER_NAME_SIZE - 1);
    destination.characterClass = static_cast<uint8_t>(source.characterClass);
    destination.level = source.level;
    destination.currentHP = static_cast<int16_t>(source.health.currentHP);
    destination.maxHP = static_cast<int16_t>(source.health.maxHP);
    destination.abilityScores[0] = source.abilities.strength;
    destination.abilityScores[1] = source.abilities.dexterity;
    destination.abilityScores[2] = source.abilities.constitution;
    destination.abilityScores[3] = source.abilities.intelligence;
    destination.abilityScores[4] = source.abilities.wisdom;
    destination.abilityScores[5] = source.abilities.charisma;
    destination.speed = source.speed;
    destination.characterState = static_cast<uint8_t>(source.state);
    destination.currentMP = static_cast<int16_t>(source.magic.currentMP);
    destination.maxMP = static_cast<int16_t>(source.magic.maxMP);
    destination.initiative = source.initiative;
    destination.trainedWeaponGroup =
        static_cast<uint8_t>(source.trainedWeaponGroup);
    destination.channelEnergyCurrent =
        source.classAbilities.channelEnergyCurrent;
    destination.channelEnergyMax = source.classAbilities.channelEnergyMax;
    const EquipmentSlot networkSlots[NETWORK_COMBAT_EQUIPMENT_SLOTS] = {
        SLOT_MELEE_WEAPON, SLOT_RANGED_WEAPON, SLOT_SHIELD, SLOT_ARMOR};
    for (uint8_t index = 0; index < NETWORK_COMBAT_EQUIPMENT_SLOTS; ++index)
    {
        const ItemInstance& item = source.equipment.equipped[networkSlots[index]];
        destination.equipment[index].itemID = static_cast<uint8_t>(item.itemID);
        destination.equipment[index].enhancementBonus = item.enhancementBonus;
        destination.equipment[index].weaponProperties = item.weaponProperties;
    }
    destination.knownAbilityCount = source.magic.knownAbilityCount <
        NETWORK_KNOWN_ABILITY_CAPACITY ? source.magic.knownAbilityCount :
        NETWORK_KNOWN_ABILITY_CAPACITY;
    for (uint8_t index = 0; index < destination.knownAbilityCount; ++index)
        destination.knownAbilities[index] =
            static_cast<uint16_t>(source.magic.knownAbilities[index]);
    destination.conditionCount = source.conditions.count <
        NETWORK_CONDITION_CAPACITY ? source.conditions.count :
        NETWORK_CONDITION_CAPACITY;
    for (uint8_t index = 0; index < destination.conditionCount; ++index)
    {
        const Condition& condition = source.conditions.conditions[index];
        destination.conditions[index].type =
            static_cast<uint8_t>(condition.type);
        destination.conditions[index].value =
            static_cast<int16_t>(condition.value);
        destination.conditions[index].roundsRemaining =
            static_cast<int16_t>(condition.roundsRemaining);
    }
}

void applyNetworkCharacter(
    const NetworkCharacterState& source,
    Character& destination)
{
    destination = Character{};
    setCharacterName(destination, source.displayName);
    destination.characterClass =
        static_cast<CharacterClass>(source.characterClass);
    destination.team = TEAM_PLAYER;
    destination.state = source.characterState <= STATE_TURNED
        ? static_cast<CharacterState>(source.characterState)
        : (source.currentHP > 0 ? STATE_ALIVE : STATE_UNCONSCIOUS);
    destination.level = source.level;
    destination.health.currentHP = source.currentHP;
    destination.health.maxHP = source.maxHP;
    destination.abilities.strength = source.abilityScores[0];
    destination.abilities.dexterity = source.abilityScores[1];
    destination.abilities.constitution = source.abilityScores[2];
    destination.abilities.intelligence = source.abilityScores[3];
    destination.abilities.wisdom = source.abilityScores[4];
    destination.abilities.charisma = source.abilityScores[5];
    destination.speed = source.speed;
    destination.magic.currentMP = source.currentMP;
    destination.magic.maxMP = source.maxMP;
    destination.initiative = source.initiative;
    destination.trainedWeaponGroup =
        static_cast<WeaponGroup>(source.trainedWeaponGroup);
    destination.classAbilities.channelEnergyCurrent =
        source.channelEnergyCurrent;
    destination.classAbilities.channelEnergyMax = source.channelEnergyMax;
    const EquipmentSlot networkSlots[NETWORK_COMBAT_EQUIPMENT_SLOTS] = {
        SLOT_MELEE_WEAPON, SLOT_RANGED_WEAPON, SLOT_SHIELD, SLOT_ARMOR};
    for (uint8_t index = 0; index < NETWORK_COMBAT_EQUIPMENT_SLOTS; ++index)
    {
        const NetworkCharacterState::EquipmentItem& item =
            source.equipment[index];
        if (item.itemID >= ITEM_COUNT) continue;
        destination.equipment.equipped[networkSlots[index]] = {
            static_cast<ItemID>(item.itemID), item.enhancementBonus,
            item.weaponProperties};
    }
    destination.magic.knownAbilityCount = source.knownAbilityCount <
        MAX_KNOWN_ABILITIES ? source.knownAbilityCount : MAX_KNOWN_ABILITIES;
    for (uint8_t index = 0;
         index < destination.magic.knownAbilityCount; ++index)
        if (source.knownAbilities[index] < ABILITY_MAX)
            destination.magic.knownAbilities[index] =
                static_cast<AbilityID>(source.knownAbilities[index]);
    for (uint8_t index = 0; index < source.conditionCount; ++index)
    {
        const NetworkCharacterState::ConditionState& condition =
            source.conditions[index];
        if (condition.type == CONDITION_NONE ||
            condition.type >= CONDITION_MAX) continue;
        addCondition(destination, static_cast<ConditionType>(condition.type),
                     condition.value, condition.roundsRemaining);
    }
}

bool sendToPlayer(
    PlayerID destination,
    NetworkPacketType packetType,
    const uint8_t* payload,
    size_t payloadSize,
    uint8_t flags = NETWORK_FLAG_CONTROL_EVENT)
{
    return multiplayerSession.sendGameplayPacketToPlayer(
        destination, packetType, payload, payloadSize, flags);
}

bool sendToHost(
    NetworkPacketType packetType,
    const uint8_t* payload,
    size_t payloadSize,
    uint8_t flags = NETWORK_FLAG_CONTROL_EVENT)
{
    return multiplayerSession.sendGameplayPacketToHost(
        packetType, payload, payloadSize, flags);
}

bool sendActivityReady(bool roomReady = false)
{
    ActivityReadyPayload ready{};
    ready.activityID = runtime.activityID;
    ready.snapshotEpoch = runtime.snapshotEpoch;
    uint8_t bytes[16] = {};
    size_t size = 0;
    return encodeActivityReady(ready, bytes, sizeof(bytes), size) &&
           sendToHost(roomReady ? NetworkPacketType::ROOM_READY
                                : NetworkPacketType::ACTIVITY_READY,
                      bytes, size);
}

bool tileIsValidSpawn(int x, int y)
{
    if (!isInsideActiveMap(x, y)) return false;
    const TileType tile = getActiveMapTile(x, y);
    if (gameState == GAME_FOREST)
    {
        if (tile == TILE_TREE || tile == TILE_WATER || tile == TILE_VOID)
            return false;
    }
    else if (gameState == GAME_DUNGEON)
    {
        if (!isDungeonFloorTerrain(tile)) return false;
        const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
        const TrapInstance* trap = getTrapAt(room, x, y);
        if (trap != nullptr && isTrapActive(*trap)) return false;
        if (getDungeonFurnitureAt(room, x, y) != nullptr) return false;
    }
    else
        return false;

    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    return entities != nullptr && getEntityAt(
        entities, count, static_cast<uint8_t>(x), static_cast<uint8_t>(y)) == nullptr;
}

bool activeMapSpawnPredicate(int x, int y, void*)
{
    return tileIsValidSpawn(x, y);
}

bool findSpawnNear(int originX, int originY, uint8_t& resultX, uint8_t& resultY)
{
    return findDeterministicMultiplayerSpawn(
        static_cast<uint8_t>(getActiveMapWidth()),
        static_cast<uint8_t>(getActiveMapHeight()),
        originX, originY, activeMapSpawnPredicate, nullptr, resultX, resultY);
}

Entity* spawnPlayerFromState(
    const NetworkCharacterState& character,
    uint8_t x,
    uint8_t y)
{
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    if (entities == nullptr) return nullptr;

    Entity* existing = getPlayerEntityByOwner(
        entities, entityCount, character.playerID);
    if (existing != nullptr)
    {
        existing->x = x;
        existing->y = y;
        if (character.playerID == runtime.localPlayerID)
            existing->character = player;
        else
            applyNetworkCharacter(character, existing->character);
        existing->character.team = TEAM_PLAYER;
        existing->sprite = getPlayerSprite(existing->character.characterClass);
        return existing;
    }

    uint8_t* count = gameState == GAME_FOREST
        ? &forestEntityCount : &dungeon.entityCount;
    if (*count >= MAX_ENTITIES) return nullptr;
    Entity* result = &entities[(*count)++];
    *result = Entity{};
    result->active = true;
    result->type = ENTITY_PLAYER;
    result->x = x;
    result->y = y;
    result->ownerPlayerID = character.playerID;
    if (character.playerID == runtime.localPlayerID)
        result->character = player;
    else
        applyNetworkCharacter(character, result->character);
    result->character.team = TEAM_PLAYER;
    result->sprite = getPlayerSprite(result->character.characterClass);
    return result;
}

void removePlayerEntity(PlayerID playerID)
{
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    if (entities == nullptr) return;
    Entity* entity = getPlayerEntityByOwner(entities, count, playerID);
    if (entity == nullptr) return;
    markEntityFootprintDirty(*entity);
    removeEntity(*entity);
}

void refreshHostParticipantCharacters()
{
    if (!multiplayerSession.isHost()) return;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    if (entities == nullptr) return;
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID) ||
            runtime.participants[playerID].spawn.roomID != getCurrentRoomID())
            continue;
        Entity* entity = getPlayerEntityByOwner(entities, count, playerID);
        if (entity != nullptr)
            copyCharacterToNetwork(
                playerID, entity->character,
                participantCharacter(playerID));
    }
}

bool spawnHostParticipants()
{
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    if (entities == nullptr) return false;
    Entity* host = getPlayerEntity(entities, count);
    if (host == nullptr) return false;

    host->ownerPlayerID = HOST_PLAYER_ID;
    copyCharacterToNetwork(HOST_PLAYER_ID, host->character,
                           participantCharacter(HOST_PLAYER_ID));
    runtime.participants[HOST_PLAYER_ID].characterReceived = true;
    runtime.participants[HOST_PLAYER_ID].participating = true;
    runtime.participants[HOST_PLAYER_ID].ready = true;
    PlayerSpawnPayload& hostSpawn =
        runtime.participants[HOST_PLAYER_ID].spawn;
    hostSpawn.activityID = runtime.activityID;
    hostSpawn.playerID = HOST_PLAYER_ID;
    hostSpawn.roomID = getCurrentRoomID();
    hostSpawn.x = host->x;
    hostSpawn.y = host->y;
    runtime.participants[HOST_PLAYER_ID].spawnReceived = true;

    const int originX = host->x;
    const int originY = host->y;
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        Participant& participant = runtime.participants[playerID];
        if (!participant.participating) continue;
        uint8_t x = 0;
        uint8_t y = 0;
        if (!findSpawnNear(originX, originY, x, y) ||
            spawnPlayerFromState(participantCharacter(playerID), x, y) == nullptr)
        {
            participant.participating = false;
            runtime.participantMask &= ~playerBit(playerID);
            continue;
        }
        participant.spawn.activityID = runtime.activityID;
        participant.spawn.playerID = playerID;
        participant.spawn.roomID = getCurrentRoomID();
        participant.spawn.x = x;
        participant.spawn.y = y;
        participant.spawnReceived = true;
    }
    return true;
}

void capturePlayersInLoadedDungeonRoom()
{
    if (!multiplayerSession.isHost() ||
        runtime.type != MultiplayerActivityType::DUNGEON ||
        dungeon.loadedRoom >= dungeon.roomCount) return;
    for (uint8_t index = 0; index < dungeon.entityCount; ++index)
    {
        Entity& entity = dungeon.activeDungeonEntities[index];
        if (!entity.active || entity.type != ENTITY_PLAYER ||
            !isParticipant(entity.ownerPlayerID)) continue;
        Participant& participant = runtime.participants[entity.ownerPlayerID];
        participant.spawn.roomID = dungeon.loadedRoom;
        participant.spawn.x = entity.x;
        participant.spawn.y = entity.y;
        copyCharacterToNetwork(entity.ownerPlayerID, entity.character,
                               participantCharacter(entity.ownerPlayerID));
        if (entity.ownerPlayerID == HOST_PLAYER_ID)
            player = entity.character;
    }
}

void checkAuthoritativeRoomCombat(PlayerID playerID)
{
    if (!multiplayerSession.isHost()) return;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    Entity* movingPlayer = entities != nullptr
        ? getPlayerEntityByOwner(entities, count, playerID) : nullptr;
    if (movingPlayer == nullptr || movingPlayer->character.state != STATE_ALIVE)
        return;
    for (uint8_t index = 0; index < count; ++index)
    {
        Entity& monster = entities[index];
        if (!monster.active || monster.type != ENTITY_MONSTER ||
            monster.character.state != STATE_ALIVE || monster.monster == nullptr)
            continue;
        const int distance = getEntityGridDistance(*movingPlayer, monster);
        const bool wasAware = monster.awareOfPlayer;
        if (distance > COMBAT_DETECTION_RANGE ||
            !tryMonsterDetectPlayer(monster, *movingPlayer)) continue;
        if (!wasAware)
        {
            char message[SHARED_MESSAGE_TEXT_SIZE] = {};
            snprintf(message, sizeof(message), "%s looks your way!",
                     getEntityName(&monster));
            publishSharedGameplayMessage(message, SharedMessageCategory::COMBAT);
        }
        startMultiplayerCombatFromCurrentRoom();
        return;
    }
}

void removeAllLoadedDungeonPlayers()
{
    for (uint8_t index = 0; index < dungeon.entityCount; ++index)
        if (dungeon.activeDungeonEntities[index].type == ENTITY_PLAYER)
            dungeon.activeDungeonEntities[index].active = false;
}

bool spawnPlayersForLoadedDungeonRoom(uint8_t roomID)
{
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID)) continue;
        const Participant& participant = runtime.participants[playerID];
        if (participant.spawn.roomID != roomID) continue;
        Entity* actor = spawnPlayerFromState(participantCharacter(playerID),
                                             participant.spawn.x,
                                             participant.spawn.y);
        if (!actor) return false;
        fitFlightToRoom(*actor, dungeon.rooms[roomID].map);
    }
    return true;
}

void captureMultiplayerRoomEffects(uint8_t roomID)
{
    if (multiplayerRoomEffects == nullptr ||
        roomID >= NETWORK_MAX_DUNGEON_ROOMS) return;
    MultiplayerRoomEffectState& state = multiplayerRoomEffects[roomID];
    memcpy(state.effects, activeMapEffects, sizeof(state.effects));
    state.initialized = true;
}

void restoreMultiplayerRoomEffects(uint8_t roomID)
{
    clearMapEffects();
    if (multiplayerRoomEffects == nullptr ||
        roomID >= NETWORK_MAX_DUNGEON_ROOMS ||
        !multiplayerRoomEffects[roomID].initialized) return;
    memcpy(activeMapEffects, multiplayerRoomEffects[roomID].effects,
           sizeof(multiplayerRoomEffects[roomID].effects));
}

bool activateAuthoritativeDungeonRoom(
    uint8_t roomID,
    RoomEntry entry,
    PlayerID enteringPlayer = INVALID_PLAYER_ID)
{
    if (!multiplayerSession.isHost() || roomID >= dungeon.roomCount)
        return false;
    if (dungeon.loadedRoom == roomID)
        return true;

    capturePlayersInLoadedDungeonRoom();
    if (dungeon.loadedRoom < NETWORK_MAX_DUNGEON_ROOMS)
        captureMultiplayerRoomEffects(dungeon.loadedRoom);
    const bool hostWasInLoadedRoom = isParticipant(HOST_PLAYER_ID) &&
        runtime.participants[HOST_PLAYER_ID].spawn.roomID == dungeon.loadedRoom;
    if (!hostWasInLoadedRoom) removeAllLoadedDungeonPlayers();

    dungeon.currentRoom = roomID;
    if (!loadRoom(dungeon, entry)) return false;
    restoreMultiplayerRoomEffects(roomID);
    Entity* attached = getPlayerEntity(
        dungeon.activeDungeonEntities, dungeon.entityCount);
    uint8_t entryX = attached != nullptr ? attached->x : ROOM_WIDTH / 2;
    uint8_t entryY = attached != nullptr ? attached->y : ROOM_HEIGHT / 2;
    removeAllLoadedDungeonPlayers();

    if (isValidPlayerID(enteringPlayer))
    {
        Participant& participant = runtime.participants[enteringPlayer];
        participant.spawn.roomID = roomID;
        participant.spawn.x = entryX;
        participant.spawn.y = entryY;
    }
    return spawnPlayersForLoadedDungeonRoom(roomID);
}

bool restoreHostDungeonRoom()
{
    const uint8_t hostRoom = runtime.participants[HOST_PLAYER_ID].spawn.roomID;
    if (hostRoom >= dungeon.roomCount) return false;
    return activateAuthoritativeDungeonRoom(hostRoom, ENTRY_START);
}

void rejectPartyRoomTransition(PlayerID movingPlayer);
PartyCohesionDecision evaluateMultiplayerRoomTransition(
    PlayerID movingPlayer,
    uint8_t destinationRoom);

bool resolvePlayerDoorTransition(
    PlayerID playerID,
    Direction direction,
    uint8_t& destinationRoom,
    RoomEntry& entry)
{
    if (dungeon.currentRoom >= dungeon.roomCount || direction >= 8)
        return false;
    Entity* movingPlayer = getPlayerEntityByOwner(
        dungeon.activeDungeonEntities, dungeon.entityCount, playerID);
    if (movingPlayer == nullptr) return false;
    const int targetX = movingPlayer->x + directionOffsets[direction].dx;
    const int targetY = movingPlayer->y + directionOffsets[direction].dy;
    if (targetX < 0 || targetX >= ROOM_WIDTH ||
        targetY < 0 || targetY >= ROOM_HEIGHT ||
        dungeon.rooms[dungeon.currentRoom].map.tiles[targetY][targetX] !=
            TILE_DOOR) return false;

    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    Direction doorDirection = DIR_NORTH;
    destinationRoom = NETWORK_NO_ROOM;
    if (targetY == 0)
    {
        destinationRoom = room.north;
        doorDirection = DIR_NORTH;
        entry = ENTRY_SOUTH;
    }
    else if (targetY == ROOM_HEIGHT - 1)
    {
        destinationRoom = room.south;
        doorDirection = DIR_SOUTH;
        entry = ENTRY_NORTH;
    }
    else if (targetX == 0)
    {
        destinationRoom = room.west;
        doorDirection = DIR_WEST;
        entry = ENTRY_EAST;
    }
    else if (targetX == ROOM_WIDTH - 1)
    {
        destinationRoom = room.east;
        doorDirection = DIR_EAST;
        entry = ENTRY_WEST;
    }
    if (destinationRoom >= dungeon.roomCount) return false;
    const PartyCohesionDecision cohesion =
        evaluateMultiplayerRoomTransition(playerID, destinationRoom);
    runtime.partyAnchorRoom = cohesion.currentAnchor;
    if (!cohesion.allowed)
    {
        rejectPartyRoomTransition(playerID);
        return false;
    }
    if (!tryUnlockCurrentRiddleExit(doorDirection) ||
        !tryUnlockCurrentBellExit(doorDirection) ||
        !tryUnlockCurrentNumberPuzzleExit(doorDirection) ||
        !tryUnlockCurrentBrazierPuzzleExit(doorDirection)) return false;
    if (dungeon.currentRoom == dungeon.bossRoom &&
        destinationRoom == dungeon.treasureRoom &&
        !dungeon.rooms[dungeon.bossRoom].completed) return false;
    return true;
}

bool encodeDungeonGraph(uint8_t* destination, size_t capacity, size_t& size)
{
    BufferWriter writer(destination, capacity);
    if (!writer.u8(DUNGEON_GRAPH_VERSION) || !writer.u8(dungeon.roomCount) ||
        !writer.u8(dungeon.bossRoom) || !writer.u8(dungeon.treasureRoom) ||
        !writer.u8(dungeon.riddleRoom) ||
        !writer.u8(static_cast<uint8_t>(dungeon.encounterTheme)) ||
        !writer.u8(dungeon.hasRubbleTheme ? 1 : 0) ||
        !writer.u8(dungeon.encounterLevel)) return false;

    for (uint8_t roomID = 0; roomID < dungeon.roomCount; ++roomID)
    {
        const DungeonRoom& room = dungeon.rooms[roomID];
        if (!writer.u8(roomID) ||
            !writer.u8(static_cast<uint8_t>(room.type)) ||
            !writer.u8(static_cast<uint8_t>(room.puzzleType)) ||
            !writer.u8(static_cast<uint8_t>(room.encounterTheme)) ||
            !writer.u8(static_cast<uint8_t>(room.shape)) ||
            !writer.u8((room.discovered ? 1 : 0) |
                       (room.completed ? 2 : 0)) ||
            !writer.u8(room.north) || !writer.u8(room.east) ||
            !writer.u8(room.south) || !writer.u8(room.west) ||
            !writer.u8(static_cast<uint8_t>(room.dungeonX)) ||
            !writer.u8(static_cast<uint8_t>(room.dungeonY)) ||
            !writer.u8(room.connectionCount)) return false;
        for (uint8_t index = 0; index < MAX_ROOM_CONNECTIONS; ++index)
        {
            const RoomConnection& connection = room.connections[index];
            if (!writer.u8(static_cast<uint8_t>(connection.direction)) ||
                !writer.u8(connection.x) || !writer.u8(connection.y))
                return false;
        }
    }
    size = writer.size();
    return true;
}

bool applyDungeonGraph(const uint8_t* source, size_t size)
{
    BufferReader reader(source, size);
    uint8_t version = 0;
    uint8_t roomCount = 0;
    uint8_t encounterTheme = 0;
    uint8_t rubble = 0;
    uint8_t encounterLevel = 1;
    if (!reader.u8(version) || (version != 1 &&
                                version != DUNGEON_GRAPH_VERSION) ||
        !reader.u8(roomCount) || roomCount < MIN_DUNGEON_ROOMS ||
        roomCount > MAX_DUNGEON_ROOMS)
        return false;

    resetDungeonRun(dungeon);
    dungeon.roomCount = roomCount;
    if (!reader.u8(dungeon.bossRoom) ||
        !reader.u8(dungeon.treasureRoom) || !reader.u8(dungeon.riddleRoom) ||
        !reader.u8(encounterTheme) || !reader.u8(rubble) ||
        (version >= 2 && !reader.u8(encounterLevel))) return false;
    if (dungeon.bossRoom >= roomCount || dungeon.treasureRoom >= roomCount ||
        dungeon.riddleRoom >= roomCount ||
        (encounterTheme != ENCOUNTER_NONE &&
         getDungeonThemeDefinition(
             static_cast<EncounterTheme>(encounterTheme)) == nullptr) ||
        rubble > 1 || encounterLevel < 1 ||
        encounterLevel > MAX_CHARACTER_LEVEL)
        return false;
    dungeon.encounterTheme = static_cast<EncounterTheme>(encounterTheme);
    dungeon.encounterLevel = encounterLevel;
    dungeon.hasRubbleTheme = rubble != 0;
    dungeon.runActive = true;

    for (uint8_t expectedRoom = 0; expectedRoom < roomCount; ++expectedRoom)
    {
        uint8_t roomID = 0;
        uint8_t roomType = 0;
        uint8_t puzzleType = 0;
        uint8_t theme = 0;
        uint8_t shape = 0;
        uint8_t flags = 0;
        uint8_t x = 0;
        uint8_t y = 0;
        uint8_t connectionCount = 0;
        DungeonRoom& room = dungeon.rooms[expectedRoom];
        if (!reader.u8(roomID) || roomID != expectedRoom ||
            !reader.u8(roomType) || !reader.u8(puzzleType) ||
            !reader.u8(theme) || !reader.u8(shape) || !reader.u8(flags) ||
            !reader.u8(room.north) || !reader.u8(room.east) ||
            !reader.u8(room.south) || !reader.u8(room.west) ||
            !reader.u8(x) || !reader.u8(y) ||
            !reader.u8(connectionCount) ||
            roomType > ROOM_BOSS ||
            (theme != ENCOUNTER_NONE &&
             getDungeonThemeDefinition(
                 static_cast<EncounterTheme>(theme)) == nullptr) ||
            connectionCount > MAX_ROOM_CONNECTIONS)
            return false;
        room.type = static_cast<RoomType>(roomType);
        room.puzzleType = static_cast<DungeonPuzzleType>(puzzleType);
        room.encounterTheme = static_cast<EncounterTheme>(theme);
        room.shape = static_cast<RoomShape>(shape);
        room.discovered = (flags & 1) != 0;
        room.completed = (flags & 2) != 0;
        room.dungeonX = static_cast<int8_t>(x);
        room.dungeonY = static_cast<int8_t>(y);
        room.connectionCount = connectionCount;
        for (uint8_t index = 0; index < MAX_ROOM_CONNECTIONS; ++index)
        {
            uint8_t direction = 0;
            if (!reader.u8(direction) ||
                !reader.u8(room.connections[index].x) ||
                !reader.u8(room.connections[index].y) || direction > DIR_WEST)
                return false;
            room.connections[index].direction = static_cast<Direction>(direction);
        }
    }
    return reader.finished();
}

bool encodeRoomDetailSnapshot(uint8_t* destination, size_t capacity, size_t& size)
{
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    BufferWriter writer(destination, capacity);
    if (!writer.u8(8)) return false;

    uint8_t trapCount = 0;
    const auto publicTrap = [](const TrapInstance& trap) {
        return trap.id != TRAP_NONE && (trap.discovered ||
            trap.triggered || trap.disabled || trap.destroyed);
    };
    for (const TrapInstance& trap : room.traps)
        if (publicTrap(trap)) ++trapCount;
    if (!writer.u8(trapCount)) return false;
    for (const TrapInstance& trap : room.traps)
    {
        if (!publicTrap(trap)) continue;
        const uint8_t flags =
            (trap.discovered ? 1 : 0) | (trap.disabled ? 2 : 0) |
            (trap.triggered ? 4 : 0) | (trap.charging ? 8 : 0) |
            (trap.destroyed ? 16 : 0) |
            (trap.rogueDiscoveryAttempted ? 32 : 0) |
            (trap.manualPerceptionAttempted ? 64 : 0);
        if (!writer.u8(static_cast<uint8_t>(trap.id)) ||
            !writer.u8(static_cast<uint8_t>(trap.x)) ||
            !writer.u8(static_cast<uint8_t>(trap.y)) ||
            !writer.u8(static_cast<uint8_t>(trap.sourceX)) ||
            !writer.u8(static_cast<uint8_t>(trap.sourceY)) ||
            !writer.u8(static_cast<uint8_t>(trap.direction)) ||
            !writer.u8(trap.level) ||
            !writer.u16(static_cast<uint16_t>(trap.hp)) ||
            !writer.u8(flags) || !writer.u8(trap.chargingCombatRound) ||
            !writer.u8(static_cast<uint8_t>(trap.suspicion)) ||
            !writer.u8(trap.controlGroup)) return false;
    }

    uint8_t suspicionCount = 0;
    for (const SuspicionInstance& suspicion : room.suspicions)
        if (suspicion.type != SUSPICION_NONE) ++suspicionCount;
    if (!writer.u8(suspicionCount)) return false;
    for (const SuspicionInstance& suspicion : room.suspicions)
    {
        if (suspicion.type == SUSPICION_NONE) continue;
        if (!writer.u8(static_cast<uint8_t>(suspicion.type)) ||
            !writer.u8(static_cast<uint8_t>(suspicion.x)) ||
            !writer.u8(static_cast<uint8_t>(suspicion.y))) return false;
    }

    uint8_t furnitureCount = 0;
    for (const DungeonFurnitureInstance& furniture : room.furniture)
        if (furniture.type != FURNITURE_NONE) ++furnitureCount;
    if (!writer.u8(furnitureCount)) return false;
    for (const DungeonFurnitureInstance& furniture : room.furniture)
    {
        if (furniture.type == FURNITURE_NONE) continue;
        if (!writer.u8(static_cast<uint8_t>(furniture.type)) ||
            !writer.u8(static_cast<uint8_t>(furniture.x)) ||
            !writer.u8(static_cast<uint8_t>(furniture.y)) ||
            !writer.u16(static_cast<uint16_t>(furniture.hp)) ||
            !writer.u8(furniture.mimicDetected ? 1 : 0)) return false;
    }

    if (!writer.u8(static_cast<uint8_t>(room.fountain.x)) ||
        !writer.u8(static_cast<uint8_t>(room.fountain.y)) ||
        !writer.u8((room.fountain.active ? 1 : 0) |
                   (room.fountain.used ? 2 : 0))) return false;

    if (!writer.u8((room.completed ? 1 : 0) |
                   (room.puzzleBypassed ? 2 : 0)) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.id)) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.x)) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.y)) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.riddle.id)))
        return false;
    for (uint8_t answer : room.npcSpawn.riddle.answerOrder)
        if (!writer.u8(answer)) return false;
    if (!writer.u8(room.npcSpawn.riddle.selectedAnswer) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.riddle.result)) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.puzzleState)) ||
        !writer.u8(room.npcSpawn.lockedExitDirection) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.keyX)) ||
        !writer.u8(static_cast<uint8_t>(room.npcSpawn.keyY)) ||
        !writer.u8(room.npcSpawn.riddleFlags) ||
        !writer.u8(room.npcSpawn.riddleAttemptsMade) ||
        !writer.u8(room.npcSpawn.catForcedEscapeThreshold) ||
        !writer.u8(room.npcSpawn.catCatchAttempts)) return false;

    for (BellToneID tone : room.bellPuzzle.sequence)
        if (!writer.u8(static_cast<uint8_t>(tone))) return false;
    if (!writer.u8(room.bellPuzzle.sequenceLength) ||
        !writer.u8(static_cast<uint8_t>(room.bellPuzzle.progress)) ||
        !writer.u8(room.bellPuzzle.lockedExitDirection) ||
        !writer.u8(static_cast<uint8_t>(room.bellPuzzle.runeX)) ||
        !writer.u8(static_cast<uint8_t>(room.bellPuzzle.runeY)) ||
        !writer.u8(static_cast<uint8_t>(room.bellPuzzle.keyX)) ||
        !writer.u8(static_cast<uint8_t>(room.bellPuzzle.keyY))) return false;

    if (!writer.u8(room.brazierPuzzle.brazierCount) ||
        !writer.u8(room.brazierPuzzle.litMask) ||
        !writer.u8(static_cast<uint8_t>(room.brazierPuzzle.progress)) ||
        !writer.u8(room.brazierPuzzle.lockedExitDirection) ||
        !writer.u8(static_cast<uint8_t>(room.brazierPuzzle.rowX)) ||
        !writer.u8(static_cast<uint8_t>(room.brazierPuzzle.rowY)) ||
        !writer.u8(static_cast<uint8_t>(room.brazierPuzzle.rewardX)) ||
        !writer.u8(static_cast<uint8_t>(room.brazierPuzzle.rewardY)))
        return false;

    for (uint8_t digit : room.numberPuzzle.digits)
        if (!writer.u8(digit)) return false;
    if (!writer.u8(static_cast<uint8_t>(room.numberPuzzle.rule)) ||
        !writer.u8(room.numberPuzzle.clueVariant) ||
        !writer.u8(room.numberPuzzle.minimumDigit) ||
        !writer.u8(room.numberPuzzle.maximumDigit) ||
        !writer.u8(static_cast<uint8_t>(room.numberPuzzle.progress)) ||
        !writer.u8(room.numberPuzzle.lockedExitDirection) ||
        !writer.u8(room.numberPuzzle.fieldX) ||
        !writer.u8(room.numberPuzzle.fieldY) ||
        !writer.u8(room.numberPuzzle.fieldWidth) ||
        !writer.u8(room.numberPuzzle.fieldHeight) ||
        !writer.u8(static_cast<uint8_t>(room.numberPuzzle.clueX)) ||
        !writer.u8(static_cast<uint8_t>(room.numberPuzzle.clueY)) ||
        !writer.u8(static_cast<uint8_t>(room.numberPuzzle.failedX)) ||
        !writer.u8(static_cast<uint8_t>(room.numberPuzzle.failedY)) ||
        !writer.u8(room.numberPuzzle.seedA) ||
        !writer.u8(room.numberPuzzle.seedB)) return false;
    for (uint8_t digit : room.numberPuzzle.requiredSequence)
        if (!writer.u8(digit)) return false;
    if (!writer.u8(room.numberPuzzle.requiredLength)) return false;

    // Use whichever scan order best compresses the room. Broad slopes
    // and terraces run along either axis and should fit the existing buffer.
    constexpr int tileCount = ROOM_WIDTH * ROOM_HEIGHT;
    const auto tileAt = [&](int index, uint8_t order) {
        return order == 1 ? room.map.elevation[index % ROOM_HEIGHT][index / ROOM_HEIGHT] :
                            room.map.elevation[index / ROOM_WIDTH][index % ROOM_WIDTH];
    };
    int runs[2] = {1, 1};
    for (uint8_t order = 0; order < 2; ++order)
        for (int i = 1; i < tileCount; ++i)
            if (tileAt(i, order) != tileAt(i - 1, order)) ++runs[order];
    uint8_t order = runs[1] < runs[0] ? 1 : 0;
    if (runs[order] * 2 >= tileCount) order = 2;
    if (!writer.u8(order)) return false;
    if (order == 2) {
        for (int i = 0; i < tileCount; ++i)
            if (!writer.u8(tileAt(i, order))) return false;
    } else {
        for (int first = 0; first < tileCount;) {
            int past = first + 1;
            const uint8_t tile = tileAt(first, order);
            while (past < tileCount && tileAt(past, order) == tile) ++past;
            if (!writer.u8(static_cast<uint8_t>(past - first)) || !writer.u8(tile))
                return false;
            first = past;
        }
    }

    if (!writer.u8(room.map.ceilingLevel)) return false;
    uint8_t gear[1 + 3 * MAX_TERRAIN_GEAR]{};
    if (!encodeVisibleTerrainGear(room, gear)) return false;
    for (uint8_t i = 0; i < 1 + 3 * gear[0]; ++i)
        if (!writer.u8(gear[i])) return false;
    if (!writer.u8(static_cast<uint8_t>(room.map.slopeSurface))) return false;
    if (!writer.u8(dungeon.roomCount) || !writer.u8(room.type) ||
        !writer.u8(room.encounterTheme) || !writer.u8(room.shape) ||
        !writer.u8(room.dungeonX) || !writer.u8(room.dungeonY) ||
        !writer.u8(room.north) ||
        !writer.u8(room.east) || !writer.u8(room.south) || !writer.u8(room.west) ||
        !writer.u8(room.connectionCount)) return false;
    for (uint8_t i = 0; i < room.connectionCount; ++i) {
        const auto& edge = room.connections[i];
        if (!writer.u8(edge.direction) || !writer.u8(edge.x) || !writer.u8(edge.y))
            return false;
    }
    const bool revealed = room.secret.kind != SECRET_NONE &&
        room.secret.state != SECRET_HIDDEN;
    if (!writer.u8(revealed ? room.secret.kind : uint8_t(SECRET_NONE)))
        return false;
    if (revealed && (!writer.u8(room.secret.tile) ||
        !writer.u8(room.secret.state) || !writer.u8(room.secret.destination)))
        return false;
    size = writer.size();
    return true;
}

bool applyRoomDetailSnapshot(const uint8_t* source, size_t size)
{
    if (runtime.currentRoom >= MAX_ROOMS) return false;
    DungeonRoom& room = dungeon.rooms[runtime.currentRoom];
    BufferReader reader(source, size);
    uint8_t version = 0;
    uint8_t count = 0;
    if (!reader.u8(version) || (version < 2 || version > 8) ||
        (version < 8 && runtime.currentRoom >= dungeon.roomCount) ||
        !reader.u8(count) ||
        count > MAX_TRAPS_PER_ROOM) return false;
    for (TrapInstance& trap : room.traps) trap = TrapInstance{};
    for (uint8_t index = 0; index < count; ++index)
    {
        TrapInstance& trap = room.traps[index];
        uint8_t id = 0;
        uint8_t x = 0;
        uint8_t y = 0;
        uint8_t sourceX = 0;
        uint8_t sourceY = 0;
        uint8_t direction = 0;
        uint16_t hp = 0;
        uint8_t flags = 0;
        uint8_t suspicion = 0;
        if (!reader.u8(id) || !reader.u8(x) || !reader.u8(y) ||
            !reader.u8(sourceX) || !reader.u8(sourceY) ||
            !reader.u8(direction) || !reader.u8(trap.level) ||
            !reader.u16(hp) || !reader.u8(flags) ||
            !reader.u8(trap.chargingCombatRound) ||
            !reader.u8(suspicion) || !reader.u8(trap.controlGroup) ||
            id > TRAP_WEAK_LEDGE || direction >= 8 ||
            suspicion > SUSPICION_DISTURBED_DUST) return false;
        trap.id = static_cast<TrapID>(id);
        trap.x = static_cast<int8_t>(x);
        trap.y = static_cast<int8_t>(y);
        trap.sourceX = static_cast<int8_t>(sourceX);
        trap.sourceY = static_cast<int8_t>(sourceY);
        trap.direction = static_cast<Direction>(direction);
        trap.hp = static_cast<int16_t>(hp);
        trap.discovered = (flags & 1) != 0;
        trap.disabled = (flags & 2) != 0;
        trap.triggered = (flags & 4) != 0;
        trap.charging = (flags & 8) != 0;
        trap.destroyed = (flags & 16) != 0;
        trap.rogueDiscoveryAttempted = (flags & 32) != 0;
        trap.manualPerceptionAttempted = (flags & 64) != 0;
        trap.suspicion = static_cast<SuspicionType>(suspicion);
        trap.chargingUntilMillis = 0;
    }

    if (!reader.u8(count) || count > MAX_SUSPICIONS_PER_ROOM) return false;
    for (SuspicionInstance& suspicion : room.suspicions)
        suspicion = SuspicionInstance{};
    for (uint8_t index = 0; index < count; ++index)
    {
        uint8_t type = 0;
        uint8_t x = 0;
        uint8_t y = 0;
        if (!reader.u8(type) || !reader.u8(x) || !reader.u8(y) ||
            type > SUSPICION_DISTURBED_DUST) return false;
        room.suspicions[index].type = static_cast<SuspicionType>(type);
        room.suspicions[index].x = static_cast<int8_t>(x);
        room.suspicions[index].y = static_cast<int8_t>(y);
    }

    if (!reader.u8(count) || count > MAX_FURNITURE_PER_ROOM) return false;
    for (DungeonFurnitureInstance& furniture : room.furniture)
    {
        if (furniture.type != FURNITURE_NONE && furniture.x >= 0 &&
            furniture.x < ROOM_WIDTH && furniture.y >= 0 &&
            furniture.y < ROOM_HEIGHT)
        {
            room.map.tiles[furniture.y][furniture.x] = TILE_FLOOR;
        }
        furniture = DungeonFurnitureInstance{};
    }
    for (uint8_t index = 0; index < count; ++index)
    {
        uint8_t type = 0;
        uint8_t x = 0;
        uint8_t y = 0;
        uint16_t hp = 0;
        uint8_t furnitureFlags = 0;
        if (!reader.u8(type) || !reader.u8(x) || !reader.u8(y) ||
            !reader.u16(hp) ||
            (version >= 3 && !reader.u8(furnitureFlags)) ||
            type > FURNITURE_WOODEN_DRAWERS || furnitureFlags > 1) return false;
        room.furniture[index].type = static_cast<DungeonFurnitureType>(type);
        room.furniture[index].x = static_cast<int8_t>(x);
        room.furniture[index].y = static_cast<int8_t>(y);
        room.furniture[index].hp = static_cast<int16_t>(hp);
        room.furniture[index].mimicDetected = (furnitureFlags & 1) != 0;
        const DungeonFurnitureDefinition* definition =
            getDungeonFurnitureDefinition(room.furniture[index].type);
        if (definition == nullptr || x >= ROOM_WIDTH || y >= ROOM_HEIGHT)
            return false;
        room.map.tiles[y][x] = definition->tile;
    }

    uint8_t fountainX = 0;
    uint8_t fountainY = 0;
    uint8_t fountainFlags = 0;
    if (!reader.u8(fountainX) || !reader.u8(fountainY) ||
        !reader.u8(fountainFlags) || fountainFlags > 3) return false;
    room.fountain.x = static_cast<int8_t>(fountainX);
    room.fountain.y = static_cast<int8_t>(fountainY);
    room.fountain.active = (fountainFlags & 1) != 0;
    room.fountain.used = (fountainFlags & 2) != 0;

    uint8_t roomFlags = 0;
    uint8_t npcID = 0;
    uint8_t npcX = 0;
    uint8_t npcY = 0;
    uint8_t riddleID = 0;
    if (!reader.u8(roomFlags) || roomFlags > 3 ||
        !reader.u8(npcID) || npcID > NPC_BERTRAM_RIDDLEMAN ||
        !reader.u8(npcX) || !reader.u8(npcY) ||
        !reader.u8(riddleID) ||
        (riddleID >= RIDDLE_COUNT && riddleID != RIDDLE_NONE))
        return false;
    if (npcID == NPC_BERTRAM_RIDDLEMAN &&
        (npcX >= ROOM_WIDTH || npcY >= ROOM_HEIGHT))
        return false;
    room.completed = (roomFlags & 1) != 0;
    room.puzzleBypassed = (roomFlags & 2) != 0;
    room.npcSpawn.id = static_cast<NPCID>(npcID);
    room.npcSpawn.x = static_cast<int8_t>(npcX);
    room.npcSpawn.y = static_cast<int8_t>(npcY);
    room.npcSpawn.riddle.id = static_cast<RiddleID>(riddleID);
    for (uint8_t& answer : room.npcSpawn.riddle.answerOrder)
        if (!reader.u8(answer) || answer >= 4) return false;
    uint8_t riddleResult = 0;
    uint8_t puzzleState = 0;
    uint8_t keyX = 0;
    uint8_t keyY = 0;
    if (!reader.u8(room.npcSpawn.riddle.selectedAnswer) ||
        (room.npcSpawn.riddle.selectedAnswer >= 4 &&
         room.npcSpawn.riddle.selectedAnswer != 255) ||
        !reader.u8(riddleResult) || riddleResult > RIDDLE_ANSWERED_CORRECT ||
        !reader.u8(puzzleState) || puzzleState > RIDDLE_ROOM_COMPLETE ||
        !reader.u8(room.npcSpawn.lockedExitDirection) ||
        room.npcSpawn.lockedExitDirection >= 8 ||
        (room.npcSpawn.lockedExitDirection & 1) != 0 ||
        !reader.u8(keyX) || !reader.u8(keyY) ||
        !reader.u8(room.npcSpawn.riddleFlags) ||
        (room.npcSpawn.riddleFlags & ~(
             RIDDLE_FLAG_BYPASS_REACTION_SHOWN |
             RIDDLE_FLAG_ATTACK_REFUSED |
             RIDDLE_FLAG_RETRY_REQUIRED |
             RIDDLE_FLAG_CAT_CHASE_ACTIVE |
             RIDDLE_FLAG_CAT_JUST_CAUGHT)) != 0 ||
        !reader.u8(room.npcSpawn.riddleAttemptsMade) ||
        room.npcSpawn.riddleAttemptsMade > MAX_RIDDLE_ATTEMPTS ||
        !reader.u8(room.npcSpawn.catForcedEscapeThreshold) ||
        !reader.u8(room.npcSpawn.catCatchAttempts)) return false;
    room.npcSpawn.riddle.result = static_cast<RiddleResult>(riddleResult);
    room.npcSpawn.puzzleState = static_cast<RiddleRoomState>(puzzleState);
    room.npcSpawn.keyX = static_cast<int8_t>(keyX);
    room.npcSpawn.keyY = static_cast<int8_t>(keyY);
    if (room.npcSpawn.id == NPC_BERTRAM_RIDDLEMAN &&
        !isValidRiddleAnswerOrder(room.npcSpawn.riddle)) return false;

    for (BellToneID& tone : room.bellPuzzle.sequence)
    {
        uint8_t value = 0;
        if (!reader.u8(value) || value >= BELL_TONE_COUNT) return false;
        tone = static_cast<BellToneID>(value);
    }
    uint8_t bellProgress = 0;
    uint8_t value = 0;
    if (!reader.u8(room.bellPuzzle.sequenceLength) ||
        room.bellPuzzle.sequenceLength > MAX_BELL_SEQUENCE ||
        !reader.u8(bellProgress) || bellProgress > BELL_PUZZLE_COMPLETE ||
        !reader.u8(room.bellPuzzle.lockedExitDirection) ||
        !reader.u8(value)) return false;
    room.bellPuzzle.progress = static_cast<BellPuzzleProgress>(bellProgress);
    room.bellPuzzle.runeX = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.bellPuzzle.runeY = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.bellPuzzle.keyX = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.bellPuzzle.keyY = static_cast<int8_t>(value);

    uint8_t brazierProgress = 0;
    if (!reader.u8(room.brazierPuzzle.brazierCount) ||
        room.brazierPuzzle.brazierCount > MAX_BRAZIER_PUZZLE_COUNT ||
        !reader.u8(room.brazierPuzzle.litMask) ||
        !reader.u8(brazierProgress) || brazierProgress > BRAZIER_PUZZLE_COMPLETE ||
        !reader.u8(room.brazierPuzzle.lockedExitDirection) ||
        !reader.u8(value)) return false;
    room.brazierPuzzle.progress =
        static_cast<BrazierPuzzleProgress>(brazierProgress);
    room.brazierPuzzle.rowX = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.brazierPuzzle.rowY = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.brazierPuzzle.rewardX = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.brazierPuzzle.rewardY = static_cast<int8_t>(value);

    for (uint8_t& digit : room.numberPuzzle.digits)
        if (!reader.u8(digit)) return false;
    uint8_t numberRule = 0;
    uint8_t numberProgress = 0;
    if (!reader.u8(numberRule) || numberRule >= NUMBER_RULE_COUNT ||
        !reader.u8(room.numberPuzzle.clueVariant) ||
        !reader.u8(room.numberPuzzle.minimumDigit) ||
        !reader.u8(room.numberPuzzle.maximumDigit) ||
        !reader.u8(numberProgress) || numberProgress > NUMBER_PUZZLE_COMPLETE ||
        !reader.u8(room.numberPuzzle.lockedExitDirection) ||
        !reader.u8(room.numberPuzzle.fieldX) ||
        !reader.u8(room.numberPuzzle.fieldY) ||
        !reader.u8(room.numberPuzzle.fieldWidth) ||
        !reader.u8(room.numberPuzzle.fieldHeight) ||
        !reader.u8(value)) return false;
    room.numberPuzzle.rule = static_cast<NumberTileRule>(numberRule);
    room.numberPuzzle.progress = static_cast<NumberPuzzleProgress>(numberProgress);
    room.numberPuzzle.clueX = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.numberPuzzle.clueY = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.numberPuzzle.failedX = static_cast<int8_t>(value);
    if (!reader.u8(value)) return false;
    room.numberPuzzle.failedY = static_cast<int8_t>(value);
    if (!reader.u8(room.numberPuzzle.seedA) ||
        !reader.u8(room.numberPuzzle.seedB)) return false;
    for (uint8_t& digit : room.numberPuzzle.requiredSequence)
        if (!reader.u8(digit)) return false;
    if (!reader.u8(room.numberPuzzle.requiredLength) ||
        room.numberPuzzle.requiredLength > NUMBER_STATEFUL_MAX_STEPS)
        return false;
    clearRoomElevation(room.map);
    if (version >= 7) {
        uint8_t order = 0;
        if (!reader.u8(order) || order > 2) return false;
        constexpr int tileCount = ROOM_WIDTH * ROOM_HEIGHT;
        for (int i = 0; i < tileCount;) {
            uint8_t amount = 1, packed = 0;
            if ((order != 2 && !reader.u8(amount)) || !reader.u8(packed) ||
                amount == 0 || i + amount > tileCount) return false;
            for (int j = 0; j < amount; ++j, ++i) {
                const int x = order == 1 ? i / ROOM_HEIGHT : i % ROOM_WIDTH;
                const int y = order == 1 ? i % ROOM_HEIGHT : i / ROOM_WIDTH;
                if (!setTileElevation(room.map, x, y, packed & 7,
                        static_cast<ElevationTransition>((packed >> 3) & 7),
                        static_cast<Direction>((packed >> 6) * 2))) return false;
            }
        }
    } else if (version >= 4) {
        uint8_t elevatedCount = 0;
        if (!reader.u8(elevatedCount) ||
            elevatedCount > ROOM_WIDTH * ROOM_HEIGHT) return false;
        for (uint8_t index = 0; index < elevatedCount; ++index) {
            uint8_t tileIndex = 0, packed = 0;
            if (!reader.u8(tileIndex) || !reader.u8(packed) ||
                tileIndex >= ROOM_WIDTH * ROOM_HEIGHT) return false;
            const uint8_t x = tileIndex % ROOM_WIDTH;
            const uint8_t y = tileIndex / ROOM_WIDTH;
            if (room.map.elevation[y][x] != 0 ||
                !setTileElevation(room.map, x, y, packed & 7,
                    static_cast<ElevationTransition>((packed >> 3) & 7),
                    static_cast<Direction>((packed >> 6) * 2))) return false;
        }
    }
    if (version >= 5 &&
        (!reader.u8(room.map.ceilingLevel) || room.map.ceilingLevel < 1 ||
         room.map.ceilingLevel > 12)) return false;
    uint8_t gear[1 + 3 * MAX_TERRAIN_GEAR]{};
    if (version >= 6) {
        if (!reader.u8(gear[0]) || gear[0] > MAX_TERRAIN_GEAR) return false;
        for (uint8_t i = 1; i < 1 + 3 * gear[0]; ++i)
            if (!reader.u8(gear[i])) return false;
    }
    if (!decodeVisibleTerrainGear(room, gear, 1 + 3 * gear[0])) return false;
    if (version >= 7) {
        uint8_t surface = 0;
        if (!reader.u8(surface) || surface > ELEVATION_SLIPPERY_STONE) return false;
        room.map.slopeSurface = static_cast<ElevationSurface>(surface);
    }
    room.secret = RoomSecret{};
    if (version >= 8) {
        uint8_t roomCount = 0, connections = 0, type = 0, theme = 0;
        uint8_t shape = 0, graphX = 0, graphY = 0;
        if (!reader.u8(roomCount) || roomCount > MAX_ROOMS ||
            runtime.currentRoom >= roomCount ||
            !reader.u8(type) || type > ROOM_BOSS ||
            !reader.u8(theme) || !reader.u8(shape) || shape > SHAPE_ENTRANCE ||
            !reader.u8(graphX) || !reader.u8(graphY) ||
            !reader.u8(room.north) || !reader.u8(room.east) ||
            !reader.u8(room.south) || !reader.u8(room.west) ||
            !reader.u8(connections) || connections > MAX_ROOM_CONNECTIONS)
            return false;
        room.type = static_cast<RoomType>(type);
        room.encounterTheme = static_cast<EncounterTheme>(theme);
        room.shape = static_cast<RoomShape>(shape);
        room.dungeonX = static_cast<int8_t>(graphX);
        room.dungeonY = static_cast<int8_t>(graphY);
        for (const uint8_t link : {room.north, room.east, room.south, room.west})
            if (link != NO_ROOM && link >= roomCount) return false;
        room.connectionCount = 0;
        for (uint8_t i = 0; i < connections; ++i) {
            uint8_t direction = 0, x = 0, y = 0;
            if (!reader.u8(direction) || !reader.u8(x) || !reader.u8(y) ||
                !addRoomConnection(room, static_cast<Direction>(direction), x, y))
                return false;
        }
        if (!reader.u8(room.secret.kind) || room.secret.kind > SECRET_POOL)
            return false;
        if (room.secret.kind != SECRET_NONE &&
            (!reader.u8(room.secret.tile) || room.secret.tile >= ROOM_WIDTH * ROOM_HEIGHT ||
             !reader.u8(room.secret.state) || room.secret.state < SECRET_REVEALED ||
             room.secret.state > SECRET_OPEN || !reader.u8(room.secret.destination) ||
             (room.secret.destination != NO_ROOM && room.secret.destination >= roomCount)))
            return false;
        dungeon.roomCount = roomCount;
    }
    return reader.finished();
}

bool writeMapEffectSnapshot(BufferWriter& writer, const MapEffect& effect)
{
    if (effect.tileCount > MAX_MAP_EFFECT_TILES ||
        !writer.u8(static_cast<uint8_t>(effect.type)) ||
        !writer.u16(static_cast<uint16_t>(effect.sourceAbility)) ||
        !writer.u8(static_cast<uint8_t>(effect.x)) ||
        !writer.u8(static_cast<uint8_t>(effect.y)) ||
        !writer.u8(effect.radius) || !writer.u16(effect.roundsRemaining) ||
        !writer.u8(effect.expiresWithCombat ? 1 : 0) ||
        !writer.u8(static_cast<uint8_t>(effect.saveType)) ||
        !writer.u16(static_cast<uint16_t>(effect.saveDC)) ||
        !writer.u8(static_cast<uint8_t>(effect.conditionType)) ||
        !writer.u16(static_cast<uint16_t>(effect.conditionValue)) ||
        !writer.u8(effect.conditionDuration) ||
        !writer.u8(effect.tileCount)) return false;
    for (uint8_t index = 0; index < effect.tileCount; ++index)
        if (!writer.u8(static_cast<uint8_t>(effect.tiles[index].x)) ||
            !writer.u8(static_cast<uint8_t>(effect.tiles[index].y)))
            return false;
    return writer.u8(static_cast<uint8_t>(effect.damageType)) &&
           writer.u8(effect.damageDiceCount) &&
           writer.u8(effect.damageDiceSides) &&
           writer.u16(static_cast<uint16_t>(effect.flatDamage)) &&
           writer.u8(static_cast<uint8_t>(effect.damageSaveEffect));
}

bool readMapEffectSnapshot(BufferReader& reader, MapEffect& effect)
{
    uint8_t type = 0;
    uint16_t ability = 0;
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t expires = 0;
    uint8_t saveType = 0;
    uint16_t saveDC = 0;
    uint8_t conditionType = 0;
    uint16_t conditionValue = 0;
    uint8_t damageType = 0;
    uint16_t flatDamage = 0;
    uint8_t saveEffect = 0;
    if (!reader.u8(type) || !reader.u16(ability) ||
        !reader.u8(x) || !reader.u8(y) || !reader.u8(effect.radius) ||
        !reader.u16(effect.roundsRemaining) || !reader.u8(expires) ||
        !reader.u8(saveType) || !reader.u16(saveDC) ||
        !reader.u8(conditionType) || !reader.u16(conditionValue) ||
        !reader.u8(effect.conditionDuration) || !reader.u8(effect.tileCount) ||
        effect.tileCount > MAX_MAP_EFFECT_TILES) return false;
    effect.active = true;
    effect.type = static_cast<MapEffectType>(type);
    effect.sourceAbility = static_cast<AbilityID>(ability);
    effect.x = static_cast<int8_t>(x);
    effect.y = static_cast<int8_t>(y);
    effect.expiresWithCombat = expires != 0;
    effect.saveType = static_cast<SaveType>(saveType);
    effect.saveDC = static_cast<int16_t>(saveDC);
    effect.conditionType = static_cast<ConditionType>(conditionType);
    effect.conditionValue = static_cast<int16_t>(conditionValue);
    for (uint8_t index = 0; index < effect.tileCount; ++index)
    {
        if (!reader.u8(x) || !reader.u8(y)) return false;
        effect.tiles[index].x = static_cast<int8_t>(x);
        effect.tiles[index].y = static_cast<int8_t>(y);
    }
    if (!reader.u8(damageType) || !reader.u8(effect.damageDiceCount) ||
        !reader.u8(effect.damageDiceSides) || !reader.u16(flatDamage) ||
        !reader.u8(saveEffect)) return false;
    effect.damageType = static_cast<DamageType>(damageType);
    effect.flatDamage = static_cast<int16_t>(flatDamage);
    effect.damageSaveEffect = static_cast<SaveEffect>(saveEffect);
    return true;
}

bool encodeWorldSnapshot(uint8_t* destination, size_t capacity, size_t& size)
{
    BufferWriter writer(destination, capacity);
    const uint8_t width = static_cast<uint8_t>(getActiveMapWidth());
    const uint8_t height = static_cast<uint8_t>(getActiveMapHeight());
    if (!writer.u8(WORLD_SNAPSHOT_VERSION) || !writer.u8(width) ||
        !writer.u8(height)) return false;

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    uint8_t transmittedEntities = 0;
    for (uint8_t index = 0; index < entityCount; ++index)
        if (entities[index].active && entities[index].type != ENTITY_PLAYER)
            ++transmittedEntities;
    if (!writer.u8(transmittedEntities)) return false;

    for (uint8_t y = 0; y < height; ++y)
        for (uint8_t x = 0; x < width; ++x)
            if (!writer.u8(static_cast<uint8_t>(getActiveMapTile(x, y))))
                return false;

    for (uint8_t index = 0; index < entityCount; ++index)
    {
        const Entity& entity = entities[index];
        if (!entity.active || entity.type == ENTITY_PLAYER) continue;
        uint16_t subtype = 0;
        uint8_t flags = 0;
        if (entity.type == ENTITY_MONSTER)
            subtype = static_cast<uint16_t>(entity.monsterID) |
                (static_cast<uint16_t>(entity.monsterVariant) << 8);
        else if (entity.type == ENTITY_NPC)
            subtype = static_cast<uint16_t>(entity.npcID);
        else if (entity.type == ENTITY_CHEST)
            flags = (entity.locked ? 1 : 0) | (entity.opened ? 2 : 0) |
                ((entity.loot.itemCount > 0 || entity.loot.gold > 0) ? 4 : 0) |
                ((entity.mimicDisguised && entity.mimicDetected) ? 16 : 0);
        if (isAbolethImage(entity)) flags |= 8;
        if (entity.type == ENTITY_MONSTER &&
            hasCondition(entity.character, CONDITION_PRONE)) flags |= 32;
        const Condition* pit = entity.type == ENTITY_MONSTER
            ? getCondition(entity.character, CONDITION_PIT_BOTTOM) : nullptr;
        if (pit) flags |= 64;
        if (!writer.u8(static_cast<uint8_t>(entity.type)) ||
            !writer.u8(entity.x) || !writer.u8(entity.y) ||
            !writer.u16(subtype) || !writer.u8(flags) ||
            !writer.u16(static_cast<uint16_t>(entity.character.health.currentHP)) ||
            !writer.u16(static_cast<uint16_t>(entity.character.health.maxHP)) ||
            !writer.u16(static_cast<uint16_t>(
                entity.character.magic.currentMP < 0 ? 0 :
                entity.character.magic.currentMP)))
            return false;
        const Condition* facing = entity.type == ENTITY_MONSTER
            ? getCondition(entity.character,
                CONDITION_BEHOLDER_ANTIMAGIC_FACING) : nullptr;
        if (!writer.u8(facing ? static_cast<uint8_t>(facing->value) : 255))
            return false;
        const Condition* flying = entity.type == ENTITY_MONSTER
            ? getCondition(entity.character, CONDITION_FLYING) : nullptr;
        if (!writer.u8(flying ? static_cast<uint8_t>(flying->value) : 0) ||
            !writer.u16(flying ? flying->roundsRemaining : 0)) return false;
        if (pit && !writer.u8(pit->value)) return false;
        if (entity.monsterID == MONSTER_HYDRA) {
            uint8_t packed[9]{};
            packHydraHeads(entity, packed);
            for (uint8_t byte : packed)
                if (!writer.u8(byte)) return false;
        }
    }
    uint8_t effectCount = 0;
    for (const MapEffect& effect : activeMapEffects)
        if (effect.active) ++effectCount;
    if (!writer.u8(effectCount)) return false;
    for (const MapEffect& effect : activeMapEffects)
        if (effect.active && !writeMapEffectSnapshot(writer, effect))
            return false;
    const AbilityVisualEvent& visual = getLastAbilityVisualEvent();
    if (!writer.u16(visual.serial) ||
        !writer.u8(static_cast<uint8_t>(visual.type)) ||
        !writer.u8(static_cast<uint8_t>(visual.damageType)) ||
        !writer.u8(static_cast<uint8_t>(visual.animation)) ||
        !writer.u16(static_cast<uint16_t>(visual.abilityID)) ||
        !writer.u8(static_cast<uint8_t>(visual.sourceX)) ||
        !writer.u8(static_cast<uint8_t>(visual.sourceY)) ||
        !writer.u8(static_cast<uint8_t>(visual.targetX)) ||
        !writer.u8(static_cast<uint8_t>(visual.targetY)) ||
        !writer.u8(visual.tileCount)) return false;
    for (uint8_t index = 0; index < visual.tileCount; ++index)
        if (!writer.u8(static_cast<uint8_t>(visual.tiles[index].x)) ||
            !writer.u8(static_cast<uint8_t>(visual.tiles[index].y)))
            return false;
    size = writer.size();
    return true;
}

bool applyWorldSnapshot(const uint8_t* source, size_t size)
{
    BufferReader reader(source, size);
    uint8_t version = 0;
    uint8_t width = 0;
    uint8_t height = 0;
    uint8_t entityCount = 0;
    if (!reader.u8(version) ||
        (version < 3 || version > WORLD_SNAPSHOT_VERSION) ||
        !reader.u8(width) || !reader.u8(height) || !reader.u8(entityCount) ||
        entityCount > MAX_ENTITIES - 1)
        return false;

    const uint8_t expectedWidth = runtime.type == MultiplayerActivityType::FOREST
        ? FOREST_WIDTH : ROOM_WIDTH;
    const uint8_t expectedHeight = runtime.type == MultiplayerActivityType::FOREST
        ? FOREST_HEIGHT : ROOM_HEIGHT;
    if (width != expectedWidth || height != expectedHeight) return false;

    if (runtime.type == MultiplayerActivityType::FOREST)
        beginAuthoritativeForest();
    else
    {
        if (runtime.currentRoom >= dungeon.roomCount) return false;
        if (!isMultiplayerCombatActive())
            abortCombat();
        dungeon.currentRoom = runtime.currentRoom;
        dungeon.loadedRoom = runtime.currentRoom;
        dungeon.entities = dungeon.activeDungeonEntities;
        dungeon.entityCount = 0;
        dungeon.roomRuntime[runtime.currentRoom].initialized = true;
        dungeon.roomRuntime[runtime.currentRoom].persistenceReady = false;
        gameState = GAME_DUNGEON;
    }

    // The room detail stage has already applied elevation. The world stage
    // owns tile IDs and entities and must preserve the room's geometry metadata.
    for (uint8_t y = 0; y < height; ++y)
    {
        for (uint8_t x = 0; x < width; ++x)
        {
            uint8_t tile = 0;
            if (!reader.u8(tile) || tile > TILE_ENTRANCE_DECOR_WALL) return false;
            if (runtime.type == MultiplayerActivityType::FOREST)
                setForestTileAuthoritative(x, y, static_cast<TileType>(tile));
            else
                dungeon.rooms[runtime.currentRoom].map.tiles[y][x] =
                    static_cast<TileType>(tile);
        }
    }

    Entity* entities = runtime.type == MultiplayerActivityType::FOREST
        ? forestEntities : dungeon.activeDungeonEntities;
    uint8_t& activeCount = runtime.type == MultiplayerActivityType::FOREST
        ? forestEntityCount : dungeon.entityCount;
    for (uint8_t index = 0; index < entityCount; ++index)
    {
        uint8_t typeValue = 0;
        uint8_t x = 0;
        uint8_t y = 0;
        uint16_t subtype = 0;
        uint8_t flags = 0;
        uint16_t currentHP = 0;
        uint16_t maxHP = 0;
        uint16_t currentMP = 0;
        uint8_t antimagicFacing = 255;
        uint8_t flightAltitude = 0;
        uint16_t flightRounds = 0;
        if (!reader.u8(typeValue) || !reader.u8(x) || !reader.u8(y) ||
            !reader.u16(subtype) || !reader.u8(flags) ||
            !reader.u16(currentHP) || !reader.u16(maxHP) ||
            typeValue == ENTITY_PLAYER || typeValue > ENTITY_RIDDLE_CAT ||
            x >= width || y >= height)
            return false;
        if (version >= 4 && !reader.u16(currentMP)) return false;
        if (version >= 5 && !reader.u8(antimagicFacing)) return false;
        if (version >= 7 &&
            (!reader.u8(flightAltitude) || !reader.u16(flightRounds) ||
             flightAltitude > 12)) return false;
        uint8_t pitDepth = 0;
        if (version >= 8 && (flags & 64) &&
            (!reader.u8(pitDepth) || pitDepth < 5 ||
             pitDepth > 20 || pitDepth % 5 != 0)) return false;
        uint8_t hydraPacked[9]{};
        if (version >= 6 && (subtype & 0xff) == MONSTER_HYDRA)
            for (uint8_t& byte : hydraPacked)
                if (!reader.u8(byte)) return false;
        const EntityType type = static_cast<EntityType>(typeValue);
        Entity* entity = spawnEntity(entities, activeCount, type, x, y);
        if (entity == nullptr) return false;
        if (type == ENTITY_MONSTER &&
            !initializeMonsterDefinitionState(
                *entity, static_cast<MonsterID>(subtype & 0xff),
                version >= 4
                    ? static_cast<MonsterVariant>(subtype >> 8)
                    : MONSTER_STANDARD)) return false;
        if (type == ENTITY_MONSTER && version >= 7) {
            if (flags & 32)
                addCondition(entity->character, CONDITION_PRONE, 0, 0);
            if (pitDepth)
                addCondition(entity->character, CONDITION_PIT_BOTTOM, pitDepth, 0);
            if (Condition* flying = getCondition(entity->character,
                                                 CONDITION_FLYING)) {
                flying->value = flightAltitude;
                flying->roundsRemaining = flightRounds;
            } else if (flightAltitude || flightRounds) {
                addCondition(entity->character, CONDITION_FLYING,
                             flightAltitude, flightRounds);
            }
        }
        if (type == ENTITY_MONSTER && entity->monsterID == MONSTER_HYDRA &&
            version >= 6)
            unpackHydraHeads(*entity, hydraPacked);
        if (type == ENTITY_NPC &&
            !initializeNPCDefinitionState(*entity, static_cast<NPCID>(subtype)))
            return false;
        if (type == ENTITY_CHEST)
        {
            entity->locked = (flags & 1) != 0;
            entity->opened = (flags & 2) != 0;
            entity->mimicDetected = (flags & 16) != 0;
            entity->sprite = entity->opened
                ? ((flags & 4) != 0 ? chestopenwith : chestopenwithout)
                : chestclosed;
        }
        if (type == ENTITY_RIDDLE_CAT)
        {
            entity->character.team = TEAM_NEUTRAL;
            entity->character.state = STATE_ALIVE;
            entity->sprite = bertramCat16x16;
        }
        entity->character.health.currentHP = static_cast<int16_t>(currentHP);
        entity->character.health.maxHP = static_cast<int16_t>(maxHP);
        if (version >= 4 && type == ENTITY_MONSTER)
            entity->character.magic.currentMP = currentMP;
        if (version >= 5 && type == ENTITY_MONSTER &&
            (entity->monsterID == MONSTER_ABOLETH ||
             entity->monsterID == MONSTER_ANCIENT_ABOLETH) && (flags & 8)) {
            addCondition(entity->character,CONDITION_ABOLETH_IMAGE,0,4);
            entity->revealedToPlayer=true;
            entity->visibleToPlayer=true;
        }
        if (version >= 5 && type == ENTITY_MONSTER &&
            (entity->monsterID == MONSTER_BEHOLDER ||
             entity->monsterID == MONSTER_ELDER_BEHOLDER) &&
            antimagicFacing < 4)
            addCondition(entity->character,
                CONDITION_BEHOLDER_ANTIMAGIC_FACING,
                antimagicFacing, 0);
    }
    uint8_t effectCount = 0;
    if (!reader.u8(effectCount) || effectCount > MAX_MAP_EFFECTS) return false;
    clearMapEffects();
    for (uint8_t index = 0; index < effectCount; ++index)
    {
        MapEffect effect{};
        if (!readMapEffectSnapshot(reader, effect) || addMapEffect(effect) == nullptr)
            return false;
    }
    AbilityVisualEvent visual{};
    uint8_t visualType = 0;
    uint8_t damageType = 0;
    uint8_t animation = 0;
    uint16_t abilityID = 0;
    uint8_t sourceX = 0;
    uint8_t sourceY = 0;
    uint8_t targetX = 0;
    uint8_t targetY = 0;
    if (!reader.u16(visual.serial) || !reader.u8(visualType) ||
        !reader.u8(damageType) || !reader.u8(animation) ||
        !reader.u16(abilityID) || !reader.u8(sourceX) ||
        !reader.u8(sourceY) || !reader.u8(targetX) ||
        !reader.u8(targetY) || !reader.u8(visual.tileCount) ||
        visualType > SPELL_VISUAL_PROTECTION || damageType > DAMAGE_SLASHING ||
        animation > ANIM_GORGON_BREATH || abilityID >= ABILITY_MAX ||
        visual.tileCount > MAX_DIRTY_TILES) return false;
    visual.type = static_cast<SpellVisualType>(visualType);
    visual.damageType = static_cast<DamageType>(damageType);
    visual.animation = static_cast<AbilityAnimation>(animation);
    visual.abilityID = static_cast<AbilityID>(abilityID);
    visual.sourceX = static_cast<int8_t>(sourceX);
    visual.sourceY = static_cast<int8_t>(sourceY);
    visual.targetX = static_cast<int8_t>(targetX);
    visual.targetY = static_cast<int8_t>(targetY);
    for (uint8_t index = 0; index < visual.tileCount; ++index)
    {
        uint8_t x = 0;
        uint8_t y = 0;
        if (!reader.u8(x) || !reader.u8(y)) return false;
        visual.tiles[index] = { static_cast<int8_t>(x),
                                static_cast<int8_t>(y) };
    }
    static uint16_t lastReplayedVisualSerial = 0;
    if (visual.serial != 0 && visual.serial != lastReplayedVisualSerial)
    {
        replayAbilityVisualEvent(visual);
        lastReplayedVisualSerial = visual.serial;
    }
    return reader.finished();
}

uint8_t chunkCountForSize(size_t size)
{
    return static_cast<uint8_t>(
        (size + SNAPSHOT_CHUNK_DATA_SIZE - 1) / SNAPSHOT_CHUNK_DATA_SIZE);
}

bool buildGraphSnapshot(size_t& size)
{
    size = 0;
    return encodeDungeonGraph(runtime.snapshotReceiver.data,
                              sizeof(runtime.snapshotReceiver.data), size);
}

bool buildWorldSnapshot(size_t& size)
{
    size = 0;
    return encodeWorldSnapshot(runtime.snapshotReceiver.data,
                               sizeof(runtime.snapshotReceiver.data), size);
}

bool buildRoomDetailSnapshot(size_t& size)
{
    size = 0;
    return encodeRoomDetailSnapshot(runtime.snapshotReceiver.data,
                                     sizeof(runtime.snapshotReceiver.data), size);
}

ActivityAckPayload controlAck(NetworkPacketType packetType, uint8_t itemIndex = 0)
{
    ActivityAckPayload ack{};
    ack.activityID = runtime.activityID;
    ack.snapshotEpoch = runtime.snapshotEpoch;
    ack.packetType = packetType;
    ack.itemIndex = itemIndex;
    return ack;
}

bool findParticipantAtOrAfter(PlayerID start, PlayerID& result)
{
    for (PlayerID playerID = start; playerID < MAX_MULTIPLAYER_PLAYERS;
         ++playerID)
    {
        if (isParticipant(playerID))
        {
            result = playerID;
            return true;
        }
    }
    return false;
}

bool findRoomParticipantAtOrAfter(
    uint8_t roomID,
    PlayerID start,
    PlayerID& result)
{
    for (PlayerID playerID = start; playerID < MAX_MULTIPLAYER_PLAYERS;
         ++playerID)
    {
        if (isParticipant(playerID) &&
            runtime.participants[playerID].spawn.roomID == roomID)
        {
            result = playerID;
            return true;
        }
    }
    return false;
}

void normalizeSyncStage(Participant& participant)
{
    for (;;)
    {
        if (participant.syncStage == SyncStage::CHARACTERS ||
            participant.syncStage == SyncStage::SPAWNS)
        {
            PlayerID playerID = INVALID_PLAYER_ID;
            const bool found = participant.syncStage == SyncStage::CHARACTERS
                ? findParticipantAtOrAfter(participant.syncItem, playerID)
                : findRoomParticipantAtOrAfter(
                    participant.transferRoom, participant.syncItem, playerID);
            if (found)
            {
                participant.syncItem = playerID;
                return;
            }
            participant.syncStage = participant.syncStage == SyncStage::CHARACTERS
                ? SyncStage::GRAPH : SyncStage::COMPLETE;
            participant.syncItem = 0;
            continue;
        }
        if (participant.syncStage == SyncStage::GRAPH &&
            (runtime.type != MultiplayerActivityType::DUNGEON ||
             !participant.transferIncludesGraph))
        {
            participant.syncStage = SyncStage::DETAIL;
            participant.syncItem = 0;
            continue;
        }
        if (participant.syncStage == SyncStage::DETAIL &&
            runtime.type != MultiplayerActivityType::DUNGEON)
        {
            participant.syncStage = SyncStage::WORLD;
            participant.syncItem = 0;
            continue;
        }
        return;
    }
}

bool snapshotForStage(
    SyncStage stage,
    SnapshotType& type,
    uint8_t& roomID,
    size_t& size)
{
    roomID = NETWORK_NO_ROOM;
    if (stage == SyncStage::GRAPH)
    {
        type = SnapshotType::DUNGEON_GRAPH;
        return buildGraphSnapshot(size);
    }
    if (stage == SyncStage::DETAIL)
    {
        type = SnapshotType::DUNGEON_ROOM_DETAIL;
        roomID = getCurrentRoomID();
        return buildRoomDetailSnapshot(size);
    }
    type = runtime.type == MultiplayerActivityType::FOREST
        ? SnapshotType::FOREST_STATE : SnapshotType::DUNGEON_ROOM;
    roomID = getCurrentRoomID();
    return buildWorldSnapshot(size);
}

bool sendReliablePacket(
    PlayerID destination,
    NetworkPacketType packetType,
    const uint8_t* payload,
    size_t payloadSize,
    const ActivityAckPayload& expectedAck,
    uint8_t flags = NETWORK_FLAG_CONTROL_EVENT)
{
    if (!sendToPlayer(destination, packetType, payload, payloadSize, flags))
        return false;
    Participant& participant = runtime.participants[destination];
    participant.expectedAck = expectedAck;
    participant.awaitingAck = true;
    participant.lastSendAt = millis();
    runtime.lastReliableSendAt = participant.lastSendAt;
    return true;
}

bool sendTargetedActivityStart(PlayerID destination)
{
    Participant& participant = runtime.participants[destination];
    ActivityReadyPayload start{};
    start.activityID = runtime.activityID;
    start.snapshotEpoch = participant.transferEpoch;
    uint8_t bytes[16] = {};
    size_t size = 0;
    ActivityAckPayload ack = controlAck(NetworkPacketType::ACTIVITY_START);
    ack.snapshotEpoch = participant.transferEpoch;
    return encodeActivityReady(start, bytes, sizeof(bytes), size) &&
        sendReliablePacket(destination, NetworkPacketType::ACTIVITY_START,
                           bytes, size, ack);
}

bool sendReliableSnapshotChunk(PlayerID destination, Participant& participant)
{
    SnapshotType type = SnapshotType::FOREST_STATE;
    uint8_t roomID = NETWORK_NO_ROOM;
    size_t dataSize = 0;
    if (!snapshotForStage(participant.syncStage, type, roomID, dataSize))
        return false;
    const uint8_t totalChunks = chunkCountForSize(dataSize);
    if (totalChunks == 0 || totalChunks > MAX_SNAPSHOT_CHUNKS ||
        participant.syncItem >= totalChunks) return false;

    SnapshotChunkPayload chunk{};
    chunk.activityID = runtime.activityID;
    chunk.snapshotType = type;
    chunk.roomID = roomID;
    chunk.snapshotEpoch = participant.transferEpoch;
    chunk.chunkIndex = participant.syncItem;
    chunk.totalChunks = totalChunks;
    const size_t offset = chunk.chunkIndex * SNAPSHOT_CHUNK_DATA_SIZE;
    const size_t remaining = dataSize - offset;
    chunk.payloadLength = static_cast<uint8_t>(
        remaining > SNAPSHOT_CHUNK_DATA_SIZE
            ? SNAPSHOT_CHUNK_DATA_SIZE : remaining);
    memcpy(chunk.payload, runtime.snapshotReceiver.data + offset,
           chunk.payloadLength);

    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    uint8_t flags = NETWORK_FLAG_CONTROL_EVENT;
    if (chunk.chunkIndex == 0) flags |= NETWORK_FLAG_SNAPSHOT_BEGIN;
    if (chunk.chunkIndex + 1 == totalChunks) flags |= NETWORK_FLAG_SNAPSHOT_END;
    ActivityAckPayload ack = controlAck(NetworkPacketType::SNAPSHOT_CHUNK);
    ack.snapshotEpoch = participant.transferEpoch;
    ack.snapshotType = type;
    ack.roomID = roomID;
    ack.chunkIndex = chunk.chunkIndex;
    if (!encodeSnapshotChunk(chunk, bytes, sizeof(bytes), size) ||
        !sendReliablePacket(destination, NetworkPacketType::SNAPSHOT_CHUNK,
                            bytes, size, ack, flags)) return false;
    MP_DEBUGF("Snapshot sent type=%u epoch=%u chunk=%u/%u player=%u\n",
              static_cast<unsigned>(type), participant.transferEpoch,
              chunk.chunkIndex + 1, totalChunks, destination);
    return true;
}

bool sendCurrentReliableItemInActiveRoom(PlayerID destination)
{
    Participant& participant = runtime.participants[destination];
    normalizeSyncStage(participant);
    if (participant.syncStage == SyncStage::COMPLETE) return true;

    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (participant.syncStage == SyncStage::PREPARE)
    {
        size_t graphSize = 0;
        size_t detailSize = 0;
        size_t worldSize = 0;
        const bool needsGraph = runtime.type == MultiplayerActivityType::DUNGEON &&
                                participant.transferIncludesGraph;
        if ((needsGraph && !buildGraphSnapshot(graphSize)) ||
            (runtime.type == MultiplayerActivityType::DUNGEON &&
             !buildRoomDetailSnapshot(detailSize)) ||
            !buildWorldSnapshot(worldSize)) return false;
        ActivityPreparePayload prepare{};
        prepare.activityID = runtime.activityID;
        prepare.activityType = runtime.type;
        prepare.roomID = participant.transferRoom;
        prepare.snapshotEpoch = participant.transferEpoch;
        prepare.participantMask = runtime.participantMask;
        prepare.roomPlayerMask = getPlayersInRoomMask(prepare.roomID);
        prepare.graphChunkCount = needsGraph ? chunkCountForSize(graphSize) : 0;
        prepare.detailChunkCount = runtime.type == MultiplayerActivityType::DUNGEON
            ? chunkCountForSize(detailSize) : 0;
        prepare.worldChunkCount = chunkCountForSize(worldSize);
        if (!encodeActivityPrepare(prepare, bytes, sizeof(bytes), size))
            return false;
        ActivityAckPayload ack = controlAck(NetworkPacketType::ACTIVITY_PREPARE);
        ack.snapshotEpoch = participant.transferEpoch;
        return sendReliablePacket(destination,
            NetworkPacketType::ACTIVITY_PREPARE, bytes, size, ack);
    }

    if (participant.syncStage == SyncStage::BEGIN)
    {
        if (runtime.type == MultiplayerActivityType::FOREST)
        {
            ActivityReadyPayload begin{};
            begin.activityID = runtime.activityID;
            begin.snapshotEpoch = participant.transferEpoch;
            ActivityAckPayload ack = controlAck(NetworkPacketType::FOREST_BEGIN);
            ack.snapshotEpoch = participant.transferEpoch;
            return encodeActivityReady(begin, bytes, sizeof(bytes), size) &&
                sendReliablePacket(destination, NetworkPacketType::FOREST_BEGIN,
                    bytes, size, ack);
        }
        if (participant.transferIncludesGraph)
        {
            DungeonBeginPayload begin{};
            begin.activityID = runtime.activityID;
            begin.roomCount = dungeon.roomCount;
            begin.entranceRoom = participant.transferRoom;
            begin.snapshotEpoch = participant.transferEpoch;
            ActivityAckPayload ack = controlAck(NetworkPacketType::DUNGEON_BEGIN);
            ack.snapshotEpoch = participant.transferEpoch;
            return encodeDungeonBegin(begin, bytes, sizeof(bytes), size) &&
                sendReliablePacket(destination, NetworkPacketType::DUNGEON_BEGIN,
                    bytes, size, ack);
        }
        RoomTransitionPayload transition{};
        transition.activityID = runtime.activityID;
        transition.roomID = participant.transferRoom;
        transition.entryDirection = participant.transitionEntry;
        transition.snapshotEpoch = participant.transferEpoch;
        ActivityAckPayload ack = controlAck(NetworkPacketType::ROOM_TRANSITION);
        ack.snapshotEpoch = participant.transferEpoch;
        return encodeRoomTransition(transition, bytes, sizeof(bytes), size) &&
            sendReliablePacket(destination, NetworkPacketType::ROOM_TRANSITION,
                bytes, size, ack);
    }

    if (participant.syncStage == SyncStage::CHARACTERS)
    {
        const PlayerID playerID = participant.syncItem;
        PlayerCharacterStatePayload character{};
        character.activityID = runtime.activityID;
        character.character = participantCharacter(playerID);
        if (!encodePlayerCharacterState(character, bytes, sizeof(bytes), size))
            return false;
        ActivityAckPayload ack = controlAck(
            NetworkPacketType::PLAYER_CHARACTER_STATE, playerID);
        ack.snapshotEpoch = participant.transferEpoch;
        return sendReliablePacket(destination,
            NetworkPacketType::PLAYER_CHARACTER_STATE, bytes, size, ack);
    }

    if (participant.syncStage == SyncStage::GRAPH ||
        participant.syncStage == SyncStage::DETAIL ||
        participant.syncStage == SyncStage::WORLD)
        return sendReliableSnapshotChunk(destination, participant);

    const PlayerID playerID = participant.syncItem;
    ActivityAckPayload ack = controlAck(NetworkPacketType::PLAYER_SPAWN, playerID);
    ack.snapshotEpoch = participant.transferEpoch;
    return encodePlayerSpawn(runtime.participants[playerID].spawn,
                             bytes, sizeof(bytes), size) &&
        sendReliablePacket(destination, NetworkPacketType::PLAYER_SPAWN,
            bytes, size, ack);
}

bool sendCurrentReliableItem(PlayerID destination)
{
    Participant& participant = runtime.participants[destination];
    if (runtime.type != MultiplayerActivityType::DUNGEON ||
        participant.transferRoom == dungeon.loadedRoom)
        return sendCurrentReliableItemInActiveRoom(destination);

    const uint8_t restoreRoom =
        runtime.participants[HOST_PLAYER_ID].spawn.roomID;
    if (!activateAuthoritativeDungeonRoom(
            participant.transferRoom, ENTRY_START)) return false;
    const bool sent = sendCurrentReliableItemInActiveRoom(destination);
    const bool restored = activateAuthoritativeDungeonRoom(
        restoreRoom, ENTRY_START);
    return sent && restored;
}

void advanceReliableTransfer(Participant& participant)
{
    switch (participant.syncStage)
    {
        case SyncStage::PREPARE:
            participant.syncStage = SyncStage::BEGIN;
            break;
        case SyncStage::BEGIN:
            participant.syncStage = SyncStage::CHARACTERS;
            participant.syncItem = 0;
            break;
        case SyncStage::CHARACTERS:
            ++participant.syncItem;
            break;
        case SyncStage::GRAPH:
        case SyncStage::DETAIL:
        case SyncStage::WORLD:
        {
            SnapshotType type = SnapshotType::FOREST_STATE;
            uint8_t roomID = NETWORK_NO_ROOM;
            size_t dataSize = 0;
            if (!snapshotForStage(participant.syncStage, type, roomID, dataSize))
            {
                participant.syncStage = SyncStage::COMPLETE;
                break;
            }
            ++participant.syncItem;
            if (participant.syncItem >= chunkCountForSize(dataSize))
            {
                participant.syncStage = participant.syncStage == SyncStage::GRAPH
                    ? SyncStage::DETAIL
                    : participant.syncStage == SyncStage::DETAIL
                        ? SyncStage::WORLD : SyncStage::SPAWNS;
                participant.syncItem = 0;
            }
            break;
        }
        case SyncStage::SPAWNS:
            ++participant.syncItem;
            break;
        case SyncStage::COMPLETE:
            break;
    }
    participant.awaitingAck = false;
    participant.retryCount = 0;
    normalizeSyncStage(participant);
}

void enterTownLocally()
{
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    Entity* localEntity = entities != nullptr && isValidPlayerID(runtime.localPlayerID)
        ? getPlayerEntityByOwner(entities, count, runtime.localPlayerID)
        : getActiveMapPlayer();
    if (localEntity != nullptr) player = localEntity->character;
    abortCombat();
    if (multiplayerSession.isHost() && gameState == GAME_DUNGEON &&
        dungeon.runActive)
        suspendDungeonRun(dungeon);
    gameState = GAME_TOWN;
    townSelection = TOWN_STAY_HOME;
    setFullMapRedraw();
}

void endActivityLocally(const char* message)
{
    enterTownLocally();
    resetActivityState();
    if (message != nullptr) setGameMessage(message);
}

void sendActivityEndToParticipants()
{
    ActivityMemberPayload payload{};
    payload.activityID = runtime.activityID;
    payload.playerID = HOST_PLAYER_ID;
    uint8_t bytes[16] = {};
    size_t size = 0;
    if (!encodeActivityMember(payload, bytes, sizeof(bytes), size)) return;
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        if (isParticipant(playerID))
            sendToPlayer(playerID, NetworkPacketType::ACTIVITY_END, bytes, size);
}

void sendActivityEndTo(PlayerID playerID)
{
    ActivityMemberPayload payload{};
    payload.activityID = runtime.activityID;
    payload.playerID = HOST_PLAYER_ID;
    uint8_t bytes[16] = {};
    size_t size = 0;
    if (encodeActivityMember(payload, bytes, sizeof(bytes), size))
        sendToPlayer(playerID, NetworkPacketType::ACTIVITY_END, bytes, size);
}

void broadcastPlayerDespawn(PlayerID playerID)
{
    ActivityMemberPayload payload{};
    payload.activityID = runtime.activityID;
    payload.playerID = playerID;
    uint8_t bytes[16] = {};
    size_t size = 0;
    if (encodeActivityMember(payload, bytes, sizeof(bytes), size))
        multiplayerSession.broadcastAuthoritativeGameplayPacket(
            NetworkPacketType::PLAYER_DESPAWN, bytes, size);
}

bool allInvitedPlayersResponded()
{
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        const Participant& participant = runtime.participants[playerID];
        if (participant.invited && !participant.responded) return false;
    }
    return true;
}

bool allParticipantsReady()
{
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        if (isParticipant(playerID) && !runtime.participants[playerID].ready)
            return false;
    return true;
}

bool hasReliablePacketInFlight()
{
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        if (runtime.participants[playerID].participating &&
            runtime.participants[playerID].awaitingAck)
            return true;
    return false;
}

bool hasParticipantRoomLoading()
{
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        if (runtime.participants[playerID].participating &&
            runtime.participants[playerID].roomLoading)
            return true;
    return false;
}

void sendTravelInvites()
{
    TravelInvitePayload invite{};
    invite.activityID = runtime.activityID;
    invite.activityType = runtime.type;
    uint8_t bytes[16] = {};
    size_t size = 0;
    if (!encodeTravelInvite(invite, bytes, sizeof(bytes), size)) return;
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        Participant& participant = runtime.participants[playerID];
        if (participant.invited && !participant.responded)
            sendToPlayer(playerID, NetworkPacketType::TRAVEL_INVITE,
                         bytes, size);
    }
    runtime.lastInviteAt = millis();
}

void beginHostLoading(uint32_t now)
{
    runtime.phase = ActivityPhase::LOADING;
    runtime.phaseStartedAt = now;
    runtime.snapshotEpoch = 1;
    runtime.participantMask |= playerBit(HOST_PLAYER_ID);
    if (runtime.type == MultiplayerActivityType::FOREST)
        enterForest();
    else
    {
        resetDungeonRun(dungeon);
        enterDungeon();
    }
    runtime.currentRoom = getCurrentRoomID();
    if (runtime.currentRoom < NETWORK_MAX_DUNGEON_ROOMS)
        runtime.roomRevisions[runtime.currentRoom] = 1;
    if (!spawnHostParticipants())
    {
        sendActivityEndToParticipants();
        endActivityLocally("Could not prepare multiplayer area.");
        return;
    }
    MP_DEBUG("Multiplayer area prepared");
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        Participant& participant = runtime.participants[playerID];
        if (!participant.participating) continue;
        participant.ready = false;
        participant.transferRoom = runtime.currentRoom;
        participant.transferEpoch = runtime.snapshotEpoch;
        participant.transferIncludesGraph =
            runtime.type == MultiplayerActivityType::DUNGEON;
        participant.syncStage = SyncStage::PREPARE;
        participant.syncItem = 0;
        participant.retryCount = 0;
        participant.awaitingAck = false;
        participant.lastSendAt = 0;
    }
    setGameMessage(runtime.type == MultiplayerActivityType::DUNGEON
        ? "Preparing shared dungeon..." : "Preparing shared forest...");
}

void broadcastActivityStart(uint32_t now)
{
    ActivityReadyPayload start{};
    start.activityID = runtime.activityID;
    start.snapshotEpoch = runtime.snapshotEpoch;
    uint8_t bytes[16] = {};
    size_t size = 0;
    if (encodeActivityReady(start, bytes, sizeof(bytes), size))
    {
        for (PlayerID playerID = 1;
             playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
            if (isParticipant(playerID))
            {
                if (runtime.participants[playerID].startAcked) continue;
                sendToPlayer(playerID, NetworkPacketType::ACTIVITY_START,
                             bytes, size);
            }
    }
    runtime.lastStartAt = now;
}

void startHostActivity(uint32_t now)
{
    runtime.phase = ActivityPhase::ACTIVE;
    runtime.startRepeatsRemaining = START_REPEAT_COUNT;
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        runtime.participants[playerID].startAcked = false;
    broadcastActivityStart(now);
    setGameMessage(runtime.type == MultiplayerActivityType::DUNGEON
        ? dungeonEntranceMessage(dungeon.encounterTheme) : "Party entered forest.");
    MP_DEBUG("Activity started");
}

bool clientLoadComplete()
{
    if (!runtime.beginReceived) return false;
    if (!runtime.worldApplied &&
        !isSnapshotComplete(runtime.snapshotReceiver)) return false;
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        runtime.snapshotEpoch == 1 && !runtime.graphApplied) return false;
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        !runtime.detailApplied) return false;
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID)) continue;
        const Participant& participant = runtime.participants[playerID];
        if (!participant.characterReceived ||
            ((runtime.visiblePlayerMask & playerBit(playerID)) != 0 &&
             !participant.spawnReceived))
            return false;
    }
    return true;
}

void logClientLoadBlockers(uint32_t now)
{
#if MULTIPLAYER_DEBUG
    if (!elapsed(now, runtime.lastLoadDebugAt, 1000)) return;
    runtime.lastLoadDebugAt = now;
    MP_DEBUGF("Load incomplete: begin=%s graph=%s detail=%s world=%s mask=%02X/%02X\n",
              runtime.beginReceived ? "ready" : "missing",
              runtime.graphApplied ? "ready" : "missing",
              runtime.detailApplied ? "ready" : "missing",
              runtime.worldApplied ? "ready" :
                  isSnapshotComplete(runtime.snapshotReceiver)
                      ? "complete-not-applied" : "missing",
              runtime.snapshotReceiver.receivedMask,
              runtime.snapshotReceiver.totalChunks == 0 ? 0 :
                  static_cast<unsigned>((1u << runtime.snapshotReceiver.totalChunks) - 1u));
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID) ||
            (runtime.visiblePlayerMask & playerBit(playerID)) == 0) continue;
        MP_DEBUGF("  P%u character=%s spawn=%s\n", playerID,
                  runtime.participants[playerID].characterReceived
                      ? "ready" : "missing",
                  runtime.participants[playerID].spawnReceived
                      ? "ready" : "missing");
    }
#else
    (void)now;
#endif
}

void finishClientLoading()
{
    if (!clientLoadComplete()) return;
    if (runtime.worldApplied) return;
    if (!applyWorldSnapshot(runtime.snapshotReceiver.data,
                            runtime.snapshotReceiver.dataSize))
        return;
    runtime.worldApplied = true;
    MP_DEBUG("World snapshot complete and applied");
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID) ||
            (runtime.visiblePlayerMask & playerBit(playerID)) == 0) continue;
        const Participant& participant = runtime.participants[playerID];
        if (spawnPlayerFromState(participantCharacter(playerID),
                                 participant.spawn.x,
                                 participant.spawn.y) == nullptr)
            return;
    }
    Entity* local = getPlayerEntityByOwner(
        runtime.type == MultiplayerActivityType::FOREST
            ? forestEntities : dungeon.activeDungeonEntities,
        runtime.type == MultiplayerActivityType::FOREST
            ? forestEntityCount : dungeon.entityCount,
        multiplayerSession.getLocalPlayerID());
    if (local != nullptr)
    {
        previousPlayerPosition.x = local->x;
        previousPlayerPosition.y = local->y;
    }
    setFullMapRedraw();
    sendActivityReady(runtime.clientRoomLoading);
    runtime.lastReadyAt = millis();
    const char* instruction = runtime.type == MultiplayerActivityType::DUNGEON &&
        runtime.clientRoomLoading && dungeon.currentRoom < dungeon.roomCount
            ? getUnsolvedPuzzleEntryInstruction(
                dungeon.rooms[dungeon.currentRoom])
            : nullptr;
    setGameMessage(instruction != nullptr
        ? instruction : "Area ready. Waiting for host...");
    MP_DEBUG("ACTIVITY_READY sent");
}

void sendAuthoritativePosition(
    PlayerID playerID,
    uint16_t movementSequence,
    Direction facing)
{
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    Entity* entity = entities != nullptr
        ? getPlayerEntityByOwner(entities, entityCount, playerID) : nullptr;
    if (entity == nullptr) return;
    PlayerPositionPayload position{};
    position.activityID = runtime.activityID;
    position.playerID = playerID;
    position.roomID = getCurrentRoomID();
    position.x = entity->x;
    position.y = entity->y;
    position.facing = static_cast<uint8_t>(facing);
    position.movementSequence = movementSequence;
    position.hasFlightState = true;
    position.flightAltitude = getFlightAltitudeLevels(*entity);
    if (const Condition* flight = getCondition(entity->character, CONDITION_FLYING))
        position.flightRounds = flight->roundsRemaining;
    uint8_t bytes[24] = {};
    size_t size = 0;
    if (encodePlayerPosition(position, bytes, sizeof(bytes), size))
        multiplayerSession.broadcastAuthoritativeGameplayPacket(
            NetworkPacketType::PLAYER_POSITION, bytes, size);
}

void sendPlayerRoomChangeTo(PlayerID destination, PlayerID movingPlayer)
{
    const Participant& participant = runtime.participants[movingPlayer];
    PlayerRoomChangePayload change{};
    change.activityID = runtime.activityID;
    change.playerID = movingPlayer;
    change.roomID = participant.spawn.roomID;
    change.entryDirection = participant.transitionEntry;
    change.x = participant.spawn.x;
    change.y = participant.spawn.y;
    change.movementSequence = participant.lastMoveSequence;
    uint8_t bytes[PLAYER_ROOM_CHANGE_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (encodePlayerRoomChange(change, bytes, sizeof(bytes), size))
        sendToPlayer(destination, NetworkPacketType::PLAYER_ROOM_CHANGE,
                     bytes, size);
}

void announcePlayerRoomChange(PlayerID movingPlayer)
{
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        if (isParticipant(playerID) && playerID != movingPlayer)
            sendPlayerRoomChangeTo(playerID, movingPlayer);
}

void rejectPartyRoomTransition(PlayerID movingPlayer)
{
    if (movingPlayer == runtime.localPlayerID)
        setGameMessage(PARTY_COHESION_REJECTION_MESSAGE);
    if (movingPlayer == HOST_PLAYER_ID) return;

    SharedGameplayMessagePayload message{};
    message.activityID = runtime.activityID;
    message.messageSequence = runtime.nextSharedMessageSequence++;
    if (runtime.nextSharedMessageSequence == 0)
        runtime.nextSharedMessageSequence = 1;
    message.category = SharedMessageCategory::ROOM;
    const size_t length = strnlen(
        PARTY_COHESION_REJECTION_MESSAGE, SHARED_MESSAGE_TEXT_SIZE - 1);
    memcpy(message.text, PARTY_COHESION_REJECTION_MESSAGE, length);
    message.text[length] = '\0';
    message.textLength = static_cast<uint8_t>(length);
    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (encodeSharedGameplayMessage(message, bytes, sizeof(bytes), size))
        sendToPlayer(movingPlayer, NetworkPacketType::SHARED_GAMEPLAY_MESSAGE,
                     bytes, size);
}

PartyCohesionDecision evaluateMultiplayerRoomTransition(
    PlayerID movingPlayer,
    uint8_t destinationRoom)
{
    uint8_t partyRooms[PARTY_COHESION_MEMBER_CAPACITY];
    for (uint8_t member = 0; member < PARTY_COHESION_MEMBER_CAPACITY;
         ++member)
        partyRooms[member] = NETWORK_NO_ROOM;
    uint8_t activeMask = 0;
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS;
         ++playerID)
    {
        if (!isParticipant(playerID)) continue;
        partyRooms[playerID] = runtime.participants[playerID].spawn.roomID;
        activeMask |= playerBit(playerID);
    }
    return evaluatePartyRoomTransition(
        dungeon, partyRooms, activeMask, movingPlayer, destinationRoom,
        runtime.partyAnchorRoom);
}

bool beginIndependentRoomTransition(
    PlayerID movingPlayer,
    uint8_t destinationRoom,
    RoomEntry entry,
    uint16_t transitionSequence,
    uint32_t now)
{
    if (!multiplayerSession.isHost() || !isParticipant(movingPlayer) ||
        destinationRoom >= dungeon.roomCount) return false;
    Participant& participant = runtime.participants[movingPlayer];
    const uint8_t sourceRoom = participant.spawn.roomID;
    const PartyCohesionDecision cohesion =
        evaluateMultiplayerRoomTransition(movingPlayer, destinationRoom);
    runtime.partyAnchorRoom = cohesion.currentAnchor;
    if (!cohesion.allowed)
    {
        participant.transitionPending = false;
        rejectPartyRoomTransition(movingPlayer);
        return false;
    }
    if (!activateAuthoritativeDungeonRoom(
            destinationRoom, entry, movingPlayer))
    {
        restoreHostDungeonRoom();
        return false;
    }
    runtime.partyAnchorRoom = cohesion.nextAnchor;
    participant.lastTransitionSequence = transitionSequence;
    participant.transitionPending = false;
    participant.transitionEntry = static_cast<uint8_t>(entry);
    if (runtime.roomRevisions[destinationRoom] == 0)
        runtime.roomRevisions[destinationRoom] = 1;
    capturePlayersInLoadedDungeonRoom();
    checkAuthoritativeRoomCombat(movingPlayer);
    if (multiplayerCombat != nullptr && multiplayerCombat->active)
        for (uint8_t index = 0; index < multiplayerCombat->combatantCount;
             ++index)
        {
            MultiplayerCombatantRef& reference =
                multiplayerCombat->slots[index].initiative.combatant;
            if (reference.kind == MultiplayerCombatantKind::PLAYER &&
                reference.playerID == movingPlayer)
            {
                reference.roomID = destinationRoom;
                if (multiplayerCombat->slots[index].movementRemaining > 0)
                    --multiplayerCombat->slots[index].movementRemaining;
                multiplayerCombat->slots[index].moveActionUsed = true;
                Entity* movedEntity = resolveVisibleCombatant(reference);
                if (movedEntity != nullptr)
                {
                    movedEntity->turn.turnActive = true;
                    movedEntity->turn.movementRemaining =
                        multiplayerCombat->slots[index].movementRemaining;
                    movedEntity->turn.moveActionUsed = true;
                }
            }
        }

    announcePlayerRoomChange(movingPlayer);
    char message[64] = {};
    snprintf(message, sizeof(message), "%s moves to Room %u.",
             participantCharacter(movingPlayer).displayName[0] != '\0'
                ? participantCharacter(movingPlayer).displayName
                : "Adventurer",
             static_cast<unsigned>(destinationRoom + 1));
    publishSharedGameplayMessage(message, SharedMessageCategory::ROOM);
    MP_DEBUGF("Player %u authoritative room %u -> %u\n",
              movingPlayer, sourceRoom, destinationRoom);

    if (movingPlayer == HOST_PLAYER_ID)
    {
        runtime.currentRoom = destinationRoom;
        dungeon.currentRoom = destinationRoom;
        setFullMapRedraw();
        const char* instruction = getUnsolvedPuzzleEntryInstruction(
            dungeon.rooms[destinationRoom]);
        if (instruction != nullptr) setGameMessage(instruction);
        return true;
    }

    if (!restoreHostDungeonRoom()) return false;
    participant.roomLoading = true;
    participant.ready = false;
    participant.transferRoom = destinationRoom;
    participant.transferEpoch = runtime.roomRevisions[destinationRoom];
    participant.transferIncludesGraph = false;
    participant.roomLoadStartedAt = now;
    participant.syncStage = SyncStage::PREPARE;
    participant.syncItem = 0;
    participant.retryCount = 0;
    participant.awaitingAck = false;
    participant.lastSendAt = 0;
    MP_DEBUGF("Sending Room %u revision %u to Player %u\n",
              destinationRoom, participant.transferEpoch, movingPlayer);
    return true;
}

bool localMoveTargetsDungeonDoor(Direction direction)
{
    if (runtime.type != MultiplayerActivityType::DUNGEON || direction >= 8)
        return false;
    Entity* local = getPlayerEntityByOwner(
        dungeon.activeDungeonEntities, dungeon.entityCount,
        runtime.localPlayerID);
    if (local == nullptr) return false;
    const int targetX = local->x + directionOffsets[direction].dx;
    const int targetY = local->y + directionOffsets[direction].dy;
    return targetX >= 0 && targetX < ROOM_WIDTH &&
           targetY >= 0 && targetY < ROOM_HEIGHT &&
           dungeon.rooms[dungeon.currentRoom].map.tiles[targetY][targetX] ==
               TILE_DOOR;
}

void sendPendingRoomTransitionRequest(Participant& participant, uint32_t now)
{
    PlayerRoomTransitionRequestPayload request{};
    request.activityID = runtime.activityID;
    request.sourceRoomID = participant.pendingTransitionSourceRoom;
    request.direction = participant.pendingTransitionDirection;
    request.transitionSequence = participant.lastTransitionSequence;
    uint8_t bytes[PLAYER_ROOM_TRANSITION_REQUEST_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (encodePlayerRoomTransitionRequest(
            request, bytes, sizeof(bytes), size))
        sendToHost(NetworkPacketType::PLAYER_ROOM_TRANSITION_REQUEST,
                   bytes, size);
    participant.lastTransitionRequestAt = now;
}

void beginRoomTransition(uint8_t entryDirection, uint32_t now)
{
    runtime.phase = ActivityPhase::LOADING;
    runtime.snapshotEpoch++;
    if (runtime.snapshotEpoch == 0) runtime.snapshotEpoch = 1;
    runtime.currentRoom = dungeon.currentRoom;
    runtime.transitionEntry = entryDirection;
    if (!spawnHostParticipants())
    {
        sendActivityEndToParticipants();
        endActivityLocally("Room transition failed.");
        return;
    }
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID)) continue;
        Participant& participant = runtime.participants[playerID];
        participant.ready = false;
        participant.syncStage = SyncStage::PREPARE;
        participant.syncItem = 0;
        participant.retryCount = 0;
        participant.awaitingAck = false;
        participant.lastSendAt = 0;
    }
    runtime.phaseStartedAt = now;
    setGameMessage("Party entering next room...");
}

void applyPositionUpdate(const PlayerPositionPayload& position)
{
    if (position.activityID != runtime.activityID ||
        !isParticipant(position.playerID) ||
        position.x >= (runtime.type == MultiplayerActivityType::FOREST
            ? FOREST_WIDTH : ROOM_WIDTH) ||
        position.y >= (runtime.type == MultiplayerActivityType::FOREST
            ? FOREST_HEIGHT : ROOM_HEIGHT)) return;
    Participant& participant = runtime.participants[position.playerID];
    if (position.playerID == runtime.localPlayerID &&
        participant.transitionPending &&
        position.roomID == participant.pendingTransitionSourceRoom)
        participant.transitionPending = false;
    if (participant.hasMoveSequence &&
        !isNewerMovementSequence(position.movementSequence,
                                 participant.lastMoveSequence)) return;
    participant.spawn.roomID = position.roomID;
    participant.spawn.x = position.x;
    participant.spawn.y = position.y;
    participant.lastMoveSequence = position.movementSequence;
    participant.hasMoveSequence = true;
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        position.roomID != runtime.currentRoom) return;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    Entity* entity = entities != nullptr
        ? getPlayerEntityByOwner(entities, count, position.playerID) : nullptr;
    if (entity == nullptr) return;
    const bool moved = entity->x != position.x || entity->y != position.y;
    markEntityFootprintDirty(*entity);
    entity->x = position.x;
    entity->y = position.y;
    if (position.hasFlightState) {
        if (position.flightRounds > 0) {
            if (Condition* flight = getCondition(entity->character,
                                                 CONDITION_FLYING)) {
                flight->value = position.flightAltitude;
                flight->roundsRemaining = position.flightRounds;
            } else {
                addCondition(entity->character, CONDITION_FLYING,
                             position.flightAltitude, position.flightRounds);
            }
        } else {
            removeCondition(entity->character, CONDITION_FLYING);
        }
        copyCharacterToNetwork(position.playerID, entity->character,
                               participantCharacter(position.playerID));
    }
    if (moved) triggerEntityWalkPose(*entity);
    markEntityFootprintDirty(*entity);
    if (position.playerID == multiplayerSession.getLocalPlayerID())
        moveDirection = static_cast<Direction>(position.facing);
    needsRedraw = true;
}

void sendStoredTravelResponse(uint32_t now)
{
    if (!multiplayerSession.isClient() ||
        (!runtime.pendingInviteAccepted && !runtime.pendingInviteDeclined))
        return;
    TravelResponsePayload response{};
    response.activityID = runtime.activityID;
    copyCharacterToNetwork(multiplayerSession.getLocalPlayerID(),
                           player, response.character);
    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (encodeTravelResponse(response, bytes, sizeof(bytes), size))
        sendToHost(runtime.pendingInviteAccepted
            ? NetworkPacketType::TRAVEL_ACCEPT
            : NetworkPacketType::TRAVEL_DECLINE, bytes, size);
    runtime.lastTravelResponseAt = now;
    if (runtime.travelResponseStartedAt == 0)
        runtime.travelResponseStartedAt = now;
}

void processTravelInvite(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID) return;
    TravelInvitePayload invite{};
    if (!decodeTravelInvite(payload, payloadSize, invite)) return;
    if (isDuplicateTravelInvitation(
            runtime.activityID, runtime.type, runtime.pendingInvite,
            runtime.pendingInviteAccepted, runtime.pendingInviteDeclined,
            invite))
    {
        MP_DEBUG("Duplicate travel invitation ignored");
        return;
    }
    if (invite.activityID == runtime.activityID)
    {
        if (invite.activityType != runtime.type) return;
        if (runtime.phase != ActivityPhase::NONE)
        {
            MP_DEBUG("Duplicate travel invitation ignored");
            return;
        }
    }
    if (runtime.phase != ActivityPhase::NONE || gameState != GAME_TOWN) return;
    runtime.pendingInvite = true;
    runtime.pendingInviteAccepted = false;
    runtime.pendingInviteDeclined = false;
    runtime.activityID = invite.activityID;
    runtime.type = invite.activityType;
    const SessionMember* host = multiplayerSession.getMember(HOST_PLAYER_ID);
    strncpy(runtime.pendingHostName,
            host != nullptr ? host->profile.displayName : "Host",
            sizeof(runtime.pendingHostName) - 1);
    openMultiplayerTravelInviteMenu();
    MP_DEBUG("Travel invitation received");
}

void processTravelResponse(
    PlayerID sender,
    NetworkPacketType packetType,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() ||
        runtime.phase != ActivityPhase::WAITING_FOR_RESPONSES ||
        !isValidPlayerID(sender) || sender == HOST_PLAYER_ID)
        return;
    TravelResponsePayload response{};
    if (!decodeTravelResponse(payload, payloadSize, response) ||
        response.activityID != runtime.activityID ||
        response.character.playerID != sender) return;
    Participant& participant = runtime.participants[sender];
    if (!participant.invited) return;
    participant.responded = true;
    participant.participating = packetType == NetworkPacketType::TRAVEL_ACCEPT;
    if (participant.participating)
    {
        participantCharacter(sender) = response.character;
        participant.characterReceived = true;
        runtime.participantMask |= playerBit(sender);
        MP_DEBUGF("Player %u accepted travel\n", sender);
    }
    else
        runtime.participantMask &= ~playerBit(sender);
}

void sendActivityAckToHost(const ActivityAckPayload& ack)
{
    uint8_t bytes[ACTIVITY_ACK_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (encodeActivityAck(ack, bytes, sizeof(bytes), size))
        sendToHost(NetworkPacketType::ACK, bytes, size,
                   NETWORK_FLAG_CONTROL_EVENT);
}

void processActivityAck(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() || !isParticipant(sender) ||
        sender == HOST_PLAYER_ID) return;
    ActivityAckPayload ack{};
    if (!decodeActivityAck(payload, payloadSize, ack)) return;
    Participant& participant = runtime.participants[sender];
    if (runtime.phase == ActivityPhase::ACTIVE &&
        ack.activityID == runtime.activityID &&
        ack.packetType == NetworkPacketType::ACTIVITY_START &&
        ack.snapshotEpoch == participant.transferEpoch)
    {
        participant.startAcked = true;
        if (participant.awaitingAck &&
            activityAcksMatch(participant.expectedAck, ack))
        {
            participant.awaitingAck = false;
            participant.retryCount = 0;
            participant.roomLoading = false;
            participant.transitionPending = false;
        }
        MP_DEBUGF("ACTIVITY_START acknowledged by P%u\n", sender);
        return;
    }
    if (runtime.phase != ActivityPhase::LOADING &&
        !(runtime.phase == ActivityPhase::ACTIVE && participant.roomLoading))
        return;
    if (!participant.awaitingAck ||
        !activityAcksMatch(participant.expectedAck, ack)) return;
    MP_DEBUGF("ACK player=%u packet=%u type=%u chunk=%u epoch=%u\n",
              sender, static_cast<unsigned>(ack.packetType),
              static_cast<unsigned>(ack.snapshotType), ack.chunkIndex,
              ack.snapshotEpoch);
    advanceReliableTransfer(participant);
}

void processActivityPrepare(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID) return;
    ActivityPreparePayload prepare{};
    if (!decodeActivityPrepare(payload, payloadSize, prepare) ||
        prepare.activityID != runtime.activityID ||
        (prepare.participantMask &
         playerBit(multiplayerSession.getLocalPlayerID())) == 0 ||
        (prepare.activityType == MultiplayerActivityType::DUNGEON &&
         prepare.roomID >= NETWORK_MAX_DUNGEON_ROOMS)) return;

    const uint16_t knownRoomRevision = prepare.roomID < NETWORK_MAX_DUNGEON_ROOMS
        ? runtime.roomRevisions[prepare.roomID] : 0;
    if (knownRoomRevision != 0 && prepare.roomID == runtime.currentRoom &&
        prepare.snapshotEpoch != knownRoomRevision &&
        !isNewerMovementSequence(prepare.snapshotEpoch, knownRoomRevision))
        return;

    if (runtime.phase == ActivityPhase::ACTIVE &&
        prepare.roomID == runtime.currentRoom &&
        prepare.snapshotEpoch == runtime.snapshotEpoch)
    {
        ActivityAckPayload ack = controlAck(NetworkPacketType::ACTIVITY_PREPARE);
        ack.snapshotEpoch = prepare.snapshotEpoch;
        sendActivityAckToHost(ack);
        return;
    }

    const bool wasActive = runtime.phase == ActivityPhase::ACTIVE;
    const bool newEpoch = runtime.currentRoom != prepare.roomID ||
        shouldResetActivitySnapshot(runtime.snapshotEpoch,
                                    prepare.snapshotEpoch);
    const bool firstPrepare = runtime.phase != ActivityPhase::LOADING;
    if (newEpoch)
    {
        resetSnapshotReceiver(runtime.snapshotReceiver);
        runtime.graphApplied = prepare.graphChunkCount == 0;
        runtime.detailApplied = prepare.detailChunkCount == 0;
        runtime.worldApplied = false;
        runtime.beginReceived = false;
        for (Participant& participant : runtime.participants)
        {
            participant.characterReceived = false;
            participant.spawnReceived = false;
        }
    }
    runtime.phase = ActivityPhase::LOADING;
    runtime.clientRoomLoading = wasActive || runtime.clientRoomLoading;
    runtime.type = prepare.activityType;
    runtime.snapshotEpoch = prepare.snapshotEpoch;
    runtime.participantMask = prepare.participantMask;
    runtime.visiblePlayerMask = prepare.roomPlayerMask;
    runtime.localPlayerID = multiplayerSession.getLocalPlayerID();
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        runtime.participants[playerID].participating =
            (prepare.participantMask & playerBit(playerID)) != 0;
    runtime.currentRoom = prepare.roomID;
    if (prepare.roomID < NETWORK_MAX_DUNGEON_ROOMS)
        runtime.roomRevisions[prepare.roomID] = prepare.snapshotEpoch;
    runtime.expectedGraphChunks = prepare.graphChunkCount;
    runtime.expectedDetailChunks = prepare.detailChunkCount;
    runtime.expectedWorldChunks = prepare.worldChunkCount;
    if (newEpoch || firstPrepare)
    {
        runtime.phaseStartedAt = millis();
        setGameMessage(runtime.type == MultiplayerActivityType::DUNGEON
            ? "Joining Dungeon..." : "Joining Forest...");
        needsRedraw = true;
    }
    runtime.pendingInviteAccepted = false;
    runtime.participants[runtime.localPlayerID].transitionPending = false;
    runtime.travelResponseStartedAt = 0;
    sendActivityAckToHost(controlAck(NetworkPacketType::ACTIVITY_PREPARE));
    MP_DEBUGF("ActivityPrepare received epoch=%u graph=%u detail=%u world=%u\n",
              prepare.snapshotEpoch, prepare.graphChunkCount,
              prepare.detailChunkCount, prepare.worldChunkCount);
}

void processDungeonBegin(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        runtime.phase != ActivityPhase::LOADING) return;
    DungeonBeginPayload begin{};
    if (!decodeDungeonBegin(payload, payloadSize, begin) ||
        begin.activityID != runtime.activityID ||
        begin.snapshotEpoch != runtime.snapshotEpoch ||
        runtime.type != MultiplayerActivityType::DUNGEON ||
        begin.entranceRoom != runtime.currentRoom) return;
    runtime.beginReceived = true;
    sendActivityAckToHost(controlAck(NetworkPacketType::DUNGEON_BEGIN));
    MP_DEBUGF("DungeonBegin received rooms=%u entrance=%u epoch=%u\n",
              begin.roomCount, begin.entranceRoom, begin.snapshotEpoch);
}

void processForestBegin(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        runtime.phase != ActivityPhase::LOADING) return;
    ActivityReadyPayload begin{};
    if (!decodeActivityReady(payload, payloadSize, begin) ||
        begin.activityID != runtime.activityID ||
        begin.snapshotEpoch != runtime.snapshotEpoch ||
        runtime.type != MultiplayerActivityType::FOREST) return;
    runtime.beginReceived = true;
    sendActivityAckToHost(controlAck(NetworkPacketType::FOREST_BEGIN));
    MP_DEBUGF("ForestBegin received epoch=%u\n", begin.snapshotEpoch);
}

void processRoomTransition(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        runtime.phase != ActivityPhase::LOADING) return;
    RoomTransitionPayload transition{};
    if (!decodeRoomTransition(payload, payloadSize, transition) ||
        transition.activityID != runtime.activityID ||
        transition.snapshotEpoch != runtime.snapshotEpoch ||
        transition.roomID != runtime.currentRoom ||
        runtime.type != MultiplayerActivityType::DUNGEON) return;
    runtime.beginReceived = true;
    sendActivityAckToHost(controlAck(NetworkPacketType::ROOM_TRANSITION));
    MP_DEBUGF("RoomTransition received room=%u epoch=%u\n",
              transition.roomID, transition.snapshotEpoch);
}

void recordSnapshotReject(const SnapshotChunkPayload& chunk, const char* reason)
{
#if MULTIPLAYER_DEBUG
    if (multiplayerCombat != nullptr) ++multiplayerCombat->snapshotChunkRejects;
    MP_DEBUGF("Snapshot rejected reason=%s type=%u epoch=%u chunk=%u/%u\n",
              reason, static_cast<unsigned>(chunk.snapshotType),
              chunk.snapshotEpoch, chunk.chunkIndex + 1, chunk.totalChunks);
#else
    (void)chunk;
    (void)reason;
#endif
}

void processSnapshotChunk(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        runtime.phase != ActivityPhase::LOADING) return;
    SnapshotChunkPayload chunk{};
    if (!decodeSnapshotChunk(payload, payloadSize, chunk))
    {
#if MULTIPLAYER_DEBUG
        if (multiplayerCombat != nullptr) ++multiplayerCombat->snapshotChunkRejects;
#endif
        return;
    }
    uint8_t expectedCount = 0;
    uint8_t expectedRoom = NETWORK_NO_ROOM;
    bool alreadyApplied = false;
    if (chunk.snapshotType == SnapshotType::DUNGEON_GRAPH)
    {
        expectedCount = runtime.expectedGraphChunks;
        alreadyApplied = runtime.graphApplied;
    }
    else if (chunk.snapshotType == SnapshotType::DUNGEON_ROOM_DETAIL)
    {
        if (!runtime.graphApplied)
        {
            recordSnapshotReject(chunk, "graph-not-ready");
            return;
        }
        expectedCount = runtime.expectedDetailChunks;
        expectedRoom = runtime.currentRoom;
        alreadyApplied = runtime.detailApplied;
    }
    else
    {
        if (runtime.type == MultiplayerActivityType::DUNGEON &&
            (!runtime.graphApplied || !runtime.detailApplied))
        {
            recordSnapshotReject(chunk, "room-metadata-not-ready");
            return;
        }
        const SnapshotType expectedType =
            runtime.type == MultiplayerActivityType::FOREST
                ? SnapshotType::FOREST_STATE : SnapshotType::DUNGEON_ROOM;
        if (chunk.snapshotType != expectedType)
        {
            recordSnapshotReject(chunk, "wrong-world-type");
            return;
        }
        expectedCount = runtime.expectedWorldChunks;
        expectedRoom = runtime.currentRoom;
        alreadyApplied = runtime.worldApplied;
    }
    ActivityAckPayload ack = controlAck(NetworkPacketType::SNAPSHOT_CHUNK);
    ack.snapshotType = chunk.snapshotType;
    ack.roomID = chunk.roomID;
    ack.chunkIndex = chunk.chunkIndex;
    if (alreadyApplied)
    {
        if (chunk.activityID == runtime.activityID &&
            chunk.snapshotEpoch == runtime.snapshotEpoch &&
            chunk.roomID == expectedRoom && chunk.totalChunks == expectedCount)
        {
#if MULTIPLAYER_DEBUG
            if (multiplayerCombat != nullptr) ++multiplayerCombat->snapshotChunkDuplicates;
#endif
            sendActivityAckToHost(ack);
        }
        else
            recordSnapshotReject(chunk, "applied-snapshot-mismatch");
        return;
    }
    const bool duplicate = isDuplicateSnapshotChunk(runtime.snapshotReceiver, chunk);
    if (!acceptSnapshotChunk(runtime.snapshotReceiver, chunk, runtime.activityID,
                             expectedRoom, runtime.snapshotEpoch,
                             expectedCount))
    {
        recordSnapshotReject(chunk, "validation");
        return;
    }
    if (duplicate)
    {
#if MULTIPLAYER_DEBUG
        if (multiplayerCombat != nullptr) ++multiplayerCombat->snapshotChunkDuplicates;
#endif
        MP_DEBUGF("Snapshot duplicate type=%u epoch=%u chunk=%u/%u\n",
                  static_cast<unsigned>(chunk.snapshotType),
                  chunk.snapshotEpoch, chunk.chunkIndex + 1,
                  chunk.totalChunks);
    }
    if (chunk.snapshotType == SnapshotType::DUNGEON_GRAPH &&
        isSnapshotComplete(runtime.snapshotReceiver))
    {
        if (!applyDungeonGraph(runtime.snapshotReceiver.data,
                               runtime.snapshotReceiver.dataSize)) return;
        runtime.graphApplied = true;
        MP_DEBUG("Dungeon graph received");
        resetSnapshotReceiver(runtime.snapshotReceiver);
    }
    else if (chunk.snapshotType == SnapshotType::DUNGEON_ROOM_DETAIL &&
             isSnapshotComplete(runtime.snapshotReceiver))
    {
        if (!applyRoomDetailSnapshot(runtime.snapshotReceiver.data,
                                     runtime.snapshotReceiver.dataSize)) return;
        runtime.detailApplied = true;
        MP_DEBUG("Dungeon room detail received");
        resetSnapshotReceiver(runtime.snapshotReceiver);
    }
    finishClientLoading();
    sendActivityAckToHost(ack);
    MP_DEBUGF("Snapshot received type=%u epoch=%u chunk=%u/%u\n",
              static_cast<unsigned>(chunk.snapshotType), chunk.snapshotEpoch,
              chunk.chunkIndex + 1, chunk.totalChunks);
}

void processCharacterState(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID) return;
    PlayerCharacterStatePayload state{};
    if (!decodePlayerCharacterState(payload, payloadSize, state) ||
        state.activityID != runtime.activityID ||
        !isParticipant(state.character.playerID)) return;
    Participant& participant = runtime.participants[state.character.playerID];
    participantCharacter(state.character.playerID) = state.character;
    participant.characterReceived = true;
    finishClientLoading();
    sendActivityAckToHost(controlAck(
        NetworkPacketType::PLAYER_CHARACTER_STATE, state.character.playerID));
    MP_DEBUGF("Character state received P%u\n", state.character.playerID);
}

void processPlayerSpawn(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID) return;
    PlayerSpawnPayload spawn{};
    if (!decodePlayerSpawn(payload, payloadSize, spawn) ||
        spawn.activityID != runtime.activityID || !isParticipant(spawn.playerID) ||
        spawn.roomID != runtime.currentRoom) return;
    Participant& participant = runtime.participants[spawn.playerID];
    participant.spawn = spawn;
    participant.spawnReceived = true;
    sendActivityAckToHost(controlAck(
        NetworkPacketType::PLAYER_SPAWN, spawn.playerID));
    finishClientLoading();
    MP_DEBUGF("Player spawn received P%u at %u,%u\n",
              spawn.playerID, spawn.x, spawn.y);
}

void processActivityReady(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize,
    bool roomReady)
{
    if (!multiplayerSession.isHost() ||
        (runtime.phase != ActivityPhase::LOADING &&
         runtime.phase != ActivityPhase::ACTIVE) ||
        !isParticipant(sender)) return;
    ActivityReadyPayload ready{};
    if (!decodeActivityReady(payload, payloadSize, ready) ||
        ready.activityID != runtime.activityID) return;
    Participant& participant = runtime.participants[sender];
    if (ready.snapshotEpoch != participant.transferEpoch ||
        participant.syncStage != SyncStage::COMPLETE) return;
    participant.ready = true;
    if (roomReady)
    {
        participant.startAcked = false;
        participant.retryCount = 0;
        sendTargetedActivityStart(sender);
        MP_DEBUGF("Player %u Room %u ready\n", sender,
                  participant.spawn.roomID);
    }
    MP_DEBUGF("Player %u ready, epoch %u\n", sender, ready.snapshotEpoch);
}

void processActivityStart(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID) return;
    ActivityReadyPayload start{};
    if (!decodeActivityReady(payload, payloadSize, start) ||
        start.activityID != runtime.activityID ||
        start.snapshotEpoch != runtime.snapshotEpoch) return;
    ActivityAckPayload ack = controlAck(NetworkPacketType::ACTIVITY_START);
    if (runtime.phase == ActivityPhase::ACTIVE)
    {
        sendActivityAckToHost(ack);
        return;
    }
    if (runtime.phase != ActivityPhase::LOADING || !clientLoadComplete()) return;
    runtime.phase = ActivityPhase::ACTIVE;
    runtime.clientRoomLoading = false;
    runtime.pendingInvite = false;
    runtime.pendingInviteAccepted = false;
    if (isMultiplayerCombatActive())
    {
        const MultiplayerCombatantRef* current = currentCombatRef();
        if (current != nullptr)
        {
            Entity* currentEntity = resolveVisibleCombatant(*current);
            if (currentEntity != nullptr)
            {
                const MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                    multiplayerCombat->currentTurnIndex];
                currentEntity->turn.turnActive = true;
                currentEntity->turn.movementRemaining = slot.movementRemaining;
                currentEntity->turn.moveActionUsed = slot.moveActionUsed;
                currentEntity->turn.standardActionUsed =
                    slot.standardActionUsed;
            }
        }
    }
    setGameMessage(runtime.type == MultiplayerActivityType::DUNGEON
        ? dungeonEntranceMessage(dungeon.encounterTheme) : "Party entered forest.");
    sendActivityAckToHost(ack);
    MP_DEBUG("ACTIVITY_START received");
}

void processActivityLeave(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() || !isParticipant(sender) ||
        sender == HOST_PLAYER_ID) return;
    ActivityMemberPayload leave{};
    if (!decodeActivityMember(payload, payloadSize, leave) ||
        leave.activityID != runtime.activityID || leave.playerID != sender)
        return;
    removePlayerEntity(sender);
    runtime.participantMask &= ~playerBit(sender);
    runtime.participants[sender].participating = false;
    broadcastPlayerDespawn(sender);
    setGameMessage("An adventurer returned to Town.");
}

void processPlayerDespawn(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID) return;
    ActivityMemberPayload despawn{};
    if (!decodeActivityMember(payload, payloadSize, despawn) ||
        despawn.activityID != runtime.activityID) return;
    removePlayerEntity(despawn.playerID);
    runtime.participantMask &= ~playerBit(despawn.playerID);
    runtime.participants[despawn.playerID].participating = false;
}

void processActivityEnd(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID) return;
    ActivityMemberPayload end{};
    if (!decodeActivityMember(payload, payloadSize, end) ||
        end.activityID != runtime.activityID) return;
    endActivityLocally(runtime.phase == ActivityPhase::LOADING
        ? runtime.type == MultiplayerActivityType::DUNGEON
            ? "Unable to join dungeon." : "Unable to join forest."
        : "The host ended the activity.");
}

void processMoveRequest(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() || runtime.phase != ActivityPhase::ACTIVE ||
        !isParticipant(sender) || sender == HOST_PLAYER_ID) return;
    PlayerMoveRequestPayload request{};
    if (!decodePlayerMoveRequest(payload, payloadSize, request) ||
        request.activityID != runtime.activityID) return;
    if (isMultiplayerCombatActive())
    {
        const MultiplayerCombatantRef* current = currentCombatRef();
        if (current == nullptr ||
            current->kind != MultiplayerCombatantKind::PLAYER ||
            current->playerID != sender) return;
    }
    MP_DEBUGF("Player %u move request seq %u\n",
              sender, request.clientMovementSequence);
    Participant& participant = runtime.participants[sender];
    if (participant.hasMoveSequence &&
        !isNewerMovementSequence(request.clientMovementSequence,
                                 participant.lastMoveSequence)) return;
    const uint8_t senderRoom = participant.spawn.roomID;
    const uint8_t hostRoom = runtime.participants[HOST_PLAYER_ID].spawn.roomID;
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        !activateAuthoritativeDungeonRoom(senderRoom, ENTRY_START)) return;
    MultiplayerCombatSlot* combatSlot = nullptr;
    if (isMultiplayerCombatActive())
    {
        combatSlot = &multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex];
        uint8_t movingCount = 0;
        Entity* movingEntities = getActiveMapEntities(movingCount);
        Entity* movingPlayer = movingEntities != nullptr
            ? getPlayerEntityByOwner(movingEntities, movingCount, sender)
            : nullptr;
        if (movingPlayer != nullptr)
        {
            movingPlayer->turn.turnActive = true;
            movingPlayer->turn.movementRemaining =
                combatSlot->movementRemaining;
            movingPlayer->turn.moveActionUsed = combatSlot->moveActionUsed;
            movingPlayer->turn.standardActionUsed =
                combatSlot->standardActionUsed;
        }
        combat.waitingForPlayer = true;
    }
    const uint8_t descentMode = request.direction / 8;
    const Direction requestedDirection =
        static_cast<Direction>(request.direction % 8);
    bool roomChanged = false;
    if (descentMode != 0) {
        if (runtime.type != MultiplayerActivityType::DUNGEON ||
            isMultiplayerCombatActive()) return;
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        Entity* actor = entities ? getPlayerEntityByOwner(
            entities, count, sender) : nullptr;
        if (!actor) return;
        if (descentMode >= 3) {
            if (descentMode == 5) landFlyingEntity(*actor, false);
            else changeFlightAltitude(*actor, descentMode == 3 ? 1 : -1,
                                      false);
        } else {
            const DirectionOffset step = directionOffsets[requestedDirection];
            attemptExplicitElevationDescent(*actor,
                dungeon.rooms[dungeon.currentRoom].map,
                actor->x + step.dx, actor->y + step.dy,
                descentMode == 2, false);
        }
    } else tryMovePlayerAuthoritative(
        dungeon, sender, requestedDirection, false, roomChanged);
    checkAuthoritativeRoomCombat(sender);
    if (combatSlot != nullptr)
    {
        uint8_t movingCount = 0;
        Entity* movingEntities = getActiveMapEntities(movingCount);
        Entity* movingPlayer = movingEntities != nullptr
            ? getPlayerEntityByOwner(movingEntities, movingCount, sender)
            : nullptr;
        if (movingPlayer != nullptr)
        {
            combatSlot->movementRemaining =
                movingPlayer->turn.movementRemaining;
            combatSlot->moveActionUsed = movingPlayer->turn.moveActionUsed;
            combatSlot->standardActionUsed =
                movingPlayer->turn.standardActionUsed;
        }
        combat.waitingForPlayer = isLocalPlayersMultiplayerTurn();
    }
    participant.lastMoveSequence = request.clientMovementSequence;
    participant.hasMoveSequence = true;
    capturePlayersInLoadedDungeonRoom();
    sendAuthoritativePosition(
        sender, request.clientMovementSequence,
        requestedDirection);
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        senderRoom != hostRoom)
        restoreHostDungeonRoom();
    MP_DEBUGF("Player %u position broadcast seq %u\n",
              sender, request.clientMovementSequence);
}

void processPlayerPosition(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        runtime.phase != ActivityPhase::ACTIVE) return;
    PlayerPositionPayload position{};
    if (decodePlayerPosition(payload, payloadSize, position))
        applyPositionUpdate(position);
}

void processRoomTransitionRequest(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() || runtime.phase != ActivityPhase::ACTIVE ||
        runtime.type != MultiplayerActivityType::DUNGEON ||
        !isParticipant(sender) || sender == HOST_PLAYER_ID) return;
    PlayerRoomTransitionRequestPayload request{};
    if (!decodePlayerRoomTransitionRequest(payload, payloadSize, request) ||
        request.activityID != runtime.activityID) return;
    Participant& participant = runtime.participants[sender];
    if (participant.spawn.roomID != request.sourceRoomID ||
        participant.roomLoading ||
        (participant.hasTransitionSequence &&
         !isNewerMovementSequence(request.transitionSequence,
                                   participant.lastTransitionSequence))) return;
    if (isMultiplayerCombatActive())
    {
        const MultiplayerCombatantRef* current = currentCombatRef();
        if (current == nullptr ||
            current->kind != MultiplayerCombatantKind::PLAYER ||
            current->playerID != sender ||
            multiplayerCombat->slots[multiplayerCombat->currentTurnIndex]
                    .movementRemaining == 0)
            return;
    }
    participant.transitionPending = true;
    participant.lastTransitionSequence = request.transitionSequence;
    participant.hasTransitionSequence = true;
    participant.pendingTransitionDirection = request.direction;
    participant.pendingTransitionSourceRoom = request.sourceRoomID;
    MP_DEBUGF("Player %u transition request R%u direction=%u\n",
              sender, request.sourceRoomID, request.direction);

    const uint8_t hostRoom = runtime.participants[HOST_PLAYER_ID].spawn.roomID;
    if (!activateAuthoritativeDungeonRoom(request.sourceRoomID, ENTRY_START))
        return;
    uint8_t destinationRoom = NETWORK_NO_ROOM;
    RoomEntry entry = ENTRY_START;
    const bool valid = resolvePlayerDoorTransition(
        sender, static_cast<Direction>(request.direction),
        destinationRoom, entry);
    if (!valid)
    {
        participant.transitionPending = false;
        restoreHostDungeonRoom();
        sendAuthoritativePosition(
            sender, participant.lastMoveSequence,
            static_cast<Direction>(request.direction));
        return;
    }
    beginIndependentRoomTransition(
        sender, destinationRoom, entry, request.transitionSequence, millis());
    if (dungeon.loadedRoom != hostRoom) restoreHostDungeonRoom();
}

void processPlayerRoomChange(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        runtime.phase == ActivityPhase::NONE) return;
    PlayerRoomChangePayload change{};
    if (!decodePlayerRoomChange(payload, payloadSize, change) ||
        change.activityID != runtime.activityID ||
        !isParticipant(change.playerID)) return;
    Participant& participant = runtime.participants[change.playerID];
    const uint8_t previousRoom = participant.spawn.roomID;
    participant.spawn.roomID = change.roomID;
    participant.spawn.x = change.x;
    participant.spawn.y = change.y;
    participant.transitionEntry = change.entryDirection;
    if (multiplayerCombat != nullptr && multiplayerCombat->active)
        for (uint8_t index = 0; index < multiplayerCombat->combatantCount;
             ++index)
        {
            MultiplayerCombatantRef& reference =
                multiplayerCombat->slots[index].initiative.combatant;
            if (reference.kind == MultiplayerCombatantKind::PLAYER &&
                reference.playerID == change.playerID)
                reference.roomID = change.roomID;
        }
    if (change.playerID == runtime.localPlayerID) return;
    if (previousRoom == runtime.currentRoom)
        removePlayerEntity(change.playerID);
    if (change.roomID == runtime.currentRoom)
        spawnPlayerFromState(participantCharacter(change.playerID),
                             change.x, change.y);
    needsRedraw = true;
}

void processSharedGameplayMessage(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        runtime.phase == ActivityPhase::NONE) return;
    SharedGameplayMessagePayload message{};
    if (!decodeSharedGameplayMessage(payload, payloadSize, message) ||
        message.activityID != runtime.activityID) return;
    if (runtime.hasSharedMessageSequence &&
        !isNewerMovementSequence(message.messageSequence,
                                 runtime.lastSharedMessageSequence)) return;
    runtime.lastSharedMessageSequence = message.messageSequence;
    runtime.hasSharedMessageSequence = true;
    setGameMessage(message.text);
}

bool combatRefsEqual(
    const MultiplayerCombatantRef& left,
    const MultiplayerCombatantRef& right)
{
    return left.kind == right.kind && left.playerID == right.playerID &&
           left.roomID == right.roomID && left.entityID == right.entityID;
}

MultiplayerCombatantRef combatRefForEntity(const Entity& entity)
{
    MultiplayerCombatantRef reference{};
    reference.roomID = getCombatRoomID();
    if (entity.type == ENTITY_PLAYER && isValidPlayerID(entity.ownerPlayerID))
    {
        reference.kind = MultiplayerCombatantKind::PLAYER;
        reference.playerID = entity.ownerPlayerID;
        return reference;
    }
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    if (entity.type == ENTITY_MONSTER && entities != nullptr &&
        &entity >= entities && &entity < entities + count)
    {
        reference.kind = MultiplayerCombatantKind::MONSTER;
        reference.playerID = INVALID_PLAYER_ID;
        reference.entityID = static_cast<uint8_t>(&entity - entities + 1);
    }
    return reference;
}

Entity* resolveVisibleCombatant(const MultiplayerCombatantRef& reference)
{
    if (reference.roomID != getCombatRoomID()) return nullptr;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    if (entities == nullptr) return nullptr;
    if (reference.kind == MultiplayerCombatantKind::PLAYER)
        return getPlayerEntityByOwner(entities, count, reference.playerID);
    if (reference.kind != MultiplayerCombatantKind::MONSTER ||
        reference.entityID == 0 || reference.entityID > count) return nullptr;
    Entity* entity = &entities[reference.entityID - 1];
    return entity->type == ENTITY_MONSTER ? entity : nullptr;
}

int findCombatSlot(const MultiplayerCombatantRef& reference)
{
    if (multiplayerCombat == nullptr) return -1;
    for (uint8_t index = 0; index < multiplayerCombat->combatantCount; ++index)
        if (combatRefsEqual(multiplayerCombat->slots[index].initiative.combatant,
                            reference)) return index;
    return -1;
}

bool removeMultiplayerCombatants(uint16_t removedMask, bool authoritative)
{
    if (multiplayerCombat == nullptr || removedMask == 0)
        return false;

    const uint8_t originalCount = multiplayerCombat->combatantCount;
    uint8_t adjustedCurrent = multiplayerCombat->currentTurnIndex;
    uint8_t writeIndex = 0;
    bool currentRemoved = false;
    for (uint8_t readIndex = 0; readIndex < originalCount; ++readIndex)
    {
        if ((removedMask & (uint16_t{1} << readIndex)) != 0)
        {
            if (readIndex < multiplayerCombat->currentTurnIndex)
                --adjustedCurrent;
            else if (readIndex == multiplayerCombat->currentTurnIndex)
                currentRemoved = true;
            continue;
        }
        if (writeIndex != readIndex)
            multiplayerCombat->slots[writeIndex] =
                multiplayerCombat->slots[readIndex];
        ++writeIndex;
    }
    for (uint8_t index = writeIndex; index < originalCount; ++index)
        multiplayerCombat->slots[index] = MultiplayerCombatSlot{};
    multiplayerCombat->combatantCount = writeIndex;
    if (writeIndex == 0)
        adjustedCurrent = 0;
    else if (adjustedCurrent >= writeIndex)
    {
        adjustedCurrent = 0;
        if (currentRemoved) ++multiplayerCombat->round;
    }
    multiplayerCombat->currentTurnIndex = adjustedCurrent;
    if (authoritative)
        multiplayerCombat->removedCombatantsPending |= removedMask;
    return currentRemoved;
}

void clearMultiplayerCombatTurnStates()
{
    if (multiplayerCombat == nullptr) return;
    for (uint8_t index = 0; index < multiplayerCombat->combatantCount; ++index)
    {
        Entity* entity = resolveVisibleCombatant(
            multiplayerCombat->slots[index].initiative.combatant);
        if (entity != nullptr) {
            entity->turn = TurnState{};
            clearCombatCorrosion(entity->character);
            removeCondition(entity->character,
                CONDITION_ABERRATION_GRABBED);
            removeCondition(entity->character,
                CONDITION_GIBBERING_RESOLVED);
            removeCondition(entity->character,
                CONDITION_ELDRITCH_TERROR_RESOLVED);
            removeCondition(entity->character,
                CONDITION_MOUTHER_GROUND_USED);
            removeCondition(entity->character,
                CONDITION_BEHOLDER_ANTIMAGIC_FACING);
            removeCondition(entity->character,CONDITION_ABOLETH_DOMINATED);
            removeCondition(entity->character,
                CONDITION_ABOLETH_DOMINATION_IMMUNE);
            removeCondition(entity->character,
                CONDITION_ABOLETH_DOMINATION_COOLDOWN);
            removeCondition(entity->character,
                CONDITION_ABOLETH_ILLUSIONS_USED);
            const MultiplayerCombatantRef& reference =
                multiplayerCombat->slots[index].initiative.combatant;
            if (multiplayerSession.isHost() &&
                reference.kind == MultiplayerCombatantKind::PLAYER)
                copyCharacterToNetwork(reference.playerID,
                    entity->character,
                    participantCharacter(reference.playerID));
        }
    }
    uint8_t entityCount=0;
    Entity* entities=getActiveMapEntities(entityCount);
    for(uint8_t i=0;entities&&i<entityCount;++i) {
        if(isAbolethImage(entities[i])) {
            markEntityFootprintDirty(entities[i]);
            removeEntity(entities[i]);
            continue;
        }
        removeCondition(entities[i].character,CONDITION_ABOLETH_DOMINATED);
        removeCondition(entities[i].character,
            CONDITION_ABOLETH_DOMINATION_IMMUNE);
        removeCondition(entities[i].character,
            CONDITION_ABOLETH_DOMINATION_COOLDOWN);
        removeCondition(entities[i].character,
            CONDITION_ABOLETH_ILLUSIONS_USED);
    }
    backgroundNeedsRedraw = true;
    redrawType = REDRAW_FULL;
}

const MultiplayerCombatantRef* currentCombatRef()
{
    if (multiplayerCombat == nullptr || !multiplayerCombat->active ||
        multiplayerCombat->currentTurnIndex >= multiplayerCombat->combatantCount)
        return nullptr;
    return &multiplayerCombat->slots[multiplayerCombat->currentTurnIndex]
                .initiative.combatant;
}

void resetMultiplayerTurnState(MultiplayerCombatSlot& slot);
const char* combatantDisplayName(
    const MultiplayerCombatantRef& reference,
    const Entity* entity);

uint8_t combatRecipientMask()
{
    return static_cast<uint8_t>(runtime.participantMask &
                                ~playerBit(HOST_PLAYER_ID));
}

void sendPendingCombatPacket()
{
    if (multiplayerCombat == nullptr || multiplayerCombat->pendingSize == 0)
        return;
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        if ((multiplayerCombat->pendingPlayerMask & playerBit(playerID)) != 0)
            sendToPlayer(playerID, multiplayerCombat->pendingPacketType,
                         multiplayerCombat->pendingBytes,
                         multiplayerCombat->pendingSize,
                         NETWORK_FLAG_CONTROL_EVENT);
    multiplayerCombat->lastSendAt = millis();
}

bool queueReliableCombatPacket(
    NetworkPacketType packetType,
    uint16_t eventSequence,
    const uint8_t* bytes,
    size_t size)
{
    if (multiplayerCombat == nullptr || bytes == nullptr || size == 0 ||
        size > sizeof(multiplayerCombat->pendingBytes) ||
        multiplayerCombat->pendingSize != 0) return false;
    multiplayerCombat->pendingPacketType = packetType;
    multiplayerCombat->pendingEventSequence = eventSequence;
    multiplayerCombat->pendingPlayerMask = combatRecipientMask();
    multiplayerCombat->retryCount = 0;
    multiplayerCombat->pendingSize = static_cast<uint16_t>(size);
    memcpy(multiplayerCombat->pendingBytes, bytes, size);
    if (multiplayerCombat->pendingPlayerMask == 0)
    {
        multiplayerCombat->pendingSize = 0;
        return true;
    }
    sendPendingCombatPacket();
    return true;
}

void sendCombatAck(NetworkPacketType packetType, uint16_t eventSequence)
{
    MultiplayerCombatAckPayload ack{};
    ack.activityID = runtime.activityID;
    ack.combatID = multiplayerCombat->combatID;
    ack.eventSequence = eventSequence;
    ack.packetType = packetType;
    uint8_t bytes[COMBAT_ACK_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (encodeMultiplayerCombatAck(ack, bytes, sizeof(bytes), size))
        sendToHost(NetworkPacketType::COMBAT_ACK, bytes, size,
                   NETWORK_FLAG_CONTROL_EVENT);
}

void processCombatAck(
    PlayerID sender, const uint8_t* payload, uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() || multiplayerCombat == nullptr ||
        !multiplayerCombat->active || !isParticipant(sender)) return;
    MultiplayerCombatAckPayload ack{};
    if (!decodeMultiplayerCombatAck(payload, payloadSize, ack) ||
        ack.activityID != runtime.activityID ||
        ack.combatID != multiplayerCombat->combatID ||
        ack.eventSequence != multiplayerCombat->pendingEventSequence ||
        ack.packetType != multiplayerCombat->pendingPacketType) return;
    multiplayerCombat->pendingPlayerMask &= ~playerBit(sender);
    if (multiplayerCombat->pendingPlayerMask == 0)
    {
        multiplayerCombat->pendingSize = 0;
        multiplayerCombat->retryCount = 0;
    }
}

void applyCombatantEventState(
    const MultiplayerCombatantRef& reference,
    uint8_t x,
    uint8_t y,
    int16_t hp,
    uint8_t state)
{
    if (reference.kind == MultiplayerCombatantKind::PLAYER &&
        isValidPlayerID(reference.playerID))
    {
        NetworkCharacterState& character = participantCharacter(reference.playerID);
        character.currentHP = hp;
        character.characterState = state;
        runtime.participants[reference.playerID].spawn.roomID = reference.roomID;
        runtime.participants[reference.playerID].spawn.x = x;
        runtime.participants[reference.playerID].spawn.y = y;
    }
    Entity* entity = resolveVisibleCombatant(reference);
    if (entity == nullptr) return;
    const bool moved = entity->x != x || entity->y != y;
    const bool damaged = hp < entity->character.health.currentHP;
    markEntityFootprintDirty(*entity);
    entity->x = x;
    entity->y = y;
    entity->character.health.currentHP = hp;
    entity->character.state = static_cast<CharacterState>(state);
    if (moved)
        triggerEntityWalkPose(*entity,
            entity->type == ENTITY_MONSTER
                ? MONSTER_WALK_POSE_DURATION_MS
                : PLAYER_WALK_POSE_DURATION_MS);
    if (damaged && entity->character.state == STATE_ALIVE)
        triggerEntityHitPose(*entity);
    markEntityFootprintDirty(*entity);
    needsRedraw = true;
}

void processCombatBegin(
    PlayerID sender, const uint8_t* payload, uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        multiplayerCombat == nullptr) return;
    MultiplayerCombatBeginPayload begin{};
    if (!decodeMultiplayerCombatBegin(payload, payloadSize, begin) ||
        begin.activityID != runtime.activityID) return;
    if (multiplayerCombat->active && begin.combatID == multiplayerCombat->combatID &&
        (!isNewerMovementSequence(begin.eventSequence,
                                  multiplayerCombat->lastEventSequence)))
    {
        sendCombatAck(NetworkPacketType::COMBAT_BEGIN, begin.eventSequence);
        return;
    }
    const bool reinforcementUpdate = multiplayerCombat->active &&
        begin.combatID == multiplayerCombat->combatID;
    MultiplayerCombatSlot priorCurrent{};
    if (reinforcementUpdate &&
        multiplayerCombat->currentTurnIndex < multiplayerCombat->combatantCount)
        priorCurrent = multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex];
    if (!reinforcementUpdate)
        resetCombatRuntimePreservingExplorationAbility();
    multiplayerCombat->active = true;
    multiplayerCombat->combatID = begin.combatID;
    multiplayerCombat->lastEventSequence = begin.eventSequence;
    multiplayerCombat->hasEventSequence = true;
    multiplayerCombat->combatantCount = begin.combatantCount;
    multiplayerCombat->currentTurnIndex = begin.currentTurnIndex;
    multiplayerCombat->round = begin.round;
    if (multiplayerCombat->pendingPacketType ==
        NetworkPacketType::COMBAT_ACTION_REQUEST)
    {
        multiplayerCombat->pendingSize = 0;
        multiplayerCombat->retryCount = 0;
    }
    for (uint8_t index = 0; index < begin.combatantCount; ++index)
    {
        MultiplayerCombatSlot& slot = multiplayerCombat->slots[index];
        slot.initiative = begin.combatants[index];
        Entity* entity = resolveVisibleCombatant(
            begin.combatants[index].combatant);
        if (entity != nullptr && entity->type == ENTITY_MONSTER)
        {
            slot.initialUnawareTurn = !entity->awareOfPlayer;
            if (slot.initialUnawareTurn)
                addCondition(entity->character, CONDITION_FLAT_FOOTED, 0, 0);
            markEntityFootprintDirty(*entity);
        }
    }
    if (reinforcementUpdate)
    {
        const int priorIndex = findCombatSlot(priorCurrent.initiative.combatant);
        if (priorIndex >= 0)
        {
            MultiplayerCombatSlot& current = multiplayerCombat->slots[priorIndex];
            current.movementRemaining = priorCurrent.movementRemaining;
            current.moveActionUsed = priorCurrent.moveActionUsed;
            current.standardActionUsed = priorCurrent.standardActionUsed;
            current.fullDefense = priorCurrent.fullDefense;
        }
    }
    else
        resetMultiplayerTurnState(
            multiplayerCombat->slots[multiplayerCombat->currentTurnIndex]);
    combat.active = true;
    combat.phase = COMBAT_TURN;
    combat.waitingForPlayer = isLocalPlayersMultiplayerTurn();
    setGameMessage(reinforcementUpdate
        ? "More enemies join combat!" : "Combat begins!");
    sendCombatAck(NetworkPacketType::COMBAT_BEGIN, begin.eventSequence);
    setFullMapRedraw();
}

void processCombatEvent(
    PlayerID sender,
    NetworkPacketType packetType,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        multiplayerCombat == nullptr || !multiplayerCombat->active) return;
    MultiplayerCombatEventPayload event{};
    if (!decodeMultiplayerCombatEvent(payload, payloadSize, event) ||
        event.activityID != runtime.activityID ||
        event.combatID != multiplayerCombat->combatID) return;
    if (multiplayerCombat->hasEventSequence &&
        !isNewerMovementSequence(event.eventSequence,
                                 multiplayerCombat->lastEventSequence))
    {
        sendCombatAck(packetType, event.eventSequence);
        return;
    }
    multiplayerCombat->lastEventSequence = event.eventSequence;
    multiplayerCombat->hasEventSequence = true;
    MultiplayerCombatActionRequestPayload pendingAction{};
    const bool pendingSearch = multiplayerCombat->pendingPacketType ==
            NetworkPacketType::COMBAT_ACTION_REQUEST &&
        multiplayerCombat->pendingSize != 0 &&
        decodeMultiplayerCombatActionRequest(multiplayerCombat->pendingBytes,
            multiplayerCombat->pendingSize, pendingAction) &&
        pendingAction.action == MultiplayerCombatActionType::SEARCH;
    // Unrelated events must not discard the selected Search tile before its
    // authoritative result can offer a separate disarm action.
    const bool ownActionResult =
        event.eventType == MultiplayerCombatEventType::ACTION_RESULT &&
        event.actor.kind == MultiplayerCombatantKind::PLAYER &&
        event.actor.playerID == runtime.localPlayerID;
    if (multiplayerCombat->pendingPacketType ==
            NetworkPacketType::COMBAT_ACTION_REQUEST &&
        (!pendingSearch || ownActionResult))
    {
        multiplayerCombat->pendingSize = 0;
        multiplayerCombat->retryCount = 0;
    }
    applyCombatantEventState(event.actor, event.actorX, event.actorY,
                             event.actorHP, event.actorState);
    applyCombatantEventState(event.target, event.targetX, event.targetY,
                             event.targetHP, event.targetState);
    if ((event.actionFlags & MULTIPLAYER_COMBAT_ACTION_POSE) != 0)
    {
        Entity* actor = resolveVisibleCombatant(event.actor);
        if (actor != nullptr) triggerEntityActionPose(*actor);
    }
    Entity* previousTurnEntity = getVisibleMultiplayerCurrentCombatant();
    if (previousTurnEntity != nullptr)
        markEntityFootprintDirty(*previousTurnEntity);
    removeMultiplayerCombatants(event.removedCombatants, false);
    multiplayerCombat->currentTurnIndex = event.currentTurnIndex;
    multiplayerCombat->round = event.round;
    Entity* currentTurnEntity = getVisibleMultiplayerCurrentCombatant();
    if (currentTurnEntity != nullptr)
        markEntityFootprintDirty(*currentTurnEntity);
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        event.actor.roomID < NETWORK_MAX_DUNGEON_ROOMS)
        runtime.roomRevisions[event.actor.roomID] = event.roomRevision;
    if (event.textLength > 0) setGameMessage(event.text);
    if (pendingSearch && event.actor.kind == MultiplayerCombatantKind::PLAYER &&
        event.actor.playerID == runtime.localPlayerID &&
        (event.actionFlags & MULTIPLAYER_COMBAT_SEARCH_TRAP_FOUND))
        offerDisarmForTile(pendingAction.targetX, pendingAction.targetY);
    else if (pendingSearch &&
        event.actor.kind == MultiplayerCombatantKind::PLAYER &&
        event.actor.playerID == runtime.localPlayerID &&
        (event.actionFlags & MULTIPLAYER_COMBAT_SEARCH_IMPORTANT) == 0)
        presentLocalSearchObservationAt(
            pendingAction.targetX, pendingAction.targetY);
    if (packetType == NetworkPacketType::COMBAT_END ||
        event.eventType == MultiplayerCombatEventType::COMBAT_ENDED)
    {
        sendCombatAck(packetType, event.eventSequence);
        clearMultiplayerCombatTurnStates();
        clearCombatMapEffects();
        resetCombatRuntimePreservingExplorationAbility();
        combat = Combat{};
        setFullMapRedraw();
        return;
    }
    else
    {
        MultiplayerCombatSlot& slot = multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex];
        slot.movementRemaining = event.movementRemaining;
        slot.moveActionUsed =
            (event.actionFlags & MULTIPLAYER_COMBAT_MOVE_ACTION_USED) != 0;
        slot.standardActionUsed =
            (event.actionFlags & MULTIPLAYER_COMBAT_STANDARD_ACTION_USED) != 0;
        slot.fullDefense =
            (event.actionFlags & MULTIPLAYER_COMBAT_FULL_DEFENSE) != 0;
        if (currentTurnEntity != nullptr)
        {
            currentTurnEntity->turn.turnActive = true;
            currentTurnEntity->turn.movementRemaining = slot.movementRemaining;
            currentTurnEntity->turn.moveActionUsed = slot.moveActionUsed;
            currentTurnEntity->turn.standardActionUsed =
                slot.standardActionUsed;
            currentTurnEntity->turn.fullDefense = slot.fullDefense;
        }
        combat.waitingForPlayer = isLocalPlayersMultiplayerTurn();
    }
    sendCombatAck(packetType, event.eventSequence);
}

bool processAuthoritativeCombatAction(
    PlayerID sender, const MultiplayerCombatActionRequestPayload& request);

void processCombatActionRequest(
    PlayerID sender, const uint8_t* payload, uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() || multiplayerCombat == nullptr ||
        !multiplayerCombat->active || multiplayerCombat->pendingSize != 0)
        return;
    MultiplayerCombatActionRequestPayload request{};
    if (!decodeMultiplayerCombatActionRequest(payload, payloadSize, request) ||
        request.activityID != runtime.activityID ||
        request.combatID != multiplayerCombat->combatID ||
        !isValidPlayerID(sender) || request.actor.playerID != sender) return;
    if (multiplayerCombat->hasActionSequence[sender] &&
        !isNewerMovementSequence(request.actionSequence,
            multiplayerCombat->lastActionSequence[sender])) return;
    multiplayerCombat->hasActionSequence[sender] = true;
    multiplayerCombat->lastActionSequence[sender] = request.actionSequence;
    processAuthoritativeCombatAction(sender, request);
}

void handleGameplayPacket(
    PlayerID sender,
    NetworkPacketType packetType,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (participantCharacters == nullptr) return;
    switch (packetType)
    {
        case NetworkPacketType::TRAVEL_INVITE:
            processTravelInvite(sender, payload, payloadSize);
            break;
        case NetworkPacketType::TRAVEL_ACCEPT:
        case NetworkPacketType::TRAVEL_DECLINE:
            processTravelResponse(sender, packetType, payload, payloadSize);
            break;
        case NetworkPacketType::ACTIVITY_PREPARE:
            processActivityPrepare(sender, payload, payloadSize);
            break;
        case NetworkPacketType::DUNGEON_BEGIN:
            processDungeonBegin(sender, payload, payloadSize);
            break;
        case NetworkPacketType::FOREST_BEGIN:
            processForestBegin(sender, payload, payloadSize);
            break;
        case NetworkPacketType::ROOM_TRANSITION:
            processRoomTransition(sender, payload, payloadSize);
            break;
        case NetworkPacketType::SNAPSHOT_CHUNK:
            processSnapshotChunk(sender, payload, payloadSize);
            break;
        case NetworkPacketType::PLAYER_CHARACTER_STATE:
            processCharacterState(sender, payload, payloadSize);
            break;
        case NetworkPacketType::PLAYER_SPAWN:
            processPlayerSpawn(sender, payload, payloadSize);
            break;
        case NetworkPacketType::PLAYER_DESPAWN:
            processPlayerDespawn(sender, payload, payloadSize);
            break;
        case NetworkPacketType::ACTIVITY_READY:
            processActivityReady(sender, payload, payloadSize, false);
            break;
        case NetworkPacketType::ROOM_READY:
            processActivityReady(sender, payload, payloadSize, true);
            break;
        case NetworkPacketType::ACTIVITY_START:
            processActivityStart(sender, payload, payloadSize);
            break;
        case NetworkPacketType::ACTIVITY_LEAVE:
            processActivityLeave(sender, payload, payloadSize);
            break;
        case NetworkPacketType::ACTIVITY_END:
            processActivityEnd(sender, payload, payloadSize);
            break;
        case NetworkPacketType::PLAYER_MOVE_REQUEST:
            processMoveRequest(sender, payload, payloadSize);
            break;
        case NetworkPacketType::PLAYER_POSITION:
            processPlayerPosition(sender, payload, payloadSize);
            break;
        case NetworkPacketType::PLAYER_ROOM_TRANSITION_REQUEST:
            processRoomTransitionRequest(sender, payload, payloadSize);
            break;
        case NetworkPacketType::PLAYER_ROOM_CHANGE:
            processPlayerRoomChange(sender, payload, payloadSize);
            break;
        case NetworkPacketType::EXPLORATION_ABILITY_COMMAND:
            processExplorationAbilityCommand(sender, payload, payloadSize);
            break;
        case NetworkPacketType::EXPLORATION_ABILITY_RESULT:
            processExplorationAbilityResult(sender, payload, payloadSize);
            break;
        case NetworkPacketType::EXPLORATION_ACTION_EVENT:
            processExplorationActionEvent(sender, payload, payloadSize);
            break;
        case NetworkPacketType::SHARED_GAMEPLAY_MESSAGE:
            processSharedGameplayMessage(sender, payload, payloadSize);
            break;
        case NetworkPacketType::COMBAT_BEGIN:
            processCombatBegin(sender, payload, payloadSize);
            break;
        case NetworkPacketType::COMBAT_ACTION_REQUEST:
            processCombatActionRequest(sender, payload, payloadSize);
            break;
        case NetworkPacketType::COMBAT_ACTION_RESULT:
        case NetworkPacketType::COMBAT_TURN:
        case NetworkPacketType::COMBAT_END:
            processCombatEvent(sender, packetType, payload, payloadSize);
            break;
        case NetworkPacketType::COMBAT_ACK:
            processCombatAck(sender, payload, payloadSize);
            break;
        case NetworkPacketType::ACK:
            processActivityAck(sender, payload, payloadSize);
            break;
        default:
            break;
    }
}

void removeDisconnectedParticipants()
{
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        Participant& participant = runtime.participants[playerID];
        if (!participant.participating ||
            multiplayerSession.getMember(playerID) != nullptr) continue;
        char message[48] = {};
        const NetworkCharacterState& character = participantCharacter(playerID);
        snprintf(message, sizeof(message), "%s disconnected.",
                 character.displayName[0] != '\0'
                    ? character.displayName : "Adventurer");
        removePlayerEntity(playerID);
        runtime.participantMask &= ~playerBit(playerID);
        participant.participating = false;
        if (multiplayerCombat != nullptr)
        {
            multiplayerCombat->pendingPlayerMask &= ~playerBit(playerID);
            if (multiplayerCombat->pendingPlayerMask == 0)
                multiplayerCombat->pendingSize = 0;
        }
        if (multiplayerSession.isHost()) broadcastPlayerDespawn(playerID);
        setGameMessage(message);
    }
}

bool multiplayerCombatantAlive(const MultiplayerCombatantRef& reference)
{
    if (reference.kind == MultiplayerCombatantKind::PLAYER)
    {
        if (!isValidPlayerID(reference.playerID) ||
            !isParticipant(reference.playerID)) return false;
        const NetworkCharacterState& character = participantCharacter(reference.playerID);
        return character.currentHP > 0 &&
               character.characterState == STATE_ALIVE;
    }
    if (reference.kind != MultiplayerCombatantKind::MONSTER ||
        reference.entityID == 0)
        return false;
    if (runtime.type == MultiplayerActivityType::FOREST)
    {
        Entity* entity = resolveVisibleCombatant(reference);
        return entity != nullptr && entity->active &&
               entity->character.state == STATE_ALIVE;
    }
    if (reference.roomID >= dungeon.roomCount) return false;
    if (reference.roomID == dungeon.loadedRoom)
    {
        Entity* entity = resolveVisibleCombatant(reference);
        return entity != nullptr && entity->active &&
               entity->character.state == STATE_ALIVE;
    }
    const DungeonRoomRuntime& room = dungeon.roomRuntime[reference.roomID];
    const uint8_t index = reference.entityID - 1;
    if (!room.persistenceReady || index >= room.persistentEntityCount)
        return false;
    const PersistentEntity& entity =
        room.entityStorage.compact.persistentEntities[index];
    return entity.type == ENTITY_MONSTER &&
           (entity.flags & PERSISTENT_ENTITY_ACTIVE) != 0 &&
           entity.payload.monster.state == STATE_ALIVE &&
           entity.payload.monster.currentHP > 0;
}

bool pruneDefeatedMultiplayerCombatants()
{
    uint16_t removedMask = 0;
    for (uint8_t index = 0; index < multiplayerCombat->combatantCount; ++index)
    {
        if (!multiplayerCombatantAlive(
                multiplayerCombat->slots[index].initiative.combatant))
        {
            removedMask |= uint16_t{1} << index;
        }
    }
    return removeMultiplayerCombatants(removedMask, true);
}

bool hasLivingMultiplayerHostile()
{
    for (uint8_t index = 0; index < multiplayerCombat->combatantCount; ++index)
    {
        const MultiplayerCombatantRef& reference =
            multiplayerCombat->slots[index].initiative.combatant;
        if (reference.kind == MultiplayerCombatantKind::MONSTER &&
            multiplayerCombatantAlive(reference)) return true;
    }
    return false;
}

bool hasLivingMultiplayerPlayer()
{
    for (uint8_t index = 0; index < multiplayerCombat->combatantCount; ++index)
    {
        const MultiplayerCombatantRef& reference =
            multiplayerCombat->slots[index].initiative.combatant;
        if (reference.kind == MultiplayerCombatantKind::PLAYER &&
            multiplayerCombatantAlive(reference)) return true;
    }
    return false;
}

void resetMultiplayerTurnState(MultiplayerCombatSlot& slot)
{
    slot.moveActionUsed = false;
    slot.standardActionUsed = false;
    slot.fullDefense = false;
    slot.supernaturalProcessed = false;
    const MultiplayerCombatantRef& reference = slot.initiative.combatant;
    if (multiplayerSession.isHost() &&
        reference.kind == MultiplayerCombatantKind::MONSTER)
    {
        multiplayerCombat->watchdogTurnIndex =
            multiplayerCombat->currentTurnIndex;
        multiplayerCombat->watchdogRound = multiplayerCombat->round;
        multiplayerCombat->enemyTurnWatchdog.reset(millis());
    }
    if (reference.kind == MultiplayerCombatantKind::PLAYER &&
        reference.playerID == multiplayerCombat->openingAbilityPlayerID)
    {
        slot.standardActionUsed = true;
        multiplayerCombat->openingAbilityPlayerID = INVALID_PLAYER_ID;
    }
    if (reference.kind == MultiplayerCombatantKind::MONSTER &&
        slot.initialUnawareTurn)
    {
        slot.standardActionUsed = true;
        slot.initialUnawareTurn = false;
    }
    slot.movementRemaining = reference.kind == MultiplayerCombatantKind::PLAYER &&
        isValidPlayerID(reference.playerID)
        ? participantCharacter(reference.playerID).speed
        : 6;
    Entity* entity = resolveVisibleCombatant(reference);
    if (entity != nullptr)
    {
        entity->turn = TurnState{};
        entity->turn.turnActive = true;
        entity->turn.movementRemaining = slot.movementRemaining;
        entity->turn.fullDefense = slot.fullDefense;
        entity->turn.standardActionUsed = slot.standardActionUsed;
        if (reference.kind == MultiplayerCombatantKind::MONSTER)
            removeCondition(entity->character, CONDITION_FLAT_FOOTED);
    }
}

void tickMultiplayerAnkhegPuddles(uint8_t roomID)
{
    if (!multiplayerSession.isHost() ||
        runtime.type != MultiplayerActivityType::DUNGEON ||
        multiplayerRoomEffects == nullptr ||
        roomID >= NETWORK_MAX_DUNGEON_ROOMS) return;
    bool changed = false;
    MapEffect* stored = multiplayerRoomEffects[roomID].effects;
    for (uint8_t i = 0; i < MAX_MAP_EFFECTS; ++i) {
        MapEffect& puddle = stored[i];
        if (!puddle.active || puddle.type != MAP_EFFECT_ACID_PUDDLE)
            continue;
        if (puddle.roundsRemaining > 0) --puddle.roundsRemaining;
        if (dungeon.loadedRoom == roomID &&
            activeMapEffects[i].type == MAP_EFFECT_ACID_PUDDLE) {
            if (puddle.roundsRemaining == 0)
                removeMapEffect(activeMapEffects[i]);
            else
                activeMapEffects[i].roundsRemaining = puddle.roundsRemaining;
        }
        if (puddle.roundsRemaining == 0) puddle = MapEffect{};
        changed = true;
    }
    if (changed && ++runtime.roomRevisions[roomID] == 0)
        runtime.roomRevisions[roomID] = 1;
}

void clearMultiplayerAnkhegPuddles()
{
    if (multiplayerRoomEffects == nullptr) return;
    for (uint8_t room = 0; room < NETWORK_MAX_DUNGEON_ROOMS; ++room) {
        bool changed = false;
        for (MapEffect& effect : multiplayerRoomEffects[room].effects)
            if (effect.active && effect.type == MAP_EFFECT_ACID_PUDDLE) {
                effect = MapEffect{};
                changed = true;
            }
        if (changed && multiplayerSession.isHost() &&
            ++runtime.roomRevisions[room] == 0)
            runtime.roomRevisions[room] = 1;
    }
}

void advanceMultiplayerTurn()
{
    if (multiplayerCombat == nullptr || multiplayerCombat->combatantCount == 0)
        return;
    multiplayerCombat->enemyTurnWatchdog.armed = false;
    const MultiplayerCombatantRef* previous = currentCombatRef();
    const uint8_t encounterRoom = previous != nullptr
        ? previous->roomID : runtime.currentRoom;
    Entity* previousVisible = getVisibleMultiplayerCurrentCombatant();
    if (previousVisible != nullptr) markEntityFootprintDirty(*previousVisible);
    for (uint8_t attempts = 0; attempts < multiplayerCombat->combatantCount;
         ++attempts)
    {
        ++multiplayerCombat->currentTurnIndex;
        if (multiplayerCombat->currentTurnIndex >=
            multiplayerCombat->combatantCount)
        {
            multiplayerCombat->currentTurnIndex = 0;
            ++multiplayerCombat->round;
            tickMultiplayerAnkhegPuddles(encounterRoom);
        }
        MultiplayerCombatSlot& slot = multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex];
        if (multiplayerCombatantAlive(slot.initiative.combatant))
        {
            resetMultiplayerTurnState(slot);
            break;
        }
    }
    Entity* currentVisible = getVisibleMultiplayerCurrentCombatant();
    if (currentVisible != nullptr) markEntityFootprintDirty(*currentVisible);
    needsRedraw = true;
    combat.waitingForPlayer = isLocalPlayersMultiplayerTurn();
}

void fillCombatEventState(
    MultiplayerCombatEventPayload& event,
    const MultiplayerCombatantRef& reference,
    bool actor)
{
    Entity* entity = resolveVisibleCombatant(reference);
    uint8_t x = 0;
    uint8_t y = 0;
    int16_t hp = 0;
    uint8_t state = STATE_DEAD;
    if (reference.kind == MultiplayerCombatantKind::PLAYER &&
        isValidPlayerID(reference.playerID))
    {
        const Participant& participant = runtime.participants[reference.playerID];
        const NetworkCharacterState& character = participantCharacter(reference.playerID);
        x = participant.spawn.x;
        y = participant.spawn.y;
        hp = character.currentHP;
        state = character.characterState;
    }
    else if (runtime.type == MultiplayerActivityType::DUNGEON &&
             reference.kind == MultiplayerCombatantKind::MONSTER &&
             reference.roomID < dungeon.roomCount && reference.entityID > 0 &&
             reference.roomID != dungeon.loadedRoom)
    {
        const DungeonRoomRuntime& room = dungeon.roomRuntime[reference.roomID];
        const uint8_t index = reference.entityID - 1;
        if (room.persistenceReady && index < room.persistentEntityCount)
        {
            const PersistentEntity& persistent =
                room.entityStorage.compact.persistentEntities[index];
            if (persistent.type == ENTITY_MONSTER)
            {
                x = persistent.x;
                y = persistent.y;
                hp = static_cast<int16_t>(persistent.payload.monster.currentHP);
                state = static_cast<uint8_t>(persistent.payload.monster.state);
            }
        }
    }
    if (entity != nullptr)
    {
        x = entity->x;
        y = entity->y;
        hp = static_cast<int16_t>(entity->character.health.currentHP);
        state = static_cast<uint8_t>(entity->character.state);
    }
    if (actor)
    {
        event.actor = reference;
        event.actorX = x;
        event.actorY = y;
        event.actorHP = hp;
        event.actorState = state;
    }
    else
    {
        event.target = reference;
        event.targetX = x;
        event.targetY = y;
        event.targetHP = hp;
        event.targetState = state;
    }
}

bool emitCombatEvent(
    NetworkPacketType packetType,
    MultiplayerCombatEventType eventType,
    const MultiplayerCombatantRef& actor,
    const MultiplayerCombatantRef& target,
    const char* message,
    bool actionPose = false,
    uint8_t additionalFlags = 0)
{
    MultiplayerCombatEventPayload event{};
    event.activityID = runtime.activityID;
    event.combatID = multiplayerCombat->combatID;
    event.eventSequence = multiplayerCombat->nextEventSequence++;
    if (multiplayerCombat->nextEventSequence == 0)
        multiplayerCombat->nextEventSequence = 1;
    event.eventType = eventType;
    event.currentTurnIndex = multiplayerCombat->currentTurnIndex;
    event.round = multiplayerCombat->round;
    event.removedCombatants = multiplayerCombat->removedCombatantsPending;
    const MultiplayerCombatSlot& currentSlot = multiplayerCombat->slots[
        multiplayerCombat->currentTurnIndex];
    event.movementRemaining = currentSlot.movementRemaining;
    if (currentSlot.moveActionUsed)
        event.actionFlags |= MULTIPLAYER_COMBAT_MOVE_ACTION_USED;
    if (currentSlot.standardActionUsed)
        event.actionFlags |= MULTIPLAYER_COMBAT_STANDARD_ACTION_USED;
    if (currentSlot.fullDefense)
        event.actionFlags |= MULTIPLAYER_COMBAT_FULL_DEFENSE;
    if (actionPose)
        event.actionFlags |= MULTIPLAYER_COMBAT_ACTION_POSE;
    event.actionFlags |= additionalFlags;
    fillCombatEventState(event, actor, true);
    fillCombatEventState(event, target, false);
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        actor.roomID < NETWORK_MAX_DUNGEON_ROOMS)
        event.roomRevision = runtime.roomRevisions[actor.roomID];
    if (message != nullptr)
    {
        char combined[SHARED_MESSAGE_TEXT_SIZE] = {};
        snprintf(combined, sizeof(combined), "%s", message);
        if (eventType != MultiplayerCombatEventType::COMBAT_ENDED)
        {
            const MultiplayerCombatantRef* next = currentCombatRef();
            if (next != nullptr)
            {
                const char* nextName = combatantDisplayName(
                    *next, resolveVisibleCombatant(*next));
                const size_t used = strnlen(combined, sizeof(combined));
                if (used < sizeof(combined) - 1)
                    snprintf(combined + used, sizeof(combined) - used,
                             " %s's turn.", nextName);
            }
        }
        const size_t length = strnlen(combined, SHARED_MESSAGE_TEXT_SIZE - 1);
        memcpy(event.text, combined, length);
        event.text[length] = '\0';
        event.textLength = static_cast<uint8_t>(length);
        setGameMessage(event.text);
    }
    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    const bool queued =
        encodeMultiplayerCombatEvent(event, bytes, sizeof(bytes), size) &&
        queueReliableCombatPacket(packetType, event.eventSequence, bytes, size);
    if (queued) multiplayerCombat->removedCombatantsPending = 0;
    return queued;
}

bool prepareCombatantRoom(const MultiplayerCombatantRef& reference)
{
    if (runtime.type != MultiplayerActivityType::DUNGEON) return true;
    if (reference.roomID != dungeon.loadedRoom) {
        if (!activateAuthoritativeDungeonRoom(reference.roomID, ENTRY_START))
            return false;
        for (uint8_t index = 0; index < multiplayerCombat->combatantCount; ++index)
        {
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[index];
            if (slot.initiative.combatant.roomID != reference.roomID) continue;
            Entity* entity = resolveVisibleCombatant(slot.initiative.combatant);
            if (entity == nullptr) continue;
            entity->turn.turnActive = true;
            entity->turn.movementRemaining = slot.movementRemaining;
            entity->turn.moveActionUsed = slot.moveActionUsed;
            entity->turn.standardActionUsed = slot.standardActionUsed;
            entity->turn.fullDefense = slot.fullDefense;
        }
    }
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t source = 0; entities != nullptr && source < count; ++source) {
        Entity& undead = entities[source];
        if (!undead.active ||
            (undead.monsterID != MONSTER_GHAST &&
             !hasUndeadFearAura(undead.monsterID))) continue;
        for (uint8_t targetIndex = 0; targetIndex < count; ++targetIndex) {
            Entity& victim = entities[targetIndex];
            if (victim.type != ENTITY_PLAYER ||
                victim.ownerPlayerID == INVALID_PLAYER_ID) continue;
            UndeadEffectResult result = UNDEAD_EFFECT_NONE;
            if (undead.monsterID == MONSTER_GHAST &&
                !hasUndeadSourceSave(victim.character,
                    CONDITION_STENCH_RESOLVED, source) &&
                getEntityGridDistance(undead, victim) <= 2)
                result = resolveGhastStench(undead, victim, source,
                    rollDie(20));
            if (hasUndeadFearAura(undead.monsterID) &&
                undead.awareOfPlayer &&
                !hasUndeadSourceSave(victim.character,
                    CONDITION_DESPAIR_RESOLVED, source))
                result = resolveMummyDespair(undead, victim, source,
                    rollDie(20));
            if (result != UNDEAD_EFFECT_APPLIED &&
                result != UNDEAD_EFFECT_RESISTED) continue;
            copyCharacterToNetwork(victim.ownerPlayerID, victim.character,
                participantCharacter(victim.ownerPlayerID));
            if (result == UNDEAD_EFFECT_APPLIED)
                publishSharedGameplayMessage(undead.monsterID == MONSTER_GHAST
                    ? "Ghast stench sickens a player (-2)."
                    : "An undead fear aura frightens a player.");
            else
                publishSharedGameplayMessage(undead.monsterID == MONSTER_GHAST
                    ? "A player resists the Ghast's stench."
                    : "A player resists the undead fear aura.");
        }
    }
    return true;
}

void saveCombatRoomAndRestoreHost(uint8_t changedRoom)
{
    pruneAbolethIllusions();
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        dungeon.loadedRoom == changedRoom && dungeon.entities != nullptr)
        for (uint8_t index = 0; index < dungeon.entityCount; ++index) {
            Entity& entity = dungeon.entities[index];
            if (entity.active && entity.monsterID == MONSTER_MIMIC &&
                entity.character.state == STATE_DEAD) {
                generateCorpseLoot(entity, dungeon.encounterLevel);
                releaseMimicRewardChest(entity);
                if (entity.loot.itemCount == 0 && entity.loot.gold == 0)
                    entity.active = false;
            }
        }
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        changedRoom < NETWORK_MAX_DUNGEON_ROOMS)
    {
        if (++runtime.roomRevisions[changedRoom] == 0)
            runtime.roomRevisions[changedRoom] = 1;
        capturePlayersInLoadedDungeonRoom();
        refreshHostParticipantCharacters();
        captureMultiplayerRoomEffects(changedRoom);
    }
    if (runtime.type == MultiplayerActivityType::DUNGEON)
        restoreHostDungeonRoom();
}

void scheduleRoomRefreshForClients(uint8_t roomID)
{
    if (!multiplayerSession.isHost()) return;
    if (runtime.type == MultiplayerActivityType::DUNGEON &&
        roomID >= NETWORK_MAX_DUNGEON_ROOMS) return;
    if (runtime.type == MultiplayerActivityType::FOREST)
    {
        roomID = runtime.currentRoom;
        if (++runtime.snapshotEpoch == 0) ++runtime.snapshotEpoch;
    }
    const uint32_t now = millis();
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        Participant& participant = runtime.participants[playerID];
        if (!participant.participating ||
            (runtime.type == MultiplayerActivityType::DUNGEON &&
             participant.spawn.roomID != roomID) || participant.roomLoading)
            continue;
        participant.roomLoading = true;
        participant.ready = false;
        participant.startAcked = false;
        participant.transferRoom = roomID;
        participant.transferEpoch = runtime.type == MultiplayerActivityType::DUNGEON
            ? runtime.roomRevisions[roomID] : runtime.snapshotEpoch;
        participant.transferIncludesGraph = false;
        participant.transitionEntry = ENTRY_START;
        participant.roomLoadStartedAt = now;
        participant.syncStage = SyncStage::PREPARE;
        participant.syncItem = 0;
        participant.retryCount = 0;
        participant.awaitingAck = false;
        participant.lastSendAt = 0;
        MP_DEBUGF("Refreshing Room %u revision %u for Player %u\n",
                  roomID, participant.transferEpoch, playerID);
    }
}

const char* combatantDisplayName(
    const MultiplayerCombatantRef& reference,
    const Entity* entity)
{
    if (reference.kind == MultiplayerCombatantKind::PLAYER &&
        isValidPlayerID(reference.playerID))
        return participantCharacter(reference.playerID).displayName;
    return entity != nullptr ? getEntityName(entity) : "Monster";
}

bool multiplayerCombatantsAreHostile(
    const Entity& attacker, const Entity& target)
{
    return attacker.character.team != TEAM_NEUTRAL &&
           target.character.team != TEAM_NEUTRAL &&
           attacker.character.team != target.character.team;
}

bool resolveMultiplayerAttack(
    const MultiplayerCombatActionRequestPayload& request,
    bool ranged, bool buletteLeap = false)
{
    if (!prepareCombatantRoom(request.actor)) return false;
    Entity* actor = resolveVisibleCombatant(request.actor);
    Entity* target = resolveVisibleCombatant(request.target);
    if (actor == nullptr || actor->character.state != STATE_ALIVE ||
        !canCharacterAct(actor->character))
    {
        restoreHostDungeonRoom();
        return false;
    }
    if (target == nullptr && request.targetX >= 0 && request.targetY >= 0 &&
        request.actor.roomID == dungeon.currentRoom)
    {
        DungeonFurnitureInstance* furniture = getDungeonFurnitureAt(
            dungeon.rooms[dungeon.currentRoom], request.targetX,
            request.targetY);
        const EquipmentSlot slot = ranged
            ? SLOT_RANGED_WEAPON : SLOT_MELEE_WEAPON;
        const ItemInstance& item = actor->character.equipment.equipped[slot];
        const Weapon* weapon = getWeapon(item.itemID);
        bool valid = furniture != nullptr &&
            furniture->type == FURNITURE_BARREL && weapon != nullptr;
        if (!ranged) valid = valid &&
            getCombatDistanceToTile(*actor, request.targetX,
                                    request.targetY) <= 1 &&
            hasLineOfSightFromFootprintAt(*actor, actor->x, actor->y,
                                          request.targetX, request.targetY);
        else
        {
            const int distanceFeet = getCombatDistanceToTile(*actor,
                request.targetX, request.targetY) * 5;
            const int increments = weapon != nullptr &&
                weapon->rangeIncrement > 0
                    ? (distanceFeet - 1) / weapon->rangeIncrement : 10;
            valid = valid && canSee(*actor) && increments < 10 &&
                hasLineOfSight(actor->x, actor->y,
                               request.targetX, request.targetY, true);
        }
        if (!valid)
        {
            restoreHostDungeonRoom();
            return false;
        }
        int damage = rollDice(weapon->damageDice, weapon->damageSides) +
            getEffectiveWeaponDamageBonus(actor->character, item) -
            getEquipmentCorrosionPenalty(actor->character,
                ranged ? SLOT_RANGED_WEAPON : SLOT_MELEE_WEAPON);
        if (!ranged)
            damage += getAbilityModifier(actor->character, ABILITY_STRENGTH);
        if (damage < 1) damage = 1;
        const DungeonFurnitureDamageResult result =
            damageCurrentDungeonFurniture(
                request.targetX, request.targetY, damage, weapon->damageType);
        MultiplayerCombatSlot& combatSlot = multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex];
        combatSlot.standardActionUsed = true;
        actor->turn.standardActionUsed = true;
        const bool advance =
            shouldAdvanceAfterStandardAction(combatSlot.moveActionUsed);
        saveCombatRoomAndRestoreHost(request.actor.roomID);
        if (advance) advanceMultiplayerTurn();
        return emitCombatEvent(
            NetworkPacketType::COMBAT_ACTION_RESULT,
            MultiplayerCombatEventType::ACTION_RESULT,
            request.actor, request.target,
            result.destroyed ? "The barrel shatters!"
                             : "The barrel splinters.", true);
    }
    if (target == nullptr ||
        request.actor.roomID != request.target.roomID ||
        target->character.state != STATE_ALIVE ||
        !multiplayerCombatantsAreHostile(*actor, *target))
    {
        restoreHostDungeonRoom();
        return false;
    }
    if (!ranged &&
        (actor->monster != nullptr ?
            !canMonsterReachTarget(*actor, *target) :
            !canCombatMeleeReach(*actor, *target, 1)))
    {
        restoreHostDungeonRoom();
        return false;
    }
    const EquipmentSlot equipmentSlot =
        ranged ? SLOT_RANGED_WEAPON : SLOT_MELEE_WEAPON;
    ItemInstance item = actor->character.equipment.equipped[equipmentSlot];
    const bool driderBite = actor->monsterID==MONSTER_DRIDER && !ranged &&
        !hasCondition(target->character,CONDITION_POISONED);
    const bool manticoreClaw = actor->monsterID==MONSTER_MANTICORE &&
        !ranged && target->character.health.currentHP*2 >=
            target->character.health.maxHP;
    const bool classicNatural = !ranged &&
        (actor->monsterID == MONSTER_CHIMERA ||
         actor->monsterID == MONSTER_GORGON);
    const bool tarrasqueNatural = !ranged &&
        actor->monsterID == MONSTER_TARRASQUE;
    const bool tarrasqueTailOnly = tarrasqueNatural &&
        getCombatDistanceTiles(*actor,*target) > 2;
    const TarrasqueAttackProfile tarrasqueFirst =
        tarrasqueAttackProfile(tarrasqueTailOnly ? 5 : 0);
    const ClassicNaturalAttackProfile classicProfile =
        classicNaturalAttackProfile(actor->monsterID, 0);
    if (driderBite) item.itemID=ITEM_BITE;
    if (manticoreClaw) item.itemID=ITEM_CLAWS;
    if (buletteLeap) item.itemID = ITEM_CLAWS;
    if (tarrasqueNatural) item.itemID = tarrasqueFirst.weapon;
    const Weapon* weapon = getWeapon(item.itemID);
    if (weapon == nullptr)
    {
        restoreHostDungeonRoom();
        return false;
    }
    const bool severHydraHead =
        request.action == MultiplayerCombatActionType::SEVER_HYDRA_HEAD;
    const bool cauterizeStump =
        request.action == MultiplayerCombatActionType::CAUTERIZE_HYDRA_STUMP;
    if (severHydraHead &&
        (actor->type != ENTITY_PLAYER || ranged ||
         target->monsterID != MONSTER_HYDRA ||
         weapon->damageType != DAMAGE_SLASHING ||
         firstLivingHydraHead(*target) < 0)) {
        restoreHostDungeonRoom();
        return false;
    }
    if (cauterizeStump &&
        (actor->type != ENTITY_PLAYER || ranged ||
         target->monsterID != MONSTER_HYDRA ||
         firstHydraStump(*target) < 0 ||
         (!hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING) &&
          !hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING_BURST)))) {
        restoreHostDungeonRoom();
        return false;
    }
    if (driderBite)
        publishSharedGameplayMessage("Drider uses Poisonous Bite!",
            SharedMessageCategory::COMBAT);
    if (classicNatural) {
        char attackName[SHARED_MESSAGE_TEXT_SIZE];
        snprintf(attackName, sizeof(attackName), "%s uses %s!",
            getEntityName(actor), classicProfile.name);
        publishSharedGameplayMessage(attackName,
            SharedMessageCategory::COMBAT);
    }
    if (tarrasqueNatural)
        publishSharedGameplayMessage(tarrasqueTailOnly ?
            "Tarrasque uses Tail Slap!" : "Tarrasque uses Bite!",
            SharedMessageCategory::COMBAT);
    if (actor->monsterID == MONSTER_HYDRA && !ranged)
        publishSharedGameplayMessage(
            !multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex].moveActionUsed
                ? "Hydra uses Multiheaded Attack!" : "Hydra bites!",
            SharedMessageCategory::COMBAT);
    int rangePenalty = 0;
    if (ranged)
    {
        if (!canSee(*actor) ||
            !hasLineOfSightBetweenFootprintsAt(
                *actor, actor->x, actor->y, *target) ||
            getCoverBetween(*actor, *target) == COVER_TOTAL)
        {
            restoreHostDungeonRoom();
            return false;
        }
        const int distanceFeet = getCombatDistanceTiles(*actor, *target) * 5;
        const int increments = weapon->rangeIncrement > 0
            ? (distanceFeet - 1) / weapon->rangeIncrement : 10;
        if (increments >= 10)
        {
            restoreHostDungeonRoom();
            return false;
        }
        rangePenalty = -2 * increments;
    }
    const int roll = rollDie(20);
    const bool spectralTouch = (actor->monsterID == MONSTER_WRAITH &&
        item.itemID == ITEM_SPECTRAL_TOUCH) ||
        actor->monsterID == MONSTER_LICH ||
        actor->monsterID == MONSTER_ANCIENT_LICH;
    const int monsterBAB = actor->monster != nullptr
        ? getMonsterVariantBAB(*actor->monster, actor->monsterVariant) : 0;
    const int powerAttackPenalty = actor->monster != nullptr && !ranged &&
        monsterHasSpecialAbility(*actor->monster, ABILITY_POWER_ATTACK)
        ? calculatePowerAttackPenalty(CLASS_FIGHTER,
            getEffectiveHitDice(*actor), monsterBAB) : 0;
    const int bonus = (actor->monster != nullptr
        ? monsterBAB + getAbilityModifier(actor->character,
            ranged || spectralTouch ? ABILITY_DEXTERITY : ABILITY_STRENGTH) +
          getEffectiveWeaponAttackBonus(actor->character, item) +
          getConditionAttackModifier(actor->character) + powerAttackPenalty
        : (ranged ? getRangedAttackBonus(actor->character)
                  : getMeleeAttackBonus(actor->character))) + rangePenalty -
                  (tarrasqueTailOnly ? 5 : 0) +
                  getElevationAttackModifier(*actor, *target);
    const int coverBonus = getCoverArmorClassBonus(ranged
        ? getCoverBetween(*actor, *target)
        : static_cast<CoverLevel>(getElevationLedgeCover(*actor, *target)));
    const int armorClass = supernaturalAttackTargetAC(*actor, *target,
        (target->turn.fullDefense ? 4 : 0) + coverBonus);
    const bool automaticConfirmation = fighterAutomaticallyConfirmsCritical(
        actor->character, *weapon);
    const uint8_t threatMinimum = tarrasqueNatural ? tarrasqueFirst.threat :
        actor->monsterID == MONSTER_BULETTE &&
        !buletteLeap ? 19 : getWeaponCriticalThreatMinimum(
            actor->character, *weapon, &item);
    AttackRollResult attack = resolveAttackRoll(roll, bonus, armorClass,
        threatMinimum, automaticConfirmation);
    if (attack.criticalThreat && !automaticConfirmation)
        attack = resolveAttackRoll(roll, bonus, armorClass, threatMinimum,
            false, rollDie(20));
    const bool hit = attack.hit;
    if (isAbolethImage(*target)) {
        if (hit) {
            playAbilityImpactFlash(IMPACT_CONDITION,DAMAGE_FORCE,
                target->x,target->y);
            markEntityFootprintDirty(*target);
            removeEntity(*target);
        }
        MultiplayerCombatSlot& slot=multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex];
        slot.standardActionUsed=true;
        actor->turn.standardActionUsed=true;
        const bool advance=shouldAdvanceAfterStandardAction(
            slot.moveActionUsed);
        saveCombatRoomAndRestoreHost(request.actor.roomID);
        if (advance) advanceMultiplayerTurn();
        return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
            MultiplayerCombatEventType::ACTION_RESULT,request.actor,
            request.target,hit ? "The Aboleth image vanishes!" :
                "The attack misses the Aboleth image.",true);
    }
    const bool critical = attack.criticalConfirmed &&
        !isImmuneToCriticalHits(*target);
    int damage = 0;
    WeaponEnergyResult energy{};
    bool hydraStumpCauterized = false;
    UniqueWeaponHitResult unique{};
    UndeadEffectResult contact = UNDEAD_EFFECT_NONE;
    AberrationEffect aberrationContact = ABERRATION_NONE;
    const bool aberrationBite = tarrasqueNatural ||
        (actor->monster != nullptr && !ranged &&
        actor->monster->biteDamageSides > 0 &&
        getCombatDistanceTiles(*actor, *target) == 1 &&
        (hasCondition(target->character, CONDITION_PARALYZED) ||
         (actor->monsterID == MONSTER_OTYUGH &&
          hasCondition(target->character, CONDITION_ABERRATION_GRABBED))));
      VampireBloodDrainResult blood{};
    if (hit)
    {
        damage = (tarrasqueNatural ?
            rollDice(tarrasqueFirst.dice, tarrasqueFirst.sides) :
            classicNatural ?
            rollDice(classicProfile.dice, classicProfile.sides) :
            buletteLeap ? rollDice(2, 6) :
            manticoreClaw ? rollDice(2,4) : aberrationBite
            ? rollDice(1, actor->monster->biteDamageSides)
            : actor->monster != nullptr &&
              actor->monster->primaryNaturalDamageSides > 0 &&
              isNaturalWeaponItem(item.itemID)
                ? rollDice(actor->monster->primaryNaturalDamageDice > 0 ?
                    actor->monster->primaryNaturalDamageDice : 1,
                    actor->monster->primaryNaturalDamageSides)
                : rollDice(weapon->damageDice, weapon->damageSides)) +
            getEffectiveWeaponDamageBonus(actor->character, item) -
            ((driderBite || manticoreClaw || buletteLeap) ? 0 :
            getEquipmentCorrosionPenalty(actor->character, equipmentSlot));
        if (!ranged && !spectralTouch) {
            const int strength = getAbilityModifier(actor->character,
                ABILITY_STRENGTH);
            damage += actor->monsterID == MONSTER_BULETTE && !buletteLeap
                ? buletteSavageBiteDamage(0, strength) :
                actor->monsterID == MONSTER_GORGON ?
                gorgonGoreStrengthBonus(strength) : strength;
            if (tarrasqueTailOnly) damage -= strength / 2 + 1;
        }
        if (actor->monster != nullptr)
            damage += calculatePowerAttackDamageBonus(powerAttackPenalty,
                weapon->type, weapon->properties) +
                getConditionDamageModifier(actor->character);
        if (damage < 1) damage = 1;
        if (critical) damage *= tarrasqueNatural ?
            tarrasqueFirst.multiplier : weapon->criticalMultiplier;
        if (target->character.creatureType == CREATURE_SKELETON &&
            (weapon->damageType == DAMAGE_SLASHING ||
             weapon->damageType == DAMAGE_PIERCING))
            damage = damage > 5 ? damage - 5 : 0;
          damage = mitigateUndeadBossPhysicalDamage(*target,
              weapon->damageType, damage, item.enhancementBonus > 0);
        damage = modifySupernaturalUndeadDamage(*target,
            weapon->damageType, damage, item.enhancementBonus > 0);
        damage = mitigateTarrasquePhysicalDamage(*target,
            weapon->damageType, damage);
        if (severHydraHead) {
            const HydraHeadHit head = damageHydraHead(*target,
                static_cast<uint8_t>(firstLivingHydraHead(*target)), damage);
            char headMessage[SHARED_MESSAGE_TEXT_SIZE];
            if (head.severed)
                snprintf(headMessage, sizeof(headMessage),
                    "You sever a Hydra head! %u heads remain.",
                    static_cast<unsigned>(head.livingHeads));
            else
                snprintf(headMessage, sizeof(headMessage),
                    "Hydra head takes %d damage.", damage);
            triggerEntityHitPose(*target);
            if (head.severed)
                playAbilityProjectile(ANIM_HYDRA_SEVER,DAMAGE_NONE,
                    target->x,target->y,target->x,target->y);
            markEntityFootprintDirty(*target);
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            slot.standardActionUsed = true;
            actor->turn.standardActionUsed = true;
            const bool advance = shouldAdvanceAfterStandardAction(
                slot.moveActionUsed);
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            scheduleRoomRefreshForClients(request.actor.roomID);
            if (advance) advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT, request.actor,
                request.target, headMessage, true);
        }
        if (cauterizeStump) {
            const WeaponEnergyResult stumpFire = rollWeaponEnergyHit(item,
                target->character, false, weapon->criticalMultiplier);
            const bool cauterized = cauterizeHydraStump(*target,
                static_cast<uint8_t>(firstHydraStump(*target)),
                DAMAGE_FIRE, stumpFire.damage[0]);
            if (cauterized && hydraDefeatedByHeads(*target)) {
                target->character.health.currentHP = 0;
                target->character.state = STATE_DEAD;
            }
            if (cauterized)
                playAbilityProjectile(ANIM_HYDRA_CAUTERIZE,DAMAGE_FIRE,
                    target->x,target->y,target->x,target->y);
            markEntityFootprintDirty(*target);
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            slot.standardActionUsed = true;
            actor->turn.standardActionUsed = true;
            const bool advance = shouldAdvanceAfterStandardAction(
                slot.moveActionUsed);
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            scheduleRoomRefreshForClients(request.actor.roomID);
            const bool removed = pruneDefeatedMultiplayerCombatants();
            if (!hasLivingMultiplayerHostile()) {
                multiplayerCombat->ending = true;
                return emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED, request.actor,
                    request.target, "Combat ends.", true);
            }
            if (removed && multiplayerCombat->combatantCount > 0)
                resetMultiplayerTurnState(multiplayerCombat->slots[
                    multiplayerCombat->currentTurnIndex]);
            else if (advance) advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT, request.actor,
                request.target, cauterized ? "Hydra stump cauterized!" :
                "The fire fails to cauterize the stump.", true);
        }
        energy = rollWeaponEnergyHit(item, target->character,
            critical, weapon->criticalMultiplier);
        if (energy.damage[0] > 0)
            suppressEldritchHealing(*target, DAMAGE_FIRE, energy.damage[0]);
        suppressHydraHealing(*target, DAMAGE_FIRE, energy.damage[0]);
        const DamageType energyTypes[] = {
            DAMAGE_FIRE, DAMAGE_COLD, DAMAGE_ELECTRIC};
        energy.total = 0;
        for (uint8_t i = 0; i < 3; ++i) {
            energy.damage[i] = modifySupernaturalUndeadDamage(*target,
                energyTypes[i], energy.damage[i], true);
            energy.total += energy.damage[i];
        }
        if (actor->monster != nullptr) {
            energy.acidDamage = rollMonsterNaturalAcidDamage(
                *actor->monster, item.itemID, target->character,
                monsterVariantSpecialDCBonus(actor->monsterVariant));
            energy.total += energy.acidDamage;
        }
        damage += energy.total;
        if (energy.damage[0] > 0) {
            const int stump = firstHydraStump(*target);
            if (stump >= 0 && cauterizeHydraStump(*target,
                    static_cast<uint8_t>(stump),DAMAGE_FIRE,
                    energy.damage[0])) {
                hydraStumpCauterized = true;
                playAbilityProjectile(ANIM_HYDRA_CAUTERIZE,DAMAGE_FIRE,
                    target->x,target->y,target->x,target->y);
                if (hydraDefeatedByHeads(*target))
                    target->character.health.currentHP = 0;
            }
        }
        unique = resolveUniqueWeaponHit(item, target->character, critical);
        unique.bonusDamage = modifySupernaturalUndeadDamage(*target,
            weapon->damageType, unique.bonusDamage, item.enhancementBonus > 0);
        damage += unique.bonusDamage;
        playWeaponEnergyVisual(energy, target->x, target->y);
        damageCharacter(target->character, damage);
        if (driderBite && damage>0 &&
            target->character.health.currentHP>0) {
            const int save=rollDie(20)+getEntitySavingThrowBonus(*target,
                SAVE_FORTITUDE);
            if (save<monsterVariantPoisonDC(*actor->monster,
                    actor->monsterVariant) && addCondition(target->character,
                    CONDITION_POISONED,0,3))
                publishSharedGameplayMessage("Drider bite poisons the target!",
                    SharedMessageCategory::COMBAT);
            else
                publishSharedGameplayMessage("The target resists Drider poison.",
                    SharedMessageCategory::COMBAT);
        }
        if (!ranged && actor->monsterID != MONSTER_DRIDER &&
            actor->monster != nullptr &&
            monsterHasSpecialAbility(*actor->monster, ABILITY_POISON) &&
            actor->monster->poison.saveDC > 0 && damage > 0 &&
            target->character.health.currentHP > 0) {
            const MonsterPoisonData& poison = actor->monster->poison;
            const int save = rollDie(20) + getEntitySavingThrowBonus(
                *target, SAVE_FORTITUDE);
            if (save < monsterVariantPoisonDC(*actor->monster,
                    actor->monsterVariant) &&
                addCondition(target->character, CONDITION_POISONED, 0,
                    poison.rounds))
                publishSharedGameplayMessage("The bite poisons its target!",
                    SharedMessageCategory::COMBAT);
            else
                publishSharedGameplayMessage("The target resists poison.",
                    SharedMessageCategory::COMBAT);
        }
          if (!ranged && actor->monsterID == MONSTER_VAMPIRE &&
              item.itemID == ITEM_SLAM &&
              damage > 0 && target->character.health.currentHP > 0) {
              blood = resolveVampireBloodDrain(*actor, *target, damage,
                  rollDie(20));
              damage += blood.damage;
          }
        if (damage > 0) triggerEntityHitPose(*target);
        if (target->character.health.currentHP <= 0)
        {
            target->character.health.currentHP = 0;
            target->character.state = target->type == ENTITY_PLAYER
                ? STATE_UNCONSCIOUS : STATE_DEAD;
            if (target->monsterID == MONSTER_TARRASQUE)
                publishSharedGameplayMessage(
                    "The Tarrasque collapses into dormancy!",
                    SharedMessageCategory::COMBAT);
        }
        else if (!ranged && damage > 0 && actor->type == ENTITY_MONSTER &&
                 (actor->monsterID == MONSTER_GHOUL ||
                  actor->monsterID == MONSTER_GHAST ||
                  actor->monsterID == MONSTER_WIGHT ||
                    actor->monsterID == MONSTER_WRAITH ||
                    actor->monsterID == MONSTER_VAMPIRE ||
                    actor->monsterID == MONSTER_DEATH_KNIGHT ||
                    actor->monsterID == MONSTER_LICH ||
                    actor->monsterID == MONSTER_ANCIENT_LICH))
            contact = resolveUndeadContact(*actor, *target, damage,
                rollDie(20));
        if (!ranged && damage > 0 && actor->monster != nullptr &&
            target->character.health.currentHP > 0)
            aberrationContact = resolveAberrationContact(*actor, *target,
                damage, aberrationBite, rollDie(20), rollDie(20));
        if (target->character.state != STATE_ALIVE)
            releaseAberrationGrabsFrom(*target);
        markEntityFootprintDirty(*target);
    }
    // A stationary high-level boss uses its normal full-attack sequence.
    // Each follow-up rolls separately at the existing iterative BAB penalty;
    // movement consumes the move action and permits only the first strike.
    bool anyHit = hit;
    if (buletteLeap) {
        char clawMessage[SHARED_MESSAGE_TEXT_SIZE];
        if (hit)
            snprintf(clawMessage, sizeof(clawMessage),
                "Bulette claw 1 hits for %d%s", damage,
                critical ? " (critical)." : ".");
        else
            snprintf(clawMessage, sizeof(clawMessage),
                "Bulette claw 1 misses.");
        publishSharedGameplayMessage(clawMessage,
            SharedMessageCategory::COMBAT);
    }
    if (!ranged && actor->monster != nullptr &&
        (buletteLeap || actor->monsterID == MONSTER_HYDRA ||
         (tarrasqueNatural && !tarrasqueTailOnly) || classicNatural &&
            actor->monsterID == MONSTER_CHIMERA ||
         actor->monsterID == MONSTER_DEATH_KNIGHT ||
         actor->monsterID == MONSTER_LICH ||
         actor->monsterID == MONSTER_ANCIENT_LICH) &&
        (buletteLeap || !multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex].moveActionUsed)) {
        const int strikes = tarrasqueNatural ? 6 :
            actor->monsterID == MONSTER_HYDRA
            ? hydraLivingHeads(*actor) :
            buletteLeap || classicNatural ? 4 :
            calculateIterativeAttackCount(monsterBAB);
        Entity* nextTarget = target;
        for (int index = 1; index < strikes; ++index) {
            if ((buletteLeap || actor->monsterID == MONSTER_HYDRA ||
                 tarrasqueNatural) &&
                (nextTarget == nullptr ||
                nextTarget->character.state != STATE_ALIVE)) {
                nextTarget = nullptr;
                uint8_t count = 0;
                Entity* entities = getActiveMapEntities(count);
                for (uint8_t i = 0; entities != nullptr && i < count; ++i)
                    if (entities[i].active &&
                        entities[i].character.state == STATE_ALIVE &&
                        entities[i].character.team != actor->character.team &&
                        (canMonsterReachTarget(*actor, entities[i]) ||
                         (tarrasqueNatural && index == 5 &&
                          getCombatDistanceTiles(*actor,entities[i]) <= 4 &&
                          hasLineOfSightBetweenFootprintsAt(*actor,
                              actor->x,actor->y,entities[i])))) {
                        nextTarget = &entities[i];
                        break;
                    }
            }
            if (nextTarget == nullptr ||
                nextTarget->character.state != STATE_ALIVE) break;
            const ClassicNaturalAttackProfile nextProfile =
                classicNaturalAttackProfile(actor->monsterID, index);
            const TarrasqueAttackProfile tarrasqueNext =
                tarrasqueAttackProfile(static_cast<uint8_t>(index));
            const int iterativeBAB = buletteLeap ||
                actor->monsterID == MONSTER_HYDRA || tarrasqueNatural
                ? monsterBAB - (tarrasqueNatural && index == 5 ? 5 : 0) :
                classicNatural ? monsterBAB - 5 :
                calculateSequenceAttackBAB(monsterBAB, index, 0);
            const int iterativeBonus = bonus + iterativeBAB - monsterBAB +
                getElevationAttackModifier(*actor, *nextTarget) -
                getElevationAttackModifier(*actor, *target);
            const int strikeArmorClass =
                buletteLeap || actor->monsterID == MONSTER_HYDRA ||
                    tarrasqueNatural ?
                supernaturalAttackTargetAC(*actor, *nextTarget,
                    nextTarget->turn.fullDefense ? 4 : 0) : armorClass;
            const int nextRoll = rollDie(20);
            AttackRollResult next = resolveAttackRoll(nextRoll,
                iterativeBonus, strikeArmorClass,
                tarrasqueNatural ? tarrasqueNext.threat : threatMinimum,
                automaticConfirmation);
            if (next.criticalThreat && !automaticConfirmation)
                next = resolveAttackRoll(nextRoll, iterativeBonus,
                    strikeArmorClass,
                    tarrasqueNatural ? tarrasqueNext.threat : threatMinimum,
                    false, rollDie(20));
            if (!next.hit) {
                if (actor->monsterID == MONSTER_HYDRA) {
                    char miss[SHARED_MESSAGE_TEXT_SIZE];
                    snprintf(miss,sizeof(miss),
                        "Hydra bite %d misses.",index+1);
                    publishSharedGameplayMessage(miss,
                        SharedMessageCategory::COMBAT);
                }
                if (classicNatural) {
                    char miss[SHARED_MESSAGE_TEXT_SIZE];
                    snprintf(miss, sizeof(miss),
                        "Chimera %s misses.", nextProfile.name);
                    publishSharedGameplayMessage(miss,
                        SharedMessageCategory::COMBAT);
                }
                if (buletteLeap) {
                    char miss[SHARED_MESSAGE_TEXT_SIZE];
                    snprintf(miss, sizeof(miss),
                        "Bulette claw %d misses.", index + 1);
                    publishSharedGameplayMessage(miss,
                        SharedMessageCategory::COMBAT);
                }
                continue;
            }
            anyHit = true;
            const Weapon* nextWeapon = tarrasqueNatural ?
                getWeapon(tarrasqueNext.weapon) :
                classicNatural && nextProfile.claws
                ? getWeapon(ITEM_CLAWS) : weapon;
            int nextDamage = (tarrasqueNatural ?
                rollDice(tarrasqueNext.dice,tarrasqueNext.sides) :
                classicNatural ?
                rollDice(nextProfile.dice, nextProfile.sides) :
                buletteLeap ? rollDice(2, 6) :
                rollDice(weapon->damageDice, weapon->damageSides)) +
                getEffectiveWeaponDamageBonus(actor->character, item) +
                getConditionDamageModifier(actor->character) +
                calculatePowerAttackDamageBonus(powerAttackPenalty,
                    weapon->type, weapon->properties);
            if (!spectralTouch)
                nextDamage += getAbilityModifier(actor->character,
                    ABILITY_STRENGTH);
            if (tarrasqueNatural && index == 5)
                nextDamage -= getAbilityModifier(actor->character,
                    ABILITY_STRENGTH) / 2 + 1;
            if (nextDamage < 1) nextDamage = 1;
            if (next.criticalConfirmed)
                nextDamage *= tarrasqueNatural ? tarrasqueNext.multiplier :
                    nextWeapon->criticalMultiplier;
            if (nextTarget->character.creatureType == CREATURE_SKELETON &&
                (nextWeapon->damageType == DAMAGE_SLASHING ||
                 nextWeapon->damageType == DAMAGE_PIERCING))
                nextDamage = nextDamage > 5 ? nextDamage - 5 : 0;
            nextDamage = mitigateUndeadBossPhysicalDamage(*nextTarget,
                nextWeapon->damageType,nextDamage,item.enhancementBonus > 0);
            nextDamage = modifySupernaturalUndeadDamage(*nextTarget,
                nextWeapon->damageType,nextDamage,item.enhancementBonus > 0);
            nextDamage = mitigateTarrasquePhysicalDamage(*nextTarget,
                nextWeapon->damageType,nextDamage);
            if (nextDamage <= 0 && !buletteLeap) continue;
            if (nextDamage < 0) nextDamage = 0;
            damageCharacter(nextTarget->character,nextDamage);
            damage += nextDamage;
            if (nextTarget->character.health.currentHP > 0) {
                const UndeadEffectResult nextContact =
                    resolveUndeadContact(*actor,*nextTarget,nextDamage,
                        rollDie(20));
                if (contact != UNDEAD_EFFECT_APPLIED)
                    contact = nextContact;
            }
            triggerEntityHitPose(*nextTarget);
            if (nextTarget->character.health.currentHP <= 0) {
                nextTarget->character.health.currentHP = 0;
                nextTarget->character.state = nextTarget->type == ENTITY_PLAYER
                    ? STATE_UNCONSCIOUS : STATE_DEAD;
            }
            markEntityFootprintDirty(*nextTarget);
            if (buletteLeap) {
                char clawMessage[SHARED_MESSAGE_TEXT_SIZE];
                snprintf(clawMessage, sizeof(clawMessage),
                    "Bulette claw %d hits for %d%s", index + 1,
                    nextDamage, next.criticalConfirmed ?
                        " (critical)." : ".");
                publishSharedGameplayMessage(clawMessage,
                    SharedMessageCategory::COMBAT);
                if (nextTarget->type == ENTITY_PLAYER)
                    copyCharacterToNetwork(nextTarget->ownerPlayerID,
                        nextTarget->character,
                        participantCharacter(nextTarget->ownerPlayerID));
            }
            if (classicNatural) {
                char strikeMessage[SHARED_MESSAGE_TEXT_SIZE];
                snprintf(strikeMessage, sizeof(strikeMessage),
                    "Chimera %s hits for %d%s", nextProfile.name,
                    nextDamage, next.criticalConfirmed ?
                        " (critical)." : ".");
                publishSharedGameplayMessage(strikeMessage,
                    SharedMessageCategory::COMBAT);
                if (nextTarget->type == ENTITY_PLAYER)
                    copyCharacterToNetwork(nextTarget->ownerPlayerID,
                        nextTarget->character,
                        participantCharacter(nextTarget->ownerPlayerID));
            }
            if (actor->monsterID == MONSTER_HYDRA) {
                char biteMessage[SHARED_MESSAGE_TEXT_SIZE];
                snprintf(biteMessage,sizeof(biteMessage),
                    "Hydra bite %d hits for %d%s",index+1,nextDamage,
                    next.criticalConfirmed ? " (critical)." : ".");
                publishSharedGameplayMessage(biteMessage,
                    SharedMessageCategory::COMBAT);
                if (nextTarget->type == ENTITY_PLAYER)
                    copyCharacterToNetwork(nextTarget->ownerPlayerID,
                        nextTarget->character,
                        participantCharacter(nextTarget->ownerPlayerID));
            }
            if (tarrasqueNatural) {
                char strikeMessage[SHARED_MESSAGE_TEXT_SIZE];
                snprintf(strikeMessage,sizeof(strikeMessage),
                    "Tarrasque %s %d hits for %d%s",tarrasqueNext.name,
                    index+1,nextDamage,next.criticalConfirmed ?
                    " (critical)." : ".");
                publishSharedGameplayMessage(strikeMessage,
                    SharedMessageCategory::COMBAT);
            }
        }
    }
    if (request.actor.kind == MultiplayerCombatantKind::PLAYER)
        copyCharacterToNetwork(request.actor.playerID, actor->character,
                               participantCharacter(request.actor.playerID));
    if (request.target.kind == MultiplayerCombatantKind::PLAYER)
        copyCharacterToNetwork(request.target.playerID, target->character,
                               participantCharacter(request.target.playerID));
    char message[SHARED_MESSAGE_TEXT_SIZE] = {};
    if (anyHit)
        snprintf(message, sizeof(message), "%s hits %s for %d.",
                 combatantDisplayName(request.actor, actor),
                 combatantDisplayName(request.target, target), damage);
    else
        snprintf(message, sizeof(message), "%s misses %s.",
                 combatantDisplayName(request.actor, actor),
                 combatantDisplayName(request.target, target));
    if (buletteLeap)
        snprintf(message, sizeof(message),
            "Bulette's Leap claws deal %d total damage.", damage);
    else if (actor->monsterID == MONSTER_BULETTE) {
        if (hit)
            snprintf(message, sizeof(message),
                "Bulette's Savage Bite deals %d damage%s", damage,
                critical ? " (critical)." : ".");
        else
            snprintf(message, sizeof(message),
                "Bulette's Savage Bite misses.");
    }
    if (anyHit) {
        const char* aberrationStatus = aberrationContact ==
            ABERRATION_GRABBED_PARALYZED ? " Grabbed and paralyzed!" :
            aberrationContact == ABERRATION_APPLIED
            ? (actor->monsterID == MONSTER_CARRION_CRAWLER
                ? " Paralyzed!" : actor->monsterID == MONSTER_OTYUGH &&
                  aberrationBite ? " Sickened!" :
                  actor->monsterID == MONSTER_CLOAKER ?
                  " Engulfed!" : " Grabbed!")
            : aberrationContact == ABERRATION_RESISTED ? " Resisted." : "";
        const size_t aberrationAt = strlen(message);
        if (aberrationAt < sizeof(message) - 1)
            snprintf(message + aberrationAt,
                sizeof(message) - aberrationAt, "%s", aberrationStatus);
        const char* status = contact == UNDEAD_EFFECT_APPLIED
            ? (actor->monsterID == MONSTER_GHOUL ||
               actor->monsterID == MONSTER_GHAST ||
               actor->monsterID == MONSTER_LICH ||
               actor->monsterID == MONSTER_ANCIENT_LICH
                ? " Paralyzed!" : " Life drained!")
            : contact == UNDEAD_EFFECT_RESISTED ? " Fortitude save succeeds." :
              target->monsterID == MONSTER_WRAITH && damage == 0
                  ? " Attack passes through!" :
              target->monsterID == MONSTER_WRAITH && damage > 0
                  ? " Incorporeal defense reduces damage." : "";
        const size_t statusAt = strlen(message);
        if (statusAt < sizeof(message) - 1)
            snprintf(message + statusAt, sizeof(message) - statusAt,
                "%s", status);
          if ((target->monsterID == MONSTER_VAMPIRE ||
               target->monsterID == MONSTER_DEATH_KNIGHT ||
               target->monsterID == MONSTER_LICH ||
               target->monsterID == MONSTER_ANCIENT_LICH) &&
              damage == 0) {
              const size_t used = strlen(message);
              if (used < sizeof(message) - 1)
                  snprintf(message + used, sizeof(message) - used,
                      " Undead damage reduction applies.");
          }
        char energyText[64];
        formatWeaponEnergySummary(energy, energyText, sizeof(energyText));
        const size_t used = strlen(message);
        if (used < sizeof(message) - 1)
            snprintf(message + used, sizeof(message) - used, "%s", energyText);
        if (hydraStumpCauterized) {
            const size_t at = strlen(message);
            if (at < sizeof(message) - 1)
                snprintf(message + at, sizeof(message) - at,
                    " Stump cauterized!");
        }
          if (blood.damage > 0) {
              const size_t afterEnergy = strlen(message);
              if (afterEnergy < sizeof(message) - 1)
                  snprintf(message + afterEnergy,
                      sizeof(message) - afterEnergy,
                      " Blood Drain +%d, heals %d.",
                      blood.damage, blood.healing);
          }
          else if (blood.save == UNDEAD_EFFECT_RESISTED) {
              const size_t afterEnergy = strlen(message);
              if (afterEnergy < sizeof(message) - 1)
                  snprintf(message + afterEnergy,
                      sizeof(message) - afterEnergy,
                      " Blood Drain resisted.");
          }
        char uniqueText[64];
        formatUniqueWeaponHit(unique, uniqueText, sizeof(uniqueText));
        const size_t afterEnergy = strlen(message);
        if (afterEnergy < sizeof(message) - 1)
            snprintf(message + afterEnergy, sizeof(message) - afterEnergy,
                "%s", uniqueText);
    }
    MultiplayerCombatSlot& combatSlot = multiplayerCombat->slots[
        multiplayerCombat->currentTurnIndex];
    combatSlot.standardActionUsed = true;
    actor->turn.standardActionUsed = true;
    const bool advanceAfterAction =
        shouldAdvanceAfterStandardAction(combatSlot.moveActionUsed);
    const uint8_t roomID = request.actor.roomID;
    saveCombatRoomAndRestoreHost(roomID);
    if (hydraStumpCauterized)
        scheduleRoomRefreshForClients(roomID);
    const bool currentRemoved = pruneDefeatedMultiplayerCombatants();
    if (Entity* visibleActor = resolveVisibleCombatant(request.actor))
        triggerEntityActionPose(*visibleActor);
    if (!hasLivingMultiplayerHostile())
    {
        multiplayerCombat->ending = true;
        emitCombatEvent(NetworkPacketType::COMBAT_END,
                        MultiplayerCombatEventType::COMBAT_ENDED,
                        request.actor, request.target, "Combat ends.", true);
        return true;
    }
    if (!hasLivingMultiplayerPlayer())
    {
        multiplayerCombat->ending = true;
        emitCombatEvent(NetworkPacketType::COMBAT_END,
                        MultiplayerCombatEventType::COMBAT_ENDED,
                        request.actor, request.target, "Party defeated.", true);
        return true;
    }
    if (currentRemoved && multiplayerCombat->combatantCount > 0)
        resetMultiplayerTurnState(multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex]);
    else if (advanceAfterAction)
        advanceMultiplayerTurn();
    return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                           MultiplayerCombatEventType::ACTION_RESULT,
                           request.actor, request.target, message, true);
}

bool resolveMultiplayerAbility(
    const MultiplayerCombatActionRequestPayload& request,
    AbilityResult* outcome = nullptr,
    bool openingAction = false)
{
    if (outcome != nullptr) *outcome = ABILITY_RESULT_INVALID_TARGET;
    if ((request.flags & 0x01u) != 0) return false;
    if (!prepareCombatantRoom(request.actor)) return false;
    Entity* actor = resolveVisibleCombatant(request.actor);
    Entity* target = resolveVisibleCombatant(request.target);
    if (actor == nullptr || actor->character.state != STATE_ALIVE ||
        !canCharacterAct(actor->character))
    {
        if (outcome != nullptr) *outcome = ABILITY_RESULT_INVALID_CASTER;
        restoreHostDungeonRoom();
        return false;
    }
    const AbilityID abilityID = static_cast<AbilityID>(request.abilityID);
    if (abilityID == ABILITY_BULL_RUSH &&
        (openingAction || findCombatSlot(request.actor) !=
            multiplayerCombat->currentTurnIndex || (actor->type == ENTITY_MONSTER &&
            (!target || !prefersBullRush(*actor, *target)))))
    {
        restoreHostDungeonRoom();
        return false;
    }
      if (abilityID != ABILITY_BULL_RUSH && (actor->type == ENTITY_MONSTER
              ? (actor->monster == nullptr ||
                 !monsterHasSpecialAbility(*actor->monster, abilityID))
              : !canCharacterAccessAbility(actor->character, abilityID)))
    {
        if (outcome != nullptr) *outcome = ABILITY_RESULT_INVALID_ABILITY;
        restoreHostDungeonRoom();
        return false;
    }
    AbilityResolution result{};
    if (isDirectionalAbility(abilityID))
        result = resolveAbilityInDirection(
            *actor, static_cast<Direction>(request.direction), abilityID);
    else if (isGroundTargetAbility(abilityID))
        result = resolveAbilityAt(
            *actor, request.targetX, request.targetY, abilityID);
    else
    {
        if (target == nullptr || request.actor.roomID != request.target.roomID)
        {
            restoreHostDungeonRoom();
            return false;
        }
        result = resolveAbility(*actor, target, abilityID,
            AbilityCastSource::NORMAL, static_cast<DamageType>(request.damageType));
    }
    if (result.result != ABILITY_RESULT_SUCCESS)
    {
        if (outcome != nullptr) *outcome = result.result;
        setGameMessage(getAbilityResultMessage(result.result));
        restoreHostDungeonRoom();
        return false;
    }
    if (actor->monsterID==MONSTER_DRIDER && abilityID==ABILITY_WEB)
        addCondition(actor->character,CONDITION_DRIDER_WEB_COOLDOWN,0,4);
    {
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        for (uint8_t i = 0; entities != nullptr && i < count; ++i)
            if (entities[i].active && entities[i].type == ENTITY_MONSTER &&
                (entities[i].character.state != STATE_ALIVE ||
                 entities[i].character.health.currentHP <= 0))
                releaseAberrationGrabsFrom(entities[i]);
    }
      if (request.actor.kind == MultiplayerCombatantKind::PLAYER)
          copyCharacterToNetwork(request.actor.playerID, actor->character,
                                 participantCharacter(request.actor.playerID));
    if (target != nullptr && request.target.kind == MultiplayerCombatantKind::PLAYER)
        copyCharacterToNetwork(request.target.playerID, target->character,
                               participantCharacter(request.target.playerID));
    const int actorSlotIndex = findCombatSlot(request.actor);
    if (actorSlotIndex < 0)
    {
        if (outcome != nullptr) *outcome = ABILITY_RESULT_INVALID_CASTER;
        restoreHostDungeonRoom();
        return false;
    }
    MultiplayerCombatSlot& combatSlot =
        multiplayerCombat->slots[actorSlotIndex];
    combatSlot.standardActionUsed = true;
    if (actorSlotIndex == multiplayerCombat->currentTurnIndex)
        actor->turn.standardActionUsed = true;
    else if (openingAction && request.actor.kind ==
             MultiplayerCombatantKind::PLAYER)
        multiplayerCombat->openingAbilityPlayerID = request.actor.playerID;
    char message[SHARED_MESSAGE_TEXT_SIZE] = {};
    const bool advanceAfterAction = !openingAction &&
        shouldAdvanceAfterStandardAction(combatSlot.moveActionUsed);
      if (abilityID == ABILITY_BULL_RUSH)
          snprintf(message, sizeof(message), "%s uses Bull Rush.",
              combatantDisplayName(request.actor, actor));
      else if (result.healing > 0)
          snprintf(message, sizeof(message), "%s casts %s: heals %d HP.",
              combatantDisplayName(request.actor, actor),
              getAbilityName(abilityID), result.healing);
      else if (result.damage > 0)
          snprintf(message, sizeof(message), "%s casts %s: %d damage.",
              combatantDisplayName(request.actor, actor),
              getAbilityName(abilityID), result.damage);
      else
          snprintf(message, sizeof(message), "%s casts %s.",
              combatantDisplayName(request.actor, actor),
              getAbilityName(abilityID));
    const uint8_t roomID = request.actor.roomID;
    refreshHostParticipantCharacters();
    saveCombatRoomAndRestoreHost(roomID);
    const bool currentRemoved = pruneDefeatedMultiplayerCombatants();
    if (Entity* visibleActor = resolveVisibleCombatant(request.actor))
        triggerEntityActionPose(*visibleActor);
    scheduleRoomRefreshForClients(roomID);
    if (outcome != nullptr) *outcome = ABILITY_RESULT_SUCCESS;
    if (!hasLivingMultiplayerHostile())
    {
        multiplayerCombat->ending = true;
        return emitCombatEvent(NetworkPacketType::COMBAT_END,
            MultiplayerCombatEventType::COMBAT_ENDED,
            request.actor, request.target, "Combat ends.", true);
    }
    if (!hasLivingMultiplayerPlayer())
    {
        multiplayerCombat->ending = true;
        return emitCombatEvent(NetworkPacketType::COMBAT_END,
            MultiplayerCombatEventType::COMBAT_ENDED,
            request.actor, request.target, "Party defeated.", true);
    }
    if (currentRemoved && multiplayerCombat->combatantCount > 0)
        resetMultiplayerTurnState(multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex]);
    else if (advanceAfterAction)
        advanceMultiplayerTurn();
    return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
        MultiplayerCombatEventType::ACTION_RESULT,
        request.actor, request.target, message, true);
}

void completeExplorationAbility(
    PlayerID sender,
    uint16_t actionSequence,
    AbilityResult result,
    uint8_t detail = 0)
{
    if (!isValidPlayerID(sender) || multiplayerCombat == nullptr) return;
    ExplorationAbilityNetworkState& state =
        multiplayerCombat->explorationAbility;
    state.lastResult[sender] = static_cast<uint8_t>(result);
    state.lastDetail[sender] = detail;
    state.resultReadyMask |= playerBit(sender);
    if (sender == HOST_PLAYER_ID)
    {
        if (result != ABILITY_RESULT_SUCCESS)
            setGameMessage(getAbilityResultMessage(result));
        return;
    }
    ExplorationAbilityResultPayload payload{};
    payload.activityID = runtime.activityID;
    payload.actionSequence = actionSequence;
    payload.result = static_cast<uint8_t>(result);
    payload.detail = detail;
    uint8_t bytes[EXPLORATION_ABILITY_RESULT_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (encodeExplorationAbilityResult(
            payload, bytes, sizeof(bytes), size))
    {
        sendToPlayer(sender, NetworkPacketType::EXPLORATION_ABILITY_RESULT,
                     bytes, size, NETWORK_FLAG_CONTROL_EVENT);
    }
}

void publishExplorationActionEvent(
    const MultiplayerCombatantRef& actor,
    uint16_t actionSequence)
{
    ExplorationActionEventPayload event{};
    event.activityID = runtime.activityID;
    event.actionSequence = actionSequence;
    event.actor = actor;
    uint8_t bytes[EXPLORATION_ACTION_EVENT_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (!encodeExplorationActionEvent(event, bytes, sizeof(bytes), size))
        return;
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS;
         ++playerID)
    {
        if (isParticipant(playerID))
            sendToPlayer(playerID, NetworkPacketType::EXPLORATION_ACTION_EVENT,
                         bytes, size, NETWORK_FLAG_CONTROL_EVENT);
    }
}

MultiplayerCombatantRef explorationActorRef(PlayerID playerID)
{
    MultiplayerCombatantRef reference{};
    if (!isValidPlayerID(playerID) || !isParticipant(playerID))
        return reference;
    reference.kind = MultiplayerCombatantKind::PLAYER;
    reference.playerID = playerID;
    reference.roomID = runtime.type == MultiplayerActivityType::FOREST
        ? 0 : runtime.participants[playerID].spawn.roomID;
    return reference;
}

void resolveAuthoritativeExplorationAbility(
    PlayerID sender,
    const ExplorationAbilityCommandPayload& command)
{
    MultiplayerCombatantRef actorRef = explorationActorRef(sender);
    if (actorRef.kind != MultiplayerCombatantKind::PLAYER ||
        isMultiplayerCombatActive() || !prepareCombatantRoom(actorRef))
    {
        completeExplorationAbility(
            sender, command.actionSequence, ABILITY_RESULT_INVALID_CASTER);
        return;
    }

    Entity* actor = resolveVisibleCombatant(actorRef);
    const AbilityID abilityID = static_cast<AbilityID>(command.abilityID);
    const Ability* ability = getAbility(abilityID);
    if (actor == nullptr || actor->character.state != STATE_ALIVE)
    {
        restoreHostDungeonRoom();
        completeExplorationAbility(
            sender, command.actionSequence, ABILITY_RESULT_INVALID_CASTER);
        return;
    }
    if (isTerrainGearCommand(command.abilityID)) {
        const auto action = static_cast<TerrainGearAction>(
            command.abilityID - TERRAIN_GEAR_COMMAND_BASE);
        const auto result = command.damageType == actorRef.roomID
            ? useTerrainGear(*actor, action, command.targetX, command.targetY, false)
            : TerrainGearResult::Invalid;
        if (result == TerrainGearResult::Success) {
            saveCombatRoomAndRestoreHost(actorRef.roomID);
            scheduleRoomRefreshForClients(actorRef.roomID);
            publishExplorationActionEvent(actorRef, command.actionSequence);
        } else restoreHostDungeonRoom();
        publishSharedGameplayMessage(terrainGearResultMessage(action, result));
        completeExplorationAbility(sender, command.actionSequence,
            result == TerrainGearResult::Invalid ? ABILITY_RESULT_INVALID_TARGET :
                                                  ABILITY_RESULT_SUCCESS);
        return;
    }
    if (command.abilityID == EXPLORATION_SEARCH_ACTION_ID ||
        command.abilityID == EXPLORATION_DISABLE_ACTION_ID)
    {
        // The unused damage-type byte carries the room selected by the
        // requester. A delayed command must not search a newer room.
        if (command.damageType != actorRef.roomID) {
            restoreHostDungeonRoom();
            completeExplorationAbility(
                sender, command.actionSequence, ABILITY_RESULT_INVALID_TARGET);
            return;
        }
        const bool searching = command.abilityID == EXPLORATION_SEARCH_ACTION_ID;
        const SearchOutcome found = searching ? resolveAuthoritativeSearchTile(
            *actor, command.targetX, command.targetY,
            SearchRolls{rollDie(20), rollDie(20), rollDie(20)}) :
            SearchOutcome{};
        const DisableResult disabled = !searching ?
            resolveAuthoritativeDisableDeviceTile(
                *actor, command.targetX, command.targetY, rollDie(20)) :
            DisableResult::INVALID;
        if ((searching && found.result == SearchResult::INVALID) ||
            (!searching && (disabled == DisableResult::INVALID ||
                            disabled == DisableResult::INACTIVE))) {
            restoreHostDungeonRoom();
            completeExplorationAbility(
                sender, command.actionSequence, ABILITY_RESULT_INVALID_TARGET);
            return;
        }
        if (!searching && disabled == DisableResult::RESTRICTED) {
            restoreHostDungeonRoom();
            completeExplorationAbility(
                sender, command.actionSequence, ABILITY_RESULT_SUCCESS);
            return;
        }
        refreshHostParticipantCharacters();
        const uint8_t roomID = actorRef.roomID;
        saveCombatRoomAndRestoreHost(roomID);
        scheduleRoomRefreshForClients(roomID);
        publishExplorationActionEvent(actorRef, command.actionSequence);
        completeExplorationAbility(
            sender, command.actionSequence, ABILITY_RESULT_SUCCESS,
            uint8_t((found.discoveredTrap != TRAP_NONE ? 1 : 0) |
                (searchHasImportantResult(found) ? 2 : 0)));
        if (sender == HOST_PLAYER_ID && found.discoveredTrap != TRAP_NONE)
            offerDisarmForTile(command.targetX, command.targetY);
        return;
    }
    if (ability == nullptr || !isAbilitySupported(abilityID) ||
        !canCharacterAccessAbility(actor->character, abilityID))
    {
        restoreHostDungeonRoom();
        completeExplorationAbility(
            sender, command.actionSequence, ABILITY_RESULT_INVALID_ABILITY);
        return;
    }

    Entity* target = nullptr;
    if (ability->target == TARGET_SELF)
        target = actor;
    else if (command.target.kind != MultiplayerCombatantKind::NONE)
    {
        if (command.target.roomID != actorRef.roomID)
        {
            restoreHostDungeonRoom();
            completeExplorationAbility(
                sender, command.actionSequence,
                ABILITY_RESULT_INVALID_TARGET);
            return;
        }
        target = resolveVisibleCombatant(command.target);
    }

    AbilityResult validation = ABILITY_RESULT_INVALID_TARGET;
    if (abilityID == ABILITY_CHANNEL_ENERGY)
        validation = canUseChannelEnergy(*actor)
            ? ABILITY_RESULT_SUCCESS : ABILITY_RESULT_INVALID_CASTER;
    else if (isDirectionalAbility(abilityID))
        validation = validateDirectionalAbility(*actor, abilityID);
    else if (isGroundTargetAbility(abilityID))
        validation = validateAbilityAt(
            *actor, command.targetX, command.targetY, abilityID);
    else
        validation = validateAbility(
            *actor, target, abilityID, AbilityCastSource::NORMAL,
            static_cast<DamageType>(command.damageType));

    if (validation != ABILITY_RESULT_SUCCESS)
    {
        restoreHostDungeonRoom();
        completeExplorationAbility(sender, command.actionSequence, validation);
        return;
    }

    const bool startsCombat = prepareExplorationAbilityCombat(
        *actor, target, abilityID,
        command.targetX, command.targetY,
        static_cast<Direction>(command.direction));
    MultiplayerCombatActionRequestPayload request{};
    request.activityID = runtime.activityID;
    request.action = MultiplayerCombatActionType::CAST_ABILITY;
    request.actor = actorRef;
    request.target = command.target;
    request.abilityID = command.abilityID;
    request.targetX = command.targetX;
    request.targetY = command.targetY;
    request.direction = command.direction;
    request.damageType = command.damageType;

    if (startsCombat)
    {
        if (!startMultiplayerCombatFromCurrentRoom())
        {
            restoreHostDungeonRoom();
            completeExplorationAbility(
                sender, command.actionSequence,
                ABILITY_RESULT_INVALID_TARGET);
            return;
        }
        prepareExplorationAbilityCombat(
            *actor, target, abilityID,
            command.targetX, command.targetY,
            static_cast<Direction>(command.direction));
        multiplayerCombat->openingAbilityPending = true;
        multiplayerCombat->openingAbilitySender = sender;
        multiplayerCombat->openingAbilitySequence = command.actionSequence;
        multiplayerCombat->openingAbilityRequest = request;
        return;
    }

    AbilityResult outcome = ABILITY_RESULT_INVALID_TARGET;
    if (abilityID == ABILITY_CHANNEL_ENERGY)
    {
        outcome = useChannelEnergy(*actor)
            ? ABILITY_RESULT_SUCCESS : ABILITY_RESULT_INVALID_TARGET;
    }
    else
    {
        AbilityResolution resolution{};
        if (isDirectionalAbility(abilityID))
            resolution = resolveAbilityInDirection(
                *actor, static_cast<Direction>(command.direction), abilityID);
        else if (isGroundTargetAbility(abilityID))
            resolution = resolveAbilityAt(
                *actor, command.targetX, command.targetY, abilityID);
        else
            resolution = resolveAbility(
                *actor, target, abilityID, AbilityCastSource::NORMAL,
                static_cast<DamageType>(command.damageType));
        outcome = resolution.result;
    }

    if (outcome == ABILITY_RESULT_SUCCESS)
    {
        refreshHostParticipantCharacters();
        const uint8_t roomID = actorRef.roomID;
        saveCombatRoomAndRestoreHost(roomID);
        if (Entity* visibleActor = resolveVisibleCombatant(actorRef))
            triggerEntityActionPose(*visibleActor);
        scheduleRoomRefreshForClients(roomID);
        char message[SHARED_MESSAGE_TEXT_SIZE] = {};
        snprintf(message, sizeof(message), "%s casts %s.",
                 combatantDisplayName(actorRef, actor),
                 getAbilityName(abilityID));
        publishSharedGameplayMessage(
            message, SharedMessageCategory::GAMEPLAY);
        publishExplorationActionEvent(actorRef, command.actionSequence);
    }
    else
        restoreHostDungeonRoom();
    completeExplorationAbility(sender, command.actionSequence, outcome);
}

void processExplorationAbilityCommand(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isHost() ||
        runtime.phase != ActivityPhase::ACTIVE ||
        !isParticipant(sender) || sender == HOST_PLAYER_ID) return;
    ExplorationAbilityCommandPayload command{};
    if (!decodeExplorationAbilityCommand(
            payload, payloadSize, command) ||
        command.activityID != runtime.activityID) return;
    if (multiplayerCombat == nullptr) return;
    ExplorationAbilityNetworkState& state =
        multiplayerCombat->explorationAbility;
    if ((state.hasSequenceMask & playerBit(sender)) != 0)
    {
        if (command.actionSequence == state.lastSequence[sender])
        {
            if ((state.resultReadyMask & playerBit(sender)) != 0)
                completeExplorationAbility(
                    sender, command.actionSequence,
                    static_cast<AbilityResult>(state.lastResult[sender]),
                    state.lastDetail[sender]);
            return;
        }
        if (!isNewerMovementSequence(
                command.actionSequence,
                state.lastSequence[sender])) return;
    }
    state.hasSequenceMask |= playerBit(sender);
    state.resultReadyMask &= static_cast<uint8_t>(~playerBit(sender));
    state.lastSequence[sender] = command.actionSequence;
    resolveAuthoritativeExplorationAbility(sender, command);
}

void processExplorationAbilityResult(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        multiplayerCombat == nullptr ||
        multiplayerCombat->explorationAbility.pendingSize == 0) return;
    ExplorationAbilityNetworkState& state =
        multiplayerCombat->explorationAbility;
    ExplorationAbilityResultPayload result{};
    if (!decodeExplorationAbilityResult(payload, payloadSize, result) ||
        result.activityID != runtime.activityID ||
        result.actionSequence != state.pendingSequence ||
        result.result > ABILITY_RESULT_MAP_EFFECT_LIMIT) return;
    ExplorationAbilityCommandPayload requested{};
    const bool wasSearch = decodeExplorationAbilityCommand(
        state.pendingBytes, state.pendingSize, requested) &&
        requested.abilityID == EXPLORATION_SEARCH_ACTION_ID;
    state.pendingSize = 0;
    state.retryCount = 0;
    const AbilityResult abilityResult =
        static_cast<AbilityResult>(result.result);
    if (abilityResult != ABILITY_RESULT_SUCCESS)
        setGameMessage(getAbilityResultMessage(abilityResult));
    else if (wasSearch) {
        if (result.detail & 1)
            offerDisarmForTile(requested.targetX, requested.targetY);
        else if ((result.detail & 2) == 0)
            presentLocalSearchObservationAt(
                requested.targetX, requested.targetY);
    }
}

void processExplorationActionEvent(
    PlayerID sender,
    const uint8_t* payload,
    uint16_t payloadSize)
{
    if (!multiplayerSession.isClient() || sender != HOST_PLAYER_ID ||
        multiplayerCombat == nullptr) return;
    ExplorationActionEventPayload event{};
    if (!decodeExplorationActionEvent(payload, payloadSize, event) ||
        event.activityID != runtime.activityID ||
        event.actor.kind != MultiplayerCombatantKind::PLAYER ||
        !isValidPlayerID(event.actor.playerID)) return;
    ExplorationAbilityNetworkState& state =
        multiplayerCombat->explorationAbility;
    const uint8_t bit = playerBit(event.actor.playerID);
    if ((state.hasActionEventMask & bit) != 0 &&
        !isNewerMovementSequence(
            event.actionSequence,
            state.lastActionEvent[event.actor.playerID])) return;
    state.hasActionEventMask |= bit;
    state.lastActionEvent[event.actor.playerID] = event.actionSequence;
    Entity* actor = resolveVisibleCombatant(event.actor);
    if (actor != nullptr) triggerEntityActionPose(*actor);
}

bool processAuthoritativeCombatAction(
    PlayerID sender, const MultiplayerCombatActionRequestPayload& request)
{
    const MultiplayerCombatantRef* current = currentCombatRef();
    if (current == nullptr || current->kind != MultiplayerCombatantKind::PLAYER ||
        current->playerID != sender || !combatRefsEqual(*current, request.actor))
        return false;
    const MultiplayerCombatSlot& currentSlot = multiplayerCombat->slots[
        multiplayerCombat->currentTurnIndex];
    if ((request.action == MultiplayerCombatActionType::MELEE_ATTACK ||
         request.action == MultiplayerCombatActionType::SEVER_HYDRA_HEAD ||
         request.action == MultiplayerCombatActionType::CAUTERIZE_HYDRA_STUMP ||
         request.action == MultiplayerCombatActionType::RANGED_ATTACK ||
         request.action == MultiplayerCombatActionType::CAST_ABILITY ||
         request.action == MultiplayerCombatActionType::ESCAPE_GRAB ||
         request.action == MultiplayerCombatActionType::DISMISS_ILLUSIONS ||
         request.action == MultiplayerCombatActionType::SEARCH ||
         request.action == MultiplayerCombatActionType::DISABLE_DEVICE) &&
        currentSlot.standardActionUsed)
        return false;
    if (request.action == MultiplayerCombatActionType::FULL_DEFENSE &&
        (currentSlot.standardActionUsed || currentSlot.moveActionUsed))
        return false;
    if (request.action == MultiplayerCombatActionType::DOUBLE_MOVE &&
        !canUseDoubleMove(currentSlot.moveActionUsed,
                          currentSlot.standardActionUsed))
        return false;
    switch (request.action)
    {
        case MultiplayerCombatActionType::MOVE:
        case MultiplayerCombatActionType::CLIMB_DOWN:
        case MultiplayerCombatActionType::JUMP_DOWN:
        case MultiplayerCombatActionType::FLY_ASCEND:
        case MultiplayerCombatActionType::FLY_DESCEND:
        case MultiplayerCombatActionType::FLY_LAND:
        {
            if (!prepareCombatantRoom(request.actor)) return false;
            Entity* actor = resolveVisibleCombatant(request.actor);
            if (actor == nullptr)
            {
                restoreHostDungeonRoom();
                return false;
            }
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            actor->turn.turnActive = true;
            actor->turn.movementRemaining = slot.movementRemaining;
            actor->turn.moveActionUsed = slot.moveActionUsed;
            actor->turn.standardActionUsed = slot.standardActionUsed;
            combat.waitingForPlayer = true;
            bool roomChanged = false;
            bool moved = false;
            if (request.action == MultiplayerCombatActionType::MOVE)
                moved = tryMovePlayerAuthoritative(
                    dungeon, sender, static_cast<Direction>(request.direction),
                    false, roomChanged);
            else if (request.action >= MultiplayerCombatActionType::FLY_ASCEND) {
                moved = request.action == MultiplayerCombatActionType::FLY_LAND
                    ? landFlyingEntity(*actor, true)
                    : changeFlightAltitude(*actor,
                        request.action == MultiplayerCombatActionType::FLY_ASCEND
                            ? 1 : -1, true);
            } else {
                const DirectionOffset step = directionOffsets[request.direction];
                moved = attemptExplicitElevationDescent(*actor,
                    dungeon.rooms[dungeon.currentRoom].map,
                    actor->x + step.dx, actor->y + step.dy,
                    request.action == MultiplayerCombatActionType::JUMP_DOWN,
                    true);
            }
            slot.movementRemaining = actor->turn.movementRemaining;
            slot.moveActionUsed = actor->turn.moveActionUsed;
            slot.standardActionUsed = actor->turn.standardActionUsed;
            capturePlayersInLoadedDungeonRoom();
            copyCharacterToNetwork(sender, actor->character,
                                   participantCharacter(sender));
            Participant& participant = runtime.participants[sender];
            participant.lastMoveSequence = request.actionSequence;
            participant.hasMoveSequence = true;
            sendAuthoritativePosition(
                sender, request.actionSequence,
                static_cast<Direction>(request.direction));
            checkAuthoritativeRoomCombat(sender);
            if (moved)
                saveCombatRoomAndRestoreHost(request.actor.roomID);
            else
                restoreHostDungeonRoom();
            if (multiplayerCombat->pendingSize != 0) return true;
            const bool advanceAfterMovement = moved && shouldAdvanceAfterMovement(
                slot.moveActionUsed,
                slot.standardActionUsed,
                slot.movementRemaining);
            const bool currentRemoved = pruneDefeatedMultiplayerCombatants();
            char message[SHARED_MESSAGE_TEXT_SIZE] = {};
            snprintf(message, sizeof(message), moved ? "%s moves." :
                     "%s cannot move there.",
                     combatantDisplayName(request.actor, actor));
            if (!hasLivingMultiplayerHostile() ||
                !hasLivingMultiplayerPlayer())
            {
                multiplayerCombat->ending = true;
                return emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED,
                    request.actor, MultiplayerCombatantRef{},
                    hasLivingMultiplayerPlayer()
                        ? "Combat ends." : "Party defeated.");
            }
            if (currentRemoved && multiplayerCombat->combatantCount > 0)
                resetMultiplayerTurnState(multiplayerCombat->slots[
                    multiplayerCombat->currentTurnIndex]);
            else if (advanceAfterMovement)
                advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,
                request.actor, MultiplayerCombatantRef{}, message);
        }
        case MultiplayerCombatActionType::MELEE_ATTACK:
            return resolveMultiplayerAttack(request, false);
        case MultiplayerCombatActionType::SEVER_HYDRA_HEAD:
            return resolveMultiplayerAttack(request, false);
        case MultiplayerCombatActionType::CAUTERIZE_HYDRA_STUMP:
            return resolveMultiplayerAttack(request, false);
        case MultiplayerCombatActionType::RANGED_ATTACK:
            return resolveMultiplayerAttack(request, true);
        case MultiplayerCombatActionType::CAST_ABILITY:
            return resolveMultiplayerAbility(request);
        case MultiplayerCombatActionType::DISMISS_ILLUSIONS:
        {
            if (!prepareCombatantRoom(request.actor)) return false;
            Entity* actor=resolveVisibleCombatant(request.actor);
            if (!actor || !canCharacterAct(actor->character) ||
                actor->turn.standardActionUsed) {
                restoreHostDungeonRoom();
                return false;
            }
            const int result=attemptDismissAbolethIllusions(*actor,
                rollDie(20));
            if (result<0) {restoreHostDungeonRoom();return false;}
            MultiplayerCombatSlot& slot=multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            slot.standardActionUsed=true;
            copyCharacterToNetwork(sender,actor->character,
                participantCharacter(sender));
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            if (shouldAdvanceAfterStandardAction(slot.moveActionUsed))
                advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,request.actor,
                MultiplayerCombatantRef{},result>0
                    ? "Aboleth illusions are dispelled!"
                    : "The Aboleth illusions remain.",true);
        }
        case MultiplayerCombatActionType::TERRAIN_GEAR:
        {
            if (!isTerrainGearCommand(request.abilityID) ||
                request.damageType != request.actor.roomID ||
                !prepareCombatantRoom(request.actor)) return false;
            Entity* actor = resolveVisibleCombatant(request.actor);
            if (!actor) { restoreHostDungeonRoom(); return false; }
            auto& slot = multiplayerCombat->slots[multiplayerCombat->currentTurnIndex];
            actor->turn.turnActive = true;
            actor->turn.standardActionUsed = slot.standardActionUsed;
            actor->turn.moveActionUsed = slot.moveActionUsed;
            actor->turn.movementRemaining = slot.movementRemaining;
            const auto action = static_cast<TerrainGearAction>(
                request.abilityID - TERRAIN_GEAR_COMMAND_BASE);
            const auto result = useTerrainGear(*actor, action, request.targetX,
                                               request.targetY, true);
            if (result == TerrainGearResult::Invalid) {
                restoreHostDungeonRoom();
                return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                    MultiplayerCombatEventType::ACTION_RESULT, request.actor,
                    MultiplayerCombatantRef{}, terrainGearResultMessage(action, result));
            }
            slot.standardActionUsed = actor->turn.standardActionUsed;
            slot.moveActionUsed = actor->turn.moveActionUsed;
            slot.movementRemaining = actor->turn.movementRemaining;
            const bool finished = slot.standardActionUsed && slot.moveActionUsed;
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            scheduleRoomRefreshForClients(request.actor.roomID);
            if (finished) advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT, request.actor,
                MultiplayerCombatantRef{}, terrainGearResultMessage(action, result), true);
        }
        case MultiplayerCombatActionType::SEARCH:
        {
            if (!prepareCombatantRoom(request.actor)) return false;
            Entity* actor = resolveVisibleCombatant(request.actor);
            if (!actor || !canCharacterAct(actor->character)) {
                restoreHostDungeonRoom();
                return false;
            }
            const SearchOutcome found = resolveAuthoritativeSearchTile(
                *actor, request.targetX, request.targetY,
                SearchRolls{rollDie(20), rollDie(20), rollDie(20)});
            if (found.result == SearchResult::INVALID) {
                restoreHostDungeonRoom();
                return false;
            }
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            slot.standardActionUsed = true;
            actor->turn.standardActionUsed = true;
            copyCharacterToNetwork(sender, actor->character,
                                   participantCharacter(sender));
            char message[SHARED_MESSAGE_TEXT_SIZE] = {};
            if (searchHasImportantResult(found))
                formatSearchOutcomeMessage(found, message, sizeof(message));
            else snprintf(message, sizeof(message), "%s searches nearby.",
                          combatantDisplayName(request.actor, actor));
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            scheduleRoomRefreshForClients(request.actor.roomID);
            if (shouldAdvanceAfterStandardAction(slot.moveActionUsed))
                advanceMultiplayerTurn();
            const bool emitted = emitCombatEvent(
                NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT, request.actor,
                MultiplayerCombatantRef{}, message, true,
                uint8_t((found.discoveredTrap != TRAP_NONE
                    ? MULTIPLAYER_COMBAT_SEARCH_TRAP_FOUND : 0) |
                    (searchHasImportantResult(found)
                    ? MULTIPLAYER_COMBAT_SEARCH_IMPORTANT : 0)));
            if (sender == HOST_PLAYER_ID &&
                !searchHasImportantResult(found))
                presentLocalSearchObservationAt(
                    request.targetX, request.targetY);
            if (sender == HOST_PLAYER_ID && found.discoveredTrap != TRAP_NONE)
                offerDisarmForTile(request.targetX, request.targetY);
            return emitted;
        }
        case MultiplayerCombatActionType::DISABLE_DEVICE:
        {
            if (!prepareCombatantRoom(request.actor)) return false;
            Entity* actor = resolveVisibleCombatant(request.actor);
            if (!actor || !canCharacterAct(actor->character)) {
                restoreHostDungeonRoom();
                return false;
            }
            const DisableResult result = resolveAuthoritativeDisableDeviceTile(
                *actor, request.targetX, request.targetY, rollDie(20));
            const bool spent = result == DisableResult::SUCCESS ||
                result == DisableResult::FAILED ||
                result == DisableResult::TRIGGERED;
            if (spent) {
                MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                    multiplayerCombat->currentTurnIndex];
                slot.standardActionUsed = true;
                actor->turn.standardActionUsed = true;
            }
            copyCharacterToNetwork(sender, actor->character,
                                   participantCharacter(sender));
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            if (spent) scheduleRoomRefreshForClients(request.actor.roomID);
            if (spent && shouldAdvanceAfterStandardAction(
                    multiplayerCombat->slots[
                        multiplayerCombat->currentTurnIndex].moveActionUsed))
                advanceMultiplayerTurn();
            const char* message = result == DisableResult::SUCCESS
                ? "Trap disabled." : result == DisableResult::TRIGGERED
                ? "A trap springs during disarming!" :
                result == DisableResult::FAILED
                ? "The trap remains active." :
                result == DisableResult::RESTRICTED
                ? "Only a Rogue can disable this magical trap." :
                "No discovered active trap is there.";
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT, request.actor,
                MultiplayerCombatantRef{}, message, spent);
        }
        case MultiplayerCombatActionType::ESCAPE_GRAB:
        {
            if (!prepareCombatantRoom(request.actor)) return false;
            Entity* actor = resolveVisibleCombatant(request.actor);
            if (actor == nullptr || !canCharacterAct(actor->character) ||
                !canEscapeAberrationGrab(*actor) ||
                getValidGrabber(*actor) == nullptr) {
                restoreHostDungeonRoom();
                return false;
            }
            const int acrobatics = getSkillBonus(actor->character,
                SKILL_ACROBATICS);
            const int strength = getBaseAttackBonus(
                actor->character.characterClass,
                actor->character.level) + getAbilityModifier(
                    actor->character, ABILITY_STRENGTH);
            const int total = rollDie(20) +
                (acrobatics > strength ? acrobatics : strength);
            const bool escaped = attemptEscapeAberrationGrab(*actor, total);
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            slot.standardActionUsed = true;
            actor->turn.standardActionUsed = true;
            copyCharacterToNetwork(sender, actor->character,
                participantCharacter(sender));
            char message[SHARED_MESSAGE_TEXT_SIZE] = {};
            snprintf(message, sizeof(message), escaped
                ? "%s escapes the grab." : "%s fails to escape the grab.",
                combatantDisplayName(request.actor, actor));
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            if (shouldAdvanceAfterStandardAction(slot.moveActionUsed))
                advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,
                request.actor, MultiplayerCombatantRef{}, message, true);
        }
        case MultiplayerCombatActionType::DOUBLE_MOVE:
        {
            if (!prepareCombatantRoom(request.actor)) return false;
            Entity* actor = resolveVisibleCombatant(request.actor);
            if (actor == nullptr || !canCharacterAct(actor->character))
            {
                restoreHostDungeonRoom();
                return false;
            }
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            if (!tryBeginDoubleMove(
                    slot.moveActionUsed,
                    slot.standardActionUsed,
                    slot.movementRemaining,
                    getEffectiveSpeed(actor->character)))
            {
                restoreHostDungeonRoom();
                return false;
            }
            actor->turn.turnActive = true;
            actor->turn.moveActionUsed = true;
            actor->turn.standardActionUsed = true;
            actor->turn.movementRemaining = slot.movementRemaining;
            char message[SHARED_MESSAGE_TEXT_SIZE] = {};
            snprintf(message, sizeof(message), "%s moves again.",
                     combatantDisplayName(request.actor, actor));
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            return emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,
                request.actor, MultiplayerCombatantRef{}, message);
        }
        case MultiplayerCombatActionType::FULL_DEFENSE:
        {
            if (!prepareCombatantRoom(request.actor)) return false;
            Entity* actor = resolveVisibleCombatant(request.actor);
            if (actor == nullptr)
            {
                restoreHostDungeonRoom();
                return false;
            }
            actor->turn.fullDefense = true;
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex];
            slot.standardActionUsed = true;
            slot.moveActionUsed = true;
            slot.fullDefense = true;
            char message[SHARED_MESSAGE_TEXT_SIZE] = {};
            snprintf(message, sizeof(message), "%s takes Full Defense.",
                     combatantDisplayName(request.actor, actor));
            saveCombatRoomAndRestoreHost(request.actor.roomID);
            advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_TURN,
                MultiplayerCombatEventType::TURN_ADVANCE,
                request.actor, MultiplayerCombatantRef{}, message);
        }
        case MultiplayerCombatActionType::END_TURN:
        {
            char message[SHARED_MESSAGE_TEXT_SIZE] = {};
            snprintf(message, sizeof(message), "%s ends their turn.",
                     combatantDisplayName(request.actor,
                         resolveVisibleCombatant(request.actor)));
            advanceMultiplayerTurn();
            return emitCombatEvent(NetworkPacketType::COMBAT_TURN,
                MultiplayerCombatEventType::TURN_ADVANCE,
                request.actor, MultiplayerCombatantRef{}, message);
        }
        default:
            return false;
    }
}

void failParticipantLoad(PlayerID playerID)
{
    Participant& participant = runtime.participants[playerID];
    char message[64] = {};
    const NetworkCharacterState& character = participantCharacter(playerID);
    snprintf(message, sizeof(message), "%s could not load the %s.",
             character.displayName[0] != '\0'
                ? character.displayName : "Adventurer",
             runtime.type == MultiplayerActivityType::DUNGEON
                ? "dungeon" : "forest");
    removePlayerEntity(playerID);
    runtime.participantMask &= ~playerBit(playerID);
    participant.participating = false;
    participant.awaitingAck = false;
    sendActivityEndTo(playerID);
    broadcastPlayerDespawn(playerID);
    setGameMessage(message);
    MP_DEBUGF("Activity participant %u removed due load failure\n", playerID);
}
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
size_t dungeonRoomDetailSizeForTest()
{
    uint8_t detail[MULTIPLAYER_SNAPSHOT_BUFFER_SIZE]{};
    size_t size = 0;
    return encodeRoomDetailSnapshot(detail, sizeof(detail), size) ? size : 0;
}

bool roundTripDungeonRoomSnapshotsForTest()
{
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    uint8_t detail[MULTIPLAYER_SNAPSHOT_BUFFER_SIZE]{};
    uint8_t world[MULTIPLAYER_SNAPSHOT_BUFFER_SIZE]{};
    size_t detailSize = 0, worldSize = 0;
    const auto oldType = runtime.type;
    const uint8_t oldRoom = runtime.currentRoom;
    runtime.type = MultiplayerActivityType::DUNGEON;
    runtime.currentRoom = dungeon.currentRoom;
    const bool encoded = encodeRoomDetailSnapshot(detail, sizeof(detail), detailSize) &&
                         encodeWorldSnapshot(world, sizeof(world), worldSize);
    bool ok = false;
    if (encoded) {
        clearRoomElevation(dungeon.rooms[runtime.currentRoom].map);
        ok = applyRoomDetailSnapshot(detail, detailSize) &&
             applyWorldSnapshot(world, worldSize);
    }
    runtime.type = oldType;
    runtime.currentRoom = oldRoom;
    return ok;
}
#endif

void initializeMultiplayerActivity()
{
    if (participantCharacters == nullptr)
    {
        participantCharacters = static_cast<NetworkCharacterState*>(
            ps_malloc(sizeof(NetworkCharacterState) * MAX_MULTIPLAYER_PLAYERS));
        if (participantCharacters != nullptr)
            memset(participantCharacters, 0,
                   sizeof(NetworkCharacterState) * MAX_MULTIPLAYER_PLAYERS);
    }
    if (multiplayerCombat == nullptr)
    {
        multiplayerCombat = static_cast<MultiplayerCombatRuntime*>(
            ps_malloc(sizeof(MultiplayerCombatRuntime)));
        resetCombatRuntime();
    }
    if (multiplayerRoomEffects == nullptr)
    {
        multiplayerRoomEffects = static_cast<MultiplayerRoomEffectState*>(
            ps_malloc(sizeof(MultiplayerRoomEffectState) *
                      NETWORK_MAX_DUNGEON_ROOMS));
        if (multiplayerRoomEffects != nullptr)
            memset(multiplayerRoomEffects, 0,
                   sizeof(MultiplayerRoomEffectState) *
                   NETWORK_MAX_DUNGEON_ROOMS);
    }
    MP_DEBUGF("Stage3 PSRAM chars=%u combat=%u roomEffects=%u total=%u\n",
              static_cast<unsigned>(sizeof(NetworkCharacterState) *
                                    MAX_MULTIPLAYER_PLAYERS),
              static_cast<unsigned>(sizeof(MultiplayerCombatRuntime)),
              static_cast<unsigned>(sizeof(MultiplayerRoomEffectState) *
                                    NETWORK_MAX_DUNGEON_ROOMS),
              static_cast<unsigned>(sizeof(NetworkCharacterState) *
                                    MAX_MULTIPLAYER_PLAYERS +
                                    sizeof(MultiplayerCombatRuntime) +
                                    sizeof(MultiplayerRoomEffectState) *
                                    NETWORK_MAX_DUNGEON_ROOMS));
    resetActivityState();
    multiplayerSession.setGameplayPacketHandler(handleGameplayPacket);
}

void updateMultiplayerActivity(uint32_t now)
{
    if (runtime.phase != ActivityPhase::NONE &&
        !multiplayerSession.isActive())
    {
        endActivityLocally("Host connection lost. Returned to Town.");
        return;
    }

    removeDisconnectedParticipants();

    if (multiplayerSession.isClient() && multiplayerCombat != nullptr &&
        multiplayerCombat->explorationAbility.pendingSize != 0 &&
        elapsed(now, multiplayerCombat->explorationAbility.lastCommandAt,
                RELIABLE_ACK_TIMEOUT_MS))
    {
        ExplorationAbilityNetworkState& state =
            multiplayerCombat->explorationAbility;
        if (state.retryCount < RELIABLE_RETRY_LIMIT)
        {
            ++state.retryCount;
            sendToHost(NetworkPacketType::EXPLORATION_ABILITY_COMMAND,
                       state.pendingBytes,
                       state.pendingSize,
                       NETWORK_FLAG_CONTROL_EVENT);
            state.lastCommandAt = now;
        }
        else
        {
            state.pendingSize = 0;
            state.retryCount = 0;
            setGameMessage("Ability command was not accepted.");
        }
    }

    if (multiplayerSession.isClient() && runtime.phase == ActivityPhase::NONE &&
        (runtime.pendingInviteAccepted || runtime.pendingInviteDeclined))
    {
        if ((runtime.travelResponseStartedAt == 0 ||
             !elapsed(now, runtime.travelResponseStartedAt,
                      TRAVEL_RESPONSE_TIMEOUT_MS)) &&
            (runtime.lastTravelResponseAt == 0 ||
             elapsed(now, runtime.lastTravelResponseAt,
                     TRAVEL_RESPONSE_RETRY_MS)))
            sendStoredTravelResponse(now);
    }

    if (multiplayerSession.isHost() &&
        runtime.phase == ActivityPhase::WAITING_FOR_RESPONSES)
    {
        if (allInvitedPlayersResponded() ||
            elapsed(now, runtime.phaseStartedAt, INVITE_TIMEOUT_MS))
        {
            for (PlayerID playerID = 1;
                 playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
            {
                Participant& participant = runtime.participants[playerID];
                if (participant.invited && !participant.responded)
                {
                    participant.responded = true;
                    participant.participating = false;
                }
            }
            beginHostLoading(now);
        }
        else if (runtime.lastInviteAt == 0 ||
                 elapsed(now, runtime.lastInviteAt, INVITE_RETRY_MS))
            sendTravelInvites();
    }

    if (multiplayerSession.isHost() &&
        (runtime.phase == ActivityPhase::LOADING || hasParticipantRoomLoading()))
    {
        if (runtime.phase == ActivityPhase::LOADING &&
            elapsed(now, runtime.phaseStartedAt, ACTIVITY_LOAD_TIMEOUT_MS))
        {
            for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS;
                 ++playerID)
                if (isParticipant(playerID) &&
                    !runtime.participants[playerID].ready)
                    failParticipantLoad(playerID);
        }

        for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
        {
            Participant& participant = runtime.participants[playerID];
            if (!participant.participating) continue;
            if (participant.roomLoading && participant.roomLoadStartedAt != 0 &&
                elapsed(now, participant.roomLoadStartedAt,
                        ACTIVITY_LOAD_TIMEOUT_MS))
            {
                failParticipantLoad(playerID);
                continue;
            }
            if (participant.awaitingAck &&
                elapsed(now, participant.lastSendAt, RELIABLE_ACK_TIMEOUT_MS))
            {
                if (participant.retryCount >= RELIABLE_RETRY_LIMIT)
                {
                    failParticipantLoad(playerID);
                    continue;
                }
                participant.awaitingAck = false;
                ++participant.retryCount;
#if MULTIPLAYER_DEBUG
                if (multiplayerCombat != nullptr) ++multiplayerCombat->snapshotRetries;
#endif
                MP_DEBUGF("Reliable retry player=%u stage=%u item=%u retry=%u\n",
                          playerID,
                          static_cast<unsigned>(participant.syncStage),
                          participant.syncItem, participant.retryCount);
                if (participant.expectedAck.packetType ==
                    NetworkPacketType::ACTIVITY_START)
                {
                    sendTargetedActivityStart(playerID);
                    continue;
                }
            }
        }

        if (!hasReliablePacketInFlight() &&
            elapsed(now, runtime.lastReliableSendAt, RELIABLE_SEND_GAP_MS))
        {
            for (uint8_t checked = 0; checked < MAX_MULTIPLAYER_PLAYERS - 1;
                 ++checked)
            {
                PlayerID playerID = runtime.nextTransferPlayer;
                runtime.nextTransferPlayer = playerID + 1;
                if (runtime.nextTransferPlayer >= MAX_MULTIPLAYER_PLAYERS)
                    runtime.nextTransferPlayer = 1;
                Participant& participant = runtime.participants[playerID];
                normalizeSyncStage(participant);
                if (!participant.participating || participant.ready ||
                    participant.awaitingAck ||
                    participant.syncStage == SyncStage::COMPLETE)
                    continue;
                if (!sendCurrentReliableItem(playerID))
                {
                    participant.lastSendAt = now;
                    runtime.lastReliableSendAt = now;
                }
                break;
            }
        }
        if (runtime.phase == ActivityPhase::LOADING && allParticipantsReady())
            startHostActivity(now);
    }

    if (multiplayerSession.isClient() && runtime.phase == ActivityPhase::ACTIVE)
    {
        Participant& local = runtime.participants[runtime.localPlayerID];
        if (local.transitionPending &&
            (local.lastTransitionRequestAt == 0 ||
             elapsed(now, local.lastTransitionRequestAt,
                     RELIABLE_ACK_TIMEOUT_MS)))
            sendPendingRoomTransitionRequest(local, now);
    }

    if (multiplayerSession.isClient() && runtime.phase == ActivityPhase::LOADING &&
        clientLoadComplete() &&
        (runtime.lastReadyAt == 0 ||
         elapsed(now, runtime.lastReadyAt, READY_RETRY_MS)))
    {
        sendActivityReady(runtime.clientRoomLoading);
        runtime.lastReadyAt = now;
    }
    else if (multiplayerSession.isClient() &&
             runtime.phase == ActivityPhase::LOADING)
    {
        logClientLoadBlockers(now);
        if (elapsed(now, runtime.phaseStartedAt, ACTIVITY_LOAD_TIMEOUT_MS + 5000))
        {
            endActivityLocally(runtime.type == MultiplayerActivityType::DUNGEON
                ? "Unable to join dungeon." : "Unable to join forest.");
            return;
        }
    }

#if MULTIPLAYER_DEBUG
    if (elapsed(now, runtime.lastDebugSummaryAt, DEBUG_SUMMARY_INTERVAL_MS))
    {
        runtime.lastDebugSummaryAt = now;
        MP_DEBUGF("MP counters rxQueueDrops=%lu immediateSendFailures=%lu "
                  "sendCallbackFailures=%lu sendCallbackSuccess=%lu "
                  "snapshotRetries=%u chunkDuplicates=%u chunkRejects=%u\n",
                  static_cast<unsigned long>(
                      multiplayerTransport.getDroppedReceiveCount()),
                  static_cast<unsigned long>(
                      multiplayerTransport.getImmediateSendFailureCount()),
                  static_cast<unsigned long>(
                      multiplayerTransport.getSendCompletionFailureCount()),
                  static_cast<unsigned long>(
                      multiplayerTransport.getSendCompletionSuccessCount()),
                  multiplayerCombat != nullptr ? multiplayerCombat->snapshotRetries : 0,
                  multiplayerCombat != nullptr ? multiplayerCombat->snapshotChunkDuplicates : 0,
                  multiplayerCombat != nullptr ? multiplayerCombat->snapshotChunkRejects : 0);
    }
#endif

    if (multiplayerSession.isHost() && runtime.phase == ActivityPhase::ACTIVE &&
        runtime.startRepeatsRemaining > 0 &&
        elapsed(now, runtime.lastStartAt, START_REPEAT_MS))
    {
        broadcastActivityStart(now);
        runtime.startRepeatsRemaining--;
    }
    updateMultiplayerCombat(now);
}

bool requestMultiplayerTravel(MultiplayerActivityType activityType)
{
    if (participantCharacters == nullptr)
    {
        setGameMessage("Multiplayer memory unavailable.");
        return true;
    }
    if (!multiplayerSession.isActive()) return false;
    if (runtime.phase != ActivityPhase::NONE)
    {
        setGameMessage("A multiplayer activity is already active.");
        return true;
    }
    if (!multiplayerSession.isHost())
    {
        setGameMessage("Only the party host can lead travel.");
        return true;
    }
    if (multiplayerSession.getConnectedPlayerCount() <= 1)
        return false;

    resetActivityState();
    runtime.phase = ActivityPhase::WAITING_FOR_RESPONSES;
    runtime.localPlayerID = HOST_PLAYER_ID;
    runtime.type = activityType;
    runtime.activityID = multiplayerSession.getSessionID() ^ millis() ^ esp_random();
    if (runtime.activityID == 0) runtime.activityID = 1;
    runtime.phaseStartedAt = millis();
    runtime.participantMask = playerBit(HOST_PLAYER_ID);
    runtime.participants[HOST_PLAYER_ID].participating = true;
    for (PlayerID playerID = 1; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (multiplayerSession.getMember(playerID) == nullptr) continue;
        runtime.participants[playerID].invited = true;
    }
    sendTravelInvites();
    MP_DEBUGF("Travel invite sent: %s\n",
              activityType == MultiplayerActivityType::DUNGEON
                  ? "Dungeon" : "Forest");
    setGameMessage(activityType == MultiplayerActivityType::DUNGEON
        ? "Dungeon invitation sent." : "Forest invitation sent.");
    return true;
}

bool hasPendingMultiplayerTravelInvite()
{
    return runtime.pendingInvite;
}

MultiplayerActivityType getPendingMultiplayerTravelType()
{
    return runtime.pendingInvite ? runtime.type : MultiplayerActivityType::NONE;
}

const char* getPendingMultiplayerTravelHostName()
{
    return runtime.pendingHostName;
}

void acceptPendingMultiplayerTravel()
{
    if (!runtime.pendingInvite || !multiplayerSession.isClient()) return;
    runtime.pendingInvite = false;
    runtime.pendingInviteAccepted = true;
    runtime.pendingInviteDeclined = false;
    runtime.localPlayerID = multiplayerSession.getLocalPlayerID();
    runtime.participantMask = playerBit(multiplayerSession.getLocalPlayerID());
    runtime.travelResponseStartedAt = millis();
    runtime.lastTravelResponseAt = 0;
    sendStoredTravelResponse(millis());
    setGameMessage("Joining party activity...");
}

void declinePendingMultiplayerTravel()
{
    if (!runtime.pendingInvite || !multiplayerSession.isClient()) return;
    runtime.pendingInvite = false;
    runtime.pendingInviteAccepted = false;
    runtime.pendingInviteDeclined = true;
    runtime.localPlayerID = multiplayerSession.getLocalPlayerID();
    runtime.participantMask = 0;
    runtime.travelResponseStartedAt = millis();
    runtime.lastTravelResponseAt = 0;
    sendStoredTravelResponse(millis());
    setGameMessage("Staying in Town. Party remains connected.");
}

bool isMultiplayerExplorationActive()
{
    return runtime.phase == ActivityPhase::ACTIVE;
}

bool isMultiplayerActivityLoading()
{
    return runtime.phase == ActivityPhase::LOADING ||
           runtime.phase == ActivityPhase::WAITING_FOR_RESPONSES;
}

bool isLocalActivityParticipant()
{
    return isParticipant(runtime.localPlayerID);
}

MultiplayerActivityType getMultiplayerActivityType()
{
    return runtime.type;
}

MultiplayerMemberLocation getMultiplayerMemberLocation(PlayerID playerID)
{
    if (multiplayerSession.getMember(playerID) == nullptr)
        return MultiplayerMemberLocation::DISCONNECTED;
    if (runtime.phase == ActivityPhase::LOADING && isParticipant(playerID))
        return MultiplayerMemberLocation::CONNECTING;
    if (runtime.phase == ActivityPhase::ACTIVE && isParticipant(playerID))
        return runtime.type == MultiplayerActivityType::FOREST
            ? MultiplayerMemberLocation::FOREST
            : MultiplayerMemberLocation::DUNGEON;
    return MultiplayerMemberLocation::TOWN;
}

const char* multiplayerMemberLocationName(MultiplayerMemberLocation location)
{
    switch (location)
    {
        case MultiplayerMemberLocation::TOWN: return "Town";
        case MultiplayerMemberLocation::CONNECTING: return "Joining";
        case MultiplayerMemberLocation::FOREST: return "Forest";
        case MultiplayerMemberLocation::DUNGEON: return "Dungeon";
        case MultiplayerMemberLocation::DISCONNECTED: return "Offline";
    }
    return "Unknown";
}

bool handleMultiplayerLocalMove(uint8_t direction, bool& moved)
{
    moved = false;
    if (!isMultiplayerExplorationActive() || !isLocalActivityParticipant())
        return false;
    if (direction >= 8) return true;
    if (isMultiplayerCombatActive() && !isLocalPlayersMultiplayerTurn())
        return true;
    const PlayerID localPlayerID = runtime.localPlayerID;
    Participant& participant = runtime.participants[localPlayerID];
    const uint16_t sequence = ++runtime.localMovementSequence;

    if (localMoveTargetsDungeonDoor(static_cast<Direction>(direction)))
    {
        if (participant.roomLoading || participant.transitionPending)
            return true;
        if (isMultiplayerCombatActive() &&
            multiplayerCombat->slots[multiplayerCombat->currentTurnIndex]
                    .movementRemaining == 0)
            return true;
        if (multiplayerSession.isHost())
        {
            uint8_t destinationRoom = NETWORK_NO_ROOM;
            RoomEntry entry = ENTRY_START;
            if (resolvePlayerDoorTransition(
                    localPlayerID, static_cast<Direction>(direction),
                    destinationRoom, entry))
                moved = beginIndependentRoomTransition(
                    localPlayerID, destinationRoom, entry, sequence, millis());
            return true;
        }
        participant.transitionPending = true;
        participant.hasTransitionSequence = true;
        participant.lastTransitionSequence = sequence;
        participant.pendingTransitionDirection = direction;
        participant.pendingTransitionSourceRoom = runtime.currentRoom;
        participant.lastTransitionRequestAt = 0;
        sendPendingRoomTransitionRequest(participant, millis());
        setGameMessage("Entering next room...");
        return true;
    }

    if (isMultiplayerCombatActive())
    {
        const bool accepted = requestMultiplayerCombatMove(direction);
        moved = multiplayerSession.isHost() && accepted;
        return true;
    }

    if (multiplayerSession.isHost())
    {
        refreshHostParticipantCharacters();
        bool roomChanged = false;
        moved = tryMovePlayerAuthoritative(
            dungeon, localPlayerID, static_cast<Direction>(direction),
            true, roomChanged);
        checkAuthoritativeRoomCombat(localPlayerID);
        if (isMultiplayerCombatActive())
        {
            uint8_t activeCount = 0;
            Entity* activeEntities = getActiveMapEntities(activeCount);
            Entity* activePlayer = activeEntities != nullptr
                ? getPlayerEntityByOwner(
                    activeEntities, activeCount, localPlayerID) : nullptr;
            if (activePlayer != nullptr)
            {
                MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                    multiplayerCombat->currentTurnIndex];
                slot.movementRemaining = activePlayer->turn.movementRemaining;
                slot.moveActionUsed = activePlayer->turn.moveActionUsed;
                slot.standardActionUsed =
                    activePlayer->turn.standardActionUsed;
            }
        }
        if (runtime.type == MultiplayerActivityType::DUNGEON)
            capturePlayersInLoadedDungeonRoom();
        participant.lastMoveSequence = sequence;
        participant.hasMoveSequence = true;
        if (!roomChanged) refreshHostParticipantCharacters();
        if (roomChanged)
            beginRoomTransition(static_cast<uint8_t>(ENTRY_START), millis());
        else
            sendAuthoritativePosition(
                localPlayerID, sequence, static_cast<Direction>(direction));
        return true;
    }

    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    Entity* local = entities != nullptr
        ? getPlayerEntityByOwner(entities, count, localPlayerID) : nullptr;
    if (local == nullptr) return true;
    const int targetX = local->x + directionOffsets[direction].dx;
    const int targetY = local->y + directionOffsets[direction].dy;
    if (isInsideActiveMap(targetX, targetY))
    {
        const TileType tile = getActiveMapTile(targetX, targetY);
        bool simpleTile = runtime.type == MultiplayerActivityType::FOREST
            ? tile != TILE_TREE && tile != TILE_WATER && tile != TILE_VOID
            : isDungeonFloorTerrain(tile);
        if (runtime.type == MultiplayerActivityType::DUNGEON &&
            dungeon.currentRoom < dungeon.roomCount)
        {
            const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
            // Non-flat movement may require an authoritative skill roll or
            // involuntary descent; never predict its destination locally.
            if (room.map.elevation[local->y][local->x] != 0 ||
                room.map.elevation[targetY][targetX] != 0)
                simpleTile = false;
            const TrapInstance* pit =
                getTriggeredCollapsingPitAt(room, targetX, targetY);
            const TrapInstance* currentPit =
                getTriggeredCollapsingPitAt(room, local->x, local->y);
            const bool flying =
                hasCondition(local->character, CONDITION_FLYING);
            const bool atBottom =
                hasCondition(local->character, CONDITION_PIT_BOTTOM);
            if (!flying && ((atBottom &&
                 (pit == nullptr || pit != currentPit ||
                  getCollapsingPitTile(*pit, targetX, targetY) !=
                      COLLAPSING_PIT_OPEN)) ||
                (!atBottom && pit != nullptr &&
                 getCollapsingPitTile(*pit, targetX, targetY) ==
                     COLLAPSING_PIT_OPEN)))
            {
                simpleTile = false;
            }
        }
        Entity* occupant = getEntityAt(
            entities, count, static_cast<uint8_t>(targetX),
            static_cast<uint8_t>(targetY));
        if (simpleTile && occupant == nullptr)
        {
            markEntityFootprintDirty(*local);
            local->x = static_cast<uint8_t>(targetX);
            local->y = static_cast<uint8_t>(targetY);
            markEntityFootprintDirty(*local);
            moved = true;
            needsRedraw = true;
        }
    }
    PlayerMoveRequestPayload request{};
    request.activityID = runtime.activityID;
    request.direction = direction;
    request.clientMovementSequence = sequence;
    uint8_t bytes[16] = {};
    size_t size = 0;
    if (encodePlayerMoveRequest(request, bytes, sizeof(bytes), size))
        sendToHost(NetworkPacketType::PLAYER_MOVE_REQUEST, bytes, size,
                   NETWORK_FLAG_NONE);
    return true;
}

bool publishSharedGameplayMessage(
    const char* message,
    SharedMessageCategory category)
{
    if (message == nullptr || message[0] == '\0' ||
        runtime.phase == ActivityPhase::NONE ||
        !multiplayerSession.isHost()) return false;
    SharedGameplayMessagePayload payload{};
    payload.activityID = runtime.activityID;
    payload.messageSequence = runtime.nextSharedMessageSequence++;
    if (runtime.nextSharedMessageSequence == 0)
        runtime.nextSharedMessageSequence = 1;
    payload.category = category;
    const size_t length = strnlen(message, SHARED_MESSAGE_TEXT_SIZE - 1);
    memcpy(payload.text, message, length);
    payload.text[length] = '\0';
    payload.textLength = static_cast<uint8_t>(length);
    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (!encodeSharedGameplayMessage(payload, bytes, sizeof(bytes), size))
        return false;
    setGameMessage(payload.text);
    multiplayerSession.broadcastAuthoritativeGameplayPacket(
        NetworkPacketType::SHARED_GAMEPLAY_MESSAGE, bytes, size,
        NETWORK_FLAG_CONTROL_EVENT);
    MP_DEBUGF("Shared message seq %u: %s\n",
              payload.messageSequence, payload.text);
    return true;
}

uint8_t getMultiplayerPlayerRoom(PlayerID playerID)
{
    if (!isParticipant(playerID)) return NETWORK_NO_ROOM;
    return runtime.participants[playerID].spawn.roomID;
}

uint16_t getMultiplayerRoomRevision(uint8_t roomID)
{
    return roomID < NETWORK_MAX_DUNGEON_ROOMS
        ? runtime.roomRevisions[roomID] : 0;
}

bool isMultiplayerCombatActive()
{
    return multiplayerCombat != nullptr && multiplayerCombat->active;
}

bool startMultiplayerCombatFromCurrentRoom()
{
    if (!isMultiplayerExplorationActive() || !multiplayerSession.isHost() ||
        multiplayerCombat == nullptr) return false;
    if (multiplayerCombat->active)
    {
        if (multiplayerCombat->pendingSize != 0) {
            multiplayerCombat->pendingReinforcementRoom = getCombatRoomID();
            return true;
        }
        uint8_t entityCount = 0;
        Entity* entities = getActiveMapEntities(entityCount);
        const uint8_t roomID = getCombatRoomID();
        uint8_t added = 0;
        for (uint8_t index = 0; entities != nullptr && index < entityCount &&
             multiplayerCombat->combatantCount < MAX_COMBATANTS; ++index)
        {
            Entity& entity = entities[index];
            if (!entity.active || entity.type != ENTITY_MONSTER ||
                entity.character.state != STATE_ALIVE ||
                entity.character.health.currentHP <= 0) continue;
            MultiplayerCombatantRef reference{};
            reference.kind = MultiplayerCombatantKind::MONSTER;
            reference.playerID = INVALID_PLAYER_ID;
            reference.roomID = roomID;
            reference.entityID = index + 1;
            if (findCombatSlot(reference) >= 0) continue;
            MultiplayerCombatSlot& slot = multiplayerCombat->slots[
                multiplayerCombat->combatantCount++];
            slot.initiative.combatant = reference;
            slot.initialUnawareTurn = !entity.awareOfPlayer;
            if (slot.initialUnawareTurn)
                addCondition(entity.character, CONDITION_FLAT_FOOTED, 0, 0);
            slot.initiative.initiative = static_cast<int8_t>(
                rollDie(20) +
                getAbilityModifier(entity.character.abilities.dexterity));
            ++added;
        }
        if (added == 0) return true;
        const uint8_t firstFuture = static_cast<uint8_t>(
            multiplayerCombat->currentTurnIndex + 1);
        for (uint8_t left = firstFuture;
             left + 1 < multiplayerCombat->combatantCount; ++left)
            for (uint8_t right = left + 1;
                 right < multiplayerCombat->combatantCount; ++right)
                if (multiplayerCombat->slots[right].initiative.initiative >
                    multiplayerCombat->slots[left].initiative.initiative)
                {
                    MultiplayerCombatSlot swap = multiplayerCombat->slots[left];
                    multiplayerCombat->slots[left] = multiplayerCombat->slots[right];
                    multiplayerCombat->slots[right] = swap;
                }
        MultiplayerCombatBeginPayload update{};
        update.activityID = runtime.activityID;
        update.combatID = multiplayerCombat->combatID;
        update.eventSequence = multiplayerCombat->nextEventSequence++;
        update.combatantCount = multiplayerCombat->combatantCount;
        update.currentTurnIndex = multiplayerCombat->currentTurnIndex;
        update.round = multiplayerCombat->round;
        for (uint8_t index = 0; index < update.combatantCount; ++index)
            update.combatants[index] =
                multiplayerCombat->slots[index].initiative;
        uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
        size_t size = 0;
        if (encodeMultiplayerCombatBegin(update, bytes, sizeof(bytes), size))
            queueReliableCombatPacket(NetworkPacketType::COMBAT_BEGIN,
                                      update.eventSequence, bytes, size);
        setGameMessage("More enemies join combat!");
        return true;
    }
    resetCombatRuntimePreservingExplorationAbility();
    multiplayerCombat->active = true;
    multiplayerCombat->combatID = static_cast<uint16_t>(esp_random());
    if (multiplayerCombat->combatID == 0) multiplayerCombat->combatID = 1;
    multiplayerCombat->nextEventSequence = 2;
    multiplayerCombat->combatantCount = 0;

    {
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        for (uint8_t i = 0; entities != nullptr && i < count; ++i)
        {
            resetUndeadEncounterImmunities(entities[i]);
            clearCombatCorrosion(entities[i].character);
            removeCondition(entities[i].character,
                CONDITION_GIBBERING_RESOLVED);
            removeCondition(entities[i].character,
                CONDITION_ELDRITCH_TERROR_RESOLVED);
            removeCondition(entities[i].character,
                CONDITION_MOUTHER_GROUND_USED);
            removeCondition(entities[i].character,
                CONDITION_CLOAKER_MOAN_USED);
            removeCondition(entities[i].character,
                CONDITION_DEVOURER_CONTROL_USED);
            removeCondition(entities[i].character,
                CONDITION_DEVOURER_ASSAULT_COOLDOWN);
            removeCondition(entities[i].character,
                CONDITION_BEHOLDER_RAY_INDEX);
            removeCondition(entities[i].character,
                CONDITION_BEHOLDER_ANTIMAGIC_FACING);
            removeCondition(entities[i].character,
                CONDITION_ABERRATION_GRABBED);
            removeCondition(entities[i].character,
                CONDITION_DARKMANTLE_SHROUD_USED);
            if(isAbolethImage(entities[i])) {
                markEntityFootprintDirty(entities[i]);
                removeEntity(entities[i]);
            }
            removeCondition(entities[i].character,
                CONDITION_ABOLETH_DOMINATED);
            removeCondition(entities[i].character,
                CONDITION_ABOLETH_DOMINATION_IMMUNE);
            removeCondition(entities[i].character,
                CONDITION_ABOLETH_DOMINATION_COOLDOWN);
            removeCondition(entities[i].character,
                CONDITION_ABOLETH_ILLUSIONS_USED);
        }
    }
    refreshHostParticipantCharacters();
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID) ||
            participantCharacter(playerID).currentHP <= 0 ||
            participantCharacter(playerID).characterState != STATE_ALIVE ||
            multiplayerCombat->combatantCount >= MAX_COMBATANTS) continue;
        MultiplayerCombatSlot& slot = multiplayerCombat->slots[
            multiplayerCombat->combatantCount++];
        slot.initiative.combatant.kind = MultiplayerCombatantKind::PLAYER;
        slot.initiative.combatant.playerID = playerID;
        slot.initiative.combatant.roomID =
            runtime.type == MultiplayerActivityType::FOREST
                ? 0 : runtime.participants[playerID].spawn.roomID;
        const int initiative = rollDie(20) +
            getAbilityModifier(participantCharacter(playerID).abilityScores[1]);
        slot.initiative.initiative = static_cast<int8_t>(initiative);
        participantCharacter(playerID).initiative =
            static_cast<int8_t>(initiative);
        MP_DEBUGF("Combat %u added P%u initiative %d room=%u\n",
                  multiplayerCombat->combatID, playerID, initiative,
                  slot.initiative.combatant.roomID);
    }

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    const uint8_t triggerRoom = getCombatRoomID();
    for (uint8_t index = 0; entities != nullptr && index < entityCount &&
         multiplayerCombat->combatantCount < MAX_COMBATANTS; ++index)
    {
        Entity& entity = entities[index];
        if (!entity.active || entity.type != ENTITY_MONSTER ||
            entity.character.state != STATE_ALIVE ||
            entity.character.health.currentHP <= 0) continue;
        MultiplayerCombatSlot& slot = multiplayerCombat->slots[
            multiplayerCombat->combatantCount++];
        slot.initiative.combatant.kind = MultiplayerCombatantKind::MONSTER;
        slot.initiative.combatant.playerID = INVALID_PLAYER_ID;
        slot.initiative.combatant.roomID = triggerRoom;
        slot.initiative.combatant.entityID = index + 1;
        slot.initialUnawareTurn = !entity.awareOfPlayer;
        if (slot.initialUnawareTurn)
            addCondition(entity.character, CONDITION_FLAT_FOOTED, 0, 0);
        const int initiative = rollDie(20) +
            getAbilityModifier(entity.character.abilities.dexterity);
        slot.initiative.initiative = static_cast<int8_t>(initiative);
        entity.character.initiative = initiative;
        MP_DEBUGF("Combat %u added monster R%u:E%u initiative %d\n",
                  multiplayerCombat->combatID, triggerRoom, index + 1,
                  initiative);
    }
    if (multiplayerCombat->combatantCount < 2 || !hasLivingMultiplayerHostile())
    {
        multiplayerCombat->active = false;
        return false;
    }
    for (uint8_t left = 0; left + 1 < multiplayerCombat->combatantCount; ++left)
        for (uint8_t right = left + 1;
             right < multiplayerCombat->combatantCount; ++right)
            if (multiplayerCombat->slots[right].initiative.initiative >
                multiplayerCombat->slots[left].initiative.initiative)
            {
                MultiplayerCombatSlot swap = multiplayerCombat->slots[left];
                multiplayerCombat->slots[left] = multiplayerCombat->slots[right];
                multiplayerCombat->slots[right] = swap;
            }
    multiplayerCombat->currentTurnIndex = 0;
    resetMultiplayerTurnState(
        multiplayerCombat->slots[multiplayerCombat->currentTurnIndex]);
    combat.active = true;
    combat.phase = COMBAT_TURN;
    combat.combatantCount = 0;
    combat.currentTurnIndex = multiplayerCombat->currentTurnIndex;
    combat.combatRound = 1;
    combat.waitingForPlayer = isLocalPlayersMultiplayerTurn();

    MultiplayerCombatBeginPayload begin{};
    begin.activityID = runtime.activityID;
    begin.combatID = multiplayerCombat->combatID;
    begin.eventSequence = 1;
    begin.combatantCount = multiplayerCombat->combatantCount;
    begin.currentTurnIndex = multiplayerCombat->currentTurnIndex;
    begin.round = 1;
    for (uint8_t index = 0; index < begin.combatantCount; ++index)
        begin.combatants[index] = multiplayerCombat->slots[index].initiative;
    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (!encodeMultiplayerCombatBegin(begin, bytes, sizeof(bytes), size) ||
        !queueReliableCombatPacket(
            NetworkPacketType::COMBAT_BEGIN, begin.eventSequence, bytes, size))
    {
        multiplayerCombat->active = false;
        combat.active = false;
        return false;
    }
    setGameMessage("Combat begins!");
    MP_DEBUGF("Combat %u started in Room %u with %u combatants\n",
              multiplayerCombat->combatID, triggerRoom,
              multiplayerCombat->combatantCount);
    setFullMapRedraw();
    return true;
}

Entity* getVisibleMultiplayerCurrentCombatant()
{
    const MultiplayerCombatantRef* reference = currentCombatRef();
    return reference != nullptr ? resolveVisibleCombatant(*reference) : nullptr;
}

bool isLocalPlayersMultiplayerTurn()
{
    const MultiplayerCombatantRef* reference = currentCombatRef();
    return reference != nullptr &&
           reference->kind == MultiplayerCombatantKind::PLAYER &&
           reference->playerID == runtime.localPlayerID;
}

bool submitMultiplayerCombatRequest(MultiplayerCombatActionRequestPayload request)
{
    if (!isLocalPlayersMultiplayerTurn() || multiplayerCombat->ending ||
        multiplayerCombat->pendingSize != 0)
        return false;
    request.activityID = runtime.activityID;
    request.combatID = multiplayerCombat->combatID;
    request.actionSequence = ++multiplayerCombat->localActionSequence;
    if (multiplayerCombat->localActionSequence == 0)
        request.actionSequence = ++multiplayerCombat->localActionSequence;
    request.actor = *currentCombatRef();
    if (multiplayerSession.isHost())
        return processAuthoritativeCombatAction(runtime.localPlayerID, request);
    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    if (!encodeMultiplayerCombatActionRequest(
            request, bytes, sizeof(bytes), size)) return false;
    multiplayerCombat->pendingPacketType =
        NetworkPacketType::COMBAT_ACTION_REQUEST;
    multiplayerCombat->pendingSize = static_cast<uint16_t>(size);
    multiplayerCombat->retryCount = 0;
    memcpy(multiplayerCombat->pendingBytes, bytes, size);
    multiplayerCombat->lastSendAt = millis();
    return sendToHost(NetworkPacketType::COMBAT_ACTION_REQUEST, bytes, size,
                      NETWORK_FLAG_CONTROL_EVENT);
}

bool requestMultiplayerCombatAttack(
    bool ranged, const Entity* target, int8_t targetX, int8_t targetY,
    bool severHydraHead, bool cauterizeHydraStump)
{
    if (target == nullptr && (targetX < 0 || targetY < 0)) return false;
    MultiplayerCombatActionRequestPayload request{};
    request.action = cauterizeHydraStump
        ? MultiplayerCombatActionType::CAUTERIZE_HYDRA_STUMP
        : severHydraHead
        ? MultiplayerCombatActionType::SEVER_HYDRA_HEAD
        : ranged ? MultiplayerCombatActionType::RANGED_ATTACK
                 : MultiplayerCombatActionType::MELEE_ATTACK;
    if (target != nullptr) request.target = combatRefForEntity(*target);
    request.targetX = targetX;
    request.targetY = targetY;
    request.direction = static_cast<uint8_t>(moveDirection);
    return (target == nullptr ||
            request.target.kind != MultiplayerCombatantKind::NONE) &&
           submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerCombatMove(uint8_t direction)
{
    if (direction >= 8) return false;
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::MOVE;
    request.direction = direction;
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerElevationDescent(bool jump)
{
    if (!isMultiplayerExplorationActive() ||
        runtime.type != MultiplayerActivityType::DUNGEON ||
        static_cast<uint8_t>(moveDirection) >= 8) return false;
    if (isMultiplayerCombatActive()) {
        if (!isLocalPlayersMultiplayerTurn()) return false;
        MultiplayerCombatActionRequestPayload request{};
        request.action = jump ? MultiplayerCombatActionType::JUMP_DOWN
                              : MultiplayerCombatActionType::CLIMB_DOWN;
        request.direction = static_cast<uint8_t>(moveDirection);
        return submitMultiplayerCombatRequest(request);
    }
    const PlayerID local = runtime.localPlayerID;
    const uint16_t sequence = ++runtime.localMovementSequence;
    if (multiplayerSession.isHost()) {
        refreshHostParticipantCharacters();
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        Entity* actor = entities ? getPlayerEntityByOwner(
            entities, count, local) : nullptr;
        if (!actor) return false;
        const DirectionOffset step = directionOffsets[moveDirection];
        const bool attempted = attemptExplicitElevationDescent(*actor,
            dungeon.rooms[dungeon.currentRoom].map,
            actor->x + step.dx, actor->y + step.dy, jump, false);
        if (!attempted) return false;
        checkAuthoritativeRoomCombat(local);
        capturePlayersInLoadedDungeonRoom();
        refreshHostParticipantCharacters();
        runtime.participants[local].lastMoveSequence = sequence;
        runtime.participants[local].hasMoveSequence = true;
        sendAuthoritativePosition(local, sequence, moveDirection);
        return true;
    }
    PlayerMoveRequestPayload request{};
    request.activityID = runtime.activityID;
    request.direction = static_cast<uint8_t>(moveDirection) +
        static_cast<uint8_t>(jump ? 16 : 8);
    request.clientMovementSequence = sequence;
    uint8_t bytes[16]{};
    size_t size = 0;
    return encodePlayerMoveRequest(request, bytes, sizeof(bytes), size) &&
        sendToHost(NetworkPacketType::PLAYER_MOVE_REQUEST, bytes, size,
                   NETWORK_FLAG_NONE);
}

bool requestMultiplayerFlightAction(uint8_t action)
{
    if (!isMultiplayerExplorationActive() ||
        runtime.type != MultiplayerActivityType::DUNGEON || action > 2)
        return false;
    if (isMultiplayerCombatActive()) {
        if (!isLocalPlayersMultiplayerTurn()) return false;
        MultiplayerCombatActionRequestPayload request{};
        constexpr MultiplayerCombatActionType actions[] = {
            MultiplayerCombatActionType::FLY_ASCEND,
            MultiplayerCombatActionType::FLY_DESCEND,
            MultiplayerCombatActionType::FLY_LAND
        };
        request.action = actions[action];
        return submitMultiplayerCombatRequest(request);
    }
    const PlayerID local = runtime.localPlayerID;
    const uint16_t sequence = ++runtime.localMovementSequence;
    if (multiplayerSession.isHost()) {
        Entity* actor = getActiveMapPlayer();
        if (!actor || !(action == 2 ? landFlyingEntity(*actor, false) :
            changeFlightAltitude(*actor, action == 0 ? 1 : -1, false)))
            return false;
        capturePlayersInLoadedDungeonRoom();
        refreshHostParticipantCharacters();
        sendAuthoritativePosition(local, sequence, moveDirection);
        return true;
    }
    PlayerMoveRequestPayload request{};
    request.activityID = runtime.activityID;
    request.direction = static_cast<uint8_t>((action + 3) * 8);
    request.clientMovementSequence = sequence;
    uint8_t bytes[16]{};
    size_t size = 0;
    return encodePlayerMoveRequest(request, bytes, sizeof(bytes), size) &&
        sendToHost(NetworkPacketType::PLAYER_MOVE_REQUEST, bytes, size,
                   NETWORK_FLAG_NONE);
}

bool requestMultiplayerDoubleMove()
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::DOUBLE_MOVE;
    request.direction = static_cast<uint8_t>(moveDirection);
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerEscapeGrab()
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::ESCAPE_GRAB;
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerDismissIllusions()
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::DISMISS_ILLUSIONS;
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerCombatSearch(int8_t x, int8_t y)
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::SEARCH;
    request.targetX = x;
    request.targetY = y;
    request.direction = static_cast<uint8_t>(moveDirection);
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerCombatDisable(int8_t x, int8_t y)
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::DISABLE_DEVICE;
    request.targetX = x;
    request.targetY = y;
    request.direction = static_cast<uint8_t>(moveDirection);
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerCombatAbility(
    uint16_t abilityID,
    const Entity* target,
    int8_t targetX,
    int8_t targetY,
    uint8_t direction,
    uint8_t damageType,
    uint8_t flags)
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::CAST_ABILITY;
    if (target != nullptr) request.target = combatRefForEntity(*target);
    request.abilityID = abilityID;
    request.targetX = targetX;
    request.targetY = targetY;
    request.direction = direction;
    request.damageType = damageType;
    request.flags = flags;
    return submitMultiplayerCombatRequest(request);
}

bool canAuthoritativelyChangeMultiplayerRoom()
{
    return !isMultiplayerExplorationActive() || multiplayerSession.isHost();
}

bool requestMultiplayerExplorationAbility(
    uint16_t abilityID,
    const Entity* target,
    int8_t targetX,
    int8_t targetY,
    uint8_t direction,
    uint8_t damageType)
{
    if (!isMultiplayerExplorationActive() ||
        isMultiplayerCombatActive() ||
        !isLocalActivityParticipant() || direction >= 8 || abilityID == 0 ||
        multiplayerCombat == nullptr ||
        multiplayerCombat->explorationAbility.pendingSize != 0)
    {
        return false;
    }
    ExplorationAbilityCommandPayload command{};
    command.activityID = runtime.activityID;
    ExplorationAbilityNetworkState& state =
        multiplayerCombat->explorationAbility;
    command.actionSequence = ++state.localSequence;
    if (command.actionSequence == 0)
        command.actionSequence = ++state.localSequence;
    if (target != nullptr) command.target = combatRefForEntity(*target);
    command.abilityID = abilityID;
    command.targetX = targetX;
    command.targetY = targetY;
    command.direction = direction;
    command.damageType = damageType;

    if (multiplayerSession.isHost())
    {
        state.hasSequenceMask |= playerBit(HOST_PLAYER_ID);
        state.resultReadyMask &=
            static_cast<uint8_t>(~playerBit(HOST_PLAYER_ID));
        state.lastSequence[HOST_PLAYER_ID] = command.actionSequence;
        resolveAuthoritativeExplorationAbility(HOST_PLAYER_ID, command);
        return true;
    }

    size_t size = 0;
    if (!encodeExplorationAbilityCommand(
            command, state.pendingBytes,
            sizeof(state.pendingBytes), size)) return false;
    state.pendingSequence = command.actionSequence;
    state.pendingSize = static_cast<uint8_t>(size);
    state.retryCount = 0;
    state.lastCommandAt = millis();
    if (!sendToHost(NetworkPacketType::EXPLORATION_ABILITY_COMMAND,
                    state.pendingBytes, size,
                    NETWORK_FLAG_CONTROL_EVENT))
    {
        state.pendingSize = 0;
        return false;
    }
    return true;
}

bool requestMultiplayerTerrainGear(uint8_t action, int8_t x, int8_t y)
{
    if (action >= static_cast<uint8_t>(TerrainGearAction::Count) ||
        getMultiplayerActivityType() != MultiplayerActivityType::DUNGEON)
        return false;
    const uint8_t roomID = getMultiplayerPlayerRoom(multiplayerSession.getLocalPlayerID());
    if (!isMultiplayerCombatActive())
        return requestMultiplayerExplorationAbility(
            TERRAIN_GEAR_COMMAND_BASE + action, nullptr, x, y,
            static_cast<uint8_t>(moveDirection), roomID);
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::TERRAIN_GEAR;
    request.abilityID = TERRAIN_GEAR_COMMAND_BASE + action;
    request.targetX = x;
    request.targetY = y;
    request.damageType = roomID;
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerExplorationSearch(int8_t x, int8_t y)
{
    const uint8_t roomID = getMultiplayerActivityType() ==
        MultiplayerActivityType::FOREST ? 0 :
        getMultiplayerPlayerRoom(multiplayerSession.getLocalPlayerID());
    return requestMultiplayerExplorationAbility(
        EXPLORATION_SEARCH_ACTION_ID, nullptr, x, y,
        static_cast<uint8_t>(moveDirection), roomID);
}

bool requestMultiplayerExplorationDisable(int8_t x, int8_t y)
{
    const uint8_t roomID = getMultiplayerActivityType() ==
        MultiplayerActivityType::FOREST ? 0 :
        getMultiplayerPlayerRoom(multiplayerSession.getLocalPlayerID());
    return requestMultiplayerExplorationAbility(
        EXPLORATION_DISABLE_ACTION_ID, nullptr, x, y,
        static_cast<uint8_t>(moveDirection), roomID);
}

void synchronizeCurrentMultiplayerDungeonRoom()
{
    if (!multiplayerSession.isHost() ||
        !isMultiplayerExplorationActive() ||
        runtime.type != MultiplayerActivityType::DUNGEON)
    {
        return;
    }
    const uint8_t roomID = getCurrentRoomID();
    if (roomID >= NETWORK_MAX_DUNGEON_ROOMS)
        return;
    if (++runtime.roomRevisions[roomID] == 0)
        runtime.roomRevisions[roomID] = 1;
    capturePlayersInLoadedDungeonRoom();
    scheduleRoomRefreshForClients(roomID);
}

bool requestMultiplayerCombatEndTurn()
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::END_TURN;
    request.direction = static_cast<uint8_t>(moveDirection);
    return submitMultiplayerCombatRequest(request);
}

bool requestMultiplayerFullDefense()
{
    MultiplayerCombatActionRequestPayload request{};
    request.action = MultiplayerCombatActionType::FULL_DEFENSE;
    request.direction = static_cast<uint8_t>(moveDirection);
    return submitMultiplayerCombatRequest(request);
}

bool isCurrentMultiplayerCombatant(const Entity& entity)
{
    const MultiplayerCombatantRef* current = currentCombatRef();
    return current != nullptr && combatRefsEqual(*current, combatRefForEntity(entity));
}

bool isMultiplayerCombatParticipant(const Entity& entity)
{
    return isMultiplayerCombatActive() &&
           findCombatSlot(combatRefForEntity(entity)) >= 0;
}

void updateMultiplayerCombat(uint32_t now)
{
    if (multiplayerCombat == nullptr || !multiplayerCombat->active) return;
    if (multiplayerSession.isHost())
    {
        const MultiplayerCombatantRef* activeActor = currentCombatRef();
        if (activeActor != nullptr &&
            activeActor->kind == MultiplayerCombatantKind::MONSTER &&
            (!multiplayerCombat->enemyTurnWatchdog.armed ||
             multiplayerCombat->watchdogTurnIndex !=
                 multiplayerCombat->currentTurnIndex ||
             multiplayerCombat->watchdogRound != multiplayerCombat->round))
        {
            multiplayerCombat->watchdogTurnIndex =
                multiplayerCombat->currentTurnIndex;
            multiplayerCombat->watchdogRound = multiplayerCombat->round;
            multiplayerCombat->enemyTurnWatchdog.reset(now);
        }
    }
    if (multiplayerSession.isClient() &&
        multiplayerCombat->pendingPacketType ==
            NetworkPacketType::COMBAT_ACTION_REQUEST &&
        multiplayerCombat->pendingSize != 0)
    {
        if (elapsed(now, multiplayerCombat->lastSendAt,
                    RELIABLE_ACK_TIMEOUT_MS))
        {
            if (multiplayerCombat->retryCount < RELIABLE_RETRY_LIMIT)
            {
                ++multiplayerCombat->retryCount;
                sendToHost(NetworkPacketType::COMBAT_ACTION_REQUEST,
                           multiplayerCombat->pendingBytes,
                           multiplayerCombat->pendingSize,
                           NETWORK_FLAG_CONTROL_EVENT);
                multiplayerCombat->lastSendAt = now;
            }
            else
            {
                multiplayerCombat->pendingSize = 0;
                multiplayerCombat->retryCount = 0;
                setGameMessage("Combat action was not accepted.");
            }
        }
        return;
    }
    if (multiplayerSession.isHost() && multiplayerCombat->pendingSize != 0)
    {
        if (elapsed(now, multiplayerCombat->lastSendAt, RELIABLE_ACK_TIMEOUT_MS))
        {
            if (multiplayerCombat->retryCount < RELIABLE_RETRY_LIMIT)
            {
                ++multiplayerCombat->retryCount;
                sendPendingCombatPacket();
            }
            else
            {
                MP_DEBUGF("Combat event %u timed out mask=%02X\n",
                          multiplayerCombat->pendingEventSequence,
                          multiplayerCombat->pendingPlayerMask);
                multiplayerCombat->pendingPlayerMask = 0;
                multiplayerCombat->pendingSize = 0;
            }
        }
        return;
    }
    if (multiplayerCombat->ending)
    {
        clearMultiplayerCombatTurnStates();
        clearMultiplayerAnkhegPuddles();
        clearCombatMapEffects();
        resetCombatRuntimePreservingExplorationAbility();
        combat = Combat{};
        setFullMapRedraw();
        return;
    }
    if (!multiplayerSession.isHost()) return;
    if (multiplayerCombat->pendingReinforcementRoom != NETWORK_NO_ROOM) {
        const uint8_t roomID = multiplayerCombat->pendingReinforcementRoom;
        multiplayerCombat->pendingReinforcementRoom = NETWORK_NO_ROOM;
        const uint8_t hostRoom = runtime.currentRoom;
        if (runtime.type == MultiplayerActivityType::DUNGEON &&
            activateAuthoritativeDungeonRoom(roomID, ENTRY_START)) {
            startMultiplayerCombatFromCurrentRoom();
            if (roomID != hostRoom) restoreHostDungeonRoom();
        }
        return;
    }
    if (multiplayerCombat->openingAbilityPending)
    {
        const PlayerID sender = multiplayerCombat->openingAbilitySender;
        const uint16_t sequence =
            multiplayerCombat->openingAbilitySequence;
        const MultiplayerCombatActionRequestPayload request =
            multiplayerCombat->openingAbilityRequest;
        multiplayerCombat->openingAbilityPending = false;
        AbilityResult outcome = ABILITY_RESULT_INVALID_TARGET;
        resolveMultiplayerAbility(request, &outcome, true);
        completeExplorationAbility(sender, sequence, outcome);
        return;
    }
    const MultiplayerCombatantRef* current = currentCombatRef();
    if (current != nullptr && !multiplayerCombatantAlive(*current))
    {
        const MultiplayerCombatantRef skipped = *current;
        const bool currentRemoved = pruneDefeatedMultiplayerCombatants();
        if (!hasLivingMultiplayerHostile())
        {
            multiplayerCombat->ending = true;
            emitCombatEvent(NetworkPacketType::COMBAT_END,
                MultiplayerCombatEventType::COMBAT_ENDED,
                skipped, MultiplayerCombatantRef{}, "Combat ends.");
            return;
        }
        if (!hasLivingMultiplayerPlayer())
        {
            multiplayerCombat->ending = true;
            emitCombatEvent(NetworkPacketType::COMBAT_END,
                MultiplayerCombatEventType::COMBAT_ENDED,
                skipped, MultiplayerCombatantRef{}, "Party defeated.");
            return;
        }
        if (currentRemoved && multiplayerCombat->combatantCount > 0)
            resetMultiplayerTurnState(multiplayerCombat->slots[
                multiplayerCombat->currentTurnIndex]);
        else
            advanceMultiplayerTurn();
        emitCombatEvent(NetworkPacketType::COMBAT_TURN,
            MultiplayerCombatEventType::TURN_ADVANCE,
            skipped, MultiplayerCombatantRef{}, "Turn skipped.");
        return;
    }
    if (current != nullptr && current->kind == MultiplayerCombatantKind::PLAYER) {
        MultiplayerCombatSlot& slot = multiplayerCombat->slots[
            multiplayerCombat->currentTurnIndex];
        if (!slot.supernaturalProcessed) {
            if (!prepareCombatantRoom(*current)) return;
            Entity* actor = resolveVisibleCombatant(*current);
            if (actor != nullptr) {
                slot.supernaturalProcessed = true;
                tickMultiplayerFlight(*actor);
                dropIncapacitatedFlight(*actor);
                getValidGrabber(*actor);
                uint8_t auraCount = 0;
                Entity* auraEntities = getActiveMapEntities(auraCount);
                for (uint8_t i = 0; auraEntities != nullptr &&
                     i < auraCount; ++i)
                    if (auraEntities[i].monsterID ==
                        MONSTER_ELDRITCH_HORROR)
                        resolveEldritchTerror(auraEntities[i],*actor,
                            i,rollDie(20));
                for (uint8_t i = 0; auraEntities != nullptr &&
                     i < auraCount; ++i)
                    if (auraEntities[i].monsterID ==
                            MONSTER_GIBBERING_MOUTHER ||
                        auraEntities[i].monsterID ==
                            MONSTER_ELDRITCH_HORROR)
                        resolveGibbering(auraEntities[i], *actor,
                            i, rollDie(20));
                const bool wasPetrified = hasCondition(actor->character,
                    CONDITION_PARTIAL_PETRIFICATION) ||
                    hasCondition(actor->character,
                        CONDITION_FULL_PETRIFICATION);
                const bool prevented =
                    advanceSupernaturalConditionsAtTurnStart(actor->character);
                const bool stoneRecovered = wasPetrified &&
                    !hasCondition(actor->character,
                        CONDITION_PARTIAL_PETRIFICATION) &&
                    !hasCondition(actor->character,
                        CONDITION_FULL_PETRIFICATION);
                if (stoneRecovered) {
                    playAbilityProjectile(ANIM_STONE_CRACK, DAMAGE_NONE,
                        actor->x, actor->y, actor->x, actor->y);
                    markEntityFootprintDirty(*actor);
                    synchronizeCurrentMultiplayerDungeonRoom();
                    publishSharedGameplayMessage(
                        "Petrification crumbles away.",
                        SharedMessageCategory::COMBAT);
                }
                const bool dominated = resolveAbolethDominatedTurn(*actor);
                if (dominated) {
                    slot.moveActionUsed=true;
                    slot.standardActionUsed=true;
                    slot.movementRemaining=0;
                }
                copyCharacterToNetwork(current->playerID, actor->character,
                    participantCharacter(current->playerID));
                const MultiplayerCombatantRef skipped = *current;
                saveCombatRoomAndRestoreHost(current->roomID);
                if (prevented || dominated) {
                    advanceMultiplayerTurn();
                    emitCombatEvent(NetworkPacketType::COMBAT_TURN,
                        MultiplayerCombatEventType::TURN_ADVANCE,
                        skipped, MultiplayerCombatantRef{},
                        dominated ? "Aboleth domination controls a turn." :
                            "Player loses a turn to a condition.");
                    return;
                }
            }
        }
        return;
    }
    if (current == nullptr || current->kind != MultiplayerCombatantKind::MONSTER)
        return;
    MultiplayerCombatSlot& currentSlot = multiplayerCombat->slots[
        multiplayerCombat->currentTurnIndex];
    if (!multiplayerCombat->enemyTurnWatchdog.armed ||
        multiplayerCombat->watchdogTurnIndex !=
            multiplayerCombat->currentTurnIndex ||
        multiplayerCombat->watchdogRound != multiplayerCombat->round)
    {
        multiplayerCombat->watchdogTurnIndex =
            multiplayerCombat->currentTurnIndex;
        multiplayerCombat->watchdogRound = multiplayerCombat->round;
        multiplayerCombat->enemyTurnWatchdog.reset(now);
    }
    if (multiplayerCombat->enemyTurnWatchdog.expired(now))
    {
        Entity* timedOut = resolveVisibleCombatant(*current);
        std::fprintf(stderr,
            "enemy_turn_timeout multiplayer name=%s monster=%u entity=%u "
            "room=%u ai_state=%u aware=%u reason=%s round=%u\n",
            combatantDisplayName(*current, timedOut),
            timedOut ? static_cast<unsigned>(timedOut->monsterID) : 0U,
            static_cast<unsigned>(current->entityID),
            static_cast<unsigned>(current->roomID),
            timedOut ? static_cast<unsigned>(timedOut->turn.monsterState) : 0U,
            timedOut && timedOut->awareOfPlayer ? 1U : 0U,
            multiplayerCombat->enemyTurnWatchdog.hardLimitReached(now)
                ? "hard_limit" : "inactivity",
            static_cast<unsigned>(multiplayerCombat->round));
        const MultiplayerCombatantRef actor = *current;
        currentSlot.moveActionUsed = true;
        currentSlot.standardActionUsed = true;
        currentSlot.movementRemaining = 0;
        advanceMultiplayerTurn();
        emitCombatEvent(NetworkPacketType::COMBAT_TURN,
            MultiplayerCombatEventType::TURN_ADVANCE,
            actor, MultiplayerCombatantRef{}, "Monster turn timed out.");
        return;
    }
    const bool moveOnlyTurn = currentSlot.standardActionUsed;
    if (!prepareCombatantRoom(*current)) return;
    Entity* monster = resolveVisibleCombatant(*current);
    if (monster != nullptr && !currentSlot.supernaturalProcessed) {
        currentSlot.supernaturalProcessed = true;
        tickMultiplayerFlight(*monster);
        dropIncapacitatedFlight(*monster);
        if (monster->monsterID == MONSTER_BASILISK) {
            Condition* cooldown = getCondition(monster->character,
                CONDITION_BASILISK_GAZE_COOLDOWN);
            if (cooldown && cooldown->roundsRemaining > 0 &&
                --cooldown->roundsRemaining == 0)
                removeCondition(monster->character,
                    CONDITION_BASILISK_GAZE_COOLDOWN);
        }
        if (monster->monsterID == MONSTER_PHASE_SPIDER) {
            Condition* cooldown = getCondition(monster->character,
                CONDITION_PHASE_SHIFT_COOLDOWN);
            if (cooldown && cooldown->roundsRemaining > 0 &&
                --cooldown->roundsRemaining == 0)
                removeCondition(monster->character,
                    CONDITION_PHASE_SHIFT_COOLDOWN);
        }
        if (monster->monsterID == MONSTER_BULETTE) {
            Condition* cooldown = getCondition(monster->character,
                CONDITION_BULETTE_LEAP_COOLDOWN);
            if (cooldown && cooldown->roundsRemaining > 0 &&
                --cooldown->roundsRemaining == 0)
                removeCondition(monster->character,
                    CONDITION_BULETTE_LEAP_COOLDOWN);
            removeCondition(monster->character,
                CONDITION_BULETTE_CHARGING);
        }
        if (monster->monsterID == MONSTER_MANTICORE) {
            Condition* cooldown = getCondition(monster->character,
                CONDITION_MANTICORE_VOLLEY_COOLDOWN);
            if (cooldown && cooldown->roundsRemaining > 0 &&
                --cooldown->roundsRemaining == 0)
                removeCondition(monster->character,
                    CONDITION_MANTICORE_VOLLEY_COOLDOWN);
        }
        if (monster->monsterID == MONSTER_TARRASQUE) {
            const int healed = beginTarrasqueTurn(*monster);
            if (healed > 0)
                publishSharedGameplayMessage(
                    "Tarrasque regenerates 40 HP.",
                    SharedMessageCategory::COMBAT);
            Condition* rush = getCondition(monster->character,
                CONDITION_TARRASQUE_RUSH_COOLDOWN);
            if (rush && rush->roundsRemaining > 0 &&
                --rush->roundsRemaining == 0)
                removeCondition(monster->character,
                    CONDITION_TARRASQUE_RUSH_COOLDOWN);
            Condition* leap = getCondition(monster->character,
                CONDITION_BULETTE_LEAP_COOLDOWN);
            if (leap && leap->roundsRemaining > 0 &&
                --leap->roundsRemaining == 0)
                removeCondition(monster->character,
                    CONDITION_BULETTE_LEAP_COOLDOWN);
        }
        if (monster->monsterID == MONSTER_DRIDER) {
            Condition* cooldown=getCondition(monster->character,
                CONDITION_DRIDER_WEB_COOLDOWN);
            if (cooldown && cooldown->roundsRemaining>0 &&
                --cooldown->roundsRemaining==0)
                removeCondition(monster->character,
                    CONDITION_DRIDER_WEB_COOLDOWN);
        }
        if (monster->monsterID == MONSTER_CHIMERA ||
            monster->monsterID == MONSTER_GORGON) {
            const ConditionType type = monster->monsterID == MONSTER_CHIMERA
                ? CONDITION_CHIMERA_BREATH_COOLDOWN
                : CONDITION_GORGON_BREATH_COOLDOWN;
            Condition* cooldown = getCondition(monster->character, type);
            if (cooldown && cooldown->roundsRemaining > 0 &&
                --cooldown->roundsRemaining == 0)
                removeCondition(monster->character, type);
        }
        if (monster->monsterID==MONSTER_ABOLETH ||
            monster->monsterID==MONSTER_ANCIENT_ABOLETH)
            ageAbolethIllusions(*monster);
        if (monster->monsterID==MONSTER_ABOLETH ||
            monster->monsterID==MONSTER_ANCIENT_ABOLETH) {
            Condition* cooldown=getCondition(monster->character,
                CONDITION_ABOLETH_DOMINATION_COOLDOWN);
            if (cooldown && cooldown->roundsRemaining>0 &&
                --cooldown->roundsRemaining==0)
                removeCondition(monster->character,
                    CONDITION_ABOLETH_DOMINATION_COOLDOWN);
        }
        if (monster->monsterID==MONSTER_ANCIENT_ABOLETH ||
            monster->monsterID==MONSTER_ELDRITCH_HORROR) {
            Condition* cooldown=getCondition(monster->character,
                CONDITION_DEVOURER_ASSAULT_COOLDOWN);
            if(cooldown && cooldown->roundsRemaining>0 &&
               --cooldown->roundsRemaining==0)
                removeCondition(monster->character,
                    CONDITION_DEVOURER_ASSAULT_COOLDOWN);
        }
        const Condition* previousFacing = getCondition(monster->character,
            CONDITION_BEHOLDER_ANTIMAGIC_FACING);
        const int oldFacing = previousFacing ? previousFacing->value : -1;
        faceBeholderAntimagic(*monster);
        const Condition* currentFacing = getCondition(monster->character,
            CONDITION_BEHOLDER_ANTIMAGIC_FACING);
        if (currentFacing && currentFacing->value != oldFacing &&
            runtime.type == MultiplayerActivityType::DUNGEON &&
            current->roomID < NETWORK_MAX_DUNGEON_ROOMS) {
            uint16_t& revision = runtime.roomRevisions[current->roomID];
            if (++revision == 0) revision = 1;
            capturePlayersInLoadedDungeonRoom();
            scheduleRoomRefreshForClients(current->roomID);
        }
        const int constriction = applyAberrationConstriction(*monster);
        if (constriction > 0)
            publishSharedGameplayMessage(
                "A grabbed victim takes constriction damage.");
        if (constriction > 0) {
            uint8_t count = 0;
            Entity* entities = getActiveMapEntities(count);
            for (uint8_t i = 0; entities != nullptr && i < count; ++i)
                if (entities[i].active &&
                    entities[i].character.state == STATE_ALIVE &&
                    entities[i].character.health.currentHP <= 0) {
                    entities[i].character.health.currentHP = 0;
                    entities[i].character.state = entities[i].type ==
                        ENTITY_PLAYER ? STATE_UNCONSCIOUS : STATE_DEAD;
                }
            for (PlayerID id = 0; id < MAX_MULTIPLAYER_PLAYERS; ++id) {
                Entity* player = entities ?
                    getPlayerEntityByOwner(entities, count, id) : nullptr;
                if (player)
                    copyCharacterToNetwork(id, player->character,
                        participantCharacter(id));
            }
        }
        const bool suppressed = hasCondition(monster->character,
            CONDITION_VAMPIRE_HEAL_SUPPRESSED);
        const int healed = beginVampireTurn(*monster);
        const HydraTurnResult hydraTurn = beginHydraTurn(*monster);
        const int horrorHealed=beginEldritchHorrorTurn(*monster);
        if (healed > 0)
            publishSharedGameplayMessage("Vampire fast healing restores HP.");
        else if (suppressed && monster->monsterID==MONSTER_VAMPIRE)
            publishSharedGameplayMessage("Positive energy suppresses Vampire healing.");
        if(horrorHealed>0)
            publishSharedGameplayMessage("Eldritch Horror regenerates HP.");
        else if(suppressed && monster->monsterID==MONSTER_ELDRITCH_HORROR)
            publishSharedGameplayMessage("Fire or acid suppresses Horror healing.");
        if (hydraTurn.healing > 0)
            publishSharedGameplayMessage("Hydra fast healing restores HP.");
        else if (hydraTurn.healingSuppressed)
            publishSharedGameplayMessage("Fire or acid suppresses Hydra healing.");
        if (hydraTurn.newHeads > 0)
        {
            publishSharedGameplayMessage("Hydra regrows two heads!");
            playAbilityProjectile(ANIM_HYDRA_REGROW,DAMAGE_NONE,
                monster->x,monster->y,monster->x,monster->y);
            markEntityFootprintDirty(*monster);
            scheduleRoomRefreshForClients(current->roomID);
        }
    }
    if (monster != nullptr && monster->monsterID == MONSTER_HYDRA &&
        hydraLivingHeads(*monster) == 0) {
        const MultiplayerCombatantRef actor = *current;
        saveCombatRoomAndRestoreHost(actor.roomID);
        advanceMultiplayerTurn();
        emitCombatEvent(NetworkPacketType::COMBAT_TURN,
            MultiplayerCombatEventType::TURN_ADVANCE,actor,
            MultiplayerCombatantRef{},"Hydra has no heads to bite.");
        return;
    }
    Entity* target = nullptr;
    MultiplayerCombatantRef targetRef{};
    int bestDistance = 1000;
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        if (!isParticipant(playerID) ||
            (runtime.type == MultiplayerActivityType::DUNGEON &&
             runtime.participants[playerID].spawn.roomID != current->roomID) ||
            participantCharacter(playerID).currentHP <= 0) continue;
        uint8_t activeCount = 0;
        Entity* activeEntities = getActiveMapEntities(activeCount);
        Entity* candidate = activeEntities != nullptr
            ? getPlayerEntityByOwner(activeEntities, activeCount, playerID)
            : nullptr;
        if (candidate == nullptr || monster == nullptr) continue;
        const int distance = abs(static_cast<int>(candidate->x) - monster->x) +
                             abs(static_cast<int>(candidate->y) - monster->y);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            target = candidate;
            targetRef = combatRefForEntity(*candidate);
        }
    }
    if (monster != nullptr && monster->monsterID == MONSTER_TARRASQUE) {
        uint8_t entityCount = 0;
        Entity* entities = getActiveMapEntities(entityCount);
        uint8_t sourceSlot = entityCount;
        for (uint8_t i = 0; entities && i < entityCount; ++i)
            if (&entities[i] == monster) sourceSlot = i;
        for (uint8_t i = 0; entities && sourceSlot < entityCount &&
            i < entityCount; ++i) {
            Entity& victim = entities[i];
            if (victim.type != ENTITY_PLAYER || !victim.active ||
                victim.character.state != STATE_ALIVE) continue;
            const bool frightened = resolveTarrasquePresence(*monster,
                victim,sourceSlot,rollDie(20));
            if (frightened)
                publishSharedGameplayMessage(
                    "Tarrasque's frightful presence causes fear!",
                    SharedMessageCategory::COMBAT);
            copyCharacterToNetwork(victim.ownerPlayerID,
                victim.character,participantCharacter(victim.ownerPlayerID));
        }
    }
    MultiplayerCombatActionRequestPayload request{};
    request.actor = *current;
    request.target = targetRef;
    request.direction = 0;
    bool resolved = false;
    if (target != nullptr && monster != nullptr &&
        !monster->awareOfPlayer &&
        !tryMonsterDetectPlayer(*monster, *target))
    {
        target = nullptr;
    }
    if (target && monster && !moveOnlyTurn &&
        !currentSlot.standardActionUsed && prefersBullRush(*monster, *target)) {
        auto rush = request;
        rush.action = MultiplayerCombatActionType::CAST_ABILITY;
        rush.abilityID = ABILITY_BULL_RUSH;
        if (resolveMultiplayerAbility(rush)) return;
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        monster->monsterID == MONSTER_RUST_MONSTER) {
        EquipmentSlot affected = NUM_EQUIPMENT_SLOTS;
        const CorrosionResult rust = tryRustAntennae(*monster, *target,
            rollDie(20), rollDie(20), &affected);
        if (rust != CORROSION_UNAVAILABLE) {
            currentSlot.standardActionUsed = true;
            if (targetRef.kind == MultiplayerCombatantKind::PLAYER)
                copyCharacterToNetwork(targetRef.playerID,
                    target->character, participantCharacter(targetRef.playerID));
            const MultiplayerCombatantRef actor = *current;
            const char* itemName = affected == SLOT_ARMOR ? "armor" :
                affected == SLOT_SHIELD ? "shield" : "weapon";
            char message[SHARED_MESSAGE_TEXT_SIZE];
            snprintf(message, sizeof(message),
                rust == CORROSION_APPLIED
                    ? "Rust Monster corrodes %s (-1)!" :
                  rust == CORROSION_RESISTED
                    ? "%s resists corrosion!" :
                      "Rust antennae miss %s!", itemName);
            saveCombatRoomAndRestoreHost(actor.roomID);
            advanceMultiplayerTurn();
            emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,
                actor, targetRef, message, true);
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        monster->monsterID == MONSTER_BASILISK) {
        const BasiliskGazeResult gaze = tryBasiliskGaze(*monster, *target,
            rollDie(20));
        if (gaze.attempted) {
            currentSlot.standardActionUsed = true;
            if (targetRef.kind == MultiplayerCombatantKind::PLAYER)
                copyCharacterToNetwork(targetRef.playerID,
                    target->character, participantCharacter(targetRef.playerID));
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            advanceMultiplayerTurn();
            emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,
                actor, targetRef,
                gaze.full ? "Basilisk gaze petrifies its target!" :
                gaze.partial ? "Basilisk gaze starts turning its target to stone!" :
                "The target resists the Basilisk's gaze.", true);
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        monster->monsterID == MONSTER_ANKHEG) {
        const AnkhegSprayResult spray = tryAnkhegAcidSpray(
            *monster, *target, rollDie(20),
            rollClassicVariantDamage(*monster, 2, 6));
        if (spray.attempted) {
            currentSlot.standardActionUsed = true;
            if (spray.damage > 0) triggerEntityHitPose(*target);
            if (targetRef.kind == MultiplayerCombatantKind::PLAYER) {
                if (target->character.health.currentHP <= 0) {
                    target->character.health.currentHP = 0;
                    target->character.state = STATE_UNCONSCIOUS;
                }
                copyCharacterToNetwork(targetRef.playerID,
                    target->character, participantCharacter(targetRef.playerID));
            }
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            const bool removed = pruneDefeatedMultiplayerCombatants();
            char message[SHARED_MESSAGE_TEXT_SIZE];
            if (!spray.hit)
                snprintf(message, sizeof(message),
                    "Ankheg's acid spray misses!");
            else
                snprintf(message, sizeof(message),
                    "Ankheg sprays acid for %d damage%s",
                    spray.damage,
                    spray.puddleCreated ? "; acid puddle remains!" : "!");
            if (!hasLivingMultiplayerHostile() ||
                !hasLivingMultiplayerPlayer()) {
                multiplayerCombat->ending = true;
                emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED,
                    actor, targetRef, "Combat ends.", true);
            } else {
                if (removed && multiplayerCombat->combatantCount > 0)
                    resetMultiplayerTurnState(multiplayerCombat->slots[
                        multiplayerCombat->currentTurnIndex]);
                else advanceMultiplayerTurn();
                emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                    MultiplayerCombatEventType::ACTION_RESULT,
                    actor, targetRef, message, true);
            }
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        monster->monsterID == MONSTER_GIBBERING_MOUTHER) {
        bool ground = getEntityGridDistance(*monster, *target) <= 2 &&
            tryMoutherGround(*monster);
        int acid = -1;
        if (!ground)
            acid = tryMoutherAcidSpit(*monster, *target,
                rollDie(20), rollDie(6));
        if (ground || acid >= 0) {
            currentSlot.standardActionUsed = true;
            if (acid >= 0 && targetRef.kind ==
                MultiplayerCombatantKind::PLAYER)
            {
                if (target->character.health.currentHP <= 0) {
                    target->character.health.currentHP = 0;
                    target->character.state = STATE_UNCONSCIOUS;
                }
                copyCharacterToNetwork(targetRef.playerID,
                    target->character, participantCharacter(targetRef.playerID));
            }
            if (acid > 0) {
                WeaponEnergyResult effect{};
                effect.acidDamage = acid;
                playWeaponEnergyVisual(effect, target->x, target->y);
                triggerEntityHitPose(*target);
            }
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            const bool removed = pruneDefeatedMultiplayerCombatants();
            char message[SHARED_MESSAGE_TEXT_SIZE];
            if (ground) snprintf(message, sizeof(message),
                "Mouther churns the ground!");
            else if (acid > 0) snprintf(message, sizeof(message),
                "Mouther spits acid for %d damage!", acid);
            else snprintf(message, sizeof(message),
                "Mouther's acid spit misses.");
            if (!hasLivingMultiplayerHostile() ||
                !hasLivingMultiplayerPlayer()) {
                multiplayerCombat->ending = true;
                emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED,
                    actor, targetRef, "Combat ends.", true);
            } else {
                if (removed && multiplayerCombat->combatantCount > 0)
                    resetMultiplayerTurnState(multiplayerCombat->slots[
                        multiplayerCombat->currentTurnIndex]);
                else advanceMultiplayerTurn();
                emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                    MultiplayerCombatEventType::ACTION_RESULT,
                    actor, targetRef, message, true);
            }
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        (monster->monsterID == MONSTER_ABOLETH ||
         monster->monsterID == MONSTER_ANCIENT_ABOLETH)) {
        const int images=tryAbolethIllusions(*monster);
        const int dominated=images>0 ? -1 :
            tryAbolethDomination(*monster,*target,rollDie(20));
        if (images>0 || dominated>=0) {
            currentSlot.standardActionUsed=true;
            if (dominated>0 && targetRef.kind==
                MultiplayerCombatantKind::PLAYER)
                copyCharacterToNetwork(targetRef.playerID,
                    target->character,participantCharacter(targetRef.playerID));
            const MultiplayerCombatantRef actor=*current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            advanceMultiplayerTurn();
            emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,actor,targetRef,
                images>0 ? "Aboleth creates illusory doubles!" :
                dominated>0 ? "Aboleth dominates its target!" :
                    "The target resists Aboleth domination.",true);
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        (monster->monsterID == MONSTER_BEHOLDER ||
         monster->monsterID == MONSTER_ELDER_BEHOLDER)) {
        const BeholderRayResult ray=tryBeholderRay(*monster,*target,
            rollDie(20),rollDice(3,6));
        if(ray.cast) {
            currentSlot.standardActionUsed=true;
            if(ray.damage>0) triggerEntityHitPose(*target);
            if(target->character.health.currentHP<=0) {
                target->character.health.currentHP=0;
                target->character.state=target->type==ENTITY_PLAYER
                    ? STATE_UNCONSCIOUS : STATE_DEAD;
            }
            if(targetRef.kind==MultiplayerCombatantKind::PLAYER)
                copyCharacterToNetwork(targetRef.playerID,
                    target->character,
                    participantCharacter(targetRef.playerID));
            char message[SHARED_MESSAGE_TEXT_SIZE];
            formatBeholderRayMessage(ray,message,sizeof(message),
                monster->monster->name);
            const MultiplayerCombatantRef actor=*current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            const bool removed=pruneDefeatedMultiplayerCombatants();
            if(!hasLivingMultiplayerHostile() ||
               !hasLivingMultiplayerPlayer()) {
                multiplayerCombat->ending=true;
                emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED,
                    actor,targetRef,message,true);
            } else {
                if(removed && multiplayerCombat->combatantCount>0)
                    resetMultiplayerTurnState(multiplayerCombat->slots[
                        multiplayerCombat->currentTurnIndex]);
                else advanceMultiplayerTurn();
                emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                    MultiplayerCombatEventType::ACTION_RESULT,
                    actor,targetRef,message,true);
            }
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        (monster->monsterID == MONSTER_INTELLECT_DEVOURER ||
         monster->monsterID == MONSTER_ANCIENT_ABOLETH ||
         monster->monsterID == MONSTER_ELDRITCH_HORROR)) {
        const int assault = tryIntellectMentalAssault(*monster, *target,
            rollDie(20), rollDice(monster->monsterID ==
                MONSTER_ELDRITCH_HORROR ? 6 : monster->monsterID ==
                MONSTER_ANCIENT_ABOLETH ? 5 : 3, 6));
        const int control = assault < 0 && monster->monsterID ==
            MONSTER_INTELLECT_DEVOURER
            ? tryIntellectMindControl(*monster, *target, rollDie(20)) : -1;
        if (assault >= 0 || control >= 0) {
            currentSlot.standardActionUsed = true;
            if (assault > 0) triggerEntityHitPose(*target);
            if (target->character.health.currentHP <= 0) {
                target->character.health.currentHP = 0;
                target->character.state = target->type == ENTITY_PLAYER
                    ? STATE_UNCONSCIOUS : STATE_DEAD;
            }
            if (targetRef.kind == MultiplayerCombatantKind::PLAYER)
                copyCharacterToNetwork(targetRef.playerID,
                    target->character,
                    participantCharacter(targetRef.playerID));
            const bool impaired = hasCondition(target->character,
                CONDITION_MENTAL_IMPAIRMENT);
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            const bool removed = pruneDefeatedMultiplayerCombatants();
            char message[SHARED_MESSAGE_TEXT_SIZE];
            if (assault >= 0)
                snprintf(message, sizeof(message),
                    "Mental Assault deals %d mental damage%s",
                    assault, impaired ? "; target impaired." : ".");
            else snprintf(message, sizeof(message), "%s",
                control > 0 ? "Mind Control confuses the target." :
                    "The target resists Mind Control.");
            if (!hasLivingMultiplayerHostile() ||
                !hasLivingMultiplayerPlayer()) {
                multiplayerCombat->ending = true;
                emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED,
                    actor, targetRef, "Combat ends.", true);
            } else {
                if (removed && multiplayerCombat->combatantCount > 0)
                    resetMultiplayerTurnState(multiplayerCombat->slots[
                        multiplayerCombat->currentTurnIndex]);
                else advanceMultiplayerTurn();
                emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                    MultiplayerCombatEventType::ACTION_RESULT,
                    actor, targetRef, message, true);
            }
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        monster->monsterID == MONSTER_CLOAKER) {
        uint8_t count = 0;
        Entity* actors = getActiveMapEntities(count);
        if (tryCloakerMoan(*monster, actors, count) >= 0) {
            currentSlot.standardActionUsed = true;
            for (PlayerID id = 0; id < MAX_MULTIPLAYER_PLAYERS; ++id) {
                if (!isParticipant(id)) continue;
                Entity* player = getPlayerEntityByOwner(actors, count, id);
                if (player) copyCharacterToNetwork(id, player->character,
                    participantCharacter(id));
            }
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            advanceMultiplayerTurn();
            emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT, actor,
                MultiplayerCombatantRef{},
                "Cloaker emits a terrifying moan!", true);
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        monster->monsterID == MONSTER_DARKMANTLE) {
        uint8_t count = 0;
        Entity* actors = getActiveMapEntities(count);
        if (tryDarkmantleShroud(*monster, actors, count) > 0) {
            currentSlot.standardActionUsed = true;
            for (PlayerID id = 0; id < MAX_MULTIPLAYER_PLAYERS; ++id) {
                if (!isParticipant(id)) continue;
                Entity* player = getPlayerEntityByOwner(actors, count, id);
                if (player != nullptr)
                    copyCharacterToNetwork(id, player->character,
                        participantCharacter(id));
            }
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            advanceMultiplayerTurn();
            emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                MultiplayerCombatEventType::ACTION_RESULT,
                actor, MultiplayerCombatantRef{},
                "Darkmantle releases a blinding shadow!", true);
            return;
        }
    }
    if (target != nullptr && monster != nullptr &&
        hasUndeadFearAura(monster->monsterID))
        prepareCombatantRoom(*current);
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        (monster->monsterID == MONSTER_VAMPIRE ||
         monster->monsterID == MONSTER_MUMMY_LORD ||
         monster->monsterID == MONSTER_DEATH_KNIGHT ||
         monster->monsterID == MONSTER_LICH ||
         monster->monsterID == MONSTER_ANCIENT_LICH)) {
        auto cast = [&](Entity* chosen, AbilityID id) {
            const Ability* spell = getAbility(id);
            if (chosen == nullptr || spell == nullptr ||
                !isAbilitySupported(id) ||
                !monsterHasSpecialAbility(*monster->monster, id) ||
                monster->character.magic.currentMP < spell->mpCost ||
                validateAbility(*monster, chosen, id) !=
                    ABILITY_RESULT_SUCCESS) return false;
            MultiplayerCombatActionRequestPayload spellRequest = request;
            spellRequest.target = combatRefForEntity(*chosen);
            spellRequest.abilityID = id;
            return resolveMultiplayerAbility(spellRequest);
        };
        if (monster->monsterID == MONSTER_VAMPIRE) {
            if ((monster->character.health.currentHP * 2 <
                     monster->character.health.maxHP &&
                 cast(monster, ABILITY_INFLICT_MODERATE_WOUNDS)) ||
                (!hasCondition(target->character, CONDITION_BANE) &&
                 cast(target, ABILITY_BANE)) ||
                (!hasCondition(target->character, CONDITION_ENFEEBLED) &&
                 cast(target, ABILITY_RAY_OF_ENFEEBLEMENT)) ||
                (!hasCondition(target->character, CONDITION_SLOWED) &&
                 cast(target, ABILITY_SLOW)) ||
                cast(target, ABILITY_INFLICT_MODERATE_WOUNDS)) return;
        } else if (monster->monsterID == MONSTER_MUMMY_LORD) {
            uint8_t count = 0;
            Entity* actors = getActiveMapEntities(count);
            Entity* wounded = nullptr;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                Entity& ally = actors[i];
                if (!ally.active || ally.character.team != TEAM_MONSTER ||
                    ally.character.state != STATE_ALIVE ||
                    !isUndeadCreature(ally) ||
                    ally.character.health.currentHP * 2 >=
                        ally.character.health.maxHP) continue;
                if (wounded == nullptr ||
                    ally.character.health.currentHP *
                        wounded->character.health.maxHP <
                    wounded->character.health.currentHP *
                        ally.character.health.maxHP) wounded = &ally;
            }
            if ((wounded != nullptr &&
                 cast(wounded, ABILITY_INFLICT_SERIOUS_WOUNDS)) ||
                (!hasCondition(monster->character, CONDITION_DIVINE_FAVOR) &&
                 cast(monster, ABILITY_DIVINE_FAVOR)) ||
                (!hasCondition(target->character, CONDITION_BANE) &&
                 cast(target, ABILITY_BANE))) return;
            bool allyNearby = false;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i)
                if (actors[i].active && actors[i].character.team == TEAM_MONSTER &&
                    abs(actors[i].x - target->x) <= 1 &&
                    abs(actors[i].y - target->y) <= 1)
                    allyNearby = true;
            const Ability* burst = getAbility(ABILITY_SOUND_BURST);
            if (!allyNearby && burst != nullptr &&
                monster->character.magic.currentMP >= burst->mpCost &&
                validateAbilityAt(*monster,target->x,target->y,
                    ABILITY_SOUND_BURST) == ABILITY_RESULT_SUCCESS) {
                MultiplayerCombatActionRequestPayload spellRequest = request;
                spellRequest.abilityID = ABILITY_SOUND_BURST;
                spellRequest.targetX = target->x;
                spellRequest.targetY = target->y;
                if (resolveMultiplayerAbility(spellRequest)) return;
            }
            if (cast(target, ABILITY_INFLICT_SERIOUS_WOUNDS)) return;
        } else if (monster->monsterID == MONSTER_DEATH_KNIGHT) {
            if ((!hasCondition(monster->character, CONDITION_DIVINE_FAVOR) &&
                 cast(monster, ABILITY_DIVINE_FAVOR)) ||
                (monster->character.health.currentHP * 2 <
                     monster->character.health.maxHP &&
                 cast(monster, ABILITY_INFLICT_SERIOUS_WOUNDS)) ||
                (getCombatDistanceTiles(*monster, *target) > 1 &&
                 !hasCondition(target->character, CONDITION_BANE) &&
                 cast(target, ABILITY_BANE))) return;
            if (getCombatDistanceTiles(*monster,*target) > 1 &&
                validateAbilityAt(*monster,target->x,target->y,
                    ABILITY_SOUND_BURST) == ABILITY_RESULT_SUCCESS) {
                uint8_t count = 0;
                Entity* actors = getActiveMapEntities(count);
                bool allyNearby = false;
                for (uint8_t i = 0; actors != nullptr && i < count; ++i)
                    if (actors[i].active &&
                        actors[i].character.team == TEAM_MONSTER &&
                        abs(actors[i].x - target->x) <= 1 &&
                        abs(actors[i].y - target->y) <= 1)
                        allyNearby = true;
                if (!allyNearby) {
                    MultiplayerCombatActionRequestPayload spellRequest =
                        request;
                    spellRequest.abilityID = ABILITY_SOUND_BURST;
                    spellRequest.targetX = target->x;
                    spellRequest.targetY = target->y;
                    if (resolveMultiplayerAbility(spellRequest)) return;
                }
            }
        } else {
            const bool ancient = monster->monsterID == MONSTER_ANCIENT_LICH;
            if (!ancient &&
                !hasCondition(monster->character, CONDITION_MAGE_ARMOR) &&
                cast(monster, ABILITY_MAGE_ARMOR)) return;
            uint8_t count = 0;
            Entity* actors = getActiveMapEntities(count);
            if (ancient) {
                Entity* wounded = nullptr;
                Entity* hasteTarget = nullptr;
                for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                    Entity& ally = actors[i];
                    if (!ally.active || ally.character.team != TEAM_MONSTER ||
                        ally.character.state != STATE_ALIVE ||
                        &ally == monster) continue;
                    if (isUndeadCreature(ally) &&
                        ally.character.health.currentHP * 2 <
                            ally.character.health.maxHP &&
                        (wounded == nullptr ||
                         ally.character.health.currentHP *
                             wounded->character.health.maxHP <
                         wounded->character.health.currentHP *
                             ally.character.health.maxHP)) wounded = &ally;
                    if (!hasCondition(ally.character, CONDITION_HASTED) &&
                        ally.monster != nullptr &&
                        (hasteTarget == nullptr ||
                         getMonsterVariantBAB(*ally.monster,
                             ally.monsterVariant) >
                         getMonsterVariantBAB(*hasteTarget->monster,
                             hasteTarget->monsterVariant)))
                        hasteTarget = &ally;
                }
                if ((wounded != nullptr &&
                     cast(wounded, ABILITY_INFLICT_SERIOUS_WOUNDS)) ||
                    (hasteTarget != nullptr &&
                     cast(hasteTarget, ABILITY_HASTE))) return;
            }
            unsigned players = 0;
            bool allyNearby = false;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                Entity& participant = actors[i];
                if (!participant.active ||
                    participant.character.state != STATE_ALIVE ||
                    abs(participant.x - target->x) > 1 ||
                    abs(participant.y - target->y) > 1) continue;
                if (participant.character.team == TEAM_PLAYER) ++players;
                else if (participant.character.team == TEAM_MONSTER)
                    allyNearby = true;
            }
            if (players >= 2 && !allyNearby &&
                validateAbilityAt(*monster,target->x,target->y,
                    ABILITY_FIREBALL) == ABILITY_RESULT_SUCCESS) {
                MultiplayerCombatActionRequestPayload spellRequest = request;
                spellRequest.abilityID = ABILITY_FIREBALL;
                spellRequest.targetX = target->x;
                spellRequest.targetY = target->y;
                if (resolveMultiplayerAbility(spellRequest)) return;
            }
            if (validateDirectionalAbility(*monster,
                    ABILITY_LIGHTNING_BOLT) == ABILITY_RESULT_SUCCESS) {
                for (int direction = DIR_NORTH;
                     direction <= DIR_NORTHWEST; ++direction) {
                    bool hitsPlayer = false, hitsAlly = false;
                    for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                        Entity& participant = actors[i];
                        if (!participant.active ||
                            participant.character.state != STATE_ALIVE ||
                            &participant == monster ||
                            !isEntityInSpatialAbilityArea(*monster,
                                participant,ABILITY_LIGHTNING_BOLT,0,0,
                                static_cast<Direction>(direction))) continue;
                        if (participant.character.team == TEAM_PLAYER)
                            hitsPlayer = true;
                        else if (participant.character.team == TEAM_MONSTER)
                            hitsAlly = true;
                    }
                    if (hitsPlayer && !hitsAlly) {
                        MultiplayerCombatActionRequestPayload spellRequest =
                            request;
                        spellRequest.abilityID = ABILITY_LIGHTNING_BOLT;
                        spellRequest.direction = direction;
                        if (resolveMultiplayerAbility(spellRequest)) return;
                    }
                }
            }
            if ((!ancient &&
                 !hasCondition(target->character, CONDITION_SLOWED) &&
                 cast(target, ABILITY_SLOW)) ||
                (ancient &&
                 cast(target, ABILITY_INFLICT_SERIOUS_WOUNDS))) return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        monster->monsterID == MONSTER_DRIDER) {
        auto cast = [&](Entity* chosen,AbilityID id) {
            const Ability* spell=getAbility(id);
            if (chosen==nullptr || spell==nullptr ||
                monster->character.magic.currentMP<spell->mpCost ||
                validateAbility(*monster,chosen,id)!=
                    ABILITY_RESULT_SUCCESS) return false;
            MultiplayerCombatActionRequestPayload castRequest=request;
            castRequest.target=combatRefForEntity(*chosen);
            castRequest.abilityID=id;
            return resolveMultiplayerAbility(castRequest);
        };
        if (!hasCondition(monster->character,CONDITION_MAGE_ARMOR) &&
            cast(monster,ABILITY_MAGE_ARMOR)) return;
        const Ability* web=getAbility(ABILITY_WEB);
        int webX=0,webY=0;
        if (web!=nullptr &&
            !hasCondition(monster->character,CONDITION_DRIDER_WEB_COOLDOWN) &&
            canMonsterUseWeb(monster->turn) &&
            monster->character.magic.currentMP>=web->mpCost &&
            getCombatDistanceTiles(*monster,*target)>=2 &&
            findUsefulMonsterWebTarget(*monster,*target,webX,webY)) {
            MultiplayerCombatActionRequestPayload webRequest=request;
            webRequest.abilityID=ABILITY_WEB;
            webRequest.targetX=webX;
            webRequest.targetY=webY;
            if (resolveMultiplayerAbility(webRequest)) {
                return;
            }
        }
        if (!hasCondition(target->character,CONDITION_SLOWED) &&
            cast(target,ABILITY_SLOW)) return;
        const Ability* lightning=getAbility(ABILITY_LIGHTNING_BOLT);
        if (lightning && monster->character.magic.currentMP>=
                lightning->mpCost && validateDirectionalAbility(*monster,
                ABILITY_LIGHTNING_BOLT)==ABILITY_RESULT_SUCCESS) {
            uint8_t count=0;
            Entity* actors=getActiveMapEntities(count);
            for (int direction=DIR_NORTH;direction<=DIR_NORTHWEST;++direction) {
                bool hitsPlayer=false,hitsAlly=false;
                for (uint8_t i=0;actors!=nullptr && i<count;++i) {
                    Entity& participant=actors[i];
                    if (!participant.active || participant.character.state!=
                        STATE_ALIVE || &participant==monster ||
                        !isEntityInSpatialAbilityArea(*monster,participant,
                            ABILITY_LIGHTNING_BOLT,0,0,
                            static_cast<Direction>(direction))) continue;
                    if (participant.character.team==TEAM_PLAYER)
                        hitsPlayer=true;
                    else if (participant.character.team==TEAM_MONSTER)
                        hitsAlly=true;
                }
                if (hitsPlayer && !hitsAlly) {
                    MultiplayerCombatActionRequestPayload boltRequest=request;
                    boltRequest.abilityID=ABILITY_LIGHTNING_BOLT;
                    boltRequest.direction=direction;
                    if (resolveMultiplayerAbility(boltRequest)) return;
                }
            }
        }
        if (cast(target,ABILITY_MAGIC_MISSILE)) return;
        if (getCombatDistanceTiles(*monster,*target)>=2 &&
            resolveMultiplayerAttack(request,true)) return;
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        (monster->monsterID == MONSTER_CHIMERA ||
         monster->monsterID == MONSTER_GORGON)) {
        monster->turn.standardActionUsed = currentSlot.standardActionUsed;
        uint8_t count = 0;
        Entity* actors = getActiveMapEntities(count);
        const int direction = selectMonsterBreathDirection(*monster,
            actors, count);
        if (direction >= 0 &&
            beginMonsterBreath(*monster, static_cast<uint8_t>(direction))) {
            currentSlot.standardActionUsed = true;
            multiplayerCombat->enemyTurnWatchdog.noteProgress(now);
            const bool fire = monster->monsterID == MONSTER_CHIMERA;
            publishSharedGameplayMessage(fire ?
                "Chimera uses Fire Breath!" :
                "Gorgon uses Petrifying Breath!",
                SharedMessageCategory::COMBAT);
            const int rolledDamage = fire ?
                rollClassicVariantDamage(*monster, 6, 8) : 0;
            for (uint8_t i = 0; actors != nullptr && i < count; ++i) {
                Entity& victim = actors[i];
                const BreathTargetResult result = resolveMonsterBreathTarget(
                    *monster, victim, static_cast<uint8_t>(direction),
                    rollDie(20), rolledDamage);
                if (!result.affected) continue;
                if (victim.character.health.currentHP <= 0) {
                    victim.character.health.currentHP = 0;
                    victim.character.state = victim.type == ENTITY_PLAYER
                        ? STATE_UNCONSCIOUS : STATE_DEAD;
                }
                char message[SHARED_MESSAGE_TEXT_SIZE];
                if (fire) snprintf(message, sizeof(message),
                    "%s takes %d fire damage%s", getEntityName(&victim),
                    result.damage, result.saved ? " (Reflex half)." : ".");
                else snprintf(message, sizeof(message), "%s %s",
                    getEntityName(&victim), result.saved ?
                        "resists petrifying breath." : result.full ?
                        "is fully petrified!" : result.partial ?
                        "is partially petrified!" :
                        "is temporarily immune to petrification.");
                publishSharedGameplayMessage(message,
                    SharedMessageCategory::COMBAT);
                if (victim.type == ENTITY_PLAYER)
                    copyCharacterToNetwork(victim.ownerPlayerID,
                        victim.character,
                        participantCharacter(victim.ownerPlayerID));
            }
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            const bool removed = pruneDefeatedMultiplayerCombatants();
            if (!hasLivingMultiplayerHostile() ||
                !hasLivingMultiplayerPlayer()) {
                multiplayerCombat->ending = true;
                emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED,
                    actor, MultiplayerCombatantRef{}, "Combat ends.", true);
            } else {
                if (removed && multiplayerCombat->combatantCount > 0)
                    resetMultiplayerTurnState(multiplayerCombat->slots[
                        multiplayerCombat->currentTurnIndex]);
                else advanceMultiplayerTurn();
                emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                    MultiplayerCombatEventType::ACTION_RESULT,
                    actor, MultiplayerCombatantRef{},
                    fire ? "Chimera uses Fire Breath!" :
                        "Gorgon uses Petrifying Breath!", true);
            }
            return;
        }
    }
    if (target != nullptr && monster != nullptr && !moveOnlyTurn &&
        (monster->monsterID == MONSTER_MANTICORE ||
         monster->monsterID == MONSTER_TARRASQUE) &&
        !canMonsterReachTarget(*monster,*target)) {
        monster->turn.standardActionUsed=currentSlot.standardActionUsed;
        const uint8_t count=beginManticoreVolley(*monster,*target);
        if (count>0) {
            currentSlot.standardActionUsed=true;
            multiplayerCombat->enemyTurnWatchdog.noteProgress(now);
            publishSharedGameplayMessage(
                monster->monsterID == MONSTER_TARRASQUE ?
                    "Tarrasque uses Spines!" :
                    "Manticore uses Tail Spike Volley!",
                SharedMessageCategory::COMBAT);
            AreaFlashTile hitTiles[6] = {};
            uint8_t hitCount=0;
            uint8_t entityCount=0;
            Entity* entities=getActiveMapEntities(entityCount);
            for (uint8_t index=0;index<count;++index) {
                uint8_t eligible=0;
                for (uint8_t i=0;entities!=nullptr && i<entityCount;++i)
                    if (canManticoreSpikeTarget(*monster,entities[i]))
                        ++eligible;
                if (eligible==0) break;
                uint8_t wanted=index%eligible;
                Entity* victim=nullptr;
                for (uint8_t i=0;i<entityCount;++i)
                    if (canManticoreSpikeTarget(*monster,entities[i]) &&
                        wanted--==0) {victim=&entities[i];break;}
                if (victim==nullptr) break;
                const ManticoreSpikeResult spike=resolveManticoreSpike(
                    *monster,*victim,rollDie(20),rollDie(20),
                    monster->monsterID == MONSTER_TARRASQUE ?
                        rollDice(2,10) : rollDice(1,6));
                char message[SHARED_MESSAGE_TEXT_SIZE];
                if (spike.hit)
                    snprintf(message,sizeof(message),
                        "%s spike %u hits %s for %d%s",
                        monster->monsterID == MONSTER_TARRASQUE ?
                            "Tarrasque" : "Manticore",
                        static_cast<unsigned>(index+1),getEntityName(victim),
                        spike.damage,spike.critical?" (critical)!":"!");
                else
                    snprintf(message,sizeof(message),
                        "%s spike %u misses %s!",
                        monster->monsterID == MONSTER_TARRASQUE ?
                            "Tarrasque" : "Manticore",
                        static_cast<unsigned>(index+1),getEntityName(victim));
                publishSharedGameplayMessage(message,
                    SharedMessageCategory::COMBAT);
                if (spike.hit && hitCount<6)
                    hitTiles[hitCount++]={static_cast<int8_t>(victim->x),
                        static_cast<int8_t>(victim->y)};
                if (victim->type==ENTITY_PLAYER)
                    copyCharacterToNetwork(victim->ownerPlayerID,
                        victim->character,
                        participantCharacter(victim->ownerPlayerID));
            }
            playManticoreVolleyVisual(monster->x,monster->y,
                target->x,target->y,hitTiles,hitCount);
            synchronizeCurrentMultiplayerDungeonRoom();
            if (monster->monsterID == MONSTER_MANTICORE &&
                manticoreSpikesRemaining(*monster)==0)
                publishSharedGameplayMessage(
                    "The Manticore has exhausted its tail spikes!",
                    SharedMessageCategory::COMBAT);
            const MultiplayerCombatantRef actor=*current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            const bool removed=pruneDefeatedMultiplayerCombatants();
            if (!hasLivingMultiplayerHostile() ||
                !hasLivingMultiplayerPlayer()) {
                multiplayerCombat->ending=true;
                emitCombatEvent(NetworkPacketType::COMBAT_END,
                    MultiplayerCombatEventType::COMBAT_ENDED,actor,
                    MultiplayerCombatantRef{},"Combat ends.",true);
            } else {
                if (removed && multiplayerCombat->combatantCount>0)
                    resetMultiplayerTurnState(multiplayerCombat->slots[
                        multiplayerCombat->currentTurnIndex]);
                else advanceMultiplayerTurn();
                emitCombatEvent(NetworkPacketType::COMBAT_ACTION_RESULT,
                    MultiplayerCombatEventType::ACTION_RESULT,actor,
                    MultiplayerCombatantRef{},
                    monster->monsterID == MONSTER_TARRASQUE ?
                        "Spines end." : "Tail Spike Volley ends.",true);
            }
            return;
        }
    }
    if (target != nullptr && monster != nullptr &&
        (monster->monsterID == MONSTER_BULETTE ||
         monster->monsterID == MONSTER_TARRASQUE) && !moveOnlyTurn &&
        !currentSlot.moveActionUsed && currentSlot.movementRemaining >= 2 &&
        getEntityGridDistance(*monster, *target) > 1 &&
        !hasCondition(monster->character,
            CONDITION_BULETTE_LEAP_COOLDOWN)) {
        monster->turn.moveActionUsed = currentSlot.moveActionUsed;
        monster->turn.standardActionUsed = currentSlot.standardActionUsed;
        monster->turn.movementRemaining = currentSlot.movementRemaining;
        const BuletteLeapResult leap = tryBuletteLeap(*monster, *target,
            rollDie(20));
        if (leap.outcome != BULETTE_LEAP_UNAVAILABLE) {
            currentSlot.moveActionUsed = monster->turn.moveActionUsed;
            currentSlot.standardActionUsed = monster->turn.standardActionUsed;
            currentSlot.movementRemaining = monster->turn.movementRemaining;
            multiplayerCombat->enemyTurnWatchdog.noteProgress(now);
            if (leap.outcome == BULETTE_LEAP_LANDED) {
                publishSharedGameplayMessage(
                    monster->monsterID == MONSTER_TARRASQUE ?
                    "Tarrasque uses Powerful Leaper!" :
                    "Bulette uses Leap!",
                    SharedMessageCategory::COMBAT);
                synchronizeCurrentMultiplayerDungeonRoom();
                publishSharedGameplayMessage(
                    monster->monsterID == MONSTER_TARRASQUE ?
                    "Tarrasque lands with a tremendous impact!" :
                    "Bulette lands with a tremendous impact!",
                    SharedMessageCategory::COMBAT);
                if (resolveMultiplayerAttack(request, false,
                    monster->monsterID == MONSTER_BULETTE)) return;
            } else if (leap.outcome == BULETTE_LEAP_CHARGED) {
                publishSharedGameplayMessage(
                    monster->monsterID == MONSTER_TARRASQUE ?
                    "Tarrasque fails its Leap and charges instead!" :
                    "Bulette fails its Leap and charges instead!",
                    SharedMessageCategory::COMBAT);
                if (resolveMultiplayerAttack(request, false)) return;
            } else
                publishSharedGameplayMessage(
                    monster->monsterID == MONSTER_TARRASQUE ?
                    "Tarrasque fails its Leap!" : "Bulette fails its Leap!",
                    SharedMessageCategory::COMBAT);
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            advanceMultiplayerTurn();
            emitCombatEvent(NetworkPacketType::COMBAT_TURN,
                MultiplayerCombatEventType::TURN_ADVANCE, actor,
                MultiplayerCombatantRef{}, "Bulette ends its turn.");
            return;
        }
    }
    if (target != nullptr && monster != nullptr &&
        monster->monsterID == MONSTER_PHASE_SPIDER &&
        !currentSlot.moveActionUsed && currentSlot.movementRemaining > 0) {
        monster->turn.moveActionUsed = currentSlot.moveActionUsed;
        monster->turn.movementRemaining = currentSlot.movementRemaining;
        const PhaseShiftResult shift = tryPhaseSpiderShift(*monster, *target,
            static_cast<uint32_t>(esp_random()));
        if (shift.shifted) {
            currentSlot.moveActionUsed = true;
            currentSlot.movementRemaining = 0;
            multiplayerCombat->enemyTurnWatchdog.noteProgress(now);
            // Snapshot the phase visual before a follow-up bite can replace it.
            synchronizeCurrentMultiplayerDungeonRoom();
            publishSharedGameplayMessage("Phase Spider slips through reality!",
                SharedMessageCategory::COMBAT);
            if (!moveOnlyTurn && canMonsterReachTarget(*monster, *target) &&
                resolveMultiplayerAttack(request, false)) return;
            const MultiplayerCombatantRef actor = *current;
            saveCombatRoomAndRestoreHost(actor.roomID);
            advanceMultiplayerTurn();
            emitCombatEvent(NetworkPacketType::COMBAT_TURN,
                MultiplayerCombatEventType::TURN_ADVANCE,
                actor, MultiplayerCombatantRef{},
                "Phase Spider finishes shifting.");
            return;
        }
    }
    if (target != nullptr && monster != nullptr)
    {
        bool moved = false;
        monster->turn.moveActionUsed=currentSlot.moveActionUsed;
        monster->turn.standardActionUsed=currentSlot.standardActionUsed;
        monster->turn.movementRemaining=currentSlot.movementRemaining;
        if (monster->monsterID == MONSTER_TARRASQUE &&
            beginTarrasqueRush(*monster,
                getEntityGridDistance(*monster,*target))) {
            currentSlot.movementRemaining=monster->turn.movementRemaining;
            publishSharedGameplayMessage("Tarrasque uses Rush!",
                SharedMessageCategory::COMBAT);
        }
        uint8_t steps = currentSlot.movementRemaining;
        while (steps-- > 0 && monster->turn.movementRemaining > 0) {
            if (!moveMonsterForCombatTarget(*monster, *target, !moveOnlyTurn))
                break;
            moved = true;
        }
        currentSlot.moveActionUsed = currentSlot.moveActionUsed || moved;
        currentSlot.movementRemaining = monster->turn.movementRemaining;
        if (moved) multiplayerCombat->enemyTurnWatchdog.noteProgress(now);
        if (moved && !moveOnlyTurn && !currentSlot.standardActionUsed &&
            prefersBullRush(*monster, *target)) {
            auto rush = request;
            rush.action = MultiplayerCombatActionType::CAST_ABILITY;
            rush.abilityID = ABILITY_BULL_RUSH;
            if (resolveMultiplayerAbility(rush)) return;
        }
        if (!moveOnlyTurn && canMonsterReachTarget(*monster, *target))
            resolved = resolveMultiplayerAttack(request, false);
    }
    if (!resolved)
    {
        const MultiplayerCombatantRef actor = *current;
        if (moveOnlyTurn)
        {
            currentSlot.moveActionUsed = true;
            currentSlot.movementRemaining = 0;
        }
        saveCombatRoomAndRestoreHost(actor.roomID);
        advanceMultiplayerTurn();
        emitCombatEvent(NetworkPacketType::COMBAT_TURN,
            MultiplayerCombatEventType::TURN_ADVANCE,
            actor, MultiplayerCombatantRef{}, "Monster holds position.");
    }
}

void leaveMultiplayerActivity()
{
    if (runtime.phase == ActivityPhase::NONE) return;
    if (multiplayerSession.isHost())
    {
        sendActivityEndToParticipants();
        endActivityLocally("Party returned to Town.");
        return;
    }
    if (multiplayerSession.isClient() && isLocalActivityParticipant())
    {
        ActivityMemberPayload leave{};
        leave.activityID = runtime.activityID;
        leave.playerID = multiplayerSession.getLocalPlayerID();
        uint8_t bytes[16] = {};
        size_t size = 0;
        if (encodeActivityMember(leave, bytes, sizeof(bytes), size))
            sendToHost(NetworkPacketType::ACTIVITY_LEAVE, bytes, size);
    }
    endActivityLocally("Returned to Town. Party remains connected.");
}
