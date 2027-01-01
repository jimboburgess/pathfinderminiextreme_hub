//
// Created by james on 7/12/2026.
//

#include "items.h"

#include <cstdio>
#include <cstring>

#include "characters.h"
#include "conditions.h"
#include "combat_rules.h"
#include "data/dice.h"
#include "dungeon/aberrationabilities.h"

const Item itemDatabase[] =
{
	// None
	{ "None", ITEMTYPE_NONE, 0, 0, 0, ICON_NONE, false, false, RARITY_COMMON, THEME_ANY, "" },

	//======================================================
	// Simple Melee Weapons
	//======================================================
{ "Club",              ITEMTYPE_WEAPON,  0,   0, 0, ICON_CLUB,       false, false, RARITY_COMMON, THEME_ANY, "A simple wooden club." },
{ "Dagger",            ITEMTYPE_WEAPON,  1,  10, 1, ICON_DAGGER,     false, false, RARITY_COMMON, THEME_ANY, "A balanced dagger." },
{ "Greatclub",         ITEMTYPE_WEAPON,  2,   5, 8, ICON_CLUB,       false, false, RARITY_COMMON, THEME_ANY, "A massive wooden club." },
{ "Light Hammer",      ITEMTYPE_WEAPON,  3,   1, 2, ICON_HAMMER,     false, false, RARITY_COMMON, THEME_ANY, "A small throwing hammer." },
{ "Mace",              ITEMTYPE_WEAPON,  4,  15, 8, ICON_MACE,       false, false, RARITY_COMMON, THEME_ANY, "A heavy iron mace." },
{ "Morningstar",       ITEMTYPE_WEAPON,  5,   8, 6, ICON_MACE,       false, false, RARITY_COMMON, THEME_ANY, "A spiked mace." },
{ "Quarterstaff",      ITEMTYPE_WEAPON,  6,   0, 4, ICON_STAFF,      false, false, RARITY_COMMON, THEME_ANY, "A sturdy wooden staff." },
{ "Shortspear",        ITEMTYPE_WEAPON,  7,   1, 3, ICON_SPEAR,      false, false, RARITY_COMMON, THEME_ANY, "A light throwing spear." },
{ "Sickle",            ITEMTYPE_WEAPON,  8,   6, 2, ICON_SWORD,      false, false, RARITY_COMMON, THEME_ANY, "A curved farming blade." },
{ "Spear",             ITEMTYPE_WEAPON,  9,   2, 6, ICON_SPEAR,      false, false, RARITY_COMMON, THEME_ANY, "A long spear." },
	//======================================================
	// Martial Melee Weapons
	//======================================================
{ "Battleaxe",         ITEMTYPE_WEAPON, 10,  10, 6, ICON_AXE,        false, false, RARITY_COMMON, THEME_ANY, "A heavy battleaxe." },
{ "Falchion",          ITEMTYPE_WEAPON, 11,  75, 8, ICON_SWORD,      false, false, RARITY_UNCOMMON, THEME_ANY, "A curved two-handed sword." },
{ "Flail",             ITEMTYPE_WEAPON, 12,   8, 5, ICON_MACE,      false, false, RARITY_COMMON, THEME_ANY, "A chained striking weapon." },
{ "Greataxe",          ITEMTYPE_WEAPON, 13,  20,12, ICON_AXE,        false, false, RARITY_COMMON, THEME_ANY, "A massive two-handed axe." },
{ "Greatsword",        ITEMTYPE_WEAPON, 14,  50, 8, ICON_SWORD,     false, false, RARITY_COMMON, THEME_ANY, "A classic two-handed sword." },
{ "Heavy Pick",        ITEMTYPE_WEAPON, 15,   8, 6, ICON_HAMMER,     false, false, RARITY_UNCOMMON, THEME_ANY, "A brutal armor-piercing pick." },
{ "Lance",             ITEMTYPE_WEAPON, 16,  10,10, ICON_SPEAR,      false, false, RARITY_UNCOMMON, THEME_ANY, "A long cavalry lance." },
{ "Longsword",         ITEMTYPE_WEAPON, 17,  20, 4, ICON_SWORD,      false, false, RARITY_COMMON, THEME_ANY, "The standard knight's sword." },
{ "Rapier",            ITEMTYPE_WEAPON, 18,  20, 2, ICON_SWORD,     false, false, RARITY_COMMON, THEME_ANY, "A slender dueling blade." },
{ "Scimitar",          ITEMTYPE_WEAPON, 19,  15, 4, ICON_SWORD,      false, false, RARITY_COMMON, THEME_GOBLIN, "A curved cavalry sword." },
{ "Trident",           ITEMTYPE_WEAPON, 20,  15, 4, ICON_SPEAR,      false, false, RARITY_UNCOMMON, THEME_ANY, "A three-pronged spear." },
{ "Warhammer",         ITEMTYPE_WEAPON, 21,  12, 5, ICON_HAMMER,     false, false, RARITY_COMMON, THEME_ANY, "A powerful warhammer." },

	//======================================================
	// Ranged Weapons
	//======================================================
{ "Shortbow",           ITEMTYPE_WEAPON, 22, 30, 2, ICON_BOW,       false, false, RARITY_COMMON, THEME_ANY, "A simple shortbow." },
{ "Longbow",            ITEMTYPE_WEAPON, 23, 75, 3, ICON_BOW,       false, false, RARITY_COMMON, THEME_ANY, "A powerful longbow." },
{ "Composite Longbow",  ITEMTYPE_WEAPON, 24,100,3, ICON_BOW,        false, false, RARITY_UNCOMMON, THEME_ANY, "A reinforced longbow." },
{ "Light Crossbow",     ITEMTYPE_WEAPON, 25, 35, 4, ICON_CROSSBOW,  false, false, RARITY_COMMON, THEME_ANY, "A light crossbow." },
{ "Heavy Crossbow",     ITEMTYPE_WEAPON, 26, 50, 8, ICON_CROSSBOW,  false, false, RARITY_COMMON, THEME_ANY, "A heavy crossbow." },
{ "Sling",              ITEMTYPE_WEAPON, 27,  0, 0, ICON_MISC,      false, false, RARITY_COMMON, THEME_ANY, "A simple leather sling." },

	//======================================================
// Natural weapons
//======================================================
{ "Bite",               ITEMTYPE_WEAPON, 28,    0, 0, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A vicious natural bite attack." },
{ "Claws",              ITEMTYPE_WEAPON, 29,    0, 0, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "Sharp natural claws." },
{ "Slam",               ITEMTYPE_WEAPON, 30,    0, 0, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A heavy slam attack." },
{ "Tentacle",           ITEMTYPE_WEAPON, 31,    0, 0, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A grasping tentacle attack." },
{ "Pseudopod",          ITEMTYPE_WEAPON, 32,    0, 0, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A crushing pseudopod attack." },

	//======================================================
// Light Armor
//======================================================

{ "Padded Armor",      ITEMTYPE_ARMOR,  0,    5, 10, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_ANY, "Quilted cloth armor offering minimal protection." },
{ "Quilted Armor",     ITEMTYPE_ARMOR,  1,   10,  8, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_ANY, "Comfortable layered cloth armor." },
{ "Leather Armor",     ITEMTYPE_ARMOR,  2,   25, 15, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_ANY, "Hardened leather armor." },
{ "Studded Leather",   ITEMTYPE_ARMOR,  3,   25, 20, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_ANY, "Leather reinforced with metal studs." },
{ "Chain Shirt",       ITEMTYPE_ARMOR,  4,  100, 25, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_ANY, "A light shirt of interlocking rings." },

//======================================================
// Medium Armor
//======================================================

{ "Hide Armor",        ITEMTYPE_ARMOR,  5,   15, 25, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_FOREST,  "Armor crafted from thick animal hides." },
{ "Scale Mail",        ITEMTYPE_ARMOR,  6,   50, 30, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_ANY, "Metal scales sewn onto leather." },
{ "Breastplate",       ITEMTYPE_ARMOR,  7,  200, 30, ICON_ARMOR, false, false, RARITY_UNCOMMON, THEME_ANY, "A solid steel breastplate." },
{ "Chainmail",         ITEMTYPE_ARMOR,  8,   75, 40, ICON_ARMOR, false, false, RARITY_COMMON,   THEME_ANY, "Interlocking steel rings protecting the body." },

//======================================================
// Heavy Armor
//======================================================

{ "Splint Mail",       ITEMTYPE_ARMOR,  9,  200, 45, ICON_ARMOR, false, false, RARITY_UNCOMMON, THEME_ANY, "Steel splints over heavy padding." },
{ "Banded Mail",       ITEMTYPE_ARMOR, 10,  250, 35, ICON_ARMOR, false, false, RARITY_UNCOMMON, THEME_ANY, "Wide overlapping steel bands." },
{ "Half Plate",        ITEMTYPE_ARMOR, 11,  600, 50, ICON_ARMOR, false, false, RARITY_RARE,      THEME_ANY, "Heavy armor with articulated plates." },
{ "Full Plate",        ITEMTYPE_ARMOR, 12, 1500, 50, ICON_ARMOR, false, false, RARITY_EPIC,      THEME_ANY, "The finest protection a warrior can wear." },

	//======================================================
	// natural armor
	//======================================================
{ "Natural Armor I",    ITEMTYPE_ARMOR,  13,    0, 0, ICON_ARMOR, false, false, RARITY_COMMON, THEME_ANY, "Tough natural hide." },
{ "Natural Armor II",   ITEMTYPE_ARMOR,  14,    0, 0, ICON_ARMOR, false, false, RARITY_COMMON, THEME_ANY, "Thick natural protection." },
{ "Natural Armor III",  ITEMTYPE_ARMOR,  15,    0, 0, ICON_ARMOR, false, false, RARITY_COMMON, THEME_ANY, "Exceptional natural armor." },
{ "Natural Armor IV",   ITEMTYPE_ARMOR,  16,    0, 0, ICON_ARMOR, false, false, RARITY_COMMON, THEME_ANY, "Extremely resilient natural armor." },
{ "Natural Armor V",    ITEMTYPE_ARMOR,  17,    0, 0, ICON_ARMOR, false, false, RARITY_COMMON, THEME_ANY, "Nearly impenetrable natural armor." },

	//======================================================
	// Shields
	//======================================================

	{ "Buckler",             ITEMTYPE_SHIELD, 0,    5,  5, ICON_SHIELD, false, false, RARITY_COMMON, THEME_ANY, "A small shield strapped to the forearm." },
	{ "Light Wooden Shield", ITEMTYPE_SHIELD, 1,    3,  5, ICON_SHIELD, false, false, RARITY_COMMON, THEME_ANY, "A lightweight wooden shield." },
	{ "Light Steel Shield",  ITEMTYPE_SHIELD, 2,    9,  6, ICON_SHIELD, false, false, RARITY_COMMON, THEME_ANY, "A lightweight steel shield." },
	{ "Heavy Wooden Shield", ITEMTYPE_SHIELD, 3,   40, 10, ICON_SHIELD, false, false, RARITY_COMMON, THEME_ANY, "A sturdy wooden shield." },
	{ "Heavy Steel Shield",  ITEMTYPE_SHIELD, 4,   20, 15, ICON_SHIELD, false, false, RARITY_COMMON, THEME_ANY, "A heavy steel shield." },
	{ "Tower Shield",        ITEMTYPE_SHIELD, 5,   30, 45, ICON_SHIELD, false, false, RARITY_RARE,   THEME_ANY, "An enormous shield providing exceptional cover." },

	// ======================================================
	// Potions
	// ======================================================

	{ "Potion of Cure Light Wounds",      ITEMTYPE_POTION, 0, 50,   1, ICON_POTION, true, true, RARITY_COMMON,   THEME_ANY,    "Restores 1d8+1 HP." },
	{ "Potion of Cure Moderate Wounds",   ITEMTYPE_POTION, 1, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "Restores 2d8+3 HP." },
	{ "Potion of Cure Serious Wounds",    ITEMTYPE_POTION, 2, 750,  1, ICON_POTION, true, true, RARITY_RARE,      THEME_ANY,    "Restores 3d8+5 HP." },
	{ "Potion of Cure Critical Wounds",   ITEMTYPE_POTION, 3, 1400, 1, ICON_POTION, true, true, RARITY_EPIC,      THEME_ANY,    "Restores 4d8+7 HP." },

	{ "Potion of Bull's Strength",         ITEMTYPE_POTION, 4, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "+4 Strength for 30 rounds." },
	{ "Potion of Cat's Grace",             ITEMTYPE_POTION, 5, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "+4 Dexterity for 30 rounds." },
	{ "Potion of Bear's Endurance",        ITEMTYPE_POTION, 6, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "+4 Constitution for 30 rounds." },
	{ "Potion of Fox's Cunning",           ITEMTYPE_POTION, 7, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "+4 Intelligence for 30 rounds." },
	{ "Potion of Owl's Wisdom",            ITEMTYPE_POTION, 8, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "+4 Wisdom for 30 rounds." },
	{ "Potion of Eagle's Splendor",        ITEMTYPE_POTION, 9, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "+4 Charisma for 30 rounds." },

	{ "Potion of Barkskin",                ITEMTYPE_POTION,10, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,     "+2 natural AC for 300 rounds." },
	{ "Potion of Shield of Faith",         ITEMTYPE_POTION,11, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY,    "+2 deflection AC for 10 rounds." },
	{ "Potion of Resist Energy",           ITEMTYPE_POTION,12, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_DRAGON,     "Choose an energy; resist 10 for 300 rounds." },
	{ "Potion of Protection from Evil",   ITEMTYPE_POTION,13, 300,  1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_DARK_MAGIC, "+2 AC and saves for 10 rounds." },
	{ "Potion of Remove Fear",             ITEMTYPE_POTION,14, 50,   1, ICON_POTION, true, true, RARITY_COMMON,   THEME_ANY,    "Removes fear effects." },

	{ "Potion of Invisibility",            ITEMTYPE_POTION,15, 300,  1, ICON_POTION, true, true, RARITY_RARE,      THEME_ANY,    "+20 Stealth; attacks may miss for 30 rounds." },
	{ "Potion of Haste",                   ITEMTYPE_POTION,16, 750,  1, ICON_POTION, true, true, RARITY_RARE,      THEME_ANY,    "+6 speed, +1 attack/AC, bonus attack; 5 rounds." },
	{ "Potion of Heroism",                 ITEMTYPE_POTION,17,1000,  1, ICON_POTION, true, true, RARITY_RARE,      THEME_ANY,    "+2 attack and saves for 500 rounds." },
	{ "Potion of Fly",                     ITEMTYPE_POTION,18, 750,  1, ICON_POTION, true, true, RARITY_RARE,      THEME_DRAGON,     "Fly for 50 rounds." },
	{ "Potion of Water Breathing",         ITEMTYPE_POTION,19, 750,  1, ICON_POTION, true, true, RARITY_RARE,      THEME_ANY,    "Breathe underwater for 6000 rounds." },


	// ======================================================
	// Scrolls
	// ======================================================


	// ======================================================
	// Wands
	// ======================================================

	// ======================================================
	// Adventuring Gear
	// ======================================================

	{ "Torch",             ITEMTYPE_ADVENTURING_GEAR, 0,   1,    1, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "Lights dark areas." },
	{ "Hemp Rope (50 ft)", ITEMTYPE_ADVENTURING_GEAR, 1,  10,   10, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "A sturdy 50-foot length of hemp rope." },
	{ "Bedroll",           ITEMTYPE_ADVENTURING_GEAR, 2,   1,    5, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "A comfortable night's sleep." },
	{ "Trail Rations",     ITEMTYPE_ADVENTURING_GEAR, 3,   5,    2, ICON_MISC, true,  true,  RARITY_COMMON,   THEME_ANY, "A day's food for the road." },
	{ "Waterskin",         ITEMTYPE_ADVENTURING_GEAR, 4,   2,    4, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "A skin filled with drinking water." },
	{ "Crowbar",           ITEMTYPE_ADVENTURING_GEAR, 5,   2,    5, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "Helps pry open objects." },
	{ "Flint & Steel",     ITEMTYPE_ADVENTURING_GEAR, 6,   2,    0, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "A striker and flint for starting fires." },
	{ "Grappling Hook",    ITEMTYPE_ADVENTURING_GEAR, 7,   2,    4, ICON_MISC, false, false, RARITY_UNCOMMON, THEME_ANY, "An iron hook for climbing with rope." },
	{ "Thieves' Tools",    ITEMTYPE_ADVENTURING_GEAR, 8, 100,    1, ICON_TOOLS, false, false, RARITY_UNCOMMON, THEME_ANY, "Tools for Disable Device checks." },
	{ "Shovel",            ITEMTYPE_ADVENTURING_GEAR, 9,   2,    8, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "Useful for digging." },
	{ "Hammer",            ITEMTYPE_ADVENTURING_GEAR,10,   5,    2, ICON_MISC, false, false, RARITY_COMMON,   THEME_ANY, "General-purpose hammer." },
	{ "Iron Spikes (10)",  ITEMTYPE_ADVENTURING_GEAR,11,   2,    5, ICON_MISC, true,  false, RARITY_COMMON,   THEME_ANY, "Ten iron spikes for climbing or bracing." },

	// ======================================================
	// Treasure
	// ======================================================

	{ "Silver Ring",    ITEMTYPE_TREASURE, 0,  100, 0, ICON_RING, false, false, RARITY_COMMON,   THEME_ANY, "A simple silver ring." },
	{ "Gold Ring",      ITEMTYPE_TREASURE, 1,  250, 0, ICON_RING, false, false, RARITY_UNCOMMON, THEME_ANY, "A finely crafted gold ring." },
	{ "Pearl",          ITEMTYPE_TREASURE, 2,  500, 0, ICON_GEM, false, false, RARITY_UNCOMMON, THEME_ANY, "A beautiful white pearl." },
	{ "Ruby",           ITEMTYPE_TREASURE, 3, 1000, 0, ICON_GEM, false, false, RARITY_RARE,     THEME_ANY, "A brilliant red ruby." },
	{ "Emerald",        ITEMTYPE_TREASURE, 4, 1000, 0, ICON_GEM, false, false, RARITY_RARE,     THEME_ANY, "A deep green emerald." },
	{ "Sapphire",       ITEMTYPE_TREASURE, 5, 1000, 0, ICON_GEM, false, false, RARITY_RARE,     THEME_ANY, "A sparkling blue sapphire." },
	{ "Diamond",        ITEMTYPE_TREASURE, 6, 5000, 0, ICON_GEM, false, false, RARITY_EPIC,     THEME_ANY, "An exceptionally valuable diamond." },
	{ "Silver Goblet",  ITEMTYPE_TREASURE, 7,  350, 2, ICON_GOBLET, false, false, RARITY_UNCOMMON, THEME_ANY, "An ornate silver goblet." },
	{ "Golden Idol",    ITEMTYPE_TREASURE, 8, 2500, 8, ICON_IDOL, false, false, RARITY_EPIC,     THEME_ANY, "A priceless golden idol." },
	{ "Jeweled Crown",  ITEMTYPE_TREASURE, 9, 5000, 4, ICON_CROWN, false, false, RARITY_LEGENDARY,THEME_ANY, "A crown fit for royalty." },

	// ======================================================
	// Quest Items
	// ======================================================

	{ "Dragon Egg",          ITEMTYPE_QUEST, 0, 2500, 15, ICON_EGG, false, false, RARITY_EPIC,      THEME_ANY, "An unhatched dragon egg." },
	{ "Ancient Relic",       ITEMTYPE_QUEST, 1, 1800,  5, ICON_RELIC, false, false, RARITY_RARE,      THEME_ANY, "An artifact from a forgotten age." },
	{ "Royal Seal",          ITEMTYPE_QUEST, 2, 1200,  1, ICON_LETTER, false, false, RARITY_RARE,      THEME_ANY, "Proof of royal authority." },
	{ "Goblin King's Crown", ITEMTYPE_QUEST, 3, 1500,  3, ICON_CROWN, false, false, RARITY_RARE,      THEME_GOBLIN, "The crown of the Goblin King." },
	{ "Lost Necklace",       ITEMTYPE_QUEST, 4,  800,  0, ICON_RING, false, false, RARITY_UNCOMMON,  THEME_ANY, "Someone is searching for this." },
	{ "Sacred Chalice",      ITEMTYPE_QUEST, 5, 2200,  4, ICON_GOBLET, false, false, RARITY_EPIC,      THEME_TEMPLE, "A holy relic." },
	{ "Mysterious Crystal",  ITEMTYPE_QUEST, 6, 3000,  2, ICON_GEM, false, false, RARITY_EPIC,      THEME_CAVE, "It glows with magical energy." },
	{ "King's Letter",       ITEMTYPE_QUEST, 7,  500,  0, ICON_LETTER, false, false, RARITY_UNCOMMON,  THEME_ANY, "A sealed royal letter." },

	// Scroll ItemIDs are appended after the original database entries so old
	// inventory saves keep their existing numeric item identities.
	{ "Scroll of Magic Missile", ITEMTYPE_SCROLL, SCROLL_MAGIC_MISSILE, 100, 0, ICON_SCROLL, true, true, RARITY_COMMON, THEME_ANY, "Teaches Magic Missile to a Wizard." },
	{ "Scroll of Sleep",         ITEMTYPE_SCROLL, SCROLL_SLEEP,         100, 0, ICON_SCROLL, true, true, RARITY_COMMON, THEME_ANY, "Teaches Sleep to a Wizard." },
	{ "Scroll of Grease",        ITEMTYPE_SCROLL, SCROLL_GREASE,        100, 0, ICON_SCROLL, true, true, RARITY_COMMON, THEME_ANY, "Teaches Grease to a Wizard." },

	// Appended with ItemID so older inventory saves keep their item identities.
	{ "Mana Potion", ITEMTYPE_POTION, MANA_POTION_EFFECT_INDEX, 30, 1, ICON_POTION, true, true, RARITY_COMMON, THEME_ANY, "Restores 4 MP." },
	{ "Scythe", ITEMTYPE_WEAPON, SCYTHE_WEAPON_EFFECT_INDEX, 18, 12, ICON_SWORD, false, false, RARITY_UNCOMMON, THEME_ANY, "A two-handed harvesting blade." },
	{ "Masterwork Thieves' Tools", ITEMTYPE_ADVENTURING_GEAR, 8, 500, 1, ICON_TOOLS, false, false, RARITY_RARE, THEME_ANY, "Fine tools that aid Disable Device checks." },
	{ "Scroll of Cure Light Wounds", ITEMTYPE_SCROLL, SCROLL_CURE_LIGHT_WOUNDS, 100, 0, ICON_SCROLL, true, true, RARITY_COMMON, THEME_ANY, "A Divine scroll of Cure Light Wounds." },
	{ "Antidote", ITEMTYPE_POTION, ANTIDOTE_EFFECT_INDEX, 50, 1, ICON_POTION, true, true, RARITY_UNCOMMON, THEME_ANY, "Cures poison and stops its ongoing effects." },
	{ "Small Bite", ITEMTYPE_WEAPON, SMALL_BITE_WEAPON_EFFECT_INDEX, 0, 0, ICON_NONE, false, false, RARITY_COMMON, THEME_ANY, "A small spider's venomous bite." },
    { "Shortsword", ITEMTYPE_WEAPON, SHORTSWORD_WEAPON_EFFECT_INDEX, 10, 2, ICON_SWORD, false, false, RARITY_COMMON, THEME_ANY, "A short piercing sword." },
    { "Spellbreaker", ITEMTYPE_WEAPON, 17, 20, 4, ICON_SWORD, false, false, RARITY_LEGENDARY, THEME_ANY, "A +2 longsword; +1d6 against magical buffs." },
    { "Emberfang", ITEMTYPE_WEAPON, 14, 50, 8, ICON_SWORD, false, false, RARITY_LEGENDARY, THEME_ANY, "A +2 Flaming Burst greatsword." },
    { "Winter's Whisper", ITEMTYPE_WEAPON, 1, 10, 1, ICON_DAGGER, false, false, RARITY_LEGENDARY, THEME_ANY, "A +1 Frost dagger; +2 Stealth equipped." },
    { "Stormcaller", ITEMTYPE_WEAPON, 23, 75, 3, ICON_BOW, false, false, RARITY_LEGENDARY, THEME_ANY, "A +3 Shocking Burst longbow." },
    { "Widow's Kiss", ITEMTYPE_WEAPON, SHORTSWORD_WEAPON_EFFECT_INDEX, 10, 2, ICON_SWORD, false, false, RARITY_LEGENDARY, THEME_ANY, "A +1 shortsword; criticals may inflict venom (Fort DC 15)." },
    { "Dawnbringer", ITEMTYPE_WEAPON, 21, 12, 5, ICON_HAMMER, false, false, RARITY_LEGENDARY, THEME_ANY, "A +3 warhammer; +2d6 against undead." },
    { "Spectral Touch", ITEMTYPE_WEAPON, SPECTRAL_TOUCH_WEAPON_EFFECT_INDEX, 0, 0, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "An incorporeal touch." },

    // Whole-gp pricing keeps low-cost gear sellable with the existing
    // half-value merchant rule. No new inventory or currency representation.
    { "Silk Rope (50 ft)", ITEMTYPE_ADVENTURING_GEAR, 12, 10, 5, ICON_MISC, false, false, RARITY_UNCOMMON, THEME_ANY, "A light, strong 50-foot silk rope." },
    { "Flask of Oil", ITEMTYPE_ADVENTURING_GEAR, 13, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "Lamp oil in a sealed flask." },
    { "Candle", ITEMTYPE_ADVENTURING_GEAR, 14, 2, 0, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A short wax candle." },
    { "Chalk", ITEMTYPE_ADVENTURING_GEAR, 15, 2, 0, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A piece of white marking chalk." },
    { "Sack", ITEMTYPE_ADVENTURING_GEAR, 16, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "An empty coarse-cloth sack." },
    { "Bell", ITEMTYPE_ADVENTURING_GEAR, 17, 2, 0, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A small hand bell with a clear ring." },
    { "Small Mirror", ITEMTYPE_ADVENTURING_GEAR, 18, 10, 1, ICON_MISC, false, false, RARITY_UNCOMMON, THEME_ANY, "A polished pocket-sized steel mirror." },
    { "Whetstone", ITEMTYPE_ADVENTURING_GEAR, 19, 2, 1, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A stone for sharpening metal edges." },
    { "Ball of Wax", ITEMTYPE_TRADE_GOOD, 0, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A small ball of soft sealing wax." },
    { "Jar of Honey", ITEMTYPE_TRADE_GOOD, 1, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A stoppered jar of golden honey." },
    { "Soap", ITEMTYPE_TRADE_GOOD, 2, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A plain bar of washing soap." },
    { "Twine (50 ft)", ITEMTYPE_TRADE_GOOD, 3, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "Fifty feet of thin utility twine." },
    { "Needle & Thread", ITEMTYPE_TRADE_GOOD, 4, 2, 0, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A sewing needle with a spool of thread." },
    { "Flask of Ink", ITEMTYPE_TRADE_GOOD, 5, 8, 0, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A small flask of black writing ink." },
    { "Garlic", ITEMTYPE_TRADE_GOOD, 6, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A bundle of pungent garlic bulbs." },
    { "Incense", ITEMTYPE_TRADE_GOOD, 7, 5, 0, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A packet of fragrant incense sticks." },
    { "Parchment", ITEMTYPE_TRADE_GOOD, 8, 2, 0, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A blank sheet of writing parchment." },
    { "Empty Glass Flask", ITEMTYPE_TRADE_GOOD, 9, 2, 1, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "A clear, stoppered empty glass flask." },
    { "Fishing Pole", ITEMTYPE_ADVENTURING_GEAR, 20, 2, 2, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A simple wooden pole for fishing." },
    { "Fishing Tackle", ITEMTYPE_ADVENTURING_GEAR, 21, 2, 1, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "Hooks, line, floats, and sinkers in a box." },
    { "Scroll of Fly", ITEMTYPE_SCROLL, SCROLL_FLY, 375, 0, ICON_SCROLL, true, true, RARITY_RARE, THEME_ANY, "Teaches Fly to a Wizard after study." },
    { "Climber's Kit", ITEMTYPE_ADVENTURING_GEAR, 22, 80, 5, ICON_MISC, false, false, RARITY_UNCOMMON, THEME_ANY, "Grants +2 on Climb checks." },
    { "Piton", ITEMTYPE_ADVENTURING_GEAR, 23, 1, 0, ICON_MISC, true, false, RARITY_COMMON, THEME_ANY, "Hammer one into suitable stone to make a rope anchor." },
    { "Ladder (10 ft)", ITEMTYPE_ADVENTURING_GEAR, 24, 2, 20, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "A 10-foot ladder for short ledges." },
    { "Wooden Plank (10 ft)", ITEMTYPE_ADVENTURING_GEAR, 25, 1, 10, ICON_MISC, false, false, RARITY_COMMON, THEME_ANY, "Bridges a single open pit tile with two solid banks." },

};

static_assert(
	ITEM_COUNT == (sizeof(itemDatabase) / sizeof(itemDatabase[0])),
	"Item database is out of sync with ItemID."
);

const Scroll scrollDatabase[] =
{
	{ ABILITY_MAGIC_MISSILE, 1 },
	{ ABILITY_SLEEP, 1 },
	{ ABILITY_GREASE, 1 }
	,{ ABILITY_CURE_LIGHT_WOUNDS, 1 }
	,{ ABILITY_FLY, 5 }
};

static_assert(
	SCROLL_COUNT == (sizeof(scrollDatabase) / sizeof(scrollDatabase[0])),
	"Scroll database is out of sync with ScrollID."
);

const Weapon weaponDatabase[] =
{
	//======================================================
	// Simple Melee
	//======================================================

	// Club
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 6, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_BLUDGEONS },
	// Dagger
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 4, 19, 2,  10, WEAPON_PROP_FINESSE | WEAPON_PROP_THROWN, WEAPON_GROUP_BLADES },
	// Greatclub
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1,10, 20, 2,   0, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BLUDGEONS },
	// Light Hammer
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 4, 20, 2,  20, WEAPON_PROP_THROWN, WEAPON_GROUP_BLUDGEONS },
	// Mace
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 8, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_BLUDGEONS },
	// Morningstar
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 8, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_BLUDGEONS },
	// Quarterstaff
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 6, 20, 2,   0, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BLUDGEONS },
	// Shortspear
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 6, 20, 2,  20, WEAPON_PROP_THROWN, WEAPON_GROUP_POLEARMS },
	// Sickle
	{ WEAPON_MELEE, DAMAGE_SLASHING,    1, 6, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_BLADES },
	// Spear
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 8, 20, 3,  20, WEAPON_PROP_THROWN | WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_POLEARMS },

	//======================================================
	// Martial Melee
	//======================================================

	// Battleaxe
	{ WEAPON_MELEE, DAMAGE_SLASHING,    1, 8, 20, 3,   0, WEAPON_PROP_NONE, WEAPON_GROUP_AXES },
	// Falchion
	{ WEAPON_MELEE, DAMAGE_SLASHING,    2, 4, 18, 2,   0, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BLADES },
	// Flail
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 8, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_BLUDGEONS },
	// Greataxe
	{ WEAPON_MELEE, DAMAGE_SLASHING,    1,12, 20, 3,   0, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_AXES },
	// Greatsword
	{ WEAPON_MELEE, DAMAGE_SLASHING,    2, 6, 19, 2,   0, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BLADES },
	// Heavy Pick
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 6, 20, 4,   0, WEAPON_PROP_NONE, WEAPON_GROUP_AXES },
	// Lance
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 8, 20, 3,   0, WEAPON_PROP_REACH, WEAPON_GROUP_POLEARMS },
	// Longsword
	{ WEAPON_MELEE, DAMAGE_SLASHING,    1, 8, 19, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_BLADES },
	// Rapier
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 6, 18, 2,   0, WEAPON_PROP_FINESSE, WEAPON_GROUP_BLADES },
	// Scimitar
	{ WEAPON_MELEE, DAMAGE_SLASHING,    1, 6, 18, 2,   0, WEAPON_PROP_FINESSE, WEAPON_GROUP_BLADES },
	// Trident
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 8, 20, 2,  10, WEAPON_PROP_THROWN, WEAPON_GROUP_POLEARMS },
	// Warhammer
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 8, 20, 3,   0, WEAPON_PROP_NONE, WEAPON_GROUP_BLUDGEONS },

	//======================================================
	// Ranged
	//======================================================

	// Shortbow
	{ WEAPON_RANGED, DAMAGE_PIERCING,   1, 6, 20, 3,  60, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BOWS },
	// Longbow
	{ WEAPON_RANGED, DAMAGE_PIERCING,   1, 8, 20, 3, 100, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BOWS },
	// Composite Longbow
	{ WEAPON_RANGED, DAMAGE_PIERCING,   1, 8, 20, 3, 110, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BOWS },
	// Light Crossbow
	{ WEAPON_RANGED, DAMAGE_PIERCING,   1, 8, 19, 2,  80, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_CROSSBOWS },
	// Heavy Crossbow
	{ WEAPON_RANGED, DAMAGE_PIERCING,   1,10, 19, 2, 120, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_CROSSBOWS },
	// Sling
	{ WEAPON_RANGED, DAMAGE_BLUDGEONING,1, 4, 20, 2,  50, WEAPON_PROP_NONE, WEAPON_GROUP_SLINGS },

	//======================================================
	// Natural Weapons
	//======================================================

	// Bite
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 6, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_NATURAL },
	// Claws
	{ WEAPON_MELEE, DAMAGE_SLASHING,    1, 4, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_NATURAL },
	// Slam
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 6, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_NATURAL },
	// Tentacle
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 4, 20, 2,   0, WEAPON_PROP_REACH, WEAPON_GROUP_NATURAL },
	// Pseudopod
	{ WEAPON_MELEE, DAMAGE_BLUDGEONING, 1, 6, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_NATURAL },
	// Scythe
	{ WEAPON_MELEE, DAMAGE_SLASHING,    2, 4, 20, 4,   0, WEAPON_PROP_TWO_HANDED, WEAPON_GROUP_BLADES },
	// Small Bite
	{ WEAPON_MELEE, DAMAGE_PIERCING,    1, 4, 20, 2,   0, WEAPON_PROP_NONE, WEAPON_GROUP_NATURAL },
    // Shortsword
    { WEAPON_MELEE, DAMAGE_PIERCING,    1, 6, 19, 2,   0, WEAPON_PROP_FINESSE, WEAPON_GROUP_BLADES },
    // Wraith spectral touch. Its touch AC and Dexterity attack rule is in combat.
    { WEAPON_MELEE, DAMAGE_NEGATIVE,    1, 6, 20, 2,   0, WEAPON_PROP_FINESSE, WEAPON_GROUP_NATURAL }
};

