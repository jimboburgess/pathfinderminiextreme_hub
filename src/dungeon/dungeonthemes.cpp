#include "dungeonthemes.h"
#include <Arduino.h>
#include <stddef.h>

namespace {
template <size_t N>
constexpr DungeonMonsterPool pool(const DungeonMonsterEntry (&entries)[N])
{
    return {entries, static_cast<uint8_t>(N)};
}

constexpr DungeonMonsterEntry goblinCommon[] = {
    {MONSTER_GOBLIN_SCIMITAR, 1, 0, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_GOBLIN_ARCHER, 1, 0, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_HOBGOBLIN_SOLDIER, 3, 0, 2, DUNGEON_MONSTER_NORMAL}};
constexpr DungeonMonsterEntry goblinElite[] = {
    {MONSTER_BUGBEAR, 3, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_HOBGOBLIN_CAPTAIN, 5, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_BUGBEAR_BRUTE, 7, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_HOBGOBLIN_COMMANDER, 8, 0, 1, DUNGEON_MONSTER_ELITE}};
constexpr DungeonMonsterEntry goblinBoss[] = {
    {MONSTER_GOBLIN_CHIEFTAIN, 1, 7, 1, DUNGEON_MONSTER_BOSS},
    {MONSTER_HOBGOBLIN_CAPTAIN, 5, 7, 1, DUNGEON_MONSTER_BOSS},
    {MONSTER_HOBGOBLIN_COMMANDER, 8, 12, 1, DUNGEON_MONSTER_BOSS},
    {MONSTER_HOBGOBLIN_WARLORD, 10, 16, 3, DUNGEON_MONSTER_BOSS},
    {MONSTER_BUGBEAR_CHAMPION, 13, 19, 3, DUNGEON_MONSTER_BOSS},
    {MONSTER_GOBLIN_ARCHMAGE, 15, 20, 3, DUNGEON_MONSTER_BOSS},
    {MONSTER_LEGENDARY_WARLORD, 17, 0, 4, DUNGEON_MONSTER_BOSS}};
constexpr DungeonMonsterEntry goblinSupport[] = {
    {MONSTER_GOBLIN_SCIMITAR, 1, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_GOBLIN_ARCHER, 1, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_HOBGOBLIN_SOLDIER, 3, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_BUGBEAR, 5, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_GOBLIN_SHAMAN, 3, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_GOBLIN_SORCERER, 5, 0, 1, DUNGEON_MONSTER_CASTER},
    {MONSTER_BUGBEAR_BRUTE, 10, 0, 2, DUNGEON_MONSTER_ELITE}};
constexpr DungeonMonsterEntry goblinCasters[] = {
    {MONSTER_GOBLIN_SHAMAN, 3, 0, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_GOBLIN_SORCERER, 5, 0, 1, DUNGEON_MONSTER_CASTER}};

// Low-level mixed large/medium spider rooms retain their authored layout.
// A zero-weight supporting entry records medium-spider theme membership.
constexpr DungeonMonsterEntry spiderCommon[] = {
    {MONSTER_GIANT_SPIDER, 1, 0, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_ETTERCAP, 3, 0, 2, DUNGEON_MONSTER_CONTROL}};
// The second regular-room anchor cannot add another Web specialist.
constexpr DungeonMonsterEntry spiderSecondCommon[] = {
    {MONSTER_GIANT_SPIDER, 1, 0, 3, DUNGEON_MONSTER_NORMAL}};
constexpr DungeonMonsterEntry spiderElite[] = {
    {MONSTER_GIANT_SPIDER, 1, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_OWLBEAR, 5, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_ANKHEG, 6, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_BASILISK, 7, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_PHASE_SPIDER, 9, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_BULETTE, 10, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_DRIDER, 11, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_MANTICORE, 12, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_CHIMERA, 13, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_GORGON, 14, 0, 2, DUNGEON_MONSTER_ELITE}};
constexpr DungeonMonsterEntry spiderEscortElite[] = {
    {MONSTER_GIANT_SPIDER, 1, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_OWLBEAR, 5, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_ANKHEG, 6, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_PHASE_SPIDER, 9, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_BULETTE, 10, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_MANTICORE, 12, 0, 1, DUNGEON_MONSTER_ELITE}};
constexpr DungeonMonsterEntry spiderBoss[] = {
    {MONSTER_GIANT_SPIDER_QUEEN, 1, 8, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_OWLBEAR, 5, 11, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_ANKHEG, 6, 12, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_BASILISK, 7, 12, 1, DUNGEON_MONSTER_BOSS},
    {MONSTER_BULETTE, 10, 16, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_DRIDER, 11, 17, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_CHIMERA, 13, 18, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_GORGON, 14, 0, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_HYDRA, 15, 0, 2, DUNGEON_MONSTER_BOSS}};
constexpr DungeonMonsterEntry spiderSupport[] = {
    {MONSTER_GIANT_SPIDER, 1, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_MEDIUM_SPIDER, 1, 0, 0, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_ETTERCAP, 5, 0, 0, DUNGEON_MONSTER_SUPPORT},
    // Mimics enter through furniture replacement, never ordinary encounter rolls.
    {MONSTER_MIMIC, 6, 0, 0, DUNGEON_MONSTER_SUPPORT}};

constexpr DungeonMonsterEntry undeadCommon[] = {
    {MONSTER_SKELETON, 1, 0, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_ZOMBIE, 1, 0, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_SKELETON_ARCHER, 1, 0, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_GHOUL, 3, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_SKELETAL_WARRIOR, 3, 0, 2, DUNGEON_MONSTER_NORMAL}};
constexpr DungeonMonsterEntry undeadElite[] = {
    {MONSTER_WIGHT, 5, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_SKELETAL_CHAMPION, 5, 0, 2, DUNGEON_MONSTER_ELITE},
    {MONSTER_GHAST, 5, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_MUMMY, 7, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_WRAITH, 8, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_VAMPIRE, 12, 0, 1, DUNGEON_MONSTER_ELITE}};
constexpr DungeonMonsterEntry undeadBoss[] = {
    {MONSTER_SKELETON_MAGE, 1, 8, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_SKELETAL_CHAMPION, 5, 11, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_MUMMY, 7, 13, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_MUMMY_LORD, 10, 16, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_VAMPIRE, 12, 18, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_DEATH_KNIGHT, 13, 19, 3, DUNGEON_MONSTER_BOSS},
    {MONSTER_LICH, 15, 20, 3, DUNGEON_MONSTER_BOSS},
    {MONSTER_ANCIENT_LICH, 17, 0, 4, DUNGEON_MONSTER_BOSS}};
constexpr DungeonMonsterEntry undeadSupport[] = {
    {MONSTER_SKELETON, 1, 0, 3, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_ZOMBIE, 1, 0, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_SKELETON_ARCHER, 1, 0, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_SKELETAL_WARRIOR, 3, 0, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_GHOUL, 3, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_WIGHT, 5, 0, 1, DUNGEON_MONSTER_SUPPORT}};

constexpr DungeonMonsterEntry aberrationCommon[] = {
    {MONSTER_LESSER_GRAY_OOZE, 1, 9, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_LESSER_CHOKER, 1, 9, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_GRAY_OOZE, 2, 0, 1, DUNGEON_MONSTER_NORMAL},
    {MONSTER_CHOKER, 3, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_DARKMANTLE, 3, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_VIOLET_FUNGUS, 3, 0, 1, DUNGEON_MONSTER_NORMAL},
    {MONSTER_GIBBERING_MOUTHER, 5, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_CARRION_CRAWLER, 6, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_RUST_MONSTER, 7, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_OTYUGH, 8, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_CHUUL, 10, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_CLOAKER, 9, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_INTELLECT_DEVOURER, 12, 0, 1, DUNGEON_MONSTER_ELITE}};
// The first anchor must be mobile; a Violet Fungus may occupy the second.
constexpr DungeonMonsterEntry aberrationMobile[] = {
    {MONSTER_LESSER_GRAY_OOZE, 1, 9, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_LESSER_CHOKER, 1, 9, 3, DUNGEON_MONSTER_NORMAL},
    {MONSTER_GRAY_OOZE, 2, 0, 1, DUNGEON_MONSTER_NORMAL},
    {MONSTER_CHOKER, 3, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_DARKMANTLE, 3, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_GIBBERING_MOUTHER, 5, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_CARRION_CRAWLER, 6, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_RUST_MONSTER, 7, 0, 2, DUNGEON_MONSTER_NORMAL},
    {MONSTER_OTYUGH, 8, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_CHUUL, 10, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_CLOAKER, 9, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_INTELLECT_DEVOURER, 12, 0, 1, DUNGEON_MONSTER_ELITE}};
// Subsequent regular anchors do not add a second primary action-denial foe.
constexpr DungeonMonsterEntry aberrationSafe[] = {
    {MONSTER_LESSER_GRAY_OOZE, 1, 9, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_LESSER_CHOKER, 1, 9, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_GRAY_OOZE, 2, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_VIOLET_FUNGUS, 3, 0, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_RUST_MONSTER, 7, 0, 1, DUNGEON_MONSTER_SUPPORT}};
constexpr DungeonMonsterEntry aberrationElite[] = {
    {MONSTER_CHOKER, 3, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_DARKMANTLE, 3, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_GIBBERING_MOUTHER, 5, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_CARRION_CRAWLER, 6, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_OTYUGH, 8, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_CHUUL, 10, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_CLOAKER, 9, 0, 1, DUNGEON_MONSTER_ELITE},
    {MONSTER_INTELLECT_DEVOURER, 12, 0, 1, DUNGEON_MONSTER_ELITE}};
constexpr DungeonMonsterEntry aberrationBoss[] = {
    {MONSTER_LESSER_CHOKER, 1, 1, 1, DUNGEON_MONSTER_BOSS},
    {MONSTER_GRAY_OOZE, 2, 3, 1, DUNGEON_MONSTER_BOSS},
    {MONSTER_SPECTATOR, 3, 0, 3, DUNGEON_MONSTER_BOSS},
    {MONSTER_OTYUGH, 8, 0, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_CHUUL, 10, 0, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_BEHOLDER, 11, 0, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_ABOLETH, 13, 0, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_ELDER_BEHOLDER, 15, 0, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_ANCIENT_ABOLETH, 17, 0, 2, DUNGEON_MONSTER_BOSS},
    {MONSTER_ELDRITCH_HORROR, 19, 0, 2, DUNGEON_MONSTER_BOSS}};
constexpr DungeonMonsterEntry aberrationSupport[] = {
    {MONSTER_LESSER_GRAY_OOZE, 1, 9, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_GRAY_OOZE, 2, 0, 2, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_CHOKER, 3, 7, 1, DUNGEON_MONSTER_SUPPORT},
    {MONSTER_RUST_MONSTER, 7, 0, 1, DUNGEON_MONSTER_SUPPORT}};

constexpr DungeonThemeDefinition themes[] = {
    {ENCOUNTER_GOBLIN, "Goblinoid Warrens",
     pool(goblinCommon), pool(goblinElite), pool(goblinBoss),
     pool(goblinSupport), 2, 1, 0, 1, 1,
     DUNGEON_ENCOUNTER_STANDARD, true},
    {ENCOUNTER_SPIDER, "Monster-Infested Caverns",
     pool(spiderCommon), pool(spiderElite), pool(spiderBoss),
     pool(spiderSupport), 1, 1, 0, 1, 2,
     DUNGEON_ENCOUNTER_MIXED_SPIDERS, true},
    {ENCOUNTER_UNDEAD, "Undead Crypts",
     pool(undeadCommon), pool(undeadElite), pool(undeadBoss),
     pool(undeadSupport), 2, 1, 0, 1, 1,
     DUNGEON_ENCOUNTER_STANDARD, true},
    {ENCOUNTER_ABERRATION, "Aberration Depths",
     pool(aberrationCommon), pool(aberrationElite), pool(aberrationBoss),
     pool(aberrationSupport), 2, 1, 0, 1, 1,
     DUNGEON_ENCOUNTER_STANDARD, true}
};

static_assert(1 + themes[0].bossSupportCount <= MAX_THEME_BOSS_ENCOUNTER &&
              1 + themes[1].bossSupportCount <= MAX_THEME_BOSS_ENCOUNTER &&
              1 + themes[2].bossSupportCount <= MAX_THEME_BOSS_ENCOUNTER &&
              1 + themes[3].bossSupportCount <= MAX_THEME_BOSS_ENCOUNTER,
              "Theme boss groups must fit the room placement anchors");

bool levelEligible(const DungeonMonsterEntry& entry, uint8_t level)
{
    return level >= entry.minimumLevel &&
           (entry.maximumLevel == 0 || level <= entry.maximumLevel);
}

// Keep the existing dungeon level as the difficulty input. Normal encounters
// stay below it, ambushes may match it, and the existing CR 3 introductory
// boss remains available at low levels.
ChallengeRating encounterCRLimit(uint8_t level,
    DungeonEncounterDifficulty difficulty, bool boss)
{
    uint8_t wholeCR = level == 0 ? 1 : level;
    if (boss)
    {
        if (wholeCR < 3) wholeCR = 3;
        if (wholeCR >= 17 && wholeCR < 20) ++wholeCR;
    }
    else if (difficulty == DUNGEON_ENCOUNTER_NORMAL && wholeCR > 1)
        --wholeCR;
    if (wholeCR > 20) wholeCR = 20;
    return static_cast<ChallengeRating>(CR_ONE + wholeCR - 1);
}

bool encounterEligible(const DungeonMonsterEntry& entry, uint8_t level,
    ChallengeRating limit)
{
    const Monster* monster = getMonster(entry.id);
    return levelEligible(entry, level) && monster != nullptr &&
           monster->challengeRating <= limit;
}

bool levelEligible(const DungeonThemeDefinition& theme, uint8_t level)
{
    return level >= theme.minimumLevel &&
           (theme.maximumLevel == 0 || level <= theme.maximumLevel);
}

uint16_t eligibleThemeWeight(uint8_t level)
{
    uint16_t total = 0;
    for (const DungeonThemeDefinition& theme : themes)
        if (levelEligible(theme, level)) total += theme.generationWeight;
    return total;
}

MonsterID cycleEligible(const DungeonMonsterPool& entries,
    uint8_t level, uint8_t index, ChallengeRating limit = CR_TWENTY)
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < entries.count; ++i)
        if (encounterEligible(entries.entries[i], level, limit) &&
            entries.entries[i].weight != 0) ++count;
    if (count == 0) return MONSTER_NONE;
    uint8_t target = index % count;
    for (uint8_t i = 0; i < entries.count; ++i)
        if (encounterEligible(entries.entries[i], level, limit) &&
            entries.entries[i].weight != 0 && target-- == 0)
            return entries.entries[i].id;
    return MONSTER_NONE;
}

