#include "runtime.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeongraph.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/elevationgen.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/forcedmovement.h"
#include "dungeon/monsterscripts.h"
#include "dungeon/roomdraw.h"
#include "dungeon/roomgen.h"
#include "graphics/display.h"
#include "map/playermovement.h"
#include "map/activemap.h"
#include "map/mapeffects.h"
#include "multiplayer/multiplayer_activity.h"
#include <Adafruit_ST7789.h>
#include <Arduino.h>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>
#include <string>

extern Adafruit_ST7789 tft;

namespace {
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void initPlayer(int level)
{
    player = Character{};
    player.characterClass = CLASS_FIGHTER;
    player.level = level;
    player.team = TEAM_PLAYER;
    player.state = STATE_ALIVE;
    player.health.currentHP = player.health.maxHP = 100;
    player.abilities = {18, 14, 14, 10, 10, 10};
    gameState = GAME_DUNGEON;
}

void preview(const DungeonRoom& room, const std::string& path, bool actors = false)
{
    tft.fillScreen(0);
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x) drawRoomTile(room, x, y);
    if (actors)
        for (uint8_t i = 0; i < dungeon.entityCount; ++i) {
            auto& entity = dungeon.entities[i];
            entity.revealedToPlayer = entity.visibleToPlayer = true;
            drawEntity(entity);
        }
    const uint16_t* pixels = tft.getBuffer();
    std::ofstream file(path, std::ios::binary);
    check(file.good() && pixels, "preview output unavailable");
    file << "P6\n" << DUNGEON_PIXEL_WIDTH << ' ' << DUNGEON_PIXEL_HEIGHT << "\n255\n";
    for (int i = 0; i < DUNGEON_PIXEL_WIDTH * DUNGEON_PIXEL_HEIGHT; ++i) {
        const auto rgb = pixels[i];
        file.put(static_cast<char>((rgb >> 11) * 255 / 31));
        file.put(static_cast<char>(((rgb >> 5) & 63) * 255 / 63));
        file.put(static_cast<char>((rgb & 31) * 255 / 31));
    }
}

bool fullySloped(const DungeonRoom& room, Direction* direction = nullptr)
{
    int low = 5, high = -1;
    ElevationTile sample;
    bool seen = false;
    for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
        for (int x = 1; x < ROOM_WIDTH - 1; ++x) {
            if (!isRoomGeometryWalkable(room.map.tiles[y][x])) continue;
            ElevationTile tile;
            if (!getTileElevation(room.map, x, y, tile) ||
                (tile.transition != ELEVATION_GENTLE_SLOPE &&
                 tile.transition != ELEVATION_STEEP_SLOPE)) return false;
            if (seen && (sample.uphill != tile.uphill ||
                         sample.transition != tile.transition)) return false;
            sample = tile;
            seen = true;
            if (tile.level < low) low = tile.level;
            if (tile.level > high) high = tile.level;
        }
    if (!seen || low != 0 || high != 4) return false;
    if (direction) *direction = sample.uphill;
    return true;
}

int verifyLoadedMonsters(const DungeonRoom& room, int seed)
{
    int count = 0;
    for (uint8_t i = 0; i < dungeon.entityCount; ++i) {
        const Entity& entity = dungeon.entities[i];
        if (!entity.active || entity.type != ENTITY_MONSTER) continue;
        ++count;
        for (int dy = 0; dy < getEntityTileHeight(entity); ++dy)
            for (int dx = 0; dx < getEntityTileWidth(entity); ++dx) {
                const int px = entity.x + dx, py = entity.y + dy;
                if (!(px >= 1 && px < ROOM_WIDTH - 1 && py >= 1 && py < ROOM_HEIGHT - 1 &&
                      isDungeonFloorTerrain(room.map.tiles[py][px]) &&
                      !isTerrainGap(room, px, py))) {
                    std::cerr << "H8 location seed=" << seed << " level=" << +dungeon.encounterLevel
                              << " room=" << +dungeon.currentRoom << " shape=" << +room.shape
                              << " creature=" << +entity.monsterID << " tile=" << px << ',' << py
                              << " origin=" << +entity.x << ',' << +entity.y << '\n';
                    for (int yy = 0; yy < ROOM_HEIGHT; ++yy) {
                        for (int xx = 0; xx < ROOM_WIDTH; ++xx)
                            std::cerr << (isDungeonFloorTerrain(room.map.tiles[yy][xx])
                                ? char('0' + (room.map.elevation[yy][xx] & 7))
                                : room.map.tiles[yy][xx] == TILE_DOOR ? 'D' : '#');
                        std::cerr << '\n';
                    }
                    throw std::runtime_error("invalid spawned monster footprint");
                }
                for (uint8_t j = 0; j < dungeon.entityCount; ++j)
                    if (j != i && dungeon.entities[j].active &&
                        dungeon.entities[j].type == ENTITY_MONSTER)
                        check(!entityOccupiesTile(dungeon.entities[j], px, py),
                              "overlapping monster placements");
            }
    }
    return count;
}

