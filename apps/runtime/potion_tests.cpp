#include "runtime.h"
#include "controller_slots.h"
#include "characters/characters.h"
#include "characters/conditions.h"
#include "characters/items.h"
#include "data/entities.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "graphics/messagelog.h"
#include "input/inventorymenu.h"
#include "input/menu.h"
#include "map/activemap.h"
#include "native_party.h"
#include "native_rooms.h"
#include "graphics/charcreationscreen.h"
#include "town/town.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
using namespace pfme::runtime;

void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

Character character()
{
    Character value{};
    value.state = STATE_ALIVE;
    value.characterClass = CLASS_FIGHTER;
    value.level = 5;
    value.speed = 6;
    value.health.maxHP = 100;
    value.health.currentHP = 20;
    value.magic.maxMP = 10;
    value.magic.currentMP = 3;
    value.abilities.strength = value.abilities.dexterity =
        value.abilities.constitution = value.abilities.intelligence =
        value.abilities.wisdom = value.abilities.charisma = 12;
    return value;
}

void prepare(Character& actor, ItemID id)
{
    actor = character();
    if (id == ITEM_ANTIDOTE)
        check(addCondition(actor, CONDITION_POISONED, 0, 5), "poison setup");
    if (id == ITEM_POTION_REMOVE_FEAR)
        check(addCondition(actor, CONDITION_FRIGHTENED, 0, 3), "fear setup");
    check(addItem(actor, id), "potion setup");
}

void verifyPotion(ItemID id, ConditionType condition, int duration)
{
    Character actor;
    prepare(actor, id);
    if (id != ITEM_MANA_POTION)
    {
        actor.magic.maxMP = 0;
        actor.magic.currentMP = 0;
    }
    const Item* item = getItem(id);
    check(item != nullptr && item->type == ITEMTYPE_POTION &&
          item->consumable, "potion definition");
    const int oldHP = actor.health.currentHP;
    const int oldMP = actor.magic.currentMP;
    PotionUseOutcome outcome;
    check(usePotion(actor, makeItemInstance(id), outcome) == POTION_USE_SUCCESS,
          item->name);
    check(getItemQuantity(actor, id) == 0, "potion consumed exactly once");
    if (id >= ITEM_POTION_CURE_LIGHT_WOUNDS &&
        id <= ITEM_POTION_CURE_CRITICAL_WOUNDS)
    {
        const int dice = id - ITEM_POTION_CURE_LIGHT_WOUNDS + 1;
        const int casterLevel = dice * 2 - 1;
        check(outcome.hpRestored >= dice + casterLevel &&
              outcome.hpRestored <= dice * 8 + casterLevel &&
              actor.health.currentHP == oldHP + outcome.hpRestored,
              "Pathfinder cure dice and caster level");
    }
    if (id == ITEM_MANA_POTION)
        check(outcome.mpRestored == 4 && actor.magic.currentMP == oldMP + 4,
              "mana restoration");
    if (condition != CONDITION_NONE)
    {
        const Condition* applied = getCondition(actor, condition);
        check(applied != nullptr && applied->roundsRemaining == duration,
              "potion status and caster-level duration");
        check(outcome.durationRounds == duration, "reported duration");
    }
    if (id >= ITEM_POTION_BULLS_STRENGTH &&
        id <= ITEM_POTION_EAGLES_SPLENDOR)
    {
        const AbilityScore ability = static_cast<AbilityScore>(
            ABILITY_STRENGTH + id - ITEM_POTION_BULLS_STRENGTH);
        check(getEffectiveAbilityScore(actor, ability) == 16,
              "ability enhancement applies +4");
    }
    if (id == ITEM_POTION_BEARS_ENDURANCE)
        check(actor.health.maxHP == 110 &&
              actor.health.currentHP == oldHP + 10,
              "Constitution potion grants level-scaled temporary HP");
    if (id == ITEM_POTION_BARKSKIN ||
        id == ITEM_POTION_SHIELD_OF_FAITH ||
        id == ITEM_POTION_PROTECTION_FROM_EVIL)
        check(getArmorClass(actor) == 13,
              "potion changes actual armor class");
    if (id == ITEM_POTION_INVISIBILITY)
        check(getSkillBonus(actor, SKILL_STEALTH) >= 20,
              "invisibility improves stealth");
    if (id == ITEM_POTION_REMOVE_FEAR)
        check(!hasCondition(actor, CONDITION_FRIGHTENED), "fear removed");
    if (id == ITEM_ANTIDOTE)
        check(!hasCondition(actor, CONDITION_POISONED), "poison removed");
    if (id == ITEM_POTION_RESIST_ENERGY)
        check(getEnergyResistance(actor, DAMAGE_FIRE) == 10,
              "energy resistance applies");
}

