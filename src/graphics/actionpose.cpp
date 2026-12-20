#include "actionpose.h"

#include <Arduino.h>

#include "data/entities.h"
#include "graphics/display.h"
#include "map/activemap.h"

const ActionSprite fighterWalkSprite =
    { WALK_SPRITE_HUMANOID, 0xFFE0, 0xFFFF };
const ActionSprite fighterActionSprite =
    { ACTION_SPRITE_WEAPON, 0xFFE0, 0xFFFF };
const ActionSprite fighterHitSprite =
    { HIT_SPRITE_RECOIL, 0xFFE0, 0xFFFF };
const ActionSprite rogueWalkSprite =
    { WALK_SPRITE_LIGHT, 0xC618, 0xFFFF };
const ActionSprite rogueActionSprite =
    { ACTION_SPRITE_WEAPON, 0xC618, 0xFFFF };
const ActionSprite rogueHitSprite =
    { HIT_SPRITE_CROUCH, 0xC618, 0xFFFF };
const ActionSprite wizardWalkSprite =
    { WALK_SPRITE_ROBE, 0xF81F, 0x07FF };
const ActionSprite wizardActionSprite =
    { ACTION_SPRITE_CAST, 0xF81F, 0x07FF };
const ActionSprite wizardHitSprite =
    { HIT_SPRITE_RECOIL, 0xF81F, 0x07FF };
const ActionSprite clericWalkSprite =
    { WALK_SPRITE_HUMANOID, 0xFFE0, 0xFFFF };
const ActionSprite clericActionSprite =
    { ACTION_SPRITE_CAST, 0xFFE0, 0xFFFF };
const ActionSprite clericHitSprite =
    { HIT_SPRITE_RECOIL, 0xFFE0, 0xFFFF };

#define HUMANOID_POSES(name, action, primary, accent) \
    const ActionSprite name##WalkSprite = \
        { WALK_SPRITE_HUMANOID, primary, accent }; \
    const ActionSprite name##ActionSprite = \
        { action, primary, accent }; \
    const ActionSprite name##HitSprite = \
        { HIT_SPRITE_RECOIL, primary, accent }

HUMANOID_POSES(goblin, ACTION_SPRITE_WEAPON, 0xFFE0, 0xC618);
HUMANOID_POSES(goblinArcher, ACTION_SPRITE_RANGED, 0xC618, 0xFFE0);
HUMANOID_POSES(bugbear, ACTION_SPRITE_WEAPON, 0xFBE0, 0xC618);
HUMANOID_POSES(hobgoblinSoldier, ACTION_SPRITE_WEAPON, 0x6B4D, 0xD6BA);
HUMANOID_POSES(hobgoblinCaptain, ACTION_SPRITE_WEAPON, 0xB1A7, 0xE5E0);
HUMANOID_POSES(bugbearBrute, ACTION_SPRITE_WEAPON, 0x93A5, 0xE5E0);
HUMANOID_POSES(hobgoblinCommander, ACTION_SPRITE_WEAPON, 0xD6BA, 0xE5E0);
HUMANOID_POSES(goblinShaman, ACTION_SPRITE_CAST, 0x6A83, 0xC618);
HUMANOID_POSES(goblinSorcerer, ACTION_SPRITE_CAST, 0x4010, 0x07FF);
HUMANOID_POSES(hobgoblinWarlord, ACTION_SPRITE_WEAPON, 0xA145, 0xFCA0);
HUMANOID_POSES(bugbearChampion, ACTION_SPRITE_WEAPON, 0x78C2, 0xF800);
HUMANOID_POSES(goblinArchmage, ACTION_SPRITE_CAST, 0x5019, 0x07FF);
HUMANOID_POSES(legendaryWarlord, ACTION_SPRITE_WEAPON, 0xF9C0, 0xFFE0);
HUMANOID_POSES(skeleton, ACTION_SPRITE_WEAPON, 0xFFFF, 0xC618);
HUMANOID_POSES(skeletonArcher, ACTION_SPRITE_RANGED, 0xFFFF, 0x9CD3);
HUMANOID_POSES(skeletalWarrior, ACTION_SPRITE_WEAPON, 0xB596, 0x8A83);
HUMANOID_POSES(skeletalChampion, ACTION_SPRITE_WEAPON, 0xDEFB, 0xB926);
HUMANOID_POSES(zombie, ACTION_SPRITE_NATURAL, 0xAFE5, 0x7BE0);
HUMANOID_POSES(ghoul, ACTION_SPRITE_NATURAL, 0xD69A, 0xFFFF);
HUMANOID_POSES(wight, ACTION_SPRITE_NATURAL, 0xA81F, 0xF81F);
  HUMANOID_POSES(ghast, ACTION_SPRITE_NATURAL, 0x7B8C, 0xD658);
  HUMANOID_POSES(mummy, ACTION_SPRITE_NATURAL, 0xD658, 0x6348);
  HUMANOID_POSES(wraith, ACTION_SPRITE_NATURAL, 0x57FF, 0x3010);
  HUMANOID_POSES(vampire, ACTION_SPRITE_CAST, 0x7800, 0xD69A);
  HUMANOID_POSES(mummyLord, ACTION_SPRITE_CAST, 0xFEC0, 0xD658);
