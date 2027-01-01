#include "characters/charactercreation.h"
#include "characters/characters.h"
#include "data/entities.h"
#include "data/game.h"
#include "data/savegame.h"
#include "dungeon/loot.h"
#include "input/menu.h"
#include "multiplayer/itemtrade.h"
#include "town/merchant_demand.h"
#include "town/shop.h"

#include <Arduino.h>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

static_assert(ITEM_ROPE == 79 && ITEM_SPECTRAL_TOUCH == 124,
              "Previously saved item identifiers changed");
static_assert(ITEM_SILK_ROPE == 125 && ITEM_FISHING_TACKLE == 144,
              "Mundane item identifiers changed");
static_assert(ITEM_SCROLL_FLY == 145 && ITEM_CLIMBERS_KIT == 146 &&
              ITEM_PITON == 147 && ITEM_LADDER == 148 && ITEM_WOODEN_PLANK == 149,
              "Elevation item identifiers changed");

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void setSaveRoot(const fs::path& path) {
    fs::create_directories(path);
#ifndef _WIN32
    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace);
#endif
#ifdef _WIN32
    _putenv_s("PFME_SAVE_DIR", path.string().c_str());
#else
    setenv("PFME_SAVE_DIR", path.string().c_str(), 1);
#endif
}

bool stocked(ItemID id) {
    for (uint8_t i = 0; i < townShop.stockCount; ++i)
        if (townShop.stock[i].itemID == id) return true;
    return false;
}

void registryAndShop() {
    std::set<std::string> names;
    for (unsigned raw = ITEM_NONE + 1; raw < ITEM_COUNT; ++raw) {
        const Item* item = getItem(static_cast<ItemID>(raw));
        check(item && item->name && item->name[0] &&
              item->description && item->description[0],
              "Every item has a definition and description");
        check(names.insert(item->name).second, "Duplicate inventory name");
    }

    const ItemID reused[] = {
        ITEM_ROPE, ITEM_RATIONS, ITEM_WATERSKIN, ITEM_CROWBAR,
        ITEM_FLINT_AND_STEEL, ITEM_GRAPPLING_HOOK, ITEM_HAMMER,
        ITEM_IRON_SPIKES, ITEM_SHOVEL
    };
    for (ItemID id : reused)
        check(stocked(id) && getItem(id)->type == ITEMTYPE_ADVENTURING_GEAR,
              "Existing equipment reused in the regular shop");

    for (unsigned raw = ITEM_SILK_ROPE; raw <= ITEM_FISHING_TACKLE; ++raw) {
        const ItemID id = static_cast<ItemID>(raw);
        const Item* item = getItem(id);
        check(item && (item->type == ITEMTYPE_ADVENTURING_GEAR ||
                       item->type == ITEMTYPE_TRADE_GOOD) &&
              item->value >= 2 && !item->consumable && stocked(id),
              "New mundane goods have sellable prices and shop stock");
        check(isMerchantDemandItemEligible(MERCHANT_TOWN, id) &&
              !isMerchantDemandItemEligible(MERCHANT_SHADY, id),
              "New goods enter only the shopkeeper demand pool");
    }
    check(!isMerchantDemandItemEligible(MERCHANT_TOWN, ITEM_BEDROLL) &&
          isMerchantDemandItemEligible(MERCHANT_TOWN, ITEM_SHOVEL),
          "Prior shovel requests remain valid and unobtainable gear is excluded");
    check(getItem(ITEM_FLASK_OF_INK)->value == 8 &&
          getItem(ITEM_SILK_ROPE)->value == 10 &&
          getItem(ITEM_SMALL_MIRROR)->value == 10 &&
          getItem(ITEM_FLASK_OIL)->stackable &&
          !getItem(ITEM_FISHING_POLE)->stackable,
          "Representative Pathfinder prices and stack rules");
}

