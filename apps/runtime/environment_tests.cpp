#include "runtime.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/flight.h"
#include "dungeon/forcedmovement.h"
#include "dungeon/roomdraw.h"
#include "dungeon/roomgen.h"
#include "dungeon/terraingear.h"
#include "map/search.h"
#include "multiplayer/multiplayer_activity.h"
#include <Arduino.h>
#include <Adafruit_ST7789.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

extern Adafruit_ST7789 tft;

namespace {
void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

Entity testActor()
{
    Entity actor{};
    actor.type = ENTITY_PLAYER;
    actor.active = true;
    actor.x = actor.y = 5;
    actor.character.characterClass = CLASS_FIGHTER;
    actor.character.state = STATE_ALIVE;
    actor.character.health.currentHP = actor.character.health.maxHP = 100;
    actor.character.abilities = {14, 14, 14, 10, 10, 10};
    return actor;
}

void writePreview(const DungeonRoom& room)
{
    tft.fillScreen(0);
    drawRoom(room);
    const auto* pixels = tft.getBuffer();
    check(pixels != nullptr, "no native render buffer");
    std::ofstream image("h9-environment-preview.ppm", std::ios::binary);
    check(image.good(), "could not write H9 preview");
    image << "P6\n" << DUNGEON_PIXEL_WIDTH << ' ' << DUNGEON_PIXEL_HEIGHT << "\n255\n";
    for (int i = 0; i < DUNGEON_PIXEL_WIDTH * DUNGEON_PIXEL_HEIGHT; ++i) {
        const uint16_t p = pixels[i];
        image.put(char((p >> 11) * 255 / 31));
        image.put(char(((p >> 5) & 63) * 255 / 63));
        image.put(char((p & 31) * 255 / 31));
    }
}

void checkPits()
{
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.runActive = true;
    auto& room = dungeon.rooms[0];
    room = DungeonRoom{};
    for (auto& row : room.map.tiles)
        for (auto& tile : row) tile = TILE_FLOOR;
    for (int depth = 0; depth < 4; ++depth) {
        auto& trap = room.traps[0];
        trap = TrapInstance{};
        trap.id = TRAP_CONCEALED_PIT;
        trap.x = trap.y = 5;
        trap.level = 5;
        trap.hp = getTrapMaxHP(trap);
        trap.controlGroup = static_cast<uint8_t>(depth | depth << 2);
        auto actor = testActor();
        check(getTrapPerceptionDC(trap) == 10 + 5 * depth &&
            getTrapSaveDC(trap) == 15, "unexpected pit DC");
        check(triggerEnvironmentalPit(actor, trap, 1), "pit failed to trigger");
        const int feet = 5 + 5 * depth, dice = feet / 10;
        const int damage = 100 - actor.character.health.currentHP;
        check(getEffectiveElevationFeet(actor, 5, 5) == -feet &&
            damage >= dice && damage <= 6 * dice, "incorrect depth or fall damage");
        check(!triggerEnvironmentalPit(actor, trap, 1), "pit retriggered");
        check(attemptEnvironmentalPitEscape(actor, false, 20) &&
            actor.x == 6 && !hasCondition(actor.character, CONDITION_PIT_BOTTOM),
            "ordinary climb did not escape pit");
        trap.triggered = trap.discovered = false;
        actor = testActor();
        check(triggerEnvironmentalPit(actor, trap, 20) && actor.x == 6 &&
            actor.character.health.currentHP == 100, "successful Reflex save fell");
    }
    auto actor = testActor();
    auto& trap = room.traps[0];
    trap.id = TRAP_SPIKE_PIT;
    trap.controlGroup = 0;
    trap.triggered = trap.discovered = false;
    check(triggerEnvironmentalPit(actor, trap, 1) &&
        actor.character.health.currentHP < 100, "shallow spike pit caused no damage");
    check(addItem(actor.character, ITEM_LADDER), "ladder fixture inventory");
    auto ally = testActor();
    ally.x = 4;
    check(addItem(ally.character, ITEM_LADDER) &&
        useTerrainGear(ally, TerrainGearAction::Ladder, 5, 5, false, 20) ==
            TerrainGearResult::Success &&
        useTerrainGear(actor, TerrainGearAction::Rescue, 5, 5, false, 1) ==
            TerrainGearResult::Success && actor.x == 4,
        "shared ladder did not allow escape");
    room.terrainGear[0] = TerrainGear{};
    actor = testActor();
    actor.x = 4;
    trap.id = TRAP_CONCEALED_PIT;
    trap.controlGroup = 3;
    ForcedMovement push;
    push.dx = 1;
    push.tiles = 2;
    const auto forced = forceMove(actor, push);
    check(forced.tiles == 1 && forced.fallFeet == 20 && forced.damage >= 2 &&
        forced.damage <= 12 && hasCondition(actor.character, CONDITION_PIT_BOTTOM),
        "forced movement failed to fall once into an open pit");
    check(addCondition(actor.character, CONDITION_FLYING, 0, 20) &&
        changeFlightAltitude(actor, 1, false) && isAirborne(actor) &&
        !hasCondition(actor.character, CONDITION_PIT_BOTTOM),
        "flight did not escape the pit");
    trap.discovered = trap.triggered = false;
    room.traps[1] = {TRAP_SPIKE_PLATE, 7, 5};
    room.suspicions[0] = {SUSPICION_DISTURBED_DUST, 7, 5};
    check(roundTripDungeonRoomSnapshotsForTest() &&
        room.traps[0].id == TRAP_NONE && room.traps[1].id == TRAP_NONE &&
        room.suspicions[0].type == SUSPICION_DISTURBED_DUST,
        "snapshot must conceal hidden traps and preserve public clues");
    trap = {TRAP_CONCEALED_PIT, 5, 5};
    trap.hp = getTrapMaxHP(trap);
    actor = testActor();
    actor.x = 4;
    check(resolveAuthoritativeSearchTile(actor, 5, 5, {20, 20, 20}).discoveredTrap ==
        TRAP_CONCEALED_PIT && !trap.triggered,
        "search did not reveal the pit without triggering it");
    actor.character.abilities.dexterity = 30;
    check(resolveAuthoritativeDisableDeviceTile(actor, 5, 5, 20) ==
        DisableResult::SUCCESS && trap.disabled && !trap.triggered,
        "disarm did not preserve the intact floor");

    room.secret = {uint8_t(5 * ROOM_WIDTH + 5), SECRET_POOL, SECRET_HIDDEN, 0};
    actor = testActor();
    actor.x = 4;
    check(addItem(actor.character, ITEM_FISHING_POLE) &&
        !collectSecretPool(dungeon, actor, 5, 5), "concealed pool was fishable");
    check(searchRoomSecret(dungeon, actor, 5, 5, 20) == SECRET_POOL_FOUND &&
        useTerrainGear(actor, TerrainGearAction::Fish, 5, 5, false) ==
            TerrainGearResult::Success && hasItem(actor.character, ITEM_EMPTY_GLASS_FLASK) &&
        !collectSecretPool(dungeon, actor, 5, 5), "pool reward was not single-use");
    room.type = ROOM_EMPTY;
    room.secret.tile += ROOM_WIDTH * 2;
    room.secret.state = SECRET_REVEALED;
    room.traps[0] = {TRAP_SPIKE_PIT, 8, 5};
    room.traps[0].triggered = room.traps[0].discovered = true;
    writePreview(room);
}

void checkGeneration()
{
    unsigned branches = 0, second = 0, caches = 0, surprises = 0, pools = 0;
    unsigned pits = 0, eligible = 0, slopedFeatures = 0;
    bool opened = false;
    for (int seed = 1; seed <= 240; ++seed) {
        player = testActor().character;
        player.level = 1 + seed % 20;
        gameState = GAME_DUNGEON;
        randomSeed(seed * 7717);
        generateDungeon(dungeon);
        check(dungeon.runActive, "dungeon did not generate");
        const auto rooms = dungeon.roomCount;
        const auto boss = dungeon.bossRoom;
        const auto reward = dungeon.treasureRoom;
        unsigned planned = 0;
        for (uint8_t i = 0; i < rooms; ++i) {
            auto& room = dungeon.rooms[i];
            if (room.puzzleType == PUZZLE_NONE && (room.type == ROOM_COMBAT ||
                room.type == ROOM_AMBUSH || room.type == ROOM_EMPTY)) ++eligible;
            if (room.secret.kind == SECRET_CACHE) ++caches;
            if (room.secret.kind == SECRET_SURPRISE) ++surprises;
            if (room.secret.kind == SECRET_POOL) ++pools;
            bool hasFeature = room.secret.kind != SECRET_NONE;
            for (const auto& trap : room.traps) {
                if (!isEnvironmentalPit(trap)) continue;
                ++pits;
                hasFeature = true;
            }
            const auto transition = (room.map.elevation[ROOM_HEIGHT / 2][ROOM_WIDTH / 2] >> 3) & 7;
            if (hasFeature &&
                (transition == ELEVATION_GENTLE_SLOPE || transition == ELEVATION_STEEP_SLOPE))
                ++slopedFeatures;
            if (room.secret.kind != SECRET_BRANCH) continue;
            ++planned;
            check(i != boss && i != reward &&
                room.map.tiles[room.secret.tile / ROOM_WIDTH]
                              [room.secret.tile % ROOM_WIDTH] == TILE_WALL,
                "branch visible or occupied a required room");
            if (opened) continue;
            const int x = room.secret.tile % ROOM_WIDTH, y = room.secret.tile / ROOM_WIDTH;
            auto actor = testActor();
            actor.x = std::clamp(x, 1, ROOM_WIDTH - 2);
            actor.y = std::clamp(y, 1, ROOM_HEIGHT - 2);
            actor.character.abilities = {30, 30, 10, 30, 30, 10};
            dungeon.currentRoom = i;
            check(searchRoomSecret(dungeon, actor, x, y, 1) == SECRET_NOTHING,
                "failed Perception revealed a branch");
            room.secret.lastSearch = 0;
            check(searchRoomSecret(dungeon, actor, x, y, 20) == SECRET_FOUND &&
                searchRoomSecret(dungeon, actor, x, y, 20) == SECRET_NOTHING &&
                dungeon.roomCount == rooms, "reveal or retry guard failed");
            room.secret.lastSearch = 0;
            check(searchRoomSecret(dungeon, actor, x, y, 20) == SECRET_PASSAGE_OPENED &&
                dungeon.roomCount == rooms + 1 && dungeon.bossRoom == boss &&
                dungeon.treasureRoom == reward &&
                validateRoomConnectivity(dungeon.rooms[rooms], false),
                "optional branch damaged mandatory topology");
            check(roundTripDungeonRoomSnapshotsForTest() &&
                room.secret.state == SECRET_OPEN && room.secret.destination == rooms,
                "opened passage lost in snapshots");
            opened = true;
        }
        if (planned) ++branches;
        if (planned > 1) ++second;
    }
    check(opened && second && caches && surprises && pools && pits && slopedFeatures,
          "missing generated features");
    std::cout << "240 dungeons, " << eligible << " eligible rooms: " << branches
              << " with branches, " << second << " with two; " << caches
              << " caches, " << surprises << " surprises, " << pools << " pools, "
              << pits << " pits, " << slopedFeatures << " features in sloped rooms\n";
}
}

int main()
{
    try {
        pfme::runtime::initialize(42);
        gameState = GAME_DUNGEON;
        checkPits();
        checkGeneration();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
