#include "display.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

#include "config.h"
#include "core/engine_version.h"
#include "data/game.h"

#include "audio/audio.h"
#include "graphics/actionpose.h"
#include "charcreationscreen.h"
#include "messagelog.h"
#include "monstersprites.h"
#include "graphics/sprites.h"
#include "graphics/itemdropvisual.h"
#include "graphics/townscene.h"
#include "characters/sheet.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/combat.h"
#include "map/activemap.h"
#include "dungeon/dungeon.h"
#include "dungeon/roomdraw.h"
#include "forest/forest.h"
#include "map/mapeffects.h"
#include "map/worlditems.h"
#include "graphics/tiles.h"
#include "input/inventorymenu.h"
#include "input/menu.h"
#include "multiplayer/multiplayer_activity.h"
#include "multiplayer/multiplayer_session.h"
#include "town/town.h"


Adafruit_ST7789 tft(
    TFT_CS,
    TFT_DC,
    TFT_RST);

namespace
{
constexpr uint16_t COLOR_GREASE = 0xB5A6;
constexpr uint16_t COLOR_WEB = 0xCE79;
constexpr uint16_t COLOR_AREA_TARGET = 0xC81F;
constexpr uint16_t COLOR_ABILITY_RANGE = 0x431F;

void getDamageFlashColors(DamageType type, uint16_t& primary, uint16_t& highlight)
{
    primary = ST77XX_WHITE;
    highlight = 0x7BEF;
    switch (type)
    {
        case DAMAGE_FIRE: primary = ST77XX_RED; highlight = ST77XX_YELLOW; break;
        case DAMAGE_COLD: primary = ST77XX_BLUE; highlight = ST77XX_WHITE; break;
        case DAMAGE_ELECTRIC: primary = ST77XX_YELLOW; highlight = ST77XX_WHITE; break;
        case DAMAGE_ACID: primary = ST77XX_GREEN; highlight = 0xAFE5; break;
        case DAMAGE_SONIC: primary = 0xC81F; highlight = ST77XX_WHITE; break;
        case DAMAGE_POSITIVE: primary = ST77XX_WHITE; highlight = ST77XX_YELLOW; break;
        case DAMAGE_NEGATIVE: primary = 0x8010; highlight = 0xC81F; break;
        default: break;
    }
}

void drawMapEffectOverlayAt(int tileX, int tileY)
{
    if (!isInsideActiveMap(tileX, tileY))
        return;

    int screenX = tileX * TILE_SIZE;
    int screenY = tileY * TILE_SIZE;

    // Render every active overlay that covers this tile. Mechanical queries
    // already support overlaps; drawing them all keeps future effects from
    // being hidden merely because another effect occupied an earlier slot.
    for (uint8_t i = 0; i < MAX_MAP_EFFECTS; i++)
    {
        const MapEffect& effect = activeMapEffects[i];

        if (!mapEffectAffectsTile(effect, tileX, tileY))
            continue;

        switch (effect.type)
        {
            case MAP_EFFECT_GREASE:
                // Sparse highlights leave the original forest/dungeon tile
                // visible beneath the temporary overlay.
                tft.drawLine(screenX + 2, screenY + 12,
                             screenX + 6, screenY + 8, COLOR_GREASE);
                tft.drawLine(screenX + 7, screenY + 13,
                             screenX + 13, screenY + 7, COLOR_GREASE);
                tft.drawPixel(screenX + 4, screenY + 4, COLOR_GREASE);
                tft.drawPixel(screenX + 11, screenY + 3, COLOR_GREASE);
                break;

            case MAP_EFFECT_WEB:
                tft.drawLine(screenX + 1, screenY + 1,
                             screenX + 14, screenY + 14, COLOR_WEB);
                tft.drawLine(screenX + 14, screenY + 1,
                             screenX + 1, screenY + 14, COLOR_WEB);
                tft.drawLine(screenX + 1, screenY + 8,
                             screenX + 14, screenY + 8, COLOR_WEB);
                tft.drawLine(screenX + 8, screenY + 1,
                             screenX + 8, screenY + 14, COLOR_WEB);
                break;

            case MAP_EFFECT_WALL_OF_FIRE:
                tft.drawLine(screenX + 2, screenY + 14,
                             screenX + 5, screenY + 3, ST77XX_RED);
                tft.drawLine(screenX + 6, screenY + 14,
                             screenX + 9, screenY + 1, 0xFD20);
                tft.drawLine(screenX + 10, screenY + 14,
                             screenX + 13, screenY + 4, ST77XX_YELLOW);
                tft.drawPixel(screenX + 4, screenY + 7, ST77XX_YELLOW);
                tft.drawPixel(screenX + 11, screenY + 9, ST77XX_RED);
                break;

            case MAP_EFFECT_ACID_FOG:
                tft.fillCircle(screenX + 4, screenY + 5, 2, ST77XX_GREEN);
                tft.fillCircle(screenX + 10, screenY + 8, 3, 0xAFE5);
                tft.drawLine(screenX + 2, screenY + 12,
                             screenX + 13, screenY + 12, ST77XX_GREEN);
                tft.drawPixel(screenX + 13, screenY + 4, 0xAFE5);
                break;

            case MAP_EFFECT_BLADE_BARRIER:
                tft.drawLine(screenX + 2, screenY + 13,
                             screenX + 13, screenY + 2, ST77XX_WHITE);
                tft.drawLine(screenX + 2, screenY + 2,
                             screenX + 13, screenY + 13, 0xC618);
                tft.drawLine(screenX + 1, screenY + 8,
                             screenX + 14, screenY + 8, ST77XX_WHITE);
                break;

            case MAP_EFFECT_CHURNED_GROUND:
                tft.drawLine(screenX + 2, screenY + 11,
                             screenX + 6, screenY + 9, 0x79E3);
                tft.drawLine(screenX + 8, screenY + 13,
                             screenX + 13, screenY + 10, 0x79E3);
                tft.drawPixel(screenX + 4, screenY + 5, 0xA325);
                tft.drawPixel(screenX + 11, screenY + 4, 0xA325);
                break;

            case MAP_EFFECT_NONE:
                break;
        }
    }
}

void drawGroundAbilityCursorTile(int tileX, int tileY)
{
    int targetX = 0;
    int targetY = 0;
    const Ability* ability = getAbility(combat.selectedAbility);
    Entity* caster = getActiveMapPlayer();

    if (ability == nullptr || caster == nullptr ||
        !isInsideActiveMap(tileX, tileY) ||
        !getSelectedAbilityGroundTarget(targetX, targetY) ||
        !isTileInRadiusAbilityArea(
            *caster, combat.selectedAbility,
            targetX, targetY, tileX, tileY))
    {
        return;
    }

    int screenX = tileX * TILE_SIZE;
    int screenY = tileY * TILE_SIZE;

    tft.drawRect(screenX + 1, screenY + 1,
                 TILE_SIZE - 2, TILE_SIZE - 2,
                 COLOR_AREA_TARGET);

    if (tileX != targetX || tileY != targetY)
        return;

    // The arrow is derived from the generic targeting direction and stays in
    // the center tile, showing where the next encoder click will move the AoE.
    const DirectionOffset& direction =
        directionOffsets[combat.selectedAbilityDirection];
    int centerX = screenX + TILE_SIZE / 2;
    int centerY = screenY + TILE_SIZE / 2;
    int endX = centerX + direction.dx * 5;
    int endY = centerY + direction.dy * 5;
    int baseX = endX - direction.dx * 3;
    int baseY = endY - direction.dy * 3;
    int perpendicularX = -direction.dy * 2;
    int perpendicularY = direction.dx * 2;

    tft.drawLine(centerX, centerY, endX, endY, COLOR_AREA_TARGET);
    tft.drawLine(endX, endY,
                 baseX + perpendicularX,
                 baseY + perpendicularY,
                 COLOR_AREA_TARGET);
    tft.drawLine(endX, endY,
                 baseX - perpendicularX,
                 baseY - perpendicularY,
                 COLOR_AREA_TARGET);
}

void drawAbilityRangeTile(int tileX, int tileY)
{
    Entity* caster = getActiveMapPlayer();
    if (caster == nullptr || !isPlayerTargetingAbility() ||
        isPlayerTargetingDirectionalAbility() ||
        !isAbilityTargetTileInRange(
            *caster, combat.selectedAbility, tileX, tileY))
    {
        return;
    }

    if (combat.selectedAbility == ABILITY_THROW_HEALING_POTION &&
        !isHealingPotionThrowTargetTile(*caster, tileX, tileY))
        return;

    const int screenX = tileX * TILE_SIZE;
    const int screenY = tileY * TILE_SIZE;
    tft.drawPixel(screenX + 2, screenY + 2, COLOR_ABILITY_RANGE);
    tft.drawPixel(screenX + TILE_SIZE - 3, screenY + 2,
                  COLOR_ABILITY_RANGE);
    tft.drawPixel(screenX + 2, screenY + TILE_SIZE - 3,
                  COLOR_ABILITY_RANGE);
    tft.drawPixel(screenX + TILE_SIZE - 3,
                  screenY + TILE_SIZE - 3, COLOR_ABILITY_RANGE);
}

void drawDirectionalAbilityCursorTile(int tileX, int tileY)
{
    Entity* caster = getActiveMapPlayer();

    if (caster == nullptr || !isPlayerTargetingDirectionalAbility() ||
        !isTileInDirectionalAbilityArea(
            *caster,
            combat.selectedAbility,
            combat.selectedAbilityDirection,
            tileX,
            tileY))
    {
        return;
    }

    // Every effective cone tile receives the same purple outline. Because
    // this calls the resolver's geometry predicate, walls and bounds affect
    // the preview and the actual cast identically.
    tft.drawRect(
        tileX * TILE_SIZE + 1,
        tileY * TILE_SIZE + 1,
        TILE_SIZE - 2,
        TILE_SIZE - 2,
        COLOR_AREA_TARGET);
}
}