HUMANOID_POSES(deathKnight, ACTION_SPRITE_WEAPON, 0x1082, 0xF800);
HUMANOID_POSES(lich, ACTION_SPRITE_CAST, 0x4010, 0xA81F);
HUMANOID_POSES(ancientLich, ACTION_SPRITE_CAST, 0xDDA5, 0x07FF);
HUMANOID_POSES(choker, ACTION_SPRITE_NATURAL, 0xFFE0, 0xFD20);
HUMANOID_POSES(lesserChoker, ACTION_SPRITE_NATURAL, 0x8A43, 0xC618);
HUMANOID_POSES(darkmantle, ACTION_SPRITE_NATURAL, 0x4010, 0x9C5F);
HUMANOID_POSES(gibberingMouther, ACTION_SPRITE_NATURAL, 0xA10E, 0xF9D1);
HUMANOID_POSES(carrionCrawler, ACTION_SPRITE_NATURAL, 0x4B26, 0xBDE5);
HUMANOID_POSES(rustMonster, ACTION_SPRITE_NATURAL, 0xA3A4, 0xFD20);
HUMANOID_POSES(otyugh, ACTION_SPRITE_NATURAL, 0x6B49, 0xD6B2);
HUMANOID_POSES(chuul, ACTION_SPRITE_NATURAL, 0xA384, 0xFBE0);
HUMANOID_POSES(cloaker, ACTION_SPRITE_NATURAL, 0x3010, 0xB81F);
HUMANOID_POSES(intellectDevourer, ACTION_SPRITE_NATURAL, 0xD32D, 0xFFE0);
HUMANOID_POSES(beholder, ACTION_SPRITE_CAST, 0x8A64, 0xFFE0);
HUMANOID_POSES(elderBeholder, ACTION_SPRITE_CAST, 0x5010, 0xFBE0);
HUMANOID_POSES(aboleth, ACTION_SPRITE_CAST, 0x1D53, 0x77DF);
HUMANOID_POSES(ancientAboleth, ACTION_SPRITE_CAST, 0x044F, 0x57DF);
HUMANOID_POSES(eldritchHorror, ACTION_SPRITE_CAST, 0x3010, 0xFBE0);
HUMANOID_POSES(ettercap, ACTION_SPRITE_NATURAL, 0x5A8B, 0xBDF7);
HUMANOID_POSES(owlbear, ACTION_SPRITE_NATURAL, 0x7A63, 0xF5A4);
HUMANOID_POSES(ankheg, ACTION_SPRITE_NATURAL, 0x6C02, 0xAFE5);
HUMANOID_POSES(mimic, ACTION_SPRITE_NATURAL, 0x8A43, 0xF800);
HUMANOID_POSES(basilisk, ACTION_SPRITE_NATURAL, 0x3C66, 0xAFE5);
HUMANOID_POSES(phaseSpider, ACTION_SPRITE_NATURAL, 0xA5FF, 0x07FF);
HUMANOID_POSES(bulette, ACTION_SPRITE_NATURAL, 0x7B68, 0xD6B2);
HUMANOID_POSES(drider, ACTION_SPRITE_CAST, 0x4208, 0xFFFF);
HUMANOID_POSES(manticore, ACTION_SPRITE_NATURAL, 0xA2C4, 0xFDCB);
HUMANOID_POSES(chimera, ACTION_SPRITE_NATURAL, 0xB3A5, 0xF800);
HUMANOID_POSES(gorgon, ACTION_SPRITE_NATURAL, 0x5AEB, 0x07E0);
HUMANOID_POSES(hydra, ACTION_SPRITE_NATURAL, 0x2387, 0xB7D8);
HUMANOID_POSES(tarrasque, ACTION_SPRITE_NATURAL, 0x536A, 0xFBA4);
HUMANOID_POSES(skeletonMage, ACTION_SPRITE_CAST, 0xA81F, 0x07FF);
HUMANOID_POSES(goblinChieftain, ACTION_SPRITE_WEAPON, 0xF800, 0xFFE0);

