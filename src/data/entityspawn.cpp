//
// Created by james on 7/25/2026.
//

#include "entityspawn.h"
#include "../dungeon/monsters.h"
#include "dungeon/flight.h"
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "native_rooms.h"
#include "dungeon/combat.h"
#endif

Entity* findFreeEntity(
    Entity entities[],
    uint8_t entityCount)
{
    for (uint8_t i = 0; i < entityCount; i++)
    {
        if (!entities[i].active) {
            if (entities[i].type == ENTITY_CHEST &&
                entities[i].mimicGuarded) continue;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if(pfme::runtime::nativeRoomsActive() && isCombatParticipant(entities[i]))continue;
#endif
            return &entities[i];
        }
    }

    return nullptr;
}

Entity* spawnEntity(
    Entity entities[],
    uint8_t& entityCount,
    EntityType type,
    uint8_t x,
    uint8_t y)
{
    Entity* entity = nullptr;

    entity = findFreeEntity(entities, entityCount);

    if (entity == nullptr)
    {
        if (entityCount >= MAX_ENTITIES)
            return nullptr;

        entity = &entities[entityCount++];
    }

    // Entity slots are reused. Reset all lifecycle, character, monster and
    // corpse-loot state so a new spawn cannot inherit data from an old one.
    *entity = Entity{};

    entity->active = true;

    entity->type = type;
    if (type == ENTITY_PLAYER)
        entity->ownerPlayerID = SINGLE_PLAYER_ID;

    entity->x = x;
    entity->y = y;

    return entity;
}

Entity* spawnMonster(
    Entity* entities,
    uint8_t& entityCount,
    MonsterID monsterID,
    uint8_t x,
    uint8_t y,
    MonsterVariant variant)
{
    const Monster* monster = getMonster(monsterID);

    // Invalid IDs and zero-hit-die definitions cannot produce a valid living
    // monster. Reject them before consuming or reusing an entity slot.
    if (monster == nullptr || monster->hitDice == 0)
        return nullptr;

    Entity* entity = spawnEntity(
        entities,
        entityCount,
        ENTITY_MONSTER,
        x,
        y);

    if (entity == nullptr)
        return nullptr;

    if (!initializeMonsterDefinitionState(*entity, monsterID, variant))
    {
        removeEntity(*entity);
        return nullptr;
    }
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    pfme::runtime::ensureNativeMonsterSerial(*entity);
#endif

    // Monster consumables are normal inventory items. Only definitions that
    // explicitly configure a count receive them; all existing monsters retain
    // their empty inventories.
    if (monster->healingPotionCount > 0)
        addItem(entity->character, ITEM_POTION_CURE_LIGHT_WOUNDS,
                monster->healingPotionCount);

    if (monster->manaPotionCount > 0)
        addItem(entity->character, ITEM_MANA_POTION, monster->manaPotionCount);

    // Roll the definition's intended hit-die calculation exactly once, then
    // explicitly initialize both runtime health fields from that result.
    Monster effective = *monster;
    effective.hitDice = getMonsterVariantHitDice(*monster, variant);
    effective.abilities.constitution = entity->character.abilities.constitution;
    const uint16_t maxHP = getMonsterMaxHP(effective);
    entity->character.health.maxHP = maxHP;
    entity->character.health.currentHP = entity->character.health.maxHP;
    if (monsterID == MONSTER_HYDRA) {
        const uint16_t headHP = maxHP / 10 > 0 ? maxHP / 10 : 1;
        for (uint8_t i = 0; i < 5; ++i) {
            entity->hydra.heads[i].hp = headHP;
            entity->hydra.heads[i].state = 0;
        }
    }
    if (monsterID == MONSTER_TARRASQUE) {
        entity->character.health.maxHP = 525;
        entity->character.health.currentHP = 525;
    }

    return entity;
}

