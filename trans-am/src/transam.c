/*
 * TRANS AM MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Recriacao original, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada no classico de corrida vista de cima (Trans Am,
 * Ultimate, ZX Spectrum 1983): atravessar um mapa grande dos EUA
 * com rolagem em todas as direcoes, recolher as 8 tacas, cuidar
 * do combustivel reabastecendo nos postos e fugir dos carros
 * rivais que perseguem e batem. Nenhum codigo, grafico, mapa ou
 * som do original foi copiado; desenhos, mapa e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * DUAS VERSOES DE VIDEO, da mesma fonte:
 *  - RG6/HGR (padrao): 256x192, 2 cores, porta 0x80=0x9E, como
 *    no Missile Command MC-1000. A versao fiel a resolucao do
 *    Spectrum: estrada com bordas brancas,
 *    arvores/montanhas/postos/tacas desenhados por forma.
 *  - CG6 (-DVIDEO_CG6): 128x192, 4 cores, porta 0x80=0x98,
 *    CSS=0 (verde/amarelo/azul/vermelho), redesenhada por cor:
 *    terreno verde, estrada amarela, oceano azul, montanhas e
 *    rivais vermelhos, carro do jogador azul, tacas vermelhas
 *    com miolo amarelo, postos vermelhos. A janela do mundo tem
 *    a mesma largura em unidades (escala 1/2 nos dois eixos) e
 *    e mais alta; sprites menores, minimapa 26x20 (RG6: 52x40).
 * VRAM direta em 0x8000, 32 bytes por linha nas duas (6 KB).
 *
 * Motor reaproveitado do Freeway/HERO/Missile Command MC-1000:
 * modo de jogo inicializado (fita principal -subtype=gaming,
 * TLOAD, pagina 0x0100 reinicializada, placar espelhado, IRQ
 * da ROM nao encadeada), IRQ propria de 368 Hz so contando
 * ticks, leitura direta da matriz pelo AY-3-8910 reescrevendo
 * o reg7 a cada varredura, desenho incremental sem piscada:
 * a rolagem desloca a VRAM da janela (memmove em assembly) e
 * so a faixa exposta e redesenhada, tile a tile; sprites sao
 * apagados redesenhando os tiles sob eles. Nada de apagar a
 * tela a cada quadro.
 *
 * MAPA: 52x40 tiles de 16 unidades (mundo de 832x640), forma
 * aproximada dos EUA desenhada em tools/gen_map.py, empacotado
 * em 3 bits por tile (801 bytes) para caber nos 16 KB de
 * fabrica, sem PL48, nas duas versoes de video e nas fitas
 * gaming e BASIC. Limites declarados: o mapa e menor e mais
 * esquematico que o do Spectrum (grade de estradas retas com
 * uma diagonal), a direcao do carro tem 16 rumos, a taca e
 * recolhida ao passar pelo tile dela, nao ha som de motor
 * (so efeitos) e o passo de logica e fixo (~15/s): se o
 * desenho atrasar, o jogo desacelera junto.
 *
 * Controles: O/P vira esquerda/direita, Q acelera, A freia e
 * da re. Comeca com M (teclado) ou fogo do joystick 1; quem
 * comeca escolhe o modo, porque Q e eletricamente o "baixo"
 * do joystick (linha Y1: sobe=I, desce=Q, esquerda=Y,
 * direita=1, fogo=9). No joystick: esquerda/direita vira,
 * cima acelera, baixo freia/re. Nao misture os modos.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define IN_LEFT  1
#define IN_RIGHT 2
#define IN_ACCEL 4
#define IN_BRAKE 8
#define IN_FIRE  16

#define MAP_W 52
#define MAP_H 40
#define TILE_U 16               /* unidades de mundo por tile */
#define WORLD_W 832
#define WORLD_H 640

#ifdef VIDEO_CG6
#define SCR_W 128
#define HUD_H 32
#define TILE_S 8                /* tile na tela, em pixels */
#define VIDEO_PORT 0x98         /* CG6, CSS=0 */
#define VIEW_W_U 256            /* janela do mundo em unidades */
#define VIEW_H_U 320
#define COL_BG     0            /* verde */
#define COL_FG     1            /* amarelo */
#define COL_BLUE   2
#define COL_RED    3
#define HUD_BG     2
#define HUD_FG     1
#define PLAYER_C   2
#define PLAYER_C2  1
#define ENEMY_C    3
#define ENEMY_C2   1
#else
#define SCR_W 256
#define HUD_H 48
#define TILE_S 16
#define VIDEO_PORT 0x9E         /* RG6/HGR, CSS=1 */
#define VIEW_W_U 256
#define VIEW_H_U 144
#define COL_BG     0            /* preto */
#define COL_FG     1            /* branco */
#define COL_BLUE   1
#define COL_RED    1
#define HUD_BG     0
#define HUD_FG     1
#define PLAYER_C   1
#define PLAYER_C2  0
#define ENEMY_C    1
#define ENEMY_C2   0
#endif
#define VIEW_H (192 - HUD_H)
#ifdef VIDEO_CG6
#define CAM_SHIFT 1
#else
#define CAM_SHIFT 0
#endif

/* tiles */
#define T_OCEAN 0
#define T_LAND  1
#define T_ROAD  2
#define T_TREE  3
#define T_MOUNT 4
#define T_FUEL  5
#define T_BUILD 6
#define T_SAND  7

#include "map.h"

#define iabs(v) ((v) < 0 ? -(v) : (v))

/* ---------------- plot em assembly ---------------- */
static int clip_y0;             /* recorte vertical (HUD) */
static void plot_raw(int x, int y, unsigned char c);
#ifdef VIDEO_CG6
#asm
_plot_raw:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    and 3
    ld (plot_c),a
    ld l,(ix+6)
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
    ld a,h
    or a
    ret nz
    ld a,l
    cp 128
    ret nc
    ld hl,(plot_y)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 192
    ret nc
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(plot_x)
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ld a,(plot_x)
    and 3
    add a,a
    ld b,a
    ld a,6
    sub b
    ld b,a
    ld a,3
    ld c,a
    ld a,(plot_c)
    inc b
plot_shift:
    dec b
    jr z,plot_done
    sla c
    sla a
    jr plot_shift
plot_done:
    ld b,a
    ld a,c
    cpl
    and (hl)
    or b
    ld (hl),a
    ret
plot_x: dw 0
plot_y: dw 0
plot_c: db 0
#endasm
#else
#asm
_plot_raw:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    ld (plot_c),a
    ld l,(ix+6)
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
    ld a,h
    or a
    ret nz
    ld hl,(plot_y)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 192
    ret nc
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(plot_x)
    srl a
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ld a,(plot_x)
    and 7
    ld b,a
    ld a,$80
    inc b
plot_sh:
    dec b
    jr z,plot_msk
    srl a
    jr plot_sh
plot_msk:
    ld b,a
    ld a,(plot_c)
    or a
    jr z,plot_off
    ld a,b
    or (hl)
    ld (hl),a
    ret
plot_off:
    ld a,b
    cpl
    and (hl)
    ld (hl),a
    ret
plot_x: dw 0
plot_y: dw 0
plot_c: db 0
#endasm
#endif

static void plot(int x, int y, unsigned char c)
{
    if (y >= clip_y0)
        plot_raw(x, y, c);
}

/* retangulo cheio: nucleo em assembly + recorte em C */

/* nucleo em assembly: retangulo ja recortado dentro da tela */
static void rect_core(int x, int y, int w, int h, unsigned char c);
#asm
_rect_core:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    ld (rc_c),a
    ld a,(ix+6)         ; h
    ld (rc_h),a
    ld l,(ix+8)         ; w
    ld h,(ix+9)
    ld (rc_w),hl
    ld a,(ix+10)        ; y
    ld (rc_y),a
    ld l,(ix+12)        ; x
    ld h,(ix+13)
    ld (rc_x),hl
    pop ix
