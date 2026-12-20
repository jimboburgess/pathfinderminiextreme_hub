#ifndef PATHFINDERMINIEXTREME_025_ACTIONPOSE_H
#define PATHFINDERMINIEXTREME_025_ACTIONPOSE_H

#include <stdint.h>

struct Entity;

constexpr uint32_t ACTION_POSE_DURATION_MS = 1000;
constexpr uint32_t HIT_POSE_DURATION_MS = 300;
constexpr uint32_t PLAYER_WALK_POSE_DURATION_MS = 150;
constexpr uint32_t MONSTER_WALK_POSE_DURATION_MS = 200;

enum EntityVisualState : uint8_t
{
    ENTITY_VISUAL_NORMAL,
    ENTITY_VISUAL_WALK,
    ENTITY_VISUAL_ACTION,
    ENTITY_VISUAL_HIT
};

enum ActionSpriteStyle : uint8_t
{
    ACTION_SPRITE_WEAPON,
    ACTION_SPRITE_RANGED,
    ACTION_SPRITE_CAST,
    ACTION_SPRITE_NATURAL,
    WALK_SPRITE_HUMANOID,
    WALK_SPRITE_LIGHT,
    WALK_SPRITE_ROBE,
    WALK_SPRITE_SPIDER,
    WALK_SPRITE_OOZE,
    WALK_SPRITE_FLOAT,
    HIT_SPRITE_RECOIL,
    HIT_SPRITE_CROUCH,
    HIT_SPRITE_COMPRESS
};

struct ActionSprite
{
    ActionSpriteStyle style;
    uint16_t primaryColor;
    uint16_t accentColor;
};

extern const ActionSprite fighterWalkSprite;
extern const ActionSprite fighterActionSprite;
extern const ActionSprite fighterHitSprite;
extern const ActionSprite rogueWalkSprite;
extern const ActionSprite rogueActionSprite;
extern const ActionSprite rogueHitSprite;
extern const ActionSprite wizardWalkSprite;
extern const ActionSprite wizardActionSprite;
extern const ActionSprite wizardHitSprite;
extern const ActionSprite clericWalkSprite;
extern const ActionSprite clericActionSprite;
extern const ActionSprite clericHitSprite;