bool initializeMonsterDefinitionState(Entity& entity, MonsterID monsterID,
                                      MonsterVariant variant)
{
    const Monster* monster = getMonster(monsterID);
    if (monster == nullptr || monster->hitDice == 0 ||
        variant > MONSTER_LEGENDARY ||
        (variant != MONSTER_STANDARD &&
         (!(isGoblinoidMonster(monsterID) ||
            isUndeadVariantMonster(monsterID) ||
            isAberrationVariantMonster(monsterID) ||
            isClassicVariantMonster(monsterID)) ||
          (monster->isBoss && !isAberrationVariantMonster(monsterID)))))
        return false;

    entity.monsterID = monsterID;
    entity.monsterVariant = variant;
    entity.monster = monster;
    entity.sprite = monster->sprite;
    entity.spriteWidth = SPRITE_W;
    entity.spriteHeight = SPRITE_H;
    if (monsterID == MONSTER_GIANT_SPIDER ||
        monsterID == MONSTER_GIANT_SPIDER_QUEEN ||
        monsterID == MONSTER_SPECTATOR ||
        monsterID == MONSTER_BEHOLDER ||
        monsterID == MONSTER_ELDER_BEHOLDER ||
        monsterID == MONSTER_ANCIENT_ABOLETH ||
        monsterID == MONSTER_ELDRITCH_HORROR ||
        monsterID == MONSTER_ABOLETH ||
        monsterID == MONSTER_OWLBEAR ||
        monsterID == MONSTER_ANKHEG ||
        monsterID == MONSTER_BASILISK ||
        monsterID == MONSTER_PHASE_SPIDER ||
        monsterID == MONSTER_BULETTE ||
        monsterID == MONSTER_DRIDER ||
        monsterID == MONSTER_MANTICORE ||
        monsterID == MONSTER_CHIMERA ||
        monsterID == MONSTER_GORGON ||
        monsterID == MONSTER_HYDRA)
    {
        entity.spriteWidth = LRGSPRITE_W;
        entity.spriteHeight = LRGSPRITE_H;
    }
    if (monsterID == MONSTER_TARRASQUE) {
        entity.spriteWidth = START_W;
        entity.spriteHeight = START_H;
    }

    entity.character.team = TEAM_MONSTER;
    entity.character.state = STATE_ALIVE;
    entity.character.creatureType = monster->creatureType;
    entity.character.abilities = monster->abilities;
    entity.character.speed = monster->speed;
    entity.character.level = monster->casterLevel;
    entity.character.magic.maxMP = monster->maxMP;
    entity.character.magic.currentMP = monster->maxMP;

    const MonsterVariantProgression progression =
        monsterVariantProgressionFor(*monster, variant);
    if (variant != MONSTER_STANDARD)
    {
        uint8_t& primary = monster->casterLevel != 0
            ? (monster->arcaneUsesCharisma
                ? entity.character.abilities.charisma
                : isUndeadVariantMonster(monsterID)
                    ? entity.character.abilities.intelligence
                    : entity.character.abilities.wisdom)
            : (monsterID == MONSTER_INTELLECT_DEVOURER
                ? entity.character.abilities.intelligence
                : monsterID == MONSTER_RUST_MONSTER ||
                  monsterID == MONSTER_DARKMANTLE
                ? entity.character.abilities.dexterity
                : monster->weapon == ITEM_LONGBOW ||
               monster->weapon == ITEM_SHORTBOW ||
               monsterID == MONSTER_WRAITH
                ? entity.character.abilities.dexterity
                : entity.character.abilities.strength);
        if (primary != 0)
            primary += progression.primaryAbility;
        if (entity.character.abilities.constitution != 0)
            entity.character.abilities.constitution += progression.constitution;
        if (monster->casterLevel != 0)
        {
            entity.character.level += progression.casterLevels;
            entity.character.magic.maxMP += progression.magicPoints;
            entity.character.magic.currentMP = entity.character.magic.maxMP;
        }
    }

    entity.character.equipment = EquipmentData{};
    const Weapon* weapon = getWeapon(monster->weapon);
    const EquipmentSlot weaponSlot = weapon != nullptr &&
        weapon->type == WEAPON_RANGED
            ? SLOT_RANGED_WEAPON : SLOT_MELEE_WEAPON;
    entity.character.equipment.equipped[weaponSlot] =
        makeItemInstance(monster->weapon);
    if (monster->rangedWeapon != ITEM_NONE)
        entity.character.equipment.equipped[SLOT_RANGED_WEAPON] =
            makeItemInstance(monster->rangedWeapon);
    if (monsterID == MONSTER_MANTICORE)
        addCondition(entity.character, CONDITION_MANTICORE_SPIKES, 24, 0);
    entity.character.equipment.equipped[SLOT_ARMOR] =
        makeItemInstance(monster->armor);
    entity.character.equipment.equipped[SLOT_SHIELD] =
        makeItemInstance(monster->shield);
    if (variant != MONSTER_STANDARD)
    {
        entity.character.equipment.equipped[weaponSlot].enhancementBonus =
            progression.weaponEnhancement;
        if (monster->rangedWeapon != ITEM_NONE)
            entity.character.equipment.equipped[SLOT_RANGED_WEAPON]
                .enhancementBonus = progression.weaponEnhancement;
        if (monster->armor != ITEM_NONE)
            entity.character.equipment.equipped[SLOT_ARMOR].enhancementBonus =
                progression.armorEnhancement;
    }
    // Boss AC values are complete unbuffed targets; only weapons receive
    // enhancement. This avoids counting armor twice in getEntityArmorClass.
    if (monster->isBoss && variant == MONSTER_STANDARD)
    {
        const int bonus = monsterID == MONSTER_HOBGOBLIN_WARLORD ? 2 :
            monsterID == MONSTER_BUGBEAR_CHAMPION ? 3 :
            monsterID == MONSTER_LEGENDARY_WARLORD ? 5 :
            monsterID == MONSTER_DEATH_KNIGHT ? 3 :
            monsterID == MONSTER_LICH ? 2 :
            monsterID == MONSTER_ANCIENT_LICH ? 4 : 0;
        entity.character.equipment.equipped[weaponSlot].enhancementBonus = bonus;
        if (bonus != 0 && monster->armor != ITEM_NONE)
            entity.character.equipment.equipped[SLOT_ARMOR].enhancementBonus =
                bonus;
    }
    initializeNaturalFlight(entity);
    return true;
}

