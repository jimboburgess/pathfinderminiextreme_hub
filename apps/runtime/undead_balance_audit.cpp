#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/monstervariants.h"
#include "data/game.h"
#include <Arduino.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
constexpr unsigned kSamples = 1000;
struct Cell {
    uint64_t encounters = 0, bossEncounters = 0, enemies = 0;
    uint64_t xp = 0, hp = 0, referenceXp = 0;
    uint64_t overReference = 0, underHalfReference = 0;
    uint64_t casterEncounters = 0, variant[4] = {};
    uint64_t drEnemies = 0, incorporealEnemies = 0;
    uint64_t paralysisEnemies = 0, fearEnemies = 0, lifeDrainEnemies = 0;
    uint64_t controlEncounters = 0, healerEncounters = 0;
    uint64_t monster[MONSTER_COUNT] = {}, bosses[MONSTER_COUNT] = {};
    uint64_t bossEscorts[MONSTER_COUNT][MONSTER_COUNT] = {};
    unsigned maxEnemies = 0, maxXp = 0, maxHp = 0;
    uint32_t maxXpSeed = 0;
};

bool entryEligible(const DungeonMonsterPool& pool, MonsterID id, unsigned level)
{
    for (uint8_t i = 0; i < pool.count; ++i) {
        const auto& entry = pool.entries[i];
        if (entry.id == id && level >= entry.minimumLevel &&
            (!entry.maximumLevel || level <= entry.maximumLevel)) return true;
    }
    return false;
}

void require(bool condition, const char* message, unsigned level,
             unsigned party, uint32_t seed)
{
    if (condition) return;
    throw std::runtime_error(std::string(message) + " at level " +
        std::to_string(level) + ", party " + std::to_string(party) +
        ", seed " + std::to_string(seed));
}

