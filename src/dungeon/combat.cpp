#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "native_rooms.h"
#endif
#include "combat.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdlib.h>

#include "map/activemap.h"
#include "multiplayer/multiplayer_activity.h"
#include "abilityresolver.h"
#include "combatpolicy.h"
#include "elevationcombat.h"
#include "flight.h"
#include "dungeon/forcedmovement.h"
#include "actioneconomy.h"
#include "characters/combat_rules.h"
#include "loot.h"
#include "furniture.h"
#include "mimic.h"
#include "map/awareness.h"
#include "map/mapeffects.h"
#include "map/worlditems.h"
#include "monsterscripts.h"
#include "supernaturalundead.h"
#include "aberrationabilities.h"
#include "corrosion.h"
#include "classicabilities.h"
#include "hydra.h"
#include "tarrasque.h"
#include "monsterpresentation.h"
#include "npcs.h"
#include "riddlepuzzle.h"
#include "audio/audio.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "data/progression.h"
#include "graphics/display.h"
#include "graphics/actionpose.h"
#include "graphics/messagelog.h"
#include "input/menu.h"

Combat combat;
static uint32_t nextEncounterSerial = 0;

bool dismissAbolethImages() {
    Entity* actor=getActiveMapPlayer();
    if (!actor || !combat.active || !isPlayerTurn()) return false;
    if (isMultiplayerCombatActive())
        return requestMultiplayerDismissIllusions();
    const int result=attemptDismissAbolethIllusions(*actor,rollDie(20));
    if (result<0) {setGameMessage("No visible illusions to dismiss.");return false;}
    setGameMessage(result>0 ? "Aboleth illusions are dispelled!" :
        "The Aboleth illusions remain.");
    checkEndPlayerTurn();
    needsRedraw=true;
    return result>0;
}

// Skeletal DR 5/bludgeoning is applied once to the physical portion of a
// successful hit. Elemental dice are added afterward by the existing path.
static int mitigateSkeletalPhysicalDamage(const Entity& target,
    DamageType type, int damage)
{
    if (target.character.creatureType == CREATURE_SKELETON &&
        (type == DAMAGE_SLASHING || type == DAMAGE_PIERCING))
        return damage > 5 ? damage - 5 : 0;
    return damage;
}

static bool magicalWeapon(const ItemInstance& item)
{
    return item.enhancementBonus > 0 || item.weaponProperties != 0;
}

static void adjustUndeadWeaponEnergy(const Entity& target,
    WeaponEnergyResult& energy)
{
    const DamageType types[] = {DAMAGE_FIRE, DAMAGE_COLD, DAMAGE_ELECTRIC};
    energy.total = 0;
    for (uint8_t index = 0; index < 3; ++index) {
        energy.damage[index] = modifySupernaturalUndeadDamage(
            target, types[index], energy.damage[index], true);
        energy.total += energy.damage[index];
    }
}

static const char* getEnergyTypeName(DamageType type)
{
    switch (type)
    {
        case DAMAGE_FIRE: return "Fire";
        case DAMAGE_COLD: return "Cold";
        case DAMAGE_ELECTRIC: return "Electricity";
        case DAMAGE_ACID: return "Acid";
        default: return "Energy";
    }
}

WeaponEnergyResult rollWeaponEnergyHit(const ItemInstance& weaponItem,
    Character& target, bool confirmedCritical, uint8_t criticalMultiplier)
{
    const DamageType energyTypes[] =
    {
        DAMAGE_FIRE,
        DAMAGE_COLD,
        DAMAGE_ELECTRIC
    };
    WeaponEnergyResult result{};
    for (uint8_t index = 0; index < 3; ++index)
    {
        const DamageType damageType = energyTypes[index];
        const uint8_t dice = getWeaponElementalDamageDice(weaponItem, damageType);
        if (dice == 0) continue;
        const uint8_t burstDice = getWeaponBurstCriticalDice(
            weaponItem, damageType, criticalMultiplier, confirmedCritical);
        const int rolled = rollDice(dice, 6) + (burstDice ? rollDice(burstDice, 10) : 0);
        result.damage[index] = applyEnergyMitigation(
            target, static_cast<uint8_t>(damageType), rolled);
        result.burst[index] = burstDice != 0;
        result.total += result.damage[index];
    }
    return result;
}

int rollWeaponEnergyDamage(
    const ItemInstance& weaponItem,
    Character& target)
{
    return rollWeaponEnergyHit(weaponItem, target, false, 2).total;
}

int rollMonsterNaturalAcidDamage(const Monster& monster, ItemID weaponID,
    Character& target, int variantDamageBonus)
{
    if (monster.naturalAcidSides == 0 || !isNaturalWeaponItem(weaponID))
        return 0;
    return applyEnergyMitigation(target, DAMAGE_ACID,
        rollDice(1, monster.naturalAcidSides) + variantDamageBonus);
}

bool canMonsterReachTarget(const Entity& attacker, const Entity& target)
{
    if (!attacker.active || !target.active || attacker.monster == nullptr ||
        attacker.character.state != STATE_ALIVE ||
        target.character.state != STATE_ALIVE) return false;
    const int distance = getCombatDistanceTiles(attacker, target);
    // Close for a bite instead of repeating a harmless tentacle attempt
    // against an opponent whose paralysis is already active.
    if (attacker.monsterID == MONSTER_CARRION_CRAWLER &&
        distance > 1 && hasCondition(target.character,
            CONDITION_PARALYZED)) return false;
    const int reach = attacker.monster->naturalReachTiles > 1 ?
        attacker.monster->naturalReachTiles : 1;
    return canCombatMeleeReach(attacker, target, reach);
}

uint8_t tryDarkmantleShroud(Entity& source, Entity* entities, uint8_t count)
{
    if (source.monsterID != MONSTER_DARKMANTLE || entities == nullptr ||
        !source.active || source.character.state != STATE_ALIVE ||
        source.turn.standardActionUsed || source.turn.oncePerCombatAbilityUsed ||
        hasCondition(source.character, CONDITION_DARKMANTLE_SHROUD_USED))
        return 0;

    bool hostileInRange = false;
    for (uint8_t i = 0; i < count; ++i) {
        const Entity& candidate = entities[i];
        if (!candidate.active || candidate.character.state != STATE_ALIVE ||
            candidate.character.team == source.character.team ||
            !canSee(candidate) ||
            abs(static_cast<int>(candidate.x) - source.x) > 2 ||
            abs(static_cast<int>(candidate.y) - source.y) > 2)
            continue;
        hostileInRange = true;
        break;
    }
    if (!hostileInRange || !addCondition(source.character,
            CONDITION_DARKMANTLE_SHROUD_USED, 0, 0))
        return 0;

    uint8_t affected = 0;
    for (uint8_t i = 0; i < count; ++i) {
        Entity& candidate = entities[i];
        if (!candidate.active || candidate.character.state != STATE_ALIVE ||
            !canSee(candidate) ||
            abs(static_cast<int>(candidate.x) - source.x) > 2 ||
            abs(static_cast<int>(candidate.y) - source.y) > 2)
            continue;
        if (addCondition(candidate.character, CONDITION_BLINDED, 0, 3))
            ++affected;
    }
    if (affected == 0) {
        removeCondition(source.character, CONDITION_DARKMANTLE_SHROUD_USED);
        return 0;
    }
    source.turn.standardActionUsed = true;
    source.turn.oncePerCombatAbilityUsed = true;
    return affected;
}

void formatWeaponEnergySummary(const WeaponEnergyResult& result,
    char* buffer, size_t size)
{
    if (!buffer || size == 0) return;
    buffer[0] = '\0';
    const char* names[] = {"fire", "cold", "electric"};
    for (uint8_t i = 0; i < 3; ++i) {
        if (result.damage[i] <= 0) continue;
        const size_t used = strlen(buffer);
        if (used < size - 1)
            snprintf(buffer + used, size - used, "%s%d %s%s",
                used ? ", " : " (", result.damage[i], names[i],
                result.burst[i] ? " burst" : "");
    }
    if (result.acidDamage > 0) {
        const size_t used = strlen(buffer);
        if (used < size - 1)
            snprintf(buffer + used, size - used, "%s%d acid",
                used ? ", " : " (", result.acidDamage);
    }
    const size_t used = strlen(buffer);
    if (used && used < size - 1) snprintf(buffer + used, size - used, ")");
}

void playWeaponEnergyVisual(const WeaponEnergyResult& result, int x, int y)
{
    const DamageType types[] = {DAMAGE_FIRE, DAMAGE_COLD, DAMAGE_ELECTRIC};
    // The shared visual queue shows one short effect per hit; a confirmed
    // burst uses its more expansive area flash instead of the impact circle.
    for (uint8_t pass = 0; pass < 2; ++pass) for (uint8_t i = 0; i < 3; ++i) {
        if (result.damage[i] <= 0 || result.burst[i] != (pass == 0)) continue;
        if (result.burst[i]) {
            const AreaFlashTile tile = {static_cast<int8_t>(x), static_cast<int8_t>(y)};
            playAreaDamageFlash(types[i], &tile, 1);
        } else playAbilityImpactFlash(IMPACT_DAMAGE, types[i], x, y);
        return;
    }
    if (result.acidDamage > 0)
        playAbilityImpactFlash(IMPACT_DAMAGE, DAMAGE_ACID, x, y);
}

static Entity* getPlayerCombatant()
{
    return getActiveMapPlayer();
}

static void requestCombatTileRedraw()
{
    // Closing the opaque menu schedules a full map redraw. Do not replace it
    // with a tile redraw before the menu-covered background has been restored.
    if (backgroundNeedsRedraw || redrawType == REDRAW_FULL)
    {
        needsRedraw = true;
        return;
    }

    redrawType = REDRAW_TILE;
    needsRedraw = true;
}

static void markPlayerFacingCursorDirty()
{
    Entity* player = getPlayerCombatant();

    if (player != nullptr)
    {
        markTileDirty(
            player->x + directionOffsets[moveDirection].dx,
            player->y + directionOffsets[moveDirection].dy);
    }
}

static void markAttackCursorDirty();
static void markInspectionCursorDirty();
static uint8_t getLivingEnemyCombatantCount();
static void showCombatStartMessage();
static int rollCombatInitiative(Entity& entity);

static int gridDistanceToTile(const Entity* entity, int tileX, int tileY)
{
    return getCombatDistanceToTile(*entity, tileX, tileY);
}

static bool isChannelEnergyCreature(const Entity& entity)
{
    return entity.type == ENTITY_PLAYER ||
           entity.type == ENTITY_MONSTER ||
           entity.type == ENTITY_NPC;
}

static bool isValidChannelEnergyTarget(
    const Entity& cleric,
    const Entity& target)
{
    const Ability* ability = getAbility(ABILITY_CHANNEL_ENERGY);
    return target.active &&
           ability != nullptr &&
           isChannelEnergyCreature(target) &&
           target.character.team == cleric.character.team &&
           (target.character.state == STATE_ALIVE ||
            target.character.state == STATE_UNCONSCIOUS) &&
           target.character.health.currentHP <
               target.character.health.maxHP &&
           getCombatDistanceTiles(cleric, target) <= ability->rangeTiles;
}

static SoundEffect getAttackSound(
    const Entity* attacker,
    const Weapon* weapon)
{
    if (weapon != nullptr && weapon->type == WEAPON_RANGED)
        return SoundEffect::BOW_FIRE;

    if (attacker != nullptr && attacker->type == ENTITY_MONSTER &&
        (attacker->monsterID == MONSTER_GOBLIN_SCIMITAR ||
         attacker->monsterID == MONSTER_GOBLIN_ARCHER))
    {
        return SoundEffect::GOBLIN_ATTACK;
    }

    return SoundEffect::ATTACK;
}

// Returns the nearest square of a target that the attacker can see.  This is
// important for large creatures: a tree may hide their anchor square while
// another square of their footprint is still visible and can be attacked.
static bool getVisibleTargetTile(
    const Entity* attacker,
    const Entity* target,
    int& targetX,
    int& targetY)
{
    if (attacker == nullptr || target == nullptr)
        return false;

    bool foundVisibleTile = false;
    int closestDistance = 0;

    for (uint8_t offsetY = 0;
         offsetY < getEntityTileHeight(*target);
         offsetY++)
    {
        for (uint8_t offsetX = 0;
             offsetX < getEntityTileWidth(*target);
             offsetX++)
        {
            int candidateX = target->x + offsetX;
            int candidateY = target->y + offsetY;

            if (!hasLineOfSightFromFootprintAt(*attacker,
                    attacker->x, attacker->y, candidateX, candidateY))
            {
                continue;
            }

            int distance = gridDistanceToTile(
                attacker, candidateX, candidateY);

            if (!foundVisibleTile || distance < closestDistance)
            {
                targetX = candidateX;
                targetY = candidateY;
                closestDistance = distance;
                foundVisibleTile = true;
            }
        }
    }

    return foundVisibleTile;
}

static bool isValidRangedTarget(const Entity* player, const Entity* target)
{
    if (target == nullptr || target == player || !target->active ||
        target->character.state != STATE_ALIVE)
    {
        return false;
    }

    int targetX = 0;
    int targetY = 0;

    if (!getVisibleTargetTile(player, target, targetX, targetY) ||
        getCoverBetween(*player, *target) == COVER_TOTAL)
        return false;
    const Weapon* weapon = getWeapon(
        player->character.equipment.equipped[SLOT_RANGED_WEAPON].itemID);
    return weapon == nullptr || weapon->rangeIncrement <= 0 ||
           getCombatDistanceToTile(*player, targetX, targetY) * 5 <=
               weapon->rangeIncrement * 10;
}

static bool isPlayerSideCharacter(const Entity& entity)
{
    return entity.active &&
           entity.type == ENTITY_PLAYER &&
           entity.character.team == TEAM_PLAYER;
}

static bool areHostile(const Entity& attacker, const Entity& target)
{
    return attacker.character.team != TEAM_NEUTRAL &&
           target.character.team != TEAM_NEUTRAL &&
           attacker.character.team != target.character.team;
}

static bool isValidAbilitySelectionTarget(
    const Entity* caster,
    const Entity* target)
{
    if (caster == nullptr || target == nullptr ||
        !target->active ||
        (target->type != ENTITY_PLAYER &&
         target->type != ENTITY_MONSTER &&
         target->type != ENTITY_NPC) ||
        target->character.state != STATE_ALIVE)
    {
        return false;
    }

    const Ability* ability = getAbility(combat.selectedAbility);
    if (ability == nullptr)
        return false;
    if (ability->id == ABILITY_BULL_RUSH)
        return canBullRush(*caster, *target);

    const bool hostile =
        isAbilityEffectHostileToTarget(*ability, target->character);
    const bool bertramRefusalTarget =
        hostile && isBertramRiddleman(*target);
    if ((hostile &&
         !bertramRefusalTarget &&
         (target == caster || !areHostile(*caster, *target))) ||
        (!hostile && target->character.team != caster->character.team))
    {
        return false;
    }

    if (ability->delivery == DELIVERY_TOUCH && target != caster)
    {
        return getCombatDistanceTiles(*caster, *target) <= 1 &&
               hasLineOfSightBetweenFootprintsAt(
                   *caster, caster->x, caster->y, *target);
    }

    if (hostile)
    {
        return getCombatDistanceTiles(*caster, *target) <=
                   ability->rangeTiles &&
               hasLineOfSightBetweenFootprintsAt(
                   *caster, caster->x, caster->y, *target) &&
               getCoverBetween(*caster, *target) != COVER_TOTAL;
    }

    return true;
}

static bool isValidGroundAbilitySelection(
    const Entity* caster,
    const Ability* ability,
    int targetX,
    int targetY)
{
    return caster != nullptr && ability != nullptr &&
           isAbilityTargetTileInRange(
               *caster, ability->id, targetX, targetY);
}

static bool selectNextGroundAbilityTarget(bool forward)
{
    Entity* caster = getPlayerCombatant();
    const Ability* ability = getAbility(combat.selectedAbility);
    int width = getActiveMapWidth();
    int height = getActiveMapHeight();

    if (caster == nullptr || ability == nullptr ||
        width <= 0 || height <= 0)
    {
        return false;
    }

    int currentIndex = caster->y * width + caster->x;

    if (isInsideActiveMap(
            combat.selectedAbilityX,
            combat.selectedAbilityY))
    {
        currentIndex = combat.selectedAbilityY * width +
                       combat.selectedAbilityX;
    }

    int tileCount = width * height;

    for (int step = 1; step <= tileCount; step++)
    {
        int offset = forward ? step : -step;
        int index = (currentIndex + offset) % tileCount;

        if (index < 0)
            index += tileCount;

        int candidateX = index % width;
        int candidateY = index / width;

        if (!isValidGroundAbilitySelection(
                caster, ability, candidateX, candidateY))
        {
            continue;
        }

        combat.selectedAbilityX = static_cast<int8_t>(candidateX);
        combat.selectedAbilityY = static_cast<int8_t>(candidateY);
        return true;
    }

    return false;
}

static bool selectInitialGroundAbilityTarget(
    const Entity& caster,
    const Ability& ability)
{
    // Start far enough forward that the complete area is easy to read, while
    // gracefully backing toward the caster in cramped rooms or short ranges.
    constexpr int PREFERRED_GROUND_TARGET_DISTANCE = 3;
    int startDistance = std::min<int>(
        PREFERRED_GROUND_TARGET_DISTANCE,
        ability.rangeTiles);

    const DirectionOffset& offset =
        directionOffsets[combat.selectedAbilityDirection];

    for (int distance = startDistance; distance >= 1; distance--)
    {
        int targetX = caster.x + offset.dx * distance;
        int targetY = caster.y + offset.dy * distance;

        if (!isValidGroundAbilitySelection(
                &caster, &ability, targetX, targetY))
        {
            continue;
        }

        combat.selectedAbilityX = static_cast<int8_t>(targetX);
        combat.selectedAbilityY = static_cast<int8_t>(targetY);
        return true;
    }

    // A blocked facing direction should not make the spell unusable. Choose
    // another legal map tile only as a deterministic fallback; normal cursor
    // movement remains spatial after targeting begins.
    combat.selectedAbilityX = static_cast<int8_t>(caster.x);
    combat.selectedAbilityY = static_cast<int8_t>(caster.y);
    return selectNextGroundAbilityTarget(true);
}

static bool selectNextEntityTarget(
    Entity* player,
    bool forward,
    bool abilityTargeting)
{
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (player == nullptr || entities == nullptr)
        return false;

    const uint8_t furnitureCount =
        !abilityTargeting && gameState == GAME_DUNGEON &&
        dungeon.currentRoom < dungeon.roomCount
            ? MAX_FURNITURE_PER_ROOM : 0;
    const uint8_t candidateCount = entityCount + furnitureCount;
    if (candidateCount == 0) return false;
    int index = combat.selectedTargetIndex;

    for (uint8_t checked = 0; checked < candidateCount; checked++)
    {
        index += forward ? 1 : -1;

        if (index < 0)
            index = candidateCount - 1;
        else if (index >= candidateCount)
            index = 0;

        if (index >= entityCount)
        {
            const DungeonFurnitureInstance& furniture =
                dungeon.rooms[dungeon.currentRoom].furniture[
                    index - entityCount];
            if (furniture.type == FURNITURE_BARREL &&
                hasLineOfSight(player->x, player->y,
                               furniture.x, furniture.y, true))
            {
                combat.selectedTargetIndex = index;
                combat.selectedFurnitureX = furniture.x;
                combat.selectedFurnitureY = furniture.y;
                return true;
            }
            continue;
        }

        bool valid = abilityTargeting
            ? isValidAbilitySelectionTarget(player, &entities[index])
            : isValidRangedTarget(player, &entities[index]);

        if (valid && !abilityTargeting && combat.openingAttackTargeting)
        {
            valid = entities[index].revealedToPlayer &&
                    (areHostile(*player, entities[index]) ||
                     isBertramRiddleman(entities[index]));
        }

        if (valid)
        {
            combat.selectedTargetIndex = index;
            combat.selectedFurnitureX = -1;
            combat.selectedFurnitureY = -1;
            return true;
        }
    }

    combat.selectedTargetIndex = -1;
    combat.selectedFurnitureX = -1;
    combat.selectedFurnitureY = -1;
    return false;
}

bool canSneakAttack(const Entity& attacker, const Entity& target)
{
    return qualifiesForSneakAttack(attacker, target);
}

static int rollSneakAttackDamage(
    const Entity& attacker,
    const Entity& target)
{
    if (!canSneakAttack(attacker, target))
        return 0;

    uint8_t dice = getSneakAttackDice(attacker.character);

    if (dice == 0)
        return 0;

    int damage = rollDice(dice, 6);

    Serial.print("Sneak Attack: +");
    Serial.print(dice);
    Serial.print("d6 = ");
    Serial.println(damage);

    return damage;
}

static void applyFlatFootedToCombatants()
{
    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        Entity* entity = combat.initiativeOrder[i];

        if (entity == nullptr || entity->character.state != STATE_ALIVE)
            continue;

        if (addCondition(entity->character, CONDITION_FLAT_FOOTED, 0, 0))
        {
            Serial.print(getEntityName(entity));
            Serial.println(" is FLAT-FOOTED");
        }
    }
}

static void captureInitialUnawareEnemies()
{
    for (uint8_t i = 0; i < combat.combatantCount; ++i)
    {
        Entity* entity = combat.initiativeOrder[i];
        if (entity != nullptr && entity->type == ENTITY_MONSTER)
            setInitialUnawareTurn(entity->turn, !entity->awareOfPlayer);
    }
}

static void removeFlatFooted(Entity* entity)
{
    if (entity != nullptr &&
        removeCondition(entity->character, CONDITION_FLAT_FOOTED))
    {
        Serial.print(getEntityName(entity));
        Serial.println(" is no longer FLAT-FOOTED");
    }
}

static void clearCombatFlatFootedConditions()
{
    for (uint8_t i = 0; i < combat.combatantCount; i++)
        removeFlatFooted(combat.initiativeOrder[i]);
}

static bool areAllCombatMonstersDefeated()
{
    bool hasMonster = false;

    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        Entity* entity = combat.initiativeOrder[i];

        if (entity == nullptr || !isHostileMonsterForCombat(*entity))
            continue;

        hasMonster = true;

        if (entity->character.state == STATE_ALIVE)
            return false;
    }

    return hasMonster;
}

static bool hasLivingCombatMonster()
{
    for (uint8_t i = 0; i < combat.combatantCount; ++i)
    {
        Entity* entity = combat.initiativeOrder[i];
        if (entity != nullptr && isLivingHostileForCombat(*entity))
        {
            return true;
        }
    }

    return false;
}

static bool isCombatThreatResolved()
{
    return combat.completionPending || !hasLivingCombatMonster();
}

static bool removeCombatantFromInitiative(Entity& combatant)
{
    for (uint8_t index = 0; index < combat.combatantCount; ++index)
    {
        if (combat.initiativeOrder[index] != &combatant)
            continue;

        removeFlatFooted(&combatant);
        combatant.turn = TurnState{};

        if (index < combat.currentTurnIndex)
            --combat.currentTurnIndex;
        else if (index == combat.currentTurnIndex)
            combat.currentTurnRemoved = true;

        for (uint8_t shift = index + 1; shift < combat.combatantCount; ++shift)
            combat.initiativeOrder[shift - 1] = combat.initiativeOrder[shift];

        --combat.combatantCount;
        combat.initiativeOrder[combat.combatantCount] = nullptr;
        return true;
    }

    return false;
}

void emergencyRemovePlayerCombatant(Entity& departing)
{
    if (!combat.active || departing.type != ENTITY_PLAYER) return;
    Entity* current = getCurrentCombatant();
    const bool interrupted = current == &departing ||
        combat.monsterAttackTarget == &departing ||
        combat.pendingAttackTarget == &departing ||
        combat.abilityCaster == &departing;
    if (!removeCombatantFromInitiative(departing)) return;
    removeCondition(departing.character, CONDITION_ABERRATION_GRABBED);
    if (interrupted)
    {
        combat.monsterAttackPhase = MONSTER_ATTACK_NONE;
        combat.attackingMonster = nullptr;
        combat.monsterAttackTarget = nullptr;
        combat.attackResolutionPending = false;
        combat.pendingAttackTarget = nullptr;
        combat.attackDamagePending = false;
        combat.abilityResolutionPending = false;
        combat.abilityCaster = nullptr;
        combat.turnStartConditionPhase = TURN_START_CONDITION_NONE;
        combat.turnStartEntity = nullptr;
        combat.selectedTargetIndex = -1;
    }
    uint8_t remainingPlayers = 0;
    for (uint8_t i = 0; i < combat.combatantCount; ++i)
        if (combat.initiativeOrder[i] != nullptr &&
            combat.initiativeOrder[i]->type == ENTITY_PLAYER)
            ++remainingPlayers;
    if (remainingPlayers == 0)
        abortCombat();
    else if (interrupted)
        nextTurn();
}

static void recordDefeatedCombatant(Entity& defeated)
{
    if (!removeCombatantFromInitiative(defeated))
        return;

    if (!hasLivingCombatMonster())
    {
        combat.completionPending = true;
        combat.victoryPending = true;
    }
}

static void pruneDefeatedHostilesFromInitiative()
{
    bool removedHostile = false;

    for (uint8_t index = 0; index < combat.combatantCount;)
    {
        Entity* entity = combat.initiativeOrder[index];
        if (entity == nullptr || !isHostileMonsterForCombat(*entity) ||
            (entity->active && entity->character.state == STATE_ALIVE &&
             entity->character.health.currentHP > 0))
        {
            ++index;
            continue;
        }

        removedHostile |= removeCombatantFromInitiative(*entity);
    }

    if (removedHostile && !hasLivingCombatMonster())
    {
        combat.completionPending = true;
        combat.victoryPending = true;
    }
}

