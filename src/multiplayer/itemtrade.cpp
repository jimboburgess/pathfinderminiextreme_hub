#include "multiplayer/itemtrade.h"

ItemGiveResult giveInventoryItem(Character& sender,
                                 Character& recipient,
                                 const ItemInstance& selectedItem,
                                 uint8_t quantity)
{
    const ItemInstance item = selectedItem;
    if (!isValidItemInstance(item) || quantity == 0)
        return ItemGiveResult::INVALID_ITEM;
    if (getItemQuantity(sender, item) < quantity)
        return ItemGiveResult::NOT_OWNED;

    if (isUniqueWeapon(item.itemID))
        for (uint8_t slot = 0; slot < NUM_EQUIPMENT_SLOTS; ++slot)
            if (recipient.equipment.equipped[slot].itemID == item.itemID)
                return ItemGiveResult::INVENTORY_FULL;
    InventoryData recipientPreview = recipient.inventory;
    if (!addInventoryItem(recipientPreview, item, quantity))
        return ItemGiveResult::INVENTORY_FULL;

    const InventoryData senderBefore = sender.inventory;
    const InventoryData recipientBefore = recipient.inventory;
    if (!removeInventoryItem(sender.inventory, item, quantity) ||
        !addInventoryItem(recipient.inventory, item, quantity))
    {
        sender.inventory = senderBefore;
        recipient.inventory = recipientBefore;
        return ItemGiveResult::NOT_OWNED;
    }
    return ItemGiveResult::SUCCESS;
}

ItemGiveResult giveEquippedItem(Character& sender,
                                Character& recipient,
                                EquipmentSlot slot,
                                const ItemInstance& selectedItem)
{
    const ItemInstance item = selectedItem;
    if (slot >= NUM_EQUIPMENT_SLOTS || !isValidItemInstance(item))
        return ItemGiveResult::INVALID_ITEM;
    if (sender.equipment.equipped[slot] != item)
        return ItemGiveResult::NOT_OWNED;

    if (isUniqueWeapon(item.itemID))
        for (uint8_t recipientSlot = 0; recipientSlot < NUM_EQUIPMENT_SLOTS; ++recipientSlot)
            if (recipient.equipment.equipped[recipientSlot].itemID == item.itemID)
                return ItemGiveResult::INVENTORY_FULL;
    InventoryData recipientPreview = recipient.inventory;
    if (!addInventoryItem(recipientPreview, item, 1))
        return ItemGiveResult::INVENTORY_FULL;

    sender.equipment.equipped[slot] = makeItemInstance(ITEM_NONE);
    if (!addInventoryItem(recipient.inventory, item, 1))
    {
        sender.equipment.equipped[slot] = item;
        return ItemGiveResult::INVENTORY_FULL;
    }
    return ItemGiveResult::SUCCESS;
}
