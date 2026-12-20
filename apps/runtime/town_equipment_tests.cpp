#include "runtime.h"
#include "native_rooms.h"
#include "controller_slots.h"
#include "characters/charactercreation.h"
#include "characters/sheet.h"
#include "data/game.h"
#include "data/savegame.h"
#include "data/progression.h"
#include "input/menu.h"
#include "input/inventorymenu.h"
#include "town/shop.h"
#include "town/shady_fellow.h"
#include "town/town.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace pfme::runtime;
namespace fs = std::filesystem;

namespace
{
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

void tap(uint8_t controller, const char* action)
{
    check(controllerInput(controller, action, true), "input down");
    wait(30);
    check(controllerInput(controller, action, false), "input up");
    wait(310);
}

void setEnvironment(const char* key, const std::string& value)
{
#ifdef _WIN32
    _putenv_s(key, value.c_str());
#else
    setenv(key, value.c_str(), 1);
#endif
}

void resetEquipment(Character& character)
{
    for (uint8_t slot = 0; slot < NUM_EQUIPMENT_SLOTS; ++slot)
        character.equipment.equipped[slot] = makeItemInstance(ITEM_NONE);
}

void prepareTownCharacter(const char* name)
{
    createCharacter(player, CLASS_FIGHTER, WEAPON_GROUP_NONE);
    setCharacterName(player, name);
    clearInventory(player.inventory);
    resetEquipment(player);
    gameState = GAME_TOWN;
    closeMenu();
    closeTownHome();
    closeCharacterSheet();
    townSelection = TOWN_STAY_HOME;
    releaseInputs();
    wait(350);
}

void chooseMenuIndex(uint8_t controller, uint8_t index)
{
    check(menuState.isOpen && menuState.depth != 0, "menu open");
    while (menuState.cursorIndex < index) tap(controller, "cw");
    while (menuState.cursorIndex > index) tap(controller, "ccw");
    tap(controller, "a");
}

void openHomeEquipment(uint8_t controller)
{
    townSelection = TOWN_STAY_HOME;
    if (!isTownHomeOpen()) tap(controller, "a");
    check(isTownHomeOpen(), "Stay Home opens");
    while (getTownHomeSelection() != TOWN_HOME_EQUIPMENT)
        tap(controller, "cw");
    tap(controller, "a");
    check(isInventoryMenuOpen(), "Equipment opens unified inventory from Stay Home");
}

void selectInventoryItem(uint8_t controller, const ItemInstance& item)
{
    uint8_t inventoryIndex = 0;
    while (inventoryIndex < player.inventory.itemCount &&
           player.inventory.slots[inventoryIndex].item != item)
        ++inventoryIndex;
    check(inventoryIndex < player.inventory.itemCount, "inventory item exists");
    for (uint8_t index = 0; index < inventoryIndex; ++index)
        tap(controller, "cw");
}

void equipInventoryItem(uint8_t controller, const ItemInstance& item)
{
    selectInventoryItem(controller, item);
    tap(controller, "a");
    tap(controller, "cw");
    tap(controller, "a");
}

void testHomeEquipment(uint8_t controller)
{
    check(addItem(player, ITEM_LONGSWORD), "add melee");
    check(addItem(player, ITEM_SHORTBOW), "add ranged");
    check(addItem(player, ITEM_CHAINMAIL), "add armor");
    check(addItem(player, ITEM_HEAVY_WOODEN_SHIELD), "add shield");

    const int armorBefore = getArmorClass(player);
    openHomeEquipment(controller);
    equipInventoryItem(controller, makeItemInstance(ITEM_LONGSWORD));
    check(getEquippedItem(player, SLOT_MELEE_WEAPON) == ITEM_LONGSWORD,
          "Town equips melee weapon");
    tap(controller, "b");
    openHomeEquipment(controller);
    equipInventoryItem(controller, makeItemInstance(ITEM_SHORTBOW));
    check(getEquippedItem(player, SLOT_RANGED_WEAPON) == ITEM_SHORTBOW,
          "Town equips ranged weapon");
    tap(controller, "b");
    openHomeEquipment(controller);
    equipInventoryItem(controller, makeItemInstance(ITEM_CHAINMAIL));
    check(getEquippedItem(player, SLOT_ARMOR) == ITEM_CHAINMAIL,
          "Town equips armor");
    check(getArmorClass(player) > armorBefore,
          "armor class refreshes immediately");
    tap(controller, "b");
    openHomeEquipment(controller);
    equipInventoryItem(controller, makeItemInstance(ITEM_HEAVY_WOODEN_SHIELD));
    check(getEquippedItem(player, SLOT_SHIELD) == ITEM_HEAVY_WOODEN_SHIELD,
          "Town equips shield");

    tap(controller, "b");
    check(!isInventoryMenuOpen(), "Unified inventory returns to Home");

    check(addItem(player, ITEM_LEATHER_ARMOR), "add replacement armor");
    openHomeEquipment(controller);
    equipInventoryItem(controller, makeItemInstance(ITEM_LEATHER_ARMOR));
    check(getEquippedItem(player, SLOT_ARMOR) == ITEM_LEATHER_ARMOR &&
              hasItem(player, ITEM_CHAINMAIL),
          "Town atomically replaces armor");
    tap(controller, "b");

    ItemInstance enhanced = makeItemInstance(ITEM_LONGSWORD);
    enhanced.enhancementBonus = 2;
    enhanced.weaponProperties = WEAPON_PROPERTY_FLAMING;
    check(addItem(player, enhanced), "add enhanced weapon");
    const int attackBefore = getMeleeAttackBonus(player);
    openHomeEquipment(controller);
    equipInventoryItem(controller, enhanced);
    check(player.equipment.equipped[SLOT_MELEE_WEAPON] == enhanced,
          "replacement preserves exact enhanced instance");
    check(hasItem(player, ITEM_LONGSWORD),
          "replaced weapon safely returns to inventory");
    check(getMeleeAttackBonus(player) > attackBefore,
          "weapon bonus refreshes immediately");

    tap(controller, "b");
    openHomeEquipment(controller);
    for (uint8_t index = 0; index < 4; ++index)
        tap(controller, "ccw");
    tap(controller, "a");
    tap(controller, "a");
    check(getEquippedItem(player, SLOT_MELEE_WEAPON) == ITEM_NONE,
          "Town unequips weapon");
    check(hasItem(player, enhanced), "unequipped exact instance returns");

    check(equipItem(player, ITEM_HEAVY_WOODEN_SHIELD) == false,
          "already equipped shield is not in inventory");
    ItemInstance greatsword = makeItemInstance(ITEM_GREATSWORD);
    check(addItem(player, greatsword), "add two-handed weapon");
    const InventoryData inventoryBefore = player.inventory;
    const ItemInstance shieldBefore =
        player.equipment.equipped[SLOT_SHIELD];
    check(equipItemWithResult(player, greatsword) ==
              EQUIP_TWO_HANDED_CONFLICT,
          "two-handed conflict rejected");
    check(player.equipment.equipped[SLOT_SHIELD] == shieldBefore &&
              player.inventory.itemCount == inventoryBefore.itemCount &&
              hasItem(player, greatsword),
          "rejected operation changes nothing");
    tap(controller, "b");
}

void testShop(uint8_t controller)
{
    clearInventory(player.inventory);
    resetEquipment(player);
    player.inventory.gold = 10000;
    const uint32_t startingGold = player.inventory.gold;
    const uint16_t daggerPrice = getItem(ITEM_DAGGER)->value;

    openTownShop();
    wait(350);
    chooseMenuIndex(controller, 0);
    chooseMenuIndex(controller, 0);
    check(std::string(menuState.menuStack[menuState.depth - 1]->title) ==
              "Equip Now?",
          "equippable purchase prompts");
    check(player.inventory.gold == startingGold - daggerPrice &&
              getItemQuantity(player, ITEM_DAGGER) == 1,
          "purchase charges and creates exactly once");
    chooseMenuIndex(controller, 0);
    check(getEquippedItem(player, SLOT_MELEE_WEAPON) == ITEM_DAGGER &&
              getItemQuantity(player, ITEM_DAGGER) == 0,
          "Equip Now equips purchased instance");
    check(std::string(menuState.menuStack[0]->title) == "Shop" &&
              menuState.depth == 1,
          "successful equip returns to shop");

    chooseMenuIndex(controller, 0);
    chooseMenuIndex(controller, 0);
    check(player.inventory.gold == startingGold - 2 * daggerPrice,
          "second purchase charges once");
    chooseMenuIndex(controller, 1);
    check(getEquippedItem(player, SLOT_MELEE_WEAPON) == ITEM_DAGGER &&
              getItemQuantity(player, ITEM_DAGGER) == 1,
          "declining keeps item in inventory");

    chooseMenuIndex(controller, 0);
    const uint16_t potionBefore = getItemQuantity(
        player, ITEM_POTION_CURE_LIGHT_WOUNDS);
    chooseMenuIndex(controller, 8);
    check(std::string(menuState.menuStack[menuState.depth - 1]->title) ==
              "Buy",
          "potion purchase has no equipment prompt");
    check(getItemQuantity(player, ITEM_POTION_CURE_LIGHT_WOUNDS) ==
              potionBefore + 1,
          "potion purchase succeeds once");

    tap(controller, "b");
    ItemInstance greatsword = makeItemInstance(ITEM_GREATSWORD);
    check(addItem(player, greatsword) && equipItem(player, greatsword),
          "shop conflict fixture");
    const uint16_t shieldBefore = getItemQuantity(
        player, ITEM_HEAVY_WOODEN_SHIELD);
    chooseMenuIndex(controller, 0);
    chooseMenuIndex(controller, 7);
    chooseMenuIndex(controller, 0);
    check(getEquippedItem(player, SLOT_MELEE_WEAPON) == ITEM_GREATSWORD &&
              getItemQuantity(player, ITEM_HEAVY_WOODEN_SHIELD) ==
                  shieldBefore + 1 &&
              std::string(getShopStatusMessage()).find("Remove") !=
                  std::string::npos,
          "failed Equip Now explains conflict and preserves purchased item");

    Character enhancedBuyer{};
    createCharacter(enhancedBuyer, CLASS_FIGHTER, WEAPON_GROUP_NONE);
    clearInventory(enhancedBuyer.inventory);
    resetEquipment(enhancedBuyer);
    enhancedBuyer.inventory.gold = 500;
    ItemInstance enhanced = makeItemInstance(ITEM_LONGSWORD);
    enhanced.enhancementBonus = 2;
    enhanced.weaponProperties = WEAPON_PROPERTY_FLAMING;
    check(purchaseShopItem(enhancedBuyer, enhanced, 250) ==
              SHOP_PURCHASE_SUCCESS,
          "generic purchase accepts exact enhanced instance");
    check(enhancedBuyer.inventory.gold == 250 &&
              hasItem(enhancedBuyer, enhanced) &&
              equipItemWithResult(enhancedBuyer, enhanced) == EQUIP_SUCCESS &&
              enhancedBuyer.equipment.equipped[SLOT_MELEE_WEAPON] == enhanced,
          "enhanced purchase and equipment retain properties");

    Character fullBuyer{};
    createCharacter(fullBuyer, CLASS_FIGHTER, WEAPON_GROUP_NONE);
    clearInventory(fullBuyer.inventory);
    resetEquipment(fullBuyer);
    fullBuyer.inventory.gold = 500;
    check(addItem(fullBuyer, ITEM_LONGSWORD, MAX_INVENTORY),
          "full inventory fixture");
    const uint32_t goldBefore = fullBuyer.inventory.gold;
    check(purchaseShopItem(fullBuyer, makeItemInstance(ITEM_CHAINMAIL), 100) ==
              SHOP_PURCHASE_INVENTORY_FULL &&
              fullBuyer.inventory.gold == goldBefore &&
              !hasItem(fullBuyer, ITEM_CHAINMAIL),
          "failed purchase preserves gold and inventory");
}

void testPersistenceAndBrowser()
{
    ItemInstance enhanced = makeItemInstance(ITEM_LONGSWORD);
    enhanced.enhancementBonus = 2;
    enhanced.weaponProperties = WEAPON_PROPERTY_FLAMING;
    clearInventory(player.inventory);
    resetEquipment(player);
    check(addItem(player, enhanced) && equipItem(player, enhanced),
          "persistence equipment fixture");
    check(addItem(player, ITEM_CHAINMAIL) && equipItem(player, ITEM_CHAINMAIL),
          "persistence armor fixture");
    check(saveGameToSlot(player, 0), "save equipped character");
    Character loaded{};
    check(loadGameFromSlot(loaded, 0), "load equipped character");
    check(loaded.equipment.equipped[SLOT_MELEE_WEAPON] == enhanced &&
              getEquippedItem(loaded, SLOT_ARMOR) == ITEM_CHAINMAIL &&
              getArmorClass(loaded) == getArmorClass(player),
          "save/load preserves exact equipment and derived stats");

    BrowserPresentation presentation;
    check(browserPresentation(0, 0, presentation),
          "browser presentation available");
    check(presentation.character.meleeWeapon.find("Longsword") !=
              std::string::npos &&
              presentation.character.armor == "Chainmail" &&
              presentation.character.armorClass == getArmorClass(player),
          "browser panel uses authoritative equipment and stats");

    Character& shown = nativeActor(0) ? nativeActor(0)->character : player;
    const Character original = shown;
    shown.level = 4;
    shown.xp = getExperienceForLevel(5) - 100;
    shown.inventory.gold = 1250;
    check(browserPresentation(0, 0, presentation) &&
              presentation.character.totalXp == shown.xp &&
              presentation.character.nextLevelXp == getExperienceForLevel(5) &&
              presentation.character.gold == 1250,
          "browser progression uses cumulative Medium XP threshold");

    enterCharacterSheet(&shown);
    drawCharacterSheet();
    const auto goldRow = [] {
        const uint16_t* pixels = controllerPixels(0);
        uint32_t fingerprint = 2166136261u;
        for (int y = 27; y < 38; ++y)
            for (int x = 0; x < 240; ++x)
                fingerprint = (fingerprint ^ pixels[y * 240 + x]) * 16777619u;
        return fingerprint;
    };
    const uint32_t beforeGoldChange = goldRow();
    shown.inventory.gold = 950;
    drawCharacterSheet();
    check(goldRow() != beforeGoldChange,
          "character sheet renders current gold near XP");
    closeCharacterSheet();

    check(awardExperience(shown, 100) == 1 && shown.level == 5,
          "fixture reaches next level");
    check(browserPresentation(0, 0, presentation) &&
              presentation.character.totalXp == getExperienceForLevel(5) &&
              presentation.character.nextLevelXp == getExperienceForLevel(6) &&
              presentation.character.gold == 950,
          "browser progression refreshes after level and gold changes");
    shown.level = MAX_CHARACTER_LEVEL;
    shown.xp = getExperienceForLevel(MAX_CHARACTER_LEVEL);
    check(browserPresentation(0, 0, presentation) &&
              presentation.character.nextLevelXp == 0,
          "maximum level has no remaining XP requirement");
    shown = original;
}
}

