#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "native_rooms.h"
#include "native_party.h"
#endif
#include "inventorymenu.h"
#include "dungeon/terraingear.h"

#include <cstdio>
#include <cstring>

#include "audio/audio.h"
#include "characters/characters.h"
#include "characters/items.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "map/activemap.h"
#include "map/worlditems.h"
#include "dungeon/combat.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/loot.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "input/buttons.h"
#include "input/menu.h"
#include "multiplayer/multiplayer_activity.h"

namespace
{
constexpr uint8_t INVENTORY_VISIBLE_ROWS = 8;
constexpr uint8_t EQUIPMENT_ENTRY_COUNT = 4;
const EquipmentSlot inventoryEquipmentSlots[EQUIPMENT_ENTRY_COUNT] =
{
    SLOT_MELEE_WEAPON, SLOT_RANGED_WEAPON, SLOT_ARMOR, SLOT_SHIELD
};
constexpr int INVENTORY_LIST_Y =
    MENU_Y + MENU_HEADER_HEIGHT + 2;
constexpr int INVENTORY_DESCRIPTION_Y =
    MENU_Y + MENU_HEIGHT - MENU_FOOTER_HEIGHT - MENU_DESCRIPTION_HEIGHT;

enum InventoryMenuMode : uint8_t
{
    INVENTORY_MENU_PLAYER,
    INVENTORY_MENU_LOOT
};

struct InventoryMenuState
{
    bool open = false;
    InventoryMenuMode mode = INVENTORY_MENU_PLAYER;
    Character* character = nullptr;
    Entity* corpse = nullptr;
    uint8_t cursorIndex = 0;
    uint8_t firstVisibleIndex = 0;
    char status[60] = "";
    bool choosingScrollAction = false;
    ItemInstance scrollItem = { ITEM_NONE, 0, WEAPON_PROPERTY_NONE };
    uint8_t scrollAction = 0;
    bool choosingItemAction = false;
    bool choosingPotionEnergy = false;
    ItemInstance potionEnergyItem = { ITEM_NONE, 0, WEAPON_PROPERTY_NONE };
    uint8_t potionEnergyIndex = 0;
};

InventoryMenuState inventoryMenu;

Character* getActivePlayerCharacter()
{
    Entity* playerEntity = getActiveMapPlayer();

    return playerEntity != nullptr ? &playerEntity->character : &player;
}

bool isValidLootCorpse(const Entity* corpse)
{
    return corpse != nullptr && corpse->active &&
           ((corpse->type == ENTITY_MONSTER &&
             (corpse->character.state == STATE_DEAD ||
              corpse->character.state == STATE_TURNED)) ||
            corpse->type == ENTITY_CHEST) &&
           corpse->loot.generated;
}

uint8_t getInventoryEntryCount()
{
    if (!inventoryMenu.open)
        return 0;

    if (inventoryMenu.mode == INVENTORY_MENU_PLAYER)
    {
        return inventoryMenu.character != nullptr
            ? EQUIPMENT_ENTRY_COUNT +
              inventoryMenu.character->inventory.itemCount
            : 0;
    }

    if (!isValidLootCorpse(inventoryMenu.corpse) ||
        inventoryMenu.corpse->loot.itemCount == 0)
    {
        return 0;
    }

    // The final dynamic row is a single Take All command.
    return inventoryMenu.corpse->loot.itemCount + 1;
}

bool isTakeAllSelected()
{
    return inventoryMenu.mode == INVENTORY_MENU_LOOT &&
           isValidLootCorpse(inventoryMenu.corpse) &&
           inventoryMenu.cursorIndex == inventoryMenu.corpse->loot.itemCount;
}

bool isEquipmentSelected()
{
    return inventoryMenu.mode == INVENTORY_MENU_PLAYER &&
           inventoryMenu.cursorIndex < EQUIPMENT_ENTRY_COUNT;
}

EquipmentSlot getSelectedEquipmentSlot()
{
    return isEquipmentSelected()
        ? inventoryEquipmentSlots[inventoryMenu.cursorIndex]
        : NUM_EQUIPMENT_SLOTS;
}

const ItemInstance* getSelectedEquippedItem()
{
    if (inventoryMenu.character == nullptr || !isEquipmentSelected())
        return nullptr;
    const ItemInstance& item = inventoryMenu.character->equipment.equipped[
        getSelectedEquipmentSlot()];
    return item.itemID != ITEM_NONE ? &item : nullptr;
}

const InventorySlot* getSelectedSlot()
{
    if (!inventoryMenu.open)
        return nullptr;

    if (inventoryMenu.mode == INVENTORY_MENU_PLAYER)
    {
        if (inventoryMenu.character == nullptr ||
            inventoryMenu.cursorIndex < EQUIPMENT_ENTRY_COUNT ||
            inventoryMenu.cursorIndex - EQUIPMENT_ENTRY_COUNT >=
                inventoryMenu.character->inventory.itemCount)
        {
            return nullptr;
        }

        return &inventoryMenu.character->inventory.slots[
            inventoryMenu.cursorIndex - EQUIPMENT_ENTRY_COUNT];
    }

    if (!isValidLootCorpse(inventoryMenu.corpse) || isTakeAllSelected() ||
        inventoryMenu.cursorIndex >= inventoryMenu.corpse->loot.itemCount)
    {
        return nullptr;
    }

    return &inventoryMenu.corpse->loot.slots[inventoryMenu.cursorIndex];
}

void clampInventorySelection()
{
    uint8_t entryCount = getInventoryEntryCount();

    if (entryCount == 0)
    {
        inventoryMenu.cursorIndex = 0;
        inventoryMenu.firstVisibleIndex = 0;
        return;
    }

    if (inventoryMenu.cursorIndex >= entryCount)
        inventoryMenu.cursorIndex = entryCount - 1;

    if (inventoryMenu.firstVisibleIndex > inventoryMenu.cursorIndex)
        inventoryMenu.firstVisibleIndex = inventoryMenu.cursorIndex;

    if (inventoryMenu.cursorIndex >=
        inventoryMenu.firstVisibleIndex + INVENTORY_VISIBLE_ROWS)
    {
        inventoryMenu.firstVisibleIndex =
            inventoryMenu.cursorIndex - INVENTORY_VISIBLE_ROWS + 1;
    }
}

void setInventoryStatus(const char* message, bool shared = false)
{
    strncpy(inventoryMenu.status, message,
            sizeof(inventoryMenu.status) - 1);
    inventoryMenu.status[sizeof(inventoryMenu.status) - 1] = '\0';

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (shared && pfme::runtime::nativeRoomsActive())
        pfme::runtime::broadcastNativeItemUseMessage(message);
    else
#endif
    if (shared) setSharedGameMessage(message);
    else setGameMessage(message);
    needsRedraw = true;
}

void clearInventoryStatus()
{
    inventoryMenu.status[0] = '\0';
}

enum ItemMenuAction : uint8_t
{
    ITEM_MENU_USE,
    ITEM_MENU_EQUIP,
    ITEM_MENU_UNEQUIP,
    ITEM_MENU_GIVE,
    ITEM_MENU_THROW,
    ITEM_MENU_DROP,
    ITEM_MENU_CANCEL
};

bool canGiveSelectedItem()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    return pfme::runtime::canGiveNativeItem();
#else
    return false;
#endif
}

