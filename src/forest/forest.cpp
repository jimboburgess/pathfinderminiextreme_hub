#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "native_rooms.h"
#include "native_party.h"
#include "context_fields.h"
#endif
//
// Created by james on 7/20/2026.
//

#include "forest/forest.h"
#include "dungeon/combat.h"
#include "data/game.h"
#include "graphics/tiles.h"
#include "graphics/display.h"
#include "map/playermovement.h"
#include "dungeon/dungeon.h"
#include "dungeon/turns.h"
#include "graphics/sprites.h"
#include "graphics/monstersprites.h"
#include "audio/audio.h"
#include "data/entityspawn.h"
#include "graphics/messagelog.h"
#include "input/menu.h"
#include "characters/characters.h"
#include "map/awareness.h"
#include "map/mapeffects.h"

#ifndef PFME_NATIVE_CONTROLLER_CONTEXT
#include <esp_heap_caps.h>
#include <new>
#endif



#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
static TileType partyForestMaps[pfme::runtime::NATIVE_WORLD_CAPACITY][FOREST_HEIGHT][FOREST_WIDTH];
#define forestMap partyForestMaps[pfme::runtime::nativeWorldIndex()]
#else
static TileType forestMap[FOREST_HEIGHT][FOREST_WIDTH];
#endif

enum ForestEncounterTheme
{
    FOREST_ENCOUNTER_GOBLINS,
    FOREST_ENCOUNTER_UNDEAD,
    FOREST_ENCOUNTER_GIANT_SPIDER
};

static const MonsterID goblinForestMonsters[] =
{
    MONSTER_GOBLIN_SCIMITAR,
    MONSTER_GOBLIN_ARCHER
};

static const MonsterID undeadForestMonsters[] =
{
    MONSTER_SKELETON,
    MONSTER_ZOMBIE,
    MONSTER_GHOUL,
    MONSTER_WIGHT
};

static MonsterID chooseForestMonster(ForestEncounterTheme theme)
{
    switch (theme)
    {
        case FOREST_ENCOUNTER_GOBLINS:
            return goblinForestMonsters[random(
                sizeof(goblinForestMonsters) / sizeof(MonsterID))];

        case FOREST_ENCOUNTER_UNDEAD:
            return undeadForestMonsters[random(
                sizeof(undeadForestMonsters) / sizeof(MonsterID))];

        case FOREST_ENCOUNTER_GIANT_SPIDER:
            return MONSTER_GIANT_SPIDER;
    }

    return MONSTER_GOBLIN_SCIMITAR;
}

static bool canSpawnForestMonster(MonsterID monsterID, int x, int y)
{
    int footprint = monsterID == MONSTER_GIANT_SPIDER ? 2 : 1;

    for (int offsetY = 0; offsetY < footprint; offsetY++)
    {
        for (int offsetX = 0; offsetX < footprint; offsetX++)
        {
            int tileX = x + offsetX;
            int tileY = y + offsetY;

            if (getForestTile(tileX, tileY) == TILE_TREE ||
                getEntityAt(forestEntities, forestEntityCount,
                            tileX, tileY) != nullptr)
            {
                return false;
            }
        }
    }

    return true;
}

static void spawnForestEncounter()
{
    ForestEncounterTheme theme = static_cast<ForestEncounterTheme>(random(3));
    uint8_t monsterCount = theme == FOREST_ENCOUNTER_GIANT_SPIDER
        ? 1
        : random(1, 6);

    for (uint8_t spawned = 0; spawned < monsterCount; )
    {
        MonsterID monsterID = chooseForestMonster(theme);
        int footprint = monsterID == MONSTER_GIANT_SPIDER ? 2 : 1;
        bool placed = false;

        for (uint8_t attempt = 0; attempt < 80; attempt++)
        {
            int x = random(0, FOREST_WIDTH - footprint + 1);
            int y = random(0, FOREST_HEIGHT - footprint + 1);

            if (!canSpawnForestMonster(monsterID, x, y))
                continue;

            if (spawnMonster(forestEntities, forestEntityCount,
                             monsterID, x, y) != nullptr)
            {
                placed = true;
                spawned++;
            }

            break;
        }

        if (!placed)
            return;
    }
}


TileType getForestTile(int x, int y){

    if (x < 0 || x >= FOREST_WIDTH ||
        y < 0 || y >= FOREST_HEIGHT)
    {
        return TILE_TREE;
    }

    return forestMap[y][x];
}

bool setForestTileAuthoritative(int x, int y, TileType tile)
{
    if (x < 0 || x >= FOREST_WIDTH || y < 0 || y >= FOREST_HEIGHT)
        return false;
    forestMap[y][x] = tile;
    return true;
}

void beginAuthoritativeForest()
{
#ifndef PFME_NATIVE_CONTROLLER_CONTEXT
    if (!initializeForestEntityStorage())
        return;
#endif
    abortCombat();
    clearMapEffects();
    clearEntities(forestEntities, forestEntityCount);
    gameState = GAME_FOREST;
    resetAwarenessTimer();
    backgroundNeedsRedraw = true;
    redrawType = REDRAW_FULL;
    needsRedraw = true;
}

