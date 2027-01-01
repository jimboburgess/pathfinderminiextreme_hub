#include "shady_fellow.h"
#include "characters/characters.h"
#include "data/game.h"
#include "input/menu.h"
#include "input/buttons.h"
#include "audio/audio.h"
#include "graphics/messagelog.h"
#include "merchant_demand.h"
#include "shop.h"
#include <cstdio>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp32-hal-psram.h>
#include <new>
#endif

ShadyResult buyShadyMasterwork(Character& buyer, ItemID id) {
    if (!isEnhanceableEquipment(id)) return ShadyResult::INVALID;
    const ItemInstance item = makeMasterworkEquipment(id);
    const uint32_t cost = getItemMarketValue(item);
    if (buyer.inventory.gold < cost) return ShadyResult::NO_GOLD;
    if (!addItem(buyer, item)) return ShadyResult::NO_ROOM;
    buyer.inventory.gold -= cost;
    return ShadyResult::SUCCESS;
}

ShadyResult upgradeShadyItem(Character& buyer, bool equipped, uint8_t index,
                             const ItemInstance& expected, const ItemInstance& proposed) {
    ItemInstance* slot = nullptr;
    if (equipped) {
        if (index >= NUM_EQUIPMENT_SLOTS) return ShadyResult::INVALID;
        slot = &buyer.equipment.equipped[index];
    } else {
        if (index >= buyer.inventory.itemCount || buyer.inventory.slots[index].quantity != 1)
            return ShadyResult::INVALID;
        slot = &buyer.inventory.slots[index].item;
    }
    if (*slot != expected) return ShadyResult::NOT_OWNED;
    if (!isMasterworkEquipment(expected)) return ShadyResult::INVALID;
    uint32_t cost = 0;
    if (!getEquipmentUpgradeCost(expected, proposed, cost) || expected == proposed || cost == 0)
        return ShadyResult::INVALID;
    if (buyer.inventory.gold < cost) return ShadyResult::NO_GOLD;
    *slot = proposed;
    buyer.inventory.gold -= cost;
    return ShadyResult::SUCCESS;
}

namespace {
constexpr uint8_t ROWS = MAX_INVENTORY + 4;
char gold[28], status[96], body[192];
#if defined(ARDUINO_ARCH_ESP32)
struct ShadyBuyCatalog {
    char labels[ITEM_COUNT][40];
    MenuItem rows[ITEM_COUNT];
    ItemID ids[ITEM_COUNT];
};
ShadyBuyCatalog* buyCatalog = nullptr;
#else
char buyLabels[ITEM_COUNT][40]; MenuItem buyRows[ITEM_COUNT]; ItemID buyIds[ITEM_COUNT];
#endif
char itemLabels[ROWS][48]; MenuItem itemRows[ROWS];
struct Selected { bool equipped; uint8_t index; ItemInstance item; } selections[ROWS];
char upgradeLabels[12][48]; MenuItem upgradeRows[12]; ItemInstance upgrades[12];
uint8_t kind = 0, chosen = 0; ItemInstance pending{};
uint32_t pendingCost = 0;
Menu root{}, buys{}, items{}, options{}, confirm{};
const MenuItem rootRows[] = {
    {"Buy Masterwork Equipment", "Browse weapons, armor and shields.", MENU_SHADY_BUY, nullptr, MENU_CLASS_ALL},
    {"Enhance Weapon", "Choose one weapon.", MENU_SHADY_WEAPON, nullptr, MENU_CLASS_ALL},
    {"Enhance Armor", "Choose one suit of armor.", MENU_SHADY_ARMOR, nullptr, MENU_CLASS_ALL},
    {"Enhance Shield", "Choose one shield.", MENU_SHADY_SHIELD, nullptr, MENU_CLASS_ALL},
    {"Sell", "Sell carried items, including requested equipment.", MENU_SHADY_SELL, nullptr, MENU_CLASS_ALL},
    {"Leave", "Return to town.", MENU_SHADY_LEAVE, nullptr, MENU_CLASS_ALL}
};
const MenuItem confirmRows[] = {
    {"Confirm", "Pay and modify this exact item.", MENU_SHADY_CONFIRM, nullptr, MENU_CLASS_ALL},
    {"Cancel", "Return without charge.", MENU_SHADY_CANCEL, nullptr, MENU_CLASS_ALL}
};
void refresh() {
    snprintf(gold, sizeof(gold), "Gold: %lu", static_cast<unsigned long>(player.inventory.gold));
    menuState.redrawType = MENU_REDRAW_FULL; needsRedraw = true;
}
void say(ShadyResult result) {
    const char* words = result == ShadyResult::SUCCESS ? "Done." :
        result == ShadyResult::NO_GOLD ? "Not enough gold." :
        result == ShadyResult::NO_ROOM ? "Inventory full." :
        result == ShadyResult::NOT_OWNED ? "Item changed. Try again." : "Invalid upgrade.";
    snprintf(status, sizeof(status), "%s", words); refresh();
    playSound(result == ShadyResult::SUCCESS ? SoundEffect::ITEM_PICKUP : SoundEffect::ERROR);
}
void returnRoot() {
    root = {"Shady Fellow", rootRows, 6, gold, status};
    refresh(); openMenu(&root);
}
bool eligible(ItemInstance item) {
    if (!isValidItemInstance(item) || !isMasterworkEquipment(item)) return false;
    const Item* data = getItem(item.itemID);
    return (kind == 0 && data->type == ITEMTYPE_WEAPON) ||
           (kind == 1 && data->type == ITEMTYPE_ARMOR) ||
           (kind == 2 && data->type == ITEMTYPE_SHIELD);
}
void addUpgrade(const ItemInstance& candidate) {
    uint32_t cost = 0;
    if (!getEquipmentUpgradeCost(selections[chosen].item, candidate, cost) || cost == 0 ||
        options.itemCount >= 12) return;
    const uint8_t i = options.itemCount++;
    upgrades[i] = candidate;
    char name[72]; formatItemInstanceName(candidate, name, sizeof(name), true);
    snprintf(upgradeLabels[i], sizeof(upgradeLabels[i]), "%.28s %lu gp", name,
             static_cast<unsigned long>(cost));
    upgradeRows[i] = {upgradeLabels[i], "Review exact cost before paying.",
                      MENU_SHADY_OPTION, nullptr, MENU_CLASS_ALL};
}
}