#undef HUMANOID_POSES

const ActionSprite giantSpiderWalkSprite =
    { WALK_SPRITE_SPIDER, 0xFFFF, 0xF800 };
const ActionSprite giantSpiderActionSprite =
    { ACTION_SPRITE_NATURAL, 0xFFFF, 0xF800 };
const ActionSprite giantSpiderHitSprite =
    { HIT_SPRITE_COMPRESS, 0xFFFF, 0xF800 };
const ActionSprite mediumSpiderWalkSprite =
    { WALK_SPRITE_SPIDER, 0xFD20, 0xFFE0 };
const ActionSprite mediumSpiderActionSprite =
    { ACTION_SPRITE_NATURAL, 0xFD20, 0xFFE0 };
const ActionSprite mediumSpiderHitSprite =
    { HIT_SPRITE_COMPRESS, 0xFD20, 0xFFE0 };
const ActionSprite grayOozeWalkSprite =
    { WALK_SPRITE_OOZE, 0x7DFF, 0x07FF };
const ActionSprite grayOozeActionSprite =
    { ACTION_SPRITE_NATURAL, 0x7DFF, 0x07FF };
const ActionSprite grayOozeHitSprite =
    { HIT_SPRITE_COMPRESS, 0x7DFF, 0x07FF };
const ActionSprite lesserGrayOozeWalkSprite =
    { WALK_SPRITE_OOZE, 0x9CF3, 0xBDF7 };
const ActionSprite lesserGrayOozeActionSprite =
    { ACTION_SPRITE_NATURAL, 0x9CF3, 0xBDF7 };
const ActionSprite lesserGrayOozeHitSprite =
    { HIT_SPRITE_COMPRESS, 0x9CF3, 0xBDF7 };
const ActionSprite violetFungusActionSprite =
    { ACTION_SPRITE_NATURAL, 0xF81F, 0xFFFF };
const ActionSprite violetFungusHitSprite =
    { HIT_SPRITE_COMPRESS, 0xF81F, 0xFFFF };
const ActionSprite spectatorWalkSprite =
    { WALK_SPRITE_FLOAT, 0xF81F, 0x07FF };
const ActionSprite spectatorActionSprite =
    { ACTION_SPRITE_CAST, 0xF81F, 0x07FF };
const ActionSprite spectatorHitSprite =
    { HIT_SPRITE_COMPRESS, 0xF81F, 0x07FF };
const ActionSprite spiderQueenWalkSprite =
    { WALK_SPRITE_SPIDER, 0xF81F, 0xF800 };
const ActionSprite spiderQueenActionSprite =
    { ACTION_SPRITE_NATURAL, 0xF81F, 0xF800 };
const ActionSprite spiderQueenHitSprite =
    { HIT_SPRITE_COMPRESS, 0xF81F, 0xF800 };