#ifdef VIDEO_CG6

    ; CG6: padrao cor repetida, 4 pixels por byte
    ld a,(rc_c)
    and 3
    ld b,a
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    ld (rc_pat),a
    ld a,(rc_x)
    srl a
    srl a
    ld (rc_b1),a
    ld hl,(rc_x)
    ld de,(rc_w)
    add hl,de
    dec hl
    ld a,l
    srl a
    srl a
    ld (rc_b2),a
    ld a,(rc_x)
    and 3
    ld e,a
    ld d,0
    ld hl,rc_m1tab
    add hl,de
    ld a,(hl)
    ld (rc_m1),a
    ld hl,(rc_x)
    ld de,(rc_w)
    add hl,de
    dec hl
    ld a,l
    and 3
    ld e,a
    ld d,0
    ld hl,rc_m2tab
    add hl,de
    ld a,(hl)
    ld (rc_m2),a
    ld a,(rc_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(rc_b1)
    ld e,a
    ld d,0
    add hl,de
    ld (rc_ptr),hl
    jp rc_row
rc_m1tab: db $FF,$3F,$0F,$03
rc_m2tab: db $C0,$F0,$FC,$FF
#else

    ; RG6: padrao FF/00, 8 pixels por byte
    ld a,(rc_c)
    or a
    ld a,0
    jr z,rc_pat_ok
    ld a,$FF
rc_pat_ok:
    ld (rc_pat),a
    ld a,(rc_x)
    srl a
    srl a
    srl a
    ld (rc_b1),a
    ld hl,(rc_x)
    ld de,(rc_w)
    add hl,de
    dec hl
    ld a,l
    srl a
    srl a
    srl a
    ld (rc_b2),a
    ld a,(rc_x)
    and 7
    ld e,a
    ld d,0
    ld hl,rc_m1tab
    add hl,de
    ld a,(hl)
    ld (rc_m1),a
    ld hl,(rc_x)
    ld de,(rc_w)
    add hl,de
    dec hl
    ld a,l
    and 7
    ld e,a
    ld d,0
    ld hl,rc_m2tab
    add hl,de
    ld a,(hl)
    ld (rc_m2),a
    ld a,(rc_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(rc_b1)
    ld e,a
    ld d,0
    add hl,de
    ld (rc_ptr),hl
    jp rc_row
rc_m1tab: db $FF,$7F,$3F,$1F,$0F,$07,$03,$01
rc_m2tab: db $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
#endif
rc_row:
    ld hl,(rc_ptr)
    ld a,(rc_b1)
    ld b,a
    ld a,(rc_b2)
    cp b
    jr z,rc_single
    ; primeiro byte
    ld a,(rc_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rc_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(rc_b2)
    ld b,a
    ld a,(rc_b1)
    inc a
    cp b
    jr z,rc_last
    ld b,a
    ld a,(rc_b2)
    sub b
    ld b,a
    ld a,(rc_pat)
rc_mid:
    ld (hl),a
    inc hl
    djnz rc_mid
rc_last:
    ld a,(rc_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rc_pat)
    and b
    or c
    ld (hl),a
    jr rc_next
rc_single:
    ld a,(rc_m1)
    ld b,a
    ld a,(rc_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rc_pat)
    and b
    or c
    ld (hl),a
rc_next:
    ld hl,(rc_ptr)
    ld de,32
    add hl,de
    ld (rc_ptr),hl
    ld a,(rc_h)
    dec a
    ld (rc_h),a
    jr nz,rc_row
    ret
rc_x: dw 0
rc_w: dw 0
rc_ptr: dw 0
rc_y: db 0
rc_h: db 0
rc_c: db 0
rc_pat: db 0
rc_b1: db 0
rc_b2: db 0
rc_m1: db 0
rc_m2: db 0
#endasm

static void rect_fill(int x, int y, int w, int h, unsigned char c)
{
    if (x >= 0 && y >= clip_y0 && x + w <= SCR_W && y + h <= 192) {
        if (w > 0 && h > 0)
            rect_core(x, y, w, h, c);
        return;
    }
    if (x < 0) { w += x; x = 0; }
    if (y < clip_y0) { h -= clip_y0 - y; y = clip_y0; }
    if (w <= 0 || h <= 0 || x >= SCR_W || y >= 192)
        return;
    if (x + w > SCR_W) w = SCR_W - x;
    if (y + h > 192) h = 192 - y;
    rect_core(x, y, w, h, c);
}

#ifdef VIDEO_CG6
#define clear_screen() memset((void *)0x8000, 0xAA, 6144)
#else
#define clear_screen() memset((void *)0x8000, 0, 6144)
#endif

/* desloca a janela de jogo na VRAM por (dxb bytes, dyr linhas);
 * a faixa exposta fica com lixo e e redesenhada pelo chamador.
 * Deslocamento plano: o vazamento de borda cai na faixa exposta. */
static unsigned char *vs_src;
static unsigned char *vs_dst;
static int vs_count;
extern void vram_shift(void);
#asm
_vram_shift:
    ld bc,(_vs_count)
    ld a,b
    or c
    ret z
    ld hl,(_vs_dst)
    ld de,(_vs_src)
    or a
    sbc hl,de
    jr c,vs_fwd                 ; dst < src: copia p/ frente
    jr z,vs_ret                 ; dst == src
    ; dst > src: copia de tras p/ frente (LDDR)
    ld hl,(_vs_src)
    add hl,bc
    dec hl
    ld de,(_vs_dst)
    ex de,hl
    add hl,bc
    dec hl
    ex de,hl
    lddr
    ret
vs_fwd:
    ld hl,(_vs_src)
    ld de,(_vs_dst)
    ldir
vs_ret:
    ret
#endasm

/* ---------------- fonte 3x5 original ---------------- */
/* ordem: espaco, 0-9, A-Z, + - . ! : / ; 3 bits por linha */
static const unsigned int font_packed[44] = {
    0x0000,0x7B6F,0x2C97,0x73E7,0x72CF,0x5BC9,0x79CF,0x79EF,
    0x7292,0x7BEF,0x7BCF,0x2BED,0x6BAE,0x3923,0x6B6E,0x79A7,
    0x79A4,0x396B,0x5BED,0x7497,0x126A,0x5BAD,0x4927,0x5F6D,
    0x5DDD,0x2B6A,0x6BA4,0x2B73,0x6BAD,0x388E,0x7492,0x5B6F,
    0x5B6A,0x5BFD,0x5AAD,0x5A92,0x72A7,0x05D0,0x01C0,0x0002,
    0x2482,0x0410,0x12A4,
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      unsigned char scale)
{
    static const char order[] =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-.!:/";
    unsigned char r, col, idx;
    unsigned int bits;
    for (; *s; s++) {
        idx = 0;
        while (order[idx] && order[idx] != *s)
            idx++;
        bits = font_packed[idx < 44 ? idx : 0];
        for (r = 0; r < 5; r++) {
            unsigned char row = (bits >> (12 - r * 3)) & 7;
            unsigned char mask = 4;
            for (col = 0; col < 3; col++, mask >>= 1)
                if (row & mask) {
                    if (scale == 1)
                        plot(x + col, y + r, c);
                    else
                        rect_fill(x + col * scale, y + r * scale,
                                  scale, scale, c);
                }
        }
        x += scale << 2;
    }
}

static int text_w(const char *s, int scale)
{
    int n = 0;
    while (s[n]) n++;
    return (n << 2) * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c,
                        int scale)
{
    draw_text((SCR_W - text_w(s, scale)) >> 1, y, s, c, scale);
}

static void draw_num(int x, int y, int value, unsigned char digits,
                     unsigned char c)
{
    char buf[8];
    signed char i;
    if (value < 0) value = 0;
    buf[digits] = 0;
    for (i = digits - 1; i >= 0; i--) {
        int q = 0;
        while (value >= 10) { value -= 10; q++; }
        buf[i] = (char)('0' + value);
        value = q;
    }
    draw_text(x, y, buf, c, 1);
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Canal B: motor. Ruido no canal C: batidas.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tons
 * A/B ligados, tom C desligado, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind;    /* 1 taca 2 batida 3 posto 4 morte
                           5 vitoria 6 aviso de gasolina */

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2),
             (unsigned char)(period & 0xFF));
    ay_write((unsigned char)(chan * 2 + 1),
             (unsigned char)((period >> 8) & 0x0F));
    ay_write((unsigned char)(8 + chan), (unsigned char)vol);
}

static void ay_noise(int period, int vol)
{
    ay_write(6, (unsigned char)(period & 0x1F));
    ay_write(10, (unsigned char)vol);
}

static void sound_off(void);
static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    sound_off();
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    static const unsigned char dur[7] = { 0, 24, 12, 10, 40, 72, 8 };
    sfx_kind = kind;
    sfx_frames = dur[kind];
}

