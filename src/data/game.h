//
// Created by james on 7/14/2026.
//

#ifndef PATHFINDERMINIEXTREME_025_GAME_H
#define PATHFINDERMINIEXTREME_025_GAME_H

#include <stdint.h>
#include <Adafruit_ST7789.h>

#include "characters/characters.h"
#include "data/direction.h"

//======================================================
// Game State
//======================================================

enum GameState : uint8_t
{
    GAME_START,
    GAME_CHARACTER_CREATION,
    GAME_TOWN,
    GAME_FOREST,
    GAME_DUNGEON
};

enum TownOption : uint8_t
{
    TOWN_FOREST,
    TOWN_DUNGEON,
    TOWN_SHOP,
    TOWN_BULLETIN_BOARD,
    TOWN_STAY_HOME,
    TOWN_BARN,
    TOWN_CASTLE,
    TOWN_MYSTERIOUS_ALLEY,
    TOWN_FOUNTAIN,
    TOWN_OPTION_COUNT
};

enum MapType
{
    MAP_TOWN,
    MAP_FOREST,
    MAP_DUNGEON
};

struct DirectionOffset
{
    int8_t dx;
    int8_t dy;
};

struct MapPosition
{
    int x;
    int y;
};


//======================================================
// Global Game Objects
//======================================================

extern Adafruit_ST7789 tft;

extern GameState gameState;
extern TownOption townSelection;

enum RedrawType : uint8_t
{
    REDRAW_NONE,
    REDRAW_FULL,
    REDRAW_CURSOR,
    REDRAW_PLAYER,
    REDRAW_TILE,
    REDRAW_ENTITY,
};

extern RedrawType redrawType;

extern const DirectionOffset directionOffsets[];

extern bool lastMoveWasDiagonal;

extern Direction moveDirection;
extern MapPosition previousPlayerPosition;
extern Direction previousMoveDirection;

void rotateDirectionCW();
void rotateDirectionCCW();

extern Character player;

extern bool isCharacterSheetOpen;
extern bool fullRedrawNeeded;
extern bool needsRedraw;

#endif // PATHFINDERMINIEXTREME_025_GAME_H
