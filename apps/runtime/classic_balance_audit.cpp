#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/monstervariants.h"
#include "data/game.h"
#include "data/entityspawn.h"
#include "map/activemap.h"
#include <Arduino.h>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
constexpr unsigned kSamples = 1000;
struct Cell {
    uint64_t encounters=0, bosses=0, enemies=0, xp=0, hp=0;
    uint64_t referenceXp=0, overReference=0, underHalf=0;
    uint64_t standardSpiders=0, advanced=0, controlPairs=0,
        mimicDisguises=0;
    uint64_t variant[4]={}, monster[MONSTER_COUNT]={};
    uint64_t boss[MONSTER_COUNT]={};
    uint64_t escorts[MONSTER_COUNT][MONSTER_COUNT]={};
    unsigned maxEnemies=0, maxXp=0, maxHp=0, maxDiversity=0;
    uint32_t maxXpSeed=0;
};
bool eligible(const DungeonMonsterPool& pool, MonsterID id, unsigned level) {
    for (uint8_t i=0;i<pool.count;++i) {
        const DungeonMonsterEntry& entry=pool.entries[i];
        if (entry.id==id && level>=entry.minimumLevel &&
            (!entry.maximumLevel || level<=entry.maximumLevel)) return true;
    }
    return false;
}
void require(bool okay,const char* reason,unsigned level,unsigned party,
             uint32_t seed,uint8_t room=255) {
    if (okay) return;
    throw std::runtime_error(std::string(reason)+" level="+
        std::to_string(level)+" party="+std::to_string(party)+" seed="+
        std::to_string(seed)+" room="+std::to_string(room));
}
bool control(MonsterID id) {
    return id==MONSTER_ETTERCAP || id==MONSTER_BASILISK ||
        id==MONSTER_GORGON || id==MONSTER_DRIDER;
}
void auditRoom(Cell& cell,const DungeonThemeDefinition& theme,
    unsigned level,unsigned party,uint32_t seed,uint8_t roomIndex) {
    DungeonRoom& room=dungeon.rooms[roomIndex];
    if (room.type!=ROOM_COMBAT && room.type!=ROOM_AMBUSH &&
        room.type!=ROOM_BOSS) return;
    dungeon.currentRoom=roomIndex;
    unsigned markers=0;
    for (uint8_t y=0;y<ROOM_HEIGHT;++y)
        for (uint8_t x=0;x<ROOM_WIDTH;++x) {
            const TileType tile=room.map.tiles[y][x];
            markers+=tile==TILE_ENEMY_START ||
                tile==TILE_GIANT_SPIDER_START ||
                tile==TILE_MEDIUM_SPIDER_START;
        }
    require(loadRoom(dungeon,ENTRY_START),"room load failed",level,party,
        seed,roomIndex);
    require(dungeon.encounterTheme==ENCOUNTER_SPIDER,"theme changed",
        level,party,seed,roomIndex);
    const bool bossRoom=room.type==ROOM_BOSS;
    const auto difficulty=room.type==ROOM_AMBUSH ?
        DUNGEON_ENCOUNTER_AMBUSH : DUNGEON_ENCOUNTER_NORMAL;
    const ChallengeRating limit=dungeonEncounterCRLimit(level,difficulty,
        bossRoom);
    unsigned count=0,xp=0,hp=0,bossCount=0,controlCount=0;
    bool seen[MONSTER_COUNT]={};
    MonsterID leader=MONSTER_NONE;
    for (uint8_t i=0;i<dungeon.entityCount;++i) {
        const Entity& enemy=dungeon.entities[i];
        if (!enemy.active || enemy.type!=ENTITY_MONSTER) continue;
        const Monster* definition=getMonster(enemy.monsterID);
        require(definition && dungeonThemeContainsMonster(theme.id,
            enemy.monsterID),"foreign monster",level,party,seed,roomIndex);
        const bool designated=bossRoom && count==0;
        const bool inPool=eligible(theme.common,enemy.monsterID,level) ||
            eligible(theme.elite,enemy.monsterID,level) ||
            eligible(theme.supporting,enemy.monsterID,level) ||
            (designated && eligible(theme.boss,enemy.monsterID,level));
        require(inPool,"below monster minimum level",level,party,seed,
            roomIndex);
        require(monsterVariantEligible(enemy.monsterID,
            enemy.monsterVariant,level),"below variant minimum level",
            level,party,seed,roomIndex);
        const ChallengeRating cr=getMonsterVariantCR(*definition,
            enemy.monsterVariant);
        require(cr<=limit,"enemy exceeds per-actor CR limit",level,party,
            seed,roomIndex);
        require(enemy.x+getEntityTileWidth(enemy)<=ROOM_WIDTH &&
            enemy.y+getEntityTileHeight(enemy)<=ROOM_HEIGHT,
            "large footprint out of bounds",level,party,seed,roomIndex);
        for (int y=enemy.y;y<enemy.y+getEntityTileHeight(enemy);++y)
            for (int x=enemy.x;x<enemy.x+getEntityTileWidth(enemy);++x)
                require(isDungeonFloorTerrain(room.map.tiles[y][x]),
                    "monster footprint obstructed",level,party,seed,
                    roomIndex);
        for (uint8_t j=0;j<i;++j) {
            const Entity& other=dungeon.entities[j];
            if (!other.active || other.type!=ENTITY_MONSTER) continue;
            const bool overlap=enemy.x<other.x+getEntityTileWidth(other) &&
                other.x<enemy.x+getEntityTileWidth(enemy) &&
                enemy.y<other.y+getEntityTileHeight(other) &&
                other.y<enemy.y+getEntityTileHeight(enemy);
            require(!overlap,"monster footprints overlap",level,party,
                seed,roomIndex);
        }
        if (designated) {
            require(eligible(theme.boss,enemy.monsterID,level),
                "boss outside boss pool",level,party,seed,roomIndex);
            leader=enemy.monsterID;
            ++bossCount;
            ++cell.boss[leader];
            require(enemy.monsterVariant==MONSTER_STANDARD,
                "designated boss has variant",level,party,seed,roomIndex);
        } else if (bossRoom && leader!=MONSTER_NONE)
            ++cell.escorts[leader][enemy.monsterID];
        ++count;
        ++cell.monster[enemy.monsterID];
        ++cell.variant[enemy.monsterVariant];
        cell.standardSpiders+=enemy.monsterID==MONSTER_MEDIUM_SPIDER ||
            enemy.monsterID==MONSTER_GIANT_SPIDER;
        cell.advanced+=enemy.monsterID>=MONSTER_ETTERCAP &&
            enemy.monsterID<=MONSTER_GORGON;
        controlCount+=control(enemy.monsterID);
        seen[enemy.monsterID]=true;
        xp+=getExperienceAward(cr);
        hp+=enemy.character.health.maxHP;
    }
    require(count<=markers && count<=MAX_ENTITIES,"entity or marker count",
        level,party,seed,roomIndex);
    require(!bossRoom || bossCount==1,"boss count",level,party,seed,
        roomIndex);
    // The old mixed-spider layout has authored spider markers and thus may
    // have more than the generic theme's one escort.
    unsigned diversity=0;
    for (bool value:seen) diversity+=value;
    ++cell.encounters;
    cell.bosses+=bossRoom;
    cell.enemies+=count;
    cell.xp+=xp;
    cell.hp+=hp;
    cell.referenceXp+=count*getExperienceAward(limit);
    cell.overReference+=xp>count*getExperienceAward(limit);
    cell.underHalf+=xp*2<count*getExperienceAward(limit);
    cell.controlPairs+=controlCount>1;
    cell.maxEnemies=std::max(cell.maxEnemies,count);
    cell.maxXp=std::max(cell.maxXp,xp);
    cell.maxHp=std::max(cell.maxHp,hp);
    cell.maxDiversity=std::max(cell.maxDiversity,diversity);
    if (xp==cell.maxXp) cell.maxXpSeed=seed;
}
}