void verifyDirectPotions()
{
    struct Expected { ItemID id; ConditionType condition; int duration; };
    const Expected cases[] = {
        {ITEM_POTION_CURE_LIGHT_WOUNDS, CONDITION_NONE, 0},
        {ITEM_POTION_CURE_MODERATE_WOUNDS, CONDITION_NONE, 0},
        {ITEM_POTION_CURE_SERIOUS_WOUNDS, CONDITION_NONE, 0},
        {ITEM_POTION_CURE_CRITICAL_WOUNDS, CONDITION_NONE, 0},
        {ITEM_POTION_BULLS_STRENGTH, CONDITION_BULLS_STRENGTH, 30},
        {ITEM_POTION_CATS_GRACE, CONDITION_CATS_GRACE, 30},
        {ITEM_POTION_BEARS_ENDURANCE, CONDITION_BEARS_ENDURANCE, 30},
        {ITEM_POTION_FOXS_CUNNING, CONDITION_FOXS_CUNNING, 30},
        {ITEM_POTION_OWLS_WISDOM, CONDITION_OWLS_WISDOM, 30},
        {ITEM_POTION_EAGLES_SPLENDOR, CONDITION_EAGLES_SPLENDOR, 30},
        {ITEM_POTION_BARKSKIN, CONDITION_BARKSKIN, 300},
        {ITEM_POTION_SHIELD_OF_FAITH, CONDITION_SHIELD_OF_FAITH, 10},
        {ITEM_POTION_RESIST_ENERGY, CONDITION_NONE, 300},
        {ITEM_POTION_PROTECTION_FROM_EVIL, CONDITION_PROTECTION_FROM_EVIL, 10},
        {ITEM_POTION_REMOVE_FEAR, CONDITION_NONE, 0},
        {ITEM_POTION_INVISIBILITY, CONDITION_POTION_INVISIBLE, 30},
        {ITEM_POTION_HASTE, CONDITION_HASTED, 5},
        {ITEM_POTION_HEROISM, CONDITION_HEROISM, 500},
        {ITEM_POTION_FLY, CONDITION_FLYING, 50},
        {ITEM_POTION_WATER_BREATHING, CONDITION_WATER_BREATHING, 6000},
        {ITEM_MANA_POTION, CONDITION_NONE, 0},
        {ITEM_ANTIDOTE, CONDITION_NONE, 0},
    };
    for (const Expected& expected : cases)
        verifyPotion(expected.id, expected.condition, expected.duration);

    Character actor;
    prepare(actor, ITEM_POTION_HASTE);
    const int speed = getEffectiveSpeed(actor);
    const int ac = getArmorClass(actor);
    PotionUseOutcome outcome;
    check(usePotion(actor, makeItemInstance(ITEM_POTION_HASTE), outcome) ==
          POTION_USE_SUCCESS, "haste use");
    check(getEffectiveSpeed(actor) == speed + 6 &&
          getMovementSpeed(actor) == (speed + 6) * 5 &&
          getArmorClass(actor) == ac + 1 &&
          getActiveConditionModifiers(actor).bonusAttacks == 1,
          "haste speed, sheet, AC, and extra attack");
    for (int i = 0; i < 5; ++i) tickConditions(actor);
    check(!hasCondition(actor, CONDITION_HASTED) &&
          getEffectiveSpeed(actor) == speed,
          "haste expires on the existing condition clock");

    prepare(actor, ITEM_POTION_BULLS_STRENGTH);
    const int strength = getAbilityModifier(actor, ABILITY_STRENGTH);
    check(usePotion(actor, makeItemInstance(ITEM_POTION_BULLS_STRENGTH),
                    outcome) == POTION_USE_SUCCESS &&
          getAbilityModifier(actor, ABILITY_STRENGTH) == strength + 2,
          "ability potion changes effective statistic");

    prepare(actor, ITEM_POTION_BEARS_ENDURANCE);
    check(usePotion(actor, makeItemInstance(ITEM_POTION_BEARS_ENDURANCE),
                    outcome) == POTION_USE_SUCCESS, "endurance use");
    for (int i = 0; i < 30; ++i) tickConditions(actor);
    check(!hasCondition(actor, CONDITION_BEARS_ENDURANCE) &&
          actor.health.maxHP == 100 && actor.health.currentHP == 20,
          "endurance bonus HP expires exactly once");

    prepare(actor, ITEM_POTION_CURE_MODERATE_WOUNDS);
    actor.health.currentHP = actor.health.maxHP;
    check(usePotion(actor, makeItemInstance(ITEM_POTION_CURE_MODERATE_WOUNDS),
                    outcome) == POTION_USE_NO_EFFECT &&
          getItemQuantity(actor, ITEM_POTION_CURE_MODERATE_WOUNDS) == 1,
          "full HP leaves potion and action available");
    prepare(actor, ITEM_POTION_RESIST_ENERGY);
    check(usePotion(actor, makeItemInstance(ITEM_POTION_RESIST_ENERGY),
                    outcome, DAMAGE_COLD) == POTION_USE_SUCCESS &&
          getEnergyResistance(actor, DAMAGE_COLD) == 10 &&
          getEnergyResistance(actor, DAMAGE_FIRE) == 0,
          "selected element is respected");
}

