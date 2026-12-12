#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include "config.h"
#include "data/game.h"
#include "data/settings.h"
#include "audio/audio.h"
#include "characters/characters.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/bellpuzzle.h"
#include "dungeon/riddlepuzzle.h"
#include "map/awareness.h"
#include "map/monsteridle.h"
#include "graphics/elementalvisual.h"
#include "graphics/actionpose.h"
#include "graphics/torchflame.h"
#include "map/playermovement.h"
#include "dungeon/roomdraw.h"
#include "dungeon/roomgen.h"
#include "graphics/charcreationscreen.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "graphics/sprites.h"
#include "forest/forest.h"
#include "town/town.h"
#include "multiplayer/multiplayer_runtime.h"
#include "multiplayer/multiplayer_activity.h"

#include "input/buttons.h"
#include "input/menu.h"

#if defined(PFME_HARDWARE_DIAGNOSTICS)
static void printHardwareMemoryDiagnostics()
{
    Serial.println("Pathfinder Mini hardware diagnostics:");
    Serial.printf("  Flash: %u bytes\n", ESP.getFlashChipSize());
    Serial.printf("  PSRAM found: %s\n", psramFound() ? "yes" : "no");
    Serial.printf("  PSRAM total: %u bytes\n", ESP.getPsramSize());
    Serial.printf("  PSRAM free: %u bytes\n", ESP.getFreePsram());
}
#endif

void setup()
{
    Serial.begin(115200);

#ifndef PFME_NATIVE_CONTROLLER_CONTEXT
    if (!initializeForestEntityStorage())
    {
        Serial.println("Forest memory unavailable");
        while (true)
            delay(1000);
    }
#endif

#if defined(PFME_HARDWARE_DIAGNOSTICS)
    printHardwareMemoryDiagnostics();
#endif

    // Turn on backlight
    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, HIGH);

    // Start SPI
    SPI.begin(
        TFT_SCL,
        -1,
        TFT_SDA,
        TFT_CS);

    // Initialize display
    tft.init(240, 240);
    tft.setSPISpeed(40000000);
    tft.setRotation(0);

    // Initialize audio
    initAudio();
    loadGameSettings();

    // Seed random number generator
    randomSeed(esp_random());

    // ESP-NOW runs in station mode without joining a router. Failure leaves
    // all existing single-player systems available.
    initializeMultiplayerRuntime();

    // No dungeon run exists until the player chooses Explore Dungeon.
    resetDungeonRun(dungeon);

    // Initialize controls
    pinMode(ENCODER_CLK, INPUT_PULLUP);
    pinMode(ENCODER_DT, INPUT_PULLUP);
    pinMode(ENCODER_SW, INPUT_PULLUP);

    pinMode(BUTTON_A, INPUT_PULLUP);
    pinMode(BUTTON_B, INPUT_PULLUP);

    resetButtonStates();

    needsRedraw = true;
}

void loop()
{
    updateMultiplayerRuntime();
    updateCurrentRiddlemanDoorSequence(millis());

    if (!isMultiplayerActivityLoading() &&
        !isCurrentRiddlemanDoorOpening())
        handleButtons();

    if (!isMultiplayerExplorationActive() &&
        !isMultiplayerActivityLoading())
    {
        updateAwareness();
        updateElementalTrapCharges();
        updateMonsterIdleBehavior();
    }
    if (!isMultiplayerActivityLoading())
        updateElementalVisualEffect();

    if (!isMultiplayerActivityLoading())
        updateEntityActionPoses();

    if (combat.active)
    {
        updateCombat();
    }

    if (!isMultiplayerActivityLoading())
        updateMonsterVisibility();

    updateCurrentBellVisuals();
    updateGameMessage();
    updateTownRest();
    updateEnvironmentalTorchAnimation();
    updateAntimagicVisual();

    updateAudio();

    if (needsRedraw)
    {
        refreshDisplay();
    }

    if (gameState == GAME_START && !menuState.isOpen)
    {
        drawStartAnimation();
    }
}