const char* getWeaponGroupName(WeaponGroup group)
{
	switch (group)
	{
		case WEAPON_GROUP_BLADES: return "Blades";
		case WEAPON_GROUP_AXES: return "Axes";
		case WEAPON_GROUP_BLUDGEONS: return "Bludgeons";
		case WEAPON_GROUP_POLEARMS: return "Polearms";
		case WEAPON_GROUP_BOWS: return "Bows";
		case WEAPON_GROUP_CROSSBOWS: return "Crossbows";
		case WEAPON_GROUP_SLINGS: return "Slings";
		case WEAPON_GROUP_NATURAL: return "Natural";
		case WEAPON_GROUP_NONE:
		default: return "None";
	}
}

const Armor armorDatabase[] =
{
	// armorBonus, maxDex, ACP, speed30, speed20, ASF

	{ 1,  8,  0, 30, 20,  5 },   // Padded Armor
	{ 1,  8,  0, 30, 20,  5 },   // Quilted Armor
	{ 2,  6,  0, 30, 20, 10 },   // Leather Armor
	{ 3,  5, -1, 30, 20, 15 },   // Studded Leather
	{ 4,  4, -2, 30, 20, 20 },   // Chain Shirt

	{ 4,  4, -3, 20, 15, 20 },   // Hide Armor
	{ 5,  3, -4, 20, 15, 25 },   // Scale Mail
	{ 6,  3, -4, 20, 15, 25 },   // Breastplate
	{ 6,  2, -5, 20, 15, 30 },   // Chainmail

	{ 7,  0, -7, 20, 15, 40 },   // Splint Mail
	{ 7,  1, -6, 20, 15, 35 },   // Banded Mail
	{ 8,  0, -7, 20, 15, 40 },   // Half Plate
	{ 9,  1, -6, 20, 15, 35 },   // Full Plate

	//======================================================
	// Natural Armor
	//======================================================

	{ 1, 99,  0, 30, 20, 0 },   // Natural Armor I
	{ 2, 99,  0, 30, 20, 0 },   // Natural Armor II
	{ 3, 99,  0, 30, 20, 0 },   // Natural Armor III
	{ 4, 99,  0, 30, 20, 0 },   // Natural Armor IV
	{ 5, 99,  0, 30, 20, 0 },   // Natural Armor V
};