int main(int argc,char** argv) {
    try {
        const unsigned samples=argc>1 ? static_cast<unsigned>(
            std::stoul(argv[1])) : kSamples;
        const std::string prefix=argc>2 ? argv[2] : "classic_e5";
        std::ofstream summary(prefix+"_encounters.csv");
        std::ofstream monsters(prefix+"_monsters.csv");
        std::ofstream bosses(prefix+"_bosses.csv");
        std::ofstream escorts(prefix+"_escorts.csv");
        if (!summary || !monsters || !bosses || !escorts)
            throw std::runtime_error("cannot write result CSVs");
        summary<<"level,party_size,dungeons,encounters,boss_encounters,avg_enemies,max_enemies,avg_xp,max_xp,avg_hp,max_hp,avg_reference_xp,above_reference,below_half_reference,standard,veteran,elite,legendary,basic_spiders,advanced_monsters,mimic_disguises,control_pairs,max_diversity,max_xp_seed\n";
        monsters<<"level,party_size,monster_id,monster_name,count\n";
        bosses<<"level,party_size,monster_id,boss_name,count\n";
        escorts<<"level,party_size,boss_id,boss_name,escort_id,escort_name,count\n";
        const DungeonThemeDefinition* theme=getDungeonThemeDefinition(
            ENCOUNTER_SPIDER);
        if (!theme) throw std::runtime_error("Caverns theme missing");
        // Party size separates reproducible seed cohorts. The current
        // dungeon generator does not accept party size, so these cohorts
        // cannot establish party-size scaling on their own.
        for (unsigned level=1;level<=20;++level)
            for (unsigned party=1;party<=4;++party) {
                Cell cell{};
                for (unsigned sample=0;sample<samples;++sample) {
                    player=Character{};
                    player.level=static_cast<uint8_t>(level);
                    gameState=GAME_TOWN;
                    uint32_t base=0xE5000000u ^ (level*0x9e3779b9u) ^
                        (party*0x85ebca6bu) ^ (sample*0xc2b2ae35u);
                    base^=base>>16; base*=0x7feb352du;
                    base^=base>>15; base*=0x846ca68bu;
                    base^=base>>16;
                    uint32_t seed=base;
                    do {
                        randomSeed(seed);
                        generateDungeon(dungeon);
                        require(dungeon.runActive,"generation failed",
                            level,party,seed);
                        if (dungeon.encounterTheme==ENCOUNTER_SPIDER) break;
                        ++seed;
                    } while (seed-base<128);
                    require(dungeon.encounterTheme==ENCOUNTER_SPIDER,
                        "Caverns theme not selected",level,party,seed);
                    require(dungeon.encounterLevel==level,"level changed",
                        level,party,seed);
                    if (dungeon.mimicGenerated) {
                        ++cell.mimicDisguises;
                        ++cell.monster[MONSTER_MIMIC];
                    }
                    for (uint8_t room=0;room<dungeon.roomCount;++room)
                        auditRoom(cell,*theme,level,party,seed,room);
                }
                const double n=cell.encounters ?
                    static_cast<double>(cell.encounters) : 1.0;
                summary<<level<<','<<party<<','<<samples<<','<<cell.encounters
                    <<','<<cell.bosses<<','<<cell.enemies/n<<','
                    <<cell.maxEnemies<<','<<cell.xp/n<<','<<cell.maxXp
                    <<','<<cell.hp/n<<','<<cell.maxHp<<','
                    <<cell.referenceXp/n<<','<<cell.overReference<<','
                    <<cell.underHalf;
                for (uint64_t value:cell.variant) summary<<','<<value;
                summary<<','<<cell.standardSpiders<<','<<cell.advanced<<','
                    <<cell.mimicDisguises<<','<<cell.controlPairs<<','
                    <<cell.maxDiversity<<','
                    <<cell.maxXpSeed<<'\n';
                summary.flush();
                for (unsigned id=1;id<MONSTER_COUNT;++id) {
                    const Monster* monster=getMonster(static_cast<MonsterID>(id));
                    if (cell.monster[id]) monsters<<level<<','<<party<<','
                        <<id<<','<<monster->name<<','<<cell.monster[id]<<'\n';
                    if (cell.boss[id]) bosses<<level<<','<<party<<','<<id
                        <<','<<monster->name<<','<<cell.boss[id]<<'\n';
                    for (unsigned escort=1;escort<MONSTER_COUNT;++escort)
                        if (cell.escorts[id][escort]) escorts<<level<<','
                            <<party<<','<<id<<','<<monster->name<<','
                            <<escort<<','<<getMonster(static_cast<MonsterID>(
                                escort))->name<<','<<cell.escorts[id][escort]
                            <<'\n';
                }
                std::cout<<"level "<<level<<" party "<<party
                    <<" dungeons "<<samples<<" encounters "
                    <<cell.encounters<<std::endl;
            }
    } catch (const std::exception& error) {
        std::cerr<<"FAIL "<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
