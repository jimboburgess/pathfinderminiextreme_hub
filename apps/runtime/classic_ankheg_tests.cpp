#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/classicabilities.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monsterscripts.h"
#include "graphics/actionpose.h"
#include "graphics/display.h"
#include "graphics/monstersprites.h"
#include "map/mapeffects.h"

#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void testDefinitionAndEligibility()
{
    const Monster* m = getMonster(MONSTER_ANKHEG);
    check(MONSTER_ANKHEG == 55 && m &&
          std::strcmp(m->name, "Ankheg") == 0 &&
          m->challengeRating == CR_FIVE && m->hitDice == 7 &&
          m->baseAttack == 5 && m->armorClass == 18 &&
          m->fortitude == 8 && m->reflex == 4 && m->will == 3 &&
          m->speed == 6 && m->weapon == ITEM_BITE &&
          m->primaryNaturalDamageDice == 2 &&
          m->primaryNaturalDamageSides == 6 &&
          m->script == SCRIPT_MELEE && !m->isBoss,
          "Ankheg definition and stable ID");
    const AbilityScores& a = m->abilities;
    check(a.strength == 21 && a.dexterity == 12 &&
          a.constitution == 17 && a.intelligence == 1 &&
          a.wisdom == 13 && a.charisma == 6,
          "Ankheg ability scores");
    check(m->sprite == ankheg32x32 && m->sprite[0] == 0xF81F &&
          m->sprite[LRGSPRITE_W * LRGSPRITE_H - 1] == 0xF81F &&
          m->walkSprite && m->actionSprite && m->hitSprite,
          "32x32 transparent art and action poses");
    bool regular = false, boss = false;
    for (uint8_t level = 1; level <= 8; ++level)
        for (uint32_t roll = 0; roll < 80; ++roll) {
            const MonsterID id = getThemedMonster(ENCOUNTER_SPIDER,
                static_cast<uint8_t>(roll % 2), level,
                DUNGEON_ENCOUNTER_NORMAL, roll);
            const MonsterID leader = getThemedBossMonster(
                ENCOUNTER_SPIDER, 0, level, roll);
            check((id != MONSTER_ANKHEG && leader != MONSTER_ANKHEG) ||
                  level >= 6, "Ankheg level-six gate");
            check(id != MONSTER_ANKHEG ||
                  m->challengeRating <= dungeonEncounterCRLimit(level,
                      DUNGEON_ENCOUNTER_NORMAL, false),
                  "Ankheg obeys regular encounter CR budget");
            regular |= id == MONSTER_ANKHEG;
            boss |= leader == MONSTER_ANKHEG;
            check(getThemedBossMonster(ENCOUNTER_SPIDER, 1, level, roll) !=
                  MONSTER_ANKHEG, "boss escort is not another Ankheg");
        }
    check(regular && boss &&
          dungeonThemeContainsMonster(ENCOUNTER_SPIDER, MONSTER_ANKHEG),
          "Ankheg joins regular and intermediate boss pools");

    Entity entities[1]{}; uint8_t count = 0;
    randomSeed(55);
    const uint16_t hp = getMonsterMaxHP(*m);
    randomSeed(55);
    Entity* spawned = spawnMonster(entities, count, MONSTER_ANKHEG, 4, 5);
    check(spawned && count == 1 &&
          spawned->character.health.maxHP == hp &&
          getEntityArmorClass(*spawned) == 18 &&
          spawned->spriteWidth == 32 && spawned->spriteHeight == 32 &&
          getEntityWalkSprite(*spawned) == m->walkSprite &&
          getEntityActionSprite(*spawned) == m->actionSprite &&
          getEntityHitSprite(*spawned) == m->hitSprite,
          "shared spawn, AC, HP, footprint, and poses");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*spawned, packed) &&
          inflatePersistentEntity(packed, restored) &&
          restored.monsterID == MONSTER_ANKHEG &&
          restored.spriteWidth == 32,
          "Ankheg identity survives persistence");
}

void resetRoom()
{
    clearMapEffects();
    gameState = GAME_DUNGEON;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
    dungeon.entityCount = 0;
    combat = Combat{};
    combat.active = true;
}