void drawStartScreen()
{
    tft.fillScreen(ST77XX_BLACK);

    playSound(SoundEffect::TITLE_THEME);

    drawSpriteTransparent64(8,   95, ROGUE64X64);
    drawSpriteTransparent64(64,  95, FIGHTERWALK1);
    drawSpriteTransparent64(120, 95, CLERIC64X64);
    drawSpriteTransparent64(176, 95, WIZARD64X64);

    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(1);
    tft.setCursor(198, 8);
    tft.print("v");
    tft.print(PFME_RELEASE_VERSION);

    tft.setTextSize(3);
    tft.setCursor(30, 30);
    tft.println("Pathfinder");

    tft.setCursor(5, 60);
    tft.println("Mini EXTREME!");

    tft.setTextSize(2);
    tft.setCursor(30, 175);
    tft.println("A: New Game");

    tft.setCursor(30, 200);
    tft.println("B: Load Game");

    tft.setTextSize(1);
    tft.setCursor(30, 226);
    tft.print(getGameMessage());
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
static bool nativeTitleLastFrame = false;
#endif
void drawStartAnimation()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    bool& lastFrame = nativeTitleLastFrame;
#else
    static bool lastFrame = false;
#endif

    bool frame = (millis() / 800) % 2;

    if (frame == lastFrame)
        return;

    lastFrame = frame;

    const uint16_t* fighterSprite =
        frame ? FIGHTERWALK1 : FIGHTERWALK2;

    tft.fillRect(64, 95, 64, 64, ST77XX_BLACK);

    drawSpriteTransparent64(
        64,
        95,
        fighterSprite);
}

void drawTownScreen()
{
    if (isCharacterSheetVisible())
    {
        invalidateTownScene();
        drawCharacterSheet();
        return;
    }

    if (multiplayerSession.isClient() && isMultiplayerActivityLoading() &&
        isLocalActivityParticipant())
    {
        invalidateTownScene();
        tft.fillScreen(ST77XX_BLACK);
        tft.setTextColor(ST77XX_WHITE);
        tft.setTextSize(2);
        tft.setCursor(28, 78);
        tft.print(getMultiplayerActivityType() == MultiplayerActivityType::DUNGEON
            ? "Joining Dungeon..." : "Joining Forest...");
        tft.setTextSize(1);
        tft.setCursor(66, 125);
        tft.print("Receiving area...");
        return;
    }

    if (isTownHomeOpen())
    {
        invalidateTownScene();
        tft.fillScreen(ST77XX_BLACK);
        tft.setTextColor(ST77XX_WHITE);
        tft.setTextSize(3);
        tft.setCursor(72, 20);
        tft.print("Home");

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
        tft.setTextSize(1);
        tft.setCursor(12, 52);
        tft.print("Current: ");tft.print(player.name);tft.print(" Lv ");tft.print(player.level);
        const char* labels[]={"Rest","Save Game","Load Game","Character Sheet","Equipment","Back"};
        tft.setTextSize(2);
        for(unsigned i=0;i<TOWN_HOME_OPTION_COUNT;++i){
            tft.setCursor(12,66+22*i);tft.print(getTownHomeSelection()==i?"> ":"  ");tft.print(labels[i]);
        }
#else
        const char* labels[]={"Rest","Save Game","Character Sheet","Equipment","Back"};
        tft.setTextSize(2);
        for(unsigned i=0;i<TOWN_HOME_OPTION_COUNT;++i){
            tft.setCursor(20,55+28*i);tft.print(getTownHomeSelection()==i?"> ":"  ");tft.print(labels[i]);
        }

#endif

        tft.setTextSize(1);
        tft.setCursor(12, 205);
        tft.print(getGameMessage());
        return;
    }
    drawTownScene();
}

void drawMapBackground()
{
    switch (gameState)
    {
        case GAME_FOREST:

            for (int y = 0; y < FOREST_HEIGHT; y++)
            {
                for (int x = 0; x < FOREST_WIDTH; x++)
                {
                    drawForestTile(x, y);
                }
            }

            break;

        case GAME_DUNGEON:

            drawRoom(
                dungeon.rooms[dungeon.currentRoom]);

            for (int y = 0; y < ROOM_HEIGHT; y++)
            {
                for (int x = 0; x < ROOM_WIDTH; x++)
                    drawMapEffectOverlayAt(x, y);
            }

            // Sparse RGB565 stipple leaves floor and occupants legible.
            {
                uint8_t count = 0;
                Entity* entities = getActiveMapEntities(count);
                const uint8_t phase = static_cast<uint8_t>((millis() / 300) & 1);
                for (uint8_t i = 0; entities && i < count; ++i) {
                    if (entities[i].monsterID != MONSTER_BEHOLDER &&
                        entities[i].monsterID != MONSTER_ELDER_BEHOLDER)
                        continue;
                    for (int y = 0; y < ROOM_HEIGHT; ++y)
                        for (int x = 0; x < ROOM_WIDTH; ++x)
                            if (isTileInBeholderAntimagic(entities[i],x,y)) {
                                const int px = x * TILE_SIZE;
                                const int py = y * TILE_SIZE;
                                const uint16_t color = phase ? 0x8410 : 0x620C;
                                for (int s = 2; s < TILE_SIZE; s += 5) {
                                    tft.drawPixel(px+s,py+3,color);
                                    tft.drawPixel(px+((s+6)%TILE_SIZE),py+10,color);
                                }
                            }
                }
            }

            break;

        default:

            break;
    }
}

