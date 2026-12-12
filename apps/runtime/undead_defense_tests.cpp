#include "characters/conditions.h"
#include "data/entities.h"
#include "dungeon/combat.h"
#include "dungeon/monsters.h"
#include "dungeon/supernaturalundead.h"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
Entity target(MonsterID id) {
    Entity entity{};
    entity.active=true;
    entity.type=ENTITY_MONSTER;
    entity.monsterID=id;
    entity.monster=getMonster(id);
    entity.x=4; entity.y=4;
    entity.character.team=TEAM_MONSTER;
    entity.character.state=STATE_ALIVE;
    entity.character.creatureType=entity.monster->creatureType;
    entity.character.health.maxHP=500;
    entity.character.health.currentHP=500;
    return entity;
}
int hit(Entity& entity, int damage, DamageType type, bool magic=false) {
    return applyCombatDamage(entity,damage,type,magic).damageApplied;
}
}
int main() {
    try {
        auto skeleton=target(MONSTER_SKELETON);
        check(hit(skeleton,12,DAMAGE_SLASHING)==7 &&
              hit(skeleton,12,DAMAGE_PIERCING,true)==7 &&
              hit(skeleton,12,DAMAGE_BLUDGEONING)==12 &&
              hit(skeleton,12,DAMAGE_FIRE)==12,
              "skeletal DR applies to physical damage only");
        check(!canReceiveCondition(skeleton.character,CONDITION_POISONED) &&
              !canReceiveCondition(skeleton.character,CONDITION_PARALYZED),
              "undead biological and paralysis immunity");
        auto wraith=target(MONSTER_WRAITH);
        check(hit(wraith,12,DAMAGE_SLASHING)==0 &&
              hit(wraith,12,DAMAGE_SLASHING,true)==6 &&
              hit(wraith,12,DAMAGE_FIRE,true)==6 &&
              hit(wraith,12,DAMAGE_FORCE,true)==12 &&
              hit(wraith,12,DAMAGE_POSITIVE,true)==12,
              "incorporeal mundane, magical, force and positive paths");
        auto mummy=target(MONSTER_MUMMY);
        check(hit(mummy,12,DAMAGE_FIRE,true)==18,
              "Mummy vulnerability uses shared damage path");
        auto vampire=target(MONSTER_VAMPIRE);
        check(hit(vampire,12,DAMAGE_SLASHING)==7 &&
              hit(vampire,12,DAMAGE_SLASHING,true)==12 &&
              hit(vampire,12,DAMAGE_FIRE)==12,
              "Vampire DR ignores energy");
        auto knight=target(MONSTER_DEATH_KNIGHT);
        check(hit(knight,12,DAMAGE_SLASHING)==2 &&
              hit(knight,12,DAMAGE_SLASHING,true)==12 &&
              hit(knight,12,DAMAGE_ELECTRIC,true)==12,
              "Death Knight DR ignores energy");
        auto lich=target(MONSTER_LICH);
        check(hit(lich,12,DAMAGE_SLASHING,true)==2 &&
              hit(lich,12,DAMAGE_BLUDGEONING)==2 &&
              hit(lich,12,DAMAGE_BLUDGEONING,true)==12 &&
              hit(lich,12,DAMAGE_COLD,true)==0 &&
              hit(lich,12,DAMAGE_ELECTRIC,true)==0 &&
              hit(lich,12,DAMAGE_FIRE,true)==12,
              "Lich dual-bypass DR and elemental immunity");
        auto ancient=target(MONSTER_ANCIENT_LICH);
        check(hit(ancient,20,DAMAGE_SLASHING,true)==5 &&
              hit(ancient,20,DAMAGE_BLUDGEONING,true)==20,
              "Ancient Lich dual-bypass DR");
        std::cout << "PASS shared undead defense and immunity paths\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