bool isShadyFellowRootMenu(const Menu* menu) { return menu == &root; }

void openShadyFellow() {
    const bool initialized = ensureMerchantDemands(player);
    if (initialized && !persistMerchantDemandState())
        snprintf(status, sizeof(status), "Offer could not be saved.");
    else
        snprintf(status, sizeof(status), "Quiet work. Fair prices.");
    returnRoot();
    char dialogue[128];
    formatMerchantDemandDialogue(player, MERCHANT_SHADY,
                                 static_cast<uint8_t>(random(3)),
                                 dialogue, sizeof(dialogue));
    setGameMessage(dialogue);
}
void shadyBuyMenu() {
#if defined(ARDUINO_ARCH_ESP32)
    if (!buyCatalog) {
        void* memory = ps_malloc(sizeof(ShadyBuyCatalog));
        if (!memory) {
            snprintf(status, sizeof(status), "Catalog unavailable.");
            refresh();
            return;
        }
        buyCatalog = new (memory) ShadyBuyCatalog;
    }
    auto& buyLabels = buyCatalog->labels;
    auto& buyRows = buyCatalog->rows;
    auto& buyIds = buyCatalog->ids;
#endif
    buys = {"Masterwork", buyRows, 0, gold, status};
    for (unsigned id = ITEM_CLUB; id < ITEM_COUNT; ++id) {
        const ItemID item = static_cast<ItemID>(id);
        if (!isEnhanceableEquipment(item)) continue;
        const unsigned i = buys.itemCount++;
        buyIds[i] = item;
        snprintf(buyLabels[i], sizeof(buyLabels[i]), "%.23s %lu gp", getItem(item)->name,
                 static_cast<unsigned long>(getItemMarketValue(makeMasterworkEquipment(item))));
        buyRows[i] = {buyLabels[i], "Masterwork equipment.", MENU_SHADY_BUY_ITEM, nullptr, MENU_CLASS_ALL};
    }
    refresh(); pushMenu(&buys);
}
void shadyBuy(uint8_t row) {
    if (row >= buys.itemCount) return;
#if defined(ARDUINO_ARCH_ESP32)
    if (!buyCatalog) return;
    const auto& buyIds = buyCatalog->ids;
#endif
    say(buyShadyMasterwork(player, buyIds[row]));
}
void shadySelectMenu(uint8_t type) {
    kind = type; items = {"Choose Item", itemRows, 0, gold, status};
    for (uint8_t i = 0; i < player.inventory.itemCount; ++i) {
        const auto& slot = player.inventory.slots[i];
        if (!eligible(slot.item) || slot.quantity != 1) continue;
        const uint8_t row = items.itemCount++;
        selections[row] = {false, i, slot.item};
        formatItemInstanceName(slot.item, itemLabels[row], sizeof(itemLabels[row]), true);
        itemRows[row] = {itemLabels[row], "Carried item", MENU_SHADY_ITEM, nullptr, MENU_CLASS_ALL};
    }
    for (uint8_t i = 0; i < 4; ++i) {
        const auto item = player.equipment.equipped[i];
        if (!eligible(item)) continue;
        const uint8_t row = items.itemCount++;
        selections[row] = {true, i, item};
        char name[42]; formatItemInstanceName(item, name, sizeof(name), true);
        snprintf(itemLabels[row], sizeof(itemLabels[row]), "[E] %.40s", name);
        itemRows[row] = {itemLabels[row], "Equipped item", MENU_SHADY_ITEM, nullptr, MENU_CLASS_ALL};
    }
    if (items.itemCount == 0) {
        snprintf(itemLabels[0], sizeof(itemLabels[0]), "No eligible items");
        itemRows[0] = {itemLabels[0], "", MENU_NONE, nullptr, MENU_CLASS_ALL}; items.itemCount = 1;
    }
    refresh(); pushMenu(&items);
}
void shadyChooseItem(uint8_t row) {
    if (row >= items.itemCount || itemRows[row].action == MENU_NONE) return;
    chosen = row; options = {"Choose Upgrade", upgradeRows, 0, gold, status};
    const ItemInstance old = selections[row].item;
    for (uint8_t bonus = old.enhancementBonus > 0 ? old.enhancementBonus : 1; bonus <= 5; ++bonus) {
        ItemInstance next{};
        if (tryMakeMagicEquipment(old.itemID, bonus,
            old.weaponProperties & WEAPON_MAGICAL_PROPERTY_MASK, next)) addUpgrade(next);
    }
    if (kind == 0) {
        const WeaponProperty abilities[] = {WEAPON_PROPERTY_FLAMING, WEAPON_PROPERTY_FROST,
            WEAPON_PROPERTY_SHOCK, WEAPON_PROPERTY_FLAMING_BURST,
            WEAPON_PROPERTY_ICY_BURST, WEAPON_PROPERTY_SHOCKING_BURST};
        for (WeaponProperty ability : abilities) {
            ItemInstance next = old;
            if (next.enhancementBonus == 0) next.enhancementBonus = 1;
            const uint8_t base = ability == WEAPON_PROPERTY_FLAMING_BURST ? WEAPON_PROPERTY_FLAMING :
                ability == WEAPON_PROPERTY_ICY_BURST ? WEAPON_PROPERTY_FROST :
                ability == WEAPON_PROPERTY_SHOCKING_BURST ? WEAPON_PROPERTY_SHOCK : 0;
            if (base && (next.weaponProperties & base)) next.weaponProperties &= ~base;
            next.weaponProperties &= ~WEAPON_PROPERTY_MASTERWORK;
            if (tryAddWeaponSpecialAbility(next, ability)) addUpgrade(next);
        }
    }
    if (options.itemCount == 0) {
        snprintf(upgradeLabels[0], sizeof(upgradeLabels[0]), "No upgrades available");
        upgradeRows[0] = {upgradeLabels[0], "", MENU_NONE, nullptr, MENU_CLASS_ALL}; options.itemCount = 1;
    }
    refresh(); pushMenu(&options);
}
void shadyChooseUpgrade(uint8_t row) {
    if (row >= options.itemCount || upgradeRows[row].action == MENU_NONE) return;
    pending = upgrades[row];
    uint32_t cost = 0;
    if (!getEquipmentUpgradeCost(selections[chosen].item, pending, cost)) return;
    pendingCost = cost;
    char before[72], after[72];
    formatItemInstanceName(selections[chosen].item, before, sizeof(before));
    formatItemInstanceName(pending, after, sizeof(after));
    snprintf(body, sizeof(body), "Current: %.58s\nProposed: %.58s\nUpgrade: %lu gp",
             before, after, static_cast<unsigned long>(cost));
    confirm = {"Confirm Upgrade?", confirmRows, 2, gold, status, body, 68};
    refresh(); pushMenu(&confirm);
}
void shadyConfirm(bool yes) {
    if (!yes) { returnRoot(); return; }
    const auto selected = selections[chosen];
    uint32_t quote = 0;
    if (!getEquipmentUpgradeCost(selected.item, pending, quote) || quote != pendingCost) {
        say(ShadyResult::INVALID); returnRoot(); return;
    }
    const ShadyResult result = upgradeShadyItem(player, selected.equipped, selected.index,
                                                selected.item, pending);
    returnRoot(); say(result);
}
bool cancelShadyMenu() { return false; }

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "context_fields.h"
PFME_CONTEXT_FIELD(gold); PFME_CONTEXT_FIELD(status); PFME_CONTEXT_FIELD(body);
PFME_CONTEXT_FIELD(buyLabels); PFME_CONTEXT_FIELD(buyRows); PFME_CONTEXT_FIELD(buyIds);
PFME_CONTEXT_FIELD(itemLabels); PFME_CONTEXT_FIELD(itemRows); PFME_CONTEXT_FIELD(selections);
PFME_CONTEXT_FIELD(upgradeLabels); PFME_CONTEXT_FIELD(upgradeRows); PFME_CONTEXT_FIELD(upgrades);
PFME_CONTEXT_FIELD(kind); PFME_CONTEXT_FIELD(chosen); PFME_CONTEXT_FIELD(pending);
PFME_CONTEXT_FIELD(pendingCost); PFME_CONTEXT_FIELD(root); PFME_CONTEXT_FIELD(buys);
PFME_CONTEXT_FIELD(items); PFME_CONTEXT_FIELD(options); PFME_CONTEXT_FIELD(confirm);
#endif
