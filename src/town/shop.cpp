#include "shop.h"

#include <cstdio>
#include <cstring>

#include "audio/audio.h"
#include "characters/characters.h"
#include "data/game.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "input/buttons.h"
#include "input/menu.h"
#include "map/skillactions.h"

const Shop townShop =
{
    {
        { ITEM_DAGGER, 0, WEAPON_PROPERTY_NONE },
        { ITEM_MACE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_LONGSWORD, 0, WEAPON_PROPERTY_NONE },
        { ITEM_SHORTBOW, 0, WEAPON_PROPERTY_NONE },
        { ITEM_LIGHT_CROSSBOW, 0, WEAPON_PROPERTY_NONE },
        { ITEM_LEATHER_ARMOR, 0, WEAPON_PROPERTY_NONE },
        { ITEM_CHAINMAIL, 0, WEAPON_PROPERTY_NONE },
        { ITEM_HEAVY_WOODEN_SHIELD, 0, WEAPON_PROPERTY_NONE },
        { ITEM_POTION_CURE_LIGHT_WOUNDS, 0, WEAPON_PROPERTY_NONE },
        { ITEM_MANA_POTION, 0, WEAPON_PROPERTY_NONE },
        { ITEM_ANTIDOTE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_THIEVES_TOOLS, 0, WEAPON_PROPERTY_NONE },
        { ITEM_CROWBAR, 0, WEAPON_PROPERTY_NONE },
        { ITEM_ROPE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_RATIONS, 0, WEAPON_PROPERTY_NONE },
        { ITEM_WATERSKIN, 0, WEAPON_PROPERTY_NONE },
        { ITEM_FLINT_AND_STEEL, 0, WEAPON_PROPERTY_NONE },
        { ITEM_GRAPPLING_HOOK, 0, WEAPON_PROPERTY_NONE },
        { ITEM_HAMMER, 0, WEAPON_PROPERTY_NONE },
        { ITEM_IRON_SPIKES, 0, WEAPON_PROPERTY_NONE },
        { ITEM_SHOVEL, 0, WEAPON_PROPERTY_NONE },
        { ITEM_SILK_ROPE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_FLASK_OIL, 0, WEAPON_PROPERTY_NONE },
        { ITEM_CANDLE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_CHALK, 0, WEAPON_PROPERTY_NONE },
        { ITEM_SACK, 0, WEAPON_PROPERTY_NONE },
        { ITEM_BELL, 0, WEAPON_PROPERTY_NONE },
        { ITEM_SMALL_MIRROR, 0, WEAPON_PROPERTY_NONE },
        { ITEM_WHETSTONE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_BALL_OF_WAX, 0, WEAPON_PROPERTY_NONE },
        { ITEM_JAR_OF_HONEY, 0, WEAPON_PROPERTY_NONE },
        { ITEM_SOAP, 0, WEAPON_PROPERTY_NONE },
        { ITEM_TWINE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_NEEDLE_AND_THREAD, 0, WEAPON_PROPERTY_NONE },
        { ITEM_FLASK_OF_INK, 0, WEAPON_PROPERTY_NONE },
        { ITEM_GARLIC, 0, WEAPON_PROPERTY_NONE },
        { ITEM_INCENSE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_PARCHMENT, 0, WEAPON_PROPERTY_NONE },
        { ITEM_EMPTY_GLASS_FLASK, 0, WEAPON_PROPERTY_NONE },
        { ITEM_FISHING_POLE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_FISHING_TACKLE, 0, WEAPON_PROPERTY_NONE },
        { ITEM_CLIMBERS_KIT, 0, WEAPON_PROPERTY_NONE },
        { ITEM_PITON, 0, WEAPON_PROPERTY_NONE },
        { ITEM_LADDER, 0, WEAPON_PROPERTY_NONE },
        { ITEM_WOODEN_PLANK, 0, WEAPON_PROPERTY_NONE }
    },
    MAX_SHOP_ITEMS
};

