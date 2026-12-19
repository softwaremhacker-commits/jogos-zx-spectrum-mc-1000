#!/usr/bin/env python3
"""Smoke test do Pssst MC-1000 num emulador Z80 generico, nas
duas versoes de video (RG6 256x192 e CG6 128x192).

Nao usa a BIOS: carrega o binario gaming em 0x0100, entra em
0x0200, simula AY-3-8910 com a direcao do reg7 imposta
(comecando errada de proposito), porta 0x80 e IRQ de 368 Hz, e
le/poe variaveis pelos simbolos do .map.

Uso: python3 tests/smoke_z80.py [rg6|cg6]   (padrao: roda as duas)
Gera preview-<modo>.png e preview-<modo>-title.png na raiz do
projeto, a partir do framebuffer do teste.

Cenarios por versao:
  1. titulo -> M comeca (teclado): Robbie anda nos 4 sentidos
     (P/O/Q/A), encosta na prateleira e pega a lata (troca),
     lata errada so atordoa, lata certa borrifada mata e pontua;
     preview da partida.
  2. fogo do joystick comeca (modo joystick): anda direita/
     cima/baixo (bit Q) e o fogo borrifa.
  3. planta floresce (poke growth) -> bonus e fase 2.
  4. planta devorada com 1 vida -> fim de jogo -> fogo volta
     ao titulo.
"""
import os
import re
import sys
import z80

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def load_symbols(binpath):
    symbols = {}
    for line in open(binpath + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
    return symbols


class Sim:
    def __init__(self, binpath, symbols):
        self.symbols = symbols
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(binpath, "rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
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

    def var(self, name, idx=0):
        addr = self.symbols[name] + 2 * idx
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value, idx=0):
        addr = self.symbols[name] + 2 * idx
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def lit(self, mode, y0=0, y1=192):
        """pixels nao-fundo na faixa de linhas"""
        n = 0
        for y in range(y0, y1):
            for i in range(0x8000 + y * 32, 0x8000 + y * 32 + 32):
                b = self.m.memory[i]
                if mode == "rg6":
                    n += bin(b).count("1")
                else:
                    for s in (6, 4, 2, 0):
                        if ((b >> s) & 3) != 2:   # fundo azul
                            n += 1
        return n


def save_png(sim, mode, path, snapshot=None):
    if mode == "rg6":
        palette = [(0, 0, 0), (255, 255, 255)]
        w = 256

        def px(mem, x, y):
            b = mem[y * 32 + (x >> 3)]
            return palette[(b >> (7 - (x & 7))) & 1]
    else:
        palette = [(0, 200, 0), (255, 235, 0), (0, 0, 220),
                   (230, 0, 0)]       # CG6 CSS=0
        w = 128

        def px(mem, x, y):
            b = mem[y * 32 + (x >> 2)]
            return palette[(b >> (6 - (x & 3) * 2)) & 3]
    mem = snapshot if snapshot is not None else \
        bytes(sim.m.memory[0x8000:0x8000 + 6144])
    try:
        from PIL import Image
    except ImportError:
        return False
    img = Image.new("RGB", (w, 192))
    img.putdata([px(mem, x, y) for y in range(192) for x in range(w)])
    img = img.resize((w * 3, 576), Image.NEAREST)
    img.save(path)
    return True


def run_mode(mode):
    binpath = os.path.join(ROOT, "pssst-" + mode)
    symbols = load_symbols(binpath)
    for name in ("_robbie_x", "_robbie_y", "_robbie_facing",
                 "_held_type", "_shelf_type", "_plant_growth",
                 "_score", "_lives", "_level", "_kills",
                 "_pests_alive", "_spray_frames",
                 "_dbg_pest_x", "_dbg_pest_y", "_dbg_pest_type",
                 "_pest_active", "_pest_x", "_pest_y",
                 "_pest_type", "_pest_state",
                 "_control_joystick_mode", "_ticks"):
        if name not in symbols:
            print("SMOKE %s: FALHOU (sem simbolo %s; rode ./build.sh)"
                  % (mode, name))
            return 0, 1
    checks = []

    def check(name, ok, detail=""):
        checks.append(ok)
        print(("OK  " if ok else "FALHA"), "[%s]" % mode, name, detail)

    def poke_hold(sim, values, sec=0.25):
        def sample(s):
            for name, value in values.items():
                s.poke(name, value)
        sim.run(sec, sample=sample)

    want_port = 0x9E if mode == "rg6" else 0x98

    # ---------- cenario 1: titulo, M, movimento, lata, spray
    sim = Sim(binpath, symbols)
    sim.run(2.5)
    check("video porta 0x80=%s" % hex(want_port),
          sim.video_mode == want_port, hex(sim.video_mode or 0))
    check("reg7 configurado (IOA saida, IOB entrada)",
          (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
    check("sem violacao de direcao do AY",
          sim.direction_violations == 0, str(sim.direction_violations))
    check("linhas varridas Y0/Y1/Y4/Y5/Y7",
          {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
          str(sorted(hex(x) for x in sim.latches_seen)))
    mem = sim.m.memory
    check("modo de jogo: pagina 0x0100 inicializada",
          mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
          and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
          and mem[0x125] == 0xFF and mem[0x130] == 0xC9
          and mem[0x163] == 0x00 and mem[0x164] == 0x80)
    check("vetor IM1 aponta para a IRQ propria",
          mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
          hex(mem[0x39] | (mem[0x3A] << 8)))
    check("tela de titulo desenhada", sim.lit(mode) > 2500,
          str(sim.lit(mode)))
    save_png(sim, mode, os.path.join(ROOT, "preview-%s-title.png" % mode))
    print("preview-%s-title.png atualizado" % mode)

    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    check("M comeca no modo teclado, sem lata, 3 vidas",
          sim.var("_control_joystick_mode") == 0
          and sim.var("_level") == 1 and sim.var("_lives") == 3
          and sim.var("_held_type") == -1
          and sim.var("_plant_growth") > 200,
          "fase=%d vidas=%d lata=%d planta=%d" % (
              sim.var("_level"), sim.var("_lives"),
              sim.var("_held_type"), sim.var("_plant_growth")))
    check("cenario desenhado (planta/prateleiras/solo)",
          sim.lit(mode, 40, 192) > 1200, str(sim.lit(mode, 40, 192)))

    x0, y0 = sim.var("_robbie_x"), sim.var("_robbie_y")
    sim.hold(0, 0x04, 0.6)              # P direita
    check("P move p/ direita", sim.var("_robbie_x") >= x0 + 15,
          "x %d -> %d" % (x0, sim.var("_robbie_x")))
    sim.hold(7, 0x02, 0.8)              # O esquerda
    check("O move p/ esquerda", sim.var("_robbie_x") <= x0 + 5,
          "x -> %d" % sim.var("_robbie_x"))
    sim.hold(1, 0x04, 0.6)              # Q sobe (modo teclado)
    check("Q sobe sem cancelar", sim.var("_robbie_y") <= y0 - 15,
          "y %d -> %d" % (y0, sim.var("_robbie_y")))
    sim.hold(1, 0x01, 0.6)              # A desce
    check("A desce", sim.var("_robbie_y") >= y0 - 5,
          "y -> %d" % sim.var("_robbie_y"))

    # pega a lata da prateleira 0 (tipo 0) encostando nela
    poke_hold(sim, {"_robbie_x": 8, "_robbie_y": 46}, 0.3)
    check("encostar na prateleira pega a lata (troca)",
          sim.var("_held_type") == 0 and sim.var("_shelf_type", 0) == -1,
          "lata=%d prateleira0=%d" % (sim.var("_held_type"),
                                      sim.var("_shelf_type", 0)))

    # espera praga e testa lata errada x certa
    for _ in range(100):
        sim.run(0.1)
        if sim.var("_pests_alive") >= 1 and sim.var("_dbg_pest_x") > 0:
            break
    check("praga nasceu e voa", sim.var("_pests_alive") >= 1,
          "vivas=%d tipo=%d" % (sim.var("_pests_alive"),
                                sim.var("_dbg_pest_type")))
    ptype = sim.var("_dbg_pest_type")
    # lata errada: nao mata
    sim.poke("_held_type", (ptype + 1) % 4)
    px_, py_ = sim.var("_dbg_pest_x"), sim.var("_dbg_pest_y")
    poke_hold(sim, {"_robbie_x": max(4, px_ - 34),
                    "_robbie_y": py_, "_robbie_facing": 1}, 0.05)
    kills0 = sim.var("_kills")
    sim.hold(5, 0x02, 0.35)             # M borrifa (errada)
    sim.run(0.2)
    check("lata errada nao mata a praga",
          sim.var("_kills") == kills0,
          "abates=%d" % sim.var("_kills"))
    # lata certa: mata e pontua; captura preview borrifando
    best = (0, None)
    for _ in range(80):
        if sim.var("_dbg_pest_x") < 0:
            sim.run(0.1)
            continue
        ptype = sim.var("_dbg_pest_type")
        sim.poke("_held_type", ptype)
        px_, py_ = sim.var("_dbg_pest_x"), sim.var("_dbg_pest_y")
        poke_hold(sim, {"_robbie_x": max(4, px_ - 34),
                        "_robbie_y": py_, "_robbie_facing": 1}, 0.05)
        sim.pressed[5] = 0x02
        sim.run(0.25)
        sim.pressed[5] = 0
        # so aceita quadro completo: caule da planta e HUD
        # presentes (evita capturar no meio de um redesenho)
        snap = bytes(sim.m.memory[0x8000:0x8000 + 6144])
        stem = snap[120 * 32 + 16]
        hud = sum(bin(b).count("1") for b in snap[3 * 32:3 * 32 + 32])
        w = sim.lit(mode, 16, 176)
        if stem != (0xAA if mode == "cg6" else 0) and hud > 40 \
                and w > best[0]:
            best = (w, snap)
        if sim.var("_kills") > kills0:
            break
    check("lata certa borrifada mata e pontua",
          sim.var("_kills") > kills0 and sim.var("_score") > 0
          and sim.var("_spray_frames") > 0,
          "abates=%d pontos=%d spray=%d" % (
              sim.var("_kills"), sim.var("_score"),
              sim.var("_spray_frames")))
    # praga alcanca a planta e comeca a comer (regressao:
    # overflow de int em plant_growth*96 fazia a praga voar
    # p/ o chao e a planta sumir acima de growth=341)
    eating = False
    for _ in range(250):
        sim.run(0.1)
        for i in range(6):
            if sim.var("_pest_active", i) and \
                    sim.var("_pest_state", i) == 1:
                eating = True
        if eating:
            break
    check("praga alcanca a planta e come", eating,
          "planta=%d vivas=%d" % (sim.var("_plant_growth"),
                                  sim.var("_pests_alive")))

    # captura dedicada da previa: Robbie borrifando perto da
    # planta, amostrando ate achar quadro completo (caule+HUD)
    sim.poke("_held_type", 0)
    poke_hold(sim, {"_robbie_x": 72, "_robbie_y": 88,
                    "_robbie_facing": 1}, 0.1)
    sim.pressed[5] = 0x02
    for _ in range(60):
        sim.run(0.02)
        snap = bytes(sim.m.memory[0x8000:0x8000 + 6144])
        stem = snap[120 * 32 + 16]
        hud = sum(bin(b).count("1") for b in snap[3 * 32:3 * 32 + 32])
        w = sim.lit(mode, 16, 176)
        if stem != (0xAA if mode == "cg6" else 0) and hud > 40 \
                and w > best[0]:
            best = (w, snap)
    sim.pressed[5] = 0
    if best[1] is not None:
        save_png(sim, mode, os.path.join(ROOT, "preview-%s.png" % mode),
                 snapshot=best[1])
        print("preview-%s.png atualizado" % mode)
    check("sem violacao de direcao do AY no jogo",
          sim.direction_violations == 0, str(sim.direction_violations))
    check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
          str(sim.reg7_writes))

    # ---------- cenario 2: joystick comeca e borrifa
    sim2 = Sim(binpath, symbols)
    sim2.run(2.5)
    sim2.press(1, 0x20)                 # fogo / tecla 9
    sim2.run(0.5)
    check("fogo comeca no modo joystick",
          sim2.var("_control_joystick_mode") == 1
          and sim2.var("_level") == 1)
    x0, y0 = sim2.var("_robbie_x"), sim2.var("_robbie_y")
    sim2.hold(1, 0x10, 0.6)             # joystick direita
    check("joystick direita move", sim2.var("_robbie_x") >= x0 + 15,
          "x %d -> %d" % (x0, sim2.var("_robbie_x")))
    sim2.hold(1, 0x02, 0.6)             # joystick cima
    check("joystick cima move", sim2.var("_robbie_y") <= y0 - 15,
          "y %d -> %d" % (y0, sim2.var("_robbie_y")))
    sim2.hold(1, 0x04, 0.6)             # joystick baixo (bit Q)
    check("joystick baixo (Q) desce no modo joystick",
          sim2.var("_robbie_y") >= y0 - 5,
          "y -> %d" % sim2.var("_robbie_y"))
    sim2.poke("_held_type", 0)
    sim2.hold(1, 0x20, 0.4)             # fogo borrifa
    check("fogo do joystick borrifa", sim2.var("_spray_frames") > 0,
          "spray=%d" % sim2.var("_spray_frames"))
    check("nao travou (halted=False)", not sim2.m.halted)

    # ---------- cenario 3: floresce -> bonus -> fase 2
    sim3 = Sim(binpath, symbols)
    sim3.run(2.5)
    sim3.press(5, 0x02)
    sim3.run(0.5)
    poke_hold(sim3, {"_plant_growth": 995}, 0.2)
    for _ in range(60):
        sim3.run(0.5)
        if sim3.var("_level") >= 2:
            break
    check("planta floresce: bonus e fase 2",
          sim3.var("_level") == 2 and sim3.var("_score") >= 750,
          "fase=%d pontos=%d" % (sim3.var("_level"),
                                 sim3.var("_score")))

    # ---------- cenario 4: devorada c/ 1 vida -> fim -> titulo
    sim4 = Sim(binpath, symbols)
    sim4.run(2.5)
    sim4.press(5, 0x02)
    sim4.run(0.5)
    sim4.poke("_lives", 1)
    # coloca praga comendo e planta quase morta
    def place_eater(s):
        s.poke("_pest_active", 1, 0)
        s.poke("_pest_state", 1, 0)
        s.poke("_pest_x", 104, 0)
        s.poke("_pest_y", 80, 0)
        s.poke("_pests_alive", 1)
        if s.var("_plant_growth") > 12:
            s.poke("_plant_growth", 12)
    sim4.run(1.0, sample=place_eater)
    sim4.run(4)                          # banner + fim de jogo
    check("planta devorada sem vidas: fim de jogo",
          sim4.var("_lives") <= 0 and sim4.lit(mode, 52, 128) > 400,
          "vidas=%d pixels=%d" % (sim4.var("_lives"),
                                  sim4.lit(mode, 52, 128)))
    sim4.press(5, 0x02)
    sim4.run(1.5)
    check("fogo volta ao titulo", sim4.lit(mode, 22, 106) > 800,
          str(sim4.lit(mode, 22, 106)))

    ok = sum(checks)
    print("SMOKE %s: %s (%d/%d verificacoes)"
          % (mode.upper(), "OK" if ok == len(checks) else "FALHOU",
             ok, len(checks)))
    return ok, len(checks)


def main():
    modes = sys.argv[1:] or ["rg6", "cg6"]
    total_ok = total = 0
    for mode in modes:
        ok, n = run_mode(mode)
        total_ok += ok
        total += n
    print("SMOKE TEST: %s (%d/%d verificacoes)"
          % ("OK" if total_ok == total else "FALHOU", total_ok, total))
    sys.exit(0 if total_ok == total else 1)


if __name__ == "__main__":
    main()