bool isSelectedInventoryItemEquippable()
{
    const InventorySlot* slot = getSelectedSlot();
    return slot != nullptr && canEquip(slot->item.itemID) &&
           isSupportedEquipmentSlot(getEquipmentSlot(slot->item.itemID));
}

uint8_t getItemActionCount()
{
    if (isEquipmentSelected())
    {
        uint8_t count = 1;
        if (getSelectedEquippedItem() != nullptr) count++;
        if (getSelectedEquippedItem() != nullptr && canGiveSelectedItem()) count++;
        return count;
    }
    const InventorySlot* slot = getSelectedSlot();
    if (slot == nullptr) return 0;
    uint8_t count = 2;
    if (isSelectedInventoryItemEquippable()) count++;
    if (canGiveSelectedItem()) count++;
    if (slot->item.itemID == ITEM_POTION_CURE_LIGHT_WOUNDS &&
        (gameState == GAME_DUNGEON || gameState == GAME_FOREST) &&
        !isMultiplayerExplorationActive())
        count++;
    if ((gameState == GAME_DUNGEON || gameState == GAME_FOREST) &&
        !isMultiplayerExplorationActive())
        count++;
    return count;
}

ItemMenuAction getItemAction(uint8_t index)
{
    if (isEquipmentSelected())
    {
        if (getSelectedEquippedItem() != nullptr)
        {
            if (index == 0) return ITEM_MENU_UNEQUIP;
            index--;
            if (canGiveSelectedItem())
            {
                if (index == 0) return ITEM_MENU_GIVE;
                index--;
            }
        }
        return ITEM_MENU_CANCEL;
    }
    const InventorySlot* slot = getSelectedSlot();
    if (index == 0) return ITEM_MENU_USE;
    index--;
    if (isSelectedInventoryItemEquippable())
    {
        if (index == 0) return ITEM_MENU_EQUIP;
        index--;
    }
    if (canGiveSelectedItem())
    {
        if (index == 0) return ITEM_MENU_GIVE;
        index--;
    }
    if (slot != nullptr &&
        slot->item.itemID == ITEM_POTION_CURE_LIGHT_WOUNDS &&
        (gameState == GAME_DUNGEON || gameState == GAME_FOREST) &&
        !isMultiplayerExplorationActive())
    {
        if (index == 0) return ITEM_MENU_THROW;
        index--;
    }
    if ((gameState == GAME_DUNGEON || gameState == GAME_FOREST) &&
        !isMultiplayerExplorationActive())
    {
        if (index == 0) return ITEM_MENU_DROP;
        index--;
    }
    return ITEM_MENU_CANCEL;
}

const char* getItemActionName(ItemMenuAction action)
{
    switch (action)
    {
        case ITEM_MENU_USE: return "Use";
        case ITEM_MENU_EQUIP: return "Equip";
        case ITEM_MENU_UNEQUIP: return "Unequip";
        case ITEM_MENU_GIVE: return "Give Item";
        case ITEM_MENU_THROW: return "Throw";
        case ITEM_MENU_DROP: return "Drop";
        default: return "Cancel";
    }
}

void publishItemMessage(const char* message)
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive() &&
        pfme::runtime::socialPartiesEnabled())
    {
        pfme::runtime::nativePartyMessage(message);
        return;
    }
#endif
    setGameMessage(message);
}

void moveInventorySelection(bool forward)
{
    uint8_t entryCount = getInventoryEntryCount();

    if (entryCount == 0)
        return;

    if (forward)
    {
        if (inventoryMenu.cursorIndex + 1 < entryCount)
            inventoryMenu.cursorIndex++;
    }
    else if (inventoryMenu.cursorIndex > 0)
    {
        inventoryMenu.cursorIndex--;
    }

    clearInventoryStatus();
    clampInventorySelection();
    needsRedraw = true;
}

bool canUseCombatItem(const Character& character)
{
    if (!combat.active)
        return true;

    Entity* combatant = getCurrentCombatant();

    return combatant != nullptr && combatant->type == ENTITY_PLAYER &&
           &combatant->character == &character && combat.waitingForPlayer &&
           !combatant->turn.standardActionUsed &&
           canCharacterAct(character);
}

