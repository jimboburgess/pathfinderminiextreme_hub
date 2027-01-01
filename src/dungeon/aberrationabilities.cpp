#include "aberrationabilities.h"

#include <cstdlib>
#include <cstdio>

#include "characters/conditions.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/monstervariants.h"
#include "map/activemap.h"
#include "map/mapeffects.h"
#include "map/movement.h"
#include "graphics/display.h"

namespace {
bool failedSave(const Entity& target, SaveType save, int dc, int roll) {
    return roll != 20 && (roll == 1 ||
        roll + getEntitySavingThrowBonus(target, save) < dc);
}

bool hostileLiving(const Entity& source, const Entity& target) {
    return source.active && target.active &&
        source.character.state == STATE_ALIVE &&
        target.character.state == STATE_ALIVE &&
        source.character.team != target.character.team &&
        target.character.team != TEAM_NEUTRAL;
}

int entitySlot(const Entity& entity) {
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    if (!entities) return -1;
    for (uint8_t i = 0; i < count; ++i)
        if (&entities[i] == &entity) return i;
    return -1;
}

bool holdsAnother(const Entity& source) {
    const int slot = entitySlot(source);
    if (slot < 0) return true;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; i < count; ++i) {
        const Condition* grab = getCondition(entities[i].character,
            CONDITION_ABERRATION_GRABBED);
        if (grab && grab->value == slot + 1 &&
            getValidGrabber(entities[i]) == &source) return true;
    }
    return false;
}
}

Entity* getValidGrabber(Entity& victim) {
    const Condition* grab = getCondition(victim.character,
        CONDITION_ABERRATION_GRABBED);
    if (!grab) return nullptr;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    const int slot = grab->value - 1;
    if (entities && slot >= 0 && slot < count &&
        entities[slot].active &&
        entities[slot].character.state == STATE_ALIVE &&
        canCharacterAct(entities[slot].character) &&
        entities[slot].character.team != victim.character.team &&
        getCombatDistanceTiles(entities[slot], victim) <= 2 &&
        hasLineOfSightBetweenFootprintsAt(entities[slot],
            entities[slot].x, entities[slot].y, victim))
        return &entities[slot];
    removeCondition(victim.character, CONDITION_ABERRATION_GRABBED);
    return nullptr;
}

bool canEscapeAberrationGrab(const Entity& victim) {
    return hasCondition(victim.character, CONDITION_ABERRATION_GRABBED);
}

bool attemptEscapeAberrationGrab(Entity& victim, int total) {
    Entity* source = getValidGrabber(victim);
    if (!source) return true;
    const int dc = 10 + getMonsterVariantBAB(*source->monster,
        source->monsterVariant) +
        getAbilityModifier(source->character, ABILITY_STRENGTH);
    if (total < dc) return false;
    removeCondition(victim.character, CONDITION_ABERRATION_GRABBED);
    return true;
}

void releaseAberrationGrabsFrom(Entity& grabber) {
    const int slot = entitySlot(grabber);
    if (slot < 0) return;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; i < count; ++i) {
        const Condition* grab = getCondition(entities[i].character,
            CONDITION_ABERRATION_GRABBED);
        if (grab && grab->value == slot + 1)
            removeCondition(entities[i].character,
                CONDITION_ABERRATION_GRABBED);
    }
}