void testShadyFellow() {
    Character buyer{};
    createCharacter(buyer, CLASS_FIGHTER, WEAPON_GROUP_BLADES);
    clearInventory(buyer.inventory);
    resetEquipment(buyer);
    buyer.inventory.gold = 50000;
    check(getTownLocation(TOWN_MYSTERIOUS_ALLEY).available &&
          getTownLocation(TOWN_MYSTERIOUS_ALLEY).action == TOWN_ACTION_SHADY,
          "alley merchant location");
    check(buyShadyMasterwork(buyer, ITEM_LONGSWORD) == ShadyResult::SUCCESS,
          "buy masterwork weapon");
    const auto sword = makeMasterworkEquipment(ITEM_LONGSWORD);
    check(buyer.inventory.gold == 50000 - getItemMarketValue(sword) && hasItem(buyer, sword),
          "standard masterwork price");
    const uint32_t before = buyer.inventory.gold;
    buyer.inventory.gold = 0;
    check(buyShadyMasterwork(buyer, ITEM_DAGGER) == ShadyResult::NO_GOLD &&
          buyer.inventory.itemCount == 1, "unaffordable purchase atomic");
    buyer.inventory.gold = before;
    check(buyShadyMasterwork(buyer, ITEM_BITE) == ShadyResult::INVALID &&
          buyer.inventory.gold == before, "reject natural weapon purchase");
    check(buyShadyMasterwork(buyer, ITEM_CHAINMAIL) == ShadyResult::SUCCESS &&
          buyShadyMasterwork(buyer, ITEM_HEAVY_STEEL_SHIELD) == ShadyResult::SUCCESS,
          "buy masterwork armor and shield");
    check(addItem(buyer, sword), "second individual sword");
    const ItemInstance magic = {ITEM_LONGSWORD, 1, WEAPON_PROPERTY_FLAMING};
    check(upgradeShadyItem(buyer, false, 0, sword, magic) == ShadyResult::SUCCESS &&
          buyer.inventory.slots[0].item == magic && buyer.inventory.slots[3].item == sword,
          "upgrade selected inventory instance only");
    ItemInstance burst = {ITEM_LONGSWORD, 1, WEAPON_PROPERTY_FLAMING_BURST};
    const uint32_t goldBeforeBurst = buyer.inventory.gold;
    check(upgradeShadyItem(buyer, false, 0, magic, burst) == ShadyResult::SUCCESS &&
          buyer.inventory.gold == goldBeforeBurst - 10000,
          "Flaming to Burst charges magical difference");
    auto invalid = burst; invalid.weaponProperties |= WEAPON_PROPERTY_FLAMING;
    const uint32_t goldBeforeInvalid = buyer.inventory.gold;
    check(upgradeShadyItem(buyer, false, 0, burst, invalid) == ShadyResult::INVALID &&
          buyer.inventory.gold == goldBeforeInvalid && buyer.inventory.slots[0].item == burst,
          "invalid upgrade atomic");
    check(equipItem(buyer, burst), "equip burst weapon");
    const ItemInstance plusTwo = {ITEM_LONGSWORD, 2, WEAPON_PROPERTY_FLAMING_BURST};
    const uint32_t upgradeCost = getItemMagicalValue(plusTwo) - getItemMagicalValue(burst);
    check(upgradeShadyItem(buyer, true, SLOT_MELEE_WEAPON, burst, plusTwo) == ShadyResult::SUCCESS &&
          buyer.equipment.equipped[SLOT_MELEE_WEAPON] == plusTwo,
          "equipped upgrade retains slot");
    buyer.inventory.gold = upgradeCost - 1;
    check(upgradeShadyItem(buyer, true, SLOT_MELEE_WEAPON, plusTwo,
          ItemInstance{ITEM_LONGSWORD, 3, WEAPON_PROPERTY_FLAMING_BURST}) == ShadyResult::NO_GOLD &&
          buyer.equipment.equipped[SLOT_MELEE_WEAPON] == plusTwo &&
          buyer.inventory.gold == upgradeCost - 1, "insufficient gold atomic");
    buyer.inventory.gold = 50000;
    check(upgradeShadyItem(buyer, false, 0, makeMasterworkEquipment(ITEM_CHAINMAIL),
          ItemInstance{ITEM_CHAINMAIL, 2, 0}) == ShadyResult::SUCCESS,
          "armor enhancement");
    check(upgradeShadyItem(buyer, false, 1, makeMasterworkEquipment(ITEM_HEAVY_STEEL_SHIELD),
          ItemInstance{ITEM_HEAVY_STEEL_SHIELD, 1, 0}) == ShadyResult::SUCCESS,
          "shield enhancement");
    const Character savedPlayer = player;
    player = buyer;
    closeMenu();
    if (isTownHomeOpen()) closeTownHome();
    townSelection = TOWN_MYSTERIOUS_ALLEY;
    tap(0, "a");
    if (!menuState.isOpen) tap(0, "a");
    check(menuState.isOpen && std::string(menuState.menuStack[0]->title) == "Shady Fellow" &&
          menuState.menuStack[0]->itemCount == 5, "merchant dialogue root");
    shadySelectMenu(0);
    check(std::string(menuState.menuStack[menuState.depth - 1]->title) == "Choose Item",
          "weapon selection menu");
    shadyChooseItem(0);
    check(std::string(menuState.menuStack[menuState.depth - 1]->title) == "Choose Upgrade",
          "individual item upgrade menu");
    shadyChooseUpgrade(0);
    check(std::string(menuState.menuStack[menuState.depth - 1]->title) == "Confirm Upgrade?" &&
          std::string(menuState.menuStack[menuState.depth - 1]->bodyText).find("Upgrade:") !=
              std::string::npos, "confirmation shows current proposed and exact cost");
    const uint32_t cancelGold = player.inventory.gold;
    shadyConfirm(false);
    check(player.inventory.gold == cancelGold && menuState.depth == 1,
          "cancel preserves item and gold");
    closeMenu();
    player = savedPlayer;
}