uint16_t poolWeight(const DungeonMonsterPool& entries, uint8_t level,
    uint8_t multiplier = 1, ChallengeRating limit = CR_TWENTY)
{
    uint16_t total = 0;
    for (uint8_t i = 0; i < entries.count; ++i)
        if (encounterEligible(entries.entries[i], level, limit))
            total += static_cast<uint16_t>(entries.entries[i].weight) *
                     multiplier;
    return total;
}

MonsterID weightedEntry(const DungeonMonsterPool& entries, uint8_t level,
    uint16_t position, uint8_t multiplier = 1,
    ChallengeRating limit = CR_TWENTY)
{
    for (uint8_t i = 0; i < entries.count; ++i)
    {
        const DungeonMonsterEntry& entry = entries.entries[i];
        if (!encounterEligible(entry, level, limit)) continue;
        const uint16_t weight = static_cast<uint16_t>(entry.weight) *
                                multiplier;
        if (position < weight) return entry.id;
        position -= weight;
    }
    return MONSTER_NONE;
}

bool poolContains(const DungeonMonsterPool& entries, MonsterID monster)
{
    for (uint8_t i = 0; i < entries.count; ++i)
        if (entries.entries[i].id == monster) return true;
    return false;
}
}

ChallengeRating dungeonEncounterCRLimit(uint8_t level,
    DungeonEncounterDifficulty difficulty, bool boss)
{
    return encounterCRLimit(level, difficulty, boss);
}