void drawMapEntities()
{
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);

    if (entities == nullptr)
        return;

    for (uint8_t i = 0; i < entityCount; i++)
        drawEntity(entities[i]);
}

static void drawMoveCursor()
{
    Entity* player = getActiveMapPlayer();

    if (player == nullptr)
        return;

    const int cursorX =
        player->x + directionOffsets[moveDirection].dx;
    const int cursorY =
        player->y + directionOffsets[moveDirection].dy;

    if (!isInsideActiveMap(cursorX, cursorY))
        return;

    tft.drawRect(
        cursorX * TILE_SIZE,
        cursorY * TILE_SIZE,
        TILE_SIZE,
        TILE_SIZE,
        ST77XX_WHITE);
}

void drawMapCursor()
{
    if (isInspectingEntities())
    {
        Entity* entity = getInspectedEntity();

        if (entity != nullptr)
        {
            tft.drawRect(
                entity->x * TILE_SIZE,
                entity->y * TILE_SIZE,
                TILE_SIZE,
                TILE_SIZE,
                ST77XX_YELLOW);
        }

        return;
    }

    if (isPlayerTargetingAttack())
    {
        Entity* target = getSelectedAttackTarget();

        if (combat.attackType == COMBAT_ATTACK_MELEE)
        {
            Entity* player = getActiveMapPlayer();

            if (player != nullptr)
            {
                int cursorX =
                    player->x + directionOffsets[moveDirection].dx;
                int cursorY =
                    player->y + directionOffsets[moveDirection].dy;

                if (isInsideActiveMap(cursorX, cursorY))
                {
                    tft.drawRect(
                        cursorX * TILE_SIZE,
                        cursorY * TILE_SIZE,
                        TILE_SIZE,
                        TILE_SIZE,
                        ST77XX_YELLOW);
                }
            }
        }
        else if (target != nullptr)
        {
            // Ranged attacks select the creature as a whole.  Outline its
            // full footprint so a large target is clearly selectable.
            tft.drawRect(
                target->x * TILE_SIZE,
                target->y * TILE_SIZE,
                target->spriteWidth,
                target->spriteHeight,
                ST77XX_YELLOW);
        }
        else
        {
            int furnitureX = -1;
            int furnitureY = -1;
            if (getSelectedAttackFurniture(furnitureX, furnitureY))
                tft.drawRect(furnitureX * TILE_SIZE, furnitureY * TILE_SIZE,
                             TILE_SIZE, TILE_SIZE, ST77XX_YELLOW);
        }

        return;
    }

    if (isPlayerTargetingAbility())
    {
        for (int y = 0; y < getActiveMapHeight(); y++)
        {
            for (int x = 0; x < getActiveMapWidth(); x++)
                drawAbilityRangeTile(x, y);
        }

        if (isPlayerTargetingCenteredAbility())
        {
            Entity* caster = getActiveMapPlayer();
            if (caster != nullptr)
            {
                tft.drawRect(
                    caster->x * TILE_SIZE,
                    caster->y * TILE_SIZE,
                    caster->spriteWidth,
                    caster->spriteHeight,
                    COLOR_AREA_TARGET);
            }
            return;
        }

        if (isPlayerTargetingDirectionalAbility())
        {
            for (int y = 0; y < getActiveMapHeight(); y++)
            {
                for (int x = 0; x < getActiveMapWidth(); x++)
                    drawDirectionalAbilityCursorTile(x, y);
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
                        drawGroundAbilityCursorTile(x, y);
                    }
                }
            }

            return;
        }

        Entity* target = getSelectedAbilityTarget();

        if (target != nullptr)
        {
            tft.drawRect(
                target->x * TILE_SIZE,
                target->y * TILE_SIZE,
                target->spriteWidth,
                target->spriteHeight,
                ST77XX_YELLOW);
        }

        return;
    }

    drawMoveCursor();
}

