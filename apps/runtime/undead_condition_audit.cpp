#include "characters/conditions.h"
#include "characters/combat_rules.h"
#include "characters/items.h"
#include "data/dice.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/supernaturalundead.h"
#include "dungeon/monstervariants.h"
#include <Arduino.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
constexpr unsigned levels[] = {1,3,5,7,8,10,12,13,15,17,20};
constexpr CharacterClass classes[] = {CLASS_FIGHTER,CLASS_ROGUE,
    CLASS_WIZARD,CLASS_CLERIC};
const char* className(CharacterClass role) {
    switch (role) {
        case CLASS_FIGHTER: return "Fighter";
        case CLASS_ROGUE: return "Rogue";
        case CLASS_WIZARD: return "Wizard";
        case CLASS_CLERIC: return "Cleric";
    }
    return "Unknown";
}
enum Scenario { CONTACT, FEAR, STENCH };
struct Case { MonsterID id; unsigned minimum; Scenario scenario; };
constexpr Case cases[] = {
    {MONSTER_GHOUL,3,CONTACT}, {MONSTER_GHAST,5,CONTACT},
    {MONSTER_WIGHT,5,CONTACT}, {MONSTER_WRAITH,8,CONTACT},
    {MONSTER_VAMPIRE,12,CONTACT}, {MONSTER_DEATH_KNIGHT,13,CONTACT},
    {MONSTER_LICH,15,CONTACT}, {MONSTER_ANCIENT_LICH,17,CONTACT},
    {MONSTER_GHAST,5,STENCH}, {MONSTER_MUMMY,7,FEAR},
    {MONSTER_MUMMY_LORD,10,FEAR}, {MONSTER_DEATH_KNIGHT,13,FEAR},
    {MONSTER_LICH,15,FEAR}, {MONSTER_ANCIENT_LICH,17,FEAR}
};
const char* scenarioName(Scenario kind) {
    return kind == CONTACT ? "contact" : kind == FEAR ? "fear" : "stench";
}
Character characterFor(CharacterClass role, unsigned level) {
    Character character{};
    character.characterClass = role;
    character.level = static_cast<uint8_t>(level);
    character.abilities.strength = role == CLASS_FIGHTER ? 16 : 12;
    character.abilities.dexterity = role == CLASS_ROGUE ? 18 : 12;
    character.abilities.constitution = role == CLASS_WIZARD ? 12 : 14;
    character.abilities.wisdom = role == CLASS_CLERIC ? 16 : 10;
    character.abilities.intelligence = role == CLASS_WIZARD ? 16 : 10;
    character.state = STATE_ALIVE;
    character.team = TEAM_PLAYER;
    const ItemID armor = role==CLASS_FIGHTER ? ITEM_FULL_PLATE :
        role==CLASS_ROGUE ? ITEM_STUDDED_LEATHER :
        role==CLASS_CLERIC ? ITEM_BREASTPLATE : ITEM_NONE;
    const ItemID shield = role==CLASS_FIGHTER || role==CLASS_CLERIC ?
        ITEM_HEAVY_STEEL_SHIELD : ITEM_NONE;
    character.equipment.equipped[SLOT_ARMOR]=makeItemInstance(armor);
    character.equipment.equipped[SLOT_SHIELD]=makeItemInstance(shield);
    character.equipment.equipped[SLOT_ARMOR].enhancementBonus=
        armor==ITEM_NONE ? 0 : std::min<unsigned>(5,level/4);
    character.equipment.equipped[SLOT_SHIELD].enhancementBonus=
        shield==ITEM_NONE ? 0 : std::min<unsigned>(5,level/4);
    character.health.currentHP = character.health.maxHP = getMaxHP(character);
    return character;
}
void floorRoom() {
    gameState = GAME_DUNGEON;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    for (int y=0; y<ROOM_HEIGHT; ++y)
        for (int x=0; x<ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}
}
int main(int argc, char** argv) {
    try {
        const unsigned trials = argc > 1 ? std::stoul(argv[1]) : 1000;
        const char* path = argc > 2 ? argv[2] : "undead_c5_conditions.csv";
        std::ofstream out(path);
        if (!out) throw std::runtime_error("cannot create condition CSV");
        out << "level,class,monster_id,monster_name,scenario,trials,contact_hits,contact_attempts,save_successes,failed_saves,applications,reapplications_while_active,avg_lost_turns,max_consecutive_lost,avg_condition_turns\n";
        floorRoom();
        for (unsigned level : levels)
            for (CharacterClass role : classes)
                for (const Case& scenario : cases) {
                    if (level < scenario.minimum) continue;
                    uint64_t saved=0, failed=0, applied=0, repeated=0;
                    uint64_t contactHits=0, contactAttempts=0;
                    uint64_t lost=0, active=0;
                    unsigned maxStreak=0;
                    for (unsigned trial=0; trial<trials; ++trial) {
                        randomSeed(0xC5100000u + level*100000u +
                            static_cast<unsigned>(role)*10000u +
                            static_cast<unsigned>(scenario.id)*111u +
                            static_cast<unsigned>(scenario.scenario)*1000u + trial);
                        Entity source{};
                        source.active=true; source.type=ENTITY_MONSTER;
                        source.monsterID=scenario.id; source.monster=getMonster(scenario.id);
                        source.x=4; source.y=4;
                        source.character.team=TEAM_MONSTER;
                        source.character.state=STATE_ALIVE;
                        source.character.abilities=source.monster->abilities;
                        Entity target{};
                        target.active=true; target.type=ENTITY_PLAYER;
                        target.x=5; target.y=4;
                        target.character=characterFor(role,level);
                        unsigned streak=0;
                        for (unsigned turn=0; turn<10; ++turn) {
                            const ConditionType observed = scenario.scenario == STENCH ?
                                CONDITION_SICKENED : scenario.scenario == FEAR ?
                                CONDITION_FRIGHTENED :
                                (scenario.id==MONSTER_GHOUL || scenario.id==MONSTER_GHAST ||
                                 scenario.id==MONSTER_LICH || scenario.id==MONSTER_ANCIENT_LICH ?
                                 CONDITION_PARALYZED : CONDITION_LIFE_DRAIN);
                            const bool already=hasCondition(target.character,observed);
                            UndeadEffectResult effect=UNDEAD_EFFECT_NONE;
                            const int roll=rollDie(20);
                            if (scenario.scenario==CONTACT) {
                                const AbilityScore ability = scenario.id==MONSTER_WRAITH ?
                                    ABILITY_DEXTERITY : ABILITY_STRENGTH;
                                const int bonus=source.monster->baseAttack+
                                    getAbilityModifier(source.character,ability);
                                const int ac=supernaturalAttackTargetAC(source,target);
                                ++contactAttempts;
                                if (resolveAttackRoll(rollDie(20),bonus,ac,20,false).hit) {
                                    ++contactHits;
                                    effect=resolveUndeadContact(source,target,1,roll);
                                }
                            }
                            else if (scenario.scenario==FEAR)
                                effect=resolveMummyDespair(source,target,0,roll);
                            else effect=resolveGhastStench(source,target,0,roll);
                            saved += effect==UNDEAD_EFFECT_RESISTED;
                            failed += effect==UNDEAD_EFFECT_APPLIED;
                            applied += effect==UNDEAD_EFFECT_APPLIED;
                            repeated += already && effect==UNDEAD_EFFECT_APPLIED;
                            active += hasCondition(target.character,observed);
                            const bool prevented=advanceSupernaturalConditionsAtTurnStart(
                                target.character);
                            lost += prevented;
                            streak=prevented ? streak+1 : 0;
                            maxStreak=std::max(maxStreak,streak);
                        }
                    }
                    if (repeated != 0)
                        throw std::runtime_error("active undead condition refreshed");
                    if (scenario.scenario != CONTACT && saved+failed != trials)
                        throw std::runtime_error("aura save was duplicated or skipped");
                    out << level << ',' << className(role) << ',' << scenario.id
                        << ',' << getMonster(scenario.id)->name << ','
                        << scenarioName(scenario.scenario) << ',' << trials
                        << ',' << contactHits << ',' << contactAttempts
                        << ',' << saved << ',' << failed << ',' << applied
                        << ',' << repeated << ',' << double(lost)/trials
                        << ',' << maxStreak << ',' << double(active)/trials << '\n';
                }
        std::cout << "PASS deterministic undead condition samples\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