extern const ActionSprite goblinWalkSprite;
extern const ActionSprite goblinActionSprite;
extern const ActionSprite goblinHitSprite;
extern const ActionSprite goblinArcherWalkSprite;
extern const ActionSprite goblinArcherActionSprite;
extern const ActionSprite goblinArcherHitSprite;
extern const ActionSprite bugbearWalkSprite;
extern const ActionSprite bugbearActionSprite;
extern const ActionSprite bugbearHitSprite;
extern const ActionSprite hobgoblinSoldierWalkSprite;
extern const ActionSprite hobgoblinSoldierActionSprite;
extern const ActionSprite hobgoblinSoldierHitSprite;
extern const ActionSprite hobgoblinCaptainWalkSprite;
extern const ActionSprite hobgoblinCaptainActionSprite;
extern const ActionSprite hobgoblinCaptainHitSprite;
extern const ActionSprite bugbearBruteWalkSprite;
extern const ActionSprite bugbearBruteActionSprite;
extern const ActionSprite bugbearBruteHitSprite;
extern const ActionSprite hobgoblinCommanderWalkSprite;
extern const ActionSprite hobgoblinCommanderActionSprite;
extern const ActionSprite hobgoblinCommanderHitSprite;
extern const ActionSprite goblinShamanWalkSprite;
extern const ActionSprite goblinShamanActionSprite;
extern const ActionSprite goblinShamanHitSprite;
extern const ActionSprite goblinSorcererWalkSprite;
extern const ActionSprite goblinSorcererActionSprite;
extern const ActionSprite goblinSorcererHitSprite;
extern const ActionSprite hobgoblinWarlordWalkSprite;
extern const ActionSprite hobgoblinWarlordActionSprite;
extern const ActionSprite hobgoblinWarlordHitSprite;
extern const ActionSprite bugbearChampionWalkSprite;
extern const ActionSprite bugbearChampionActionSprite;
extern const ActionSprite bugbearChampionHitSprite;
extern const ActionSprite goblinArchmageWalkSprite;
extern const ActionSprite goblinArchmageActionSprite;
extern const ActionSprite goblinArchmageHitSprite;
extern const ActionSprite legendaryWarlordWalkSprite;
extern const ActionSprite legendaryWarlordActionSprite;
extern const ActionSprite legendaryWarlordHitSprite;
extern const ActionSprite skeletonWalkSprite;
extern const ActionSprite skeletonActionSprite;
extern const ActionSprite skeletonHitSprite;
extern const ActionSprite skeletonArcherWalkSprite;
extern const ActionSprite skeletonArcherActionSprite;
extern const ActionSprite skeletonArcherHitSprite;
extern const ActionSprite skeletalWarriorWalkSprite;
extern const ActionSprite skeletalWarriorActionSprite;
extern const ActionSprite skeletalWarriorHitSprite;
extern const ActionSprite skeletalChampionWalkSprite;
extern const ActionSprite skeletalChampionActionSprite;
extern const ActionSprite skeletalChampionHitSprite;
extern const ActionSprite ghastWalkSprite;
extern const ActionSprite ghastActionSprite;
extern const ActionSprite ghastHitSprite;
extern const ActionSprite mummyWalkSprite;
extern const ActionSprite mummyActionSprite;
extern const ActionSprite mummyHitSprite;
extern const ActionSprite wraithWalkSprite;
extern const ActionSprite wraithActionSprite;
extern const ActionSprite wraithHitSprite;
extern const ActionSprite vampireWalkSprite;
extern const ActionSprite vampireActionSprite;
extern const ActionSprite vampireHitSprite;
extern const ActionSprite mummyLordWalkSprite;
extern const ActionSprite mummyLordActionSprite;
extern const ActionSprite mummyLordHitSprite;
extern const ActionSprite deathKnightWalkSprite;
extern const ActionSprite deathKnightActionSprite;
extern const ActionSprite deathKnightHitSprite;
extern const ActionSprite lichWalkSprite;
extern const ActionSprite lichActionSprite;
extern const ActionSprite lichHitSprite;
extern const ActionSprite ancientLichWalkSprite;
extern const ActionSprite ancientLichActionSprite;
extern const ActionSprite ancientLichHitSprite;
extern const ActionSprite zombieWalkSprite;
extern const ActionSprite zombieActionSprite;
extern const ActionSprite zombieHitSprite;
extern const ActionSprite ghoulWalkSprite;
extern const ActionSprite ghoulActionSprite;
extern const ActionSprite ghoulHitSprite;
extern const ActionSprite wightWalkSprite;
extern const ActionSprite wightActionSprite;
extern const ActionSprite wightHitSprite;
extern const ActionSprite giantSpiderWalkSprite;
extern const ActionSprite giantSpiderActionSprite;
extern const ActionSprite giantSpiderHitSprite;
extern const ActionSprite mediumSpiderWalkSprite;
extern const ActionSprite mediumSpiderActionSprite;
extern const ActionSprite mediumSpiderHitSprite;
extern const ActionSprite grayOozeWalkSprite;
extern const ActionSprite grayOozeActionSprite;
extern const ActionSprite grayOozeHitSprite;
extern const ActionSprite violetFungusActionSprite;
extern const ActionSprite violetFungusHitSprite;
extern const ActionSprite chokerWalkSprite;
extern const ActionSprite chokerActionSprite;
extern const ActionSprite chokerHitSprite;
extern const ActionSprite lesserGrayOozeWalkSprite;
extern const ActionSprite lesserGrayOozeActionSprite;
extern const ActionSprite lesserGrayOozeHitSprite;
extern const ActionSprite lesserChokerWalkSprite;
extern const ActionSprite lesserChokerActionSprite;
extern const ActionSprite lesserChokerHitSprite;
extern const ActionSprite darkmantleWalkSprite;
extern const ActionSprite darkmantleActionSprite;
extern const ActionSprite darkmantleHitSprite;
extern const ActionSprite gibberingMoutherWalkSprite;
extern const ActionSprite gibberingMoutherActionSprite;
extern const ActionSprite gibberingMoutherHitSprite;
extern const ActionSprite carrionCrawlerWalkSprite;
extern const ActionSprite carrionCrawlerActionSprite;
extern const ActionSprite carrionCrawlerHitSprite;
extern const ActionSprite rustMonsterWalkSprite;
extern const ActionSprite rustMonsterActionSprite;
extern const ActionSprite rustMonsterHitSprite;
extern const ActionSprite otyughWalkSprite;
extern const ActionSprite otyughActionSprite;
extern const ActionSprite otyughHitSprite;
extern const ActionSprite chuulWalkSprite;
extern const ActionSprite chuulActionSprite;
extern const ActionSprite chuulHitSprite;
extern const ActionSprite cloakerWalkSprite;
extern const ActionSprite cloakerActionSprite;
extern const ActionSprite cloakerHitSprite;
extern const ActionSprite intellectDevourerWalkSprite;
extern const ActionSprite intellectDevourerActionSprite;
extern const ActionSprite intellectDevourerHitSprite;
extern const ActionSprite beholderWalkSprite;
extern const ActionSprite beholderActionSprite;
extern const ActionSprite beholderHitSprite;
extern const ActionSprite elderBeholderWalkSprite;
extern const ActionSprite elderBeholderActionSprite;
extern const ActionSprite elderBeholderHitSprite;
extern const ActionSprite abolethWalkSprite;
extern const ActionSprite abolethActionSprite;
extern const ActionSprite abolethHitSprite;
extern const ActionSprite ancientAbolethWalkSprite;
extern const ActionSprite ancientAbolethActionSprite;
extern const ActionSprite ancientAbolethHitSprite;
extern const ActionSprite eldritchHorrorWalkSprite;
extern const ActionSprite eldritchHorrorActionSprite;
extern const ActionSprite eldritchHorrorHitSprite;
extern const ActionSprite spectatorWalkSprite;
extern const ActionSprite spectatorActionSprite;
extern const ActionSprite spectatorHitSprite;
extern const ActionSprite skeletonMageWalkSprite;
extern const ActionSprite skeletonMageActionSprite;
extern const ActionSprite skeletonMageHitSprite;
extern const ActionSprite goblinChieftainWalkSprite;
extern const ActionSprite goblinChieftainActionSprite;
extern const ActionSprite goblinChieftainHitSprite;
extern const ActionSprite spiderQueenWalkSprite;
extern const ActionSprite ettercapWalkSprite;
extern const ActionSprite ettercapActionSprite;
extern const ActionSprite ettercapHitSprite;
extern const ActionSprite owlbearWalkSprite;
extern const ActionSprite owlbearActionSprite;
extern const ActionSprite owlbearHitSprite;
extern const ActionSprite ankhegWalkSprite;
extern const ActionSprite ankhegActionSprite;
extern const ActionSprite ankhegHitSprite;
extern const ActionSprite mimicWalkSprite;
extern const ActionSprite mimicActionSprite;
extern const ActionSprite mimicHitSprite;
extern const ActionSprite basiliskWalkSprite;
extern const ActionSprite basiliskActionSprite;
extern const ActionSprite basiliskHitSprite;
extern const ActionSprite phaseSpiderWalkSprite;
extern const ActionSprite phaseSpiderActionSprite;
extern const ActionSprite phaseSpiderHitSprite;
extern const ActionSprite buletteWalkSprite;
extern const ActionSprite buletteActionSprite;
extern const ActionSprite buletteHitSprite;
extern const ActionSprite driderWalkSprite;
extern const ActionSprite driderActionSprite;
extern const ActionSprite driderHitSprite;
extern const ActionSprite manticoreWalkSprite;
extern const ActionSprite manticoreActionSprite;
extern const ActionSprite manticoreHitSprite;
extern const ActionSprite chimeraWalkSprite;
extern const ActionSprite chimeraActionSprite;
extern const ActionSprite chimeraHitSprite;
extern const ActionSprite gorgonWalkSprite;
extern const ActionSprite gorgonActionSprite;
extern const ActionSprite gorgonHitSprite;
extern const ActionSprite hydraWalkSprite;
extern const ActionSprite hydraActionSprite;
extern const ActionSprite hydraHitSprite;
extern const ActionSprite tarrasqueWalkSprite;
extern const ActionSprite tarrasqueActionSprite;
extern const ActionSprite tarrasqueHitSprite;
extern const ActionSprite spiderQueenActionSprite;
extern const ActionSprite spiderQueenHitSprite;

const ActionSprite* getEntityWalkSprite(const Entity& entity);
const ActionSprite* getEntityActionSprite(const Entity& entity);
const ActionSprite* getEntityHitSprite(const Entity& entity);
const ActionSprite* getEntityVisualSprite(const Entity& entity);
EntityVisualState getEntityVisualState(const Entity& entity);
bool isEntityActionPoseActive(const Entity& entity);
void triggerEntityWalkPose(Entity& entity,
                           uint32_t durationMs = PLAYER_WALK_POSE_DURATION_MS);
void triggerEntityActionPose(Entity& entity);
void triggerEntityHitPose(Entity& entity);
void clearEntityActionPose(Entity& entity);
void clearEntityVisualPoses(Entity& entity);
void updateEntityActionPoses();

#endif