void testSprayAndPuddle()
{
    resetRoom();
    Entity* ankheg = spawnMonster(dungeon.entities, dungeon.entityCount,
                                  MONSTER_ANKHEG, 4, 5);
    Entity& victim = dungeon.entities[dungeon.entityCount++];
    victim = Entity{};
    victim.active = true; victim.type = ENTITY_PLAYER;
    victim.x = 8; victim.y = 5;
    victim.character.team = TEAM_PLAYER;
    victim.character.state = STATE_ALIVE;
    victim.character.health.currentHP = 50;
    victim.character.health.maxHP = 50;
    check(ankheg && canAnkhegAcidSpray(*ankheg, victim) &&
          isMonsterReadyForAction(ankheg),
          "Ankheg stops at spray range with line of sight");
    const AnkhegSprayResult hit = tryAnkhegAcidSpray(
        *ankheg, victim, 20, 12);
    const AbilityVisualEvent visual = getLastAbilityVisualEvent();
    check(hit.attempted && hit.hit && hit.damage == 12 &&
          hit.puddleCreated && ankheg->turn.standardActionUsed &&
          victim.character.health.currentHP == 38 &&
          visual.type == SPELL_VISUAL_PROJECTILE &&
          visual.animation == ANIM_ANKHEG_SPRAY &&
          visual.damageType == DAMAGE_ACID &&
          visual.sourceX == ankheg->x && visual.sourceY == ankheg->y &&
          visual.targetX == victim.x && visual.targetY == victim.y,
          "spray spends one action and broadcasts directional acid visual");
    check(hasMapEffectAt(MAP_EFFECT_ACID_PUDDLE, victim.x, victim.y) &&
          hasDifficultMapEffectAt(victim.x, victim.y) &&
          getMapEffectAt(victim.x, victim.y)->roundsRemaining == 2,
          "impact leaves a temporary difficult acid puddle");
    const AbilityVisualEvent copied = visual;
    replayAbilityVisualEvent(copied);
    check(getLastAbilityVisualEvent().serial == copied.serial &&
          getLastAbilityVisualEvent().animation == ANIM_ANKHEG_SPRAY &&
          getLastAbilityVisualEvent().sourceX == ankheg->x &&
          getLastAbilityVisualEvent().targetX == victim.x,
          "multiplayer visual replay retains spray source and target");
    const MapEffect savedPuddle = *getMapEffectAt(victim.x, victim.y);
    clearMapEffects();
    check(addMapEffect(savedPuddle) != nullptr &&
          hasMapEffectAt(MAP_EFFECT_ACID_PUDDLE, victim.x, victim.y),
          "puddle uses the existing snapshot-compatible map effect state");
    tickMapEffects();
    check(getMapEffectAt(victim.x, victim.y)->roundsRemaining == 1,
          "puddle remains for its first round");
    tickMapEffects();
    check(!hasMapEffectAt(MAP_EFFECT_ACID_PUDDLE, victim.x, victim.y) &&
          !hasDifficultMapEffectAt(victim.x, victim.y),
          "puddle expires and removes movement penalty");

    ankheg->turn.standardActionUsed = false;
    victim.character.health.currentHP = 50;
    check(addEnergyResistance(victim.character, DAMAGE_ACID, 10, 3),
          "acid resistance fixture");
    const AnkhegSprayResult resisted = tryAnkhegAcidSpray(
        *ankheg, victim, 20, 12);
    check(resisted.hit && resisted.damage == 2 &&
          victim.character.health.currentHP == 48,
          "shared acid resistance reduces spray without physical DR");
    clearCombatMapEffects();
    check(!hasMapEffectAt(MAP_EFFECT_ACID_PUDDLE, victim.x, victim.y),
          "combat cleanup removes puddle immediately");

    ankheg->turn.standardActionUsed = false;
    const uint16_t previousSerial = getLastAbilityVisualEvent().serial;
    const AnkhegSprayResult miss = tryAnkhegAcidSpray(
        *ankheg, victim, 1, 12);
    check(miss.attempted && !miss.hit && miss.damage == 0 &&
          !miss.puddleCreated && ankheg->turn.standardActionUsed &&
          getLastAbilityVisualEvent().serial != previousSerial &&
          !hasMapEffectAt(MAP_EFFECT_ACID_PUDDLE, victim.x, victim.y),
          "miss still animates and spends action without puddle");
    check(!tryAnkhegAcidSpray(*ankheg, victim, 20, 12).attempted,
          "Ankheg cannot spray twice in one turn");
    ankheg->turn.standardActionUsed = false;
    victim.x = 11;
    check(!canAnkhegAcidSpray(*ankheg, victim),
          "spray cannot exceed four-tile footprint distance");
    victim.x = 8;
    for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
        dungeon.rooms[0].map.tiles[y][7] = TILE_WALL;
    check(!canAnkhegAcidSpray(*ankheg, victim),
          "wall blocks acid spray line of sight");
    for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
        dungeon.rooms[0].map.tiles[y][7] = TILE_FLOOR;
    victim.x = 6;
    check(!canAnkhegAcidSpray(*ankheg, victim) &&
          canMonsterReachTarget(*ankheg, victim),
          "Ankheg bites in melee instead of spraying");
    clearMapEffects();
    combat = Combat{};
    gameState = GAME_TOWN;
}
}

int main()
{
    try {
        testDefinitionAndEligibility();
        testSprayAndPuddle();
        std::cout << "Ankheg definitions, acid spray, visuals, and puddle passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