AberrationEffect resolveAberrationContact(Entity& attacker, Entity& target,
    int damagingHit, bool biteAttack, int saveRoll, int grabRoll) {
    if (damagingHit <= 0 || !hostileLiving(attacker, target))
        return ABERRATION_NONE;
    ConditionType condition = CONDITION_NONE;
    int dc = 0, rounds = 0;
    const int variantDC = monsterVariantSpecialDCBonus(
        attacker.monsterVariant);
    if (attacker.monsterID == MONSTER_CARRION_CRAWLER && !biteAttack) {
        condition = CONDITION_PARALYZED; dc = 16 + variantDC;
        rounds = rollDie(3);
    } else if (attacker.monsterID == MONSTER_OTYUGH && biteAttack) {
        condition = CONDITION_SICKENED; dc = 17 + variantDC; rounds = 4;
    } else if ((attacker.monsterID == MONSTER_OTYUGH ||
                attacker.monsterID == MONSTER_CHOKER ||
                attacker.monsterID == MONSTER_CHUUL ||
                attacker.monsterID == MONSTER_OWLBEAR ||
                attacker.monsterID == MONSTER_MIMIC ||
                attacker.monsterID == MONSTER_CLOAKER ||
                attacker.monsterID == MONSTER_ANCIENT_ABOLETH ||
                attacker.monsterID == MONSTER_ELDRITCH_HORROR) &&
               !biteAttack ||
               (attacker.monsterID == MONSTER_TARRASQUE && biteAttack)) {
        const Entity* existing = getValidGrabber(target);
        if (existing && existing != &attacker) return ABERRATION_NONE;
        if (!existing && (hasCondition(target.character,
            CONDITION_ABERRATION_GRABBED) || holdsAnother(attacker)))
            return ABERRATION_NONE;
        const int slot = entitySlot(attacker);
        if (slot < 0) return ABERRATION_NONE;
        if (existing == &attacker) {
            if (attacker.monsterID != MONSTER_CHUUL ||
                !canReceiveCondition(target.character, CONDITION_PARALYZED) ||
                hasCondition(target.character, CONDITION_PARALYZED))
                return ABERRATION_NONE;
            if (!failedSave(target, SAVE_FORTITUDE,
                19 + variantDC, saveRoll))
                return ABERRATION_RESISTED;
            return addCondition(target.character, CONDITION_PARALYZED,
                0, rollDie(3)) ? ABERRATION_GRABBED_PARALYZED :
                ABERRATION_NONE;
        }
        const int defense = 10 + getAbilityModifier(target.character,
            ABILITY_STRENGTH) + getAbilityModifier(target.character,
            ABILITY_DEXTERITY);
        if (grabRoll == 1 || (grabRoll != 20 &&
            grabRoll + getMonsterVariantBAB(*attacker.monster,
                attacker.monsterVariant) +
                getAbilityModifier(attacker.character, ABILITY_STRENGTH) <
                defense)) return ABERRATION_RESISTED;
        if (!addCondition(target.character, CONDITION_ABERRATION_GRABBED,
            slot + 1, 0)) return ABERRATION_NONE;
        if (attacker.monsterID == MONSTER_CHUUL &&
            canReceiveCondition(target.character, CONDITION_PARALYZED) &&
            !hasCondition(target.character, CONDITION_PARALYZED) &&
            failedSave(target, SAVE_FORTITUDE, 19 + variantDC, saveRoll) &&
            addCondition(target.character, CONDITION_PARALYZED,
                0, rollDie(3))) return ABERRATION_GRABBED_PARALYZED;
        return ABERRATION_APPLIED;
    }
    if (condition == CONDITION_NONE ||
        !canReceiveCondition(target.character, condition) ||
        hasCondition(target.character, condition)) return ABERRATION_NONE;
    if (!failedSave(target, SAVE_FORTITUDE, dc, saveRoll))
        return ABERRATION_RESISTED;
    return addCondition(target.character, condition, 0, rounds)
        ? ABERRATION_APPLIED : ABERRATION_NONE;
}

AberrationEffect resolveGibbering(Entity& source, Entity& target,
    uint8_t sourceSlot, int saveRoll) {
    if ((source.monsterID != MONSTER_GIBBERING_MOUTHER &&
         source.monsterID != MONSTER_ELDRITCH_HORROR) ||
        sourceSlot >= 16 || !hostileLiving(source, target) ||
        getCombatDistanceTiles(source, target) > 2 ||
        !canReceiveCondition(target.character, CONDITION_CONFUSED) ||
        (source.monsterID==MONSTER_ELDRITCH_HORROR &&
         hasCondition(target.character,CONDITION_FRIGHTENED)))
        return ABERRATION_NONE;
    const Condition* resolved = getCondition(target.character,
        CONDITION_GIBBERING_RESOLVED);
    const uint16_t mask = resolved ?
        static_cast<uint16_t>(resolved->value) : 0;
    if (mask & (1u << sourceSlot)) return ABERRATION_NONE;
    // One attempt per source per encounter prevents indefinite refreshes.
    if (!addCondition(target.character, CONDITION_GIBBERING_RESOLVED,
        mask | (1u << sourceSlot), 0)) return ABERRATION_NONE;
    const int dc=(source.monsterID==MONSTER_ELDRITCH_HORROR ? 26 : 14) +
        monsterVariantSpecialDCBonus(source.monsterVariant);
    if (!failedSave(target, SAVE_WILL, dc, saveRoll))
        return ABERRATION_RESISTED;
    if (hasCondition(target.character, CONDITION_CONFUSED) ||
        (source.monsterID==MONSTER_ELDRITCH_HORROR &&
         hasCondition(target.character,CONDITION_FRIGHTENED)))
        return ABERRATION_NONE;
    return addCondition(target.character, CONDITION_CONFUSED, 0, rollDie(3))
        ? ABERRATION_APPLIED : ABERRATION_NONE;
}