static void initForest()
{
    clearMapEffects();
    //--------------------------------------------------
    // Fill the map with grass.
    //--------------------------------------------------

    for (int y = 0; y < FOREST_HEIGHT; y++)
    {
        for (int x = 0; x < FOREST_WIDTH; x++)
        {
            forestMap[y][x] = TILE_GRASS;
        }
    }

    //--------------------------------------------------
    // Scatter random trees.
    //--------------------------------------------------

    const int NUM_TREES = 35;

    for (int i = 0; i < NUM_TREES; i++)
    {
        int x = random(2, FOREST_WIDTH - 5);
        int y = random(0, FOREST_HEIGHT);

        forestMap[y][x] = TILE_TREE;
    }

    forestMap[FOREST_HEIGHT - 2][FOREST_WIDTH / 2] = TILE_GRASS;

    //--------------------------------------------------
    // Spawn entities.
    //--------------------------------------------------

    clearEntities(
        forestEntities,
        forestEntityCount);

    Entity* playerEntity = spawnEntity(
        forestEntities,
        forestEntityCount,
        ENTITY_PLAYER,
        FOREST_WIDTH / 2,
        FOREST_HEIGHT - 2);

    if (playerEntity)
    {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
        // Bind the authored initial actor before owner-filtered lookup. Otherwise
        // a second actor would be spawned and initiative could target an orphan.
        playerEntity->nativeControllerID=pfme::runtime::selectedController();
        playerEntity->ownerPlayerID=pfme::runtime::nativePartyPlayerID(playerEntity->nativeControllerID);
#endif
        playerEntity->character = player;

        playerEntity->sprite =
            getPlayerSprite(player.characterClass);
    }

    spawnForestEncounter();
}

void enterForest()
{
#ifndef PFME_NATIVE_CONTROLLER_CONTEXT
    if (!initializeForestEntityStorage())
    {
        setGameMessage("Forest memory unavailable");
        return;
    }
#endif
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::startNativePartyAdventure(true))return;
    if(pfme::runtime::nativeRoomsActive()){pfme::runtime::enterNativeForestController(true);return;}
#endif
    // Forest runs are regenerated, but they must never inherit a dungeon or
    // prior forest encounter's initiative/targeting state.
    abortCombat();
    gameState = GAME_FOREST;
    initForest();
    resetAwarenessTimer();
    setGameMessage("Entered forest");

    Entity* player = getPlayerEntity(
    forestEntities,
    forestEntityCount);

    if (player)
    {
        previousPlayerPosition.x = player->x;
        previousPlayerPosition.y = player->y;
    }

    previousMoveDirection = moveDirection;

    backgroundNeedsRedraw = true;

    redrawType = REDRAW_FULL;
    needsRedraw = true;
}

#ifndef PFME_NATIVE_CONTROLLER_CONTEXT
Entity* forestEntities = nullptr;
uint8_t forestEntityCount = 0;

bool initializeForestEntityStorage()
{
    if (forestEntities != nullptr)
        return true;

    void* storage = heap_caps_malloc(
        sizeof(Entity) * MAX_ENTITIES,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (storage == nullptr)
    {
        storage = heap_caps_malloc(
            sizeof(Entity) * MAX_ENTITIES,
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }

    if (storage == nullptr)
        return false;

    forestEntities = static_cast<Entity*>(storage);
    for (uint8_t index = 0; index < MAX_ENTITIES; ++index)
        new (&forestEntities[index]) Entity{};

    return true;
}
#else
namespace pfme { namespace runtime {
namespace {Entity forestResidents[NATIVE_WORLD_CAPACITY][MAX_ENTITIES]{};uint8_t counts[NATIVE_WORLD_CAPACITY]{};}
}}
Entity* forestEntities=pfme::runtime::forestResidents[0];
uint8_t forestEntityCount=0;
namespace pfme { namespace runtime {
void resetNativeForest(){for(unsigned i=0;i<MAX_ENTITIES;++i)forestEntities[i]=Entity{};forestEntityCount=0;counts[nativeWorldIndex()]=0;}
void selectNativeForestWorld(unsigned previous,unsigned next){counts[previous]=forestEntityCount;forestEntities=forestResidents[next];forestEntityCount=counts[next];}
bool enterNativeForestController(bool fresh){
 const auto id=selectedController();if(!isValidController(id))return false;
 switchRoomFields(MAX_ROOMS);
 if(fresh){abortCombat();gameState=GAME_FOREST;initForest();auto* first=getPlayerEntity(forestEntities,forestEntityCount);if(first){first->nativeControllerID=id;first->ownerPlayerID=nativePartyPlayerID(id);}}
 auto* actor=getPlayerEntityByController(forestEntities,forestEntityCount,id);
 if(!actor){
  for(int y=FOREST_HEIGHT-2;y>0 && !actor;--y)for(int x=FOREST_WIDTH/2;x<FOREST_WIDTH && !actor;++x)
   if(getForestTile(x,y)==TILE_GRASS && !getEntityAt(forestEntities,forestEntityCount,x,y))actor=spawnEntity(forestEntities,forestEntityCount,ENTITY_PLAYER,x,y);
  if(!actor)return false;actor->nativeControllerID=id;actor->ownerPlayerID=nativePartyPlayerID(id);actor->character=player;actor->sprite=getPlayerSprite(player.characterClass);
 }
 adoptNativeForestActor(id,actor);gameState=GAME_FOREST;closeMenu();
 previousPlayerPosition={actor->x,actor->y};previousMoveDirection=moveDirection;
 resetAwarenessTimer();backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;needsRedraw=true;
 setGameMessage("Entered forest");return true;
}
}}
#endif
