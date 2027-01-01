#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "native_rooms.h"
#include "native_party.h"
#endif
//
// Created by james on 7/24/2026.
//

#include "menu.h"
#include <cstdio>
#include <cstring>
#include "data/game.h"
#include "data/settings.h"
#include "graphics/display.h"
#include "input/buttons.h"
#include "audio/audio.h"
#include "characters/sheet.h"
#include "data/entityspawn.h"
#include "map/activemap.h"
#include "map/interaction.h"
#include "map/skillactions.h"
#include "map/search.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/actioneconomy.h"
#include "dungeon/dungeon.h"
#include "dungeon/flight.h"
#include "dungeon/hydra.h"
#include "forest/forest.h"
#include "graphics/messagelog.h"
#include "input/inventorymenu.h"
#include "input/savemenu.h"
#include "input/riddlemenu.h"
#include "town/shop.h"
#include "town/shady_fellow.h"
#include "graphics/shady_fellow_portrait.h"
#include "data/progression.h"
#include "multiplayer/multiplayer_session.h"
#include "multiplayer/multiplayer_activity.h"

MenuState menuState =
{
    {},
    0,
    0,
    0,
    false
};
char menuBodyScratch[128] = {};

static const Menu* getCurrentMenu()
{
    if (menuState.depth == 0)
        return nullptr;

    return menuState.menuStack[menuState.depth - 1];
}

static Character* getMenuCharacter()
{
    if (gameState == GAME_FOREST)
    {
        Entity* playerEntity = getPlayerEntity(
            forestEntities, forestEntityCount);

        if (playerEntity != nullptr)
            return &playerEntity->character;
    }
    else if (gameState == GAME_DUNGEON)
    {
        Entity* playerEntity = getPlayerEntity(
            dungeon.entities, dungeon.entityCount);

        if (playerEntity != nullptr)
            return &playerEntity->character;
    }

    return &player;
}

bool formatSpellMenuCostText(
    const Character& character,
    AbilityID abilityID,
    char* output,
    size_t outputSize)
{
    if (output == nullptr || outputSize == 0)
        return false;

    output[0] = '\0';
    const Ability* ability = getAbility(abilityID);
    if (ability == nullptr)
        return false;

    char currentMP[24] = {};
    formatCharacterMP(character, currentMP, sizeof(currentMP));
    if (character.magic.currentMP < ability->mpCost)
    {
        snprintf(output, outputSize,
                 "MP Cost: %u (Not enough MP)\nCurrent MP: %s",
                 static_cast<unsigned>(ability->mpCost), currentMP);
    }
    else
    {
        snprintf(output, outputSize,
                 "MP Cost: %u  Current MP: %s",
                 static_cast<unsigned>(ability->mpCost), currentMP);
    }
    return true;
}

static bool isPlayerCombatTurn()
{
    return combat.active && isPlayerTurn() && combat.waitingForPlayer;
}

static bool hasKnownAbilityInCategory(
    const Character& character,
    AbilityCategory category)
{
    uint8_t abilityCount = character.magic.knownAbilityCount;

    if (abilityCount > MAX_KNOWN_ABILITIES)
        abilityCount = MAX_KNOWN_ABILITIES;

    for (uint8_t i = 0; i < abilityCount; i++)
    {
        const Ability* ability = getAbility(
            character.magic.knownAbilities[i]);

        if (ability != nullptr && ability->category == category)
            return true;
    }

    return false;
}

static bool isSpellMenuAbility(const Ability& ability)
{
    return ability.category == ABILITY_CATEGORY_SPELL &&
           (ability.type == ABILITY_ARCANE ||
            ability.type == ABILITY_DIVINE);
}

static bool hasSupportedKnownSpell(const Character& character)
{
    if (character.characterClass == CLASS_CLERIC)
    {
        const uint8_t accessLevel = getClericSpellAccessLevel(character);
        for (uint16_t id = ABILITY_NONE + 1; id < ABILITY_MAX; id++)
        {
            const Ability* ability = getAbility(static_cast<AbilityID>(id));
            if (ability != nullptr && ability->type == ABILITY_DIVINE &&
                isSpellMenuAbility(*ability) && ability->level <= accessLevel &&
                isAbilitySupported(ability->id))
                return true;
        }
        return false;
    }

    uint8_t abilityCount = character.magic.knownAbilityCount;

    if (abilityCount > MAX_KNOWN_ABILITIES)
        abilityCount = MAX_KNOWN_ABILITIES;

    for (uint8_t i = 0; i < abilityCount; i++)
    {
        AbilityID abilityID = character.magic.knownAbilities[i];
        const Ability* ability = getAbility(abilityID);

        if (ability != nullptr && isSpellMenuAbility(*ability) &&
            isAbilitySupported(abilityID))
        {
            return true;
        }
    }

    return false;
}

static uint16_t getCharacterMenuClassMask(const Character& character)
{
    switch (character.characterClass)
    {
        case CLASS_FIGHTER: return MENU_CLASS_FIGHTER;
        case CLASS_ROGUE:   return MENU_CLASS_ROGUE;
        case CLASS_WIZARD:  return MENU_CLASS_WIZARD;
        case CLASS_CLERIC:  return MENU_CLASS_CLERIC;
    }

    return 0;
}

static bool isMenuItemVisible(const MenuItem& item)
{
    Character* character = getMenuCharacter();

    return character != nullptr &&
           (item.classMask & getCharacterMenuClassMask(*character)) != 0 &&
           isMenuItemVisible(item.action);
}

static uint8_t getVisibleItemCount(const Menu* menu)
{
    if (menu == nullptr)
        return 0;

    uint8_t count = 0;

    for (uint8_t i = 0; i < menu->itemCount; i++)
    {
        if (isMenuItemVisible(menu->items[i]))
        {
            count++;
        }
    }

    return count;
}

static const MenuItem* getVisibleMenuItem(
    const Menu* menu,
    uint8_t visibleIndex)
{
    if (menu == nullptr)
        return nullptr;

    uint8_t count = 0;

    for (uint8_t i = 0; i < menu->itemCount; i++)
    {
        if (!isMenuItemVisible(menu->items[i]))
            continue;

        if (count == visibleIndex)
            return &menu->items[i];

        count++;
    }

    return nullptr;
}

static void drawMenuItem(uint8_t visibleRow, bool highlighted);

static int getMenuListY(const Menu* menu)
{
    return MENU_Y + MENU_HEADER_HEIGHT + 2 +
        (menu != nullptr ? menu->bodyHeight : 0);
}


//
//--------------------------------------------------
// Attack Menu
//--------------------------------------------------
//

