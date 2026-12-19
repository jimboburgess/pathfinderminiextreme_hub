#ifndef PATHFINDERMINIEXTREME_025_TORCHFLAME_H
#define PATHFINDERMINIEXTREME_025_TORCHFLAME_H

#include <stdint.h>
enum EncounterTheme : uint8_t;

struct TorchFlamePalette {
    uint16_t outer;
    uint16_t middle;
    uint16_t inner;
    uint16_t hot;
};

const TorchFlamePalette& entranceTorchPalette(EncounterTheme theme);

constexpr uint8_t TORCH_FLAME_WIDTH = 7;
constexpr uint8_t TORCH_FLAME_HEIGHT = 8;
constexpr uint8_t TORCH_FLAME_FRAME_COUNT = 4;
constexpr uint32_t TORCH_FLAME_FRAME_DURATION_MS = 150;

struct TorchAnimationClock
{
    uint32_t lastUpdate = 0;
    uint8_t frame = 0;
    bool initialized = false;
};

bool advanceTorchAnimationClock(TorchAnimationClock& clock, uint32_t now);
uint8_t getTorchAnimationFrame(
    const TorchAnimationClock& clock,
    uint8_t phaseOffset);
uint8_t getCurrentTorchAnimationFrame(uint8_t phaseOffset);

void drawTorchFlame(int16_t x, int16_t y, uint8_t frame);
void drawTorchFlame(int16_t x, int16_t y, uint8_t frame,
                    const TorchFlamePalette& palette);
void drawTorchFlameBackdrop(
    int16_t x,
    int16_t y,
    uint16_t darkColor,
    uint16_t edgeColor);

void updateEnvironmentalTorchAnimation();

#endif // PATHFINDERMINIEXTREME_025_TORCHFLAME_H