static bool completeCombatIfThreatResolved()
{
    if (!combat.active)
        return false;

    pruneDefeatedHostilesFromInitiative();

    if (hasLivingCombatMonster())
        return false;

    combat.completionPending = true;
    combat.victoryPending = true;
    combat.waitingForPlayer = false;
    combat.phase = COMBAT_END;
    return true;
}

static uint8_t getParticipatingPlayerCount()
{
    uint8_t playerCount = 0;

    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        Entity* entity = combat.initiativeOrder[i];

        if (entity != nullptr && isPlayerSideCharacter(*entity))
            playerCount++;
    }

    return playerCount;
}

static uint8_t getCurrentLootCharacterLevel()
{
    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        const Entity* entity = combat.initiativeOrder[i];
        if (entity != nullptr && isPlayerSideCharacter(*entity))
            return entity->character.level > 0 ? entity->character.level : 1;
    }
    return player.level > 0 ? player.level : 1;
}

struct DefeatResult
{
    uint32_t experiencePerCharacter = 0;
    uint8_t levelReached = 0;
};

static DefeatResult finalizeDefeat(Entity& defeated)
{
    DefeatResult result;

    if (isAbolethImage(defeated)) {
        markEntityFootprintDirty(defeated);
        removeEntity(defeated);
        return result;
    }

    // This is the one-time ALIVE -> DEAD transition for combat damage and
    // turn-start condition damage. A corpse, inactive entity, or already
    // defeated combatant cannot pass through it again.
    if (!defeated.active || defeated.character.state != STATE_ALIVE)
        return result;

    defeated.character.health.currentHP = 0;

    // Player defeat is recoverable. End the encounter immediately without
    // running victory/reward handling or converting the player into a corpse.
    // Monsters continue through the normal permanent-death path below.
    if (defeated.type == ENTITY_PLAYER)
    {
        defeated.character.state = STATE_UNCONSCIOUS;
        markEntityFootprintDirty(defeated);
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
        if(pfme::runtime::nativeRoomsActive() && pfme::runtime::hasLivingNativePlayers())return result;
#endif
        abortCombat();
        return result;
    }

    defeated.character.state = STATE_DEAD;
    if (defeated.monsterID == MONSTER_TARRASQUE) {
        if (isMultiplayerCombatActive())
            publishSharedGameplayMessage(
                "The Tarrasque collapses into dormancy!",
                SharedMessageCategory::COMBAT);
        else
            setGameMessage("The Tarrasque collapses into dormancy!");
    }
    if (defeated.monsterID == MONSTER_ABOLETH ||
        defeated.monsterID == MONSTER_ANCIENT_ABOLETH)
        clearAbolethIllusions(defeated);
    releaseAberrationGrabsFrom(defeated);
    generateCorpseLoot(defeated, getCurrentLootCharacterLevel());

    // Only a hostile static monster definition carries a combat XP award.
    const bool hostileCombatant = isHostileMonsterForCombat(defeated);
    if (hostileCombatant)
        recordDefeatedCombatant(defeated);

    if (defeated.monsterID == MONSTER_MIMIC) {
        releaseMimicRewardChest(defeated);
        if (defeated.loot.itemCount == 0 && defeated.loot.gold == 0)
            defeated.active = false;
    }

    if (!hostileCombatant)
        return result;

    const Monster* monster = defeated.monster;

    if (monster == nullptr)
        monster = getMonster(defeated.monsterID);

    uint8_t playerCount = getParticipatingPlayerCount();

    if (monster == nullptr || playerCount == 0)
        return result;

    uint32_t monsterExperience =
        getExperienceAward(getMonsterVariantCR(*monster,
            defeated.monsterVariant));

    if (monsterExperience > UINT32_MAX - combat.defeatedMonsterExperience)
        combat.defeatedMonsterExperience = UINT32_MAX;
    else
        combat.defeatedMonsterExperience += monsterExperience;

    // Preserve the existing encounter-total party split while still making
    // each death transition the award event. Using the cumulative share also
    // carries integer-division remainders into later kills.
    uint32_t cumulativeShare =
        combat.defeatedMonsterExperience / playerCount;

    if (cumulativeShare > combat.experienceGained)
    {
        result.experiencePerCharacter =
            cumulativeShare - combat.experienceGained;
    }

    if (result.experiencePerCharacter == 0)
        return result;

    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        Entity* entity = combat.initiativeOrder[i];

        if (entity == nullptr || !isPlayerSideCharacter(*entity))
            continue;

        uint8_t levelsGained = awardExperience(
            entity->character, result.experiencePerCharacter);

        if (levelsGained > 0)
            result.levelReached = entity->character.level;
    }

    combat.experienceGained = cumulativeShare;

    if (result.levelReached > 0)
        playSound(SoundEffect::LEVEL_UP);

    return result;
}

void applyEnvironmentalDamage(Entity& target, int damage)
{
    if (!target.active || target.character.state != STATE_ALIVE || damage <= 0)
        return;

    damageCharacter(target.character, damage);
    triggerEntityHitPose(target);
    if (target.character.health.currentHP <= 0)
        finalizeDefeat(target);
    markEntityFootprintDirty(target);
}

CombatDamageResult applyCombatDamage(Entity& target, int damage,
                                     DamageType damageType,
                                     bool magicalSource)
{
    CombatDamageResult result;

    if (isBertramRiddleman(target))
    {
        result.applied = true;
        return result;
    }

    if (damage <= 0 || !target.active ||
        target.character.state != STATE_ALIVE)
    {
        return result;
    }

    damage = mitigateSkeletalPhysicalDamage(target, damageType, damage);
    damage = mitigateUndeadBossPhysicalDamage(target, damageType, damage,
        magicalSource);
    damage = mitigateTarrasquePhysicalDamage(target, damageType, damage);
    damage = applyEnergyMitigation(
        target.character, static_cast<uint8_t>(damageType), damage);
    damage = modifySupernaturalUndeadDamage(
        target, damageType, damage, magicalSource);
    if (damageType == DAMAGE_POSITIVE && damage > 0)
        suppressVampireFastHealing(target);
    suppressEldritchHealing(target,damageType,damage);
    suppressHydraHealing(target,damageType,damage);
    if (target.monsterID == MONSTER_HYDRA && damage > 0 &&
        (damageType == DAMAGE_FIRE || damageType == DAMAGE_ACID)) {
        const int stump = firstHydraStump(target);
        if (stump >= 0 && cauterizeHydraStump(target,
                static_cast<uint8_t>(stump), damageType, damage)) {
            playAbilityProjectile(ANIM_HYDRA_CAUTERIZE,damageType,
                target.x,target.y,target.x,target.y);
            markEntityFootprintDirty(target);
            if (isMultiplayerCombatActive())
                publishSharedGameplayMessage("Hydra stump cauterized!",
                    SharedMessageCategory::COMBAT);
            else
                setGameMessage("Hydra stump cauterized!");
            if (hydraDefeatedByHeads(target))
                target.character.health.currentHP = 0;
        }
    }
    result.damageApplied = damage;
    if (damage == 0)
    {
        result.applied = true;
        return result;
    }

    damageCharacter(target.character, damage);
    triggerEntityHitPose(target);
    result.applied = true;

    if (target.character.health.currentHP <= 0)
    {
        DefeatResult defeatResult = finalizeDefeat(target);
        result.defeated = target.character.state == STATE_DEAD;
        result.levelReached = defeatResult.levelReached;
    }

    dropIncapacitatedFlight(target);
    return result;
}

static void appendLevelUpFeedback(
    char* message,
    size_t messageSize,
    const DefeatResult& result)
{
    if (result.levelReached == 0 || messageSize == 0)
        return;

    size_t messageLength = strlen(message);

    if (messageLength >= messageSize)
        return;

    snprintf(message + messageLength,
             messageSize - messageLength,
             " LEVEL UP! Level %u.",
             static_cast<unsigned int>(result.levelReached));
}

void presentAbilityResolution(
    Entity& caster,
    Entity& target,
    AbilityID abilityID,
    const AbilityResolution& resolution)
{
    if (resolution.result != ABILITY_RESULT_SUCCESS)
    {
        setGameMessage(getAbilityResultMessage(resolution.result));
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return;
    }

    if (abilityID == ABILITY_BULL_RUSH) {
        requestCombatTileRedraw();
        if (combat.active) {
            combat.abilityResolutionPending = true;
            combat.abilityCaster = &caster;
            combat.abilityEndedCombat = isCombatThreatResolved();
            combat.abilityResultTime = millis();
            if (caster.type == ENTITY_PLAYER) combat.waitingForPlayer = false;
        }
        return;
    }
    const char* abilityName = getAbilityName(abilityID);
    char message[128];

    if (resolution.carapaceDeflected)
    {
        snprintf(message, sizeof(message),
            resolution.carapaceReflected
                ? "Tarrasque reflects %s!"
                : "Tarrasque's carapace deflects %s!", abilityName);
    }
    else if (resolution.attackRoll.required && !resolution.attackRoll.hit)
    {
        snprintf(message, sizeof(message),
                 "%s misses %s!",
                 abilityName,
                 getEntityName(&target));
    }
    else if (resolution.savingThrow.result == SAVE_RESULT_SUCCESS &&
             resolution.damage == 0)
    {
        snprintf(message, sizeof(message),
                 "%s resists %s!",
                 getEntityName(&target),
                 abilityName);
    }
    else if (resolution.conditionApplied != CONDITION_NONE)
    {
        snprintf(message, sizeof(message),
                 "%s affects %s for %d rounds!",
                 abilityName,
                 getEntityName(&target),
                 resolution.conditionDuration);
    }
    else if (resolution.resistanceAmount > 0)
    {
        snprintf(message, sizeof(message), "%s resistance %d",
                 getEnergyTypeName(resolution.resistanceType),
                 resolution.resistanceAmount);
    }
    else if (resolution.protectionAmount > 0)
    {
        snprintf(message, sizeof(message), "%s protection %d",
                 getEnergyTypeName(resolution.protectionType),
                 resolution.protectionAmount);
    }
    else if (resolution.damage > 0)
    {
        snprintf(message, sizeof(message),
                 "%s hits %s for %d%s",
                 abilityName,
                 getEntityName(&target),
                 resolution.damage,
                 resolution.targetDefeated ? " and defeats it!" : "!");
    }
    else
    {
        snprintf(message, sizeof(message),
                 "%s heals %s for %d HP!",
                 abilityName,
                 getEntityName(&target),
                 resolution.healing);
    }

    if (resolution.attackRoll.required && !resolution.attackRoll.hit)
        playSound(SoundEffect::MISS);
    else if (resolution.levelReached > 0)
    {
        DefeatResult defeatResult;
        defeatResult.levelReached = resolution.levelReached;
        appendLevelUpFeedback(message, sizeof(message), defeatResult);
        // finalizeDefeat() already played the one-shot level sound.  Leave it
        // active instead of replacing it with the ordinary impact sound.
    }
    else if (resolution.damage > 0)
    {
        // finalizeDefeat() already selected the one-shot death sound.
        if (!resolution.targetDefeated)
            playSound(SoundEffect::SPELL_HIT);
    }
    else if (resolution.savingThrow.result == SAVE_RESULT_SUCCESS ||
             resolution.conditionApplied != CONDITION_NONE ||
             resolution.resistanceAmount > 0 ||
             resolution.protectionAmount > 0)
    {
        playSound(SoundEffect::SPELL_CAST);
    }
    else
        playSound(SoundEffect::SPELL_HEAL);

    setGameMessage(message);
    markEntityFootprintDirty(target);
    requestCombatTileRedraw();

    if (!combat.active)
        return;

    combat.abilityResolutionPending = true;
    combat.abilityCaster = &caster;
    combat.abilityEndedCombat = resolution.targetDefeated &&
        (target.type == ENTITY_PLAYER || isCombatThreatResolved());
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && target.type==ENTITY_PLAYER)
        combat.abilityEndedCombat=!pfme::runtime::hasLivingNativePlayers();
#endif
    combat.abilityResultTime = millis();

    if (caster.type == ENTITY_PLAYER)
        combat.waitingForPlayer = false;
}

void presentGroundAbilityResolution(
    Entity& caster,
    AbilityID abilityID,
    const AbilityResolution& resolution)
{
    if (resolution.result != ABILITY_RESULT_SUCCESS)
    {
        setGameMessage(getAbilityResultMessage(resolution.result));
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return;
    }

    const char* abilityName = getAbilityName(abilityID);
    char message[96];

    if (abilityID == ABILITY_WEB && resolution.targetsAffected > 0)
    {
        snprintf(message, sizeof(message), "Caught in the web!");
    }

    else if (resolution.targetsAffected > 0 &&
        resolution.targetsResisted > 0)
    {
        snprintf(message, sizeof(message),
                 "%s covers the area: %u affected, %u resist!",
                 abilityName,
                 static_cast<unsigned int>(resolution.targetsAffected),
                 static_cast<unsigned int>(resolution.targetsResisted));
    }
    else if (resolution.targetsAffected > 0)
    {
        snprintf(message, sizeof(message),
                 "%s covers the area; %u affected!",
                 abilityName,
                 static_cast<unsigned int>(resolution.targetsAffected));
    }
    else if (resolution.targetsResisted > 0)
    {
        snprintf(message, sizeof(message),
                 "%s covers the area; %u resist!",
                 abilityName,
                 static_cast<unsigned int>(resolution.targetsResisted));
    }
    else
    {
        snprintf(message, sizeof(message),
                 "%s covers the area!", abilityName);
    }

    setGameMessage(message);
    playSound(SoundEffect::SPELL_CAST);
    requestCombatTileRedraw();

    if (!combat.active)
        return;

    combat.abilityResolutionPending = true;
    combat.abilityCaster = &caster;
    combat.abilityEndedCombat = isCombatThreatResolved();
    combat.abilityResultTime = millis();

    if (caster.type == ENTITY_PLAYER)
        combat.waitingForPlayer = false;
}

static bool isInspectableEntity(const Entity& entity)
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && entity.type==ENTITY_MONSTER && !entity.visibleToPlayer)return false;
#endif
    if (!entity.active)
        return false;

    return entity.type == ENTITY_PLAYER ||
           entity.type == ENTITY_MONSTER ||
           entity.type == ENTITY_NPC;
}

static const char* getInspectionHealthText(const Entity& entity)
{
    int currentHP = entity.character.health.currentHP;
    int maxHP = entity.character.health.maxHP;

    if (currentHP < 0)
        return "dying";

    if (currentHP == 0)
        return "disabled and staggered";

    if (currentHP == 1)
        return "near to death";

    if (maxHP <= 0 || currentHP >= maxHP)
        return "full";

    int percent = currentHP * 100 / maxHP;

    if (percent >= 75)
        return "mostly well";

    if (percent >= 50)
        return "injured";

    return "very hurt";
}

static void showInspection(const Entity* entity)
{
    if (entity == nullptr)
    {
        setGameMessage("No creatures to inspect.");
        requestCombatTileRedraw();
        return;
    }

    char message[64];
    snprintf(message, sizeof(message), "%s: %s",
             getEntityName(entity),
             getInspectionHealthText(*entity));
    setGameMessage(message);
    requestCombatTileRedraw();
}

static bool anotherMonsterDetectsAfterOpeningAttack(
    const Entity* openingTarget)
{
    Entity* player = getPlayerCombatant();
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (player == nullptr || entities == nullptr)
        return false;

    for (uint8_t i = 0; i < entityCount; i++)
    {
        Entity& monster = entities[i];

        if (&monster == openingTarget || !isLivingHostileForCombat(monster))
            continue;

        if (monster.awareOfPlayer ||
            tryMonsterDetectPlayer(monster, *player))
        {
            return true;
        }
    }

    return false;
}

static void beginInitiativeAfterOpeningAttack()
{
    // startCombat() already enrolled and rolled every living room enemy.
    // Resume that order after the opening action without resetting the round,
    // spell durations, action allowances, or unaware-enemy initiative slots.
    combat.phase = COMBAT_INITIATIVE;
    combat.phaseStartTime = millis();
    combat.initiativeMessageShown = false;
    combat.currentTurnIndex = 0;
    combat.waitingForPlayer = false;
}

static void finishPlayerAttack()
{
    Entity* resolvedTarget = combat.pendingAttackTarget;
    const bool wasOpeningAttack = combat.openingAttackInProgress;
    const bool wasAmbush = combat.openingAttackWasAmbush;

    if (!wasOpeningAttack && combat.iterativeAttackActive &&
        resolvedTarget != nullptr &&
        shouldContinueIterativeAttack(
            combat.iterativeAttackIndex,
            combat.iterativeAttackCount,
            resolvedTarget->active,
            resolvedTarget->character.state == STATE_ALIVE))
    {
        combat.attackDamagePending = false;
        combat.attackResolutionPending = false;
        combat.pendingAttackTarget = nullptr;
        combat.pendingDamage = 0;
        combat.pendingSneakAttack = false;
        combat.pendingSneakAttackDamage = 0;
        combat.pendingPowerAttack = false;
        combat.pendingPowerAttackDamage = 0;
        combat.iterativeAttackIndex++;
        combat.waitingForPlayer = true;
        confirmPlayerAttack();
        return;
    }

    const bool completedFullAttack = combat.iterativeAttackActive &&
        combat.iterativeAttackCount > 1;

    combat.attackType = COMBAT_ATTACK_NONE;
    combat.severHydraHead = false;
    combat.cauterizeHydraStump = false;
    combat.pendingHydraHead = -1;
    combat.pendingHydraCauterized = false;
    combat.selectedTargetIndex = -1;
    combat.attackDamagePending = false;
    combat.attackResolutionPending = false;
    combat.pendingAttackTarget = nullptr;
    combat.pendingDamage = 0;
    combat.pendingEnergy = WeaponEnergyResult{};
    combat.pendingUnique = UniqueWeaponHitResult{};
    combat.pendingSneakAttack = false;
    combat.pendingSneakAttackDamage = 0;
    combat.pendingPowerAttack = false;
    combat.pendingPowerAttackDamage = 0;
    combat.openingAttackInProgress = false;
    combat.openingAttackWasAmbush = false;
    combat.iterativeAttackActive = false;
    combat.iterativeAttackIndex = 0;
    combat.iterativeAttackCount = 1;

    markPlayerFacingCursorDirty();
    requestCombatTileRedraw();

    if (wasOpeningAttack)
    {
        const bool targetDefeated = resolvedTarget == nullptr ||
            resolvedTarget->character.state != STATE_ALIVE;

        const bool anotherMonsterDetected =
            wasAmbush && targetDefeated &&
            anotherMonsterDetectsAfterOpeningAttack(resolvedTarget);
        const uint8_t livingEnemies = getLivingEnemyCombatantCount();

        if (!shouldContinueCombatAfterOpeningAttack(
                wasAmbush, targetDefeated, anotherMonsterDetected,
                livingEnemies))
        {
            // A quiet stealth kill does not establish a room-wide encounter.
            // endCombat() preserves the normal XP/death/loot feedback while
            // clearing provisional initiative conditions.
            endCombat();
            resetAwarenessTimer();
            return;
        }

        beginInitiativeAfterOpeningAttack();

        if (livingEnemies == 0)
        {
            endCombat();
            resetAwarenessTimer();
        }

        return;
    }

    if (completeCombatIfThreatResolved())
    {
        return;
    }

    Entity* player = getPlayerCombatant();

    if (player == nullptr)
        return;

    if (completedFullAttack)
    {
        player->turn.moveActionUsed = true;
        player->turn.movementRemaining = 0;
    }

    player->turn.standardActionUsed = true;
    combat.waitingForPlayer = true;
    checkEndPlayerTurn();
}

static const MonsterPoisonData* getMonsterPoisonData(
    const Entity* monster)
{
    if (monster == nullptr || monster->monster == nullptr ||
        !monsterHasSpecialAbility(*monster->monster, ABILITY_POISON))
    {
        return nullptr;
    }

    const MonsterPoisonData& poison = monster->monster->poison;

    return poison.saveDC > 0 && poison.rounds > 0 ? &poison : nullptr;
}

static void resolveMonsterPoison(Entity* monster, Entity* target)
{
    const MonsterPoisonData* poison = getMonsterPoisonData(monster);

    if (poison == nullptr || target == nullptr ||
        target->character.state != STATE_ALIVE)
    {
        return;
    }

    int dieRoll = rollDie(20);
    int fortitude = getEntitySavingThrowBonus(*target, SAVE_FORTITUDE);
    int total = dieRoll + fortitude;

    Serial.print(monster->monsterID == MONSTER_GIANT_SPIDER
        ? "Spider"
        : getEntityName(monster));
    Serial.print(" poison save: ");
    Serial.print(dieRoll);
    Serial.print(" + ");
    Serial.print(fortitude);
    Serial.print(" = ");
    Serial.print(total);
    Serial.print(" vs DC ");
    const int saveDC = monsterVariantPoisonDC(*monster->monster,
        monster->monsterVariant);
    Serial.println(saveDC);

    if (total >= saveDC)
    {
        if (target->type == ENTITY_PLAYER)
        {
            setGameMessage("You resist the poison.");
        }
        else
        {
            char message[64];
            snprintf(message, sizeof(message), "%s resists the poison.",
                     getEntityName(target));
            setGameMessage(message);
        }

        return;
    }

    if (!addCondition(target->character,
                      CONDITION_POISONED,
                      0,
                      poison->rounds))
    {
        setGameMessage("Poison has no effect.");
        return;
    }

    if (target->type == ENTITY_PLAYER)
    {
        setGameMessage("You are poisoned.");
    }
    else
    {
        char message[64];
        snprintf(message, sizeof(message), "%s is poisoned.",
                 getEntityName(target));
        setGameMessage(message);
    }
}