bool useSelectedPotion(Character& character, const ItemInstance& potion,
                       DamageType energyType = DAMAGE_FIRE)
{
    if (!canUseCombatItem(character))
    {
        setInventoryStatus("Cannot use an item now.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    PotionUseOutcome outcome;
    const PotionUseResult result = usePotion(character, potion, outcome,
                                            energyType);
    if (result != POTION_USE_SUCCESS)
    {
        const char* message = result == POTION_USE_ANTIMAGIC
            ? "Antimagic suppresses potions."
            : result == POTION_USE_NO_EFFECT
                ? potion.itemID == ITEM_ANTIDOTE
                    ? "You are not poisoned."
                    : potion.itemID == ITEM_POTION_REMOVE_FEAR
                        ? "You are not frightened."
                        : potion.itemID == ITEM_MANA_POTION
                            ? "No mana to restore."
                            : "Potion has no effect now."
                : result == POTION_USE_CONDITION_LIMIT
                    ? "Too many active effects."
                    : "Potion is no longer available.";
        setInventoryStatus(message);
        playSound(SoundEffect::ERROR);
        return false;
    }

    char message[60];
    if (outcome.hpRestored > 0)
        snprintf(message, sizeof(message), "Potion healed %d HP.",
                 outcome.hpRestored);
    else if (outcome.mpRestored > 0)
        snprintf(message, sizeof(message), "Restored %d MP.",
                 outcome.mpRestored);
    else if (potion.itemID == ITEM_ANTIDOTE)
        snprintf(message, sizeof(message), "Poison cured.");
    else if (potion.itemID == ITEM_POTION_REMOVE_FEAR)
        snprintf(message, sizeof(message), "Fear lifted.");
    else if (potion.itemID == ITEM_POTION_RESIST_ENERGY)
        snprintf(message, sizeof(message), "Resist %s 10 for %d rounds.",
                 energyType == DAMAGE_COLD ? "cold" :
                 energyType == DAMAGE_ACID ? "acid" :
                 energyType == DAMAGE_ELECTRIC ? "electric" :
                 energyType == DAMAGE_SONIC ? "sonic" : "fire",
                 outcome.durationRounds);
    else
        snprintf(message, sizeof(message), "%s: %d rounds.",
                 getItem(potion.itemID)->name, outcome.durationRounds);

    Entity* playerEntity = getActiveMapPlayer();
    if (playerEntity != nullptr)
    {
        markEntityFootprintDirty(*playerEntity);
        playAbilityImpactFlash(outcome.hpRestored > 0 ? IMPACT_HEAL :
                               IMPACT_BUFF, DAMAGE_NONE,
                               playerEntity->x, playerEntity->y);
    }
    playSound(SoundEffect::POTION);
    setInventoryStatus(message, true);
    if (combat.active)
    {
        Entity* combatant = getCurrentCombatant();
        combatant->turn.standardActionUsed = true;
        checkEndPlayerTurn();
        if (combat.active && !isPlayerTurn())
            combat.nextMonsterStep = millis() + COMBAT_MESSAGE_PAUSE_MS;
    }
    return true;
}

bool useSelectedRation(Character& character)
{
    if (combat.active)
    {
        setInventoryStatus("Cannot eat during combat.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    RationRecoveryResult result;
    const RationUseResult useResult = useRation(character, result);

    if (useResult != RATION_USE_SUCCESS)
    {
        switch (useResult)
        {
            case RATION_USE_RESOURCES_FULL:
                setInventoryStatus("You don't need to eat yet.");
                break;

            case RATION_USE_NOT_AVAILABLE:
            case RATION_USE_INVENTORY_ERROR:
            default:
                setInventoryStatus("Rations are no longer available.");
                break;
        }

        playSound(SoundEffect::ERROR);
        return false;
    }

    char message[48];
    if (result.hpRestored > 0 && result.mpRestored > 0)
    {
        snprintf(message, sizeof(message), "Recovered %d HP, %d MP.",
                 result.hpRestored, result.mpRestored);
    }
    else if (result.hpRestored > 0)
    {
        snprintf(message, sizeof(message), "Recovered %d HP.",
                 result.hpRestored);
    }
    else
    {
        snprintf(message, sizeof(message), "Recovered %d MP.",
                 result.mpRestored);
    }

    playSound(SoundEffect::POTION);
    setInventoryStatus(message);
    return true;
}

bool canCastScroll(const Character& character, const Scroll& scroll)
{
    const Ability* ability = getAbility(scroll.taughtAbility);
    return ability != nullptr &&
           ((character.characterClass == CLASS_WIZARD && ability->type == ABILITY_ARCANE) ||
            (character.characterClass == CLASS_CLERIC && ability->type == ABILITY_DIVINE));
}

void beginScrollAction(const ItemInstance& item)
{
    const Scroll* scroll = getScroll(item.itemID);
    if (inventoryMenu.character == nullptr || scroll == nullptr ||
        !canCastScroll(*inventoryMenu.character, *scroll))
    {
        setInventoryStatus("Cannot cast that scroll.");
        playSound(SoundEffect::ERROR);
        return;
    }

    if (isCharacterInBeholderAntimagic(*inventoryMenu.character)) {
        setInventoryStatus("Antimagic suppresses scrolls.");
        playSound(SoundEffect::ERROR);
        return;
    }

    inventoryMenu.choosingScrollAction = true;
    inventoryMenu.scrollItem = item;
    inventoryMenu.scrollAction = 0;
    needsRedraw = true;
}

void confirmScrollAction()
{
    const Scroll* scroll = getScroll(inventoryMenu.scrollItem.itemID);
    Character* character = inventoryMenu.character;
    if (scroll == nullptr || character == nullptr)
        return;

    const Ability* ability = getAbility(scroll->taughtAbility);
    const bool canLearn = character->characterClass == CLASS_WIZARD &&
                          ability != nullptr && ability->type == ABILITY_ARCANE &&
                          !knowsAbility(*character, scroll->taughtAbility);
    if (inventoryMenu.scrollAction == 1 && canLearn)
    {
        ScrollLearnResult result = useSpellScroll(*character, inventoryMenu.scrollItem);
        if (result == SCROLL_LEARN_SUCCESS)
        {
            char message[64];
            snprintf(message, sizeof(message), "Studying %s.", ability->name);
            setInventoryStatus(message);
            inventoryMenu.choosingScrollAction = false;
            return;
        }
        setInventoryStatus(character->magic.learning.active ? "Already studying a spell." : "Cannot study that spell.");
        playSound(SoundEffect::ERROR);
        return;
    }

    const ItemInstance scrollItem = inventoryMenu.scrollItem;
    inventoryMenu.choosingScrollAction = false;
    inventoryMenu.choosingItemAction = false;
    inventoryMenu.scrollAction = 0;
    closeInventoryMenu();
    beginPlayerScrollAbility(scroll->taughtAbility, scrollItem);
}

void useSelectedPlayerItem()
{
    if (inventoryMenu.character == nullptr)
    {
        closeInventoryMenu();
        return;
    }

    const InventorySlot* slot = getSelectedSlot();

    if (slot == nullptr)
    {
        setInventoryStatus("No item selected.");
        return;
    }

    const Item* item = getItem(slot->item.itemID);

    TerrainGearAction terrainAction;
    if (gameState == GAME_DUNGEON && getItemTerrainAction(slot->item.itemID, terrainAction)) {
        closeInventoryMenu();
        useFacingTerrainGear(terrainAction);
        return;
    }
    if (item != nullptr && item->type == ITEMTYPE_POTION)
    {
        const ItemInstance potion = slot->item;
        if (potion.itemID == ITEM_POTION_RESIST_ENERGY)
        {
            inventoryMenu.choosingPotionEnergy = true;
            inventoryMenu.potionEnergyItem = potion;
            inventoryMenu.potionEnergyIndex = 0;
            needsRedraw = true;
            return;
        }
        if (useSelectedPotion(*inventoryMenu.character, potion))
            closeInventoryMenu();
        return;
    }

    if (slot->item.itemID == ITEM_RATIONS)
    {
        if (useSelectedRation(*inventoryMenu.character))
            closeInventoryMenu();

        return;
    }

    if (item != nullptr && item->type == ITEMTYPE_SCROLL)
    {
        beginScrollAction(slot->item);
        return;
    }

    setInventoryStatus("That item cannot be used.");

    playSound(SoundEffect::ERROR);
}

void dropSelectedPlayerItem()
{
    const InventorySlot* slot = getSelectedSlot();
    Entity* actor = getActiveMapPlayer();
    if (slot == nullptr || actor == nullptr)
    {
        setInventoryStatus("Cannot drop an item here.");
        playSound(SoundEffect::ERROR);
        return;
    }

    const ItemInstance item = slot->item;
    char itemName[48];
    formatItemInstanceName(item, itemName, sizeof(itemName));
    Entity* drop = nullptr;
    const WorldItemResult result = dropWorldItem(*actor, item, &drop);
    if (result != WorldItemResult::SUCCESS)
    {
        if (result == WorldItemResult::NO_DROP_SPACE)
            setInventoryStatus("No clear square for the item.");
        else if (result == WorldItemResult::WORLD_FULL)
            setInventoryStatus("Too many items are in this area.");
        else if (result == WorldItemResult::NOT_ACTING ||
                 result == WorldItemResult::ACTION_SPENT)
            setInventoryStatus("Cannot drop an item now.");
        else
            setInventoryStatus("Item is no longer available.");
        playSound(SoundEffect::ERROR);
        return;
    }

    if (drop != nullptr) markTileDirty(drop->x, drop->y);
    char message[96];
    snprintf(message, sizeof(message), "%s drops %s.",
             getCharacterName(actor->character), itemName);
    closeInventoryMenu();
    publishItemMessage(message);
    playSound(SoundEffect::ITEM_PICKUP);
    if (combat.active) checkEndPlayerTurn();
}

bool canChangeSelectedEquipment(Entity*& combatPlayer)
{
    combatPlayer = nullptr;
    if (!combat.active) return true;
    if (getSelectedEquipmentSlot() == SLOT_ARMOR ||
        (!isEquipmentSelected() && getSelectedSlot() != nullptr &&
         getEquipmentSlot(getSelectedSlot()->item.itemID) == SLOT_ARMOR))
    {
        setInventoryStatus("Cannot change armor during combat.");
        return false;
    }
    Entity* entity = getCurrentCombatant();
    if (!isPlayerTurn() || !combat.waitingForPlayer || entity == nullptr ||
        entity->type != ENTITY_PLAYER || inventoryMenu.character == nullptr ||
        &entity->character != inventoryMenu.character ||
        !canCharacterAct(entity->character) || entity->turn.standardActionUsed)
    {
        setInventoryStatus("No standard action available.");
        return false;
    }
    combatPlayer = entity;
    return true;
}

void finishEquipmentChange(Entity* combatPlayer)
{
    setInventoryStatus("Equipment changed.");
    if (combatPlayer != nullptr)
    {
        combatPlayer->turn.standardActionUsed = true;
        combat.waitingForPlayer = true;
        checkEndPlayerTurn();
    }
    clampInventorySelection();
}

void equipSelectedPlayerItem()
{
    const InventorySlot* slot = getSelectedSlot();
    if (slot == nullptr || inventoryMenu.character == nullptr) return;
    Entity* combatPlayer = nullptr;
    if (!canChangeSelectedEquipment(combatPlayer)) return;
    const ItemInstance selected = slot->item;
    const EquipResult result = equipItemWithResult(
        *inventoryMenu.character, selected);
    if (result == EQUIP_SUCCESS)
    {
        finishEquipmentChange(combatPlayer);
        return;
    }
    if (result == EQUIP_TWO_HANDED_CONFLICT)
        setInventoryStatus(getEquipmentSlot(selected.itemID) == SLOT_SHIELD
            ? "Cannot use with two-handed weapon."
            : "Cannot use with shield.");
    else
        setInventoryStatus("Equipment change failed.");
    playSound(SoundEffect::ERROR);
}

void unequipSelectedPlayerItem()
{
    if (inventoryMenu.character == nullptr ||
        getSelectedEquippedItem() == nullptr) return;
    Entity* combatPlayer = nullptr;
    if (!canChangeSelectedEquipment(combatPlayer)) return;
    if (!unequipItem(*inventoryMenu.character, getSelectedEquipmentSlot()))
    {
        setInventoryStatus("Inventory is full.");
        playSound(SoundEffect::ERROR);
        return;
    }
    finishEquipmentChange(combatPlayer);
}

void giveSelectedPlayerItem()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    ItemInstance item = makeItemInstance(ITEM_NONE);
    uint8_t quantity = 1;
    EquipmentSlot equipmentSlot = NUM_EQUIPMENT_SLOTS;
    if (const ItemInstance* equipped = getSelectedEquippedItem())
    {
        item = *equipped;
        equipmentSlot = getSelectedEquipmentSlot();
    }
    else if (const InventorySlot* slot = getSelectedSlot())
    {
        item = slot->item;
        quantity = slot->quantity;
    }
    if (!isValidItemInstance(item)) return;
    closeInventoryMenu();
    pfme::runtime::openNativeGiveItemMenu(item, quantity, equipmentSlot);
#endif
}

void confirmItemAction()
{
    const ItemMenuAction action = getItemAction(inventoryMenu.scrollAction);
    inventoryMenu.choosingItemAction = false;
    inventoryMenu.scrollAction = 0;
    switch (action)
    {
        case ITEM_MENU_USE:
            useSelectedPlayerItem();
            break;
        case ITEM_MENU_EQUIP:
            equipSelectedPlayerItem();
            break;
        case ITEM_MENU_UNEQUIP:
            unequipSelectedPlayerItem();
            break;
        case ITEM_MENU_GIVE:
            giveSelectedPlayerItem();
            break;
        case ITEM_MENU_THROW:
            closeInventoryMenu();
            beginThrownHealingPotion();
            break;
        case ITEM_MENU_DROP:
            dropSelectedPlayerItem();
            break;
        case ITEM_MENU_CANCEL:
            needsRedraw = true;
            break;
    }
}

void beginItemAction()
{
    if (getSelectedSlot() == nullptr && !isEquipmentSelected())
    {
        setInventoryStatus("No item selected.");
        return;
    }
    inventoryMenu.choosingItemAction = true;
    inventoryMenu.scrollAction = 0;
    needsRedraw = true;
}

void takeSelectedCorpseLoot()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && combat.active && !isPlayerTurn()) {
        setInventoryStatus("Wait for your turn.");return;
    }
#endif
    Entity* corpse = inventoryMenu.corpse;

    if (!isValidLootCorpse(corpse) || inventoryMenu.character == nullptr)
    {
        closeInventoryMenu();
        return;
    }

    if (isTakeAllSelected())
    {
        uint16_t taken = takeAllCorpseLoot(*corpse, *inventoryMenu.character);

        if (taken == 0)
        {
            setInventoryStatus("Inventory full.");
            playSound(SoundEffect::ERROR);
            return;
        }

        char message[64];

        if (corpse->active)
        {
            snprintf(message, sizeof(message),
                     "Took %u item(s); pack full.",
                     static_cast<unsigned>(taken));
        }
        else
        {
            snprintf(message, sizeof(message), "Took %u item(s).",
                     static_cast<unsigned>(taken));
        }

        playSound(SoundEffect::ITEM_PICKUP);
        setInventoryStatus(message);

        if (!corpse->active)
        {
            closeInventoryMenu();
            return;
        }

        clampInventorySelection();
        needsRedraw = true;
        return;
    }

    const InventorySlot* slot = getSelectedSlot();

    if (slot == nullptr)
    {
        closeInventoryMenu();
        return;
    }

    char itemName[48];
    formatItemInstanceName(slot->item, itemName, sizeof(itemName));

    if (!takeCorpseLootItem(*corpse, inventoryMenu.cursorIndex,
                             *inventoryMenu.character))
    {
        setInventoryStatus("Inventory full.");
        playSound(SoundEffect::ERROR);
        return;
    }

    char message[64];
    snprintf(message, sizeof(message), "Took %s.", itemName);
    playSound(SoundEffect::ITEM_PICKUP);
    setInventoryStatus(message);

    if (!corpse->active)
    {
        closeInventoryMenu();
        return;
    }

    clampInventorySelection();
    needsRedraw = true;
}

void drawClippedText(const char* text, uint8_t maxCharacters)
{
    char clipped[32];
    uint8_t length = 0;

    while (text != nullptr && text[length] != '\0' &&
           length < maxCharacters && length < sizeof(clipped) - 1)
    {
        clipped[length] = text[length];
        length++;
    }

    bool truncated = text != nullptr && text[length] != '\0';

    if (truncated && length >= 3)
    {
        clipped[length - 3] = '.';
        clipped[length - 2] = '.';
        clipped[length - 1] = '.';
    }

    clipped[length] = '\0';
    tft.print(clipped);
}

const char* getInventoryTitle()
{
    if (inventoryMenu.mode == INVENTORY_MENU_PLAYER)
        return "Inventory & Equipment";

    return "Loot";
}

const char* getSelectedDescription()
{
    if (inventoryMenu.status[0] != '\0')
        return inventoryMenu.status;

    if (isTakeAllSelected())
        return "Take every item that fits in your pack.";

    if (isEquipmentSelected())
    {
        const ItemInstance* equipped = getSelectedEquippedItem();
        const Item* item = equipped != nullptr ? getItem(equipped->itemID) : nullptr;
        return item != nullptr && item->description != nullptr
            ? item->description : "Empty equipment slot.";
    }

    const InventorySlot* slot = getSelectedSlot();
    const Item* item =
        slot != nullptr ? getItem(slot->item.itemID) : nullptr;

    if (item != nullptr && item->description != nullptr)
        return item->description;

    return inventoryMenu.mode == INVENTORY_MENU_PLAYER
        ? "Empty"
        : "No loot remains.";
}

void drawInventoryRow(uint8_t row, uint8_t entryIndex)
{
    // The header uses the larger title font; inventory rows should match
    // the standard menu item text.
    tft.setTextSize(1);

    bool highlighted = entryIndex == inventoryMenu.cursorIndex;
    int y = INVENTORY_LIST_Y + row * MENU_LINE_HEIGHT;

    tft.fillRect(MENU_X + 1, y, MENU_WIDTH - 2, MENU_LINE_HEIGHT,
                 highlighted ? MENU_HIGHLIGHT : MENU_BG);

    if (highlighted)
    {
        tft.setTextColor(MENU_CURSOR, MENU_HIGHLIGHT);
        tft.setCursor(MENU_CURSOR_X, y + 3);
        tft.print(">");
    }

    tft.setTextColor(MENU_TEXT, highlighted ? MENU_HIGHLIGHT : MENU_BG);
    tft.setCursor(MENU_TEXT_X, y + 3);

    if (inventoryMenu.mode == INVENTORY_MENU_LOOT &&
        isValidLootCorpse(inventoryMenu.corpse) &&
        entryIndex == inventoryMenu.corpse->loot.itemCount)
    {
        tft.print("Take All");
        return;
    }

    if (inventoryMenu.mode == INVENTORY_MENU_PLAYER &&
        entryIndex < EQUIPMENT_ENTRY_COUNT)
    {
        static const char* slotNames[EQUIPMENT_ENTRY_COUNT] =
            { "Melee", "Ranged", "Armor", "Shield" };
        const ItemInstance& equipped = inventoryMenu.character->equipment.equipped[
            inventoryEquipmentSlots[entryIndex]];
        char equippedName[48] = "Empty";
        if (equipped.itemID != ITEM_NONE)
            formatItemInstanceName(equipped, equippedName,
                                   sizeof(equippedName), true);
        char rowText[64];
        snprintf(rowText, sizeof(rowText), "[%c] %s: %s",
                 equipped.itemID != ITEM_NONE ? 'E' : ' ',
                 slotNames[entryIndex], equippedName);
        drawClippedText(rowText, 26);
        return;
    }

    const InventorySlot* slot = nullptr;

    if (inventoryMenu.mode == INVENTORY_MENU_PLAYER)
    {
        if (inventoryMenu.character != nullptr &&
            entryIndex >= EQUIPMENT_ENTRY_COUNT &&
            entryIndex - EQUIPMENT_ENTRY_COUNT <
                inventoryMenu.character->inventory.itemCount)
        {
            slot = &inventoryMenu.character->inventory.slots[
                entryIndex - EQUIPMENT_ENTRY_COUNT];
        }
    }
    else if (isValidLootCorpse(inventoryMenu.corpse) &&
             entryIndex < inventoryMenu.corpse->loot.itemCount)
    {
        slot = &inventoryMenu.corpse->loot.slots[entryIndex];
    }

    char itemName[48];
    if (slot != nullptr)
        formatItemInstanceName(slot->item, itemName, sizeof(itemName), true);
    else
        snprintf(itemName, sizeof(itemName), "Unknown item");
    drawClippedText(itemName, 26);

    if (slot != nullptr && slot->quantity > 1)
    {
        char quantity[8];
        snprintf(quantity, sizeof(quantity), "x%u",
                 static_cast<unsigned>(slot->quantity));
        tft.setCursor(MENU_X + MENU_WIDTH - 28, y + 3);
        tft.print(quantity);
    }
}
}