AberrationEffect resolveEldritchTerror(Entity& source, Entity& target,
    uint8_t sourceSlot, int saveRoll) {
    if(source.monsterID!=MONSTER_ELDRITCH_HORROR || sourceSlot>=16 ||
       !hostileLiving(source,target) ||
       getCombatDistanceTiles(source,target)>3 ||
       !canReceiveCondition(target.character,CONDITION_FRIGHTENED) ||
       hasCondition(target.character,CONDITION_FRIGHTENED))
        return ABERRATION_NONE;
    const Condition* prior=getCondition(target.character,
        CONDITION_ELDRITCH_TERROR_RESOLVED);
    const uint16_t mask=prior ? static_cast<uint16_t>(prior->value) : 0;
    if(mask & (1u<<sourceSlot)) return ABERRATION_NONE;
    if(!addCondition(target.character,CONDITION_ELDRITCH_TERROR_RESOLVED,
        mask | (1u<<sourceSlot),0)) return ABERRATION_NONE;
    if(!failedSave(target,SAVE_WILL,28,saveRoll))
        return ABERRATION_RESISTED;
    return addCondition(target.character,CONDITION_FRIGHTENED,0,
        rollDie(3)) ? ABERRATION_APPLIED : ABERRATION_NONE;
}

int beginEldritchHorrorTurn(Entity& source) {
    if(source.monsterID!=MONSTER_ELDRITCH_HORROR || !source.active ||
       source.character.state!=STATE_ALIVE ||
       source.character.health.currentHP<=0) return 0;
    const bool suppressed=removeCondition(source.character,
        CONDITION_VAMPIRE_HEAL_SUPPRESSED);
    return suppressed ? 0 : healCharacter(source.character,10);
}

void suppressEldritchHealing(Entity& target, DamageType type, int damage) {
    if(target.monsterID==MONSTER_ELDRITCH_HORROR && target.active &&
       target.character.state==STATE_ALIVE && damage>0 &&
       (type==DAMAGE_FIRE || type==DAMAGE_ACID))
        addCondition(target.character,CONDITION_VAMPIRE_HEAL_SUPPRESSED,
            0,0);
}

int applyAberrationConstriction(Entity& grabber) {
    if (grabber.monsterID != MONSTER_CHOKER &&
        grabber.monsterID != MONSTER_OTYUGH &&
        grabber.monsterID != MONSTER_CHUUL &&
        grabber.monsterID != MONSTER_OWLBEAR &&
        grabber.monsterID != MONSTER_MIMIC &&
        grabber.monsterID != MONSTER_CLOAKER &&
        grabber.monsterID != MONSTER_ANCIENT_ABOLETH &&
        grabber.monsterID != MONSTER_ELDRITCH_HORROR) return 0;
    const int slot = entitySlot(grabber);
    if (slot < 0 || grabber.character.state != STATE_ALIVE) return 0;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; i < count; ++i) {
        Entity& victim = entities[i];
        const Condition* grab = getCondition(victim.character,
            CONDITION_ABERRATION_GRABBED);
        if (!grab || grab->value != slot + 1 || !victim.active ||
            victim.character.state != STATE_ALIVE ||
            getValidGrabber(victim) != &grabber) continue;
        const bool highBoss=grabber.monsterID==MONSTER_ANCIENT_ABOLETH ||
            grabber.monsterID==MONSTER_ELDRITCH_HORROR;
        const int dice=grabber.monsterID==MONSTER_ANCIENT_ABOLETH ? 2 :
            grabber.monsterID==MONSTER_ELDRITCH_HORROR ? 3 : 1;
        const int sides=highBoss || grabber.monsterID==MONSTER_OTYUGH ? 6 : 4;
        const int damage = rollDice(dice, sides) +
            monsterVariantSpecialDCBonus(grabber.monsterVariant) +
            (grabber.monsterID == MONSTER_CLOAKER ? 0 :
                getAbilityModifier(grabber.character, ABILITY_STRENGTH));
        const int dealt = damage > 0 ? damage : 1;
        damageCharacter(victim.character, dealt);
        if (victim.character.health.currentHP <= 0)
            removeCondition(victim.character,
                CONDITION_ABERRATION_GRABBED);
        return dealt;
    }
    return 0;
}

int tryMoutherAcidSpit(Entity& source, Entity& target, int attackRoll,
    int damageRoll) {
    if (source.monsterID != MONSTER_GIBBERING_MOUTHER ||
        source.turn.standardActionUsed || !hostileLiving(source, target) ||
        getCombatDistanceTiles(source, target) > 4 ||
        !hasLineOfSightBetweenFootprintsAt(source,source.x,source.y,target) ||
        getCoverBetween(source, target) == COVER_TOTAL)
        return -1;
    source.turn.standardActionUsed = true;
    const int bonus = getMonsterVariantBAB(*source.monster,
        source.monsterVariant) +
        getAbilityModifier(source.character, ABILITY_DEXTERITY) +
        getConditionAttackModifier(source.character) +
        getElevationAttackModifier(source, target);
    if (attackRoll == 1 || (attackRoll != 20 && attackRoll + bonus <
        getTouchArmorClass(target.character) +
        getCoverArmorClassBonus(getCoverBetween(source, target)))) return 0;
    const int dealt = applyEnergyMitigation(target.character, DAMAGE_ACID,
        damageRoll + monsterVariantSpecialDCBonus(source.monsterVariant));
    damageCharacter(target.character, dealt);
    return dealt;
}

