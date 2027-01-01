#include "performance.h"
#include "native_audio.h"
#include "dungeon/bellpuzzle.h"
#include "dungeon/riddlepuzzle.h"
#include "character_saves.h"
#include "native_party.h"
#include "controller_slots.h"
#include "context_fields.h"
#include "native_rooms.h"
#include "input/buttons.h"
#include "input/inventorymenu.h"
#include "graphics/display.h"
#include "map/awareness.h"
#include "map/monsteridle.h"
#include "graphics/elementalvisual.h"
#include "graphics/actionpose.h"
#include "graphics/torchflame.h"
#include "town/town.h"
#include "audio/audio.h"
#include "map/mapeffects.h"
#include "characters/sheet.h"
#include "characters/characters.h"
#include "characters/conditions.h"
#include "session/party_registry.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/progression.h"
#include "map/worlditems.h"
#include <limits>
#include "runtime.h"
#include "Arduino.h"
#include "SPI.h"
#include "Preferences.h"
#include "config.h"
#include "data/game.h"
#include "map/activemap.h"
#include "map/interaction.h"
#include "dungeon/combat.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/monstervariants.h"
#include "dungeon/combatpolicy.h"
#include "dungeon/monsterscripts.h"
#include "graphics/messagelog.h"
#include "graphics/charcreationscreen.h"
#include "input/menu.h"
#include <array>
#include <algorithm>
#include <random>
#include <sstream>
#include <stdexcept>
void setup();
void loop();
NativeSerial Serial;
NativeSPI SPI;
namespace {
using pfme::runtime::NATIVE_CONTROLLER_CAPACITY;
std::mt19937 rng;
std::mt19937 worldRng[pfme::runtime::NATIVE_WORLD_CAPACITY];
uint32_t nowMs=1;
uint32_t audioMs=1;
std::array<int,64> pins;
bool initialized=false;
bool multiController=false;
uint8_t selected=INVALID_PLAYER_ID;
bool worldEvent=false;
struct WorldEventScope {bool previous=worldEvent;explicit WorldEventScope(bool enabled=true){worldEvent=enabled;}~WorldEventScope(){worldEvent=previous;}};
struct TargetingView {
    CombatAttackType attack=COMBAT_ATTACK_NONE;
    int8_t target=-1;bool opening=false;
    AbilityID ability=ABILITY_NONE;bool scroll=false;
    ItemInstance scrollItem={ITEM_NONE,0,WEAPON_PROPERTY_NONE};
    int8_t x=-1,y=-1;Direction direction=DIR_NORTH;DamageType damage=DAMAGE_NONE;
};
bool combatViews[pfme::runtime::NATIVE_WORLD_CAPACITY]{};
#define hadCombat combatViews[nativeWorldIndex()]
struct BoundController {
    pfme::runtime::ControllerState* state=nullptr;
    std::array<int,64> pins{};
    bool connected=false;
    uint32_t lastWorldDraw=0;
    bool disconnectGraceUsed=false;uint32_t graceStart=0;
    bool inspecting=false;int8_t inspected=-1;
    TargetingView targeting;
    BoundController() { pins.fill(HIGH); }
};
BoundController bound[NATIVE_CONTROLLER_CAPACITY];
struct MessageHistory { uint64_t next=1; char text[100][128]{}; };
MessageHistory messageHistory[NATIVE_CONTROLLER_CAPACITY];
void rememberMessage(uint8_t id,const char* text) {
    if(id>=NATIVE_CONTROLLER_CAPACITY || !bound[id].state)return;
    auto& history=messageHistory[id];
    std::snprintf(history.text[history.next%100],sizeof(history.text[0]),"%s",text?text:"");
    ++history.next;
}
std::string conditionSummary(const Character& character) {
    static const char* names[CONDITION_MAX]={"","Flat-footed","Poisoned","Slowing venom","Burning","Sleeping","Stunned","Paralyzed","Blinded","Confused","Frightened","Webbed","Blessed","Hasted","Blur","Mage armor","Barkskin","AC bonus","Attack bonus","Save bonus","Bull's Strength","Cat's Grace","Eagle's Splendor","Owl's Wisdom","Divine Favor","Shield of Faith","Heroism","Bane","Enfeebled","Slowed","Cursed","Diseased","Prone","Battle Cry","Grappled"};
    std::string result;
    for(unsigned i=0;i<character.conditions.count;++i){const auto type=character.conditions.conditions[i].type;
        if(type<=CONDITION_NONE || type>=CONDITION_MAX)continue;
        const char* name=names[type];
        if(!name) switch(type) {
            case CONDITION_FLYING: name="Flying"; break;
            case CONDITION_PIT_BOTTOM: name="Pit bottom"; break;
            case CONDITION_SHIELD: name="Shield"; break;
            case CONDITION_SICKENED: name="Sickened"; break;
            case CONDITION_LIFE_DRAIN: name="Life drain"; break;
            case CONDITION_ABERRATION_GRABBED: name="Grabbed"; break;
            case CONDITION_MENTAL_IMPAIRMENT: name="Mental impairment"; break;
            case CONDITION_BEHOLDER_ANTIMAGIC_FACING: name="Antimagic"; break;
            case CONDITION_ABOLETH_DOMINATED: name="Dominated"; break;
            case CONDITION_BEARS_ENDURANCE: name="Bear's Endurance"; break;
            case CONDITION_FOXS_CUNNING: name="Fox's Cunning"; break;
            case CONDITION_PROTECTION_FROM_EVIL: name="Protection from Evil"; break;
            case CONDITION_POTION_INVISIBLE: name="Invisible"; break;
            case CONDITION_WATER_BREATHING: name="Water Breathing"; break;
            default: name="Effect"; break;
        }
        if(!result.empty())result+=", ";result+=name;}
    return result;
}
std::string roomLabel(uint8_t id) {
    if(gameState==GAME_TOWN)return "Town";
    if(gameState==GAME_DUNGEON){const auto room=pfme::runtime::nativeActorRoom(id);return room==NO_ROOM?"Dungeon (not entered)":"Dungeon room "+std::to_string(unsigned(room)+1);}
    if(gameState==GAME_FOREST)return "Forest";
    return "";
}
pfme::runtime::BrowserCharacterView characterView(uint8_t id) {
    pfme::runtime::BrowserCharacterView view;const Entity* actor=pfme::runtime::nativeActor(id);const Character& c=actor?actor->character:player;
    view.name=c.name;view.characterClass=pfme::partyCharacterClassName(c.characterClass);view.level=c.level;
    view.totalXp=c.xp;view.nextLevelXp=c.level>=MAX_CHARACTER_LEVEL?0:getExperienceForLevel(c.level+1);view.gold=c.inventory.gold;
    view.hp=c.health.currentHP;view.maxHp=c.health.maxHP;view.mp=c.magic.currentMP;view.maxMp=c.magic.maxMP;
    view.armorClass=getArmorClass(c);view.speed=getEffectiveSpeed(c);view.inCombat=combat.active;
    view.movementRemaining=actor?actor->turn.movementRemaining:0;
    view.strength=getEffectiveAbilityScore(c,ABILITY_STRENGTH);
    view.dexterity=getEffectiveAbilityScore(c,ABILITY_DEXTERITY);
    view.constitution=getEffectiveAbilityScore(c,ABILITY_CONSTITUTION);
    view.intelligence=getEffectiveAbilityScore(c,ABILITY_INTELLIGENCE);
    view.wisdom=getEffectiveAbilityScore(c,ABILITY_WISDOM);
    view.charisma=getEffectiveAbilityScore(c,ABILITY_CHARISMA);
    view.meleeWeapon=getEquippedItemName(c,SLOT_MELEE_WEAPON);view.rangedWeapon=getEquippedItemName(c,SLOT_RANGED_WEAPON);
    view.armor=getEquippedItemName(c,SLOT_ARMOR);view.shield=getEquippedItemName(c,SLOT_SHIELD);
    view.conditions=conditionSummary(c);view.room=roomLabel(id);return view;
}
void tickAudioClock(uint32_t elapsed) {
    for(uint32_t tick=0;tick<elapsed;++tick) {
        ++nowMs;++audioMs;
        for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)
            if(bound[id].state)pfme::runtime::updateControllerAudio(id,audioMs);
    }
}
}
unsigned long millis() { return nowMs; }
// Native display delays are virtualized for gameplay. The audio hardware
// timeline advances only from outer elapsed ticks, never once per drawing call.
void delay(unsigned long elapsed) {nowMs+=static_cast<uint32_t>(elapsed);}
uint32_t esp_random() { return static_cast<uint32_t>(rng()); }
void randomSeed(unsigned long seed) { rng.seed(static_cast<uint32_t>(seed)); }
long random(long upper) { return upper<=0?0:static_cast<long>(esp_random()%static_cast<uint32_t>(upper)); }
long random(long lower,long upper) { return upper<=lower?lower:lower+random(upper-lower); }
int digitalRead(int pin) { return pin>=0 && pin<64?pins[pin]:HIGH; }
void digitalWrite(int pin,int value) { if(pin>=0 && pin<64) pins[pin]=value; }
void pinMode(int pin,int mode) { if(mode==INPUT_PULLUP) digitalWrite(pin,HIGH); }
namespace pfme { namespace runtime {
namespace {
struct CombatEventRecord {
    uint32_t at=0,encounter=0,turn=0;
    char kind[20]{},actor[16]{},detail[40]{};
};
constexpr uint32_t COMBAT_EVENT_CAPACITY=16;
struct CombatEventHistory {
    CombatEventRecord entries[COMBAT_EVENT_CAPACITY]{};
    uint32_t next=0,lastWatchdogAt=0;
    char lastWatchdogReason[64]{};
};
CombatEventHistory combatEvents[NATIVE_WORLD_CAPACITY]{};
std::string combatEntityId(const Entity* entity) {
    if (!entity) return {};
    if (entity->type==ENTITY_PLAYER) return "p:"+std::to_string(entity->nativeControllerID);
    const uint8_t room=nativeEntityRoom(entity);
    uint8_t count=0;const Entity* entries=nativeAdminRoomEntities(room,count);
    if(!entries&&room==NATIVE_FOREST_ROOM)
        entries=getActiveMapEntities(count);
    for(uint8_t i=0;entries&&i<count;++i)if(entries+i==entity)
        return "m:"+std::to_string(room)+":"+std::to_string(i)+":"+
            std::to_string(entity->adminEntitySerial);
    return {};
}
}
void recordNativeCombatEvent(const char* kind,const Entity* actor,const char* detail) {
    if(!nativeRoomsActive())return;
    auto& history=combatEvents[nativeWorldIndex()];
    auto& record=history.entries[history.next++%COMBAT_EVENT_CAPACITY];
    record.at=nowMs;record.encounter=combat.encounterSerial;record.turn=combat.turnSerial;
    const std::string actorId=combatEntityId(actor);
    std::snprintf(record.kind,sizeof(record.kind),"%s",kind?kind:"");
    std::snprintf(record.actor,sizeof(record.actor),"%s",actorId.c_str());
    std::snprintf(record.detail,sizeof(record.detail),"%s",detail?detail:"");
    if(kind&&std::strcmp(kind,"watchdog")==0){
        history.lastWatchdogAt=nowMs;
        std::snprintf(history.lastWatchdogReason,sizeof(history.lastWatchdogReason),"%s",detail?detail:"");
    }
}
void initialize(uint32_t seed) {
    if(initialized) throw std::logic_error("Only one production runtime per process");
    initialized=true; pins.fill(HIGH); randomSeed(seed);
    if(!tft.getBuffer()) throw std::runtime_error("Display allocation failed");
    setup(); loop();
}
namespace {
void synchronizeCombatViews() {
    if(hadCombat!=combat.active) {
        for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)if(nativeControllerWorld(id)==nativeWorldIndex())bound[id].targeting=TargetingView{};
        hadCombat=combat.active;
    }
}
void renderController() {
    updateCurrentBellVisuals();
    pfme::perf::Scope measured(pfme::perf::metrics.render[selected<NATIVE_CONTROLLER_CAPACITY?selected:0]);
    // Other actors dirty the shared world, not this observer's private tile
    // cache. Refresh each live map at 20 Hz; input/UI redraws remain immediate.
    if(multiController && isValidController(selected) && (gameState==GAME_DUNGEON || gameState==GAME_FOREST) &&
       !menuState.isOpen &&
       uint32_t(nowMs-bound[selected].lastWorldDraw)>=50) {
        bound[selected].lastWorldDraw=nowMs;
        backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;needsRedraw=true;
    }
    refreshNativePartyMenu();
    updateMonsterVisibility();updateElementalVisualEffect();updateEntityActionPoses();updateGameMessage();updateTownRest();updateEnvironmentalTorchAnimation();
    if(needsRedraw)refreshDisplay();
    if(gameState==GAME_START && !menuState.isOpen)drawStartAnimation();
}
void inputStep() {
    if(!multiController) {loop();return;}
    const auto owner=selected;
    WorldEventScope scope((gameState==GAME_DUNGEON || gameState==GAME_FOREST) && !menuState.isOpen && !isCharacterSheetVisible() && !isInventoryMenuOpen() && !combat.inspecting);
    if(!isCurrentRiddlemanDoorOpening())handleButtons();
    synchronizeCombatViews();
    if(selected!=owner)selectController(owner);
    renderController();
}
void storeController() {
    if(!isValidController(selected) || !bound[selected].state)return;
    auto* actor=nativeActor(selected);
    bound[selected].state->character=actor && (gameState==GAME_DUNGEON || gameState==GAME_FOREST)?actor->character:player;
    bound[selected].state->viewRoom=dungeon.currentRoom;
    bound[selected].state->facing=moveDirection;
    bound[selected].pins=pins;
    bound[selected].state->input=productionButtonState();
    bound[selected].state->creation=productionCreationState();
    bound[selected].state->menu=menuState;
    bound[selected].inspecting=combat.inspecting;bound[selected].inspected=combat.inspectedEntityIndex;
    if(!combat.active)bound[selected].targeting={combat.attackType,combat.selectedTargetIndex,combat.openingAttackTargeting,
        combat.selectedAbility,combat.selectedAbilityFromScroll,combat.selectedAbilityScroll,
        combat.selectedAbilityX,combat.selectedAbilityY,combat.selectedAbilityDirection,combat.selectedAbilityDamageType};
}
}
PlayerID selectedController() {return selected;}
bool nativeRoomsActive() {return multiController;}
uint32_t worldTime() {return nowMs;}
void recordBrowserMessage(uint8_t id,const char* text){rememberMessage(id,text);}
bool controllerBound(uint8_t id){return id<NATIVE_CONTROLLER_CAPACITY && bound[id].state;}
bool controllerConnected(uint8_t id){return id<NATIVE_CONTROLLER_CAPACITY && bound[id].state && bound[id].connected;}
bool browserPresentation(uint8_t id,uint64_t since,BrowserPresentation& out) {
    if(!isValidController(id)||!bound[id].state||!selectController(id))return false;
    out=BrowserPresentation{};out.character=characterView(id);
    const auto& history=messageHistory[id];out.messageCursor=history.next-1;
    const uint64_t oldest=history.next>100?history.next-100:1;
    const uint64_t safeCursor=std::min(since,history.next-1);
    out.messageGap=safeCursor+1<oldest;
    const uint64_t first=std::max(safeCursor+1,oldest);
    for(uint64_t sequence=first;sequence<history.next;++sequence)out.messages.push_back({sequence,history.text[sequence%100]});
    PartySnapshot party;
    if(nativePartySnapshot(id,party))for(const auto& member:party.members)if(member.occupied){
        BrowserPartyMemberView item;item.name=member.profile.displayName;item.characterClass=partyCharacterClassName(member.profile.characterClass);item.level=member.profile.level;
        item.connection=member.connected?"Connected":"Disconnected";item.room=partyLocationName(member.location);
        for(uint8_t candidate=0;candidate<NATIVE_CONTROLLER_CAPACITY;++candidate){
            if(nativePartyPlayerID(candidate)!=member.player)continue;
            PartySnapshot other;if(!nativePartySnapshot(candidate,other)||other.id.high!=party.id.high||other.id.low!=party.id.low)continue;
            if(!selectController(candidate))continue;
            const auto view=characterView(candidate);item.name=view.name;item.characterClass=view.characterClass;item.level=view.level;
            item.hp=view.hp;item.maxHp=view.maxHp;item.mp=view.mp;item.maxMp=view.maxMp;item.conditions=view.conditions;item.room=view.room;
            if(!member.connected)item.connection=controllerBound(candidate)?"Reconnecting":"Disconnected";
            break;
        }
        out.party.push_back(std::move(item));
    }
    selectController(id);return true;
}
bool adminEditCharacter(uint8_t id,const std::string& field,uint32_t value) {
    if(!isValidController(id)||!bound[id].connected||!selectController(id))return false;
    Entity* actor=nativeActor(id);
    Character& character=actor?actor->character:player;
    if(field=="hp") {
        if(character.state!=STATE_ALIVE&&character.state!=STATE_UNCONSCIOUS)return false;
        // Zero HP is only valid for an already unconscious character; setting
        // an alive combatant to zero here would bypass defeat processing.
        if(value>static_cast<uint32_t>(character.health.maxHP)||
           (value==0&&character.state==STATE_ALIVE))return false;
    }else if(field=="mp") {
        if(value>static_cast<uint32_t>(character.magic.maxMP))return false;
    }else if(field!="gold")return false;
    const Character before=character;
    if(field=="hp") {character.health.currentHP=static_cast<int>(value);updateCharacterStateFromHP(character);}
    else if(field=="mp")character.magic.currentMP=static_cast<int>(value);
    else character.inventory.gold=value;
    if(actor)player=character;
    bound[id].state->character=character;
    if(!flushAccountCharacter(id)) {
        character=before;player=before;bound[id].state->character=before;return false;
    }
    recordBrowserMessage(id,"An administrator updated your character.");
    needsRedraw=true;renderController();storeController();return true;
}
bool adminCharacterDetails(uint8_t id,AdminCharacterDetails& out) {
    if(!isValidController(id)||!bound[id].connected||!selectController(id))return false;
    const Entity* actor=nativeActor(id);const Character& c=actor?actor->character:player;
    out=AdminCharacterDetails{};out.character=characterView(id);
    out.baseAbilities[0]=c.abilities.strength;out.baseAbilities[1]=c.abilities.dexterity;
    out.baseAbilities[2]=c.abilities.constitution;out.baseAbilities[3]=c.abilities.intelligence;
    out.baseAbilities[4]=c.abilities.wisdom;out.baseAbilities[5]=c.abilities.charisma;
    out.bab=getBaseAttackBonus(c.characterClass,c.level);
    out.fortitude=getFortitudeSave(c);out.reflex=getReflexSave(c);out.will=getWillSave(c);
    out.meleeAttack=getMeleeAttackBonus(c);out.rangedAttack=getRangedAttackBonus(c);
    const auto append=[&](std::vector<AdminItemView>& rows,uint8_t slot,const ItemInstance& instance,uint8_t quantity){
        AdminItemView row;row.slot=slot;row.itemId=static_cast<uint8_t>(instance.itemID);
        row.quantity=quantity;row.enhancement=instance.enhancementBonus;row.properties=instance.weaponProperties;
        const Item* definition=getItem(instance.itemID);
        char name[80]{};formatItemInstanceName(instance,name,sizeof(name));row.name=name;
        if(definition){row.description=definition->description?definition->description:"";row.stackable=definition->stackable;
            row.equippable=isSupportedEquipmentSlot(getEquipmentSlot(instance.itemID));}
        rows.push_back(std::move(row));
    };
    for(uint8_t slot=0;slot<c.inventory.itemCount;++slot)
        append(out.inventory,slot,c.inventory.slots[slot].item,c.inventory.slots[slot].quantity);
    for(uint8_t slot=0;slot<NUM_EQUIPMENT_SLOTS;++slot)if(isSupportedEquipmentSlot(static_cast<EquipmentSlot>(slot)))
        append(out.equipment,slot,c.equipment.equipped[slot],c.equipment.equipped[slot].itemID==ITEM_NONE?0:1);
    return true;
}
bool adminMutateCharacter(uint8_t id,const AdminMutation& m,std::string& error) {
    error="InvalidRequest";
    if(!isValidController(id)||!bound[id].connected||!selectController(id)){error="CharacterUnavailable";return false;}
    Entity* actor=nativeActor(id);Character& live=actor?actor->character:player;
    Character changed=live;
    const bool itemOperation=m.operation.rfind("item_",0)==0;
    if(combat.active && (itemOperation||m.operation=="level"||m.operation=="xp"||
                         m.operation=="str"||m.operation=="dex"||m.operation=="con"||
                         m.operation=="int"||m.operation=="wis"||m.operation=="cha")) {
        error="CombatBusy";return false;
    }
    if(m.operation=="level"||m.operation=="xp") {
        if(changed.level<1||changed.level>MAX_CHARACTER_LEVEL||
           getLevelForExperience(changed.xp)!=changed.level){error="InvalidProgressionState";return false;}
        if(m.operation=="level") {
            if(m.value<1||m.value>MAX_CHARACTER_LEVEL){error="InvalidValue";return false;}
            if(m.value<changed.level){error="UnsafeLevelDecrease";return false;}
            if(getLevelForExperience(changed.xp)>m.value){error="InvalidProgressionState";return false;}
            if(m.value>changed.level) {
                const uint32_t threshold=getExperienceForLevel(static_cast<uint8_t>(m.value));
                awardExperience(changed,threshold>changed.xp?threshold-changed.xp:0);
                if(changed.level!=m.value){error="InvalidProgressionState";return false;}
            }
        }else {
            if(getLevelForExperience(m.value)<changed.level){error="UnsafeLevelDecrease";return false;}
            if(m.value>=changed.xp)awardExperience(changed,m.value-changed.xp);
            else changed.xp=m.value; // A reduction within the same level changes no milestones.
            if(changed.level!=getLevelForExperience(changed.xp)){error="InvalidProgressionState";return false;}
        }
    }else if(m.operation=="str"||m.operation=="dex"||m.operation=="con"||
             m.operation=="int"||m.operation=="wis"||m.operation=="cha") {
        if(m.value<1||m.value>40){error="InvalidValue";return false;}
        uint8_t* score=m.operation=="str"?&changed.abilities.strength:
                       m.operation=="dex"?&changed.abilities.dexterity:
                       m.operation=="con"?&changed.abilities.constitution:
                       m.operation=="int"?&changed.abilities.intelligence:
                       m.operation=="wis"?&changed.abilities.wisdom:&changed.abilities.charisma;
        *score=static_cast<uint8_t>(m.value);
        if(m.operation=="con") {
            changed.health.maxHP=getMaxHP(changed);
            if(changed.health.maxHP<1){error="InvalidValue";return false;}
            updateCharacterStateFromHP(changed);
        }
        if(m.operation=="int"||m.operation=="wis"){
            refreshCharacterMagicProgression(changed);
            if(changed.magic.maxMP<0||changed.magic.currentMP<0){error="InvalidValue";return false;}
        }
        if(m.operation=="cha" && changed.characterClass==CLASS_CLERIC) {
            changed.classAbilities.channelEnergyMax=getMaxChannelEnergyUses(changed);
            if(changed.classAbilities.channelEnergyCurrent>changed.classAbilities.channelEnergyMax)
                changed.classAbilities.channelEnergyCurrent=changed.classAbilities.channelEnergyMax;
        }
    }else if(itemOperation) {
        if(m.operation=="item_add") {
            if(m.value==0||m.value>=ITEM_COUNT||m.quantity==0){error="InvalidItem";return false;}
            const ItemID idToAdd=static_cast<ItemID>(m.value);
            if(!isValidItemInstance(makeItemInstance(idToAdd))){error="InvalidItem";return false;}
            const bool added=isUniqueWeapon(idToAdd)?
                (m.quantity==1&&grantUniqueWeapon(changed,idToAdd)):
                addInventoryItem(changed.inventory,makeItemInstance(idToAdd),m.quantity);
            if(!added){error="InventoryFullOrDuplicate";return false;}
        }else {
            const ItemInstance expected{static_cast<ItemID>(m.itemId),m.enhancement,m.properties};
            if(m.operation=="item_unequip") {
                if(m.slot>=NUM_EQUIPMENT_SLOTS||!isSupportedEquipmentSlot(static_cast<EquipmentSlot>(m.slot))||
                   changed.equipment.equipped[m.slot]!=expected){error="StaleItem";return false;}
                if(!unequipItem(changed,static_cast<EquipmentSlot>(m.slot))){error="InventoryFull";return false;}
            }else {
                if(m.slot>=changed.inventory.itemCount||changed.inventory.slots[m.slot].item!=expected||
                   !isValidItemInstance(expected)){error="StaleItem";return false;}
                const auto& slot=changed.inventory.slots[m.slot];
                if(m.operation=="item_remove") {
                    if(m.quantity==0||m.quantity>slot.quantity||
                       !removeInventoryItem(changed.inventory,expected,m.quantity)){error="InvalidQuantity";return false;}
                }else if(m.operation=="item_quantity") {
                    const Item* definition=getItem(expected.itemID);
                    if(!definition||!definition->stackable||m.quantity==0){error="InvalidQuantity";return false;}
                    if(m.quantity>slot.quantity) {
                        if(!addInventoryItem(changed.inventory,expected,m.quantity-slot.quantity)){error="InventoryFullOrDuplicate";return false;}
                    }else if(m.quantity<slot.quantity) {
                        if(!removeInventoryItem(changed.inventory,expected,slot.quantity-m.quantity)){error="InvalidQuantity";return false;}
                    }
                }else if(m.operation=="item_equip") {
                    const EquipResult result=equipItemWithResult(changed,expected);
                    if(result!=EQUIP_SUCCESS){error=result==EQUIP_TWO_HANDED_CONFLICT?"EquipmentConflict":"EquipUnavailable";return false;}
                }else return false;
            }
        }
    }else return false;
    const Character before=live;live=changed;if(actor)player=changed;bound[id].state->character=changed;
    if(!flushAccountCharacter(id)){
        live=before;player=before;bound[id].state->character=before;error="SaveFailed";return false;
    }
    recordBrowserMessage(id,"An administrator updated your character.");
    needsRedraw=true;renderController();storeController();error.clear();return true;
}
bool adminMap(uint8_t id,uint8_t requestedRoom,AdminMapView& out,std::string& error){
    if(!isValidController(id)||!bound[id].connected||!selectController(id)||
       gameState!=GAME_DUNGEON||!dungeon.runActive||!nativeActor(id)){
        error="DungeonUnavailable";return false;
    }
    const uint8_t actorRoom=nativeActorRoom(id);
    const uint8_t room=requestedRoom==UINT8_MAX?actorRoom:requestedRoom;
    uint8_t count=0;const Entity* entities=nativeAdminRoomEntities(room,count);
    if(room>=dungeon.roomCount||!entities){error="RoomUnavailable";return false;}
    out=AdminMapView{};out.room=room;out.actorRoom=actorRoom;
    out.encounterLevel=dungeon.encounterLevel;
    out.roomType=static_cast<uint8_t>(dungeon.rooms[room].type);
    out.actorX=nativeActor(id)->x;out.actorY=nativeActor(id)->y;
    out.width=ROOM_WIDTH;out.height=ROOM_HEIGHT;
    for(uint8_t candidate=0;candidate<dungeon.roomCount;++candidate){
        uint8_t ignored=0;if(nativeAdminRoomEntities(candidate,ignored))out.rooms.push_back(candidate);
    }
    const DungeonRoom& current=dungeon.rooms[room];
    const auto& secret = current.secret;
    if (secret.kind != SECRET_NONE && secret.tile < ROOM_WIDTH * ROOM_HEIGHT) {
        const char* kind = secret.kind == SECRET_BRANCH ? "Secret passage" :
            secret.kind == SECRET_POOL ? "Underground pool" :
            secret.kind == SECRET_CACHE ? "Hidden cache" : "Environmental discovery";
        const char* state = secret.state == SECRET_HIDDEN ? "Concealed" :
            secret.state == SECRET_REVEALED ? "Revealed" : "Opened or collected";
        out.environment.push_back({uint8_t(secret.tile % ROOM_WIDTH),
            uint8_t(secret.tile / ROOM_WIDTH), 0, kind, state});
    }
    for (const auto& trap : current.traps) if (isEnvironmentalPit(trap)) {
        const char* state = trap.triggered ? "Open" : trap.disabled ? "Disabled" :
            trap.discovered ? "Revealed" : "Concealed";
        out.environment.push_back({uint8_t(trap.x), uint8_t(trap.y),
            getCollapsingPitDepthFeet(trap), getTrapDefinition(trap.id)->name, state});
    }
    for(uint8_t y=0;y<ROOM_HEIGHT;++y)for(uint8_t x=0;x<ROOM_WIDTH;++x){
        const TileType tile=current.map.tiles[y][x];
        out.tiles.push_back(static_cast<uint8_t>(tile));
        const bool trap=getTrapAt(current,x,y)!=nullptr;
        const bool furniture=getDungeonFurnitureAt(current,x,y)!=nullptr;
        const bool fountain=isHealingFountainTile(current,x,y);
        const bool floor=tile==TILE_FLOOR||tile==TILE_RUBBLE||tile==TILE_BARREL_DEBRIS;
        out.flags.push_back(static_cast<uint8_t>((floor&&!trap&&!furniture&&!fountain?1:0)|
            (trap?2:0)|(furniture?4:0)|(fountain?8:0)|(tile==TILE_DOOR?16:0)));
    }
    for(uint8_t index=0;index<count;++index){const Entity& e=entities[index];if(!e.active)continue;
        AdminMapEntity row;row.index=index;row.x=e.x;row.y=e.y;
        row.width=getEntityTileWidth(e);row.height=getEntityTileHeight(e);
        if(e.type==ENTITY_PLAYER){row.kind="player";row.name=e.character.name;row.controller=e.nativeControllerID;}
        else if(e.type==ENTITY_MONSTER){row.kind="monster";row.monsterId=static_cast<uint8_t>(e.monsterID);
            row.name=getEntityName(&e);row.entityId=combatEntityId(&e);row.adminPlaced=e.adminSpawned;
            row.alive=e.character.state==STATE_ALIVE&&e.character.health.currentHP>0;}
        else if(e.type==ENTITY_LOOT){row.kind="item";row.name="Loose loot";
            if(const InventorySlot* slot=getDroppedWorldItem(e)){
                row.itemId=static_cast<uint8_t>(slot->item.itemID);row.quantity=slot->quantity;
                char name[80]{};formatItemInstanceName(slot->item,name,sizeof(name));row.name=name;
                row.adminPlaced=e.adminPlaced;
            }}
        else if(e.type==ENTITY_CHEST){row.kind="chest";row.name="Chest";}
        else{row.kind="other";row.name="Object";}
        out.entities.push_back(std::move(row));
    }
    error.clear();return true;
}
bool adminMapAction(uint8_t id,const AdminMapMutation& m,std::string& error){
    if(!isValidController(id)||!bound[id].connected||!selectController(id)||
       gameState!=GAME_DUNGEON||!dungeon.runActive||!nativeActor(id)){
        error="DungeonUnavailable";return false;
    }
    if(menuState.isOpen||isInventoryMenuOpen()||isCharacterSheetVisible()){
        error="InteractionBusy";return false;
    }
    bool success=false;
    if(m.operation=="player_move")success=nativeAdminMovePlayer(dungeon,id,m.fromRoom,m.fromX,m.fromY,
        m.room,m.x,m.y,error);
    else if(m.operation=="monster_move")success=nativeAdminMoveMonster(dungeon,m.room,m.index,
        static_cast<MonsterID>(m.monsterId),m.fromX,m.fromY,m.x,m.y,error);
    else if(m.operation=="item_place"){
        uint8_t placedIndex=0;
        success=nativeAdminPlaceItem(dungeon,m.room,m.x,m.y,
            static_cast<ItemID>(m.itemId),m.quantity,placedIndex,error);
    }
    else if(m.operation=="item_remove")success=nativeAdminRemoveItem(dungeon,m.room,m.index,
        static_cast<ItemID>(m.itemId),m.x,m.y,error);
    else error="InvalidRequest";
    if(!success)return false;
    clearInteractionEntityReferences();
    backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;needsRedraw=true;
    renderController();storeController();error.clear();return true;
}
bool adminMonsterAction(uint8_t id,const AdminMonsterMutation& m,
                        AdminMonsterResult& out,std::string& error){
    out=AdminMonsterResult{};
    if(!isValidController(id)||!bound[id].connected||!selectController(id)||
       gameState!=GAME_DUNGEON||!dungeon.runActive||!nativeActor(id)){
        error="DungeonUnavailable";return false;
    }
    if(m.room>=dungeon.roomCount){error="RoomUnavailable";return false;}
    uint8_t count=0;const Entity* entries=nativeAdminRoomEntities(m.room,count);
    if(!entries){error="RoomUnavailable";return false;}
    if(menuState.isOpen||isInventoryMenuOpen()||isCharacterSheetVisible()||combat.inspecting){
        error="InteractionBusy";return false;
    }
    const unsigned world=nativeWorldIndex();
    if(combat.active){
        for(PlayerID peer=0;peer<NATIVE_CONTROLLER_CAPACITY;++peer)
            if(bound[peer].state&&bound[peer].connected&&nativeControllerWorld(peer)==world){
                selectController(peer);
                const bool busy=menuState.isOpen||isInventoryMenuOpen()||
                    isCharacterSheetVisible()||combat.inspecting;
                if(busy){selectController(id);error="InteractionBusy";return false;}
            }
        selectController(id);
    }
    if(m.operation=="spawn"||m.operation=="spawn_join"){
        const bool join=m.operation=="spawn_join";
        if(join){
            if(!combat.active){error="NoEncounter";return false;}
            uint8_t encounterRoom=NO_ROOM;
            for(uint8_t i=0;i<combat.combatantCount;++i){
                Entity* actor=combat.initiativeOrder[i];
                if(actor&&actor->type==ENTITY_MONSTER){encounterRoom=nativeEntityRoom(actor);break;}
            }
            if(encounterRoom==NO_ROOM&&getCurrentCombatant())
                encounterRoom=nativeEntityRoom(getCurrentCombatant());
            if(encounterRoom!=m.room){error="EncounterRoomMismatch";return false;}
        }else if(combat.active){error="EncounterActive";return false;}
        std::vector<Entity*> created;
        if(!nativeAdminSpawnMonsters(dungeon,m.room,m.x,m.y,
            static_cast<MonsterID>(m.monsterId),static_cast<MonsterVariant>(m.variant),
            m.quantity,join,created,error))return false;
        for(Entity* monster:created){
            out.created.push_back({combatEntityId(monster),getEntityName(monster),
                m.room,monster->x,monster->y});
            recordNativeCombatEvent(join?"admin_join":"admin_spawn",monster,
                join?"joined active encounter":"spawned in room");
        }
    }else if(m.operation=="remove"){
        if(m.entityId.empty()){error="StaleEntity";return false;}
        uint8_t index=UINT8_MAX;
        for(uint8_t i=0;i<count;++i)if(entries[i].active&&
            entries[i].type==ENTITY_MONSTER&&combatEntityId(&entries[i])==m.entityId){
            index=i;break;
        }
        if(index==UINT8_MAX){error="StaleEntity";return false;}
        const Entity& monster=entries[index];
        out.removed={m.entityId,getEntityName(&monster),m.room,monster.x,monster.y};
        if(!nativeAdminRemoveMonster(dungeon,m.room,index,
            monster.adminEntitySerial,error))return false;
        recordNativeCombatEvent("admin_remove",nullptr,"removed without rewards");
    }else if(m.operation=="start"){
        if(combat.active){error="EncounterActive";return false;}
        if(m.room!=nativeActorRoom(id)||m.selectedIds.empty()){
            error="EncounterRoomMismatch";return false;
        }
        std::vector<std::string> actual,selectedIds=m.selectedIds;
        for(uint8_t i=0;i<count;++i)if(entries[i].active&&
            entries[i].type==ENTITY_MONSTER&&
            entries[i].character.state==STATE_ALIVE&&
            entries[i].character.health.currentHP>0)
            actual.push_back(combatEntityId(&entries[i]));
        std::sort(actual.begin(),actual.end());
        std::sort(selectedIds.begin(),selectedIds.end());
        if(actual.empty()||actual!=selectedIds){error="StaleEncounterSelection";return false;}
        startCombat();
        if(!combat.active){error="EncounterStartFailed";return false;}
        recordNativeCombatEvent("admin_start",nullptr,"selected room encounter");
    }else{error="InvalidRequest";return false;}
    for(PlayerID peer=0;peer<NATIVE_CONTROLLER_CAPACITY;++peer)if(bound[peer].state&&
        nativeControllerWorld(peer)==world){
        selectController(peer);
        bound[peer].targeting=TargetingView{};
        bound[peer].inspecting=false;bound[peer].inspected=-1;
        combat.inspecting=false;combat.inspectedEntityIndex=-1;
        backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;
        needsRedraw=true;renderController();storeController();
    }
    selectController(id);out.encounterActive=combat.active;
    error.clear();return true;
}
void adminMonsterCatalog(uint16_t offset,std::vector<AdminMonsterDefinition>& out,
                         uint16_t& next){
    out.clear();next=UINT16_MAX;
    uint16_t cursor=offset;
    while(cursor<MONSTER_COUNT&&out.size()<20){
        const auto id=static_cast<MonsterID>(cursor++);
        const Monster* monster=getMonster(id);
        if(!monster||monster->hitDice==0)continue;
        Entity footprint{};
        if(!initializeMonsterDefinitionState(footprint,id))continue;
        AdminMonsterDefinition row;
        row.monsterId=static_cast<uint8_t>(id);row.name=monster->name;
        row.cr=static_cast<uint8_t>(monster->challengeRating);
        row.role=monster->isBoss?DUNGEON_MONSTER_BOSS:DUNGEON_MONSTER_NORMAL;
        row.width=getEntityTileWidth(footprint);
        row.height=getEntityTileHeight(footprint);
        row.theme="Unassigned / debug";
        for(unsigned themeId=ENCOUNTER_GOBLIN;themeId<=ENCOUNTER_SPIDER;++themeId){
            const auto candidate=static_cast<EncounterTheme>(themeId);
            const auto* definition=getDungeonThemeDefinition(candidate);
            if(!definition||!dungeonThemeContainsMonster(candidate,id))continue;
            row.themeId=static_cast<uint8_t>(candidate);
            row.theme=encounterThemeName(candidate);
            const DungeonMonsterPool pools[]={definition->common,definition->elite,
                definition->boss,definition->supporting};
            for(const auto& pool:pools)for(unsigned i=0;i<pool.count;++i)
                if(pool.entries[i].id==id){
                    if(row.minLevel==0||pool.entries[i].minimumLevel<row.minLevel)
                        row.minLevel=pool.entries[i].minimumLevel;
                    if(pool.entries[i].role==DUNGEON_MONSTER_BOSS||
                       (row.role!=DUNGEON_MONSTER_BOSS&&pool.entries[i].role>row.role))
                        row.role=pool.entries[i].role;
                }
            break;
        }
        row.variants.push_back(MONSTER_STANDARD);
        for(unsigned tier=MONSTER_VETERAN;tier<=MONSTER_LEGENDARY;++tier)
            if(monsterVariantEligible(id,static_cast<MonsterVariant>(tier),20))
                row.variants.push_back(static_cast<uint8_t>(tier));
        out.push_back(std::move(row));
    }
    if(cursor<MONSTER_COUNT)next=cursor;
}
bool adminCombat(uint8_t id,AdminCombatView& out,std::string& error) {
    if(!isValidController(id)||!bound[id].connected||!selectController(id)){
        error="CharacterUnavailable";return false;
    }
    out=AdminCombatView{};out.partyWorld=static_cast<uint8_t>(nativeWorldIndex());
    PartySnapshot party{};nativePartySnapshot(id,party);
    out.partyId=party.id.high||party.id.low?
        std::to_string(party.id.high)+":"+std::to_string(party.id.low):
        "solo:"+std::to_string(id);
    const auto& history=combatEvents[nativeWorldIndex()];
    out.lastWatchdogAt=history.lastWatchdogAt;
    out.lastWatchdogReason=history.lastWatchdogReason;
    const uint32_t used=std::min(history.next,COMBAT_EVENT_CAPACITY);
    for(uint32_t i=0;i<used;++i){const auto& row=history.entries[(history.next-used+i)%COMBAT_EVENT_CAPACITY];
        out.events.push_back({row.at,row.encounter,row.turn,row.kind,row.actor,row.detail});
    }
    if(!combat.active){error.clear();return true;}
    out.active=true;out.encounter=combat.encounterSerial;out.turn=combat.turnSerial;
    out.turnStartedAt=combat.turnStartedAt;
    out.elapsedMs=combat.turnSerial?nowMs-combat.turnStartedAt:0;
    out.round=combat.combatRound;out.phase=static_cast<uint8_t>(combat.phase);
    out.currentIndex=combat.currentTurnIndex;
    Entity* current=getCurrentCombatant();out.actorId=combatEntityId(current);
    if(out.actorId.empty())out.actorId="none";
    out.actorMonster=current&&current->type==ENTITY_MONSTER;
    out.turnOwner=current&&current->type==ENTITY_PLAYER?
        "controller "+std::to_string(current->nativeControllerID):"server AI";
    out.watchdogArmed=out.actorMonster&&combat.enemyTurnWatchdog.armed&&
        combat.enemyTurnWatchdogActor==current;
    out.watchdogTimeoutMs=PFME_ENEMY_TURN_WATCHDOG_MS;
    out.watchdogHardLimitMs=PFME_ENEMY_TURN_HARD_LIMIT_MS;
    out.watchdogActiveMs=out.watchdogArmed?nowMs-combat.enemyTurnWatchdog.activeSince:0;
    out.watchdogPendingKind=out.watchdogArmed?combat.enemyTurnWatchdog.pendingKind:0;
    out.watchdogPendingMs=out.watchdogArmed&&out.watchdogPendingKind?
        nowMs-combat.enemyTurnWatchdog.pendingSince:0;
    unsigned hostiles=0;
    for(uint8_t i=0;i<combat.combatantCount;++i){const Entity* e=combat.initiativeOrder[i];
        if(!e)continue;
        AdminCombatantView row;row.entityId=combatEntityId(e);row.name=getEntityName(e);
        row.controller=e->type==ENTITY_PLAYER?e->nativeControllerID:INVALID_PLAYER_ID;
        row.monster=e->type==ENTITY_MONSTER;row.monsterId=static_cast<uint8_t>(e->monsterID);
        row.room=nativeEntityRoom(e);row.x=e->x;row.y=e->y;
        row.hp=e->character.health.currentHP;row.maxHp=e->character.health.maxHP;
        row.alive=e->active&&e->character.state==STATE_ALIVE&&row.hp>0;
        row.defeated=!row.alive;row.disconnected=!row.monster&&row.controller<NATIVE_CONTROLLER_CAPACITY&&
            !bound[row.controller].connected;
        row.unableToAct=!canCharacterAct(e->character);
        row.movement=e->turn.movementRemaining;row.standardAvailable=!e->turn.standardActionUsed;
        row.aiState=static_cast<uint8_t>(e->turn.monsterState);
        row.aware=e->awareOfPlayer;row.visible=e->visibleToPlayer;
        row.conditions=conditionSummary(e->character);
        out.order.push_back(std::move(row));
        if(isLivingHostileForCombat(*e))++hostiles;
    }
    out.canComplete=hostiles==0&&combat.phase==COMBAT_TURN&&
        !combat.attackResolutionPending&&!combat.abilityResolutionPending&&
        !isMonsterAttackResolving()&&combat.turnStartConditionPhase==TURN_START_CONDITION_NONE;
    out.inconsistent=combat.combatantCount==0||combat.currentTurnIndex>=combat.combatantCount||
        !current||out.actorId=="none";
    if(out.inconsistent)out.warning="Initiative has no valid current actor.";
    else if(hostiles==0&&!out.canComplete)out.warning="No living hostiles; pending resolution or initiative transition.";
    error.clear();return true;
}
bool adminCombatMonster(uint8_t id,const std::string& entityId,AdminAiView& out,std::string& error){
    AdminCombatView snapshot;
    if(!adminCombat(id,snapshot,error))return false;
    if(!snapshot.active){error="NoEncounter";return false;}
    Entity* monster=nullptr;
    for(uint8_t i=0;i<combat.combatantCount;++i){Entity* candidate=combat.initiativeOrder[i];
        if(candidate&&candidate->type==ENTITY_MONSTER&&combatEntityId(candidate)==entityId){monster=candidate;break;}
    }
    if(!monster){error="StaleEntity";return false;}
    out=AdminAiView{};out.available=true;out.entityId=entityId;
    out.name=getEntityName(monster);out.monsterId=static_cast<uint8_t>(monster->monsterID);
    out.aiState=static_cast<uint8_t>(monster->turn.monsterState);
    out.x=monster->x;out.y=monster->y;out.aware=monster->awareOfPlayer;
    out.movement=monster->turn.movementRemaining;
    out.standardAvailable=!monster->turn.standardActionUsed;
    out.moveAvailable=monster->turn.movementRemaining>0&&!monster->turn.moveActionUsed;
    out.inEncounter=isCombatParticipant(*monster);
    out.canAct=canCharacterAct(monster->character);
    out.detectionRange=COMBAT_DETECTION_RANGE;
    out.conditions=conditionSummary(monster->character);
    if(monster->monster){
        if(const Item* weapon=getItem(monster->monster->weapon))out.attacks=weapon->name;
        for(AbilityID ability:monster->monster->specialAbilities)if(ability!=ABILITY_NONE){
            if(!out.attacks.empty())out.attacks+=", ";out.attacks+=getAbilityName(ability);
        }
    }
    for(uint8_t i=0;i<monster->character.magic.knownAbilityCount;++i){
        if(i)out.spells+=", ";out.spells+=getAbilityName(monster->character.magic.knownAbilities[i]);
    }
    const uint8_t room=nativeEntityRoom(monster);
    const bool boundRoom=room<MAX_ROOMS?bindNativeWorldRoom(dungeon,room):
        room==NATIVE_FOREST_ROOM&&nativeActorRoom(id)==NATIVE_FOREST_ROOM;
    if(boundRoom){
        uint8_t count=0;Entity* entries=getActiveMapEntities(count);
        Entity* target=entries?getPlayerEntity(entries,count):nullptr;
        if(target){out.targetId=combatEntityId(target);out.targetX=target->x;out.targetY=target->y;
            out.targetValid=target->active&&target->character.state==STATE_ALIVE&&target->character.health.currentHP>0;
            out.distance=getEntityGridDistance(*monster,*target);
            out.lineOfSight=hasLineOfSightBetweenFootprintsAt(*monster,monster->x,monster->y,*target);
            out.targetDetected=monster->awareOfPlayer&&out.targetValid;
            out.pathAvailable=out.targetValid&&diagnoseMonsterMeleePath(monster,target);
        }
        bindNativeRoom(dungeon,id);
    }
    const auto& history=combatEvents[nativeWorldIndex()];
    for(uint32_t i=0;i<std::min(history.next,COMBAT_EVENT_CAPACITY);++i){
        const auto& event=history.entries[(history.next-1-i)%COMBAT_EVENT_CAPACITY];
        if(event.encounter!=combat.encounterSerial||entityId!=event.actor)continue;
        if(out.lastResult.empty()&&std::strcmp(event.kind,"ai_result")==0)out.lastResult=event.detail;
        if(out.lastAttempt.empty()&&std::strcmp(event.kind,"ai_attempt")==0)out.lastAttempt=event.detail;
    }
    error.clear();return true;
}
bool adminCombatAction(uint8_t id,const std::string& action,uint32_t encounter,uint32_t turn,
                       const std::string& actorId,bool confirmed,AdminCombatView& out,std::string& error){
    if(!adminCombat(id,out,error))return false;
    if(!combat.active){error="NoEncounter";return false;}
    const std::string actualActor=combatEntityId(getCurrentCombatant());
    if(combat.encounterSerial!=encounter||combat.turnSerial!=turn||
       (actualActor.empty()?"none":actualActor)!=actorId){error="StaleTurn";return false;}
    if(action=="force_end"){
        Entity* current=getCurrentCombatant();
        if(combat.phase!=COMBAT_TURN||!current||combat.attackResolutionPending||
           combat.abilityResolutionPending||isMonsterAttackResolving()||
           combat.turnStartConditionPhase!=TURN_START_CONDITION_NONE||
           combat.buletteLeapActive||combat.manticoreVolleyActive||
           combat.openingAttackInProgress||combat.attackType!=COMBAT_ATTACK_NONE||
           (current->type==ENTITY_PLAYER&&
            (menuState.isOpen||isInventoryMenuOpen()||combat.inspecting))){
            error="ResolutionPending";return false;
        }
        if(current->type==ENTITY_PLAYER&&!confirmed){error="ConfirmationRequired";return false;}
        recordNativeCombatEvent("admin_force_end",current,"turn forfeited");
        if(current->type==ENTITY_PLAYER){
            const PlayerID owner=current->nativeControllerID;
            if(!isValidController(owner)||!selectController(owner)){error="CharacterUnavailable";return false;}
            endPlayerTurn();selectController(id);
        }else{
            current->turn.moveActionUsed=true;current->turn.standardActionUsed=true;
            current->turn.movementRemaining=0;nextTurn();
        }
    }else if(action=="complete"){
        if(!out.canComplete){error="HostilesRemainOrResolutionPending";return false;}
        recordNativeCombatEvent("admin_complete",nullptr,"resolved empty encounter");
        if(!finishCombatIfNoHostiles()){error="HostilesRemainOrResolutionPending";return false;}
    }else if(action=="resync"){
        recordNativeCombatEvent("admin_resync",getCurrentCombatant(),"refresh client views");
    }else{error="InvalidRequest";return false;}
    const PlayerID original=selected;
    const unsigned world=nativeWorldIndex();
    for(PlayerID peer=0;peer<NATIVE_CONTROLLER_CAPACITY;++peer)if(bound[peer].state&&
        nativeControllerWorld(peer)==world){
        selectController(peer);backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;
        needsRedraw=true;renderController();storeController();
    }
    if(isValidController(original))selectController(original);
    return adminCombat(id,out,error);
}
void switchNativeWorldRandom(unsigned previous,unsigned next){worldRng[previous]=rng;rng=worldRng[next];}
uint32_t audioTime() {return multiController?audioMs:nowMs;}
void initializeControllers(uint32_t seed,bool socialParties) {
    initialize(seed);multiController=true;resetAccountCharacters();
    if(socialParties){for(unsigned i=0;i<NATIVE_WORLD_CAPACITY;++i)worldRng[i].seed(seed^(0x9e3779b9u*i));initializeNativeParties(seed);}
}
bool selectController(uint8_t id) {
    if(!multiController || !isValidController(id) || !bound[id].state)return false;
    if(selected==id)return true;
    storeController();
    saveNativeRoomView(dungeon);
    selectNativeWorld(nativeControllerWorld(id));
    if(isValidController(selected)) tft.exchangeSurface(bound[selected].state->surface);
    if(isValidController(selected))switchPresentation(selected,id);
    else loadPresentation(id);
    selected=id;selectAudioController(id);player=bound[id].state->character;pins=bound[id].pins;
    productionButtonState()=bound[id].state->input;
    productionCreationState()=bound[id].state->creation;
    menuState=bound[id].state->menu;
    combat.inspecting=bound[id].inspecting;combat.inspectedEntityIndex=bound[id].inspected;
    if(!combat.active) {
        const auto& view=bound[id].targeting;
        combat.attackType=view.attack;combat.selectedTargetIndex=view.target;combat.openingAttackTargeting=view.opening;
        combat.selectedAbility=view.ability;combat.selectedAbilityFromScroll=view.scroll;combat.selectedAbilityScroll=view.scrollItem;
        combat.selectedAbilityX=view.x;combat.selectedAbilityY=view.y;combat.selectedAbilityDirection=view.direction;combat.selectedAbilityDamageType=view.damage;
    }
    tft.exchangeSurface(bound[id].state->surface);
    bindNativeRoom(dungeon,id);
    return true;
}
bool bindController(uint8_t id,ControllerState& state) {
    if(!multiController || !isValidController(id))return false;
    if(bound[id].state && bound[id].state!=&state)return false;
    bound[id].state=&state;bound[id].connected=true;
    if(!selectController(id))return false;
    renderController();return true;
}
void setControllerConnected(uint8_t id,bool connected) {
    if(!selectController(id))return;
    releaseInputs();productionButtonState()=ButtonInputState{};resetButtonStates();
    bound[id].connected=connected;nativePartyConnection(id,connected);
    if(connected && (!combat.active || getCurrentCombatant()!=nativeActor(id))) {bound[id].disconnectGraceUsed=false;bound[id].graceStart=0;}
    storeController();
}
bool unbindController(uint8_t id) {
    if(!selectController(id) || combat.active || !flushAccountCharacter(id))return false;
    if(!retireNativePartyMember(id))return false;
    if(nativeActor(id) && !leaveNativeRoom(dungeon))return false;
    storeController();tft.exchangeSurface(bound[id].state->surface);
    resetNativePartyCharacter(id);Preferences::retireOwner(id);bound[id]=BoundController{};messageHistory[id]=MessageHistory{};selected=INVALID_PLAYER_ID;
    resetPresentation(id);retireNativeObserver(id);resetControllerAudio(id);resetAudioStream(id);selectAudioController(INVALID_PLAYER_ID);return true;
}
bool emergencyExitController(uint8_t id) {
    if(!multiController || !selectController(id) || gameState!=GAME_DUNGEON)return false;
    Entity* actor=nativeActor(id);
    if(!actor)return false;
    if(combat.active)emergencyRemovePlayerCombatant(*actor);
    if(!selectController(id))return false;
    if(!leaveNativeRoom(dungeon,true))return false;
    gameState=GAME_TOWN;townSelection=TOWN_STAY_HOME;
    closeMenu();closeTownHome();closeCharacterSheet();closeInventoryMenu();
    clearInteractionEntityReferences();releaseInputs();resetButtonStates();
    bound[id].targeting=TargetingView{};
    bound[id].disconnectGraceUsed=false;bound[id].graceStart=0;
    bool othersPresent=false;
    for(PlayerID peer=0;peer<NATIVE_CONTROLLER_CAPACITY;++peer)
        if(nativeControllerWorld(peer)==nativeWorldIndex() && nativeActor(peer))
            othersPresent=true;
    if(!othersPresent && !combat.active)resetNativeWorld();
    nativePartyReturnedToTown();
    backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;needsRedraw=true;
    setGameMessage("Emergency exit: returned to Town.");
    storeController();
    return saveEmergencyCharacter(id);
}
bool emergencyExitSingle() {
    if(multiController || gameState!=GAME_DUNGEON)return false;
    Entity* actor=getActiveMapPlayer();
    if(!actor)return false;
    player=actor->character;
    abortCombat();
    if(dungeon.runActive && !suspendDungeonRun(dungeon))return false;
    resetDungeonRun(dungeon);
    gameState=GAME_TOWN;townSelection=TOWN_STAY_HOME;
    closeMenu();closeTownHome();closeCharacterSheet();closeInventoryMenu();
    clearInteractionEntityReferences();releaseInputs();resetButtonStates();
    backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;needsRedraw=true;
    setGameMessage("Emergency exit: returned to Town.");
    return true;
}
bool controllerInput(uint8_t id,const std::string& action,bool down) {
    if(!isValidController(id) || !bound[id].connected || !selectController(id))return false;
    const bool result=input(action,down);storeController();return result;
}
const uint16_t* controllerPixels(uint8_t id) {
    if(!isValidController(id) || !bound[id].state)return nullptr;
    return id==selected?tft.getBuffer():bound[id].state->surface.getBuffer();
}
namespace {bool broadcastingAudio=false;}
bool broadcastNativeSound(SoundEffect sound) {
    if(!multiController || broadcastingAudio || !isValidController(selected))return false;
    // Encoder/menu feedback belongs to its controller, even when the input
    // also runs inside an authoritative world-event scope.
    if(sound>=SoundEffect::MENU_MOVE && sound<=SoundEffect::BUMP)return false;
    const bool roomSound=worldEvent || (gameState==GAME_DUNGEON &&
        (sound>=SoundEffect::WALK || sound==SoundEffect::DUNGEON_THEME || sound==SoundEffect::COMBAT_THEME ||
         sound==SoundEffect::BOSS_THEME || sound==SoundEffect::VICTORY_THEME));
    const auto room=nativeActorRoom(selected);
    if(!roomSound || room==NO_ROOM)return false;
    broadcastingAudio=true;
    for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)if(bound[id].state && nativeActorRoom(id)==room) {
        selectAudioController(id);playSound(sound);
    }
    selectAudioController(selected);broadcastingAudio=false;return true;
}
bool broadcastNativeTones(const uint16_t* frequencies,uint8_t count,uint16_t duration,uint16_t pause,AudioDuty duty,bool& result) {
    if(!multiController || broadcastingAudio || !isValidController(selected) || nativeActorRoom(selected)==NO_ROOM)return false;
    if(!frequencies || !count || count>MAX_RUNTIME_TONE_SEQUENCE || !duration)return false;
    std::array<uint16_t,MAX_RUNTIME_TONE_SEQUENCE> notes{};
    for(unsigned i=0;i<count;++i)notes[i]=frequencies[i];
    const auto room=nativeActorRoom(selected);broadcastingAudio=true;result=false;
    for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)if(bound[id].state && nativeActorRoom(id)==room) {
        selectAudioController(id);const bool accepted=playToneSequence(notes.data(),count,duration,pause,duty);if(id==selected)result=accepted;
    }
    selectAudioController(selected);broadcastingAudio=false;return true;
}
bool isNativeWorldEvent() {return multiController && worldEvent;}
bool broadcastNativeMessage(const char* text) {
    if(!isNativeWorldEvent() || !isValidController(selected))return false;
    const std::string message=text?text:"";const auto owner=selected,room=nativeActorRoom(owner);
    worldEvent=false;
    for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)
        if(bound[id].state && nativeControllerWorld(id)==nativeWorldIndex() &&
           (combat.active || nativeActorRoom(id)==room) && room!=NO_ROOM) {
            selectController(id);setGameMessage(message.c_str());
        }
    selectController(owner);worldEvent=true;return true;
}
void broadcastNativeItemUseMessage(const char* text) {
    WorldEventScope scope;
    setGameMessage(text);
}
namespace {
PlayerID combatController(Entity* entity) {
    if(!entity)return INVALID_PLAYER_ID;
    if(entity->type==ENTITY_PLAYER)return entity->nativeControllerID;
    auto* pending=combat.monsterAttackTarget;
    if(pending && pending->type==ENTITY_PLAYER && nativeEntityRoom(pending)==nativeEntityRoom(entity))return pending->nativeControllerID;
    const auto room=nativeEntityRoom(entity);int distance=std::numeric_limits<int>::max();PlayerID result=INVALID_PLAYER_ID;
    for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id) {
        auto* actor=nativeActor(id);
        if(!actor || !bound[id].state || nativeActorRoom(id)!=room || actor->character.state!=STATE_ALIVE)continue;
        const int candidate=getEntityGridDistance(*entity,*actor);
        if(candidate<distance){distance=candidate;result=id;}
    }
    return result;
}
void updateNativeCombat() {
    if(!combat.active)return;
    auto* current=getCurrentCombatant();const auto id=combatController(current);
    if(isValidController(id))selectController(id);
    WorldEventScope scope;
    if(checkEnemyTurnWatchdog()) {
        synchronizeCombatViews();
        if(isValidController(id))storeController();
        return;
    }
    if(!isValidController(id)) {
        if(current && current->type!=ENTITY_PLAYER && combat.phase==COMBAT_TURN)nextTurn();
        return;
    }
    if(current->type==ENTITY_PLAYER && combat.phase==COMBAT_TURN && combat.waitingForPlayer && !bound[id].connected) {
        auto& owner=bound[id];
        if(!owner.graceStart)owner.graceStart=nowMs;
        if(owner.disconnectGraceUsed || uint32_t(nowMs-owner.graceStart)>=15000) {
            owner.disconnectGraceUsed=true;endPlayerTurn();return;
        }
    }
    updateCombat();synchronizeCombatViews();storeController();
}
}
bool clearNativeMapEffects() {
    static bool clearing=false;
    if(!multiController || clearing || !isValidController(selected))return false;
    const auto owner=selected;clearing=true;bool found=false;
    if(gameState==GAME_FOREST){clearMapEffects();clearing=false;return true;}
    for(uint8_t room=0;room<dungeon.roomCount;++room)if(bindNativeWorldRoom(dungeon,room)) {
        found=true;clearMapEffects();updateCurrentDungeonRoomCompletion(dungeon);
    }
    if(!found)clearMapEffects();
    bindNativeRoom(dungeon,owner);clearing=false;return true;
}
bool clearNativeCombatMapEffects() {
    static bool clearing=false;
    if(!multiController || clearing || !isValidController(selected))return false;
    const auto owner=selected;clearing=true;bool found=false;
    if(gameState==GAME_FOREST){clearCombatMapEffects();clearing=false;return true;}
    bool participatingRooms[MAX_ROOMS]{};
    for(uint8_t index=0;index<combat.combatantCount;++index) {
        const auto room=nativeEntityRoom(combat.initiativeOrder[index]);
        if(room<MAX_ROOMS)participatingRooms[room]=true;
    }
    const auto ownerRoom=nativeActorRoom(owner);
    if(ownerRoom<MAX_ROOMS)participatingRooms[ownerRoom]=true;
    for(uint8_t room=0;room<dungeon.roomCount;++room)
      if(participatingRooms[room] && bindNativeWorldRoom(dungeon,room)) {
        found=true;clearCombatMapEffects();
        if(!combat.adminRemovedFinalHostile)updateCurrentDungeonRoomCompletion(dungeon);
    }
    if(!found)clearCombatMapEffects();
    bindNativeRoom(dungeon,owner);clearing=false;return true;
}
void scanNativeRoomAwareness() {
    const auto owner=selected,room=nativeActorRoom(selected);
    for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id) {
        auto* actor=nativeActor(id);
        if(!bound[id].state || !actor || nativeActorRoom(id)!=room || actor->character.state!=STATE_ALIVE)continue;
        selectController(id);uint8_t count=0;auto* entities=getActiveMapEntities(count);
        if(scanPlayerMonsterAwareness(actor,entities,count))break;
    }
    selectController(owner);
}
void prepareNativeCombatant(Entity* entity) {
    const auto id=combatController(entity);if(isValidController(id))selectController(id);
}
void tickNativeCombatRooms() {
    const auto owner=selected;bool visited[NATIVE_WORLD_CAPACITY][MAX_ROOMS+1]{};
    for(unsigned i=0;i<combat.combatantCount;++i) {
        const auto room=nativeEntityRoom(combat.initiativeOrder[i]);
        if(room==NO_ROOM || visited[nativeWorldIndex()][room])continue;visited[nativeWorldIndex()][room]=true;
        bool controllerFound=false;
        for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)if(bound[id].state && nativeActorRoom(id)==room) {
            selectController(id);controllerFound=true;break;
        }
        if(!controllerFound && room<MAX_ROOMS)bindNativeWorldRoom(dungeon,room);
        tickMapEffects();updateElementalTrapCharges();checkReinforcementAwareness();
    }
    selectController(owner);bindNativeRoom(dungeon,owner);
}
void advance(uint32_t elapsed) {
    if(!initialized) return;
    // Bounded 10 ms ticks preserve production timers and input debounce.
    elapsed=std::min(elapsed,100u);
    while(elapsed) { const auto step=std::min(elapsed,10u); if(multiController)tickAudioClock(step);else nowMs+=step; elapsed-=step;
        if(!multiController)loop();
        else {
            const auto original=selected;
            // One clock increment per world tick, independent of client count.
            bool visited[NATIVE_WORLD_CAPACITY][MAX_ROOMS+1]{};
            bool doorUpdated[NATIVE_WORLD_CAPACITY][MAX_ROOMS]{};
            for(uint8_t id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)if(bound[id].state) {
                selectController(id);
                const auto room=nativeActorRoom(id);
                if(gameState==GAME_DUNGEON && room<MAX_ROOMS && !doorUpdated[nativeWorldIndex()][room]) {
                    doorUpdated[nativeWorldIndex()][room]=true;
                    WorldEventScope scope;
                    updateCurrentRiddlemanDoorSequence(nowMs);
                }
                if(bound[id].connected && !isCurrentRiddlemanDoorOpening()){WorldEventScope inputScope((gameState==GAME_DUNGEON || gameState==GAME_FOREST) && !menuState.isOpen && !isCharacterSheetVisible() && !isInventoryMenuOpen() && !combat.inspecting);handleButtons();}
                if((gameState==GAME_DUNGEON || gameState==GAME_FOREST) && nativeActor(id) && nativeActor(id)->character.state==STATE_ALIVE && room<=MAX_ROOMS && !visited[nativeWorldIndex()][room]) {
                    visited[nativeWorldIndex()][room]=true;
                    WorldEventScope scope;
                    updateAwareness();updateElementalTrapCharges();updateMonsterIdleBehavior();
                    synchronizeCombatViews();
                }
                renderController();storeController();
            }
            bool combatUpdated[NATIVE_WORLD_CAPACITY]{};
            for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)if(bound[id].state && !combatUpdated[nativeControllerWorld(id)]) {
                selectController(id);combatUpdated[nativeWorldIndex()]=true;updateNativeCombat();
            }
            if(isValidController(original))selectController(original);
        }
     }
}
void releaseInputs() { pins[ENCODER_SW]=pins[BUTTON_A]=pins[BUTTON_B]=HIGH; }
bool input(const std::string& action,bool down) {
    if(!initialized) return false;
    if(action.size()==5 && action.compare(0,4,"key:")==0) {
        if(!isSupportedCharacterNameCharacter(action[4]))return false;
        // A valid key can arrive after the name fills or its UI closes. Treat
        // that as a harmless no-op, never a failed gameplay action/disconnect.
        if(down && textInputActive())appendCharacterNameCharacter(action[4]);
        return true;
    }
    if(action=="release") { releaseInputs(); inputStep(); return true; }
    if(action=="cw" || action=="ccw") {
        if(!down) return true;
        const int cw[]={2,0,1,3}, ccw[]={1,0,2,3};
        for(int phase: action=="cw"?cw:ccw) {
            pins[ENCODER_CLK]=(phase&2)?HIGH:LOW; pins[ENCODER_DT]=(phase&1)?HIGH:LOW; inputStep();
        }
        return true;
    }
    const int pin=action=="encoder"?ENCODER_SW:action=="a"?BUTTON_A:action=="b"?BUTTON_B:-1;
    if(pin<0) return false;
    pins[pin]=down?LOW:HIGH; inputStep(); return true;
}
bool textInputActive() { return gameState==GAME_CHARACTER_CREATION && isCharacterNameEntryActive(); }
const uint16_t* pixels() { return tft.getBuffer(); }
std::string diagnostic() {
    std::ostringstream out;
    out<<"state="<<int(gameState)<<" creation="<<int(getCharacterCreationState())<<" menu="<<menuState.isOpen<<" class="<<int(player.characterClass)<<" hp="<<player.health.currentHP;
    auto* p=getActiveMapPlayer();
    if(p) out<<" x="<<int(p->x)<<" y="<<int(p->y)<<" entity_hp="<<p->character.health.currentHP;
    if(gameState==GAME_DUNGEON) out<<" room="<<int(dungeon.currentRoom)<<" dir="<<int(moveDirection);
    out<<" combat="<<combat.active<<" message="<<getGameMessage();
    return out.str();
}
}}
