#include "merchant_demand.h"

#include <Arduino.h>
#include <cstdio>
#include "characters/characters.h"
#include "shop.h"
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "character_saves.h"
#include "native_rooms.h"
#endif

namespace {
bool inList(ItemID item, const ItemID* list, size_t count) {
    for (size_t i = 0; i < count; ++i)
        if (list[i] == item) return true;
    return false;
}

// These are existing shop stock or dungeon loot, never quest or debug items.
const ItemID tradeGoods[] = {
    ITEM_SILVER_RING, ITEM_GOLD_RING, ITEM_PEARL, ITEM_RUBY, ITEM_GOLDEN_IDOL
};
const ItemID lootScrolls[] = {
    ITEM_SCROLL_MAGIC_MISSILE, ITEM_SCROLL_CURE_LIGHT_WOUNDS
};

bool soldInTown(ItemID id) {
    for (uint8_t i = 0; i < townShop.stockCount; ++i)
        if (townShop.stock[i].itemID == id) return true;
    return false;
}

bool baseSellable(ItemID id) {
    const Item* item = getItem(id);
    return item && item->type != ITEMTYPE_NONE &&
           item->type != ITEMTYPE_QUEST &&
           getItemMarketValue(makeItemInstance(id)) / 2 > 0;
}

bool ordinaryGear(const Item* item) {
    return item && item->type == ITEMTYPE_ADVENTURING_GEAR &&
           item->rarity <= RARITY_UNCOMMON;
}

uint16_t selectionWeight(MerchantKind merchant, ItemID id) {
    if (!isMerchantDemandItemEligible(merchant, id)) return 0;
    if (merchant == MERCHANT_SHADY) return 1;
    const Item* item = getItem(id);
    if (ordinaryGear(item)) return 50;
    if (item->type == ITEMTYPE_TRADE_GOOD) return 35;
    if (inList(id, tradeGoods, sizeof(tradeGoods) / sizeof(tradeGoods[0])))
        return 10;
    return 1;
}

ItemID selectItem(MerchantKind merchant, ItemID previous) {
    uint32_t total = 0;
    for (unsigned raw = ITEM_NONE + 1; raw < ITEM_COUNT; ++raw) {
        const ItemID id = static_cast<ItemID>(raw);
        if (id != previous) total += selectionWeight(merchant, id);
    }
    if (total == 0) return previous;
    uint32_t roll = static_cast<uint32_t>(random(static_cast<long>(total)));
    for (unsigned raw = ITEM_NONE + 1; raw < ITEM_COUNT; ++raw) {
        const ItemID id = static_cast<ItemID>(raw);
        if (id == previous) continue;
        const uint16_t weight = selectionWeight(merchant, id);
        if (roll < weight) return id;
        roll -= weight;
    }
    return previous;
}

void rotate(MerchantKind merchant, MerchantDemandOffer& offer) {
    offer.item = selectItem(merchant, offer.item);
    offer.interval = static_cast<uint8_t>(1 + random(3));
    offer.progress = 0;
}
}

bool isMerchantDemandItemEligible(MerchantKind merchant, ItemID id) {
    if (merchant >= MERCHANT_COUNT || !baseSellable(id) ||
        isUniqueWeapon(id)) return false;
    const Item* item = getItem(id);
    if (merchant == MERCHANT_SHADY)
        return (item->type == ITEMTYPE_WEAPON && isManufacturedWeapon(id)) ||
               (item->type == ITEMTYPE_ARMOR && isEnhanceableEquipment(id));
    return (ordinaryGear(item) && soldInTown(id)) ||
           (item->type == ITEMTYPE_TRADE_GOOD && soldInTown(id)) ||
           inList(id, tradeGoods, sizeof(tradeGoods) / sizeof(tradeGoods[0])) ||
           inList(id, lootScrolls, sizeof(lootScrolls) / sizeof(lootScrolls[0])) ||
           soldInTown(id) || isEnhanceableEquipment(id);
}

bool isMerchantDemandOfferValid(MerchantKind merchant,
                                const MerchantDemandOffer& offer) {
    return offer.interval >= 1 && offer.interval <= 3 &&
           offer.progress < offer.interval &&
           isMerchantDemandItemEligible(merchant, offer.item);
}

bool ensureMerchantDemands(Character& character) {
    bool changed = false;
    for (uint8_t raw = 0; raw < MERCHANT_COUNT; ++raw) {
        const auto merchant = static_cast<MerchantKind>(raw);
        auto& offer = character.merchantDemand.offers[raw];
        if (!isMerchantDemandOfferValid(merchant, offer)) {
            rotate(merchant, offer);
            changed = true;
        }
    }
    return changed;
}