bool tryMoutherGround(Entity& source) {
    if (source.monsterID != MONSTER_GIBBERING_MOUTHER ||
        source.turn.standardActionUsed ||
        hasCondition(source.character, CONDITION_MOUTHER_GROUND_USED) ||
        !hasMapEffectCapacity()) return false;
    MapEffect effect{};
    effect.active = true;
    effect.type = MAP_EFFECT_CHURNED_GROUND;
    effect.x = source.x; effect.y = source.y; effect.radius = 2;
    effect.roundsRemaining = 3;
    effect.expiresWithCombat = true;
    if (!addMapEffect(effect)) return false;
    addCondition(source.character, CONDITION_MOUTHER_GROUND_USED, 0, 0);
    source.turn.standardActionUsed = true;
    return true;
}

int tryCloakerMoan(Entity& source, Entity* entities, uint8_t count) {
    if (source.monsterID != MONSTER_CLOAKER || !entities ||
        source.character.state != STATE_ALIVE ||
        source.turn.standardActionUsed ||
        hasCondition(source.character, CONDITION_CLOAKER_MOAN_USED))
        return -1;
    bool eligible = false;
    for (uint8_t i = 0; i < count; ++i)
        if (hostileLiving(source, entities[i]) &&
            getCombatDistanceTiles(source, entities[i]) <= 3 &&
            canReceiveCondition(entities[i].character,
                CONDITION_FRIGHTENED))
            eligible = true;
    if (!eligible || !addCondition(source.character,
        CONDITION_CLOAKER_MOAN_USED, 0, 0)) return -1;
    source.turn.standardActionUsed = true;
    int affected = 0;
    for (uint8_t i = 0; i < count; ++i) {
        Entity& victim = entities[i];
        if (!hostileLiving(source, victim) ||
            getCombatDistanceTiles(source, victim) > 3 ||
            !canReceiveCondition(victim.character,
                CONDITION_FRIGHTENED) ||
            hasCondition(victim.character, CONDITION_FRIGHTENED))
            continue;
        if (failedSave(victim, SAVE_WILL,
            17 + monsterVariantSpecialDCBonus(source.monsterVariant),
            rollDie(20)) &&
            addCondition(victim.character, CONDITION_FRIGHTENED,
                0, rollDie(3))) ++affected;
    }
    return affected;
}

namespace {
bool canUseIntellectPower(const Entity& source, const Entity& target) {
    return (source.monsterID == MONSTER_INTELLECT_DEVOURER ||
            source.monsterID == MONSTER_ANCIENT_ABOLETH ||
            source.monsterID == MONSTER_ELDRITCH_HORROR) &&
        !source.turn.standardActionUsed &&
        hostileLiving(source, target) &&
        canReceiveCondition(target.character, CONDITION_CONFUSED) &&
        getCombatDistanceTiles(source, target) <= 4 &&
        hasLineOfSightBetweenFootprintsAt(source, source.x, source.y,
            target);
}
}

int tryIntellectMentalAssault(Entity& source, Entity& target,
    int saveRoll, int damageRoll) {
    if (!canUseIntellectPower(source, target) ||
        hasCondition(source.character,
            CONDITION_DEVOURER_ASSAULT_COOLDOWN) ||
        !addCondition(source.character,
            CONDITION_DEVOURER_ASSAULT_COOLDOWN, 0,
            source.monsterID==MONSTER_ELDRITCH_HORROR ? 3 : 2))
        return -1;
    source.turn.standardActionUsed = true;
    const int dc=(source.monsterID==MONSTER_ANCIENT_ABOLETH ? 26 :
        source.monsterID==MONSTER_ELDRITCH_HORROR ? 28 : 20) +
        monsterVariantSpecialDCBonus(source.monsterVariant);
    const bool failed = failedSave(target, SAVE_WILL, dc, saveRoll);
    if(source.monsterID!=MONSTER_INTELLECT_DEVOURER)
        playAbilityProjectile(ANIM_ABOLETH_PSYCHIC,DAMAGE_SONIC,
            source.x,source.y,target.x,target.y);
    const int scaledDamage = damageRoll +
        rollDice(monsterVariantSpecialDCBonus(source.monsterVariant), 6);
    const int dealt = failed ? scaledDamage : scaledDamage / 2;
    if (failed && !hasCondition(target.character,
        CONDITION_MENTAL_IMPAIRMENT))
        addCondition(target.character, CONDITION_MENTAL_IMPAIRMENT,
            0, 3);
    damageCharacter(target.character, dealt);
    return dealt;
}

int tryIntellectMindControl(Entity& source, Entity& target,
    int saveRoll) {
    if (source.monsterID!=MONSTER_INTELLECT_DEVOURER ||
        !canUseIntellectPower(source, target) ||
        hasCondition(source.character, CONDITION_DEVOURER_CONTROL_USED) ||
        !addCondition(source.character,
            CONDITION_DEVOURER_CONTROL_USED, 0, 0))
        return -1;
    source.turn.standardActionUsed = true;
    if (!failedSave(target, SAVE_WILL, 20, saveRoll))
        return 0;
    if (hasCondition(target.character, CONDITION_CONFUSED))
        return 0;
    return addCondition(target.character, CONDITION_CONFUSED, 0, 1)
        ? 1 : 0;
}

