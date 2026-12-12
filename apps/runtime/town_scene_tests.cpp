#include "runtime.h"
#include "controller_slots.h"
#include "data/game.h"
#include "graphics/messagelog.h"
#include "graphics/torchflame.h"
#include "graphics/townscene.h"
#include "input/menu.h"
#include "town/town.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace
{
using namespace pfme::runtime;

void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void wait(unsigned milliseconds)
{
    while (milliseconds != 0)
    {
        const unsigned step = std::min(milliseconds, 10u);
        advance(step);
        milliseconds -= step;
    }
}

void tap(const char* action)
{
    check(controllerInput(0, action, true), "input down");
    wait(30);
    check(controllerInput(0, action, false), "input up");
    wait(310);
}

void enterTown()
{
    tap("a");
    tap("a");
    tap("a");
    tap("a");
    tap("a");
    tap("encoder");
    check(gameState == GAME_TOWN, "character creation reaches Town");
    wait(20);
}

size_t highlightPixels(const TownLocationDefinition& location)
{
    const uint16_t* frame = controllerPixels(0);
    size_t count = 0;
    // The alley artwork now contains gold pixels. The selection outline has
    // a continuous straight top edge distinct from decorative sprite colors.
    for (int x = location.x + 4;
         x < location.x + location.width - 4; ++x)
        if (frame[location.y * 240 + x] == TOWN_SELECTION_COLOR) ++count;
    return count;
}

void checkSingleHighlight(TownOption selected)
{
    uint8_t highlighted = 0;
    for (uint8_t index = 0; index < TOWN_OPTION_COUNT; ++index)
    {
        const TownOption option = static_cast<TownOption>(index);
        const size_t pixels = highlightPixels(getTownLocation(option));
        if (pixels >= static_cast<size_t>(
                getTownLocation(option).width - 10))
        {
            ++highlighted;
            if (option != selected)
            {
                std::cerr << "unexpected highlight selected="
                          << static_cast<int>(selected) << " location="
                          << static_cast<int>(option) << " pixels="
                          << pixels << '\n';
                check(false, "gold outline belongs to selected location");
            }
        }
    }
    check(highlighted == 1, "exactly one Town location is highlighted");
}

uint32_t panelFingerprint()
{
    const uint16_t* frame = controllerPixels(0);
    uint32_t hash = 2166136261u;
    for (int y = TOWN_SCENE_HEIGHT; y < 240; ++y)
        for (int x = 0; x < 240; ++x)
        {
            hash ^= frame[y * 240 + x];
            hash *= 16777619u;
        }
    return hash;
}

uint32_t sceneFingerprint()
{
    const uint16_t* frame = controllerPixels(0);
    uint32_t hash = 2166136261u;
    for (int y = 0; y < TOWN_SCENE_HEIGHT; ++y)
        for (int x = 0; x < 240; ++x)
        {
            hash ^= frame[y * 240 + x];
            hash *= 16777619u;
        }
    return hash;
}

void waitForNextTorchFrame()
{
    const uint8_t before = getCurrentTorchAnimationFrame(0);
    for (uint8_t step = 0; step < 16; ++step)
    {
        wait(10);
        if (getCurrentTorchAnimationFrame(0) != before) return;
    }
    check(false, "torch frame advances within 150 ms");
}
}

