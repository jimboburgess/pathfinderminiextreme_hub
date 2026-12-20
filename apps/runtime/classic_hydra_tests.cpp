#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/hydra.h"
#include "graphics/display.h"
#include "graphics/monstersprites.h"
#include "multiplayer/network_protocol.h"
#include <iostream>
#include <stdexcept>

static void check(bool good, const char* text) {
    if (!good) throw std::runtime_error(text);
}

static void room() {
    gameState = GAME_DUNGEON;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    for (Entity& entity : dungeon.activeDungeonEntities) entity = Entity{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}

static Entity& hydra() {
    Entity* entity = spawnMonster(dungeon.entities, dungeon.entityCount,
                                  MONSTER_HYDRA, 3, 4);
    check(entity != nullptr, "Hydra spawn");
    entity->turn.movementRemaining = entity->character.speed;
    return *entity;
}

static Entity& playerEntity() {
    Entity* entity = spawnEntity(dungeon.entities, dungeon.entityCount,
                                 ENTITY_PLAYER, 5, 4);
    check(entity != nullptr, "player spawn");
    entity->character.team = TEAM_PLAYER;
    entity->character.state = STATE_ALIVE;
    entity->character.health = {200, 200};
    entity->character.abilities = {10,10,10,10,10,10};
    return *entity;
}

int main() {
    try {
        check(MONSTER_HYDRA == 64, "stable appended MonsterID");
        const Monster* definition = getMonster(MONSTER_HYDRA);
        check(definition && definition->hitDice == 12 &&
              definition->hitDieSides == 10 &&
              definition->baseAttack == 12 &&
              definition->armorClass == 23 &&
              definition->challengeRating == CR_NINE &&
              definition->isBoss && definition->sprite == hydraBody32x32 &&
              definition->walkSprite && definition->actionSprite &&
              definition->hitSprite, "Hydra definition and art");
        bool selected = false;
        for (uint32_t seed = 0; seed < 200; ++seed) {
            check(getThemedBossMonster(ENCOUNTER_SPIDER,0,14,seed) !=
                  MONSTER_HYDRA, "level gate");
            selected |= getThemedBossMonster(ENCOUNTER_SPIDER,0,15,seed) ==
                MONSTER_HYDRA;
        }
        check(selected, "eligible boss selection");

        room(); Entity& monster = hydra(); Entity& victim = playerEntity();
        check(hydraLivingHeads(monster) == 5 &&
              hydraHeadMaxHP(monster) >= 1, "five initialized heads");
        combat = Combat{};
        beginMonsterAttack(&monster,&victim,COMBAT_ATTACK_MELEE);
        check(combat.monsterIterativeAttackCount == 5 &&
              monster.turn.standardActionUsed, "five bites use one action");
        room(); Entity& moved = hydra(); Entity& movedVictim = playerEntity();
        moved.turn.moveActionUsed = true;
        combat = Combat{};
        beginMonsterAttack(&moved,&movedVictim,COMBAT_ATTACK_MELEE);
        check(combat.monsterIterativeAttackCount == 1,
              "movement permits one bite");

        room(); Entity& heads = hydra();
        const int maxHP = heads.character.health.maxHP;
        const uint16_t headHP = hydraHeadMaxHP(heads);
        const HydraHeadHit wounded = damageHydraHead(heads,0,1);
        check(wounded.valid && !wounded.severed &&
              heads.hydra.heads[0].hp == headHP-1 &&
              heads.character.health.maxHP == maxHP,
              "head damage does not damage body");
        const HydraHeadHit cut = damageHydraHead(heads,0,headHP);
        check(cut.severed && cut.livingHeads == 4 &&
              heads.hydra.heads[0].state == 2, "severed head removed");
        beginHydraTurn(heads);
        check(heads.hydra.heads[0].state == 1 &&
              hydraLivingHeads(heads) == 4, "first turn regrowth pending");
        const HydraTurnResult regrown = beginHydraTurn(heads);
        check(regrown.newHeads == 2 && hydraLivingHeads(heads) == 6,
              "two heads regrow on second turn");
        for (int index = 0; index < 4; ++index) {
            damageHydraHead(heads, static_cast<uint8_t>(index), headHP);
            beginHydraTurn(heads); beginHydraTurn(heads);
        }
        check(hydraLivingHeads(heads) == 10, "ten head cap");
        damageHydraHead(heads,0,headHP);
        beginHydraTurn(heads); beginHydraTurn(heads);
        check(hydraLivingHeads(heads) == 10,
              "regrowth cannot exceed ten living heads");

        room(); Entity& burned = hydra();
        damageHydraHead(burned,0,hydraHeadMaxHP(burned));
        check(!cauterizeHydraStump(burned,0,DAMAGE_COLD,9) &&
              cauterizeHydraStump(burned,0,DAMAGE_ACID,1),
              "only fire or acid cauterizes a severed stump");
        beginHydraTurn(burned); beginHydraTurn(burned);
        check(hydraLivingHeads(burned) == 4 &&
              burned.hydra.heads[0].state == 255,
              "cauterized head never regrows");
        for (int index = 1; index < 5; ++index) {
            damageHydraHead(burned,static_cast<uint8_t>(index),
                            hydraHeadMaxHP(burned));
            cauterizeHydraStump(burned,static_cast<uint8_t>(index),
                                DAMAGE_FIRE,1);
        }
        check(hydraDefeatedByHeads(burned),
              "all severed cauterized heads defeat Hydra");
        burned.character.health.currentHP = burned.character.health.maxHP-8;
        suppressHydraHealing(burned,DAMAGE_FIRE,1);
        processConditionsAtTurnStart(burned.character);
        check(beginHydraTurn(burned).healingSuppressed &&
              burned.character.health.currentHP ==
                  burned.character.health.maxHP-8,
              "fire suppresses next-turn healing");
        check(beginHydraTurn(burned).healing == 5,
              "fast healing resumes at five HP");

        room(); Entity& body = hydra(); playerEntity();
        const CombatDamageResult defeat = applyCombatDamage(body,
            body.character.health.currentHP,DAMAGE_BLUDGEONING,false);
        check(defeat.defeated && body.character.state == STATE_DEAD,
              "conventional body damage defeats Hydra without cautery");

        room(); Entity& saved = hydra();
        damageHydraHead(saved,0,hydraHeadMaxHP(saved));
        cauterizeHydraStump(saved,0,DAMAGE_FIRE,1);
        damageHydraHead(saved,1,hydraHeadMaxHP(saved));
        damageHydraHead(saved,2,2);
        PersistentEntity packed{};
        check(packPersistentEntity(saved,packed), "pack Hydra room state");
        Entity restored{};
        check(inflatePersistentEntity(packed,restored),
              "restore Hydra room state");
        check(restored.hydra.heads[0].state == 255 &&
              restored.hydra.heads[1].state == 2 &&
              restored.hydra.heads[2].hp == saved.hydra.heads[2].hp &&
              hydraLivingHeads(restored) == 3,
              "head HP, cautery and timer persist exactly");
        beginHydraTurn(restored);
        PersistentEntity afterTurn{};
        check(packPersistentEntity(restored,afterTurn),
              "persist partial regrowth");
        Entity reloaded{};
        check(inflatePersistentEntity(afterTurn,reloaded) &&
              reloaded.hydra.heads[1].state == 1,
              "regrowth timer survives room reload");
        check(beginHydraTurn(reloaded).newHeads == 2 &&
              hydraLivingHeads(reloaded) == 5,
              "regrowth occurs once after reload");

        for (const MultiplayerCombatActionType action :
             {MultiplayerCombatActionType::SEVER_HYDRA_HEAD,
              MultiplayerCombatActionType::CAUTERIZE_HYDRA_STUMP}) {
            MultiplayerCombatActionRequestPayload request{};
            request.action = action;
            request.activityID = 1;
            request.combatID = 1;
            request.actor.kind = MultiplayerCombatantKind::PLAYER;
            request.actor.playerID = 0;
            request.actor.roomID = 0;
            request.target.kind = MultiplayerCombatantKind::MONSTER;
            request.target.playerID = INVALID_PLAYER_ID;
            request.target.roomID = 0;
            request.target.entityID = 2;
            uint8_t bytes[128]{};
            size_t size = 0;
            MultiplayerCombatActionRequestPayload decoded{};
            check(encodeMultiplayerCombatActionRequest(request,bytes,
                      sizeof(bytes),size) &&
                  decodeMultiplayerCombatActionRequest(bytes,size,decoded) &&
                  decoded.action == action,
                  "Hydra action survives multiplayer protocol");
        }

        playAbilityProjectile(ANIM_HYDRA_SEVER,DAMAGE_NONE,3,4,3,4);
        check(getLastAbilityVisualEvent().animation == ANIM_HYDRA_SEVER,
              "sever animation event");
        playAbilityProjectile(ANIM_HYDRA_REGROW,DAMAGE_NONE,3,4,3,4);
        check(getLastAbilityVisualEvent().animation == ANIM_HYDRA_REGROW,
              "regrowth animation event");
        playAbilityProjectile(ANIM_HYDRA_CAUTERIZE,DAMAGE_FIRE,3,4,3,4);
        check(getLastAbilityVisualEvent().animation == ANIM_HYDRA_CAUTERIZE,
              "cautery animation event");
        std::cout << "Hydra focused tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
