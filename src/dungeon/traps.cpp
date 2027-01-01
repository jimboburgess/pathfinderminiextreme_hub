#include "dungeon/traps.h"

#include "dungeon/abilityresolver.h"
#include "dungeon/dungeon.h"

namespace
{
constexpr uint8_t MIN_TRAP_LEVEL = 1;
constexpr uint8_t MAX_TRAP_LEVEL = 20;

const TrapDefinition SPIKE_PLATE_DEFINITION = {
    TRAP_SPIKE_PLATE,
    "pressure plate",
    1,  // minimumLevel
    19, // basePerceptionDC: 20 at introductory trap level
    19, // baseDisableDC
    8,  // baseHP
    2,  // hardness
    DAMAGE_PIERCING,
    1,  // damageDice
    6,  // damageSides
    SAVE_REFLEX,
    ABILITY_NONE
};
const TrapDefinition ARROW_DEFINITION = {
    TRAP_ARROW, "arrow trap", 1, 20, 20, 10, 2,
    DAMAGE_PIERCING, 1, 8, SAVE_REFLEX, ABILITY_NONE
};
const TrapDefinition POISON_DART_DEFINITION = {
    TRAP_POISON_DART, "dart trap", 1, 21, 21, 8, 2,
    DAMAGE_PIERCING, 1, 1, SAVE_REFLEX, ABILITY_NONE
};
const TrapDefinition FIRE_DEFINITION = {TRAP_FIRE, "fire trap", 3, 14, 16, 12, 3, DAMAGE_FIRE, 2, 6, SAVE_REFLEX, ABILITY_NONE};
const TrapDefinition FROST_DEFINITION = {TRAP_FROST, "frost trap", 3, 14, 16, 12, 3, DAMAGE_COLD, 2, 6, SAVE_REFLEX, ABILITY_NONE};
const TrapDefinition ELECTRIC_DEFINITION = {TRAP_ELECTRIC, "electric trap", 4, 15, 17, 12, 3, DAMAGE_ELECTRIC, 2, 6, SAVE_REFLEX, ABILITY_NONE};
const TrapDefinition ACID_DEFINITION = {TRAP_ACID, "acid trap", 4, 15, 17, 12, 3, DAMAGE_ACID, 2, 6, SAVE_REFLEX, ABILITY_NONE};
const TrapDefinition GREASE_DEFINITION = {TRAP_GREASE, "grease trap", 1, 13, 15, 8, 2, DAMAGE_NONE, 0, 0, SAVE_REFLEX, ABILITY_GREASE};
const TrapDefinition WEB_DEFINITION = {TRAP_WEB, "web trap", 3, 15, 17, 10, 2, DAMAGE_NONE, 0, 0, SAVE_REFLEX, ABILITY_WEB};
const TrapDefinition SLEEP_DEFINITION = {TRAP_SLEEP, "sleep trap", 1, 14, 16, 8, 2, DAMAGE_NONE, 0, 0, SAVE_WILL, ABILITY_SLEEP};
const TrapDefinition COLOR_SPRAY_DEFINITION = {TRAP_COLOR_SPRAY, "color spray trap", 2, 14, 16, 8, 2, DAMAGE_NONE, 0, 0, SAVE_WILL, ABILITY_COLOR_SPRAY};
const TrapDefinition COLLAPSING_PIT_DEFINITION = {
    TRAP_COLLAPSING_PIT, "collapsing pit", 1, 20, 20, 12, 3,
    DAMAGE_BLUDGEONING, 1, 6, SAVE_REFLEX, ABILITY_NONE};
const TrapDefinition ENVIRONMENTAL_PIT_DEFINITIONS[] = {
    {TRAP_CONCEALED_PIT, "concealed pit", 1, 15, 15, 10, 0,
     DAMAGE_BLUDGEONING, 0, 6, SAVE_REFLEX, ABILITY_NONE},
    {TRAP_SPIKE_PIT, "spike pit", 1, 15, 15, 10, 0,
     DAMAGE_PIERCING, 1, 6, SAVE_REFLEX, ABILITY_NONE},
    {TRAP_WEAK_LEDGE, "crumbling ledge", 1, 15, 15, 10, 0,
     DAMAGE_BLUDGEONING, 0, 6, SAVE_REFLEX, ABILITY_NONE}
};

uint8_t clampTrapLevel(int level)
{
    if (level < MIN_TRAP_LEVEL)
        return MIN_TRAP_LEVEL;
    if (level > MAX_TRAP_LEVEL)
        return MAX_TRAP_LEVEL;
    return static_cast<uint8_t>(level);
}

uint8_t effectiveTrapLevel(const TrapInstance& trap)
{
    return clampTrapLevel(trap.level);
}

uint8_t magicalTrapSpellLevel(const TrapInstance& trap)
{
    const Ability* ability = getAbility(getTrapAbilityID(trap));
    if (ability != nullptr) return ability->level;
    // Elemental emitters have no AbilityID; use their existing difficulty tier.
    return trap.id == TRAP_ELECTRIC || trap.id == TRAP_ACID ? 3 : 2;
}

uint8_t clampToByte(unsigned value)
{
    return static_cast<uint8_t>(value > 255U ? 255U : value);
}

uint16_t clampPositiveDamage(int damage)
{
    if (damage <= 0)
        return 0;
    if (damage > 65535)
        return 65535;
    return static_cast<uint16_t>(damage);
}

bool isInsideRoom(int x, int y)
{
    return x >= 0 && x < ROOM_WIDTH && y >= 0 && y < ROOM_HEIGHT;
}

TrapDiscoveryResult attemptTrapDiscovery(
    TrapInstance& trap,
    int perceptionTotal,
    bool& attempted)
{
    if (getTrapDefinition(trap.id) == nullptr)
        return TRAP_DISCOVERY_NOT_ATTEMPTED;

    if (trap.discovered)
        return TRAP_DISCOVERY_ALREADY_KNOWN;

    if (attempted)
        return TRAP_DISCOVERY_NOT_ATTEMPTED;

    attempted = true;

    if (perceptionTotal < getTrapPerceptionDC(trap))
        return TRAP_DISCOVERY_FAILED;

    trap.discovered = true;
    return TRAP_DISCOVERY_SUCCESS;
}
}