const DungeonThemeDefinition* getDungeonThemeDefinition(EncounterTheme id)
{
    for (const DungeonThemeDefinition& theme : themes)
        if (theme.id == id) return &theme;
    return nullptr;
}

bool dungeonThemeContainsMonster(EncounterTheme theme, MonsterID monster)
{
    const DungeonThemeDefinition* definition = getDungeonThemeDefinition(theme);
    return definition != nullptr &&
        (poolContains(definition->common, monster) ||
         poolContains(definition->elite, monster) ||
         poolContains(definition->boss, monster) ||
         poolContains(definition->supporting, monster));
}

const char* encounterThemeName(EncounterTheme theme)
{
    const DungeonThemeDefinition* definition = getDungeonThemeDefinition(theme);
    return definition != nullptr ? definition->displayName : "None";
}

EncounterTheme selectDungeonEncounterTheme(uint32_t roll, uint8_t level)
{
    const uint16_t total = eligibleThemeWeight(level);
    if (total == 0) return ENCOUNTER_NONE;
    uint16_t position = static_cast<uint16_t>(roll % total);
    for (const DungeonThemeDefinition& theme : themes)
    {
        if (!levelEligible(theme, level) || theme.generationWeight == 0)
            continue;
        if (position < theme.generationWeight) return theme.id;
        position -= theme.generationWeight;
    }
    return ENCOUNTER_NONE;
}