bool isInventoryMenuOpen()
{
    return inventoryMenu.open;
}

void openPlayerInventoryMenu()
{
    inventoryMenu.open = true;
    inventoryMenu.choosingPotionEnergy = false;
    inventoryMenu.mode = INVENTORY_MENU_PLAYER;
    inventoryMenu.character = getActivePlayerCharacter();
    inventoryMenu.corpse = nullptr;
    inventoryMenu.cursorIndex = inventoryMenu.character != nullptr &&
                                inventoryMenu.character->inventory.itemCount > 0
        ? EQUIPMENT_ENTRY_COUNT : 0;
    inventoryMenu.firstVisibleIndex = inventoryMenu.cursorIndex >=
                                      INVENTORY_VISIBLE_ROWS
        ? inventoryMenu.cursorIndex - INVENTORY_VISIBLE_ROWS + 1 : 0;
    clearInventoryStatus();
    suppressMenuInputUntilRelease();
    needsRedraw = true;
}

void openCorpseLootMenu(Entity& corpse)
{
    inventoryMenu.open = true;
    inventoryMenu.choosingPotionEnergy = false;
    inventoryMenu.mode = INVENTORY_MENU_LOOT;
    inventoryMenu.character = getActivePlayerCharacter();
    inventoryMenu.corpse = &corpse;
    inventoryMenu.cursorIndex = 0;
    inventoryMenu.firstVisibleIndex = 0;
    clearInventoryStatus();
    clampInventorySelection();
    suppressMenuInputUntilRelease();
    needsRedraw = true;
}