bool isAbolethImage(const Entity& entity) {
    return entity.active && entity.type == ENTITY_MONSTER &&
        (entity.monsterID == MONSTER_ABOLETH ||
         entity.monsterID == MONSTER_ANCIENT_ABOLETH) &&
        hasCondition(entity.character, CONDITION_ABOLETH_IMAGE);
}

int tryAbolethDomination(Entity& source, Entity& target, int saveRoll) {
    if ((source.monsterID != MONSTER_ABOLETH &&
         source.monsterID != MONSTER_ANCIENT_ABOLETH) ||
        isAbolethImage(source) ||
        source.turn.standardActionUsed || !hostileLiving(source,target) ||
        target.type != ENTITY_PLAYER ||
        !canReceiveCondition(target.character,CONDITION_CONFUSED) ||
        hasCondition(target.character,CONDITION_ABOLETH_DOMINATION_IMMUNE) ||
        hasCondition(target.character,CONDITION_ABOLETH_DOMINATED) ||
        hasCondition(source.character,CONDITION_ABOLETH_DOMINATION_COOLDOWN) ||
        getCombatDistanceTiles(source,target)>5 ||
        !hasLineOfSightBetweenFootprintsAt(source,source.x,source.y,target))
        return -1;
    if (!addCondition(source.character,
        CONDITION_ABOLETH_DOMINATION_COOLDOWN,0,4)) return -1;
    source.turn.standardActionUsed=true;
    playAbilityProjectile(ANIM_ABOLETH_PSYCHIC,DAMAGE_SONIC,
        source.x,source.y,target.x,target.y);
    const int dc=source.monsterID==MONSTER_ANCIENT_ABOLETH ? 26 : 22;
    if (!failedSave(target,SAVE_WILL,dc,saveRoll) ||
        !addCondition(target.character,CONDITION_ABOLETH_DOMINATED,0,2))
        return 0;
    return 1;
}

int tryAbolethIllusions(Entity& source) {
    if ((source.monsterID != MONSTER_ABOLETH &&
         source.monsterID != MONSTER_ANCIENT_ABOLETH) ||
        isAbolethImage(source) ||
        !source.active || source.character.state != STATE_ALIVE ||
        source.turn.standardActionUsed ||
        hasCondition(source.character,CONDITION_ABOLETH_ILLUSIONS_USED))
        return 0;
    uint8_t count=0;
    Entity* entities=getActiveMapEntities(count);
    if (!entities || entities != dungeon.entities) return 0;
    const int desired=source.monsterID==MONSTER_ANCIENT_ABOLETH ? 3 : 2;
    int xs[3]={-1,-1,-1}, ys[3]={-1,-1,-1}, found=0;
    for (int radius=2; radius<=4 && found<desired; ++radius)
        for (int dy=-radius; dy<=radius && found<desired; ++dy)
            for (int dx=-radius; dx<=radius && found<desired; ++dx) {
                if (abs(dx)!=radius && abs(dy)!=radius) continue;
                const int x=source.x+dx, y=source.y+dy;
                if (!isInsideActiveMap(x,y) ||
                    !isInsideActiveMap(x+1,y+1)) continue;
                bool overlaps=false;
                for(int j=0;j<found;++j)
                    if(abs(x-xs[j])<2 && abs(y-ys[j])<2)
                        overlaps=true;
                if(overlaps) continue;
                bool available=true;
                for(int oy=0;oy<2;++oy)for(int ox=0;ox<2;++ox)
                    if (!isDungeonFloorTerrain(getActiveMapTile(x+ox,y+oy)) ||
                        getEntityAt(entities,count,x+ox,y+oy))
                        available=false;
                if (available) {xs[found]=x;ys[found]=y;++found;}
            }
    if (found!=desired) return 0;
    Entity* images[3]{};
    for (int i=0;i<desired;++i) {
        images[i]=spawnMonster(entities,dungeon.entityCount,
            source.monsterID,xs[i],ys[i]);
        if (!images[i] || !addCondition(images[i]->character,
                CONDITION_ABOLETH_IMAGE,0,4)) {
            for(int j=0;j<=i;++j) if(images[j]) removeEntity(*images[j]);
            return 0;
        }
        images[i]->character.health.maxHP=1;
        images[i]->character.health.currentHP=1;
        images[i]->revealedToPlayer=true;
        images[i]->visibleToPlayer=true;
    }
    if (!addCondition(source.character,CONDITION_ABOLETH_ILLUSIONS_USED,0,0)) {
        for(Entity* image:images) if(image) removeEntity(*image);
        return 0;
    }
    source.turn.standardActionUsed=true;
    AreaFlashTile tiles[3]{};
    for(int i=0;i<desired;++i) {
        tiles[i].x=static_cast<int8_t>(xs[i]);
        tiles[i].y=static_cast<int8_t>(ys[i]);
    }
    playAreaDamageFlash(DAMAGE_FORCE,tiles,desired);
    backgroundNeedsRedraw=true;
    needsRedraw=true;
    return desired;
}