const Shield shieldDatabase[] =
{
	// shield, maxDex, ACP, ASF

	{ 1, 99, -1,  5 },   // Buckler
	{ 1, 99, -1,  5 },   // Light Wooden
	{ 1, 99, -1,  5 },   // Light Steel
	{ 2, 99, -2, 15 },   // Heavy Wooden
	{ 2, 99, -2, 15 },   // Heavy Steel
	{ 4,  2, -10, 50 },  // Tower Shield
};

namespace {
const UniqueWeaponTemplate uniqueWeaponTemplates[] = {
    {ITEM_SPELLBREAKER, ITEM_LONGSWORD, 2, WEAPON_PROPERTY_NONE, 18320},
    {ITEM_EMBERFANG, ITEM_GREATSWORD, 2, WEAPON_PROPERTY_FLAMING_BURST, 32350},
    {ITEM_WINTERS_WHISPER, ITEM_DAGGER, 1, WEAPON_PROPERTY_FROST, 8310},
    {ITEM_STORMCALLER, ITEM_LONGBOW, 3, WEAPON_PROPERTY_SHOCKING_BURST, 50375},
    {ITEM_WIDOWS_KISS, ITEM_SHORTSWORD, 1, WEAPON_PROPERTY_NONE, 8310},
    {ITEM_DAWNBRINGER, ITEM_WARHAMMER, 3, WEAPON_PROPERTY_NONE, 32312}
};
}

