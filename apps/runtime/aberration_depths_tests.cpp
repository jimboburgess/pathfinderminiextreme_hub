#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/combatpolicy.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/monstervariants.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/corrosion.h"
#include "map/mapeffects.h"
#include "multiplayer/network_protocol.h"
#include "graphics/monstersprites.h"
#include "graphics/display.h"
#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void testDefinitions() {
    struct Row { MonsterID id; const char* name; uint8_t scores[6];
        uint8_t hd,bab,ac; int8_t fort,ref,will; uint8_t speed;
        ItemID weapon; ChallengeRating cr; const uint16_t* sprite; };
    const Row rows[] = {
        {MONSTER_LESSER_GRAY_OOZE,"Lesser Gray Ooze",{10,1,10,0,1,1},
         1,0,9,2,-3,-4,3,ITEM_PSEUDOPOD,CR_ONE_THIRD,
         lesserGrayOoze16x16},
        {MONSTER_LESSER_CHOKER,"Lesser Choker",{12,14,12,4,12,7},
         1,1,12,2,3,1,6,ITEM_TENTACLE,CR_ONE_HALF,
         lesserChoker16x16},
        {MONSTER_DARKMANTLE,"Darkmantle",{16,14,13,2,12,7},
         2,1,14,4,2,1,6,ITEM_TENTACLE,CR_ONE,
         darkmantle16x16}
    };
    check(MONSTER_GRAY_OOZE == 9 && MONSTER_CHOKER == 11 &&
          MONSTER_SPECTATOR == 12 && MONSTER_ANCIENT_LICH == 37 &&
          MONSTER_LESSER_GRAY_OOZE == 38 && MONSTER_LESSER_CHOKER == 39 &&
          MONSTER_DARKMANTLE == 40, "stable monster IDs");
    for (const Row& row : rows) {
        const Monster* definition = getMonster(row.id);
        check(definition && std::strcmp(definition->name,row.name)==0 &&
              definition->hitDice==row.hd && definition->baseAttack==row.bab &&
              definition->armorClass==row.ac &&
              definition->fortitude==row.fort &&
              definition->reflex==row.ref && definition->will==row.will &&
              definition->speed==row.speed && definition->weapon==row.weapon &&
              definition->challengeRating==row.cr &&
              definition->sprite==row.sprite &&
              definition->idleBehavior==IDLE_HIDE &&
              definition->walkSprite && definition->actionSprite &&
              definition->hitSprite, "D1 monster definition and poses");
        const AbilityScores& a=definition->abilities;
        check(a.strength==row.scores[0] && a.dexterity==row.scores[1] &&
              a.constitution==row.scores[2] &&
              a.intelligence==row.scores[3] && a.wisdom==row.scores[4] &&
              a.charisma==row.scores[5], "D1 ability scores");
        check(row.sprite[0]==0xF81F && row.sprite[255]==0xF81F,
              "RGB565 transparency key");
        Entity entities[1]{}; uint8_t count=0;
        Entity* spawned=spawnMonster(entities,count,row.id,4,4);
        check(spawned && getEntityArmorClass(*spawned)==row.ac &&
              spawned->character.health.maxHP>0 &&
              spawned->character.health.maxHP<=row.hd*8+row.hd,
              "normal HP and final AC");
        PersistentEntity packed{}; Entity restored{};
        check(packPersistentEntity(*spawned,packed) &&
              inflatePersistentEntity(packed,restored) &&
              restored.monsterID==row.id && restored.monster==definition &&
              restored.character.health.maxHP==spawned->character.health.maxHP,
              "stable ID and persistent instance");
    }
    check(getMonster(MONSTER_GRAY_OOZE)->naturalAcidSides==6 &&
          getMonster(MONSTER_LESSER_GRAY_OOZE)->naturalAcidSides==3 &&
          getMonster(MONSTER_CHOKER)->naturalAcidSides==0,
          "definition-driven natural acid");
    check(getMonster(MONSTER_GRAY_OOZE)->creatureType==CREATURE_OOZE &&
          getMonster(MONSTER_LESSER_GRAY_OOZE)->creatureType==CREATURE_OOZE &&
          getMonster(MONSTER_VIOLET_FUNGUS)->creatureType!=CREATURE_OOZE,
          "theme membership remains separate from creature traits");
}

void testRegistry() {
    const auto* theme=getDungeonThemeDefinition(ENCOUNTER_ABERRATION);
    check(theme && theme->generationWeight>0 &&
          theme->levelScaledEncounters &&
          std::strcmp(theme->displayName,"Aberration Depths")==0,
          "active existing theme");
    bool seen[3]={};
    for (uint8_t level=1; level<=5; ++level) {
        for (uint32_t roll=0; roll<256; ++roll) {
            for (uint8_t anchor=0; anchor<2; ++anchor) {
                const MonsterID id=getThemedMonster(ENCOUNTER_ABERRATION,
                    anchor,level,DUNGEON_ENCOUNTER_NORMAL,roll);
                check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,id) &&
                      getMonster(id)->challengeRating<=
                          dungeonEncounterCRLimit(level,
                              DUNGEON_ENCOUNTER_NORMAL,false),
                      "ordinary theme and CR ceiling");
                check(level>=2 || id!=MONSTER_GRAY_OOZE,
                      "Gray Ooze level gate");
                check(level>=3 || (id!=MONSTER_CHOKER &&
                      id!=MONSTER_VIOLET_FUNGUS &&
                      id!=MONSTER_DARKMANTLE && id!=MONSTER_SPECTATOR),
                      "level-three gate");
                check(anchor!=0 || id!=MONSTER_VIOLET_FUNGUS,
                      "mobile first anchor");
                seen[0] |= id==MONSTER_LESSER_GRAY_OOZE;
                seen[1] |= id==MONSTER_LESSER_CHOKER;
                seen[2] |= id==MONSTER_DARKMANTLE;
            }
            const MonsterID boss=getThemedBossMonster(
                ENCOUNTER_ABERRATION,0,level,roll);
            check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,boss),
                  "boss belongs to theme");
            check(level!=1 || boss==MONSTER_LESSER_CHOKER,
                  "level-one stronger introductory boss");
            check(level!=2 || boss==MONSTER_GRAY_OOZE,
                  "level-two Gray Ooze boss");
            check(level!=3 || boss==MONSTER_GRAY_OOZE,
                  "level-three Spectator respects CR ceiling");
            check(level<4 || boss==MONSTER_SPECTATOR,
                  "Spectator primary eligible boss");
            for (uint8_t escort=1; escort<3; ++escort) {
                const MonsterID escortId=getThemedBossMonster(
                    ENCOUNTER_ABERRATION,escort,level,roll);
                check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,
                    escortId), "same-theme escort");
                check(escortId!=MONSTER_DARKMANTLE,
                      "boss escorts avoid overlapping control sources");
            }
        }
    }
    check(seen[0] && seen[1] && seen[2],
          "new monsters receive selection opportunity");
    for(uint8_t level=3;level<=20;++level)
        for(uint32_t roll=0;roll<256;++roll) {
            const MonsterID support=getThemedMonster(ENCOUNTER_ABERRATION,
                1,level,DUNGEON_ENCOUNTER_NORMAL,roll);
            check(support!=MONSTER_CHOKER &&
                  support!=MONSTER_DARKMANTLE &&
                  support!=MONSTER_GIBBERING_MOUTHER &&
                  support!=MONSTER_CARRION_CRAWLER &&
                  support!=MONSTER_OTYUGH && support!=MONSTER_CHUUL &&
                  support!=MONSTER_CLOAKER &&
                  support!=MONSTER_INTELLECT_DEVOURER,
                  "regular second slot excludes control specialists");
            if(level<10) continue;
            check(support!=MONSTER_LESSER_GRAY_OOZE &&
                  support!=MONSTER_LESSER_CHOKER &&
                  getThemedMonster(ENCOUNTER_ABERRATION,0,level,
                      DUNGEON_ENCOUNTER_NORMAL,roll)!=
                      MONSTER_LESSER_GRAY_OOZE &&
                  getThemedMonster(ENCOUNTER_ABERRATION,0,level,
                      DUNGEON_ENCOUNTER_NORMAL,roll)!=
                      MONSTER_LESSER_CHOKER,
                  "introductory monsters stop filling level-ten rooms");
        }
    check(getThemedBossMonsterCount(ENCOUNTER_ABERRATION)==3,
          "one boss and two escorts");
    unsigned generated=0;
    for (uint32_t seed=1; seed<=120; ++seed) {
        player=Character{}; player.level=static_cast<uint8_t>(1+seed%5);
        gameState=GAME_TOWN; randomSeed(seed*137u);
        generateDungeon(dungeon);
        if (dungeon.encounterTheme!=ENCOUNTER_ABERRATION) continue;
        ++generated;
        unsigned bossMonsters=0;
        for (uint8_t room=0; room<dungeon.roomCount; ++room) {
            dungeon.currentRoom=room;
            check(loadRoom(dungeon,ENTRY_START),"aberration room load");
            unsigned roomMonsters=0, stationary=0;
            for (uint8_t i=0;i<dungeon.entityCount;++i) {
                const Entity& e=dungeon.entities[i];
                if (!e.active || e.type!=ENTITY_MONSTER) continue;
                ++roomMonsters;
                check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,
                    e.monsterID),"generated family");
                if (e.monster->idleBehavior==IDLE_STATIONARY) ++stationary;
            }
            if (dungeon.rooms[room].type==ROOM_BOSS) bossMonsters+=roomMonsters;
            if (roomMonsters>0)
                check(stationary<roomMonsters,"mobile enemy in encounter");
        }
        check(bossMonsters==3,"generated boss and escorts");
    }
    check(generated>=10,"aberration theme generation");
}

