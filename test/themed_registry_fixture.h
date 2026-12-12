#pragma once

// Isolated ESP32 fixtures compile the real themed registry without the
// graphics-heavy monster database. These CRs mirror its encounter candidates;
// the native dungeon theme tests separately exercise the full database.
#include "../src/dungeon/dungeonthemes.h"

const Monster* getMonster(MonsterID id)
{
    if (id <= MONSTER_NONE || id >= MONSTER_COUNT) return nullptr;
    static Monster definitions[MONSTER_COUNT]{};
    static bool initialized = false;
    if (!initialized) {
        for (unsigned i = 1; i < MONSTER_COUNT; ++i)
            definitions[i].challengeRating = CR_ONE;
        definitions[MONSTER_GOBLIN_SCIMITAR].challengeRating = CR_ONE_THIRD;
        definitions[MONSTER_GOBLIN_ARCHER].challengeRating = CR_ONE_THIRD;
        definitions[MONSTER_BUGBEAR].challengeRating = CR_TWO;
        definitions[MONSTER_SKELETON].challengeRating = CR_ONE_THIRD;
        definitions[MONSTER_ZOMBIE].challengeRating = CR_ONE_HALF;
        definitions[MONSTER_WIGHT].challengeRating = CR_THREE;
        definitions[MONSTER_SKELETON_MAGE].challengeRating = CR_TWO;
        definitions[MONSTER_GOBLIN_CHIEFTAIN].challengeRating = CR_THREE;
        definitions[MONSTER_HOBGOBLIN_SOLDIER].challengeRating = CR_TWO;
        definitions[MONSTER_HOBGOBLIN_CAPTAIN].challengeRating = CR_FOUR;
        definitions[MONSTER_BUGBEAR_BRUTE].challengeRating = CR_FIVE;
        definitions[MONSTER_HOBGOBLIN_COMMANDER].challengeRating = CR_SIX;
        definitions[MONSTER_GOBLIN_SHAMAN].challengeRating = CR_TWO;
        definitions[MONSTER_GOBLIN_SORCERER].challengeRating = CR_FOUR;
        definitions[MONSTER_HOBGOBLIN_WARLORD].challengeRating = CR_TEN;
        definitions[MONSTER_BUGBEAR_CHAMPION].challengeRating = CR_THIRTEEN;
        definitions[MONSTER_GOBLIN_ARCHMAGE].challengeRating = CR_FIFTEEN;
        definitions[MONSTER_LEGENDARY_WARLORD].challengeRating = CR_EIGHTEEN;
        definitions[MONSTER_SKELETON_ARCHER].challengeRating = CR_ONE_THIRD;
        definitions[MONSTER_SKELETAL_WARRIOR].challengeRating = CR_TWO;
        definitions[MONSTER_SKELETAL_CHAMPION].challengeRating = CR_FOUR;
        definitions[MONSTER_GHAST].challengeRating = CR_THREE;
        definitions[MONSTER_MUMMY].challengeRating = CR_FIVE;
        definitions[MONSTER_WRAITH].challengeRating = CR_FIVE;
        initialized = true;
    }
    return &definitions[id];
}

bool isGoblinoidMonster(MonsterID id)
{
    return id == MONSTER_GOBLIN_SCIMITAR || id == MONSTER_GOBLIN_ARCHER ||
        id == MONSTER_BUGBEAR || id == MONSTER_GOBLIN_CHIEFTAIN ||
        (id >= MONSTER_HOBGOBLIN_SOLDIER && id <= MONSTER_LEGENDARY_WARLORD);
}

#include "../src/dungeon/dungeonthemes.cpp"
