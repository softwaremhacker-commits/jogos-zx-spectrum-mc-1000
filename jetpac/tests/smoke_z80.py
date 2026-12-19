#!/usr/bin/env python3
"""Smoke test do Jetpac MC-1000 num emulador Z80 generico.

Uso: smoke_z80.py <binario-sem-extensao> <rg6|cg6>
Ex.: smoke_z80.py jetpac-rg6 rg6   (gera preview-rg6.png e
     preview-title-rg6.png na pasta atual)

Nao usa a BIOS do MC-1000: carrega o binario gaming em 0x0100,
entra em 0x0200, simula AY-3-8910 (com a direcao do reg7 imposta,
comecando errada de proposito), porta 0x80 e IRQ de 368 Hz, e le
variaveis do jogo pelos enderecos do .map do build (-m).

Matriz simulada (bits ativos em 0):
  Y1 (0xFD): I/joy-cima=02 Q/joy-baixo=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios (maquina fresca nos 2 e 3):
  1. titulo -> M comeca (teclado): anda O/P, Q empurra e pousa,
     M atira, peca cai e e recolhida, entrega monta a 1a secao,
     laser mata alienigena, abastecer ate o fim embarca, decola
     e pousa na fase 2 com o foguete desmontado.
  2. fogo do joystick comeca: direita, cima (empuxo) e fogo.
  3. contato com alienigena mata, renasce; com 1 vida, morre
     de vez, tela de fim e fogo volta ao titulo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "jetpac-rg6"
MODE = sys.argv[2] if len(sys.argv) > 2 else "rg6"
RG6 = MODE == "rg6"
SCR_W = 256 if RG6 else 128
AST_W = 12 if RG6 else 8
AST_H = 16 if RG6 else 14
PAD_CX = SCR_W // 2
VIDEO_PORT = 0x9E if RG6 else 0x98

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_lives", "_phase", "_rocket_parts", "_fuel",
             "_carrying", "_ast_x", "_ast_y", "_ast_fx", "_ast_fy",
             "_aliens_alive", "_kills", "_shots_fired", "_game_state",
             "_control_joystick_mode", "_invuln", "_item_state",
             "_dbg_alien_x", "_dbg_alien_y", "_dbg_item_x",
             "_dbg_item_y"):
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

    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y * 32 + (x // (8 if RG6 else 4))]
        if RG6:
            return (b >> (7 - (x & 7))) & 1
        return (b >> (6 - (x & 3) * 2)) & 3

    def nonbg(self, y0=0, y1=192):
        bg = 0 if RG6 else 2
        return sum(1 for y in range(y0, y1) for x in range(SCR_W)
                   if self.pixel(x, y) != bg)


PALETTE = ([(0, 0, 0), (255, 255, 255)] if RG6 else
           [(0, 190, 0), (255, 230, 0), (0, 0, 200), (240, 30, 30)])


def save_png(sim, path):
    from PIL import Image
    img = Image.new("RGB", (SCR_W, 192))
    img.putdata([PALETTE[sim.pixel(x, y)]
                 for y in range(192) for x in range(SCR_W)])
    img = img.resize((768, 576), Image.NEAREST)
    img.save(path)
    print(path, "atualizado")


checks = []


def check(name, ok, detail=""):
    checks.append(ok)
    print(("OK  " if ok else "FALHA"), name, detail)


def poke_hold(sim, values, sec=0.25):
    sim.run(sec, sample=lambda s: [s.poke(k, v)
                                   for k, v in values.items()])


def wait_for(sim, pred, sec=10.0, hold=None):
    for _ in range(int(sec * 10)):
        if hold:
            poke_hold(sim, hold, 0.1)
        else:
            sim.run(0.1)
        if pred(sim):
            return True
    return pred(sim)



def press_until(sim, line, mask, pred, tries=8):
    for _ in range(tries):
        if pred(sim):
            return True
        sim.press(line, mask, 0.4)
    return pred(sim)

# ---------- cenario 1: titulo, teclado, peca, laser, decolagem
sim = Sim()
sim.run(2)
check("video %s (porta 0x80=0x%02X)" % (MODE.upper(), VIDEO_PORT),
      sim.video_mode == VIDEO_PORT, hex(sim.video_mode or 0))
check("reg7 configurado (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY", sim.direction_violations == 0,
      str(sim.direction_violations))
mem = sim.m.memory
check("modo de jogo: pagina 0x0100 inicializada",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("tela de titulo desenhada", sim.nonbg() > 1500,
      str(sim.nonbg()))
save_png(sim, "preview-title-%s.png" % MODE)

press_until(sim, 5, 0x02, lambda s: s.var("_game_state") == 1)
sim.run(0.5)
check("M comeca no modo teclado, fase 1, foguete desmontado",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1 and sim.var("_phase") == 1
      and sim.var("_lives") == 4 and sim.var("_rocket_parts") == 0,
      "estado=%d fase=%d vidas=%d" % (sim.var("_game_state"),
      sim.var("_phase"), sim.var("_lives")))
check("plataformas/solo/base desenhados", sim.nonbg(60, 192) > 600,
      str(sim.nonbg(60, 192)))

x0, y0 = sim.var("_ast_x"), sim.var("_ast_y")
sim.hold(0, 0x04, 0.6)              # P direita (andando)
check("P anda p/ direita no solo", sim.var("_ast_x") >= x0 + 8,
      "ast_x %d -> %d" % (x0, sim.var("_ast_x")))
peak = sim.var("_ast_x")
sim.hold(7, 0x02, 0.6)              # O esquerda
check("O anda p/ esquerda", sim.var("_ast_x") <= peak - 8,
      "ast_x -> %d" % sim.var("_ast_x"))
sim.hold(1, 0x04, 0.7)              # Q empuxo (modo teclado)
check("Q empurra p/ cima sem cancelar", sim.var("_ast_y") <= y0 - 25,
      "ast_y %d -> %d" % (y0, sim.var("_ast_y")))
check("pousa de volta no solo",
      wait_for(sim, lambda s: s.var("_ast_y") >= y0 - 1, 4),
      "ast_y -> %d" % sim.var("_ast_y"))

shots0 = sim.var("_shots_fired")
sim.press(5, 0x02, 0.15)            # M atira
check("M dispara o laser", sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))

# peca cai, recolhe encostando nela
check("peca do foguete cai",
      wait_for(sim, lambda s: s.var("_item_state") in (1, 2), 6,
               hold={"_invuln": 500}),
      "item_state=%d" % sim.var("_item_state"))
for _ in range(30):
    ix, iy = sim.var("_dbg_item_x"), sim.var("_dbg_item_y")
    if ix < 0 or sim.var("_carrying") >= 0:
        break
    poke_hold(sim, {"_invuln": 500, "_ast_fx": ix << 4,
                    "_ast_fy": max(13, iy - 2) << 4}, 0.15)
check("recolhe a peca encostando", sim.var("_carrying") == 0,
      "carrying=%d" % sim.var("_carrying"))

# entrega sobrevoando a base: monta a 1a secao e pontua
poke_hold(sim, {"_invuln": 500,
                "_ast_fx": (PAD_CX - AST_W // 2) << 4,
                "_ast_fy": 90 << 4}, 0.2)
check("entrega monta a 1a secao do foguete",
      wait_for(sim, lambda s: s.var("_rocket_parts") == 1, 6,
               hold={"_invuln": 500})
      and sim.var("_score") >= 100,
      "partes=%d pontos=%d" % (sim.var("_rocket_parts"),
      sim.var("_score")))

# laser mata alienigena alinhando a altura
check("alienigenas em voo",
      wait_for(sim, lambda s: s.var("_aliens_alive") >= 1, 8,
               hold={"_invuln": 500}),
      "vivos=%d" % sim.var("_aliens_alive"))
for _ in range(40):
    if sim.var("_kills") >= 1:
        break
    ax_, ay_ = sim.var("_dbg_alien_x"), sim.var("_dbg_alien_y")
    if ax_ < 0:
        sim.run(0.2)
        continue
    if ax_ > SCR_W // 2:
        poke_hold(sim, {"_invuln": 500, "_ast_fx": 8 << 4,
                        "_ast_fy": max(13, ay_ - 5) << 4}, 0.05)
        sim.hold(0, 0x04, 0.05)     # encara p/ direita
        poke_hold(sim, {"_invuln": 500, "_ast_fx": 8 << 4,
                        "_ast_fy": max(13, ay_ - 5) << 4}, 0.05)
    else:
        poke_hold(sim, {"_invuln": 500,
                        "_ast_fx": (SCR_W - AST_W - 8) << 4,
                        "_ast_fy": max(13, ay_ - 5) << 4}, 0.05)
        sim.hold(7, 0x02, 0.05)     # encara p/ esquerda
        poke_hold(sim, {"_invuln": 500,
                        "_ast_fx": (SCR_W - AST_W - 8) << 4,
                        "_ast_fy": max(13, ay_ - 5) << 4}, 0.05)
    sim.press(5, 0x02, 0.1)
check("laser mata alienigena e pontua", sim.var("_kills") >= 1
      and sim.var("_score") >= 125,
      "abates=%d pontos=%d" % (sim.var("_kills"), sim.var("_score")))
# previa: melhor quadro de 1 s (evita capturar no meio do desenho)
best = (0, None)
for _ in range(20):
    sim.run(0.05)
    score_px = sim.nonbg(0, 12) * 4 + sim.nonbg()
    if score_px > best[0]:
        best = (score_px, bytes(sim.m.memory[0x8000:0x8000 + 6144]))
sim.m.set_memory_block(0x8000, best[1])
save_png(sim, "preview-%s.png" % MODE)

# abastece ate o fim, embarca, decola e pousa na fase 2
sim.poke("_rocket_parts", 3)
sim.poke("_fuel", 5)
sim.poke("_carrying", 3)
poke_hold(sim, {"_invuln": 500,
                "_ast_fx": (PAD_CX - AST_W // 2) << 4,
                "_ast_fy": 90 << 4}, 0.2)
check("ultimo tanque enche o combustivel",
      wait_for(sim, lambda s: s.var("_fuel") == 6, 6,
               hold={"_invuln": 500}),
      "fuel=%d" % sim.var("_fuel"))
check("embarca e decola",
      wait_for(sim, lambda s: s.var("_game_state") in (2, 3), 8,
               hold={"_invuln": 500}),
      "estado=%d" % sim.var("_game_state"))
check("pousa na fase 2 com foguete desmontado",
      wait_for(sim, lambda s: s.var("_phase") == 2
               and s.var("_game_state") == 1, 15,
               hold={"_invuln": 500})
      and sim.var("_rocket_parts") == 0 and sim.var("_fuel") == 0,
      "fase=%d estado=%d partes=%d" % (sim.var("_phase"),
      sim.var("_game_state"), sim.var("_rocket_parts")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: fogo do joystick comeca
sim2 = Sim()
sim2.run(2)
press_until(sim2, 1, 0x20, lambda s: s.var("_game_state") == 1)
sim2.run(0.5)
check("fogo comeca no modo joystick",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_game_state") == 1)
x0, y0 = sim2.var("_ast_x"), sim2.var("_ast_y")
sim2.hold(1, 0x10, 0.6)             # joystick direita
check("joystick direita anda", sim2.var("_ast_x") >= x0 + 8,
      "ast_x %d -> %d" % (x0, sim2.var("_ast_x")))
sim2.hold(1, 0x02, 0.7)             # joystick cima = empuxo
check("joystick cima empurra", sim2.var("_ast_y") <= y0 - 25,
      "ast_y %d -> %d" % (y0, sim2.var("_ast_y")))
sim2.press(1, 0x20, 0.15)           # fogo atira
check("fogo do joystick atira", sim2.var("_shots_fired") >= 1,
      "tiros=%d" % sim2.var("_shots_fired"))
check("nao travou (halted=False)", not sim2.m.halted)

# ---------- cenario 3: morte, renascimento, fim de jogo
sim3 = Sim()
sim3.run(2)
press_until(sim3, 5, 0x02, lambda s: s.var("_game_state") == 1)
sim3.run(0.5)
sim3.poke("_lives", 2)
wait_for(sim3, lambda s: s.var("_aliens_alive") >= 1, 10,
         hold={"_invuln": 500})
for _ in range(40):
    if sim3.var("_game_state") == 4:
        break
    ax_, ay_ = sim3.var("_dbg_alien_x"), sim3.var("_dbg_alien_y")
    if ax_ < 0:
        sim3.run(0.2)
        continue
    poke_hold(sim3, {"_invuln": 0, "_ast_fx": ax_ << 4,
                     "_ast_fy": ay_ << 4}, 0.15)
check("contato com alienigena mata",
      sim3.var("_game_state") == 4,
      "estado=%d" % sim3.var("_game_state"))
check("renasce com uma vida a menos",
      wait_for(sim3, lambda s: s.var("_game_state") == 1, 6)
      and sim3.var("_lives") == 1,
      "vidas=%d estado=%d" % (sim3.var("_lives"),
      sim3.var("_game_state")))
sim3.poke("_score", 700)
wait_for(sim3, lambda s: s.var("_aliens_alive") >= 1, 10,
         hold={"_invuln": 500})
for _ in range(40):
    if sim3.var("_game_state") in (4, 5):
        break
    ax_, ay_ = sim3.var("_dbg_alien_x"), sim3.var("_dbg_alien_y")
    if ax_ < 0:
        sim3.run(0.2)
        continue
    poke_hold(sim3, {"_invuln": 0, "_ast_fx": ax_ << 4,
                     "_ast_fy": ay_ << 4}, 0.15)
check("ultima vida: fim de jogo",
      wait_for(sim3, lambda s: s.var("_game_state") == 5, 6),
      "estado=%d vidas=%d" % (sim3.var("_game_state"),
      sim3.var("_lives")))
sim3.run(1)
check("painel de fim de jogo desenhado", sim3.nonbg(56, 128) > 300,
      str(sim3.nonbg(56, 128)))
press_until(sim3, 5, 0x02, lambda s: s.var("_game_state") == 0)
sim3.run(2)
check("fogo volta ao titulo", sim3.nonbg() > 1500
      and sim3.var("_game_state") == 0,
      "pixels=%d estado=%d" % (sim3.nonbg(), sim3.var("_game_state")))

ok = all(checks)
print("SMOKE TEST %s:" % MODE.upper(), "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