void auditRoom(Cell& cell, const DungeonThemeDefinition& theme,
               unsigned level, unsigned party, uint32_t seed, uint8_t roomIndex)
{
    auto& room = dungeon.rooms[roomIndex];
    if (room.type != ROOM_COMBAT && room.type != ROOM_AMBUSH &&
        room.type != ROOM_BOSS) return;
    dungeon.currentRoom = roomIndex;
    unsigned markerCount = 0;
    for (uint8_t y = 0; y < ROOM_HEIGHT; ++y)
        for (uint8_t x = 0; x < ROOM_WIDTH; ++x)
            markerCount += room.map.tiles[y][x] == TILE_ENEMY_START;
    require(loadRoom(dungeon, ENTRY_START), "room load failed", level, party, seed);
    require(dungeon.encounterTheme == ENCOUNTER_UNDEAD,
            "theme changed", level, party, seed);
    unsigned count = 0, casterCount = 0, bossCount = 0, xp = 0, hp = 0;
    bool hasControl = false, hasHealer = false;
    MonsterID leader = MONSTER_NONE;
    const bool bossRoom = room.type == ROOM_BOSS;
    const auto difficulty = room.type == ROOM_AMBUSH ?
        DUNGEON_ENCOUNTER_AMBUSH : DUNGEON_ENCOUNTER_NORMAL;
    const auto limit = dungeonEncounterCRLimit(level, difficulty, bossRoom);
    for (uint8_t i = 0; i < dungeon.entityCount; ++i) {
        const Entity& entity = dungeon.entities[i];
        if (!entity.active || entity.type != ENTITY_MONSTER) continue;
        const Monster* monster = getMonster(entity.monsterID);
        require(monster && dungeonThemeContainsMonster(theme.id, entity.monsterID),
                "foreign monster", level, party, seed);
        const bool designatedBoss = bossRoom && count == 0;
        const bool eligible = entryEligible(theme.common, entity.monsterID, level) ||
            entryEligible(theme.elite, entity.monsterID, level) ||
            entryEligible(theme.supporting, entity.monsterID, level) ||
            (designatedBoss && entryEligible(theme.boss, entity.monsterID, level));
        require(eligible, "monster below minimum level", level, party, seed);
        require(monsterVariantEligible(entity.monsterID, entity.monsterVariant, level),
                "variant below minimum level", level, party, seed);
        const auto cr = getMonsterVariantCR(*monster, entity.monsterVariant);
        require(cr <= limit, "monster exceeds CR limit", level, party, seed);
        if (designatedBoss) {
            require(entryEligible(theme.boss, entity.monsterID, level),
                    "boss not eligible", level, party, seed);
            ++bossCount;
            leader = entity.monsterID;
            ++cell.bosses[entity.monsterID];
        }
        else if (bossRoom && leader != MONSTER_NONE)
            ++cell.bossEscorts[leader][entity.monsterID];
        ++count;
        ++cell.monster[entity.monsterID];
        ++cell.variant[entity.monsterVariant];
        casterCount += monster->casterLevel > 0;
        const MonsterID id = entity.monsterID;
        const bool dr = id == MONSTER_SKELETON ||
            id == MONSTER_SKELETON_ARCHER || id == MONSTER_SKELETAL_WARRIOR ||
            id == MONSTER_SKELETAL_CHAMPION || id == MONSTER_VAMPIRE ||
            id == MONSTER_DEATH_KNIGHT || id == MONSTER_LICH ||
            id == MONSTER_ANCIENT_LICH;
        const bool paralysis = id == MONSTER_GHOUL || id == MONSTER_GHAST ||
            id == MONSTER_LICH || id == MONSTER_ANCIENT_LICH;
        const bool fear = id == MONSTER_MUMMY || id == MONSTER_MUMMY_LORD ||
            id == MONSTER_DEATH_KNIGHT || id == MONSTER_LICH ||
            id == MONSTER_ANCIENT_LICH;
        const bool drain = id == MONSTER_WIGHT || id == MONSTER_WRAITH ||
            id == MONSTER_VAMPIRE || id == MONSTER_DEATH_KNIGHT;
        cell.drEnemies += dr;
        cell.incorporealEnemies += id == MONSTER_WRAITH;
        cell.paralysisEnemies += paralysis;
        cell.fearEnemies += fear;
        cell.lifeDrainEnemies += drain;
        hasControl |= paralysis || fear || id == MONSTER_GHAST;
        hasHealer |= id == MONSTER_VAMPIRE || id == MONSTER_MUMMY_LORD ||
            id == MONSTER_ANCIENT_LICH;
        xp += getExperienceAward(cr);
        hp += entity.character.health.maxHP;
    }
    require(count <= markerCount && count <= MAX_ENTITIES,
            "entity capacity or spawn tile mismatch", level, party, seed);
    require(!bossRoom || (bossCount == 1 && count == theme.bossSupportCount + 1),
            "boss or escort count invalid", level, party, seed);
    require(bossRoom || casterCount <= 1,
            "multiple regular spellcasters", level, party, seed);
    const unsigned reference = count * getExperienceAward(limit);
    ++cell.encounters;
    cell.bossEncounters += bossRoom;
    cell.enemies += count;
    cell.xp += xp;
    cell.hp += hp;
    cell.referenceXp += reference;
    cell.casterEncounters += casterCount > 0;
    cell.controlEncounters += hasControl;
    cell.healerEncounters += hasHealer;
    cell.overReference += xp > reference;
    cell.underHalfReference += xp * 2 < reference;
    cell.maxEnemies = std::max(cell.maxEnemies, count);
    cell.maxHp = std::max(cell.maxHp, hp);
    if (xp > cell.maxXp) { cell.maxXp = xp; cell.maxXpSeed = seed; }
}
}

