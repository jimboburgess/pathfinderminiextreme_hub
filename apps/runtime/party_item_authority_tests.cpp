#include "runtime.h"
#include "controller_slots.h"
#include "native_party.h"
#include "native_rooms.h"
#include "characters/sheet.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "graphics/charcreationscreen.h"
#include "input/menu.h"
#include "town/town.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
using namespace pfme::runtime;

void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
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

void tap(PlayerID id, const char* action)
{
    check(controllerInput(id, action, true), "input down");
    wait(30);
    check(controllerInput(id, action, false), "input up");
    wait(310);
}

void choose(PlayerID id, const char* title)
{
    check(selectController(id), "select controller");
    check(menuState.isOpen && menuState.depth != 0, "menu open");
    const Menu* menu = menuState.menuStack[menuState.depth - 1];
    int wanted = -1;
    int visible = 0;
    for (uint8_t i = 0; i < menu->itemCount; ++i)
    {
        if (!isMenuItemVisible(menu->items[i].action)) continue;
        if (std::string(menu->items[i].title) == title) wanted = visible;
        ++visible;
    }
    check(wanted >= 0, "menu choice present");
    for (unsigned i = 0; menuState.cursorIndex != wanted && i < 40; ++i)
        tap(id, menuState.cursorIndex < wanted ? "cw" : "ccw");
    check(menuState.cursorIndex == wanted, "menu choice selected");
    tap(id, "a");
}

void createCharacter(PlayerID id, const char* name)
{
    nativePartyCharacterName(id, name);
    tap(id, "a");
    tap(id, "a");
    if (getCharacterCreationState() == CCS_WEAPON_STYLE_SELECT) tap(id, "a");
    tap(id, "a"); tap(id, "a"); tap(id, "encoder");
    check(gameState == GAME_TOWN, "character reached town");
}

void openBoard(PlayerID id)
{
    selectController(id);
    if (menuState.isOpen) tap(id, "b");
    for (unsigned i = 0; townSelection != TOWN_BULLETIN_BOARD && i < TOWN_OPTION_COUNT; ++i)
        tap(id, "cw");
    tap(id, "a");
}

void joinParty(PlayerID id, const char* code)
{
    openBoard(id);
    choose(id, "Join Party");
    for (uint8_t i = 0; i < pfme::PARTY_JOIN_CODE_LENGTH; ++i)
    {
        char letter[2] = {code[i], '\0'};
        choose(id, letter);
    }
    tap(id, "b"); tap(id, "b");
}

}