void transactionsAndPersistence() {
    Character buyer{};
    Character recipient{};
    createCharacter(buyer, CLASS_FIGHTER);
    createCharacter(recipient, CLASS_ROGUE);
    clearInventory(buyer.inventory);
    clearInventory(recipient.inventory);
    buyer.inventory.gold = 100;
    buyer.abilities.charisma = 30;
    for (unsigned raw = ITEM_SILK_ROPE; raw <= ITEM_FISHING_TACKLE; ++raw) {
        const ItemID id = static_cast<ItemID>(raw);
        buyer.merchantDemand.offers[MERCHANT_TOWN] = {id, 2, 0};
        const ItemInstance instance = makeItemInstance(id);
        const auto quote = quoteMerchantSale(buyer, MERCHANT_TOWN, instance);
        check(quote.normal == getItemMarketValue(instance) / 2 &&
              quote.total <= getItemMarketValue(instance) && quote.total > 0,
              "Requested good pays no more than its purchase value");
    }

    buyer.merchantDemand.offers[MERCHANT_TOWN] = {ITEM_FLASK_OIL, 2, 0};
    const auto oil = makeItemInstance(ITEM_FLASK_OIL);
    const auto price = getItemMarketValue(oil);
    const uint32_t openingGold = buyer.inventory.gold;
    check(purchaseShopItem(buyer, oil, price) == SHOP_PURCHASE_SUCCESS &&
          buyer.inventory.gold == openingGold - price && hasItem(buyer, oil),
          "Mundane shop purchase uses normal inventory and gold");
    uint32_t paid = 0;
    check(sellToMerchant(buyer, MERCHANT_TOWN, oil, 1, paid) ==
              MERCHANT_SALE_SUCCESS && paid <= price &&
          buyer.inventory.gold <= openingGold && !hasItem(buyer, oil),
          "Demand sale does not create a buy and resell profit");

    check(addItem(buyer, ITEM_CANDLE, 4) &&
          getItemQuantity(buyer, ITEM_CANDLE) == 4 &&
          buyer.inventory.itemCount == 1,
          "Stacked candles occupy one inventory slot");
    check(giveInventoryItem(buyer, recipient, makeItemInstance(ITEM_CANDLE), 2)
              == ItemGiveResult::SUCCESS &&
          getItemQuantity(buyer, ITEM_CANDLE) == 2 &&
          getItemQuantity(recipient, ITEM_CANDLE) == 2,
          "Multiplayer transfer splits a mundane stack without duplication");
    check(addItem(buyer, ITEM_FISHING_POLE, 2) &&
          buyer.inventory.itemCount == 3 &&
          giveInventoryItem(buyer, recipient,
              makeItemInstance(ITEM_FISHING_POLE), 1) ==
              ItemGiveResult::SUCCESS &&
          getItemQuantity(recipient, ITEM_FISHING_POLE) == 1,
          "Individual gear retains separate inventory identity in transfer");
    check(addItem(buyer, ITEM_JAR_OF_HONEY, 3) &&
          saveGameToSlot(buyer, 0), "Save new trade goods");
    Character loaded{};
    check(loadGameFromSlot(loaded, 0) &&
          getItemQuantity(loaded, ITEM_CANDLE) == 2 &&
          getItemQuantity(loaded, ITEM_FISHING_POLE) == 1 &&
          getItemQuantity(loaded, ITEM_JAR_OF_HONEY) == 3 &&
          loaded.inventory.gold == buyer.inventory.gold,
          "Save/load retains new item IDs, stacks, and gold");

    player = buyer;
    openTownShop();
    openShopBuyMenu();
    check(menuState.depth == 2 &&
          menuState.menuStack[1]->itemCount == MAX_SHOP_ITEMS &&
          std::strstr(menuState.menuStack[1]->items[MAX_SHOP_ITEMS - 5].title,
                      "Fishing Tackle") != nullptr &&
          std::strstr(menuState.menuStack[1]->items[MAX_SHOP_ITEMS - 1].title,
                      "Wooden Plank") != nullptr,
          "Full stock is navigable through the existing buy menu");
    menuCancel();
    openShopSellMenu();
    check(menuState.depth == 2 && menuState.menuStack[1]->itemCount >= 1 &&
          std::strstr(menuState.menuStack[1]->items[0].title,
                      "Candle") != nullptr,
          "Sell menu rebuilds shared row storage after buy menu");
    closeMenu();
}