int main(int argc, char** argv)
{
    try {
        const unsigned samples = argc > 1 ? static_cast<unsigned>(std::stoul(argv[1])) : kSamples;
        const std::string prefix = argc > 2 ? argv[2] : "undead_c5";
        std::ofstream summary(prefix + "_encounters.csv");
        std::ofstream frequency(prefix + "_monsters.csv");
        std::ofstream bossFrequency(prefix + "_bosses.csv");
        std::ofstream escorts(prefix + "_escorts.csv");
        if (!summary || !frequency || !bossFrequency || !escorts)
            throw std::runtime_error("cannot create audit CSV files");
        summary << "level,party_size,dungeons,encounters,boss_encounters,avg_enemies,max_enemies,avg_xp,max_xp,avg_hp,max_hp,avg_reference_xp,above_reference,below_half_reference,caster_encounters,standard,veteran,elite,legendary,dr_enemies,incorporeal_enemies,paralysis_enemies,fear_enemies,life_drain_enemies,control_encounters,healer_encounters,max_xp_seed\n";
        frequency << "level,party_size,monster_id,monster_name,count\n";
        bossFrequency << "level,party_size,monster_id,boss_name,count\n";
        escorts << "level,party_size,boss_id,boss_name,escort_id,escort_name,count\n";
        const auto* theme = getDungeonThemeDefinition(ENCOUNTER_UNDEAD);
        if (!theme) throw std::runtime_error("undead theme missing");
        for (unsigned level = 1; level <= 20; ++level) {
            for (unsigned party = 1; party <= 4; ++party) {
                Cell cell{};
                for (unsigned sample = 0; sample < samples; ++sample) {
                    player = Character{};
                    player.level = static_cast<uint8_t>(level);
                    gameState = GAME_TOWN;
                    uint32_t base = 0xC5000000u ^
                        (level * 0x9e3779b9u) ^
                        (party * 0x85ebca6bu) ^
                        (sample * 0xc2b2ae35u);
                    base ^= base >> 16;
                    base *= 0x7feb352du;
                    base ^= base >> 15;
                    base *= 0x846ca68bu;
                    base ^= base >> 16;
                    uint32_t seed = base;
                    do {
                        randomSeed(seed);
                        generateDungeon(dungeon);
                        require(dungeon.runActive, "generation failed", level, party, seed);
                        if (dungeon.encounterTheme == ENCOUNTER_UNDEAD) break;
                        ++seed;
                    } while (seed - base < 128);
                    require(dungeon.encounterTheme == ENCOUNTER_UNDEAD,
                            "undead theme not selected", level, party, seed);
                    require(dungeon.encounterLevel == level,
                            "level changed", level, party, seed);
                    for (uint8_t room = 0; room < dungeon.roomCount; ++room)
                        auditRoom(cell, *theme, level, party, seed, room);
                }
                const double n = cell.encounters ? static_cast<double>(cell.encounters) : 1;
                summary << level << ',' << party << ',' << samples << ',' << cell.encounters
                    << ',' << cell.bossEncounters << ',' << cell.enemies / n
                    << ',' << cell.maxEnemies << ',' << cell.xp / n << ',' << cell.maxXp
                    << ',' << cell.hp / n << ',' << cell.maxHp << ','
                    << cell.referenceXp / n << ',' << cell.overReference << ','
                    << cell.underHalfReference << ',' << cell.casterEncounters;
                for (unsigned value : cell.variant) summary << ',' << value;
                summary << ',' << cell.drEnemies << ',' << cell.incorporealEnemies
                    << ',' << cell.paralysisEnemies << ',' << cell.fearEnemies
                    << ',' << cell.lifeDrainEnemies << ',' << cell.controlEncounters
                    << ',' << cell.healerEncounters;
                summary << ',' << cell.maxXpSeed << '\n';
                for (unsigned id = 1; id < MONSTER_COUNT; ++id) {
                    const auto* monster = getMonster(static_cast<MonsterID>(id));
                    if (cell.monster[id]) frequency << level << ',' << party << ',' << id
                        << ',' << monster->name << ',' << cell.monster[id] << '\n';
                    if (cell.bosses[id]) bossFrequency << level << ',' << party << ',' << id
                        << ',' << monster->name << ',' << cell.bosses[id] << '\n';
                    for (unsigned escort = 1; escort < MONSTER_COUNT; ++escort)
                        if (cell.bossEscorts[id][escort])
                            escorts << level << ',' << party << ',' << id << ','
                                << monster->name << ',' << escort << ','
                                << getMonster(static_cast<MonsterID>(escort))->name
                                << ',' << cell.bossEscorts[id][escort] << '\n';
                }
                std::cout << "level " << level << " party " << party
                    << " dungeons " << samples << " encounters " << cell.encounters
                    << '\n';
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
    return 0;
}