EncounterTheme rollDungeonEncounterTheme(uint8_t level)
{
    const uint16_t total = eligibleThemeWeight(level);
    return total == 0 ? ENCOUNTER_NONE :
        selectDungeonEncounterTheme(static_cast<uint32_t>(random(total)), level);
}

MonsterID getThemedMonster(EncounterTheme theme, uint8_t spawnIndex,
    uint8_t dungeonLevel, DungeonEncounterDifficulty difficulty,
    uint32_t selectionRoll)
{
    const DungeonThemeDefinition* definition = getDungeonThemeDefinition(theme);
    if (definition == nullptr) return MONSTER_NONE;
    const ChallengeRating limit = definition->levelScaledEncounters
        ? encounterCRLimit(dungeonLevel, difficulty, false) : CR_TWENTY;
    const DungeonMonsterPool elitePool =
        theme == ENCOUNTER_SPIDER && spawnIndex > 0
            ? pool(spiderEscortElite) : definition->elite;
    const DungeonMonsterPool commonPool =
        theme == ENCOUNTER_SPIDER && spawnIndex > 0
            ? pool(spiderSecondCommon) : definition->common;
    // The first undead anchor is a common melee/ranged escort. A regular
    // room has two anchors, so at most one Ghast or Wraith can be selected.
    if (theme == ENCOUNTER_UNDEAD && spawnIndex == 0) {
        const uint16_t total = poolWeight(definition->common,
            dungeonLevel, 1, limit);
        return total == 0 ? MONSTER_NONE : weightedEntry(
            definition->common, dungeonLevel,
            static_cast<uint16_t>(selectionRoll % total), 1, limit);
    }
    if (theme == ENCOUNTER_ABERRATION && spawnIndex == 0) {
        const uint16_t total = poolWeight(pool(aberrationMobile),
            dungeonLevel, 1, limit);
        return total == 0 ? MONSTER_NONE : weightedEntry(
            pool(aberrationMobile), dungeonLevel,
            static_cast<uint16_t>(selectionRoll % total), 1, limit);
    }
    if (theme == ENCOUNTER_ABERRATION && spawnIndex > 0 &&
        dungeonLevel >= 3) {
        const uint16_t total = poolWeight(pool(aberrationSafe),
            dungeonLevel, 1, limit);
        return total == 0 ? MONSTER_NONE : weightedEntry(
            pool(aberrationSafe), dungeonLevel,
            static_cast<uint16_t>(selectionRoll % total), 1, limit);
    }
    // Ordinary rooms have two anchors. Reserve the second for at most one
    // caster, with the first always occupied by a martial protector.
    if (theme == ENCOUNTER_GOBLIN && spawnIndex == 1 &&
        selectionRoll % 3 == 0)
    {
        const uint16_t casterWeight = poolWeight(pool(goblinCasters),
            dungeonLevel, 1, limit);
        if (casterWeight != 0)
            return weightedEntry(pool(goblinCasters), dungeonLevel,
                static_cast<uint16_t>((selectionRoll / 3) % casterWeight),
                1, limit);
    }
    if (!definition->levelScaledEncounters ||
        poolWeight(elitePool, dungeonLevel, 1, limit) == 0)
        return cycleEligible(commonPool, dungeonLevel, spawnIndex,
            limit);

    const uint8_t eliteMultiplier = theme == ENCOUNTER_UNDEAD &&
        dungeonLevel >= 10 ? 3 :
        difficulty == DUNGEON_ENCOUNTER_AMBUSH ? 2 : 1;
    const uint16_t commonWeight = poolWeight(
        commonPool, dungeonLevel, 1, limit);
    const uint16_t total = commonWeight +
        poolWeight(elitePool, dungeonLevel, eliteMultiplier, limit);
    if (total == 0) return MONSTER_NONE;
    const uint16_t position = static_cast<uint16_t>(selectionRoll % total);
    return position < commonWeight
        ? weightedEntry(commonPool, dungeonLevel, position, 1, limit)
        : weightedEntry(elitePool, dungeonLevel,
                        position - commonWeight, eliteMultiplier, limit);
}