void testOozeTraitsAndAcid() {
    Entity ooze[1]{}; uint8_t count=0;
    Entity* target=spawnMonster(ooze,count,MONSTER_LESSER_GRAY_OOZE,4,4);
    check(target && !canSee(*target) &&
          !canReceiveCondition(target->character,CONDITION_POISONED) &&
          !canReceiveCondition(target->character,CONDITION_PARALYZED) &&
          !canReceiveCondition(target->character,CONDITION_FRIGHTENED) &&
          !canReceiveCondition(target->character,CONDITION_BLINDED) &&
          !canReceiveCondition(target->character,CONDITION_BANE) &&
          !isImmuneToCriticalHits(Entity{}) &&
          isImmuneToCriticalHits(*target),"sightless ooze immunities");
    Entity rogue{}; rogue.active=true; rogue.character.state=STATE_ALIVE;
    rogue.character.team=TEAM_PLAYER;
    rogue.character.characterClass=CLASS_ROGUE;
    addCondition(target->character,CONDITION_FLAT_FOOTED,0,1);
    check(!qualifiesForSneakAttack(rogue,*target),
          "ooze ignores precision damage");
    Character victim{};
    randomSeed(88);
    int weak=rollMonsterNaturalAcidDamage(*getMonster(
        MONSTER_LESSER_GRAY_OOZE),ITEM_PSEUDOPOD,victim);
    int strong=rollMonsterNaturalAcidDamage(*getMonster(
        MONSTER_GRAY_OOZE),ITEM_PSEUDOPOD,victim);
    check(weak>=1 && weak<=3 && strong>=1 && strong<=6,
          "1d3 and 1d6 natural acid");
    check(rollMonsterNaturalAcidDamage(*getMonster(MONSTER_CHOKER),
          ITEM_TENTACLE,victim)==0 &&
          rollMonsterNaturalAcidDamage(*getMonster(MONSTER_GRAY_OOZE),
          ITEM_LONGSWORD,victim)==0,"acid limited to designated natural hits");
    check(addEnergyResistance(victim,DAMAGE_ACID,10,3) &&
          rollMonsterNaturalAcidDamage(*getMonster(MONSTER_GRAY_OOZE),
              ITEM_PSEUDOPOD,victim)==0,"shared acid resistance");
    char text[64]; WeaponEnergyResult energy{}; energy.acidDamage=2;
    formatWeaponEnergySummary(energy,text,sizeof(text));
    check(std::strstr(text,"2 acid")!=nullptr,"acid combat message");
}

void testDarkmantleShroud() {
    Entity actors[4]{}; uint8_t count=0;
    Entity* source=spawnMonster(actors,count,MONSTER_DARKMANTLE,5,5);
    Entity* ally=spawnMonster(actors,count,MONSTER_LESSER_CHOKER,5,6);
    Entity* sightless=spawnMonster(actors,count,MONSTER_LESSER_GRAY_OOZE,6,5);
    Entity& victim=actors[count++]; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=7; victim.y=5; victim.character.state=STATE_ALIVE;
    victim.character.team=TEAM_PLAYER;
    check(source && ally && sightless &&
          tryDarkmantleShroud(*source,actors,count)==3 &&
          source->turn.standardActionUsed &&
          hasCondition(victim.character,CONDITION_BLINDED) &&
          hasCondition(ally->character,CONDITION_BLINDED) &&
          !hasCondition(sightless->character,CONDITION_BLINDED),
          "two-tile pulse affects both sighted teams, not sightless ooze");
    const Condition* blind=getCondition(victim.character,CONDITION_BLINDED);
    check(blind && blind->roundsRemaining==3,
          "three-round visual impairment");
    source->turn.standardActionUsed=false;
    source->turn.oncePerCombatAbilityUsed=false;
    check(tryDarkmantleShroud(*source,actors,count)==0 &&
          getCondition(victim.character,CONDITION_BLINDED)->roundsRemaining==3,
          "persisted use marker prevents recast and refresh");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*source,packed) &&
          inflatePersistentEntity(packed,restored) &&
          hasCondition(restored.character,
              CONDITION_DARKMANTLE_SHROUD_USED),
          "ability use persists with monster");
    tickConditions(victim.character);
    tickConditions(victim.character);
    tickConditions(victim.character);
    check(!hasCondition(victim.character,CONDITION_BLINDED),
          "visual impairment expires");
}

void testD2DefinitionsAndRegistry() {
    struct Row { MonsterID id; const char* name; uint8_t level;
        ChallengeRating cr; uint8_t hd,bab,ac,speed; };
    const Row rows[] = {
        {MONSTER_GIBBERING_MOUTHER,"Gibbering Mouther",5,CR_THREE,4,3,15,3},
        {MONSTER_CARRION_CRAWLER,"Carrion Crawler",6,CR_FOUR,6,4,17,8},
        {MONSTER_RUST_MONSTER,"Rust Monster",7,CR_FOUR,5,3,18,8},
        {MONSTER_OTYUGH,"Otyugh",8,CR_FIVE,6,4,19,4}
    };
    check(MONSTER_GIBBERING_MOUTHER==41 && MONSTER_CARRION_CRAWLER==42 &&
          MONSTER_RUST_MONSTER==43 && MONSTER_OTYUGH==44,
          "D2 IDs append without moving earlier IDs");
    for (const Row& row:rows) {
        const Monster* m=getMonster(row.id);
        check(m && std::strcmp(m->name,row.name)==0 &&
              m->challengeRating==row.cr && m->hitDice==row.hd &&
              m->baseAttack==row.bab && m->armorClass==row.ac &&
              m->speed==row.speed && m->walkSprite && m->actionSprite &&
              m->hitSprite, "D2 statistics and poses");
        check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,row.id),
              "D2 same-theme membership");
        for (uint8_t level=1;level<row.level;++level)
            for (uint32_t roll=0;roll<128;++roll)
                for (uint8_t anchor=0;anchor<2;++anchor)
                    check(getThemedMonster(ENCOUNTER_ABERRATION,anchor,
                        level,DUNGEON_ENCOUNTER_NORMAL,roll)!=row.id,
                        "D2 level gate");
    }
    check(getMonster(MONSTER_CARRION_CRAWLER)->naturalReachTiles==2 &&
          getMonster(MONSTER_CARRION_CRAWLER)->biteDamageSides==8 &&
          getMonster(MONSTER_OTYUGH)->naturalReachTiles==2 &&
          getMonster(MONSTER_OTYUGH)->primaryNaturalDamageSides==6 &&
          getMonster(MONSTER_CHOKER)->naturalReachTiles==2,
          "definition-driven reach and attack dice");
}

void testD2ContactAndGrab() {
    gameState=GAME_DUNGEON;
    dungeon.currentRoom=0; dungeon.roomCount=1;
    for (int y=0;y<ROOM_HEIGHT;++y)
        for (int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* crawler=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_CARRION_CRAWLER,5,5);
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=6; victim.y=5; victim.character.state=STATE_ALIVE;
    victim.character.team=TEAM_PLAYER;
    victim.character.health.currentHP=30;
    victim.character.health.maxHP=30;
    check(crawler && resolveAberrationContact(*crawler,victim,2,false,1,20)
          ==ABERRATION_APPLIED &&
          hasCondition(victim.character,CONDITION_PARALYZED),
          "crawler tentacle paralysis");
    const int duration=getCondition(victim.character,
        CONDITION_PARALYZED)->roundsRemaining;
    check(resolveAberrationContact(*crawler,victim,2,false,1,20)
          ==ABERRATION_NONE &&
          getCondition(victim.character,CONDITION_PARALYZED)->roundsRemaining
              ==duration, "paralysis cannot refresh indefinitely");
    removeCondition(victim.character,CONDITION_PARALYZED);
    dungeon.entityCount=0;
    Entity* otyugh=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_OTYUGH,5,5);
    Entity& held=dungeon.entities[dungeon.entityCount++];
    held=Entity{}; held.active=true; held.type=ENTITY_PLAYER;
    held.x=6; held.y=5; held.character.state=STATE_ALIVE;
    held.character.team=TEAM_PLAYER;
    held.character.health.currentHP=30;
    held.character.health.maxHP=30;
    check(otyugh && resolveAberrationContact(*otyugh,held,2,false,20,20)
          ==ABERRATION_APPLIED && getValidGrabber(held)==otyugh,
          "otyugh starts a source-tracked grab");
    const int hp=held.character.health.currentHP;
    check(applyAberrationConstriction(*otyugh)>0 &&
          held.character.health.currentHP<hp,
          "constriction at turn boundary");
    check(attemptEscapeAberrationGrab(held,100) &&
          !hasCondition(held.character,CONDITION_ABERRATION_GRABBED),
          "standard-action escape check releases victim");
    check(resolveAberrationContact(*otyugh,held,2,true,1,20)
          ==ABERRATION_APPLIED &&
          hasCondition(held.character,CONDITION_SICKENED),
          "otyugh bite applies temporary sickness");
}

