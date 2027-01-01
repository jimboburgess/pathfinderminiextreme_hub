#include "classicabilities.h"

#include "characters/characters.h"
#include "characters/conditions.h"
#include "data/entities.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "dungeon/monsters.h"
#include "dungeon/combat.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/dungeon.h"
#include "dungeon/monsterscripts.h"
#include "map/activemap.h"
#include "map/mapeffects.h"
#include "graphics/display.h"
#include "graphics/actionpose.h"
#include "data/game.h"
#include "characters/combat_rules.h"
#include "dungeon/supernaturalundead.h"
#include "dungeon/combatpolicy.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/monstervariants.h"
#include "dungeon/tarrasque.h"

namespace {
constexpr int PHASE_SHIFT_RANGE = 5;

int footprintGap(int startA, int sizeA, int startB, int sizeB)
{
    const int endA = startA + sizeA - 1;
    const int endB = startB + sizeB - 1;
    if (endA < startB) return startB - endA;
    if (endB < startA) return startA - endB;
    return 0;
}

}

int rollClassicVariantDamage(const Entity& source, uint8_t baseDice,
                             uint8_t sides)
{
    return rollDice(baseDice +
        monsterVariantSpecialDCBonus(source.monsterVariant), sides);
}

namespace {
bool isBreathMonster(const Entity& source)
{
    return source.monsterID == MONSTER_CHIMERA ||
           source.monsterID == MONSTER_GORGON;
}
ConditionType breathCooldown(MonsterID id)
{
    return id == MONSTER_CHIMERA ? CONDITION_CHIMERA_BREATH_COOLDOWN :
        CONDITION_GORGON_BREATH_COOLDOWN;
}
}

int selectMonsterBreathDirection(const Entity& source, const Entity* actors,
    uint8_t count)
{
    if (!isBreathMonster(source) || !source.active ||
        source.character.state != STATE_ALIVE ||
        source.turn.standardActionUsed || actors == nullptr ||
        hasCondition(source.character, breathCooldown(source.monsterID)))
        return -1;
    int bestDirection = -1, bestScore = 0;
    for (int direction = DIR_NORTH; direction <= DIR_NORTHWEST;
         ++direction) {
        int enemies = 0, allies = 0;
        for (uint8_t i = 0; i < count; ++i) {
            const Entity& actor = actors[i];
            if (&actor == &source || !actor.active ||
                actor.character.state != STATE_ALIVE ||
                actor.character.team == TEAM_NEUTRAL ||
                !isEntityInSpatialAbilityArea(source, actor,
                    ABILITY_CONE_OF_COLD, 0, 0,
                    static_cast<Direction>(direction))) continue;
            if (actor.character.team == source.character.team) ++allies;
            else ++enemies;
        }
        const int score = enemies * 10 - allies * 20;
        if (score > bestScore) {
            bestScore = score;
            bestDirection = direction;
        }
    }
    return bestDirection;
}

bool beginMonsterBreath(Entity& source, uint8_t direction)
{
    if (!isBreathMonster(source) || !source.active ||
        source.character.state != STATE_ALIVE ||
        source.turn.standardActionUsed || direction > DIR_NORTHWEST ||
        hasCondition(source.character, breathCooldown(source.monsterID)) ||
        !addCondition(source.character, breathCooldown(source.monsterID), 0, 5))
        return false;
    source.turn.standardActionUsed = true;
    triggerEntityActionPose(source);
    AreaFlashTile tiles[MAX_BREATH_TILES]{};
    uint8_t tileCount = 0;
    for (int y = 0; y < getActiveMapHeight(); ++y)
        for (int x = 0; x < getActiveMapWidth(); ++x)
            if (isTileInDirectionalAbilityArea(source, ABILITY_CONE_OF_COLD,
                    static_cast<Direction>(direction), x, y) &&
                tileCount < MAX_BREATH_TILES)
                tiles[tileCount++] = {static_cast<int8_t>(x),
                                      static_cast<int8_t>(y)};
    playMonsterBreathVisual(source.monsterID == MONSTER_CHIMERA
            ? ANIM_CHIMERA_BREATH : ANIM_GORGON_BREATH,
        source.x, source.y, direction, tiles, tileCount);
    return true;
}