void advanceMerchantDemandsAfterExpedition(Character& character) {
    ensureMerchantDemands(character);
    for (uint8_t raw = 0; raw < MERCHANT_COUNT; ++raw) {
        auto& offer = character.merchantDemand.offers[raw];
        if (++offer.progress >= offer.interval)
            rotate(static_cast<MerchantKind>(raw), offer);
    }
}

bool persistMerchantDemandState() {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::accountCharactersEnabled())
        return pfme::runtime::flushAccountCharacter(
            pfme::runtime::selectedController());
#endif
    return true;
}

uint16_t merchantDemandBonusBasisPoints(int charisma) {
    if (charisma <= 10) return 500;
    if (charisma >= 30) return 10000;
    if (charisma <= 20) return static_cast<uint16_t>(500 + (charisma - 10) * 450);
    return static_cast<uint16_t>(5000 + (charisma - 20) * 500);
}

MerchantSaleQuote quoteMerchantSale(const Character& character,
                                    MerchantKind merchant,
                                    const ItemInstance& instance) {
    MerchantSaleQuote quote{};
    if (!isValidItemInstance(instance) || !baseSellable(instance.itemID)) return quote;
    const uint32_t market = getItemMarketValue(instance);
    quote.normal = market / 2;
    quote.total = quote.normal;
    if (merchant < MERCHANT_COUNT &&
        isMerchantDemandOfferValid(merchant, character.merchantDemand.offers[merchant]) &&
        character.merchantDemand.offers[merchant].item == instance.itemID) {
        const uint64_t numerator = static_cast<uint64_t>(quote.normal) *
            merchantDemandBonusBasisPoints(getEffectiveAbilityScore(character, ABILITY_CHARISMA));
        quote.extra = static_cast<uint32_t>((numerator + 5000) / 10000);
        // Even at 30 CHA the offer never exceeds the item's retail value.
        if (quote.extra > market - quote.normal) quote.extra = market - quote.normal;
        quote.total += quote.extra;
    }
    return quote;
}

MerchantSaleResult sellToMerchant(Character& character, MerchantKind merchant,
                                  const ItemInstance& instance,
                                  uint8_t quantity, uint32_t& received) {
    received = 0;
    if (merchant >= MERCHANT_COUNT || quantity == 0 ||
        !isValidItemInstance(instance) || !baseSellable(instance.itemID))
        return MERCHANT_SALE_INVALID;
    if (getItemQuantity(character, instance) < quantity)
        return MERCHANT_SALE_NOT_OWNED;
    const MerchantSaleQuote quote = quoteMerchantSale(character, merchant, instance);
    const uint64_t amount = static_cast<uint64_t>(quote.total) * quantity;
    if (amount > UINT32_MAX - character.inventory.gold)
        return MERCHANT_SALE_GOLD_LIMIT;
    if (!removeItem(character, instance, quantity)) return MERCHANT_SALE_NOT_OWNED;
    received = static_cast<uint32_t>(amount);
    character.inventory.gold += received;
    return MERCHANT_SALE_SUCCESS;
}

void formatMerchantDemandDialogue(const Character& character,
                                  MerchantKind merchant, uint8_t variation,
                                  char* output, size_t outputSize) {
    if (!output || outputSize == 0) return;
    output[0] = '\0';
    if (merchant >= MERCHANT_COUNT) return;
    const auto& offer = character.merchantDemand.offers[merchant];
    if (!isMerchantDemandOfferValid(merchant, offer)) return;
    const Item* item = getItem(offer.item);
    const auto quote = quoteMerchantSale(character, merchant,
                                         makeItemInstance(offer.item));
    const unsigned long extra = static_cast<unsigned long>(quote.extra);
    if (merchant == MERCHANT_SHADY) {
        switch (variation % 3) {
            case 0: std::snprintf(output, outputSize,
                "Need %s. Extra %lu gp each. Don't ask why.", item->name, extra); break;
            case 1: std::snprintf(output, outputSize,
                "Private buyer wants %s. +%lu gp each. You saw nothing.", item->name, extra); break;
            default: std::snprintf(output, outputSize,
                "The less you know about my %s buyer, the better. +%lu gp each.",
                item->name, extra); break;
        }
    } else {
        switch (variation % 3) {
            case 0: std::snprintf(output, outputSize,
                "I'm low on %s. I'll pay %lu gp extra per unit.", item->name, extra); break;
            case 1: std::snprintf(output, outputSize,
                "Big order for %s soon. I'll pay %lu gp more than usual.",
                item->name, extra); break;
            default: std::snprintf(output, outputSize,
                "Got any %s? I'll add %lu gp to my usual price.",
                item->name, extra); break;
        }
    }
}
