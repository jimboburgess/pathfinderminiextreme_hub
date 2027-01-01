//
// Created by james on 7/22/2026.
//

#ifndef PATHFINDERMINIEXTREME_025_ENTITIES_H
#define PATHFINDERMINIEXTREME_025_ENTITIES_H

#include "../characters/characters.h"
#include "game.h"
#include "dungeon/monsters.h"
#include "dungeon/monstervariants.h"
#include "dungeon/monstervariants.h"
#include "dungeon/monstervariants.h"
#include "dungeon/npcs.h"
#include "dungeon/turns.h"
#include "graphics/sprites.h"
#include "multiplayer/multiplayer_types.h"

//==================================================
// Entities
//==================================================
enum EntityType : uint8_t {
    ENTITY_NONE,
    ENTITY_PLAYER,
    ENTITY_MONSTER,
    ENTITY_CHEST,
    ENTITY_LOOT,
    ENTITY_NPC,
    ENTITY_PUZZLE_KEY,
    ENTITY_RIDDLE_CAT
  };

constexpr uint8_t MAX_CORPSE_LOOT_SLOTS = 8;

struct LootData
{
    InventorySlot slots[MAX_CORPSE_LOOT_SLOTS];
    uint8_t itemCount = 0;
    bool generated = false;
    uint16_t gold = 0;
};

// Each slot is a living head (state 0), a stump with turns to regrowth
// (1 or 2), an unused future head (254), or a cauterized stump (255).
struct HydraHead { uint16_t hp = 0; uint8_t state = 254; };
struct HydraState { HydraHead heads[10]{}; };

struct Entity
{
    EntityType type;

    // TEAM_PLAYER identifies allegiance, not which handheld controls this
    // entity. Multiplayer gameplay uses this compact owner independently.
    PlayerID ownerPlayerID = INVALID_PLAYER_ID;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    uint8_t nativeControllerID = INVALID_PLAYER_ID;
    // Crossing progress belongs to this actor; the room's digits/completion are shared.
    bool nativeNumberCrossingActive = false;
    uint8_t nativeNumberCurrentStep = 0;
    uint8_t nativeNumberPreviousDigit = 0;
    uint8_t nativeNumberCurrentDigit = 0;
#endif

    uint8_t x;
    uint8_t y;

    bool active = false;

    Character character;

    MonsterID monsterID = MONSTER_NONE;
    MonsterVariant monsterVariant = MONSTER_STANDARD;
    const Monster* monster = nullptr;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    // Live admin references distinguish a reused room slot from its former occupant.
    // Dungeon rooms are process-resident; no on-disk entity identifier is changed.
    uint32_t adminEntitySerial = 0;
    bool adminSpawned = false;
#endif
    HydraState hydra{};
    bool awareOfPlayer = false;
    bool revealedToPlayer = false;
    bool visibleToPlayer = false;
    // Rendering-only LOS cache. Targeting continues to use visibleToPlayer
    // and the existing live LOS checks.
    bool playerHasLineOfSight = false;
    uint8_t lastKnownX = 0;
    uint8_t lastKnownY = 0;
    bool hasLastKnownPosition = false;
    // Zero for initial combatants. Reinforcements skip turns until combat has
    // advanced beyond the round in which they heard and joined the fight.
    uint8_t reinforcementJoinedRound = 0;

    // Exploration-only movement state. MonsterIdleBehavior remains static in
    // the monster definition; each spawned Entity owns its independent timer
    // and patrol segment.
    Direction idleDirection = DIR_NORTH;
    uint8_t idleStepsRemaining = 0;
    // NPC identity occupies padding beside the byte-sized idle state, keeping
    // the already-large persistent Entity record from growing.
    NPCID npcID = NPC_NONE;
    union
    {
        uint32_t nextIdleActionTime = 0;
        // Active actions and exploration idle movement are mutually exclusive.
        // Sharing their transient deadline keeps fixed Entity storage unchanged.
        uint32_t actionPoseUntil;
    };

    LootData loot;

    // Chest state is independent of generated loot and sprite selection so a
    // locked, unlocked, and opened chest can persist as distinct states.
    bool locked = false;
    bool opened = false;
    // A disguised chest is ordinary furniture until the host reveals it.
    // Guarded reward chests stay inactive while their Mimic is alive.
    bool mimicDisguised = false;
    bool mimicGuarded = false;
    // Shared discovery state; revealedToPlayer is an observer visibility cache.
    bool mimicDetected = false;
    // Distinguishes console-created floor drops from ordinary loot. Room
    // persistence carries this bit; pickups clear it with the entity.
    bool adminPlaced = false;

    const uint16_t* sprite = nullptr;

    uint8_t spriteWidth = SPRITE_W;
    uint8_t spriteHeight = SPRITE_H;

    TurnState turn;
};

constexpr uint8_t MAX_ENTITIES = 16;

#endif //PATHFINDERMINIEXTREME_025_ENTITIES_H