void testChuul() {
    const Monster* m=getMonster(MONSTER_CHUUL);
    check(MONSTER_CHUUL==45 && m &&
          std::strcmp(m->name,"Chuul")==0 &&
          m->challengeRating==CR_SEVEN && m->hitDice==10 &&
          m->baseAttack==7 && m->armorClass==22 &&
          m->abilities.strength==24 && m->abilities.dexterity==12 &&
          m->abilities.constitution==19 && m->abilities.intelligence==10 &&
          m->abilities.wisdom==14 && m->abilities.charisma==5 &&
          m->fortitude==7 && m->reflex==4 && m->will==9 &&
          m->speed==6 && m->naturalReachTiles==2 &&
          m->primaryNaturalDamageDice==2 &&
          m->primaryNaturalDamageSides==6 &&
          m->walkSprite && m->actionSprite && m->hitSprite,
          "Chuul definition and 2d6 claws");
    check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,
          MONSTER_CHUUL),"Chuul theme membership");
    for(uint8_t level=1;level<10;++level)
        for(uint32_t roll=0;roll<256;++roll)
            check(getThemedMonster(ENCOUNTER_ABERRATION,0,level,
                DUNGEON_ENCOUNTER_NORMAL,roll)!=MONSTER_CHUUL &&
                getThemedBossMonster(ENCOUNTER_ABERRATION,0,level,
                    roll)!=MONSTER_CHUUL,"Chuul level gate");
    bool bossSeen=false;
    for(uint32_t roll=0;roll<4096;++roll)
        bossSeen |= getThemedBossMonster(ENCOUNTER_ABERRATION,0,10,
            roll)==MONSTER_CHUUL;
    check(bossSeen,"eligible level-ten Chuul boss is selectable");
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* chuul=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_CHUUL,5,5);
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=7; victim.y=5; victim.character.state=STATE_ALIVE;
    victim.character.team=TEAM_PLAYER;
    victim.character.health.currentHP=50;
    victim.character.health.maxHP=50;
    check(chuul && canMonsterReachTarget(*chuul,victim),
          "Chuul two-tile reach");
    check(resolveAberrationContact(*chuul,victim,4,false,20,20)
          ==ABERRATION_APPLIED && getValidGrabber(victim)==chuul &&
          !hasCondition(victim.character,CONDITION_PARALYZED),
          "successful Fortitude save resists Chuul paralysis but not grab");
    check(resolveAberrationContact(*chuul,victim,4,false,1,20)
          ==ABERRATION_GRABBED_PARALYZED &&
          hasCondition(victim.character,CONDITION_PARALYZED),
          "grabbed target fails DC19 paralysis save");
    const int duration=getCondition(victim.character,
        CONDITION_PARALYZED)->roundsRemaining;
    check(resolveAberrationContact(*chuul,victim,4,false,1,20)
          ==ABERRATION_NONE &&
          getCondition(victim.character,
              CONDITION_PARALYZED)->roundsRemaining==duration,
          "Chuul paralysis does not refresh");
    const int hp=victim.character.health.currentHP;
    check(applyAberrationConstriction(*chuul)>0 &&
          victim.character.health.currentHP<hp,
          "Chuul reuses turn-start constriction");
    releaseAberrationGrabsFrom(*chuul);
    check(!hasCondition(victim.character,CONDITION_ABERRATION_GRABBED),
          "Chuul release clears relationship");
}

void testCloaker() {
    const Monster* m=getMonster(MONSTER_CLOAKER);
    check(MONSTER_CLOAKER==46 && m &&
          std::strcmp(m->name,"Cloaker")==0 &&
          m->challengeRating==CR_FIVE && m->hitDice==6 &&
          m->baseAttack==4 && m->armorClass==19 &&
          m->abilities.strength==21 && m->abilities.dexterity==16 &&
          m->abilities.constitution==17 &&
          m->abilities.intelligence==14 &&
          m->abilities.wisdom==12 && m->abilities.charisma==14 &&
          m->fortitude==5 && m->reflex==5 && m->will==6 &&
          m->speed==6 && m->primaryNaturalDamageSides==6 &&
          m->idleBehavior==IDLE_HIDE && m->walkSprite &&
          m->actionSprite && m->hitSprite,
          "Cloaker definition and ambush pose");
    check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,
          MONSTER_CLOAKER),"Cloaker belongs to aberration theme");
    for(uint8_t level=1;level<9;++level)
        for(uint32_t roll=0;roll<256;++roll)
            check(getThemedMonster(ENCOUNTER_ABERRATION,0,level,
                DUNGEON_ENCOUNTER_NORMAL,roll)!=MONSTER_CLOAKER,
                "Cloaker level gate");
    bool selected=false;
    for(uint32_t roll=0;roll<4096;++roll)
        selected |= getThemedMonster(ENCOUNTER_ABERRATION,0,9,
            DUNGEON_ENCOUNTER_NORMAL,roll)==MONSTER_CLOAKER;
    check(selected,"level-nine Cloaker elite is selectable");
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* cloaker=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_CLOAKER,5,5);
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=6; victim.y=5; victim.character.state=STATE_ALIVE;
    victim.character.team=TEAM_PLAYER;
    victim.character.health.currentHP=40;
    victim.character.health.maxHP=40;
    check(cloaker && tryCloakerMoan(*cloaker,dungeon.entities,
          dungeon.entityCount)>=0 &&
          cloaker->turn.standardActionUsed &&
          hasCondition(cloaker->character,CONDITION_CLOAKER_MOAN_USED),
          "moan consumes standard action once");
    cloaker->turn.standardActionUsed=false;
    check(tryCloakerMoan(*cloaker,dungeon.entities,
          dungeon.entityCount)==-1,
          "moan cannot repeat in encounter");
    check(resolveAberrationContact(*cloaker,victim,2,false,20,20)
          ==ABERRATION_APPLIED && getValidGrabber(victim)==cloaker,
          "Cloaker engulfs using shared grab");
    const int hp=victim.character.health.currentHP;
    check(applyAberrationConstriction(*cloaker)>=1 &&
          victim.character.health.currentHP<hp,
          "engulf deals recurring 1d6");
    check(attemptEscapeAberrationGrab(victim,100) &&
          !hasCondition(victim.character,CONDITION_ABERRATION_GRABBED),
          "Escape Grab releases engulfed victim");
}

void testD2AuraAndCorrosion() {
    gameState=GAME_DUNGEON;
    dungeon.entityCount=0;
    Entity* mouther=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_GIBBERING_MOUTHER,5,5);
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=6; victim.y=5; victim.character.state=STATE_ALIVE;
    victim.character.team=TEAM_PLAYER;
    victim.character.health.currentHP=30;
    victim.character.health.maxHP=30;
    check(mouther && resolveGibbering(*mouther,victim,0,1)
          ==ABERRATION_APPLIED &&
          hasCondition(victim.character,CONDITION_CONFUSED),
          "gibbering Will save and confusion");
    const int duration=getCondition(victim.character,
        CONDITION_CONFUSED)->roundsRemaining;
    check(resolveGibbering(*mouther,victim,0,1)==ABERRATION_NONE &&
          getCondition(victim.character,CONDITION_CONFUSED)->roundsRemaining
              ==duration,"per-source aura reapplication guard");
    Character ooze{}; ooze.creatureType=CREATURE_OOZE;
    check(!canReceiveCondition(ooze,CONDITION_CONFUSED),
          "ooze mental immunity");
    check(tryMoutherGround(*mouther) &&
          hasCondition(mouther->character,CONDITION_MOUTHER_GROUND_USED) &&
          hasDifficultMapEffectAt(5,5),"temporary difficult ground");
    clearMapEffects();
    dungeon.entityCount=0;
    Entity* rust=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_RUST_MONSTER,5,5);
    Entity& fighter=dungeon.entities[dungeon.entityCount++];
    fighter=Entity{}; fighter.active=true; fighter.type=ENTITY_PLAYER;
    fighter.x=6; fighter.y=5; fighter.character.state=STATE_ALIVE;
    fighter.character.team=TEAM_PLAYER;
    fighter.character.equipment.equipped[SLOT_ARMOR]=
        {ITEM_CHAINMAIL,2,WEAPON_PROPERTY_MASTERWORK};
    fighter.character.equipment.equipped[SLOT_MELEE_WEAPON]=
        {ITEM_LONGSWORD,1,WEAPON_PROPERTY_MASTERWORK};
    EquipmentSlot affected=NUM_EQUIPMENT_SLOTS;
    check(rust && tryRustAntennae(*rust,fighter,20,1,&affected)
          ==CORROSION_APPLIED && affected==SLOT_ARMOR &&
          getEquipmentCorrosionPenalty(fighter.character,SLOT_ARMOR)==1 &&
          fighter.character.equipment.equipped[SLOT_ARMOR].enhancementBonus==2,
          "rust applies temporary armor penalty without changing magic");
    rust->turn.standardActionUsed=false;
    check(tryRustAntennae(*rust,fighter,20,1)==CORROSION_APPLIED &&
          getEquipmentCorrosionPenalty(fighter.character,SLOT_ARMOR)==2,
          "corrosion cap per item");
    fighter.character.equipment.equipped[SLOT_ARMOR]=
        makeItemInstance(ITEM_LEATHER_ARMOR);
    check(getEquipmentCorrosionPenalty(fighter.character,SLOT_ARMOR)==0,
          "corrosion does not transfer to nonmetallic armor");
    clearCombatCorrosion(fighter.character);
    check(!hasCondition(fighter.character,CONDITION_CORRODED_ARMOR),
          "corrosion clears after combat");
}

