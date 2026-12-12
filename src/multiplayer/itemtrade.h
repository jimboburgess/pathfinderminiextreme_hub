#ifndef PATHFINDERMINIEXTREME_025_ITEMTRADE_H
#define PATHFINDERMINIEXTREME_025_ITEMTRADE_H

#include <stdint.h>

#include "characters/characters.h"
#include "multiplayer/multiplayer_types.h"

enum class ItemGiveResult : uint8_t
{
    SUCCESS,
    INVALID_ITEM,
    NOT_OWNED,
    INVENTORY_FULL
};

ItemGiveResult giveInventoryItem(Character& sender,
                                 Character& recipient,
                                 const ItemInstance& item,
                                 uint8_t quantity);

ItemGiveResult giveEquippedItem(Character& sender,
                                Character& recipient,
                                EquipmentSlot slot,
                                const ItemInstance& item);

#endif