namespace
{
constexpr uint32_t VISUAL_TIME_MASK = 0x7FFFu;
constexpr uint32_t TRANSIENT_TIME_SHIFT = 15;
constexpr uint32_t TRANSIENT_STATE_SHIFT = 30;
constexpr uint32_t TRANSIENT_TIME_MASK = VISUAL_TIME_MASK << TRANSIENT_TIME_SHIFT;
constexpr uint32_t TRANSIENT_STATE_MASK = 0x3u << TRANSIENT_STATE_SHIFT;

enum TransientVisualState : uint8_t
{
    TRANSIENT_NONE,
    TRANSIENT_WALK,
    TRANSIENT_HIT
};

uint32_t encodeDeadline(uint32_t now, uint32_t durationMs)
{
    uint32_t deadline = (now + durationMs) & VISUAL_TIME_MASK;
    return deadline == 0 ? 1 : deadline;
}

bool deadlineActive(uint32_t now, uint32_t deadline)
{
    if (deadline == 0) return false;
    const uint32_t difference =
        (deadline - (now & VISUAL_TIME_MASK)) & VISUAL_TIME_MASK;
    return difference != 0 && difference < 0x4000u;
}

uint32_t actionDeadline(const Entity& entity)
{
    return entity.turn.visualStateTiming & VISUAL_TIME_MASK;
}

uint32_t transientDeadline(const Entity& entity)
{
    return (entity.turn.visualStateTiming >> TRANSIENT_TIME_SHIFT) & VISUAL_TIME_MASK;
}

TransientVisualState transientState(const Entity& entity)
{
    return static_cast<TransientVisualState>(
        (entity.turn.visualStateTiming & TRANSIENT_STATE_MASK) >>
        TRANSIENT_STATE_SHIFT);
}

bool canAnimate(const Entity& entity)
{
    return entity.active && entity.character.state == STATE_ALIVE &&
           (entity.type == ENTITY_PLAYER || entity.type == ENTITY_MONSTER);
}

const ActionSprite* getPlayerSprite(
    const Entity& entity, EntityVisualState state)
{
    switch (entity.character.characterClass)
    {
        case CLASS_FIGHTER:
            return state == ENTITY_VISUAL_WALK ? &fighterWalkSprite :
                   state == ENTITY_VISUAL_ACTION ? &fighterActionSprite :
                   state == ENTITY_VISUAL_HIT ? &fighterHitSprite : nullptr;
        case CLASS_ROGUE:
            return state == ENTITY_VISUAL_WALK ? &rogueWalkSprite :
                   state == ENTITY_VISUAL_ACTION ? &rogueActionSprite :
                   state == ENTITY_VISUAL_HIT ? &rogueHitSprite : nullptr;
        case CLASS_WIZARD:
            return state == ENTITY_VISUAL_WALK ? &wizardWalkSprite :
                   state == ENTITY_VISUAL_ACTION ? &wizardActionSprite :
                   state == ENTITY_VISUAL_HIT ? &wizardHitSprite : nullptr;
        case CLASS_CLERIC:
            return state == ENTITY_VISUAL_WALK ? &clericWalkSprite :
                   state == ENTITY_VISUAL_ACTION ? &clericActionSprite :
                   state == ENTITY_VISUAL_HIT ? &clericHitSprite : nullptr;
        default:
            return nullptr;
    }
}

const ActionSprite* getVisualSprite(
    const Entity& entity, EntityVisualState state)
{
    if (entity.type == ENTITY_MONSTER && entity.monster != nullptr)
    {
        if (state == ENTITY_VISUAL_WALK) return entity.monster->walkSprite;
        if (state == ENTITY_VISUAL_ACTION) return entity.monster->actionSprite;
        if (state == ENTITY_VISUAL_HIT) return entity.monster->hitSprite;
        return nullptr;
    }
    return entity.type == ENTITY_PLAYER ? getPlayerSprite(entity, state) : nullptr;
}

EntityVisualState getVisualStateAt(const Entity& entity, uint32_t now)
{
    if (!canAnimate(entity)) return ENTITY_VISUAL_NORMAL;
    const TransientVisualState transient = transientState(entity);
    const bool transientActive = deadlineActive(now, transientDeadline(entity));
    if (transientActive && transient == TRANSIENT_HIT)
        return ENTITY_VISUAL_HIT;
    if (deadlineActive(now, actionDeadline(entity)))
        return ENTITY_VISUAL_ACTION;
    if (transientActive && transient == TRANSIENT_WALK)
        return ENTITY_VISUAL_WALK;
    return ENTITY_VISUAL_NORMAL;
}

void markVisualChange(Entity& entity, EntityVisualState before, uint32_t now)
{
    if (before == getVisualStateAt(entity, now)) return;
    markEntityFootprintDirty(entity);
    needsRedraw = true;
}
}

