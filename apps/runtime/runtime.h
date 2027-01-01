#pragma once
#include <cstdint>
#include "controller_capacity.h"
#include <string>
#include <vector>
namespace pfme { namespace runtime {
struct ControllerState;
struct BrowserMessage { uint64_t sequence=0; std::string text; };
struct BrowserCharacterView {
    std::string name, characterClass, conditions, room;
    std::string meleeWeapon, rangedWeapon, armor, shield;
    int level=0, hp=0, maxHp=0, mp=0, maxMp=0, armorClass=0, speed=0, movementRemaining=0;
    uint32_t totalXp=0, nextLevelXp=0, gold=0;
    int strength=0, dexterity=0, constitution=0, intelligence=0, wisdom=0, charisma=0;
    bool inCombat=false;
};
struct BrowserPartyMemberView {
    std::string name, characterClass, conditions, connection, room;
    int level=0, hp=0, maxHp=0, mp=0, maxMp=0;
};
struct BrowserPresentation {
    BrowserCharacterView character;
    std::vector<BrowserPartyMemberView> party;
    std::vector<BrowserMessage> messages;
    uint64_t messageCursor=0;
    bool messageGap=false;
};
struct AdminItemView {
    uint8_t slot=0, itemId=0, quantity=0, properties=0;
    int8_t enhancement=0;
    std::string name,description;
    bool stackable=false,equippable=false;
};
struct AdminCharacterDetails {
    BrowserCharacterView character;
    int baseAbilities[6]{};
    int bab=0,fortitude=0,reflex=0,will=0,meleeAttack=0,rangedAttack=0;
    std::vector<AdminItemView> inventory,equipment;
};
struct AdminMutation {
    std::string operation;
    uint32_t value=0;
    uint8_t slot=0,itemId=0,properties=0,quantity=0;
    int8_t enhancement=0;
};
struct AdminMapEntity {
    uint8_t index=0,x=0,y=0,width=1,height=1,controller=255,monsterId=0,itemId=0,quantity=0;
    bool adminPlaced=false,alive=false;
    std::string kind,name,entityId;
};
struct AdminMapView {
    uint8_t room=0,roomType=0,actorRoom=0,actorX=0,actorY=0,width=0,height=0,encounterLevel=1;
    std::vector<uint8_t> rooms,tiles,flags;
    std::vector<AdminMapEntity> entities;
    struct EnvironmentalFeature {
        uint8_t x, y, depthFeet;
        const char* kind;
        const char* state;
    };
    std::vector<EnvironmentalFeature> environment;
};
struct AdminMapMutation {
    std::string operation;
    uint8_t room=0,x=0,y=0,index=0,monsterId=0,itemId=0,quantity=0,fromRoom=0,fromX=0,fromY=0;
};
struct AdminMonsterMutation {
    std::string operation,entityId;
    std::vector<std::string> selectedIds;
    uint8_t room=0,x=0,y=0,monsterId=0,variant=0,quantity=0;
};
struct AdminMonsterPlacement {
    std::string entityId,name;
    uint8_t room=0,x=0,y=0;
};
struct AdminMonsterResult {
    std::vector<AdminMonsterPlacement> created;
    AdminMonsterPlacement removed;
    bool encounterActive=false;
};
struct AdminMonsterDefinition {
    std::string name,theme;
    uint8_t monsterId=0,themeId=0,minLevel=0,cr=0,role=0,width=1,height=1;
    std::vector<uint8_t> variants;
};
struct AdminCombatantView {
    std::string entityId,name,conditions;
    uint8_t controller=255,monsterId=0,room=255,x=0,y=0,aiState=0;
    int hp=0,maxHp=0,movement=0;
    bool monster=false,alive=false,defeated=false,disconnected=false,unableToAct=false;
    bool aware=false,visible=false,standardAvailable=false;
};
struct AdminCombatEvent {
    uint32_t at=0,encounter=0,turn=0;
    std::string kind,actor,detail;
};
struct AdminCombatView {
    bool active=false,watchdogArmed=false,actorMonster=false,canComplete=false,inconsistent=false;
    uint32_t encounter=0,turn=0,turnStartedAt=0,elapsedMs=0,
        watchdogTimeoutMs=0,watchdogHardLimitMs=0,watchdogActiveMs=0,
        watchdogPendingMs=0,lastWatchdogAt=0;
    uint8_t watchdogPendingKind=0;
    uint8_t round=0,phase=0,currentIndex=0,partyWorld=0;
    std::string partyId,actorId,turnOwner,lastWatchdogReason,warning;
    std::vector<AdminCombatantView> order;
    std::vector<AdminCombatEvent> events;
};
struct AdminAiView {
    bool available=false,aware=false,targetDetected=false,targetValid=false,
        lineOfSight=false,pathAvailable=false,canAct=false,standardAvailable=false,
        moveAvailable=false,inEncounter=false;
    uint8_t monsterId=0,aiState=0,x=0,y=0,targetX=0,targetY=0;
    int distance=-1,movement=0,detectionRange=0;
    std::string entityId,name,targetId,conditions,attacks,spells,lastAttempt,lastResult;
};
// Internal migration API. The authenticated Service still retains its guard
// until gameplay, visibility and combat routing are verified end to end.
void initializeControllers(uint32_t seed,bool socialParties=false);
bool bindController(uint8_t id,ControllerState& state);
void setControllerConnected(uint8_t id,bool connected);
bool unbindController(uint8_t id);
bool selectController(uint8_t id);
bool controllerInput(uint8_t id,const std::string& action,bool down);
const uint16_t* controllerPixels(uint8_t id);
uint32_t worldTime();
uint8_t nativePartyPlayerID(uint8_t);
bool controllerBound(uint8_t id);
bool controllerConnected(uint8_t id);
bool emergencyExitController(uint8_t id);
bool emergencyExitSingle();
bool browserPresentation(uint8_t id,uint64_t since,BrowserPresentation& out);
bool adminEditCharacter(uint8_t id,const std::string& field,uint32_t value);
bool adminCharacterDetails(uint8_t id,AdminCharacterDetails& out);
bool adminMutateCharacter(uint8_t id,const AdminMutation& mutation,std::string& error);
bool adminMap(uint8_t id,uint8_t room,AdminMapView& out,std::string& error);
bool adminMapAction(uint8_t id,const AdminMapMutation& mutation,std::string& error);
bool adminMonsterAction(uint8_t id,const AdminMonsterMutation&,AdminMonsterResult&,std::string& error);
void adminMonsterCatalog(uint16_t offset,std::vector<AdminMonsterDefinition>&,
                         uint16_t& next);
bool adminCombat(uint8_t id,AdminCombatView& out,std::string& error);
bool adminCombatMonster(uint8_t id,const std::string& entityId,AdminAiView& out,std::string& error);
bool adminCombatAction(uint8_t id,const std::string& action,uint32_t encounter,uint32_t turn,
                       const std::string& actorId,bool confirmed,AdminCombatView& out,std::string& error);
void recordBrowserMessage(uint8_t id,const char* text);

// Original handheld globals permit one runtime per process, one owning session.
void initialize(uint32_t seed);
void advance(uint32_t milliseconds);
bool input(const std::string& action, bool down);
bool textInputActive();
void releaseInputs();
const uint16_t* pixels();
std::string diagnostic(); // Local tests only; never sent to other participants.
}}
