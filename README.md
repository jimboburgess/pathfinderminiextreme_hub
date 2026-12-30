Pathfinder Mini EXTREME 0.1.50

Release notes: [docs/RELEASE_0.1.50.md](docs/RELEASE_0.1.50.md).

In a dungeon or forest, choose Search from the action menu and select one of
the eight adjacent tiles. Searching can reveal modest supplies, hidden traps,
or a disguised Mimic. Use Disable Device on a discovered adjacent trap; both
actions cost a standard action in combat. Merchants announce their current
requested items when you enter their menus and show the extra selling gold
before a sale is confirmed.

HERE ARE FILES FOR CREATING A SIMPLE PATHFINDER BASED GAME.

Multiplayer Stage 1 architecture and audit: `docs/multiplayer-stage1.md`

Multiplayer Stage 2 exploration implementation: `docs/multiplayer-stage2.md`

Cross-platform migration plan: `docs/CROSS_PLATFORM_MIGRATION.md`

Native portable-leaf build and tests: `docs/NATIVE_BUILD.md`

IT RUNS ON AN ESP32-S3-ZERO ON A 240 X 240 TFT SCREEN.

AS ON 7/6/20206 IT IS PROGRAMMED TO RUN ON two BUTTONS, and an ec11 encoder
this is not an image of the game as it stands, the pokemon style battles have been removed and replaced by a tactical grid based battle system. 
<img width="1691" height="1221" alt="image" src="https://github.com/user-attachments/assets/631afe45-fe55-441c-944a-fd2711bef958" />


<img width="1074" height="858" alt="20260707_221149 1" src="https://github.com/user-attachments/assets/31d963bd-8dd0-4ebd-9a4b-a91b735b7db3" />

These are the parts you'll need or something similar.
I am using an 

ESP32-s3-zero

two simple buttons
A24 Round Tactile Button Caps

EC11 analog encoder

a piezo transducer

a 240x240 tft screen

also, if you want if portable add a battery and charging module

here are the pinouts used in version 0.22
// Display

#define TFT_SCL   12

#define TFT_SDA   11

#define TFT_RST   7

#define TFT_DC    9

#define TFT_CS    10

#define TFT_BL    8


// Encoder

#define ENCODER_CLK      1

#define ENCODER_DT       2

#define ENCODER_SW       3


// Buttons

#define BUTTON_A         4

#define BUTTON_B         5


//piezo

#define PIEZO_PIN 6



The eventual plan is to have a small RPG.

Character select
  
  Fighter
  
  Arcane Spell caster
  
  Rogue
  
  Cleric

Town
  Home, for rest
  
  Ye olde shoppe, for selling a buying gear and potions
  
  Castle, for accepting simple quests such as kill 10 goblins, find 200ft of rope, etc. 
  
  Barn, for chicken looking or horse peepin.
  
  perhaps othr characters to talk with.

Dungeons

  using the five room dungeon technique
  https://donjon.bin.sh/fantasy/5_room/

  
  Entrance and Guardian: An initial challenge or obstacle that establishes the dungeon's theme and keeps casual looters out.
  
  Puzzle or Roleplaying Challenge: A mental or social trial that provides a change of pace from straight combat.
  
  Trick or Setback: A trap, red herring, or unexpected complication designed to build tension.
  
  Climax, Big Battle, or Conflict: The major boss fight or final confrontation of the adventure.
  
  Reward, Revelation, or Plot Twist: The resolution, where the players receive their loot, discover a secret.

  Eventually, One player can join with other players to complete dungeons. using ESP NOW connections.

  
Add more type of enemies

goblins

oozes

undead skeleton, necromancer, spirits

demons/devils

elementals or giants

classic beasts i.e. owlbear

dragons





  
  main.ino
│
├── setup()
├── loop()


buttons.ino

├── handleButtons()

├── handleStartButtons()

├── handleBattleButtons()

└── handleEndScreenButtons()


│
battle.ino
│
├── performAttack()


├── takePlayerTurn()


├── takeEnemyTurn()


├── useHealingPotion()


├── defend()


├── runAway()


└── resetBattle()


│
display.ino
│


├── drawStartScreen()


├── drawStartAnimation()


├── drawBattleScreen()


├── drawBattleSprites()


└── drawCriticalHit()


│
enemies.ino
│


└── generateGoblin()
│


potions.ino
│


└── usePotion()
│


sprites.cpp


sprites.h


characters.h


battle.h

