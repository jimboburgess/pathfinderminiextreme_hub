#include "map/searchdescriptions.h"

#include "dungeon/dungeon.h"
#include "dungeon/furniture.h"
#include "dungeon/roomdecor.h"
#include "dungeon/roomdraw.h"
#include "dungeon/roomgen.h"
#include "dungeon/traps.h"
#include "graphics/dungeonart.h"
#include "graphics/dungeonstone.h"
#include "dungeon/fountain.h"

namespace {
// Four short lines per visible surface. String literals reside in read-only
// program storage; no per-room or per-character narration state is saved.
const char* const lines[static_cast<unsigned>(SearchScene::COUNT)][4] = {
    {"Stone. In a dungeon. Astonishing.", "You have identified the floor.",
     "The stone continues its quiet career.", "Further research confirms: rock."},
    {"A crack. It declines to comment.", "This stone has structural regrets.",
     "The crack contains no ambitions.", "A fine crack. No treasure, though."},
    {"The edge has seen better boots.", "This stone has been walked on. Often.",
     "A chip with a long history.", "The floor is aging without grace."},
    {"You prefer not to name that stain.", "Something happened here. Alas.",
     "This stain predates your career.", "You regret touching the floor."},
    {"Moss has claimed a tiny kingdom.", "The stone is growing a beard.",
     "A modest garden, underfoot.", "The moss requests less foot traffic."},
    {"An uneven stone. Mind your pride.", "This floor has its ups and downs.",
     "The stone refuses to sit level.", "A poor choice for a ballroom."},
    {"A wall. Firm in its convictions.", "You inspect the wall. It wins.",
     "Solid work. Dubious decor.", "The masonry plans to stay put."},
    {"The wall has developed a crack.", "Even the bricks seem tired.",
     "A fracture in a sturdy argument.", "The mortar has seen better days."},
    {"Weathered brick, weathered mood.", "Moss gives the wall character.",
     "The wall has aged better than most.", "Aged masonry, still quite smug."},
    {"Rocks with a former career.", "Unfortunate architecture, in pieces.",
     "The rubble is also disappointed.", "None of these stones are rare."},
    {"Chipped stone, chipped expectations.", "Broken edges with no grand tale.",
     "A pile of small disappointments.", "The masonry lost its shape."},
    {"Dusty fragments of a former wall.", "The dust has settled. Mostly.",
     "A fine powder of poor planning.", "These stones have seen better days."},
    {"A crate. Optimism sold separately.", "The wood has had a hard life.",
     "Splinters are its chief export.", "Someone once packed this neatly."},
    {"A barrel of possibilities. Perhaps.", "It smells of old supplies.",
     "The barrel has seen better days.", "You hear no heroic fanfare inside."},
    {"The barrel is mostly memories.", "Splintered wood. No encore.",
     "A barrel's rather final chapter.", "Even the hoops have given up."},
    {"A chair with modest ambitions.", "It looks less inviting up close.",
     "At last, a seat for your worries.", "The chair declines to stand."},
    {"These drawers have many secrets. Or dust.", "A chest of drawers, not riches.",
     "The handles look trustworthy enough.", "Domesticity survives, somehow."},
    {"A coffin. The guest is absent.", "A very narrow retirement plan.",
     "The lid has outlasted its owner.", "You do not ask for a room."},
    {"Stone lodging, no breakfast.", "An impressive final address.",
     "The occupant left no review.", "A sarcophagus with poor ventilation."},
    {"An urn. The label is unhelpful.", "Someone kept their dust tidy.",
     "A vase with a grim purpose.", "You decide not to shake it."},
    {"A skull with no further plans.", "It offers little conversation.",
     "Someone failed a saving throw.", "A former adventurer, perhaps."},
    {"Bones. Their owner is unavailable.", "A lesson in inadequate armor.",
     "You count them, then stop.", "A rather incomplete biography."},
    {"Housekeeping is clearly optional.", "An ambitious bit of webbing.",
     "The spider charges no rent.", "You hope the architect is away."},
    {"An egg sac. Best left alone.", "A nursery with dreadful reviews.",
     "You do not wish to meet the parent.", "The eggs are not for breakfast."},
    {"Claw marks. Someone was busy.", "The stone lost an argument.",
     "Scratches with a worrying origin.", "You prefer smaller claws."},
    {"The wall appears to be growing.", "An organic design choice. Sadly.",
     "This growth has no manners.", "The tendrils need pruning."},
    {"The wall seems to notice you.", "An eye in the growth. Rude.",
     "You blink first. It wins.", "The masonry has become nosy."},
    {"A puddle with dubious chemistry.", "The slime makes no promises.",
     "You decide not to taste it.", "It is less inviting up close."},
    {"Junk with a storied past.", "A pile of abandoned ambitions.",
     "None of this is organized.", "Someone should inventory this. Not you."},
    {"Weapons are stored optimistically.", "A rack of poor decisions.",
     "The blades have seen use.", "A tidy place for untidy work."},
    {"A shield. Its owner left.", "The dents tell a short story.",
     "It defended someone once.", "A shield with retirement plans."},
    {"A banner of questionable taste.", "The red cloth has survived.",
     "Someone is proud of this place.", "A flag for a dubious cause."},
    {"A crystal with too much confidence.", "It glows without explanation.",
     "You leave the crystal alone.", "The light is almost comforting."},
    {"The torch has one job. It burns.", "Fire, employed full time.",
     "A reliable little flame.", "You resist examining it by hand."},
    {"The fountain offers a welcome pause.", "Clean water is a rare luxury.",
     "The blue glow seems friendly.", "A rare kindness from this place."},
    {"A door. It has two sides.", "The hinges seem fairly honest.",
     "You could try the handle.", "The door awaits a decision."},
    {"A pillar with excellent posture.", "This stone does the heavy lifting.",
     "It has no plans to move.", "A respectable bit of support."},
    {"A statue with no useful advice.", "It poses more confidently than you.",
     "The sculptor was optimistic.", "It refuses to answer questions."},
    {"A brazier with a warm opinion.", "Fire improves the decor, briefly.",
     "It seems happier than the room.", "The coals refuse an interview."},
    {"A chest. You know the drill.", "The hinges have secrets.",
     "A box with a better lock than you.", "It looks almost too convenient."},
    {"A previous visitor left a reminder.", "The former owner is quiet.",
     "You hope they found peace.", "Their supplies outlived them."},
    {"The exposed trap is still armed.", "A visible hazard. Tread lightly.",
     "The mechanism remains a bad idea.", "The trap still awaits a foot."},
    {"The disabled trap is harmless now.", "The mechanism has retired.",
     "A trap with no further plans.", "Its dangerous days are over."},
    {"You already know this is a Mimic.", "The furniture is fooling no one.",
     "It is still a Mimic. Surprise.", "That object remains suspiciously alive."},
    {"Grass. In a forest. Remarkable.", "You identify a blade of grass.",
     "The grass asks for no help.", "A small green success story."},
    {"A tree. Others are rumored nearby.", "It has stood here longer than you.",
     "The branches offer no directions.", "A tree with no hidden agenda."},
    {"Mud. It would like your boots.", "The earth is feeling clingy.",
     "A puddle of poor footing.", "The mud seems pleased to see you."},
    {"A shrub of uncertain purpose.", "The leaves are busy being leaves.",
     "No evidence of shrub misconduct.", "A brush with ordinary nature."},
    {"A stone among trees. Bold.", "A rock enjoying the outdoors.",
     "It has no urgent message.", "The stone remains unimpressed."},
    {"Water. You avoid a closer look.", "A pool with unclear intentions.",
     "The surface gives nothing away.", "Best keep your boots dry."},
    {"Books, though none offer directions.", "The shelves have seen better readers.",
     "Knowledge gathers dust here.", "A library with poor opening hours."},
    {"The hearth has a warm temper.", "A fireplace, still on duty.",
     "The coals give no riddles away.", "At least one thing here is warm."},
    {"Ashes of many quiet evenings.", "The hearth has eaten enough wood.",
     "Old soot tells no secrets.", "A cozy spot, in theory."},
    {"A rug with scholarly aspirations.", "The pattern has seen many boots.",
     "You find no answer in the weave.", "A carpet bravely covering stone."},
    {"The desk has heard too many riddles.", "Papers without useful advice.",
     "Someone worked here, reluctantly.", "The desk looks overworked."},
    {"A scholarly mess. Familiar.", "Someone left their work unfinished.",
     "Clutter of dubious importance.", "The papers lack helpful labels."},
    {"A puzzle. It expects effort.", "The mechanism awaits a clever hand.",
     "Someone made this needlessly ornate.", "A test of patience, evidently."},
    {"Nothing of interest catches your eye.", "You find only the ordinary.",
     "A diligent search finds nothing.", "No discovery today, alas."}
};

SearchScene artScene(const uint16_t* art)
{
    if (art == dungeonJunk16x16 || art == dungeonJunkAlt16x16)
        return SearchScene::JUNK;
    if (art == dungeonRack16x16) return SearchScene::WEAPON_RACK;
    if (art == dungeonShield16x16) return SearchScene::SHIELD;
    if (art == dungeonSkull16x16) return SearchScene::SKULL;
    if (art == dungeonBones16x16 || art == dungeonBonesAlt16x16)
        return SearchScene::BONES;
    if (art == dungeonCoffin16x16) return SearchScene::COFFIN;
    if (art == dungeonSarcophagus16x16) return SearchScene::SARCOPHAGUS;
    if (art == dungeonUrn16x16) return SearchScene::URN;
    if (art == dungeonGrowthEye16x16) return SearchScene::GROWTH_EYE;
    if (art == dungeonGrowth16x16) return SearchScene::GROWTH;
    if (art == dungeonSlime16x16 || art == dungeonSlimeAlt16x16)
        return SearchScene::SLIME;
    if (art == dungeonWeb16x16 || art == dungeonWebAlt16x16)
        return SearchScene::WEB;
    if (art == dungeonEggSac16x16 || art == dungeonEggSacAlt16x16)
        return SearchScene::EGG_SAC;
    if (art == dungeonClaws16x16 || art == dungeonClawsAlt16x16)
        return SearchScene::CLAW_MARKS;
    return SearchScene::UNKNOWN;
}

SearchScene floorScene(const Dungeon& world, const DungeonRoom& room,
                       int x, int y)
{
    return static_cast<SearchScene>(dungeonFloorStoneVariant(
        dungeonStoneSeed(world), dungeonStoneRoomKey(room),
        static_cast<uint8_t>(x), static_cast<uint8_t>(y)));
}
}