void sampleProduction(const char* output, int seedsPerLevel)
{
    uint32_t selected[ELEVATION_LAYOUT_COUNT]{}, accepted[ELEVATION_LAYOUT_COUNT]{};
    uint32_t sites[3]{};
    unsigned count = 0, actualElevated = 0, actualFull = 0, repairs = 0, fallbacks = 0;
    unsigned insufficient = 0, disconnected = 0, cliff = 0, orientations = 0;
    unsigned spawned = 0, slopeSpawns = 0, loaded = 0;
    unsigned secretDungeons = 0, secondSecrets = 0, caches = 0, pits = 0;
    unsigned surprises = 0, fullWithFeatures = 0, environmentalEligible = 0;
    size_t maxDetailSize = 0;
    unsigned byTheme[5]{};
    uint64_t generationUs = 0;
    bool pictured[ELEVATION_LAYOUT_COUNT]{};
    for (int level = 1; level <= 20; ++level) {
        if (seedsPerLevel >= 500) std::cerr << "Generating level " << level << '\n';
        for (int seed = 1; seed <= seedsPerLevel; ++seed) {
            initPlayer(level);
            randomSeed(1009 * seed + 131 * level);
            ElevationGenerationStatistics stats;
            const auto start = std::chrono::steady_clock::now();
            generateDungeon(dungeon, nullptr, &stats);
            generationUs += std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - start).count();
            check(dungeon.runActive, "ordinary dungeon generation failed");
            if (!validateDungeonTopology(dungeon)) {
                std::cerr << "Invalid topology: level=" << level << " seed=" << seed << '\n';
                check(false, "generated topology invalid");
            }
            for (unsigned k = 0; k < ELEVATION_LAYOUT_COUNT; ++k) {
                selected[k] += stats.selected[k];
                accepted[k] += stats.accepted[k];
            }
            repairs += stats.repairs;
            fallbacks += stats.fallbacks;
            insufficient += stats.insufficientSpan;
            disconnected += stats.disconnected;
            cliff += stats.cliffOnlyAccess;
            unsigned secrets = 0;
            for (uint8_t i = 0; i < dungeon.roomCount; ++i) {
                auto& room = dungeon.rooms[i];
                const auto kind = room.secret.kind;
                if (room.puzzleType == PUZZLE_NONE && (room.type == ROOM_COMBAT ||
                    room.type == ROOM_AMBUSH || room.type == ROOM_EMPTY))
                    ++environmentalEligible;
                if (kind == SECRET_BRANCH) {
                    ++secrets;
                    check(i != dungeon.bossRoom && i != dungeon.treasureRoom &&
                        room.secret.destination == NO_ROOM &&
                        room.map.tiles[room.secret.tile / ROOM_WIDTH]
                                      [room.secret.tile % ROOM_WIDTH] == TILE_WALL,
                        "concealed branch replaced a mandatory passage");
                }
                caches += kind == SECRET_CACHE;
                surprises += kind == SECRET_SURPRISE || kind == SECRET_POOL;
                bool hasPit = false;
                for (const auto& trap : room.traps)
                    if (isEnvironmentalPit(trap)) { ++pits; hasPit = true; }
                if (!isProceduralElevationEligible(room)) {
                    for (const auto& row : room.map.elevation)
                        for (uint8_t h : row) check(h == 0, "elevation entered a protected room");
                    continue;
                }
                ++count;
                ++byTheme[dungeon.encounterTheme];
                check(validateRoomConnectivity(room, false), "required objective unreachable");
                bool elevated = false;
                for (const auto& row : room.map.elevation)
                    for (uint8_t h : row) if (h & 7) elevated = true;
                actualElevated += elevated;
                Direction uphill = DIR_NORTH;
                const bool full = fullySloped(room, &uphill);
                if (full) {
                    ++actualFull;
                    orientations |= 1u << (uphill / 2);
                    fullWithFeatures += hasPit || kind != SECRET_NONE;
                }
                for (const auto& gear : room.terrainGear) {
                    if (gear.kind == TerrainGearKind::Anchor) ++sites[0];
                    if (gear.kind == TerrainGearKind::DifficultAnchor) ++sites[1];
                    if (gear.kind == TerrainGearKind::Gap) ++sites[2];
                }
                for (uint8_t d = 0; d < room.connectionCount; ++d) {
                    const auto& door = room.connections[d];
                    const auto step = directionOffsets[(door.direction + 4) % 8];
                    ElevationTile threshold, landing;
                    check(room.map.tiles[door.y][door.x] == TILE_DOOR &&
                          getTileElevation(room.map, door.x, door.y, threshold) &&
                          getTileElevation(room.map, door.x + step.dx, door.y + step.dy, landing) &&
                          threshold.level == landing.level &&
                          (!full || threshold.transition == landing.transition),
                          "door elevation does not match its landing");
                }
                if (elevated) {
                    dungeon.currentRoom = i;
                    check(loadRoom(dungeon, ENTRY_START), "elevated room failed to load");
                    const size_t detailSize = dungeonRoomDetailSizeForTest();
                    check(detailSize > 0, "generated room exceeds multiplayer detail buffer");
                    if (detailSize > maxDetailSize) maxDetailSize = detailSize;
                    ++loaded;
                    const int monsters = verifyLoadedMonsters(room, seed);
                    spawned += monsters;
                    if (full) slopeSpawns += monsters;
                    if (output && full && !pictured[4]) {
                        preview(room, std::string(output) + "/production-full-slope.ppm", true);
                        pictured[4] = true;
                    }
                }
            }
            secretDungeons += secrets > 0;
            secondSecrets += secrets > 1;
        }
    }
    check(count >= 1000, "production sample below minimum");
    check(actualElevated == count - accepted[0] && actualFull == accepted[4] &&
          actualFull > 0 && orientations == 15 && slopeSpawns > 0,
          "reported layouts disagree with actual terrain");
    check(fallbacks * 100 < count * 2 && actualFull * 100 >= selected[4] * 98 &&
          actualElevated * 100 > count * 53 && actualElevated * 100 < count * 67,
          "elevation distribution falls outside tolerances");
    check(byTheme[ENCOUNTER_GOBLIN] && byTheme[ENCOUNTER_UNDEAD] &&
          byTheme[ENCOUNTER_ABERRATION] && byTheme[ENCOUNTER_SPIDER],
          "production sample misses a dungeon theme");
    std::cout << "H8 eligible=" << count << " elevated=" << actualElevated
              << " full=" << actualFull << " rooms_loaded=" << loaded
              << " elevated_monsters=" << spawned << " full_slope_monsters=" << slopeSpawns
              << " max_room_detail_bytes=" << maxDetailSize
              << " generation_ms=" << generationUs / 1000.0 << '\n';
    const char* names[] = {"flat", "raised", "sunken", "partial", "full"};
    for (unsigned i = 0; i < ELEVATION_LAYOUT_COUNT; ++i)
        std::cout << "H8 " << names[i] << " selected=" << selected[i]
                  << " accepted=" << accepted[i] << '\n';
    std::cout << "H8 repairs=" << repairs << " fallbacks=" << fallbacks
              << " insufficient_span=" << insufficient << " disconnected=" << disconnected
              << " cliff_only=" << cliff << " anchors=" << sites[0] + sites[1]
              << " gaps=" << sites[2] << " invalid_placements=0 unreachable=0\n";
    std::cout << "H8 themes goblin=" << byTheme[ENCOUNTER_GOBLIN]
              << " undead=" << byTheme[ENCOUNTER_UNDEAD]
              << " aberration=" << byTheme[ENCOUNTER_ABERRATION]
              << " caverns=" << byTheme[ENCOUNTER_SPIDER] << '\n';
    std::cout << "H10 dungeons=" << 20 * seedsPerLevel << " secret_dungeons=" << secretDungeons
              << " two_secrets=" << secondSecrets << " environmental_rooms=" << environmentalEligible
              << " caches=" << caches << " pits=" << pits << " other=" << surprises
              << " full_with_features=" << fullWithFeatures << '\n';
}

