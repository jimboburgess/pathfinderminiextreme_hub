#pragma once

#include <stdint.h>

struct Dungeon;
struct Entity;

constexpr uint8_t DUNGEON_MIMIC_REPLACEMENT_CHANCE_PERCENT = 5;
// Close inspection uses a fixed DC adapted from the PF1e Mimic's +30
// Disguise bonus while imitating an object.
constexpr uint8_t MIMIC_SEARCH_DC = 30;

// Called once after all room furniture and puzzle rewards are generated.
bool selectDungeonMimicDisguise(Dungeon& dungeon,
    uint8_t chancePercent = DUNGEON_MIMIC_REPLACEMENT_CHANCE_PERCENT);

struct MimicSurpriseResult {
    bool attempted = false;
    bool hit = false;
    int damage = 0;
    bool grabbed = false;
};

MimicSurpriseResult resolveMimicSurprise(Entity& mimic, Entity& victim,
    int attackRoll, int damageRoll, int grabRoll);

// Resolves a single adjacent disguised object on the authoritative host.
bool revealDungeonMimicAt(Dungeon& dungeon, Entity& actor, int x, int y);
bool revealNearbyDungeonMimic(Dungeon& dungeon, Entity& actor);
bool isDungeonMimicDisguisedAt(const Dungeon& dungeon, int x, int y);
bool detectDungeonMimicAt(Dungeon& dungeon, int x, int y,
                          int perceptionTotal);

// Transfers a guarded chest's original reward back into the ordinary chest
// once its Mimic dies. Called from the one-time defeat transition.
void releaseMimicRewardChest(Entity& defeated);

// Handles only a defeated Mimic's guarded reward chest. The host owns the
// transfer; an inventory without room leaves the remaining items in place.
bool collectMimicRewardChest(Entity& chest, Entity& actor);