static void sfx_tick(void)
{
    static const int notes[6] = { 255, 191, 152, 127, 95, 76 };
    if (sfx_frames <= 0)
        return;
    if (--sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        ay_tone(0, notes[3 - (sfx_frames >> 3)], 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, notes[5 - (sfx_frames >> 4)], 11);
    } else if (sfx_kind == 2) {
        ay_noise(10, 13);
        ay_tone(0, 300, 8);
    } else if (sfx_kind == 4) {
        ay_tone(0, 180 + ((40 - sfx_frames) << 4), 12);
        ay_noise(14, 8);
    } else {
        ay_tone(0, sfx_kind == 3 ? 140 : 700, 8);
    }
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02 */
static unsigned char scan_line(unsigned char latch)
{
    z80_outp(0x20, 7);
    z80_outp(0x60, AY_MIXER);
    z80_outp(0x20, 14);
    z80_outp(0x60, latch);
    z80_outp(0x20, 15);
    return (unsigned char)~z80_inp(0x40);
}

int control_joystick_mode;
static int input_fire_joy;
static int input_fire_key;

static int read_input(void)
{
    int input = 0;
    unsigned char y1 = scan_line(0xFD);
    input_fire_joy = (y1 & 0x20) != 0;
    input_fire_key = (scan_line(0xDF) & 0x02) != 0;
    if (control_joystick_mode) {
        if (y1 & 0x08) input |= IN_LEFT;
        if (y1 & 0x10) input |= IN_RIGHT;
        if (y1 & 0x02) input |= IN_ACCEL;
        if (y1 & 0x04) input |= IN_BRAKE;
    } else {
        if (scan_line(0x7F) & 0x02) input |= IN_LEFT;
        if (scan_line(0xFE) & 0x04) input |= IN_RIGHT;
        if (y1 & 0x04) input |= IN_ACCEL;
        if (y1 & 0x01) input |= IN_BRAKE;
    }
    if (input_fire_joy || input_fire_key)
        input |= IN_FIRE;
    return input;
}

/* IRQ propria de 368 Hz, sem encadear a da ROM */
volatile unsigned int ticks;
static unsigned int next_frame;

extern void tick_isr(void);
#asm
_tick_isr:
    push    hl
    ld      hl, (_ticks)
    inc     hl
    ld      (_ticks), hl
    pop     hl
    ei
    reti
#endasm

/* passo de ~1/15 s (24 ticks de 368 Hz) */
static void frame_wait(void)
{
    unsigned int guard = 0;
    next_frame += 24;
    if ((int)(ticks - next_frame) > 24)
        next_frame = ticks;
    while ((int)(ticks - next_frame) < 0) {
        if (++guard > 30000U) {
            next_frame = ticks;
            break;
        }
    }
}

/* ---------------- estado do jogo ----------------
 * Posicoes em ponto fixo de 4 bits (1/16 de unidade); o mundo
 * tem 1024x768 unidades, tile de 16. Velocidade em 1/16 de
 * unidade por passo (maximo na estrada: 96 = 6 unidades). */
#define MAX_ENEMY 3
#define FUEL_MAX 1000
#define DAMAGE_MAX 100

int game_state;         /* 0 titulo 1 jogando 2 fim 3 vitoria */
int car_px, car_py;     /* ponto fixo 1/16 */
int heading;            /* 0..15, 0=leste, anti-horario */
int speed;              /* 1/16 unidade por passo */
int fuel, damage, lives, trophies;
int score, hi_score;   /* teto pratico ~20000 */
int elapsed_sec;        /* total, p/ bonus */
int elapsed_min, elapsed_s;
int cam_x, cam_y;       /* canto da janela, em unidades */
int crash_count, refuel_count;
int enemy_px[MAX_ENEMY], enemy_py[MAX_ENEMY];
int dbg_enemy_x, dbg_enemy_y;

static unsigned char trophy_taken[8];
static int last_fuel_x, last_fuel_y;    /* tile do ultimo posto */
static int invuln, frame_no;
static unsigned char steer_acc;
static int fuel_acc, sec_acc;
static unsigned char hud_dirty, bar_dirty;
static unsigned char full_redraw;
static unsigned int rng_state;

struct spr {
    int sx, sy;
    unsigned char drawn, head;
};
struct enemy {
    signed char heading, speed, steer_acc, respawn;
    struct spr spr;
};
static struct enemy enemies[MAX_ENEMY];
static struct spr car_spr;

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}


static int tile_at(int tx, int ty);
#asm
_tile_at:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+5)         ; ty alto
    or a
    jr nz,ta_ocean
    ld a,(ix+4)         ; ty
    cp 40
    jr nc,ta_ocean
    ld (ta_ty),a
    ld a,(ix+7)         ; tx alto
    or a
    jr nz,ta_ocean
    ld a,(ix+6)         ; tx
    cp 52
    jr nc,ta_ocean
    pop ix
    ld b,a
    add a,a
    add a,b             ; bit = tx*3
    ld b,a
    and 7
    ld (ta_shift),a
    ld a,b
    srl a
    srl a
    srl a               ; byte = bit/8
    ld (ta_byte),a
    ld a,(ta_ty)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl           ; ty*4
    ld e,l
    ld d,h
    add hl,hl
    add hl,hl           ; ty*16
    add hl,de           ; ty*20
    ld de,_map_packed
    add hl,de
    ld a,(ta_byte)
    ld e,a
    ld d,0
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)           ; de = 2 bytes do mapa
    ld a,(ta_shift)
    or a
    jr z,ta_done
    ld b,a
ta_sh:
    srl d
    rr e
    djnz ta_sh
ta_done:
    ld a,e
    and 7
    ld l,a
    ld h,0
    ret
ta_ocean:
    pop ix
    ld hl,0
    ret
ta_ty: db 0
ta_shift: db 0
ta_byte: db 0
#endasm


static int tile_blocked(int t)
{
    return (0x59 >> t) & 1;     /* oceano, arvore, montanha, predio */
}

/* rumos: 16 direcoes, vetor em 1/256 (y para baixo) */
static const int dir_x[16] = {
    256, 236, 181, 98, 0, -98, -181, -236,
    -256, -236, -181, -98, 0, 98, 181, 236
};
/* dir_y[i] = dir_x[(i+4)&15] */

/* ---------------- desenho do mundo ---------------- */
#ifdef VIDEO_CG6
#define scr_x(ux) (((ux) - cam_x) >> 1)
#define scr_y(uy) (HUD_H + (((uy) - cam_y) >> 1))
#else
#define scr_x(ux) ((ux) - cam_x)
#define scr_y(uy) (HUD_H + ((uy) - cam_y))
#endif

#define roadish(t) ((t) == T_ROAD || (t) == T_FUEL)

static const unsigned int cup_main[8] = {0x1FF,0x101,0x082,0x07C,0x010,0x010,0x038,0x07C};
static const unsigned int cup_inner[8] = {0x000,0x0FE,0x07C,0x000,0x000,0x000,0x000,0x000};

static void draw_cup(int cx, int cy)
{
    int r, col, mask;
    for (r = 0; r < 8; r++) {
        mask = 0x100;
        for (col = 0; col < 9; col++, mask >>= 1) {
            if (cup_main[r] & mask)
                plot(cx - 4 + col, cy - 4 + r, COL_RED);
            else if (cup_inner[r] & mask)
                plot(cx - 4 + col, cy - 4 + r, COL_FG);
        }
    }
}

static void draw_tri(int sx, int sy, unsigned char c, int filled)
{
    int r, w;
    for (r = 0; r < TILE_S - 2; r++) {
        w = r + 1;
        if (w > TILE_S - 2) w = TILE_S - 2;
        if (filled)
            rect_fill(sx + ((TILE_S - w) >> 1), sy + 1 + r, w, 1, c);
        else {
            plot(sx + ((TILE_S - w) >> 1), sy + 1 + r, c);
            plot(sx + ((TILE_S + w) >> 1), sy + 1 + r, c);
        }
    }
}