const UniqueWeaponTemplate* getUniqueWeaponTemplate(ItemID itemID)
{
    for (const auto& entry : uniqueWeaponTemplates)
        if (entry.id == itemID) return &entry;
    return nullptr;
}

bool isUniqueWeapon(ItemID itemID)
{
    return getUniqueWeaponTemplate(itemID) != nullptr;
}

bool grantUniqueWeapon(Character& character, ItemID itemID)
{
    if (!isUniqueWeapon(itemID) || hasItem(character, itemID)) return false;
    for (uint8_t slot = 0; slot < NUM_EQUIPMENT_SLOTS; ++slot)
        if (character.equipment.equipped[slot].itemID == itemID) return false;
    return addItem(character, makeItemInstance(itemID));
}

const Item* getItem(ItemID item)
{
	if (item < ITEM_NONE || item >= ITEM_COUNT)
		return nullptr;

	return &itemDatabase[item];
}

const Weapon* getWeapon(ItemID item)
{
	const Item* itemInfo = getItem(item);

	if (itemInfo == nullptr || itemInfo->type != ITEMTYPE_WEAPON)
		return nullptr;

	return &weaponDatabase[itemInfo->effectIndex];
}

const Armor* getArmor(ItemID item)
{
	const Item* itemInfo = getItem(item);

	if (itemInfo == nullptr || itemInfo->type != ITEMTYPE_ARMOR)
		return nullptr;

	return &armorDatabase[itemInfo->effectIndex];
}