void ageAbolethIllusions(Entity& source) {
    if ((source.monsterID!=MONSTER_ABOLETH &&
         source.monsterID!=MONSTER_ANCIENT_ABOLETH) ||
        isAbolethImage(source)) return;
    uint8_t count=0; Entity* entities=getActiveMapEntities(count);
    for(uint8_t i=0;entities&&i<count;++i) {
        Entity& image=entities[i];
        if (!isAbolethImage(image)) continue;
        Condition* marker=getCondition(image.character,CONDITION_ABOLETH_IMAGE);
        if (marker && marker->roundsRemaining>0 &&
            --marker->roundsRemaining==0) {
            markEntityFootprintDirty(image);
            removeEntity(image);
        }
    }
}

void clearAbolethIllusions(Entity& source) {
    if ((source.monsterID!=MONSTER_ABOLETH &&
         source.monsterID!=MONSTER_ANCIENT_ABOLETH) ||
        isAbolethImage(source)) return;
    uint8_t count=0; Entity* entities=getActiveMapEntities(count);
    for(uint8_t i=0;entities&&i<count;++i)
        if(isAbolethImage(entities[i])) {
            markEntityFootprintDirty(entities[i]);
            removeEntity(entities[i]);
        }
}

void pruneAbolethIllusions() {
    uint8_t count=0; Entity* entities=getActiveMapEntities(count);
    bool living=false;
    for(uint8_t i=0;entities&&i<count;++i)
        if((entities[i].monsterID==MONSTER_ABOLETH ||
            entities[i].monsterID==MONSTER_ANCIENT_ABOLETH) &&
            !isAbolethImage(entities[i]) && entities[i].active &&
            entities[i].character.state==STATE_ALIVE) living=true;
    for(uint8_t i=0;entities&&i<count;++i)
        if(isAbolethImage(entities[i]) &&
            (!living || entities[i].character.state!=STATE_ALIVE)) {
            markEntityFootprintDirty(entities[i]);
            removeEntity(entities[i]);
        }
}

bool resolveAbolethDominatedTurn(Entity& victim) {
    if (!hasCondition(victim.character,CONDITION_ABOLETH_DOMINATED))
        return false;
    removeCondition(victim.character,CONDITION_ABOLETH_DOMINATED);
    addCondition(victim.character,CONDITION_ABOLETH_DOMINATION_IMMUNE,0,0);
    uint8_t count=0; Entity* entities=getActiveMapEntities(count);
    Entity* source=nullptr;
    for(uint8_t i=0;entities&&i<count;++i)
        if((entities[i].monsterID==MONSTER_ABOLETH ||
            entities[i].monsterID==MONSTER_ANCIENT_ABOLETH) &&
            !isAbolethImage(entities[i]) && entities[i].active &&
            entities[i].character.state==STATE_ALIVE) {source=&entities[i];break;}
    if(source) {
        const int dx=source->x>victim.x?1:source->x<victim.x?-1:0;
        const int dy=source->y>victim.y?1:source->y<victim.y?-1:0;
        const int x=victim.x+dx,y=victim.y+dy;
        if (isInsideActiveMap(x,y) &&
            isDungeonFloorTerrain(getActiveMapTile(x,y)) &&
            !getEntityAt(entities,count,x,y)) {
            markEntityFootprintDirty(victim);
            victim.x=x; victim.y=y;
            markEntityFootprintDirty(victim);
        }
    }
    victim.turn.moveActionUsed=true;
    victim.turn.standardActionUsed=true;
    victim.turn.movementRemaining=0;
    return true;
}

int attemptDismissAbolethIllusions(Entity& actor, int willRoll) {
    if (!actor.active || actor.character.state!=STATE_ALIVE ||
        actor.turn.standardActionUsed) return -1;
    uint8_t count=0; Entity* entities=getActiveMapEntities(count);
    bool visible=false;
    for(uint8_t i=0;entities&&i<count;++i)
        if(isAbolethImage(entities[i]) &&
            hasLineOfSightBetweenFootprintsAt(actor,actor.x,actor.y,
                entities[i])) {visible=true;break;}
    if(!visible) return -1;
    actor.turn.standardActionUsed=true;
    int dc=20;
    for(uint8_t i=0;entities&&i<count;++i)
        if(isAbolethImage(entities[i]) &&
           entities[i].monsterID==MONSTER_ANCIENT_ABOLETH) dc=25;
    if(willRoll!=20 && (willRoll==1 ||
        willRoll+getEntitySavingThrowBonus(actor,SAVE_WILL)<dc)) return 0;
    int dismissed=0;
    for(uint8_t i=0;entities&&i<count;++i)
        if(isAbolethImage(entities[i])) {
            playAbilityImpactFlash(IMPACT_CONDITION,DAMAGE_FORCE,
                entities[i].x,entities[i].y);
            markEntityFootprintDirty(entities[i]);
            removeEntity(entities[i]);
            ++dismissed;
        }
    return dismissed;
}