void testD2ReachAcidAndPersistence() {
    gameState=GAME_DUNGEON;
    dungeon.currentRoom=0; dungeon.roomCount=1;
    for (int y=0;y<ROOM_HEIGHT;++y)
        for (int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* crawler=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_CARRION_CRAWLER,5,5);
    Entity& target=dungeon.entities[dungeon.entityCount++];
    target=Entity{}; target.active=true; target.type=ENTITY_PLAYER;
    target.x=7; target.y=5; target.character.state=STATE_ALIVE;
    target.character.team=TEAM_PLAYER;
    target.character.health.currentHP=30;
    target.character.health.maxHP=30;
    check(crawler && canMonsterReachTarget(*crawler,target),
          "crawler reaches two tiles");
    dungeon.rooms[0].map.tiles[5][6]=TILE_WALL;
    check(!canMonsterReachTarget(*crawler,target),
          "reach cannot pass through a wall");
    dungeon.rooms[0].map.tiles[5][6]=TILE_FLOOR;
    target.x=8;
    check(!canMonsterReachTarget(*crawler,target),
          "extended reach remains capped at two tiles");
    dungeon.entityCount=0;
    Entity* mouther=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_GIBBERING_MOUTHER,5,5);
    Entity& acidTarget=dungeon.entities[dungeon.entityCount++];
    acidTarget=Entity{}; acidTarget.active=true; acidTarget.type=ENTITY_PLAYER;
    acidTarget.x=7; acidTarget.y=5;
    acidTarget.character.state=STATE_ALIVE;
    acidTarget.character.team=TEAM_PLAYER;
    acidTarget.character.health.currentHP=30;
    acidTarget.character.health.maxHP=30;
    check(mouther && tryMoutherAcidSpit(*mouther,acidTarget,20,6)==6 &&
          acidTarget.character.health.currentHP==24 &&
          mouther->turn.standardActionUsed,
          "acid spit is a ranged touch standard action");
    mouther->turn.standardActionUsed=false;
    check(addEnergyResistance(acidTarget.character,DAMAGE_ACID,10,3) &&
          tryMoutherAcidSpit(*mouther,acidTarget,20,6)==0 &&
          acidTarget.character.health.currentHP==24,
          "acid spit uses shared elemental resistance");
    mouther->turn.standardActionUsed=false;
    dungeon.rooms[0].map.tiles[5][6]=TILE_WALL;
    check(tryMoutherAcidSpit(*mouther,acidTarget,20,6)==-1 &&
          !mouther->turn.standardActionUsed,
          "blocked spit does not consume an action");
    dungeon.rooms[0].map.tiles[5][6]=TILE_FLOOR;
    addCondition(mouther->character,CONDITION_MOUTHER_GROUND_USED,0,0);
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*mouther,packed) &&
          inflatePersistentEntity(packed,restored) &&
          hasCondition(restored.character,CONDITION_MOUTHER_GROUND_USED),
          "one-use ability marker persists");
    MultiplayerCombatActionRequestPayload request{};
    request.activityID=1; request.combatID=1; request.actionSequence=1;
    request.action=MultiplayerCombatActionType::ESCAPE_GRAB;
    request.actor.kind=MultiplayerCombatantKind::PLAYER;
    request.actor.playerID=0; request.actor.roomID=0;
    uint8_t bytes[64]{}; size_t size=0;
    MultiplayerCombatActionRequestPayload decoded{};
    check(encodeMultiplayerCombatActionRequest(request,bytes,sizeof(bytes),
              size) && decodeMultiplayerCombatActionRequest(bytes,size,
              decoded) && decoded.action==
              MultiplayerCombatActionType::ESCAPE_GRAB,
          "host-authoritative escape action protocol round trip");
}
}

void testIntellectDevourer() {
    const Monster* m=getMonster(MONSTER_INTELLECT_DEVOURER);
    check(MONSTER_INTELLECT_DEVOURER==47 && m &&
          std::strcmp(m->name,"Intellect Devourer")==0 &&
          m->challengeRating==CR_EIGHT && m->hitDice==8 &&
          m->baseAttack==6 && m->armorClass==22 &&
          m->abilities.strength==12 && m->abilities.dexterity==20 &&
          m->abilities.constitution==16 &&
          m->abilities.intelligence==18 &&
          m->abilities.wisdom==14 && m->abilities.charisma==16 &&
          m->fortitude==5 && m->reflex==9 && m->will==9 &&
          m->speed==8 && m->primaryNaturalDamageSides==6 &&
          m->idleBehavior==IDLE_HIDE && m->walkSprite &&
          m->actionSprite && m->hitSprite,
          "Intellect Devourer definition and poses");
    check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,
          MONSTER_INTELLECT_DEVOURER),"Devourer theme membership");
    for(uint8_t level=1;level<12;++level)
        for(uint32_t roll=0;roll<256;++roll)
            check(getThemedMonster(ENCOUNTER_ABERRATION,0,level,
                DUNGEON_ENCOUNTER_NORMAL,roll)!=
                MONSTER_INTELLECT_DEVOURER,"Devourer level gate");
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* source=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_INTELLECT_DEVOURER,5,5);
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=8; victim.y=5; victim.character.state=STATE_ALIVE;
    victim.character.team=TEAM_PLAYER;
    victim.character.health.currentHP=80;
    victim.character.health.maxHP=80;
    check(source && tryIntellectMentalAssault(*source,victim,20,12)==6 &&
          victim.character.health.currentHP==74 &&
          !hasCondition(victim.character,CONDITION_MENTAL_IMPAIRMENT) &&
          source->turn.standardActionUsed,
          "successful Will save halves mental damage");
    source->turn.standardActionUsed=false;
    check(tryIntellectMentalAssault(*source,victim,1,12)==-1,
          "two-turn cooldown prevents immediate recast");
    processConditionsAtTurnStart(source->character);
    check(hasCondition(source->character,
        CONDITION_DEVOURER_ASSAULT_COOLDOWN) &&
        tryIntellectMentalAssault(*source,victim,1,12)==-1,
        "cooldown lasts through the next turn");
    processConditionsAtTurnStart(source->character);
    check(!hasCondition(source->character,
        CONDITION_DEVOURER_ASSAULT_COOLDOWN),
        "cooldown expires on second turn");
    check(tryIntellectMentalAssault(*source,victim,1,12)==12 &&
          victim.character.health.currentHP==62 &&
          hasCondition(victim.character,CONDITION_MENTAL_IMPAIRMENT),
          "failed save deals full damage and impairment");
    const int impairedWill=getWillSave(victim.character);
    const int impairedSkill=getSkillBonus(victim.character,
        SKILL_DISABLE_DEVICE);
    Ability spell{}; spell.type=ABILITY_ARCANE; spell.level=1;
    const int impairedDC=getAbilitySaveDC(victim,spell);
    removeCondition(victim.character,CONDITION_MENTAL_IMPAIRMENT);
    check(getWillSave(victim.character)==impairedWill+2 &&
          getSkillBonus(victim.character,SKILL_DISABLE_DEVICE)==
              impairedSkill+2 &&
          getAbilitySaveDC(victim,spell)==impairedDC+2,
          "mental impairment reduces Will, Int skill and spell DC");
    source->turn.standardActionUsed=false;
    check(tryIntellectMindControl(*source,victim,1)==1 &&
          hasCondition(victim.character,CONDITION_CONFUSED) &&
          getCondition(victim.character,
              CONDITION_CONFUSED)->roundsRemaining==1,
          "one-round Mind Control");
    source->turn.standardActionUsed=false;
    check(tryIntellectMindControl(*source,victim,1)==-1,
          "Mind Control is once per encounter");
}