const Shield* getShield(ItemID item)
{
	const Item* itemInfo = getItem(item);

	if (itemInfo == nullptr || itemInfo->type != ITEMTYPE_SHIELD)
		return nullptr;

	return &shieldDatabase[itemInfo->effectIndex];
}

bool isManufacturedWeapon(ItemID itemID)
{
	return (itemID >= ITEM_CLUB && itemID <= ITEM_SLING) ||
           itemID == ITEM_SCYTHE || itemID == ITEM_SHORTSWORD;
}

bool isKeenEligibleWeapon(ItemID itemID)
{
	const Weapon* weapon = getWeapon(itemID);
	return isManufacturedWeapon(itemID) && weapon != nullptr &&
	       weapon->type == WEAPON_MELEE &&
	       (weapon->damageType == DAMAGE_SLASHING ||
	        weapon->damageType == DAMAGE_PIERCING);
}

namespace
{
uint8_t magicWeaponPropertyCost(uint8_t properties)
{
	uint8_t count = 0;
	const uint8_t bursts = properties & (WEAPON_PROPERTY_FLAMING_BURST |
        WEAPON_PROPERTY_ICY_BURST | WEAPON_PROPERTY_SHOCKING_BURST);
    // Count every magical flag once, then count burst flags a second time.
    for (uint8_t bits = bursts; bits != 0; bits >>= 1U)
        count += bits & 1U;
    properties &= WEAPON_MAGICAL_PROPERTY_MASK;
	while (properties != 0)
	{
		count += properties & 1U;
		properties >>= 1U;
	}
	return count;
}

void appendItemNamePart(char* buffer, size_t bufferSize, const char* part)
{
	if (buffer == nullptr || bufferSize == 0 || part == nullptr)
		return;
	const size_t used = strlen(buffer);
	if (used < bufferSize - 1)
		snprintf(buffer + used, bufferSize - used, "%s", part);
}

const char* getCompactItemBaseName(ItemID itemID, const char* normalName)
{
	switch (itemID)
	{
		case ITEM_COMPOSITE_LONGBOW: return "Comp Longbow";
		case ITEM_LIGHT_CROSSBOW: return "Lt Crossbow";
		case ITEM_HEAVY_CROSSBOW: return "Hv Crossbow";
		case ITEM_LIGHT_WOODEN_SHIELD: return "Lt Wood Shield";
		case ITEM_LIGHT_STEEL_SHIELD: return "Lt Steel Shield";
		case ITEM_HEAVY_WOODEN_SHIELD: return "Hv Wood Shield";
		case ITEM_HEAVY_STEEL_SHIELD: return "Hv Steel Shield";
		default: return normalName;
	}
}
}

bool isValidItemInstance(const ItemInstance& item, bool allowNone)
{
	if (item.itemID == ITEM_NONE)
	{
		return allowNone && item.enhancementBonus == 0 &&
		       item.weaponProperties == WEAPON_PROPERTY_NONE;
	}

	const Item* definition = getItem(item.itemID);
	if (definition == nullptr || item.enhancementBonus < 0 ||
	    item.enhancementBonus > 5 ||
	    (item.weaponProperties & ~WEAPON_PROPERTY_MASK) != 0)
	{
		return false;
	}

    if (const UniqueWeaponTemplate* unique = getUniqueWeaponTemplate(item.itemID))
        return item.enhancementBonus == unique->enhancement &&
               item.weaponProperties == unique->properties;

	if (definition->type == ITEMTYPE_WEAPON)
	{
		if (!isManufacturedWeapon(item.itemID) &&
		    item.weaponProperties != WEAPON_PROPERTY_NONE)
			return false;
		if (hasWeaponProperty(item, WEAPON_PROPERTY_MASTERWORK) &&
		    item.enhancementBonus != 0)
			return false;
		if ((item.weaponProperties & WEAPON_MAGICAL_PROPERTY_MASK) != 0 &&
		    item.enhancementBonus < 1)
			return false;
		if (hasWeaponProperty(item, WEAPON_PROPERTY_KEEN) &&
		    !isKeenEligibleWeapon(item.itemID))
			return false;
		if ((hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING) &&
             hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING_BURST)) ||
            (hasWeaponProperty(item, WEAPON_PROPERTY_FROST) &&
             hasWeaponProperty(item, WEAPON_PROPERTY_ICY_BURST)) ||
            (hasWeaponProperty(item, WEAPON_PROPERTY_SHOCK) &&
             hasWeaponProperty(item, WEAPON_PROPERTY_SHOCKING_BURST)))
            return false;
        return getEffectiveEnhancementBonus(item) <= 10;
	}

    if (item.weaponProperties != WEAPON_PROPERTY_NONE &&
        !(isEnhanceableEquipment(item.itemID) &&
          item.weaponProperties == WEAPON_PROPERTY_MASTERWORK &&
          item.enhancementBonus == 0))
        return false;
	return definition->type == ITEMTYPE_ARMOR ||
	       definition->type == ITEMTYPE_SHIELD || item.enhancementBonus == 0;
}

bool isEnhanceableEquipment(ItemID itemID)
{
    return isManufacturedWeapon(itemID) ||
           (itemID >= ITEM_PADDED_ARMOR && itemID <= ITEM_FULL_PLATE) ||
           getShield(itemID) != nullptr;
}