void redrawMapMessage()
{
    if (gameState != GAME_FOREST && gameState != GAME_DUNGEON)
        return;

    tft.fillRect(
        0,
        DUNGEON_PIXEL_HEIGHT,
        DUNGEON_PIXEL_WIDTH,
        TILE_SIZE,
        ST77XX_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(2, DUNGEON_PIXEL_HEIGHT + 4);
    tft.print(getGameMessage());
}

void redrawDungeonTile(int x, int y)
{
    if (x < 0 || x >= ROOM_WIDTH ||
        y < 0 || y >= ROOM_HEIGHT)
    {
        return;
    }

    //--------------------------------------------------
    // Draw the map tile.
    //--------------------------------------------------

    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    drawRoomTile(room, x, y);
    drawMapEffectOverlayAt(x, y);

    //--------------------------------------------------
    // Draw any entity on this tile.
    //--------------------------------------------------

    Entity* entity = getEntityAt(
        dungeon.entities,
        dungeon.entityCount,
        x,
        y);

    if (entity != nullptr)
    {
        drawEntity(*entity);
    }

    if (isInspectingEntities())
    {
        Entity* inspected = getInspectedEntity();

        if (inspected != nullptr &&
            inspected->x == x && inspected->y == y)
        {
            tft.drawRect(x * TILE_SIZE, y * TILE_SIZE,
                         TILE_SIZE, TILE_SIZE, ST77XX_YELLOW);
        }

        return;
    }

    if (isPlayerTargetingAbility())
    {
        drawAbilityRangeTile(x, y);

        if (isPlayerTargetingCenteredAbility())
        {
            Entity* caster = getActiveMapPlayer();
            if (caster != nullptr && entityOccupiesTile(*caster, x, y))
            {
                tft.drawRect(caster->x * TILE_SIZE,
                             caster->y * TILE_SIZE,
                             caster->spriteWidth,
                             caster->spriteHeight,
                             COLOR_AREA_TARGET);
            }
            return;
        }

        if (isPlayerTargetingDirectionalAbility())
        {
            drawDirectionalAbilityCursorTile(x, y);
            return;
        }

        if (isPlayerTargetingGroundAbility())
        {
            drawGroundAbilityCursorTile(x, y);
            return;
        }

        Entity* target = getSelectedAbilityTarget();

        if (target != nullptr && entityOccupiesTile(*target, x, y))
        {
            tft.drawRect(target->x * TILE_SIZE, target->y * TILE_SIZE,
                         target->spriteWidth, target->spriteHeight,
                         ST77XX_YELLOW);
        }

        return;
    }

    if (isPlayerTargetingAttack())
    {
        Entity* target = getSelectedAttackTarget();

        if (combat.attackType == COMBAT_ATTACK_MELEE)
        {
            Entity* player = getActiveMapPlayer();

            if (player != nullptr &&
                player->x + directionOffsets[moveDirection].dx == x &&
                player->y + directionOffsets[moveDirection].dy == y)
            {
                tft.drawRect(x * TILE_SIZE, y * TILE_SIZE,
                             TILE_SIZE, TILE_SIZE, ST77XX_YELLOW);
            }
        }
        else if (target != nullptr && entityOccupiesTile(*target, x, y))
        {
            tft.drawRect(target->x * TILE_SIZE, target->y * TILE_SIZE,
                         target->spriteWidth, target->spriteHeight,
                         ST77XX_YELLOW);
        }
        else
        {
            int furnitureX = -1;
            int furnitureY = -1;
            if (getSelectedAttackFurniture(furnitureX, furnitureY) &&
                furnitureX == x && furnitureY == y)
                tft.drawRect(x * TILE_SIZE, y * TILE_SIZE,
                             TILE_SIZE, TILE_SIZE, ST77XX_YELLOW);
        }

        return;
    }

    //--------------------------------------------------
    // Draw the movement cursor if it is on this tile.
    //--------------------------------------------------

    Entity* player = getActiveMapPlayer();

    if (player != nullptr)
    {
        int cursorX =
            player->x + directionOffsets[moveDirection].dx;

        int cursorY =
            player->y + directionOffsets[moveDirection].dy;

        if (cursorX == x &&
            cursorY == y)
        {
            tft.drawRect(
                x * TILE_SIZE,
                y * TILE_SIZE,
                TILE_SIZE,
                TILE_SIZE,
                ST77XX_WHITE);
        }
    }
}

void drawDungeonScreen()
{
    if (isCharacterSheetVisible())
    {
        drawCharacterSheet();
        return;
    }

    static uint8_t lastAntimagicPhase = 255;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    bool antimagicActive = false;
    for (uint8_t i = 0; entities && i < count; ++i)
        if ((entities[i].monsterID == MONSTER_BEHOLDER ||
             entities[i].monsterID == MONSTER_ELDER_BEHOLDER) &&
            entities[i].active && entities[i].character.state == STATE_ALIVE &&
            hasCondition(entities[i].character,
                CONDITION_BEHOLDER_ANTIMAGIC_FACING)) antimagicActive = true;
    const uint8_t phase = static_cast<uint8_t>((millis() / 300) & 1);
    if (lastAntimagicPhase != 255 && !antimagicActive)
        backgroundNeedsRedraw = true;
    if (antimagicActive && phase != lastAntimagicPhase)
        backgroundNeedsRedraw = true;
    lastAntimagicPhase = antimagicActive ? phase : 255;
    if (backgroundNeedsRedraw)
    {
        drawMapBackground();
        backgroundNeedsRedraw = false;
    }

    drawMapEntities();

    if (antimagicActive)
        for (uint8_t i = 0; entities && i < count; ++i)
            if ((entities[i].monsterID == MONSTER_BEHOLDER ||
                 entities[i].monsterID == MONSTER_ELDER_BEHOLDER) &&
                entities[i].active && entities[i].character.state == STATE_ALIVE &&
                hasCondition(entities[i].character,
                    CONDITION_BEHOLDER_ANTIMAGIC_FACING))
                tft.fillCircle(entities[i].x*TILE_SIZE+TILE_SIZE,
                    entities[i].y*TILE_SIZE+TILE_SIZE, 2,
                    phase ? 0xB59F : 0x8398);

    drawMapCursor();
    redrawMapMessage();
}

void updateAntimagicVisual()
{
    if (gameState != GAME_DUNGEON) return;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    bool active = false;
    for (uint8_t i = 0; entities && i < count; ++i)
        if (entities[i].active &&
            (((entities[i].monsterID == MONSTER_BEHOLDER ||
               entities[i].monsterID == MONSTER_ELDER_BEHOLDER) &&
              entities[i].character.state == STATE_ALIVE &&
              hasCondition(entities[i].character,
                  CONDITION_BEHOLDER_ANTIMAGIC_FACING)) ||
             isAbolethImage(entities[i]) ||
             hasCondition(entities[i].character,
                 CONDITION_ABOLETH_DOMINATED))) active = true;
    static uint8_t lastPhase = 255;
    const uint8_t phase = static_cast<uint8_t>((millis() / 300) & 1);
    if ((active && phase != lastPhase) || (!active && lastPhase != 255)) {
        backgroundNeedsRedraw = true;
        redrawType = REDRAW_FULL;
        needsRedraw = true;
    }
    lastPhase = active ? phase : 255;
}


void drawForestScreen()
{
    if (isCharacterSheetVisible())
    {
        drawCharacterSheet();
        return;
    }

    if (backgroundNeedsRedraw)
    {
        Serial.println("DRAWING FOREST BACKGROUND");
        drawMapBackground();
        backgroundNeedsRedraw = false;
    }

    drawMapEntities();
    drawMapCursor();
    redrawMapMessage();
}

void drawForestTile(int x, int y)
{

    int screenX = x * TILE_SIZE;
    int screenY = y * TILE_SIZE;
    // Draw the ground first.
    drawSpriteTransparent(screenX, screenY, grassTile);

    switch (getForestTile(x, y))
    {
        case TILE_TREE:
            drawSpriteTransparent(screenX, screenY, treeTile);
            break;

        default:
            break;
    }

    drawMapEffectOverlayAt(x, y);
}

void redrawForestTile(int x, int y)
{
    if (x < 0 || x >= FOREST_WIDTH ||
        y < 0 || y >= FOREST_HEIGHT)
    {
        return;
    }

    //--------------------------------------------------
    // Draw the map tile.
    //--------------------------------------------------

    drawForestTile(x, y);

    //--------------------------------------------------
    // Draw any entity on this tile.
    //--------------------------------------------------

    Entity* entity = getEntityAt(
        forestEntities,
        forestEntityCount,
        x,
        y);

    if (entity != nullptr)
    {
        drawEntity(*entity);
    }

    if (isInspectingEntities())
    {
        Entity* inspected = getInspectedEntity();

        if (inspected != nullptr &&
            inspected->x == x && inspected->y == y)
        {
            tft.drawRect(x * TILE_SIZE, y * TILE_SIZE,
                         TILE_SIZE, TILE_SIZE, ST77XX_YELLOW);
        }

        return;
    }

    if (isPlayerTargetingAbility())
    {
        drawAbilityRangeTile(x, y);

        if (isPlayerTargetingCenteredAbility())
        {
            Entity* caster = getActiveMapPlayer();
            if (caster != nullptr && entityOccupiesTile(*caster, x, y))
            {
                tft.drawRect(caster->x * TILE_SIZE,
                             caster->y * TILE_SIZE,
                             caster->spriteWidth,
                             caster->spriteHeight,
                             COLOR_AREA_TARGET);
            }
            return;
        }

        if (isPlayerTargetingDirectionalAbility())
        {
            drawDirectionalAbilityCursorTile(x, y);
            return;
        }

        if (isPlayerTargetingGroundAbility())
        {
            drawGroundAbilityCursorTile(x, y);
            return;
        }

        Entity* target = getSelectedAbilityTarget();

        if (target != nullptr && entityOccupiesTile(*target, x, y))
        {
            tft.drawRect(target->x * TILE_SIZE, target->y * TILE_SIZE,
                         target->spriteWidth, target->spriteHeight,
                         ST77XX_YELLOW);
        }

        return;
    }

    if (isPlayerTargetingAttack())
    {
        Entity* target = getSelectedAttackTarget();

        if (combat.attackType == COMBAT_ATTACK_MELEE)
        {
            Entity* player = getActiveMapPlayer();

            if (player != nullptr &&
                player->x + directionOffsets[moveDirection].dx == x &&
                player->y + directionOffsets[moveDirection].dy == y)
            {
                // Keep the cursor on the exact square selected by the
                // player, even when that square is part of a larger sprite.
                tft.drawRect(x * TILE_SIZE, y * TILE_SIZE,
                             TILE_SIZE, TILE_SIZE, ST77XX_YELLOW);
            }
        }
        else if (target != nullptr && entityOccupiesTile(*target, x, y))
        {
            tft.drawRect(target->x * TILE_SIZE, target->y * TILE_SIZE,
                         target->spriteWidth, target->spriteHeight,
                         ST77XX_YELLOW);
        }

        return;
    }

    //--------------------------------------------------
    // Draw the movement cursor if it is on this tile.
    //--------------------------------------------------

    Entity* player = getActiveMapPlayer();

    if (player != nullptr)
    {
        int cursorX = player->x + directionOffsets[moveDirection].dx;
        int cursorY = player->y + directionOffsets[moveDirection].dy;

        if (cursorX == x && cursorY == y)
        {
            tft.drawRect(x * TILE_SIZE, y * TILE_SIZE,
                         TILE_SIZE, TILE_SIZE, ST77XX_WHITE);
        }
    }
}

static void drawActiveTurnOutline(const Entity& entity)
{
    const bool multiplayerActive = isMultiplayerCombatActive();
    if (!combat.active && !multiplayerActive)
        return;

    const bool active = multiplayerActive
        ? isCurrentMultiplayerCombatant(entity)
        : getCurrentCombatant() == &entity;
    if (!active)
        return;

    tft.drawRect(entity.x * TILE_SIZE, entity.y * TILE_SIZE,
                 getEntityTileWidth(entity) * TILE_SIZE,
                 getEntityTileHeight(entity) * TILE_SIZE,
                 ST77XX_CYAN);
}

static uint16_t grayscaleColor(uint16_t color)
{
    const uint8_t red = ((color >> 11) & 0x1F) * 255 / 31;
    const uint8_t green = ((color >> 5) & 0x3F) * 255 / 63;
    const uint8_t blue = (color & 0x1F) * 255 / 31;
    const uint8_t gray =
        (static_cast<uint16_t>(red) * 30 +
         static_cast<uint16_t>(green) * 59 +
         static_cast<uint16_t>(blue) * 11) / 100;
    return ((gray >> 3) << 11) |
           ((gray >> 2) << 5) |
           (gray >> 3);
}

uint16_t getPoisonTintColor(uint16_t color)
{
    const uint16_t red = ((color >> 11) & 0x1F) / 2;
    const uint16_t green = ((color >> 5) & 0x3F);
    const uint16_t blue = (color & 0x1F) / 2;
    const uint16_t boostedGreen = (green + 63) / 2;
    return static_cast<uint16_t>(
        (red << 11) | (boostedGreen << 5) | blue);
}

static void drawConditionSpriteTransparent(
    int x, int y, const uint16_t* sprite, uint8_t width, uint8_t height,
    bool grayscale, bool poisoned, const ActionSprite* visualSprite = nullptr)
{
    if (sprite == nullptr)
        return;

    tft.startWrite();
    for (uint8_t row = 0; row < height; row++)
    {
        for (uint8_t col = 0; col < width; col++)
        {
            uint16_t color = pgm_read_word(&sprite[row * width + col]);
            if (color == 0xF81F)
                continue;
            if (grayscale)
                color = grayscaleColor(color);
            if (poisoned)
                color = getPoisonTintColor(color);
            int drawX = x + col;
            int drawY = y + row;
            if (visualSprite != nullptr)
            {
                switch (visualSprite->style)
                {
                    case ACTION_SPRITE_WEAPON:
                    case ACTION_SPRITE_RANGED:
                    case ACTION_SPRITE_NATURAL:
                        if (row < height * 3 / 4) drawX++;
                        break;
                    case WALK_SPRITE_HUMANOID:
                        if (row < height / 2) drawX++;
                        else if (row >= height * 3 / 4 && (col & 1) == 0)
                            drawX--;
                        break;
                    case WALK_SPRITE_LIGHT:
                        if (row < height * 2 / 3) drawX++;
                        else if ((col & 1) != 0) drawY--;
                        break;
                    case WALK_SPRITE_ROBE:
                        if (row < height / 2) drawX++;
                        else if (row >= height * 3 / 4) drawX--;
                        break;
                    case WALK_SPRITE_SPIDER:
                        drawX += row < height / 2 ? 1 : -1;
                        break;
                    case WALK_SPRITE_OOZE:
                        drawX += (row & 1) == 0 ? 1 : -1;
                        break;
                    case WALK_SPRITE_FLOAT:
                        if (row + 1 < height) drawY++;
                        break;
                    case HIT_SPRITE_RECOIL:
                        if (row < height * 3 / 4) drawX--;
                        else drawX++;
                        break;
                    case HIT_SPRITE_CROUCH:
                        drawY = y + height / 5 + row * 4 / 5;
                        break;
                    case HIT_SPRITE_COMPRESS:
                        drawY = y + height / 4 + row * 3 / 4;
                        break;
                    case ACTION_SPRITE_CAST:
                        break;
                }
            }
            if (drawX >= x && drawX < x + width &&
                drawY >= y && drawY < y + height)
                tft.writePixel(drawX, drawY, color);
        }
    }

    if (visualSprite != nullptr)
    {
        auto actionColor = [&](uint16_t color)
        {
            if (grayscale) color = grayscaleColor(color);
            if (poisoned) color = getPoisonTintColor(color);
            return color;
        };
        const uint16_t primary = actionColor(visualSprite->primaryColor);
        const uint16_t accent = actionColor(visualSprite->accentColor);
        const int right = x + width - 2;
        const int middle = y + height / 2;
        switch (visualSprite->style)
        {
            case ACTION_SPRITE_WEAPON:
                tft.writeLine(right - 5, middle + 3, right, middle - 2, primary);
                tft.writeLine(right - 4, middle + 3, right - 2, middle + 5, accent);
                break;
            case ACTION_SPRITE_RANGED:
                tft.writeLine(right - 6, middle, right, middle, primary);
                tft.writeLine(right - 2, middle - 2, right, middle, accent);
                tft.writeLine(right - 2, middle + 2, right, middle, accent);
                break;
            case ACTION_SPRITE_CAST:
                tft.writeLine(x + 2, y + 3, x + 6, y + 3, primary);
                tft.writeLine(x + 4, y + 1, x + 4, y + 5, primary);
                tft.writeLine(right - 4, y + 5, right, y + 5, accent);
                tft.writeLine(right - 2, y + 3, right - 2, y + 7, accent);
                break;
            case ACTION_SPRITE_NATURAL:
                tft.writeLine(x + 1, middle - 3, x + 5, middle + 1, primary);
                tft.writeLine(right - 4, middle + 1, right, middle - 3, accent);
                break;
            default:
                break;
        }
    }
    tft.endWrite();
}

void drawEntity(const Entity& entity)
{
    if (!entity.active)
        return;

    if ((gameState == GAME_DUNGEON || gameState == GAME_FOREST) &&
        (!isInsideActiveMap(entity.x, entity.y) ||
         entity.x + getEntityTileWidth(entity) > getActiveMapWidth() ||
         entity.y + getEntityTileHeight(entity) > getActiveMapHeight()))
    {
        return;
    }

    if (entity.type == ENTITY_PUZZLE_KEY)
    {
        const int x = entity.x * TILE_SIZE;
        const int y = entity.y * TILE_SIZE;
        tft.drawCircle(x + 5, y + 6, 3, ST77XX_YELLOW);
        tft.drawLine(x + 8, y + 8, x + 13, y + 13, ST77XX_YELLOW);
        tft.drawLine(x + 11, y + 11, x + 13, y + 9, ST77XX_YELLOW);
        return;
    }

    if (entity.type == ENTITY_LOOT)
    {
        drawDroppedItem(entity);
        return;
    }

    const int entityDrawY = entity.y * TILE_SIZE +
        (hasCondition(entity.character, CONDITION_PIT_BOTTOM) ? 4 : 0);
    if (hasCondition(entity.character, CONDITION_PIT_BOTTOM))
    {
        tft.fillRect(
            entity.x * TILE_SIZE + 2,
            entity.y * TILE_SIZE + 5,
            entity.spriteWidth > 4 ? entity.spriteWidth - 4 : entity.spriteWidth,
            entity.spriteHeight > 6 ? entity.spriteHeight - 6 : entity.spriteHeight,
            0x0841);
    }

    if (entity.type == ENTITY_MONSTER && entity.character.state == STATE_ALIVE)
    {
        if (entity.sprite == nullptr)
            return;

        Entity* player = getActiveMapPlayer();
        const bool hasCurrentLineOfSight = player != nullptr &&
            canSee(*player) && hasLineOfSightBetweenFootprintsAt(
                *player, player->x, player->y, entity);
        if (!hasCurrentLineOfSight)
        {
            drawConditionSpriteTransparent(
                entity.x * TILE_SIZE,
                entityDrawY,
                entity.sprite,
                entity.spriteWidth,
                entity.spriteHeight,
                true,
                hasCondition(entity.character, CONDITION_POISONED),
                getEntityVisualSprite(entity));
            drawActiveTurnOutline(entity);
            return;
        }
    }

    if (entity.sprite == nullptr)
        return;

    drawConditionSpriteTransparent(
        entity.x * TILE_SIZE,
        entityDrawY,
        entity.sprite,
        entity.spriteWidth,
        entity.spriteHeight,
        isAbolethImage(entity),
        hasCondition(entity.character, CONDITION_POISONED),
        getEntityVisualSprite(entity));
    drawActiveTurnOutline(entity);

    if (isAbolethImage(entity)) {
        const uint16_t shimmer = ((millis()/300)&1) ? 0xB0BF : 0x787F;
        tft.drawRect(entity.x*TILE_SIZE+1,entityDrawY+1,
            entity.spriteWidth-2,entity.spriteHeight-2,shimmer);
    }
    if (hasCondition(entity.character,CONDITION_ABOLETH_DOMINATED)) {
        const uint16_t aura = ((millis()/300)&1) ? 0xB01F : 0x6010;
        tft.drawRect(entity.x*TILE_SIZE-1,entityDrawY-1,
            entity.spriteWidth+2,entity.spriteHeight+2,aura);
    }

    if (entity.character.state == STATE_ALIVE &&
        (hasCondition(entity.character, CONDITION_PARALYZED) ||
         hasCondition(entity.character, CONDITION_ABERRATION_GRABBED) ||
         hasCondition(entity.character, CONDITION_CONFUSED) ||
         hasCondition(entity.character, CONDITION_FRIGHTENED) ||
         hasCondition(entity.character, CONDITION_SICKENED) ||
         hasCondition(entity.character, CONDITION_LIFE_DRAIN)))
    {
        const uint16_t statusColor =
            hasCondition(entity.character, CONDITION_PARALYZED) ? 0x07FF :
            hasCondition(entity.character, CONDITION_ABERRATION_GRABBED) ? 0xC3E0 :
            hasCondition(entity.character, CONDITION_CONFUSED) ? 0xFC1F :
            hasCondition(entity.character, CONDITION_FRIGHTENED) ? 0xF800 :
            hasCondition(entity.character, CONDITION_SICKENED) ? 0xBFE0 :
            0xA81F;
        tft.drawRect(entity.x * TILE_SIZE, entityDrawY,
            entity.spriteWidth, entity.spriteHeight, statusColor);
    }

    if (entity.character.state == STATE_ALIVE &&
        hasCondition(entity.character, CONDITION_HASTED))
    {
        const int x = entity.x * TILE_SIZE;
        const uint8_t phase = static_cast<uint8_t>((millis() / 120) % 3);
        const uint16_t auraColor = phase == 1 ? ST77XX_WHITE : 0x07FF;
        tft.drawFastVLine(x - 1 - phase, entityDrawY + 2,
                          entity.spriteHeight - 4, auraColor);
        tft.drawFastVLine(x + entity.spriteWidth + phase, entityDrawY + 2,
                          entity.spriteHeight - 4, auraColor);
    }

    if (entity.character.state == STATE_DEAD ||
        entity.character.state == STATE_TURNED ||
        (entity.type == ENTITY_PLAYER &&
         entity.character.state == STATE_UNCONSCIOUS))
    {
        int x = entity.x * TILE_SIZE;
        int y = entity.y * TILE_SIZE;

        tft.drawLine(x + 2, y + 2,
                     x + entity.spriteWidth - 3,
                     y + entity.spriteHeight - 3,
                     ST77XX_RED);
        tft.drawLine(x + entity.spriteWidth - 3, y + 2,
                     x + 2, y + entity.spriteHeight - 3,
                     ST77XX_RED);
    }
}

void redrawDirtyTiles()
{
    for (uint8_t i = 0; i < dirtyTileCount; i++)
    {
        switch (gameState)
        {
            case GAME_FOREST:
                redrawForestTile(
                    dirtyTiles[i].x,
                    dirtyTiles[i].y);
                break;

            case GAME_DUNGEON:
                redrawDungeonTile(
                    dirtyTiles[i].x,
                    dirtyTiles[i].y);
                break;

            default:
                break;
        }
    }

    dirtyTileCount = 0;

    redrawMapMessage();
}

namespace
{
struct QueuedSpellVisual
{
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
    uint32_t startedAt = 0;
};

QueuedSpellVisual queuedSpellVisual;
AbilityVisualEvent lastAbilityVisualEvent;
uint16_t nextAbilityVisualSerial = 1;

void queueSpellVisual(SpellVisualType type, bool recordEvent = true)
{
    queuedSpellVisual.type = type;
    queuedSpellVisual.startedAt = millis();
    if (recordEvent)
    {
        lastAbilityVisualEvent.serial = nextAbilityVisualSerial++;
        lastAbilityVisualEvent.type = type;
        lastAbilityVisualEvent.damageType = queuedSpellVisual.damageType;
        lastAbilityVisualEvent.animation = queuedSpellVisual.animation;
        lastAbilityVisualEvent.abilityID = queuedSpellVisual.abilityID;
        lastAbilityVisualEvent.tileCount = queuedSpellVisual.tileCount;
        for (uint8_t index = 0; index < queuedSpellVisual.tileCount; ++index)
            lastAbilityVisualEvent.tiles[index] = queuedSpellVisual.tiles[index];
        lastAbilityVisualEvent.sourceX = queuedSpellVisual.sourceX;
        lastAbilityVisualEvent.sourceY = queuedSpellVisual.sourceY;
        lastAbilityVisualEvent.targetX = queuedSpellVisual.targetX;
        lastAbilityVisualEvent.targetY = queuedSpellVisual.targetY;
    }
    needsRedraw = true;
}

void drawQueuedSpellVisual()
{
    if (queuedSpellVisual.type == SPELL_VISUAL_NONE)
        return;

    const uint32_t elapsed = millis() - queuedSpellVisual.startedAt;
    const bool eyeRay = queuedSpellVisual.animation == ANIM_EYE_RAY ||
        queuedSpellVisual.animation == ANIM_EYE_RAY_DISINTEGRATE;
    const uint8_t phase = eyeRay
        ? eyeRayAnimationPhase(elapsed)
        : static_cast<uint8_t>(elapsed / 55);
    if (phase >= 3)
    {
        queuedSpellVisual = QueuedSpellVisual{};
        needsRedraw = true;
        return;
    }

    uint16_t primary = ST77XX_BLUE;
    uint16_t highlight = ST77XX_WHITE;
    getDamageFlashColors(queuedSpellVisual.damageType, primary, highlight);
    if (queuedSpellVisual.animation == ANIM_EYE_RAY_DISINTEGRATE)
    {
        primary = 0xFC00;    // bright orange outer glow
        highlight = 0xFFE0;  // warm beam core
    }
    const uint16_t color = phase == 1 ? highlight : primary;

    if (queuedSpellVisual.type == SPELL_VISUAL_AREA)
    {
        int centerX = 0;
        int centerY = 0;
        for (uint8_t index = 0; index < queuedSpellVisual.tileCount; ++index)
        {
            centerX += queuedSpellVisual.tiles[index].x;
            centerY += queuedSpellVisual.tiles[index].y;
        }
        if (queuedSpellVisual.tileCount > 0)
        {
            centerX /= queuedSpellVisual.tileCount;
            centerY /= queuedSpellVisual.tileCount;
        }
        for (uint8_t index = 0; index < queuedSpellVisual.tileCount; ++index)
        {
            const AreaFlashTile& tile = queuedSpellVisual.tiles[index];
            const int distance = abs(tile.x - centerX) > abs(tile.y - centerY)
                ? abs(tile.x - centerX) : abs(tile.y - centerY);
            const bool visible = queuedSpellVisual.damageType == DAMAGE_ELECTRIC
                ? index * 3 < queuedSpellVisual.tileCount * (phase + 1)
                : distance <= phase;
            if (visible && isInsideActiveMap(tile.x, tile.y))
                tft.fillRect(tile.x * TILE_SIZE, tile.y * TILE_SIZE,
                             TILE_SIZE, TILE_SIZE, color);
        }
    }
    else if (queuedSpellVisual.type == SPELL_VISUAL_PROJECTILE)
    {
        if (queuedSpellVisual.animation == ANIM_ABOLETH_PSYCHIC)
        {
            const int sx = queuedSpellVisual.sourceX*TILE_SIZE+TILE_SIZE;
            const int sy = queuedSpellVisual.sourceY*TILE_SIZE+TILE_SIZE;
            const int tx = queuedSpellVisual.targetX*TILE_SIZE+TILE_SIZE/2;
            const int ty = queuedSpellVisual.targetY*TILE_SIZE+TILE_SIZE/2;
            const int x = sx + (tx-sx)*(phase+1)/3;
            const int y = sy + (ty-sy)*(phase+1)/3;
            tft.drawCircle(x,y,phase==2 ? 7 : 4+phase,0xC81F);
            tft.drawCircle(x,y,phase==2 ? 4 : 2+phase,0x8010);
            tft.fillCircle(x,y,2,ST77XX_WHITE);
        }
        else if (eyeRay)
        {
            const int sx = queuedSpellVisual.sourceX * TILE_SIZE +
                TILE_SIZE;
            const int sy = queuedSpellVisual.sourceY * TILE_SIZE +
                TILE_SIZE;
            const int tx = queuedSpellVisual.targetX * TILE_SIZE +
                TILE_SIZE / 2;
            const int ty = queuedSpellVisual.targetY * TILE_SIZE +
                TILE_SIZE / 2;
            if (phase == 0)
                tft.fillCircle(sx, sy, 4, highlight);
            if (phase < 2)
            {
                const int ex = phase == 0 ? sx + (tx - sx) / 3 : tx;
                const int ey = phase == 0 ? sy + (ty - sy) / 3 : ty;
                tft.drawLine(sx - 1, sy, ex - 1, ey, primary);
                tft.drawLine(sx + 1, sy, ex + 1, ey, primary);
                tft.drawLine(sx, sy - 1, ex, ey - 1, primary);
                tft.drawLine(sx, sy + 1, ex, ey + 1, primary);
                tft.drawLine(sx, sy, ex, ey, highlight);
            }
            else
            {
                tft.fillCircle(tx, ty, 6, primary);
                tft.fillCircle(tx, ty, 3, highlight);
            }
        }
        else
        {
        const int x = queuedSpellVisual.sourceX +
            (queuedSpellVisual.targetX - queuedSpellVisual.sourceX) *
            (phase + 1) / 3;
        const int y = queuedSpellVisual.sourceY +
            (queuedSpellVisual.targetY - queuedSpellVisual.sourceY) *
            (phase + 1) / 3;
        tft.fillCircle(x * TILE_SIZE + TILE_SIZE / 2,
                       y * TILE_SIZE + TILE_SIZE / 2,
                       phase == 2 ? 5 : 3, color);
        }
    }
    else
    {
        const int x = queuedSpellVisual.targetX * TILE_SIZE;
        const int y = queuedSpellVisual.targetY * TILE_SIZE;
        if (queuedSpellVisual.type == SPELL_VISUAL_PROTECTION)
        {
            const uint16_t protectionColor = queuedSpellVisual.abilityID ==
                ABILITY_SHIELD ? 0x7DFF : 0xBDF7;
            tft.drawRoundRect(x + phase, y + phase,
                              TILE_SIZE - phase * 2, TILE_SIZE - phase * 2,
                              3, protectionColor);
        }
        else
        {
            tft.fillCircle(x + TILE_SIZE / 2, y + TILE_SIZE / 2,
                           3 + phase * 2, color);
        }
    }
    needsRedraw = true;
}
}

  void playAreaDamageFlash(
    DamageType damageType,
    const AreaFlashTile* tiles,
    uint8_t tileCount)
{
    if (tiles == nullptr || tileCount == 0)
        return;

    queuedSpellVisual = QueuedSpellVisual{};
    queuedSpellVisual.damageType = damageType;
    queuedSpellVisual.tileCount = tileCount < MAX_DIRTY_TILES
        ? tileCount : MAX_DIRTY_TILES;
    for (uint8_t index = 0; index < queuedSpellVisual.tileCount; ++index)
        queuedSpellVisual.tiles[index] = tiles[index];
    queueSpellVisual(SPELL_VISUAL_AREA);
  }

  void playAbilityImpactFlash(AbilityImpactVisual visual,
                              DamageType damageType,
                              int tileX, int tileY)
  {
      if (!isInsideActiveMap(tileX, tileY))
          return;

      queuedSpellVisual = QueuedSpellVisual{};
      queuedSpellVisual.damageType = damageType;
      if (visual == IMPACT_HEAL)
          queuedSpellVisual.damageType = damageType == DAMAGE_NEGATIVE
              ? DAMAGE_NEGATIVE : DAMAGE_POSITIVE;
      queuedSpellVisual.targetX = static_cast<int8_t>(tileX);
      queuedSpellVisual.targetY = static_cast<int8_t>(tileY);
      queueSpellVisual(SPELL_VISUAL_IMPACT);
  }

void playAbilityProjectile(AbilityAnimation animation, DamageType damageType,
                           int sourceX, int sourceY, int targetX, int targetY)
{
    queuedSpellVisual = QueuedSpellVisual{};
    queuedSpellVisual.animation = animation;
    queuedSpellVisual.damageType = damageType;
    queuedSpellVisual.sourceX = static_cast<int8_t>(sourceX);
    queuedSpellVisual.sourceY = static_cast<int8_t>(sourceY);
    queuedSpellVisual.targetX = static_cast<int8_t>(targetX);
    queuedSpellVisual.targetY = static_cast<int8_t>(targetY);
    queueSpellVisual(SPELL_VISUAL_PROJECTILE);
}

void playProtectiveSpellVisual(AbilityID abilityID, int tileX, int tileY)
{
    queuedSpellVisual = QueuedSpellVisual{};
    queuedSpellVisual.abilityID = abilityID;
    queuedSpellVisual.targetX = static_cast<int8_t>(tileX);
    queuedSpellVisual.targetY = static_cast<int8_t>(tileY);
    queueSpellVisual(SPELL_VISUAL_PROTECTION);
}

const AbilityVisualEvent& getLastAbilityVisualEvent()
{
    return lastAbilityVisualEvent;
}

void replayAbilityVisualEvent(const AbilityVisualEvent& event)
{
    queuedSpellVisual = QueuedSpellVisual{};
    queuedSpellVisual.type = event.type;
    queuedSpellVisual.damageType = event.damageType;
    queuedSpellVisual.animation = event.animation;
    queuedSpellVisual.abilityID = event.abilityID;
    queuedSpellVisual.tileCount = event.tileCount < MAX_DIRTY_TILES
        ? event.tileCount : MAX_DIRTY_TILES;
    for (uint8_t index = 0; index < queuedSpellVisual.tileCount; ++index)
        queuedSpellVisual.tiles[index] = event.tiles[index];
    queuedSpellVisual.sourceX = event.sourceX;
    queuedSpellVisual.sourceY = event.sourceY;
    queuedSpellVisual.targetX = event.targetX;
    queuedSpellVisual.targetY = event.targetY;
    lastAbilityVisualEvent = event;
    queueSpellVisual(event.type, false);
}

DirtyTile dirtyTiles[MAX_DIRTY_TILES];
uint8_t dirtyTileCount = 0;

bool backgroundNeedsRedraw = true;

void markTileDirty(int x, int y)
{
    if (gameState == GAME_FOREST)
    {
        if (x < 0 || x >= FOREST_WIDTH ||
            y < 0 || y >= FOREST_HEIGHT)
        {
            return;
        }
    }
    else if (gameState == GAME_DUNGEON)
    {
        if (x < 0 || x >= ROOM_WIDTH ||
            y < 0 || y >= ROOM_HEIGHT)
        {
            return;
        }
    }

    // Don't add duplicates.
    for (uint8_t i = 0; i < dirtyTileCount; i++)
    {
        if (dirtyTiles[i].x == x &&
            dirtyTiles[i].y == y)
        {
            return;
        }
    }

    if (dirtyTileCount >= MAX_DIRTY_TILES)
        return;

    dirtyTiles[dirtyTileCount].x = x;
    dirtyTiles[dirtyTileCount].y = y;
    dirtyTileCount++;

    needsRedraw = true;
}

void markEntityFootprintDirtyAt(const Entity& entity, int x, int y)
{
    for (uint8_t offsetY = 0;
         offsetY < getEntityTileHeight(entity);
         offsetY++)
    {
        for (uint8_t offsetX = 0;
             offsetX < getEntityTileWidth(entity);
             offsetX++)
        {
            markTileDirty(x + offsetX, y + offsetY);
        }
    }
}

void markEntityFootprintDirty(const Entity& entity)
{
    markEntityFootprintDirtyAt(entity, entity.x, entity.y);
}


void drawSpriteTransparent(
    int x,
    int y,
    const uint16_t* sprite,
    uint8_t width,
    uint8_t height)
{
    tft.startWrite();

    for (uint8_t row = 0; row < height; row++)
    {
        for (uint8_t col = 0; col < width; col++)
        {
            uint16_t color =
                pgm_read_word(&sprite[row * width + col]);

            if (color != 0xF81F)
            {
                tft.writePixel(
                    x + col,
                    y + row,
                    color);
            }
        }
    }

    tft.endWrite();
}

void drawSpriteTransparent(int x, int y, const uint16_t* sprite)
{
    drawSpriteTransparent(
        x,
        y,
        sprite,
        SPRITE_W,
        SPRITE_H);
}

void drawSpriteTransparent64(
    int x,
    int y,
    const uint16_t* sprite)
{
    drawSpriteTransparent(
        x,
        y,
        sprite,
        START_W,
        START_H);
}

void refreshDisplay()
{
    // Inventory/loot is an opaque, full-screen modal. It owns the display
    // until it closes, at which point it schedules a normal full map redraw.
    if (isInventoryMenuOpen())
    {
        drawInventoryMenu();
        redrawType = REDRAW_NONE;
        needsRedraw = false;
        return;
    }

    // The sheet is an overlay-independent full-screen view. Drawing it here
    // lets both the menu action and the encoder long-press work from every
    // map state, even when no map redraw has been requested.
    if (isCharacterSheetVisible())
    {
        drawCharacterSheet();
        redrawType = REDRAW_NONE;
        needsRedraw = false;
        return;
    }

    //--------------------------------------------------
    // Draw the current game screen
    //--------------------------------------------------

    switch (gameState)
    {
        case GAME_START:
            drawStartScreen();
            break;

        case GAME_CHARACTER_CREATION:
            drawCharacterCreationScreen();
            break;

        case GAME_TOWN:
            if (!menuState.isOpen)
            {
                drawTownScreen();
            }
            break;

        case GAME_FOREST:

            if (menuState.isOpen)
                break;

            if (redrawType == REDRAW_FULL)
            {
                drawForestScreen();
                dirtyTileCount = 0;
            }
            else
            {
                redrawDirtyTiles();
            }

            break;

        case GAME_DUNGEON:

            if (menuState.isOpen)
                break;

            if (redrawType == REDRAW_FULL)
            {
                drawDungeonScreen();
                dirtyTileCount = 0;
            }
            else
            {
                redrawDirtyTiles();
            }

            break;

        default:
            break;
    }

    //--------------------------------------------------
    // Draw menu overlay
    //--------------------------------------------------

    if (menuState.isOpen)
    {
        drawMenu();
    }
    //--------------------------------------------------
    // combat border
    //--------------------------------------------------

    if (combat.active)
    {
        tft.drawRect(
            0,
            0,
            240,
            240,
            ST77XX_RED);
    }

    //--------------------------------------------------
    // Reset redraw flags
    //--------------------------------------------------

    redrawType = REDRAW_NONE;
    needsRedraw = false;
    drawQueuedSpellVisual();
}

void drawSpriteGrayscaleTransparent(
    int x, int y, const uint16_t* sprite, uint8_t width, uint8_t height)
{
    if (sprite == nullptr)
        return;

    tft.startWrite();
    for (uint8_t row = 0; row < height; row++)
    {
        for (uint8_t col = 0; col < width; col++)
        {
            const uint16_t color = pgm_read_word(&sprite[row * width + col]);
            if (color == 0xF81F)
                continue;

            tft.writePixel(x + col, y + row, grayscaleColor(color));
        }
    }
    tft.endWrite();
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "context_fields.h"
PFME_CONTEXT_FIELD(nativeTitleLastFrame);
PFME_CONTEXT_FIELD(dirtyTiles);
PFME_CONTEXT_FIELD(dirtyTileCount);
PFME_CONTEXT_FIELD(backgroundNeedsRedraw);
#endif