BreathTargetResult resolveMonsterBreathTarget(const Entity& source,
    Entity& target, uint8_t direction, int saveRoll, int damageRoll)
{
    BreathTargetResult result{};
    if (!isBreathMonster(source) || !target.active ||
        target.character.state != STATE_ALIVE ||
        target.character.team == TEAM_NEUTRAL ||
        !isEntityInSpatialAbilityArea(source, target, ABILITY_CONE_OF_COLD,
            0, 0, static_cast<Direction>(direction))) return result;
    result.affected = true;
    const bool chimera = source.monsterID == MONSTER_CHIMERA;
    result.saved = saveRoll + getEntitySavingThrowBonus(target,
        chimera ? SAVE_REFLEX : SAVE_FORTITUDE) >=
        (chimera ? 17 : 21) +
        monsterVariantSpecialDCBonus(source.monsterVariant);
    if (chimera) {
        int damage = result.saved ? damageRoll / 2 : damageRoll;
        damage = applyEnergyMitigation(target.character, DAMAGE_FIRE, damage);
        damage = modifySupernaturalUndeadDamage(target, DAMAGE_FIRE,
            damage, true);
        result.damage = damage;
        if (damage > 0) {
            damageCharacter(target.character, damage);
            suppressEldritchHealing(target, DAMAGE_FIRE, damage);
            triggerEntityHitPose(target);
        }
    } else if (!result.saved &&
        !hasCondition(target.character, CONDITION_PETRIFICATION_IMMUNE) &&
        !hasCondition(target.character, CONDITION_FULL_PETRIFICATION)) {
        if (hasCondition(target.character, CONDITION_PARTIAL_PETRIFICATION)) {
            removeCondition(target.character, CONDITION_PARTIAL_PETRIFICATION);
            result.full = addCondition(target.character,
                CONDITION_FULL_PETRIFICATION, 21, 2);
        } else result.partial = addCondition(target.character,
            CONDITION_PARTIAL_PETRIFICATION, 21, 5);
    }
    return result;
}

ClassicNaturalAttackProfile classicNaturalAttackProfile(uint8_t monsterID,
    uint8_t strikeIndex)
{
    if (monsterID == MONSTER_GORGON)
        return {"Gore", 2, 6, false};
    switch (strikeIndex) {
        case 1: return {"Dragon Bite", 2, 6, false};
        case 2: return {"Goat Gore", 1, 8, false};
        case 3: return {"Claws", 1, 6, true};
        default: return {"Lion Bite", 1, 8, false};
    }
}

int gorgonGoreStrengthBonus(int strengthModifier)
{
    return strengthModifier * 3 / 2;
}