static void updateMonsterAttack()
{
    const bool leapFollowup = combat.buletteLeapActive &&
        combat.monsterAttackPhase == MONSTER_ATTACK_COMPLETE;
    if (millis() - combat.monsterAttackTime <
            (leapFollowup ? 650UL : COMBAT_MESSAGE_PAUSE_MS) ||
        (!leapFollowup && !isGameMessageComplete()))
        return;

    Entity* monster = combat.attackingMonster;
    Entity* target = combat.monsterAttackTarget;

    switch (combat.monsterAttackPhase)
    {
        case MONSTER_ATTACK_ROLL_RESULT:
        {
            char message[64];

            if (monster != nullptr && monster->monsterID == MONSTER_BULETTE) {
                if (combat.buletteLeapActive)
                    snprintf(message, sizeof(message),
                        "Bulette claw %u %s%s",
                        static_cast<unsigned>(
                            combat.monsterIterativeAttackIndex + 1),
                        combat.monsterAttackHit ? "hits" : "misses",
                        combat.monsterAttackCritical ? " critically!" : "!");
                else
                    snprintf(message, sizeof(message),
                        "Bulette's Savage Bite %s%s",
                        combat.monsterAttackHit ? "hits" : "misses",
                        combat.monsterAttackCritical ? " critically!" : "!");
            }
            else
                snprintf(message, sizeof(message), "%s %s!",
                    getEntityName(monster),
                    combat.monsterAttackHit ? "hits" : "misses");
            setGameMessage(message);

            combat.monsterAttackPhase = MONSTER_ATTACK_DAMAGE_RESULT;
            combat.monsterAttackTime = millis();
            requestCombatTileRedraw();
            break;
        }

        case MONSTER_ATTACK_DAMAGE_RESULT:
        {
            bool poisonPending = false;
              VampireBloodDrainResult blood{};

            if (combat.monsterAttackHit && target != nullptr &&
                target->character.state == STATE_ALIVE)
            {
                damageCharacter(
                    target->character, combat.monsterPendingDamage);
                  if (monster != nullptr &&
                      monster->monsterID == MONSTER_VAMPIRE &&
                      combat.monsterAttackType == COMBAT_ATTACK_MELEE &&
                      monster->character.equipment.equipped[
                          SLOT_MELEE_WEAPON].itemID == ITEM_SLAM &&
                      combat.monsterPendingDamage > 0 &&
                      target->character.health.currentHP > 0) {
                      blood = resolveVampireBloodDrain(*monster, *target,
                          combat.monsterPendingDamage, rollDie(20));
                      combat.monsterPendingDamage += blood.damage;
                  }
                if (combat.monsterPendingDamage > 0) {
                    triggerEntityHitPose(*target);
                    playWeaponEnergyVisual(combat.monsterPendingEnergy, target->x, target->y);
                }

                char message[128];

                if (target->character.health.currentHP <= 0)
                {
                    DefeatResult defeatResult = finalizeDefeat(*target);
                    combat.monsterDefeatedPlayer = true;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
                    if(pfme::runtime::nativeRoomsActive())combat.monsterDefeatedPlayer=!pfme::runtime::hasLivingNativePlayers();
#endif

                    if (combat.monsterSneakAttack)
                    {
                        snprintf(message, sizeof(message),
                                 "Player takes %d damage (Sneak Attack +%d) and falls!",
                                 combat.monsterPendingDamage,
                                 combat.monsterPendingSneakAttackDamage);
                    }
                    else
                    {
                        snprintf(message, sizeof(message),
                                 "Player takes %d damage and falls!",
                                 combat.monsterPendingDamage);
                    }

                    appendLevelUpFeedback(
                        message, sizeof(message), defeatResult);
                }
                else
                {
                    if (combat.monsterSneakAttack)
                    {
                        snprintf(message, sizeof(message),
                                 "Player takes %d damage (Sneak Attack +%d)!",
                                 combat.monsterPendingDamage,
                                 combat.monsterPendingSneakAttackDamage);
                    }
                    else
                    {
                        snprintf(message, sizeof(message),
                                 "Player takes %d damage!",
                                 combat.monsterPendingDamage);
                    }
                }

                char energyText[64];
                formatWeaponEnergySummary(combat.monsterPendingEnergy, energyText, sizeof(energyText));
                const size_t used = strlen(message);
                if (used < sizeof(message) - 1)
                    snprintf(message + used, sizeof(message) - used, "%s", energyText);
                char uniqueText[64];
                formatUniqueWeaponHit(combat.monsterPendingUnique,
                    uniqueText, sizeof(uniqueText));
                const size_t afterEnergy = strlen(message);
                if (afterEnergy < sizeof(message) - 1)
                    snprintf(message + afterEnergy, sizeof(message) - afterEnergy,
                        "%s", uniqueText);
                if (monster != nullptr &&
                    (monster->monsterID == MONSTER_GHOUL ||
                     monster->monsterID == MONSTER_GHAST ||
                     monster->monsterID == MONSTER_WIGHT ||
                       monster->monsterID == MONSTER_WRAITH ||
                       monster->monsterID == MONSTER_VAMPIRE ||
                       monster->monsterID == MONSTER_DEATH_KNIGHT ||
                       monster->monsterID == MONSTER_LICH ||
                       monster->monsterID == MONSTER_ANCIENT_LICH) &&
                    target->character.state == STATE_ALIVE &&
                    combat.monsterAttackType == COMBAT_ATTACK_MELEE &&
                    combat.monsterPendingDamage > 0) {
                    const UndeadEffectResult effect = resolveUndeadContact(
                        *monster, *target, combat.monsterPendingDamage,
                        rollDie(20));
                    const char* status = effect == UNDEAD_EFFECT_APPLIED
                        ? (monster->monsterID == MONSTER_GHOUL ||
                           monster->monsterID == MONSTER_GHAST ||
                           monster->monsterID == MONSTER_LICH ||
                           monster->monsterID == MONSTER_ANCIENT_LICH
                            ? " Paralyzed!" : " Life drained (-2)!")
                        : effect == UNDEAD_EFFECT_RESISTED
                            ? " Fortitude save succeeds." : "";
                    const size_t used = strlen(message);
                    if (used < sizeof(message) - 1)
                        snprintf(message + used, sizeof(message) - used,
                            "%s", status);
                }
                if (monster != nullptr && target->character.state == STATE_ALIVE &&
                    combat.monsterAttackType == COMBAT_ATTACK_MELEE &&
                    combat.monsterPendingDamage > 0) {
                    const AberrationEffect effect = resolveAberrationContact(
                        *monster, *target, combat.monsterPendingDamage,
                        combat.monsterBiteAttack, rollDie(20), rollDie(20));
                    const char* status = effect == ABERRATION_GRABBED_PARALYZED
                        ? " Grabbed and paralyzed!" :
                        effect == ABERRATION_APPLIED
                        ? (monster->monsterID == MONSTER_CARRION_CRAWLER
                            ? " Paralyzed!" : monster->monsterID == MONSTER_OTYUGH &&
                              combat.monsterBiteAttack ? " Sickened!" :
                              monster->monsterID == MONSTER_CLOAKER ?
                              " Engulfed!" : " Grabbed!")
                        : effect == ABERRATION_RESISTED ? " Resisted." : "";
                    const size_t used = strlen(message);
                    if (used < sizeof(message) - 1)
                        snprintf(message + used, sizeof(message) - used,
                            "%s", status);
                }
                  if (blood.damage > 0) {
                      const size_t used = strlen(message);
                      if (used < sizeof(message) - 1)
                          snprintf(message + used, sizeof(message) - used,
                              " Blood Drain +%d, heals %d.",
                              blood.damage, blood.healing);
                  }
                  else if (blood.save == UNDEAD_EFFECT_RESISTED) {
                      const size_t used = strlen(message);
                      if (used < sizeof(message) - 1)
                          snprintf(message + used, sizeof(message) - used,
                              " Blood Drain resisted.");
                  }
                if (monster != nullptr &&
                    monster->monsterID == MONSTER_BULETTE) {
                    if (combat.buletteLeapActive)
                        snprintf(message, sizeof(message),
                            "Bulette claw %u: %d damage%s%s",
                            static_cast<unsigned>(
                                combat.monsterIterativeAttackIndex + 1),
                            combat.monsterPendingDamage,
                            combat.monsterAttackCritical ? " (crit)" : "",
                            combat.monsterDefeatedPlayer ? "; target falls!" : "!");
                    else
                        snprintf(message, sizeof(message),
                            "Bulette's Savage Bite deals %d damage%s%s",
                            combat.monsterPendingDamage,
                            combat.monsterAttackCritical ? " (critical)" : "",
                            combat.monsterDefeatedPlayer ? "; target falls!" : "!");
                }
                setGameMessage(message);
                // A target can cover more than one map tile (for example,
                // the giant spider).  Redraw its entire footprint so damage
                // and the dead/loot marker cannot leave stale sprite pixels.
                markEntityFootprintDirty(*target);

                poisonPending =
                    target->character.state == STATE_ALIVE &&
                    combat.monsterAttackType == COMBAT_ATTACK_MELEE &&
                    getMonsterPoisonData(monster) != nullptr &&
                    (monster->monsterID != MONSTER_DRIDER ||
                     combat.monsterPoisonousBite);
            }

            combat.monsterAttackPhase = poisonPending
                ? MONSTER_ATTACK_POISON_RESULT
                : MONSTER_ATTACK_COMPLETE;
            combat.monsterAttackTime = millis();
            requestCombatTileRedraw();
            break;
        }

        case MONSTER_ATTACK_POISON_RESULT:
            resolveMonsterPoison(monster, target);
            combat.monsterAttackPhase = MONSTER_ATTACK_COMPLETE;
            combat.monsterAttackTime = millis();
            requestCombatTileRedraw();
            break;

        case MONSTER_ATTACK_COMPLETE:
        {
            combat.enemyTurnWatchdog.noteProgress(millis());
            const CombatAttackType completedAttackType =
                combat.monsterAttackType;
            Entity* nextTarget = target;
            if ((combat.buletteLeapActive ||
                 (monster != nullptr &&
                  (monster->monsterID == MONSTER_HYDRA ||
                   monster->monsterID == MONSTER_TARRASQUE))) &&
                monster != nullptr &&
                (nextTarget == nullptr || !nextTarget->active ||
                 nextTarget->character.state != STATE_ALIVE)) {
                nextTarget = nullptr;
                uint8_t count = 0;
                Entity* entities = getActiveMapEntities(count);
                for (uint8_t i = 0; entities != nullptr && i < count; ++i)
                    if (entities[i].active &&
                        entities[i].character.state == STATE_ALIVE &&
                        entities[i].character.team !=
                            monster->character.team &&
                        (canMonsterReachTarget(*monster, entities[i]) ||
                         (monster->monsterID == MONSTER_TARRASQUE &&
                          combat.monsterIterativeAttackIndex == 4 &&
                          getCombatDistanceTiles(*monster, entities[i]) <= 4 &&
                          hasLineOfSightBetweenFootprintsAt(*monster,
                              monster->x, monster->y, entities[i])))) {
                        nextTarget = &entities[i];
                        break;
                    }
            }
            const bool continueFullAttack =
                combat.monsterIterativeAttackActive &&
                monster != nullptr && monster->active &&
                monster->character.state == STATE_ALIVE &&
                nextTarget != nullptr &&
                shouldContinueIterativeAttack(
                    combat.monsterIterativeAttackIndex,
                    combat.monsterIterativeAttackCount,
                    nextTarget->active,
                    nextTarget->character.state == STATE_ALIVE);

            combat.monsterAttackPhase = MONSTER_ATTACK_NONE;
            combat.attackingMonster = nullptr;
            combat.monsterAttackTarget = nullptr;
            combat.monsterPendingDamage = 0;
            combat.monsterSneakAttack = false;
            combat.monsterPendingSneakAttackDamage = 0;
            combat.monsterAttackType = COMBAT_ATTACK_NONE;

            if (combat.monsterDefeatedPlayer)
            {
                combat.phase = COMBAT_END;
            }
            else if (continueFullAttack)
            {
                combat.monsterIterativeAttackIndex++;
                beginMonsterAttack(monster, nextTarget, completedAttackType);
            }
            else
            {
                combat.monsterIterativeAttackActive = false;
                combat.monsterIterativeAttackIndex = 0;
                combat.monsterIterativeAttackCount = 1;
                combat.buletteLeapActive = false;
                combat.buletteLeapStage = 0;
                combat.buletteLeapTarget = nullptr;
            }

            break;
        }

        default:
            break;
    }
}


void findCombatants()
{
    combat.combatantCount = 0;

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (entities == nullptr)
        return;

    Entity* player = getActiveMapPlayer();

    // The active entity array scopes dungeon combat to the current retained
    // room and forest combat to the current forest map. Detection starts an
    // encounter, but it never limits its initiative membership.
    combat.combatantCount = buildCombatRoster(
        entities,
        entityCount,
        player,
        combat.initiativeOrder,
        MAX_COMBATANTS);

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive()) {
        // All occupied living dungeon characters share one initiative. Leave
        // room for the party before appending the production hostile roster.
        Entity* roster[MAX_COMBATANTS]{};uint8_t count=0;
        for(PlayerID id=0;id<MAX_MULTIPLAYER_PLAYERS;++id) {
            auto* actor=pfme::runtime::nativeActor(id);
            if(actor && actor->active && actor->character.state==STATE_ALIVE)roster[count++]=actor;
        }
        for(unsigned i=0;i<combat.combatantCount && count<MAX_COMBATANTS;++i)
            if(combat.initiativeOrder[i]->type!=ENTITY_PLAYER)roster[count++]=combat.initiativeOrder[i];
        combat.combatantCount=count;
        for(unsigned i=0;i<count;++i)combat.initiativeOrder[i]=roster[i];
    }
#endif
    for (uint8_t i = 0; i < combat.combatantCount; i++)
        combat.initiativeOrder[i]->reinforcementJoinedRound = 0;

    //--------------------------------------------------
    // Debug
    //--------------------------------------------------

    Serial.println("Combatants:");

    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        Entity* entity = combat.initiativeOrder[i];

        Serial.print(i);
        Serial.print(": ");

        if (entity->type == ENTITY_PLAYER)
            Serial.println("Player");
        else
            Serial.println(getEntityName(entity));
    }

    Serial.println();
}

bool isCombatParticipant(const Entity& entity)
{
    if (isMultiplayerCombatActive())
        return isMultiplayerCombatParticipant(entity);
    if (!combat.active)
        return false;

    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        if (combat.initiativeOrder[i] == &entity)
            return true;
    }

    return false;
}

bool addCombatReinforcement(Entity& monster)
{
    if (!combat.active || combat.combatantCount >= MAX_COMBATANTS ||
        !isLivingHostileForCombat(monster) || isCombatParticipant(monster))
    {
        return false;
    }

    monster.character.initiative = rollCombatInitiative(monster);
    monster.reinforcementJoinedRound = combat.combatRound;
    // Inserting after the current actor retains the already-played segment and
    // never changes turn ownership. The reinforcement waits until next round.
    uint8_t insertion = combat.currentTurnIndex + 1;
    while (insertion < combat.combatantCount &&
           combat.initiativeOrder[insertion]->character.initiative >=
               monster.character.initiative)
        ++insertion;
    for (uint8_t i = combat.combatantCount; i > insertion; --i)
        combat.initiativeOrder[i] = combat.initiativeOrder[i - 1];
    combat.initiativeOrder[insertion] = &monster;
    ++combat.combatantCount;
    return true;
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
bool adminCombatRosterChangeSafe()
{
    return combat.active && combat.phase == COMBAT_TURN &&
        !combat.attackResolutionPending && !combat.abilityResolutionPending &&
        !isMonsterAttackResolving() &&
        combat.turnStartConditionPhase == TURN_START_CONDITION_NONE &&
        !combat.buletteLeapActive && !combat.manticoreVolleyActive &&
        !combat.openingAttackInProgress &&
        combat.attackType == COMBAT_ATTACK_NONE;
}

bool adminRemoveCombatMonster(Entity& monster)
{
    if (!adminCombatRosterChangeSafe() || !isCombatParticipant(monster))
        return false;
    const bool wasCurrent = getCurrentCombatant() == &monster;
    releaseAberrationGrabsFrom(monster);
    if (monster.monsterID == MONSTER_ABOLETH ||
        monster.monsterID == MONSTER_ANCIENT_ABOLETH)
        clearAbolethIllusions(monster);
    markEntityFootprintDirty(monster);
    removeCombatantFromInitiative(monster);
    removeEntity(monster);
    combat.selectedTargetIndex = -1;
    combat.inspecting = false;
    // Administrative removal is never a defeat: it grants no XP or loot.
    if (!hasLivingCombatMonster()) combat.adminRemovedFinalHostile = true;
    if (finishCombatIfNoHostiles()) return true;
    if (wasCurrent) nextTurn();
    return true;
}
#endif

static uint8_t getLivingEnemyCombatantCount()
{
    return countLivingHostilesInCombatRoster(
        combat.initiativeOrder, combat.combatantCount);
}

static void showCombatStartMessage()
{
    const uint8_t enemyCount = getLivingEnemyCombatantCount();
    char message[48];

    snprintf(message, sizeof(message),
             "Combat begins! %u %s.",
             static_cast<unsigned int>(enemyCount),
             enemyCount == 1 ? "enemy" : "enemies");
    setGameMessage(message);
}

void checkForCombat()
{
    // Normal awareness is interval-driven so movement is not the trigger.
}

void rollInitiative()
{
    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        Entity* entity = combat.initiativeOrder[i];

        entity->character.initiative = rollCombatInitiative(*entity);
    }
}

void sortInitiative()
{
    for (uint8_t i = 0; i < combat.combatantCount - 1; i++)
    {
        for (uint8_t j = i + 1; j < combat.combatantCount; j++)
        {
            if (combat.initiativeOrder[j]->character.initiative >
                combat.initiativeOrder[i]->character.initiative)
            {
                Entity* temp = combat.initiativeOrder[i];
                combat.initiativeOrder[i] = combat.initiativeOrder[j];
                combat.initiativeOrder[j] = temp;
            }
        }
    }
}

static int rollCombatInitiative(Entity& entity)
{
    return rollDie(20) +
        getAbilityModifier(entity.character.abilities.dexterity);
}

Entity* getCurrentCombatant()
{
    if (isMultiplayerCombatActive())
        return getVisibleMultiplayerCurrentCombatant();
    if (!combat.active)
        return nullptr;

    if (combat.currentTurnIndex >= combat.combatantCount)
        return nullptr;

    return combat.initiativeOrder[combat.currentTurnIndex];
}

bool isPlayerTurn()
{
    if (isMultiplayerCombatActive())
        return isLocalPlayersMultiplayerTurn();
    Entity* current = getCurrentCombatant();

    if (current == nullptr)
        return false;

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive())return current->type==ENTITY_PLAYER &&
        current->nativeControllerID==pfme::runtime::selectedController();
#endif
    return (current->type == ENTITY_PLAYER);
}

void startCombat()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && combat.active)return;
#endif
    if (isMultiplayerExplorationActive())
    {
        startMultiplayerCombatFromCurrentRoom();
        return;
    }
    Entity* player = getActiveMapPlayer();
    if (player == nullptr || player->character.health.currentHP <= 0 ||
        player->character.state != STATE_ALIVE)
    {
        return;
    }

    clearCombatMapEffects();
    combat.active = true;
    combat.encounterSerial = ++nextEncounterSerial;
    combat.turnSerial = 0;
    combat.turnStartedAt = 0;

    findCombatants();
    {
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        for (uint8_t i = 0; entities != nullptr && i < count; ++i)
        {
            resetUndeadEncounterImmunities(entities[i]);
            clearCombatCorrosion(entities[i].character);
            removeCondition(entities[i].character,
                CONDITION_GIBBERING_RESOLVED);
            removeCondition(entities[i].character,
                CONDITION_MOUTHER_GROUND_USED);
            removeCondition(entities[i].character,
                CONDITION_CLOAKER_MOAN_USED);
            removeCondition(entities[i].character,
                CONDITION_DEVOURER_CONTROL_USED);
            removeCondition(entities[i].character,
                CONDITION_DEVOURER_ASSAULT_COOLDOWN);
            removeCondition(entities[i].character,
                CONDITION_BEHOLDER_RAY_INDEX);
            removeCondition(entities[i].character,
                CONDITION_BEHOLDER_ANTIMAGIC_FACING);
            removeCondition(entities[i].character,
                CONDITION_ABERRATION_GRABBED);
            removeCondition(entities[i].character,
                CONDITION_DARKMANTLE_SHROUD_USED);
        }
    }
    resetCombatAbilityUsage(
        combat.initiativeOrder, combat.combatantCount);
    captureInitialUnawareEnemies();
    const bool themedBossRoom = gameState == GAME_DUNGEON &&
        dungeon.currentRoom < dungeon.roomCount &&
        dungeon.rooms[dungeon.currentRoom].type == ROOM_BOSS;
    playSound(themedBossRoom || combatRosterHasBoss(
                  combat.initiativeOrder, combat.combatantCount)
              ? SoundEffect::BOSS_THEME
              : SoundEffect::DUNGEON_THEME);
    rollInitiative();
    sortInitiative();
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive())
        pfme::runtime::recordNativeCombatEvent("initiative",nullptr,"order determined");
#endif
    applyFlatFootedToCombatants();

    combat.phase = COMBAT_INITIATIVE;
    combat.phaseStartTime = millis();
    combat.initiativeMessageShown = false;

    combat.currentTurnIndex = 0;
    combat.combatRound = 1;
    combat.defeatedMonsterExperience = 0;
    combat.experienceGained = 0;
    combat.completionPending = false;
    combat.victoryPending = false;
    combat.currentTurnRemoved = false;
    combat.endPlayerTurnAfterMessage = false;
    combat.selectedAbility = ABILITY_NONE;
    combat.selectedAbilityX = -1;
    combat.selectedAbilityY = -1;
    combat.selectedAbilityDirection = moveDirection;
    combat.selectedAbilityDamageType = DAMAGE_NONE;
    combat.abilityResolutionPending = false;
    combat.abilityCaster = nullptr;
    combat.abilityEndedCombat = false;
    combat.openingAbilityInProgress = false;
    combat.openingAbilityPlayerID = INVALID_PLAYER_ID;
    combat.abilityResultTime = 0;
    combat.turnStartConditionPhase = TURN_START_CONDITION_NONE;
    combat.turnStartEntity = nullptr;
    combat.turnStartPoisonExpired = false;
    combat.turnStartConditionDefeated = false;
    combat.turnStartActionPrevented = false;
    combat.openingAttackInProgress = false;
    combat.openingAttackWasAmbush = false;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive())
        pfme::runtime::recordNativeCombatEvent("encounter_start",nullptr,"initiative rolled");
#endif

    combat.iterativeAttackActive = false;
    combat.iterativeAttackIndex = 0;
    combat.iterativeAttackCount = 1;
    combat.monsterIterativeAttackActive = false;
    combat.monsterIterativeAttackIndex = 0;
    combat.monsterIterativeAttackCount = 1;

    showCombatStartMessage();

    backgroundNeedsRedraw = true;
    redrawType = REDRAW_FULL;

    redrawType = REDRAW_FULL;
    needsRedraw = true;

}

static void finishTurnStart(Entity* entity)
{
    if (entity == nullptr)
        return;

    bool conditionDefeated = combat.turnStartConditionDefeated ||
                             entity->character.state != STATE_ALIVE;

    combat.turnStartConditionPhase = TURN_START_CONDITION_NONE;
    combat.turnStartEntity = nullptr;
    combat.turnStartPoisonExpired = false;
    combat.turnStartConditionDefeated = false;

    if (conditionDefeated)
    {
        combat.waitingForPlayer = false;

        if (entity->type == ENTITY_PLAYER)
        {
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if(pfme::runtime::nativeRoomsActive() && pfme::runtime::hasLivingNativePlayers()) {nextTurn();return;}
#endif
            combat.monsterDefeatedPlayer = true;
            combat.phase = COMBAT_END;
        }
        else if (isCombatThreatResolved())
        {
            completeCombatIfThreatResolved();
        }
        else
        {
            nextTurn();
        }

        return;
    }

    announceTurn(entity);

    if (entity->type == ENTITY_MONSTER &&
        hasInitialUnawareTurn(entity->turn))
    {
        entity->turn.standardActionUsed = true;
        setInitialUnawareTurn(entity->turn, false);
    }

    if (entity->type == ENTITY_PLAYER &&
        entity->ownerPlayerID == combat.openingAbilityPlayerID)
    {
        entity->turn.standardActionUsed = true;
        combat.openingAbilityPlayerID = INVALID_PLAYER_ID;
    }

    char turnMessage[64];
    formatCombatTurnMessage(*entity, turnMessage, sizeof(turnMessage));
    setGameMessage(turnMessage);

    if (entity->type == ENTITY_PLAYER)
    {
        combat.waitingForPlayer = true;
    }
    else
    {
        combat.waitingForPlayer = false;
        combat.nextMonsterStep = millis() + MONSTER_TURN_MESSAGE_MS;
    }

    needsRedraw = true;
}

static void beginTurnStartConditionMessages(
    Entity* entity,
    ConditionTurnResult& result)
{
    combat.turnStartPoisonExpired = result.poisonExpired;
    combat.turnStartConditionDefeated = false;

    for (uint8_t i = 0; i < result.timedDamageCount &&
                        entity->character.state == STATE_ALIVE; i++)
    {
        const TimedDamageEffect& effect = result.timedDamage[i];
        const int damage = rollDice(effect.diceCount, effect.diceSides);
        const AreaFlashTile flashTile = {
            static_cast<int8_t>(entity->x), static_cast<int8_t>(entity->y)};
        playAreaDamageFlash(static_cast<DamageType>(effect.damageType),
                            &flashTile, 1);
        CombatDamageResult damageResult = applyCombatDamage(
            *entity, damage, static_cast<DamageType>(effect.damageType));
        if (damageResult.applied)
        {
            result.damage += damageResult.damageApplied;
            result.damageType = effect.damageType;
        }
    }

    if (result.damage > 0)
    {
        char message[128];
        const bool defeated = entity->character.health.currentHP <= 0;

        if (defeated)
        {
            DefeatResult defeatResult = finalizeDefeat(*entity);
            combat.turnStartConditionDefeated = true;
            formatConditionDamageMessage(
                *entity, result, true, message, sizeof(message));
            appendLevelUpFeedback(
                message, sizeof(message), defeatResult);
        }
        else
            formatConditionDamageMessage(
                *entity, result, false, message, sizeof(message));

        setGameMessage(message);
        combat.turnStartConditionPhase =
            TURN_START_CONDITION_DAMAGE_MESSAGE;
        markEntityFootprintDirty(*entity);
        requestCombatTileRedraw();
        return;
    }

    if (result.poisonExpired)
    {
        setGameMessage("Poison wears off.");
        combat.turnStartConditionPhase =
            TURN_START_CONDITION_EXPIRY_MESSAGE;
        needsRedraw = true;
        return;
    }

    if (result.poisonStageAdvanced > 0)
    {
        setGameMessage("The numbness is spreading.");
        combat.turnStartConditionPhase = TURN_START_CONDITION_EXPIRY_MESSAGE;
        needsRedraw = true;
        return;
    }

    if (result.poisonRecovered)
    {
        setGameMessage("The feeling slowly begins to return.");
        combat.turnStartConditionPhase = TURN_START_CONDITION_EXPIRY_MESSAGE;
        needsRedraw = true;
        return;
    }

    const char* actionStatus = entity->type == ENTITY_PLAYER
        ? getActionAffectingConditionMessage(entity->character)
        : nullptr;
    if (actionStatus != nullptr)
    {
        setGameMessage(actionStatus);
        combat.turnStartConditionPhase =
            TURN_START_CONDITION_ACTION_STATUS_MESSAGE;
        needsRedraw = true;
        return;
    }

    finishTurnStart(entity);
}

static bool updateTurnStartConditionMessages(Entity* entity)
{
    if (combat.turnStartConditionPhase == TURN_START_CONDITION_NONE)
        return false;

    if (!isGameMessageComplete())
        return true;

    if (combat.turnStartConditionPhase ==
        TURN_START_CONDITION_DAMAGE_MESSAGE &&
        combat.turnStartPoisonExpired)
    {
        setGameMessage("Poison wears off.");
        combat.turnStartConditionPhase =
            TURN_START_CONDITION_EXPIRY_MESSAGE;
        return true;
    }

    if (combat.turnStartConditionPhase !=
        TURN_START_CONDITION_ACTION_STATUS_MESSAGE)
    {
        const char* actionStatus = entity != nullptr &&
            entity->type == ENTITY_PLAYER
                ? getActionAffectingConditionMessage(entity->character)
                : nullptr;
        if (actionStatus != nullptr)
        {
            setGameMessage(actionStatus);
            combat.turnStartConditionPhase =
                TURN_START_CONDITION_ACTION_STATUS_MESSAGE;
            needsRedraw = true;
            return true;
        }
    }

    finishTurnStart(entity);
    return true;
}

void resetActions(Entity* entity)
{
    if (entity == nullptr)
        return;
    ++combat.turnSerial;
    combat.turnStartedAt = millis();
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive())
        pfme::runtime::recordNativeCombatEvent("turn_start",entity,"actor became current");
