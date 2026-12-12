//
// Created by james on 7/20/2026.
//
#ifndef PATHFINDERMINIEXTREME_025_FOREST_H
#define PATHFINDERMINIEXTREME_025_FOREST_H

#include "graphics/tiles.h"
#include <stdint.h>

#include "dungeon/dungeon.h"
#include "../data/entities.h"

constexpr uint8_t FOREST_WIDTH  = 15;
constexpr uint8_t FOREST_HEIGHT = 14;

TileType getForestTile(int x, int y);
bool setForestTileAuthoritative(int x, int y, TileType tile);
void beginAuthoritativeForest();


void enterForest();

#ifndef PFME_NATIVE_CONTROLLER_CONTEXT
bool initializeForestEntityStorage();
#endif

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
extern Entity* forestEntities;
#else
extern Entity* forestEntities;
#endif
extern uint8_t forestEntityCount;


#endif
