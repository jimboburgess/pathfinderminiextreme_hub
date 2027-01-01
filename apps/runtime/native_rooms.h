#pragma once
#include "dungeon/dungeon.h"
#include <string>
#include <vector>
namespace pfme { namespace runtime {
inline void ensureNativeMonsterSerial(Entity& entity){
    if(entity.type!=ENTITY_MONSTER||entity.adminEntitySerial!=0)return;
    static uint32_t nextSerial=0;
    entity.adminEntitySerial=++nextSerial;
    if(entity.adminEntitySerial==0)entity.adminEntitySerial=++nextSerial;
}
// Selected only by the serialized native runtime, never by a client field.
PlayerID selectedController();
bool nativeRoomsActive();
bool allowNativeRoomTransition(Dungeon&,uint8_t);
bool travelNativeRoom(Dungeon&,RoomEntry);
bool consumeNativeCohesionRejection();
void bindNativeRoom(Dungeon&,PlayerID);
bool bindNativeWorldRoom(Dungeon&,uint8_t);
Entity* nativeActor(PlayerID);
void saveNativeRoomView(Dungeon&);
bool leaveNativeRoom(Dungeon&, bool emergency = false);
uint8_t nativeActorRoom(PlayerID);
void retireNativeObserver(PlayerID);
uint8_t nativeEntityRoom(const Entity*);
bool hasLivingNativePlayers();
void prepareNativeCombatant(Entity*);
void tickNativeCombatRooms();
bool broadcastNativeMessage(const char*);
void broadcastNativeItemUseMessage(const char*);
bool clearNativeMapEffects();
bool clearNativeCombatMapEffects();
bool isNativeWorldEvent();
void scanNativeRoomAwareness();
const Entity* nativeAdminRoomEntities(uint8_t room,uint8_t& count);
bool nativeAdminRoomCompletionSuppressed(uint8_t room);
bool nativeAdminMovePlayer(Dungeon&,PlayerID,uint8_t fromRoom,uint8_t fromX,uint8_t fromY,
                           uint8_t room,uint8_t x,uint8_t y,std::string& error);
bool nativeAdminMoveMonster(Dungeon&,uint8_t room,uint8_t index,MonsterID expected,
                            uint8_t fromX,uint8_t fromY,uint8_t x,uint8_t y,std::string& error);
bool nativeAdminPlaceItem(Dungeon&,uint8_t room,uint8_t x,uint8_t y,
                          ItemID item,uint8_t quantity,uint8_t& index,std::string& error);
bool nativeAdminRemoveItem(Dungeon&,uint8_t room,uint8_t index,ItemID expected,
                           uint8_t x,uint8_t y,std::string& error);
bool nativeAdminSpawnMonsters(Dungeon&,uint8_t room,uint8_t x,uint8_t y,
    MonsterID,MonsterVariant,uint8_t quantity,bool join,
    std::vector<Entity*>& created,std::string& error);
bool nativeAdminRemoveMonster(Dungeon&,uint8_t room,uint8_t index,
    uint32_t serial,std::string& error);
void recordNativeCombatEvent(const char* kind,const Entity* actor,const char* detail);
}}