const TrapDefinition* getTrapDefinition(TrapID id)
{
    switch (id)
    {
        case TRAP_SPIKE_PLATE:
            return &SPIKE_PLATE_DEFINITION;
        case TRAP_ARROW:
            return &ARROW_DEFINITION;
        case TRAP_POISON_DART:
            return &POISON_DART_DEFINITION;
        case TRAP_FIRE: return &FIRE_DEFINITION;
        case TRAP_FROST: return &FROST_DEFINITION;
        case TRAP_ELECTRIC: return &ELECTRIC_DEFINITION;
        case TRAP_ACID: return &ACID_DEFINITION;
        case TRAP_GREASE: return &GREASE_DEFINITION;
        case TRAP_WEB: return &WEB_DEFINITION;
        case TRAP_SLEEP: return &SLEEP_DEFINITION;
        case TRAP_COLOR_SPRAY: return &COLOR_SPRAY_DEFINITION;
        case TRAP_COLLAPSING_PIT: return &COLLAPSING_PIT_DEFINITION;
        case TRAP_CONCEALED_PIT:
        case TRAP_SPIKE_PIT:
        case TRAP_WEAK_LEDGE: return &ENVIRONMENTAL_PIT_DEFINITIONS[id - TRAP_CONCEALED_PIT];

        case TRAP_NONE:
        default:
            return nullptr;
    }
}

bool configureProjectileTrap(TrapInstance& trap, int sourceX, int sourceY,
                             Direction direction)
{
    if (!isProjectileTrap(trap) || !isInsideRoom(sourceX, sourceY))
        return false;
    trap.sourceX = static_cast<int8_t>(sourceX);
    trap.sourceY = static_cast<int8_t>(sourceY);
    trap.direction = direction;
    return true;
}

bool configureDirectionalTrap(TrapInstance& trap, int sourceX, int sourceY,
                              Direction direction)
{
    if (trap.id != TRAP_COLOR_SPRAY || !isInsideRoom(sourceX, sourceY))
        return false;
    trap.sourceX = static_cast<int8_t>(sourceX);
    trap.sourceY = static_cast<int8_t>(sourceY);
    trap.direction = direction;
    return true;
}

bool isProjectileTrap(const TrapInstance& trap)
{
    return trap.id == TRAP_ARROW || trap.id == TRAP_POISON_DART;
}

bool isElementalTrap(const TrapInstance& trap)
{
    return trap.id == TRAP_FIRE || trap.id == TRAP_FROST ||
        trap.id == TRAP_ELECTRIC || trap.id == TRAP_ACID;
}