const MenuItem attackMenuItems[] =
{
    {
        "Melee Attack",
        "Attack with your equipped melee weapon.",
        MENU_MELEE_ATTACK,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Ranged Attack",
        "Attack with your equipped ranged weapon.",
        MENU_RANGED_ATTACK,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Sever Head",
        "Target a Hydra head with a slashing weapon.",
        MENU_SEVER_HYDRA_HEAD,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Cauterize Stump",
        "Burn a severed Hydra neck with a flaming weapon.",
        MENU_CAUTERIZE_HYDRA_STUMP,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Cauterize (Spell)",
        "Cast fire or acid magic at a Hydra stump.",
        MENU_CAUTERIZE_HYDRA_SPELL,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu attackMenu =
{
    "Attack",
    attackMenuItems,
    sizeof(attackMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Spell Menu
//--------------------------------------------------
//

MenuItem spellMenuItems[MAX_KNOWN_ABILITIES] = {};

Menu spellMenu =
{
    "Cast Spell",
    spellMenuItems,
    0
};

Menu hydraCauterySpellMenu = {
    "Cauterize Stump", spellMenuItems, 0
};

static bool isHydraCauterySpell(AbilityID id)
{
    const Ability* ability = getAbility(id);
    if (ability == nullptr || ability->target == TARGET_SELF ||
        !isSpellMenuAbility(*ability) ||
        !isAbilitySupported(id)) return false;
    for (uint8_t i = 0; i < ability->effectCount; ++i)
        if (ability->effects[i].effect == EFFECT_DAMAGE &&
            (ability->effects[i].damageType == DAMAGE_FIRE ||
             ability->effects[i].damageType == DAMAGE_ACID))
            return true;
    return false;
}

const MenuItem resistEnergyMenuItems[] =
{
    { "Fire", "Choose fire energy.", MENU_RESIST_FIRE, nullptr, MENU_CLASS_ALL },
    { "Cold", "Choose cold energy.", MENU_RESIST_COLD, nullptr, MENU_CLASS_ALL },
    { "Electricity", "Choose electricity.", MENU_RESIST_ELECTRICITY, nullptr, MENU_CLASS_ALL },
    { "Acid", "Choose acid energy.", MENU_RESIST_ACID, nullptr, MENU_CLASS_ALL },
    { "Cancel", "Cancel without casting.", MENU_RESIST_CANCEL, nullptr, MENU_CLASS_ALL }
};

const Menu resistEnergyMenu =
{
    "Energy Type",
    resistEnergyMenuItems,
    sizeof(resistEnergyMenuItems) / sizeof(MenuItem)
};

static void rebuildSpellMenu(const Character& character)
{
    spellMenu.itemCount = 0;

    if (character.characterClass == CLASS_CLERIC)
    {
        const uint8_t accessLevel = getClericSpellAccessLevel(character);
        for (uint16_t id = ABILITY_NONE + 1;
             id < ABILITY_MAX && spellMenu.itemCount < MAX_KNOWN_ABILITIES;
             id++)
        {
            AbilityID abilityID = static_cast<AbilityID>(id);
            const Ability* ability = getAbility(abilityID);
            if (ability == nullptr || ability->type != ABILITY_DIVINE ||
                !isSpellMenuAbility(*ability) || ability->level > accessLevel ||
                !isAbilitySupported(abilityID))
                continue;
            spellMenuItems[spellMenu.itemCount++] =
            { ability->name, getAbilityDescription(abilityID), MENU_CAST_ABILITY,
              nullptr, MENU_CLASS_CLERIC, abilityID };
        }
        return;
    }
    uint8_t abilityCount = character.magic.knownAbilityCount;

    if (abilityCount > MAX_KNOWN_ABILITIES)
        abilityCount = MAX_KNOWN_ABILITIES;

    for (uint8_t i = 0;
         i < abilityCount && spellMenu.itemCount < MAX_KNOWN_ABILITIES;
         i++)
    {
        AbilityID abilityID = character.magic.knownAbilities[i];
        const Ability* ability = getAbility(abilityID);

        if (ability == nullptr || !isSpellMenuAbility(*ability) ||
            !isAbilitySupported(abilityID))
        {
            continue;
        }

        spellMenuItems[spellMenu.itemCount++] =
        {
            ability->name,
            getAbilityDescription(abilityID),
            MENU_CAST_ABILITY,
            nullptr,
            MENU_CLASS_ALL,
            abilityID
        };
    }
}

static void rebuildHydraCauterySpellMenu(const Character& character)
{
    rebuildSpellMenu(character);
    uint8_t kept = 0;
    for (uint8_t i = 0; i < spellMenu.itemCount; ++i)
        if (isHydraCauterySpell(spellMenuItems[i].abilityID))
            spellMenuItems[kept++] = spellMenuItems[i];
    hydraCauterySpellMenu.itemCount = kept;
}

//
//--------------------------------------------------
// Use Item Menu
//--------------------------------------------------
//

const MenuItem useItemMenuItems[] =
{
    {
        "Inventory",
        "Choose an item to use.",
        MENU_USE_ITEM,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu useItemMenu =
{
    "Use Item",
    useItemMenuItems,
    sizeof(useItemMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Fighter Special Menu
//--------------------------------------------------
//

const MenuItem fighterSpecialMenuItems[] =
{
    {
        "Power Attack",
        "Trade melee accuracy for damage.",
        MENU_POWER_ATTACK,
        nullptr,
        MENU_CLASS_FIGHTER
    }
};

const Menu fighterSpecialMenu =
{
    "Special Ability",
    fighterSpecialMenuItems,
    sizeof(fighterSpecialMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Rogue Special Menu
//--------------------------------------------------
//

const MenuItem rogueSpecialMenuItems[] =
{
    {
        "Rogue Talents",
        "Use one of your rogue talents.",
        MENU_NONE,
        nullptr,
        MENU_CLASS_ROGUE
    }
};

const Menu rogueSpecialMenu =
{
    "Special Ability",
    rogueSpecialMenuItems,
    sizeof(rogueSpecialMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Cleric Special Menu
//--------------------------------------------------
//

const MenuItem clericSpecialMenuItems[] =
{
    {
        "Channel Energy",
        "Heal living allies within 30 feet.",
        MENU_CHANNEL_ENERGY,
        nullptr,
        MENU_CLASS_CLERIC
    },
    {
        "Turn Undead",
        "Turn nearby undead with divine power.",
        MENU_TURN_UNDEAD,
        nullptr,
        MENU_CLASS_CLERIC,
        ABILITY_TURN_UNDEAD
    },
    {
        "Domain Powers",
        "Use one of your domain abilities.",
        MENU_NONE,
        nullptr,
        MENU_CLASS_CLERIC
    }
};

const Menu clericSpecialMenu =
{
    "Special Ability",
    clericSpecialMenuItems,
    sizeof(clericSpecialMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Wizard Special Menu
//--------------------------------------------------
//

const MenuItem wizardSpecialMenuItems[] =
{
    {
        "Arcane School",
        "Use one of your school powers.",
        MENU_NONE,
        nullptr,
        MENU_CLASS_WIZARD
    }
};

const Menu wizardSpecialMenu =
{
    "Special Ability",
    wizardSpecialMenuItems,
    sizeof(wizardSpecialMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Character Menu
//--------------------------------------------------
//

const MenuItem characterMenuItems[] =
{
    {
        "Character Sheet",
        "View your character statistics.",
        MENU_CHARACTER_SHEET,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Inventory & Equipment",
        "Use items and manage equipped gear.",
        MENU_INVENTORY,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Skills",
        "View trained skills.",
        MENU_SKILLS,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Quests",
        "View active quests.",
        MENU_QUESTS,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu characterMenu =
{
    "Character",
    characterMenuItems,
    sizeof(characterMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Options Menu
//--------------------------------------------------
//

const MenuItem optionsMenuItems[] =
{
    {
        "Mute Audio",
        "Mute or enable game audio.",
        MENU_TOGGLE_AUDIO,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Invert Encoder Rotation",
        "Reverse the encoder's rotation direction.",
        MENU_TOGGLE_ENCODER_ROTATION,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu optionsMenu =
{
    "Options",
    optionsMenuItems,
    sizeof(optionsMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Multiplayer Menus
//--------------------------------------------------
//

namespace
{
char nearbyPlayerTitles[MAX_NEARBY_ADVENTURERS][32] = {};
char nearbyPlayerDescriptions[MAX_NEARBY_ADVENTURERS][64] = {};
MenuItem nearbyPlayerItems[MAX_NEARBY_ADVENTURERS] = {};
uint8_t nearbyPlayerLookup[MAX_NEARBY_ADVENTURERS] = {};
char multiplayerTravelBody[96] = {};

const char* networkClassName(uint8_t characterClass)
{
    switch (static_cast<CharacterClass>(characterClass))
    {
        case CLASS_FIGHTER: return "Fighter";
        case CLASS_ROGUE: return "Rogue";
        case CLASS_WIZARD: return "Wizard";
        case CLASS_CLERIC: return "Cleric";
    }
    return "Unknown";
}
}

Menu nearbyPlayersMenu =
{
    "Nearby Adventurers",
    nearbyPlayerItems,
    0
};

const MenuItem multiplayerStatusItems[] =
{
    {
        "Back",
        "Return to multiplayer options.",
        MENU_MULTIPLAYER_BACK,
        nullptr,
        MENU_CLASS_ALL
    }
};

Menu multiplayerStatusMenu =
{
    "Party Status",
    multiplayerStatusItems,
    sizeof(multiplayerStatusItems) / sizeof(MenuItem),
    nullptr,
    nullptr,
    menuBodyScratch,
    112
};

const MenuItem multiplayerMenuItems[] =
{
    {
        "Host Party",
        "Create a nearby ESP-NOW party.",
        MENU_MULTIPLAYER_HOST,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Nearby Adventurers",
        "Find nearby adventurers hosting parties.",
        MENU_MULTIPLAYER_NEARBY,
        &nearbyPlayersMenu,
        MENU_CLASS_ALL
    },
    {
        "Leave Party",
        "Leave or close the current party.",
        MENU_MULTIPLAYER_LEAVE,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Party Status",
        "View party members and their locations.",
        MENU_MULTIPLAYER_STATUS,
        &multiplayerStatusMenu,
        MENU_CLASS_ALL
    }
};

const Menu multiplayerMenu =
{
    "Bulletin Board",
    multiplayerMenuItems,
    sizeof(multiplayerMenuItems) / sizeof(MenuItem),
    nullptr,
    nullptr,
    "Find other adventurers.",
    30
};

const MenuItem multiplayerTravelItems[] =
{
    {
        "Join",
        "Travel with the party host.",
        MENU_MULTIPLAYER_TRAVEL_JOIN,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Stay in Town",
        "Remain connected to the party.",
        MENU_MULTIPLAYER_TRAVEL_DECLINE,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu multiplayerTravelMenu =
{
    "Party Travel",
    multiplayerTravelItems,
    sizeof(multiplayerTravelItems) / sizeof(MenuItem),
    nullptr,
    nullptr,
    multiplayerTravelBody,
    58
};

static void rebuildNearbyPlayersMenu()
{
    nearbyPlayersMenu.itemCount = 0;
    const uint8_t nearbyCount = multiplayerSession.getNearbyCount();
    for (uint8_t nearbyIndex = 0;
         nearbyIndex < nearbyCount &&
         nearbyPlayersMenu.itemCount < MAX_NEARBY_ADVENTURERS;
         ++nearbyIndex)
    {
        const NearbyAdventurer* adventurer =
            multiplayerSession.getNearby(nearbyIndex);
        if (adventurer == nullptr || !adventurer->acceptingPlayers) continue;

        const uint8_t itemIndex = nearbyPlayersMenu.itemCount++;
        snprintf(nearbyPlayerTitles[itemIndex],
                 sizeof(nearbyPlayerTitles[itemIndex]),
                 "%s  Lv %u",
                 adventurer->profile.displayName,
                 adventurer->profile.level);
        snprintf(nearbyPlayerDescriptions[itemIndex],
                 sizeof(nearbyPlayerDescriptions[itemIndex]),
                 "%s - %s",
                 networkClassName(adventurer->profile.characterClass),
                 multiplayerAvailabilityName(adventurer->availability));
        nearbyPlayerLookup[itemIndex] = nearbyIndex;
        nearbyPlayerItems[itemIndex] = {
            nearbyPlayerTitles[itemIndex],
            nearbyPlayerDescriptions[itemIndex],
            MENU_MULTIPLAYER_JOIN_PLAYER,
            nullptr,
            MENU_CLASS_ALL,
            ABILITY_NONE
        };
    }

    if (nearbyPlayersMenu.itemCount == 0)
    {
        snprintf(nearbyPlayerTitles[0], sizeof(nearbyPlayerTitles[0]),
                 "No hosts found");
        snprintf(nearbyPlayerDescriptions[0],
                 sizeof(nearbyPlayerDescriptions[0]),
                 "Nearby hosts appear automatically.");
        nearbyPlayerItems[0] = {
            nearbyPlayerTitles[0],
            nearbyPlayerDescriptions[0],
            MENU_NONE,
            nullptr,
            MENU_CLASS_ALL,
            ABILITY_NONE
        };
        nearbyPlayersMenu.itemCount = 1;
    }
}

static void rebuildMultiplayerStatusMenu()
{
    size_t used = snprintf(menuBodyScratch,
                           sizeof(menuBodyScratch),
                           "Party: %u/%u\n",
                           multiplayerSession.getConnectedPlayerCount(),
                           MAX_MULTIPLAYER_PLAYERS);
    for (PlayerID playerID = 0; playerID < MAX_MULTIPLAYER_PLAYERS; ++playerID)
    {
        const SessionMember* member = multiplayerSession.getMember(playerID);
        if (member == nullptr || used >= sizeof(menuBodyScratch)) continue;
        const MultiplayerMemberLocation location =
            getMultiplayerMemberLocation(playerID);
        char locationText[12] = {};
        if (location == MultiplayerMemberLocation::DUNGEON &&
            getMultiplayerPlayerRoom(playerID) != NETWORK_NO_ROOM)
            snprintf(locationText, sizeof(locationText), "Rm %u",
                     static_cast<unsigned>(
                         getMultiplayerPlayerRoom(playerID) + 1));
        else
            snprintf(locationText, sizeof(locationText), "%s",
                     multiplayerMemberLocationName(location));
        used += snprintf(menuBodyScratch + used,
                         sizeof(menuBodyScratch) - used,
                         "%s %s%s %s\n",
                         member->profile.displayName,
                         networkClassName(member->profile.characterClass),
                         playerID == HOST_PLAYER_ID ? " HOST" : "",
                         locationText);
    }
}

//
//--------------------------------------------------
// Game Menu
//--------------------------------------------------
//

const MenuItem gameMenuItems[] =
{
    {
        "Return to Town",
        "Leave the current adventure.",
        MENU_RETURN_TO_TOWN,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Save Game",
        "Save your progress.",
        MENU_SAVE_GAME,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Options",
        "Game settings.",
        MENU_OPTIONS,
        &optionsMenu,
        MENU_CLASS_ALL
    },
    {
        "Exit to Title",
        "Return to the title screen.",
        MENU_EXIT_TITLE,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu gameMenu =
{
    "Game",
    gameMenuItems,
    sizeof(gameMenuItems) / sizeof(MenuItem)
};

const MenuItem defeatedMenuItems[] =
{
    {
        "Return to Town",
        "Return to town at 1 HP.",
        MENU_RETURN_TO_TOWN,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu defeatedMenu =
{
    "Defeated",
    defeatedMenuItems,
    sizeof(defeatedMenuItems) / sizeof(MenuItem)
};

const MenuItem terrainGearItems[] = {
    { "Hemp Rope", "Face the lower end of a route.", MENU_GEAR_HEMP, nullptr, MENU_CLASS_ALL },
    { "Silk Rope", "Face the lower end of a route.", MENU_GEAR_SILK, nullptr, MENU_CLASS_ALL },
    { "Throw Hook", "Face a suitable higher anchor.", MENU_GEAR_HOOK, nullptr, MENU_CLASS_ALL },
    { "Install Piton", "Face suitable stone. Requires a hammer.", MENU_GEAR_PITON, nullptr, MENU_CLASS_ALL },
    { "Place Ladder", "Face a short ledge.", MENU_GEAR_LADDER, nullptr, MENU_CLASS_ALL },
    { "Place Plank", "Face a one-tile gap.", MENU_GEAR_PLANK, nullptr, MENU_CLASS_ALL },
    { "Mark with Chalk", "Mark the facing tile.", MENU_GEAR_CHALK, nullptr, MENU_CLASS_ALL },
    { "Fishing Pole", "Reach a marked retrieval point.", MENU_GEAR_FISH, nullptr, MENU_CLASS_ALL },
    { "Recover Gear", "Face deployed equipment or chalk.", MENU_GEAR_RECOVER, nullptr, MENU_CLASS_ALL },
    { "Climb Rescue Rope", "Climb the rope from the pit.", MENU_GEAR_RESCUE, nullptr, MENU_CLASS_ALL },
    { "Wedge Door", "Brace a compatible open doorway.", MENU_GEAR_WEDGE, nullptr, MENU_CLASS_ALL },
    { "Back", "Return to the previous menu.", MENU_SKILL_BACK, nullptr, MENU_CLASS_ALL }
};
const Menu terrainGearMenu = {
    "Terrain Gear", terrainGearItems, sizeof(terrainGearItems) / sizeof(MenuItem)
};

const MenuItem useSkillMenuItems[] =
{
    { "Acrobatics", "Use Acrobatics when the situation permits.",
      MENU_SKILL_ACROBATICS, nullptr, MENU_CLASS_ALL },
    { "Disable Device", "Disarm a discovered adjacent trap.",
      MENU_SKILL_DISABLE_DEVICE, nullptr, MENU_CLASS_ALL },
    { "Intimidate", "Frighten one visible enemy.",
      MENU_SKILL_INTIMIDATE, nullptr, MENU_CLASS_ALL },
    { "Perception", "Actively search the current area.",
      MENU_SKILL_PERCEPTION, nullptr, MENU_CLASS_ALL },
    { "Stealth", "Attempt to remain unnoticed.",
      MENU_SKILL_STEALTH, nullptr, MENU_CLASS_ALL },
    { "Climb", "Climb a ledge or pit, or rappel down a secured rope.",
      MENU_SKILL_CLIMB, nullptr, MENU_CLASS_ALL },
    { "Jump Down", "Deliberately jump from a ledge; falling can hurt.",
      MENU_JUMP_DOWN, nullptr, MENU_CLASS_ALL },
    { "Terrain Gear", "Use carried gear on the tile you face.",
      MENU_TERRAIN_GEAR, &terrainGearMenu, MENU_CLASS_ALL },
    { "Ascend 5 ft", "Fly five feet higher.",
      MENU_FLY_ASCEND, nullptr, MENU_CLASS_ALL },
    { "Descend 5 ft", "Fly five feet lower.",
      MENU_FLY_DESCEND, nullptr, MENU_CLASS_ALL },
    { "Land", "Land on the current tile.",
      MENU_FLY_LAND, nullptr, MENU_CLASS_ALL },
    { "Back", "Return to the previous menu.",
      MENU_SKILL_BACK, nullptr, MENU_CLASS_ALL }
};

const Menu useSkillMenu =
{
    "Use Skill",
    useSkillMenuItems,
    sizeof(useSkillMenuItems) / sizeof(MenuItem)
};

//
//--------------------------------------------------
// Town Dungeon Entry
//--------------------------------------------------
//

const MenuItem startNewDungeonConfirmItems[] =
{
    {
        "No",
        "Keep the current dungeon progress.",
        MENU_DUNGEON_START_NEW_NO,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Yes",
        "Discard progress and generate a new dungeon.",
        MENU_DUNGEON_START_NEW_YES,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu startNewDungeonConfirmMenu =
{
    "Start new dungeon?",
    startNewDungeonConfirmItems,
    sizeof(startNewDungeonConfirmItems) /
        sizeof(MenuItem),
    nullptr,
    "Current progress will be lost."
};

const MenuItem dungeonEntryMenuItems[] =
{
    {
        "Resume Dungeon",
        "Continue the saved dungeon run.",
        MENU_DUNGEON_RESUME,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Start New Dungeon",
        "Discard the saved dungeon and begin again.",
        MENU_DUNGEON_START_NEW,
        &startNewDungeonConfirmMenu,
        MENU_CLASS_ALL
    },
    {
        "Back",
        "Return to town.",
        MENU_DUNGEON_BACK,
        nullptr,
        MENU_CLASS_ALL
    }
};

const Menu dungeonEntryMenu =
{
    "Dungeon",
    dungeonEntryMenuItems,
    sizeof(dungeonEntryMenuItems) / sizeof(MenuItem)
};

const MenuItem discoveredTrapMenuItems[] = {
    { "Attempt to Disarm", "Uses a separate Disable Device action.",
      MENU_SEARCH_DISARM_NOW, nullptr, MENU_CLASS_ALL },
    { "Leave Alone", "Leave the trap as it is.",
      MENU_SEARCH_LEAVE, nullptr, MENU_CLASS_ALL }
};
const Menu discoveredTrapMenu = {
    "Trap discovered", discoveredTrapMenuItems,
    sizeof(discoveredTrapMenuItems) / sizeof(MenuItem)
};

void openDiscoveredTrapMenu() { openMenu(&discoveredTrapMenu); }

//
//--------------------------------------------------
// Combat Menu
//--------------------------------------------------
//

const MenuItem combatMenuItems[] =
{
    {
        "Attack",
        "Perform a melee or ranged attack.",
        MENU_ATTACK,
        &attackMenu,
        MENU_CLASS_ALL
    },
    {
        "Cast Spell",
        "Cast one of your prepared spells.",
        MENU_CAST_SPELL,
        &spellMenu,
        MENU_CLASS_WIZARD | MENU_CLASS_CLERIC
    },
    {
        "Use Skill",
        "Use an active character skill.",
        MENU_USE_SKILL,
        &useSkillMenu,
        MENU_CLASS_ALL
    },
    {
        "Search",
        "Search one adjacent tile for overlooked supplies.",
        MENU_SEARCH,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Disable Device",
        "Disarm a discovered adjacent trap.",
        MENU_DISABLE_DEVICE_TARGET,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Cut Free",
        "Use a physical attack to escape a web.",
        MENU_CUT_FREE,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Escape Grab",
        "Use a standard action to break a monster's hold.",
        MENU_ESCAPE_GRAB,
        nullptr,
        MENU_CLASS_ALL
    },
    { "Bull Rush", "Spend a standard action to push an adjacent enemy.",
      MENU_BULL_RUSH, nullptr, MENU_CLASS_ALL },
    {
        "Dismiss Illusions",
        "Will DC 20; spend a standard action to dismiss Aboleth images.",
        MENU_DISMISS_ILLUSIONS,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Burn Web",
        "Ignite this web with a flaming weapon.",
        MENU_IGNITE_WEB,
        nullptr,
        MENU_CLASS_ALL
    },
{
    "Inspect",
    "Examine a creature's condition.",
    MENU_INSPECT,
    nullptr,
    MENU_CLASS_ALL
},
{
    "Special Ability",
    "Use one of your class abilities.",
    MENU_SPECIAL_ABILITY,
    &fighterSpecialMenu,
    MENU_CLASS_FIGHTER
},
{
    "Special Ability",
    "Use one of your class abilities.",
    MENU_SPECIAL_ABILITY,
    &rogueSpecialMenu,
    MENU_CLASS_ROGUE
},
{
    "Special Ability",
    "Use one of your class abilities.",
    MENU_SPECIAL_ABILITY,
    &clericSpecialMenu,
    MENU_CLASS_CLERIC
},
{
    "Special Ability",
    "Use one of your class abilities.",
    MENU_SPECIAL_ABILITY,
    &wizardSpecialMenu,
    MENU_CLASS_WIZARD
},
{
    "Use Item",
    "Use an item from your inventory.",
    MENU_USE_ITEM,
    &useItemMenu,
    MENU_CLASS_ALL
},
    {
        "Double Move",
        "Use your standard action to move again.",
        MENU_DOUBLE_MOVE,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Total Defense",
        "Gain +4 AC until your next turn.",
        MENU_TOTAL_DEFENSE,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "Delay",
        "Act later in the initiative order.",
        MENU_DELAY,
        nullptr,
        MENU_CLASS_ALL
    },
    {
        "End Turn",
        "End your current turn.",
        MENU_END_TURN,
        nullptr,
        MENU_CLASS_ALL
    },
    {
    "Character",
    "View character information.",
    MENU_CHARACTER,
        &characterMenu,
        MENU_CLASS_ALL
    },
    {
    "Game",
    "Game options.",
    MENU_GAME,
        &gameMenu,
        MENU_CLASS_ALL
    }
};

const Menu mainMenu =
{
    "Menu",
    combatMenuItems,
    sizeof(combatMenuItems) / sizeof(MenuItem)
};

void openMenu(const Menu* menu)
{
    if (menu == nullptr)
        return;

    Character* character = getMenuCharacter();
    if (menu == &mainMenu && character != nullptr &&
        (character->health.currentHP <= 0 ||
         character->state == STATE_UNCONSCIOUS))
    {
        menu = &defeatedMenu;
    }

    menuState.menuStack[0] = menu;
    menuState.depth = 1;
    menuState.cursorIndex = 0;
    menuState.previousCursorIndex = 0;
    menuState.firstVisibleIndex = 0;
    menuState.isOpen = true;

    suppressMenuInputUntilRelease();
    requestMenuRedraw();
}

void openMultiplayerMenu()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::socialPartiesEnabled()){pfme::runtime::openNativePartyMenu();return;}
#endif
    rebuildMultiplayerStatusMenu();
    openMenu(&multiplayerMenu);
}

void openMultiplayerTravelInviteMenu()
{
    const MultiplayerActivityType activityType =
        getPendingMultiplayerTravelType();
    snprintf(multiplayerTravelBody, sizeof(multiplayerTravelBody),
             "%s is entering %s.\nJoin them?",
             getPendingMultiplayerTravelHostName(),
             activityType == MultiplayerActivityType::DUNGEON
                ? "a Dungeon" : "the Forest");
    openMenu(&multiplayerTravelMenu);
}

void openResistEnergyMenu()
{
    openMenu(&resistEnergyMenu);
}

bool pushMenu(const Menu* menu)
{
    if (menu == nullptr ||
        menuState.depth >=
            sizeof(menuState.menuStack) / sizeof(menuState.menuStack[0]))
    {
        return false;
    }

    menuState.menuStack[menuState.depth++] = menu;
    menuState.cursorIndex = 0;
    menuState.previousCursorIndex = 0;
    menuState.firstVisibleIndex = 0;
    suppressMenuInputUntilRelease();
    requestMenuRedraw();
    return true;
}

void closeMenu()
{
    menuState.depth = 0;
    menuState.cursorIndex = 0;
    menuState.firstVisibleIndex = 0;
    menuState.isOpen = false;

    suppressMenuInputUntilRelease();

    backgroundNeedsRedraw = true;

    redrawType = REDRAW_FULL;
    needsRedraw = true;
}

void openDungeonEntryMenu()
{
    // Town only opens this selector for an unfinished run. Keep the helper
    // defensive so a completed/stale run cannot gain a Resume option.
    if (!hasResumableDungeon(dungeon))
    {
        enterDungeon();
        return;
    }

    openMenu(&dungeonEntryMenu);
}

void updateMenu()
{
    // Reserved for future menu animation.
}

void requestMenuRedraw(MenuRedrawType redraw)
{
    menuState.redrawType = redraw;
    needsRedraw = true;
}

void menuCursorDown()
{
    const Menu* menu = getCurrentMenu();

    if (menu == nullptr)
        return;

    uint8_t visibleCount = getVisibleItemCount(menu);

    // Already at the bottom.
    if (menuState.cursorIndex >= visibleCount - 1)
        return;

    menuState.previousCursorIndex = menuState.cursorIndex;
    menuState.cursorIndex++;

    // Keep the complete menu frame self-contained. Native observers can
    // repaint the world between inputs, so relying on untouched display RAM
    // leaves unrelated rows missing after a selection change.
    if (menuState.cursorIndex >=
        menuState.firstVisibleIndex + MENU_VISIBLE_ITEMS)
    {
        menuState.firstVisibleIndex++;
    }

    requestMenuRedraw();
}
void menuCursorUp()
{
    // Already at the top.
    if (menuState.cursorIndex == 0)
        return;

    menuState.previousCursorIndex = menuState.cursorIndex;
    menuState.cursorIndex--;

    if (menuState.cursorIndex < menuState.firstVisibleIndex)
    {
        menuState.firstVisibleIndex--;
    }

    requestMenuRedraw();
}

void menuActivate()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::activateNativePartyMenu())return;
#endif
    const Menu* menu = getCurrentMenu();

    if (menu == nullptr)
        return;

    const MenuItem* item =
        getVisibleMenuItem(menu, menuState.cursorIndex);

    if (item == nullptr)
        return;

    //--------------------------------------------------
    // Open submenu
    //--------------------------------------------------

    #ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(item->action==MENU_MULTIPLAYER && pfme::runtime::socialPartiesEnabled()){
        pfme::runtime::openNativePartyMenu();return;
    }
#endif
    if (item->child != nullptr)
    {
        if (item->action == MENU_CAST_SPELL)
        {
            Character* character = getMenuCharacter();

            if (character == nullptr)
                return;

            rebuildSpellMenu(*character);

            if (spellMenu.itemCount == 0)
            {
                setGameMessage("No supported spells known.");
                playSound(SoundEffect::SPELL_FAIL);
                return;
            }
        }

        if (item->action == MENU_MULTIPLAYER_NEARBY)
            rebuildNearbyPlayersMenu();
        else if (item->action == MENU_MULTIPLAYER_STATUS)
            rebuildMultiplayerStatusMenu();

        pushMenu(item->child);
        return;
    }

    //--------------------------------------------------
    // Execute action
    //--------------------------------------------------

    if (activateSaveMenuAction(item->action))
        return;

    switch (item->action)
    {
        case MENU_RIDDLE_ANSWER:
            answerActiveBertramRiddle(menuState.cursorIndex);
            break;

        case MENU_RIDDLE_RETRY_PAY:
            payBertramRiddleRetry();
            break;

        case MENU_RIDDLE_RETRY_CAT:
            startBertramCatRetry();
            break;

        case MENU_RIDDLE_RETRY_LEAVE:
            menuCancel();
            break;

        case MENU_MELEE_ATTACK:

            closeMenu();
            if (combat.active)
                beginPlayerAttack(COMBAT_ATTACK_MELEE);
            else
                beginOutOfCombatAttack(COMBAT_ATTACK_MELEE);
            break;

        case MENU_RANGED_ATTACK:

            closeMenu();
            if (combat.active)
                beginPlayerAttack(COMBAT_ATTACK_RANGED);
            else
                beginOutOfCombatAttack(COMBAT_ATTACK_RANGED);
            break;

        case MENU_SEVER_HYDRA_HEAD:
            closeMenu();
            beginPlayerSeverHydraHead();
            break;

        case MENU_CAUTERIZE_HYDRA_STUMP:
            closeMenu();
            beginPlayerCauterizeHydraStump();
            break;

        case MENU_CAUTERIZE_HYDRA_SPELL:
        {
            Character* character = getMenuCharacter();
            if (character == nullptr) break;
            rebuildHydraCauterySpellMenu(*character);
            if (hydraCauterySpellMenu.itemCount == 0) {
                setGameMessage("No fire or acid spell available.");
                break;
            }
            pushMenu(&hydraCauterySpellMenu);
            break;
        }

        case MENU_CAST_ABILITY:

            closeMenu();
            beginPlayerAbility(item->abilityID);
            break;

        case MENU_RESIST_FIRE:
        case MENU_RESIST_COLD:
        case MENU_RESIST_ELECTRICITY:
        case MENU_RESIST_ACID:
        {
            DamageType type = DAMAGE_FIRE;
            if (item->action == MENU_RESIST_COLD)
                type = DAMAGE_COLD;
            else if (item->action == MENU_RESIST_ELECTRICITY)
                type = DAMAGE_ELECTRIC;
            else if (item->action == MENU_RESIST_ACID)
                type = DAMAGE_ACID;

            closeMenu();
            continuePlayerAbilityWithDamageType(type);
            break;
        }

        case MENU_RESIST_CANCEL:
            cancelPlayerAbility();
            closeMenu();
            break;

        case MENU_INSPECT:

            closeMenu();
            beginInspection();
            break;

        case MENU_SEARCH:
            closeMenu();
            beginSearchTargeting();
            break;

        case MENU_DISABLE_DEVICE_TARGET:
            closeMenu();
            beginDisableDeviceTargeting();
            break;

        case MENU_SEARCH_DISARM_NOW:
            closeMenu();
            beginOfferedDisarm();
            break;

        case MENU_SEARCH_LEAVE:
            closeMenu();
            break;

        case MENU_POWER_ATTACK:
        {
            closeMenu();

            Entity* fighter = getActiveMapPlayer();

            if (fighter != nullptr)
            {
                togglePowerAttack(*fighter);
            }
            else
            {
                setGameMessage("Power Attack unavailable.");
                playSound(SoundEffect::ERROR);
            }

            break;
        }

        case MENU_CHANNEL_ENERGY:
        {
            closeMenu();
            beginChannelEnergyPreview();
            break;
        }

        case MENU_TURN_UNDEAD:
            closeMenu();
            beginPlayerAbility(ABILITY_TURN_UNDEAD);
            break;

        case MENU_SKILL_ACROBATICS:
        case MENU_SKILL_DISABLE_DEVICE:
        case MENU_SKILL_INTIMIDATE:
        case MENU_SKILL_PERCEPTION:
        case MENU_SKILL_STEALTH:
        case MENU_SKILL_CLIMB:
        {
            Skill skill = SKILL_ACROBATICS;
            if (item->action == MENU_SKILL_DISABLE_DEVICE)
                skill = SKILL_DISABLE_DEVICE;
            else if (item->action == MENU_SKILL_INTIMIDATE)
                skill = SKILL_INTIMIDATE;
            else if (item->action == MENU_SKILL_PERCEPTION)
                skill = SKILL_PERCEPTION;
            else if (item->action == MENU_SKILL_STEALTH)
                skill = SKILL_STEALTH;
            else if (item->action == MENU_SKILL_CLIMB)
                skill = SKILL_CLIMB;

            closeMenu();
            if (skill == SKILL_DISABLE_DEVICE)
                beginDisableDeviceTargeting();
            else
                useSkill(skill);
            break;
        }

        case MENU_SKILL_BACK:
            menuCancel();
            break;

        case MENU_JUMP_DOWN:
            closeMenu();
            useElevationJumpDown();
            break;

        case MENU_GEAR_HEMP: case MENU_GEAR_SILK: case MENU_GEAR_HOOK:
        case MENU_GEAR_PITON: case MENU_GEAR_LADDER: case MENU_GEAR_PLANK:
        case MENU_GEAR_CHALK: case MENU_GEAR_FISH: case MENU_GEAR_RECOVER:
        case MENU_GEAR_RESCUE: case MENU_GEAR_WEDGE:
        {
            const auto action = static_cast<TerrainGearAction>(item->action - MENU_GEAR_HEMP);
            closeMenu();
            useFacingTerrainGear(action);
            break;
        }
        case MENU_FLY_ASCEND:
        case MENU_FLY_DESCEND:
        case MENU_FLY_LAND:
        {
            const uint8_t flightAction = item->action == MENU_FLY_ASCEND ? 0 :
                item->action == MENU_FLY_DESCEND ? 1 : 2;
            closeMenu();
            useFlightAction(flightAction);
            break;
        }

        case MENU_CUT_FREE:
            closeMenu();
            cutFreeFromWeb();
            break;

        case MENU_ESCAPE_GRAB:
            closeMenu();
            escapeAberrationGrab();
            break;
        case MENU_BULL_RUSH:
            closeMenu();
            beginPlayerAbility(ABILITY_BULL_RUSH);
            break;

        case MENU_DISMISS_ILLUSIONS:
            closeMenu();
            dismissAbolethImages();
            break;

        case MENU_IGNITE_WEB:
            closeMenu();
            igniteWeb();
            break;

        case MENU_CHEST_PICK_LOCK:
            pickLockedChest();
            break;

        case MENU_CHEST_FORCE_OPEN:
            forceOpenLockedChest();
            break;

        case MENU_CHEST_BACK:
            menuCancel();
            break;

        case MENU_RIDDLE_DOOR_PICK_LOCK:
            pickRiddlemanDoorLock();
            break;

        case MENU_RIDDLE_DOOR_BACK:
            menuCancel();
            break;

        case MENU_FOUNTAIN_DRINK:
            drinkFromFountain();
            break;

        case MENU_FOUNTAIN_BACK:
            menuCancel();
            break;

        case MENU_USE_ITEM:
        case MENU_INVENTORY:

            closeMenu();
            openPlayerInventoryMenu();
            break;

        case MENU_TRADE_ITEMS:
            break;

        case MENU_EQUIPMENT:

            closeMenu();
            openPlayerInventoryMenu();
            break;

        case MENU_SKILLS:

            closeMenu();
            openCharacterView(CHARACTER_VIEW_SKILLS);
            break;

        case MENU_QUESTS:

            closeMenu();
            openCharacterView(CHARACTER_VIEW_QUESTS);
            break;

        case MENU_DOUBLE_MOVE:

            closeMenu();
            beginDoubleMove();
            break;

        case MENU_TOTAL_DEFENSE:

            closeMenu();
            beginTotalDefense();
            break;

        case MENU_CHARACTER_SHEET:

            closeMenu();
            openCharacterSheet();
            break;

        case MENU_RETURN_TO_TOWN:

            closeMenu();

            if (isMultiplayerExplorationActive() ||
                isMultiplayerActivityLoading())
            {
                leaveMultiplayerActivity();
                break;
            }

            // Town owns the persistent player character. Preserve changes
            // made to the map entity before returning home to rest or save.
            {
                Character* currentCharacter = getMenuCharacter();

                // Returning home after a defeat revives the character just
                // enough to use the existing town healing/rest flow. Keep
                // conditions and every other persistent character field.
                if (currentCharacter != nullptr &&
                    (currentCharacter->health.currentHP <= 0 ||
                     currentCharacter->state == STATE_UNCONSCIOUS))
                {
                    currentCharacter->health.currentHP = 1;
                    updateCharacterStateFromHP(*currentCharacter);
                }

                if (currentCharacter != nullptr && currentCharacter != &player)
                    player = *currentCharacter;
            }

            if (gameState == GAME_DUNGEON)
            {
                updateCurrentDungeonRoomCompletion(dungeon);
                if (!suspendDungeonRun(dungeon))
                {
                    setGameMessage("Could not leave room.");
                    break;
                }

                // Final-encounter victory becomes a completed run only when
                // the player has safely returned to town.
                markDungeonCompletedOnTownReturn(dungeon);
            }
            else
            {
                // Leaving a non-dungeon encounter is not combat victory.
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
                if(pfme::runtime::nativeRoomsActive()) {
                    if(!pfme::runtime::leaveNativeRoom(dungeon)){setGameMessage("Wait for combat to end.");break;}
                } else
#endif
                abortCombat();
            }

            gameState = GAME_TOWN;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            pfme::runtime::nativePartyReturnedToTown();
#endif
            townSelection = TOWN_STAY_HOME;

            redrawType = REDRAW_FULL;
            needsRedraw = true;

            break;

        case MENU_TOGGLE_AUDIO:
            setAudioMuted(!isAudioMuted());
            saveGameSettings();
            menuState.redrawType = MENU_REDRAW_VISIBLE_ITEMS;
            needsRedraw = true;
            setGameMessage(isAudioMuted() ? "Audio muted." : "Audio enabled.");
            break;

        case MENU_TOGGLE_ENCODER_ROTATION:
            setEncoderRotationInverted(!isEncoderRotationInverted());
            saveGameSettings();
            menuState.redrawType = MENU_REDRAW_VISIBLE_ITEMS;
            needsRedraw = true;
            setGameMessage(
                isEncoderRotationInverted()
                    ? "Encoder rotation inverted."
                    : "Encoder rotation normal.");
            break;

        case MENU_MULTIPLAYER_HOST:
            closeMenu();
            if (!multiplayerSession.hostSession(millis()))
                setGameMessage("Unable to host multiplayer.");
            break;

        case MENU_MULTIPLAYER_JOIN_PLAYER:
        {
            const uint8_t selected = menuState.cursorIndex;
            const bool requested = selected < nearbyPlayersMenu.itemCount &&
                multiplayerSession.joinNearby(
                    nearbyPlayerLookup[selected], millis());
            closeMenu();
            if (!requested) setGameMessage("Unable to join that party.");
            break;
        }

        case MENU_MULTIPLAYER_LEAVE:
            closeMenu();
            multiplayerSession.leaveSession();
            break;

        case MENU_MULTIPLAYER_BACK:
            menuCancel();
            break;

        case MENU_MULTIPLAYER_TRAVEL_JOIN:
            closeMenu();
            acceptPendingMultiplayerTravel();
            break;

        case MENU_MULTIPLAYER_TRAVEL_DECLINE:
            closeMenu();
            declinePendingMultiplayerTravel();
            break;

        case MENU_DUNGEON_RESUME:
            closeMenu();
            if (!requestMultiplayerTravel(
                    MultiplayerActivityType::DUNGEON))
                enterDungeon();
            break;

        case MENU_DUNGEON_START_NEW_NO:
            // The confirmation is a child of the dungeon submenu, so popping
            // it restores that submenu with the retained run untouched.
            menuCancel();
            break;

        case MENU_DUNGEON_START_NEW_YES:
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if(pfme::runtime::socialPartiesEnabled() && !pfme::runtime::resetNativePartyAdventure())break;
#endif
            closeMenu();
            resetDungeonRun(dungeon);
            if (!requestMultiplayerTravel(
                    MultiplayerActivityType::DUNGEON))
                enterDungeon();
            break;

        case MENU_DUNGEON_BACK:
            closeMenu();
            break;

        case MENU_SHADY_BUY: shadyBuyMenu(); break;
        case MENU_SHADY_SELL: openMerchantSellMenu(MERCHANT_SHADY); break;
        case MENU_SHADY_WEAPON: shadySelectMenu(0); break;
        case MENU_SHADY_ARMOR: shadySelectMenu(1); break;
        case MENU_SHADY_SHIELD: shadySelectMenu(2); break;
        case MENU_SHADY_LEAVE: closeMenu(); break;
        case MENU_SHADY_BUY_ITEM: shadyBuy(menuState.cursorIndex); break;
        case MENU_SHADY_ITEM: shadyChooseItem(menuState.cursorIndex); break;
        case MENU_SHADY_OPTION: shadyChooseUpgrade(menuState.cursorIndex); break;
        case MENU_SHADY_CONFIRM: shadyConfirm(true); break;
        case MENU_SHADY_CANCEL: shadyConfirm(false); break;
        case MENU_SHOP_BUY:
            openShopBuyMenu();
            break;

        case MENU_SHOP_SELL:
            openShopSellMenu();
            break;

        case MENU_SHOP_LEAVE:
            closeMenu();
            break;

        case MENU_SHOP_BUY_ITEM:
            buyShopItem(menuState.cursorIndex);
            break;

        case MENU_SHOP_SELL_ITEM:
            reviewShopSale(menuState.cursorIndex);
            break;

        case MENU_SHOP_CONFIRM_ONE:
            confirmShopSale(false);
            break;

        case MENU_SHOP_CONFIRM_ALL:
            confirmShopSale(true);
            break;

        case MENU_SHOP_CONFIRM_CANCEL:
            cancelShopSale();
            break;

        case MENU_SHOP_EQUIP_YES:
            completeShopEquipPrompt(true);
            break;

        case MENU_SHOP_EQUIP_NO:
            completeShopEquipPrompt(false);
            break;

        case MENU_END_TURN:

            closeMenu();

            endPlayerTurn();

            break;

        default:
            break;
    }
}
void menuCancel()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::cancelNativePartyMenu())return;
#endif
    if (cancelShopEquipPrompt(getCurrentMenu()))
        return;

    if (getCurrentMenu() == &resistEnergyMenu)
    {
        cancelPlayerAbility();
        closeMenu();
        return;
    }

    if (menuState.depth > 1)
    {
        menuState.depth--;

        menuState.cursorIndex = 0;
        menuState.previousCursorIndex = 0;
        menuState.firstVisibleIndex = 0;

        suppressMenuInputUntilRelease();
        requestMenuRedraw();
    }
    else
    {
        closeMenu();
    }
}
static void drawMenuWindow()
{
    // Main window
    tft.fillRect(
        MENU_X,
        MENU_Y,
        MENU_WIDTH,
        MENU_HEIGHT,
        MENU_BG);

    tft.drawRect(
        MENU_X,
        MENU_Y,
        MENU_WIDTH,
        MENU_HEIGHT,
        MENU_BORDER);

    //--------------------------------------------------
    // Header
    //--------------------------------------------------

    tft.fillRect(
        MENU_X,
        MENU_Y,
        MENU_WIDTH,
        MENU_HEADER_HEIGHT,
        MENU_HEADER_BG);

    //--------------------------------------------------
    // Description
    //--------------------------------------------------

    int descriptionY =
        MENU_Y +
        MENU_HEIGHT -
        MENU_FOOTER_HEIGHT -
        MENU_DESCRIPTION_HEIGHT;

    tft.drawLine(
        MENU_X,
        descriptionY,
        MENU_X + MENU_WIDTH,
        descriptionY,
        MENU_BORDER);

    //--------------------------------------------------
    // Footer
    //--------------------------------------------------

    int footerY =
        MENU_Y +
        MENU_HEIGHT -
        MENU_FOOTER_HEIGHT;

    tft.fillRect(
        MENU_X,
        footerY,
        MENU_WIDTH,
        MENU_FOOTER_HEIGHT,
        MENU_HEADER_BG);

    tft.drawLine(
        MENU_X,
        footerY,
        MENU_X + MENU_WIDTH,
        footerY,
        MENU_BORDER);
}

static void drawWrappedMenuText(
    const char* text,
    int left,
    int top,
    int right,
    int bottom)
{
    if (text == nullptr || text[0] == '\0' || top >= bottom) return;

    constexpr int CHARACTER_WIDTH = 6;
    constexpr int LINE_HEIGHT = 8;
    int x = left;
    int y = top;

    tft.setTextColor(MENU_TEXT, MENU_BG);
    tft.setTextSize(1);
    tft.setTextWrap(false);
    tft.setCursor(x, y);

    while (*text != '\0' && y + LINE_HEIGHT <= bottom)
    {
        if (*text == '\n')
        {
            ++text;
            x = left;
            y += LINE_HEIGHT;
            tft.setCursor(x, y);
            continue;
        }

        while (*text == ' ') ++text;
        if (*text == '\0') break;
        if (*text == '\n') continue;

        const char* word = text;
        uint16_t wordLength = 0;
        while (word[wordLength] != '\0' &&
               word[wordLength] != ' ' &&
               word[wordLength] != '\n')
        {
            ++wordLength;
        }

        const int leadingSpace = x == left ? 0 : CHARACTER_WIDTH;
        if (x != left &&
            x + leadingSpace + wordLength * CHARACTER_WIDTH > right)
        {
            x = left;
            y += LINE_HEIGHT;
            if (y + LINE_HEIGHT > bottom) break;
            tft.setCursor(x, y);
        }
        else if (leadingSpace != 0)
        {
            tft.write(' ');
            x += CHARACTER_WIDTH;
        }

        for (uint16_t index = 0; index < wordLength; ++index)
        {
            if (x + CHARACTER_WIDTH > right)
            {
                x = left;
                y += LINE_HEIGHT;
                if (y + LINE_HEIGHT > bottom)
                {
                    tft.setTextWrap(true);
                    return;
                }
                tft.setCursor(x, y);
            }
            tft.write(static_cast<uint8_t>(word[index]));
            x += CHARACTER_WIDTH;
        }
        text += wordLength;
    }

    // Restore the display's normal wrapping state for non-menu drawing.
    tft.setTextWrap(true);
}

static void drawMenuBody(const Menu* menu)
{
    if (menu == nullptr || menu->bodyText == nullptr ||
        menu->bodyText[0] == '\0' || menu->bodyHeight == 0) return;

    drawWrappedMenuText(
        menu->bodyText,
        MENU_X + MENU_PADDING,
        MENU_Y + MENU_HEADER_HEIGHT + 5,
        MENU_X + MENU_WIDTH - MENU_PADDING,
        getMenuListY(menu));
}

static void drawMenuItems()
{
    const Menu* menu = getCurrentMenu();

    if (menu == nullptr)
        return;

    uint8_t visibleCount = getVisibleItemCount(menu);

    uint8_t rows =
        min((uint8_t)MENU_VISIBLE_ITEMS,
            (uint8_t)(visibleCount - menuState.firstVisibleIndex));

    for (uint8_t row = 0; row < rows; row++)
    {
        bool highlighted =
            (menuState.firstVisibleIndex + row ==
             menuState.cursorIndex);

        drawMenuItem(row, highlighted);
    }
}

static void drawMenuItem(uint8_t row, bool highlighted)
{
    tft.setTextSize(1);
    const Menu* menu = getCurrentMenu();

    if (menu == nullptr)
        return;

    const MenuItem* item =
        getVisibleMenuItem(
            menu,
            menuState.firstVisibleIndex + row);

    if (item == nullptr)
        return;

    int y =
        getMenuListY(menu) +
        row * MENU_LINE_HEIGHT;

    //--------------------------------------------------
    // Row background
    //--------------------------------------------------

    tft.fillRect(
        MENU_X + 1,
        y,
        MENU_WIDTH - 2,
        MENU_LINE_HEIGHT,
        highlighted ? MENU_HIGHLIGHT : MENU_BG);

    //--------------------------------------------------
    // Cursor
    //--------------------------------------------------

    if (highlighted)
    {
        tft.setTextColor(MENU_CURSOR);

        tft.setCursor(
            MENU_CURSOR_X,
            y + 3);

        tft.print(">");
    }

    //--------------------------------------------------
    // Text
    //--------------------------------------------------

    tft.setTextColor(
    MENU_TEXT,
    highlighted ? MENU_HIGHLIGHT : MENU_BG);

    tft.setCursor(
        MENU_TEXT_X,
        y + 3);

    tft.print(item->title);

    const char* optionState = nullptr;
    if (item->action == MENU_TOGGLE_AUDIO)
        optionState = isAudioMuted() ? "On" : "Off";
    else if (item->action == MENU_TOGGLE_ENCODER_ROTATION)
        optionState = isEncoderRotationInverted() ? "On" : "Off";

    if (optionState != nullptr)
    {
        constexpr int CHARACTER_WIDTH = 6;
        const int optionWidth = static_cast<int>(
            std::strlen(optionState)) * CHARACTER_WIDTH;

        tft.setCursor(
            MENU_X + MENU_WIDTH - MENU_PADDING - optionWidth,
            y + 3);
        tft.print(optionState);
    }
}

static void drawMenuList()
{
    const Menu* menu = getCurrentMenu();
    int listY = getMenuListY(menu);

    const int descriptionY = MENU_Y + MENU_HEIGHT -
        MENU_FOOTER_HEIGHT - MENU_DESCRIPTION_HEIGHT;
    int listHeight = max(0, descriptionY - listY);

    //--------------------------------------------------
    // Clear the list area
    //--------------------------------------------------

    tft.fillRect(
        MENU_X + 1,
        listY,
        MENU_WIDTH - 2,
        listHeight,
        MENU_BG);

    //--------------------------------------------------
    // Draw every visible row
    //--------------------------------------------------

    drawMenuItems();
}

static void drawDescription(const MenuItem* item)
{
    if (item == nullptr)
        return;

    int descriptionY =
        MENU_Y +
        MENU_HEIGHT -
        MENU_FOOTER_HEIGHT -
        MENU_DESCRIPTION_HEIGHT;

    //--------------------------------------------------
    // Clear description area
    //--------------------------------------------------

    tft.fillRect(
        MENU_X + 1,
        descriptionY + 1,
        MENU_WIDTH - 2,
        MENU_DESCRIPTION_HEIGHT - 2,
        MENU_BG);

    //--------------------------------------------------
    // Description text
    //--------------------------------------------------

    const Menu* menu = getCurrentMenu();
    const char* description = item->description;

    if (menu != nullptr && menu->statusText != nullptr &&
        menu->statusText[0] != '\0')
    {
        description = menu->statusText;
    }

    const int descriptionBottom =
        descriptionY + MENU_DESCRIPTION_HEIGHT - 2;
    char costText[64] = {};
    Character* character = getMenuCharacter();
    if (item->action == MENU_CAST_ABILITY && character != nullptr &&
        formatSpellMenuCostText(
            *character, item->abilityID, costText, sizeof(costText)))
    {
        const int costHeight = std::strchr(costText, '\n') == nullptr ? 8 : 16;
        const int costTop = descriptionBottom - costHeight;
        drawWrappedMenuText(
            description,
            MENU_X + MENU_PADDING,
            descriptionY + 6,
            MENU_X + MENU_WIDTH - MENU_PADDING,
            costTop);
        drawWrappedMenuText(
            costText,
            MENU_X + MENU_PADDING,
            costTop,
            MENU_X + MENU_WIDTH - MENU_PADDING,
            descriptionBottom);
        return;
    }

    drawWrappedMenuText(
        description,
        MENU_X + MENU_PADDING,
        descriptionY + 6,
        MENU_X + MENU_WIDTH - MENU_PADDING,
        descriptionBottom);
}

static void drawMenuSelection()
{
    uint8_t oldRow =
        menuState.previousCursorIndex -
        menuState.firstVisibleIndex;

    uint8_t newRow =
        menuState.cursorIndex -
        menuState.firstVisibleIndex;

    drawMenuItem(oldRow, false);
    drawMenuItem(newRow, true);

    const Menu* menu = getCurrentMenu();

    if (menu == nullptr)
        return;

    const MenuItem* selected =
        getVisibleMenuItem(
            menu,
            menuState.cursorIndex);

    drawDescription(selected);
}

void drawMenu()
{
    if (!menuState.isOpen)
        return;

    const Menu* menu = getCurrentMenu();

    if (menu == nullptr)
        return;

    switch (menuState.redrawType)
    {
        case MENU_REDRAW_NONE:
            return;

        case MENU_REDRAW_SELECTION:
        {
            drawMenuSelection();
            menuState.redrawType = MENU_REDRAW_NONE;
            return;
        }

        case MENU_REDRAW_VISIBLE_ITEMS:
        {
            drawMenuList();

            const MenuItem* selected =
                getVisibleMenuItem(
                    menu,
                    menuState.cursorIndex);

            drawDescription(selected);
            menuState.redrawType = MENU_REDRAW_NONE;
            return;
        }

        case MENU_REDRAW_FULL:
            break;
    }

    //--------------------------------------------------
    // Full menu redraw
    //--------------------------------------------------

    drawMenuWindow();
    drawMenuBody(menu);
    drawMenuItems();

    //--------------------------------------------------
    // Title
    //--------------------------------------------------

    tft.setTextColor(MENU_TEXT);
    tft.setTextSize(2);

    tft.setCursor(
        MENU_X + MENU_PADDING,
        MENU_Y + 4);

    tft.print(menu->title);

    if (menu->headerText != nullptr && menu->headerText[0] != '\0')
    {
        tft.setTextSize(1);
        tft.setCursor(MENU_X + 120, MENU_Y + 8);
        tft.print(menu->headerText);
    }

      if (isShadyFellowRootMenu(menu))
      {
          drawSpriteTransparent(MENU_X + MENU_WIDTH - SHADY_FELLOW_PORTRAIT_SIZE - 2,
                                MENU_Y, shadyFellowPortrait,
                                SHADY_FELLOW_PORTRAIT_SIZE,
                                SHADY_FELLOW_PORTRAIT_SIZE);
      }

    //--------------------------------------------------
    // Description
    //--------------------------------------------------

    const MenuItem* selected =
        getVisibleMenuItem(menu, menuState.cursorIndex);

    drawDescription(selected);

    //--------------------------------------------------
    // Footer
    //--------------------------------------------------

    tft.setTextSize(1);

    int footerY =
        MENU_Y +
        MENU_HEIGHT -
        MENU_FOOTER_HEIGHT +
        5;

    tft.setCursor(
        MENU_X + MENU_PADDING,
        footerY);

    tft.print("A Select");

    tft.setCursor(
        MENU_X + 140,
        footerY);

    tft.print("B Back");
    menuState.redrawType = MENU_REDRAW_NONE;
}


bool isMenuItemVisible(MenuAction action)
{
    if (action == MENU_TERRAIN_GEAR ||
        (action >= MENU_GEAR_HEMP && action <= MENU_GEAR_WEDGE)) {
        const Character* character = getMenuCharacter();
        if (gameState != GAME_DUNGEON || !character ||
            (combat.active && !isPlayerCombatTurn())) return false;
        switch (action) {
            case MENU_GEAR_HEMP: return hasItem(*character, ITEM_ROPE);
            case MENU_GEAR_SILK: return hasItem(*character, ITEM_SILK_ROPE);
            case MENU_GEAR_HOOK: return hasItem(*character, ITEM_GRAPPLING_HOOK);
            case MENU_GEAR_PITON: return hasItem(*character, ITEM_PITON) &&
                                        hasItem(*character, ITEM_HAMMER);
            case MENU_GEAR_LADDER: return hasItem(*character, ITEM_LADDER);
            case MENU_GEAR_PLANK: return hasItem(*character, ITEM_WOODEN_PLANK);
            case MENU_GEAR_CHALK: return hasItem(*character, ITEM_CHALK);
            case MENU_GEAR_FISH: return hasItem(*character, ITEM_FISHING_POLE);
            case MENU_GEAR_WEDGE: return hasItem(*character, ITEM_IRON_SPIKES);
            case MENU_GEAR_RESCUE: return hasCondition(*character, CONDITION_PIT_BOTTOM);
            default: return true;
        }
    }
    if (action >= MENU_FLY_ASCEND && action <= MENU_FLY_LAND) {
        const Entity* player = getActiveMapPlayer();
        if (gameState != GAME_DUNGEON || !player || !canFly(*player))
            return false;
        if (action == MENU_FLY_DESCEND)
            return getFlightAltitudeLevels(*player) > 1;
        return action == MENU_FLY_ASCEND || isAirborne(*player);
    }
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive()) {
        if(action>=MENU_MULTIPLAYER && action<=MENU_MULTIPLAYER_TRAVEL_DECLINE)
            return pfme::runtime::socialPartiesEnabled() && action==MENU_MULTIPLAYER;
        if(action==MENU_DUNGEON_START_NEW || action==MENU_DUNGEON_START_NEW_YES)return pfme::runtime::canResetNativePartyAdventure();
        if(combat.active && action==MENU_RETURN_TO_TOWN)return false;
        if(combat.active && !isPlayerTurn() && action>=MENU_CHEST_PICK_LOCK && action<=MENU_RIDDLE_RETRY_LEAVE)return false;
    }
#endif
    Character* character = getMenuCharacter();

    if (character == nullptr)
        return false;

    if (isMultiplayerExplorationActive())
    {
        switch (action)
        {
            case MENU_NONE:
            case MENU_CHARACTER:
            case MENU_CHARACTER_SHEET:
            case MENU_INVENTORY:
            case MENU_EQUIPMENT:
            case MENU_SKILLS:
            case MENU_QUESTS:
            case MENU_CAST_SPELL:
            case MENU_CAST_ABILITY:
            case MENU_USE_SKILL:
            case MENU_SKILL_CLIMB:
            case MENU_SKILL_BACK:
            case MENU_BULL_RUSH:
            case MENU_SEARCH:
            case MENU_DISABLE_DEVICE_TARGET:
            case MENU_SEARCH_DISARM_NOW:
            case MENU_SEARCH_LEAVE:
            case MENU_RESIST_FIRE:
            case MENU_RESIST_COLD:
            case MENU_RESIST_ELECTRICITY:
            case MENU_RESIST_ACID:
            case MENU_RESIST_CANCEL:
            case MENU_CHANNEL_ENERGY:
            case MENU_GAME:
            case MENU_RETURN_TO_TOWN:
            case MENU_OPTIONS:
            case MENU_TOGGLE_AUDIO:
            case MENU_TOGGLE_ENCODER_ROTATION:
                break;
            case MENU_SPECIAL_ABILITY:
                if (character->characterClass == CLASS_CLERIC)
                    break;
                return false;
            default:
                return false;
        }
    }

    switch (action)
    {
        case MENU_BULL_RUSH:
            return isPlayerCombatTurn() && getCurrentCombatant() &&
                   canCharacterAct(*character) &&
                   !hasCondition(*character, CONDITION_PRONE) &&
                   !hasCondition(*character, CONDITION_ABERRATION_GRABBED) &&
                   canUseStandardAction(getCurrentCombatant()->turn);
        case MENU_ATTACK:
            return (isPlayerCombatTurn() ||
                    canPlayerAttackOutsideCombat(COMBAT_ATTACK_MELEE) ||
                    canPlayerAttackOutsideCombat(COMBAT_ATTACK_RANGED)) &&
                   canCharacterAct(*character) &&
                   (!combat.active ||
                    canUseStandardAction(getCurrentCombatant()->turn)) &&
                   (getEquippedMeleeWeapon(*character) != nullptr ||
                    getEquippedRangedWeapon(*character) != nullptr);

        case MENU_MELEE_ATTACK:
            return (isPlayerCombatTurn() ||
                    canPlayerAttackOutsideCombat(COMBAT_ATTACK_MELEE)) &&
                   canCharacterAct(*character) &&
                   (!combat.active ||
                    canUseStandardAction(getCurrentCombatant()->turn)) &&
                   getEquippedMeleeWeapon(*character) != nullptr;

        case MENU_RANGED_ATTACK:
            return (isPlayerCombatTurn() ||
                    canPlayerAttackOutsideCombat(COMBAT_ATTACK_RANGED)) &&
                   canCharacterAct(*character) &&
                   (!combat.active ||
                    canUseStandardAction(getCurrentCombatant()->turn)) &&
                   getEquippedRangedWeapon(*character) != nullptr;

        case MENU_SEVER_HYDRA_HEAD:
        {
            if (!isPlayerCombatTurn() || !canCharacterAct(*character) ||
                !canUseStandardAction(getCurrentCombatant()->turn)) return false;
            const Weapon* weapon = getEquippedMeleeWeapon(*character);
            if (weapon == nullptr || weapon->damageType != DAMAGE_SLASHING)
                return false;
            uint8_t entityCount = 0;
            Entity* entities = getActiveMapEntities(entityCount);
            Entity* player = getCurrentCombatant();
            for (uint8_t i = 0; entities != nullptr && i < entityCount; ++i)
                if (entities[i].monsterID == MONSTER_HYDRA &&
                    entities[i].active && entities[i].revealedToPlayer &&
                    entities[i].character.state == STATE_ALIVE &&
                    firstLivingHydraHead(entities[i]) >= 0 &&
                    getEntityGridDistance(*player, entities[i]) <= 1)
                    return true;
            return false;
        }

        case MENU_CAUTERIZE_HYDRA_STUMP:
        {
            if (!isPlayerCombatTurn() || !canCharacterAct(*character) ||
                !canUseStandardAction(getCurrentCombatant()->turn)) return false;
            const ItemInstance& item = character->equipment.equipped[
                SLOT_MELEE_WEAPON];
            if (!hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING) &&
                !hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING_BURST))
                return false;
            uint8_t entityCount = 0;
            Entity* entities = getActiveMapEntities(entityCount);
            Entity* player = getCurrentCombatant();
            for (uint8_t i = 0; entities != nullptr && i < entityCount; ++i)
                if (entities[i].monsterID == MONSTER_HYDRA &&
                    entities[i].active && entities[i].revealedToPlayer &&
                    entities[i].character.state == STATE_ALIVE &&
                    firstHydraStump(entities[i]) >= 0 &&
                    getEntityGridDistance(*player, entities[i]) <= 1)
                    return true;
            return false;
        }

        case MENU_CAUTERIZE_HYDRA_SPELL:
        {
            if (!isPlayerCombatTurn() || !canCharacterAct(*character) ||
                !canUseStandardAction(getCurrentCombatant()->turn)) return false;
            uint8_t count = 0;
            Entity* entities = getActiveMapEntities(count);
            bool stump = false;
            for (uint8_t i = 0; entities != nullptr && i < count; ++i)
                stump |= entities[i].active && entities[i].revealedToPlayer &&
                    entities[i].monsterID == MONSTER_HYDRA &&
                    firstHydraStump(entities[i]) >= 0;
            if (!stump) return false;
            if (character->characterClass == CLASS_CLERIC) {
                for (uint16_t id = ABILITY_NONE + 1; id < ABILITY_MAX; ++id)
                    if (isHydraCauterySpell(static_cast<AbilityID>(id)) &&
                        getAbility(static_cast<AbilityID>(id))->type ==
                            ABILITY_DIVINE &&
                        getAbility(static_cast<AbilityID>(id))->level <=
                            getClericSpellAccessLevel(*character))
                        return true;
            } else {
                for (uint8_t i = 0;
                     i < character->magic.knownAbilityCount &&
                     i < MAX_KNOWN_ABILITIES;
                     ++i)
                    if (isHydraCauterySpell(
                            character->magic.knownAbilities[i])) return true;
            }
            return false;
        }

        case MENU_CAST_SPELL:
            return (isPlayerCombatTurn() ||
                    (!combat.active &&
                     (gameState == GAME_DUNGEON ||
                      gameState == GAME_FOREST))) &&
                   canCharacterAct(*character) &&
                   (!combat.active ||
                    !getCurrentCombatant()->turn.standardActionUsed) &&
                   hasSupportedKnownSpell(*character);

        case MENU_SPECIAL_ABILITY:
            if (character->characterClass == CLASS_FIGHTER)
            {
                return hasKnownAbilityInCategory(
                           *character,
                           ABILITY_CATEGORY_CLASS_FEATURE) &&
                       isMenuItemVisible(MENU_POWER_ATTACK);
            }

            return hasKnownAbilityInCategory(
                       *character, ABILITY_CATEGORY_CLASS_FEATURE) &&
                   (!combat.active ||
                    (isPlayerCombatTurn() &&
                     canUseStandardAction(getCurrentCombatant()->turn)));

        case MENU_POWER_ATTACK:
        {
            Entity* fighter = getActiveMapPlayer();

            return fighter != nullptr &&
                   &fighter->character == character &&
                   knowsAbility(*character, ABILITY_POWER_ATTACK) &&
                   canTogglePowerAttack(*fighter);
        }

        case MENU_CHANNEL_ENERGY:
        {
            if (character->characterClass != CLASS_CLERIC)
                return false;

            if (!combat.active)
                return true;

            Entity* combatant = getCurrentCombatant();

            return isPlayerCombatTurn() &&
                   combatant != nullptr &&
                   &combatant->character == character &&
                   canCharacterAct(*character) &&
                   !combatant->turn.standardActionUsed;
            }

        case MENU_TURN_UNDEAD:
        {
            Entity* cleric = getActiveMapPlayer();

            return cleric != nullptr &&
                   &cleric->character == character &&
                   knowsAbility(*character, ABILITY_TURN_UNDEAD) &&
                   combat.active &&
                   isPlayerCombatTurn() &&
                   getCurrentCombatant() == cleric &&
                   canCharacterAct(*character) &&
                   !cleric->turn.standardActionUsed;
        }

        case MENU_SEARCH:
            return (gameState == GAME_DUNGEON || gameState == GAME_FOREST) &&
                   (!combat.active ||
                    (isPlayerCombatTurn() && canCharacterAct(*character) &&
                     !getCurrentCombatant()->turn.standardActionUsed));
        case MENU_DISABLE_DEVICE_TARGET:
            return gameState == GAME_DUNGEON &&
                   (!combat.active ||
                    (isPlayerCombatTurn() && canCharacterAct(*character) &&
                     !getCurrentCombatant()->turn.standardActionUsed));
        case MENU_SEARCH_DISARM_NOW:
        case MENU_SEARCH_LEAVE:
            return true;
        case MENU_USE_SKILL:
            return (gameState == GAME_DUNGEON || gameState == GAME_FOREST) &&
                   (!combat.active ||
                    (isPlayerCombatTurn() && canCharacterAct(*character) &&
                     (!getCurrentCombatant()->turn.standardActionUsed ||
                      getCurrentCombatant()->turn.movementRemaining > 0)));

        case MENU_CUT_FREE:
        {
            Entity* entity = getActiveMapPlayer();
            return entity != nullptr && canCutFreeFromWeb(*entity) &&
                   (!combat.active ||
                    (isPlayerCombatTurn() &&
                     !entity->turn.standardActionUsed));
        }

        case MENU_ESCAPE_GRAB:
        {
            Entity* entity = getActiveMapPlayer();
            return entity != nullptr && canEscapeAberrationGrab(*entity) &&
                combat.active && isPlayerCombatTurn() &&
                !entity->turn.standardActionUsed;
        }

        case MENU_DISMISS_ILLUSIONS:
        {
            Entity* entity = getActiveMapPlayer();
            return entity != nullptr && combat.active &&
                isPlayerCombatTurn() && !entity->turn.standardActionUsed;
        }

        case MENU_IGNITE_WEB:
        {
            Entity* entity = getActiveMapPlayer();
            return entity != nullptr && canIgniteWeb(*entity) &&
                   (!combat.active ||
                    (isPlayerCombatTurn() &&
                     !entity->turn.standardActionUsed));
        }

        case MENU_USE_ITEM:
            return character->inventory.itemCount > 0 &&
                   (!combat.active ||
                    (isPlayerCombatTurn() &&
                     canCharacterAct(*character) &&
                     !getCurrentCombatant()->turn.standardActionUsed));

        case MENU_TRADE_ITEMS:
            return false;

        case MENU_DOUBLE_MOVE:
            return isPlayerCombatTurn() &&
                   character->state == STATE_ALIVE &&
                   canCharacterAct(*character) &&
                   canUseDoubleMove(getCurrentCombatant()->turn);

        case MENU_TOTAL_DEFENSE:
            return isPlayerCombatTurn() &&
                   canCharacterAct(*character) &&
                   !getCurrentCombatant()->turn.standardActionUsed &&
                   !getCurrentCombatant()->turn.moveActionUsed;

        case MENU_DELAY:
            return false;

        case MENU_END_TURN:
            return isPlayerCombatTurn();

        case MENU_RETURN_TO_TOWN:
            return gameState == GAME_FOREST || gameState == GAME_DUNGEON;

        case MENU_SAVE_GAME:
        case MENU_EXIT_TITLE:
            return false;

        case MENU_MULTIPLAYER_HOST:
        case MENU_MULTIPLAYER_NEARBY:
            return gameState == GAME_TOWN &&
                   multiplayerSession.isTransportReady() &&
                   !multiplayerSession.isActive() &&
                   !multiplayerSession.isJoining();

        case MENU_MULTIPLAYER_LEAVE:
            return multiplayerSession.isActive() ||
                   multiplayerSession.isJoining();

        default:
            return true;
    }
}

bool isMenuItemEnabled(MenuAction action)
{
    return isMenuItemVisible(action);
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "context_fields.h"
// MenuState is owned directly by ControllerState and borrowed by the adapter.
PFME_CONTEXT_FIELD(spellMenuItems);
PFME_CONTEXT_FIELD(spellMenu);
PFME_CONTEXT_FIELD(hydraCauterySpellMenu);
PFME_CONTEXT_FIELD(menuBodyScratch);
#endif
