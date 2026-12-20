"""Generate original transparent 16x16 RGB565 dungeon furniture and dressing."""
from pathlib import Path

TRANSPARENT = 0xF81F


def rgb(r, g, b):
    return (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)


K = rgb(35, 29, 27)       # deepest recess
WS = rgb(56, 43, 37)      # wood shadow
WD = rgb(83, 61, 47)      # weathered wood
WM = rgb(107, 78, 56)
WL = rgb(139, 108, 78)    # upper-left rim
WH = rgb(165, 135, 99)
IRON = rgb(70, 72, 70)
IRON_LIGHT = rgb(117, 119, 108)
RUST = rgb(124, 70, 47)
IVORY = rgb(173, 169, 145)
IVORY_LIGHT = rgb(212, 205, 175)
IVORY_DARK = rgb(110, 105, 88)
STONE = rgb(107, 109, 103)
STONE_LIGHT = rgb(151, 151, 139)
FLESH_DARK = rgb(65, 43, 64)
FLESH = rgb(105, 68, 105)
FLESH_LIGHT = rgb(143, 96, 135)
FLESH_PINK = rgb(159, 109, 130)
SLIME_DARK = rgb(38, 64, 41)
SLIME = rgb(60, 91, 49)
SLIME_LIGHT = rgb(117, 140, 65)
WEB = rgb(153, 153, 144)
WEB_LIGHT = rgb(187, 183, 168)


class Canvas:
    def __init__(self):
        self.pixels = [[TRANSPARENT for _ in range(16)] for _ in range(16)]

    def dot(self, x, y, color):
        if 0 <= x < 16 and 0 <= y < 16:
            self.pixels[y][x] = color

    def rect(self, x0, y0, x1, y1, color):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.dot(x, y, color)

    def line(self, x0, y0, x1, y1, color):
        dx, dy = abs(x1-x0), -abs(y1-y0)
        sx, sy = (1 if x0 < x1 else -1), (1 if y0 < y1 else -1)
        error = dx + dy
        while True:
            self.dot(x0, y0, color)
            if x0 == x1 and y0 == y1:
                break
            twice = 2 * error
            if twice >= dy:
                error += dy
                x0 += sx
            if twice <= dx:
                error += dx
                y0 += sy

    def oval(self, cx, cy, rx, ry, color):
        for y in range(max(0, cy-ry), min(15, cy+ry)+1):
            for x in range(max(0, cx-rx), min(15, cx+rx)+1):
                if ((x-cx)/max(rx,1))**2 + ((y-cy)/max(ry,1))**2 <= 1:
                    self.dot(x, y, color)


def crate():
    c = Canvas()
    c.rect(2, 4, 13, 13, WS); c.rect(3, 5, 12, 12, WM)
    c.rect(2, 3, 12, 5, WL); c.line(2, 3, 13, 4, WH)
    for y in (7, 10): c.line(3, y, 12, y+1, WD)
    c.line(4, 12, 11, 5, WS); c.line(5, 12, 12, 5, WL)
    for x in (3, 12): c.line(x, 5, x, 12, WD)
    for x, y in ((4,5),(11,6),(4,11),(11,12)):
        c.dot(x,y,IRON); c.dot(x-1,y,IRON_LIGHT)
    c.line(4, 14, 12, 14, K)
    return c


def barrel():
    c = Canvas()
    c.oval(8, 8, 5, 6, WS); c.oval(8, 7, 4, 5, WM)
    c.oval(8, 4, 5, 2, WD); c.line(4, 3, 10, 3, WL)
    for x in (6, 9, 11): c.line(x, 5, x-1 if x < 8 else x+1, 11, WD)
    for y in (6, 10):
        c.line(3, y, 12, y, IRON)
        c.line(4, y+1, 11, y+1, RUST)
    c.line(4, 5, 4, 11, WL); c.line(11, 6, 12, 10, K)
    c.line(5, 13, 10, 13, K); c.dot(5,4,WH); c.dot(10,4,IRON_LIGHT)
    return c


