#include "characters/charactercreation.h"
#include "characters/characters.h"
#include "data/game.h"
#include "data/savegame.h"
#include "dungeon/dungeon.h"
#include "town/merchant_demand.h"
#include "town/shop.h"
#include "town/shady_fellow.h"
#include "graphics/messagelog.h"
#include "input/menu.h"
#include "Preferences.h"
#include "CharacterFiles.h"
#include "controller_slots.h"
#include "runtime.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;

void check(bool value, const char* reason) {
    if (!value) throw std::runtime_error(reason);
}

void setSaveRoot(const fs::path& path) {
    fs::create_directories(path);
#ifndef _WIN32
    fs::permissions(path, fs::perms::owner_all,
                    fs::perm_options::replace);
#endif
#ifdef _WIN32
    _putenv_s("PFME_SAVE_DIR", path.string().c_str());
#else
    setenv("PFME_SAVE_DIR", path.string().c_str(), 1);
#endif
}

int main() {
    fs::path root;
    try {
        root = fs::temp_directory_path() /
            ("pfme-merchant-demand-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        setSaveRoot(root);
        randomSeed(42424);
        Character merchantCustomer{};
        createCharacter(merchantCustomer, CLASS_FIGHTER);
        check(ensureMerchantDemands(merchantCustomer), "initial offers selected");
        const MerchantDemandData selected = merchantCustomer.merchantDemand;
        check(!ensureMerchantDemands(merchantCustomer) &&
              std::memcmp(&selected, &merchantCustomer.merchantDemand,
                          sizeof(selected)) == 0,
              "reopening cannot reroll valid offers");

        const int scores[] = {0, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
                              20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 40};
        const uint16_t expected[] = {500, 500, 950, 1400, 1850, 2300,
            2750, 3200, 3650, 4100, 4550, 5000, 5500, 6000, 6500,
            7000, 7500, 8000, 8500, 9000, 9500, 10000, 10000};
        for (size_t i = 0; i < sizeof(scores) / sizeof(scores[0]); ++i)
            check(merchantDemandBonusBasisPoints(scores[i]) == expected[i],
                  "Charisma milestone, interpolation and bounds");

        merchantCustomer.merchantDemand.offers[MERCHANT_TOWN] =
            {ITEM_ROPE, 2, 0};
        merchantCustomer.merchantDemand.offers[MERCHANT_SHADY] =
            {ITEM_LONGSWORD, 3, 0};
        merchantCustomer.abilities.charisma = 12;
        const auto rope = quoteMerchantSale(merchantCustomer, MERCHANT_TOWN,
                                            makeItemInstance(ITEM_ROPE));
        check(rope.normal == 5 && rope.extra == 1 && rope.total == 6,
              "bonus rounds once from normal sell price");
        check(quoteMerchantSale(merchantCustomer, MERCHANT_SHADY,
              makeItemInstance(ITEM_ROPE)).total == 5 &&
              quoteMerchantSale(merchantCustomer, MERCHANT_TOWN,
              makeItemInstance(ITEM_LONGSWORD)).total == 10,
              "unrequested items retain the usual offer");
        check(addCondition(merchantCustomer, CONDITION_EAGLES_SPLENDOR, 4, 3),
              "temporary Charisma fixture");
        check(quoteMerchantSale(merchantCustomer, MERCHANT_SHADY,
              makeItemInstance(ITEM_LONGSWORD)).extra == 3,
              "demand uses effective Charisma including temporary bonuses");
        removeCondition(merchantCustomer, CONDITION_EAGLES_SPLENDOR);
        merchantCustomer.abilities.charisma = 30;
        for (uint8_t i = 0; i < townShop.stockCount; ++i) {
            const ItemInstance stock = townShop.stock[i];
            if (getItemMarketValue(stock) < 2) continue;
            merchantCustomer.merchantDemand.offers[MERCHANT_TOWN].item = stock.itemID;
            check(quoteMerchantSale(merchantCustomer, MERCHANT_TOWN, stock).total <=
                      getItemMarketValue(stock),
                  "demand cannot profit from buying regular stock");
        }
        const ItemInstance masterwork = makeMasterworkEquipment(ITEM_LONGSWORD);
        check(quoteMerchantSale(merchantCustomer, MERCHANT_SHADY, masterwork).total <=
                  getItemMarketValue(masterwork),
              "masterwork buy and resell never profits at 30 Charisma");
        merchantCustomer.merchantDemand.offers[MERCHANT_TOWN].item = ITEM_ROPE;
        merchantCustomer.abilities.charisma = 12;
        clearInventory(merchantCustomer.inventory);
        merchantCustomer.inventory.gold = 7;
        check(addItem(merchantCustomer, ITEM_ROPE, 3), "stack fixture");
        uint32_t received = 0;
        check(sellToMerchant(merchantCustomer, MERCHANT_TOWN,
              makeItemInstance(ITEM_ROPE), 3, received) == MERCHANT_SALE_SUCCESS &&
              received == 18 && merchantCustomer.inventory.gold == 25 &&
              !hasItem(merchantCustomer, ITEM_ROPE),
              "bulk sale uses unit quote and removes exact stack");
        check(sellToMerchant(merchantCustomer, MERCHANT_TOWN,
              makeItemInstance(ITEM_ROPE), 1, received) == MERCHANT_SALE_NOT_OWNED &&
              merchantCustomer.inventory.gold == 25,
              "missing item does not pay gold");
        merchantCustomer.inventory.gold = UINT32_MAX - 2;
        check(addItem(merchantCustomer, ITEM_ROPE), "gold limit fixture");
        check(sellToMerchant(merchantCustomer, MERCHANT_TOWN,
              makeItemInstance(ITEM_ROPE), 1, received) == MERCHANT_SALE_GOLD_LIMIT &&
              hasItem(merchantCustomer, ITEM_ROPE),
              "gold overflow rejects without losing item");

        for (unsigned raw = ITEM_NONE + 1; raw < ITEM_COUNT; ++raw) {
            const ItemID id = static_cast<ItemID>(raw);
            if (!isMerchantDemandItemEligible(MERCHANT_SHADY, id)) continue;
            const Item* item = getItem(id);
            check(item && (item->type == ITEMTYPE_WEAPON ||
                           item->type == ITEMTYPE_ARMOR),
                  "Alley requests weapons and armor only");
        }
        check(isMerchantDemandItemEligible(MERCHANT_TOWN, ITEM_ROPE) &&
              isMerchantDemandItemEligible(MERCHANT_TOWN, ITEM_SILVER_RING) &&
              !isMerchantDemandItemEligible(MERCHANT_TOWN, ITEM_DRAGON_EGG) &&
              !isMerchantDemandItemEligible(MERCHANT_SHADY,
                                            ITEM_HEAVY_STEEL_SHIELD) &&
              !isMerchantDemandItemEligible(MERCHANT_SHADY, ITEM_BITE),
              "curated obtainable regular pool and Alley restrictions");

        merchantCustomer.merchantDemand.offers[MERCHANT_TOWN] =
            {ITEM_ROPE, 1, 0};
        merchantCustomer.merchantDemand.offers[MERCHANT_SHADY] =
            {ITEM_LONGSWORD, 3, 0};
        advanceMerchantDemandsAfterExpedition(merchantCustomer);
        check(merchantCustomer.merchantDemand.offers[MERCHANT_TOWN].item !=
                  ITEM_ROPE &&
              merchantCustomer.merchantDemand.offers[MERCHANT_SHADY].item ==
                  ITEM_LONGSWORD &&
              merchantCustomer.merchantDemand.offers[MERCHANT_SHADY].progress == 1,
              "merchant rotations are independent and avoid immediate repeats");
        advanceMerchantDemandsAfterExpedition(merchantCustomer);
        check(merchantCustomer.merchantDemand.offers[MERCHANT_SHADY].progress == 2,
              "three-expedition interval retained");
        advanceMerchantDemandsAfterExpedition(merchantCustomer);
        check(merchantCustomer.merchantDemand.offers[MERCHANT_SHADY].item !=
                  ITEM_LONGSWORD,
              "Alley rotates after its own interval");

        player = merchantCustomer;
        const MerchantDemandData beforeMenus = player.merchantDemand;
        openTownShop(); closeMenu();
        openTownShop(); closeMenu();
        openShadyFellow(); closeMenu();
        openShadyFellow(); closeMenu();
        check(std::memcmp(&beforeMenus, &player.merchantDemand,
                          sizeof(beforeMenus)) == 0,
              "merchant menu reopen does not reset requests or progress");
        clearInventory(player.inventory);
        player.inventory.gold = 0;
        player.abilities.charisma = 30;
        player.merchantDemand.offers[MERCHANT_TOWN] = {ITEM_RATIONS, 2, 0};
        check(addItem(player, ITEM_RATIONS, 2), "sale menu stack");
        openTownShop(); openShopSellMenu(); reviewShopSale(0);
        check(menuState.depth == 3 &&
              std::strstr(menuState.menuStack[2]->bodyText,
                          "Usual 2 + extra 2 = 4 gp each") != nullptr,
              "confirmation exposes exact ordinary and demand prices");
        confirmShopSale(true);
        check(player.inventory.gold == 8 && !hasItem(player, ITEM_RATIONS) &&
              menuState.depth == 2,
              "confirmed stack sale charges once and returns to sell list");
        closeMenu();
        player.merchantDemand.offers[MERCHANT_SHADY] =
            {ITEM_LONGSWORD, 3, 0};
        check(addItem(player, ITEM_LONGSWORD), "Alley sale fixture");
        openShadyFellow(); openMerchantSellMenu(MERCHANT_SHADY);
        reviewShopSale(0);
        check(std::strstr(menuState.menuStack[2]->bodyText, "extra") != nullptr,
              "Alley uses shared confirmed sale quote");
        cancelShopSale(); closeMenu();
        check(hasItem(player, ITEM_LONGSWORD), "cancel preserves equipment");
        char dialogue[128];
        formatMerchantDemandDialogue(player, MERCHANT_SHADY, 1,
                                     dialogue, sizeof(dialogue));
        check(std::strstr(dialogue, getItem(player.merchantDemand.offers[
              MERCHANT_SHADY].item)->name) && std::strstr(dialogue, "gp"),
              "Alley dialogue names request and actual gold");

        Dungeon run{};
        run.runActive = true;
        const auto beforeRun = player.merchantDemand;
        markDungeonCompletedOnTownReturn(run);
        check(std::memcmp(&beforeRun, &player.merchantDemand,
                          sizeof(beforeRun)) == 0,
              "entering and immediately leaving is not an expedition");
        run.finalEncounterCleared = true;
        run.finalTreasureLooted = true;
        markDungeonCompletedOnTownReturn(run);
        const auto afterRun = player.merchantDemand;
        markDungeonCompletedOnTownReturn(run);
        check(std::memcmp(&afterRun, &player.merchantDemand,
                          sizeof(afterRun)) == 0,
              "completed run credits character once");

        check(saveGameToSlot(player, 0), "save offer");
        Character restored{};
        check(loadGameFromSlot(restored, 0) &&
              std::memcmp(&restored.merchantDemand, &player.merchantDemand,
                          sizeof(MerchantDemandData)) == 0,
              "new character save retains offers, intervals and progress");

        // A prior version-10 save ended before the newly appended 6-byte
        // demand value (plus 2 bytes of alignment padding).
        Preferences preferences;
        check(preferences.begin("pathfinder", true), "read save bytes");
        const size_t currentLength = preferences.getBytesLength("player0");
        std::vector<uint8_t> bytes(currentLength);
        check(preferences.getBytes("player0", bytes.data(), bytes.size()) ==
                  bytes.size(), "read save layout");
        preferences.end();
        check(currentLength > 8, "save has demand tail");
        bytes.resize(currentLength - 8);
        bytes[4] = 10;
        check(preferences.begin("pathfinder", false) &&
              preferences.putBytes("player1", bytes.data(), bytes.size()) ==
                  bytes.size(), "write prior version fixture");
        preferences.end();
        Character old{};
        check(loadGameFromSlot(old, 1) && old.merchantDemand.offers[0].item ==
              ITEM_NONE && ensureMerchantDemands(old) &&
              isMerchantDemandOfferValid(MERCHANT_TOWN,
                                         old.merchantDemand.offers[0]),
              "old save loads and initializes missing requests safely");

        Character peer = merchantCustomer;
        peer.abilities.charisma = 30;
        peer.merchantDemand.offers[MERCHANT_TOWN] = {ITEM_ROPE, 3, 1};
        merchantCustomer.abilities.charisma = 10;
        merchantCustomer.merchantDemand.offers[MERCHANT_TOWN] =
            {ITEM_ROPE, 3, 1};
        check(quoteMerchantSale(peer, MERCHANT_TOWN,
              makeItemInstance(ITEM_ROPE)).total >
              quoteMerchantSale(merchantCustomer, MERCHANT_TOWN,
              makeItemInstance(ITEM_ROPE)).total,
              "each party member's own Charisma determines their quote");

        pfme::runtime::initializeControllers(812);
        auto first = std::make_unique<pfme::runtime::ControllerState>();
        auto second = std::make_unique<pfme::runtime::ControllerState>();
        check(pfme::runtime::bindController(0, *first), "first controller");
        check(CharacterFiles::bind(0, "merchant-account"), "account owner");
        player = merchantCustomer;
        player.inventory.gold = 33;
        check(saveGameToSlot(player, 0), "native account save");
        Character accountRestored{};
        check(loadGameFromSlot(accountRestored, 0) &&
              std::memcmp(&accountRestored.merchantDemand,
                          &player.merchantDemand,
                          sizeof(MerchantDemandData)) == 0,
              "native account save retains both offers");
        const auto account = CharacterFiles::owner(0);
        const size_t nativeLength = CharacterFiles::length(account, "player0");
        std::vector<uint8_t> nativeBytes(nativeLength);
        check(nativeLength > currentLength &&
              CharacterFiles::read(account, "player0", nativeBytes.data(),
                                   nativeBytes.size()) == nativeBytes.size(),
              "read native account layout");
        const size_t oldBaseLength = currentLength - 8;
        std::vector<uint8_t> previousNative;
        previousNative.insert(previousNative.end(), nativeBytes.begin(),
                              nativeBytes.begin() + oldBaseLength);
        previousNative.insert(previousNative.end(),
                              nativeBytes.begin() + currentLength,
                              nativeBytes.end());
        previousNative[4] = 11;
        check(CharacterFiles::write(account, "player1", previousNative.data(),
                                    previousNative.size()) == previousNative.size(),
              "write previous native account fixture");
        Character migratedAccount{};
        check(loadGameFromSlot(migratedAccount, 1) &&
              migratedAccount.merchantDemand.offers[0].item == ITEM_NONE &&
              migratedAccount.inventory.gold == 33,
              "prior native account save loads with empty demand state");

        check(pfme::runtime::bindController(1, *second), "second controller");
        player = peer;
        player.inventory.gold = 40;
        check(pfme::runtime::selectController(0), "select first seller");
        const auto firstQuote = quoteMerchantSale(player, MERCHANT_TOWN,
                                                   makeItemInstance(ITEM_ROPE));
        check(firstQuote.normal == 5 && firstQuote.extra == 0,
              "first controller uses low Charisma");
        check(addItem(player, ITEM_ROPE), "first controller inventory");
        uint32_t credited = 0;
        check(sellToMerchant(player, MERCHANT_TOWN,
              makeItemInstance(ITEM_ROPE), 1, credited) == MERCHANT_SALE_SUCCESS &&
              credited == 5, "first controller sale");
        check(pfme::runtime::selectController(1), "select second seller");
        const auto secondQuote = quoteMerchantSale(player, MERCHANT_TOWN,
                                                    makeItemInstance(ITEM_ROPE));
        check(secondQuote.total == 10 && player.inventory.gold == 40,
              "second controller retains own Charisma and gold");
        pfme::runtime::BrowserPresentation presentation;
        check(pfme::runtime::browserPresentation(0, 0, presentation) &&
              presentation.character.gold == 38,
              "authoritative sale appears in affected browser state");

        std::cout << "PASS merchant demand pricing, rotation, sales and save migration\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
    std::error_code ignored;
    fs::remove_all(root, ignored);
    return 0;
}