static int dt_sx, dt_sy, dt_t, dt_i, dt_rl, dt_rr, dt_ru, dt_rd;
static unsigned char dt_base;
static void draw_tile(int tx, int ty)
{
    dt_sx = scr_x(tx << 4);
    dt_sy = scr_y(ty << 4);
    if (dt_sx <= -TILE_S || dt_sx >= SCR_W || dt_sy <= HUD_H - TILE_S ||
        dt_sy >= 192)
        return;
    dt_t = tile_at(tx, ty);
#ifdef VIDEO_CG6
    {
        static const unsigned char bases[8] =
            { 2, 0, 1, 0, 0, 1, 0, 0 };
        dt_base = bases[dt_t];
    }
#else
    dt_base = 0;
#endif
    rect_fill(dt_sx, dt_sy, TILE_S, TILE_S, dt_base);
    if (roadish(dt_t)) {
        int dt_rl = tile_at(tx - 1, ty); dt_rl = roadish(dt_rl);
        int dt_rr = tile_at(tx + 1, ty); dt_rr = roadish(dt_rr);
        int dt_ru = tile_at(tx, ty - 1); dt_ru = roadish(dt_ru);
        int dt_rd = tile_at(tx, ty + 1); dt_rd = roadish(dt_rd);
#ifndef VIDEO_CG6
        if (!dt_rl) rect_fill(dt_sx, dt_sy, 1, TILE_S, 1);
        if (!dt_rr) rect_fill(dt_sx + TILE_S - 1, dt_sy, 1, TILE_S, 1);
        if (!dt_ru) rect_fill(dt_sx, dt_sy, TILE_S, 1, 1);
        if (!dt_rd) rect_fill(dt_sx, dt_sy + TILE_S - 1, TILE_S, 1, 1);
#endif
        if (dt_t == T_FUEL) {
            rect_fill(dt_sx + 1, dt_sy + (TILE_S >> 2), TILE_S - 2,
                      TILE_S >> 1, COL_RED);
            plot(dt_sx + (TILE_S >> 1), dt_sy + 1, COL_RED);
        }
        for (dt_i = 0; dt_i < 8; dt_i++)
            if (!trophy_taken[dt_i] && trophy_xy[dt_i][0] == tx &&
                trophy_xy[dt_i][1] == ty)
                draw_cup(dt_sx + (TILE_S >> 1), dt_sy + (TILE_S >> 1));
    } else if (dt_t == T_TREE) {
        draw_tri(dt_sx, dt_sy, COL_BLUE, 1);
    } else if (dt_t == T_MOUNT) {
#ifdef VIDEO_CG6
        draw_tri(dt_sx, dt_sy, COL_RED, 1);
#else
        draw_tri(dt_sx, dt_sy, 1, 0);
#endif
        rect_fill(dt_sx + 1, dt_sy + TILE_S - 2, TILE_S - 2, 1, COL_RED);
    } else if (dt_t == T_BUILD) {
        rect_fill(dt_sx + 2, dt_sy + 2, TILE_S - 4, TILE_S - 3, COL_BLUE);
        rect_fill(dt_sx + 2, dt_sy + 2, TILE_S - 4, 1, COL_RED);
    }
}

static int dw_tx, dw_ty;
static void draw_tiles_world(int x0, int y0, int x1, int y1)
{
    x0 >>= 4; y0 >>= 4; x1 >>= 4; y1 >>= 4;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= MAP_W) x1 = MAP_W - 1;
    if (y1 >= MAP_H) y1 = MAP_H - 1;
    for (dw_ty = y0; dw_ty <= y1; dw_ty++)
        for (dw_tx = x0; dw_tx <= x1; dw_tx++)
            draw_tile(dw_tx, dw_ty);
}

/* ---------------- carros (sprites originais) ---------------- */
#ifdef VIDEO_CG6
#define CAR_PW 9
#define CAR_PH 5
static const unsigned int car_body[5] = {0x007C,0x01FE,0x018F,0x01FE,0x007C};
static const unsigned int car_cab[5] = {0x0000,0x0000,0x0070,0x0000,0x0000};
static const unsigned int car_wheel[5] = {0x0082,0x0000,0x0000,0x0000,0x0082};
#else
#define CAR_PW 13
#define CAR_PH 7
static const unsigned int car_body[7] = {0x01F8,0x0FFE,0x183E,0x183F,0x183E,0x0FFE,0x01F8};
static const unsigned int car_cab[7] = {0x0000,0x0000,0x07C0,0x07C0,0x07C0,0x0000,0x0000};
static const unsigned int car_wheel[7] = {0x0604,0x0000,0x0000,0x0000,0x0000,0x0000,0x0604};
#endif

static const int oct_x[8] = { 256, 181, 0, -181, -256, -181, 0, 181 };
/* oct_y[k] = oct_x[(k+2)&7] */

static int dc_oct, dc_ux, dc_uy, dc_a, dc_b, dc_ox, dc_oy, dc_rx, dc_ry, dc_mask;
static unsigned char dc_c;
static void draw_car(int cx, int cy, int head, unsigned char cbody,
                     unsigned char ccab, unsigned char cwheel)
{
    dc_oct = ((head + 1) >> 1) & 7;
    dc_ux = oct_x[dc_oct];
    dc_uy = oct_x[(dc_oct + 2) & 7];
    dc_ox = (-(CAR_PW >> 1)) * dc_ux + (CAR_PH >> 1) * dc_uy;
    dc_oy = (-(CAR_PW >> 1)) * dc_uy - (CAR_PH >> 1) * dc_ux;
    for (dc_b = 0; dc_b < CAR_PH; dc_b++) {
        dc_mask = 1 << (CAR_PW - 1);
        dc_rx = dc_ox;
        dc_ry = dc_oy;
        for (dc_a = 0; dc_a < CAR_PW; dc_a++, dc_mask >>= 1) {
            if (car_body[dc_b] & dc_mask) dc_c = cbody;
            else if (car_cab[dc_b] & dc_mask) dc_c = ccab;
            else if (car_wheel[dc_b] & dc_mask) dc_c = cwheel;
            else {
                dc_rx += dc_ux;
                dc_ry += dc_uy;
                continue;
            }
            plot(cx + (dc_rx >> 8), cy + (dc_ry >> 8), dc_c);
            dc_rx += dc_ux;
            dc_ry += dc_uy;
        }
        dc_ox -= dc_uy;
        dc_oy += dc_ux;
    }
}


/* ---------------- minimapa ---------------- */
#ifdef VIDEO_CG6
#define MINI_X 100
#define MINI_Y 6
#define MINI_W 26
#define MINI_H 20
#else
#define MINI_X 200
#define MINI_Y 4
#define MINI_W 52
#define MINI_H 40
#endif

static int mini_ox, mini_oy;
static void minimap_cell(int mx, int my)
{
    int t;
    unsigned char c;
    if ((unsigned int)mx >= MINI_W || (unsigned int)my >= MINI_H)
        return;
#ifdef VIDEO_CG6
    t = tile_at(mx << 1, my << 1);
    if (roadish(t)) c = COL_FG;
    else if (t == T_MOUNT) c = COL_RED;
    else if (t == T_OCEAN) c = COL_BLUE;
    else c = COL_BG;
#else
    t = tile_at(mx, my);
    c = (t != T_OCEAN && !roadish(t)) ? 1 : 0;
#endif
    plot(mini_ox + mx, mini_oy + my, c);
}

#ifdef VIDEO_CG6
#define mini_of_tile_x(tx) ((tx) >> 1)
#define mini_of_tile_y(ty) ((ty) >> 1)
#else
#define mini_of_tile_x(tx) (tx)
#define mini_of_tile_y(ty) (ty)
#endif

static int mm_x, mm_y;
static void draw_minimap(void);
#asm
; minimapa inteiro em assembly: em C levava segundos (sccz80)
; mm_tile: B=tx C=ty (com sinal) -> A=tile, preserva BC/DE/HL
mm_tile:
    push bc
    ld a,c
    cp 40
    jr nc,mm_ocean
    ld (mm_ty),a
    ld a,b
    cp 52
    jr nc,mm_ocean
    ld b,a
    add a,a
    add a,b
    ld b,a
    and 7
    ld (mm_shift),a
    ld a,b
    srl a
    srl a
    srl a
    ld (mm_byte),a
    ld a,(mm_ty)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    ld e,l
    ld d,h
    add hl,hl
    add hl,hl
    add hl,de
    ld de,_map_packed
    add hl,de
    ld a,(mm_byte)
    ld e,a
    ld d,0
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,(mm_shift)
    or a
    jr z,mm_tdone
    ld b,a