Entity* spawnNPC(
    Entity* entities,
    uint8_t& entityCount,
    NPCID npcID,
    uint8_t x,
    uint8_t y)
{
    const NPCDefinition* definition = getNPCDefinition(npcID);
    if (definition == nullptr)
        return nullptr;

    Entity* entity = spawnEntity(
        entities, entityCount, ENTITY_NPC, x, y);
    if (entity == nullptr)
        return nullptr;

    return initializeNPCDefinitionState(*entity, npcID) ? entity : nullptr;
}

bool initializeNPCDefinitionState(Entity& entity, NPCID npcID)
{
    const NPCDefinition* definition = getNPCDefinition(npcID);
    if (definition == nullptr) return false;
    entity.npcID = npcID;
    entity.sprite = definition->sprite;
    entity.spriteWidth = SPRITE_W;
    entity.spriteHeight = SPRITE_H;
    entity.character.team = definition->team;
    entity.character.state = STATE_ALIVE;
    return true;
}


void removeEntity(Entity& entity)
{
    entity.active = false;
}

uint8_t getEntityTileWidth(const Entity& entity)
{
    uint8_t tileWidth =
        (entity.spriteWidth + SPRITE_W - 1) / SPRITE_W;

    return tileWidth > 0 ? tileWidth : 1;
}

uint8_t getEntityTileHeight(const Entity& entity)
{
    uint8_t tileHeight =
        (entity.spriteHeight + SPRITE_H - 1) / SPRITE_H;

    return tileHeight > 0 ? tileHeight : 1;
}

bool entityOccupiesTile(const Entity& entity, int tileX, int tileY)
{
    int right = entity.x + getEntityTileWidth(entity);
    int bottom = entity.y + getEntityTileHeight(entity);

    return tileX >= entity.x && tileX < right &&
           tileY >= entity.y && tileY < bottom;
}

Entity* getEntityAt(
    Entity entities[],
    uint8_t entityCount,
    uint8_t x,
    uint8_t y)
{
    for (uint8_t i = 0; i < entityCount; i++)
    {
        if (!entities[i].active)
            continue;

        // Aboleth images are visual targets, not collision occupants.
        if ((entities[i].monsterID == MONSTER_ABOLETH ||
             entities[i].monsterID == MONSTER_ANCIENT_ABOLETH) &&
            hasCondition(entities[i].character,CONDITION_ABOLETH_IMAGE))
            continue;

        if (!entityOccupiesTile(entities[i], x, y))
            continue;

        return &entities[i];
    }

    return nullptr;
}