bool isMasterworkEquipment(const ItemInstance& item)
{
    return (isUniqueWeapon(item.itemID) || isEnhanceableEquipment(item.itemID)) &&
           (item.enhancementBonus > 0 ||
            hasWeaponProperty(item, WEAPON_PROPERTY_MASTERWORK));
}

ItemInstance makeMasterworkEquipment(ItemID itemID)
{
    ItemInstance item = makeItemInstance(itemID);
    if (isEnhanceableEquipment(itemID))
        item.weaponProperties = WEAPON_PROPERTY_MASTERWORK;
    return item;
}

bool tryMakeMagicEquipment(ItemID itemID, uint8_t enhancement,
                           uint8_t properties, ItemInstance& output)
{
    if (!isEnhanceableEquipment(itemID) || enhancement < 1 || enhancement > 5)
        return false;
    const ItemInstance candidate = {itemID, static_cast<int8_t>(enhancement), properties};
    if (!isValidItemInstance(candidate)) return false;
    output = candidate;
    return true;
}

bool tryAddWeaponSpecialAbility(ItemInstance& item, WeaponProperty property)
{
    const uint8_t bit = static_cast<uint8_t>(property);
    if (!isValidItemInstance(item) || !isManufacturedWeapon(item.itemID) ||
        bit == 0 || (bit & (bit - 1U)) != 0 ||
        (bit & WEAPON_MAGICAL_PROPERTY_MASK) == 0 ||
        hasWeaponProperty(item, property)) return false;
    ItemInstance candidate = item;
    candidate.weaponProperties |= bit;
    if (!isValidItemInstance(candidate)) return false;
    item = candidate;
    return true;
}

uint32_t getItemMagicalValue(const ItemInstance& item)
{
    if (!isValidItemInstance(item)) return 0;
    if (const UniqueWeaponTemplate* unique = getUniqueWeaponTemplate(item.itemID))
        return unique->marketValue - getItem(item.itemID)->value - 300UL;
    if (!isEnhanceableEquipment(item.itemID)) return 0;
    const uint32_t bonus = getEffectiveEnhancementBonus(item);
    return bonus * bonus * (isManufacturedWeapon(item.itemID) ? 2000UL : 1000UL);
}

uint32_t getItemMarketValue(const ItemInstance& item)
{
    if (!isValidItemInstance(item)) return 0;
    if (const UniqueWeaponTemplate* unique = getUniqueWeaponTemplate(item.itemID))
        return unique->marketValue;
    const uint32_t masterwork = isMasterworkEquipment(item)
        ? (isManufacturedWeapon(item.itemID) ? 300UL : 150UL) : 0;
    return getItem(item.itemID)->value + masterwork + getItemMagicalValue(item);
}

bool getEquipmentUpgradeCost(const ItemInstance& existing,
                             const ItemInstance& upgraded, uint32_t& cost)
{
    cost = 0;
    if (!isValidItemInstance(existing) || !isValidItemInstance(upgraded) ||
        !isEnhanceableEquipment(existing.itemID) ||
        existing.itemID != upgraded.itemID || upgraded.enhancementBonus < 1 ||
        upgraded.enhancementBonus < existing.enhancementBonus) return false;
    uint8_t retained = upgraded.weaponProperties;
    if (hasWeaponProperty(upgraded, WEAPON_PROPERTY_FLAMING_BURST))
        retained |= WEAPON_PROPERTY_FLAMING;
    if (hasWeaponProperty(upgraded, WEAPON_PROPERTY_ICY_BURST))
        retained |= WEAPON_PROPERTY_FROST;
    if (hasWeaponProperty(upgraded, WEAPON_PROPERTY_SHOCKING_BURST))
        retained |= WEAPON_PROPERTY_SHOCK;
    if ((existing.weaponProperties & WEAPON_MAGICAL_PROPERTY_MASK & ~retained) != 0)
        return false;
    const uint32_t oldValue = getItemMagicalValue(existing);
    const uint32_t newValue = getItemMagicalValue(upgraded);
    if (newValue < oldValue) return false;
    cost = newValue - oldValue;
    return true;
}

int getItemArmorCheckPenalty(const ItemInstance& item)
{
    const Armor* armor = getArmor(item.itemID);
    const Shield* shield = getShield(item.itemID);
    const int penalty = armor != nullptr ? armor->armorCheckPenalty :
        shield != nullptr ? shield->armorCheckPenalty : 0;
    return penalty < 0 && isMasterworkEquipment(item) ? penalty + 1 : penalty;
}

ItemInstance makeMasterworkWeapon(ItemID itemID)
{
	ItemInstance item = makeItemInstance(itemID);
	if (isManufacturedWeapon(itemID))
		item.weaponProperties = WEAPON_PROPERTY_MASTERWORK;
	return item;
}

ItemInstance makeMagicWeapon(ItemID itemID,
	                         uint8_t effectiveEnhancement,
	                         uint8_t desiredProperties)
{
	ItemInstance item = makeItemInstance(itemID);
	if (!isManufacturedWeapon(itemID) || effectiveEnhancement == 0)
		return item;

	if (effectiveEnhancement > 5)
		effectiveEnhancement = 5;
	// Preserve the original loot pool. Burst abilities are metadata only for now.
    desiredProperties &= WEAPON_PROPERTY_FLAMING | WEAPON_PROPERTY_FROST |
        WEAPON_PROPERTY_SHOCK | WEAPON_PROPERTY_KEEN;
	if (!isKeenEligibleWeapon(itemID))
		desiredProperties &= ~WEAPON_PROPERTY_KEEN;

	const WeaponProperty propertyOrder[] =
	{
		WEAPON_PROPERTY_FLAMING,
		WEAPON_PROPERTY_FROST,
		WEAPON_PROPERTY_SHOCK,
		WEAPON_PROPERTY_KEEN
	};
	const uint8_t maximumProperties = effectiveEnhancement - 1;
	for (WeaponProperty property : propertyOrder)
	{
		if ((desiredProperties & property) != 0 &&
		    magicWeaponPropertyCost(item.weaponProperties) <
		        maximumProperties)
		{
			item.weaponProperties |= property;
		}
	}

	item.enhancementBonus = static_cast<int8_t>(
		effectiveEnhancement -
		magicWeaponPropertyCost(item.weaponProperties));
	return item;
}

uint8_t getEffectiveEnhancementBonus(const ItemInstance& item)
{
	const uint8_t numeric = item.enhancementBonus > 0
		? static_cast<uint8_t>(item.enhancementBonus) : 0;
	return numeric + magicWeaponPropertyCost(item.weaponProperties);
}

int getItemWeaponAttackBonus(const ItemInstance& item)
{
	return calculateItemWeaponAttackBonus(
		getWeapon(item.itemID) != nullptr, item);
}

int getItemWeaponDamageBonus(const ItemInstance& item)
{
	return calculateItemWeaponDamageBonus(
		getWeapon(item.itemID) != nullptr, item);
}

uint8_t getWeaponElementalDamageDice(const ItemInstance& item,
	                                 DamageType damageType)
{
	switch (damageType)
	{
		case DAMAGE_FIRE:
			return hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING) ||
                   hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING_BURST) ? 1 : 0;
		case DAMAGE_COLD:
			return hasWeaponProperty(item, WEAPON_PROPERTY_FROST) ||
                   hasWeaponProperty(item, WEAPON_PROPERTY_ICY_BURST) ? 1 : 0;
		case DAMAGE_ELECTRIC:
			return hasWeaponProperty(item, WEAPON_PROPERTY_SHOCK) ||
                   hasWeaponProperty(item, WEAPON_PROPERTY_SHOCKING_BURST) ? 1 : 0;
		default:
			return 0;
	}
}

uint8_t getWeaponBurstCriticalDice(const ItemInstance& item, DamageType damageType,
                                   uint8_t criticalMultiplier, bool confirmed)
{
    if (!confirmed || criticalMultiplier < 2) return 0;
    bool burst = damageType == DAMAGE_FIRE
        ? hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING_BURST)
        : damageType == DAMAGE_COLD
            ? hasWeaponProperty(item, WEAPON_PROPERTY_ICY_BURST)
            : damageType == DAMAGE_ELECTRIC &&
              hasWeaponProperty(item, WEAPON_PROPERTY_SHOCKING_BURST);
    return burst ? (criticalMultiplier > 4 ? 3 : criticalMultiplier - 1) : 0;
}

