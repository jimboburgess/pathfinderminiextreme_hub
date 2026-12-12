#include "runtime.h"
#include "controller_slots.h"
#include "characters/abilities.h"
#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "graphics/display.h"
#include "input/menu.h"
#include "map/activemap.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace pfme::runtime;

void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void wait(unsigned milliseconds)
{
    while (milliseconds != 0)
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
    tap("a");
    tap("a");
    tap("a");
    tap("a");
    tap("a");
    tap("encoder");
    check(gameState == GAME_TOWN, "town");
    tap("cw");
    tap("cw");
    tap("a");
    if (menuState.isOpen) tap("a");
    check(gameState == GAME_DUNGEON && dungeon.runActive, "dungeon");
}

Entity* prepareOpenRoom()
{
    Entity* actor = getActiveMapPlayer();
    check(actor != nullptr, "active player");
    actor->x = 7;
    actor->y = 6;
    actor->character.characterClass = CLASS_WIZARD;
    actor->character.level = 5;
    actor->character.state = STATE_ALIVE;
    actor->character.team = TEAM_PLAYER;
    actor->character.magic.currentMP = 40;
    actor->character.magic.maxMP = 40;
    actor->turn = TurnState{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[dungeon.currentRoom].map.tiles[y][x] = TILE_FLOOR;
    for (uint8_t index = 0; index < dungeon.entityCount; ++index)
    {
        Entity& entity = dungeon.entities[index];
        if (&entity != actor && entity.type == ENTITY_MONSTER)
            entity.active = false;
    }
    return actor;
}

Entity* spawnTarget(int x, int y)
{
    Entity* target = spawnMonster(
        dungeon.entities, dungeon.entityCount,
        MONSTER_GIANT_SPIDER,
        static_cast<uint8_t>(x), static_cast<uint8_t>(y));
    check(target != nullptr, "spawn target");
    target->active = true;
    target->awareOfPlayer = false;
    target->revealedToPlayer = true;
    target->character.state = STATE_ALIVE;
    target->character.team = TEAM_MONSTER;
    target->character.health.maxHP = 100;
    target->character.health.currentHP = 100;
    return target;
}

void resetExploration(Entity& actor)
{
    combat = Combat{};
    actor.turn = TurnState{};
    closeMenu();
}
}