#endif
    combat.enemyTurnWatchdogActor = entity->type == ENTITY_MONSTER
        ? entity : nullptr;
    combat.enemyTurnWatchdog = EnemyTurnWatchdog{};
    if (combat.enemyTurnWatchdogActor != nullptr)
        combat.enemyTurnWatchdog.reset(millis());
    if ((entity->monsterID == MONSTER_ABOLETH ||
         entity->monsterID == MONSTER_ANCIENT_ABOLETH) &&
        !isAbolethImage(*entity))
        ageAbolethIllusions(*entity);
    faceBeholderAntimagic(*entity);
    getValidGrabber(*entity);

    // This condition is intentionally untimed: its first start-of-turn
    // removal marks that this combatant has acted in the current combat.
    removeFlatFooted(entity);

    entity->turn.moveActionUsed = false;
    const bool consumedOpeningAbility =
        entity->type == ENTITY_PLAYER &&
        entity->ownerPlayerID == combat.openingAbilityPlayerID;
    entity->turn.standardActionUsed = consumedOpeningAbility;
    entity->turn.fullDefense = false;
    entity->turn.fiveFootStepUsed = false;
    entity->turn.delayTurn = false;
    entity->turn.powerAttackActive = false;
    entity->turn.turnActive = true;
    combat.waitingForPlayer = false;
    combat.turnStartEntity = entity;

    const bool dominated = entity->type == ENTITY_PLAYER &&
        resolveAbolethDominatedTurn(*entity);

    bool sickenedByStench = false;
    bool resistedStench = false;
    bool confusedByGibbering = false;
    bool frightenedByHorror = false;
    if (entity->type == ENTITY_PLAYER) {
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        for (uint8_t i = 0; entities != nullptr && i < count; ++i)
            if (entities[i].active && entities[i].monsterID == MONSTER_GHAST &&
                !hasUndeadSourceSave(entity->character,
                    CONDITION_STENCH_RESOLVED, i)) {
                const UndeadEffectResult effect = resolveGhastStench(
                    entities[i], *entity, i, rollDie(20));
                sickenedByStench |= effect == UNDEAD_EFFECT_APPLIED;
                resistedStench |= effect == UNDEAD_EFFECT_RESISTED;
            }
        for (uint8_t i = 0; entities != nullptr && i < count; ++i)
            if (entities[i].active &&
                entities[i].monsterID == MONSTER_ELDRITCH_HORROR)
                frightenedByHorror |= resolveEldritchTerror(
                    entities[i],*entity,i,rollDie(20))==ABERRATION_APPLIED;
        for (uint8_t i = 0; entities != nullptr && i < count; ++i)
            if (entities[i].active &&
                (entities[i].monsterID == MONSTER_GIBBERING_MOUTHER ||
                 entities[i].monsterID == MONSTER_ELDRITCH_HORROR))
                confusedByGibbering |= resolveGibbering(entities[i],
                    *entity, i, rollDie(20)) == ABERRATION_APPLIED;
    }
    const uint8_t priorFlightAltitude = getFlightAltitudeLevels(*entity);
    ConditionTurnResult result =
        processConditionsAtTurnStart(entity->character);
    settleExpiredFlight(*entity, priorFlightAltitude);
    dropIncapacitatedFlight(*entity);
    if (result.petrificationRecovered) {
        playAbilityProjectile(ANIM_STONE_CRACK, DAMAGE_NONE,
            entity->x, entity->y, entity->x, entity->y);
        markEntityFootprintDirty(*entity);
    }
    const bool vampireSuppressed = hasCondition(entity->character,
        CONDITION_VAMPIRE_HEAL_SUPPRESSED);
    const int vampireHealing = entity->type == ENTITY_MONSTER
        ? beginVampireTurn(*entity) : 0;
    const HydraTurnResult hydraTurn = entity->type == ENTITY_MONSTER
        ? beginHydraTurn(*entity) : HydraTurnResult{};
    const int horrorHealing = entity->type == ENTITY_MONSTER
        ? beginEldritchHorrorTurn(*entity) : 0;
    const int tarrasqueHealing = entity->type == ENTITY_MONSTER
        ? beginTarrasqueTurn(*entity) : 0;
    const int constrictionDamage = entity->type == ENTITY_MONSTER
        ? applyAberrationConstriction(*entity) : 0;
    if (vampireHealing > 0)
        setGameMessage("Vampire fast healing restores HP.");
    else if (vampireSuppressed && entity->monsterID==MONSTER_VAMPIRE)
        setGameMessage("Positive energy suppresses Vampire healing.");
    if (horrorHealing > 0)
        setGameMessage("Eldritch Horror regenerates HP.");
    if (tarrasqueHealing > 0)
        setGameMessage("Tarrasque regenerates 40 HP!");
    else if (vampireSuppressed &&
             entity->monsterID==MONSTER_ELDRITCH_HORROR)
        setGameMessage("Fire or acid suppresses Horror healing.");
    if (hydraTurn.healing > 0)
        setGameMessage("Hydra fast healing restores HP.");
    else if (hydraTurn.healingSuppressed)
        setGameMessage("Fire or acid suppresses Hydra healing.");
    if (hydraTurn.newHeads > 0)
    {
        setGameMessage("Hydra regrows two heads!");
        playAbilityProjectile(ANIM_HYDRA_REGROW,DAMAGE_NONE,
            entity->x,entity->y,entity->x,entity->y);
        markEntityFootprintDirty(*entity);
    }
    if (constrictionDamage > 0)
        setGameMessage("A grabbed victim takes constriction damage.");
    if (constrictionDamage > 0) {
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        for (uint8_t i = 0; entities != nullptr && i < count; ++i)
            if (entities[i].active &&
                entities[i].character.state == STATE_ALIVE &&
                entities[i].character.health.currentHP <= 0)
                finalizeDefeat(entities[i]);
    }
    if (result.poisonDamage > 0)
        triggerEntityHitPose(*entity);
    if (entity->character.state == STATE_ALIVE)
    {
        const MapEffectTriggerResult hazardResult =
            handleStartingTurnMapEffects(*entity);
        if (hazardResult.targetDefeated ||
            entity->character.state != STATE_ALIVE)
        {
            result.actionPrevented = true;
        }
    }
    combat.turnStartActionPrevented = result.actionPrevented || dominated;
    if (dominated) setGameMessage("Aboleth domination controls your turn!");
    beginTurnStartConditionMessages(entity, result);
    if (result.petrificationRecovered)
        setGameMessage(result.actionPrevented
            ? "Stone cracks; you recover after this turn."
            : "Stone crumbles; you can move again.");
    if (sickenedByStench &&
        combat.turnStartConditionPhase == TURN_START_CONDITION_NONE)
        setGameMessage("Ghast stench sickens you (-2).");
    else if (resistedStench &&
        combat.turnStartConditionPhase == TURN_START_CONDITION_NONE)
        setGameMessage("You resist the Ghast's stench.");
    if (confusedByGibbering)
        setGameMessage("Gibbering confuses you!");
    else if (frightenedByHorror)
        setGameMessage("Eldritch terror frightens you!");
}

void announceTurn(Entity* entity)
{
    combat.buletteLeapActive = false;
    combat.buletteLeapStage = 0;
    combat.buletteLeapTarget = nullptr;
    combat.manticoreVolleyActive = false;
    combat.manticoreVolleyCount = 0;
    combat.manticoreExhaustedPending = false;
    combat.manticoreVolleyIndex = 0;
    combat.manticoreVolleyTarget = nullptr;
    entity->turn.movementRemaining =
        (hasCondition(entity->character, CONDITION_ABERRATION_GRABBED) ||
         hasCondition(entity->character, CONDITION_GRAPPLED) ||
         hasCondition(entity->character, CONDITION_WEBBED))
            ? 0
            : getEffectiveSpeed(entity->character);
    entity->turn.bonusAttacksRemaining =
        getActiveConditionModifiers(entity->character).bonusAttacks;

    entity->turn.standardActionUsed = false;
    entity->turn.monsterState = MONSTER_START;
    clearMonsterThinkingResolved(entity->turn);
    clearMonsterSkirmishAttacked(entity->turn);
    Serial.println(entity->character.speed);
}

void formatCombatTurnMessage(const Entity& entity,
                             char* buffer, size_t bufferSize)
{
    if (buffer == nullptr || bufferSize == 0)
        return;
    snprintf(buffer, bufferSize, "%s's turn.", getEntityName(&entity));
}

void formatConditionDamageMessage(const Entity& entity,
                                  const ConditionTurnResult& result,
                                  bool defeated,
                                  char* buffer, size_t bufferSize)
{
    if (buffer == nullptr || bufferSize == 0)
        return;

    const char* name = getEntityName(&entity);
    if (result.poisonDamage > 0 && result.poisonDamage == result.damage)
    {
        snprintf(buffer, bufferSize,
                 defeated
                     ? "%s takes %d poison damage and dies!"
                     : "%s takes %d poison damage.",
                 name, result.poisonDamage);
        return;
    }

    if (result.poisonDamage > 0)
    {
        snprintf(buffer, bufferSize,
                 defeated
                     ? "%s takes %d poison damage (%d total) and dies!"
                     : "%s takes %d poison damage (%d total).",
                 name, result.poisonDamage, result.damage);
        return;
    }

    snprintf(buffer, bufferSize,
             defeated ? "%s takes %d damage and dies!"
                      : "%s takes %d damage.",
             name, result.damage);
}

void runMonsterTurn(Entity* monster)
{
    if (monster->monsterID == MONSTER_HYDRA &&
        hydraLivingHeads(*monster) == 0) {
        monster->turn.standardActionUsed = true;
        nextTurn();
        return;
    }
    switch (monster->turn.monsterState)
    {
        case MONSTER_START:

            if (!isMonsterThinkingResolved(monster->turn))
            {
                markMonsterThinkingResolved(monster->turn);
                // Cosmetic hashing never consumes the authoritative gameplay
                // RNG stream used by attacks, loot, or AI decisions.
                const uint32_t cosmeticValue = getMonsterPresentationValue(
                    static_cast<uint8_t>(monster->monsterID),
                    monster->x, monster->y,
                    combat.combatRound, combat.currentTurnIndex);
                if (shouldMonsterThink(
                        monster->character.abilities.intelligence,
                        static_cast<uint8_t>(cosmeticValue % 100)))
                {
                    char message[64];
                    snprintf(message, sizeof(message), "%s is thinking...",
                             getEntityName(monster));
                    setGameMessage(message);
                    monster->turn.monsterState = MONSTER_THINKING;
                    combat.nextMonsterStep = millis() +
                        getMonsterThinkingDuration(
                            static_cast<uint16_t>(cosmeticValue >> 8));
                    needsRedraw = true;
                    break;
                }
            }

            if (!shouldMonsterRunCombatAI(*monster))
            {
                Entity* player = getPlayerCombatant();

                if (player == nullptr ||
                    !tryMonsterDetectPlayer(*monster, *player))
                {
                    // A room roster is intentionally broad, but a creature
                    // that fails its first detection chance never becomes an
                    // active encounter participant. Remove that provisional
                    // entry instead of leaving a living, untargetable enemy
                    // in initiative indefinitely.
                    if (removeCombatantFromInitiative(*monster))
                    {
                        if (!hasLivingCombatMonster())
                        {
                            combat.completionPending = true;
                            combat.victoryPending = true;
                        }
                        nextTurn();
                        return;
                    }

                    break;
                }

                char message[64];
                snprintf(message, sizeof(message), "%s notices you!",
                         getEntityName(monster));
                setGameMessage(message);
                needsRedraw = true;
            }

            if (hasUndeadFearAura(monster->monsterID) &&
                monster->awareOfPlayer) {
                uint8_t count = 0;
                Entity* entities = getActiveMapEntities(count);
                bool frightened = false;
                bool resisted = false;
                for (uint8_t i = 0; entities != nullptr && i < count; ++i)
                    if (entities[i].type == ENTITY_PLAYER &&
                        !hasUndeadSourceSave(entities[i].character,
                            CONDITION_DESPAIR_RESOLVED,
                            static_cast<uint8_t>(monster - entities))) {
                        const UndeadEffectResult effect =
                            resolveMummyDespair(*monster, entities[i],
                            static_cast<uint8_t>(monster - entities),
                            rollDie(20));
                        frightened |= effect == UNDEAD_EFFECT_APPLIED;
                        resisted |= effect == UNDEAD_EFFECT_RESISTED;
                    }
                if (frightened) setGameMessage(
                    "An undead fear aura frightens the living!");
                else if (resisted) setGameMessage(
                    "You resist the undead fear aura.");
            }
            if (monster->monsterID == MONSTER_TARRASQUE &&
                monster->awareOfPlayer) {
                uint8_t count = 0;
                Entity* entities = getActiveMapEntities(count);
                bool frightened = false;
                for (uint8_t i = 0; entities != nullptr && i < count; ++i)
                    if (entities[i].type == ENTITY_PLAYER)
                        frightened |= resolveTarrasquePresence(*monster,
                            entities[i], static_cast<uint8_t>(monster - entities),
                            rollDie(20));
                if (frightened)
                    setGameMessage("Tarrasque uses Frightful Presence!");
            }
            monster->turn.monsterState = MONSTER_MOVE;
            break;

        case MONSTER_MOVE:
        {
            const int oldX = monster->x, oldY = monster->y;
            const bool wasProne = hasCondition(monster->character, CONDITION_PRONE);
            performMovementPhase(monster);
            if (monster->x != oldX || monster->y != oldY ||
                (wasProne && !hasCondition(monster->character, CONDITION_PRONE)))
                combat.enemyTurnWatchdog.noteProgress(millis());

            if (monster->turn.movementRemaining == 0 ||
                isMonsterReadyForAction(monster))
            {
                if (monster->turn.standardActionUsed &&
                    !combat.buletteLeapActive)
                {
                    monster->turn.movementRemaining = 0;
                    monster->turn.monsterState = MONSTER_END;
                }
                else
                {
                    monster->turn.monsterState = MONSTER_ACTION;
                }
            }

            break;
        }

        case MONSTER_ACTION:

            if ((monster->monsterID == MONSTER_MANTICORE ||
                 monster->monsterID == MONSTER_TARRASQUE) &&
                combat.manticoreVolleyActive) {
                if (combat.manticoreExhaustedPending) {
                    if (millis()-combat.manticoreVolleyStepAt < 600) break;
                    setGameMessage(
                        "The Manticore has exhausted its tail spikes!");
                    combat.manticoreExhaustedPending=false;
                    combat.manticoreVolleyActive=false;
                    monster->turn.monsterState=MONSTER_END;
                    break;
                }
                if (millis()-combat.manticoreVolleyStepAt <
                    (combat.manticoreVolleyIndex == 0 ? 350u : 240u)) break;
                Entity* selected = nullptr;
                uint8_t entityCount = 0;
                Entity* entities = getActiveMapEntities(entityCount);
                uint8_t eligible = 0;
                for (uint8_t i=0; entities != nullptr && i<entityCount; ++i)
                    if (canManticoreSpikeTarget(*monster,entities[i]))
                        ++eligible;
                if (eligible > 0) {
                    uint8_t wanted = combat.manticoreVolleyIndex % eligible;
                    for (uint8_t i=0; i<entityCount; ++i)
                        if (canManticoreSpikeTarget(*monster,entities[i]) &&
                            wanted-- == 0) { selected=&entities[i]; break; }
                }
                if (selected != nullptr) {
                    const ManticoreSpikeResult spike = resolveManticoreSpike(
                        *monster,*selected,rollDie(20),rollDie(20),
                        monster->monsterID == MONSTER_TARRASQUE
                            ? rollDice(2,10) : rollDice(1,6));
                    char message[64];
                    const char* name = monster->monsterID == MONSTER_TARRASQUE
                        ? "Tarrasque spine" : "Manticore spike";
                    if (spike.hit)
                        snprintf(message,sizeof(message),
                            "%s %u hits for %d%s",name,
                            static_cast<unsigned>(
                                combat.manticoreVolleyIndex+1),spike.damage,
                            spike.critical ? " (critical)!" : "!");
                    else
                        snprintf(message,sizeof(message),
                            "%s %u misses!",name,
                            static_cast<unsigned>(
                                combat.manticoreVolleyIndex+1));
                    setGameMessage(message);
                    if (spike.hit)
                        playAbilityImpactFlash(IMPACT_DAMAGE,
                            DAMAGE_PIERCING,selected->x,selected->y);
                    combat.enemyTurnWatchdog.noteProgress(millis());
                }
                ++combat.manticoreVolleyIndex;
                combat.manticoreVolleyStepAt=millis();
                if (combat.manticoreVolleyIndex >=
                    combat.manticoreVolleyCount || selected == nullptr) {
                    if (manticoreSpikesRemaining(*monster)==0)
                        combat.manticoreExhaustedPending=true;
                    else {
                        combat.manticoreVolleyActive=false;
                        monster->turn.monsterState=MONSTER_END;
                    }
                }
                break;
            }

            if (monster->monsterID == MONSTER_BULETTE &&
                combat.buletteLeapActive) {
                if (combat.buletteLeapStage == 1) {
                    if (millis() - combat.buletteLeapStartedAt < 360) break;
                    setGameMessage("Bulette lands with a tremendous impact!");
                    combat.buletteLeapStage = 2;
                    combat.buletteLeapStartedAt = millis();
                    break;
                }
                if (combat.buletteLeapStage == 2) {
                    if (millis() - combat.buletteLeapStartedAt < 350) break;
                    combat.buletteLeapStage = 3;
                    Entity* target = combat.buletteLeapTarget;
                    if (target != nullptr &&
                        canMonsterReachTarget(*monster, *target))
                        beginMonsterAttack(monster, target,
                            COMBAT_ATTACK_MELEE);
                    if (isMonsterAttackResolving()) {
                        monster->turn.monsterState = MONSTER_ATTACK;
                        break;
                    }
                    combat.buletteLeapActive = false;
                    combat.buletteLeapTarget = nullptr;
                    monster->turn.monsterState = MONSTER_END;
                    break;
                }
            }

            #ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if (pfme::runtime::nativeRoomsActive())
                pfme::runtime::recordNativeCombatEvent("ai_attempt",monster,"run monster script");
            #endif
            runMonsterScript(monster);
            #ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if (pfme::runtime::nativeRoomsActive())
                pfme::runtime::recordNativeCombatEvent("ai_result",monster,
                    isMonsterAttackResolving()?"attack started":
                    combat.abilityResolutionPending?"ability started":
                    monster->turn.standardActionUsed?"action spent":"no valid action");
            #endif

            if (isMonsterAttackResolving())
            {
                monster->turn.monsterState = MONSTER_ATTACK;
            }
            else if (combat.manticoreVolleyActive)
            {
                // The volley stages its six attacks through this action state.
            }
            else if (combat.abilityResolutionPending)
            {
                // The shared ability result remains visible before the turn
                // engine advances from this caster.
                monster->turn.monsterState = MONSTER_END;
            }
            else
            {
                // A ranged monster may finish its movement without a clear
                // shot, and any monster can be trapped with no legal move.
                // Consume the action and advance immediately rather than
                // leaving combat waiting on a monster with nothing to do.
                monster->turn.standardActionUsed = true;
                monster->turn.movementRemaining = 0;
                nextTurn();
            }
            break;

        case MONSTER_ATTACK:

            if (!isMonsterAttackResolving())
            {
                if (monster->monsterID == MONSTER_MEDIUM_SPIDER &&
                    isMonsterSkirmishRetreating(monster->turn) &&
                    monster->turn.movementRemaining > 0)
                {
                    monster->turn.monsterState = MONSTER_MOVE;
                }
                else
                {
                    monster->turn.monsterState = MONSTER_END;
                }
            }

            break;

        case MONSTER_END:

            nextTurn();
            break;

        case MONSTER_THINKING:

            monster->turn.monsterState = MONSTER_START;
            runMonsterTurn(monster);
            break;
    }
}

void runPlayerTurn(Entity* player)
{
     // Nothing else.
    // Wait for button input.
}

void checkEndPlayerTurn()
{
    Entity* player = getCurrentCombatant();

    if (player == nullptr)
        return;

    if (player->type != ENTITY_PLAYER)
        return;

    if (player->turn.moveActionUsed &&
        player->turn.standardActionUsed)
    {
        endPlayerTurn();
    }
}


void nextTurn()
{
    Serial.println("NEXT TURN");

    if (completeCombatIfThreatResolved())
        return;

    const bool currentWasRemoved = combat.currentTurnRemoved;
    Entity* previous = currentWasRemoved ? nullptr : getCurrentCombatant();
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive())
        pfme::runtime::recordNativeCombatEvent("turn_complete",previous,"next initiative actor");
#endif
    if (previous != nullptr)
    {
        if (previous->type == ENTITY_MONSTER)
            advanceMonsterWebCooldown(previous->turn);
        markEntityFootprintDirty(*previous);
    }

    bool useCurrentIndex = currentWasRemoved;
    combat.currentTurnRemoved = false;

    for (uint8_t attempts = 0; attempts < combat.combatantCount; attempts++)
    {
        if (!useCurrentIndex)
            combat.currentTurnIndex++;
        useCurrentIndex = false;

        if (combat.currentTurnIndex >= combat.combatantCount)
        {
            combat.combatRound++;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
            if(pfme::runtime::nativeRoomsActive())pfme::runtime::tickNativeCombatRooms();
            else
#endif
            {
                tickMapEffects();
                updateElementalTrapCharges();
                checkReinforcementAwareness();
            }
            combat.currentTurnIndex = 0;
        }

        Entity* next = combat.initiativeOrder[combat.currentTurnIndex];

        if (next != nullptr && next->active &&
            next->character.state == STATE_ALIVE &&
            reinforcementMayAct(*next, combat.combatRound))
        {
            break;
        }
    }

    combat.nextMonsterStep = millis();

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive())pfme::runtime::prepareNativeCombatant(getCurrentCombatant());
#endif
    Entity* current = getCurrentCombatant();
    if (current != nullptr)
        markEntityFootprintDirty(*current);
    resetActions(current);
}

void endPlayerTurn()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && !isPlayerTurn())return;
#endif
    if (isMultiplayerCombatActive())
    {
        if (requestMultiplayerCombatEndTurn())
            combat.waitingForPlayer = false;
        return;
    }
    combat.waitingForPlayer = false;
    playSound(SoundEffect::DEFEND);

    nextTurn();
}

static bool skipTurnForCondition(Entity* entity)
{
    if (entity == nullptr ||
        (!combat.turnStartActionPrevented &&
         canCharacterAct(entity->character)))
    {
        return false;
    }

    if (entity->turn.turnActive)
    {
        entity->turn.turnActive = false;
        entity->turn.movementRemaining = 0;
        entity->turn.moveActionUsed = true;
        entity->turn.standardActionUsed = true;
        combat.waitingForPlayer = false;

        char message[64];
        snprintf(message, sizeof(message), "%s cannot act.",
                 getEntityName(entity));
        setGameMessage(message);
        combat.nextMonsterStep = millis() + COMBAT_MESSAGE_PAUSE_MS;
        needsRedraw = true;
    }

    return true;
}

bool checkEnemyTurnWatchdog()
{
    if (!combat.active || combat.phase != COMBAT_TURN) return false;
    Entity* watched = getCurrentCombatant();
    if (watched == nullptr || watched->type != ENTITY_MONSTER) return false;
    if (combat.enemyTurnWatchdogActor != watched)
    {
        combat.enemyTurnWatchdogActor = watched;
        combat.enemyTurnWatchdog.reset(millis());
    }
    const uint8_t pendingKind = isMonsterAttackResolving() ? 1 :
        combat.abilityResolutionPending ? 2 :
        combat.turnStartConditionPhase != TURN_START_CONDITION_NONE ? 3 : 0;
    const uint8_t pendingPhase = pendingKind == 1
        ? static_cast<uint8_t>(combat.monsterAttackPhase)
        : pendingKind == 3
            ? static_cast<uint8_t>(combat.turnStartConditionPhase) : 0;
    const uint32_t now = millis();
    if (!combat.enemyTurnWatchdog.expired(now, pendingKind, pendingPhase))
        return false;
    std::fprintf(stderr,
        "enemy_turn_timeout name=%s monster_id=%u ai_state=%u aware=%u "
        "reason=%s pending=%u phase=%u round=%u\n",
        getEntityName(watched), static_cast<unsigned>(watched->monsterID),
        static_cast<unsigned>(watched->turn.monsterState),
        watched->awareOfPlayer ? 1u : 0u,
        combat.enemyTurnWatchdog.hardLimitReached(now) ? "hard_limit" :
            pendingKind ? "animation_stall" : "inactivity",
        static_cast<unsigned>(pendingKind), static_cast<unsigned>(pendingPhase),
        static_cast<unsigned>(combat.combatRound));
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive())
        pfme::runtime::recordNativeCombatEvent("watchdog",watched,
            combat.enemyTurnWatchdog.hardLimitReached(now)?"hard limit":
            pendingKind?"animation stalled":"inactivity");
#endif
    combat.monsterAttackPhase = MONSTER_ATTACK_NONE;
    combat.attackingMonster = nullptr;
    combat.monsterAttackTarget = nullptr;
    combat.abilityResolutionPending = false;
    combat.abilityCaster = nullptr;
    combat.abilityEndedCombat = false;
    combat.turnStartConditionPhase = TURN_START_CONDITION_NONE;
    watched->turn.moveActionUsed = true;
    watched->turn.standardActionUsed = true;
    watched->turn.movementRemaining = 0;
    watched->turn.turnActive = false;
    nextTurn();
    return true;
}