AbilityID getTrapAbilityID(const TrapInstance& trap)
{
    const TrapDefinition* definition = getTrapDefinition(trap.id);
    return definition == nullptr ? ABILITY_NONE : definition->abilityId;
}

bool isSpellTrap(const TrapInstance& trap)
{
    return getTrapAbilityID(trap) != ABILITY_NONE;
}

bool isMagicalTrap(const TrapInstance& trap)
{
    return isSpellTrap(trap) || isElementalTrap(trap);
}

bool buildEnvironmentalAbilityContext(
    const TrapInstance& trap,
    EnvironmentalAbilityContext& context)
{
    if (!isSpellTrap(trap))
        return false;

    context.sourceX = trap.id == TRAP_COLOR_SPRAY
        ? trap.sourceX : trap.x;
    context.sourceY = trap.id == TRAP_COLOR_SPRAY
        ? trap.sourceY : trap.y;
    context.direction = trap.direction;
    context.effectiveLevel = effectiveTrapLevel(trap);
    context.saveDC = getTrapSaveDC(trap);
    return isInsideRoom(context.sourceX, context.sourceY);
}

uint8_t selectTrapLevel(uint8_t challengeLevel, uint8_t percentile)
{
    const uint8_t roll = percentile % 100;
    int offset = 0;

    if (roll < 23)
        offset = -2;
    else if (roll < 45)
        offset = -1;
    else if (roll < 68)
        offset = 0;
    else if (roll < 90)
        offset = 1;
    else if (roll < 95)
        offset = 2;
    else
        offset = 3;

    return clampTrapLevel(static_cast<int>(challengeLevel) + offset);
}

TrapID selectGeneratedTrapID(
    uint8_t challengeLevel,
    uint8_t categoryPercentile,
    uint8_t variant)
{
    const uint8_t roll = categoryPercentile % 100;

    // Mechanical traps remain the largest category. Elemental and spell
    // traps occupy separate slices so neither family displaces the other.
    if (roll < 18)
        return TRAP_SPIKE_PLATE;
    if (roll < 25)
        return TRAP_COLLAPSING_PIT;
    if (roll < 42)
        return TRAP_ARROW;
    if (roll < 55)
        return TRAP_POISON_DART;
    if (roll < 72)
    {
        if (challengeLevel < 3)
            return TRAP_SPIKE_PLATE;
        static const TrapID elemental[] = {
            TRAP_FIRE, TRAP_FROST, TRAP_ELECTRIC, TRAP_ACID};
        TrapID selected = elemental[variant % 4];
        const TrapDefinition* definition = getTrapDefinition(selected);
        return definition != nullptr && challengeLevel >= definition->minimumLevel
            ? selected : TRAP_FIRE;
    }

    if (roll < 82)
        return TRAP_GREASE;
    if (roll < 90)
        return TRAP_SLEEP;
    if (roll < 96)
        return challengeLevel >= 2 ? TRAP_COLOR_SPRAY : TRAP_GREASE;
    return challengeLevel >= 3 ? TRAP_WEB : TRAP_SLEEP;
}

uint8_t getTrapPerceptionDC(const TrapInstance& trap)
{
    if (isEnvironmentalPit(trap)) return 10 + ((trap.controlGroup >> 2) & 3) * 5;
    const TrapDefinition* definition = getTrapDefinition(trap.id);
    if (definition == nullptr)
        return 0;
    if (isMagicalTrap(trap))
        return static_cast<uint8_t>(25u + magicalTrapSpellLevel(trap));

    return clampToByte(
        static_cast<unsigned>(definition->basePerceptionDC) +
        effectiveTrapLevel(trap));
}

uint8_t getTrapDisableDC(const TrapInstance& trap)
{
    const TrapDefinition* definition = getTrapDefinition(trap.id);
    if (definition == nullptr)
        return 0;
    if (isMagicalTrap(trap))
        return static_cast<uint8_t>(25u + magicalTrapSpellLevel(trap));

    return clampToByte(
        static_cast<unsigned>(definition->baseDisableDC) +
        effectiveTrapLevel(trap));
}

uint16_t getTrapMaxHP(const TrapInstance& trap)
{
    const TrapDefinition* definition = getTrapDefinition(trap.id);
    if (definition == nullptr)
        return 0;

    return static_cast<uint16_t>(definition->baseHP) +
        static_cast<uint16_t>(effectiveTrapLevel(trap) - 1) * 2U;
}