namespace
{
// The shared 64-row menu fits internal ESP32 RAM with 28-byte labels.
// Keep the complete price suffix and shorten only the item name if needed.
constexpr uint8_t SHOP_LABEL_LENGTH = 28;
constexpr uint8_t SHOP_STATUS_LENGTH = 64;
static_assert(MAX_SHOP_ITEMS <= MAX_INVENTORY,
              "Shared shop menu storage must fit the buy stock");

char shopGoldText[24] = "";
char shopStatus[SHOP_STATUS_LENGTH] = "";
ItemInstance pendingShopPurchase =
    { ITEM_NONE, 0, WEAPON_PROPERTY_NONE };

// Buy and sell menus cannot be active together. Sharing their row storage
// avoids duplicating several kilobytes of internal ESP32 RAM.
char shopLabels[MAX_INVENTORY][SHOP_LABEL_LENGTH];
MenuItem shopItemRows[MAX_INVENTORY];
uint8_t sellInventoryIndices[MAX_INVENTORY];
MerchantKind currentSellMerchant = MERCHANT_TOWN;
ItemInstance pendingSale{};
uint8_t pendingSaleIndex = MAX_INVENTORY;
uint8_t pendingSaleQuantity = 0;
uint32_t pendingSalePrice = 0;
char saleBody[160] = "";

void formatShopRowLabel(char* label, size_t capacity,
                        const char* name, const char* priceSuffix)
{
    const size_t suffixLength = strlen(priceSuffix);
    const int nameLength = capacity > suffixLength + 1
        ? static_cast<int>(capacity - suffixLength - 1) : 0;
    snprintf(label, capacity, "%.*s%s", nameLength, name, priceSuffix);
}

const MenuItem saleConfirmRows[] = {
    {"Sell one", "Sell one at the displayed offer.", MENU_SHOP_CONFIRM_ONE,
     nullptr, MENU_CLASS_ALL},
    {"Sell stack", "Sell this entire stack.", MENU_SHOP_CONFIRM_ALL,
     nullptr, MENU_CLASS_ALL},
    {"Cancel", "Keep the item.", MENU_SHOP_CONFIRM_CANCEL,
     nullptr, MENU_CLASS_ALL}
};
Menu saleConfirmMenu = {
    "Confirm Sale?", saleConfirmRows, 2, shopGoldText, shopStatus,
    saleBody, 68
};

const MenuItem shopMenuItems[] =
{
    {
        "Buy",
        "Browse the shop's fixed stock.",
        MENU_SHOP_BUY,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Sell",
        "Sell carried items; requested goods pay extra.",
        MENU_SHOP_SELL,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Leave",
        "Return to town.",
        MENU_SHOP_LEAVE,
        nullptr,
        MENU_CLASS_ALL
    }
};

const MenuItem equipNowMenuItems[] =
{
    {
        "Yes",
        "Equip the item you just bought.",
        MENU_SHOP_EQUIP_YES,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "No",
        "Keep the item in inventory.",
        MENU_SHOP_EQUIP_NO,
        nullptr,
        MENU_CLASS_ALL
    }
};

Menu shopMenu =
{
    "Shop",
    shopMenuItems,
    sizeof(shopMenuItems) / sizeof(shopMenuItems[0]),
    shopGoldText,
    shopStatus
};

Menu buyMenu =
{
    "Buy",
    shopItemRows,
    0,
    shopGoldText,
    shopStatus
};

Menu sellMenu =
{
    "Sell",
    shopItemRows,
    0,
    shopGoldText,
    shopStatus
};

const Menu equipNowMenu =
{
    "Equip Now?",
    equipNowMenuItems,
    sizeof(equipNowMenuItems) / sizeof(equipNowMenuItems[0]),
    shopGoldText,
    shopStatus
};

void setShopStatus(const char* message)
{
    snprintf(shopStatus, sizeof(shopStatus), "%s",
             message != nullptr ? message : "");
}

void updateShopGoldText()
{
    snprintf(shopGoldText, sizeof(shopGoldText), "Gold: %lu",
             static_cast<unsigned long>(player.inventory.gold));
}

bool isSellable(const ItemInstance& instance)
{
    const Item* item = getItem(instance.itemID);
    return item != nullptr && getItemMarketValue(instance) / 2 > 0 &&
           item->type != ITEMTYPE_NONE && item->type != ITEMTYPE_QUEST;
}

bool isShopItemEquippable(const ItemInstance& instance)
{
    return isSupportedEquipmentSlot(getEquipmentSlot(instance.itemID));
}

void clearPendingShopPurchase()
{
    pendingShopPurchase = makeItemInstance(ITEM_NONE);
}

void buildBuyMenu()
{
    buyMenu.itemCount = 0;

    for (uint8_t i = 0;
         i < townShop.stockCount && i < MAX_SHOP_ITEMS;
         i++)
    {
        const Item* item = getItem(townShop.stock[i].itemID);

        if (item == nullptr || item->value == 0)
            continue;

        uint8_t menuIndex = buyMenu.itemCount++;
        char priceSuffix[24];
        snprintf(priceSuffix, sizeof(priceSuffix), " %u gp",
                 static_cast<unsigned>(getItemMarketValue(townShop.stock[i])));
        formatShopRowLabel(shopLabels[menuIndex],
                           sizeof(shopLabels[menuIndex]), item->name, priceSuffix);

        shopItemRows[menuIndex] =
        {
            shopLabels[menuIndex],
            item->description,
            MENU_SHOP_BUY_ITEM,
            nullptr,
            MENU_CLASS_ALL
        };
    }
}

uint8_t getBuyStockIndex(uint8_t menuIndex)
{
    uint8_t validIndex = 0;
    for (uint8_t stockIndex = 0;
         stockIndex < townShop.stockCount && stockIndex < MAX_SHOP_ITEMS;
         stockIndex++)
    {
        const Item* item = getItem(townShop.stock[stockIndex].itemID);
        if (item == nullptr || item->value == 0)
            continue;
        if (validIndex == menuIndex)
            return stockIndex;
        validIndex++;
    }
    return MAX_SHOP_ITEMS;
}

void buildSellMenu()
{
    sellMenu.itemCount = 0;

    for (uint8_t inventoryIndex = 0;
         inventoryIndex < player.inventory.itemCount;
         inventoryIndex++)
    {
        const InventorySlot& slot =
            player.inventory.slots[inventoryIndex];
        const Item* item = getItem(slot.item.itemID);

        if (!isSellable(slot.item))
            continue;

        uint8_t menuIndex = sellMenu.itemCount++;
        sellInventoryIndices[menuIndex] = inventoryIndex;
        const MerchantSaleQuote quote = quoteMerchantSale(
            player, currentSellMerchant, slot.item);
        char itemName[40];
        formatItemInstanceName(slot.item, itemName, sizeof(itemName), true);

        char priceSuffix[32];
        if (slot.quantity > 1)
            snprintf(priceSuffix, sizeof(priceSuffix), " x%u %lu +%lu",
                     static_cast<unsigned>(slot.quantity),
                     static_cast<unsigned long>(quote.total),
                     static_cast<unsigned long>(quote.extra));
        else
            snprintf(priceSuffix, sizeof(priceSuffix), " %lu gp +%lu",
                     static_cast<unsigned long>(quote.total),
                     static_cast<unsigned long>(quote.extra));
        formatShopRowLabel(shopLabels[menuIndex],
                           sizeof(shopLabels[menuIndex]), itemName, priceSuffix);
        shopItemRows[menuIndex] =
        {
            shopLabels[menuIndex],
            item->description,
            MENU_SHOP_SELL_ITEM,
            nullptr,
            MENU_CLASS_ALL
        };
    }

    if (sellMenu.itemCount == 0)
    {
        snprintf(shopLabels[0], sizeof(shopLabels[0]), "Nothing to sell");
        sellInventoryIndices[0] = MAX_INVENTORY;
        shopItemRows[0] =
        {
            shopLabels[0],
            "No eligible carried items.",
            MENU_NONE,
            nullptr,
            MENU_CLASS_ALL
        };
        sellMenu.itemCount = 1;
    }
}

void requestShopRedraw()
{
    menuState.previousCursorIndex = menuState.cursorIndex;
    menuState.redrawType = MENU_REDRAW_FULL;
    needsRedraw = true;
}

void clampSellMenuSelection()
{
    if (menuState.cursorIndex >= sellMenu.itemCount)
        menuState.cursorIndex = sellMenu.itemCount - 1;

    if (menuState.firstVisibleIndex > menuState.cursorIndex)
        menuState.firstVisibleIndex = menuState.cursorIndex;

    if (menuState.cursorIndex >=
        menuState.firstVisibleIndex + MENU_VISIBLE_ITEMS)
    {
        menuState.firstVisibleIndex =
            menuState.cursorIndex - MENU_VISIBLE_ITEMS + 1;
    }
}

void returnToShopRoot()
{
    menuState.menuStack[0] = &shopMenu;
    menuState.depth = 1;
    menuState.cursorIndex = 0;
    menuState.previousCursorIndex = 0;
    menuState.firstVisibleIndex = 0;
    menuState.isOpen = true;
    suppressMenuInputUntilRelease();
    requestShopRedraw();
}

const char* getEquipFailureMessage(EquipResult result)
{
    switch (result)
    {
        case EQUIP_TWO_HANDED_CONFLICT:
            return "Remove the conflicting shield or weapon first.";
        case EQUIP_NOT_OWNED:
            return "Purchased item is no longer carried.";
        case EQUIP_INVENTORY_ERROR:
            return "Inventory full; item was not equipped.";
        case EQUIP_INVALID_ITEM:
            return "That item cannot be equipped.";
        case EQUIP_SUCCESS:
        default:
            return "Unable to equip that item.";
    }
}
}