mm_tsh:
    srl d
    rr e
    djnz mm_tsh
mm_tdone:
    ld a,e
    and 7
    pop bc
    ret
mm_ocean:
    xor a
    pop bc
    ret
; mm_plot: D=x E=y A=cor; destroi AF/BC/DE/HL
mm_plot:
    ld (mm_c),a
    ld a,e
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
#ifdef VIDEO_CG6

    ld a,d
    srl a
    srl a
    ld c,a
    ld b,0
    add hl,bc
    ld a,d
    and 3
    add a,a
    ld c,a
    ld a,6
    sub c
    ld b,a
    ld a,3
    ld c,a
    ld a,(mm_c)
    inc b
mm_psh:
    dec b
    jr z,mm_pdone
    sla c
    sla a
    jr mm_psh
mm_pdone:
    ld b,a
    ld a,c
    cpl
    and (hl)
    or b
    ld (hl),a
    ret
#else

    ld a,d
    srl a
    srl a
    srl a
    ld c,a
    ld b,0
    add hl,bc
    ld a,d
    and 7
    ld c,a
    ld b,0
    ex de,hl
    ld hl,mm_mtab
    add hl,bc
    ld b,(hl)
    ex de,hl
    ld a,(mm_c)
    or a
    jr z,mm_poff
    ld a,b
    or (hl)
    ld (hl),a
    ret
mm_poff:
    ld a,b
    cpl
    and (hl)
    ld (hl),a
    ret
mm_mtab: db $80,$40,$20,$10,$08,$04,$02,$01
#endif
    ret
_draw_minimap:
    xor a
    ld (_mm_y),a
    ld (_mm_y+1),a
mm_row:
    xor a
    ld (_mm_x),a
    ld (_mm_x+1),a
mm_col:
#ifdef VIDEO_CG6
    ld a,(_mm_x)
    add a,a
    ld b,a
    ld a,(_mm_y)
    add a,a
    ld c,a
    call mm_tile
    cp 2
    jr z,mm_yellow
    cp 5
    jr z,mm_yellow
    cp 4
    jr z,mm_red
    or a
    jr z,mm_blue
    xor a
    ld (mm_c),a
    jr mm_cell_done_cg
mm_yellow:
    ld a,1
    ld (mm_c),a
    jr mm_cell_done_cg
mm_red:
    ld a,3
    ld (mm_c),a
    jr mm_cell_done_cg
mm_blue:
    ld a,2
    ld (mm_c),a
mm_cell_done_cg:
#else
    ld a,(_mm_x)
    ld b,a
    ld a,(_mm_y)
    ld c,a
    call mm_tile
    ld (mm_c),a
    or a
    jr z,mm_cell_done
    cp 2
    jr z,mm_set0
    cp 5
    jr nz,mm_set1
mm_set0:
    xor a
    ld (mm_c),a
    jr mm_cell_done
mm_set1:
    ld a,1
    ld (mm_c),a
mm_cell_done:
#endif
    ld a,(_mini_ox)
    ld hl,(_mm_x)
    add a,l
    ld d,a
    ld a,(_mini_oy)
    ld hl,(_mm_y)
    add a,l
    ld e,a
    ld a,(mm_c)
    call mm_plot
    ld hl,(_mm_x)
    inc hl
    ld (_mm_x),hl
    ld a,l
    cp MINI_W
    jp nz,mm_col
    ld hl,(_mm_y)
    inc hl
    ld (_mm_y),hl
    ld a,l
    cp MINI_H
    jp nz,mm_row
    ; pontos das tacas restantes
    xor a
    ld (mm_i),a
mm_trophy:
    ld a,(mm_i)
    cp 8
    ret z
    ld e,a
    ld d,0
    ld hl,_trophy_taken
    add hl,de
    ld a,(hl)
    or a
    jr nz,mm_tnext
    ld a,(mm_i)
    add a,a
    ld e,a
    ld d,0
    ld hl,_trophy_xy
    add hl,de
    ld a,(hl)
#ifdef VIDEO_CG6
    srl a
#endif
    ld b,a
    ld a,(_mini_ox)
    add a,b
    ld d,a
    inc hl
    ld a,(hl)
#ifdef VIDEO_CG6
    srl a
#endif
    ld b,a
    ld a,(_mini_oy)
    add a,b
    ld e,a
    ld a,COL_RED
    call mm_plot
mm_tnext:
    ld a,(mm_i)
    inc a
    ld (mm_i),a
    jr mm_trophy
mm_c: db 0
mm_i: db 0
mm_ty: db 0
mm_shift: db 0
mm_byte: db 0
mm_dx: db 0
mm_dy: db 0
#endasm

/* ---------------- HUD ---------------- */
static void hud_bar(int x, int y, int w, int fill,
                    unsigned char c)
{
    if (fill < 0) fill = 0;
    if (fill > w) fill = w;
    rect_fill(x, y, w, 4, HUD_BG);
    rect_fill(x, y, w, 1, HUD_FG);
    rect_fill(x, y + 3, w, 1, HUD_FG);
    if (fill > 2)
        rect_fill(x + 1, y + 1, fill - 1, 2, c);
}

#ifdef VIDEO_CG6
#define HUD_TIME_Y 9
#define HUD_TR_X 26
#define HUD_TR_Y 16
#define HUD_LV_X 70
#define HUD_GAS_X 16
#define HUD_GAS_W 42
#define HUD_DMG_X 80
#define HUD_DMG_W 10
#define HUD_BAR_Y 24
#else
#define HUD_TIME_Y 11
#define HUD_TR_X 88
#define HUD_TR_Y 11
#define HUD_LV_X 136
#define HUD_GAS_X 38
#define HUD_GAS_W 128
#define HUD_DMG_X 38
#define HUD_DMG_W 128
#define HUD_BAR_Y 21
#endif

struct label { unsigned char x, y; const char *s; };
#ifdef VIDEO_CG6
static const struct label hud_labels[] = {
    {2,2,"PONTOS"},{2,9,"TEMPO"},{2,16,"TACAS"},{46,16,"VIDAS"},
    {2,24,"GAS"},{62,24,"DANO"},{0,0,0}
};
#else
static const struct label hud_labels[] = {
    {2,2,"PONTOS"},{2,11,"TEMPO"},{64,11,"TACAS"},
    {112,11,"VIDAS"},{2,22,"GASOLINA"},{2,34,"DANO"},{0,0,0}
};
#endif

static void draw_hud_static(void)
{
    const struct label *l;
    clip_y0 = 0;
    rect_fill(0, 0, SCR_W, HUD_H, HUD_BG);
    for (l = hud_labels; l->s; l++)
        draw_text(l->x, l->y, l->s, HUD_FG, 1);
    rect_fill(MINI_X - 2, 0, 1, HUD_H, HUD_FG);
#ifndef VIDEO_CG6
    rect_fill(0, HUD_H - 1, MINI_X - 2, 1, HUD_FG);
#endif
    mini_ox = MINI_X;
    mini_oy = MINI_Y;
    draw_minimap();
    hud_dirty = 1;
    bar_dirty = 1;
    clip_y0 = HUD_H;
}

static void hud_field(int x, int y, int value, int digits)
{
    rect_fill(x, y, (digits << 2) + 2, 5, HUD_BG);
    draw_num(x, y, value, digits, HUD_FG);
}

