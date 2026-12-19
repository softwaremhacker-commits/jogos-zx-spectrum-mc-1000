#!/usr/bin/env python3
"""Gera src/map.h do Trans Am MC-1000: mapa original dos EUA em
52x40 tiles (3 bits por tile), desenhado a mao neste
script (nenhum dado do jogo original). Tiles:
0 oceano 1 terra 2 estrada 3 arvore 4 montanha 5 posto
6 predio 7 areia (lenta)"""
import os

W, H = 52, 40
OCEAN, LAND, ROAD, TREE, MOUNT, FUEL, BUILD, SAND = range(8)
m = [[OCEAN] * W for _ in range(H)]

# continente: (y, x_ini, x_fim) aproximando o contorno dos EUA
rows = [
    (3, 8, 34), (4, 6, 40), (5, 5, 46), (6, 5, 50), (7, 5, 52),
    (8, 5, 54), (9, 5, 55), (10, 5, 56), (11, 5, 56), (12, 5, 55),
    (13, 5, 55), (14, 6, 55), (15, 6, 54), (16, 6, 54), (17, 7, 54),
    (18, 7, 54), (19, 7, 54), (20, 8, 54), (21, 8, 54), (22, 8, 54),
    (23, 9, 54), (24, 9, 54), (25, 9, 53), (26, 10, 53), (27, 10, 53),
    (28, 11, 53), (29, 11, 52), (30, 12, 52), (31, 13, 52),
    (32, 14, 52), (33, 15, 52), (34, 16, 51), (35, 17, 51),
    (36, 19, 51), (37, 21, 51), (38, 23, 51), (39, 26, 51),
    (40, 30, 50), (41, 34, 49),
]
for y, a, b in rows:
    if y >= H:
        continue
    for x in range(a, min(b, W - 1) + 1):
        m[y][x] = LAND
# Grandes Lagos (entalhe de oceano no norte)
for y in range(5, 10):
    for x in range(40, 46):
        if y > 5 or x > 41:
            m[y][x] = OCEAN
for y in range(8, 12):
    m[y][44] = OCEAN
    m[y][45] = OCEAN
# Florida
for y in range(36, 40):
    for x in (49, 50, 51):
        if y < 39 or x == 50:
            m[y][x] = LAND
# deserto do sudoeste (areia lenta)
for y in range(24, 34):
    for x in range(9, 19):
        if m[y][x] == LAND:
            m[y][x] = SAND
# Montanhas Rochosas (faixa diagonal) e Apalaches
for y in range(6, 32):
    x = 15 + (y // 6)
    for dx in (0, 1):
        if m[y][x + dx] in (LAND, SAND):
            m[y][x + dx] = MOUNT
for y in range(14, 30):
    x = 47 - (y // 10)
    if m[y][x] == LAND and y % 2 == 0:
        m[y][x] = MOUNT

# estradas: horizontais e verticais ligando o pais
def hroad(y, a, b):
    for x in range(a, min(b, W - 1) + 1):
        if m[y][x] != OCEAN:
            m[y][x] = ROAD

def vroad(x, a, b):
    for y in range(a, min(b, H - 1) + 1):
        if m[y][x] != OCEAN:
            m[y][x] = ROAD

hroad(10, 7, 53); hroad(18, 8, 53); hroad(26, 11, 52); hroad(34, 17, 50)
vroad(10, 8, 30); vroad(20, 7, 36); vroad(30, 6, 40)
vroad(40, 12, 38); vroad(50, 10, 39)
# diagonal tipo Rota 66 (escadinha) de (12,26) a (38,18)
x, y = 12, 26
while x < 38:
    for _ in range(3):
        if m[y][x] != OCEAN:
            m[y][x] = ROAD
        x += 1
    if y > 18:
        y -= 1
        if m[y][x] != OCEAN:
            m[y][x] = ROAD

START = (30, 26)
TROPHIES = [(10, 10), (30, 10), (50, 12), (10, 26),
            (40, 18), (20, 34), (50, 38), (44, 26)]
FUELS = [(10, 18), (20, 10), (30, 18), (40, 26), (50, 18),
         (20, 26), (30, 34), (40, 34), (50, 34), (14, 26),
         (24, 18), (44, 18)]
keep_clear = set(TROPHIES) | set(FUELS) | {START}
for (x, y) in TROPHIES:
    m[y][x] = ROAD
for (x, y) in FUELS:
    m[y][x] = FUEL
m[START[1]][START[0]] = ROAD
# predios (cidades) perto de cruzamentos, fora da estrada
for (x, y) in [(31, 25), (29, 25), (41, 17), (39, 19), (21, 33),
               (49, 13), (11, 11), (45, 25), (31, 9), (19, 27)]:
    if m[y][x] in (LAND, SAND) and (x, y) not in keep_clear:
        m[y][x] = BUILD
# arvores: espalhamento deterministico na terra (mais no leste)
for y in range(H):
    for x in range(W):
        if m[y][x] != LAND or (x, y) in keep_clear:
            continue
        h = (x * 37 + y * 91 + x * y * 7) % 100
        density = 12 if x > 34 else 6
        near = any(abs(x - kx) <= 1 and abs(y - ky) <= 1
                   for (kx, ky) in keep_clear)
        if h < density and not near:
            m[y][x] = TREE

chars = "~.=#^F%:"
print("\n".join("".join(chars[m[y][x]] for x in range(W))
                for y in range(H)))
counts = [sum(row.count(i) for row in m) for i in range(8)]
print("tiles:", counts, "estrada+posto:", counts[2] + counts[5])

packed = []
for y in range(H):
    acc = 0
    bits = 0
    for x in range(W):
        acc |= m[y][x] << bits
        bits += 3
        while bits >= 8:
            packed.append(acc & 0xFF)
            acc >>= 8
            bits -= 8
    if bits:
        packed.append(acc & 0xFF)
packed.append(0)  # folga p/ leitura de 2 bytes
out = os.path.join(os.path.dirname(__file__), "..", "src", "map.h")
with open(out, "w") as f:
    f.write("/* Gerado por tools/gen_map.py - mapa original 52x40,\n"
            " * 3 bits por tile, 20 bytes por linha. Nao editar. */\n")
    f.write("static const unsigned char map_packed[%d] = {\n"
            % len(packed))
    for i in range(0, len(packed), 16):
        f.write("    " + ",".join("0x%02X" % v
                                  for v in packed[i:i + 16]) + ",\n")
    f.write("};\n")
    f.write("static const unsigned char trophy_xy[8][2] = {"
            + ",".join("{%d,%d}" % t for t in TROPHIES) + "};\n")
    f.write("static const unsigned char fuel_xy[%d][2] = {"
            % len(FUELS)
            + ",".join("{%d,%d}" % t for t in FUELS) + "};\n")
print("map.h:", len(packed), "bytes empacotados")