ShopPurchaseResult purchaseShopItem(Character& character,
                                    const ItemInstance& instance,
                                    uint32_t price)
{
    if (getItem(instance.itemID) == nullptr || price == 0 ||
        isUniqueWeapon(instance.itemID))
        return SHOP_PURCHASE_INVALID_ITEM;

    if (character.inventory.gold < price)
        return SHOP_PURCHASE_NOT_ENOUGH_GOLD;

    if (!addItem(character, instance))
        return SHOP_PURCHASE_INVENTORY_FULL;

    character.inventory.gold -= price;
    return SHOP_PURCHASE_SUCCESS;
}

void openTownShop()
{
    const bool initialized = ensureMerchantDemands(player);
    const bool saved = !initialized || persistMerchantDemandState();
    clearPendingShopPurchase();
    updateShopGoldText();
    setShopStatus(getShopDiplomacyMessage(
        resolveAutomaticSocialCheck(player, SKILL_DIPLOMACY, 15)));
    openMenu(&shopMenu);
    menuState.redrawType = MENU_REDRAW_FULL;
    char dialogue[128];
    formatMerchantDemandDialogue(player, MERCHANT_TOWN,
                                 static_cast<uint8_t>(random(3)),
                                 dialogue, sizeof(dialogue));
    setGameMessage(dialogue);
    if (!saved) setShopStatus("Merchant offer could not be saved.");
}