void updateCombat()
{
    if (isMultiplayerCombatActive())
        return;
    if (checkEnemyTurnWatchdog()) return;
    pruneAbolethIllusions();

    if (combat.phase != COMBAT_END &&
        !combat.abilityResolutionPending &&
        !combat.attackResolutionPending &&
        !isMonsterAttackResolving() &&
        combat.turnStartConditionPhase == TURN_START_CONDITION_NONE)
    {
        completeCombatIfThreatResolved();
    }

    switch (combat.phase)
    {
        case COMBAT_NONE:
            break;

        case COMBAT_INITIATIVE:

            if (!combat.initiativeMessageShown &&
                millis() - combat.phaseStartTime >= 2000)
            {
                setGameMessage("Roll for Initiative!");

                combat.initiativeMessageShown = true;

                playSound(SoundEffect::MENU_SELECT);

                combat.phase = COMBAT_TURN;

                resetActions(getCurrentCombatant());
            }

            break;

       case COMBAT_TURN:
       {
           if (combat.endPlayerTurnAfterMessage)
           {
               if (isGameMessageComplete())
               {
                   combat.endPlayerTurnAfterMessage = false;
                   checkEndPlayerTurn();
               }

               break;
           }

           if (combat.abilityResolutionPending)
           {
               if (millis() - combat.abilityResultTime >=
                       COMBAT_MESSAGE_PAUSE_MS &&
                   isGameMessageComplete())
               {
                   Entity* caster = combat.abilityCaster;
                   // Area and directional abilities may defeat several
                   // combatants at once. Recheck authoritative combat state
                   // when their result pause completes so any spell path
                   // that omitted the presentation hint still ends combat.
                   bool endedCombat = combat.abilityEndedCombat ||
                                      isCombatThreatResolved();
                   const bool wasOpeningAbility =
                       combat.openingAbilityInProgress;

                   combat.abilityResolutionPending = false;
                   combat.abilityCaster = nullptr;
                   combat.abilityEndedCombat = false;
                   combat.openingAbilityInProgress = false;

                   if (wasOpeningAbility)
                   {
                       combat.openingAbilityPlayerID =
                           caster != nullptr && caster->type == ENTITY_PLAYER
                               ? caster->ownerPlayerID : INVALID_PLAYER_ID;
                       beginInitiativeAfterOpeningAttack();
                       if (getLivingEnemyCombatantCount() == 0)
                       {
                           endCombat();
                           resetAwarenessTimer();
                       }
                   }
                   else if (endedCombat)
                   {
                       combat.waitingForPlayer = false;
                       combat.phase = COMBAT_END;
                   }
                   else if (caster != nullptr &&
                            caster->type == ENTITY_PLAYER)
                   {
                       combat.waitingForPlayer = true;
                       checkEndPlayerTurn();
                   }
                   else
                   {
                       nextTurn();
                   }
               }

               break;
           }

           if (combat.attackResolutionPending)
           {
               if (millis() - combat.attackResultTime >=
                       COMBAT_MESSAGE_PAUSE_MS &&
                   isGameMessageComplete())
               {
                   Entity* target = combat.pendingAttackTarget;

                   if (combat.attackDamagePending && target != nullptr &&
                       target->active &&
                       target->character.state == STATE_ALIVE)
                   {
                        if (combat.pendingHydraHead >= 0 &&
                            combat.cauterizeHydraStump) {
                            const bool cauterized = cauterizeHydraStump(
                                *target,
                                static_cast<uint8_t>(combat.pendingHydraHead),
                                DAMAGE_FIRE, combat.pendingDamage);
                            if (cauterized && hydraDefeatedByHeads(*target)) {
                                target->character.health.currentHP = 0;
                                finalizeDefeat(*target);
                            }
                            setGameMessage(cauterized
                                ? "Hydra stump cauterized!"
                                : "The fire fails to cauterize the stump.");
                            if (cauterized)
                                playAbilityProjectile(ANIM_HYDRA_CAUTERIZE,
                                    DAMAGE_FIRE,target->x,target->y,
                                    target->x,target->y);
                            markEntityFootprintDirty(*target);
                            combat.attackDamagePending = false;
                            combat.attackResultTime = millis();
                            requestCombatTileRedraw();
                            break;
                        }
                        if (combat.pendingHydraHead >= 0) {
                            const HydraHeadHit head = damageHydraHead(*target,
                                static_cast<uint8_t>(combat.pendingHydraHead),
                                combat.pendingDamage);
                            char headMessage[80];
                            if (head.severed)
                                snprintf(headMessage, sizeof(headMessage),
                                    "You sever a Hydra head! %u heads remain.",
                                    static_cast<unsigned>(head.livingHeads));
                            else
                                snprintf(headMessage, sizeof(headMessage),
                                    "Hydra head takes %d damage.",
                                    combat.pendingDamage);
                            setGameMessage(headMessage);
                            if (head.severed)
                                playAbilityProjectile(ANIM_HYDRA_SEVER,
                                    DAMAGE_NONE,target->x,target->y,
                                    target->x,target->y);
                            triggerEntityHitPose(*target);
                            markEntityFootprintDirty(*target);
                            combat.attackDamagePending = false;
                            combat.attackResultTime = millis();
                            requestCombatTileRedraw();
                            break;
                        }
                        if (combat.pendingEnergy.damage[0] > 0) {
                            const int stump = firstHydraStump(*target);
                            if (stump >= 0 && cauterizeHydraStump(*target,
                                    static_cast<uint8_t>(stump),DAMAGE_FIRE,
                                    combat.pendingEnergy.damage[0])) {
                                combat.pendingHydraCauterized = true;
                                playAbilityProjectile(ANIM_HYDRA_CAUTERIZE,
                                    DAMAGE_FIRE,target->x,target->y,
                                    target->x,target->y);
                                if (hydraDefeatedByHeads(*target))
                                    target->character.health.currentHP = 0;
                            }
                        }
                        damageCharacter(
                            target->character, combat.pendingDamage);
                        if (combat.pendingDamage > 0) {
                            triggerEntityHitPose(*target);
                            playWeaponEnergyVisual(combat.pendingEnergy, target->x, target->y);
                        }

                       char message[128];

                       if (target->character.health.currentHP <= 0)
                       {
                            DefeatResult defeatResult =
                                finalizeDefeat(*target);

                           if (combat.pendingPowerAttack)
                           {
                               snprintf(message, sizeof(message),
                                        "%s takes %d damage (Power Attack +%d) and dies!",
                                        getEntityName(target), combat.pendingDamage,
                                        combat.pendingPowerAttackDamage);
                           }
                           else if (combat.pendingSneakAttack)
                           {
                               snprintf(message, sizeof(message),
                                        "%s takes %d damage (Sneak Attack +%d) and dies!",
                                        getEntityName(target), combat.pendingDamage,
                                        combat.pendingSneakAttackDamage);
                           }
                            else
                            {
                                snprintf(message, sizeof(message),
                                         "%s takes %d damage and dies!",
                                         getEntityName(target),
                                         combat.pendingDamage);
                            }

                            appendLevelUpFeedback(
                                message, sizeof(message), defeatResult);
                       }
                       else
                       {
                           if (combat.pendingPowerAttack)
                           {
                               snprintf(message, sizeof(message),
                                        "%s takes %d damage (Power Attack +%d)!",
                                        getEntityName(target), combat.pendingDamage,
                                        combat.pendingPowerAttackDamage);
                           }
                           else if (combat.pendingSneakAttack)
                           {
                               snprintf(message, sizeof(message),
                                        "%s takes %d damage (Sneak Attack +%d)!",
                                        getEntityName(target), combat.pendingDamage,
                                        combat.pendingSneakAttackDamage);
                           }
                           else
                           {
                               snprintf(message, sizeof(message),
                                        "%s takes %d damage!",
                                        getEntityName(target), combat.pendingDamage);
                           }
                       }

                       char energyText[64];
                       formatWeaponEnergySummary(combat.pendingEnergy, energyText, sizeof(energyText));
                       const size_t used = strlen(message);
                       if (used < sizeof(message) - 1)
                           snprintf(message + used, sizeof(message) - used, "%s", energyText);
                       if (combat.pendingHydraCauterized) {
                           const size_t at = strlen(message);
                           if (at < sizeof(message) - 1)
                               snprintf(message + at, sizeof(message) - at,
                                   " Stump cauterized!");
                       }
                       char uniqueText[64];
                       formatUniqueWeaponHit(combat.pendingUnique,
                           uniqueText, sizeof(uniqueText));
                       const size_t afterEnergy = strlen(message);
                       if (afterEnergy < sizeof(message) - 1)
                           snprintf(message + afterEnergy, sizeof(message) - afterEnergy,
                               "%s", uniqueText);
                       if (target->monsterID == MONSTER_WRAITH) {
                           const char* note = combat.pendingDamage == 0
                               ? " Attack passes through!"
                               : " Incorporeal defense applied.";
                           const size_t used = strlen(message);
                           if (used < sizeof(message) - 1)
                               snprintf(message + used, sizeof(message) - used,
                                   "%s", note);
                       }
                        if (target->monsterID == MONSTER_VAMPIRE ||
                            target->monsterID == MONSTER_DEATH_KNIGHT ||
                            target->monsterID == MONSTER_LICH ||
                            target->monsterID == MONSTER_ANCIENT_LICH) {
                            Entity* attacker = getPlayerCombatant();
                            if (attacker == nullptr) attacker = getActiveMapPlayer();
                            const EquipmentSlot weaponSlot =
                                combat.attackType == COMBAT_ATTACK_RANGED
                                    ? SLOT_RANGED_WEAPON : SLOT_MELEE_WEAPON;
                            if (attacker != nullptr &&
                                attacker->character.equipment.equipped[
                                    weaponSlot].enhancementBonus == 0) {
                                const size_t used = strlen(message);
                                if (used < sizeof(message) - 1)
                                    snprintf(message + used,
                                        sizeof(message) - used,
                                        " Undead damage reduction applies.");
                            }
                        }
                       setGameMessage(message);

                       combat.attackDamagePending = false;
                       combat.attackResultTime = millis();

                       // Large creatures need every occupied tile redrawn
                       // when their health/death state changes.
                       markEntityFootprintDirty(*target);
                       requestCombatTileRedraw();

                       break;
                   }

                   finishPlayerAttack();
               }

               break;
           }

           if (isMonsterAttackResolving())
           {
               updateMonsterAttack();
               break;
           }

           if (updateTurnStartConditionMessages(combat.turnStartEntity))
               break;

           Entity* current = getCurrentCombatant();

           if (current == nullptr)
               break;

           if (skipTurnForCondition(current))
           {
               if (!current->turn.turnActive &&
                   millis() >= combat.nextMonsterStep &&
                   isGameMessageComplete())
               {
                   nextTurn();
               }

               break;
           }

           if (current->type == ENTITY_PLAYER)
           {
               if (combat.waitingForPlayer)
               {
                   runPlayerTurn(current);
               }
           }
           else
           {
               if (millis() >= combat.nextMonsterStep)
               {
                   combat.nextMonsterStep =
                       millis() + MONSTER_STEP_PRESENTATION_MS;

                   runMonsterTurn(current);
               }
           }

           break;
       }

        case COMBAT_END:
            endCombat();
            break;
    }
}

void endCombat()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive())
        pfme::runtime::recordNativeCombatEvent("encounter_end",nullptr,"combat complete");
#endif
    clearCombatMapEffects();
    clearCombatFlatFootedConditions();
    uint8_t activeCount = 0;
    Entity* active = getActiveMapEntities(activeCount);
    for (uint8_t i = 0; active != nullptr && i < activeCount; ++i) {
        if (isAbolethImage(active[i])) {
            markEntityFootprintDirty(active[i]);
            removeEntity(active[i]);
            continue;
        }
        clearCombatCorrosion(active[i].character);
        removeCondition(active[i].character,
            CONDITION_ELDRITCH_TERROR_RESOLVED);
        removeCondition(active[i].character,
            CONDITION_VAMPIRE_HEAL_SUPPRESSED);
        removeCondition(active[i].character,
            CONDITION_ABOLETH_DOMINATED);
        removeCondition(active[i].character,
            CONDITION_ABOLETH_DOMINATION_IMMUNE);
        removeCondition(active[i].character,
            CONDITION_ABOLETH_DOMINATION_COOLDOWN);
        removeCondition(active[i].character,
            CONDITION_ABOLETH_ILLUSIONS_USED);
        removeCondition(active[i].character, CONDITION_ABERRATION_GRABBED);
        removeCondition(active[i].character, CONDITION_GIBBERING_RESOLVED);
        removeCondition(active[i].character, CONDITION_MOUTHER_GROUND_USED);
        removeCondition(active[i].character,
            CONDITION_BEHOLDER_ANTIMAGIC_FACING);
    }
    backgroundNeedsRedraw = true;

    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        Entity* combatant = combat.initiativeOrder[i];

        if (combatant != nullptr)
            combatant->turn = TurnState{};
    }

    uint8_t playerCount = getParticipatingPlayerCount();
    uint32_t experiencePerCharacter = combat.experienceGained;
    bool victory = combat.victoryPending || areAllCombatMonstersDefeated();

    if (gameState == GAME_DUNGEON
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
        && !combat.adminRemovedFinalHostile
#endif
        )
        updateCurrentDungeonRoomCompletion(dungeon);

    if (experiencePerCharacter > 0)
    {
        char message[64];

        if (victory && playerCount == 1)
        {
            snprintf(message, sizeof(message),
                     "Victory! You gain %lu XP.",
                     static_cast<unsigned long>(experiencePerCharacter));
        }
        else if (victory)
        {
            snprintf(message, sizeof(message),
                     "Victory! Party gains %lu XP each.",
                     static_cast<unsigned long>(experiencePerCharacter));
        }
        else if (playerCount == 1)
        {
            snprintf(message, sizeof(message),
                     "You gained %lu XP.",
                     static_cast<unsigned long>(experiencePerCharacter));
        }
        else
        {
            snprintf(message, sizeof(message),
                     "Party gained %lu XP each.",
                     static_cast<unsigned long>(experiencePerCharacter));
        }

        setGameMessage(message);
    }

    combat = Combat{};
    backgroundNeedsRedraw = true;
    redrawType = REDRAW_FULL;
    needsRedraw = true;
}

bool finishCombatIfNoHostiles()
{
    if (!combat.active || combat.phase == COMBAT_INITIATIVE ||
        combat.attackResolutionPending || combat.abilityResolutionPending ||
        isMonsterAttackResolving() ||
        combat.turnStartConditionPhase != TURN_START_CONDITION_NONE ||
        hasLivingCombatMonster()) return false;
    if (!completeCombatIfThreatResolved()) return false;
    endCombat();
    return true;
}

bool isCombatActive()
{
    return combat.active;
}

void beginPlayerAttack(CombatAttackType attackType)
{
    Entity* player = getCurrentCombatant();

    if (player == nullptr ||
        player->type != ENTITY_PLAYER ||
        !combat.waitingForPlayer ||
        player->turn.standardActionUsed ||
        !canCharacterAct(player->character))
    {
        return;
    }

    const Weapon* weapon =
        (attackType == COMBAT_ATTACK_MELEE)
            ? getEquippedMeleeWeapon(player->character)
            : getEquippedRangedWeapon(player->character);

    if (weapon == nullptr)
    {
        setGameMessage("No weapon equipped.");
        return;
    }

    if (attackType == COMBAT_ATTACK_RANGED && !canSee(*player))
    {
        setGameMessage("You cannot see a ranged target.");
        return;
    }

    combat.attackType = attackType;
    combat.severHydraHead = false;
    combat.cauterizeHydraStump = false;
    combat.attackResolutionPending = false;

    if (attackType == COMBAT_ATTACK_RANGED)
    {
        combat.selectedTargetIndex = -1;
        rotateAttackTarget(true);
        setGameMessage("Choose target: A attack B back");
    }
    else
    {
        setGameMessage("Choose direction: A attack B back");
    }

    markAttackCursorDirty();
    requestCombatTileRedraw();
}

void beginPlayerSeverHydraHead()
{
    Entity* player = getCurrentCombatant();
    if (player == nullptr || player->type != ENTITY_PLAYER) return;
    const Weapon* weapon = getEquippedMeleeWeapon(player->character);
    if (weapon == nullptr || weapon->damageType != DAMAGE_SLASHING) {
        setGameMessage("A slashing weapon is required.");
        return;
    }
    beginPlayerAttack(COMBAT_ATTACK_MELEE);
    if (combat.attackType == COMBAT_ATTACK_MELEE) {
        combat.severHydraHead = true;
        setGameMessage("Sever Head: choose Hydra direction.");
    }
}

void beginPlayerCauterizeHydraStump()
{
    Entity* player = getCurrentCombatant();
    if (player == nullptr || player->type != ENTITY_PLAYER) return;
    const ItemInstance& item = player->character.equipment.equipped[
        SLOT_MELEE_WEAPON];
    if (!hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING) &&
        !hasWeaponProperty(item, WEAPON_PROPERTY_FLAMING_BURST)) {
        setGameMessage("A flaming weapon is required.");
        return;
    }
    beginPlayerAttack(COMBAT_ATTACK_MELEE);
    if (combat.attackType == COMBAT_ATTACK_MELEE) {
        combat.cauterizeHydraStump = true;
        setGameMessage("Cauterize Stump: choose Hydra direction.");
    }
}

bool canPlayerAttackOutsideCombat(CombatAttackType attackType)
{
    Entity* player = getActiveMapPlayer();
    if (combat.active || player == nullptr || !canCharacterAct(player->character))
        return false;
    const Weapon* weapon = attackType == COMBAT_ATTACK_MELEE
        ? getEquippedMeleeWeapon(player->character)
        : getEquippedRangedWeapon(player->character);
    if (weapon == nullptr)
        return false;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; entities != nullptr && i < count; i++)
    {
        const bool validGeometry = attackType == COMBAT_ATTACK_MELEE
            ? canCombatMeleeReach(*player, entities[i], 1)
            : isValidRangedTarget(player, &entities[i]);

        if ((isLivingHostileForCombat(entities[i]) ||
             isBertramRiddleman(entities[i])) &&
            entities[i].revealedToPlayer &&
            (areHostile(*player, entities[i]) ||
             isBertramRiddleman(entities[i])) && validGeometry)
        {
            return true;
        }
    }
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount)
    {
        for (const DungeonFurnitureInstance& furniture :
             dungeon.rooms[dungeon.currentRoom].furniture)
        {
            if (furniture.type != FURNITURE_BARREL) continue;
            const bool validGeometry = attackType == COMBAT_ATTACK_MELEE
                ? getCombatDistanceToTile(*player, furniture.x, furniture.y) <= 1 &&
                  hasLineOfSightFromFootprintAt(*player, player->x,
                      player->y, furniture.x, furniture.y)
                : hasLineOfSight(player->x, player->y,
                                 furniture.x, furniture.y, true);
            if (validGeometry) return true;
        }
    }
    return false;
}

void beginOutOfCombatAttack(CombatAttackType attackType)
{
    if (!canPlayerAttackOutsideCombat(attackType))
        return;
    combat.openingAttackTargeting = true;
    combat.attackType = attackType;
    combat.selectedTargetIndex = -1;
    combat.selectedFurnitureX = -1;
    combat.selectedFurnitureY = -1;
    if (attackType == COMBAT_ATTACK_RANGED)
        rotateAttackTarget(true);
    setGameMessage(attackType == COMBAT_ATTACK_MELEE
        ? "Choose direction: A attack B back"
        : "Choose target: A attack B back");
    markAttackCursorDirty();
    requestCombatTileRedraw();
}

bool isPlayerTargetingAttack()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && combat.active && !isPlayerTurn())return false;
#endif
    return combat.attackType != COMBAT_ATTACK_NONE &&
           !combat.attackResolutionPending;
}

bool isPlayerAttackResolving()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && combat.active && !isPlayerTurn())return false;
#endif
    return combat.attackResolutionPending;
}

Entity* getSelectedAttackTarget()
{
    Entity* player = combat.openingAttackTargeting
        ? getActiveMapPlayer()
        : getPlayerCombatant();
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (player == nullptr || entities == nullptr ||
        !isPlayerTargetingAttack())
    return nullptr;

    if (combat.attackType == COMBAT_ATTACK_MELEE)
    {
        int targetX = player->x + directionOffsets[moveDirection].dx;
        int targetY = player->y + directionOffsets[moveDirection].dy;

        if (!isInsideActiveMap(targetX, targetY))
        {
            return nullptr;
        }

        Entity* target = getEntityAt(
            entities,
            entityCount,
            targetX,
            targetY);
        if (target == nullptr)
            for (uint8_t i = 0; i < entityCount; ++i)
                if (isAbolethImage(entities[i]) &&
                    entityOccupiesTile(entities[i],targetX,targetY)) {
                    target=&entities[i]; break;
                }

        return target != nullptr &&
               canCombatMeleeReach(*player, *target, 1) &&
               target->revealedToPlayer &&
               (areHostile(*player, *target) ||
                isBertramRiddleman(*target)) &&
               target->character.state == STATE_ALIVE
                   ? target
                   : nullptr;
    }

    if (combat.selectedTargetIndex < 0 ||
        combat.selectedTargetIndex >= entityCount)
    {
        return nullptr;
    }

    Entity* target = &entities[combat.selectedTargetIndex];

    return target->revealedToPlayer &&
           (areHostile(*player, *target) || isBertramRiddleman(*target)) &&
           isValidRangedTarget(player, target) ? target : nullptr;
}

bool getSelectedAttackFurniture(int& x, int& y)
{
    Entity* player = combat.openingAttackTargeting
        ? getActiveMapPlayer() : getPlayerCombatant();
    if (player == nullptr || !isPlayerTargetingAttack() ||
        gameState != GAME_DUNGEON || dungeon.currentRoom >= dungeon.roomCount)
        return false;

    if (combat.attackType == COMBAT_ATTACK_MELEE)
    {
        x = player->x + directionOffsets[moveDirection].dx;
        y = player->y + directionOffsets[moveDirection].dy;
    }
    else
    {
        x = combat.selectedFurnitureX;
        y = combat.selectedFurnitureY;
    }
    const DungeonFurnitureInstance* furniture = getDungeonFurnitureAt(
        dungeon.rooms[dungeon.currentRoom], x, y);
    return furniture != nullptr && furniture->type == FURNITURE_BARREL &&
           (combat.attackType == COMBAT_ATTACK_MELEE
               ? getCombatDistanceToTile(*player, x, y) <= 1 &&
                 hasLineOfSightFromFootprintAt(*player, player->x,
                                              player->y, x, y)
               : hasLineOfSightFromFootprintAt(*player, player->x,
                                               player->y, x, y));
}

static void markAttackCursorDirty()
{
    if (combat.attackType == COMBAT_ATTACK_MELEE)
    {
        // The melee cursor represents the square the player is facing,
        // including a non-anchor square of a large creature.
        markPlayerFacingCursorDirty();
        return;
    }

    Entity* target = getSelectedAttackTarget();

    if (target != nullptr)
    {
        markEntityFootprintDirty(*target);
    }
    else
    {
        int furnitureX = -1;
        int furnitureY = -1;
        if (getSelectedAttackFurniture(furnitureX, furnitureY))
            markTileDirty(furnitureX, furnitureY);
    }
}

void rotateAttackTarget(bool forward)
{
    if (!isPlayerTargetingAttack())
        return;

    markAttackCursorDirty();

    if (combat.attackType == COMBAT_ATTACK_MELEE)
    {
        previousMoveDirection = moveDirection;

        if (forward)
            rotateDirectionCW();
        else
            rotateDirectionCCW();
    }
    else
    {
        selectNextEntityTarget(
            getPlayerCombatant(), forward, false);
    }

    markAttackCursorDirty();
    requestCombatTileRedraw();
}

