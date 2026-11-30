#include "runtime.h"
#include "controller_slots.h"
#include "characters/conditions.h"
#include "characters/items.h"
#include "data/entities.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/loot.h"
#include "dungeon/monsters.h"
#include "graphics/messagelog.h"
#include "input/inventorymenu.h"
#include "input/menu.h"
#include "map/activemap.h"
#include "town/shop.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace pfme::runtime;

void check(bool value, const char* message)
{
    if (!value)
        throw std::runtime_error(message);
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

void enterTestDungeon()
{
    tap("a");
    tap("a");
    tap("a");
    tap("a");
    tap("a");
    tap("encoder");
    check(gameState == GAME_TOWN, "town");
    tap("cw");
    tap("cw");
    tap("a");
    if (menuState.isOpen)
        tap("a");
    check(gameState == GAME_DUNGEON, "dungeon");
}

bool lootContains(const LootData& loot, ItemID itemID)
{
    for (uint8_t i = 0; i < loot.itemCount; i++)
    {
        if (loot.slots[i].item.itemID == itemID)
            return true;
    }
    return false;
}

void testDefinitionAndShop()
{
    check(ITEM_ANTIDOTE == ITEM_SCROLL_CURE_LIGHT_WOUNDS + 1,
          "antidote appended after persisted item IDs");

    const Item* item = getItem(ITEM_ANTIDOTE);
    check(item != nullptr && std::strcmp(item->name, "Antidote") == 0,
          "antidote definition");
    check(item->type == ITEMTYPE_POTION && item->value == 50,
          "antidote type and price");
    check(item->consumable && item->stackable &&
              item->rarity == RARITY_UNCOMMON,
          "antidote inventory flags");
    check(std::strcmp(item->description,
                      "Cures poison and stops its ongoing effects.") == 0,
          "antidote description");

    bool stocked = false;
    for (uint8_t i = 0; i < townShop.stockCount; i++)
        stocked = stocked || townShop.stock[i].itemID == ITEM_ANTIDOTE;
    check(stocked, "antidote stocked in town shop");
}

void testDirectUse()
{
    Character character{};
    character.state = STATE_ALIVE;
    character.health.maxHP = 20;
    character.health.currentHP = 13;
    check(addItem(character, ITEM_ANTIDOTE, 2), "add antidotes");
    const ItemInstance antidote = makeItemInstance(ITEM_ANTIDOTE);

    check(useAntidote(character, antidote) == ANTIDOTE_USE_NOT_POISONED,
          "healthy character rejects antidote");
    check(getItemQuantity(character, ITEM_ANTIDOTE) == 2,
          "rejected antidote is not consumed");
    check(character.health.currentHP == 13,
          "rejected antidote does not heal");

    addCondition(character, CONDITION_POISONED, 0, 5);
    check(useAntidote(character, antidote) == ANTIDOTE_USE_SUCCESS,
          "generic poison cured");
    check(!hasCondition(character, CONDITION_POISONED),
          "poisoned condition removed");
    check(getItemQuantity(character, ITEM_ANTIDOTE) == 1,
          "successful antidote consumed once");
    check(character.health.currentHP == 13,
          "antidote does not restore lost HP");
    const ConditionTurnResult afterCure =
        processConditionsAtTurnStart(character);
    check(afterCure.poisonDamage == 0 && character.health.currentHP == 13,
          "poison damage stops after cure");

    addCondition(character, CONDITION_POISONED, 0, 5);
    check(hasCondition(character, CONDITION_POISONED),
          "character can be poisoned again");
    check(useAntidote(character, antidote) == ANTIDOTE_USE_SUCCESS,
          "later poison can be cured");

    check(addItem(character, ITEM_ANTIDOTE, 1), "add venom antidote");
    check(applySlowingVenom(character, 30), "apply slowing venom");
    check(getPoisonAffliction(character) != nullptr &&
              hasCondition(character, CONDITION_SLOWING_VENOM),
          "slowing venom active");
    check(useAntidote(character, antidote) == ANTIDOTE_USE_SUCCESS,
          "slowing venom cured");
    check(getPoisonAffliction(character) == nullptr &&
              !hasCondition(character, CONDITION_SLOWING_VENOM),
          "all venom state removed");
}

void testLootAvailability()
{
    bool foundInChest = false;
    for (unsigned seed = 1; seed <= 2048 && !foundInChest; seed++)
    {
        Entity chest{};
        chest.active = true;
        chest.type = ENTITY_CHEST;
        randomSeed(seed);
        generateChestLoot(chest, LOOT_CHEST_SMALL, 1);
        foundInChest = lootContains(chest.loot, ITEM_ANTIDOTE);
    }
    check(foundInChest, "antidote reachable in chest loot");

    bool foundOnEnemy = false;
    for (unsigned seed = 1; seed <= 2048 && !foundOnEnemy; seed++)
    {
        Entity corpse{};
        corpse.active = true;
        corpse.type = ENTITY_MONSTER;
        corpse.character.state = STATE_DEAD;
        corpse.monsterID = MONSTER_GOBLIN_SCIMITAR;
        corpse.monster = getMonster(corpse.monsterID);
        randomSeed(seed);
        generateCorpseLoot(corpse, 1);
        foundOnEnemy = lootContains(corpse.loot, ITEM_ANTIDOTE);
    }
    check(foundOnEnemy, "antidote reachable in enemy loot");
}

void useSelectedInventoryItem()
{
    openPlayerInventoryMenu();
    check(isInventoryMenuOpen(), "inventory opened");
    wait(310);
    tap("a");
    tap("a");
}

void testInventoryUse()
{
    Entity* actor = getActiveMapPlayer();
    check(actor != nullptr, "active dungeon player");
    Character& character = actor->character;
    character.state = STATE_ALIVE;
    character.health.maxHP = 20;
    character.health.currentHP = 12;
    clearInventory(character.inventory);

    check(addItem(character, ITEM_ANTIDOTE, 1), "add menu antidote");
    useSelectedInventoryItem();
    check(isInventoryMenuOpen(), "healthy use keeps inventory open");
    check(std::strcmp(getGameMessage(), "You are not poisoned.") == 0,
          "healthy use message");
    check(getItemQuantity(character, ITEM_ANTIDOTE) == 1,
          "healthy menu use preserves item");
    tap("b");

    addCondition(character, CONDITION_POISONED, 0, 5);
    useSelectedInventoryItem();
    check(!isInventoryMenuOpen(), "successful use closes inventory");
    check(std::strcmp(getGameMessage(), "Poison cured.") == 0,
          "cure confirmation message");
    check(!hasCondition(character, CONDITION_POISONED) &&
              getItemQuantity(character, ITEM_ANTIDOTE) == 0,
          "menu use cures and consumes");

    check(addItem(character, ITEM_ANTIDOTE, 1), "add combat antidote");
    addCondition(character, CONDITION_POISONED, 0, 5);
    Entity enemy{};
    enemy.active = true;
    enemy.type = ENTITY_MONSTER;
    enemy.character.team = TEAM_MONSTER;
    enemy.character.state = STATE_ALIVE;
    enemy.character.health.currentHP = 1;
    enemy.character.health.maxHP = 1;
    combat = Combat{};
    combat.active = true;
    combat.phase = COMBAT_TURN;
    combat.waitingForPlayer = true;
    combat.combatantCount = 2;
    combat.currentTurnIndex = 0;
    combat.initiativeOrder[0] = actor;
    combat.initiativeOrder[1] = &enemy;
    actor->turn = TurnState{};
    actor->turn.turnActive = true;
    actor->turn.movementRemaining = 6;

    useSelectedInventoryItem();
    check(actor->turn.standardActionUsed,
          "combat antidote spends standard action");
    check(!hasCondition(character, CONDITION_POISONED) &&
              getItemQuantity(character, ITEM_ANTIDOTE) == 0,
          "combat use cures and consumes");
}
}

int main()
{
    try
    {
        testDefinitionAndShop();
        testDirectUse();
        testLootAvailability();

        initializeControllers(37);
        ControllerState state;
        check(bindController(0, state), "bind controller");
        enterTestDungeon();
        testInventoryUse();

        std::cout << "antidote regression tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "antidote regression failure: " << error.what()
                  << '\n';
        return 1;
    }
}