void openShopBuyMenu()
{
    updateShopGoldText();
    buildBuyMenu();
    setShopStatus("Select an item to buy.");
    pushMenu(&buyMenu);
}

void openShopSellMenu()
{
    openMerchantSellMenu(MERCHANT_TOWN);
}

void openMerchantSellMenu(MerchantKind merchant)
{
    if (merchant >= MERCHANT_COUNT) return;
    if (ensureMerchantDemands(player)) persistMerchantDemandState();
    currentSellMerchant = merchant;
    updateShopGoldText();
    buildSellMenu();
    const auto& offer = player.merchantDemand.offers[merchant];
    const auto quote = quoteMerchantSale(player, merchant,
                                         makeItemInstance(offer.item));
    snprintf(shopStatus, sizeof(shopStatus), "Wanted: %.30s (+%lu gp each)",
             getItem(offer.item)->name,
             static_cast<unsigned long>(quote.extra));
    pushMenu(&sellMenu);
}

void buyShopItem(uint8_t menuIndex)
{
    if (menuIndex >= buyMenu.itemCount)
        return;

    uint8_t stockIndex = getBuyStockIndex(menuIndex);

    if (stockIndex >= townShop.stockCount)
        return;

    const ItemInstance& instance = townShop.stock[stockIndex];
    const Item* item = getItem(instance.itemID);

    if (item == nullptr || item->value == 0)
    {
        setShopStatus("That item is not for sale.");
        playSound(SoundEffect::ERROR);
        requestShopRedraw();
        return;
    }

    ShopPurchaseResult result =
        purchaseShopItem(player, instance, getItemMarketValue(instance));

    if (result != SHOP_PURCHASE_SUCCESS)
    {
        if (result == SHOP_PURCHASE_NOT_ENOUGH_GOLD)
            setShopStatus("Not enough gold.");
        else if (result == SHOP_PURCHASE_INVENTORY_FULL)
            setShopStatus("Inventory full.");
        else
            setShopStatus("That item is not for sale.");
        playSound(SoundEffect::ERROR);
        requestShopRedraw();
        return;
    }

    updateShopGoldText();
    snprintf(shopStatus, sizeof(shopStatus), "Bought %s.", item->name);
    playSound(SoundEffect::ITEM_PICKUP);

    if (isShopItemEquippable(instance))
    {
        pendingShopPurchase = instance;
        snprintf(shopStatus, sizeof(shopStatus),
                 "Bought %.35s. Equip now?", item->name);
        pushMenu(&equipNowMenu);
    }
    else
    {
        requestShopRedraw();
    }
}

