#pragma once

#include <stdint.h>
#include "dungeon/elevation.h"

struct DungeonRoom;
struct Entity;

enum class ElevationLayout : uint8_t {
    Flat, Raised, Sunken, PartialSlope, FullSlope, Count
};

constexpr uint8_t ELEVATION_LAYOUT_WEIGHTS[] = {40, 30, 15, 10, 5};
constexpr uint8_t ELEVATION_LAYOUT_COUNT = static_cast<uint8_t>(ElevationLayout::Count);

struct ElevationGenerationStatistics {
    uint32_t selected[ELEVATION_LAYOUT_COUNT] = {};
    uint32_t accepted[ELEVATION_LAYOUT_COUNT] = {};
    uint32_t insufficientSpan = 0;
    uint32_t disconnected = 0;
    uint32_t cliffOnlyAccess = 0;
    uint32_t repairs = 0;
    uint32_t fallbacks = 0;
};

enum class RoomTraversal : uint8_t { Blocked, Level, Difficult, Skill, Equipment, Capability };

bool isProceduralElevationEligible(const DungeonRoom& room);
ElevationLayout selectElevationLayout(uint8_t roll);
RoomTraversal classifyRoomTraversal(const DungeonRoom& room,
    int fromX, int fromY, int toX, int toY, const Entity* actor = nullptr);
bool applyElevationLayout(DungeonRoom& room, ElevationLayout layout,
                          Direction uphill, ElevationTransition slope,
                          uint8_t featureRoll,
                          ElevationGenerationStatistics* statistics = nullptr);
void generateRoomElevation(DungeonRoom& room, uint32_t seed,
                           ElevationGenerationStatistics* statistics = nullptr);