void formatItemInstanceName(const ItemInstance& item,
	                        char* buffer,
	                        size_t bufferSize,
	                        bool compact)
{
	if (buffer == nullptr || bufferSize == 0)
		return;
	buffer[0] = '\0';
	const Item* definition = getItem(item.itemID);
	if (definition == nullptr)
	{
		snprintf(buffer, bufferSize, "%s",
		         item.itemID == ITEM_NONE ? "None" : "Unknown");
		return;
	}

    if (isUniqueWeapon(item.itemID)) {
        snprintf(buffer, bufferSize, "%s", definition->name);
        return;
    }

	if (hasWeaponProperty(item, WEAPON_PROPERTY_MASTERWORK))
		appendItemNamePart(buffer, bufferSize, compact ? "MW " : "Masterwork ");
	else if (item.enhancementBonus > 0)
	{
		char bonus[6];
		snprintf(bonus, sizeof(bonus), "+%d ", item.enhancementBonus);
		appendItemNamePart(buffer, bufferSize, bonus);
	}

	if (hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING))
		appendItemNamePart(buffer, bufferSize, compact ? "Flm " : "Flaming ");
	if (hasWeaponProperty(item, WEAPON_PROPERTY_FROST))
		appendItemNamePart(buffer, bufferSize, compact ? "Frst " : "Frost ");
	if (hasWeaponProperty(item, WEAPON_PROPERTY_SHOCK))
		appendItemNamePart(buffer, bufferSize, compact ? "Shk " : "Shock ");
    if (hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING_BURST))
        appendItemNamePart(buffer, bufferSize, compact ? "FlmB " : "Flaming Burst ");
    if (hasWeaponProperty(item, WEAPON_PROPERTY_ICY_BURST))
        appendItemNamePart(buffer, bufferSize, compact ? "IcyB " : "Icy Burst ");
    if (hasWeaponProperty(item, WEAPON_PROPERTY_SHOCKING_BURST))
        appendItemNamePart(buffer, bufferSize, compact ? "ShkB " : "Shocking Burst ");
	if (hasWeaponProperty(item, WEAPON_PROPERTY_KEEN))
		appendItemNamePart(buffer, bufferSize, "Keen ");
	appendItemNamePart(buffer, bufferSize, compact
		? getCompactItemBaseName(item.itemID, definition->name)
		: definition->name);
}

const Scroll* getScroll(ItemID item)
{
	const Item* itemInfo = getItem(item);

	if (itemInfo == nullptr || itemInfo->type != ITEMTYPE_SCROLL ||
		itemInfo->effectIndex >= SCROLL_COUNT)
	{
		return nullptr;
	}

	const Scroll* scroll = &scrollDatabase[itemInfo->effectIndex];
	return isValidAbility(scroll->taughtAbility) ? scroll : nullptr;
}

bool useCureLightWoundsPotion(Character& character, int& amountRestored)
{
    amountRestored = 0;
    if (isCharacterInBeholderAntimagic(character)) return false;

    if (!hasItem(character, ITEM_POTION_CURE_LIGHT_WOUNDS) ||
        character.health.currentHP >= character.health.maxHP)
    {
        return false;
    }

    const int previousHP = character.health.currentHP;
    amountRestored = healCharacter(
        character,
        calculateCureLightWoundsPotionHealing(rollDice(1, 8)));

    if (!removeItem(character, ITEM_POTION_CURE_LIGHT_WOUNDS))
    {
        character.health.currentHP = previousHP;
        amountRestored = 0;
        return false;
    }

    return true;
}

PotionUseResult usePotion(Character& character, const ItemInstance& potion,
                          PotionUseOutcome& outcome, DamageType energyType)
{
    outcome = {};
    const Item* definition = getItem(potion.itemID);
    if (definition == nullptr || definition->type != ITEMTYPE_POTION ||
        !definition->consumable || !hasItem(character, potion))
        return POTION_USE_INVALID_ITEM;
    if (potion.itemID != ITEM_ANTIDOTE &&
        isCharacterInBeholderAntimagic(character))
        return POTION_USE_ANTIMAGIC;

    // Keep the established special consumables' transaction and cure logic.
    if (potion.itemID == ITEM_POTION_CURE_LIGHT_WOUNDS)
    {
        int healed = 0;
        if (!useCureLightWoundsPotion(character, healed))
            return character.health.currentHP >= character.health.maxHP
                ? POTION_USE_NO_EFFECT : POTION_USE_INVENTORY_ERROR;
        outcome.hpRestored = healed;
        return POTION_USE_SUCCESS;
    }
    if (potion.itemID == ITEM_POTION_FLY)
    {
        if (!useFlyPotion(character, 50))
            return POTION_USE_CONDITION_LIMIT;
        outcome.durationRounds = 50;
        return POTION_USE_SUCCESS;
    }
    if (potion.itemID == ITEM_MANA_POTION)
    {
        int restored = 0;
        const ManaPotionUseResult result = useManaPotion(character, potion, restored);
        outcome.mpRestored = restored;
        return result == MANA_POTION_USE_SUCCESS ? POTION_USE_SUCCESS :
            result == MANA_POTION_USE_INVENTORY_ERROR ? POTION_USE_INVENTORY_ERROR :
            result == MANA_POTION_USE_INVALID_ITEM ? POTION_USE_INVALID_ITEM :
            POTION_USE_NO_EFFECT;
    }
    if (potion.itemID == ITEM_ANTIDOTE)
    {
        const AntidoteUseResult result = useAntidote(character, potion);
        return result == ANTIDOTE_USE_SUCCESS ? POTION_USE_SUCCESS :
            result == ANTIDOTE_USE_INVENTORY_ERROR ? POTION_USE_INVENTORY_ERROR :
            result == ANTIDOTE_USE_INVALID_ITEM ? POTION_USE_INVALID_ITEM :
            POTION_USE_NO_EFFECT;
    }

    const int oldHP = character.health.currentHP;
    const int oldMaxHP = character.health.maxHP;
    const ConditionData oldConditions = character.conditions;
    ConditionType buffType = CONDITION_NONE;
    ConditionModifiers buff{};
    int rounds = 0;
    int amount = 0;
    switch (potion.itemID)
    {
        case ITEM_POTION_CURE_MODERATE_WOUNDS: amount = 3; break;
        case ITEM_POTION_CURE_SERIOUS_WOUNDS: amount = 5; break;
        case ITEM_POTION_CURE_CRITICAL_WOUNDS: amount = 7; break;
        case ITEM_POTION_BULLS_STRENGTH:
            buffType = CONDITION_BULLS_STRENGTH; buff.strBonus = 4; rounds = 30; break;
        case ITEM_POTION_CATS_GRACE:
            buffType = CONDITION_CATS_GRACE; buff.dexBonus = 4; rounds = 30; break;
        case ITEM_POTION_BEARS_ENDURANCE:
            buffType = CONDITION_BEARS_ENDURANCE; buff.conBonus = 4; rounds = 30; break;
        case ITEM_POTION_FOXS_CUNNING:
            buffType = CONDITION_FOXS_CUNNING; buff.intBonus = 4; rounds = 30; break;
        case ITEM_POTION_OWLS_WISDOM:
            buffType = CONDITION_OWLS_WISDOM; buff.wisBonus = 4; rounds = 30; break;
        case ITEM_POTION_EAGLES_SPLENDOR:
            buffType = CONDITION_EAGLES_SPLENDOR; buff.chaBonus = 4; rounds = 30; break;
        case ITEM_POTION_BARKSKIN:
            buffType = CONDITION_BARKSKIN; buff.acBonus = 2; rounds = 300; break;
        case ITEM_POTION_SHIELD_OF_FAITH:
            buffType = CONDITION_SHIELD_OF_FAITH; buff.acBonus = 2; rounds = 10; break;
        case ITEM_POTION_RESIST_ENERGY:
            if (energyType != DAMAGE_FIRE && energyType != DAMAGE_COLD &&
                energyType != DAMAGE_ACID && energyType != DAMAGE_ELECTRIC &&
                energyType != DAMAGE_SONIC)
                return POTION_USE_INVALID_ITEM;
            rounds = 300;
            if (!addEnergyResistance(character,
                                     static_cast<uint8_t>(energyType), 10, rounds))
                return POTION_USE_CONDITION_LIMIT;
            outcome.energyType = energyType;
            outcome.bonus = 10;
            break;
        case ITEM_POTION_PROTECTION_FROM_EVIL:
            buffType = CONDITION_PROTECTION_FROM_EVIL;
            buff.acBonus = 2; buff.saveBonus = 2; rounds = 10; break;
        case ITEM_POTION_REMOVE_FEAR:
            if (!hasCondition(character, CONDITION_FRIGHTENED))
                return POTION_USE_NO_EFFECT;
            removeCondition(character, CONDITION_FRIGHTENED);
            break;
        case ITEM_POTION_INVISIBILITY:
            buffType = CONDITION_POTION_INVISIBLE; rounds = 30; break;
        case ITEM_POTION_HASTE:
            buffType = CONDITION_HASTED;
            buff.speedBonus = 6; buff.attackBonus = 1;
            buff.acBonus = 1; buff.bonusAttacks = 1; rounds = 5; break;
        case ITEM_POTION_HEROISM:
            buffType = CONDITION_HEROISM;
            buff.attackBonus = 2; buff.saveBonus = 2; rounds = 500; break;
        case ITEM_POTION_WATER_BREATHING:
            buffType = CONDITION_WATER_BREATHING; rounds = 6000; break;
        default:
            return POTION_USE_INVALID_ITEM;
    }

    if (amount > 0)
    {
        if (character.health.currentHP >= character.health.maxHP)
            return POTION_USE_NO_EFFECT;
        const int dice = (amount + 1) / 2;
        outcome.hpRestored = healCharacter(character, rollDice(dice, 8) + amount);
        if (outcome.hpRestored <= 0)
            return POTION_USE_NO_EFFECT;
    }
    if (buffType != CONDITION_NONE &&
        !addCondition(character, buffType, buff, rounds))
        return POTION_USE_CONDITION_LIMIT;

    if (!removeItem(character, potion, 1))
    {
        character.health.currentHP = oldHP;
        character.health.maxHP = oldMaxHP;
        character.conditions = oldConditions;
        outcome = {};
        return POTION_USE_INVENTORY_ERROR;
    }
    outcome.durationRounds = rounds;
    if (buffType != CONDITION_NONE)
        outcome.bonus = potion.itemID == ITEM_POTION_HASTE ? 1 :
            potion.itemID == ITEM_POTION_HEROISM ||
            potion.itemID == ITEM_POTION_BARKSKIN ||
            potion.itemID == ITEM_POTION_SHIELD_OF_FAITH ||
            potion.itemID == ITEM_POTION_PROTECTION_FROM_EVIL ? 2 :
            potion.itemID >= ITEM_POTION_BULLS_STRENGTH &&
            potion.itemID <= ITEM_POTION_EAGLES_SPLENDOR ? 4 : 0;
    return POTION_USE_SUCCESS;
}