static void draw_hud_fields(void)
{
    clip_y0 = 0;
    if (hud_dirty) {
        int q = score;
        hud_field(28, 2, score, 5);
        {
            int n = 0;
            while (q >= 10) { q -= 10; n++; }
            *(volatile unsigned char *)0x0123 =
                (unsigned char)(n & 0xFF);
            q = hi_score;
            n = 0;
            while (q >= 10) { q -= 10; n++; }
            *(volatile unsigned char *)0x0124 =
                (unsigned char)(n & 0xFF);
        }
        hud_field(26, HUD_TIME_Y, elapsed_min, 2);
        draw_text(34, HUD_TIME_Y, ":", HUD_FG, 1);
        hud_field(38, HUD_TIME_Y, elapsed_s, 2);
        hud_field(HUD_TR_X, HUD_TR_Y, trophies, 1);
        draw_text(HUD_TR_X + 4, HUD_TR_Y, "/8", HUD_FG, 1);
        hud_field(HUD_LV_X, HUD_TR_Y, lives, 1);
        hud_dirty = 0;
    }
    if (bar_dirty) {
#ifdef VIDEO_CG6
        hud_bar(HUD_GAS_X, HUD_BAR_Y, HUD_GAS_W, fuel >> 4, COL_FG);
        hud_bar(HUD_DMG_X, HUD_BAR_Y, HUD_DMG_W, damage >> 3,
                COL_RED);
#else
        hud_bar(HUD_GAS_X, HUD_BAR_Y, HUD_GAS_W, fuel >> 3, COL_FG);
        hud_bar(HUD_DMG_X, HUD_BAR_Y + 12, HUD_DMG_W,
                damage + (damage >> 2), COL_RED);
#endif
        bar_dirty = 0;
    }
    clip_y0 = HUD_H;
}


/* ---------------- logica ---------------- */
static int prev_mini_x, prev_mini_y;
static int event_code;          /* 0 nada 1 morte 2 vitoria */



static int blocked_at(int ux, int uy, int head)
{
    if (tile_blocked(tile_at(ux >> 4, uy >> 4)))
        return 1;
    return tile_blocked(tile_at((ux + (dir_x[head] * 7 >> 8)) >> 4,
                (uy + (dir_x[(head + 4) & 15] * 7 >> 8)) >> 4));
}

static void collect_check(void)
{
    int i, tx, ty;
    tx = (car_px >> 4) >> 4;
    ty = (car_py >> 4) >> 4;
    for (i = 0; i < 8; i++) {
        if (!trophy_taken[i] && trophy_xy[i][0] == tx &&
            trophy_xy[i][1] == ty) {
            trophy_taken[i] = 1;
            trophies++;
            score += 1000;
            hud_dirty = 1;
            sfx_start(1);
            minimap_cell(mini_of_tile_x(tx), mini_of_tile_y(ty));
            if (trophies >= 8)
                event_code = 2;
        }
    }
}

static int up_t, up_dx, up_dy, up_nx, up_ny, up_ux, up_uy, up_k, up_moved;
static void update_player(int input)
{
    static const unsigned char spd[8] = { 0, 56, 96, 0, 0, 96, 0, 40 };
    if (input & (IN_LEFT | IN_RIGHT)) {
        if (++steer_acc >= 2) {
            heading = (heading + ((input & IN_LEFT) ? 1 : 15)) & 15;
            steer_acc = 0;
        }
    } else {
        steer_acc = 0;
    }
    if ((input & IN_ACCEL) && fuel > 0)
        speed += 5;
    else if (input & IN_BRAKE)
        speed -= 9;
    else if (speed > 0)
        speed = speed > 2 ? speed - 2 : 0;
    else if (speed < 0)
        speed = speed < -2 ? speed + 2 : 0;
    up_ux = car_px >> 4;
    up_uy = car_py >> 4;
    up_t = tile_at(up_ux >> 4, up_uy >> 4);
    if (speed > spd[up_t]) {
        speed -= 4;
        if (speed < spd[up_t]) speed = spd[up_t];
    }
    if (speed < -28) speed = -28;
    if (speed != 0) {
        up_dx = (dir_x[heading] * speed) >> 8;
        up_dy = (dir_x[(heading + 4) & 15] * speed) >> 8;
        up_moved = 0;
        for (up_k = 0; up_k < 3 && !up_moved; up_k++) {
            if (up_k == 1 && up_dx == 0) continue;
            if (up_k == 2 && up_dy == 0) continue;
            up_nx = up_k == 2 ? car_px : car_px + up_dx;
            up_ny = up_k == 1 ? car_py : car_py + up_dy;
            if (!blocked_at(up_nx >> 4, up_ny >> 4, heading)) {
                car_px = up_nx;
                car_py = up_ny;
                up_moved = 1;
                if (up_k > 0)
                    speed -= speed >> 2;
            }
        }
        if (!up_moved) {
            if (speed > 40) {
                damage += (speed >> 3) + 2;
                crash_count++;
                bar_dirty = 1;
                sfx_start(2);
                speed = -20;
            } else {
                speed = 0;
            }
        }
        fuel_acc += iabs(speed);
        while (fuel_acc >= 96) {
            fuel_acc -= 96;
            if (fuel > 0 && (--fuel & 15) == 0)
                bar_dirty = 1;
        }
    }
    up_ux = car_px >> 4;
    up_uy = car_py >> 4;
    up_t = tile_at(up_ux >> 4, up_uy >> 4);
    if (up_t == T_FUEL) {
        last_fuel_x = up_ux >> 4;
        last_fuel_y = up_uy >> 4;
        if (iabs(speed) < 24 && fuel < FUEL_MAX) {
            fuel += 25;
            if (fuel > FUEL_MAX) fuel = FUEL_MAX;
            refuel_count++;
            bar_dirty = 1;
            if ((frame_no & 15) == 0)
                sfx_start(3);
        }
    }
    collect_check();
    if (invuln > 0) invuln--;
    if (damage >= DAMAGE_MAX ||
        (fuel <= 0 && speed == 0 && up_t != T_FUEL))
        event_code = 1;
}

static int desired_heading(int dx, int dy)
{
    static const unsigned char tab[12] = {
        0, 2, 4,    /* NE: E NE N */
        8, 6, 4,    /* NW: W NW N */
        0, 14, 12,  /* SE: E SE S */
        8, 10, 12   /* SW: W SW S */
    };
    int ax = iabs(dx), ay = iabs(dy), cls, q;
    if (ax > (ay << 1)) cls = 0;
    else if (ay > (ax << 1)) cls = 2;
    else cls = 1;
    q = (dy >= 0 ? 2 : 0) + (dx < 0 ? 1 : 0);
    return tab[q * 3 + cls];
}

static void spawn_enemy(int i)
{
    static const signed char off[8][2] = {
        {11,0},{-11,0},{0,9},{0,-9},{8,7},{-8,7},{8,-7},{-8,-7}
    };
    int k, tx, ty;
    tx = 30;
    ty = 26;
    for (k = 0; k < 8; k++) {
        int cx = ((car_px >> 4) >> 4) + off[(k + i * 3) & 7][0];
        int cy = ((car_py >> 4) >> 4) + off[(k + i * 3) & 7][1];
        int t = tile_at(cx, cy);
        if (roadish(t)) {
            tx = cx;
            ty = cy;
            break;
        }
    }
    enemy_px[i] = (tx * 16 + 8) << 4;
    enemy_py[i] = (ty * 16 + 8) << 4;
    enemies[i].heading = desired_heading(
        (car_px >> 4) - (tx * 16 + 8), (car_py >> 4) - (ty * 16 + 8));
    enemies[i].speed = 0;
}

