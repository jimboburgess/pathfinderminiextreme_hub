#ifndef PATHFINDERMINIEXTREME_025_DISPLAY_H
#define PATHFINDERMINIEXTREME_025_DISPLAY_H

#include <stdint.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include "data/entities.h"
#include "characters/abilities.h"

extern Adafruit_ST7789 tft;

void drawStartScreen();
void drawStartAnimation();
void drawTownScreen();

void drawMapBackground();
void drawMapEntities();
void drawMapCursor();
void redrawMapMessage();

void drawForestScreen();
void drawDungeonScreen();
void updateAntimagicVisual();
void drawEntity(const Entity& entity);
uint16_t getMonsterVariantColor(uint16_t color, MonsterVariant variant);
void drawForestTile(int x, int y);
void redrawForestTile(int x, int y);

void markTileDirty(int x, int y);
void markEntityFootprintDirty(const Entity& entity);
void markEntityFootprintDirtyAt(const Entity& entity, int x, int y);
void redrawDirtyTiles();

const uint8_t MAX_DIRTY_TILES = 32;
const uint8_t MAX_BREATH_TILES = 64;

struct DirtyTile
{
    int8_t x;
    int8_t y;
};

extern DirtyTile dirtyTiles[MAX_DIRTY_TILES];
extern uint8_t dirtyTileCount;
extern bool backgroundNeedsRedraw;

struct AreaFlashTile { int8_t x; int8_t y; };
enum SpellVisualType : uint8_t
{
    SPELL_VISUAL_NONE,
    SPELL_VISUAL_AREA,
    SPELL_VISUAL_IMPACT,
    SPELL_VISUAL_PROJECTILE,
    SPELL_VISUAL_PROTECTION
};
struct AbilityVisualEvent
{
    uint16_t serial = 0;
    SpellVisualType type = SPELL_VISUAL_NONE;
    DamageType damageType = DAMAGE_NONE;
    AbilityAnimation animation = ANIM_NONE;
    AbilityID abilityID = ABILITY_NONE;
    AreaFlashTile tiles[MAX_DIRTY_TILES]{};
    uint8_t tileCount = 0;
    int8_t sourceX = 0;
    int8_t sourceY = 0;
    int8_t targetX = 0;
    int8_t targetY = 0;
};
enum AbilityImpactVisual : uint8_t
{
    IMPACT_DAMAGE,
    IMPACT_HEAL,
    IMPACT_BUFF,
    IMPACT_CONDITION
};
void playAreaDamageFlash(
    DamageType damageType,
    const AreaFlashTile* tiles,
      uint8_t tileCount);
void playMonsterBreathVisual(AbilityAnimation animation, int sourceX,
    int sourceY, uint8_t direction, const AreaFlashTile* tiles,
    uint8_t tileCount);
void playAbilityImpactFlash(AbilityImpactVisual visual,
                            DamageType damageType,
                            int tileX, int tileY);
void playAbilityProjectile(AbilityAnimation animation, DamageType damageType,
                           int sourceX, int sourceY, int targetX, int targetY);
void playManticoreVolleyVisual(int sourceX,int sourceY,int targetX,
    int targetY,const AreaFlashTile* hitTiles,uint8_t hitCount);
inline uint8_t eyeRayAnimationPhase(uint32_t elapsedMs)
{
    const uint32_t phase = elapsedMs / 90;
    return static_cast<uint8_t>(phase < 3 ? phase : 3);
}
inline uint8_t buletteLeapAnimationPhase(uint32_t elapsedMs)
{
    const uint32_t phase = elapsedMs / 100;
    return static_cast<uint8_t>(phase < 3 ? phase : 3);
}
void playProtectiveSpellVisual(AbilityID abilityID, int tileX, int tileY);
const AbilityVisualEvent& getLastAbilityVisualEvent();
void replayAbilityVisualEvent(const AbilityVisualEvent& event);



void drawSpriteTransparent(int x,int y,const uint16_t* sprite);
void drawSpriteTransparent(int x,int y,const uint16_t* sprite,uint8_t width,uint8_t height);
void drawSpriteTransparent64(int x, int y, const uint16_t* sprite);
void drawSpriteGrayscaleTransparent(
    int x, int y, const uint16_t* sprite, uint8_t width, uint8_t height);
uint16_t getPoisonTintColor(uint16_t color);

void refreshDisplay();

#endif