def chair():
    c = Canvas()
    c.rect(3, 2, 11, 8, WS); c.rect(4, 2, 10, 7, WM)
    c.line(4, 2, 10, 2, WL); c.rect(6, 4, 8, 6, TRANSPARENT)
    c.line(5, 5, 5, 7, WD); c.line(9, 5, 9, 7, WD)
    c.rect(2, 8, 12, 10, WD); c.line(2, 8, 11, 8, WH)
    c.line(3, 10, 12, 10, WS); c.rect(4, 11, 5, 14, WS)
    c.rect(10, 11, 11, 14, WS); c.dot(5,12,WL); c.dot(11,12,WL)
    c.dot(7,9,WM); c.dot(8,3,K)
    return c


def drawers():
    c = Canvas()
    c.rect(2, 3, 13, 14, WS); c.rect(3, 4, 12, 13, WD)
    c.rect(2, 2, 13, 4, WM); c.line(2, 2, 12, 2, WH)
    for top in (5, 8, 11):
        c.rect(4, top, 11, top+2, WM)
        c.line(4, top, 11, top, WL)
        c.line(4, top+2, 11, top+2, K)
        c.dot(7, top+1, IRON_LIGHT); c.dot(8, top+1, IRON)
    c.line(12, 5, 12, 13, K); c.dot(4,12,WH)
    return c


def chest(state):
    c = Canvas()
    c.rect(2, 7, 13, 14, WS); c.rect(3, 8, 12, 13, WM)
    c.line(3, 9, 12, 9, WD); c.line(3, 12, 12, 12, WD)
    c.line(2, 13, 13, 13, K); c.line(3, 8, 11, 8, WL)
    if state == 'closed':
        c.rect(1, 4, 14, 7, WD); c.rect(2, 3, 13, 4, WM)
        c.line(2, 3, 12, 3, WH); c.line(1, 7, 14, 7, K)
        c.line(4, 4, 4, 12, IRON); c.line(11, 4, 11, 12, IRON)
        c.rect(7, 7, 9, 10, IRON_LIGHT); c.dot(8, 9, K)
    else:
        c.rect(2, 1, 13, 5, WS); c.rect(3, 2, 12, 4, WM)
        c.line(3, 1, 12, 1, WH); c.line(2, 5, 13, 5, IRON)
        c.rect(3, 6, 12, 9, K)
        c.line(3, 6, 12, 6, IRON_LIGHT)
        c.line(4, 10, 4, 13, IRON); c.line(11, 10, 11, 13, IRON)
        if state == 'with':
            gold = rgb(169, 132, 57)
            c.oval(8, 8, 3, 1, gold); c.dot(7,7,IVORY_LIGHT)
            c.dot(10,7,WH)
    return c


def skull():
    c = Canvas()
    c.oval(8, 7, 5, 5, IVORY_DARK); c.oval(7, 6, 4, 4, IVORY)
    c.line(5, 3, 9, 3, IVORY_LIGHT); c.rect(5, 10, 10, 12, IVORY)
    c.rect(5, 7, 6, 8, K); c.rect(9, 7, 10, 8, K)
    c.dot(8,9,WS); c.dot(6,12,IVORY_DARK); c.dot(9,12,IVORY_DARK)
    c.dot(4,6,IVORY_LIGHT); c.dot(11,11,K)
    return c


def bones(variant):
    c = Canvas()
    if variant == 0:
        ends = ((2,12,12,5),(4,5,13,12))
    else:
        ends = ((2,8,13,11),(5,13,11,3))
    for x0,y0,x1,y1 in ends:
        c.line(x0,y0,x1,y1,IVORY_DARK)
        c.line(x0,y0-1,x1,y1-1,IVORY)
        for x,y in ((x0,y0),(x1,y1)):
            c.dot(x-1,y,IVORY_LIGHT); c.dot(x+1,y,IVORY)
    c.dot(8,13,IVORY_DARK)
    return c


def coffin():
    c = Canvas()
    c.oval(8, 8, 5, 7, K); c.rect(4, 3, 11, 12, WD)
    c.line(4, 3, 7, 1, WL); c.line(8, 1, 11, 3, WM)
    c.line(3, 5, 3, 11, WH); c.line(12, 4, 12, 12, WS)
    c.line(5, 13, 10, 13, WS); c.line(6, 14, 9, 14, K)
    c.line(8, 4, 8, 11, IRON); c.line(6, 7, 10, 7, IRON_LIGHT)
    c.dot(5,5,WH); c.dot(10,10,RUST)
    return c


