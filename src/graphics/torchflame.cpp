#include "torchflame.h"

#include <Adafruit_ST7789.h>
#include <Arduino.h>

#include "data/game.h"
#include "dungeon/roomdraw.h"
#include "dungeon/dungeonthemes.h"
#include "graphics/display.h"
#include "graphics/townscene.h"

namespace
{
constexpr TorchFlamePalette flameDefault = {0xA200, 0xFBE0, 0xFE60, 0xFFDF};
constexpr TorchFlamePalette flameGoblin = {0xA200, 0xFBE0, 0xFE60, 0xFFDF};
constexpr TorchFlamePalette flameUndead = {0x03CB, 0x07B3, 0x5FFF, 0xDFFF};
constexpr TorchFlamePalette flameAberration = {0x580F, 0xA1BC, 0xF33F, 0xFCDF};
constexpr TorchFlamePalette flameCaverns = {0x7800, 0xC900, 0xFB20, 0xFE40};

TorchAnimationClock torchClock;
}

const TorchFlamePalette& entranceTorchPalette(EncounterTheme theme)
{
    switch (theme) {
        case ENCOUNTER_GOBLIN: return flameGoblin;
        case ENCOUNTER_UNDEAD: return flameUndead;
        case ENCOUNTER_ABERRATION: return flameAberration;
        case ENCOUNTER_SPIDER: return flameCaverns;
        default: return flameDefault;
    }
}

bool advanceTorchAnimationClock(TorchAnimationClock& clock, uint32_t now)
{
    if (!clock.initialized)
    {
        clock.lastUpdate = now;
        clock.initialized = true;
        return false;
    }

    const uint32_t elapsed = now - clock.lastUpdate;
    if (elapsed < TORCH_FLAME_FRAME_DURATION_MS) return false;

    const uint32_t steps = elapsed / TORCH_FLAME_FRAME_DURATION_MS;
    clock.lastUpdate += steps * TORCH_FLAME_FRAME_DURATION_MS;
    clock.frame = static_cast<uint8_t>(
        (clock.frame + steps) % TORCH_FLAME_FRAME_COUNT);
    return true;
}

uint8_t getTorchAnimationFrame(
    const TorchAnimationClock& clock,
    uint8_t phaseOffset)
{
    return static_cast<uint8_t>(
        (clock.frame + phaseOffset) % TORCH_FLAME_FRAME_COUNT);
}

uint8_t getCurrentTorchAnimationFrame(uint8_t phaseOffset)
{
    return getTorchAnimationFrame(torchClock, phaseOffset);
}

void drawTorchFlameBackdrop(
    int16_t x,
    int16_t y,
    uint16_t darkColor,
    uint16_t edgeColor)
{
    tft.fillRoundRect(
        x, y, TORCH_FLAME_WIDTH, TORCH_FLAME_HEIGHT, 2, darkColor);
    tft.drawFastVLine(x + 1, y + 2, 4, edgeColor);
    tft.drawPixel(x + 2, y + 1, edgeColor);
    tft.drawFastHLine(x + 2, y + 7, 3, edgeColor);
}

void drawTorchFlame(int16_t x, int16_t y, uint8_t frame)
{
    drawTorchFlame(x, y, frame, flameDefault);
}

void drawTorchFlame(int16_t x, int16_t y, uint8_t frame,
                    const TorchFlamePalette& palette)
{
    const uint16_t FLAME_OUTER = palette.outer;
    const uint16_t FLAME_MIDDLE = palette.middle;
    const uint16_t FLAME_INNER = palette.inner;
    const uint16_t FLAME_HOT = palette.hot;
    switch (frame % TORCH_FLAME_FRAME_COUNT)
    {
        case 0:
            tft.fillTriangle(x + 4, y, x + 1, y + 7,
                             x + 5, y + 7, FLAME_OUTER);
            tft.drawPixel(x + 5, y + 3, FLAME_OUTER);
            tft.fillTriangle(x + 4, y + 2, x + 2, y + 7,
                             x + 5, y + 7, FLAME_MIDDLE);
            tft.fillTriangle(x + 3, y + 4, x + 3, y + 7,
                             x + 5, y + 7, FLAME_INNER);
            tft.drawPixel(x + 4, y + 6, FLAME_HOT);
            break;

        case 1:
            tft.fillTriangle(x + 2, y, x + 1, y + 7,
                             x + 5, y + 7, FLAME_OUTER);
            tft.drawPixel(x + 1, y + 3, FLAME_OUTER);
            tft.fillTriangle(x + 2, y + 2, x + 1, y + 7,
                             x + 4, y + 7, FLAME_MIDDLE);
            tft.fillTriangle(x + 3, y + 4, x + 2, y + 7,
                             x + 4, y + 7, FLAME_INNER);
            tft.drawPixel(x + 3, y + 6, FLAME_HOT);
            break;

        case 2:
            tft.fillTriangle(x + 3, y, x + 1, y + 7,
                             x + 5, y + 7, FLAME_OUTER);
            tft.drawFastVLine(x + 3, y + 1, 3, FLAME_OUTER);
            tft.fillTriangle(x + 3, y + 2, x + 2, y + 7,
                             x + 4, y + 7, FLAME_MIDDLE);
            tft.fillTriangle(x + 3, y + 4, x + 2, y + 7,
                             x + 4, y + 7, FLAME_INNER);
            tft.drawFastVLine(x + 3, y + 6, 2, FLAME_HOT);
            break;

        default:
            tft.fillTriangle(x + 2, y + 1, x + 1, y + 7,
                             x + 5, y + 7, FLAME_OUTER);
            tft.drawLine(x + 4, y + 2, x + 5, y + 4, FLAME_OUTER);
            tft.fillTriangle(x + 4, y + 3, x + 2, y + 7,
                             x + 5, y + 7, FLAME_MIDDLE);
            tft.fillTriangle(x + 3, y + 4, x + 3, y + 7,
                             x + 4, y + 7, FLAME_INNER);
            tft.drawPixel(x + 3, y + 6, FLAME_HOT);
            break;
    }
}

void updateEnvironmentalTorchAnimation()
{
    if (!advanceTorchAnimationClock(torchClock, millis())) return;

    if (gameState == GAME_TOWN)
        requestTownTorchAnimationRedraw();
    else if (gameState == GAME_DUNGEON)
        requestDungeonTorchAnimationRedraw();
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "context_fields.h"
PFME_CONTEXT_FIELD(torchClock);
#endif