namespace {
int phaseDistanceAt(const Entity& spider, int x, int y,
                    const Entity& target)
{
    const int dx = footprintGap(x, getEntityTileWidth(spider),
        target.x, getEntityTileWidth(target));
    const int dy = footprintGap(y, getEntityTileHeight(spider),
        target.y, getEntityTileHeight(target));
    return dx > dy ? dx : dy;
}

void reachablePhaseTiles(int x, int y,
    bool reachable[ROOM_HEIGHT][ROOM_WIDTH])
{
    uint8_t queueX[ROOM_WIDTH * ROOM_HEIGHT] = {};
    uint8_t queueY[ROOM_WIDTH * ROOM_HEIGHT] = {};
    uint16_t head = 0, tail = 0;
    if (x < 0 || y < 0 || x >= ROOM_WIDTH || y >= ROOM_HEIGHT ||
        !isDungeonFloorTerrain(getActiveMapTile(x, y))) return;
    reachable[y][x] = true;
    queueX[tail] = static_cast<uint8_t>(x);
    queueY[tail++] = static_cast<uint8_t>(y);
    constexpr int8_t offsets[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    while (head < tail) {
        const int cx = queueX[head], cy = queueY[head++];
        for (const auto& offset : offsets) {
            const int nx = cx + offset[0], ny = cy + offset[1];
            if (nx < 0 || ny < 0 || nx >= ROOM_WIDTH || ny >= ROOM_HEIGHT ||
                reachable[ny][nx] ||
                !isDungeonFloorTerrain(getActiveMapTile(nx, ny))) continue;
            reachable[ny][nx] = true;
            queueX[tail] = static_cast<uint8_t>(nx);
            queueY[tail++] = static_cast<uint8_t>(ny);
        }
    }
}
}

bool canAnkhegAcidSpray(const Entity& source, const Entity& target)
{
    return source.monsterID == MONSTER_ANKHEG && source.monster != nullptr &&
           source.active && target.active &&
           source.character.state == STATE_ALIVE &&
           target.character.state == STATE_ALIVE &&
           source.character.team != target.character.team &&
           target.character.team != TEAM_NEUTRAL &&
           !source.turn.standardActionUsed &&
           getCombatDistanceTiles(source, target) >= 2 &&
           getCombatDistanceTiles(source, target) <= 4 &&
           hasLineOfSightBetweenFootprintsAt(
               source, source.x, source.y, target);
}

AnkhegSprayResult tryAnkhegAcidSpray(Entity& source, Entity& target,
                                    int attackRoll, int damageRoll)
{
    AnkhegSprayResult result{};
    if (!canAnkhegAcidSpray(source, target)) return result;

    result.attempted = true;
    source.turn.standardActionUsed = true;
    playAbilityProjectile(ANIM_ANKHEG_SPRAY, DAMAGE_ACID,
                          source.x, source.y, target.x, target.y);

    const int bonus = source.monster->baseAttack +
        getAbilityModifier(source.character, ABILITY_DEXTERITY) +
        getConditionAttackModifier(source.character);
    if (attackRoll == 1 ||
        (attackRoll != 20 &&
         attackRoll + bonus < getTouchArmorClass(target.character)))
        return result;

    result.hit = true;
    result.damage = applyEnergyMitigation(
        target.character, DAMAGE_ACID, damageRoll);
    if (result.damage > 0)
        damageCharacter(target.character, result.damage);

    if (!hasMapEffectAt(MAP_EFFECT_ACID_PUDDLE, target.x, target.y) &&
        hasMapEffectCapacity())
    {
        // The existing movement-cost path treats this as difficult ground.
        // The spray itself is the only acid damage application.
        MapEffect puddle{};
        puddle.active = true;
        puddle.type = MAP_EFFECT_ACID_PUDDLE;
        puddle.x = target.x;
        puddle.y = target.y;
        puddle.tileCount = 1;
        puddle.tiles[0].x = static_cast<int8_t>(target.x);
        puddle.tiles[0].y = static_cast<int8_t>(target.y);
        puddle.roundsRemaining = 2;
        puddle.expiresWithCombat = true;
        result.puddleCreated = addMapEffect(puddle) != nullptr;
    }
    return result;
}

bool canBasiliskGaze(const Entity& source, const Entity& target)
{
    return source.monsterID == MONSTER_BASILISK && source.monster != nullptr &&
        source.active && target.active &&
        source.character.state == STATE_ALIVE &&
        target.character.state == STATE_ALIVE &&
        source.character.team != target.character.team &&
        target.character.team != TEAM_NEUTRAL &&
        !source.turn.standardActionUsed &&
        !hasCondition(source.character, CONDITION_BASILISK_GAZE_COOLDOWN) &&
        !hasCondition(target.character, CONDITION_PETRIFICATION_IMMUNE) &&
        !hasCondition(target.character, CONDITION_FULL_PETRIFICATION) &&
        canSee(target) &&
        getCombatDistanceTiles(source, target) <= 4 &&
        hasLineOfSightBetweenFootprintsAt(source, source.x, source.y, target);
}

BasiliskGazeResult tryBasiliskGaze(Entity& source, Entity& target,
                                 int saveRoll)
{
    BasiliskGazeResult result{};
    if (!canBasiliskGaze(source, target)) return result;
    if (!addCondition(source.character,
        CONDITION_BASILISK_GAZE_COOLDOWN, 0, 4)) return result;
    result.attempted = true;
    source.turn.standardActionUsed = true;
    playAbilityProjectile(ANIM_PETRIFYING_GAZE, DAMAGE_NONE,
        source.x, source.y, target.x, target.y);
    if (saveRoll + getEntitySavingThrowBonus(target, SAVE_FORTITUDE) >=
        17 + monsterVariantSpecialDCBonus(source.monsterVariant)) {
        result.resisted = true;
        return result;
    }
    if (hasCondition(target.character, CONDITION_PARTIAL_PETRIFICATION)) {
        removeCondition(target.character, CONDITION_PARTIAL_PETRIFICATION);
        result.full = addCondition(target.character,
            CONDITION_FULL_PETRIFICATION, 0, 2);
    } else {
        result.partial = addCondition(target.character,
            CONDITION_PARTIAL_PETRIFICATION, 0, 3);
    }
    if (!result.full && !result.partial) result.resisted = true;
    return result;
}

PhaseShiftResult tryPhaseSpiderShift(Entity& spider, const Entity& target,
                                    uint32_t choiceRoll)
{
    PhaseShiftResult result{};
    if (gameState != GAME_DUNGEON || spider.monsterID !=
            MONSTER_PHASE_SPIDER || !spider.active || !target.active ||
        spider.character.state != STATE_ALIVE ||
        target.character.state != STATE_ALIVE ||
        spider.character.team == target.character.team ||
        spider.turn.moveActionUsed || spider.turn.movementRemaining == 0 ||
        hasCondition(spider.character, CONDITION_PHASE_SHIFT_COOLDOWN))
        return result;
    const int currentDistance = phaseDistanceAt(spider, spider.x, spider.y,
        target);
    if (currentDistance <= 1) return result; // bite first when adjacent

    bool reachable[ROOM_HEIGHT][ROOM_WIDTH] = {};
    reachablePhaseTiles(spider.x, spider.y, reachable);
    int bestScore = -32768, bestX = -1, bestY = -1;
    for (int dy = -PHASE_SHIFT_RANGE; dy <= PHASE_SHIFT_RANGE; ++dy)
        for (int dx = -PHASE_SHIFT_RANGE; dx <= PHASE_SHIFT_RANGE; ++dx) {
            const int x = spider.x + dx, y = spider.y + dy;
            if ((dx == 0 && dy == 0) || x < 0 || y < 0 ||
                x >= ROOM_WIDTH || y >= ROOM_HEIGHT ||
                !reachable[y][x] || !canMonsterMoveTo(&spider, x, y))
                continue;
            const int distance = phaseDistanceAt(spider, x, y, target);
            if (distance >= currentDistance) continue;
            int score = 100 - 25 * distance - (dx < 0 ? -dx : dx) -
                (dy < 0 ? -dy : dy);
            const bool caster = target.character.characterClass == CLASS_WIZARD ||
                target.character.characterClass == CLASS_CLERIC;
            if (caster && choiceRoll % 3 == 0) {
                const int fromTarget = target.x - spider.x;
                const int toTarget = x - target.x;
                if ((fromTarget > 0 && toTarget > 0) ||
                    (fromTarget < 0 && toTarget < 0)) score += 24;
            }
            score += static_cast<int>((choiceRoll + x * 7 + y * 3) % 3);
            if (score > bestScore) {
                bestScore = score;
                bestX = x;
                bestY = y;
            }
        }
    if (bestX < 0 || !addCondition(spider.character,
            CONDITION_PHASE_SHIFT_COOLDOWN, 0, 3)) return result;
    result.fromX = spider.x; result.fromY = spider.y;
    result.toX = static_cast<uint8_t>(bestX);
    result.toY = static_cast<uint8_t>(bestY);
    markEntityFootprintDirty(spider);
    spider.x = result.toX;
    spider.y = result.toY;
    spider.turn.moveActionUsed = true;
    spider.turn.movementRemaining = 0;
    triggerEntityActionPose(spider);
    markEntityFootprintDirty(spider);
    playAbilityProjectile(ANIM_PHASE_SHIFT, DAMAGE_NONE,
        result.fromX, result.fromY, result.toX, result.toY);
    result.shifted = true;
    return result;
}

namespace {
bool buletteChargePath(Entity& bulette, int destX, int destY)
{
    const int dx = destX - bulette.x, dy = destY - bulette.y;
    const int steps = (abs(dx) > abs(dy) ? abs(dx) : abs(dy));
    if (steps < 2 || steps > bulette.turn.movementRemaining) return false;
    for (int step = 1; step <= steps; ++step) {
        const int x = bulette.x + dx * step / steps;
        const int y = bulette.y + dy * step / steps;
        if (!canMonsterMoveTo(&bulette, x, y)) return false;
    }
    return true;
}
}

BuletteLeapResult tryBuletteLeap(Entity& bulette, const Entity& target,
                                int acrobaticsRoll)
{
    BuletteLeapResult result{};
    if (gameState != GAME_DUNGEON ||
        (bulette.monsterID != MONSTER_BULETTE &&
         bulette.monsterID != MONSTER_TARRASQUE) ||
        bulette.monster == nullptr ||
        !bulette.active || !target.active ||
        bulette.character.state != STATE_ALIVE ||
        target.character.state != STATE_ALIVE ||
        bulette.character.team == target.character.team ||
        bulette.turn.moveActionUsed || bulette.turn.standardActionUsed ||
        bulette.turn.movementRemaining < 2 ||
        hasCondition(bulette.character, CONDITION_BULETTE_LEAP_COOLDOWN))
        return result;
    const int currentDistance = phaseDistanceAt(bulette,
        bulette.x, bulette.y, target);
    if (currentDistance <= 1 || currentDistance > bulette.character.speed)
        return result;

    int leapX = -1, leapY = -1, chargeX = -1, chargeY = -1;
    int leapScore = 1000, chargeScore = 1000;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x) {
            if (phaseDistanceAt(bulette, x, y, target) != 1 ||
                !canMonsterMoveTo(&bulette, x, y)) continue;
            const int dx = abs(x - bulette.x), dy = abs(y - bulette.y);
            const int distance = dx > dy ? dx : dy;
            if (distance < 2 || distance > bulette.turn.movementRemaining ||
                distance > bulette.character.speed ||
                !hasLineOfSight(bulette.x + getEntityTileWidth(bulette)/2,
                    bulette.y + getEntityTileHeight(bulette)/2,
                    x + getEntityTileWidth(bulette)/2,
                    y + getEntityTileHeight(bulette)/2, true)) continue;
            const int score = distance * 4 + abs(x - target.x) +
                abs(y - target.y);
            if (score < leapScore) {
                leapScore = score; leapX = x; leapY = y;
            }
            if (score < chargeScore && buletteChargePath(bulette, x, y)) {
                chargeScore = score; chargeX = x; chargeY = y;
            }
        }
    if (leapX < 0 || !addCondition(bulette.character,
        CONDITION_BULETTE_LEAP_COOLDOWN, 0, 4)) return result;
    result.fromX = bulette.x; result.fromY = bulette.y;
    const bool leapSucceeded = acrobaticsRoll +
        bulette.monster->acrobaticsBonus >= 20;
    if (leapSucceeded || chargeX >= 0) {
        markEntityFootprintDirty(bulette);
        bulette.x = static_cast<uint8_t>(leapSucceeded ? leapX : chargeX);
        bulette.y = static_cast<uint8_t>(leapSucceeded ? leapY : chargeY);
        markEntityFootprintDirty(bulette);
        triggerEntityActionPose(bulette);
        result.toX = bulette.x; result.toY = bulette.y;
    }
    bulette.turn.moveActionUsed = true;
    bulette.turn.movementRemaining = 0;
    if (leapSucceeded) {
        bulette.turn.standardActionUsed = true;
        playAbilityProjectile(ANIM_BULETTE_LEAP, DAMAGE_NONE,
            result.fromX, result.fromY, result.toX, result.toY);
        result.outcome = BULETTE_LEAP_LANDED;
    } else if (chargeX >= 0) {
        ConditionModifiers charge{};
        charge.attackBonus = 2;
        charge.acBonus = -2;
        addCondition(bulette.character, CONDITION_BULETTE_CHARGING,
            charge, 1);
        result.outcome = BULETTE_LEAP_CHARGED;
    } else {
        bulette.turn.standardActionUsed = true;
        result.outcome = BULETTE_LEAP_FAILED;
    }
    return result;
}

