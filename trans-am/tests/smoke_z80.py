#!/usr/bin/env python3
"""Smoke test do Trans Am MC-1000 num emulador Z80 generico.

Uso: smoke_z80.py <binario-gaming> <rg6|cg6>
Ex.: smoke_z80.py transam-rg6 rg6

Nao usa a BIOS: carrega o binario em 0x0100, entra em 0x0200
(modo gaming/TLOAD), simula AY-3-8910 (reg7 comecando errado de
proposito), porta 0x80 e IRQ de 368 Hz, e le variaveis do .map.
Gera preview-<modo>.png e preview-<modo>-title.png.

Matriz simulada (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "transam-rg6"
MODE = sys.argv[2] if len(sys.argv) > 2 else "rg6"
CG6 = MODE == "cg6"
SCR_W = 128 if CG6 else 256
HUD_H = 32 if CG6 else 48
VIDEO_PORT = 0x98 if CG6 else 0x9E

symbols = {}
for line in open(BIN + ".map"):
    mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
    if mm:
        symbols[mm.group(1)] = int(mm.group(2), 16)
for name in ("_game_state", "_car_px", "_car_py", "_heading",
             "_speed", "_fuel", "_damage", "_lives", "_trophies",
             "_score", "_elapsed_sec", "_cam_x", "_cam_y",
             "_crash_count", "_refuel_count", "_dbg_enemy_x",
             "_dbg_enemy_y", "_control_joystick_mode"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name, "no .map)")
        sys.exit(1)


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038,
                                bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x3FFF
        self.ay_reg = 0
        self.ay_regs = [0] * 16
        self.ay_regs[7] = 0xFF
        self.keylatch = 0xFF
        self.video_mode = None
        self.pressed = {line: 0 for line in range(8)}
        self.reg7_writes = 0
        self.latches_seen = set()
        self.direction_violations = 0
        self.m.set_output_callback(self.on_output)
        self.m.set_input_callback(self.on_input)

    def on_output(self, port, value):
        port &= 0xFF
        if port == 0x80:
            self.video_mode = value
        elif port == 0x20:
            self.ay_reg = value & 0x0F
        elif port == 0x60:
            reg = self.ay_reg
            if reg == 7:
                self.reg7_writes += 1
            if reg == 14:
                if self.ay_regs[7] & 0x40:
                    self.keylatch = value
                    self.latches_seen.add(value)
                else:
                    self.direction_violations += 1
            self.ay_regs[reg] = value

    def on_input(self, port):
        port &= 0xFF
        if port == 0x40:
            if self.ay_reg == 15:
                if self.ay_regs[7] & 0x80:
                    self.direction_violations += 1
                    return self.ay_regs[15]
                data = 0xFF
                for line, mask in self.pressed.items():
                    if not (self.keylatch >> line) & 1:
                        data &= ~mask
                return data & 0xFF
            return self.ay_regs[self.ay_reg]
        return 0xFF

    def run(self, sec, sample=None):
        steps = int(sec * 368)
        for i in range(steps):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()
            if sample is not None and i % 6 == 0:
                sample(self)

    def press(self, line, mask, sec=0.3):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.3)

    def hold(self, keys, sec):
        for line, mask in keys:
            self.pressed[line] |= mask
        self.run(sec)
        for line, mask in keys:
            self.pressed[line] &= ~mask

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def car_unit(self):
        return self.var("_car_px") >> 4, self.var("_car_py") >> 4

    def teleport(self, tx, ty, heading=0, speed=0):
        def sample(s):
            s.poke("_car_px", (tx * 16 + 8) << 4)
            s.poke("_car_py", (ty * 16 + 8) << 4)
            s.poke("_heading", heading)
            s.poke("_speed", speed)
        self.run(0.25, sample=sample)
        self.run(0.2)

    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y * 32 + (x // (4 if CG6 else 8))]
        if CG6:
            return (b >> (6 - (x & 3) * 2)) & 3
        return (b >> (7 - (x & 7))) & 1

    def lit(self, y0=0, y1=192):
        n = 0
        for y in range(y0, y1):
            for x in range(SCR_W):
                if self.pixel(x, y):
                    n += 1
        return n


def save_preview(sim, png):
    if CG6:
        palette = [(0, 200, 0), (240, 220, 0), (0, 60, 220),
                   (220, 30, 30)]
    else:
        palette = [(0, 0, 0), (255, 255, 255)]
    from PIL import Image
    img = Image.new("RGB", (SCR_W, 192))
    img.putdata([palette[sim.pixel(x, y)]
                 for y in range(192) for x in range(SCR_W)])
    img = img.resize((SCR_W * 3, 576), Image.NEAREST)
    img.save(png)
    print(png, "atualizado")


checks = []


def check(name, ok, detail=""):
    checks.append(ok)
    print(("OK  " if ok else "FALHA"), name, detail)


# ---------- cenario 1: titulo, teclado, dirigir, taca, posto
sim = Sim()
sim.run(3)
check("video %s (porta 0x80=0x%02X)" % (MODE.upper(), VIDEO_PORT),
      sim.video_mode == VIDEO_PORT, hex(sim.video_mode or 0))
check("reg7 configurado (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y5/Y7",
      {0xFE, 0xFD, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: pagina 0x0100 inicializada",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and
      mem[0x106] == 0x00 and mem[0x11B] == 0xFF and
      mem[0x120] == 0xC9 and mem[0x125] == 0xFF and
      mem[0x130] == 0xC9 and mem[0x163] == 0x00 and
      mem[0x164] == 0x80)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (mapa + textos)", sim.lit() > 1500,
      str(sim.lit()))
save_preview(sim, "preview-%s-title.png" % MODE)

sim.press(5, 0x02)                  # M comeca (teclado)
sim.run(2)
check("M comeca no modo teclado",
      sim.var("_control_joystick_mode") == 0 and
      sim.var("_game_state") == 1 and sim.var("_lives") == 3 and
      sim.var("_fuel") == 1000 and sim.var("_trophies") == 0,
      "vidas=%d gasolina=%d" % (sim.var("_lives"),
                                sim.var("_fuel")))
check("HUD + janela + minimapa desenhados",
      sim.lit(0, HUD_H) > 200 and sim.lit(HUD_H, 192) > 300,
      "hud=%d janela=%d" % (sim.lit(0, HUD_H), sim.lit(HUD_H, 192)))

x0, y0 = sim.car_unit()
sim.hold([(1, 0x04)], 1.2)          # Q acelera p/ leste
x1, _ = sim.car_unit()
check("Q acelera e o carro anda p/ leste",
      sim.var("_speed") > 30 and x1 > x0 + 20,
      "vel=%d x %d->%d" % (sim.var("_speed"), x0, x1))
sim.poke("_invuln", 0)              # sem piscar na previa
sim.run(0.4)
save_preview(sim, "preview-%s.png" % MODE)
cam0 = sim.var("_cam_x")
sim.hold([(1, 0x04)], 1.0)
check("camera rola com o carro", sim.var("_cam_x") > cam0,
      "cam_x %d->%d" % (cam0, sim.var("_cam_x")))
h0 = sim.var("_heading")
sim.hold([(1, 0x04), (7, 0x02)], 0.5)   # Q+O vira esquerda
check("O vira a esquerda", sim.var("_heading") != h0,
      "rumo %d->%d" % (h0, sim.var("_heading")))
h1 = sim.var("_heading")
sim.hold([(1, 0x04), (0, 0x04)], 0.5)   # Q+P vira direita
check("P vira a direita", sim.var("_heading") != h1,
      "rumo %d->%d" % (h1, sim.var("_heading")))
sim.hold([(1, 0x01)], 1.2)          # A freia e da re
check("A freia e engata a re", sim.var("_speed") < 0,
      "vel=%d" % sim.var("_speed"))

# taca: teleporta para o tile da taca (10,10)
sim.teleport(10, 10)
sim.run(0.5)
check("recolhe a taca e pontua",
      sim.var("_trophies") == 1 and sim.var("_score") >= 1000,
      "tacas=%d pontos=%d" % (sim.var("_trophies"),
                              sim.var("_score")))
# posto: gasolina baixa, parado no posto (10,18)
sim.poke("_fuel", 200)
sim.teleport(10, 18)
sim.run(0.4)
check("posto reabastece parado",
      sim.var("_fuel") > 200 and sim.var("_refuel_count") > 0,
      "gasolina=%d" % sim.var("_fuel"))
# batida: rumo oeste na costa (10,26) em velocidade
crashes0 = sim.var("_crash_count")
dmg0 = sim.var("_damage")
sim.teleport(11, 26, heading=8, speed=80)
sim.hold([(1, 0x04)], 2.5)
check("batida em obstaculo danifica",
      sim.var("_crash_count") > crashes0 or
      sim.var("_damage") > dmg0,
      "batidas=%d dano=%d" % (sim.var("_crash_count"),
                              sim.var("_damage")))
check("tempo correndo", sim.var("_elapsed_sec") >= 3,
      str(sim.var("_elapsed_sec")))

# ---------- cenario 2: rival persegue
sim2 = Sim()
sim2.run(3)
sim2.press(5, 0x02)
sim2.run(2)
best = 10 ** 9
for _ in range(40):
    sim2.run(0.25)
    cx, cy = sim2.car_unit()
    d = abs(sim2.var("_dbg_enemy_x") - cx) + \
        abs(sim2.var("_dbg_enemy_y") - cy)
    best = min(best, d)
check("carro rival persegue o jogador",
      best < 120 or sim2.var("_damage") > 0,
      "menor distancia=%d dano=%d" % (best, sim2.var("_damage")))

# ---------- cenario 3: joystick
sim3 = Sim()
sim3.run(3)
sim3.press(1, 0x20)                 # fogo comeca (joystick)
sim3.run(2)
check("fogo comeca no modo joystick",
      sim3.var("_control_joystick_mode") == 1 and
      sim3.var("_game_state") == 1)
x0, _ = sim3.car_unit()
sim3.hold([(1, 0x02)], 1.0)         # cima acelera
x1, _ = sim3.car_unit()
check("joystick cima acelera", sim3.var("_speed") > 30 and x1 > x0,
      "vel=%d x %d->%d" % (sim3.var("_speed"), x0, x1))
h0 = sim3.var("_heading")
sim3.hold([(1, 0x02), (1, 0x08)], 0.5)  # cima+esquerda
check("joystick esquerda vira", sim3.var("_heading") != h0,
      "rumo %d->%d" % (h0, sim3.var("_heading")))
sim3.hold([(1, 0x04)], 1.2)         # baixo freia/re
check("joystick baixo freia e da re", sim3.var("_speed") < 0,
      "vel=%d" % sim3.var("_speed"))
check("nao travou (halted=False)", not sim3.m.halted)

# ---------- cenario 4: morte, fim de jogo, volta ao titulo
sim4 = Sim()
sim4.run(3)
sim4.press(5, 0x02)
sim4.run(2)
sim4.poke("_damage", 100)
sim4.run(6)
check("dano total custa uma vida e renasce",
      sim4.var("_lives") == 2 and sim4.var("_game_state") == 1 and
      sim4.var("_damage") < 100,
      "vidas=%d estado=%d" % (sim4.var("_lives"),
                              sim4.var("_game_state")))
sim4.poke("_lives", 1)
sim4.poke("_damage", 100)
sim4.run(3)
check("ultima vida: fim de jogo",
      sim4.var("_game_state") == 2, str(sim4.var("_game_state")))
sim4.press(5, 0x02)
sim4.run(2)
check("fogo volta ao titulo", sim4.var("_game_state") == 0,
      str(sim4.var("_game_state")))

# ---------- cenario 5: vitoria com a 8a taca
sim5 = Sim()
sim5.run(3)
sim5.press(5, 0x02)
sim5.run(2)
sim5.poke("_trophies", 7)
sim5.teleport(10, 10)
sim5.run(2)
check("8a taca vence com bonus de tempo",
      sim5.var("_game_state") == 3 and sim5.var("_score") > 1000,
      "estado=%d pontos=%d" % (sim5.var("_game_state"),
                               sim5.var("_score")))
sim5.press(5, 0x02)
sim5.run(2)
check("fogo da vitoria volta ao titulo",
      sim5.var("_game_state") == 0, str(sim5.var("_game_state")))

ok = all(checks)
print("SMOKE TEST %s:" % MODE.upper(), "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