void confirmPlayerAttack()
{
    Entity* player = combat.openingAttackTargeting
        ? getActiveMapPlayer()
        : getCurrentCombatant();
    Entity* target = getSelectedAttackTarget();
    int furnitureX = -1;
    int furnitureY = -1;
    const bool furnitureSelected =
        getSelectedAttackFurniture(furnitureX, furnitureY);

    if (player && !target && !furnitureSelected &&
        combat.attackType == COMBAT_ATTACK_RANGED &&
        combat.selectedTargetIndex >= 0) {
        uint8_t count = 0;
        Entity* entities = getActiveMapEntities(count);
        if (entities && combat.selectedTargetIndex < count) {
            Entity& candidate = entities[combat.selectedTargetIndex];
            if (!candidate.active ||
                candidate.character.state != STATE_ALIVE ||
                !candidate.revealedToPlayer ||
                (!areHostile(*player, candidate) &&
                 !isBertramRiddleman(candidate)))
                setGameMessage("No target selected.");
            else if (!hasLineOfSightBetweenFootprintsAt(*player, player->x,
                                                        player->y, candidate) ||
                     getCoverBetween(*player, candidate) == COVER_TOTAL)
                setGameMessage("Line of sight is blocked.");
            else setGameMessage("Target is out of range.");
            needsRedraw = true;
            return;
        }
    }

    if (isMultiplayerCombatActive())
    {
        if (requestMultiplayerCombatAttack(
                combat.attackType == COMBAT_ATTACK_RANGED, target,
                furnitureX, furnitureY, combat.severHydraHead,
                combat.cauterizeHydraStump))
        {
            markAttackCursorDirty();
            combat.attackType = COMBAT_ATTACK_NONE;
            combat.severHydraHead = false;
            combat.cauterizeHydraStump = false;
            combat.selectedTargetIndex = -1;
            combat.waitingForPlayer = false;
            requestCombatTileRedraw();
        }
        return;
    }

    if (player != nullptr && furnitureSelected &&
        canCharacterAct(player->character))
    {
        const EquipmentSlot weaponSlot =
            combat.attackType == COMBAT_ATTACK_MELEE
                ? SLOT_MELEE_WEAPON : SLOT_RANGED_WEAPON;
        const ItemInstance& weaponItem =
            player->character.equipment.equipped[weaponSlot];
        const Weapon* weapon = getWeapon(weaponItem.itemID);
        if (weapon == nullptr)
        {
            cancelPlayerAttack();
            setGameMessage("No weapon equipped.");
            return;
        }
        int damage = rollDice(weapon->damageDice, weapon->damageSides) +
            getEffectiveWeaponDamageBonus(player->character, weaponItem) -
            getEquipmentCorrosionPenalty(player->character, weaponSlot);
        if (combat.attackType == COMBAT_ATTACK_MELEE)
            damage += getAbilityModifier(player->character, ABILITY_STRENGTH);
        if (damage < 1) damage = 1;
        playSound(getAttackSound(player, weapon));
        const DungeonFurnitureDamageResult result =
            damageCurrentDungeonFurniture(
                furnitureX, furnitureY, damage, weapon->damageType);
        setGameMessage(result.destroyed
            ? "The barrel shatters!" : "The barrel splinters.");
        if (result.destroyed) playSound(SoundEffect::ENEMY_DIE);
        combat.attackType = COMBAT_ATTACK_NONE;
        combat.selectedTargetIndex = -1;
        combat.selectedFurnitureX = -1;
        combat.selectedFurnitureY = -1;
        combat.openingAttackTargeting = false;
        markTileDirty(furnitureX, furnitureY);
        requestCombatTileRedraw();
        if (combat.active)
        {
            player->turn.standardActionUsed = true;
            combat.waitingForPlayer = true;
            checkEndPlayerTurn();
        }
        else
        {
            synchronizeCurrentMultiplayerDungeonRoom();
        }
        return;
    }

    if (player == nullptr || target == nullptr ||
        !canCharacterAct(player->character))
    {
        if (player && combat.attackType == COMBAT_ATTACK_MELEE) {
            uint8_t count = 0;
            Entity* entities = getActiveMapEntities(count);
            const int x = player->x + directionOffsets[moveDirection].dx;
            const int y = player->y + directionOffsets[moveDirection].dy;
            Entity* adjacent = entities ? getEntityAt(entities, count, x, y) : nullptr;
            setGameMessage(adjacent &&
                !canCombatMeleeReach(*player, *adjacent, 1)
                ? "Target is beyond your melee reach."
                : "No target selected.");
        } else setGameMessage("No target selected.");
        needsRedraw = true;
        return;
    }

    if (refuseCurrentBertramHostileAction(*target))
    {
        markAttackCursorDirty();
        combat.attackType = COMBAT_ATTACK_NONE;
        combat.iterativeAttackActive = false;
        combat.iterativeAttackIndex = 0;
        combat.iterativeAttackCount = 1;
        combat.openingAttackTargeting = false;
        combat.selectedTargetIndex = -1;
        markPlayerFacingCursorDirty();
        requestCombatTileRedraw();
        return;
    }

    if (combat.openingAttackTargeting)
    {
        const bool targetWasAware = target->awareOfPlayer;
        const bool targetWasAlreadyFlatFooted =
            hasCondition(target->character, CONDITION_FLAT_FOOTED);
        target->awareOfPlayer = true;
        target->revealedToPlayer = true;
        startCombat();
        if (!targetWasAware)
            setInitialUnawareTurn(target->turn, true);
        combat.openingAttackInProgress = true;
        combat.openingAttackWasAmbush = !targetWasAware;
        for (uint8_t i = 0; i < combat.combatantCount; i++)
            if (combat.initiativeOrder[i] == player)
                combat.currentTurnIndex = i;
        combat.phase = COMBAT_TURN;
        combat.waitingForPlayer = true;
        combat.openingAttackTargeting = false;
        if (!targetWasAware)
            addCondition(target->character, CONDITION_FLAT_FOOTED, 1, 1);
        else if (!targetWasAlreadyFlatFooted)
            removeFlatFooted(target);
    }

    const EquipmentSlot equippedWeaponSlot =
        combat.attackType == COMBAT_ATTACK_MELEE
            ? SLOT_MELEE_WEAPON : SLOT_RANGED_WEAPON;
    const ItemInstance& weaponItem =
        player->character.equipment.equipped[equippedWeaponSlot];
    const Weapon* weapon = getWeapon(weaponItem.itemID);

    if (weapon == nullptr)
    {
        cancelPlayerAttack();
        setGameMessage("No weapon equipped.");
        return;
    }

    if (combat.severHydraHead &&
        (target->monsterID != MONSTER_HYDRA ||
         weapon->damageType != DAMAGE_SLASHING ||
         firstLivingHydraHead(*target) < 0)) {
        setGameMessage("No living Hydra head to sever.");
        return;
    }
    if (combat.cauterizeHydraStump &&
        (target->monsterID != MONSTER_HYDRA ||
         firstHydraStump(*target) < 0 ||
         (!hasWeaponProperty(weaponItem, WEAPON_PROPERTY_FLAMING) &&
          !hasWeaponProperty(weaponItem, WEAPON_PROPERTY_FLAMING_BURST)))) {
        setGameMessage("No Hydra stump can be cauterized.");
        return;
    }

    if (isAbolethImage(*target)) {
        const int roll = rollDie(20);
        const int bonus = (combat.attackType == COMBAT_ATTACK_MELEE
            ? getMeleeAttackBonus(player->character)
            : getRangedAttackBonus(player->character)) +
            getElevationAttackModifier(*player, *target);
        const CoverLevel cover = combat.attackType == COMBAT_ATTACK_RANGED
            ? getCoverBetween(*player, *target)
            : static_cast<CoverLevel>(getElevationLedgeCover(*player, *target));
        const bool hit = roll == 20 ||
            (roll != 1 && roll + bonus >= getEntityArmorClass(*target) +
                getCoverArmorClassBonus(cover));
        if (hit) {
            playAbilityImpactFlash(IMPACT_CONDITION,DAMAGE_FORCE,
                target->x,target->y);
            markEntityFootprintDirty(*target);
            removeEntity(*target);
        }
        player->turn.standardActionUsed = true;
        combat.attackType = COMBAT_ATTACK_NONE;
        combat.selectedTargetIndex = -1;
        combat.iterativeAttackActive = false;
        setGameMessage(hit ? "The Aboleth image vanishes!" :
            "The attack misses the Aboleth image.");
        checkEndPlayerTurn();
        needsRedraw=true;
        return;
    }

    if (!combat.iterativeAttackActive)
    {
        const ItemID weaponID = weaponItem.itemID;
        const int bab = getBaseAttackBonus(
            player->character.characterClass, player->character.level);

        combat.iterativeAttackActive = true;
        combat.iterativeAttackIndex = 0;
        const bool fullAttack = !combat.severHydraHead &&
            !combat.cauterizeHydraStump &&
            !combat.openingAttackInProgress &&
            !isNaturalWeaponItem(weaponID) && canMakeFullAttack(*player);
        const uint8_t bonusAttacks = fullAttack
            ? player->turn.bonusAttacksRemaining : 0;
        combat.iterativeAttackCount = fullAttack
            ? getIterativeAttackCount(bab) + bonusAttacks : 1;
        if (fullAttack)
            player->turn.bonusAttacksRemaining = 0;
    }

    playSound(getAttackSound(player, weapon));
    triggerEntityActionPose(*player);

    // Clear the targeting cursor before it stops being a targeting action.
    // For melee this is the exact square chosen by the direction cursor.
    markAttackCursorDirty();

    int rangePenalty = 0;

    if (combat.attackType == COMBAT_ATTACK_RANGED &&
        weapon->rangeIncrement > 0)
    {
        int targetX = target->x;
        int targetY = target->y;

        getVisibleTargetTile(player, target, targetX, targetY);

        int targetDistanceFeet =
            getCombatDistanceToTile(*player, targetX, targetY) * 5;
        int incrementsBeyondFirst =
            (targetDistanceFeet - 1) / weapon->rangeIncrement;

        rangePenalty = -2 * incrementsBeyondFirst;
    }

    int dieRoll = rollDie(20);
    int powerAttackPenalty = 0;

    if (combat.attackType == COMBAT_ATTACK_MELEE &&
        weapon->type == WEAPON_MELEE &&
        player->turn.powerAttackActive)
    {
        powerAttackPenalty = getPowerAttackPenalty(player->character);
    }

    int normalAttackBonus =
        (combat.attackType == COMBAT_ATTACK_MELEE)
            ? getMeleeAttackBonus(player->character)
            : getRangedAttackBonus(player->character);
    const int bab = getBaseAttackBonus(
        player->character.characterClass, player->character.level);
    const int iterativeBAB = getSequenceAttackBAB(
        bab, combat.iterativeAttackIndex,
        combat.iterativeAttackCount > getIterativeAttackCount(bab)
            ? combat.iterativeAttackCount - getIterativeAttackCount(bab) : 0);
    const int iterativePenalty = iterativeBAB - bab;
    int attackBonus = normalAttackBonus + powerAttackPenalty +
        iterativePenalty;
    const int elevationBonus = getElevationAttackModifier(*player, *target);
    const int totalAttackBonus = attackBonus + rangePenalty + elevationBonus;
    const int coverBonus = getCoverArmorClassBonus(
        combat.attackType == COMBAT_ATTACK_RANGED
            ? getCoverBetween(*player, *target)
            : static_cast<CoverLevel>(getElevationLedgeCover(*player, *target)));
    const int targetArmorClass = getEntityArmorClass(
        *target,
        (target->turn.fullDefense ? 4 : 0) + coverBonus);
    const bool automaticCriticalConfirmation =
        fighterAutomaticallyConfirmsCritical(player->character, *weapon);
    AttackRollResult attackResult = resolveAttackRoll(
        dieRoll,
        totalAttackBonus,
        targetArmorClass,
        getWeaponCriticalThreatMinimum(
            player->character, *weapon, &weaponItem),
        automaticCriticalConfirmation);

    if (attackResult.criticalThreat && !automaticCriticalConfirmation)
    {
        const int confirmationRoll = rollDie(20);
        attackResult = resolveAttackRoll(
            dieRoll,
            totalAttackBonus,
            targetArmorClass,
            getWeaponCriticalThreatMinimum(
                player->character, *weapon, &weaponItem),
            false,
            confirmationRoll);
    }

    // A normal invisibility potion ends when its drinker attacks.
    removeCondition(player->character, CONDITION_POTION_INVISIBLE);

    const bool hit = attackResult.hit;
    const bool criticalConfirmed = attackResult.criticalConfirmed &&
        !isImmuneToCriticalHits(*target);
    const int total = attackResult.attackTotal;

    char message[64];

    snprintf(message, sizeof(message), "Attack %+d%s: %s! (%d)%s",
             totalAttackBonus,
             elevationBonus > 0 ? " high +1" :
                 elevationBonus < 0 ? " low -1" : "",
             criticalConfirmed ? "Critical" : (hit ? "Hit" : "Miss"),
             total,
             combat.attackType == COMBAT_ATTACK_RANGED &&
                 getElevationLedgeCover(*player, *target) == 1
                 ? " ledge cover" : "");

    setGameMessage(message);

    combat.pendingAttackTarget = target;
    combat.pendingHydraHead = combat.severHydraHead
        ? static_cast<int8_t>(firstLivingHydraHead(*target)) :
        combat.cauterizeHydraStump
            ? static_cast<int8_t>(firstHydraStump(*target)) : -1;
    combat.pendingHydraCauterized = false;
    combat.pendingDamage = 0;
    combat.pendingUnique = UniqueWeaponHitResult{};
    combat.pendingSneakAttack = false;
    combat.pendingSneakAttackDamage = 0;
    combat.pendingPowerAttack = false;
    combat.pendingPowerAttackDamage = 0;

    if (powerAttackPenalty < 0)
    {
        Serial.print("Power Attack: attack ");
        Serial.println(powerAttackPenalty);
    }

    if (hit)
    {
        PhysicalDamageInput damageInput;
        damageInput.rolledWeaponDamage =
            rollDice(weapon->damageDice, weapon->damageSides);

        if (combat.attackType == COMBAT_ATTACK_MELEE)
        {
            damageInput.abilityModifier = getAbilityModifier(
                player->character, ABILITY_STRENGTH);

            if (powerAttackPenalty < 0)
            {
                combat.pendingPowerAttackDamage =
                    getPowerAttackDamageBonus(player->character, *weapon);
                combat.pendingPowerAttack =
                    combat.pendingPowerAttackDamage > 0;
                damageInput.powerAttackBonus =
                    combat.pendingPowerAttackDamage;

                if (combat.pendingPowerAttack)
                {
                    Serial.print("Power Attack: damage +");
                    Serial.println(combat.pendingPowerAttackDamage);
                }
            }
        }

        damageInput.classBonus = getFighterWeaponDamageBonus(
            player->character, *weapon);
        damageInput.itemBonus = getEffectiveWeaponDamageBonus(
            player->character, weaponItem) -
            getEquipmentCorrosionPenalty(player->character,
                equippedWeaponSlot);
        damageInput.conditionBonus =
            getConditionDamageModifier(player->character);
        damageInput.criticalMultiplier = weapon->criticalMultiplier;
        damageInput.criticalConfirmed = criticalConfirmed;
        combat.pendingDamage = mitigateSkeletalPhysicalDamage(
            *target, weapon->damageType,
            calculatePhysicalWeaponDamage(damageInput));
        combat.pendingDamage = mitigateUndeadBossPhysicalDamage(*target,
            weapon->damageType, combat.pendingDamage,
            magicalWeapon(weaponItem));
        combat.pendingDamage = modifySupernaturalUndeadDamage(*target,
            weapon->damageType, combat.pendingDamage, magicalWeapon(weaponItem));

        if (combat.severHydraHead) {
            combat.pendingEnergy = WeaponEnergyResult{};
            combat.pendingUnique = UniqueWeaponHitResult{};
            combat.pendingSneakAttack = false;
            combat.pendingSneakAttackDamage = 0;
            combat.attackDamagePending = true;
            combat.attackResolutionPending = true;
            combat.attackResultTime = millis();
            combat.waitingForPlayer = false;
            markEntityFootprintDirty(*target);
            requestCombatTileRedraw();
            return;
        }
        if (combat.cauterizeHydraStump) {
            combat.pendingEnergy = rollWeaponEnergyHit(weaponItem,
                target->character, false, weapon->criticalMultiplier);
            combat.pendingDamage = combat.pendingEnergy.damage[0];
            combat.pendingUnique = UniqueWeaponHitResult{};
            combat.pendingSneakAttack = false;
            combat.pendingSneakAttackDamage = 0;
            combat.attackDamagePending = true;
            combat.attackResolutionPending = true;
            combat.attackResultTime = millis();
            combat.waitingForPlayer = false;
            markEntityFootprintDirty(*target);
            requestCombatTileRedraw();
            return;
        }

        // Energy dice are independent successful-hit damage and therefore are
        // added after the physical critical multiplier.
        combat.pendingEnergy = rollWeaponEnergyHit(weaponItem, target->character,
            criticalConfirmed, weapon->criticalMultiplier);
        adjustUndeadWeaponEnergy(*target, combat.pendingEnergy);
        suppressEldritchHealing(*target,DAMAGE_FIRE,
            combat.pendingEnergy.damage[0]);
        suppressHydraHealing(*target,DAMAGE_FIRE,
            combat.pendingEnergy.damage[0]);
        combat.pendingDamage += combat.pendingEnergy.total;
        combat.pendingUnique = resolveUniqueWeaponHit(
            weaponItem, target->character, criticalConfirmed);
        combat.pendingUnique.bonusDamage = modifySupernaturalUndeadDamage(
            *target, weapon->damageType, combat.pendingUnique.bonusDamage,
            magicalWeapon(weaponItem));
        combat.pendingDamage += combat.pendingUnique.bonusDamage;

        combat.pendingSneakAttackDamage =
            rollSneakAttackDamage(*player, *target);
        combat.pendingSneakAttack =
            combat.pendingSneakAttackDamage > 0;
        combat.pendingSneakAttackDamage = modifySupernaturalUndeadDamage(*target,
            weapon->damageType, combat.pendingSneakAttackDamage,
            magicalWeapon(weaponItem));
        combat.pendingDamage += combat.pendingSneakAttackDamage;
        const int physicalTotal = combat.pendingDamage -
            combat.pendingEnergy.total;
        combat.pendingDamage = mitigateTarrasquePhysicalDamage(*target,
            weapon->damageType, physicalTotal) +
            combat.pendingEnergy.total;
    }

    combat.attackDamagePending = hit;
    combat.attackResolutionPending = true;
    combat.attackResultTime = millis();
    combat.waitingForPlayer = false;

    markEntityFootprintDirty(*target);
    requestCombatTileRedraw();
}

void cancelPlayerAttack()
{
    if (!isPlayerTargetingAttack())
        return;

    markAttackCursorDirty();
    combat.attackType = COMBAT_ATTACK_NONE;
    combat.severHydraHead = false;
    combat.cauterizeHydraStump = false;
    combat.iterativeAttackActive = false;
    combat.iterativeAttackIndex = 0;
    combat.iterativeAttackCount = 1;
    combat.openingAttackTargeting = false;
    combat.selectedTargetIndex = -1;
    markPlayerFacingCursorDirty();
    requestCombatTileRedraw();
    openMenu(&mainMenu);
}

static void markAbilityCursorDirty()
{
    Entity* caster = getPlayerCombatant();
    if (caster != nullptr)
    {
        for (int y = 0; y < getActiveMapHeight(); y++)
        {
            for (int x = 0; x < getActiveMapWidth(); x++)
            {
                if (isAbilityTargetTileInRange(
                        *caster, combat.selectedAbility, x, y))
                {
                    markTileDirty(x, y);
                }
            }
        }
    }

    if (isPlayerTargetingCenteredAbility())
        return;

    if (isPlayerTargetingDirectionalAbility())
    {
        if (caster != nullptr)
        {
            for (int y = 0; y < getActiveMapHeight(); y++)
            {
                for (int x = 0; x < getActiveMapWidth(); x++)
                {
                    if (isTileInDirectionalAbilityArea(
                            *caster,
                            combat.selectedAbility,
                            combat.selectedAbilityDirection,
                            x,
                            y))
                    {
                        markTileDirty(x, y);
                    }
                }
            }
        }

        return;
    }

    if (isPlayerTargetingGroundAbility())
    {
        int targetX = 0;
        int targetY = 0;
        const Ability* ability = getAbility(combat.selectedAbility);

        if (ability != nullptr &&
            getSelectedAbilityGroundTarget(targetX, targetY))
        {
            for (int y = targetY - ability->areaRadiusTiles;
                 y <= targetY + ability->areaRadiusTiles;
                 y++)
            {
                for (int x = targetX - ability->areaRadiusTiles;
                     x <= targetX + ability->areaRadiusTiles;
                     x++)
                {
                    if (caster != nullptr && isTileInRadiusAbilityArea(
                            *caster, combat.selectedAbility,
                            targetX, targetY, x, y))
                        markTileDirty(x, y);
                }
            }
        }

        return;
    }

    Entity* target = getSelectedAbilityTarget();

    if (target != nullptr)
        markEntityFootprintDirty(*target);
}

static bool consumeSelectedAbilityScroll(Entity& player);
static void clearSelectedAbilityScroll();
static bool beginOpeningExplorationAbilityCombat(
    Entity& player,
    Entity* target);

static void executePlayerAbility(
    Entity& player,
    Entity* target,
    AbilityID abilityID)
{
    AbilityResolution resolution = resolveAbility(
        player, target, abilityID,
        combat.selectedAbilityFromScroll
            ? AbilityCastSource::SCROLL : AbilityCastSource::NORMAL,
        combat.selectedAbilityDamageType);

    if (resolution.result != ABILITY_RESULT_SUCCESS)
    {
        setGameMessage(getAbilityResultMessage(resolution.result));
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return;
    }

    if (!consumeSelectedAbilityScroll(player))
    {
        setGameMessage("Scroll is no longer available.");
        return;
    }
    clearSelectedAbilityScroll();

    presentAbilityResolution(
        player,
        target != nullptr ? *target : player,
        abilityID,
        resolution);
}

static bool isEligibleTurnUndeadTarget(
    const Entity& cleric,
    const Entity& target,
    const Ability& ability)
{
    return target.active && target.type == ENTITY_MONSTER &&
           target.character.state == STATE_ALIVE &&
           areHostile(cleric, target) && isUndeadCreature(target) &&
           getCombatDistanceTiles(cleric, target) <= ability.rangeTiles &&
           hasLineOfSightBetweenFootprintsAt(
               cleric, cleric.x, cleric.y, target);
}

static void appendTurnedName(
    char* names,
    size_t namesSize,
    const char* name,
    uint8_t count)
{
    if (names[0] != '\0')
        strncat(names, ", ", namesSize - strlen(names) - 1);

    strncat(names, name, namesSize - strlen(names) - 1);

    if (count > 1)
    {
        char suffix[8];
        snprintf(suffix, sizeof(suffix), " x%u",
                 static_cast<unsigned int>(count));
        strncat(names, suffix, namesSize - strlen(names) - 1);
    }
}

static void executeTurnUndead(Entity& cleric)
{
    const Ability* ability = getAbility(ABILITY_TURN_UNDEAD);
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    int turned = 0;
    const char* turnedNames[MAX_ENTITIES] = {};
    uint8_t turnedCounts[MAX_ENTITIES] = {};
    uint8_t turnedKinds = 0;

    if (ability == nullptr || !combat.active ||
        getCurrentCombatant() != &cleric ||
        !combat.waitingForPlayer ||
        !knowsAbility(cleric.character, ABILITY_TURN_UNDEAD) ||
        !canCharacterAct(cleric.character) || cleric.turn.standardActionUsed)
    {
        setGameMessage("Turn Undead unavailable.");
        playSound(SoundEffect::SPELL_FAIL);
        return;
    }

    if (cleric.character.magic.currentMP < ability->mpCost ||
        entities == nullptr)
    {
        setGameMessage(entities == nullptr ? "No undead were turned" :
                       "Not enough MP.");
        playSound(SoundEffect::SPELL_FAIL);
        return;
    }

    bool hasEligibleTarget = false;
    for (uint8_t i = 0; i < entityCount; i++)
    {
        if (isEligibleTurnUndeadTarget(cleric, entities[i], *ability))
        {
            hasEligibleTarget = true;
            break;
        }
    }

    if (!hasEligibleTarget)
    {
        setGameMessage("No undead were turned");
        playSound(SoundEffect::SPELL_FAIL);
        return;
    }

    for (uint8_t i = 0; i < entityCount; i++)
    {
        Entity& target = entities[i];
        if (!isEligibleTurnUndeadTarget(cleric, target, *ability))
            continue;

        AbilitySavingThrow save = resolveAbilitySavingThrow(
            cleric, target, *ability);
        if (save.result == SAVE_RESULT_FAILURE)
        {
            // Turn Undead defeats the monster through the same one-time path
            // as weapon and spell damage.  This creates an ordinary lootable
            // corpse and keeps XP, room completion, and combat completion in
            // sync with every other defeated monster.
            finalizeDefeat(target);
            target.turn.movementRemaining = 0;
            target.turn.standardActionUsed = true;
            markEntityFootprintDirty(target);
            const char* name = getEntityName(&target);
            uint8_t kind = 0;
            for (; kind < turnedKinds; kind++)
                if (strcmp(turnedNames[kind], name) == 0)
                    break;
            if (kind == turnedKinds && turnedKinds < MAX_ENTITIES)
                turnedNames[turnedKinds++] = name;
            turnedCounts[kind]++;
            turned++;
        }
    }

    cleric.character.magic.currentMP -= ability->mpCost;
    cleric.turn.standardActionUsed = true;
    triggerEntityActionPose(cleric);
    if (turned == 0)
        setGameMessage("No undead were turned");
    else
    {
        char names[72] = {};
        for (uint8_t i = 0; i < turnedKinds; i++)
            appendTurnedName(names, sizeof(names), turnedNames[i],
                             turnedCounts[i]);
        char message[112];
        snprintf(message, sizeof(message), "Turned %d undead: %s", turned, names);
        setGameMessage(message);
    }
    playSound(SoundEffect::SPELL_CAST);
    combat.abilityResolutionPending = true;
    combat.abilityCaster = &cleric;
    combat.abilityEndedCombat = isCombatThreatResolved();
    combat.abilityResultTime = millis();
    combat.waitingForPlayer = false;
    requestCombatTileRedraw();
}

void presentDirectionalAbilityResolution(
    Entity& caster,
    AbilityID abilityID,
    const AbilityResolution& resolution)
{
    if (resolution.result != ABILITY_RESULT_SUCCESS)
    {
        setGameMessage(getAbilityResultMessage(resolution.result));
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return;
    }

    char message[96];
    snprintf(
        message,
        sizeof(message),
        "%s: %u affected, %u resist, %u immune.",
        getAbilityName(abilityID),
        static_cast<unsigned int>(resolution.targetsAffected),
        static_cast<unsigned int>(resolution.targetsResisted),
        static_cast<unsigned int>(resolution.targetsImmune));
    if (caster.monsterID == MONSTER_DRIDER &&
        abilityID == ABILITY_LIGHTNING_BOLT)
        snprintf(message,sizeof(message),
            "Drider casts Lightning Bolt! %u affected, %u resist.",
            static_cast<unsigned int>(resolution.targetsAffected),
            static_cast<unsigned int>(resolution.targetsResisted));
    setGameMessage(message);
    playSound(SoundEffect::SPELL_CAST);
    requestCombatTileRedraw();

    if (!combat.active)
        return;

    combat.abilityResolutionPending = true;
    combat.abilityCaster = &caster;
    combat.abilityEndedCombat = isCombatThreatResolved();
    combat.abilityResultTime = millis();

    if (caster.type == ENTITY_PLAYER)
        combat.waitingForPlayer = false;
}