def urn():
    c = Canvas()
    c.oval(8, 9, 4, 5, IVORY_DARK); c.oval(7, 8, 3, 4, STONE)
    c.rect(6, 3, 9, 5, STONE_LIGHT); c.line(5, 4, 10, 4, IVORY)
    c.line(5, 13, 10, 13, K); c.dot(5,7,IVORY_LIGHT)
    c.line(9,7,10,10,IVORY_DARK); c.dot(11,12,WS)
    return c


def sarcophagus():
    c = Canvas()
    c.oval(8, 8, 5, 7, IVORY_DARK)
    c.rect(4, 3, 11, 12, STONE)
    c.line(5, 2, 10, 2, STONE_LIGHT)
    c.line(3, 5, 3, 11, STONE_LIGHT)
    c.line(12, 5, 12, 12, K)
    c.line(5, 13, 10, 13, K)
    c.line(6, 5, 9, 5, IVORY_DARK)
    c.line(8, 5, 8, 11, IVORY_DARK)
    c.dot(5, 4, IVORY_LIGHT); c.dot(10, 10, WS)
    return c


def barrel_debris():
    c = Canvas()
    c.line(1, 13, 14, 13, K)
    c.line(2, 11, 10, 6, WS); c.line(2, 10, 10, 5, WL)
    c.line(5, 13, 13, 8, WD); c.line(6, 12, 13, 7, WH)
    c.line(3, 7, 9, 11, WM); c.line(3, 6, 9, 10, WL)
    c.line(5, 12, 13, 11, RUST)
    c.dot(11, 6, IRON_LIGHT); c.dot(4, 11, IRON)
    return c


def growth(variant):
    c = Canvas()
    c.oval(8, 10, 6, 4, FLESH_DARK)
    c.oval(7, 9, 5, 3, FLESH); c.oval(7, 8, 3, 2, FLESH_PINK)
    stalks = ((4,9,2,2),(7,8,6,1),(11,10,14,3)) if variant == 0 else \
             ((3,10,1,5),(8,8,10,2),(11,11,14,5))
    for x0,y0,x1,y1 in stalks:
        c.line(x0,y0,x1,y1,FLESH_DARK)
        c.dot(x1,y1,FLESH_LIGHT)
    c.line(4,8,8,6,FLESH_LIGHT)
    if variant == 0:  # Eye grows within, not on top of, the fleshy mass.
        c.oval(8,9,3,2,FLESH_LIGHT); c.oval(8,9,2,1,IVORY)
        c.dot(9,9,K); c.dot(7,8,IVORY_LIGHT)
    else:
        c.dot(5,7,FLESH_LIGHT); c.dot(11,8,FLESH_PINK)
    return c


def slime(variant):
    c = Canvas()
    c.oval(8, 12, 6, 2, SLIME_DARK)
    c.line(2,12,13,12,SLIME); c.line(4,11,10,11,SLIME)
    if variant == 0:
        c.dot(5,11,SLIME_LIGHT); c.line(8,12,11,12,SLIME_LIGHT)
        c.dot(13,11,SLIME_DARK)
    else:
        c.dot(3,10,SLIME_DARK); c.line(6,11,9,11,SLIME_LIGHT)
        c.dot(11,13,SLIME_LIGHT); c.dot(14,12,SLIME_DARK)
    return c


def web(variant):
    c = Canvas()
    if variant == 0:
        corner, edges = (1,1), [(14,2),(15,7),(12,14),(4,15)]
    else:
        corner, edges = (14,1), [(1,3),(0,10),(5,15),(13,14)]
    for x,y in edges: c.line(*corner,x,y,WEB)
    if variant == 0:
        for points in [[(4,2),(5,4),(4,6),(2,6)],
                       [(8,2),(10,5),(8,9),(4,11)],
                       [(12,3),(13,8),(10,12),(6,14)]]:
            for a,b in zip(points, points[1:]): c.line(*a,*b,WEB_LIGHT)
    else:
        for points in [[(11,2),(10,4),(12,5),(14,6)],
                       [(7,3),(5,7),(8,9),(12,11)],
                       [(3,5),(2,10),(6,13),(10,14)]]:
            for a,b in zip(points, points[1:]): c.line(*a,*b,WEB_LIGHT)
    return c