void sampleMonsterMovement(int simulations)
{
    const MonsterID species[] = {
        MONSTER_BUGBEAR, MONSTER_GOBLIN_ARCHER, MONSTER_LESSER_GRAY_OOZE,
        MONSTER_GIANT_SPIDER, MONSTER_MANTICORE, MONSTER_BUGBEAR,
        MONSTER_LESSER_GRAY_OOZE, MONSTER_GRAY_OOZE, MONSTER_GIANT_SPIDER,
        MONSTER_MANTICORE
    };
    unsigned steps = 0, noRoute = 0, rerolls = 0, rushes = 0, pitEscapes = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int seed = 0; seed < simulations; ++seed) {
        const int scenario = seed % 10;
        randomSeed(1877 * (seed + 1));
        resetDungeonRun(dungeon);
        initPlayer(scenario == 5 ? 4 : 12);
        dungeon.roomCount = 1;
        dungeon.currentRoom = 0;
        dungeon.runActive = true;
        dungeon.entities = dungeon.activeDungeonEntities;
        auto& room = dungeon.rooms[0];
        room.type = ROOM_EMPTY;
        room.shape = SHAPE_SQUARE;
        generateRoom(room, 12);
        for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
            for (int x = 1; x < ROOM_WIDTH - 1; ++x)
                room.map.tiles[y][x] = TILE_FLOOR;
        if (scenario == 2 || scenario == 4 || scenario == 8 || scenario == 9)
            check(applyElevationLayout(room, ElevationLayout::FullSlope, DIR_EAST,
                                       ELEVATION_STEEP_SLOPE, 0), "stress slope fixture");
        if (scenario == 0 || scenario == 1 || scenario == 3)
            for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
                for (int x = 7; x < ROOM_WIDTH - 1; ++x)
                    setTileElevation(room.map, x, y, 2,
                        scenario == 0 ? ELEVATION_STAIRS : ELEVATION_VERTICAL_FACE, DIR_EAST);
        if (scenario == 6)
            for (int y = 0; y < ROOM_HEIGHT; ++y) room.map.tiles[y][7] = TILE_WALL;

        Entity* target = spawnEntity(dungeon.entities, dungeon.entityCount,
            ENTITY_PLAYER, scenario == 5 ? 7 : 3, 6);
        Entity* monster = spawnMonster(dungeon.entities, dungeon.entityCount,
            species[scenario], scenario == 3 ? 6 : 8, 6);
        check(target && monster, "stress fixture actor placement");
        target->character = player;
        if (scenario == 9) addCondition(target->character, CONDITION_FLYING, 1, 20);
        if (scenario == 5 || scenario == 7) {
            auto& pit = room.traps[0];
            pit.id = TRAP_CONCEALED_PIT;
            pit.x = scenario == 5 ? target->x - 1 : monster->x;
            pit.y = monster->y;
            pit.triggered = pit.discovered = true;
            if (scenario == 7) addCondition(monster->character, CONDITION_PIT_BOTTOM, 5, 0);
        }
        monster->turn.movementRemaining = 8;
        if (scenario == 5 && prefersBullRush(*monster, *target)) {
            const auto result = resolveBullRush(*monster, *target);
            rushes += result.succeeded;
        }
        unsigned attempted = 0;
        while (monster->turn.movementRemaining > 0 && attempted++ < 12) {
            const int oldX = monster->x, oldY = monster->y;
            const int oldHeight = getEffectiveElevationFeet(*monster, oldX, oldY);
            const unsigned oldBudget = monster->turn.movementRemaining;
            if (!moveMonsterForCombatTarget(*monster, *target, true)) {
                ++noRoute;
                break;
            }
            if (monster->x == oldX && monster->y == oldY &&
                getEffectiveElevationFeet(*monster, oldX, oldY) == oldHeight) {
                check(monster->turn.movementRemaining < oldBudget,
                      "claimed AI movement without progress or spending movement");
                ++rerolls;
            } else ++steps;
            check(monster->x > 0 && monster->y > 0 &&
                  monster->x + getEntityTileWidth(*monster) < ROOM_WIDTH &&
                  monster->y + getEntityTileHeight(*monster) < ROOM_HEIGHT,
                  "AI movement left valid room footprint");
        }
        check(attempted <= 12, "AI movement did not terminate within its action budget");
        if (scenario == 7 && !hasCondition(monster->character, CONDITION_PIT_BOTTOM))
            ++pitEscapes;
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    std::cout << "H10 movement_simulations=" << simulations << " steps=" << steps
              << " stopped=" << noRoute << " spent_on_failed_checks=" << rerolls
              << " successful_bull_rushes=" << rushes << " pit_escapes=" << pitEscapes
              << " elapsed_ms=" << ms << '\n';
    check(rushes > 0 && pitEscapes > 0, "monster stress missed Bull Rush or pit escape");
}