Entity* getPlayerEntity(
    Entity entities[],
    uint8_t entityCount)
{
    for (uint8_t i = 0; i < entityCount; i++)
    {
        if (!entities[i].active)
            continue;

        if (entities[i].type == ENTITY_PLAYER) {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if (pfme::runtime::nativeRoomsActive() &&
                entities[i].nativeControllerID != pfme::runtime::selectedController()) continue;
#endif
            return &entities[i];
        }
    }

    return nullptr;
}

const Entity* getPlayerEntity(
    const Entity entities[],
    uint8_t entityCount)
{
    for (uint8_t i = 0; i < entityCount; i++)
    {
        if (!entities[i].active)
            continue;

        if (entities[i].type == ENTITY_PLAYER) {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if (pfme::runtime::nativeRoomsActive() &&
                entities[i].nativeControllerID != pfme::runtime::selectedController()) continue;
#endif
            return &entities[i];
        }
    }

    return nullptr;
}

Entity* getPlayerEntityByOwner(
    Entity entities[],
    uint8_t entityCount,
    PlayerID ownerPlayerID)
{
    for (uint8_t i = 0; i < entityCount; ++i)
        if (entities[i].active && isPlayerEntity(entities[i]) &&
            entities[i].ownerPlayerID == ownerPlayerID)
            return &entities[i];
    return nullptr;
}

const Entity* getPlayerEntityByOwner(
    const Entity entities[],
    uint8_t entityCount,
    PlayerID ownerPlayerID)
{
    for (uint8_t i = 0; i < entityCount; ++i)
        if (entities[i].active && isPlayerEntity(entities[i]) &&
            entities[i].ownerPlayerID == ownerPlayerID)
            return &entities[i];
    return nullptr;
}

bool isPlayerEntity(const Entity& entity)
{
    return entity.type == ENTITY_PLAYER;
}

bool isLocalPlayerEntity(const Entity& entity, PlayerID localPlayerID)
{
    return isPlayerEntity(entity) &&
           entity.ownerPlayerID == localPlayerID;
}

PlayerID getOwningPlayerID(const Entity& entity)
{
    return isPlayerEntity(entity) ? entity.ownerPlayerID : INVALID_PLAYER_ID;
}

void clearEntities(
    Entity entities[],
    uint8_t& entityCount)
{
    entityCount = 0;
}

const char* getEntityName(const Entity* entity)
{
    if (entity == nullptr)
    {
        return "Unknown";
    }

    switch (entity->type)
    {
        case ENTITY_PLAYER:
            return getCharacterName(entity->character);

        case ENTITY_MONSTER:
        {
            const Monster* monster = entity->monster;

            if (monster != nullptr)
            {
                if (entity->monsterVariant == MONSTER_STANDARD)
                    return monster->name;
                static char names[4][48];
                static uint8_t nextName = 0;
                char* name = names[nextName++ % 4];
                snprintf(name, 48, "%s %s",
                    entity->monsterVariant == MONSTER_VETERAN ? "Veteran" :
                    entity->monsterVariant == MONSTER_ELITE ? "Elite" :
                    "Legendary", monster->name);
                return name;
            }

            return "Monster";
        }

        case ENTITY_NPC:
        {
            const NPCDefinition* npc = getNPCDefinition(entity->npcID);
            return npc != nullptr ? npc->name : "NPC";
        }

        case ENTITY_PUZZLE_KEY:
            return "Puzzle Key";

        case ENTITY_RIDDLE_CAT:
            return "Bertram's Cat";

        default:
            return "Unknown";
    }
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
Entity* getPlayerEntityByController(Entity entities[],uint8_t count,uint8_t controller){
 for(unsigned i=0;i<count;++i)if(entities[i].active&&isPlayerEntity(entities[i])&&entities[i].nativeControllerID==controller)return &entities[i];return nullptr;
}
const Entity* getPlayerEntityByController(const Entity entities[],uint8_t count,uint8_t controller){
 for(unsigned i=0;i<count;++i)if(entities[i].active&&isPlayerEntity(entities[i])&&entities[i].nativeControllerID==controller)return &entities[i];return nullptr;
}
#endif