def eggs(variant):
    c = Canvas()
    sacs = [(5,10,3,4),(11,10,2,3)] if variant == 0 else \
           [(4,11,2,3),(9,9,3,5),(13,12,2,2)]
    for x,y,rx,ry in sacs:
        c.oval(x,y,rx,ry,IVORY_DARK)
        c.oval(x-1,y-1,max(1,rx-1),max(1,ry-1),IVORY)
        c.dot(x-1,y-2,IVORY_LIGHT); c.dot(x+1,y+1,WEB)
    c.line(2,14,13,14,WEB); c.line(4,4,3,10,WEB)
    return c


def claws(variant):
    c = Canvas()
    offset = 0 if variant == 0 else 1
    for x in (3,7,11):
        c.line(x+offset,3,x-2+offset,12,K)
        c.line(x+1+offset,3,x-1+offset,12,STONE_LIGHT)
        c.dot(x-2+offset,13,STONE)
    return c


def junk(variant):
    c = Canvas()
    c.line(1,13,13,13,K)
    if variant == 0:
        c.line(2,11,12,6,WS); c.line(2,10,12,5,WL)
        c.line(5,13,10,5,IRON); c.line(6,12,11,4,IRON_LIGHT)
        c.rect(2,12,6,13,WD); c.dot(10,11,RUST)
        c.oval(12,11,2,2,IRON); c.dot(11,10,IRON_LIGHT)
    else:
        c.line(2,7,12,12,WD); c.line(2,6,12,11,WL)
        c.line(4,13,12,6,WS); c.dot(8,8,RUST)
        c.oval(5,11,3,2,IRON); c.dot(4,10,IRON_LIGHT)
        c.dot(12,12,WH)
    return c


def rack():
    c = Canvas()
    c.line(2,11,13,11,WD); c.line(2,12,13,12,WS)
    c.line(4,4,10,10,IRON_LIGHT); c.line(11,3,6,10,IRON_LIGHT)
    c.line(4,4,4,2,IRON); c.line(11,3,12,2,IRON)
    c.line(3,8,6,8,RUST); c.line(9,8,12,8,RUST)
    c.dot(3,11,WH); c.dot(12,11,WH)
    return c


def shield():
    c = Canvas()
    c.oval(8,8,5,6,IRON); c.oval(7,7,4,5,WD)
    c.line(4,5,7,2,IRON_LIGHT); c.line(7,2,11,5,IRON_LIGHT)
    c.line(8,4,8,12,RUST); c.line(5,8,11,8,IRON)
    c.dot(6,5,WH); c.dot(10,11,K)
    return c


ASSETS = {
    'dungeonCrate16x16': crate(),
    'dungeonBarrel16x16': barrel(),
    'dungeonChair16x16': chair(),
    'dungeonDrawers16x16': drawers(),
    'chestclosed': chest('closed'),
    'chestopenwith': chest('with'),
    'chestopenwithout': chest('without'),
    'dungeonJunk16x16': junk(0),
    'dungeonJunkAlt16x16': junk(1),
    'dungeonRack16x16': rack(),
    'dungeonShield16x16': shield(),
    'dungeonSkull16x16': skull(),
    'dungeonBones16x16': bones(0),
    'dungeonBonesAlt16x16': bones(1),
    'dungeonCoffin16x16': coffin(),
    'dungeonSarcophagus16x16': sarcophagus(),
    'dungeonUrn16x16': urn(),
    'dungeonBarrelDebris16x16': barrel_debris(),
    'dungeonGrowthEye16x16': growth(0),
    'dungeonGrowth16x16': growth(1),
    'dungeonSlime16x16': slime(0),
    'dungeonSlimeAlt16x16': slime(1),
    'dungeonWeb16x16': web(0),
    'dungeonWebAlt16x16': web(1),
    'dungeonEggSac16x16': eggs(0),
    'dungeonEggSacAlt16x16': eggs(1),
    'dungeonClaws16x16': claws(0),
    'dungeonClawsAlt16x16': claws(1),
}


def definition(name, canvas):
    lines = [f'const uint16_t {name}[16 * 16] PROGMEM = {{']
    for row in canvas.pixels:
        lines.append('    ' + ','.join(f'0x{pixel:04X}' for pixel in row) + ',')
    lines.append('};')
    return '\n'.join(lines)


output = Path(__file__).resolve().parent.parent / 'src/graphics/dungeonart_assets.inc'
output.write_text(
    '// Generated by tools/generate_dungeon_art.py. 0xF81F is transparent.\n'
    + '\n\n'.join(definition(name, canvas) for name, canvas in ASSETS.items())
    + '\n', encoding='ascii')