void testBeholderRays() {
    const Monster* m=getMonster(MONSTER_BEHOLDER);
    check(MONSTER_BEHOLDER==48 && m &&
          std::strcmp(m->name,"Beholder")==0 &&
          m->challengeRating==CR_NINE && m->hitDice==11 &&
          m->baseAttack==8 && m->armorClass==23 &&
          m->abilities.strength==10 && m->abilities.dexterity==14 &&
          m->abilities.constitution==18 &&
          m->abilities.intelligence==17 &&
          m->abilities.wisdom==15 && m->abilities.charisma==15 &&
          m->fortitude==8 && m->reflex==5 && m->will==9 &&
          m->speed==4 && m->isBoss && m->walkSprite &&
          m->actionSprite && m->hitSprite,
          "Beholder definition and poses");
    check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,
        MONSTER_BEHOLDER),"Beholder theme membership");
    for(uint8_t level=1;level<11;++level)
        for(uint32_t roll=0;roll<256;++roll)
            check(getThemedBossMonster(ENCOUNTER_ABERRATION,0,
                level,roll)!=MONSTER_BEHOLDER,
                "Beholder level gate");
    bool bossSeen=false;
    for(uint32_t roll=0;roll<4096;++roll)
        bossSeen |= getThemedBossMonster(ENCOUNTER_ABERRATION,0,
            11,roll)==MONSTER_BEHOLDER;
    check(bossSeen,"Beholder boss eligible at level eleven");
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* source=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_BEHOLDER,4,5);
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=8; victim.y=5; victim.character.state=STATE_ALIVE;
    victim.character.team=TEAM_PLAYER;
    victim.character.health.currentHP=80;
    victim.character.health.maxHP=80;
    check(source && source->spriteWidth==LRGSPRITE_W &&
          source->spriteHeight==LRGSPRITE_H &&
          source->sprite==beholder32x32,
          "Beholder uses existing 32x32 monster footprint");
    check(eyeRayAnimationPhase(0)==0 &&
          eyeRayAnimationPhase(89)==0 &&
          eyeRayAnimationPhase(90)==1 &&
          eyeRayAnimationPhase(179)==1 &&
          eyeRayAnimationPhase(180)==2 &&
          eyeRayAnimationPhase(269)==2 &&
          eyeRayAnimationPhase(270)==3,
          "three nonblocking eye-ray frames last 270 ms");
    const BeholderRay expected[]={
        BEHOLDER_FEAR,BEHOLDER_PARALYSIS,BEHOLDER_SLOW,
        BEHOLDER_ENERVATION,BEHOLDER_DISINTEGRATION,BEHOLDER_FORCE};
    for(BeholderRay ray:expected) {
        source->turn.standardActionUsed=false;
        const BeholderRayResult result=tryBeholderRay(*source,victim,
            20,12);
        const AbilityVisualEvent& visual=getLastAbilityVisualEvent();
        char message[80]{};
        formatBeholderRayMessage(result,message,sizeof(message));
        check(result.cast && result.ray==ray &&
              source->turn.standardActionUsed &&
              visual.type==SPELL_VISUAL_PROJECTILE &&
              visual.animation==(ray==BEHOLDER_DISINTEGRATION
                  ? ANIM_EYE_RAY_DISINTEGRATE : ANIM_EYE_RAY) &&
              visual.sourceX==source->x && visual.sourceY==source->y &&
              visual.targetX==victim.x && visual.targetY==victim.y &&
              std::strstr(message,beholderRayName(ray))!=nullptr &&
              std::strstr(message,"Beholder uses")!=nullptr,
              "ray selection, message identity and synced beam event");
        const AbilityVisualEvent copied=visual;
        replayAbilityVisualEvent(copied);
        check(getLastAbilityVisualEvent().serial==copied.serial &&
              getLastAbilityVisualEvent().sourceX==source->x &&
              getLastAbilityVisualEvent().targetX==victim.x,
              "multiplayer visual replay retains beam endpoints");
        check(!tryBeholderRay(*source,victim,1,12).cast,
              "one standard-action ray per turn");
    }
    check(victim.character.health.currentHP==56,
          "Disintegration and Force Rays apply direct magical damage");
    source->turn.standardActionUsed=false;
    check(tryBeholderRay(*source,victim,1,12).ray==BEHOLDER_FEAR &&
          hasCondition(victim.character,CONDITION_FRIGHTENED),
          "failed save applies fear");
    source->turn.standardActionUsed=false;
    check(tryBeholderRay(*source,victim,1,12).ray==
          BEHOLDER_PARALYSIS,
          "AI skips an already active fear effect");
    source->turn.standardActionUsed=false;
    for(int y=0;y<ROOM_HEIGHT;++y)
        dungeon.rooms[0].map.tiles[y][6]=TILE_WALL;
    check(!tryBeholderRay(*source,victim,1,12).cast &&
          !source->turn.standardActionUsed,
          "eye ray requires line of sight");
    for(int y=0;y<ROOM_HEIGHT;++y)
        dungeon.rooms[0].map.tiles[y][6]=TILE_FLOOR;
    victim.x=8; victim.y=8;
    check(tryBeholderRay(*source,victim,20,12).cast &&
          getLastAbilityVisualEvent().targetX==8 &&
          getLastAbilityVisualEvent().targetY==8,
          "diagonal ray visual tracks target tile");
}

void testBeholderAntimagic() {
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* source=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_BEHOLDER,4,5);
    check(source!=nullptr,"antimagic source spawned");
    Entity& fighter=dungeon.entities[dungeon.entityCount++];
    fighter=Entity{}; fighter.active=true; fighter.type=ENTITY_PLAYER;
    fighter.character.team=TEAM_PLAYER;
    fighter.character.state=STATE_ALIVE;
    fighter.character.characterClass=CLASS_FIGHTER;
    fighter.x=4; fighter.y=2;
    Entity& wizard=dungeon.entities[dungeon.entityCount++];
    wizard=Entity{}; wizard.active=true; wizard.type=ENTITY_PLAYER;
    wizard.character.team=TEAM_PLAYER;
    wizard.character.state=STATE_ALIVE;
    wizard.character.characterClass=CLASS_WIZARD;
    wizard.x=9; wizard.y=5;
    faceBeholderAntimagic(*source);
    const Condition* facing=getCondition(source->character,
        CONDITION_BEHOLDER_ANTIMAGIC_FACING);
    check(facing && facing->value==1,
        "central eye prioritizes spellcaster and faces east");
    needsRedraw=false; backgroundNeedsRedraw=false;
    redrawType=REDRAW_NONE;
    updateAntimagicVisual();
    check(needsRedraw && backgroundNeedsRedraw &&
          redrawType==REDRAW_FULL,
          "active cone schedules a full visual frame");
    check(isTileInBeholderAntimagic(*source,8,6) &&
          isTileInBeholderAntimagic(*source,8,3) &&
          !isTileInBeholderAntimagic(*source,8,2) &&
          !isTileInBeholderAntimagic(*source,12,6) &&
          isEntityInBeholderAntimagic(wizard) &&
          !isEntityInBeholderAntimagic(fighter),
          "six-tile ninety-degree cone geometry");
    const int beforeMP=wizard.character.magic.currentMP;
    check(validateAbility(wizard,source,ABILITY_MAGIC_MISSILE,
              AbilityCastSource::NORMAL)==ABILITY_RESULT_ANTIMAGIC &&
          wizard.character.magic.currentMP==beforeMP &&
          !wizard.turn.standardActionUsed,
          "blocked spell leaves MP and standard action untouched");
    check(!tryBeholderRay(*source,wizard,20,12).cast &&
          !source->turn.standardActionUsed,
          "eye rays cannot enter central-eye cone");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*source,packed) &&
          inflatePersistentEntity(packed,restored) &&
          getCondition(restored.character,
              CONDITION_BEHOLDER_ANTIMAGIC_FACING) &&
          isTileInBeholderAntimagic(restored,8,6),
          "facing survives persistence and multiplayer room state");
    dungeon.rooms[0].map.tiles[6][7]=TILE_WALL;
    check(!isTileInBeholderAntimagic(*source,8,6),
        "wall blocks antimagic projection");
    dungeon.rooms[0].map.tiles[6][7]=TILE_DOOR;
    check(!isTileInBeholderAntimagic(*source,8,6),
        "closed door tile blocks antimagic projection");
    dungeon.rooms[0].map.tiles[6][7]=TILE_FLOOR;
    wizard.x=4; wizard.y=1;
    check(!isEntityInBeholderAntimagic(wizard) &&
          validateAbility(wizard,source,ABILITY_MAGIC_MISSILE,
              AbilityCastSource::NORMAL)!=ABILITY_RESULT_ANTIMAGIC,
          "leaving cone restores spell availability");
    wizard.character.equipment.equipped[SLOT_ARMOR]=
        {ITEM_CHAINMAIL,2,0};
    wizard.character.equipment.equipped[SLOT_MELEE_WEAPON]=
        {ITEM_LONGSWORD,3,WEAPON_PROPERTY_MASTERWORK};
    addCondition(wizard.character,CONDITION_BLESSED,1,3);
    const int normalAC=getArmorClass(wizard.character);
    const int normalAttack=getMeleeAttackBonus(wizard.character);
    const ItemInstance& weapon=wizard.character.equipment.equipped[
        SLOT_MELEE_WEAPON];
    check(getEffectiveWeaponDamageBonus(wizard.character,weapon)==3,
        "magical weapon damage active outside cone");
    wizard.x=9; wizard.y=5;
    check(getArmorClass(wizard.character)==normalAC-2 &&
          getMeleeAttackBonus(wizard.character)==normalAttack-3 &&
          getEffectiveWeaponDamageBonus(wizard.character,weapon)==0 &&
          getCondition(wizard.character,CONDITION_BLESSED)->roundsRemaining==3,
          "enhancements and buff suppressed without erasing duration");
    wizard.character.health.maxHP=10;
    wizard.character.health.currentHP=1;
    check(addItem(wizard.character,ITEM_POTION_CURE_LIGHT_WOUNDS),
        "potion test inventory setup");
    int healed=0;
    check(!useCureLightWoundsPotion(wizard.character,healed) &&
          hasItem(wizard.character,ITEM_POTION_CURE_LIGHT_WOUNDS) &&
          wizard.character.health.currentHP==1,
          "antimagic blocks potion without consuming it");
    wizard.x=4; wizard.y=1;
    check(getArmorClass(wizard.character)==normalAC &&
          getMeleeAttackBonus(wizard.character)==normalAttack &&
          getEffectiveWeaponDamageBonus(wizard.character,weapon)==3,
          "equipment and buff benefits resume outside cone");
    check(useCureLightWoundsPotion(wizard.character,healed) && healed>0 &&
          !hasItem(wizard.character,ITEM_POTION_CURE_LIGHT_WOUNDS),
          "potion activation resumes outside cone");
    faceBeholderAntimagic(*source);
    check(getCondition(source->character,
              CONDITION_BEHOLDER_ANTIMAGIC_FACING)->value==0,
          "Beholder reorients only at next turn start");
    source->character.state=STATE_DEAD;
    check(!isTileInBeholderAntimagic(*source,8,6),
        "defeated Beholder stops projecting antimagic");
    needsRedraw=false; backgroundNeedsRedraw=false;
    redrawType=REDRAW_NONE;
    updateAntimagicVisual();
    check(needsRedraw && backgroundNeedsRedraw &&
          redrawType==REDRAW_FULL,
          "cone removal clears the displayed overlay");
}

