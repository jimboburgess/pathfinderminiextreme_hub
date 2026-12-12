#include "monstersprites.h"

// Original 16x16 RGB565 silhouettes. Magenta is the renderer's transparency.
#define T 0xF81F
#define O 0xE73C
#define D 0x2104
#define R 0x8A83
#define M 0x7BEF
#define W 0xFFFF
#define G 0x07FF
#define B 0xA325

const uint16_t skeletonArcher16x16[SPRITE_W * SPRITE_H] PROGMEM = {
 T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,
 T,T,T,T,T,T,D,D,D,T,T,T,T,B,T,T,
 T,T,T,T,T,D,O,O,O,D,T,T,B,T,B,T,
 T,T,T,T,T,O,D,O,D,O,T,B,T,T,B,T,
 T,T,T,T,T,O,D,O,D,O,B,T,T,T,B,T,
 T,T,T,T,T,D,O,O,O,D,B,T,T,T,B,T,
 T,T,T,T,T,T,D,O,D,B,T,T,T,B,T,T,
 T,T,T,T,O,O,D,O,D,B,T,T,B,T,T,T,
 T,T,T,O,D,D,D,O,D,B,T,B,T,T,T,T,
 T,T,T,T,O,T,D,O,D,B,B,T,T,T,T,T,
 T,T,T,T,T,T,D,O,D,B,T,T,T,T,T,T,
 T,T,T,T,T,T,O,D,O,T,T,T,T,T,T,T,
 T,T,T,T,T,O,D,T,D,O,T,T,T,T,T,T,
 T,T,T,T,O,D,T,T,T,D,O,T,T,T,T,T,
 T,T,T,T,D,T,T,T,T,T,D,T,T,T,T,T,
 T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,T
};

const uint16_t skeletalWarrior16x16[SPRITE_W * SPRITE_H] PROGMEM = {
 T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,
 T,T,T,T,T,T,R,R,R,T,T,T,T,M,T,T,
 T,T,T,T,T,R,O,O,O,R,T,T,T,M,T,T,
 T,T,T,T,T,O,D,O,D,O,T,T,T,M,T,T,
 T,T,T,T,T,O,D,O,D,O,T,T,T,M,T,T,
 T,T,T,T,T,R,O,O,O,R,T,T,T,M,T,T,
 T,T,T,T,R,M,R,O,R,M,R,T,T,M,T,T,
 T,T,T,R,M,M,M,M,M,M,M,R,T,M,T,T,
 T,T,R,M,M,R,M,O,M,R,M,M,R,M,T,T,
 T,T,R,M,M,R,M,O,M,R,M,M,R,M,T,T,
 T,T,T,R,M,M,M,O,M,M,M,R,T,M,T,T,
 T,T,T,T,R,M,R,O,R,M,R,T,T,M,T,T,
 T,T,T,T,T,R,O,R,O,R,T,T,T,T,T,T,
 T,T,T,T,R,O,R,T,R,O,R,T,T,T,T,T,
 T,T,T,T,R,R,T,T,T,R,R,T,T,T,T,T,
 T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,T
};

const uint16_t skeletalChampion16x16[SPRITE_W * SPRITE_H] PROGMEM = {
 T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,
 T,T,T,T,T,T,R,T,R,T,T,T,T,W,T,T,
 T,T,T,T,T,R,M,M,M,R,T,T,T,W,T,T,
 T,T,T,T,R,M,M,G,M,M,R,T,T,W,T,T,
 T,T,T,T,R,M,D,O,D,M,R,T,T,W,T,T,
 T,T,T,T,R,M,D,O,D,M,R,T,T,W,T,T,
 T,T,T,T,T,R,O,O,O,R,T,T,T,W,T,T,
 T,T,T,T,R,M,R,O,R,M,R,T,T,W,T,T,
 T,T,T,R,M,M,M,M,M,M,M,R,T,W,T,T,
 T,T,R,M,M,R,M,G,M,R,M,M,R,W,T,T,
 T,T,R,M,M,R,M,G,M,R,M,M,R,W,T,T,
 T,T,T,R,M,M,M,M,M,M,M,R,T,W,T,T,
 T,T,T,T,R,M,R,M,R,M,R,T,T,W,T,T,
 T,T,T,T,R,O,R,T,R,O,R,T,T,W,T,T,
 T,T,T,T,R,R,T,T,T,R,R,T,T,W,T,T,
 T,T,T,T,T,T,T,T,T,T,T,T,T,T,T,T
};

#undef B
#undef G
#undef W
#undef M
#undef R
#undef D
#undef O
#undef T