void wait(unsigned milliseconds)
{
    while (milliseconds)
    {
        const unsigned step = std::min(milliseconds, 10u);
        advance(step);
        milliseconds -= step;
    }
}

void tap(const char* action)
{
    check(controllerInput(0, action, true), "input down");
    wait(30);
    check(controllerInput(0, action, false), "input up");
    wait(310);
}

void enterTestDungeon()
{
    tap("a"); tap("a"); tap("a"); tap("a"); tap("a");
    tap("encoder");
    check(gameState == GAME_TOWN, "town");
    tap("cw"); tap("cw"); tap("a");
    if (menuState.isOpen) tap("a");
    check(gameState == GAME_DUNGEON, "dungeon");
}

void verifyInventoryRoute()
{
    Entity* actor = getActiveMapPlayer();
    check(actor != nullptr, "dungeon actor");
    for (int value = ITEM_POTION_CURE_LIGHT_WOUNDS;
         value <= ITEM_POTION_WATER_BREATHING; ++value)
    {
        const ItemID id = static_cast<ItemID>(value);
        Character& user = actor->character;
        user.conditions = {};
        user.health.maxHP = 100;
        user.health.currentHP = 20;
        user.magic.maxMP = 10;
        user.magic.currentMP = 3;
        clearInventory(user.inventory);
        if (id == ITEM_POTION_REMOVE_FEAR)
            addCondition(user, CONDITION_FRIGHTENED, 0, 3);
        check(addItem(user, id), "menu potion setup");
        openPlayerInventoryMenu();
        wait(310);
        tap("a"); tap("a");
        if (id == ITEM_POTION_RESIST_ENERGY) tap("a");
        check(!isInventoryMenuOpen() && getItemQuantity(user, id) == 0,
              getItem(id)->name);
        check(std::strstr(getGameMessage(), "not ready") == nullptr,
              "no placeholder potion message");
    }
    for (ItemID id : {ITEM_MANA_POTION, ITEM_ANTIDOTE})
    {
        Character& user = actor->character;
        user.conditions = {};
        clearInventory(user.inventory);
        user.magic.maxMP = 10;
        user.magic.currentMP = 0;
        if (id == ITEM_ANTIDOTE)
            addCondition(user, CONDITION_POISONED, 0, 5);
        check(addItem(user, id), "special potion setup");
        openPlayerInventoryMenu(); wait(310); tap("a"); tap("a");
        check(!isInventoryMenuOpen() && getItemQuantity(user, id) == 0,
              getItem(id)->name);
    }

    Character& user = actor->character;
    user.conditions = {};
    clearInventory(user.inventory);
    user.health.maxHP = 100;
    user.health.currentHP = 20;
    check(addItem(user, ITEM_POTION_CURE_MODERATE_WOUNDS, 2),
          "combat potion setup");
    Entity enemy{};
    enemy.active = true;
    enemy.type = ENTITY_MONSTER;
    enemy.character.team = TEAM_MONSTER;
    enemy.character.state = STATE_ALIVE;
    enemy.character.health.currentHP = 1;
    enemy.character.health.maxHP = 1;
    combat = Combat{};
    combat.active = true;
    combat.phase = COMBAT_TURN;
    combat.waitingForPlayer = true;
    combat.combatantCount = 2;
    combat.currentTurnIndex = 0;
    combat.initiativeOrder[0] = actor;
    combat.initiativeOrder[1] = &enemy;
    actor->turn = TurnState{};
    actor->turn.turnActive = true;
    actor->turn.movementRemaining = 6;
    openPlayerInventoryMenu(); wait(310); tap("a"); tap("a");
    check(actor->turn.standardActionUsed &&
          getItemQuantity(user, ITEM_POTION_CURE_MODERATE_WOUNDS) == 1,
          "combat potion spends one standard action and one item");
    check(std::strstr(getGameMessage(), "Potion healed") != nullptr,
          "combat potion healing message");
    openPlayerInventoryMenu(); wait(310); tap("a"); tap("a");
    check(isInventoryMenuOpen() &&
          getItemQuantity(user, ITEM_POTION_CURE_MODERATE_WOUNDS) == 1,
          "second potion rejected without consumption");
    tap("b");
    combat = Combat{};
}