void closeInventoryMenu()
{
    if (!inventoryMenu.open)
        return;

    Entity* combatant = getCurrentCombatant();
    const bool finishCombatLootAction =
        inventoryMenu.mode == INVENTORY_MENU_LOOT && combat.active &&
        combatant != nullptr &&
        inventoryMenu.character == &combatant->character;

    inventoryMenu.open = false;
    inventoryMenu.choosingPotionEnergy = false;
    inventoryMenu.character = nullptr;
    inventoryMenu.corpse = nullptr;
    inventoryMenu.cursorIndex = 0;
    inventoryMenu.firstVisibleIndex = 0;
    inventoryMenu.choosingScrollAction = false;
    inventoryMenu.choosingItemAction = false;
    inventoryMenu.scrollAction = 0;
    inventoryMenu.scrollItem = { ITEM_NONE, 0, WEAPON_PROPERTY_NONE };
    clearInventoryStatus();

    suppressMenuInputUntilRelease();

    // This full-screen modal is opaque, so the map/town must be restored in
    // full when it closes. Normal combat/map activity remains dirty-tile
    // driven underneath it.
    backgroundNeedsRedraw = true;
    redrawType = REDRAW_FULL;
    needsRedraw = true;

    if (finishCombatLootAction)
        checkEndPlayerTurn();
}