int buletteSavageBiteDamage(int rolledTwoD8, int strengthModifier)
{
    // Pathfinder rounds down the 1.5x Strength contribution.
    const int scaled = strengthModifier >= 0
        ? strengthModifier * 3 / 2
        : (strengthModifier * 3 - 1) / 2;
    return rolledTwoD8 + scaled;
}

uint8_t manticoreSpikesRemaining(const Entity& manticore)
{
    if (manticore.monsterID == MONSTER_TARRASQUE) return 6;
    if (manticore.monsterID != MONSTER_MANTICORE) return 0;
    const Condition* reserve = getCondition(manticore.character,
        CONDITION_MANTICORE_SPIKES);
    return reserve != nullptr && reserve->value > 0
        ? static_cast<uint8_t>(reserve->value) : 0;
}

bool canManticoreSpikeTarget(const Entity& source, const Entity& target)
{
    const int distance = getCombatDistanceTiles(source, target);
    return (source.monsterID == MONSTER_MANTICORE ||
            source.monsterID == MONSTER_TARRASQUE) &&
        source.monster != nullptr &&
        source.active && target.active &&
        source.character.state == STATE_ALIVE &&
        target.character.state == STATE_ALIVE &&
        source.character.team != target.character.team &&
        target.character.team != TEAM_NEUTRAL &&
        distance >= 2 && distance <=
            (source.monsterID == MONSTER_TARRASQUE ? 12 : 6) &&
        canSee(source) &&
        hasLineOfSightBetweenFootprintsAt(source,source.x,source.y,target) &&
        getCoverBetween(source,target) != COVER_TOTAL;
}

