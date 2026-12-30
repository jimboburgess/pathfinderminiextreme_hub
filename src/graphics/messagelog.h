//
// Created by james on 7/25/2026.
//

#ifndef PATHFINDERMINIEXTREME_025_MESSAGELOG_H
#define PATHFINDERMINIEXTREME_025_MESSAGELOG_H


#ifndef MESSAGELOG_H
#define MESSAGELOG_H

void setGameMessage(const char* message);
void setLocalGameMessage(const char* message);
void setSharedGameMessage(const char* message);

const char* getGameMessage();

void updateGameMessage();

bool isGameMessageComplete();

void clearGameMessage();

#endif
#endif //PATHFINDERMINIEXTREME_025_MESSAGELOG_H
