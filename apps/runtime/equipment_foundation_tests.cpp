#include "runtime.h"
#include "Preferences.h"
#include "characters/charactercreation.h"
#include "data/game.h"
#include "data/entities.h"
#include "data/entitytraits.h"
#include "data/savegame.h"
#include "dungeon/loot.h"
#include "dungeon/combat.h"
#include "characters/combat_rules.h"
#include "graphics/display.h"
#include "multiplayer/itemtrade.h"
#include "multiplayer/network_protocol.h"
#include "town/shop.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
ItemInstance magic(ItemID id, uint8_t bonus, uint8_t properties = 0) {
    ItemInstance item{};
    check(tryMakeMagicEquipment(id, bonus, properties, item), "construct magic equipment");
    return item;
}
Character character() {
    Character result{};
    createCharacter(result, CLASS_FIGHTER, WEAPON_GROUP_BLADES);
    clearInventory(result.inventory);
    result.equipment = {};
    return result;
}
void costsAndBonuses() {
    const ItemID ids[] = {ITEM_LONGSWORD, ITEM_CHAINMAIL, ITEM_HEAVY_STEEL_SHIELD};
    for (ItemID id : ids) {
        const bool weapon = id == ITEM_LONGSWORD;
        const uint32_t base = getItem(id)->value;
        const uint32_t mwCost = weapon ? 300 : 150;
        const auto plain = makeItemInstance(id);
        const auto mw = makeMasterworkEquipment(id);
        check(isValidItemInstance(mw), "valid masterwork equipment");
        check(getItemMarketValue(plain) == base &&
              getItemMarketValue(mw) == base + mwCost, "masterwork price");
        check(getItemMagicalValue(mw) == 0, "masterwork has no magical surcharge");
        check(createLootEquipment(id, LOOT_QUALITY_MASTERWORK) == mw, "masterwork loot construction");
        if (weapon) {
            check(getItemWeaponAttackBonus(mw) == 1 && getItemWeaponDamageBonus(mw) == 0,
                  "masterwork attack only");
        } else {
            check(getItemArmorCheckPenalty(mw) == getItemArmorCheckPenalty(plain) + 1,
                  "masterwork reduces armor/shield penalty once");
        }
        for (uint8_t bonus = 1; bonus <= 5; ++bonus) {
            const auto item = magic(id, bonus);
            const uint32_t value = bonus * bonus * (weapon ? 2000UL : 1000UL);
            check(isMasterworkEquipment(item), "magic implies masterwork");
            check(getItemMagicalValue(item) == value &&
                  getItemMarketValue(item) == base + mwCost + value, "square pricing");
            uint32_t cost = 99;
            check(getEquipmentUpgradeCost(mw, item, cost) && cost == value, "masterwork upgrade quote");
            if (bonus > 1) {
                check(getEquipmentUpgradeCost(magic(id, bonus - 1), item, cost) &&
                      cost == (2 * bonus - 1) * (weapon ? 2000UL : 1000UL), "incremental upgrade quote");
            }
            if (weapon) {
                auto explicitMW = item;
                explicitMW.weaponProperties |= WEAPON_PROPERTY_MASTERWORK;
                check(getItemWeaponAttackBonus(explicitMW) == bonus &&
                      getItemWeaponDamageBonus(explicitMW) == bonus, "masterwork never stacks");
            } else {
                check(getItemArmorCheckPenalty(item) == getItemArmorCheckPenalty(mw),
                      "magic does not repeatedly reduce penalty");
                auto actor = character();
                const auto slot = getEquipmentSlot(id);
                actor.equipment.equipped[slot] = plain;
                const int plainAC = getArmorClass(actor);
                actor.equipment.equipped[slot] = item;
                check(getArmorClass(actor) == plainAC + bonus, "armor/shield enhancement adds AC");
            }
        }
    }
    check(getItemArmorCheckPenalty(makeMasterworkEquipment(ITEM_PADDED_ARMOR)) == 0,
          "ACP cannot become positive");
    check(getItemArmorCheckPenalty(makeMasterworkEquipment(ITEM_BUCKLER)) == 0,
          "masterwork buckler penalty vanishes");
    const auto flaming = magic(ITEM_LONGSWORD, 1, WEAPON_PROPERTY_FLAMING);
    const auto burst = magic(ITEM_LONGSWORD, 1, WEAPON_PROPERTY_FLAMING_BURST);
    uint32_t cost = 0;
    check(getItemMagicalValue(flaming) == 8000 && getItemMagicalValue(burst) == 18000 &&
          getEquipmentUpgradeCost(flaming, burst, cost) && cost == 10000, "burst replacement price");
    const auto maximum = magic(ITEM_LONGSWORD, 5, WEAPON_PROPERTY_FLAMING_BURST |
        WEAPON_PROPERTY_ICY_BURST | WEAPON_PROPERTY_SHOCK);
    check(getEffectiveEnhancementBonus(maximum) == 10 &&
          getItemMagicalValue(maximum) == 200000 && getItemMarketValue(maximum) == 200300 + getItem(ITEM_LONGSWORD)->value,
          "effective ten price uses wide integers");
    check(getItemWeaponAttackBonus(maximum) == 5 && getItemWeaponDamageBonus(maximum) == 5,
          "special ability equivalence does not add numeric combat bonuses");
    char name[128];
    formatItemInstanceName(maximum, name, sizeof(name));
    check(std::strstr(name, "Flaming Burst") && std::strstr(name, "Icy Burst"), "burst names");
}
void invalidCombinations() {
    const WeaponProperty bases[] = {WEAPON_PROPERTY_FLAMING, WEAPON_PROPERTY_FROST, WEAPON_PROPERTY_SHOCK};
    const WeaponProperty bursts[] = {WEAPON_PROPERTY_FLAMING_BURST, WEAPON_PROPERTY_ICY_BURST,
                                    WEAPON_PROPERTY_SHOCKING_BURST};
    for (unsigned i = 0; i < 3; ++i) {
        auto item = magic(ITEM_LONGSWORD, 1);
        check(tryAddWeaponSpecialAbility(item, bases[i]), "add base ability");
        const auto before = item;
        check(!tryAddWeaponSpecialAbility(item, bases[i]) && item == before, "reject duplicate atomically");
        check(!tryAddWeaponSpecialAbility(item, bursts[i]) && item == before, "reject redundant burst atomically");
        item = magic(ITEM_LONGSWORD, 1, bursts[i]);
        check(getEffectiveEnhancementBonus(item) == 3, "each burst costs two");
        check(!tryAddWeaponSpecialAbility(item, bases[i]), "reject redundant base");
        check(!tryAddWeaponSpecialAbility(item, bursts[i]), "reject duplicate burst");
        ItemInstance invalid = {ITEM_LONGSWORD, 1, static_cast<uint8_t>(bases[i] | bursts[i])};
        check(!isValidItemInstance(invalid), "raw redundant flags invalid");
        invalid = {ITEM_LONGSWORD, 0, static_cast<uint8_t>(bases[i])};
        check(!isValidItemInstance(invalid), "special abilities need actual plus one");
    }
    auto output = makeMasterworkEquipment(ITEM_CHAINMAIL);
    const auto before = output;
    check(!tryMakeMagicEquipment(ITEM_LONGSWORD, 0, 0, output) && output == before, "reject zero enhancement");
    check(!tryMakeMagicEquipment(ITEM_LONGSWORD, 6, 0, output) && output == before, "reject enhancement six");
    check(!tryMakeMagicEquipment(ITEM_LONGSWORD, 255, 0, output), "reject wrapped enhancement");
    check(!tryMakeMagicEquipment(ITEM_LONGSWORD, 5, WEAPON_PROPERTY_FLAMING_BURST |
        WEAPON_PROPERTY_ICY_BURST | WEAPON_PROPERTY_SHOCKING_BURST, output), "reject effective eleven");
    for (ItemID id : {ITEM_CHAINMAIL, ITEM_BUCKLER, ITEM_POTION_CURE_LIGHT_WOUNDS}) {
        check(!tryMakeMagicEquipment(id, 1, WEAPON_PROPERTY_FLAMING, output), "weapon abilities require weapon");
    }
    for (ItemID id : {ITEM_BITE, ITEM_NATURAL_ARMOR_1, ITEM_TORCH, ITEM_NONE}) {
        check(!tryMakeMagicEquipment(id, 1, 0, output), "unsupported crafting base");
    }
    auto mw = makeMasterworkEquipment(ITEM_LONGSWORD);
    check(!tryAddWeaponSpecialAbility(mw, WEAPON_PROPERTY_FLAMING), "masterwork needs enhancement first");
    auto item = magic(ITEM_LONGSWORD, 1);
    check(!tryAddWeaponSpecialAbility(item, WEAPON_PROPERTY_MASTERWORK) &&
          !tryAddWeaponSpecialAbility(item, static_cast<WeaponProperty>(3)), "mutator requires one magical flag");
    uint32_t cost = 999;
    check(!getEquipmentUpgradeCost(magic(ITEM_LONGSWORD, 2), item, cost) && cost == 0, "no downgrade quote");
    check(!getEquipmentUpgradeCost(item, magic(ITEM_DAGGER, 2), cost), "same base required");
    check(!getEquipmentUpgradeCost(magic(ITEM_LONGSWORD, 1, WEAPON_PROPERTY_FLAMING),
                                   magic(ITEM_LONGSWORD, 3), cost), "cannot strip an ability");
    ItemInstance bad = {ITEM_LONGSWORD, -1, 0};
    check(!isValidItemInstance(bad) && getItemMarketValue(bad) == 0, "invalid item has no quote");
}
void identityAndTransfers() {
    auto sender = character();
    auto recipient = character();
    const auto first = magic(ITEM_LONGSWORD, 5, WEAPON_PROPERTY_SHOCKING_BURST);
    const auto second = magic(ITEM_LONGSWORD, 1, WEAPON_PROPERTY_ICY_BURST);
    check(addItem(sender, first) && addItem(sender, second) && addItem(sender, first), "distinct same-base items");
    check(sender.inventory.itemCount == 3, "equipment does not stack");
    check(equipItem(sender, sender.inventory.slots[0].item) &&
          sender.equipment.equipped[SLOT_MELEE_WEAPON] == first, "equip aliased inventory instance");
    check(giveInventoryItem(sender, recipient, sender.inventory.slots[1].item, 1) ==
          ItemGiveResult::SUCCESS && hasItem(recipient, first) && hasItem(sender, second),
          "give aliased inventory instance preserves metadata");
    check(giveEquippedItem(sender, recipient, SLOT_MELEE_WEAPON,
          sender.equipment.equipped[SLOT_MELEE_WEAPON]) == ItemGiveResult::SUCCESS &&
          getItemQuantity(recipient, first) == 2, "give aliased equipped instance");
    clearInventory(recipient.inventory);
    check(addItem(recipient, ITEM_DAGGER, MAX_INVENTORY), "fill recipient");
    check(giveInventoryItem(sender, recipient, second, 1) == ItemGiveResult::INVENTORY_FULL &&
          hasItem(sender, second), "failed give preserves ownership");
    clearInventory(sender.inventory);
    check(addItem(sender, first, 2) && addItem(sender, second), "removal fixture");
    check(removeItem(sender, sender.inventory.slots[0].item, 2) &&
          sender.inventory.itemCount == 1 && hasItem(sender, second), "aliased removal preserves other instance");
    check(addItem(sender, ITEM_RATIONS, 3) && addItem(sender, ITEM_RATIONS, 2) &&
          getItemQuantity(sender, ITEM_RATIONS) == 5 && sender.inventory.itemCount == 2,
          "ordinary consumable stacking unchanged");
}
void serialization() {
    auto original = character();
    const ItemInstance equipped[] = {
        magic(ITEM_LONGSWORD, 5, WEAPON_PROPERTY_FLAMING_BURST | WEAPON_PROPERTY_ICY_BURST | WEAPON_PROPERTY_SHOCK),
        magic(ITEM_SHORTBOW, 4, WEAPON_PROPERTY_SHOCKING_BURST),
        makeMasterworkEquipment(ITEM_HEAVY_STEEL_SHIELD), magic(ITEM_CHAINMAIL, 5)};
    for (unsigned i = 0; i < 4; ++i) original.equipment.equipped[i] = equipped[i];
    check(addItem(original, makeMasterworkEquipment(ITEM_CHAINMAIL)) &&
          addItem(original, magic(ITEM_BUCKLER, 3)) && addItem(original, equipped[0]) &&
          addItem(original, magic(ITEM_LONGSWORD, 1, WEAPON_PROPERTY_SHOCKING_BURST)), "save inventory");
    check(saveGameToSlot(original, 0), "save quality equipment");
    Character loaded{};
    check(loadGameFromSlot(loaded, 0), "load quality equipment");
    check(loaded.inventory.itemCount == original.inventory.itemCount, "save inventory count");
    for (unsigned i = 0; i < original.inventory.itemCount; ++i)
        check(loaded.inventory.slots[i].item == original.inventory.slots[i].item &&
              loaded.inventory.slots[i].quantity == original.inventory.slots[i].quantity, "save exact inventory");
    NetworkCharacterState state{};
    state.playerID = 0; state.maxHP = 10; state.level = 1;
    for (unsigned i = 0; i < 4; ++i) {
        check(loaded.equipment.equipped[i] == equipped[i], "save exact equipment");
        state.equipment[i].itemID = equipped[i].itemID;
        state.equipment[i].enhancementBonus = equipped[i].enhancementBonus;
        state.equipment[i].weaponProperties = equipped[i].weaponProperties;
    }
    uint8_t bytes[NETWORK_CHARACTER_STATE_SIZE];
    size_t size = 0;
    check(encodeNetworkCharacterState(state, bytes, sizeof(bytes), size), "encode wire equipment");
    NetworkCharacterState decoded{};
    check(decodeNetworkCharacterState(bytes, size, decoded), "decode wire equipment");
    for (unsigned i = 0; i < 4; ++i) {
        const ItemInstance item = {static_cast<ItemID>(decoded.equipment[i].itemID),
            decoded.equipment[i].enhancementBonus, decoded.equipment[i].weaponProperties};
        check(item == equipped[i], "wire preserves every quality bit");
    }
    original.inventory.slots[0].item = {ITEM_LONGSWORD, 0, WEAPON_PROPERTY_FLAMING_BURST};
    check(saveGameToSlot(original, 1), "write invalid fixture");
    check(!loadGameFromSlot(loaded, 1) && loaded.equipment.equipped[0] == equipped[0],
          "invalid serialized combination rejected without replacing character");
}
// Frozen version 8/9 layout: version 8 stored Shock as enum value 3;
// version 9 stores flags. Neither includes a character name.
struct LegacySave {
    uint32_t magic;
    uint8_t version;
    CharacterClass characterClass;
    uint8_t level;
    uint32_t xp;
    AbilityScores abilities;
    HealthData health;
    EquipmentData equipment;
    InventoryData inventory;
    int16_t currentMP;
    uint8_t knownAbilityCount;
    AbilityID knownAbilities[MAX_KNOWN_ABILITIES];
    SpellLearningData learning;
    uint32_t trainedWeaponGroup;
};
void legacySerialization() {
    const auto actor = character();
    for (uint8_t version : {8, 9}) {
        LegacySave saved{};
        saved.magic = 0x50464D45;
        saved.version = version;
        saved.characterClass = actor.characterClass;
        saved.level = actor.level;
        saved.abilities = actor.abilities;
        saved.health = actor.health;
        saved.trainedWeaponGroup = actor.trainedWeaponGroup;
        const auto weapon = magic(ITEM_LONGSWORD, 2, WEAPON_PROPERTY_SHOCK);
        saved.equipment.equipped[SLOT_MELEE_WEAPON] = weapon;
        saved.inventory.itemCount = 1;
        saved.inventory.slots[0].item = weapon;
        saved.inventory.slots[0].quantity = 1;
        if (version == 8) {
            saved.equipment.equipped[SLOT_MELEE_WEAPON].weaponProperties = 3;
            saved.inventory.slots[0].item.weaponProperties = 3;
        }
        Preferences preferences;
        check(preferences.begin("pathfinder", false), "open legacy save fixture");
        check(preferences.putBytes("player2", &saved, sizeof(saved)) == sizeof(saved), "write legacy fixture");
        preferences.end();
        Character loaded{};
        check(loadGameFromSlot(loaded, 2) &&
              loaded.equipment.equipped[SLOT_MELEE_WEAPON] == weapon && hasItem(loaded, weapon),
              "legacy equipment and inventory retain Shock meaning");
    }
}
void magicalCombat() {
    const auto previousState = gameState;
    gameState = GAME_DUNGEON;
    const struct Element { WeaponProperty ordinary, burst; DamageType type; uint8_t index; const char* name; } elements[] = {
        {WEAPON_PROPERTY_FLAMING, WEAPON_PROPERTY_FLAMING_BURST, DAMAGE_FIRE, 0, "fire"},
        {WEAPON_PROPERTY_FROST, WEAPON_PROPERTY_ICY_BURST, DAMAGE_COLD, 1, "cold"},
        {WEAPON_PROPERTY_SHOCK, WEAPON_PROPERTY_SHOCKING_BURST, DAMAGE_ELECTRIC, 2, "electric"}};
    for (const auto& element : elements) {
        for (ItemID id : {ITEM_LONGSWORD, ITEM_SHORTBOW}) {
            const auto ordinary = magic(id, 1, element.ordinary);
            const auto burst = magic(id, 1, element.burst);
            check(getWeaponElementalDamageDice(ordinary, element.type) == 1 &&
                  getWeaponElementalDamageDice(burst, element.type) == 1,
                  "ordinary and burst each include one elemental d6");
            check(getWeaponBurstCriticalDice(ordinary, element.type, 4, true) == 0 &&
                  getWeaponBurstCriticalDice(burst, element.type, 4, false) == 0,
                  "burst dice require a confirmed critical and burst property");
            auto target = character();
            for (const auto item : {ordinary, burst}) {
                const auto hit = rollWeaponEnergyHit(item, target, false, 4);
                check(hit.total >= 1 && hit.total <= 6 && !hit.burst[element.index],
                      "ordinary hit deals exactly one d6, even on a burst weapon");
            }
            const auto ordinaryCritical = rollWeaponEnergyHit(ordinary, target, true, 4);
            check(ordinaryCritical.total >= 1 && ordinaryCritical.total <= 6,
                  "ordinary elemental dice are not multiplied on criticals");
            playWeaponEnergyVisual(ordinaryCritical, 1, 1);
            const auto& normalVisual = getLastAbilityVisualEvent();
            check(normalVisual.type == SPELL_VISUAL_IMPACT &&
                  normalVisual.damageType == element.type,
                  "normal elemental hit uses a colored impact event");
            for (uint8_t multiplier = 2; multiplier <= 4; ++multiplier) {
                check(getWeaponBurstCriticalDice(burst, element.type, multiplier, true) == multiplier - 1,
                      "burst critical multiplier selects d10 count");
                const auto critical = rollWeaponEnergyHit(burst, target, true, multiplier);
                check(critical.burst[element.index] && critical.total >= multiplier &&
                      critical.total <= 6 + 10 * (multiplier - 1) &&
                      critical.damage[element.index] == critical.total,
                      "confirmed critical includes one d6 and burst d10s");
                char summary[64];
                formatWeaponEnergySummary(critical, summary, sizeof(summary));
                check(std::strstr(summary, element.name) && std::strstr(summary, "burst"),
                      "critical message identifies element and burst");
                playWeaponEnergyVisual(critical, 1, 1);
                const auto& visual = getLastAbilityVisualEvent();
                check(visual.type == SPELL_VISUAL_AREA &&
                      visual.damageType == element.type && visual.tileCount == 1,
                      "critical burst uses colored area flash network event");
            }
            check(addEnergyResistance(target, element.type, 100, 3), "add elemental immunity fixture");
            check(rollWeaponEnergyHit(burst, target, true, 4).total == 0,
                  "full resistance negates elemental and burst damage together");
            clearConditions(target);
            check(addEnergyProtection(target, element.type, 100, 3), "add elemental protection");
            check(rollWeaponEnergyHit(burst, target, true, 4).total == 0 &&
                  getEnergyProtection(target, element.type) < 100,
                  "elemental protection absorbs burst damage");
        }
    }
    auto actor = character();
    const auto plain = makeItemInstance(ITEM_LONGSWORD);
    const auto mw = makeMasterworkEquipment(ITEM_LONGSWORD);
    const auto enhanced = magic(ITEM_LONGSWORD, 3, WEAPON_PROPERTY_FLAMING);
    actor.equipment.equipped[SLOT_MELEE_WEAPON] = plain;
    const int plainAttack = getMeleeAttackBonus(actor);
    actor.equipment.equipped[SLOT_MELEE_WEAPON] = mw;
    check(getMeleeAttackBonus(actor) == plainAttack + 1 &&
          getItemWeaponDamageBonus(mw) == 0, "masterwork changes attack only");
    actor.equipment.equipped[SLOT_MELEE_WEAPON] = enhanced;
    check(getMeleeAttackBonus(actor) == plainAttack + 3 &&
          getItemWeaponDamageBonus(enhanced) == 3,
          "magic enhancement supplies attack and physical damage without masterwork stacking");
    for (ItemID id : {ITEM_CHAINMAIL, ITEM_HEAVY_STEEL_SHIELD}) {
        const EquipmentSlot slot = getEquipmentSlot(id);
        actor.equipment.equipped[slot] = makeItemInstance(id);
        const int plainAC = getArmorClass(actor);
        actor.equipment.equipped[slot] = magic(id, 4);
        Entity combatant{};
        combatant.type = ENTITY_PLAYER;
        combatant.character = actor;
        check(getArmorClass(actor) == plainAC + 4 &&
              getEntityArmorClass(combatant) == plainAC + 4,
              "enhanced armor and shield change displayed and actual combat AC");
    }
    gameState = previousState;
}
void shopPricing() {
    player = character();
    const auto item = magic(ITEM_LONGSWORD, 5, WEAPON_PROPERTY_FLAMING_BURST |
                           WEAPON_PROPERTY_ICY_BURST | WEAPON_PROPERTY_SHOCK);
    player.inventory.gold = 300000;
    check(purchaseShopItem(player, item, getItemMarketValue(item)) == SHOP_PURCHASE_SUCCESS &&
          player.inventory.gold == 300000 - getItemMarketValue(item), "purchase prices exceed sixteen bits");
    openShopSellMenu();
    sellShopItem(0);
    check(!hasItem(player, item) && player.inventory.gold == 300000 - getItemMarketValue(item) + getItemMarketValue(item) / 2, "sell uses enhanced market value");
}
}
int main() {
    const auto directory = std::filesystem::temp_directory_path() /
        ("pfme-equipment-foundation-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
#ifdef _WIN32
        _putenv_s("PFME_SAVE_DIR", directory.string().c_str());
#else
        setenv("PFME_SAVE_DIR", directory.string().c_str(), 1);
#endif
        pfme::runtime::initialize(117);
        costsAndBonuses(); invalidCombinations(); identityAndTransfers(); serialization(); legacySerialization(); shopPricing(); magicalCombat();
        std::filesystem::remove_all(directory);
        std::cout << "PASS equipment pricing, bonuses, validation, identity, saves, wire, transfers, combat energy\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        std::filesystem::remove_all(directory);
        return 1;
    }
}
