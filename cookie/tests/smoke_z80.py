#!/usr/bin/env python3
"""Smoke test do Cookie MC-1000 num emulador Z80 generico.

Uso: smoke_z80.py <binario-sem-extensao> <rg6|cg6>
Ex.: smoke_z80.py cookie-rg6 rg6   (gera preview-rg6*.png)
     smoke_z80.py cookie-cg6 cg6   (gera preview-cg6*.png)

Nao usa a BIOS: carrega o binario gaming em 0x0100, entra em
0x0200, simula AY-3-8910 (direcao do reg7 comecando errada de
proposito), porta 0x80 e IRQ de 368 Hz, e le variaveis do .map.
RG6: VRAM 256x192 1 bit/pixel, porta 0x9E. CG6: 128x192
2 bits/pixel, porta 0x98, CSS=0 (0 verde, 1 amarelo, 2 azul,
3 vermelho).

Itens sao posicionados por poke na estrutura `items` (so int,
stride 22 bytes: active,type,state,x,y,vx,vy,timer,grace,px,py;
x/y em ponto fixo 1/16; state 0 voa, 1 cai atordoado, 2 pousado,
3 carregado) e os surgimentos sao congelados via spawn_timer,
para os cenarios serem deterministicos. A mecanica exercitada
(farinha atordoa, queda na tigela/lixeira, penalidade, golpe,
receita completa, vidas) e a do jogo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "cookie-rg6"
MODE = sys.argv[2] if len(sys.argv) > 2 else "rg6"
CG6 = MODE == "cg6"
EXPECT_PORT = 0x98 if CG6 else 0x9E
SCR_W = 128 if CG6 else 256

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_charlie_x", "_charlie_y", "_face_x", "_face_y",
             "_charlie_stun", "_score", "_lives", "_level",
             "_recipe_left", "_need", "_collected", "_wrong_count",
             "_binned", "_shots_fired", "_stuns", "_items_alive",
             "_stunned_count", "_items", "_spawn_timer",
             "_control_joystick_mode"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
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
        self.ay_regs[7] = 0xFF      # direcao errada de proposito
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

    def run(self, sec):
        steps = int(sec * 368)
        for _ in range(steps):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()

    def press(self, line, mask, sec=0.3):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.3)

    def hold(self, line, mask, sec):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def poke32(self, name, value):
        addr = symbols[name]
        for i in range(4):
            self.m.memory[addr + i] = (value >> (8 * i)) & 0xFF

    def poke_addr(self, addr, value):
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def need(self, i):
        addr = symbols["_need"] + 2 * i
        return self.m.memory[addr] | (self.m.memory[addr + 1] << 8)

    def set_need(self, values):
        for i, v in enumerate(values):
            self.poke_addr(symbols["_need"] + 2 * i, v)

    def place_item(self, idx, typ, state, x, y, vx=0, vy=0,
                   timer=999, grace=0):
        base = symbols["_items"] + idx * 22
        fields = [1, typ, state, x << 4, y << 4, vx, vy, timer,
                  grace, x, y]
        for i, v in enumerate(fields):
            self.poke_addr(base + 2 * i, v)

    def clear_items(self):
        for idx in range(6):
            self.poke_addr(symbols["_items"] + idx * 22, 0)

    def freeze_spawns(self):
        self.poke("_spawn_timer", 9999)
        self.clear_items()

    def put_charlie(self, x, y, face_x=1, face_y=0):
        self.poke("_charlie_x", x)
        self.poke("_charlie_y", y)
        self.poke("_face_x", face_x)
        self.poke("_face_y", face_y)

    def pixel(self, x, y):
        if CG6:
            b = self.m.memory[0x8000 + y * 32 + (x >> 2)]
            return (b >> (6 - 2 * (x & 3))) & 3
        b = self.m.memory[0x8000 + y * 32 + (x >> 3)]
        return (b >> (7 - (x & 7))) & 1

    def nonbg(self, y0=0, y1=192):
        bg = 2 if CG6 else 0
        n = 0
        for y in range(y0, y1):
            for x in range(SCR_W):
                if self.pixel(x, y) != bg:
                    n += 1
        return n


def save_preview_data(data, png):
    if CG6:
        palette = [(0, 192, 0), (255, 235, 0), (0, 0, 192),
                   (255, 40, 40)]
    else:
        palette = [(0, 0, 0), (255, 255, 255)]

    def pixel(x, y):
        if CG6:
            b = data[y * 32 + (x >> 2)]
            return (b >> (6 - 2 * (x & 3))) & 3
        b = data[y * 32 + (x >> 3)]
        return (b >> (7 - (x & 7))) & 1

    try:
        from PIL import Image
    except ImportError:
        return False
    img = Image.new("RGB", (SCR_W, 192))
    img.putdata([palette[pixel(x, y)]
                 for y in range(192) for x in range(SCR_W)])
    img = img.resize((768, 576), Image.NEAREST)
    img.save(png)
    return True


def save_preview(sim, png):
    if CG6:
        palette = [(0, 192, 0), (255, 235, 0), (0, 0, 192),
                   (255, 40, 40)]
    else:
        palette = [(0, 0, 0), (255, 255, 255)]
    try:
        from PIL import Image
    except ImportError:
        return False
    img = Image.new("RGB", (SCR_W, 192))
    img.putdata([palette[sim.pixel(x, y)]
                 for y in range(192) for x in range(SCR_W)])
    # aspecto 4:3 nos dois modos (pixel logico largo no CG6)
    img = img.resize((768, 576), Image.NEAREST)
    img.save(png)
    return True


checks = []


def check(name, ok, detail=""):
    checks.append(ok)
    print(("OK  " if ok else "FALHA"), name, detail)


def wait_title(sim):
    for _ in range(40):
        sim.run(0.25)
        if sim.reg7_writes > 20:
            return


# ---------- cenario 1: titulo, teclado, mecanica completa
sim = Sim()
wait_title(sim)
check("video %s (porta 0x80=0x%02X)" % (MODE.upper(), EXPECT_PORT),
      sim.video_mode == EXPECT_PORT, hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y4/Y5/Y7",
      {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80
      and mem[0x165] == 0x00 and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("tela de titulo desenhada", sim.nonbg() > 1500,
      str(sim.nonbg()))
save_preview(sim, "preview-%s-title.png" % MODE)
print("preview-%s-title.png atualizado" % MODE)

sim.press(5, 0x02)                  # M comeca (teclado)
sim.run(1.2)
check("M comeca no modo teclado (3 vidas, fase 1, receita 5)",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_level") == 1
      and sim.var("_recipe_left") == 5,
      "vidas=%d fase=%d receita=%d" % (sim.var("_lives"),
      sim.var("_level"), sim.var("_recipe_left")))
check("ingredientes surgem voando", sim.var("_items_alive") >= 1,
      "vivos=%d" % sim.var("_items_alive"))
check("despensa desenhada (prateleiras/tigela/chao)",
      sim.nonbg(26, 192) > 1200, str(sim.nonbg(26, 192)))
sim.freeze_spawns()
sim.run(0.3)

x0, y0 = sim.var("_charlie_x"), sim.var("_charlie_y")
sim.hold(0, 0x04, 0.5)              # P direita
check("P move Charlie p/ direita", sim.var("_charlie_x") >= x0 + 15,
      "x %d -> %d" % (x0, sim.var("_charlie_x")))
sim.hold(7, 0x02, 0.5)              # O esquerda
check("O move Charlie p/ esquerda", sim.var("_charlie_x") <= x0 + 5,
      "x -> %d" % sim.var("_charlie_x"))
sim.hold(1, 0x04, 0.5)              # Q sobe (modo teclado)
check("Q move Charlie p/ cima sem cancelar",
      sim.var("_charlie_y") <= y0 - 15,
      "y %d -> %d" % (y0, sim.var("_charlie_y")))
sim.hold(1, 0x01, 0.5)              # A desce
check("A move Charlie p/ baixo", sim.var("_charlie_y") >= y0 - 5,
      "y -> %d" % sim.var("_charlie_y"))

# cena montada p/ previa + jato de farinha atordoando
sim.run(0.4)                        # assenta o quadro do A
sim.put_charlie(50, 140, 1, 0)
sim.place_item(0, 0, 0, 72, 140, grace=999)     # acucar voando
sim.place_item(1, 5, 0, 20, 40, grace=999)      # lata (errado)
sim.place_item(2, 1, 2, 20, 54)                 # ovo pousado
sim.place_item(3, 4, 0, 100, 50, grace=999)     # chocolate
sim.place_item(4, 3, 2, 95, 90)                 # leite pousado
sim.place_item(5, 6, 0, 100, 110, grace=999)    # garrafa (errado)
sim.run(0.2)
sim.pressed[5] = 0x02               # M: farinha
sim.run(0.25)
sim.pressed[5] = 0
# amostra quadros e guarda o mais completo (a captura pode
# cair no meio do redesenho incremental)
best = (0, None)
for _ in range(60):
    sim.run(0.02)
    snap = bytes(sim.m.memory[0x8000:0x8000 + 6144])
    n = sim.nonbg(0, 192)
    if n > best[0]:
        best = (n, snap)
save_preview_data(best[1], "preview-%s.png" % MODE)
print("preview-%s.png atualizado" % MODE)
check("M atira farinha e atordoa o ingrediente da frente",
      sim.var("_shots_fired") >= 1 and sim.var("_stuns") >= 1,
      "tiros=%d atordoamentos=%d atordoados=%d" % (
      sim.var("_shots_fired"), sim.var("_stuns"),
      sim.var("_stunned_count")))

# ingrediente certo caindo na tigela
sim.freeze_spawns()
sim.put_charlie(100, 40)
sim.run(0.2)
need_type = next(i for i in range(5) if sim.need(i) > 0)
score0 = sim.var("_score")
recipe0 = sim.var("_recipe_left")
collected0 = sim.var("_collected")
sim.place_item(0, need_type, 1, 59, 148)        # cai na tigela
sim.run(1.0)
check("ingrediente certo na tigela pontua e cumpre a receita",
      sim.var("_collected") == collected0 + 1
      and sim.var("_recipe_left") == recipe0 - 1
      and sim.var("_score") >= score0 + 100,
      "coletados=%d receita=%d pontos=%d" % (sim.var("_collected"),
      sim.var("_recipe_left"), sim.var("_score")))

# item errado na tigela: penalidade
sim.freeze_spawns()
sim.put_charlie(100, 40)
sim.run(0.2)
sim.poke("_score", 1000)
recipe0 = sim.var("_recipe_left")
wrong0 = sim.var("_wrong_count")
sim.place_item(0, 5, 1, 59, 148)                # lata na tigela
sim.run(1.0)
check("item errado na tigela penaliza (-150, volta ingrediente)",
      sim.var("_wrong_count") == wrong0 + 1
      and sim.var("_score") == 850
      and sim.var("_recipe_left") == recipe0 + 1,
      "errados=%d pontos=%d receita=%d" % (sim.var("_wrong_count"),
      sim.var("_score"), sim.var("_recipe_left")))

# item errado na lixeira: descarte certo
sim.freeze_spawns()
sim.put_charlie(100, 40)
sim.run(0.2)
binned0 = sim.var("_binned")
sim.place_item(0, 7, 1, 8, 148)                 # lixo na lixeira
sim.run(1.0)
check("item errado na lixeira pontua o descarte",
      sim.var("_binned") == binned0 + 1
      and sim.var("_score") == 900,
      "lixeira=%d pontos=%d" % (sim.var("_binned"),
      sim.var("_score")))

# contato com item voando atordoa Charlie (sem perder vida)
sim.freeze_spawns()
sim.put_charlie(58, 120)
sim.run(0.2)
sim.place_item(0, 5, 0, 59, 123)                # lata encostando
sim.run(0.4)
check("contato com item voando atordoa Charlie",
      sim.var("_charlie_stun") > 0 and sim.var("_lives") == 3,
      "atordoado=%d vidas=%d" % (sim.var("_charlie_stun"),
      sim.var("_lives")))
sim.run(2.0)                        # atordoamento passa

# completar a receita avanca a fase
sim.freeze_spawns()
sim.put_charlie(100, 40)
sim.set_need([1, 0, 0, 0, 0])
sim.run(0.2)
sim.place_item(0, 0, 1, 59, 148)
for _ in range(24):
    sim.run(0.25)
    if sim.var("_level") >= 2:
        break
check("receita completa avanca p/ fase 2 (receita 6)",
      sim.var("_level") == 2 and sim.var("_recipe_left") == 6,
      "fase=%d receita=%d pontos=%d" % (sim.var("_level"),
      sim.var("_recipe_left"), sim.var("_score")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
check("nao travou (halted=False)", not sim.m.halted)

# ---------- cenario 2: fogo do joystick comeca
sim2 = Sim()
wait_title(sim2)
sim2.press(1, 0x20)                 # fogo / tecla 9
sim2.run(0.8)
check("fogo comeca no modo joystick",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_lives") == 3)
sim2.freeze_spawns()
sim2.run(0.3)
x0, y0 = sim2.var("_charlie_x"), sim2.var("_charlie_y")
sim2.hold(1, 0x10, 0.5)             # joystick direita
check("joystick direita move Charlie",
      sim2.var("_charlie_x") >= x0 + 15,
      "x %d -> %d" % (x0, sim2.var("_charlie_x")))
sim2.hold(1, 0x02, 0.5)             # joystick cima
check("joystick cima move Charlie", sim2.var("_charlie_y") <= y0 - 15,
      "y %d -> %d" % (y0, sim2.var("_charlie_y")))
sim2.hold(1, 0x04, 0.5)             # joystick baixo (bit Q)
check("joystick baixo (Q) desce no modo joystick",
      sim2.var("_charlie_y") >= y0 - 5,
      "y -> %d" % sim2.var("_charlie_y"))
sim2.press(1, 0x20, 0.15)           # fogo: farinha
check("fogo do joystick atira farinha",
      sim2.var("_shots_fired") >= 1,
      "tiros=%d" % sim2.var("_shots_fired"))

# ---------- cenario 3: segundo golpe atordoado perde a ultima vida
sim3 = Sim()
wait_title(sim3)
sim3.press(5, 0x02)
sim3.run(0.8)
sim3.freeze_spawns()
sim3.poke("_lives", 1)
sim3.run(2.2)                       # invulnerabilidade inicial passa
sim3.put_charlie(58, 120)
sim3.run(0.2)
sim3.place_item(0, 5, 0, 59, 123)
sim3.run(0.4)
check("primeiro golpe atordoa sem tirar a vida",
      sim3.var("_charlie_stun") > 0 and sim3.var("_lives") == 1,
      "atordoado=%d vidas=%d" % (sim3.var("_charlie_stun"),
      sim3.var("_lives")))
sim3.run(0.5)                       # invulnerabilidade curta passa
sim3.place_item(1, 6, 0, sim3.var("_charlie_x") + 1,
                sim3.var("_charlie_y") + 3)
sim3.run(0.5)
check("segundo golpe ainda atordoado perde a vida",
      sim3.var("_lives") == 0, "vidas=%d" % sim3.var("_lives"))
sim3.run(1.5)
check("fim de jogo com painel", sim3.nonbg(58, 124) > 400,
      str(sim3.nonbg(58, 124)))
sim3.press(5, 0x02)
sim3.run(2.5)
check("fogo volta ao titulo", sim3.nonbg(0, 60) > 800,
      str(sim3.nonbg(0, 60)))

ok = all(checks)
print("SMOKE TEST %s:" % MODE.upper(), "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