uint8_t beginManticoreVolley(Entity& source, const Entity& firstTarget)
{
    if (source.turn.standardActionUsed ||
        (source.monsterID == MONSTER_MANTICORE &&
         hasCondition(source.character,
             CONDITION_MANTICORE_VOLLEY_COOLDOWN)) ||
        !canManticoreSpikeTarget(source,firstTarget)) return 0;
    Condition* reserve = getCondition(source.character,
        CONDITION_MANTICORE_SPIKES);
    if (source.monsterID == MONSTER_MANTICORE &&
        (reserve == nullptr || reserve->value <= 0 ||
         !addCondition(source.character,
             CONDITION_MANTICORE_VOLLEY_COOLDOWN,0,4))) return 0;
    const uint8_t count = source.monsterID == MONSTER_TARRASQUE ? 6 :
        reserve->value < 6 ? static_cast<uint8_t>(reserve->value) : 6;
    if (reserve != nullptr && source.monsterID == MONSTER_MANTICORE)
        reserve->value -= count;
    source.turn.standardActionUsed = true;
    triggerEntityActionPose(source);
    playManticoreVolleyVisual(source.x,source.y,firstTarget.x,
        firstTarget.y,nullptr,0);
    return count;
}

ManticoreSpikeResult resolveManticoreSpike(Entity& source,Entity& target,
    int attackRoll,int confirmationRoll,int damageRoll)
{
    ManticoreSpikeResult result{};
    if (!canManticoreSpikeTarget(source,target)) return result;
    result.attempted = true;
    const int bonus = source.monster->baseAttack +
        getAbilityModifier(source.character,ABILITY_DEXTERITY) +
        getConditionAttackModifier(source.character) -
        (source.monsterID == MONSTER_TARRASQUE ? 8 : 0) +
        getElevationAttackModifier(source, target);
    const int ac = supernaturalAttackTargetAC(source,target,
        getCoverArmorClassBonus(getCoverBetween(source,target)));
    const AttackRollResult attack = resolveAttackRoll(attackRoll,bonus,ac,
        20,false,confirmationRoll);
    if (!attack.hit) return result;
    result.hit = true;
    result.critical = attack.criticalConfirmed &&
        !isImmuneToCriticalHits(target);
    PhysicalDamageInput physical{};
    physical.rolledWeaponDamage = damageRoll;
    physical.abilityModifier = getAbilityModifier(source.character,
        ABILITY_STRENGTH);
    physical.conditionBonus = getConditionDamageModifier(source.character);
    physical.criticalMultiplier = source.monsterID == MONSTER_TARRASQUE ? 3 : 2;
    physical.criticalConfirmed = result.critical;
    int damage = calculatePhysicalWeaponDamage(physical);
    if (target.character.creatureType == CREATURE_SKELETON)
        damage = damage > 5 ? damage - 5 : 0;
    damage = mitigateUndeadBossPhysicalDamage(target,DAMAGE_PIERCING,
        damage,false);
    damage = mitigateTarrasquePhysicalDamage(target,DAMAGE_PIERCING,damage);
    damage = modifySupernaturalUndeadDamage(target,DAMAGE_PIERCING,
        damage,false);
    result.damage = damage > 0 ? damage : 0;
    if (result.damage > 0) {
        damageCharacter(target.character,result.damage);
        triggerEntityHitPose(target);
        if (target.character.health.currentHP <= 0) {
            target.character.health.currentHP = 0;
            target.character.state = target.type == ENTITY_PLAYER
                ? STATE_UNCONSCIOUS : STATE_DEAD;
        }
        markEntityFootprintDirty(target);
    }
    return result;
}