const ActionSprite* getEntityWalkSprite(const Entity& entity)
{
    return getVisualSprite(entity, ENTITY_VISUAL_WALK);
}

const ActionSprite* getEntityActionSprite(const Entity& entity)
{
    return getVisualSprite(entity, ENTITY_VISUAL_ACTION);
}

const ActionSprite* getEntityHitSprite(const Entity& entity)
{
    return getVisualSprite(entity, ENTITY_VISUAL_HIT);
}

EntityVisualState getEntityVisualState(const Entity& entity)
{
    return getVisualStateAt(entity, millis());
}

const ActionSprite* getEntityVisualSprite(const Entity& entity)
{
    return getVisualSprite(entity, getEntityVisualState(entity));
}

bool isEntityActionPoseActive(const Entity& entity)
{
    return canAnimate(entity) &&
           deadlineActive(millis(), actionDeadline(entity));
}

void triggerEntityWalkPose(Entity& entity, uint32_t durationMs)
{
    if (!canAnimate(entity) || durationMs == 0) return;
    const uint32_t now = millis();
    if (transientState(entity) == TRANSIENT_HIT &&
        deadlineActive(now, transientDeadline(entity)))
        return;
    const EntityVisualState before = getVisualStateAt(entity, now);
    entity.turn.visualStateTiming =
        (entity.turn.visualStateTiming & ~(TRANSIENT_TIME_MASK | TRANSIENT_STATE_MASK)) |
        (encodeDeadline(now, durationMs) << TRANSIENT_TIME_SHIFT) |
        (static_cast<uint32_t>(TRANSIENT_WALK) << TRANSIENT_STATE_SHIFT);
    markVisualChange(entity, before, now);
}

void triggerEntityActionPose(Entity& entity)
{
    if (!canAnimate(entity)) return;
    const uint32_t now = millis();
    const EntityVisualState before = getVisualStateAt(entity, now);
    entity.turn.visualStateTiming =
        (entity.turn.visualStateTiming & ~VISUAL_TIME_MASK) |
        encodeDeadline(now, ACTION_POSE_DURATION_MS);
    markVisualChange(entity, before, now);
}

void triggerEntityHitPose(Entity& entity)
{
    if (!canAnimate(entity)) return;
    const uint32_t now = millis();
    const EntityVisualState before = getVisualStateAt(entity, now);
    entity.turn.visualStateTiming =
        (entity.turn.visualStateTiming & ~(TRANSIENT_TIME_MASK | TRANSIENT_STATE_MASK)) |
        (encodeDeadline(now, HIT_POSE_DURATION_MS) << TRANSIENT_TIME_SHIFT) |
        (static_cast<uint32_t>(TRANSIENT_HIT) << TRANSIENT_STATE_SHIFT);
    markVisualChange(entity, before, now);
}

void clearEntityActionPose(Entity& entity)
{
    entity.turn.visualStateTiming &= ~VISUAL_TIME_MASK;
}

void clearEntityVisualPoses(Entity& entity)
{
    entity.turn.visualStateTiming = 0;
}

void updateEntityActionPoses()
{
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    const uint32_t now = millis();
    for (uint8_t index = 0; entities != nullptr && index < entityCount; ++index)
    {
        Entity& entity = entities[index];
        const uint32_t priorTiming = entity.turn.visualStateTiming;
        if (priorTiming == 0) continue;
        if (!deadlineActive(now, actionDeadline(entity)))
            entity.turn.visualStateTiming &= ~VISUAL_TIME_MASK;
        if (!deadlineActive(now, transientDeadline(entity)))
            entity.turn.visualStateTiming &=
                ~(TRANSIENT_TIME_MASK | TRANSIENT_STATE_MASK);
        if (entity.turn.visualStateTiming == priorTiming) continue;
        markEntityFootprintDirty(entity);
        needsRedraw = true;
    }
}