void handleInventoryMenuButtons()
{
    if (!inventoryMenu.open)
        return;

    if (inventoryMenu.choosingPotionEnergy)
    {
        static const DamageType energyTypes[5] = {
            DAMAGE_FIRE, DAMAGE_COLD, DAMAGE_ACID,
            DAMAGE_ELECTRIC, DAMAGE_SONIC
        };
        const EncoderDirection direction = readEncoder();
        if (direction != ENCODER_NONE)
        {
            inventoryMenu.potionEnergyIndex = static_cast<uint8_t>(
                (inventoryMenu.potionEnergyIndex +
                 (direction == ENCODER_CLOCKWISE ? 1 : 4)) % 5);
            needsRedraw = true;
            playSound(SoundEffect::MENU_MOVE);
        }
        if (buttonAPressed())
        {
            inventoryMenu.choosingPotionEnergy = false;
            if (inventoryMenu.character != nullptr &&
                useSelectedPotion(*inventoryMenu.character,
                    inventoryMenu.potionEnergyItem,
                    energyTypes[inventoryMenu.potionEnergyIndex]))
                closeInventoryMenu();
            needsRedraw = true;
        }
        if (buttonBPressed())
        {
            inventoryMenu.choosingPotionEnergy = false;
            needsRedraw = true;
            playSound(SoundEffect::MENU_BACK);
        }
        return;
    }

    if (inventoryMenu.choosingItemAction)
    {
        const uint8_t count = getItemActionCount();
        if (count == 0)
        {
            inventoryMenu.choosingItemAction = false;
            return;
        }
        EncoderDirection actionDirection = readEncoder();
        if (actionDirection != ENCODER_NONE)
        {
            inventoryMenu.scrollAction = static_cast<uint8_t>(
                (inventoryMenu.scrollAction +
                 (actionDirection == ENCODER_CLOCKWISE ? 1 : count - 1)) %
                count);
            needsRedraw = true;
            playSound(SoundEffect::MENU_MOVE);
        }
        if (buttonAPressed())
        {
            playSound(SoundEffect::MENU_SELECT);
            confirmItemAction();
        }
        if (buttonBPressed())
        {
            inventoryMenu.choosingItemAction = false;
            inventoryMenu.scrollAction = 0;
            needsRedraw = true;
            playSound(SoundEffect::MENU_BACK);
        }
        return;
    }

    if (inventoryMenu.choosingScrollAction)
    {
        const Scroll* scroll = getScroll(inventoryMenu.scrollItem.itemID);
        const bool canLearn = scroll != nullptr && inventoryMenu.character != nullptr &&
            inventoryMenu.character->characterClass == CLASS_WIZARD &&
            !knowsAbility(*inventoryMenu.character, scroll->taughtAbility);
        EncoderDirection actionDirection = readEncoder();
        if (actionDirection != ENCODER_NONE)
        {
            const uint8_t count = canLearn ? 3 : 2;
            inventoryMenu.scrollAction = (inventoryMenu.scrollAction +
                (actionDirection == ENCODER_CLOCKWISE ? 1 : count - 1)) % count;
            needsRedraw = true;
            playSound(SoundEffect::MENU_MOVE);
        }
        if (buttonAPressed())
        {
            if (inventoryMenu.scrollAction == (canLearn ? 2 : 1))
                inventoryMenu.choosingScrollAction = false;
            else
                confirmScrollAction();
            needsRedraw = true;
        }
        if (buttonBPressed())
        {
            inventoryMenu.choosingScrollAction = false;
            needsRedraw = true;
            playSound(SoundEffect::MENU_BACK);
        }
        return;
    }

    if (inventoryMenu.mode == INVENTORY_MENU_LOOT &&
        (!isValidLootCorpse(inventoryMenu.corpse) ||
         inventoryMenu.corpse->loot.itemCount == 0))
    {
        closeInventoryMenu();
        return;
    }

    EncoderDirection direction = readEncoder();

    if (direction == ENCODER_CLOCKWISE)
    {
        moveInventorySelection(true);
        playSound(SoundEffect::MENU_MOVE);
    }
    else if (direction == ENCODER_COUNTERCLOCKWISE)
    {
        moveInventorySelection(false);
        playSound(SoundEffect::MENU_MOVE);
    }

    if (buttonAPressed())
    {
        playSound(SoundEffect::MENU_SELECT);

        if (inventoryMenu.mode == INVENTORY_MENU_PLAYER)
            beginItemAction();
        else
            takeSelectedCorpseLoot();

        return;
    }

    if (buttonBPressed())
    {
        playSound(SoundEffect::MENU_BACK);
        closeInventoryMenu();
    }

}

