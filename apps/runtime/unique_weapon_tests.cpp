#include "runtime.h"
#include "Preferences.h"
#include "characters/charactercreation.h"
#include "characters/characters.h"
#include "data/game.h"
#include "data/savegame.h"
#include "dungeon/combat.h"
#include "dungeon/loot.h"
#include "dungeon/uniqueweaponeffects.h"
#include "multiplayer/itemtrade.h"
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
Character fighter() {
    Character result{};
    createCharacter(result, CLASS_FIGHTER, WEAPON_GROUP_BLADES);
    clearInventory(result.inventory);
    result.equipment = {};
    return result;
}
void templatesAndExclusion() {
    const struct Expected { ItemID id, base; uint8_t bonus, properties; uint32_t value; const char* name; } expected[] = {
        {ITEM_SPELLBREAKER, ITEM_LONGSWORD, 2, 0, 18320, "Spellbreaker"},
        {ITEM_EMBERFANG, ITEM_GREATSWORD, 2, WEAPON_PROPERTY_FLAMING_BURST, 32350, "Emberfang"},
        {ITEM_WINTERS_WHISPER, ITEM_DAGGER, 1, WEAPON_PROPERTY_FROST, 8310, "Winter's Whisper"},
        {ITEM_STORMCALLER, ITEM_LONGBOW, 3, WEAPON_PROPERTY_SHOCKING_BURST, 50375, "Stormcaller"},
        {ITEM_WIDOWS_KISS, ITEM_SHORTSWORD, 1, 0, 8310, "Widow's Kiss"},
        {ITEM_DAWNBRINGER, ITEM_WARHAMMER, 3, 0, 32312, "Dawnbringer"}
    };
    auto buyer = fighter();
    buyer.inventory.gold = 200000;
    for (const auto& row : expected) {
        const auto* definition = getUniqueWeaponTemplate(row.id);
        const ItemInstance item = makeItemInstance(row.id);
        check(definition && definition->baseWeapon == row.base &&
              definition->enhancement == row.bonus &&
              definition->properties == row.properties &&
              definition->marketValue == row.value, "stable named template metadata");
        check(isValidItemInstance(item) && item.enhancementBonus == row.bonus &&
              item.weaponProperties == row.properties &&
              getWeapon(row.id) == getWeapon(row.base), "named weapon uses base weapon rules");
        check(getItemMarketValue(item) == row.value &&
              getItemWeaponAttackBonus(item) == row.bonus &&
              getItemWeaponDamageBonus(item) == row.bonus, "named item value and enhancement");
        char label[64];
        formatItemInstanceName(item, label, sizeof(label));
        check(std::strcmp(label, row.name) == 0 &&
              getItem(row.id)->description[0], "named item display and description");
        check(!isEnhanceableEquipment(row.id) &&
              createLootEquipment(row.id, LOOT_QUALITY_MASTERWORK).itemID == ITEM_NONE &&
              purchaseShopItem(buyer, item, row.value) == SHOP_PURCHASE_INVALID_ITEM,
              "quest reward excluded from crafting, loot, and ordinary shop");
        ItemInstance malformed = item;
        malformed.enhancementBonus = 0;
        check(!isValidItemInstance(malformed), "named template cannot lose enhancement");
    }
    check(getWeaponElementalDamageDice(makeItemInstance(ITEM_EMBERFANG), DAMAGE_FIRE) == 1 &&
          getWeaponElementalDamageDice(makeItemInstance(ITEM_STORMCALLER), DAMAGE_ELECTRIC) == 1,
          "burst templates inherit the elemental d6 exactly once");
}
void grantsTransfersAndPersistence() {
    auto owner = fighter();
    auto recipient = fighter();
    check(!grantUniqueWeapon(owner, ITEM_LONGSWORD), "reward grant accepts only stable unique IDs");
    for (ItemID id : {ITEM_SPELLBREAKER, ITEM_EMBERFANG, ITEM_WINTERS_WHISPER,
                      ITEM_STORMCALLER, ITEM_WIDOWS_KISS, ITEM_DAWNBRINGER}) {
        check(grantUniqueWeapon(owner, id) && hasItem(owner, id), "grant by stable ID");
        check(!grantUniqueWeapon(owner, id) && !addItem(owner, id) &&
              !addItem(owner, id, 2), "duplicate generation rejected");
    }
    const auto winter = makeItemInstance(ITEM_WINTERS_WHISPER);
    const int unarmedStealth = getSkillBonus(owner, SKILL_STEALTH);
    check(equipItem(owner, winter) &&
          owner.equipment.equipped[SLOT_MELEE_WEAPON] == winter &&
          getSkillBonus(owner, SKILL_STEALTH) == unarmedStealth + 2,
          "Winter's Whisper equips and grants Stealth only while equipped");
    check(!grantUniqueWeapon(owner, ITEM_WINTERS_WHISPER), "equipped reward blocks duplicate grant");
    check(saveGameToSlot(owner, 0), "save named equipment");
    Character loaded{};
    check(loadGameFromSlot(loaded, 0) &&
          loaded.equipment.equipped[SLOT_MELEE_WEAPON] == winter &&
          getSkillBonus(loaded, SKILL_STEALTH) == getSkillBonus(owner, SKILL_STEALTH),
          "load equipped named item and passive bonus");
    for (ItemID id : {ITEM_SPELLBREAKER, ITEM_EMBERFANG, ITEM_STORMCALLER,
                      ITEM_WIDOWS_KISS, ITEM_DAWNBRINGER})
        check(hasItem(loaded, makeItemInstance(id)), "load each named inventory instance");
    check(giveEquippedItem(owner, recipient, SLOT_MELEE_WEAPON, winter) ==
          ItemGiveResult::SUCCESS && hasItem(recipient, winter) &&
          getSkillBonus(owner, SKILL_STEALTH) == unarmedStealth,
          "equipped transfer preserves identity and removes Stealth bonus");
    check(giveInventoryItem(owner, recipient, makeItemInstance(ITEM_STORMCALLER), 1) ==
          ItemGiveResult::SUCCESS && hasItem(recipient, ITEM_STORMCALLER),
          "inventory transfer preserves named ranged weapon");
    check(grantUniqueWeapon(owner, ITEM_WINTERS_WHISPER),
          "reward can be granted again only after ownership transfer");
    check(giveInventoryItem(owner, recipient, winter, 1) != ItemGiveResult::SUCCESS &&
          hasItem(owner, winter), "recipient duplicate transfer rejected atomically");
}
void conditionalEffects() {
    auto target = fighter();
    const auto spell = makeItemInstance(ITEM_SPELLBREAKER);
    check(resolveUniqueWeaponHit(spell, target, false).bonusDamage == 0,
          "Spellbreaker needs an active magical buff");
    check(addCondition(target, CONDITION_BLESSED, 1, 3), "add magic buff fixture");
    auto hit = resolveUniqueWeaponHit(spell, target, false);
    check(hit.bonusDamage >= 1 && hit.bonusDamage <= 6,
          "Spellbreaker adds one d6 against magical buffs");
    hit = resolveUniqueWeaponHit(spell, target, true);
    check(hit.bonusDamage >= 1 && hit.bonusDamage <= 6,
          "Spellbreaker bonus dice are not multiplied on a critical");
    char text[64];
    formatUniqueWeaponHit(hit, text, sizeof(text));
    check(std::strstr(text, "buffs"), "Spellbreaker damage message");
    clearConditions(target);
    check(addEnergyResistance(target, DAMAGE_FIRE, 5, 3) && hasActiveMagicalBuff(target),
          "magical resistance also counts as an active buff");
    clearConditions(target);
    check(addCondition(target, CONDITION_POISONED, 1, 3) &&
          !hasActiveMagicalBuff(target), "mundane poison does not trigger Spellbreaker");
    clearConditions(target);

    const auto dawn = makeItemInstance(ITEM_DAWNBRINGER);
    check(resolveUniqueWeaponHit(dawn, target, false).bonusDamage == 0,
          "Dawnbringer does not affect living targets");
    target.creatureType = CREATURE_SKELETON;
    hit = resolveUniqueWeaponHit(dawn, target, false);
    check(hit.bonusDamage >= 2 && hit.bonusDamage <= 12,
          "Dawnbringer adds two d6 against undead");
    hit = resolveUniqueWeaponHit(dawn, target, true);
    check(hit.bonusDamage >= 2 && hit.bonusDamage <= 12,
          "Dawnbringer bonus dice are not multiplied on a critical");
    formatUniqueWeaponHit(hit, text, sizeof(text));
    check(std::strstr(text, "undead"), "Dawnbringer damage message");

    const auto widow = makeItemInstance(ITEM_WIDOWS_KISS);
    target = fighter();
    check(!resolveUniqueWeaponHit(widow, target, false).poisonApplied &&
          !hasCondition(target, CONDITION_POISONED), "Widow venom needs confirmed critical");
    check(addCondition(target, CONDITION_BUFF_SAVE, -100, 3), "force failed Fortitude save");
    hit = resolveUniqueWeaponHit(widow, target, true);
    check(hit.poisonApplied && hasCondition(target, CONDITION_POISONED) &&
          getCondition(target, CONDITION_POISONED)->roundsRemaining == 3,
          "failed Fortitude save applies existing timed poison status");
    check(!resolveUniqueWeaponHit(widow, target, true).poisonApplied,
          "already poisoned target is not re-poisoned");
    clearConditions(target);
    check(addCondition(target, CONDITION_BUFF_SAVE, 100, 3), "force successful Fortitude save");
    hit = resolveUniqueWeaponHit(widow, target, true);
    check(hit.poisonResisted && !hasCondition(target, CONDITION_POISONED),
          "successful Fortitude save prevents Widow venom");
    target.creatureType = CREATURE_UNDEAD;
    check(!resolveUniqueWeaponHit(widow, target, true).poisonApplied,
          "undead are immune to Widow venom");
}
}
int main() {
    const auto directory = std::filesystem::temp_directory_path() /
        ("pfme-unique-weapons-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
#ifdef _WIN32
        _putenv_s("PFME_SAVE_DIR", directory.string().c_str());
#else
        setenv("PFME_SAVE_DIR", directory.string().c_str(), 1);
#endif
        pfme::runtime::initialize(541);
        templatesAndExclusion();
        grantsTransfersAndPersistence();
        conditionalEffects();
        std::filesystem::remove_all(directory);
        std::cout << "PASS unique weapon templates, exclusion, effects, grants, transfers, persistence\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        std::filesystem::remove_all(directory);
        return 1;
    }
}