int main()
{
    fs::path saveRoot;
    try
    {
        saveRoot = fs::temp_directory_path() /
            ("pfme-town-equipment-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(saveRoot);
        fs::permissions(saveRoot, fs::perms::owner_all,
                        fs::perm_options::replace);
        setEnvironment("PFME_SAVE_DIR", saveRoot.string());

        initializeControllers(37, true);
        ControllerState first;
        ControllerState second;
        check(bindController(0, first), "bind first controller");
        prepareTownCharacter("Aric");
        testHomeEquipment(0);
        testShop(0);
        testShadyFellow();

        check(bindController(1, second), "bind second controller");
        prepareTownCharacter("Mira");
        player.inventory.gold = 777;
        check(selectController(0), "restore first controller");
        testPersistenceAndBrowser();
        check(selectController(1), "select second controller");
        check(std::string(getCharacterName(player)) == "Mira" &&
                  player.inventory.gold == 777 &&
                  getEquippedItem(player, SLOT_MELEE_WEAPON) !=
                      ITEM_LONGSWORD,
              "Town equipment remains isolated per player");
        const uint32_t miraGold = player.inventory.gold;
        check(buyShadyMasterwork(player, ITEM_DAGGER) == ShadyResult::SUCCESS &&
              player.inventory.gold == miraGold - getItemMarketValue(makeMasterworkEquipment(ITEM_DAGGER)),
              "authoritative second controller purchase");
        check(selectController(0) && player.inventory.gold != miraGold - getItemMarketValue(makeMasterworkEquipment(ITEM_DAGGER)),
              "merchant purchase remains on selected controller");

        fs::remove_all(saveRoot);
        std::cout << "PASS Town Equipment, Shop Equip Now, exact instances, "
                     "persistence, browser state, and player isolation\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << " " << diagnostic() << '\n';
        if (!saveRoot.empty()) fs::remove_all(saveRoot);
        return 1;
    }
}