static int ue_i, ue_dx, ue_dy, ue_diff, ue_target, ue_nx, ue_ny;
static struct enemy *ue_e;
static void update_enemies(void)
{
    for (ue_i = 0; ue_i < MAX_ENEMY; ue_i++) {
        ue_e = &enemies[ue_i];
        if (ue_e->respawn > 0) {
            if (--ue_e->respawn == 0)
                spawn_enemy(ue_i);
            continue;
        }
        ue_dx = (car_px >> 4) - (enemy_px[ue_i] >> 4);
        ue_dy = (car_py >> 4) - (enemy_py[ue_i] >> 4);
        if (iabs(ue_dx) > 360 || iabs(ue_dy) > 360) {
            ue_e->respawn = 20;
            continue;
        }
        ue_diff = (desired_heading(ue_dx, ue_dy) - ue_e->heading) & 15;
        if (++ue_e->steer_acc >= 3) {
            ue_e->steer_acc = 0;
            if (ue_diff != 0)
                ue_e->heading = (ue_e->heading +
                              (ue_diff <= 8 ? 1 : 15)) & 15;
        }
        ue_target = iabs(ue_dx) + iabs(ue_dy) > 220 ? 96 :
                 iabs(ue_dx) + iabs(ue_dy) < 44 ? 68 :
                 76 + (trophies << 1);
        if (ue_e->speed < ue_target) ue_e->speed += 3;
        else if (ue_e->speed > ue_target) ue_e->speed -= 3;
        ue_nx = enemy_px[ue_i] + ((dir_x[ue_e->heading] * ue_e->speed) >> 8);
        ue_ny = enemy_py[ue_i] +
             ((dir_x[(ue_e->heading + 4) & 15] * ue_e->speed) >> 8);
        if (!blocked_at(ue_nx >> 4, ue_ny >> 4, ue_e->heading)) {
            enemy_px[ue_i] = ue_nx;
            enemy_py[ue_i] = ue_ny;
        } else {
            ue_e->heading = (ue_e->heading + 2) & 15;
            ue_e->speed = 18;
        }
        if (iabs(ue_dx) < 11 && iabs(ue_dy) < 11 && invuln == 0) {
            damage += 12;
            crash_count++;
            invuln = 45;
            bar_dirty = 1;
            sfx_start(2);
            speed >>= 1;
            ue_e->speed = 0;
            ue_e->heading = (ue_e->heading + 8) & 15;
            if (damage >= DAMAGE_MAX)
                event_code = 1;
        }
    }
    dbg_enemy_x = enemy_px[0] >> 4;
    dbg_enemy_y = enemy_py[0] >> 4;
}

/* ---------------- camera ue_e renderizacao incremental ---------------- */
static int clamp_cam(int v, int maxv)
{
    if (v < 0) v = 0;
    if (v > maxv) v = maxv;
    return v;
}

static int cam_target_x(void)
{
    return clamp_cam(((car_px >> 4) - (VIEW_W_U >> 1) + 4) & ~7,
                     WORLD_W - VIEW_W_U);
}

static int cam_target_y(void)
{
    return clamp_cam(((car_py >> 4) - (VIEW_H_U >> 1) + 2) & ~3,
                     WORLD_H - VIEW_H_U);
}

static int r_dcx, r_dcy;

static void erase_sprite(struct spr *sp, int ux, int uy, int head,
                         int force)
{
    int sx, sy, ex, ey;
    if (!sp->drawn)
        return;
    sx = scr_x(ux) - (r_dcx >> CAM_SHIFT);
    sy = scr_y(uy) - (r_dcy >> CAM_SHIFT);
    if (!force && r_dcx == 0 && r_dcy == 0 && sx == sp->sx &&
        sy == sp->sy && head == sp->head)
        return;
#ifdef VIDEO_CG6
    ex = cam_x + (sp->sx << 1);
    ey = cam_y + ((sp->sy - HUD_H) << 1);
#else
    ex = cam_x + sp->sx;
    ey = cam_y + (sp->sy - HUD_H);
#endif
    draw_tiles_world(ex - 8, ey - 8, ex + 8, ey + 8);
}

static void draw_sprite(struct spr *sp, int ux, int uy, int head,
                        unsigned char cbody, unsigned char ccab)
{
    int sx = scr_x(ux), sy = scr_y(uy);
    sp->drawn = 0;
    if (sx < -10 || sx > SCR_W + 10 || sy < HUD_H - 10 || sy > 202)
        return;
    draw_car(sx, sy, head, cbody, ccab,
             cbody == PLAYER_C ? COL_RED : ENEMY_C);
    sp->drawn = 1;
    sp->sx = sx;
    sp->sy = sy;
    sp->head = head;
}

static int rf_tx, rf_ty, rf_i, rf_shift, rf_x0, rf_y0;
static unsigned char *rf_base;
static void render_frame(void)
{
    rf_tx = cam_target_x();
    rf_ty = cam_target_y();
    if (iabs(rf_tx - cam_x) > 80 || iabs(rf_ty - cam_y) > 80)
        full_redraw = 1;
    r_dcx = rf_tx - cam_x;
    r_dcy = rf_ty - cam_y;
    if (full_redraw) {
        cam_x = rf_tx;
        cam_y = rf_ty;
        draw_tiles_world(cam_x, cam_y, cam_x + VIEW_W_U - 1,
                         cam_y + VIEW_H_U - 1);
        full_redraw = 0;
        car_spr.drawn = 0;
        for (rf_i = 0; rf_i < MAX_ENEMY; rf_i++)
            enemies[rf_i].spr.drawn = 0;
    } else {
        erase_sprite(&car_spr, car_px >> 4, car_py >> 4, heading,
                     0);
        for (rf_i = 0; rf_i < MAX_ENEMY; rf_i++)
            erase_sprite(&enemies[rf_i].spr, enemy_px[rf_i] >> 4,
                         enemy_py[rf_i] >> 4, enemies[rf_i].heading,
                         enemies[rf_i].respawn > 0);
        if (r_dcx != 0 || r_dcy != 0) {
            rf_shift = -(((r_dcy >> CAM_SHIFT) << 5) + (r_dcx >> 3));
            rf_base = (unsigned char *)0x8000 + HUD_H * 32;
            if (rf_shift > 0) {
                vs_src = rf_base;
                vs_dst = rf_base + rf_shift;
                vs_count = VIEW_H * 32 - rf_shift;
            } else {
                vs_src = rf_base - rf_shift;
                vs_dst = rf_base;
                vs_count = VIEW_H * 32 + rf_shift;
            }
            vram_shift();
            cam_x = rf_tx;
            cam_y = rf_ty;
            if (r_dcx != 0) {
                rf_x0 = r_dcx > 0 ? cam_x + VIEW_W_U - r_dcx : cam_x;
                draw_tiles_world(rf_x0, cam_y, rf_x0 + iabs(r_dcx) - 1,
                                 cam_y + VIEW_H_U - 1);
            }
            if (r_dcy != 0) {
                rf_y0 = r_dcy > 0 ? cam_y + VIEW_H_U - r_dcy : cam_y;
                draw_tiles_world(cam_x, rf_y0, cam_x + VIEW_W_U - 1,
                                 rf_y0 + iabs(r_dcy) - 1);
            }
        }
    }
    for (rf_i = 0; rf_i < MAX_ENEMY; rf_i++) {
        enemies[rf_i].spr.drawn = 0;
        if (enemies[rf_i].respawn <= 0)
            draw_sprite(&enemies[rf_i].spr, enemy_px[rf_i] >> 4,
                        enemy_py[rf_i] >> 4, enemies[rf_i].heading,
                        ENEMY_C, ENEMY_C2);
    }
    draw_sprite(&car_spr, car_px >> 4, car_py >> 4, heading,
                PLAYER_C, PLAYER_C2);
    draw_hud_fields();
    if ((frame_no & 7) == 0) {
        minimap_cell(prev_mini_x, prev_mini_y);
        {
            int mx = mini_of_tile_x((car_px >> 4) >> 4);
            int my = mini_of_tile_y((car_py >> 4) >> 4);
            if ((frame_no >> 3) & 1)
#ifdef VIDEO_CG6
                plot(mini_ox + mx, mini_oy + my, COL_BLUE);
#else
                plot(mini_ox + mx, mini_oy + my, 1);
#endif
            else
                minimap_cell(mx, my);
        }
        prev_mini_x = mini_of_tile_x((car_px >> 4) >> 4);
        prev_mini_y = mini_of_tile_y((car_py >> 4) >> 4);
    }
}

/* ---------------- partida ---------------- */
static void place_car(int tx, int ty)
{
    int i;
    car_px = (tx * 16 + 8) << 4;
    car_py = (ty * 16 + 8) << 4;
    heading = 0;
    speed = 0;
    cam_x = cam_target_x();
    cam_y = cam_target_y();
    full_redraw = 1;
    car_spr.drawn = 0;
    for (i = 0; i < MAX_ENEMY; i++)
        enemies[i].spr.drawn = 0;
}

static void setup_race(void)
{
    int i;
    score = 0;
    lives = 3;
    trophies = 0;
    fuel = FUEL_MAX;
    damage = 0;
    elapsed_sec = 0;
    elapsed_min = 0;
    elapsed_s = 0;
    crash_count = 0;
    refuel_count = 0;
    invuln = 0;
    fuel_acc = 0;
    sec_acc = 0;
    event_code = 0;
    memset(trophy_taken, 0, 8);
    memset(enemies, 0, sizeof(enemies));
    last_fuel_x = 30;
    last_fuel_y = 26;
    for (i = 0; i < MAX_ENEMY; i++) {
        enemies[i].respawn = 45 + i * 75;
        enemy_px[i] = 8 << 4;
        enemy_py[i] = 8 << 4;
    }
    place_car(30, 26);
    clip_y0 = 0;
    clear_screen();
    draw_hud_static();
    prev_mini_x = mini_of_tile_x(30);
    prev_mini_y = mini_of_tile_y(26);
    game_state = 1;
}

