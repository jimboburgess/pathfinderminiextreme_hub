#ifndef PFME_SHADY_FELLOW_H
#define PFME_SHADY_FELLOW_H
#include "characters/items.h"
struct Character;
struct Menu;
bool isShadyFellowRootMenu(const Menu* menu);
enum class ShadyResult : uint8_t { SUCCESS, INVALID, NOT_OWNED, NO_GOLD, NO_ROOM };
ShadyResult buyShadyMasterwork(Character& buyer, ItemID id);
ShadyResult upgradeShadyItem(Character& buyer, bool equipped, uint8_t index,
                             const ItemInstance& expected, const ItemInstance& proposed);
void openShadyFellow();
void shadyBuyMenu();
void shadySelectMenu(uint8_t type);
void shadyChooseItem(uint8_t row);
void shadyChooseUpgrade(uint8_t row);
void shadyConfirm(bool yes);
void shadyBuy(uint8_t row);
bool cancelShadyMenu();
#endif
