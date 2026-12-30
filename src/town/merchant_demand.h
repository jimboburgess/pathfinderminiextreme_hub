#ifndef PFME_MERCHANT_DEMAND_H
#define PFME_MERCHANT_DEMAND_H

#include <stddef.h>
#include <stdint.h>
#include "characters/items.h"

struct Character;

enum MerchantKind : uint8_t {
    MERCHANT_TOWN = 0,
    MERCHANT_SHADY = 1,
    MERCHANT_COUNT = 2
};

struct MerchantDemandOffer {
    ItemID item = ITEM_NONE;
    uint8_t interval = 0;
    uint8_t progress = 0;
};

struct MerchantDemandData {
    MerchantDemandOffer offers[MERCHANT_COUNT]{};
};

static_assert(sizeof(MerchantDemandData) == 6,
              "Merchant demand must remain compact in Character saves.");

struct MerchantSaleQuote {
    uint32_t normal = 0;
    uint32_t extra = 0;
    uint32_t total = 0;
};

enum MerchantSaleResult : uint8_t {
    MERCHANT_SALE_SUCCESS,
    MERCHANT_SALE_INVALID,
    MERCHANT_SALE_NOT_OWNED,
    MERCHANT_SALE_GOLD_LIMIT
};

bool isMerchantDemandItemEligible(MerchantKind merchant, ItemID item);
bool isMerchantDemandOfferValid(MerchantKind merchant,
                                const MerchantDemandOffer& offer);
bool ensureMerchantDemands(Character& character);
void advanceMerchantDemandsAfterExpedition(Character& character);
bool persistMerchantDemandState();
uint16_t merchantDemandBonusBasisPoints(int effectiveCharisma);
MerchantSaleQuote quoteMerchantSale(const Character& character,
                                    MerchantKind merchant,
                                    const ItemInstance& instance);
MerchantSaleResult sellToMerchant(Character& character, MerchantKind merchant,
                                  const ItemInstance& instance,
                                  uint8_t quantity, uint32_t& received);
void formatMerchantDemandDialogue(const Character& character,
                                  MerchantKind merchant, uint8_t variation,
                                  char* output, size_t outputSize);

#endif