uint8_t getTrapSaveDC(const TrapInstance& trap)
{
    if (isEnvironmentalPit(trap)) return 15;
    if (getTrapDefinition(trap.id) == nullptr)
        return 0;

    return static_cast<uint8_t>(
        10U + (static_cast<unsigned>(effectiveTrapLevel(trap)) + 1U) / 2U);
}

uint8_t getTrapDamageDice(const TrapInstance& trap)
{
    const TrapDefinition* definition = getTrapDefinition(trap.id);
    if (definition == nullptr)
        return 0;

    if (isCollapsingPit(trap))
        return getCollapsingPitDamageDice(trap);

    return clampToByte(
        static_cast<unsigned>(definition->damageDice) +
        (effectiveTrapLevel(trap) - 1U) / 4U);
}

bool isCollapsingPit(const TrapInstance& trap)
{
    return trap.id == TRAP_COLLAPSING_PIT || isEnvironmentalPit(trap);
}

bool isEnvironmentalPit(const TrapInstance& trap)
{
    return trap.id >= TRAP_CONCEALED_PIT && trap.id <= TRAP_WEAK_LEDGE;
}

uint8_t getCollapsingPitDepthFeet(const TrapInstance& trap)
{
    if (isEnvironmentalPit(trap)) return 5 * (1 + (trap.controlGroup & 3));
    return effectiveTrapLevel(trap) <= 4 ? 10 : 20;
}

uint8_t getCollapsingPitDamageDice(const TrapInstance& trap)
{
    return getCollapsingPitDepthFeet(trap) / 10;
}

CollapsingPitTile getCollapsingPitTile(
    const TrapInstance& trap, int x, int y)
{
    if (isEnvironmentalPit(trap))
        return x == trap.x && y == trap.y ? COLLAPSING_PIT_OPEN : COLLAPSING_PIT_OUTSIDE;
    if (!isCollapsingPit(trap) || x < trap.x - 1 || x > trap.x + 1 ||
        y < trap.y - 1 || y > trap.y + 1)
    {
        return COLLAPSING_PIT_OUTSIDE;
    }

    return x != trap.x && y != trap.y
        ? COLLAPSING_PIT_STABLE_CORNER
        : COLLAPSING_PIT_OPEN;
}

CollapsingPitFallResult resolveCollapsingPitFall(
    const TrapInstance& trap,
    int x,
    int y,
    bool flying,
    int acrobaticsTotal,
    int rolledDamage)
{
    CollapsingPitFallResult result;
    const CollapsingPitTile tile = getCollapsingPitTile(trap, x, y);
    result.affected = tile != COLLAPSING_PIT_OUTSIDE;
    if (!result.affected || flying)
        return result;

    if (tile == COLLAPSING_PIT_STABLE_CORNER)
    {
        result.acrobaticsAttempted = true;
        result.acrobaticsSucceeded =
            acrobaticsTotal >= COLLAPSING_PIT_ACROBATICS_DC;
        if (result.acrobaticsSucceeded)
            return result;
    }

    result.fell = true;
    result.damage = clampPositiveDamage(rolledDamage);
    return result;
}

TrapInstance* getTriggeredCollapsingPitAt(DungeonRoom& room, int x, int y)
{
    for (TrapInstance& trap : room.traps)
    {
        if (trap.triggered && isCollapsingPit(trap) &&
            getCollapsingPitTile(trap, x, y) != COLLAPSING_PIT_OUTSIDE)
        {
            return &trap;
        }
    }
    return nullptr;
}

const TrapInstance* getTriggeredCollapsingPitAt(
    const DungeonRoom& room, int x, int y)
{
    for (const TrapInstance& trap : room.traps)
    {
        if (trap.triggered && isCollapsingPit(trap) &&
            getCollapsingPitTile(trap, x, y) != COLLAPSING_PIT_OUTSIDE)
        {
            return &trap;
        }
    }
    return nullptr;
}

bool isOpenCollapsingPitTile(const DungeonRoom& room, int x, int y)
{
    const TrapInstance* pit = getTriggeredCollapsingPitAt(room, x, y);
    return pit != nullptr &&
        getCollapsingPitTile(*pit, x, y) == COLLAPSING_PIT_OPEN;
}