SearchScene dungeonSearchSceneAt(const Dungeon& world,
                                 const DungeonRoom& room, int x, int y)
{
    if (x < 0 || y < 0 || x >= ROOM_WIDTH || y >= ROOM_HEIGHT)
        return SearchScene::UNKNOWN;
    const TileType tile = room.map.tiles[y][x];
    if (isHealingFountainTile(room, x, y)) return SearchScene::FOUNTAIN;
    if (isDungeonTorchTile(room, x, y)) return SearchScene::TORCH;
    if (const TrapInstance* trap = getTrapAt(room, x, y)) {
        const TrapVisualState visible = getTrapVisualState(*trap);
        if (visible == TRAP_VISUAL_DISABLED ||
            visible == TRAP_VISUAL_DESTROYED)
            return SearchScene::DISARMED_TRAP;
        if (visible != TRAP_VISUAL_HIDDEN) return SearchScene::REVEALED_TRAP;
    }
    switch (bertramSearchVisualAt(room, x, y)) {
        case BertramSearchVisual::BOOKSHELF: return SearchScene::BOOKSHELF;
        case BertramSearchVisual::FIREPLACE: return SearchScene::FIREPLACE;
        case BertramSearchVisual::HEARTH: return SearchScene::HEARTH;
        case BertramSearchVisual::RUG: return SearchScene::RUG;
        case BertramSearchVisual::DESK: return SearchScene::DESK;
        case BertramSearchVisual::CLUTTER: return SearchScene::STUDY_CLUTTER;
        case BertramSearchVisual::BOSS_DOOR: return SearchScene::DOOR;
        default: break;
    }
    if (const DungeonFurnitureInstance* furniture =
            getDungeonFurnitureAt(room, x, y)) {
        if (furniture->mimicDetected) return SearchScene::KNOWN_MIMIC;
        switch (furniture->type) {
            case FURNITURE_CRATE: return SearchScene::CRATE;
            case FURNITURE_BARREL: return SearchScene::BARREL;
            case FURNITURE_WOODEN_CHAIR: return SearchScene::CHAIR;
            case FURNITURE_WOODEN_DRAWERS: return SearchScene::DRAWERS;
            default: break;
        }
    }
    if (room.type == ROOM_ENTRANCE) {
        const uint8_t wallKind = static_cast<uint8_t>((x * 5 + y * 3) % 3);
        const uint8_t floorKind = static_cast<uint8_t>((x + y * 7) % 3);
        if (tile == TILE_ENTRANCE_DECOR_WALL) {
            switch (room.encounterTheme) {
                case ENCOUNTER_GOBLIN:
                    return wallKind == 0 ? SearchScene::BANNER :
                        wallKind == 1 ? SearchScene::WEAPON_RACK : SearchScene::SHIELD;
                case ENCOUNTER_UNDEAD:
                    return wallKind == 0 ? SearchScene::SKULL :
                        wallKind == 1 ? SearchScene::WEB : SearchScene::BONES;
                case ENCOUNTER_ABERRATION:
                    return wallKind == 0 ? SearchScene::GROWTH_EYE : SearchScene::GROWTH;
                case ENCOUNTER_SPIDER:
                    return wallKind == 2 ? SearchScene::CLAW_MARKS : SearchScene::WEB;
                default: break;
            }
        }
        if (isEntranceDecorFloorTile(room, x, y)) {
            const bool alcove = y >= ENTRANCE_SERVICE_ALCOVE_Y;
            switch (room.encounterTheme) {
                case ENCOUNTER_GOBLIN:
                    return alcove ? (floorKind == 0 ? SearchScene::BARREL :
                        SearchScene::CRATE) : SearchScene::JUNK;
                case ENCOUNTER_UNDEAD:
                    return alcove ? (floorKind == 0 ? SearchScene::SARCOPHAGUS :
                        floorKind == 1 ? SearchScene::COFFIN : SearchScene::URN) :
                        (floorKind == 0 ? SearchScene::SKULL : SearchScene::BONES);
                case ENCOUNTER_ABERRATION:
                    return alcove ? SearchScene::CRYSTAL : SearchScene::SLIME;
                case ENCOUNTER_SPIDER:
                    return alcove ? SearchScene::EGG_SAC : SearchScene::CLAW_MARKS;
                default: break;
            }
        }
    }
    if (const uint16_t* art = ordinaryRoomDecoration(world, room,
            static_cast<uint8_t>(x), static_cast<uint8_t>(y)))
        return artScene(art);
    switch (tile) {
        case TILE_WALL: case TILE_ENTRANCE_DECOR_WALL:
            return static_cast<SearchScene>(static_cast<unsigned>(SearchScene::MASONRY) +
                dungeonWallStoneVariant(dungeonStoneSeed(world),
                    dungeonStoneRoomKey(room), static_cast<uint8_t>(x),
                    static_cast<uint8_t>(y)));
        case TILE_RUBBLE:
            return static_cast<SearchScene>(
                static_cast<unsigned>(SearchScene::RUBBLE) +
                dungeonFloorStoneVariant(dungeonStoneSeed(world) ^
                    0x53656172u, dungeonStoneRoomKey(room),
                    static_cast<uint8_t>(x), static_cast<uint8_t>(y)) % 3u);
        case TILE_BARREL_DEBRIS: return SearchScene::BARREL_DEBRIS;
        case TILE_CRATE: return SearchScene::CRATE;
        case TILE_BARREL: return SearchScene::BARREL;
        case TILE_WOODEN_CHAIR: return SearchScene::CHAIR;
        case TILE_WOODEN_DRAWERS: return SearchScene::DRAWERS;
        case TILE_PILLAR: return SearchScene::PILLAR;
        case TILE_STATUE: return SearchScene::STATUE;
        case TILE_BRAZIER: return SearchScene::BRAZIER;
        case TILE_DOOR: return SearchScene::DOOR;
        case TILE_CHEST_SPAWN: case TILE_MIMIC_CHEST_SPAWN:
            return SearchScene::CHEST;
        case TILE_BELL_LOW: case TILE_BELL_MID: case TILE_BELL_HIGH:
        case TILE_BELL_LISTEN_RUNE: case TILE_NUMBER_PUZZLE:
        case TILE_NUMBER_CLUE_PLAQUE: return SearchScene::PUZZLE;
        case TILE_FLOOR: case TILE_TRAP: case TILE_PLAYER_START:
        case TILE_ENEMY_START: case TILE_GIANT_SPIDER_START:
        case TILE_MEDIUM_SPIDER_START: case TILE_SKELETON_MAGE_START:
        case TILE_SKELETON_START: case TILE_LOOT_SPAWN:
        case TILE_NPC_SPAWN: return floorScene(world, room, x, y);
        default: return SearchScene::UNKNOWN;
    }
}

SearchScene forestSearchScene(TileType tile)
{
    // drawForestTile currently paints grass beneath every forest tile and
    // adds a tree overlay only for TILE_TREE.
    return tile == TILE_TREE ? SearchScene::TREE : SearchScene::GRASS;
}

const char* searchSceneDescription(SearchScene scene, uint32_t cosmeticSeed,
                                   uint8_t sequence)
{
    unsigned index = static_cast<unsigned>(scene);
    if (index >= static_cast<unsigned>(SearchScene::COUNT))
        index = static_cast<unsigned>(SearchScene::UNKNOWN);
    return lines[index][(cosmeticSeed + sequence) % 4u];
}
