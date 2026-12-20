#pragma once

#include <stdint.h>
#include "monsters.h"

// These values are already present in dungeon graph snapshots. Keep their
// numeric IDs stable when adding new themes.
enum EncounterTheme : uint8_t {
    ENCOUNTER_NONE,
    ENCOUNTER_GOBLIN,
    ENCOUNTER_UNDEAD,
    ENCOUNTER_ABERRATION,
    ENCOUNTER_SPIDER
};

enum DungeonMonsterRole : uint8_t {
    DUNGEON_MONSTER_NORMAL,
    DUNGEON_MONSTER_ELITE,
    DUNGEON_MONSTER_BOSS,
    DUNGEON_MONSTER_SUPPORT,
    DUNGEON_MONSTER_CASTER,
    DUNGEON_MONSTER_CONTROL
};

struct DungeonMonsterEntry {
    MonsterID id;
    uint8_t minimumLevel;
    uint8_t maximumLevel; // Zero means no upper limit.
    uint8_t weight;
    DungeonMonsterRole role;
};

struct DungeonMonsterPool {
    const DungeonMonsterEntry* entries;
    uint8_t count;
};

enum DungeonEncounterDifficulty : uint8_t {
    DUNGEON_ENCOUNTER_NORMAL,
    DUNGEON_ENCOUNTER_AMBUSH
};

constexpr uint8_t MAX_THEME_BOSS_ENCOUNTER = 3;

enum DungeonEncounterLayout : uint8_t {
    DUNGEON_ENCOUNTER_STANDARD,
    DUNGEON_ENCOUNTER_MIXED_SPIDERS
};

struct DungeonThemeDefinition {
    EncounterTheme id;
    const char* displayName;
    DungeonMonsterPool common;
    DungeonMonsterPool elite;
    // Exactly one boss is selected. Additional markers use supporting entries.
    DungeonMonsterPool boss;
    DungeonMonsterPool supporting;
    uint8_t bossSupportCount;
    uint8_t minimumLevel;
    uint8_t maximumLevel; // Zero means no upper limit.
    uint8_t generationWeight; // Zero retains a legacy theme without rolling it.
    uint8_t placementFootprint;
    DungeonEncounterLayout layout;
    bool levelScaledEncounters;
};

const DungeonThemeDefinition* getDungeonThemeDefinition(EncounterTheme id);
bool dungeonThemeContainsMonster(EncounterTheme theme, MonsterID monster);
const char* encounterThemeName(EncounterTheme theme);
EncounterTheme selectDungeonEncounterTheme(uint32_t roll, uint8_t level = 1);
EncounterTheme rollDungeonEncounterTheme(uint8_t level = 1);
MonsterID getThemedMonster(EncounterTheme theme, uint8_t spawnIndex,
    uint8_t dungeonLevel = 1,
    DungeonEncounterDifficulty difficulty = DUNGEON_ENCOUNTER_NORMAL,
    uint32_t selectionRoll = 0);
MonsterID getThemedBossMonster(EncounterTheme theme, uint8_t spawnIndex,
    uint8_t dungeonLevel = 1, uint32_t selectionRoll = 0);
uint8_t getThemedBossMonsterCount(EncounterTheme theme);
ChallengeRating dungeonEncounterCRLimit(uint8_t level,
    DungeonEncounterDifficulty difficulty, bool boss);