bool lowerRopeIntoCollapsingPit(TrapInstance& trap, int anchorX, int anchorY)
{
    if (!trap.triggered || !isCollapsingPit(trap) ||
        !isInsideRoom(anchorX, anchorY))
    {
        return false;
    }
    trap.sourceX = static_cast<int8_t>(anchorX);
    trap.sourceY = static_cast<int8_t>(anchorY);
    return true;
}

bool hasLoweredPitRope(const TrapInstance& trap)
{
    return trap.triggered && isCollapsingPit(trap) &&
        trap.sourceX >= 0 && trap.sourceY >= 0;
}

uint8_t getCollapsingPitClimbDC(
    const DungeonRoom& room, const TrapInstance& trap)
{
    int dc = COLLAPSING_PIT_CLIMB_DC;
    if (hasLoweredPitRope(trap))
        dc -= 5;
    for (int y = trap.y - 1; y <= trap.y + 1; y++)
    {
        for (int x = trap.x - 1; x <= trap.x + 1; x++)
        {
            if (isInsideRoom(x, y) && room.map.tiles[y][x] == TILE_CRATE)
                dc -= 2;
        }
    }
    if (dc < 5)
        dc = 5;
    return static_cast<uint8_t>(dc);
}

uint8_t getTrapDamageSides(const TrapInstance& trap)
{
    const TrapDefinition* definition = getTrapDefinition(trap.id);
    return definition != nullptr ? definition->damageSides : 0;
}

TrapInstance* getTrapAt(DungeonRoom& room, int x, int y)
{
    if (!isInsideRoom(x, y))
        return nullptr;

    for (TrapInstance& trap : room.traps)
    {
        if (trap.id != TRAP_NONE && trap.x == x && trap.y == y)
            return &trap;
    }

    return nullptr;
}

const TrapInstance* getTrapAt(const DungeonRoom& room, int x, int y)
{
    if (!isInsideRoom(x, y))
        return nullptr;

    for (const TrapInstance& trap : room.traps)
    {
        if (trap.id != TRAP_NONE && trap.x == x && trap.y == y)
            return &trap;
    }

    return nullptr;
}

bool addTrap(
    DungeonRoom& room,
    TrapID id,
    int x,
    int y,
    uint8_t level,
    SuspicionType suspicion,
    uint8_t controlGroup)
{
    const TrapDefinition* definition = getTrapDefinition(id);
    if (definition == nullptr || !isInsideRoom(x, y) ||
        getTrapAt(room, x, y) != nullptr)
    {
        return false;
    }

    for (TrapInstance& trap : room.traps)
    {
        if (trap.id != TRAP_NONE)
            continue;

        trap = TrapInstance{};
        trap.id = id;
        trap.x = static_cast<int8_t>(x);
        trap.y = static_cast<int8_t>(y);
        trap.level = clampTrapLevel(level);
        if (trap.level < definition->minimumLevel)
            trap.level = definition->minimumLevel;
        trap.suspicion = suspicion;
        trap.controlGroup = controlGroup;
        trap.hp = static_cast<int16_t>(getTrapMaxHP(trap));
        return true;
    }

    return false;
}

SuspicionType getSuspicionAt(const DungeonRoom& room, int x, int y)
{
    if (!isInsideRoom(x, y))
        return SUSPICION_NONE;

    for (const SuspicionInstance& suspicion : room.suspicions)
    {
        if (suspicion.type != SUSPICION_NONE &&
            suspicion.x == x && suspicion.y == y)
        {
            return suspicion.type;
        }
    }

    const TrapInstance* trap = getTrapAt(room, x, y);
    return trap != nullptr ? trap->suspicion : SUSPICION_NONE;
}

bool addSuspicion(
    DungeonRoom& room,
    SuspicionType type,
    int x,
    int y)
{
    if (type == SUSPICION_NONE || !isInsideRoom(x, y))
        return false;

    const SuspicionType existing = getSuspicionAt(room, x, y);
    if (existing != SUSPICION_NONE)
        return existing == type;

    for (SuspicionInstance& suspicion : room.suspicions)
    {
        if (suspicion.type != SUSPICION_NONE)
            continue;

        suspicion = SuspicionInstance{};
        suspicion.type = type;
        suspicion.x = static_cast<int8_t>(x);
        suspicion.y = static_cast<int8_t>(y);
        return true;
    }

    return false;
}

bool isTrapDiscovered(const DungeonRoom& room, int x, int y)
{
    const TrapInstance* trap = getTrapAt(room, x, y);
    return trap != nullptr && trap->discovered;
}