void completeShopEquipPrompt(bool equipNow)
{
    if (pendingShopPurchase.itemID == ITEM_NONE)
    {
        setShopStatus("No purchased item is pending.");
        returnToShopRoot();
        return;
    }

    const ItemInstance purchasedItem = pendingShopPurchase;
    clearPendingShopPurchase();

    if (!equipNow)
    {
        setShopStatus("Item kept in inventory.");
        returnToShopRoot();
        return;
    }

    const EquipResult result =
        equipItemWithResult(player, purchasedItem);

    if (result == EQUIP_SUCCESS)
    {
        char itemName[40];
        formatItemInstanceName(
            purchasedItem, itemName, sizeof(itemName), true);
        snprintf(shopStatus, sizeof(shopStatus),
                 "Equipped %s.", itemName);
        playSound(SoundEffect::ITEM_PICKUP);
    }
    else
    {
        setShopStatus(getEquipFailureMessage(result));
        playSound(SoundEffect::ERROR);
    }

    returnToShopRoot();
}

bool cancelShopEquipPrompt(const Menu* menu)
{
    if (menu != &equipNowMenu)
        return false;

    completeShopEquipPrompt(false);
    return true;
}

const char* getShopStatusMessage()
{
    return shopStatus;
}

void sellShopItem(uint8_t menuIndex)
{
    if (menuIndex >= sellMenu.itemCount)
        return;

    uint8_t inventoryIndex = sellInventoryIndices[menuIndex];

    if (inventoryIndex >= player.inventory.itemCount)
        return;

    const ItemInstance instance = player.inventory.slots[inventoryIndex].item;
    const Item* item = getItem(instance.itemID);

    if (!isSellable(instance))
    {
        setShopStatus("That item cannot be sold.");
        playSound(SoundEffect::ERROR);
        requestShopRedraw();
        return;
    }

    uint32_t received = 0;
    const MerchantSaleResult result = sellToMerchant(
        player, currentSellMerchant, instance, 1, received);
    if (result != MERCHANT_SALE_SUCCESS)
    {
        setShopStatus(result == MERCHANT_SALE_GOLD_LIMIT ?
                      "Gold limit reached." : "Unable to sell that item.");
        playSound(SoundEffect::ERROR);
        requestShopRedraw();
        return;
    }

    updateShopGoldText();
    snprintf(shopStatus, sizeof(shopStatus), "Sold %s for %lu gp.",
             item->name, static_cast<unsigned long>(received));
    buildSellMenu();
    clampSellMenuSelection();
    playSound(SoundEffect::ITEM_PICKUP);
    requestShopRedraw();
}