int main()
{
    try
    {
        TorchAnimationClock clock;
        check(!advanceTorchAnimationClock(clock, 100),
              "clock initialization does not skip a frame");
        check(!advanceTorchAnimationClock(clock, 249),
              "torch frame remains for 149 ms");
        check(advanceTorchAnimationClock(clock, 250) && clock.frame == 1,
              "torch frame advances at 150 ms");
        check(advanceTorchAnimationClock(clock, 700) && clock.frame == 0,
              "clock catches up without queuing redraws");
        for (uint8_t phase = 0; phase < TORCH_FLAME_FRAME_COUNT; ++phase)
            check(getTorchAnimationFrame(clock, phase) == phase,
                  "phase offsets select distinct frames");

        TorchAnimationClock rolloverClock;
        const uint32_t nearRollover =
            std::numeric_limits<uint32_t>::max() - 50u;
        check(!advanceTorchAnimationClock(rolloverClock, nearRollover),
              "rollover clock initializes");
        check(!advanceTorchAnimationClock(rolloverClock, 98u),
              "rollover-safe elapsed time retains 149 ms frame");
        check(advanceTorchAnimationClock(rolloverClock, 99u) &&
              rolloverClock.frame == 1,
              "rollover-safe clock advances at 150 ms");

        initializeControllers(1);
        ControllerState state;
        check(bindController(0, state), "bind controller");
        enterTown();

        check(TOWN_OPTION_COUNT == 9, "all nine Town locations exist");
        for (uint8_t index = 0; index < TOWN_OPTION_COUNT; ++index)
        {
            const TownLocationDefinition& location = getTownLocation(
                static_cast<TownOption>(index));
            check(location.id == index, "Town location IDs remain stable");
            check(location.displayName != nullptr &&
                  location.displayName[0] != '\0', "location has a name");
            check(location.description != nullptr &&
                  location.description[0] != '\0',
                  "location has a description");
            check(location.x >= 0 && location.y >= 0 &&
                  location.x + location.width <= 240 &&
                  location.y + location.height <= TOWN_SCENE_HEIGHT,
                  "location geometry fits the scene");
        }
        check(!getTownLocation(TOWN_BARN).available &&
              !getTownLocation(TOWN_CASTLE).available &&
              getTownLocation(TOWN_MYSTERIOUS_ALLEY).available,
              "Shady Fellow alley is open while future locations stay closed");

        check(townSelection == TOWN_STAY_HOME,
              "Town opens focused on the player's house");
        const uint32_t torchPanel = panelFingerprint();
        const std::vector<uint16_t> torchStart(
            controllerPixels(0), controllerPixels(0) + 57600);
        std::vector<uint32_t> torchFrames = {sceneFingerprint()};
        waitForNextTorchFrame();
        const uint16_t* torchNext = controllerPixels(0);
        size_t changedTorchPixels = 0;
        for (size_t index = 0; index < torchStart.size(); ++index)
        {
            if (torchStart[index] == torchNext[index]) continue;
            ++changedTorchPixels;
            check(isTownTorchAnimationPixel(
                      static_cast<int16_t>(index % 240),
                      static_cast<int16_t>(index / 240)),
                  "idle Town redraw changes only flame regions");
        }
        check(changedTorchPixels != 0, "Town torches flicker while idle");
        check(panelFingerprint() == torchPanel,
              "torch animation leaves information panel untouched");
        checkSingleHighlight(TOWN_STAY_HOME);
        torchFrames.push_back(sceneFingerprint());
        for (uint8_t frame = 2; frame < TORCH_FLAME_FRAME_COUNT; ++frame)
        {
            waitForNextTorchFrame();
            check(std::find(torchFrames.begin(), torchFrames.end(),
                            sceneFingerprint()) == torchFrames.end(),
                  "each Town flame frame is visually distinct");
            torchFrames.push_back(sceneFingerprint());
            checkSingleHighlight(TOWN_STAY_HOME);
        }
        waitForNextTorchFrame();
        check(std::equal(torchStart.begin(), torchStart.end(),
                         controllerPixels(0)),
              "four-frame Town flame cycle restores the original scene");
        check(panelFingerprint() == torchPanel,
              "full flame cycle never redraws the information panel");

        bool visited[TOWN_OPTION_COUNT] = {};
        uint32_t priorPanel = panelFingerprint();
        for (uint8_t step = 0; step < TOWN_OPTION_COUNT; ++step)
        {
            check(!visited[townSelection], "clockwise selection does not repeat early");
            visited[townSelection] = true;
            checkSingleHighlight(townSelection);
            tap("cw");
            check(panelFingerprint() != priorPanel,
                  "information panel updates with selection");
            priorPanel = panelFingerprint();
            const uint16_t* incrementalFrame = controllerPixels(0);
            const std::vector<uint16_t> incremental(
                incrementalFrame, incrementalFrame + 57600);
            invalidateTownScene();
            redrawType = REDRAW_FULL;
            needsRedraw = true;
            wait(20);
            const uint16_t* cleanFrame = controllerPixels(0);
            if (!std::equal(incremental.begin(), incremental.end(), cleanFrame))
            {
                for (size_t index = 0; index < incremental.size(); ++index)
                    if (incremental[index] != cleanFrame[index] &&
                        !isTownTorchAnimationPixel(
                            static_cast<int16_t>(index % 240),
                            static_cast<int16_t>(index / 240)))
                    {
                        std::cerr << "redraw mismatch step="
                                  << static_cast<int>(step) << " selected="
                                  << static_cast<int>(townSelection) << " x="
                                  << index % 240 << " y=" << index / 240
                                  << " incremental=" << incremental[index]
                                  << " clean=" << cleanFrame[index] << '\n';
                        break;
                    }
                bool onlyTorchPixelsDiffer = true;
                for (size_t index = 0; index < incremental.size(); ++index)
                    if (incremental[index] != cleanFrame[index] &&
                        !isTownTorchAnimationPixel(
                            static_cast<int16_t>(index % 240),
                            static_cast<int16_t>(index / 240)))
                    {
                        onlyTorchPixelsDiffer = false;
                        break;
                    }
                check(onlyTorchPixelsDiffer,
                      "incremental selection redraw matches a clean full scene");
            }
        }
        check(townSelection == TOWN_STAY_HOME,
              "clockwise Town selection wraps");

        tap("ccw");
        check(townSelection == TOWN_MYSTERIOUS_ALLEY,
              "counterclockwise Town selection wraps");
        checkSingleHighlight(TOWN_MYSTERIOUS_ALLEY);
        for (TownOption option :
             {TOWN_BARN, TOWN_CASTLE})
        {
            townSelection = option;
            redrawType = REDRAW_FULL;
            needsRedraw = true;
            wait(20);
            const uint32_t futurePanel = panelFingerprint();
            tap("a");
            check(gameState == GAME_TOWN && !menuState.isOpen,
                  "unavailable location keeps control in Town");
            check(std::strstr(getGameMessage(), "currently") != nullptr,
                  "unavailable selection supplies clear feedback");
            check(panelFingerprint() == futurePanel,
                  "unavailable feedback preserves the location panel");
        }

        townSelection = TOWN_MYSTERIOUS_ALLEY;
        redrawType = REDRAW_FULL;
        needsRedraw = true;
        wait(20);
        checkSingleHighlight(TOWN_MYSTERIOUS_ALLEY);
        tap("a");
        check(menuState.isOpen && menuState.menuStack[0] != nullptr &&
              std::strcmp(menuState.menuStack[0]->title,
                          "Shady Fellow") == 0,
              "available alley opens the existing Shady Fellow menu");
        tap("b");
        check(!menuState.isOpen && gameState == GAME_TOWN,
              "leaving Shady Fellow returns to Town");

        tap("cw");
        check(townSelection == TOWN_STAY_HOME,
              "moving from the final location wraps to Home");
        tap("a");
        check(isTownHomeOpen(), "player house opens Stay Home");
        tap("b");
        check(!isTownHomeOpen(), "Stay Home returns to Town scene");
        checkSingleHighlight(TOWN_STAY_HOME);

        townSelection = TOWN_SHOP;
        redrawType = REDRAW_FULL;
        needsRedraw = true;
        wait(20);
        tap("a");
        check(menuState.isOpen, "Shop location activates existing shop menu");
        tap("b");
        check(!menuState.isOpen, "Shop returns to Town scene");

        townSelection = TOWN_BULLETIN_BOARD;
        redrawType = REDRAW_FULL;
        needsRedraw = true;
        wait(20);
        tap("a");
        check(menuState.isOpen && menuState.menuStack[0] != nullptr &&
              std::strcmp(menuState.menuStack[0]->title,
                          "Bulletin Board") == 0,
              "Bulletin Board activates existing party menu");

        std::cout << "Town scene rendering and navigation tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
