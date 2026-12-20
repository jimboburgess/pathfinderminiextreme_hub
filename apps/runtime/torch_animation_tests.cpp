#include "runtime.h"
#include "controller_slots.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/roomdraw.h"
#include "dungeon/dungeonlighting.h"
#include "graphics/display.h"
#include "graphics/torchflame.h"
#include "town/town.h"

#include <algorithm>
#include <iostream>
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
}

void waitForNextTorchFrame()
{
    const uint8_t before = getCurrentTorchAnimationFrame(0);
    for (uint8_t step = 0; step < 16; ++step)
    {
        wait(10);
        if (getCurrentTorchAnimationFrame(0) != before) return;
    }
    check(false, "dungeon torch frame advances within 150 ms");
}

bool pixelBelongsToLitTile(
    const DungeonRoom& room,
    size_t pixelIndex)
{
    const int x = static_cast<int>(pixelIndex % 240) / TILE_SIZE;
    const int y = static_cast<int>(pixelIndex / 240) / TILE_SIZE;
    return y < ROOM_HEIGHT &&
        (isDungeonTorchTile(room, x, y) ||
         dungeonLightForTile(room, dungeon.encounterTheme,
             static_cast<uint8_t>(x), static_cast<uint8_t>(y),
             getCurrentTorchAnimationFrame(0), 0).count != 0);
}
}

int main()
{
    try
    {
        initializeControllers(1);
        ControllerState state;
        check(bindController(0, state), "bind controller");
        enterTown();

        townSelection = TOWN_DUNGEON;
        redrawType = REDRAW_FULL;
        needsRedraw = true;
        wait(20);
        tap("a");
        check(gameState == GAME_DUNGEON,
              "Dungeon entrance activates existing dungeon flow");
        check(dungeon.currentRoom < dungeon.roomCount,
              "active dungeon room exists");

        DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
        for (int y = 0; y < ROOM_HEIGHT; ++y)
            for (int x = 0; x < ROOM_WIDTH; ++x)
                room.map.tiles[y][x] = TILE_VOID;
        for (int x = 1; x < ROOM_WIDTH - 1; ++x)
        {
            room.map.tiles[2][x] = TILE_WALL;
            room.map.tiles[3][x] = TILE_FLOOR;
        }
        for (int y = 4; y < ROOM_HEIGHT - 1; ++y)
            for (int x = 1; x < ROOM_WIDTH - 1; ++x)
                room.map.tiles[y][x] = TILE_FLOOR;

        uint8_t torchCount = 0;
        for (int y = 0; y < ROOM_HEIGHT; ++y)
            for (int x = 0; x < ROOM_WIDTH; ++x)
                if (isDungeonTorchTile(room, x, y)) ++torchCount;
        check(torchCount == 3,
              "deterministic wall dressing selects sparse dungeon torches");
        check(!isDungeonTorchTile(room, 2, 2),
              "not every eligible wall receives a torch");
        check(!isDungeonTorchTile(room, 1, 3),
              "floor tiles never become decorative torches");

        backgroundNeedsRedraw = true;
        redrawType = REDRAW_FULL;
        needsRedraw = true;
        wait(20);
        const std::vector<uint16_t> before(
            controllerPixels(0), controllerPixels(0) + 57600);

        waitForNextTorchFrame();
        const uint16_t* after = controllerPixels(0);
        size_t changedPixels = 0;
        for (size_t index = 0; index < before.size(); ++index)
        {
            if (before[index] == after[index]) continue;
            ++changedPixels;
            check(pixelBelongsToLitTile(room, index),
                  "dungeon idle redraw is confined to illuminated tiles");
        }
        check(changedPixels != 0, "dungeon torches flicker while idle");
        check(dirtyTileCount == 0,
              "torch dirty tiles are consumed by the normal renderer");
        check(room.map.tiles[2][1] == TILE_WALL &&
              room.map.tiles[3][1] == TILE_FLOOR,
              "cosmetic torches do not modify dungeon collision tiles");

        std::cout << "Shared Town and dungeon torch animation tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