int main()
{
    try
    {
        initializeControllers(2);
        ControllerState state;
        check(bindController(0, state), "bind controller");
        enterTestDungeon();
        Entity* actor = prepareOpenRoom();

        check(getAbilityDurationRounds(ABILITY_HASTE, 3, 5) == 3 &&
              getAbilityDurationRounds(ABILITY_HASTE, 12, 5) == 12,
              "rounds-per-level duration scales with caster level");
        check(getAbilityDurationRounds(ABILITY_SHIELD, 5, 10) == 50,
              "minutes-per-level duration converts to rounds");
        check(getAbilityDurationRounds(ABILITY_MAGE_ARMOR, 5, 10) == 3000,
              "hours-per-level duration converts to rounds");
        check(getAbilityDurationRounds(ABILITY_CAUSE_FEAR, 20, 3) == 3,
              "fixed spell duration remains fixed");

        const Ability* magicMissile = getAbility(ABILITY_MAGIC_MISSILE);
        const Ability* fireball = getAbility(ABILITY_FIREBALL);
        check(magicMissile != nullptr && fireball != nullptr,
              "spell cost fixtures exist");
        check(magicMissile->mpCost != fireball->mpCost,
              "spell cost fixtures use different costs");
        char costText[64] = {};
        char expectedCostText[64] = {};
        check(formatSpellMenuCostText(
                  actor->character, ABILITY_MAGIC_MISSILE,
                  costText, sizeof(costText)),
              "Magic Missile cost formats");
        snprintf(expectedCostText, sizeof(expectedCostText),
                 "MP Cost: %u  Current MP: %d/%d",
                 static_cast<unsigned>(magicMissile->mpCost),
                 actor->character.magic.currentMP,
                 actor->character.magic.maxMP);
        check(std::strcmp(costText, expectedCostText) == 0,
              "Magic Missile shows canonical MP cost and current MP");
        check(formatSpellMenuCostText(
                  actor->character, ABILITY_FIREBALL,
                  costText, sizeof(costText)),
              "Fireball cost formats");
        snprintf(expectedCostText, sizeof(expectedCostText),
                 "MP Cost: %u  Current MP: %d/%d",
                 static_cast<unsigned>(fireball->mpCost),
                 actor->character.magic.currentMP,
                 actor->character.magic.maxMP);
        check(std::strcmp(costText, expectedCostText) == 0,
              "Fireball shows its different canonical MP cost");
        actor->character.magic.currentMP = magicMissile->mpCost - 1;
        check(formatSpellMenuCostText(
                  actor->character, ABILITY_MAGIC_MISSILE,
                  costText, sizeof(costText)),
              "insufficient spell cost formats");
        snprintf(expectedCostText, sizeof(expectedCostText),
                 "MP Cost: %u (Not enough MP)\nCurrent MP: %d/%d",
                 static_cast<unsigned>(magicMissile->mpCost),
                 actor->character.magic.currentMP,
                 actor->character.magic.maxMP);
        check(std::strcmp(costText, expectedCostText) == 0,
              "insufficient MP is explicit");
        actor->character.magic.currentMP = actor->character.magic.maxMP;

        check(feetToTiles(30) == 6, "thirty feet is six tiles");
        check(isAbilityTargetTileInRange(*actor, ABILITY_FIREBALL, 13, 6),
              "target range includes six-tile boundary");
        check(!isAbilityTargetTileInRange(*actor, ABILITY_FIREBALL, 14, 6),
              "target range excludes seventh tile");
        check(isAbilityTargetTileInRange(*actor, ABILITY_BLESS, 14, 11),
              "room-wide ally buff range matches resolver legality");
        check(isTileInRadiusAbilityArea(
                  *actor, ABILITY_FIREBALL, 10, 6, 11, 7),
              "burst includes radius boundary");
        check(!isTileInRadiusAbilityArea(
                  *actor, ABILITY_FIREBALL, 10, 6, 12, 6),
              "burst excludes beyond radius");
        check(isTileInDirectionalAbilityArea(
                  *actor, ABILITY_BURNING_HANDS, DIR_NORTH, 7, 3),
              "north cone reaches forward");
        check(isTileInDirectionalAbilityArea(
                  *actor, ABILITY_BURNING_HANDS, DIR_EAST, 10, 6),
              "east cone reaches forward");
        check(isTileInDirectionalAbilityArea(
                  *actor, ABILITY_BURNING_HANDS, DIR_SOUTH, 7, 9),
              "south cone reaches forward");
        check(isTileInDirectionalAbilityArea(
                  *actor, ABILITY_BURNING_HANDS, DIR_WEST, 4, 6),
              "west cone reaches forward");
        check(!isTileInDirectionalAbilityArea(
                  *actor, ABILITY_BURNING_HANDS, DIR_EAST, 7, 3),
              "east cone rotates away from north tile");
        check(isTileInDirectionalAbilityArea(
                  *actor, ABILITY_LIGHTNING_BOLT, DIR_EAST, 13, 6),
              "line reaches six-tile boundary");
        check(isTileInCenteredAbilityArea(
                  *actor, ABILITY_CHANNEL_ENERGY, 13, 6),
              "Channel Energy includes six-tile boundary");
        check(!isTileInCenteredAbilityArea(
                  *actor, ABILITY_CHANNEL_ENERGY, 14, 6),
              "Channel Energy excludes seventh tile");
        check(isTileInCenteredAbilityArea(
                  *actor, ABILITY_TURN_UNDEAD, 13, 6),
              "Turn Undead shares the six-tile radius");
        check(!isTileInRadiusAbilityArea(
                  *actor, ABILITY_FIREBALL, 0, 0, -1, 0),
              "radius preview clips at map edge");
        dungeon.rooms[dungeon.currentRoom].map.tiles[6][9] = TILE_WALL;
        check(isAbilityTargetTileInRange(
                  *actor, ABILITY_FIREBALL, 10, 5),
              "caster can place burst origin around wall edge");
        check(isTileInRadiusAbilityArea(
                  *actor, ABILITY_FIREBALL, 10, 5, 10, 6),
              "selected-origin burst reaches a tile visible from origin");
        check(!isTileInRadiusAbilityArea(
                  *actor, ABILITY_FIREBALL, 10, 5, 9, 6),
              "selected-origin burst does not shade a solid wall");
        check(!isTileInCenteredAbilityArea(
                  *actor, ABILITY_TURN_UNDEAD, 11, 6),
              "Turn Undead preview follows resolver line of sight");
        check(isTileInCenteredAbilityArea(
                  *actor, ABILITY_CHANNEL_ENERGY, 11, 6),
              "Channel Energy keeps its wall-independent radius rule");
        Entity* burstTarget = spawnTarget(10, 6);
        learnAbility(actor->character, ABILITY_FIREBALL);
        const int burstTargetHP = burstTarget->character.health.currentHP;
        const int burstCasterMP = actor->character.magic.currentMP;
        AbilityResolution burst = resolveAbilityAt(
            *actor, 10, 5, ABILITY_FIREBALL);
        check(burst.result == ABILITY_RESULT_SUCCESS,
              "selected-origin Fireball resolves around wall edge");
        check(burstTarget->character.health.currentHP < burstTargetHP,
              "Fireball resolver matches origin-based preview");
        const AbilityVisualEvent& fireballVisual = getLastAbilityVisualEvent();
        check(fireballVisual.type == SPELL_VISUAL_AREA &&
              fireballVisual.damageType == DAMAGE_FIRE &&
              fireballVisual.tileCount == 8,
              "Fireball animation event matches its eight legal affected tiles");
        burstTarget->active = false;
        actor->character.magic.currentMP = burstCasterMP;
        dungeon.rooms[dungeon.currentRoom].map.tiles[6][9] = TILE_FLOOR;

        learnAbility(actor->character, ABILITY_CURE_LIGHT_WOUNDS);
        check(isMenuItemVisible(MENU_CAST_SPELL),
              "Cast Spell is visible during exploration");
        actor->character.health.maxHP = 30;
        actor->character.health.currentHP = 20;
        actor->turn.standardActionUsed = true;
        const int healMP = actor->character.magic.currentMP;
        resetExploration(*actor);
        actor->turn.standardActionUsed = true;
        beginPlayerAbility(ABILITY_CURE_LIGHT_WOUNDS);
        check(isPlayerTargetingAbility(), "exploration heal targets normally");
        confirmPlayerAbility();
        check(!combat.active, "exploration heal does not start combat");
        check(actor->character.health.currentHP > 20, "exploration heal applies");
        check(actor->character.magic.currentMP == healMP - 2,
              "exploration heal spends MP on commit");

        learnAbility(actor->character, ABILITY_SHIELD);
        removeCondition(actor->character, CONDITION_SHIELD);
        actor->character.equipment.equipped[SLOT_ARMOR] = {};
        actor->character.equipment.equipped[SLOT_SHIELD] = {};
        const int unprotectedAC = getArmorClass(actor->character);
        const int shieldMP = actor->character.magic.currentMP;
        beginPlayerAbility(ABILITY_SHIELD);
        check(!combat.active, "exploration buff does not start combat");
        check(actor->character.magic.currentMP == shieldMP - 2,
              "exploration buff spends MP");
        check(hasCondition(actor->character, CONDITION_SHIELD),
              "Shield applies its typed condition");
        check(getArmorClass(actor->character) == unprotectedAC + 4,
              "Shield immediately updates effective and displayed AC");
        check(getCondition(actor->character, CONDITION_SHIELD)->roundsRemaining == 50,
              "Shield uses caster-level duration");

        actor->turn = TurnState{};
        learnAbility(actor->character, ABILITY_MAGE_ARMOR);
        AbilityResolution armor = resolveAbility(
            *actor, actor, ABILITY_MAGE_ARMOR);
        check(armor.result == ABILITY_RESULT_SUCCESS,
              "Mage Armor resolves on its caster");
        check(getArmorClass(actor->character) == unprotectedAC + 8,
              "Mage Armor armor bonus stacks with Shield shield bonus");
        const Condition* mageArmor = getCondition(
            actor->character, CONDITION_MAGE_ARMOR);
        check(mageArmor != nullptr && mageArmor->roundsRemaining == 3000,
              "Mage Armor applies one hour per caster level");
        const AbilityVisualEvent& armorVisual = getLastAbilityVisualEvent();
        check(armorVisual.type == SPELL_VISUAL_PROTECTION &&
              armorVisual.abilityID == ABILITY_MAGE_ARMOR &&
              armorVisual.targetX == actor->x &&
              armorVisual.targetY == actor->y,
              "Mage Armor visual event matches the actual recipient");
        actor->turn = TurnState{};
        const int armorAC = getArmorClass(actor->character);
        check(resolveAbility(*actor, actor, ABILITY_MAGE_ARMOR).result ==
                  ABILITY_RESULT_SUCCESS,
              "Mage Armor can be refreshed");
        check(getArmorClass(actor->character) == armorAC,
              "Mage Armor refresh does not stack its armor bonus");
        removeCondition(actor->character, CONDITION_MAGE_ARMOR);
        check(getArmorClass(actor->character) == unprotectedAC + 4,
              "Mage Armor AC is removed when the condition expires");

        Entity remoteEnemy{};
        remoteEnemy.active = true;
        remoteEnemy.type = ENTITY_MONSTER;
        remoteEnemy.character.team = TEAM_MONSTER;
        remoteEnemy.character.state = STATE_ALIVE;
        remoteEnemy.character.health.currentHP = 10;
        remoteEnemy.awareOfPlayer = true;
        check(!prepareExplorationAbilityCombat(
                  *actor, &remoteEnemy, ABILITY_MAGIC_MISSILE,
                  -1, -1, moveDirection),
              "aware enemy outside the active room does not start combat");

        learnAbility(actor->character, ABILITY_FIREBALL);
        const int emptyAreaMP = actor->character.magic.currentMP;
        beginPlayerAbility(ABILITY_FIREBALL);
        check(isPlayerTargetingGroundAbility(),
              "empty-room area spell can select a legal tile");
        confirmPlayerAbility();
        check(!combat.active,
              "empty-room area spell remains in exploration");
        check(actor->character.magic.currentMP ==
                  emptyAreaMP - getAbility(ABILITY_FIREBALL)->mpCost,
              "empty-room area spell spends its normal MP");

        Entity* target = spawnTarget(10, 6);
        removeCondition(actor->character, CONDITION_SHIELD);
        const int unawareBuffMP = actor->character.magic.currentMP;
        beginPlayerAbility(ABILITY_SHIELD);
        check(!combat.active,
              "buff near an unaware enemy remains in exploration");
        check(!target->awareOfPlayer,
              "non-hostile spell does not reveal or alert an enemy");
        check(actor->character.magic.currentMP == unawareBuffMP - 2,
              "unaware-room buff spends normal MP");

        removeCondition(actor->character, CONDITION_SHIELD);
        target->awareOfPlayer = true;
        actor->character.magic.currentMP = 40;
        actor->turn = TurnState{};
        beginPlayerAbility(ABILITY_SHIELD);
        check(combat.active,
              "spellcasting near an aware enemy starts combat");
        check(combat.openingAbilityInProgress &&
              combat.abilityResolutionPending,
              "aware-enemy spell is committed as the opening action");
        check(actor->turn.standardActionUsed,
              "aware-enemy opening buff spends the standard action");
        resetExploration(*actor);
        target->awareOfPlayer = false;
        target->revealedToPlayer = true;
        actor->character.magic.currentMP = 40;

        learnAbility(actor->character, ABILITY_MAGIC_MISSILE);
        const int cancelMP = actor->character.magic.currentMP;
        beginPlayerAbility(ABILITY_MAGIC_MISSILE);
        check(isPlayerTargetingAbility(), "hostile spell targeting starts");
        cancelPlayerAbility();
        check(!isPlayerTargetingAbility(), "cancel clears targeting");
        check(!combat.active, "cancel does not start combat");
        check(actor->character.magic.currentMP == cancelMP,
              "cancel spends no MP");

        closeMenu();
        beginPlayerAbility(ABILITY_FIREBALL);
        check(isPlayerTargetingGroundAbility(), "ground spell targeting");
        wait(30);
        int originX = 0;
        int originY = 0;
        check(getSelectedAbilityGroundTarget(originX, originY),
              "ground origin selected");
        const uint16_t* frame = pixels();
        check(frame[(originY * TILE_SIZE + 1) * 240 +
                    originX * TILE_SIZE + 1] == 0xC81F,
              "AoE preview reaches production framebuffer");
        cancelPlayerAbility();
        check(!combat.active, "ground cancel remains exploration");

        resetExploration(*actor);
        actor->character.magic.currentMP = 40;
        actor->turn.standardActionUsed = false;
        Entity* unawareBystander = spawnTarget(12, 6);
        Entity* awareEnemy = spawnTarget(13, 6);
        awareEnemy->awareOfPlayer = true;
        target->character.initiative = -100;
        unawareBystander->character.initiative = -100;
        awareEnemy->character.initiative = -100;
        const int targetHP = target->character.health.currentHP;
        beginPlayerAbility(ABILITY_MAGIC_MISSILE);
        check(getSelectedAbilityTarget() == target,
              "hostile target selected");
        confirmPlayerAbility();
        check(combat.active, "hostile exploration cast starts combat");
        check(combat.openingAbilityInProgress,
              "hostile spell is the opening action");
        check(combat.abilityResolutionPending,
              "opening result uses normal ability presentation");
        check(target->character.health.currentHP < targetHP,
              "opening spell resolves once");
        check(target->awareOfPlayer,
              "hostile spell alerts only its initially unaware target");
        check(!unawareBystander->awareOfPlayer,
              "targeted spell does not alert an unrelated enemy");
        check(isCombatParticipant(*target) &&
              isCombatParticipant(*unawareBystander) &&
              isCombatParticipant(*awareEnemy),
              "all living room enemies join initiative");
        check(target->character.initiative != -100 &&
              unawareBystander->character.initiative != -100 &&
              awareEnemy->character.initiative != -100,
              "aware and unaware room enemies both roll initiative");
        check(!hasInitialUnawareTurn(awareEnemy->turn),
              "aware enemy has no first-turn action restriction");
        check(hasInitialUnawareTurn(target->turn),
              "hostile spell preserves its target's initial unaware status");
        check(hasInitialUnawareTurn(unawareBystander->turn),
              "unaware enemy records its initial awareness separately");
        check(hasCondition(unawareBystander->character,
                           CONDITION_FLAT_FOOTED),
              "unaware enemy begins flat-footed");
        const int resolvedHP = target->character.health.currentHP;
        check(actor->turn.standardActionUsed,
              "opening spell commits the standard action");
        for (int i = 0; i < 800 && combat.openingAbilityInProgress; ++i)
            wait(10);
        check(!combat.openingAbilityInProgress,
              "opening spell transitions to initiative");
        check(combat.openingAbilityPlayerID == actor->ownerPlayerID,
              "opening caster action marker survives initiative setup");
        check(combat.active && combat.phase == COMBAT_INITIATIVE,
              "normal initiative follows opening spell");
        check(target->character.health.currentHP == resolvedHP,
              "opening spell is not duplicated");
        uint8_t actorTurn = 0;
        for (; actorTurn < combat.combatantCount; ++actorTurn)
            if (combat.initiativeOrder[actorTurn] == actor) break;
        check(actorTurn < combat.combatantCount,
              "opening caster remains in initiative");
        combat.currentTurnIndex = actorTurn;
        wait(2100);
        Entity* openingCasterTurn = getCurrentCombatant();
        check(openingCasterTurn != nullptr, "opening caster turn exists");
        check(openingCasterTurn->ownerPlayerID == actor->ownerPlayerID,
              "opening caster owns the selected initiative turn");
        check(combat.openingAbilityPlayerID == INVALID_PLAYER_ID,
              "opening action marker is consumed at turn start");
        check(openingCasterTurn->turn.standardActionUsed,
              "opening spell gives no free second standard action");
        check(!openingCasterTurn->turn.moveActionUsed,
              "opening caster retains the first move action");

        unawareBystander->awareOfPlayer = true;
        resetActions(unawareBystander);
        check(!hasCondition(unawareBystander->character,
                            CONDITION_FLAT_FOOTED),
              "unaware enemy stops being flat-footed on its first turn");
        check(unawareBystander->turn.standardActionUsed &&
              !unawareBystander->turn.moveActionUsed,
              "initially unaware enemy receives only a Move Action");
        check(unawareBystander->turn.movementRemaining ==
                  getEffectiveSpeed(unawareBystander->character),
              "initially unaware enemy retains normal first-turn movement");
        check(!hasInitialUnawareTurn(unawareBystander->turn),
              "first-turn restriction is consumed exactly once");
        resetActions(unawareBystander);
        check(!unawareBystander->turn.standardActionUsed &&
              !unawareBystander->turn.moveActionUsed,
              "initially unaware enemy acts normally on its second turn");
        resetActions(awareEnemy);
        check(!awareEnemy->turn.standardActionUsed &&
              !awareEnemy->turn.moveActionUsed,
              "aware enemy acts normally on its first turn");

        resetExploration(*actor);
        actor->character.characterClass = CLASS_CLERIC;
        actor->character.classAbilities.channelEnergyCurrent = 1;
        beginChannelEnergyPreview();
        check(isPlayerTargetingCenteredAbility(),
              "Channel Energy shows centered preview");
        cancelPlayerAbility();
        check(actor->character.classAbilities.channelEnergyCurrent == 1,
              "centered preview cancel spends no use");

        combat = Combat{};
        combat.active = true;
        combat.phase = COMBAT_TURN;
        combat.waitingForPlayer = true;
        combat.combatantCount = 1;
        combat.initiativeOrder[0] = actor;
        actor->turn = TurnState{};
        learnAbility(actor->character, ABILITY_TURN_UNDEAD);
        beginPlayerAbility(ABILITY_TURN_UNDEAD);
        check(isPlayerTargetingCenteredAbility(),
              "Turn Undead shows centered preview");
        cancelPlayerAbility();

        std::cout << "PASS exploration spellcasting, shared geometry, "
                     "opening hostile casts, and ability previews\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAILED: " << error.what() << "; "
                  << diagnostic() << '\n';
        return 1;
    }
}