void beginPlayerAbility(AbilityID abilityID)
{
    Entity* player = combat.active
        ? getCurrentCombatant() : getActiveMapPlayer();
    const Ability* ability = getAbility(abilityID);

    if (player == nullptr || player->type != ENTITY_PLAYER ||
        (combat.active && !combat.waitingForPlayer) ||
        (!combat.selectedAbilityFromScroll &&
         !canCharacterAccessAbility(player->character, abilityID)) ||
        !isAbilitySupported(abilityID) ||
        ability == nullptr)
    {
        setGameMessage("Ability unavailable.");
        playSound(SoundEffect::SPELL_FAIL);
        return;
    }

    if ((abilityID == ABILITY_RESIST_ENERGY ||
         abilityID == ABILITY_RESIST_ENERGY_ARCANE ||
         abilityID == ABILITY_PROTECTION_FROM_ENERGY ||
         abilityID == ABILITY_PROTECTION_FROM_ENERGY_ARCANE) &&
        combat.selectedAbilityDamageType == DAMAGE_NONE)
    {
        combat.selectedAbility = abilityID;
        openResistEnergyMenu();
        return;
    }

    if (ability->target == TARGET_SELF)
    {
        if (abilityID == ABILITY_TURN_UNDEAD)
        {
            combat.selectedAbility = abilityID;
            combat.selectedTargetIndex = -1;
            markAbilityCursorDirty();
            setGameMessage("Turn Undead: A confirm B back");
            requestCombatTileRedraw();
            return;
        }
        if (isMultiplayerExplorationActive() &&
            !isMultiplayerCombatActive())
        {
            if (combat.selectedAbilityFromScroll)
            {
                setGameMessage("Scroll casting is unavailable over ESP-NOW.");
                playSound(SoundEffect::SPELL_FAIL);
                return;
            }
            if (!requestMultiplayerExplorationAbility(
                    static_cast<uint16_t>(abilityID), player, -1, -1,
                    static_cast<uint8_t>(moveDirection),
                    static_cast<uint8_t>(combat.selectedAbilityDamageType)))
            {
                setGameMessage("Ability command is already pending.");
                playSound(SoundEffect::SPELL_FAIL);
            }
            clearSelectedAbilityScroll();
            return;
        }
        combat.selectedAbility = abilityID;
        const bool canCast = beginOpeningExplorationAbilityCombat(
            *player, player);
        combat.selectedAbility = ABILITY_NONE;
        if (canCast)
            executePlayerAbility(*player, player, abilityID);
        return;
    }

    combat.selectedAbility = abilityID;
    combat.selectedTargetIndex = -1;
    combat.selectedAbilityDirection = moveDirection;

    if (isDirectionalAbility(abilityID))
    {
        AbilityResult validation = validateDirectionalAbility(
            *player, abilityID,
            combat.selectedAbilityFromScroll
                ? AbilityCastSource::SCROLL : AbilityCastSource::NORMAL);

        if (validation != ABILITY_RESULT_SUCCESS)
        {
            combat.selectedAbility = ABILITY_NONE;
            combat.selectedAbilityDamageType = DAMAGE_NONE;
            setGameMessage(getAbilityResultMessage(validation));
            playSound(SoundEffect::SPELL_FAIL);
            requestCombatTileRedraw();
            return;
        }

        combat.selectedAbilityX = -1;
        combat.selectedAbilityY = -1;
        markAbilityCursorDirty();
        setGameMessage("Choose a spell direction");
        requestCombatTileRedraw();
        return;
    }

    if (isGroundTargetAbility(abilityID))
    {
        if (!selectInitialGroundAbilityTarget(*player, *ability))
        {
            combat.selectedAbility = ABILITY_NONE;
            combat.selectedAbilityX = -1;
            combat.selectedAbilityY = -1;
            combat.selectedAbilityDamageType = DAMAGE_NONE;
            setGameMessage("No valid ground targets.");
            playSound(SoundEffect::SPELL_FAIL);
            requestCombatTileRedraw();
            return;
        }

        markAbilityCursorDirty();
        setGameMessage("Choose a spell target");
        requestCombatTileRedraw();
        return;
    }

    combat.selectedAbilityX = -1;
    combat.selectedAbilityY = -1;
    if (!selectNextEntityTarget(player, true, true))
    {
        combat.selectedAbility = ABILITY_NONE;
        combat.selectedAbilityDamageType = DAMAGE_NONE;
        setGameMessage("No valid targets.");
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return;
    }

    markAbilityCursorDirty();
    setGameMessage("Choose target: A cast B back");
    requestCombatTileRedraw();
}

void beginChannelEnergyPreview()
{
    Entity* cleric = getActiveMapPlayer();
    if (cleric == nullptr || !canUseChannelEnergy(*cleric))
    {
        setGameMessage("Channel Energy unavailable.");
        playSound(SoundEffect::ERROR);
        return;
    }

    combat.selectedAbility = ABILITY_CHANNEL_ENERGY;
    combat.selectedTargetIndex = -1;
    combat.selectedAbilityX = -1;
    combat.selectedAbilityY = -1;
    markAbilityCursorDirty();
    setGameMessage("Channel Energy: A confirm B back");
    requestCombatTileRedraw();
}

void beginThrownHealingPotion()
{
    if (isMultiplayerExplorationActive() || isMultiplayerCombatActive())
    {
        setGameMessage("Potion throwing is unavailable over ESP-NOW.");
        playSound(SoundEffect::ERROR);
        return;
    }

    Entity* thrower = combat.active ? getCurrentCombatant() : getActiveMapPlayer();
    if (thrower == nullptr || thrower->type != ENTITY_PLAYER ||
        !hasItem(thrower->character, ITEM_POTION_CURE_LIGHT_WOUNDS) ||
        (combat.active &&
         (!combat.waitingForPlayer || !isPlayerTurn() ||
          thrower->turn.standardActionUsed)))
    {
        setGameMessage("Cannot throw a potion now.");
        playSound(SoundEffect::ERROR);
        return;
    }

    combat.selectedAbility = ABILITY_THROW_HEALING_POTION;
    combat.selectedAbilityDirection = moveDirection;
    combat.selectedTargetIndex = -1;
    combat.selectedAbilityX = -1;
    combat.selectedAbilityY = -1;

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    for (uint8_t i = 0; entities != nullptr && i < entityCount; ++i)
    {
        Entity& candidate = entities[i];
        if (&candidate != thrower && candidate.active &&
            candidate.type == ENTITY_PLAYER &&
            candidate.character.team == thrower->character.team &&
            isHealingPotionThrowTargetTile(
                *thrower, candidate.x, candidate.y))
        {
            combat.selectedAbilityX = static_cast<int8_t>(candidate.x);
            combat.selectedAbilityY = static_cast<int8_t>(candidate.y);
            break;
        }
    }

    if (combat.selectedAbilityX < 0)
    {
        combat.selectedAbility = ABILITY_NONE;
        setGameMessage("No ally is in throwing range.");
        playSound(SoundEffect::ERROR);
        return;
    }

    markAbilityCursorDirty();
    setGameMessage("Choose ally square: A throw B back");
    requestCombatTileRedraw();
}

void beginPlayerScrollAbility(AbilityID abilityID, const ItemInstance& scroll)
{
    Entity* player = getCurrentCombatant();
    const Ability* ability = getAbility(abilityID);
    if (player == nullptr || ability == nullptr || !hasItem(player->character, scroll) ||
        (player->character.characterClass == CLASS_WIZARD && ability->type != ABILITY_ARCANE) ||
        (player->character.characterClass == CLASS_CLERIC && ability->type != ABILITY_DIVINE) ||
        (player->character.characterClass != CLASS_WIZARD &&
         player->character.characterClass != CLASS_CLERIC))
    {
        setGameMessage("Cannot cast that scroll.");
        playSound(SoundEffect::SPELL_FAIL);
        return;
    }

    combat.selectedAbilityFromScroll = true;
    combat.selectedAbilityScroll = scroll;
    beginPlayerAbility(abilityID);
    if (combat.selectedAbility == ABILITY_NONE && !combat.abilityResolutionPending)
    {
        clearSelectedAbilityScroll();
    }
}

void continuePlayerAbilityWithDamageType(DamageType damageType)
{
    const AbilityID abilityID = combat.selectedAbility;
    if (abilityID == ABILITY_NONE)
        return;

    combat.selectedAbilityDamageType = damageType;
    beginPlayerAbility(abilityID);
}

bool isPlayerTargetingAbility()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && combat.active && !isPlayerTurn())return false;
#endif
    return combat.selectedAbility != ABILITY_NONE &&
           !combat.abilityResolutionPending;
}

bool isPlayerTargetingGroundAbility()
{
    return isPlayerTargetingAbility() &&
           isGroundTargetAbility(combat.selectedAbility);
}

bool isPlayerTargetingDirectionalAbility()
{
    return isPlayerTargetingAbility() &&
           isDirectionalAbility(combat.selectedAbility);
}

bool isPlayerTargetingCenteredAbility()
{
    return isPlayerTargetingAbility() &&
           (combat.selectedAbility == ABILITY_CHANNEL_ENERGY ||
            combat.selectedAbility == ABILITY_TURN_UNDEAD);
}

bool isAbilityResolving()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() && combat.active && !isPlayerTurn())return false;
#endif
    return combat.abilityResolutionPending;
}

Entity* getSelectedAbilityTarget()
{
    Entity* player = getPlayerCombatant();
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (player == nullptr || entities == nullptr ||
        isPlayerTargetingGroundAbility() ||
        isPlayerTargetingDirectionalAbility() ||
        isPlayerTargetingCenteredAbility() ||
        !isPlayerTargetingAbility() ||
        combat.selectedTargetIndex < 0 ||
        combat.selectedTargetIndex >= entityCount)
    {
        return nullptr;
    }

    Entity* target = &entities[combat.selectedTargetIndex];

    return isValidAbilitySelectionTarget(player, target)
        ? target
        : nullptr;
}

bool getSelectedAbilityGroundTarget(int& x, int& y)
{
    if (!isPlayerTargetingGroundAbility() ||
        !isInsideActiveMap(
            combat.selectedAbilityX,
            combat.selectedAbilityY))
    {
        return false;
    }

    x = combat.selectedAbilityX;
    y = combat.selectedAbilityY;
    return true;
}

void rotateAbilityTarget(bool forward)
{
    if (!isPlayerTargetingAbility())
        return;

    markAbilityCursorDirty();

    if (isPlayerTargetingCenteredAbility())
    {
        requestCombatTileRedraw();
        return;
    }

    if (isPlayerTargetingGroundAbility() ||
        isPlayerTargetingDirectionalAbility())
    {
        int direction = static_cast<int>(combat.selectedAbilityDirection);
        direction = (direction + (forward ? 1 : 7)) % 8;
        combat.selectedAbilityDirection = static_cast<Direction>(direction);
    }
    else
        selectNextEntityTarget(getPlayerCombatant(), forward, true);

    markAbilityCursorDirty();
    requestCombatTileRedraw();
}

bool moveGroundAbilityTarget()
{
    if (!isPlayerTargetingGroundAbility())
        return false;

    Entity* caster = getPlayerCombatant();
    const Ability* ability = getAbility(combat.selectedAbility);

    if (caster == nullptr || ability == nullptr)
        return false;

    const DirectionOffset& offset =
        directionOffsets[combat.selectedAbilityDirection];
    int targetX = combat.selectedAbilityX + offset.dx;
    int targetY = combat.selectedAbilityY + offset.dy;

    // Keep the preview on a castable center. This enforces map bounds, range,
    // and the same active-map LOS convention used by resolveAbilityAt().
    if (!isValidGroundAbilitySelection(
            caster, ability, targetX, targetY))
    {
        return false;
    }

    markAbilityCursorDirty();
    combat.selectedAbilityX = static_cast<int8_t>(targetX);
    combat.selectedAbilityY = static_cast<int8_t>(targetY);
    markAbilityCursorDirty();
    setGameMessage(combat.selectedAbility == ABILITY_THROW_HEALING_POTION
        ? "Choose ally square: A throw B back"
        : "Choose a spell target");
    requestCombatTileRedraw();
    return true;
}

static bool consumeSelectedAbilityScroll(Entity& player)
{
    return !combat.selectedAbilityFromScroll ||
           removeItem(player.character, combat.selectedAbilityScroll, 1);
}

static void clearSelectedAbilityScroll()
{
    combat.selectedAbilityFromScroll = false;
    combat.selectedAbilityScroll = { ITEM_NONE, 0, WEAPON_PROPERTY_NONE };
    combat.selectedAbilityDamageType = DAMAGE_NONE;
}

static AbilityResult validateSelectedAbilityCommit(
    const Entity& player,
    const Entity* target)
{
    const AbilityCastSource source = combat.selectedAbilityFromScroll
        ? AbilityCastSource::SCROLL : AbilityCastSource::NORMAL;
    if (isPlayerTargetingDirectionalAbility())
        return validateDirectionalAbility(player, combat.selectedAbility, source);
    if (isPlayerTargetingGroundAbility())
        return validateAbilityAt(
            player, combat.selectedAbilityX, combat.selectedAbilityY,
            combat.selectedAbility, source);
    return validateAbility(
        player, target, combat.selectedAbility, source,
        combat.selectedAbilityDamageType);
}

bool prepareExplorationAbilityCombat(
    Entity& caster,
    Entity* selectedTarget,
    AbilityID abilityID,
    int targetX,
    int targetY,
    Direction direction)
{
    const Ability* ability = getAbility(abilityID);
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    if (ability == nullptr || entities == nullptr)
        return false;

    bool combatRequired = false;
    for (uint8_t i = 0; i < entityCount; ++i)
    {
        Entity& enemy = entities[i];
        if (!isLivingHostileForCombat(enemy) || !areHostile(caster, enemy))
            continue;

        if (enemy.awareOfPlayer)
            combatRequired = true;

        const bool selected = selectedTarget == &enemy;
        const bool inArea = selectedTarget == nullptr &&
            isEntityInSpatialAbilityArea(
                caster, enemy, abilityID, targetX, targetY, direction);
        const bool hostileEffect =
            isAbilityHostile(*ability) ||
            isAbilityEffectHostileToTarget(*ability, enemy.character);
        if ((selected || inArea) && hostileEffect)
        {
            if (combat.active)
            {
                enemy.awareOfPlayer = true;
                enemy.revealedToPlayer = true;
            }
            combatRequired = true;
        }
    }
    return combatRequired;
}

static bool beginOpeningExplorationAbilityCombat(
    Entity& player,
    Entity* target)
{
    if (combat.active)
        return true;

    const Ability* ability = getAbility(combat.selectedAbility);
    if (ability == nullptr)
        return true;

    const AbilityResult validation = validateSelectedAbilityCommit(
        player, target);
    if (validation != ABILITY_RESULT_SUCCESS)
    {
        setGameMessage(getAbilityResultMessage(validation));
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return false;
    }

    const AbilityID abilityID = combat.selectedAbility;
    const int8_t targetIndex = combat.selectedTargetIndex;
    const int8_t targetX = combat.selectedAbilityX;
    const int8_t targetY = combat.selectedAbilityY;
    const Direction direction = combat.selectedAbilityDirection;
    const DamageType damageType = combat.selectedAbilityDamageType;
    const bool fromScroll = combat.selectedAbilityFromScroll;
    const ItemInstance scroll = combat.selectedAbilityScroll;

    if (!prepareExplorationAbilityCombat(
            player, target, abilityID, targetX, targetY, direction))
        return true;

    startCombat();
    if (!combat.active)
        return false;

    prepareExplorationAbilityCombat(
        player, target, abilityID, targetX, targetY, direction);

    for (uint8_t i = 0; i < combat.combatantCount; i++)
    {
        if (combat.initiativeOrder[i] == &player)
        {
            combat.currentTurnIndex = i;
            break;
        }
    }

    combat.phase = COMBAT_TURN;
    combat.waitingForPlayer = true;
    combat.openingAbilityInProgress = true;
    combat.selectedAbility = abilityID;
    combat.selectedTargetIndex = targetIndex;
    combat.selectedAbilityX = targetX;
    combat.selectedAbilityY = targetY;
    combat.selectedAbilityDirection = direction;
    combat.selectedAbilityDamageType = damageType;
    combat.selectedAbilityFromScroll = fromScroll;
    combat.selectedAbilityScroll = scroll;
    return true;
}

void confirmPlayerAbility()
{
    Entity* player = combat.active
        ? getCurrentCombatant() : getActiveMapPlayer();

    if (combat.selectedAbility == ABILITY_THROW_HEALING_POTION)
    {
        int targetX = 0;
        int targetY = 0;
        if (player == nullptr ||
            !getSelectedAbilityGroundTarget(targetX, targetY))
        {
            setGameMessage("Invalid potion target.");
            playSound(SoundEffect::ERROR);
            return;
        }

        ThrownPotionResolution resolution = resolveThrownHealingPotion(
            *player, targetX, targetY, rollDie(20), rollDie(8));
        if (resolution.result != WorldItemResult::SUCCESS)
        {
            switch (resolution.result)
            {
                case WorldItemResult::OUT_OF_RANGE:
                    setGameMessage("That square is out of range.");
                    break;
                case WorldItemResult::BLOCKED:
                    setGameMessage("No clear throw to that square.");
                    break;
                case WorldItemResult::INVALID_ITEM:
                    setGameMessage("Potion is no longer available.");
                    break;
                case WorldItemResult::NOT_ACTING:
                case WorldItemResult::ACTION_SPENT:
                    setGameMessage("Cannot throw a potion now.");
                    break;
                default:
                    setGameMessage("Choose an allied player's square.");
                    break;
            }
            playSound(SoundEffect::ERROR);
            requestCombatTileRedraw();
            return;
        }

        markAbilityCursorDirty();
        combat.selectedAbility = ABILITY_NONE;
        combat.selectedAbilityX = -1;
        combat.selectedAbilityY = -1;
        combat.selectedAbilityDirection = moveDirection;
        combat.selectedTargetIndex = -1;
        markPlayerFacingCursorDirty();
        requestCombatTileRedraw();

        char message[96];
        if (resolution.hit)
        {
            snprintf(message, sizeof(message), "%s is healed for %d HP.",
                     getEntityName(resolution.target), resolution.healing);
            if (resolution.healing > 0)
                playAbilityImpactFlash(
                    IMPACT_HEAL, DAMAGE_POSITIVE,
                    resolution.target->x, resolution.target->y);
            playSound(SoundEffect::POTION);
        }
        else
        {
            snprintf(message, sizeof(message),
                     "The healing potion shatters harmlessly.");
            playSound(SoundEffect::ERROR);
        }
        setGameMessage(message);
        if (combat.active)
            checkEndPlayerTurn();
        return;
    }

    if (isMultiplayerCombatActive())
    {
        Entity* target = getSelectedAbilityTarget();
        const uint8_t flags = combat.selectedAbilityFromScroll ? 1 : 0;
        if (requestMultiplayerCombatAbility(
                static_cast<uint16_t>(combat.selectedAbility), target,
                combat.selectedAbilityX, combat.selectedAbilityY,
                static_cast<uint8_t>(combat.selectedAbilityDirection),
                static_cast<uint8_t>(combat.selectedAbilityDamageType), flags))
        {
            markAbilityCursorDirty();
            combat.selectedAbility = ABILITY_NONE;
            combat.selectedAbilityX = -1;
            combat.selectedAbilityY = -1;
            combat.selectedTargetIndex = -1;
            clearSelectedAbilityScroll();
            combat.waitingForPlayer = false;
            requestCombatTileRedraw();
        }
        return;
    }

    if (isMultiplayerExplorationActive())
    {
        if (combat.selectedAbilityFromScroll)
        {
            setGameMessage("Scroll casting is unavailable over ESP-NOW.");
            playSound(SoundEffect::SPELL_FAIL);
            return;
        }
        Entity* target = getSelectedAbilityTarget();
        if (requestMultiplayerExplorationAbility(
                static_cast<uint16_t>(combat.selectedAbility), target,
                combat.selectedAbilityX, combat.selectedAbilityY,
                static_cast<uint8_t>(combat.selectedAbilityDirection),
                static_cast<uint8_t>(combat.selectedAbilityDamageType)))
        {
            markAbilityCursorDirty();
            combat.selectedAbility = ABILITY_NONE;
            combat.selectedAbilityX = -1;
            combat.selectedAbilityY = -1;
            combat.selectedTargetIndex = -1;
            clearSelectedAbilityScroll();
            markPlayerFacingCursorDirty();
            requestCombatTileRedraw();
        }
        else
        {
            setGameMessage("Ability command is already pending.");
            playSound(SoundEffect::SPELL_FAIL);
        }
        return;
    }

    Entity* selectedTarget = getSelectedAbilityTarget();
    if (player != nullptr &&
        !beginOpeningExplorationAbilityCombat(*player, selectedTarget))
    {
        return;
    }

    if (player != nullptr && isPlayerTargetingCenteredAbility())
    {
        const AbilityID abilityID = combat.selectedAbility;
        markAbilityCursorDirty();
        combat.selectedAbility = ABILITY_NONE;
        combat.selectedTargetIndex = -1;
        markPlayerFacingCursorDirty();
        requestCombatTileRedraw();
        if (abilityID == ABILITY_CHANNEL_ENERGY)
            useChannelEnergy(*player);
        else if (abilityID == ABILITY_TURN_UNDEAD)
            executeTurnUndead(*player);
        return;
    }

    if (player != nullptr && isPlayerTargetingDirectionalAbility())
    {
        AbilityID abilityID = combat.selectedAbility;
        AbilityResolution resolution = resolveAbilityInDirection(
            *player, combat.selectedAbilityDirection, abilityID,
            combat.selectedAbilityFromScroll
                ? AbilityCastSource::SCROLL : AbilityCastSource::NORMAL);

        if (resolution.result != ABILITY_RESULT_SUCCESS)
        {
            setGameMessage(getAbilityResultMessage(resolution.result));
            playSound(SoundEffect::SPELL_FAIL);
            requestCombatTileRedraw();
            return;
        }
        if (!consumeSelectedAbilityScroll(*player))
        {
            setGameMessage("Scroll is no longer available.");
            return;
        }

        markAbilityCursorDirty();
        combat.selectedAbility = ABILITY_NONE;
        combat.selectedAbilityX = -1;
        combat.selectedAbilityY = -1;
        combat.selectedAbilityDirection = moveDirection;
        combat.selectedTargetIndex = -1;
        clearSelectedAbilityScroll();
        markPlayerFacingCursorDirty();
        presentDirectionalAbilityResolution(
            *player, abilityID, resolution);
        return;
    }

    if (player != nullptr && isPlayerTargetingGroundAbility())
    {
        int targetX = 0;
        int targetY = 0;

        if (!getSelectedAbilityGroundTarget(targetX, targetY))
        {
            setGameMessage("Invalid target.");
            playSound(SoundEffect::SPELL_FAIL);
            requestCombatTileRedraw();
            return;
        }

        AbilityID abilityID = combat.selectedAbility;
        AbilityResolution resolution = resolveAbilityAt(
            *player, targetX, targetY, abilityID,
            combat.selectedAbilityFromScroll
                ? AbilityCastSource::SCROLL : AbilityCastSource::NORMAL);

        if (resolution.result != ABILITY_RESULT_SUCCESS)
        {
            setGameMessage(getAbilityResultMessage(resolution.result));
            playSound(SoundEffect::SPELL_FAIL);
            requestCombatTileRedraw();
            return;
        }
        if (!consumeSelectedAbilityScroll(*player))
        {
            setGameMessage("Scroll is no longer available.");
            return;
        }

        markAbilityCursorDirty();
        combat.selectedAbility = ABILITY_NONE;
        combat.selectedAbilityX = -1;
        combat.selectedAbilityY = -1;
        combat.selectedAbilityDirection = moveDirection;
        combat.selectedTargetIndex = -1;
        clearSelectedAbilityScroll();
        markPlayerFacingCursorDirty();
        presentGroundAbilityResolution(*player, abilityID, resolution);
        return;
    }

    Entity* target = getSelectedAbilityTarget();

    if (player == nullptr || target == nullptr)
    {
        setGameMessage("Invalid target.");
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return;
    }

    AbilityID abilityID = combat.selectedAbility;
    const Ability* ability = getAbility(abilityID);
    if (ability != nullptr &&
        isAbilityEffectHostileToTarget(*ability, target->character) &&
        refuseCurrentBertramHostileAction(*target))
    {
        markAbilityCursorDirty();
        combat.selectedAbility = ABILITY_NONE;
        combat.selectedAbilityX = -1;
        combat.selectedAbilityY = -1;
        combat.selectedAbilityDirection = moveDirection;
        combat.selectedTargetIndex = -1;
        clearSelectedAbilityScroll();
        markPlayerFacingCursorDirty();
        requestCombatTileRedraw();
        return;
    }
    AbilityResolution resolution = resolveAbility(
        *player, target, abilityID,
        combat.selectedAbilityFromScroll
            ? AbilityCastSource::SCROLL : AbilityCastSource::NORMAL);

    if (resolution.result != ABILITY_RESULT_SUCCESS)
    {
        setGameMessage(getAbilityResultMessage(resolution.result));
        playSound(SoundEffect::SPELL_FAIL);
        requestCombatTileRedraw();
        return;
    }
    if (!consumeSelectedAbilityScroll(*player))
    {
        setGameMessage("Scroll is no longer available.");
        return;
    }

    markAbilityCursorDirty();
    combat.selectedAbility = ABILITY_NONE;
    combat.selectedAbilityX = -1;
    combat.selectedAbilityY = -1;
    combat.selectedAbilityDirection = moveDirection;
    combat.selectedTargetIndex = -1;
    clearSelectedAbilityScroll();
    markPlayerFacingCursorDirty();

    presentAbilityResolution(
        *player, *target, abilityID, resolution);
}