void fixtures(const char* output)
{
    resetDungeonRun(dungeon);
    initPlayer(9);
    dungeon.roomCount = 2;
    dungeon.currentRoom = 0;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.encounterLevel = 9;
    auto& room = dungeon.rooms[0];
    constexpr Direction directions[] = {DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST};
    for (auto uphill : directions) {
        room = DungeonRoom{};
        room.type = ROOM_COMBAT;
        room.shape = SHAPE_SQUARE;
        room.encounterTheme = ENCOUNTER_GOBLIN;
        dungeon.encounterTheme = room.encounterTheme;
        room.west = 1;
        check(addRoomConnection(room, DIR_WEST, 0, 6) &&
              addRoomConnection(room, DIR_EAST, ROOM_WIDTH - 1, 6), "fixture doors");
        generateRoom(room, 9);
        check(applyElevationLayout(room, ElevationLayout::FullSlope, uphill,
                  uphill == DIR_NORTH ? ELEVATION_GENTLE_SLOPE :
                                        ELEVATION_STEEP_SLOPE, 0) &&
              fullySloped(room) && validateRoomConnectivity(room, false),
              "all cardinal directions support connected 20-foot full grades");
        if (output) preview(room, std::string(output) + "/slope-" +
                            std::to_string(static_cast<int>(uphill)) + ".ppm");
    }
    room.map.slopeSurface = ELEVATION_CRUMBLING_STONE;
    auto plan = planElevationStep(room.map, 5, 6, 4, 6);
    check(plan.dc == 20, "crumbling steep grade uses its configured DC");
    room.map.slopeSurface = ELEVATION_SLIPPERY_STONE;
    check(planElevationStep(room.map, 5, 6, 4, 6).dc == 25,
          "slippery grade uses its configured DC");
    dungeon.entityCount = 0;
    room.map.tiles[6][12] = TILE_FLOOR;
    check(spawnMonster(dungeon.entities, dungeon.entityCount,
                       MONSTER_LESSER_GRAY_OOZE, 12, 6) != nullptr,
          "ooze placed at the bottom of the slippery incline");
    if (output) preview(room, std::string(output) + "/slippery-ooze.ppm", true);
    room.map.slopeSurface = ELEVATION_STEEP_ROCK;

    dungeon.entityCount = 0;
    room.map.tiles[6][4] = room.map.tiles[6][5] = TILE_FLOOR;
    Entity* archer = spawnMonster(dungeon.entities, dungeon.entityCount,
                                  MONSTER_GOBLIN_ARCHER, 4, 6);
    Entity* ooze = spawnMonster(dungeon.entities, dungeon.entityCount,
                                MONSTER_LESSER_GRAY_OOZE, 5, 6);
    check(archer && ooze, "spawn defined creatures directly on slope");
    check(getElevationAttackModifier(*archer, *ooze) == 1 &&
          hasLineOfSightBetweenFootprintsAt(*archer, 4, 6, *ooze),
          "archer can fire downhill from high ground");
    check(attemptElevationMove(*ooze, room.map, 6, 6, false, 20) ==
          ELEVATION_ATTEMPT_ALLOWED, "ordinary creature traverses a continuous slope");
    Entity large = *ooze;
    large.spriteHeight = large.spriteWidth = 32;
    check(canEntityTraverseElevation(large, room.map, 5, 6, 6, 6),
          "large ground footprint can follow a coherent grade");
    large.monsterID = MONSTER_GIANT_SPIDER;
    check(classifyRoomTraversal(room, 5, 6, 6, 6) == RoomTraversal::Skill &&
          classifyRoomTraversal(room, 5, 6, 6, 6, &large) == RoomTraversal::Capability,
          "room query distinguishes ordinary checks from climbing capability");
    ForcedMovement displacement;
    displacement.dx = 1;
    displacement.tiles = 1;
    displacement.acrobaticsRoll = 1;
    displacement.recoveryRoll = 1;
    check(forceMove(*ooze, displacement).tumbled,
          "forced movement can trigger downhill tumbling on a full slope");
    Entity climber;
    climber.type = ENTITY_PLAYER;
    climber.active = true;
    climber.character = player;
    climber.x = 4;
    climber.y = 8;
    room.map.tiles[8][4] = room.map.tiles[8][5] = TILE_FLOOR;
    room.terrainGear[0].kind = TerrainGearKind::Anchor;
    room.terrainGear[0].first = 8 * ROOM_WIDTH + 4;
    check(addItem(climber.character, ITEM_ROPE) &&
          useTerrainGear(climber, TerrainGearAction::Hemp, 5, 8, false) ==
              TerrainGearResult::Success, "secured rope fits a full slope");
    climber.x = 5;
    check(attemptElevationMove(climber, room.map, 4, 8, false, 10) ==
          ELEVATION_ATTEMPT_ALLOWED, "shared rope bonuses ease uphill traversal");
    if (output) preview(room, std::string(output) + "/goblin-and-ooze.ppm", true);
    clearMapEffects();
    room.map.slopeSurface = ELEVATION_CRUMBLING_STONE;
    uint8_t heights[ROOM_HEIGHT][ROOM_WIDTH];
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x) heights[y][x] = room.map.elevation[y][x];
    check(roundTripDungeonRoomSnapshotsForTest(), "full slope fits actual room snapshots");
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            check(heights[y][x] == room.map.elevation[y][x],
                  "world snapshot erased room elevation");
    check(room.map.slopeSurface == ELEVATION_CRUMBLING_STONE &&
          fullySloped(room), "reconnect preserves full slope and surface");

    auto& destination = dungeon.rooms[1];
    destination.~DungeonRoom();
    new (&destination) DungeonRoom{};
    destination.type = ROOM_EMPTY;
    destination.shape = SHAPE_SQUARE;
    destination.east = 0;
    check(addRoomConnection(destination, DIR_EAST, ROOM_WIDTH - 1, 6),
          "destination has a reciprocal doorway");
    generateRoom(destination, 9);
    check(applyElevationLayout(destination, ElevationLayout::FullSlope, DIR_WEST,
              ELEVATION_GENTLE_SLOPE, 0), "destination supports full slope");
    check(loadRoom(dungeon, ENTRY_WEST), "load player at high source landing");
    Entity* adventurer = getActiveMapPlayer();
    check(adventurer && adventurer->x == 1 &&
          getEffectiveElevationFeet(*adventurer, adventurer->x, adventurer->y) == 20,
          "source entrance is on the upper slope");
    addCondition(adventurer->character, CONDITION_FLYING, 1, 10);
    bool changed = false;
    check(tryMovePlayerAuthoritative(dungeon, adventurer->ownerPlayerID, DIR_WEST,
              true, changed) && changed && dungeon.currentRoom == 1,
          "ordinary doorway path connects two sloped rooms");
    adventurer = getActiveMapPlayer();
    check(adventurer && adventurer->x == ROOM_WIDTH - 2 && isAirborne(*adventurer) &&
          getEffectiveElevationFeet(*adventurer, adventurer->x, adventurer->y) == 5,
          "airborne arrival uses the destination height and preserves flight");
}
}

int main(int argc, char** argv)
{
    try {
        pfme::runtime::initialize(42);
        if (argc == 2 && std::string(argv[1]) == "--movement-stress") {
            sampleMonsterMovement(10000);
            return 0;
        }
        const char* output = argc >= 2 ? argv[1] : nullptr;
        const int seedsPerLevel = argc >= 3 ? std::atoi(argv[2]) : 12;
        check(seedsPerLevel >= 12 && seedsPerLevel <= 5000, "invalid seeds per level");
        sampleProduction(output, seedsPerLevel);
        if (seedsPerLevel >= 500) {
            std::cout.flush();
            std::cerr << "Starting monster movement simulations\n";
            sampleMonsterMovement(10000);
        }
        fixtures(output);
        std::cout << "H8 production and deterministic slope fixtures passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "H8 FAIL " << error.what() << '\n';
        return 1;
    }
}