bool useFlyPotion(Character& character, int rounds)
{
    if (isCharacterInBeholderAntimagic(character)) return false;
    if (rounds <= 0 || !hasItem(character, ITEM_POTION_FLY))
        return false;

    const Condition* previous = getCondition(character, CONDITION_FLYING);
    const int previousRounds = previous != nullptr
        ? previous->roundsRemaining : -1;
    const int previousAltitude = previous != nullptr ? previous->value : 0;
    if (!addCondition(character, CONDITION_FLYING,
                      previousAltitude > 0 ? previousAltitude : 1, rounds))
        return false;
    if (!removeItem(character, ITEM_POTION_FLY, 1))
    {
        if (previousRounds < 0)
            removeCondition(character, CONDITION_FLYING);
        else
            addCondition(character, CONDITION_FLYING,
                         previousAltitude, previousRounds);
        return false;
    }

    removeCondition(character, CONDITION_PIT_BOTTOM);
    return true;
}

ScrollLearnResult learnSpellFromScroll(
	Character& character,
	AbilityID abilityID)
{
	const Ability* ability = getAbility(abilityID);

	if (ability == nullptr || !isValidAbility(abilityID))
		return SCROLL_LEARN_INVALID_SCROLL;

	if (character.characterClass != CLASS_WIZARD ||
		!character.magic.arcaneCaster)
	{
		return SCROLL_LEARN_NOT_ARCANE_CASTER;
	}

	if (ability->type != ABILITY_ARCANE ||
		ability->category != ABILITY_CATEGORY_SPELL)
	{
		return SCROLL_LEARN_CANNOT_LEARN;
	}

	if (knowsAbility(character, abilityID))
		return SCROLL_LEARN_ALREADY_KNOWN;

	if (character.magic.learning.active)
		return SCROLL_LEARN_CANNOT_LEARN;

	if (character.magic.knownAbilityCount >= MAX_KNOWN_ABILITIES)
		return SCROLL_LEARN_SPELLBOOK_FULL;

	return SCROLL_LEARN_SUCCESS;
}

ScrollLearnResult useSpellScroll(
	Character& character,
	const ItemInstance& scrollItem)
{
	if (isCharacterInBeholderAntimagic(character))
		return SCROLL_LEARN_INVALID_SCROLL;
	const Scroll* scroll = getScroll(scrollItem.itemID);

	if (scroll == nullptr || !hasItem(character, scrollItem))
		return SCROLL_LEARN_INVALID_SCROLL;

	ScrollLearnResult result = learnSpellFromScroll(
		character, scroll->taughtAbility);

	if (result != SCROLL_LEARN_SUCCESS)
		return result;

	// Study and consumption are one transaction.  The spell is deliberately
	// not known until the required town rests have completed.
	if (!removeItem(character, scrollItem, 1))
		return SCROLL_LEARN_INVALID_SCROLL;

	const Ability* ability = getAbility(scroll->taughtAbility);
	character.magic.learning.active = true;
	character.magic.learning.ability = scroll->taughtAbility;
	character.magic.learning.restsRemaining = ability != nullptr && ability->level > 0
		? ability->level : 1;

	return SCROLL_LEARN_SUCCESS;
}

bool advanceSpellLearning(Character& character, bool& completed)
{
	completed = false;
	SpellLearningData& learning = character.magic.learning;
	if (!learning.active || !isValidAbility(learning.ability))
		return false;

	if (learning.restsRemaining > 0)
		learning.restsRemaining--;

	if (learning.restsRemaining > 0)
		return true;

    AbilityID completedAbility = ABILITY_NONE;
    completed = completeSpellLearning(character, completedAbility);
    return true;
}

int calculateCureLightWoundsPotionHealing(int naturalRoll)
{
    const int healing = naturalRoll + 1;
    return healing > 0 ? healing : 0;
}

bool completeSpellLearning(Character& character, AbilityID& completedAbility)
{
	completedAbility = ABILITY_NONE;
	SpellLearningData& learning = character.magic.learning;
	if (character.characterClass != CLASS_WIZARD || !learning.active ||
		!isValidAbility(learning.ability))
		return false;

	const AbilityID ability = learning.ability;
	learning = {};
	completedAbility = ability;
	return knowsAbility(character, ability) || learnAbility(character, ability);
}

ManaPotionUseResult useManaPotion(
	Character& character,
	const ItemInstance& potionItem,
	int& amountRestored)
{
	amountRestored = 0;

	const Item* item = getItem(potionItem.itemID);

	if (potionItem.itemID != ITEM_MANA_POTION || item == nullptr ||
		item->type != ITEMTYPE_POTION || !item->consumable ||
		!hasItem(character, potionItem))
	{
		return MANA_POTION_USE_INVALID_ITEM;
	}

	if (character.magic.maxMP <= 0)
		return MANA_POTION_USE_NO_MANA_POOL;

	if (character.magic.currentMP >= character.magic.maxMP)
	{
		if (character.magic.currentMP > character.magic.maxMP)
			character.magic.currentMP = character.magic.maxMP;

		return MANA_POTION_USE_MANA_FULL;
	}

	const int previousMP = character.magic.currentMP;
	amountRestored = restoreMana(character, MANA_POTION_RESTORE_AMOUNT);

	if (amountRestored <= 0)
		return MANA_POTION_USE_MANA_FULL;

	// Restoration and consumption are one transaction. If inventory mutation
	// unexpectedly fails, restore the exact pre-use MP value.
	if (!removeItem(character, potionItem, 1))
	{
		character.magic.currentMP = previousMP;
		amountRestored = 0;
		return MANA_POTION_USE_INVENTORY_ERROR;
	}

	return MANA_POTION_USE_SUCCESS;
}

AntidoteUseResult useAntidote(
    Character& character,
    const ItemInstance& antidoteItem)
{
    const Item* item = getItem(antidoteItem.itemID);
    if (antidoteItem.itemID != ITEM_ANTIDOTE || item == nullptr ||
        item->type != ITEMTYPE_POTION || !item->consumable ||
        !hasItem(character, antidoteItem))
    {
        return ANTIDOTE_USE_INVALID_ITEM;
    }

    if (!hasCondition(character, CONDITION_POISONED) &&
        !hasCondition(character, CONDITION_SLOWING_VENOM) &&
        getPoisonAffliction(character) == nullptr)
    {
        return ANTIDOTE_USE_NOT_POISONED;
    }

    if (!removeItem(character, antidoteItem, 1))
        return ANTIDOTE_USE_INVENTORY_ERROR;

    curePoison(character);
    return ANTIDOTE_USE_SUCCESS;
}

RationUseResult useRation(
    Character& character,
    RationRecoveryResult& result)
{
    result = RationRecoveryResult{};

    if (!hasItem(character, ITEM_RATIONS))
        return RATION_USE_NOT_AVAILABLE;

    const bool needsHP =
        character.health.currentHP < character.health.maxHP;
    const bool needsMP = character.magic.maxMP > 0 &&
        character.magic.currentMP < character.magic.maxMP;

    if (!needsHP && !needsMP)
        return RATION_USE_RESOURCES_FULL;

    const int previousHP = character.health.currentHP;
    const int previousMP = character.magic.currentMP;

    if (needsHP)
    {
        int amount = character.health.maxHP / 4;
        if (amount < 1)
            amount = 1;
        result.hpRestored = healCharacter(character, amount);
    }

    if (needsMP)
    {
        int amount = character.magic.maxMP / 4;
        if (amount < 1)
            amount = 1;
        result.mpRestored = restoreMana(character, amount);
    }

    if (result.hpRestored <= 0 && result.mpRestored <= 0)
    {
        character.health.currentHP = previousHP;
        character.magic.currentMP = previousMP;
        return RATION_USE_RESOURCES_FULL;
    }

    if (!removeItem(character, ITEM_RATIONS, 1))
    {
        character.health.currentHP = previousHP;
        character.magic.currentMP = previousMP;
        result = RationRecoveryResult{};
        return RATION_USE_INVENTORY_ERROR;
    }

    return RATION_USE_SUCCESS;
}