void testAboleth() {
    const Monster* m=getMonster(MONSTER_ABOLETH);
    check(MONSTER_ABOLETH==49 && m &&
          std::strcmp(m->name,"Aboleth")==0 &&
          m->challengeRating==CR_ELEVEN && m->hitDice==14 &&
          m->baseAttack==10 && m->armorClass==25 &&
          m->abilities.strength==26 && m->abilities.dexterity==12 &&
          m->abilities.constitution==20 &&
          m->abilities.intelligence==22 && m->abilities.wisdom==18 &&
          m->abilities.charisma==22 && m->fortitude==9 &&
          m->reflex==5 && m->will==14 && m->speed==4 &&
          m->naturalReachTiles==2 && m->primaryNaturalDamageDice==2 &&
          m->primaryNaturalDamageSides==6 && m->isBoss &&
          m->sprite==aboleth32x32 && m->walkSprite &&
          m->actionSprite && m->hitSprite,
          "Aboleth definition, stable ID, reach, sprite and poses");
    check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,MONSTER_ABOLETH),
          "Aboleth theme membership");
    for(uint8_t level=1;level<13;++level)
        for(uint32_t roll=0;roll<256;++roll)
            check(getThemedBossMonster(ENCOUNTER_ABERRATION,0,level,roll)!=
                  MONSTER_ABOLETH,"Aboleth boss level gate");
    check(aboleth32x32[0]==0xF81F &&
          aboleth32x32[LRGSPRITE_W*LRGSPRITE_H-1]==0xF81F,
          "Aboleth RGB565 transparency");
    MultiplayerCombatActionRequestPayload action{};
    action.activityID=1; action.combatID=1; action.actionSequence=1;
    action.action=MultiplayerCombatActionType::DISMISS_ILLUSIONS;
    action.actor.kind=MultiplayerCombatantKind::PLAYER;
    action.actor.playerID=0; action.actor.roomID=0;
    uint8_t wire[64]{}; size_t wireSize=0;
    MultiplayerCombatActionRequestPayload decoded{};
    check(encodeMultiplayerCombatActionRequest(action,wire,sizeof(wire),
              wireSize) &&
          decodeMultiplayerCombatActionRequest(wire,wireSize,decoded) &&
          decoded.action==MultiplayerCombatActionType::DISMISS_ILLUSIONS,
          "host-authoritative dismiss action protocol round trip");
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* source=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_ABOLETH,5,5);
    check(source && source->spriteWidth==32 &&
          getEntityArmorClass(*source)==25,"Aboleth 32x32 spawn and AC");
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.character.team=TEAM_PLAYER; victim.character.state=STATE_ALIVE;
    victim.character.characterClass=CLASS_FIGHTER;
    victim.x=9; victim.y=5;
    check(tryAbolethDomination(*source,victim,1)==1 &&
          source->turn.standardActionUsed &&
          hasCondition(victim.character,CONDITION_ABOLETH_DOMINATED) &&
          getLastAbilityVisualEvent().type!=SPELL_VISUAL_NONE &&
          getLastAbilityVisualEvent().animation==ANIM_ABOLETH_PSYCHIC,
          "domination save, standard action and projectile");
    check(tryAbolethDomination(*source,victim,1)==-1,
          "domination cannot repeat same turn");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*source,packed) &&
          inflatePersistentEntity(packed,restored) &&
          hasCondition(restored.character,
              CONDITION_ABOLETH_DOMINATION_COOLDOWN),
          "domination cooldown persists");
    check(resolveAbolethDominatedTurn(victim) && victim.x==8 &&
          victim.turn.standardActionUsed && victim.turn.moveActionUsed &&
          hasCondition(victim.character,
              CONDITION_ABOLETH_DOMINATION_IMMUNE) &&
          !hasCondition(victim.character,CONDITION_ABOLETH_DOMINATED),
          "domination controls one safe turn and grants immunity");
    source->turn.standardActionUsed=false;
    removeCondition(source->character,CONDITION_ABOLETH_DOMINATION_COOLDOWN);
    check(tryAbolethDomination(*source,victim,1)==-1,
          "domination encounter immunity");
    victim.x=9; victim.y=5;
    check(tryAbolethIllusions(*source)==2 &&
          source->turn.standardActionUsed && dungeon.entityCount==4,
          "two illusions cost one standard action");
    int images=0;
    for(uint8_t i=0;i<dungeon.entityCount;++i) {
        Entity& e=dungeon.entities[i];
        if(!isAbolethImage(e)) continue;
        ++images;
        check(!isHostileMonsterForCombat(e) &&
              getEntityAt(dungeon.entities,dungeon.entityCount,e.x,e.y)
                  !=&e,"images do not enter initiative or block movement");
        PersistentEntity imagePacked{}; Entity imageRestored{};
        check(packPersistentEntity(e,imagePacked) &&
              inflatePersistentEntity(imagePacked,imageRestored) &&
              isAbolethImage(imageRestored),
              "image identity and duration persist");
    }
    check(images==2,"exactly two image markers");
    for(int turn=0;turn<3;++turn) ageAbolethIllusions(*source);
    for(uint8_t i=0;i<dungeon.entityCount;++i)
        if(isAbolethImage(dungeon.entities[i]))
            check(getCondition(dungeon.entities[i].character,
                CONDITION_ABOLETH_IMAGE)->roundsRemaining==1,
                "images age once per Aboleth turn");
    victim.turn.standardActionUsed=false;
    check(attemptDismissAbolethIllusions(victim,20)==2 &&
          victim.turn.standardActionUsed,
          "Will action dismisses targetable images");
    check(tryAbolethIllusions(*source)==0,
          "illusions once per encounter");
    source->turn.standardActionUsed=false;
    removeCondition(source->character,CONDITION_ABOLETH_ILLUSIONS_USED);
    check(tryAbolethIllusions(*source)==2,
          "new encounter can create images");
    for(int turn=0;turn<4;++turn) ageAbolethIllusions(*source);
    for(uint8_t i=0;i<dungeon.entityCount;++i)
        check(!isAbolethImage(dungeon.entities[i]),
              "images expire after four rounds");
    source->character.state=STATE_DEAD;
    pruneAbolethIllusions();
}