const char* beholderRayName(BeholderRay ray) {
    switch (ray) {
        case BEHOLDER_FEAR: return "Fear Ray";
        case BEHOLDER_PARALYSIS: return "Paralysis Ray";
        case BEHOLDER_SLOW: return "Slow Ray";
        case BEHOLDER_ENERVATION: return "Enervation Ray";
        case BEHOLDER_DISINTEGRATION: return "Disintegration Ray";
        case BEHOLDER_FORCE: return "Force Ray";
        default: return "Eye Ray";
    }
}

void faceBeholderAntimagic(Entity& beholder) {
    if ((beholder.monsterID != MONSTER_BEHOLDER &&
         beholder.monsterID != MONSTER_ELDER_BEHOLDER) || !beholder.active ||
        beholder.character.state != STATE_ALIVE) return;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    const int originX = beholder.x + 1, originY = beholder.y + 1;
    const Entity* best = nullptr;
    int bestScore = -100000;
    for (uint8_t i = 0; entities && i < count; ++i) {
        const Entity& candidate = entities[i];
        if (!hostileLiving(beholder, candidate)) continue;
        const int dx = static_cast<int>(candidate.x) - originX;
        const int dy = static_cast<int>(candidate.y) - originY;
        const int distance = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        const bool caster = candidate.type == ENTITY_PLAYER
            ? candidate.character.characterClass == CLASS_WIZARD ||
              candidate.character.characterClass == CLASS_CLERIC
            : candidate.monster && candidate.monster->maxMP > 0;
        const int score = (caster ? 1000 : 0) - distance;
        if (score > bestScore) { best = &candidate; bestScore = score; }
    }
    if (!best) return;
    const int dx = static_cast<int>(best->x) - originX;
    const int dy = static_cast<int>(best->y) - originY;
    const int facing = abs(dx) >= abs(dy)
        ? (dx >= 0 ? 1 : 3) : (dy >= 0 ? 2 : 0);
    addCondition(beholder.character,
        CONDITION_BEHOLDER_ANTIMAGIC_FACING, facing, 0);
    backgroundNeedsRedraw = true;
    redrawType = REDRAW_FULL;
    needsRedraw = true;
}

bool isTileInBeholderAntimagic(const Entity& beholder, int x, int y) {
    if ((beholder.monsterID != MONSTER_BEHOLDER &&
         beholder.monsterID != MONSTER_ELDER_BEHOLDER) || !beholder.active ||
        beholder.character.state != STATE_ALIVE || !isInsideActiveMap(x,y))
        return false;
    const Condition* facing = getCondition(beholder.character,
        CONDITION_BEHOLDER_ANTIMAGIC_FACING);
    if (!facing) return false;
    const int ox = beholder.x + 1, oy = beholder.y + 1;
    const int dx = x - ox, dy = y - oy;
    int forward = 0, side = 0;
    switch (facing->value) {
        case 0: forward = -dy; side = dx; break;
        case 1: forward = dx; side = dy; break;
        case 2: forward = dy; side = dx; break;
        case 3: forward = -dx; side = dy; break;
        default: return false;
    }
    const int range = beholder.monsterID == MONSTER_ELDER_BEHOLDER ? 8 : 6;
    return forward > 0 && forward <= range && abs(side) <= forward &&
        !isTileBlockingSight(getActiveMapTile(x,y)) &&
        getActiveMapTile(x,y) != TILE_DOOR &&
        hasLineOfSight(ox, oy, x, y, true);
}

bool isEntityInBeholderAntimagic(const Entity& target) {
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; entities && i < count; ++i) {
        const Entity& beholder = entities[i];
        if (beholder.monsterID != MONSTER_BEHOLDER &&
            beholder.monsterID != MONSTER_ELDER_BEHOLDER) continue;
        const int width = target.spriteWidth > SPRITE_W ? 2 : 1;
        const int height = target.spriteHeight > SPRITE_H ? 2 : 1;
        for (int y = target.y; y < target.y + height; ++y)
            for (int x = target.x; x < target.x + width; ++x)
                if (isTileInBeholderAntimagic(beholder, x, y)) return true;
    }
    return false;
}

bool isCharacterInBeholderAntimagic(const Character& character) {
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; entities && i < count; ++i)
        if (&entities[i].character == &character)
            return isEntityInBeholderAntimagic(entities[i]);
    return false;
}

