#include "dungeon/puzzleinstructions.h"

const char* getPuzzleEntryInstruction(DungeonPuzzleType puzzleType)
{
    switch (puzzleType)
    {
        case PUZZLE_BELLS:
            return "Match the tones. Use the replay button, then ring the same order.";
        case PUZZLE_NUMBER_TILES:
            return "Read the plaque. Cross the numbered stones.";
        case PUZZLE_BRAZIERS:
            return "Light all the braziers at the same time.";
        case PUZZLE_RIDDLEMAN:
        case PUZZLE_NONE:
        default:
            return nullptr;
    }
}