bool isTrapActive(const TrapInstance& trap)
{
    return getTrapDefinition(trap.id) != nullptr && trap.hp > 0 &&
        !trap.disabled && !trap.triggered && !trap.destroyed;
}

TrapVisualState getTrapVisualState(const TrapInstance& trap)
{
    // Final states deliberately win if old runtime data contains more than
    // one flag. A hidden trap stays represented only by its existing clue.
    if (trap.destroyed)
        return TRAP_VISUAL_DESTROYED;
    if (trap.disabled)
        return TRAP_VISUAL_DISABLED;
    if (trap.triggered)
        return TRAP_VISUAL_TRIGGERED;
    if (trap.charging)
        return TRAP_VISUAL_CHARGING;
    if (trap.discovered)
        return TRAP_VISUAL_ARMED;
    return TRAP_VISUAL_HIDDEN;
}

bool isTrapVisibleToParty(const TrapInstance& trap)
{
    return trap.id != TRAP_NONE &&
        getTrapVisualState(trap) != TRAP_VISUAL_HIDDEN;
}

TrapDiscoveryResult attemptManualTrapDiscovery(
    TrapInstance& trap,
    int perceptionTotal)
{
    return attemptTrapDiscovery(
        trap, perceptionTotal, trap.manualPerceptionAttempted);
}

TrapDiscoveryResult attemptTargetedTrapDiscovery(
    TrapInstance& trap,
    int perceptionTotal)
{
    bool attemptedThisSearch = false;
    return attemptTrapDiscovery(trap, perceptionTotal, attemptedThisSearch);
}

TrapDiscoveryResult attemptRogueTrapDiscovery(
    TrapInstance& trap,
    int perceptionTotal)
{
    return attemptTrapDiscovery(
        trap, perceptionTotal, trap.rogueDiscoveryAttempted);
}

const char* getTrapSearchFailureMessage(uint8_t index)
{
    static const char* const messages[] = {
        "You don't notice anything unusual.",
        "Nothing obvious stands out.",
        "You can't make anything of it.",
        "Your search is inconclusive.",
        "Whatever caught your attention remains unclear."
    };

    return messages[index % (sizeof(messages) / sizeof(messages[0]))];
}

TrapTriggerResult resolveTrapTrigger(
    TrapInstance& trap,
    bool saveSucceeded,
    int rolledDamage)
{
    TrapTriggerResult result;
    if (!isTrapActive(trap))
        return result;

    trap.triggered = true;
    trap.discovered = true;
    result.triggered = true;
    result.saveSucceeded = saveSucceeded;
    result.damage = saveSucceeded ? 0 : clampPositiveDamage(rolledDamage);
    return result;
}

TrapDamageResult damageTrap(
    TrapInstance& trap,
    int rawDamage,
    DamageType damageType)
{
    TrapDamageResult result;
    const TrapDefinition* definition = getTrapDefinition(trap.id);
    if (definition == nullptr || trap.destroyed || damageType == DAMAGE_NONE)
        return result;

    if (trap.hp <= 0)
    {
        trap.hp = 0;
        trap.destroyed = true;
        result.destroyed = true;
        return result;
    }

    result.incomingDamage = clampPositiveDamage(rawDamage);
    result.hardnessPrevented = result.incomingDamage < definition->hardness
        ? result.incomingDamage
        : definition->hardness;

    const uint16_t afterHardness =
        result.incomingDamage - result.hardnessPrevented;
    result.appliedDamage = afterHardness < static_cast<uint16_t>(trap.hp)
        ? afterHardness
        : static_cast<uint16_t>(trap.hp);

    trap.hp -= static_cast<int16_t>(result.appliedDamage);
    if (trap.hp <= 0)
    {
        trap.hp = 0;
        trap.destroyed = true;
        result.destroyed = true;
    }

    return result;
}

TrapDisableResult attemptDisableTrap(
    TrapInstance& trap,
    int disableTotal)
{
    if (getTrapDefinition(trap.id) == nullptr || !trap.discovered)
        return TRAP_DISABLE_NOT_ATTEMPTED;

    if (!isTrapActive(trap))
        return TRAP_DISABLE_ALREADY_INACTIVE;

    if (disableTotal < getTrapDisableDC(trap))
        return TRAP_DISABLE_FAILED;

    trap.disabled = true;
    return TRAP_DISABLE_SUCCESS;
}