void themedLoot() {
    const struct Case {
        MonsterID monster;
        MundaneLootPool pool;
    } cases[] = {
        {MONSTER_GOBLIN_SCIMITAR, MUNDANE_LOOT_GOBLINOID},
        {MONSTER_SKELETON, MUNDANE_LOOT_CRYPT},
        {MONSTER_CHOKER, MUNDANE_LOOT_ABERRATION_VICTIMS},
        {MONSTER_GIANT_SPIDER, MUNDANE_LOOT_CAVERN_REMAINS}
    };
    const ItemID goblin[] = {ITEM_ROPE, ITEM_FLASK_OIL, ITEM_FLINT_AND_STEEL,
        ITEM_RATIONS, ITEM_SACK, ITEM_TWINE, ITEM_HAMMER, ITEM_IRON_SPIKES,
        ITEM_THIEVES_TOOLS, ITEM_CHALK, ITEM_BELL, ITEM_WHETSTONE,
        ITEM_JAR_OF_HONEY, ITEM_NEEDLE_AND_THREAD, ITEM_GARLIC};
    const ItemID crypt[] = {ITEM_CANDLE, ITEM_INCENSE, ITEM_BALL_OF_WAX,
        ITEM_PARCHMENT, ITEM_EMPTY_GLASS_FLASK, ITEM_SMALL_MIRROR,
        ITEM_FLASK_OF_INK};
    const ItemID victim[] = {ITEM_ROPE, ITEM_SACK, ITEM_FLASK_OIL,
        ITEM_PARCHMENT, ITEM_SMALL_MIRROR, ITEM_FISHING_TACKLE,
        ITEM_FLASK_OF_INK, ITEM_SOAP};
    const ItemID cavern[] = {ITEM_ROPE, ITEM_RATIONS, ITEM_FLASK_OIL,
        ITEM_EMPTY_GLASS_FLASK, ITEM_FLINT_AND_STEEL, ITEM_CHALK,
        ITEM_FISHING_POLE, ITEM_WATERSKIN, ITEM_CROWBAR, ITEM_FISHING_TACKLE,
        ITEM_SILK_ROPE};
    const ItemID* lists[] = {goblin, crypt, victim, cavern};
    const size_t sizes[] = {sizeof(goblin)/sizeof(goblin[0]),
        sizeof(crypt)/sizeof(crypt[0]), sizeof(victim)/sizeof(victim[0]),
        sizeof(cavern)/sizeof(cavern[0])};
    for (size_t index = 0; index < 4; ++index) {
        const auto& row = cases[index];
        check(mundaneLootPoolForMonster(*getMonster(row.monster), row.monster)
                  == row.pool, "Creature selects its own theme's supplies");
        randomSeed(static_cast<unsigned long>(901 + index));
        unsigned finds = 0;
        for (int roll = 0; roll < 1000; ++roll) {
            const ItemID item = rollMundaneLoot(row.pool);
            if (item == ITEM_NONE) continue;
            ++finds;
            bool allowed = false;
            for (size_t i = 0; i < sizes[index]; ++i)
                if (lists[index][i] == item) allowed = true;
            check(allowed && getItem(item)->type != ITEMTYPE_POTION &&
                  getItem(item)->type != ITEMTYPE_WEAPON,
                  "Supplemental loot remains themed mundane goods");
        }
        check(finds > 0 && finds < 600,
              "Ordinary supplies appear occasionally without flooding loot");
    }
    check(mundaneLootPoolForMonster(*getMonster(MONSTER_GRAY_OOZE),
              MONSTER_GRAY_OOZE) == MUNDANE_LOOT_NONE &&
          rollMundaneLoot(MUNDANE_LOOT_NONE) == ITEM_NONE,
          "Oozes do not carry ordinary supplies");

    Entity corpse{};
    corpse.type = ENTITY_MONSTER;
    corpse.monsterID = MONSTER_GOBLIN_SCIMITAR;
    corpse.monster = getMonster(corpse.monsterID);
    corpse.character.state = STATE_DEAD;
    randomSeed(1920);
    generateCorpseLoot(corpse, 7);
    const LootData original = corpse.loot;
    generateCorpseLoot(corpse, 7);
    check(original.generated &&
          std::memcmp(&original, &corpse.loot, sizeof(original)) == 0,
          "Corpse generation remains one-shot, including supplemental loot");
    check(createLootEquipment(ITEM_LONGSWORD, LOOT_QUALITY_MAGIC_1)
                  .enhancementBonus == 1 &&
          getEquipmentDropChance(LOOT_SOURCE_NORMAL_MONSTER) == 15,
          "Existing magical equipment progression is unchanged");
}
}

int main() {
    const fs::path saveRoot = fs::temp_directory_path() /
        ("pfme-mundane-loot-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        setSaveRoot(saveRoot);
        registryAndShop();
        transactionsAndPersistence();
        themedLoot();
        fs::remove_all(saveRoot);
        std::cout << "Mundane loot tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        fs::remove_all(saveRoot);
        std::cerr << "Mundane loot tests failed: " << error.what() << '\n';
        return 1;
    }
}