MonsterID getThemedBossMonster(EncounterTheme theme, uint8_t spawnIndex,
    uint8_t dungeonLevel, uint32_t selectionRoll)
{
    const DungeonThemeDefinition* definition = getDungeonThemeDefinition(theme);
    if (definition == nullptr) return MONSTER_NONE;
    const ChallengeRating limit = definition->levelScaledEncounters
        ? encounterCRLimit(dungeonLevel, DUNGEON_ENCOUNTER_NORMAL, true)
        : CR_TWENTY;
    if (spawnIndex == 0)
    {
        const uint16_t total = poolWeight(definition->boss, dungeonLevel,
            1, limit);
        if (total == 0)
        {
            // A stale or out-of-range encounter level must still produce one
            // same-theme leader when a boss fits the existing CR budget.
            MonsterID fallback = MONSTER_NONE;
            for (uint8_t i = 0; i < definition->boss.count; ++i)
            {
                const MonsterID id = definition->boss.entries[i].id;
                const Monster* candidate = getMonster(id);
                if (candidate != nullptr &&
                    candidate->challengeRating <= limit &&
                    (fallback == MONSTER_NONE ||
                     candidate->challengeRating <
                         getMonster(fallback)->challengeRating))
                    fallback = id;
            }
            return fallback;
        }
        return weightedEntry(
            definition->boss, dungeonLevel,
            static_cast<uint16_t>(selectionRoll % total), 1, limit);
    }
    if (theme == ENCOUNTER_GOBLIN && spawnIndex == 2 &&
        selectionRoll % 3 == 0)
    {
        const uint16_t casterWeight = poolWeight(pool(goblinCasters),
            dungeonLevel, 1, limit);
        if (casterWeight != 0)
            return weightedEntry(pool(goblinCasters), dungeonLevel,
                static_cast<uint16_t>((selectionRoll / 3) % casterWeight),
                1, limit);
    }
    const uint16_t total = poolWeight(definition->supporting, dungeonLevel,
        1, limit);
    return total == 0 ? MONSTER_NONE : weightedEntry(
        definition->supporting, dungeonLevel,
        static_cast<uint16_t>((definition->levelScaledEncounters &&
                               dungeonLevel >= 3 ? selectionRoll : 0) +
                              spawnIndex - 1) % total, 1, limit);
}

uint8_t getThemedBossMonsterCount(EncounterTheme theme)
{
    const DungeonThemeDefinition* definition = getDungeonThemeDefinition(theme);
    return definition != nullptr && definition->boss.count != 0
        ? static_cast<uint8_t>(1 + definition->bossSupportCount) : 0;
}