int main()
{
    try
    {
        initializeControllers(17, true);
        ControllerState states[2];
        check(bindController(0, states[0]), "bind Aric");
        createCharacter(0, "Aric");
        check(bindController(1, states[1]), "bind Mira");
        createCharacter(1, "Mira");

        openBoard(0);
        choose(0, "Create Party");
        pfme::PartySnapshot party;
        check(nativePartySnapshot(0, party), "party created");
        tap(0, "b"); tap(0, "b");
        joinParty(1, party.joinCode);
        check(nativePartySnapshot(0, party) && party.memberCount == 2,
              "party joined");

        selectController(0);
        addItem(player, ITEM_POTION_CURE_LIGHT_WOUNDS, 3);
        check(canGiveNativeItem() && !isMenuItemVisible(MENU_TRADE_ITEMS),
              "Give Item replaces the obsolete trade action");
        check(openNativeGiveItemMenu(
                  makeItemInstance(ITEM_POTION_CURE_LIGHT_WOUNDS), 3,
                  NUM_EQUIPMENT_SLOTS),
              "same-room give menu opens");
        check(menuState.isOpen &&
              std::string(menuState.menuStack[0]->title) == "Give Item",
              "give recipient selection uses framebuffer menu");
        check(activateNativePartyMenu(), "give recipient selection activates");
        check(getItemQuantity(player, ITEM_POTION_CURE_LIGHT_WOUNDS) == 0,
              "give removes the selected stack immediately");
        selectController(1);
        check(getItemQuantity(player, ITEM_POTION_CURE_LIGHT_WOUNDS) == 3,
              "recipient inventory updates immediately without acceptance");

        ItemInstance enhanced = makeItemInstance(ITEM_LONGSWORD);
        enhanced.enhancementBonus = 5;
        enhanced.weaponProperties = WEAPON_PROPERTY_SHOCKING_BURST | WEAPON_PROPERTY_ICY_BURST;
        selectController(0);
        check(addItem(player, enhanced), "enhanced give fixture");
        check(giveNativeItem(1, enhanced, 1, NUM_EQUIPMENT_SLOTS) ==
                  ItemGiveResult::SUCCESS,
              "authority transfers exact enhanced instance");
        check(giveNativeItem(1, enhanced, 1, NUM_EQUIPMENT_SLOTS) ==
                  ItemGiveResult::NOT_OWNED,
              "replayed authoritative give cannot duplicate");

        selectController(1);
        check(hasItem(player, enhanced), "recipient retains burst enhancement metadata");
        clearInventory(player.inventory);
        check(addItem(player, ITEM_LONGSWORD, MAX_INVENTORY),
              "recipient full fixture");
        selectController(0);
        check(addItem(player, ITEM_MANA_POTION), "full recipient sender fixture");
        check(giveNativeItem(1, makeItemInstance(ITEM_MANA_POTION), 1,
                             NUM_EQUIPMENT_SLOTS) ==
                  ItemGiveResult::INVENTORY_FULL && hasItem(player, ITEM_MANA_POTION),
              "failed authority transfer leaves sender unchanged");

        selectController(1);
        clearInventory(player.inventory);

        selectController(0);
        for (unsigned i = 0; townSelection != TOWN_DUNGEON && i < TOWN_OPTION_COUNT; ++i)
            tap(0, "cw");
        tap(0, "a");
        check(gameState == GAME_DUNGEON && nativeActor(0) && nativeActor(1),
              "party entered dungeon");

        Entity* actor0 = nativeActor(0);
        Entity* actor1 = nativeActor(1);
        check(addItem(actor0->character, ITEM_POTION_CURE_LIGHT_WOUNDS),
              "combat give fixture");
        combat = Combat{};
        combat.active = true;
        combat.phase = COMBAT_TURN;
        combat.waitingForPlayer = true;
        combat.combatantCount = 2;
        combat.initiativeOrder[0] = actor0;
        combat.initiativeOrder[1] = actor1;
        combat.currentTurnIndex = 0;
        actor0->turn = TurnState{};
        actor1->turn = TurnState{};
        actor0->turn.turnActive = true;
        selectController(0);
        check(giveNativeItem(1,
                             makeItemInstance(ITEM_POTION_CURE_LIGHT_WOUNDS), 1,
                             NUM_EQUIPMENT_SLOTS) == ItemGiveResult::SUCCESS,
              "acting player can give in combat");
        check(actor0->turn.standardActionUsed,
              "combat give spends the existing standard action");
        combat = Combat{};

        selectController(1);
        dungeon.currentRoom = 1;
        check(travelNativeRoom(dungeon, ENTRY_WEST),
              "recipient moved to another room");
        check(nativeActorRoom(0) != nativeActorRoom(1),
              "different-room give fixture");

        selectController(0);
        check(!canGiveNativeItem() &&
              giveNativeItem(1, makeItemInstance(ITEM_MANA_POTION), 1,
                             NUM_EQUIPMENT_SLOTS) == ItemGiveResult::NOT_OWNED,
              "different-room recipient cannot receive an item");
        check(hasItem(actor0->character, ITEM_MANA_POTION),
              "different-room failure preserves ownership");

        // Emergency recovery is a server control, independent of turn input.
        actor1 = nativeActor(1);
        check(actor1 != nullptr, "current peer actor after room travel");
        selectController(0);
        actor0->character.health.maxHP = 25;
        actor0->character.health.currentHP = 7;
        actor0->character.magic.currentMP = 2;
        actor0->character.inventory.gold = 71;
        const auto originalXP = actor0->character.xp;
        const auto peerXP = actor1->character.xp;
        combat = Combat{};
        combat.active = true;
        combat.phase = COMBAT_TURN;
        combat.waitingForPlayer = true;
        combat.combatantCount = 2;
        combat.initiativeOrder[0] = actor0;
        combat.initiativeOrder[1] = actor1;
        combat.currentTurnIndex = 0;
        combat.experienceGained = 500;
        actor0->turn.turnActive = true;
        check(emergencyExitController(0), "emergency exit from player turn");
        check(gameState == GAME_TOWN && nativeActor(0) == nullptr &&
              player.health.currentHP == 7 && player.health.maxHP == 25 &&
              player.magic.currentMP == 2 && player.inventory.gold == 71 &&
              player.xp == originalXP && hasItem(player, ITEM_MANA_POTION),
              "recovery preserves character without healing or rewards");
        check(!emergencyExitController(0), "repeated exit cannot duplicate state");
        selectController(1);
        check(gameState == GAME_DUNGEON && nativeActor(1) == actor1 &&
              actor1->character.xp == peerXP && combat.active &&
              getCurrentCombatant() == actor1,
              "remaining player continues same encounter");
        Entity stalled{};
        stalled.active = true;
        stalled.type = ENTITY_MONSTER;
        stalled.monsterID = MONSTER_LESSER_GRAY_OOZE;
        stalled.character.state = STATE_ALIVE;
        stalled.character.team = TEAM_MONSTER;
        stalled.character.health.currentHP = 1;
        combat = Combat{};
        combat.active = true;
        combat.phase = COMBAT_TURN;
        combat.combatantCount = 2;
        combat.initiativeOrder[0] = actor1;
        combat.initiativeOrder[1] = &stalled;
        combat.currentTurnIndex = 1;
        combat.nextMonsterStep = millis() + 100000;
        check(emergencyExitController(1), "last player exits stalled encounter");
        check(gameState == GAME_TOWN && !combat.active && !dungeon.runActive &&
              nativeActor(1) == nullptr && player.xp == peerXP,
              "last exit clears combat and abandoned dungeon without XP");

        for (int scenario = 0; scenario < 2; ++scenario)
        {
            selectController(0);
            townSelection = TOWN_DUNGEON;
            tap(0, "a");
            if (menuState.isOpen) tap(0, "a");
            check(gameState == GAME_DUNGEON && nativeActor(0) && nativeActor(1),
                  "fresh dungeon after recovery");
            if (scenario == 1)
                dungeon.rooms[dungeon.currentRoom].puzzleType =
                    PUZZLE_NUMBER_TILES;
            check(emergencyExitController(0), scenario == 0
                ? "emergency exit during exploration" :
                  "emergency exit from puzzle room");
            check(gameState == GAME_TOWN && nativeActor(0) == nullptr,
                  "recovered explorer returns to Town");
            check(emergencyExitController(1), "peer completes abandoned run");
            check(!combat.active && !dungeon.runActive,
                  "empty dungeon is cleaned up");
        }

        std::cout << "PASS authoritative same-room giving, full inventory, "
                     "no duplication, combat timing, and emergency recovery\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAILED: " << error.what() << "; "
                  << diagnostic() << '\n';
        return 1;
    }
}