void testElderBeholder() {
    const Monster* m=getMonster(MONSTER_ELDER_BEHOLDER);
    check(MONSTER_ELDER_BEHOLDER==50 && m &&
          std::strcmp(m->name,"Elder Beholder")==0 &&
          m->challengeRating==CR_FOURTEEN && m->hitDice==16 &&
          m->baseAttack==12 && m->armorClass==29 &&
          m->abilities.strength==14 && m->abilities.dexterity==18 &&
          m->abilities.constitution==24 && m->abilities.intelligence==22 &&
          m->abilities.wisdom==20 && m->abilities.charisma==22 &&
          m->fortitude==12 && m->reflex==9 && m->will==15 &&
          m->speed==4 && m->isBoss && m->sprite==elderBeholder32x32 &&
          m->walkSprite && m->actionSprite && m->hitSprite,
          "Elder Beholder stable definition and poses");
    check(elderBeholder32x32[0]==0xF81F &&
          elderBeholder32x32[LRGSPRITE_W*LRGSPRITE_H-1]==0xF81F &&
          elderBeholder32x32[17*LRGSPRITE_W+17]!=0xF81F,
          "distinct 32x32 transparent sprite");
    check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,
          MONSTER_ELDER_BEHOLDER),"Elder Beholder theme membership");
    for(uint8_t level=1;level<15;++level)
        for(uint32_t roll=0;roll<256;++roll)
            check(getThemedBossMonster(ENCOUNTER_ABERRATION,0,level,roll)!=
                  MONSTER_ELDER_BEHOLDER,"Elder Beholder level gate");
    bool seen=false;
    for(uint32_t roll=0;roll<4096;++roll)
        seen |= getThemedBossMonster(ENCOUNTER_ABERRATION,0,15,roll)==
            MONSTER_ELDER_BEHOLDER;
    check(seen,"Elder Beholder boss available at level 15");
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* elder=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_ELDER_BEHOLDER,2,5);
    check(elder && elder->spriteWidth==LRGSPRITE_W &&
          elder->spriteHeight==LRGSPRITE_H &&
          getEntityArmorClass(*elder)==29,"Elder large footprint and AC");
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.x=8; victim.y=5; victim.character.team=TEAM_PLAYER;
    victim.character.state=STATE_ALIVE;
    victim.character.characterClass=CLASS_WIZARD;
    victim.character.health.currentHP=200;
    victim.character.health.maxHP=200;
    faceBeholderAntimagic(*elder);
    check(isTileInBeholderAntimagic(*elder,11,6) &&
          !isTileInBeholderAntimagic(*elder,12,6) &&
          isEntityInBeholderAntimagic(victim) &&
          !tryBeholderRay(*elder,victim,1,12).cast,
          "eight-tile cone suppresses eye rays inside its area");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*elder,packed) &&
          inflatePersistentEntity(packed,restored) &&
          isTileInBeholderAntimagic(restored,11,6),
          "Elder cone facing persists");
    addCondition(elder->character,CONDITION_BEHOLDER_ANTIMAGIC_FACING,0,0);
    check(!isEntityInBeholderAntimagic(victim),
          "Elder ray usable outside fixed cone");
    const BeholderRay expected[]={BEHOLDER_FEAR,BEHOLDER_PARALYSIS,
        BEHOLDER_SLOW,BEHOLDER_ENERVATION,
        BEHOLDER_DISINTEGRATION,BEHOLDER_FORCE};
    for(BeholderRay ray:expected) {
        elder->turn.standardActionUsed=false;
        const int before=victim.character.health.currentHP;
        const BeholderRayResult result=tryBeholderRay(*elder,victim,20,12);
        const AbilityVisualEvent& visual=getLastAbilityVisualEvent();
        char message[80]{};
        formatBeholderRayMessage(result,message,sizeof(message),m->name);
        check(result.cast && result.ray==ray &&
              elder->turn.standardActionUsed &&
              visual.type==SPELL_VISUAL_PROJECTILE &&
              visual.animation==(ray==BEHOLDER_DISINTEGRATION
                  ? ANIM_EYE_RAY_DISINTEGRATE : ANIM_EYE_RAY) &&
              visual.sourceX==elder->x && visual.sourceY==elder->y &&
              visual.targetX==victim.x && visual.targetY==victim.y &&
              std::strstr(message,"Elder Beholder uses")!=nullptr,
              "Elder ray identity, action and synchronized beam");
        const AbilityVisualEvent copied=visual;
        replayAbilityVisualEvent(copied);
        check(getLastAbilityVisualEvent().serial==copied.serial &&
              getLastAbilityVisualEvent().sourceX==elder->x &&
              getLastAbilityVisualEvent().targetX==victim.x,
              "Elder ray replay retains multiplayer beam endpoints");
        check(!tryBeholderRay(*elder,victim,1,12).cast,
              "one ray per standard action while visual queue is singular");
        if(ray==BEHOLDER_DISINTEGRATION)
            check(result.saved && result.damage>=4 && result.damage<=24 &&
                  before-victim.character.health.currentHP==result.damage,
                  "8d6 Disintegration Fortitude save halves damage");
        if(ray==BEHOLDER_FORCE)
            check(result.damage>=5 && result.damage<=30 &&
                  before-victim.character.health.currentHP==result.damage,
                  "5d6 Force damage");
    }
    elder->turn.standardActionUsed=false;
    check(tryBeholderRay(*elder,victim,1,12).ray==BEHOLDER_FEAR &&
          hasCondition(victim.character,CONDITION_FRIGHTENED),
          "failed Elder Fear save applies condition");
    removeCondition(victim.character,CONDITION_FRIGHTENED);
    victim.character.characterClass=CLASS_CLERIC;
    victim.character.level=10;
    victim.character.abilities.wisdom=30;
    const int willBonus=getEntitySavingThrowBonus(victim,SAVE_WILL);
    const int nearMiss=22-willBonus;
    check(nearMiss>1 && nearMiss<20,
          "Elder save boundary test uses a nonautomatic roll");
    addCondition(elder->character,CONDITION_BEHOLDER_RAY_INDEX,0,0);
    elder->turn.standardActionUsed=false;
    check(!tryBeholderRay(*elder,victim,nearMiss,12).saved &&
          hasCondition(victim.character,CONDITION_FRIGHTENED),
          "Elder Fear fails one below Will DC 23");
    removeCondition(victim.character,CONDITION_FRIGHTENED);
    addCondition(elder->character,CONDITION_BEHOLDER_RAY_INDEX,0,0);
    elder->turn.standardActionUsed=false;
    check(tryBeholderRay(*elder,victim,nearMiss+1,12).saved &&
          !hasCondition(victim.character,CONDITION_FRIGHTENED),
          "Elder Fear succeeds at Will DC 23");
    addCondition(elder->character,CONDITION_BEHOLDER_RAY_INDEX,0,0);
    elder->turn.standardActionUsed=false;
    for(int y=0;y<ROOM_HEIGHT;++y)
        dungeon.rooms[0].map.tiles[y][6]=TILE_WALL;
    check(!tryBeholderRay(*elder,victim,1,12).cast &&
          !elder->turn.standardActionUsed,
          "Elder ray respects walls and does not spend an invalid action");
    for(int y=0;y<ROOM_HEIGHT;++y)
        dungeon.rooms[0].map.tiles[y][6]=TILE_FLOOR;
    elder->character.state=STATE_DEAD;
    check(!isTileInBeholderAntimagic(*elder,11,6),
          "dead Elder Beholder stops projecting antimagic");
}

void testHighAberrationBosses() {
    const Monster* ancient=getMonster(MONSTER_ANCIENT_ABOLETH);
    const Monster* horror=getMonster(MONSTER_ELDRITCH_HORROR);
    check(MONSTER_ANCIENT_ABOLETH==51 && MONSTER_ELDRITCH_HORROR==52 &&
          ancient && horror && ancient->challengeRating==CR_SEVENTEEN &&
          horror->challengeRating==CR_TWENTY && ancient->hitDice==20 &&
          horror->hitDice==24 && ancient->baseAttack==15 &&
          horror->baseAttack==18 && ancient->armorClass==30 &&
          horror->armorClass==33 && ancient->naturalReachTiles==2 &&
          horror->naturalReachTiles==2 && ancient->primaryNaturalDamageDice==3 &&
          ancient->primaryNaturalDamageSides==6 &&
          horror->primaryNaturalDamageDice==3 &&
          horror->primaryNaturalDamageSides==8 && ancient->isBoss &&
          horror->isBoss && ancient->sprite==ancientAboleth32x32 &&
          horror->sprite==eldritchHorror32x32 &&
          ancient->walkSprite && ancient->actionSprite && ancient->hitSprite &&
          horror->walkSprite && horror->actionSprite && horror->hitSprite,
          "high aberration boss definitions and poses");
    for(uint8_t level=1;level<=20;++level)
        for(uint32_t roll=0;roll<128;++roll) {
            const MonsterID id=getThemedBossMonster(ENCOUNTER_ABERRATION,0,
                level,roll);
            check(dungeonThemeContainsMonster(ENCOUNTER_ABERRATION,id) &&
                  (level>=17 || id!=MONSTER_ANCIENT_ABOLETH) &&
                  (level>=19 || id!=MONSTER_ELDRITCH_HORROR),
                  "high boss theme and level eligibility");
        }
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* source=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_ANCIENT_ABOLETH,5,5);
    check(source && source->spriteWidth==32 &&
          getEntityArmorClass(*source)==30,"Ancient spawn and final AC");
    check(tryAbolethIllusions(*source)==3 &&
          source->turn.standardActionUsed,"three images use one action");
    int images=0;
    for(uint8_t i=0;i<dungeon.entityCount;++i)
        if(isAbolethImage(dungeon.entities[i])) ++images;
    check(images==3,"three targetable persistent image entities");
    clearAbolethIllusions(*source);
    Entity& victim=dungeon.entities[dungeon.entityCount++];
    victim=Entity{}; victim.active=true; victim.type=ENTITY_PLAYER;
    victim.character.team=TEAM_PLAYER; victim.character.state=STATE_ALIVE;
    victim.character.characterClass=CLASS_FIGHTER; victim.x=9; victim.y=5;
    source->turn.standardActionUsed=false;
    check(tryIntellectMentalAssault(*source,victim,1,20)>=0 &&
          source->turn.standardActionUsed &&
          hasCondition(source->character,CONDITION_DEVOURER_ASSAULT_COOLDOWN),
          "Ancient mental assault consumes action and cooldown");
    source->turn.standardActionUsed=false;
    check(tryIntellectMentalAssault(*source,victim,1,20)<0,
          "mental assault cooldown prevents repeat");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*source,packed) &&
          inflatePersistentEntity(packed,restored) &&
          hasCondition(restored.character,CONDITION_DEVOURER_ASSAULT_COOLDOWN),
          "boss cooldown persists");
    dungeon.entityCount=0;
    Entity* beast=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_ELDRITCH_HORROR,5,5);
    check(beast && beast->spriteWidth==32 &&
          getEntityArmorClass(*beast)==33,"Horror spawn and final AC");
    beast->character.health.currentHP-=20;
    check(beginEldritchHorrorTurn(*beast)==10,
          "Horror heals ten at start of turn");
    suppressEldritchHealing(*beast,DAMAGE_FIRE,4);
    check(beginEldritchHorrorTurn(*beast)==0 &&
          beginEldritchHorrorTurn(*beast)==10,
          "fire suppresses one healing turn");
    beast->character.health.currentHP=0; beast->character.state=STATE_DEAD;
    check(beginEldritchHorrorTurn(*beast)==0,
          "fast healing never revives a defeated boss");
}