void cancelPlayerAbility()
{
    if (!isPlayerTargetingAbility())
        return;

    const bool wasPotionThrow =
        combat.selectedAbility == ABILITY_THROW_HEALING_POTION;
    bool wasSpatialTargeting = isPlayerTargetingGroundAbility() ||
                               isPlayerTargetingDirectionalAbility() ||
                               isPlayerTargetingCenteredAbility();
    markAbilityCursorDirty();
    combat.selectedAbility = ABILITY_NONE;
    combat.selectedAbilityX = -1;
    combat.selectedAbilityY = -1;
    combat.selectedAbilityDirection = moveDirection;
    combat.selectedTargetIndex = -1;
    clearSelectedAbilityScroll();
    markPlayerFacingCursorDirty();
    requestCombatTileRedraw();

    if (wasSpatialTargeting)
        setGameMessage(wasPotionThrow
            ? "Potion throw canceled."
            : "Spell targeting canceled.");
    else
        openMenu(&mainMenu);
}

void beginInspection()
{
    if (combat.active && (!isPlayerTurn() || !combat.waitingForPlayer))
        return;

    combat.inspecting = true;
    combat.inspectedEntityIndex = -1;
    rotateInspectedEntity(true);
    showInspection(getInspectedEntity());
}

bool isInspectingEntities()
{
    return combat.inspecting;
}

Entity* getInspectedEntity()
{
    if (!combat.inspecting)
        return nullptr;

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (entities == nullptr || combat.inspectedEntityIndex < 0 ||
        combat.inspectedEntityIndex >= entityCount)
    {
        return nullptr;
    }

    Entity* entity = &entities[combat.inspectedEntityIndex];

    return isInspectableEntity(*entity) ? entity : nullptr;
}

static void markInspectionCursorDirty()
{
    Entity* entity = getInspectedEntity();

    if (entity != nullptr)
        markTileDirty(entity->x, entity->y);
}

void rotateInspectedEntity(bool forward)
{
    if (!combat.inspecting)
        return;

    markInspectionCursorDirty();

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (entities == nullptr || entityCount == 0)
    {
        combat.inspectedEntityIndex = -1;
        showInspection(nullptr);
        return;
    }

    int index = combat.inspectedEntityIndex;

    for (uint8_t checked = 0; checked < entityCount; checked++)
    {
        index += forward ? 1 : -1;

        if (index < 0)
            index = entityCount - 1;
        else if (index >= entityCount)
            index = 0;

        if (isInspectableEntity(entities[index]))
        {
            combat.inspectedEntityIndex = index;
            markInspectionCursorDirty();
            showInspection(&entities[index]);
            return;
        }
    }

    combat.inspectedEntityIndex = -1;
    showInspection(nullptr);
}

void confirmInspection()
{
    showInspection(getInspectedEntity());
}

void cancelInspection()
{
    if (!combat.inspecting)
        return;

    markInspectionCursorDirty();
    combat.inspecting = false;
    combat.inspectedEntityIndex = -1;
    markPlayerFacingCursorDirty();
    requestCombatTileRedraw();
    openMenu(&mainMenu);
}

void beginDoubleMove()
{
    if (isMultiplayerCombatActive())
    {
        if (!requestMultiplayerDoubleMove())
            setGameMessage("Double Move unavailable.");
        return;
    }

    Entity* player = getCurrentCombatant();

    if (player == nullptr || player->type != ENTITY_PLAYER ||
        !combat.waitingForPlayer || !canCharacterAct(player->character) ||
        !tryBeginDoubleMove(
            player->turn, getEffectiveSpeed(player->character)))
    {
        setGameMessage("Double Move unavailable.");
        return;
    }

    setGameMessage("Double Move: use encoder to move.");
    requestCombatTileRedraw();
}

void beginTotalDefense()
{
    if (isMultiplayerCombatActive())
    {
        if (!requestMultiplayerFullDefense())
            setGameMessage("Total Defense unavailable.");
        else
            combat.waitingForPlayer = false;
        return;
    }
    Entity* player = getCurrentCombatant();

    if (player == nullptr || player->type != ENTITY_PLAYER ||
        !combat.waitingForPlayer || player->turn.standardActionUsed ||
        player->turn.moveActionUsed ||
        !canCharacterAct(player->character))
    {
        setGameMessage("Total Defense unavailable.");
        return;
    }

    player->turn.fullDefense = true;
    player->turn.moveActionUsed = true;
    player->turn.standardActionUsed = true;
    setGameMessage("Total Defense: +4 AC.");
    endPlayerTurn();
}

bool canTogglePowerAttack(const Entity& fighter)
{
    if (!combat.active || !fighter.active ||
        fighter.type != ENTITY_PLAYER ||
        !hasFighterFeature(fighter.character, FIGHTER_POWER_ATTACK) ||
        fighter.character.state != STATE_ALIVE ||
        getCurrentCombatant() != &fighter ||
        !combat.waitingForPlayer ||
        fighter.turn.standardActionUsed ||
        !canCharacterAct(fighter.character))
    {
        return false;
    }

    const Weapon* weapon = getEquippedMeleeWeapon(fighter.character);

    return weapon != nullptr && weapon->type == WEAPON_MELEE;
}

bool togglePowerAttack(Entity& fighter)
{
    if (!canTogglePowerAttack(fighter))
    {
        setGameMessage("Power Attack unavailable.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    fighter.turn.powerAttackActive =
        !fighter.turn.powerAttackActive;

    if (fighter.turn.powerAttackActive)
    {
        setGameMessage("Power Attack enabled.");
        Serial.println("Power Attack ON");
    }
    else
    {
        setGameMessage("Power Attack disabled.");
        Serial.println("Power Attack OFF");
    }

    return true;
}

bool canUseChannelEnergy(const Entity& cleric)
{
    if (!cleric.active ||
        cleric.character.characterClass != CLASS_CLERIC ||
        cleric.character.state != STATE_ALIVE ||
        cleric.character.classAbilities.channelEnergyCurrent == 0)
    {
        return false;
    }

    if (!combat.active)
        return true;

    Entity* combatant = getCurrentCombatant();

    return combatant == &cleric &&
           cleric.type == ENTITY_PLAYER &&
           combat.waitingForPlayer &&
           canCharacterAct(cleric.character) &&
           !cleric.turn.standardActionUsed;
}

bool useChannelEnergy(Entity& cleric)
{
    if (cleric.character.characterClass != CLASS_CLERIC ||
        !cleric.active || cleric.character.state != STATE_ALIVE)
    {
        setGameMessage("Channel Energy unavailable.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    if (cleric.character.classAbilities.channelEnergyCurrent == 0)
    {
        setGameMessage("No Channel Energy uses remaining.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    if (!canUseChannelEnergy(cleric))
    {
        setGameMessage("Channel Energy unavailable.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    bool hasWoundedTarget = false;

    for (uint8_t i = 0; entities != nullptr && i < entityCount; i++)
    {
        if (isValidChannelEnergyTarget(cleric, entities[i]))
        {
            hasWoundedTarget = true;
            break;
        }
    }

    if (!hasWoundedTarget)
    {
        setGameMessage("No one needs healing.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    uint8_t dice = getChannelEnergyDice(cleric.character);

    if (dice == 0)
    {
        setGameMessage("Channel Energy unavailable.");
        playSound(SoundEffect::ERROR);
        return false;
    }

    int healing = rollDice(dice, 6);
    uint8_t previousUses =
        cleric.character.classAbilities.channelEnergyCurrent;

    cleric.character.classAbilities.channelEnergyCurrent--;
    triggerEntityActionPose(cleric);

    for (uint8_t i = 0; i < entityCount; i++)
    {
        if (isValidChannelEnergyTarget(cleric, entities[i]))
            healCharacter(entities[i].character, healing);
    }

    Serial.print("Channel Energy: ");
    Serial.print(dice);
    Serial.print("d6 = ");
    Serial.println(healing);
    Serial.print("Channel uses: ");
    Serial.print(previousUses);
    Serial.print(" -> ");
    Serial.println(
        cleric.character.classAbilities.channelEnergyCurrent);

    char message[64];
    snprintf(message, sizeof(message),
             "Channel Energy heals %d HP. Uses: %u.",
             healing,
             static_cast<unsigned int>(
                 cleric.character.classAbilities.channelEnergyCurrent));
    playSound(SoundEffect::SPELL_HEAL);
    setGameMessage(message);

    if (combat.active)
    {
        cleric.turn.standardActionUsed = true;

        if (cleric.turn.moveActionUsed)
        {
            // Keep the result visible before nextTurn() starts processing
            // the following combatant's conditions and turn message.
            combat.waitingForPlayer = false;
            combat.endPlayerTurnAfterMessage = true;
        }
        else
        {
            checkEndPlayerTurn();
        }
    }

    return true;
}

void beginMonsterAttack(
    Entity* monster,
    Entity* target,
    CombatAttackType attackType)
{
    if (monster == nullptr || target == nullptr ||
        monster->monster == nullptr ||
        isMonsterAttackResolving() ||
        !canCharacterAct(monster->character) ||
        (attackType == COMBAT_ATTACK_MELEE &&
         !canMonsterReachTarget(*monster, *target) &&
         !(monster->monsterID == MONSTER_TARRASQUE &&
           combat.monsterIterativeAttackActive &&
           combat.monsterIterativeAttackIndex == 5 &&
           getCombatDistanceTiles(*monster, *target) <= 4 &&
           hasLineOfSightBetweenFootprintsAt(*monster,
               monster->x, monster->y, *target))))
    {
        return;
    }

    EquipmentSlot weaponSlot = attackType == COMBAT_ATTACK_RANGED
        ? SLOT_RANGED_WEAPON
        : SLOT_MELEE_WEAPON;
    const Weapon* weapon = attackType == COMBAT_ATTACK_RANGED
        ? getEquippedRangedWeapon(monster->character)
        : getEquippedMeleeWeapon(monster->character);
    const bool leapClaw = monster->monsterID == MONSTER_BULETTE &&
        combat.buletteLeapActive;
    const bool driderBite = monster->monsterID == MONSTER_DRIDER &&
        attackType == COMBAT_ATTACK_MELEE &&
        !hasCondition(target->character,CONDITION_POISONED);
    const bool manticoreClaw = monster->monsterID == MONSTER_MANTICORE &&
        attackType == COMBAT_ATTACK_MELEE &&
        target->character.health.currentHP * 2 >=
            target->character.health.maxHP;
    const bool classicNatural = attackType == COMBAT_ATTACK_MELEE &&
        (monster->monsterID == MONSTER_CHIMERA ||
         monster->monsterID == MONSTER_GORGON);
    const bool tarrasqueNatural = attackType == COMBAT_ATTACK_MELEE &&
        monster->monsterID == MONSTER_TARRASQUE;
    const uint8_t classicStrike = combat.monsterIterativeAttackActive
        ? combat.monsterIterativeAttackIndex :
        tarrasqueNatural && getCombatDistanceTiles(*monster,*target) > 2
            ? 5 : 0;
    const ClassicNaturalAttackProfile classicProfile =
        classicNaturalAttackProfile(monster->monsterID, classicStrike);
    const TarrasqueAttackProfile tarrasqueProfile =
        tarrasqueAttackProfile(classicStrike);
    if (leapClaw) weapon = getWeapon(ITEM_CLAWS);
    if (driderBite) weapon = getWeapon(ITEM_BITE);
    if (manticoreClaw) weapon = getWeapon(ITEM_CLAWS);
    if (classicNatural && classicProfile.claws)
        weapon = getWeapon(ITEM_CLAWS);
    if (tarrasqueNatural)
        weapon = getWeapon(tarrasqueProfile.weapon);

    // Older in-memory encounters placed bows in the melee slot.  New
    // monsters use the correct ranged slot, but retaining this fallback
    // prevents an existing encounter from silently losing its attack.
    if (attackType == COMBAT_ATTACK_RANGED &&
        (weapon == nullptr || weapon->type != WEAPON_RANGED))
    {
        const Weapon* fallback = getEquippedMeleeWeapon(monster->character);

        if (fallback != nullptr && fallback->type == WEAPON_RANGED)
        {
            weapon = fallback;
            weaponSlot = SLOT_MELEE_WEAPON;
        }
    }

    if (weapon == nullptr ||
        (attackType == COMBAT_ATTACK_RANGED &&
         weapon->type != WEAPON_RANGED) ||
        (attackType != COMBAT_ATTACK_RANGED &&
         weapon->type != WEAPON_MELEE))
    return;

    const ItemID weaponID = leapClaw || manticoreClaw ||
        (classicNatural && classicProfile.claws) ? ITEM_CLAWS :
        tarrasqueNatural ? tarrasqueProfile.weapon :
        driderBite ? ITEM_BITE :
        getEquippedItem(monster->character, weaponSlot);
    ItemInstance clawItem{};
    clawItem.itemID = ITEM_CLAWS;
    clawItem.itemID = weaponID;
    const ItemInstance& weaponItem = leapClaw || driderBite ||
        manticoreClaw || classicNatural || tarrasqueNatural ? clawItem :
        monster->character.equipment.equipped[weaponSlot];
    const int itemAttackBonus = getEffectiveWeaponAttackBonus(
        monster->character, weaponItem);

    if (!combat.monsterIterativeAttackActive)
    {
        combat.monsterIterativeAttackActive = true;
        combat.monsterIterativeAttackIndex = 0;
        const bool fullAttack = !isNaturalWeaponItem(weaponID) &&
            canMakeFullAttack(*monster);
        const uint8_t bonusAttacks = fullAttack
            ? monster->turn.bonusAttacksRemaining : 0;
        combat.monsterIterativeAttackCount = leapClaw ? 4 :
            tarrasqueNatural && classicStrike != 5 &&
                canMakeFullAttack(*monster) ? 6 :
            monster->monsterID == MONSTER_HYDRA &&
                canMakeFullAttack(*monster) ? hydraLivingHeads(*monster) :
            classicNatural && monster->monsterID == MONSTER_CHIMERA &&
                canMakeFullAttack(*monster) ? 4 :
            fullAttack ? getIterativeAttackCount(getMonsterVariantBAB(
                *monster->monster, monster->monsterVariant)) + bonusAttacks : 1;
        if (fullAttack)
            monster->turn.bonusAttacksRemaining = 0;
    }

    playSound(getAttackSound(monster, weapon));
    triggerEntityActionPose(*monster);

    const bool spectralTouch = (monster->monsterID == MONSTER_WRAITH &&
        weaponID == ITEM_SPECTRAL_TOUCH) ||
        monster->monsterID == MONSTER_LICH ||
        monster->monsterID == MONSTER_ANCIENT_LICH;
    int abilityModifier = getAbilityModifier(
        monster->character,
        weapon->type == WEAPON_RANGED || spectralTouch
            ? ABILITY_DEXTERITY
            : ABILITY_STRENGTH);
    int rangePenalty = 0;

    if (weapon->type == WEAPON_RANGED && weapon->rangeIncrement > 0)
    {
        int distanceFeet =
            getCombatDistanceTiles(*monster, *target) * 5;
        int incrementsBeyondFirst =
            (distanceFeet - 1) / weapon->rangeIncrement;

        rangePenalty = -2 * incrementsBeyondFirst;
    }

    int dieRoll = rollDie(20);
    const uint8_t effectiveBAB = getMonsterVariantBAB(*monster->monster,
        monster->monsterVariant);
    const int baseIteratives = getIterativeAttackCount(effectiveBAB);
    const int iterativeBAB = leapClaw ||
        monster->monsterID == MONSTER_HYDRA ? effectiveBAB :
        tarrasqueNatural ? effectiveBAB - (classicStrike == 5 ? 5 : 0) :
        classicNatural ? effectiveBAB - (classicStrike > 0 ? 5 : 0) :
        getSequenceAttackBAB(
        effectiveBAB, combat.monsterIterativeAttackIndex,
        combat.monsterIterativeAttackCount > baseIteratives
            ? combat.monsterIterativeAttackCount - baseIteratives : 0);
    const int powerAttackPenalty =
        monsterHasSpecialAbility(*monster->monster, ABILITY_POWER_ATTACK)
        ? calculatePowerAttackPenalty(CLASS_FIGHTER,
            getEffectiveHitDice(*monster), effectiveBAB) : 0;
    const int totalAttackBonus = iterativeBAB + abilityModifier +
        itemAttackBonus + getConditionAttackModifier(monster->character) +
        rangePenalty + powerAttackPenalty +
        getElevationAttackModifier(*monster, *target);

    const int coverBonus = getCoverArmorClassBonus(
        attackType == COMBAT_ATTACK_RANGED
            ? getCoverBetween(*monster, *target)
            : static_cast<CoverLevel>(getElevationLedgeCover(*monster, *target)));
    const int targetArmorClass = supernaturalAttackTargetAC(
        *monster, *target,
        (target->turn.fullDefense ? 4 : 0) + coverBonus);

    const uint8_t threatMinimum = tarrasqueNatural ?
        tarrasqueProfile.threat :
        monster->monsterID == MONSTER_BULETTE &&
        !leapClaw ? 19 : getWeaponCriticalThreatMinimum(
            monster->character, *weapon, &weaponItem);
    AttackRollResult attackResult = resolveAttackRoll(
        dieRoll,
        totalAttackBonus,
        targetArmorClass,
        threatMinimum,
        false);

    if (attackResult.criticalThreat)
    {
        const int confirmationRoll = rollDie(20);
        attackResult = resolveAttackRoll(
            dieRoll,
            totalAttackBonus,
            targetArmorClass,
            threatMinimum,
            false,
            confirmationRoll);
    }
    if (attackResult.hit &&
        hasCondition(target->character, CONDITION_POTION_INVISIBLE) &&
        !isCharacterInBeholderAntimagic(target->character) &&
        monster->monster != nullptr && !monster->monster->sightless &&
        rollDie(100) <= 50)
    {
        attackResult.hit = false;
        attackResult.criticalConfirmed = false;
    }
    combat.monsterAttackHit = attackResult.hit;
    combat.monsterPoisonousBite = driderBite;
    combat.monsterBiteAttack = (tarrasqueNatural && classicStrike == 0) ||
        (attackType == COMBAT_ATTACK_MELEE &&
        monster->monster != nullptr &&
        monster->monster->biteDamageSides > 0 &&
        getCombatDistanceTiles(*monster, *target) == 1 &&
        (hasCondition(target->character, CONDITION_PARALYZED) ||
         (monster->monsterID == MONSTER_OWLBEAR &&
          hasCondition(target->character, CONDITION_ABERRATION_GRABBED)) ||
         (monster->monsterID == MONSTER_OTYUGH &&
          hasCondition(target->character, CONDITION_ABERRATION_GRABBED))));
    const bool criticalConfirmed = attackResult.criticalConfirmed &&
        !isImmuneToCriticalHits(*target);
    combat.monsterAttackCritical = criticalConfirmed;
    combat.monsterPendingDamage = 0;
    combat.monsterPendingEnergy = WeaponEnergyResult{};
    combat.monsterPendingUnique = UniqueWeaponHitResult{};
    combat.monsterSneakAttack = false;
    combat.monsterPendingSneakAttackDamage = 0;

    if (combat.monsterAttackHit)
    {
        PhysicalDamageInput damageInput;
        damageInput.rolledWeaponDamage = tarrasqueNatural ?
            rollDice(tarrasqueProfile.dice, tarrasqueProfile.sides) :
            classicNatural ?
            rollDice(classicProfile.dice, classicProfile.sides) :
            leapClaw ? rollDice(2, 6) :
            manticoreClaw ? rollDice(2,4) :
            combat.monsterBiteAttack
            ? rollDice(1, monster->monster->biteDamageSides)
            : monster->monster->primaryNaturalDamageSides > 0 &&
              isNaturalWeaponItem(weaponID)
                ? rollDice(monster->monster->primaryNaturalDamageDice > 0 ?
                    monster->monster->primaryNaturalDamageDice : 1,
                    monster->monster->primaryNaturalDamageSides)
                : rollDice(weapon->damageDice, weapon->damageSides);

        if (weapon->type == WEAPON_MELEE && !spectralTouch)
            damageInput.abilityModifier = tarrasqueNatural &&
                classicStrike == 5 ? abilityModifier / 2 :
                monster->monsterID ==
                MONSTER_BULETTE && !leapClaw
                ? buletteSavageBiteDamage(0, abilityModifier)
                : monster->monsterID == MONSTER_GORGON
                ? gorgonGoreStrengthBonus(abilityModifier)
                : abilityModifier;

        damageInput.itemBonus = getEffectiveWeaponDamageBonus(
            monster->character, weaponItem);
        damageInput.powerAttackBonus = calculatePowerAttackDamageBonus(
            powerAttackPenalty, weapon->type, weapon->properties);
        damageInput.conditionBonus = getConditionDamageModifier(
            monster->character);
        damageInput.criticalMultiplier = tarrasqueNatural ?
            tarrasqueProfile.multiplier : weapon->criticalMultiplier;
        damageInput.criticalConfirmed = criticalConfirmed;
        combat.monsterPendingDamage = mitigateSkeletalPhysicalDamage(
            *target, weapon->damageType,
            calculatePhysicalWeaponDamage(damageInput));

        combat.monsterPendingEnergy = rollWeaponEnergyHit(weaponItem, target->character,
            criticalConfirmed, weapon->criticalMultiplier);
        adjustUndeadWeaponEnergy(*target, combat.monsterPendingEnergy);
        combat.monsterPendingEnergy.acidDamage = rollMonsterNaturalAcidDamage(
            *monster->monster, weaponID, target->character,
            monsterVariantSpecialDCBonus(monster->monsterVariant));
        combat.monsterPendingEnergy.total +=
            combat.monsterPendingEnergy.acidDamage;
        combat.monsterPendingDamage += combat.monsterPendingEnergy.total;
        combat.monsterPendingUnique = resolveUniqueWeaponHit(
            weaponItem, target->character, criticalConfirmed);
        combat.monsterPendingDamage += combat.monsterPendingUnique.bonusDamage;

        combat.monsterPendingSneakAttackDamage =
            rollSneakAttackDamage(*monster, *target);
        combat.monsterSneakAttack =
            combat.monsterPendingSneakAttackDamage > 0;
        combat.monsterPendingDamage +=
            combat.monsterPendingSneakAttackDamage;
    }

    combat.attackingMonster = monster;
    combat.monsterAttackTarget = target;
    combat.monsterAttackType = attackType;
    combat.monsterDefeatedPlayer = false;
    combat.monsterAttackPhase = MONSTER_ATTACK_ROLL_RESULT;
    combat.monsterAttackTime = millis();
    monster->turn.standardActionUsed = true;

    char message[64];
    if (tarrasqueNatural)
        snprintf(message, sizeof(message), "Tarrasque uses %s! %+d%s",
            tarrasqueProfile.name, totalAttackBonus,
            criticalConfirmed ? " Critical!" : "");
    else if (leapClaw)
        snprintf(message, sizeof(message), "Bulette claw %u: %+d%s",
            static_cast<unsigned>(combat.monsterIterativeAttackIndex + 1),
            totalAttackBonus, criticalConfirmed ? " (crit)!" : "!");
    else if (monster->monsterID == MONSTER_HYDRA)
        snprintf(message, sizeof(message),
            combat.monsterIterativeAttackCount > 1 ?
                "Hydra uses Multiheaded Attack! Bite %u" :
                "Hydra bites! Bite %u",
            static_cast<unsigned>(combat.monsterIterativeAttackIndex + 1));
    else if (classicNatural) {
        if (monster->monsterID == MONSTER_CHIMERA && classicStrike == 1)
            snprintf(message, sizeof(message),
                "Chimera attacks with its Dragon Bite! %+d",
                totalAttackBonus);
        else if (monster->monsterID == MONSTER_CHIMERA &&
                 classicStrike == 2)
            snprintf(message, sizeof(message),
                "Chimera uses Goat Gore! %+d", totalAttackBonus);
        else snprintf(message, sizeof(message), "%s uses %s! %+d",
            getEntityName(monster), classicProfile.name,
            totalAttackBonus);
    }
    else if (driderBite)
        snprintf(message,sizeof(message),
            "Drider uses Poisonous Bite! %+d",totalAttackBonus);
    else if (manticoreClaw)
        snprintf(message,sizeof(message),
            "Manticore uses Claws! %+d",totalAttackBonus);
    else if (monster->monsterID == MONSTER_BULETTE)
        snprintf(message, sizeof(message),
            "Bulette uses Savage Bite! %+d%s", totalAttackBonus,
            criticalConfirmed ? " Critical!" : "");
    else
        snprintf(message, sizeof(message), "%s attack %+d with %s%s",
            getEntityName(monster), totalAttackBonus,
            getEquippedItemName(monster->character, weaponSlot),
            criticalConfirmed ? " (critical)." : ".");
    setGameMessage(message);
    requestCombatTileRedraw();
}

bool isMonsterAttackResolving()
{
    return combat.monsterAttackPhase != MONSTER_ATTACK_NONE;
}