void drawInventoryMenu()
{
    if (!inventoryMenu.open)
        return;

    clampInventorySelection();

    tft.fillScreen(MENU_BG);
    tft.drawRect(MENU_X, MENU_Y, MENU_WIDTH, MENU_HEIGHT, MENU_BORDER);
    tft.fillRect(MENU_X, MENU_Y, MENU_WIDTH, MENU_HEADER_HEIGHT,
                 MENU_HEADER_BG);

    tft.setTextColor(MENU_TEXT);
    tft.setTextSize(inventoryMenu.mode == INVENTORY_MENU_PLAYER ? 1 : 2);
    tft.setCursor(MENU_X + MENU_PADDING,
                  MENU_Y + (inventoryMenu.mode == INVENTORY_MENU_PLAYER ? 7 : 4));
    tft.print(getInventoryTitle());

    if (inventoryMenu.mode == INVENTORY_MENU_LOOT &&
        isValidLootCorpse(inventoryMenu.corpse))
    {
        tft.setTextSize(1);
        tft.setCursor(MENU_X + 92, MENU_Y + 7);
        drawClippedText(getEntityName(inventoryMenu.corpse), 18);
    }

    int listHeight = INVENTORY_VISIBLE_ROWS * MENU_LINE_HEIGHT;
    tft.fillRect(MENU_X + 1, INVENTORY_LIST_Y, MENU_WIDTH - 2,
                 listHeight, MENU_BG);

    uint8_t entryCount = getInventoryEntryCount();

    if (entryCount == 0)
    {
        tft.setTextSize(1);
        tft.setTextColor(MENU_DIM_TEXT);
        tft.setCursor(MENU_TEXT_X, INVENTORY_LIST_Y + 5);
        tft.print("Empty");
    }
    else
    {
        uint8_t rows = entryCount - inventoryMenu.firstVisibleIndex;

        if (rows > INVENTORY_VISIBLE_ROWS)
            rows = INVENTORY_VISIBLE_ROWS;

        for (uint8_t row = 0; row < rows; row++)
        {
            drawInventoryRow(row,
                             inventoryMenu.firstVisibleIndex + row);
        }
    }

    tft.drawLine(MENU_X, INVENTORY_DESCRIPTION_Y, MENU_X + MENU_WIDTH,
                 INVENTORY_DESCRIPTION_Y, MENU_BORDER);
    tft.fillRect(MENU_X + 1, INVENTORY_DESCRIPTION_Y + 1,
                 MENU_WIDTH - 2, MENU_DESCRIPTION_HEIGHT - 2, MENU_BG);
    tft.setTextSize(1);
    tft.setTextColor(MENU_TEXT);
    tft.setCursor(MENU_X + MENU_PADDING, INVENTORY_DESCRIPTION_Y + 8);
    tft.setTextWrap(true);
    tft.print(getSelectedDescription());

    int footerY = MENU_Y + MENU_HEIGHT - MENU_FOOTER_HEIGHT;
    tft.fillRect(MENU_X, footerY, MENU_WIDTH, MENU_FOOTER_HEIGHT,
                 MENU_HEADER_BG);
    tft.drawLine(MENU_X, footerY, MENU_X + MENU_WIDTH, footerY,
                 MENU_BORDER);
    tft.setTextSize(1);
    tft.setTextColor(MENU_TEXT);
    tft.setCursor(MENU_X + MENU_PADDING, footerY + 5);
    tft.print(inventoryMenu.mode == INVENTORY_MENU_PLAYER ? "A Actions" : "A Take");
    tft.setCursor(MENU_X + 140, footerY + 5);
    tft.print("B Back");

    if (inventoryMenu.choosingScrollAction)
    {
        const Scroll* scroll = getScroll(inventoryMenu.scrollItem.itemID);
        const bool canLearn = scroll != nullptr && inventoryMenu.character != nullptr &&
            inventoryMenu.character->characterClass == CLASS_WIZARD &&
            !knowsAbility(*inventoryMenu.character, scroll->taughtAbility);
        const char* choices[3] = { "Cast Scroll", "Learn Spell", "Cancel" };
        const uint8_t count = canLearn ? 3 : 2;
        tft.fillRect(MENU_X + 25, MENU_Y + 48, MENU_WIDTH - 50, 72, MENU_HEADER_BG);
        tft.drawRect(MENU_X + 25, MENU_Y + 48, MENU_WIDTH - 50, 72, MENU_BORDER);
        tft.setTextSize(1);
        for (uint8_t i = 0; i < count; i++)
        {
            tft.setTextColor(i == inventoryMenu.scrollAction ? MENU_CURSOR : MENU_TEXT);
            tft.setCursor(MENU_X + 40, MENU_Y + 56 + i * 18);
            tft.print(i == inventoryMenu.scrollAction ? "> " : "  ");
            tft.print(canLearn ? choices[i] : (i == 0 ? choices[0] : choices[2]));
        }
    }

    if (inventoryMenu.choosingItemAction)
    {
        const uint8_t count = getItemActionCount();
        const int height = 16 + count * 18;
        tft.fillRect(MENU_X + 40, MENU_Y + 42,
                     MENU_WIDTH - 80, height, MENU_HEADER_BG);
        tft.drawRect(MENU_X + 40, MENU_Y + 42,
                     MENU_WIDTH - 80, height, MENU_BORDER);
        tft.setTextSize(1);
        for (uint8_t i = 0; i < count; ++i)
        {
            tft.setTextColor(
                i == inventoryMenu.scrollAction ? MENU_CURSOR : MENU_TEXT);
            tft.setCursor(MENU_X + 52, MENU_Y + 50 + i * 18);
            tft.print(i == inventoryMenu.scrollAction ? "> " : "  ");
            tft.print(getItemActionName(getItemAction(i)));
        }
    }
    if (inventoryMenu.choosingPotionEnergy)
    {
        static const char* names[5] = {
            "Fire", "Cold", "Acid", "Electric", "Sonic"
        };
        tft.fillRect(MENU_X + 40, MENU_Y + 42,
                     MENU_WIDTH - 80, 112, MENU_HEADER_BG);
        tft.drawRect(MENU_X + 40, MENU_Y + 42,
                     MENU_WIDTH - 80, 112, MENU_BORDER);
        tft.setTextSize(1);
        for (uint8_t i = 0; i < 5; ++i)
        {
            tft.setTextColor(i == inventoryMenu.potionEnergyIndex
                ? MENU_CURSOR : MENU_TEXT);
            tft.setCursor(MENU_X + 52, MENU_Y + 50 + i * 18);
            tft.print(i == inventoryMenu.potionEnergyIndex ? "> " : "  ");
            tft.print(names[i]);
        }
    }
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "context_fields.h"
PFME_CONTEXT_FIELD(inventoryMenu);
#endif
