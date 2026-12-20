#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "data/progression.h"
#include "dungeon/classicabilities.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monsterscripts.h"
#include "dungeon/tarrasque.h"
#include "graphics/display.h"
#include "graphics/monstersprites.h"
#include "map/activemap.h"
#include "multiplayer/network_protocol.h"
#include <iostream>
#include <stdexcept>

static void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

static void resetRoom() {
    gameState = GAME_DUNGEON;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    combat = Combat{};
    for (Entity& entity : dungeon.activeDungeonEntities) entity = Entity{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}

static Entity& spawnTarrasque() {
    Entity* boss = spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_TARRASQUE,2,2);
    check(boss != nullptr,"explicit debug spawn");
    boss->awareOfPlayer = true;
    boss->turn.movementRemaining = boss->character.speed;
    return *boss;
}

static Entity& spawnPlayer(int x,int y) {
    Entity* player = spawnEntity(dungeon.entities,dungeon.entityCount,
        ENTITY_PLAYER,x,y);
    check(player != nullptr,"player spawn");
    player->character.team = TEAM_PLAYER;
    player->character.state = STATE_ALIVE;
    player->character.health = {1000,1000};
    player->character.abilities = {20,20,20,20,20,20};
    return *player;
}

int main() {
    try {
        check(MONSTER_TARRASQUE == 65 && CR_TWENTY_FIVE == 28,
            "appended serialized IDs");
        const Monster* definition = getMonster(MONSTER_TARRASQUE);
        check(definition && definition->challengeRating == CR_TWENTY_FIVE &&
            definition->hitDice == 30 && definition->hitDieSides == 10 &&
            definition->baseAttack == 30 && definition->armorClass == 40 &&
            definition->sprite == tarrasque64x64 &&
            definition->walkSprite && definition->actionSprite &&
            definition->hitSprite && definition->isBoss,
            "definition, art, and poses");
        check(getExperienceAward(CR_TWENTY_FIVE) == 1638400u,
            "CR 25 XP fits 32-bit storage");
        Character experienceCap{};
        experienceCap.level = 20;
        experienceCap.xp = UINT32_MAX - 10;
        awardExperience(experienceCap,getExperienceAward(CR_TWENTY_FIVE));
        check(experienceCap.xp == UINT32_MAX && experienceCap.level == 20,
            "large reward saturates XP without exceeding level cap");
        Entity invalidVariant{};
        check(!initializeMonsterDefinitionState(invalidVariant,
            MONSTER_TARRASQUE,MONSTER_VETERAN),
            "unique superboss does not gain a variant");
        for (int theme = ENCOUNTER_GOBLIN; theme <= ENCOUNTER_SPIDER;
             ++theme)
            for (int level = 1; level <= 20; ++level)
                for (uint32_t roll = 0; roll < 256; ++roll) {
                    check(getThemedMonster(static_cast<EncounterTheme>(theme),
                        0,level,DUNGEON_ENCOUNTER_NORMAL,roll) !=
                        MONSTER_TARRASQUE,"absent from normal encounters");
                    check(getThemedBossMonster(
                        static_cast<EncounterTheme>(theme),0,level,roll) !=
                        MONSTER_TARRASQUE,"absent from dungeon bosses");
                }

        resetRoom();
        Entity& boss = spawnTarrasque();
        Entity& player = spawnPlayer(7,3);
        check(boss.character.health.currentHP == 525 &&
            boss.character.health.maxHP == 525 &&
            getEntityTileWidth(boss) == 4 &&
            getEntityTileHeight(boss) == 4,
            "fixed HP and four-tile footprint");
        check(canMonsterMoveTo(&boss,1,2) &&
            !canMonsterMoveTo(&boss,ROOM_WIDTH-3,2),
            "large footprint stays inside room bounds");
        boss.character.health.currentHP = 400;
        check(beginTarrasqueTurn(boss) == 40 &&
            boss.character.health.currentHP == 440 &&
            hasCondition(boss.character,CONDITION_TARRASQUE_ROARED),
            "regeneration at turn start");
        boss.character.health.currentHP = 520;
        check(beginTarrasqueTurn(boss) == 5 &&
            boss.character.health.currentHP == 525,
            "regeneration caps at max HP");
        boss.character.health.currentHP = 0;
        check(beginTarrasqueTurn(boss) == 0,
            "defeated Tarrasque cannot revive");
        boss.character.health.currentHP = 525;
        check(mitigateTarrasquePhysicalDamage(boss,DAMAGE_SLASHING,25)==10 &&
            mitigateTarrasquePhysicalDamage(boss,DAMAGE_PIERCING,10)==0 &&
            mitigateTarrasquePhysicalDamage(boss,DAMAGE_FIRE,25)==25,
            "physical DR excludes energy");
        check(applyEnergyMitigation(boss.character,DAMAGE_FIRE,25)==0 &&
            applyEnergyMitigation(boss.character,DAMAGE_ACID,25)==0,
            "fire and acid immunity");
        check(!canReceiveCondition(boss.character,CONDITION_PARALYZED) &&
            !canReceiveCondition(boss.character,CONDITION_POISONED),
            "supported immunities");
        check(resolveTarrasquePresence(boss,player,0,1) &&
            hasCondition(player.character,CONDITION_FRIGHTENED) &&
            !resolveTarrasquePresence(boss,player,0,1),
            "fear resolves once per source");
        NetworkCharacterState sent{};
        sent.playerID = 0;
        sent.characterClass = CLASS_FIGHTER;
        sent.level = 20;
        sent.currentHP = 100;
        sent.maxHP = 100;
        sent.conditionCount = 2;
        sent.conditions[0].type = CONDITION_FRIGHTENED;
        sent.conditions[0].roundsRemaining = 3;
        sent.conditions[1].type = CONDITION_TARRASQUE_FEAR_RESOLVED;
        sent.conditions[1].value = 1;
        uint8_t wire[NETWORK_MAX_PAYLOAD_SIZE]{};
        size_t wireSize = 0;
        NetworkCharacterState received{};
        check(encodeNetworkCharacterState(sent,wire,sizeof(wire),wireSize) &&
            decodeNetworkCharacterState(wire,wireSize,received) &&
            received.conditionCount == 2 &&
            received.conditions[0].roundsRemaining == 3 &&
            received.conditions[1].type ==
                CONDITION_TARRASQUE_FEAR_RESOLVED &&
            received.conditions[1].value == 1,
            "fear duration and per-source immunity survive network wire");
        check(resolveAberrationContact(boss,player,10,true,20,20) ==
            ABERRATION_APPLIED && getValidGrabber(player) == &boss,
            "bite reuses action-based Grab");
        releaseAberrationGrabsFrom(boss);
        check(!hasCondition(player.character,
            CONDITION_ABERRATION_GRABBED),
            "grab releases without orphaned condition");
        check(beginTarrasqueRush(boss,20) &&
            boss.turn.movementRemaining == 30 &&
            !beginTarrasqueRush(boss,20),
            "rush speed and cooldown");
        for (int turn = 0; turn < 10; ++turn) {
            processConditionsAtTurnStart(boss.character);
            boss.turn = TurnState{};
            boss.turn.movementRemaining = boss.character.speed;
            check(!beginTarrasqueRush(boss,20),
                "rush unavailable for ten intervening turns");
        }
        processConditionsAtTurnStart(boss.character);
        check(beginTarrasqueRush(boss,20) &&
            hasCondition(boss.character,CONDITION_TARRASQUE_ROARED),
            "rush returns after cooldown without replaying roar");
        check(tarrasqueAttackProfile(0).threat == 15 &&
            tarrasqueAttackProfile(0).multiplier == 3 &&
            tarrasqueAttackProfile(5).reach == 4,
            "bite critical and extended tail reach");

        player.character.characterClass = CLASS_WIZARD;
        removeCondition(player.character,CONDITION_FRIGHTENED);
        player.character.level = 20;
        player.character.magic.currentMP = 100;
        player.character.magic.maxMP = 100;
        learnAbility(player.character,ABILITY_MAGIC_MISSILE);
        const int bossHP = boss.character.health.currentHP;
        const int casterMP = player.character.magic.currentMP;
        const AbilityResolution missile = resolveAbility(player,&boss,
            ABILITY_MAGIC_MISSILE);
        check(missile.result == ABILITY_RESULT_SUCCESS &&
            missile.carapaceDeflected &&
            boss.character.health.currentHP == bossHP &&
            player.character.magic.currentMP < casterMP,
            "Magic Missile deflected after paying normal cost");
        int reflected = 0;
        for (int cast = 0; cast < 100; ++cast) {
            player.turn.standardActionUsed = false;
            player.character.magic.currentMP = 100;
            const int hpBefore = player.character.health.currentHP;
            const AbilityResolution attempt = resolveAbility(player,&boss,
                ABILITY_MAGIC_MISSILE);
            check(attempt.result == ABILITY_RESULT_SUCCESS &&
                attempt.carapaceDeflected &&
                boss.character.health.currentHP == bossHP,
                "repeated ray deflections never damage Tarrasque");
            if (attempt.carapaceReflected) {
                ++reflected;
                check(player.character.health.currentHP < hpBefore,
                    "reflected damage returns to caster once");
                const AbilityVisualEvent visual =
                    getLastAbilityVisualEvent();
                check(visual.sourceX == boss.x &&
                    visual.targetX == player.x,
                    "reflected projectile returns toward caster");
            }
        }
        check(reflected > 0 && reflected < 100,
            "carapace sometimes reflects damaging spells");

        player.turn.standardActionUsed = false;
        player.character.magic.currentMP = 100;
        learnAbility(player.character,ABILITY_LIGHTNING_BOLT);
        const AbilityResolution bolt = resolveAbilityInDirection(
            player,DIR_WEST,ABILITY_LIGHTNING_BOLT);
        check(bolt.result == ABILITY_RESULT_SUCCESS &&
            bolt.carapaceDeflected &&
            boss.character.health.currentHP == bossHP,
            "line spell deflected by carapace");

        player.turn.standardActionUsed = false;
        player.character.magic.currentMP = 100;
        learnAbility(player.character,ABILITY_RAY_OF_ENFEEBLEMENT);
        const AbilityResolution ray = resolveAbility(player,&boss,
            ABILITY_RAY_OF_ENFEEBLEMENT);
        check(ray.result == ABILITY_RESULT_SUCCESS &&
            ray.carapaceDeflected &&
            !hasCondition(boss.character,CONDITION_ENFEEBLED),
            "hostile condition ray visibly deflects before immunity");

        boss.turn.standardActionUsed = false;
        boss.character.health.currentHP = 525;
        check(beginManticoreVolley(boss,player) == 6 &&
            boss.turn.standardActionUsed &&
            manticoreSpikesRemaining(boss) == 6,
            "six spines use one action without ammo depletion");
        const AbilityVisualEvent volleyVisual = getLastAbilityVisualEvent();
        check(volleyVisual.animation == ANIM_MANTICORE_VOLLEY &&
            volleyVisual.sourceX == boss.x &&
            volleyVisual.targetX == player.x,
            "spines produce synchronized projectile event");
        replayAbilityVisualEvent(volleyVisual);
        check(getLastAbilityVisualEvent().serial == volleyVisual.serial,
            "multiplayer visual replay does not duplicate event");
        const int preSpineHP = player.character.health.currentHP;
        const ManticoreSpikeResult spine = resolveManticoreSpike(
            boss,player,20,20,20);
        check(spine.attempted && spine.hit && spine.damage >= 35 &&
            player.character.health.currentHP == preSpineHP-spine.damage,
            "spine damage and critical path");

        combat = Combat{};
        combat.active = true;
        combat.combatantCount = 2;
        combat.initiativeOrder[0] = &player;
        combat.initiativeOrder[1] = &boss;
        const CombatDamageResult dormant = applyCombatDamage(boss,
            600,DAMAGE_SLASHING,true);
        check(dormant.defeated && boss.character.state == STATE_DEAD &&
            boss.character.health.currentHP == 0 &&
            combat.defeatedMonsterExperience == 1638400u &&
            beginTarrasqueTurn(boss) == 0,
            "zero HP causes dormancy and one CR 25 XP award");
        check(!applyCombatDamage(boss,600,DAMAGE_SLASHING,true).applied &&
            combat.defeatedMonsterExperience == 1638400u,
            "dormancy cannot duplicate XP");
        updateCombat();
        check(!combat.active,
            "dormant Tarrasque does not block combat completion");

        resetRoom();
        Entity& attacker = spawnTarrasque();
        Entity& victim = spawnPlayer(6,3);
        beginMonsterAttack(&attacker,&victim,COMBAT_ATTACK_MELEE);
        check(combat.monsterIterativeAttackCount == 6 &&
            attacker.turn.standardActionUsed,
            "six natural attacks consume one standard action");
        resetRoom();
        Entity& moved = spawnTarrasque();
        Entity& movedVictim = spawnPlayer(6,3);
        moved.turn.moveActionUsed = true;
        beginMonsterAttack(&moved,&movedVictim,COMBAT_ATTACK_MELEE);
        check(combat.monsterIterativeAttackCount == 1,
            "moving permits one bite only");

        resetRoom();
        Entity& tail = spawnTarrasque();
        Entity& tailVictim = spawnPlayer(9,3);
        check(getEntityGridDistance(tail,tailVictim) == 4 &&
            canMonsterReachTarget(tail,tailVictim),
            "tail can reach four tiles from large footprint");
        beginMonsterAttack(&tail,&tailVictim,COMBAT_ATTACK_MELEE);
        check(combat.monsterIterativeAttackCount == 1 &&
            tail.turn.standardActionUsed && !combat.monsterBiteAttack,
            "distant target receives one tail attack, not a full bite cycle");

        resetRoom();
        Entity& leaper = spawnTarrasque();
        Entity& leapTarget = spawnPlayer(10,5);
        const BuletteLeapResult leap = tryBuletteLeap(leaper,
            leapTarget,20);
        check(leap.outcome == BULETTE_LEAP_LANDED &&
            leaper.turn.moveActionUsed &&
            leaper.turn.standardActionUsed &&
            getEntityGridDistance(leaper,leapTarget) == 1 &&
            getLastAbilityVisualEvent().animation == ANIM_BULETTE_LEAP,
            "large leaper lands legally and uses both actions");

        resetRoom();
        Entity& persisted = spawnTarrasque();
        persisted.character.health.currentHP = 317;
        addCondition(persisted.character,
            CONDITION_TARRASQUE_RUSH_COOLDOWN,0,7);
        addCondition(persisted.character,
            CONDITION_TARRASQUE_ROARED,0,0);
        PersistentEntity snapshot{};
        Entity restored{};
        check(packPersistentEntity(persisted,snapshot) &&
            inflatePersistentEntity(snapshot,restored) &&
            restored.monsterID == MONSTER_TARRASQUE &&
            restored.character.health.currentHP == 317 &&
            getEntityTileWidth(restored) == 4 &&
            hasCondition(restored.character,
                CONDITION_TARRASQUE_RUSH_COOLDOWN) &&
            hasCondition(restored.character,
                CONDITION_TARRASQUE_ROARED),
            "persistent identity, HP, footprint, cooldown");
        std::cout << "Tarrasque focused tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