static int play_race(void)
{
    int input, dt;
    unsigned int last_ticks;
    setup_race();
    render_frame();
    last_ticks = ticks;
    for (;;) {
        input = read_input();
        dt = 0;
        while ((int)(ticks - last_ticks) >= 24 && dt < 4) {
            last_ticks += 24;
            dt++;
        }
        if (dt == 4)
            last_ticks = ticks;
        if (dt == 0)
            dt = 1;
        while (dt-- > 0) {
            update_player(input);
            update_enemies();
            if (++sec_acc >= 15) {
                sec_acc = 0;
                elapsed_sec++;
                if (++elapsed_s >= 60) {
                    elapsed_s = 0;
                    elapsed_min++;
                }
                hud_dirty = 1;
            }
            if (event_code != 0)
                break;
        }
        render_frame();
        sfx_tick();
        frame_wait();
        frame_no++;
        if (event_code == 2) {
            int bonus = 5000 - ((elapsed_sec << 2) + elapsed_sec);
            if (bonus > 0)
                score += bonus;
            game_state = 3;
            sound_off();
            return 1;
        }
        if (event_code == 1) {
            lives--;
            hud_dirty = 1;
            if (lives <= 0) {
                game_state = 2;
                sound_off();
                return 0;
            }
            sound_off();
            sfx_start(4);
            {
                const char *msg = fuel <= 0 ? "SEM GASOLINA" :
                                  "DESTRUIDO";
                int w = text_w(msg, 2) + 16;
                int x = (SCR_W - w) >> 1;
                int y = HUD_H + (VIEW_H >> 1) - 14;
                rect_fill(x, y, w, 28, HUD_BG);
                rect_fill(x, y, w, 1, HUD_FG);
                rect_fill(x, y + 27, w, 1, HUD_FG);
                draw_text(x + 8, y + 9, msg, HUD_FG, 2);
            }
            {
                int i;
                for (i = 0; i < 40; i++) {
                    frame_wait();
                    frame_no++;
                    sfx_tick();
                }
            }
            sound_off();
            fuel = FUEL_MAX;
            damage = 0;
            event_code = 0;
            invuln = 90;
            bar_dirty = 1;
            hud_dirty = 1;
            {
                int i;
                for (i = 0; i < MAX_ENEMY; i++)
                    enemies[i].respawn = 60 + i * 60;
            }
            place_car(last_fuel_x, last_fuel_y);
            render_frame();
            last_ticks = ticks;
        }
    }
}

/* ---------------- titulo e telas finais ---------------- */
#ifdef VIDEO_CG6
#define TITLE_SCALE 3
#define TITLE_SUB_Y 22
#define TITLE_MAP_OX 38
#define TITLE_MAP_OY 36
#define TITLE_MAP_SHIFT 0
#define TITLE_CAR_X 24
#define TITLE_CUP_X 104
#define TITLE_LINE_Y 108
#define TITLE_PROMPT_Y 144
#define TITLE_CREDIT_Y 154
#define TITLE_BG COL_BLUE
#else
#define TITLE_SCALE 5
#define TITLE_SUB_Y 36
#define TITLE_MAP_OX 76
#define TITLE_MAP_OY 50
#define TITLE_MAP_SHIFT 1
#define TITLE_CAR_X 36
#define TITLE_CUP_X 220
#define TITLE_LINE_Y 142
#define TITLE_PROMPT_Y 178
#define TITLE_CREDIT_Y 186
#define TITLE_BG 0
#endif

static void draw_title(void)
{
    static const char *lines[2] = {
        "RECOLHA AS 8 TACAS",
        "O/P VIRA Q ACELERA A FREIA"
    };
    int i;
    clip_y0 = 0;
    clear_screen();
    draw_text_c(4, "TRANS AM", COL_FG, TITLE_SCALE);
    draw_text_c(TITLE_SUB_Y, "MC-1000", COL_FG, 2);
    mini_ox = (SCR_W - MINI_W) >> 1;
    mini_oy = TITLE_MAP_OY;
    draw_minimap();
    draw_car(TITLE_CAR_X, TITLE_LINE_Y - 12, 0, PLAYER_C,
             PLAYER_C2, COL_RED);
    draw_cup(TITLE_CUP_X, TITLE_LINE_Y - 12);
    for (i = 0; i < 2; i++)
        draw_text_c(TITLE_LINE_Y + i * 9, lines[i], COL_FG, 1);
    draw_text_c(TITLE_CREDIT_Y, "MARCELO COELHO SILVA", COL_FG, 1);
}

static void blink_prompt(int y, const char *s)
{
    if ((frame_no & 15) == 0) {
        int w = text_w(s, 1);
        rect_fill((SCR_W - w) >> 1, y, w, 7, TITLE_BG);
        if ((frame_no >> 4) & 1)
            draw_text_c(y, s, COL_FG, 1);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 0;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & IN_FIRE) && !(prev & IN_FIRE)) {
            control_joystick_mode = input_fire_joy &&
                                    !input_fire_key;
            rng_state ^= (unsigned int)ticks;
            sound_off();
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        blink_prompt(TITLE_PROMPT_Y, "M TECLADO - FOGO JOYSTICK");
    }
}

#ifdef VIDEO_CG6
#define END_SCALE 2
#define END_X 28
#define END_Y 84
#define END_PROMPT_Y 134
#else
#define END_SCALE 4
#define END_X 96
#define END_Y 92
#define END_PROMPT_Y 142
#endif

static void end_screen(int won)
{
    int input, prev = 0xFFFF;
    clip_y0 = 0;
    clear_screen();
    draw_text_c(30, won ? "VITORIA!" : "FIM DE JOGO", COL_FG,
                END_SCALE);
    draw_cup(SCR_W >> 1, END_Y - 18);
    draw_text(END_X, END_Y, "PONTOS", COL_FG, 1);
    draw_num(END_X + 28, END_Y, score, 5, COL_FG);
    sfx_start(won ? 5 : 4);
    for (;;) {
        input = read_input();
        if ((input & IN_FIRE) && !(prev & IN_FIRE)) {
            sound_off();
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        sfx_tick();
        blink_prompt(END_PROMPT_Y, "FOGO VOLTA");
    }
}

/* ---------------- modo de jogo e partida ---------------- */
#define MC_PLAY    ((volatile unsigned char *)0x0104)
#define MC_PLAYMX  ((volatile unsigned char *)0x0105)
#define MC_HEAD    ((volatile unsigned char *)0x0106)
#define MC_RCRDPT  ((volatile unsigned int *)0x0109)
#define MC_RECORD  ((volatile unsigned char *)0x010B)
#define MC_KEY0    ((volatile unsigned char *)0x011B)
#define MC_JOB     ((volatile unsigned char *)0x0120)
#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)
#define MC_SHAPE0  ((volatile unsigned char *)0x0125)
#define MC_JOBM    ((volatile unsigned char *)0x0130)
#define MC_DSNAM   ((volatile unsigned int *)0x0163)
#define MC_DENAM   ((volatile unsigned int *)0x0165)

static void gaming_mode_init(void)
{
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    memset((void *)page, 0xFF, 256);
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    memset((void *)MC_RECORD, 0, 16);
    *MC_JOB = 0xC9;                 /* RET */
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_JOBM = 0xC9;                /* RET */
    page[0x39] = 0;
    page[0x42] = 0;
    page[0x4B] = 0;
    page[0x5E] = 0;
    *MC_DSNAM = 0x8000;
    *MC_DENAM = 0x8200;
}

int main(void)
{
    int won;
    hi_score = 0;
    rng_state = 0xACE1;
    clip_y0 = 0;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, VIDEO_PORT);
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        won = play_race();
        if (score > hi_score)
            hi_score = score;
            end_screen(won);
    }
    return 0;
}