void choose(uint8_t id, const char* title)
{
    check(selectController(id), "select controller");
    const Menu* menu = menuState.menuStack[menuState.depth - 1];
    int wanted = -1;
    int visible = 0;
    for (uint8_t i = 0; i < menu->itemCount; ++i)
    {
        if (!isMenuItemVisible(menu->items[i].action)) continue;
        if (std::strcmp(menu->items[i].title, title) == 0) wanted = visible;
        ++visible;
    }
    check(wanted >= 0, "party menu choice");
    for (unsigned i = 0; menuState.cursorIndex != wanted && i < 40; ++i)
    {
        check(controllerInput(id, menuState.cursorIndex < wanted ? "cw" : "ccw", true), "menu turn");
        wait(30);
        check(controllerInput(id, menuState.cursorIndex < wanted ? "cw" : "ccw", false), "menu turn release");
        wait(310);
    }
    check(menuState.cursorIndex == wanted, "party menu selection");
    check(controllerInput(id, "a", true), "party select");
    wait(30);
    check(controllerInput(id, "a", false), "party select release");
    wait(310);
}

void verifyMultiplayerPotion()
{
    initializeControllers(73, true);
    ControllerState states[2];
    for (uint8_t id = 0; id < 2; ++id)
    {
        check(bindController(id, states[id]), "bind party player");
        nativePartyCharacterName(id, id == 0 ? "Potion A" : "Potion B");
        for (int n = 0; n < 2; ++n)
        {
            check(controllerInput(id, "a", true), "create input");
            wait(30);
            check(controllerInput(id, "a", false), "create release");
            wait(310);
        }
        if (getCharacterCreationState() == CCS_WEAPON_STYLE_SELECT)
        {
            check(controllerInput(id, "a", true), "style input");
            wait(30);
            check(controllerInput(id, "a", false), "style release");
            wait(310);
        }
        for (const char* action : {"a", "a", "encoder"})
        {
            check(controllerInput(id, action, true), "create input");
            wait(30);
            check(controllerInput(id, action, false), "create release");
            wait(310);
        }
        check(gameState == GAME_TOWN, "party town");
    }
    check(selectController(0), "select first player");
    while (townSelection != TOWN_BULLETIN_BOARD)
    {
        check(controllerInput(0, "cw", true), "board turn"); wait(30);
        check(controllerInput(0, "cw", false), "board release"); wait(310);
    }
    check(controllerInput(0, "a", true), "board open"); wait(30);
    check(controllerInput(0, "a", false), "board release"); wait(310);
    choose(0, "Create Party");
    pfme::PartySnapshot party;
    check(nativePartySnapshot(0, party), "party exists");
    for (int n = 0; n < 2; ++n) { check(controllerInput(0, "b", true), "close board"); wait(30); check(controllerInput(0, "b", false), "close board release"); wait(310); }
    check(selectController(1), "select joiner");
    while (townSelection != TOWN_BULLETIN_BOARD)
    {
        check(controllerInput(1, "cw", true), "board turn"); wait(30);
        check(controllerInput(1, "cw", false), "board release"); wait(310);
    }
    check(controllerInput(1, "a", true), "board open"); wait(30);
    check(controllerInput(1, "a", false), "board release"); wait(310);
    choose(1, "Join Party");
    for (uint8_t i = 0; i < pfme::PARTY_JOIN_CODE_LENGTH; ++i)
    {
        char letter[2] = {party.joinCode[i], '\0'};
        choose(1, letter);
    }
    for (int n = 0; n < 2; ++n) { check(controllerInput(1, "b", true), "close join"); wait(30); check(controllerInput(1, "b", false), "close join release"); wait(310); }
    check(selectController(0), "select dungeon leader");
    while (townSelection != TOWN_DUNGEON)
    {
        check(controllerInput(0, "cw", true), "dungeon turn"); wait(30);
        check(controllerInput(0, "cw", false), "dungeon release"); wait(310);
    }
    check(controllerInput(0, "a", true), "dungeon enter"); wait(30);
    check(controllerInput(0, "a", false), "dungeon release"); wait(310);
    Entity* owner = nativeActor(0);
    check(owner && nativeActor(1), "both party actors present");
    owner->character.health.maxHP = 50;
    owner->character.health.currentHP = 15;
    clearInventory(owner->character.inventory);
    check(addItem(owner->character, ITEM_POTION_CURE_MODERATE_WOUNDS), "party potion");
    BrowserPresentation before;
    check(browserPresentation(1, 0, before), "party presentation before");
    check(selectController(0), "select potion owner");
    openPlayerInventoryMenu(); wait(310);
    tap("a"); tap("a");
    check(getItemQuantity(owner->character, ITEM_POTION_CURE_MODERATE_WOUNDS) == 0,
          "party potion consumed exactly once");
    BrowserPresentation after;
    check(browserPresentation(1, before.messageCursor, after), "party presentation after");
    bool sawHeal = false;
    for (const auto& message : after.messages)
        sawHeal |= message.text.find("Potion healed") != std::string::npos;
    check(sawHeal && !after.party.empty() && after.party[0].hp > 15,
          "party receives potion result and updated HP");
}
}

int main()
{
    try
    {
#ifdef PFME_POTION_MULTIPLAYER_TEST
        verifyMultiplayerPotion();
        std::cout << "multiplayer potion synchronization passed\n";
#else
        initializeControllers(71);
        ControllerState state;
        check(bindController(0, state), "bind controller");
        verifyDirectPotions();
        enterTestDungeon();
        verifyInventoryRoute();
        std::cout << "all defined potion effects and inventory routes passed\n";
#endif
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "potion regression failure: " << error.what() << '\n';
        return 1;
    }
}