int getEffectiveWeaponDamageBonus(const Character& attacker,
    const ItemInstance& weapon) {
    return isCharacterInBeholderAntimagic(attacker)
        ? 0 : getItemWeaponDamageBonus(weapon);
}

int getEffectiveWeaponAttackBonus(const Character& attacker,
    const ItemInstance& weapon) {
    if (!isCharacterInBeholderAntimagic(attacker))
        return getItemWeaponAttackBonus(weapon);
    ItemInstance mundane = weapon;
    mundane.enhancementBonus = 0;
    return getItemWeaponAttackBonus(mundane);
}

void formatBeholderRayMessage(const BeholderRayResult& result,
    char* buffer, size_t size, const char* actorName) {
    if (!buffer || size==0) return;
    if (!result.cast) { buffer[0]='\0'; return; }
    if (result.ray==BEHOLDER_FORCE ||
        result.ray==BEHOLDER_DISINTEGRATION)
        snprintf(buffer,size,"%s uses %s! %d magical damage%s",
            actorName,beholderRayName(result.ray),result.damage,
            result.saved ? " (save halves)." : ".");
    else
        snprintf(buffer,size,"%s uses %s! Target %s.",
            actorName,beholderRayName(result.ray),
            result.saved ? "saves" : "affected");
}

BeholderRayResult tryBeholderRay(Entity& source, Entity& target,
    int saveRoll, int damageRoll) {
    BeholderRayResult result{};
    if ((source.monsterID != MONSTER_BEHOLDER &&
         source.monsterID != MONSTER_ELDER_BEHOLDER) ||
        source.turn.standardActionUsed || !hostileLiving(source,target) ||
        isEntityInBeholderAntimagic(target) ||
        getCombatDistanceTiles(source,target)>6 ||
        !hasLineOfSightBetweenFootprintsAt(source,source.x,source.y,target))
        return result;
    const Condition* indexCondition=getCondition(source.character,
        CONDITION_BEHOLDER_RAY_INDEX);
    const int start=indexCondition ? indexCondition->value %
        BEHOLDER_RAY_COUNT : 0;
    for(int offset=0;offset<BEHOLDER_RAY_COUNT;++offset) {
        const BeholderRay ray=static_cast<BeholderRay>(
            (start+offset)%BEHOLDER_RAY_COUNT);
        ConditionType effect=CONDITION_NONE;
        switch(ray) {
            case BEHOLDER_FEAR: effect=CONDITION_FRIGHTENED; break;
            case BEHOLDER_PARALYSIS: effect=CONDITION_PARALYZED; break;
            case BEHOLDER_SLOW: effect=CONDITION_SLOWED; break;
            case BEHOLDER_ENERVATION: effect=CONDITION_LIFE_DRAIN; break;
            case BEHOLDER_DISINTEGRATION: break;
            case BEHOLDER_FORCE: break;
            default: break;
        }
        if (effect != CONDITION_NONE &&
            (!canReceiveCondition(target.character,effect) ||
             hasCondition(target.character,effect))) continue;
        if (!addCondition(source.character,CONDITION_BEHOLDER_RAY_INDEX,
            (ray+1)%BEHOLDER_RAY_COUNT,0)) return result;
        source.turn.standardActionUsed=true;
        result.cast=true; result.ray=ray;
        const DamageType colors[]={
            DAMAGE_SONIC,DAMAGE_ELECTRIC,DAMAGE_COLD,
            DAMAGE_ACID,DAMAGE_FORCE,DAMAGE_FORCE};
        playAbilityProjectile(ray==BEHOLDER_DISINTEGRATION
                ? ANIM_EYE_RAY_DISINTEGRATE : ANIM_EYE_RAY,colors[ray],
            source.x,source.y,target.x,target.y);
        if(ray==BEHOLDER_FORCE || ray==BEHOLDER_DISINTEGRATION) {
            if (source.monsterID == MONSTER_ELDER_BEHOLDER) {
                damageRoll=rollDice(ray==BEHOLDER_DISINTEGRATION ? 8 : 5,6);
                if (ray==BEHOLDER_DISINTEGRATION) {
                    result.saved=!failedSave(target,SAVE_FORTITUDE,24,
                        saveRoll);
                    if(result.saved) damageRoll=(damageRoll+1)/2;
                }
            }
            result.damage=applyEnergyMitigation(target.character,
                DAMAGE_FORCE,damageRoll);
            damageCharacter(target.character,result.damage);
            return result;
        }
        const SaveType save=ray==BEHOLDER_PARALYSIS ||
            ray==BEHOLDER_ENERVATION ? SAVE_FORTITUDE : SAVE_WILL;
        const int dc=source.monsterID==MONSTER_ELDER_BEHOLDER ? 23 : 19;
        result.saved=!failedSave(target,save,dc,saveRoll);
        if(!result.saved) addCondition(target.character,effect,0,
            ray==BEHOLDER_PARALYSIS ? rollDie(3) : 3);
        return result;
    }
    return result;
}
