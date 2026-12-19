/*
 * JETPAC MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras classicas do Jetpac (Ultimate, ZX Spectrum 16 KB,
 * 1983): astronauta com mochila a jato voa por uma tela unica com
 * plataformas, monta o foguete recolhendo as pecas que caem,
 * abastece com tanques de combustivel um a um, decola para o
 * proximo planeta e enfrenta alienigenas voadores de padroes
 * variados por fase, com tiro laser horizontal. Nenhum codigo,
 * desenho ou som do original foi copiado; sprites, cenario e sons
 * sao proprios, feitos para o hardware do MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Sequencia 01 do conjunto ZX Spectrum -> MC-1000 (pedido de
 * Marcelo em 2026-12-18). Motor reaproveitado do Missile Command /
 * Space Invaders MC-1000 (desenho incremental sem piscada, leitura
 * direta da matriz pelo AY-3-8910, IRQ propria de ticks, modo de
 * jogo inicializado), com DUAS versoes de video da mesma fonte:
 *
 *  - RG6/HGR (fiel): 256x192, 2 cores (branco/preto), porta
 *    0x80 = 0x9E, VRAM em 0x8000, 1 bit/pixel. Compilar com
 *    -DVIDEO_RG6=1.
 *  - CG6 (colorida, redesenhada): 128x192, 4 cores, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho), 2 bits/
 *    pixel. Ceu azul (cor 2 de fundo), astronauta e foguete
 *    amarelos, plataformas e solo verdes, combustivel e
 *    alienigenas vermelhos/verdes/amarelos por tipo - a cor
 *    separa foguete, combustivel e inimigos. -DVIDEO_RG6=0.
 *
 * Alvo: MC-1000 de fabrica, 16 KB, sem PL48. Fita principal com
 * -subtype=gaming (TLOAD) e reserva BASIC (LOAD+RUN) de cada
 * versao. A pagina de variaveis do modo de jogo (0x0100-0x01FF) e
 * reinicializada na partida (musica/shape desligados, ganchos
 * MC_JOB/MC_JOBM = RET, placar espelhado em MC_SCOREA/B) e os
 * servicos da IRQ da ROM nao sao encadeados: a IRQ de 368 Hz e
 * propria e so conta ticks.
 *
 * Controles: O/P esquerda/direita, Q empuxo (sobe), M atira.
 * Quem comeca escolhe o modo, porque Q e eletricamente o mesmo
 * ponto do "baixo" do joystick 1 (linha Y1 da matriz): comecar
 * com M = teclado (Q sobe); comecar pelo fogo do joystick =
 * joystick (cima empurra, fogo atira). Nao misturar no meio.
 */

#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include <arch/z80.h>

#ifndef VIDEO_RG6
#define VIDEO_RG6 1
#endif

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16

#if VIDEO_RG6
#define SCR_W       256
#define VIDEO_PORT  0x9E        /* RG6, CSS=1 branco/preto */
#define COL_BG      0
#define COL_FG      1
#define COL_ACC     1
#define COL_DAN     1
#define COL_ITEM    1
#define COL_TEXT    1
#define AST_W       12
#define AST_H       16
#define AL_W        14
#define AL_H        9
#define RW          22          /* largura do foguete */
#define ITEM_W      12
#define ITEM_H      10
#define TITLE_SCALE 5
#define AST_VX_MAX  40
#define AST_ACC     8
#define AL_SPEED    22          /* base 1/16 px/passo */
#else
#define SCR_W       128
#define VIDEO_PORT  0x98        /* CG6, CSS=0 verde/amarelo/azul/vermelho */
#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3
#define COL_BG      COL_BLUE    /* ceu azul */
#define COL_FG      COL_YELLOW
#define COL_ACC     COL_GREEN
#define COL_DAN     COL_RED
#define COL_ITEM    COL_RED
#define COL_TEXT    COL_YELLOW
#define AST_W       8
#define AST_H       14
#define AL_W        10
#define AL_H        8
#define RW          14
#define ITEM_W      8
#define ITEM_H      8
#define TITLE_SCALE 3
#define AST_VX_MAX  30
#define AST_ACC     6
#define AL_SPEED    16
#endif

#define SCR_H       192
#define HUD_H       12
#define GROUND_Y    178         /* superficie do solo */
#define PLAT_Y      104         /* plataformas laterais */
#define TOPPLAT_Y   62          /* plataforma alta */
#define SEC_H       15          /* altura de cada secao do foguete */
#define FUEL_MAX    6
#define MAX_ALIENS  6
#define MAX_PART    10
#define PAD_CX      (SCR_W / 2)
#define ROCKET_X    (PAD_CX - RW / 2)

static int iabs(int v) { return v < 0 ? -v : v; }
static int clampi(int v, int lim)
{
    return v > lim ? lim : v < -lim ? -lim : v;
}

/* retangulo cheio em assembly nos dois formatos de video
 * (bloco reaproveitado do Space Invaders MC-1000 dual CG6/RG6;
 * o wrapper em C recorta antes) */
static void rect_asm(int x, int y, int w, int h, unsigned char c);
#if VIDEO_RG6
#asm
_rect_asm:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    or a
    ld a,0
    jr z,ra_pat_ok
    ld a,$FF
ra_pat_ok:
    ld (ra_pat),a
    ld a,(ix+6)
    ld (ra_h),a
    ld a,(ix+8)
    ld (ra_w),a
    ld a,(ix+10)
    ld (ra_y),a
    ld a,(ix+12)
    ld (ra_x),a
    pop ix
    ; mascara da primeira e da ultima coluna de bytes
    ld a,(ra_x)
    and 7
    ld e,a
    ld d,0
    ld hl,ra_m1tab
    add hl,de
    ld a,(hl)
    ld (ra_m1),a
    ld a,(ra_x)
    ld b,a
    ld a,(ra_w)
    add a,b
    dec a
    ld (ra_x2),a
    and 7
    ld e,a
    ld d,0
    ld hl,ra_m2tab
    add hl,de
    ld a,(hl)
    ld (ra_m2),a
    ld a,(ra_x2)
    srl a
    srl a
    srl a
    ld b,a
    ld a,(ra_x)
    srl a
    srl a
    srl a
    ld (ra_bx),a
    ld c,a
    ld a,b
    sub c
    ld (ra_n),a
    ; p = $8000 + y*32 + x/8
    ld a,(ra_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ra_bx)
    ld e,a
    ld d,0
    add hl,de
    ld (ra_p),hl