void testAberrationVariants() {
    const MonsterID eligible[] = {
        MONSTER_GRAY_OOZE, MONSTER_CHOKER, MONSTER_VIOLET_FUNGUS,
        MONSTER_DARKMANTLE, MONSTER_GIBBERING_MOUTHER,
        MONSTER_CARRION_CRAWLER, MONSTER_RUST_MONSTER, MONSTER_OTYUGH,
        MONSTER_CLOAKER, MONSTER_CHUUL, MONSTER_INTELLECT_DEVOURER
    };
    for (MonsterID id : eligible) {
        const Monster* base = getMonster(id);
        check(base && isAberrationVariantMonster(id) &&
              !monsterVariantEligible(id, MONSTER_VETERAN, 9) &&
              monsterVariantEligible(id, MONSTER_VETERAN, 10) &&
              !monsterVariantEligible(id, MONSTER_ELITE, 12) &&
              monsterVariantEligible(id, MONSTER_ELITE, 13) &&
              !monsterVariantEligible(id, MONSTER_LEGENDARY, 16) &&
              monsterVariantEligible(id, MONSTER_LEGENDARY, 17),
              "aberration variant eligibility by tier");
        check(getMonsterVariantCR(*base, MONSTER_VETERAN) >
                  base->challengeRating &&
              getMonsterVariantCR(*base, MONSTER_ELITE) >
                  getMonsterVariantCR(*base, MONSTER_VETERAN) &&
              getMonsterVariantCR(*base, MONSTER_LEGENDARY) >
                  getMonsterVariantCR(*base, MONSTER_ELITE) &&
              getExperienceAward(getMonsterVariantCR(*base,
                  MONSTER_VETERAN)) >
                  getExperienceAward(base->challengeRating),
              "effective variant CR and XP progression");
        Entity entities[1]{}; uint8_t count=0;
        Entity* upgraded=spawnMonster(entities,count,id,4,4,MONSTER_VETERAN);
        check(upgraded && upgraded->monsterVariant==MONSTER_VETERAN &&
              upgraded->character.health.maxHP>0 &&
              upgraded->character.speed==base->speed &&
              upgraded->monster->naturalReachTiles==base->naturalReachTiles &&
              upgraded->character.abilities.constitution==
                  (base->abilities.constitution==0 ? 0 :
                   base->abilities.constitution+
                       monsterVariantProgressionFor(*base,
                           MONSTER_VETERAN).constitution),
              "variant instance preserves intrinsic traits");
        if(id==MONSTER_INTELLECT_DEVOURER)
            check(upgraded->character.abilities.intelligence==
                      base->abilities.intelligence+4 &&
                  upgraded->character.abilities.strength==
                      base->abilities.strength,
                  "mental specialist advances Intelligence");
        if(id==MONSTER_RUST_MONSTER)
            check(upgraded->character.abilities.dexterity==
                      base->abilities.dexterity+4,
                  "equipment specialist advances Dexterity");
        PersistentEntity packed{}; Entity restored{};
        check(packPersistentEntity(*upgraded,packed) &&
              inflatePersistentEntity(packed,restored) &&
              restored.monsterVariant==MONSTER_VETERAN &&
              restored.character.health.maxHP==
                  upgraded->character.health.maxHP &&
              restored.character.abilities.strength==
                  upgraded->character.abilities.strength &&
              restored.character.abilities.intelligence==
                  upgraded->character.abilities.intelligence &&
              restored.character.equipment.equipped[SLOT_MELEE_WEAPON]
                  .enhancementBonus==upgraded->character.equipment
                  .equipped[SLOT_MELEE_WEAPON].enhancementBonus,
              "variant identity and stats persist without reapplying");
    }
    check(!isAberrationVariantMonster(MONSTER_LESSER_GRAY_OOZE) &&
          !isAberrationVariantMonster(MONSTER_LESSER_CHOKER) &&
          !isAberrationVariantMonster(MONSTER_ABOLETH) &&
          !isAberrationVariantMonster(MONSTER_ANCIENT_ABOLETH) &&
          !isAberrationVariantMonster(MONSTER_ELDRITCH_HORROR) &&
          !monsterVariantEligible(MONSTER_SPECTATOR,MONSTER_VETERAN,20),
          "lesser monsters and dedicated bosses remain standard");
    check(selectMonsterVariant(MONSTER_CHUUL,17,CR_TWENTY,1)==
              MONSTER_LEGENDARY &&
          selectMonsterVariant(MONSTER_CHUUL,17,CR_SEVEN,1)==
              MONSTER_STANDARD,
          "variant selection respects encounter CR ceiling");
    bool selected=false;
    for(uint32_t roll=0;roll<512;++roll) {
        const MonsterID id=getThemedMonster(ENCOUNTER_ABERRATION,0,17,
            DUNGEON_ENCOUNTER_NORMAL,roll);
        if(isAberrationVariantMonster(id)) {
            const ChallengeRating limit=dungeonEncounterCRLimit(17,
                DUNGEON_ENCOUNTER_NORMAL,false);
            const MonsterVariant variant=selectMonsterVariant(id,17,
                limit,roll);
            if(variant!=MONSTER_STANDARD) selected=true;
            check(getMonsterVariantCR(*getMonster(id),variant)<=limit,
                "encounter selection respects effective CR budget");
        }
    }
    check(selected,"existing aberration encounter pool selects variants");
    check(monsterVariantSpecialDCBonus(MONSTER_STANDARD)==0 &&
          monsterVariantSpecialDCBonus(MONSTER_VETERAN)==1 &&
          monsterVariantSpecialDCBonus(MONSTER_ELITE)==2 &&
          monsterVariantSpecialDCBonus(MONSTER_LEGENDARY)==3,
          "signature save DC progression");
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    for(int y=0;y<ROOM_HEIGHT;++y)
        for(int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    dungeon.entityCount=0;
    Entity* mouther=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_GIBBERING_MOUTHER,4,4);
    Entity& target=dungeon.entities[dungeon.entityCount++];
    target=Entity{}; target.active=true; target.type=ENTITY_PLAYER;
    target.x=5; target.y=4; target.character.team=TEAM_PLAYER;
    target.character.state=STATE_ALIVE;
    target.character.characterClass=CLASS_FIGHTER;
    target.character.abilities.wisdom=10;
    target.character.health.maxHP=100;
    target.character.health.currentHP=100;
    const int save=14-getEntitySavingThrowBonus(target,SAVE_WILL);
    check(save>1 && save<20 &&
          resolveGibbering(*mouther,target,0,save)==ABERRATION_RESISTED,
          "standard Gibbering save succeeds at DC 14");
    removeCondition(target.character,CONDITION_GIBBERING_RESOLVED);
    mouther->monsterVariant=MONSTER_VETERAN;
    check(resolveGibbering(*mouther,target,0,save)==ABERRATION_APPLIED &&
          hasCondition(target.character,CONDITION_CONFUSED),
          "Veteran Gibbering DC rises to 15");
    removeCondition(target.character,CONDITION_CONFUSED);
    mouther->turn.standardActionUsed=false;
    check(tryMoutherAcidSpit(*mouther,target,20,1)==2 &&
          mouther->turn.standardActionUsed,
          "Veteran acid damage and action cost");
}

int main() {
    try {
        testDefinitions(); testRegistry(); testOozeTraitsAndAcid();
        testDarkmantleShroud();
        testD2DefinitionsAndRegistry(); testD2ContactAndGrab(); testChuul();
        testCloaker(); testIntellectDevourer(); testBeholderRays();
        testBeholderAntimagic();
        testAboleth(); testElderBeholder(); testHighAberrationBosses();
        testAberrationVariants();
        testD2AuraAndCorrosion();
        testD2ReachAcidAndPersistence();
        std::cout << "PASS Aberration Depths D1/D2 definitions, encounters and focused abilities\n";
    } catch (const std::exception& error) {
        std::cerr << "FAILED " << error.what() << '\n';
        return 1;
    }
}