void reviewShopSale(uint8_t menuIndex)
{
    if (menuIndex >= sellMenu.itemCount) return;
    const uint8_t inventoryIndex = sellInventoryIndices[menuIndex];
    if (inventoryIndex >= player.inventory.itemCount) return;
    const InventorySlot& slot = player.inventory.slots[inventoryIndex];
    if (!isSellable(slot.item)) return;
    const MerchantSaleQuote quote = quoteMerchantSale(
        player, currentSellMerchant, slot.item);
    pendingSale = slot.item;
    pendingSaleIndex = inventoryIndex;
    pendingSaleQuantity = slot.quantity;
    pendingSalePrice = quote.total;
    char name[48];
    formatItemInstanceName(slot.item, name, sizeof(name), true);
    snprintf(saleBody, sizeof(saleBody),
             "%.38s\nUsual %lu + extra %lu = %lu gp each\nStack x%u: %lu gp",
             name, static_cast<unsigned long>(quote.normal),
             static_cast<unsigned long>(quote.extra),
             static_cast<unsigned long>(quote.total),
             static_cast<unsigned>(slot.quantity),
             static_cast<unsigned long>(
                 static_cast<uint64_t>(quote.total) * slot.quantity));
    saleConfirmMenu.itemCount = slot.quantity > 1 ? 3 : 2;
    if (slot.quantity == 1) {
        // The second visible row is Cancel for an individual item.
        static const MenuItem oneRows[] = {
            saleConfirmRows[0], saleConfirmRows[2]
        };
        saleConfirmMenu.items = oneRows;
    } else {
        saleConfirmMenu.items = saleConfirmRows;
    }
    pushMenu(&saleConfirmMenu);
}

void confirmShopSale(bool wholeStack)
{
    if (!menuState.isOpen || menuState.depth == 0 ||
        menuState.menuStack[menuState.depth - 1] != &saleConfirmMenu ||
        pendingSaleIndex >= player.inventory.itemCount) {
        setShopStatus("Item changed. Review the offer again.");
        cancelShopSale(); return;
    }
    const InventorySlot& slot = player.inventory.slots[pendingSaleIndex];
    const uint8_t quantity = wholeStack ? pendingSaleQuantity : 1;
    const auto quote = quoteMerchantSale(player, currentSellMerchant, pendingSale);
    if (slot.item != pendingSale || slot.quantity < quantity ||
        quote.total != pendingSalePrice) {
        setShopStatus("Item or offer changed. Review again.");
        cancelShopSale(); return;
    }
    uint32_t received = 0;
    const MerchantSaleResult result = sellToMerchant(
        player, currentSellMerchant, pendingSale, quantity, received);
    if (result == MERCHANT_SALE_SUCCESS) {
        updateShopGoldText();
        snprintf(shopStatus, sizeof(shopStatus), "Sold %u for %lu gp.",
                 static_cast<unsigned>(quantity),
                 static_cast<unsigned long>(received));
        playSound(SoundEffect::ITEM_PICKUP);
    } else {
        setShopStatus(result == MERCHANT_SALE_GOLD_LIMIT ?
                      "Gold limit reached." : "Unable to sell item.");
        playSound(SoundEffect::ERROR);
    }
    cancelShopSale();
    buildSellMenu();
    clampSellMenuSelection();
    requestShopRedraw();
}

void cancelShopSale()
{
    if (menuState.isOpen && menuState.depth > 0 &&
        menuState.menuStack[menuState.depth - 1] == &saleConfirmMenu)
        menuCancel();
    pendingSale = makeItemInstance(ITEM_NONE);
    pendingSaleIndex = MAX_INVENTORY;
    pendingSaleQuantity = 0;
    pendingSalePrice = 0;
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "context_fields.h"
PFME_CONTEXT_FIELD(shopGoldText);
PFME_CONTEXT_FIELD(shopStatus);
PFME_CONTEXT_FIELD(pendingShopPurchase);
PFME_CONTEXT_FIELD(shopLabels);
PFME_CONTEXT_FIELD(shopItemRows);
PFME_CONTEXT_FIELD(sellInventoryIndices);
PFME_CONTEXT_FIELD(currentSellMerchant);
PFME_CONTEXT_FIELD(pendingSale);
PFME_CONTEXT_FIELD(pendingSaleIndex);
PFME_CONTEXT_FIELD(pendingSaleQuantity);
PFME_CONTEXT_FIELD(pendingSalePrice);
PFME_CONTEXT_FIELD(saleBody);
PFME_CONTEXT_FIELD(saleConfirmMenu);
PFME_CONTEXT_FIELD(shopMenu);
PFME_CONTEXT_FIELD(buyMenu);
PFME_CONTEXT_FIELD(sellMenu);
#endif