ra_row:
    ld hl,(ra_p)
    ld a,(ra_n)
    or a
    jr z,ra_single
    ld a,(ra_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(ra_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(ra_n)
    dec a
    jr z,ra_last
    ld b,a
    ld a,(ra_pat)
ra_mid:
    ld (hl),a
    inc hl
    djnz ra_mid
ra_last:
    ld a,(ra_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(ra_pat)
    and b
    or c
    ld (hl),a
    jr ra_next
ra_single:
    ld a,(ra_m1)
    ld b,a
    ld a,(ra_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(ra_pat)
    and b
    or c
    ld (hl),a
ra_next:
    ld hl,(ra_p)
    ld de,32
    add hl,de
    ld (ra_p),hl
    ld a,(ra_h)
    dec a
    ld (ra_h),a
    jr nz,ra_row
    ret
ra_m1tab: db $FF,$7F,$3F,$1F,$0F,$07,$03,$01
ra_m2tab: db $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
ra_p: dw 0
ra_x: db 0
ra_x2: db 0
ra_y: db 0
ra_w: db 0
ra_h: db 0
ra_pat: db 0
ra_m1: db 0
ra_m2: db 0
ra_bx: db 0
ra_n: db 0
#endasm
#else
#asm
_rect_asm:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor: padrao repetido nos 4 pixels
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
    ld (ra_pat),a
    ld a,(ix+6)
    ld (ra_h),a
    ld a,(ix+8)
    ld (ra_w),a
    ld a,(ix+10)
    ld (ra_y),a
    ld a,(ix+12)
    ld (ra_x),a
    pop ix
    ld a,(ra_x)
    and 3
    ld e,a
    ld d,0
    ld hl,ra_m1tab
    add hl,de
    ld a,(hl)
    ld (ra_m1),a
    ld a,(ra_x)
    ld b,a
    ld a,(ra_w)
    add a,b
    dec a
    ld (ra_x2),a
    and 3
    ld e,a
    ld d,0
    ld hl,ra_m2tab
    add hl,de
    ld a,(hl)
    ld (ra_m2),a
    ld a,(ra_x2)
    srl a
    srl a
    ld b,a
    ld a,(ra_x)
    srl a
    srl a
    ld (ra_bx),a
    ld c,a
    ld a,b
    sub c
    ld (ra_n),a
    ; p = $8000 + y*32 + x/4
    ld a,(ra_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ra_bx)
    ld e,a
    ld d,0
    add hl,de
    ld (ra_p),hl
ra_row:
    ld hl,(ra_p)
    ld a,(ra_n)
    or a
    jr z,ra_single
    ld a,(ra_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(ra_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(ra_n)
    dec a
    jr z,ra_last
    ld b,a
    ld a,(ra_pat)
ra_mid:
    ld (hl),a
    inc hl
    djnz ra_mid
ra_last:
    ld a,(ra_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(ra_pat)
    and b
    or c
    ld (hl),a
    jr ra_next
ra_single:
    ld a,(ra_m1)
    ld b,a
    ld a,(ra_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(ra_pat)
    and b
    or c
    ld (hl),a
ra_next:
    ld hl,(ra_p)
    ld de,32
    add hl,de
    ld (ra_p),hl
    ld a,(ra_h)
    dec a
    ld (ra_h),a
    jr nz,ra_row
    ret
ra_m1tab: db $FF,$3F,$0F,$03
ra_m2tab: db $C0,$F0,$FC,$FF
ra_p: dw 0
ra_x: db 0
ra_x2: db 0
ra_y: db 0
ra_w: db 0
ra_h: db 0
ra_pat: db 0
ra_m1: db 0
ra_m2: db 0
ra_bx: db 0
ra_n: db 0
#endasm
#endif

static void rect_fill(int x, int y, int w, int h, unsigned char c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCR_W) w = SCR_W - x;
    if (y + h > SCR_H) h = SCR_H - y;
    if (w <= 0 || h <= 0)
        return;
    rect_asm(x, y, w, h, c);
}

static void clear_screen(void)
{
#if VIDEO_RG6
    memset((void *)0x8000, 0x00, 6144);         /* preto */
#else
    memset((void *)0x8000, 0xAA, 6144);         /* azul (2,2,2,2) */
#endif
}

/* ---------------- fonte 3x5 original ---------------- */

struct glyph { char ch; unsigned int bits; };
static const struct glyph font[] = {
    {' ',0x0000}, {'0',0x7B6F}, {'1',0x2C97}, {'2',0x73E7}, {'3',0x72CF}, {'4',0x5BC9},
    {'5',0x79CF}, {'6',0x79EF}, {'7',0x7292}, {'8',0x7BEF}, {'9',0x7BCF}, {'A',0x2BED},
    {'B',0x6BAE}, {'C',0x3923}, {'D',0x6B6E}, {'E',0x79A7}, {'F',0x79A4}, {'G',0x396B},
    {'H',0x5BED}, {'I',0x7497}, {'J',0x126A}, {'K',0x5BAD}, {'L',0x4927}, {'M',0x5F6D},
    {'N',0x5DDD}, {'O',0x2B6A}, {'P',0x6BA4}, {'Q',0x2B73}, {'R',0x6BAD}, {'S',0x388E},
    {'T',0x7492}, {'U',0x5B6F}, {'V',0x5B6A}, {'W',0x5BFD}, {'X',0x5AAD}, {'Y',0x5A92},
    {'Z',0x72A7}, {'+',0x05D0}, {'-',0x01C0}, {'.',0x0002}, {'!',0x2482}, {':',0x0410},
    {'/',0x12A4},
    {0,0}
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r, col, start;
    const struct glyph *g;
    for (; *s; s++) {
        g = font;
        while (g->ch && g->ch != *s) g++;
        for (r = 0; r < 5; r++) {
            int row = (g->bits >> (12 - r * 3)) & 7;
            col = 0;
            while (col < 3) {
                if (row & (4 >> col)) {
                    start = col;
                    while (col < 3 && (row & (4 >> col)))
                        col++;
                    rect_fill(x + start * scale, y + r * scale,
                              (col - start) * scale, scale, c);
                } else {
                    col++;
                }
            }
        }
        x += 4 * scale;
    }
}

static int text_w(const char *s, int scale)
{
    return (int)strlen(s) * 4 * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text((SCR_W - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, int value, int digits,
                     unsigned char c)
{
    char buf[8];
    int i;
    unsigned int v = value < 0 ? 0 : (unsigned int)value;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + v % 10);
        v /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: empuxo, explosoes e
 * decolagem. Mixer 0x5C: IOA saida (bit6=1), IOB entrada
 * (bit7=0), tons A/B ligados, tom C desligado, ruido so no C.
 * A varredura da matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind;    /* 1 laser 2 explosao 3 pegar 4 entregar
                           5 morte 6 vida extra 7 decolagem */

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2), (unsigned char)(period & 0xFF));
    ay_write((unsigned char)(chan * 2 + 1),
             (unsigned char)((period >> 8) & 0x0F));
    ay_write((unsigned char)(8 + chan), (unsigned char)vol);
}

static void ay_noise(int period, int vol)
{
    ay_write(6, (unsigned char)(period & 0x1F));
    ay_write(10, (unsigned char)vol);
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    ay_tone(2, 0, 0);
    sound_off();
}

static const unsigned char sfx_len[8] = { 0,7,16,8,14,36,48,60 };
static const int sfx_base[8] = { 0,720,228,78,95,716,0,120 };
static const signed char sfx_slope[8] = { 0,-90,12,14,0,-16,0,3 };
static const unsigned char sfx_vol[8] = { 0,10,8,9,10,12,11,9 };

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = sfx_len[kind];
}

/* noise_vol: 0 silencio, ~6 empuxo, ~12 explosao/decolagem */
static void sfx_tick(int dt, int noise_vol)
{
    if (sfx_frames > 0) {
        sfx_frames -= dt;
        if (sfx_frames <= 0) {
            ay_tone(0, 0, 0);
        } else if (sfx_kind == 6) {
            static const int notes[6] = { 255, 191, 152, 127, 95, 76 };
            ay_tone(0, notes[(48 - sfx_frames) / 8], 11);
        } else if (sfx_kind == 4) {
            ay_tone(0, sfx_frames > 7 ? 152 : 95, 10);
        } else {
            ay_tone(0, sfx_base[sfx_kind] +
                    sfx_slope[sfx_kind] * sfx_frames,
                    sfx_vol[sfx_kind]);
        }
    }
    ay_noise(7, noise_vol);
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-cima=02 Q/joy-baixo=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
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
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick cima ou I */
    if (y1 & 0x04) {                      /* Q = baixo do joystick */
        if (!control_joystick_mode)
            input |= MOVE_UP;             /* no teclado, Q empurra */
    }
    if (y1 & 0x08) input |= MOVE_LEFT;    /* joystick esq ou Y */
    if (y1 & 0x10) input |= MOVE_RIGHT;   /* joystick dir ou 1 */
    input_fire_joy = (y1 & 0x20) != 0;    /* fogo ou 9 */
    if (input_fire_joy) input |= MOVE_FIRE;
    {
        static const unsigned char keys[4][3] = {
            {0x7F, 0x02, MOVE_LEFT},   /* O */
            {0xFE, 0x04, MOVE_RIGHT},  /* P */
            {0xDF, 0x02, MOVE_FIRE},   /* M */
            {0xEF, 0x08, MOVE_FIRE}    /* espaco */
        };
        int i;
        input_fire_key = 0;
        for (i = 0; i < 4; i++)
            if (scan_line(keys[i][0]) & keys[i][1]) {
                input |= keys[i][2];
                if (keys[i][2] == MOVE_FIRE)
                    input_fire_key = 1;
            }
    }
    if (input_fire_key) input |= MOVE_FIRE;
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

static void frame_wait(void)
{
    unsigned int guard = 0;
    next_frame += 12;                   /* ~30 fps */
    if ((int)(ticks - next_frame) > 12)
        next_frame = ticks;
    while ((int)(ticks - next_frame) < 0) {
        if (++guard > 20000U) {
            next_frame = ticks;
            break;
        }
    }
}

/* ---------------- estado do jogo ----------------
 * Posicoes em ponto fixo de 4 bits (1/16 de pixel por passo de
 * ~1/30 s). game_state: 0 titulo, 1 jogando, 2 decolando,
 * 3 pousando, 4 morrendo, 5 fim de jogo. */

int score, hi_score;
int lives, phase, rocket_parts, fuel, carrying;
int ast_x, ast_y;               /* pixel do astronauta (smoke) */
int aliens_alive, kills, shots_fired, game_state;
int dbg_alien_x, dbg_alien_y;   /* 1o alienigena ativo (smoke) */
int item_state;                 /* item principal (smoke) */
int dbg_item_x, dbg_item_y;     /* posicao do item (smoke) */
int ast_fx, ast_fy;             /* astronauta, ponto fixo (smoke) */
static int avx, avy;
int invuln;
static int facing, grounded, thrusting;
static int fire_cool, beam_t, beam_y, beam_x0, beam_x1;
static int hud_dirty, frame_no, spawn_timer, item_timer, gem_timer;
static int board_timer, state_timer, rocket_dy, rocket_vy;
static int next_extra;
static unsigned int rng_state;
static int need_static, need_rocket, need_stars;

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)((score / 10) & 0xFF);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)((hi_score / 10) & 0xFF);
}

static void add_score(int points)
{
    score += points;
    if (score > 30000)
        score = 30000;                  /* teto do int de 16 bits */
    hud_dirty = 1;
    mirror_score();
    if (score >= next_extra) {
        next_extra += 5000;
        lives++;
        sfx_start(6);
    }
}

/* plataformas: duas laterais e uma alta a esquerda do centro
 * (o foguete decola pelo centro, sem plataforma sobre ele) */
static const int plat_x[3] = { 6, SCR_W - 6 - SCR_W / 4, SCR_W / 8 };
static const int plat_y[3] = { PLAT_Y, PLAT_Y, TOPPLAT_Y };
static const int plat_w[3] = { SCR_W / 4, SCR_W / 4, SCR_W / 4 };

static int overlap(int ax0, int ay0, int aw, int ah,
                   int bx0, int by0, int bw, int bh)
{
    if (ax0 + aw <= bx0) return 0;
    if (bx0 + bw <= ax0) return 0;
    if (ay0 + ah <= by0) return 0;
    if (by0 + bh <= ay0) return 0;
    return 1;
}

/* superficie (solo/plataforma) cruzada pelos pes entre prev e now */
static int surface_crossed(int cx, int prev_feet, int now_feet)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (cx >= plat_x[i] && cx < plat_x[i] + plat_w[i]) {
            if (prev_feet <= plat_y[i] && now_feet >= plat_y[i])
                return plat_y[i];
        }
    }
    if (prev_feet <= GROUND_Y && now_feet >= GROUND_Y)
        return GROUND_Y;
    return -1;
}

static int on_surface(int cx, int feet)
{
    return surface_crossed(cx, feet, feet) == feet;
}

/* ---------------- desenho: cenario estatico ---------------- */

/* desenhos por tabela de retangulos (economiza ROM): cada entrada
 * {dx,dy,w,h,cor} numa grade de referencia, escalada para o
 * tamanho da versao de video. cor: 0 FG, 1 ACC, 2 DAN, 3 BG,
 * 4 faixa do foguete (muda com a fase), 5/6 luz piscante. */
struct rdef { signed char dx, dy, w, h, c; };
static unsigned char colmap[7] = { COL_FG, COL_ACC, COL_DAN, COL_BG, 0, 0, 0 };

static void draw_rdefs(int x, int y, const struct rdef *d, int n,
                       int gw, int gh, int tw, int th, int mirror)
{
    int i, dx, w;
    unsigned char c;
    for (i = 0; i < n; i++, d++) {
        dx = d->dx;
        w = d->w;
        if (mirror)
            dx = gw - dx - w;
        c = colmap[d->c];
        {
            int sw = w * tw / gw, sh = d->h * th / gh;
            rect_fill(x + dx * tw / gw, y + d->dy * th / gh,
                      sw > 0 ? sw : 1, sh > 0 ? sh : 1, c);
        }
    }
}

static void draw_stars(void)
{
    int i, x, y;
    for (i = 0; i < 42; i++) {
        x = (i * 53 + 17) & (SCR_W - 1);
        y = HUD_H + 3 + ((i * 37 + 11) & 127);
        rect_fill(x, y, 1, 1, (i & 1) ? COL_FG : COL_ACC);
    }
}

static const struct rdef plat_defs[4] = {
    {0,0,64,4,1},{0,0,64,1,0},{3,4,2,5,1},{59,4,2,5,1}
};
static void draw_platforms(void)
{
    int i;
    for (i = 0; i < 3; i++)
        draw_rdefs(plat_x[i], plat_y[i], plat_defs, 4,
                   64, 9, plat_w[i], 9, 0);
}

static void draw_ground(void)
{
    rect_fill(0, GROUND_Y, SCR_W, SCR_H - GROUND_Y,
              VIDEO_RG6 ? COL_BG : COL_ACC);
    rect_fill(0, GROUND_Y, SCR_W, 2, COL_FG);
    /* base de lancamento */
    rect_fill(PAD_CX - RW / 2 - 5, GROUND_Y - 3, RW + 10, 3, COL_FG);
}


/* secao do foguete: 0 base (aletas), 1 meio (janela), 2 nariz.
 * dy desloca o foguete inteiro (decolagem/pouso). A cor da faixa
 * muda com a fase (planeta novo, foguete novo). */
static const struct rdef sec_defs[3][5] = {
    {{3,0,16,15,0},{3,2,16,2,4},{3,12,16,2,4},
     {0,5,3,10,2},{19,5,3,10,2}},
    {{3,0,16,15,0},{3,2,16,2,4},{3,12,16,2,4},
     {9,5,4,4,3},{10,6,2,2,1}},
    {{10,0,2,3,2},{5,3,12,3,0},{4,6,14,3,0},
     {3,9,16,6,0},{3,12,16,2,4}}
};
static const unsigned char sec_n[3] = { 5, 5, 5 };

static void draw_section(int sec, int dy)
{
    int y = GROUND_Y - 3 - (sec + 1) * SEC_H + dy;
    draw_rdefs(ROCKET_X, y, sec_defs[sec], sec_n[sec],
               22, 15, RW, SEC_H, 0);
}

static void draw_rocket(int sections, int dy)
{
    int s;
    for (s = 0; s < sections; s++)
        draw_section(s, dy);
    /* medidor de combustivel ao lado da base */
    {
        int gx = PAD_CX + RW / 2 + 7, gy = GROUND_Y - 3 - 45;
        int fh = fuel * 43 / FUEL_MAX;
        rect_fill(gx, gy, 5, 45, COL_BG);
        rect_fill(gx, gy + 44, 5, 1, COL_FG);
        if (fh > 0)
            rect_fill(gx + 1, gy + 44 - fh, 3, fh, COL_DAN);
    }
}

static int rocket_top(void)
{
    return GROUND_Y - 3 - rocket_parts * SEC_H;
}

static void draw_hud(void)
{
    int i;
    rect_fill(0, 0, SCR_W, HUD_H, COL_BG);
    draw_text(2, 3, "PONTOS", COL_TEXT, 1);
    draw_num(28, 3, score, 6, COL_FG);
    draw_num(SCR_W / 2 - 4, 3, phase, 2, COL_FG);
    for (i = 0; i < lives && i < 5; i++)
        rect_fill(SCR_W - 12 + i * 3, 3, 2, 5, COL_DAN);
    rect_fill(0, HUD_H - 1, SCR_W, 1, COL_ACC);
    hud_dirty = 0;
}

/* apaga uma caixa com o fundo e marca o que precisa redesenhar */
static void erase_box(int x, int y, int w, int h)
{
    int i;
    if (y < HUD_H) {                    /* nao apaga o HUD */
        h -= HUD_H - y;
        y = HUD_H;
        if (h <= 0)
            return;
    }
    rect_fill(x, y, w, h, COL_BG);
    if (y + h > GROUND_Y - 4)
        need_static = 1;
    for (i = 0; i < 3; i++) {
        if (overlap(x, y, w, h, plat_x[i] - 1, plat_y[i] - 1,
                    plat_w[i] + 2, 11))
            need_static = 1;
    }
    if (overlap(x, y, w, h, ROCKET_X - 2, rocket_top() - 2,
                RW + 16, GROUND_Y - rocket_top() + 4))
        need_rocket = 1;
}

/* ---------------- desenho: astronauta ----------------
 * Desenho proprio. '#' traje, 'o' mochila, 'x' visor.
 * Virado para a direita; espelha para a esquerda. */


static const struct rdef ast_upper[7] = {
    {2,4,2,4,1},{3,4,4,6,0},{4,0,4,4,0},{3,1,6,3,0},
    {6,2,3,1,2},{5,5,5,1,0},{4,10,3,2,0}
};
static const struct rdef ast_legs_fly[2] = {
    {4,12,2,3,0},{2,15,4,1,0}
};

static void draw_astronaut(void)
{
    int mirror = facing < 0;
    if (invuln > 0 && (frame_no & 2))
        return;                             /* piscando */
    draw_rdefs(ast_x, ast_y, ast_upper, 7, 12, 16, AST_W, AST_H,
               mirror);
    draw_rdefs(ast_x, ast_y, ast_legs_fly, 2, 12, 16,
               AST_W, AST_H, mirror);
    if (thrusting) {                        /* chama do jato */
        int fx = ast_x + AST_W / 2 - 2, fy = ast_y + AST_H;
        int fl = 3 + (frame_no & 3);
        rect_fill(fx, fy, 4, fl, COL_DAN);
        rect_fill(fx + 1, fy, 2, fl + 2, COL_FG);
    }
}

/* ---------------- desenho: itens ----------------
 * kind: 0/1/2 peca do foguete, 3 tanque de combustivel, 4 gema */
static const struct rdef item_defs[5][4] = {
    {{2,0,8,10,0},{0,5,2,5,2},{10,5,2,5,2},{2,8,8,2,1}},
    {{1,0,10,10,0},{1,1,10,2,1},{4,5,4,3,3},{0,0,0,0,0}},
    {{5,0,2,2,2},{3,2,6,3,0},{1,5,10,5,0},{1,8,10,2,1}},
    {{2,2,8,8,2},{2,5,8,2,0},{4,0,4,2,0},{3,3,1,1,3}},
    {{4,1,4,2,0},{1,3,10,2,1},{4,5,4,2,0},{5,7,2,3,1}}
};
static const unsigned char item_n[5] = { 4, 3, 4, 4, 4 };

static void draw_item(int x, int y, int kind)
{
    draw_rdefs(x, y, item_defs[kind], item_n[kind],
               12, 10, ITEM_W, ITEM_H, 0);
}

/* ---------------- desenho: alienigenas ----------------
 * Um desenho proprio por padrao de voo (tipo 0..7). */
static const struct rdef alien_defs[8][5] = {
    {{5,1,4,2,2},{2,3,10,3,2},{5,6,4,2,2},
     {6,4,2,1,3},{-3,3,1,1,0}},                        /* meteoro */
    {{4,0,6,3,1},{0,3,14,3,0},{2,6,10,2,1},
     {2,4,1,1,5},{11,4,1,1,6}},                        /* disco */
    {{2,0,10,7,1},{0,2,14,4,1},{4,3,1,1,3},
     {9,3,1,1,3},{2,7,10,2,2}},                        /* bolha viva */
    {{0,3,14,3,2},{6,0,3,9,2},{5,2,4,4,0},
     {7,4,1,1,3},{0,0,0,0,0}},                         /* cacador */
    {{2,0,10,2,0},{2,7,10,2,0},{0,2,2,5,0},
     {12,2,2,5,0},{7,4,1,1,2}},                        /* bolha */
    {{0,2,10,4,2},{10,3,4,2,0},{2,0,3,3,1},
     {2,6,3,3,1},{0,0,0,0,0}},                         /* jato */
    {{4,0,6,9,2},{1,2,12,5,2},{5,2,4,4,1},
     {7,4,1,1,3},{0,0,0,0,0}},                         /* orbe */
    {{0,1,3,2,0},{0,6,3,2,0},{3,2,8,4,2},
     {11,3,3,2,0},{0,0,0,0,0}}                         /* dardo */
};
static const unsigned char alien_n[8] = { 5, 5, 5, 4, 5, 4, 4, 4 };

static void draw_alien(int x, int y, int type, int dir)
{
    draw_rdefs(x, y, alien_defs[type], alien_n[type],
               14, 9, AL_W, AL_H, dir < 0);
}

/* ---------------- entidades ---------------- */

struct alien {
    char active, type, dir, drawn;
    int x, y, vx, vy, base_y, t, px, py;
};
struct item {
    char active, kind, state, drawn;   /* 1 cai 2 repousa 4 entrega */
    int x, y, vy, t, px, py;
};
struct particle {
    char active, drawn;
    int x, y, vx, vy, t, px, py;
};

static struct alien aliens[MAX_ALIENS];
static struct item main_item, gem_item;
static struct particle parts[MAX_PART];
static int prev_ast_x, prev_ast_y, ast_drawn, beam_drawn;
static int noise_t;

static const signed char sine16[16] = {
    0, 4, 7, 9, 10, 9, 7, 4, 0, -4, -7, -9, -10, -9, -7, -4
};

static void spawn_particles(int cx, int cy, int n)
{
    int i;
    for (i = 0; i < MAX_PART && n > 0; i++) {
        if (!parts[i].active) {
            parts[i].active = 1;
            parts[i].drawn = 0;
            parts[i].x = cx << 4;
            parts[i].y = cy << 4;
            parts[i].vx = (int)(rnd() & 63) - 32;
            parts[i].vy = (int)(rnd() & 63) - 40;
            parts[i].t = 16 + (int)(rnd() & 15);
            n--;
        }
    }
    noise_t = 14;
}

static void update_particles(void)
{
    int i;
    for (i = 0; i < MAX_PART; i++) {
        if (!parts[i].active)
            continue;
        parts[i].x += parts[i].vx;
        parts[i].y += parts[i].vy;
        parts[i].vy += 2;
        if (--parts[i].t <= 0)
            parts[i].active = 0;
    }
}

/* ---------------- itens: pecas, combustivel, gema ---------------- */

static void spawn_main_item(void)
{
    int kind, x, tries = 0;
    if (rocket_parts < 3)
        kind = rocket_parts;
    else if (fuel < FUEL_MAX)
        kind = 3;
    else
        return;
    do {
        x = 8 + (int)(rnd() & (SCR_W / 2 - 1)) +
            ((rnd() & 1) ? SCR_W / 2 - 16 : 0);
        tries++;
    } while (tries < 12 && x + ITEM_W > ROCKET_X - 6 &&
             x < ROCKET_X + RW + 6);
    main_item.active = 1;
    main_item.kind = (char)kind;
    main_item.state = 1;
    main_item.drawn = 0;
    main_item.x = x;
    main_item.y = (HUD_H + 2) << 4;
    main_item.vy = 11;                  /* cai devagar */
    main_item.t = 0;
}

static void spawn_gem(void)
{
    gem_item.active = 1;
    gem_item.kind = 4;
    gem_item.state = 1;
    gem_item.drawn = 0;
    gem_item.x = 8 + (int)(rnd() & (SCR_W / 2 - 1)) +
            ((rnd() & 1) ? SCR_W / 2 - 16 : 0);
    gem_item.y = (HUD_H + 2) << 4;
    gem_item.vy = 11;
    gem_item.t = 0;
}

static void complete_delivery(void)
{
    if (main_item.kind < 3) {
        rocket_parts++;
        add_score(100);
    } else {
        fuel++;
        add_score(100);
        if (fuel >= FUEL_MAX)
            board_timer = 45;           /* respiro antes de embarcar */
    }
    main_item.active = 0;
    item_timer = 45;
    need_rocket = 1;
    sfx_start(4);
}

static void update_item(struct item *it)
{
    int prev_bottom, now_bottom, surf, cx;
    if (!it->active)
        return;
    it->t++;
    if (it->state == 1) {               /* caindo */
        prev_bottom = (it->y >> 4) + ITEM_H;
        it->y += it->vy;
        now_bottom = (it->y >> 4) + ITEM_H;
        cx = it->x + ITEM_W / 2;
        surf = surface_crossed(cx, prev_bottom, now_bottom);
        if (surf >= 0) {
            it->y = (surf - ITEM_H) << 4;
            it->state = 2;
            it->t = 0;
        }
    } else if (it->state == 4) {        /* caindo no foguete */
        int target = (it->kind < 3) ? rocket_top() : rocket_top() + 6;
        it->vy += 4;
        it->y += it->vy;
        if ((it->y >> 4) + ITEM_H >= target)
            complete_delivery();
    } else if (it->state == 2 && it->kind == 4 && it->t > 600) {
        it->active = 0;                 /* gema some */
        gem_timer = 700 + (int)(rnd() & 255);
    }
}

/* ---------------- alienigenas ---------------- */

static int alien_target(void)
{
    int n = 3 + (phase - 1) / 2;
    return n > MAX_ALIENS ? MAX_ALIENS : n;
}

static const signed char alien_spd[8] = { 0,0,0,-6,-6,14,0,14 };

static void spawn_alien(void)
{
    int i, type, dir, speed;
    for (i = 0; i < MAX_ALIENS; i++) {
        struct alien *a = &aliens[i];
        if (a->active)
            continue;
        type = (phase - 1) % 8;
        if (phase > 1 && (rnd() & 3) == 0)
            type = (phase - 2) % 8;     /* mistura o tipo anterior */
        dir = (rnd() & 1) ? 1 : -1;
        speed = AL_SPEED + phase * 2 + alien_spd[type];
        if (speed > AL_SPEED + 36) speed = AL_SPEED + 36;
        a->active = 1;
        a->type = (char)type;
        a->dir = (char)dir;
        a->drawn = 0;
        a->t = (int)(rnd() & 63);
        a->x = (dir > 0 ? -AL_W : SCR_W) << 4;
        a->base_y = 26 + (int)(rnd() & 63) + (int)(rnd() & 31);
        a->y = a->base_y << 4;
        a->vx = dir * speed;
        a->vy = (type == 0 || type == 7 || type == 4) ?
                ((rnd() & 1) ? 12 : -12) : 0;
        aliens_alive++;
        return;
    }
}

static void update_alien(struct alien *a)
{
    int px, py;
    if (!a->active)
        return;
    a->t++;
    if (a->type == 1 || a->type == 6) { /* senoide */
        int amp = sine16[(a->t >> (a->type == 1 ? 2 : 1)) & 15];
        if (a->type == 6)
            amp = amp * 3 / 2;
        a->x += a->vx;
        a->y = (a->base_y + amp) << 4;
    } else {
        if (a->type == 2)               /* bolha viva */
            a->vy = ((a->t >> 4) & 1) ? 13 : -13;
        else if (a->type == 3) {        /* cacador persegue */
            a->vx = clampi(a->vx + (ast_x + AST_W / 2 >
                    (a->x >> 4) + AL_W / 2 ? 1 : -1), 20);
            a->vy = clampi(a->vy + (ast_y + AST_H / 2 >
                    (a->y >> 4) + AL_H / 2 ? 1 : -1), 13);
        } else if (a->type == 5)        /* jato alinha na altura */
            a->vy = (a->y >> 4) < ast_y ? 5 :
                    (a->y >> 4) > ast_y ? -5 : 0;
        a->x += a->vx;
        a->y += a->vy;
        if (a->type == 3 || a->type == 7) { /* rebate nas bordas */
            if (a->x < 0) { a->x = 0; a->vx = -a->vx; }
            if (a->x > (SCR_W - AL_W) << 4) {
                a->x = (SCR_W - AL_W) << 4;
                a->vx = -a->vx;
            }
        }
    }
    py = a->y >> 4;
    if (py < HUD_H + 2) {
        a->y = (HUD_H + 2) << 4;
        if (a->vy < 0) a->vy = -a->vy;
        a->base_y = HUD_H + 14;
    }
    if (py > GROUND_Y - AL_H - 2) {
        a->y = (GROUND_Y - AL_H - 2) << 4;
        if (a->vy > 0) a->vy = -a->vy;
        a->base_y = GROUND_Y - AL_H - 14;
    }
    px = a->x >> 4;
    if (a->type != 3 && a->type != 7) { /* atravessa e volta */
        if (px > SCR_W)
            a->x = (-AL_W) << 4;
        else if (px < -AL_W)
            a->x = SCR_W << 4;
    }
    a->dir = a->vx >= 0 ? 1 : -1;
}

static void kill_alien(struct alien *a)
{
    a->active = 0;
    aliens_alive--;
    kills++;
    add_score(25);
    spawn_particles((a->x >> 4) + AL_W / 2, (a->y >> 4) + AL_H / 2, 8);
    sfx_start(2);
}

/* ---------------- astronauta e laser ---------------- */

static void fire_laser(void)
{
    int i;
    if (fire_cool > 0)
        return;
    fire_cool = 8;
    shots_fired++;
    beam_t = 3;
    beam_y = ast_y + 5;
    if (facing > 0) {
        beam_x0 = ast_x + AST_W;
        beam_x1 = SCR_W - 1;
    } else {
        beam_x0 = 0;
        beam_x1 = ast_x - 1;
    }
    sfx_start(1);
    for (i = 0; i < MAX_ALIENS; i++) {
        struct alien *a = &aliens[i];
        if (!a->active)
            continue;
        if ((a->y >> 4) - 2 <= beam_y &&
            beam_y <= (a->y >> 4) + AL_H + 2 &&
            (a->x >> 4) + AL_W > beam_x0 && (a->x >> 4) < beam_x1)
            kill_alien(a);
    }
}

static void place_astronaut(void)
{
    ast_fx = (PAD_CX - RW / 2 - AST_W - 14) << 4;
    ast_fy = (GROUND_Y - AST_H) << 4;
    avx = 0;
    avy = 0;
    facing = 1;
    grounded = 1;
    thrusting = 0;
    ast_x = ast_fx >> 4;
    ast_y = ast_fy >> 4;
}

static void update_astronaut(int input)
{
    int prev_feet, prev_top, surf, cx, i;
    thrusting = (input & MOVE_UP) != 0;
    if (input & MOVE_LEFT)
        facing = -1;
    if (input & MOVE_RIGHT)
        facing = 1;
    if (grounded && !thrusting) {
        avy = 0;
        if (input & MOVE_LEFT)
            avx = -(AST_VX_MAX * 3 / 5);
        else if (input & MOVE_RIGHT)
            avx = AST_VX_MAX * 3 / 5;
        else
            avx = 0;
    } else {
        grounded = 0;
        if (input & MOVE_LEFT)
            avx -= AST_ACC;
        if (input & MOVE_RIGHT)
            avx += AST_ACC;
        if (!(input & (MOVE_LEFT | MOVE_RIGHT))) {
            if (avx > 2) avx -= 2;
            else if (avx < -2) avx += 2;
            else avx = 0;
        }
        avx = clampi(avx, AST_VX_MAX);
        avy = clampi(avy + (thrusting ? -8 : 3), 44);
        if (avy > 40) avy = 40;
    }
    prev_feet = (ast_fy >> 4) + AST_H;
    prev_top = ast_fy >> 4;
    ast_fx += avx;
    ast_fy += avy;
    if (ast_fx < 0) { ast_fx = 0; avx = 0; }
    if (ast_fx > (SCR_W - AST_W) << 4) {
        ast_fx = (SCR_W - AST_W) << 4;
        avx = 0;
    }
    if (ast_fy < (HUD_H + 1) << 4) {
        ast_fy = (HUD_H + 1) << 4;
        if (avy < 0) avy = 0;
    }
    ast_x = ast_fx >> 4;
    ast_y = ast_fy >> 4;
    cx = ast_x + AST_W / 2;
    if (avy < 0) {                      /* bate a cabeca na plataforma */
        for (i = 0; i < 3; i++) {
            if (overlap(ast_x, ast_y, AST_W, AST_H,
                        plat_x[i], plat_y[i], plat_w[i], 4) &&
                prev_top >= plat_y[i] + 4) {
                ast_fy = (plat_y[i] + 4) << 4;
                avy = 0;
                ast_y = ast_fy >> 4;
            }
        }
    }
    if (avy >= 0 && !grounded) {        /* pouso */
        surf = surface_crossed(cx, prev_feet, ast_y + AST_H);
        if (surf >= 0) {
            ast_fy = (surf - AST_H) << 4;
            avy = 0;
            grounded = 1;
            ast_y = ast_fy >> 4;
        }
    }
    if (grounded && !on_surface(cx, ast_y + AST_H))
        grounded = 0;                   /* saiu da borda */
    if (input & MOVE_FIRE)
        fire_laser();
}

/* ---------------- transicoes de estado ---------------- */

static void clear_aliens(void)
{
    memset(aliens, 0, sizeof(aliens));
    aliens_alive = 0;
}


static void reset_entities(void)
{
    clear_aliens();
    memset(parts, 0, sizeof(parts));
    main_item.active = 0;
    main_item.drawn = 0;
    gem_item.active = 0;
    gem_item.drawn = 0;
    carrying = -1;
    beam_t = 0;
    beam_drawn = 0;
    ast_drawn = 0;
    need_static = 1;
    need_rocket = 1;
    need_stars = 1;
    hud_dirty = 1;
}

static void start_death(void)
{
    game_state = 4;
    state_timer = 55;
    spawn_particles(ast_x + AST_W / 2, ast_y + AST_H / 2, 16);
    sfx_start(5);
    carrying = -1;
    main_item.active = 0;
    item_timer = 80;
    beam_t = 0;
}

static void start_launch(void)
{
    game_state = 2;
    state_timer = 0;
    rocket_dy = 0;
    clear_aliens();
    beam_t = 0;
    add_score(200 + 50 * (phase - 1));
    sfx_start(7);
    noise_t = 90;
}

static void start_landing(void)
{
    phase++;
    game_state = 3;
    state_timer = 0;
    fuel = 0;
    carrying = -1;
    main_item.active = 0;
    gem_item.active = 0;
    rocket_dy = -(GROUND_Y - HUD_H);
    clear_aliens();
    hud_dirty = 1;
    need_static = 1;
    need_rocket = 1;
    need_stars = 1;
}

static void touchdown(void)
{
    rocket_dy = 0;
    rocket_parts = 0;                   /* montar de novo no planeta */
    fuel = 0;
    place_astronaut();
    invuln = 70;
    item_timer = 50;
    gem_timer = 600;
    spawn_timer = 90;
    game_state = 1;
    need_static = need_rocket = need_stars = hud_dirty = 1;
}


static int try_pickup(struct item *it)
{
    if (it->active && it->state != 4 &&
        overlap(ast_x, ast_y, AST_W, AST_H, it->x, it->y >> 4,
                ITEM_W, ITEM_H)) {
        it->active = 0;
        sfx_start(3);
        return 1;
    }
    return 0;
}

/* um passo de jogo (~1/30 s) */
static void update_step(int input)
{
    int i;
    {
        static int *timers[6] = { &fire_cool, &beam_t, &invuln,
            &board_timer, &noise_t, &fire_cool };
        for (i = 0; i < 6; i++)
            if (*timers[i] > 0)
                (*timers[i])--;
    }
    update_particles();

    if (game_state == 2 || game_state == 3) {
        int speed = game_state == 3 ? 2 : 1 + state_timer / 16;
        state_timer++;
        if (speed > 6) speed = 6;
        rocket_dy += game_state == 3 ? speed : -speed;
        if ((state_timer & 1) == 0)
            spawn_particles(PAD_CX, GROUND_Y - 3 + rocket_dy,
                            game_state == 3 ? 1 : 2);
        need_rocket = 1;
        if (game_state == 2 && rocket_top() + rocket_dy < HUD_H - 10)
            start_landing();
        else if (game_state == 3 && rocket_dy >= 0)
            touchdown();
        return;
    }
    if (game_state == 4) {              /* morrendo */
        if (--state_timer <= 0) {
            lives--;
            hud_dirty = 1;
            if (lives <= 0) {
                game_state = 5;
            } else {
                place_astronaut();
                invuln = 100;
                clear_aliens();
                spawn_timer = 80;
                game_state = 1;
                need_static = need_rocket = need_stars = 1;
            }
        }
        return;
    }
    if (game_state != 1)
        return;

    update_astronaut(input);

    /* itens */
    if (!main_item.active && carrying < 0) {
        if (--item_timer <= 0) {
            spawn_main_item();
            item_timer = 45;
        }
    }
    if (!gem_item.active) {
        if (--gem_timer <= 0)
            spawn_gem();
    }
    update_item(&main_item);
    update_item(&gem_item);
    item_state = main_item.active ? main_item.state : 0;
    dbg_item_x = main_item.active ? main_item.x : -1;
    dbg_item_y = main_item.active ? main_item.y >> 4 : -1;

    /* pegar item */
    if (carrying < 0 && try_pickup(&main_item)) {
        carrying = main_item.kind;
        item_state = 0;
    }
    if (try_pickup(&gem_item)) {
        gem_timer = 700 + (int)(rnd() & 255);
        add_score(250);
    }

    /* entregar no foguete: sobrevoar a base solta a carga */
    if (carrying >= 0) {
        int cx = ast_x + AST_W / 2;
        if (cx >= ROCKET_X - 3 && cx <= ROCKET_X + RW + 3) {
            main_item.active = 1;
            main_item.kind = (char)carrying;
            main_item.state = 4;
            main_item.drawn = 0;
            main_item.x = cx - ITEM_W / 2;
            main_item.y = (ast_y - ITEM_H - 2) << 4;
            main_item.vy = 0;
            carrying = -1;
            item_state = 4;
        }
    }

    /* embarcar com o tanque cheio */
    if (rocket_parts >= 3 && fuel >= FUEL_MAX && board_timer <= 0 &&
        overlap(ast_x, ast_y, AST_W, AST_H, ROCKET_X, rocket_top(),
                RW, GROUND_Y - rocket_top())) {
        start_launch();
        return;
    }

    /* alienigenas */
    if (aliens_alive < alien_target()) {
        if (--spawn_timer <= 0) {
            spawn_alien();
            spawn_timer = 45;
        }
    }
    dbg_alien_x = -1;
    dbg_alien_y = -1;
    for (i = 0; i < MAX_ALIENS; i++) {
        struct alien *a = &aliens[i];
        update_alien(a);
        if (!a->active)
            continue;
        if (dbg_alien_x < 0) {
            dbg_alien_x = a->x >> 4;
            dbg_alien_y = a->y >> 4;
        }
        /* contato com alienigena mata */
        if (invuln <= 0 &&
            overlap(ast_x + 2, ast_y + 2, AST_W - 4, AST_H - 4,
                    (a->x >> 4) + 2, (a->y >> 4) + 2,
                    AL_W - 4, AL_H - 4)) {
            start_death();
            break;
        }
    }
}

/* ---------------- renderizacao incremental ---------------- */


/* apaga as caixas antigas de uma lista de entidades com campos
 * drawn/px/py nos deslocamentos dados */
static void erase_list(char *base, int count, int stride,
                       int o_drawn, int o_px, int dx, int dy,
                       int w, int h)
{
    int i;
    char *p = base;
    for (i = 0; i < count; i++, p += stride) {
        if (p[o_drawn]) {
            erase_box(*(int *)(p + o_px) + dx,
                      *(int *)(p + o_px + 2) + dy, w, h);
            p[o_drawn] = 0;
        }
    }
}


static void draw_alien_ent(char *p)
{
    struct alien *a = (struct alien *)p;
    draw_alien(a->px, a->py, a->type, a->dir);
}
static void draw_item_ent(char *p)
{
    struct item *it = (struct item *)p;
    draw_item(it->px, it->py, it->kind);
}
static void draw_part_ent(char *p)
{
    struct particle *pt = (struct particle *)p;
    rect_fill(pt->px, pt->py, 2, 2, (pt->t & 1) ? COL_DAN : COL_FG);
}

/* desenha entidades ativas: px/py a partir de x/y (x fixo ou
 * pixel, conforme fixed_x), marca drawn e chama o desenho */
static void draw_list(char *base, int count, int stride,
                      int o_active, int o_drawn, int o_x, int o_px,
                      int fixed_x, void (*draw)(char *))
{
    int i;
    char *p = base;
    for (i = 0; i < count; i++, p += stride) {
        if (!p[o_active])
            continue;
        *(int *)(p + o_px) = fixed_x ? *(int *)(p + o_x) >> 4
                                     : *(int *)(p + o_x);
        *(int *)(p + o_px + 2) = *(int *)(p + o_x + 2) >> 4;
        draw(p);
        p[o_drawn] = 1;
    }
}

static void render(void)
{
    int i;
    colmap[4] = VIDEO_RG6 ? COL_BG : (phase & 1) ? COL_DAN : COL_ACC;
    colmap[5] = (frame_no & 4) ? COL_DAN : COL_BG;
    colmap[6] = (frame_no & 4) ? COL_BG : COL_DAN;
    /* apaga o que se moveu (caixas antigas) */
    if (beam_drawn) {
        erase_box(beam_x0, beam_y - 1, beam_x1 - beam_x0 + 1, 4);
        beam_drawn = 0;
        need_stars = 1;
    }
    if (ast_drawn) {
        erase_box(prev_ast_x - 2, prev_ast_y - ITEM_H - 4,
                  AST_W + 4, AST_H + ITEM_H + 12);
        ast_drawn = 0;
    }
    erase_list((char *)aliens, MAX_ALIENS, sizeof(struct alien),
               offsetof(struct alien, drawn),
               offsetof(struct alien, px), -6, -1, AL_W + 12, AL_H + 2);
    erase_list((char *)&main_item, 1, sizeof(struct item),
               offsetof(struct item, drawn),
               offsetof(struct item, px), -1, -1, ITEM_W + 2, ITEM_H + 2);
    erase_list((char *)&gem_item, 1, sizeof(struct item),
               offsetof(struct item, drawn),
               offsetof(struct item, px), -1, -1, ITEM_W + 2, ITEM_H + 2);
    erase_list((char *)parts, MAX_PART, sizeof(struct particle),
               offsetof(struct particle, drawn),
               offsetof(struct particle, px), 0, 0, 2, 2);
    if (game_state == 2 || game_state == 3) {
        /* foguete em movimento: apaga a faixa do centro */
        erase_box(ROCKET_X - 8, HUD_H, RW + 24, GROUND_Y - HUD_H);
        need_static = 1;
        need_rocket = 1;
        need_stars = 1;
    }

    if (need_stars) {
        draw_stars();
        need_stars = 0;
    }
    if (need_static) {
        draw_platforms();
        draw_ground();
        need_static = 0;
        need_rocket = 1;
    }
    if (need_rocket) {
        if (game_state == 2 || game_state == 3) {
            draw_rocket(3, rocket_dy);
            /* chama da decolagem/pouso */
            rect_fill(PAD_CX - 3, GROUND_Y - 3 + rocket_dy, 6,
                      5 + (frame_no & 3), COL_DAN);
            rect_fill(PAD_CX - 1, GROUND_Y - 3 + rocket_dy, 2,
                      8 + (frame_no & 3), COL_FG);
        } else {
            draw_rocket(rocket_parts, 0);
        }
        need_rocket = 0;
    }

    draw_list((char *)&main_item, 1, sizeof(struct item),
              offsetof(struct item, active),
              offsetof(struct item, drawn), offsetof(struct item, x),
              offsetof(struct item, px), 0, draw_item_ent);
    draw_list((char *)&gem_item, 1, sizeof(struct item),
              offsetof(struct item, active),
              offsetof(struct item, drawn), offsetof(struct item, x),
              offsetof(struct item, px), 0, draw_item_ent);
    draw_list((char *)aliens, MAX_ALIENS, sizeof(struct alien),
              offsetof(struct alien, active),
              offsetof(struct alien, drawn), offsetof(struct alien, x),
              offsetof(struct alien, px), 1, draw_alien_ent);
    draw_list((char *)parts, MAX_PART, sizeof(struct particle),
              offsetof(struct particle, active),
              offsetof(struct particle, drawn),
              offsetof(struct particle, x),
              offsetof(struct particle, px), 1, draw_part_ent);
    if (game_state == 1) {
        if (carrying >= 0)
            draw_item(ast_x + AST_W / 2 - ITEM_W / 2,
                      ast_y - ITEM_H - 2, carrying);
        draw_astronaut();
        prev_ast_x = ast_x;
        prev_ast_y = ast_y;
        ast_drawn = 1;
        if (beam_t > 0) {
            rect_fill(beam_x0, beam_y, beam_x1 - beam_x0 + 1, 2,
                      COL_DAN);
            beam_drawn = 1;
        }
    }
    if (hud_dirty)
        draw_hud();
}

static void setup_game(void)
{
    score = 0;
    lives = 4;
    phase = 1;
    rocket_parts = 0;
    fuel = 0;
    kills = 0;
    shots_fired = 0;
    next_extra = 5000;
    rocket_dy = 0;
    invuln = 70;
    item_timer = 40;
    gem_timer = 600;
    spawn_timer = 70;
    board_timer = 0;
    noise_t = 0;
    reset_entities();
    item_state = 0;
    place_astronaut();
    game_state = 1;
    clear_screen();
    render();
    mirror_score();
}

static void play_game(void)
{
    unsigned int last_ticks;
    setup_game();
    last_ticks = ticks;
    while (game_state != 5) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        for (step = 0; step < dt; step++)
            update_step(input);
        render();
        sfx_tick(dt, noise_t > 0 ? 12 :
                 (thrusting && game_state == 1) ? 6 : 0);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo ---------------- */

static void draw_title(void)
{
    game_state = 0;
    phase = 1;
    rocket_parts = 3;
    fuel = 3;
    carrying = -1;
    invuln = 0;
    thrusting = 0;
    clear_screen();
    colmap[4] = VIDEO_RG6 ? COL_BG : (phase & 1) ? COL_DAN : COL_ACC;
    colmap[5] = (frame_no & 4) ? COL_DAN : COL_BG;
    colmap[6] = (frame_no & 4) ? COL_BG : COL_DAN;
    draw_stars();
    draw_text_c(12, "JETPAC", COL_FG, TITLE_SCALE);
    draw_text_c(12 + 6 * TITLE_SCALE + 4, "MC-1000", COL_ACC, 2);
    draw_platforms();
    draw_ground();
    draw_rocket(3, 0);
    place_astronaut();
    draw_astronaut();
    draw_text_c(82, "MONTE O FOGUETE E ABASTECA", COL_TEXT, 1);
    draw_text_c(90, "O/P LADOS - Q EMPURRA - M ATIRA", COL_TEXT, 1);
    draw_text_c(182, "DR MARCELO COELHO SILVA", COL_ACC, 1);
}


/* espera fogo (borda) com prompt piscando; quem chamou decide o
 * modo de controle pelos globais input_fire_joy/key */
static void wait_fire(int y, const char *prompt, int ex, int ew)
{
    int input, prev = 0xFFFF;
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        frame_no++;
        sfx_tick(1, 0);
        if ((frame_no & 15) == 0) {
            rect_fill(ex, y, ew, 7, COL_BG);
            if ((frame_no >> 4) & 1)
                draw_text_c(y, prompt, COL_FG, 1);
        }
    }
}

static void title_screen(void)
{
    draw_title();
    wait_fire(120, "M TECLADO - FOGO JOYSTICK", 0, SCR_W);
    control_joystick_mode = input_fire_joy && !input_fire_key;
    rng_state ^= (unsigned int)ticks;
    sound_off();
}

static void game_over_screen(void)
{
    int bw = SCR_W * 3 / 4, bx = (SCR_W - bw) / 2;
    sfx_start(5);
    rect_fill(bx, 56, bw, 72, COL_BG);
    rect_fill(bx, 56, bw, 1, COL_FG);
    rect_fill(bx, 127, bw, 1, COL_FG);
    draw_text_c(64, "FIM DE JOGO", COL_FG, 2);
    draw_text(bx + 16, 88, "PONTOS", COL_TEXT, 1);
    draw_num(bx + 44, 88, score, 6, COL_FG);
    draw_text(bx + 16, 98, "RECORDE", COL_TEXT, 1);
    draw_num(bx + 48, 98, hi_score, 6, COL_FG);
    if (score >= hi_score && score > 0)
        draw_text_c(108, "NOVO RECORDE!", COL_DAN, 1);
    wait_fire(116, "FOGO VOLTA", bx + 8, bw - 16);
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
    memset((void *)page, 0xFF, 256); /* musica/shape desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    memset((void *)MC_RECORD, 0, 16);
    memset((void *)MC_KEY0, 0xFF, 4);
    *MC_JOB = 0xC9;                 /* RET */
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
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
    hi_score = 0;
    rng_state = 0xACE1;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, VIDEO_PORT);     /* RG6 0x9E ou CG6 0x98 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        sound_off();
        game_over_screen();
    }
    return 0;
}
