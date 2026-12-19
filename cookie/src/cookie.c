/*
 * COOKIE MC-1000 - conversao homebrew para o CCE MC-1000
 * -------------------------------------------------------
 * Recriacao original, escrita do zero em C (z88dk, alvo
 * +mc1000), inspirada nas regras classicas do Cookie (Ultimate,
 * ZX Spectrum 16 KB, 1983): Charlie, cozinheiro com um saco de
 * farinha, numa despensa de tela unica com prateleiras;
 * ingredientes voam pela tela, sao atordoados com jatos de
 * farinha e empurrados/derrubados para a tigela de mistura;
 * itens errados (latas, garrafas, lixo) nao devem cair na
 * tigela. Nenhum codigo, grafico ou som do original foi
 * copiado; desenhos e sons sao originais. Sem ROM baixada.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Sequencia 01 do conjunto ZX Spectrum -> MC-1000 (pedido de
 * Marcelo em 2026-12-18). Motor reaproveitado do Missile
 * Command/HERO/Freeway MC-1000: modo de jogo inicializado
 * (fita principal -subtype=gaming/TLOAD, pagina 0x0100-0x01FF
 * reinicializada, IRQ da ROM nao encadeada, IRQ propria de
 * 368 Hz so contando ticks, placar espelhado), leitura direta
 * da matriz pelo AY-3-8910 (reg7 reescrito a cada varredura),
 * desenho incremental (apaga so os sprites, recompoe
 * prateleiras/tigela, redesenha; nada de limpar a tela por
 * quadro) e temporizacao compensada por dt.
 *
 * VIDEO - duas versoes da mesma fonte:
 *  - RG6/HGR (padrao): 256x192, 2 cores, porta 0x80=0x9E,
 *    como no Missile Command. Grade logica 128x192: cada
 *    pixel logico vira 2x1 pixels RG6 (mesmo aspecto da tela).
 *    Ingredientes e itens errados se distinguem pela forma;
 *    os errados levam um X bem visivel.
 *  - CG6 (-DVIDEO_CG6): 128x192, 4 cores, porta 0x80=0x98,
 *    CSS=0 (0=verde, 1=amarelo, 2=azul, 3=vermelho), como no
 *    HERO. Fundo azul, ingredientes amarelo/verde, itens
 *    errados vermelhos - a cor separa o certo do errado.
 * Alvo: MC-1000 de 16 KB de fabrica, sem PL48.
 *
 * Controles: O/P esquerda/direita, Q/A sobe/desce, M jato de
 * farinha (na direcao para onde Charlie esta virado).
 * Comecar com M = teclado; comecar com o fogo = joystick 1
 * (direcoes + fogo). Nao misturar: Q e eletricamente o mesmo
 * ponto do "baixo" do joystick 1.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16

#ifdef VIDEO_CG6
#define COL_BG   2      /* azul */
#define COL_MAIN 1      /* amarelo */
#define COL_ACC  0      /* verde */
#define COL_BAD  3      /* vermelho: item errado */
#define VIDEO_PORT 0x98
#else
#define COL_BG   0      /* preto */
#define COL_MAIN 1      /* branco */
#define COL_ACC  1
#define COL_BAD  1
#define VIDEO_PORT 0x9E
#endif

#define SCR_W    128    /* grade logica */
#define SCR_H    192
#define PLAY_TOP 26
#define FLOOR_Y  184
#define BOWL_X   46
#define BOWL_W   36
#define BOWL_TOP 166
#define BIN_X    4
#define BIN_W    18
#define BIN_TOP  166
#define ITEM_W   10
#define ITEM_H   10
#define CHAR_W   12
#define CHAR_H   16
#define MAX_ITEMS 6

#define ST_FLY     0
#define ST_FALL    1    /* atordoado, caindo */
#define ST_REST    2    /* atordoado, pousado */
#define ST_CARRIED 3    /* atordoado, na cabeca/saco de Charlie */

/* tipos 0..4 ingredientes; 5..7 itens errados */
#define T_ACUCAR 0
#define T_OVO    1
#define T_MANTEIGA 2
#define T_LEITE  3
#define T_CHOC   4
#define T_LATA   5
#define T_GARRAFA 6
#define T_LIXO   7

/* ---------- primitivas de desenho (grade logica) ---------- */

/* plot/rect_raw em assembly na grade logica 128x192, 2 bits
 * por pixel logico, VRAM 0x8000 (32 bytes/linha) nos DOIS
 * modos: no CG6 os 2 bits sao a cor (0..3); no RG6 cada pixel
 * logico ocupa 2 pixels de tela, entao 11=branco e 00=preto
 * (a cor logica 1 vira 3 antes de chamar). Base: plot/
 * rect_fast do HERO/Freeway v2. */
static void plot_raw(int x, int y, unsigned char c);
static void rect_raw(int x, int y, int w, int h, unsigned char c);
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
    ld hl,(plot_x)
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

rect_set_pat:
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
    ld (rect_pat),a
    ret

span_small:
    ld hl,(span_x)
    bit 7,h
    jr z,span_xok
    ld a,(span_w)
    ld e,a
    ld d,0
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld a,l
    ld (span_w),a
    ld hl,0
    ld (span_x),hl
span_xok:
    ld a,(span_x)
    cp 128
    ret nc
    ld b,a
    ld a,(span_w)
    or a
    ret z
    add a,b
    cp 129
    jr c,span_wok
    ld a,128
    sub b
    ld (span_w),a
span_wok:
    ld a,(span_x)
    ld b,a
    ld a,(span_w)
    add a,b
    dec a
    ld (span_x2),a
    ld a,b
    srl a
    srl a
    ld (span_bx),a
    ld a,(span_x2)
    srl a
    srl a
    ld c,a
    ld a,(span_bx)
    ld b,a
    ld a,c
    sub b
    ld (span_n),a
    ld a,(span_x)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m1tab
    add hl,de
    ld a,(hl)
    ld (rect_m1v),a
    ld a,(span_x2)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m2tab
    add hl,de
    ld a,(hl)
    ld (rect_m2v),a
    ld a,(rect_m1v)
    ld b,a
    cpl
    ld (rect_nm1),a
    ld a,(rect_pat)
    and b
    ld (rect_pat1),a
    ld a,(rect_m2v)
    ld b,a
    cpl
    ld (rect_nm2),a
    ld a,(rect_pat)
    and b
    ld (rect_pat2),a
    ld a,(rect_m1v)
    ld b,a
    ld a,(rect_m2v)
    and b
    ld b,a
    cpl
    ld (rect_nm),a
    ld a,(rect_pat)
    and b
    ld (rect_patm),a
    ld a,(span_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(span_bx)
    ld e,a
    ld d,0
    add hl,de
    ld a,(span_h)
    ld (span_rows),a
span_row:
    push hl
    ld a,(span_n)
    or a
    jr z,span_single
    ld a,(rect_nm1)
    and (hl)
    ld b,a
    ld a,(rect_pat1)
    or b
    ld (hl),a
    inc hl
    ld a,(span_n)
    dec a
    jr z,span_last
    ld b,a
    ld a,(rect_pat)
span_mid:
    ld (hl),a
    inc hl
    djnz span_mid
span_last:
    ld a,(rect_nm2)
    and (hl)
    ld b,a
    ld a,(rect_pat2)
    or b
    ld (hl),a
    jr span_next
span_single:
    ld a,(rect_nm)
    and (hl)
    ld b,a
    ld a,(rect_patm)
    or b
    ld (hl),a
span_next:
    pop hl
    ld de,32
    add hl,de
    ld a,(span_rows)
    dec a
    ld (span_rows),a
    jr nz,span_row
    ret
rect_pat: db 0
rect_pat1: db 0
rect_pat2: db 0
rect_patm: db 0
rect_m1v: db 0
rect_m2v: db 0
rect_nm1: db 0
rect_nm2: db 0
rect_nm: db 0
rect_patm2: db 0
span_m1tab: db $FF,$3F,$0F,$03
span_m2tab: db $C0,$F0,$FC,$FF
span_x: dw 0
span_y: db 0
span_w: db 0
span_h: db 0
span_bx: db 0
span_x2: db 0
span_n: db 0
span_rows: db 0

_rect_raw:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    call rect_set_pat
    ld a,(ix+6)
    ld (span_h),a
    ld a,(ix+8)
    ld (span_w),a
    ld a,(ix+10)
    ld (span_y),a
    ld l,(ix+12)
    ld h,(ix+13)
    ld (span_x),hl
    pop ix
    jp span_small
#endasm
#ifdef VIDEO_CG6
#define MAPC(c) (c)
#else
#define MAPC(c) ((c) ? 3 : 0)
#endif

static void plot(int x, int y, unsigned char c)
{
    plot_raw(x, y, MAPC(c));
}

/* retangulo logico SEM recorte: so onde as coordenadas ja
 * sao validas (sprites dentro da tela, cenario fixo) */
static void rect_nc(int x, int y, int w, int h, unsigned char c)
{
    rect_raw(x, y, w, h, MAPC(c));
}

/* retangulo logico com recorte a tela */
static void rect_fast(int x, int y, int w, int h, unsigned char c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCR_W) w = SCR_W - x;
    if (y + h > SCR_H) h = SCR_H - y;
    if (w <= 0 || h <= 0)
        return;
    rect_raw(x, y, w, h, MAPC(c));
}

static void clear_screen(void)
{
#ifdef VIDEO_CG6
    memset((void *)0x8000, 0xAA, 6144);   /* azul (2,2,2,2) */
#else
    memset((void *)0x8000, 0, 6144);
#endif
}

static int iabs(int v) { return v < 0 ? -v : v; }

/* ---------------- fonte 3x5 original ---------------- */

/* fonte 3x5 original empacotada: 5 linhas de 3 bits */
static const char font_chars[] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVXY!-:";
static const unsigned int font_data[] = {
    0x0000, 0x7B6F, 0x2C97, 0x73E7, 0x72CF, 0x5BC9, 0x79CF, 0x79EF, 0x7292, 0x7BEF, 0x7BCF, 0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497, 0x126A, 0x5BAD, 0x4927, 0x5F6D, 0x5DDD, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD, 0x388E, 0x7492, 0x5B6F, 0x5B6A, 0x5AAD, 0x5A92, 0x2482, 0x01C0, 0x0410
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r, col, i, start;
    unsigned int bits;
    for (; *s; s++) {
        i = 0;
        while (font_chars[i] && font_chars[i] != *s) i++;
        bits = font_data[i];
        for (r = 0; r < 5; r++) {
            int row = (bits >> (12 - 3 * r)) & 7;
            col = 0;
            while (col < 3) {
                if (row & (4 >> col)) {
                    start = col;
                    while (col < 3 && (row & (4 >> col)))
                        col++;
                    rect_fast(x + start * scale, y + r * scale,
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
    if (value < 0) value = 0;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + (int)(value % 10));
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: jato de farinha.
 * Mixer 0x5C como no Missile Command (IOA saida, IOB entrada);
 * a varredura da matriz reescreve o mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind;    /* 1 farinha 2 atordoa 3 tigela 4 errado
                           5 machuca 6 fase/extra 7 lixeira */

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

static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_tone(2, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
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
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 8 : (kind == 2) ? 12 :
                 (kind == 3) ? 24 : (kind == 4) ? 30 :
                 (kind == 5) ? 24 : (kind == 6) ? 48 : 16;
}

static void sfx_tick(int dt, int flouring)
{
    /* periodo = base + passo * frames restantes */
    static const int sfx_base[8] = { 0, 600, 200, 0, 340, 524, 0, 90 };
    static const signed char sfx_step[8] = { 0, -30, 18, 0, 0, -16, 0, 0 };
    static const unsigned char sfx_vol[8] = { 0, 6, 10, 11, 12, 12, 11, 10 };
    static const int notes[6] = { 255, 191, 152, 127, 95, 76 };
    if (sfx_frames > 0) {
        sfx_frames -= dt;
        if (sfx_frames <= 0) {
            ay_tone(0, 0, 0);
        } else if (sfx_kind == 3) {
            ay_tone(0, notes[(24 - sfx_frames) / 6], 11);
        } else if (sfx_kind == 6) {
            ay_tone(0, notes[(48 - sfx_frames) / 8], 11);
        } else {
            ay_tone(0, sfx_base[sfx_kind] +
                       sfx_step[sfx_kind] * sfx_frames,
                    sfx_vol[sfx_kind]);
        }
    }
    ay_noise(6, flouring ? 11 : 0);
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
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
    if (y1 & 0x02) input |= MOVE_UP;
    if (y1 & 0x04)
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;
    if (y1 & 0x08) input |= MOVE_LEFT;
    if (y1 & 0x10) input |= MOVE_RIGHT;
    input_fire_joy = (y1 & 0x20) != 0;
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

/* sprites empacotados 2 bits/pixel: 0 transparente,
 * 1=M amarelo/branco, 2=A verde/branco, 3=B vermelho/branco.
 * Desenhos originais; itens errados vermelhos no CG6 e com
 * X no RG6, ingredientes amarelo/verde. */
static const unsigned char item_spr[8][10][3] = {
    {
        {0x02, 0xA8, 0x00},
        {0x08, 0x02, 0x00},
        {0x01, 0x54, 0x00},
        {0x05, 0x55, 0x00},
        {0x15, 0x55, 0x40},
        {0x14, 0xA1, 0x40},
        {0x12, 0xA8, 0x40},
        {0x12, 0x80, 0x40},
        {0x15, 0x55, 0x40},
        {0x05, 0x55, 0x00},
    },
    {
        {0x00, 0x50, 0x00},
        {0x01, 0x54, 0x00},
        {0x05, 0x55, 0x00},
        {0x04, 0x01, 0x00},
        {0x10, 0xA0, 0x40},
        {0x12, 0xA8, 0x40},
        {0x10, 0xA0, 0x40},
        {0x04, 0x01, 0x00},
        {0x05, 0x55, 0x00},
        {0x01, 0x54, 0x00},
    },
    {
        {0x00, 0x00, 0x00},
        {0x00, 0x00, 0x00},
        {0x2A, 0xAA, 0x80},
        {0x25, 0x55, 0x80},
        {0x15, 0x55, 0x40},
        {0x15, 0x55, 0x40},
        {0x25, 0x55, 0x80},
        {0x2A, 0xAA, 0x80},
        {0x00, 0x00, 0x00},
        {0x00, 0x00, 0x00},
    },
    {
        {0x00, 0xA0, 0x00},
        {0x00, 0xA0, 0x00},
        {0x01, 0x54, 0x00},
        {0x05, 0x55, 0x00},
        {0x04, 0xA1, 0x00},
        {0x06, 0xA8, 0x40},
        {0x04, 0xA1, 0x00},
        {0x05, 0x55, 0x00},
        {0x05, 0x55, 0x00},
        {0x01, 0x54, 0x00},
    },
    {
        {0x2A, 0xAA, 0x80},
        {0x25, 0x96, 0x00},
        {0x25, 0x96, 0x00},
        {0x2A, 0xAA, 0x80},
        {0x25, 0x96, 0x00},
        {0x25, 0x96, 0x00},
        {0x2A, 0xAA, 0x80},
        {0x25, 0x96, 0x00},
        {0x25, 0x96, 0x00},
        {0x2A, 0xAA, 0x80},
    },
    {
        {0x0F, 0xFF, 0x00},
        {0x3F, 0xFF, 0xC0},
        {0x3C, 0x03, 0xC0},
        {0x33, 0x0C, 0xC0},
        {0x30, 0xF0, 0xC0},
        {0x30, 0xF0, 0xC0},
        {0x33, 0x0C, 0xC0},
        {0x3C, 0x03, 0xC0},
        {0x3F, 0xFF, 0xC0},
        {0x0F, 0xFF, 0x00},
    },
    {
        {0x00, 0xF0, 0x00},
        {0x00, 0xF0, 0x00},
        {0x03, 0xFC, 0x00},
        {0x0F, 0xFF, 0x00},
        {0x0C, 0xF3, 0x00},
        {0x0F, 0x0F, 0x00},
        {0x0C, 0xF3, 0x00},
        {0x0F, 0xFF, 0x00},
        {0x0F, 0xFF, 0x00},
        {0x03, 0xFC, 0x00},
    },
    {
        {0x03, 0x0C, 0x00},
        {0x0F, 0xFF, 0x00},
        {0x3F, 0xFF, 0xC0},
        {0x3C, 0xF3, 0xC0},
        {0xFF, 0x0F, 0xF0},
        {0x33, 0xFC, 0xC0},
        {0x3C, 0xF3, 0xC0},
        {0x0F, 0xFF, 0x00},
        {0x3F, 0x0F, 0xC0},
        {0x0F, 0xFF, 0x00},
    },
};

/* Charlie 12x16, virado para a direita; pernas em 2 quadros */
static const unsigned char charlie_spr[2][16][3] = {
    {
        {0x01, 0x55, 0x40},
        {0x05, 0x55, 0x50},
        {0x05, 0x55, 0x50},
        {0x01, 0x55, 0x40},
        {0x02, 0xAA, 0x80},
        {0x02, 0x28, 0x80},
        {0x02, 0xAA, 0x80},
        {0x00, 0xAA, 0x00},
        {0x05, 0x55, 0x50},
        {0x15, 0x55, 0x54},
        {0x11, 0x55, 0x44},
        {0x11, 0x55, 0x44},
        {0x05, 0x55, 0x50},
        {0x02, 0x82, 0x80},
        {0x02, 0x82, 0x80},
        {0x0A, 0x82, 0xA0},
    },
    {
        {0x01, 0x55, 0x40},
        {0x05, 0x55, 0x50},
        {0x05, 0x55, 0x50},
        {0x01, 0x55, 0x40},
        {0x02, 0xAA, 0x80},
        {0x02, 0x28, 0x80},
        {0x02, 0xAA, 0x80},
        {0x00, 0xAA, 0x00},
        {0x05, 0x55, 0x50},
        {0x15, 0x55, 0x54},
        {0x11, 0x55, 0x44},
        {0x11, 0x55, 0x44},
        {0x05, 0x55, 0x50},
        {0x00, 0xAA, 0x00},
        {0x02, 0x82, 0x80},
        {0x0A, 0x00, 0xA0},
    },
};

/* Charlie virado para a esquerda (espelho do acima) */
static const unsigned char charlie_spr_flip[2][16][3] = {
    {
        {0x01, 0x55, 0x40},
        {0x05, 0x55, 0x50},
        {0x05, 0x55, 0x50},
        {0x01, 0x55, 0x40},
        {0x02, 0xAA, 0x80},
        {0x02, 0x28, 0x80},
        {0x02, 0xAA, 0x80},
        {0x00, 0xAA, 0x00},
        {0x05, 0x55, 0x50},
        {0x15, 0x55, 0x54},
        {0x11, 0x55, 0x44},
        {0x11, 0x55, 0x44},
        {0x05, 0x55, 0x50},
        {0x02, 0x82, 0x80},
        {0x02, 0x82, 0x80},
        {0x0A, 0x82, 0xA0},
    },
    {
        {0x01, 0x55, 0x40},
        {0x05, 0x55, 0x50},
        {0x05, 0x55, 0x50},
        {0x01, 0x55, 0x40},
        {0x02, 0xAA, 0x80},
        {0x02, 0x28, 0x80},
        {0x02, 0xAA, 0x80},
        {0x00, 0xAA, 0x00},
        {0x05, 0x55, 0x50},
        {0x15, 0x55, 0x54},
        {0x11, 0x55, 0x44},
        {0x11, 0x55, 0x44},
        {0x05, 0x55, 0x50},
        {0x00, 0xAA, 0x00},
        {0x02, 0x82, 0x80},
        {0x0A, 0x00, 0xA0},
    },
};

/* Blit do sprite empacotado direto na VRAM: os 2 bits por
 * pixel logico ja sao o formato da memoria de video nos dois
 * modos. A mascara de transparencia sai do proprio dado
 * (campo != 0 vira 11); no RG6 o dado desenhado e a propria
 * mascara (11 = branco); no CG6 o campo 2 vira verde
 * (cor 0) e os demais sao a cor guardada. Sprites do
 * jogo sempre cabem na tela (x <= 116). */
static void draw_sprite(const unsigned char *spr, int rows,
                        int x, int y)
{
    int r, i, shift;
    unsigned char *p;
    if (x < 0 || y < 0 || x > 116 || y + rows > SCR_H)
        return;
    shift = (x & 3) * 2;
    p = (unsigned char *)0x8000 + y * 32 + (x >> 2);
    for (r = 0; r < rows; r++, p += 32) {
        unsigned char *q = p;
        for (i = 0; i < 3; i++, spr++, q++) {
            unsigned char b = *spr;
            unsigned char t, mask, data = b;
            if (!b)
                continue;
            t = (b | (b >> 1)) & 0x55;
            mask = t | (t << 1);
#ifdef VIDEO_CG6
            /* campo 2 do sprite = verde (cor 0 do CG6):
             * 01->01 amarelo, 10->00 verde, 11->11 vermelho */
            data = (b & (b << 1) & 0xAA) | (b & 0x55);
#else
            data = mask;
#endif
            q[0] = (q[0] & ~(mask >> shift)) | (data >> shift);
            if (shift)
                q[1] = (q[1] & ~(mask << (8 - shift))) |
                       (data << (8 - shift));
        }
    }
}

/* ponto unico direto na VRAM (estrelas, detalhes do saco) */
static void plot_fast(int x, int y, unsigned char c)
{
    unsigned char *p = (unsigned char *)0x8000 + y * 32 + (x >> 2);
    int shift = 6 - (x & 3) * 2;
    *p = (*p & ~(3 << shift)) | (MAPC(c) << shift);
}

static void draw_item_sprite(int x, int y, int type)
{
    draw_sprite(&item_spr[type][0][0], ITEM_H, x, y);
}

/* ---------------- estado do jogo ----------------
 * Posicoes dos itens em ponto fixo de 4 bits (1/16 de pixel);
 * Charlie em pixels inteiros da grade logica (2 px/quadro).
 * A estrutura item e so de int de proposito: o smoke test
 * posiciona itens por poke nos campos, na ordem abaixo. */

struct item {
    int active, type, state;
    int x, y, vx, vy;           /* ponto fixo 1/16 */
    int timer;                  /* acordar (pousado) */
    int grace;                  /* sem colidir ao acordar */
    int px, py;                 /* ultimo desenho (pixels) */
};
struct item items[MAX_ITEMS];

int charlie_x, charlie_y, face_x, face_y;
int charlie_stun, charlie_invuln;
int score, hi_score;   /* teto 30000 */
int lives, level, recipe_left, need_total;
int need[5];
int collected, wrong_count, binned, shots_fired, stuns;
int items_alive, stunned_count;
int dbg_item_x, dbg_item_y, dbg_item_type, dbg_item_state;
int spawn_timer;
static int charlie_px, charlie_py, charlie_dx, charlie_dy;
static int walk_frame, frame_no, hud_dirty;
static int flour_timer, flour_cool, flour_px, flour_py;
static int flour_pw, flour_ph, flour_drawn;
static int level_complete, game_over_flag;
static int next_extra;
static unsigned int rng_state;

/* prateleiras: 6 trechos, vao no meio para cair na tigela */
static const int seg_x[6] = { 4, 84, 4, 84, 4, 92 };
static const int seg_y[6] = { 64, 64, 100, 100, 136, 136 };
static const int seg_w[6] = { 40, 40, 40, 40, 32, 32 };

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
    if (score > 30000) score = 30000;
    hud_dirty = 1;
    mirror_score();
    if (score >= next_extra) {
        next_extra += 5000;
        if (lives < 9)
            lives++;
        sfx_start(6);
    }
}

static void recount_recipe(void)
{
    int i;
    recipe_left = 0;
    for (i = 0; i < 5; i++)
        recipe_left += need[i];
}

/* ---------------- cenario: despensa ---------------- */

static void draw_bowl(void)
{
    int r, fill_h, done;
    rect_nc(BOWL_X - 2, BOWL_TOP, BOWL_W + 4, 3, COL_MAIN);
    for (r = 0; r < 4; r++) {
#ifdef VIDEO_CG6
        rect_nc(BOWL_X + r, BOWL_TOP + 3 + r * 3,
                BOWL_W - 2 * r, 3, COL_ACC);
#else
        /* RG6: tigela vazada, senao vira bloco branco */
        rect_nc(BOWL_X + r, BOWL_TOP + 3 + r * 3, 2, 3, COL_ACC);
        rect_nc(BOWL_X + BOWL_W - r - 2, BOWL_TOP + 3 + r * 3,
                2, 3, COL_ACC);
#endif
    }
    rect_nc(BOWL_X + 8, FLOOR_Y - 3, BOWL_W - 16, 3, COL_MAIN);
    /* mistura sobe conforme a receita anda */
    done = need_total - recipe_left;
    if (done < 0) done = 0;
    fill_h = need_total > 0 ? done * 8 / need_total : 0;
    if (fill_h > 0)
        rect_nc(BOWL_X + 5, BOWL_TOP + 3, BOWL_W - 10, fill_h,
                COL_MAIN);
}

static void draw_bin(void)
{
    rect_nc(BIN_X, BIN_TOP, BIN_W, 3, COL_BAD);
    rect_nc(BIN_X + 1, BIN_TOP + 3, 2, FLOOR_Y - BIN_TOP - 3,
            COL_BAD);
    rect_nc(BIN_X + BIN_W - 3, BIN_TOP + 3, 2,
            FLOOR_Y - BIN_TOP - 3, COL_BAD);
    rect_nc(BIN_X + 1, FLOOR_Y - 3, BIN_W - 2, 3, COL_BAD);
    draw_text(BIN_X + 2, BIN_TOP + 7, "LIXO", COL_BAD, 1);
}

/* trechos do cenario tocados pelos sprites apagados neste
 * quadro: so eles sao recompostos (desenho incremental) */
static int shelf_dirty[6];
static int bowl_dirty, bin_dirty;
static int wall_dirty, floor_dirty;

static void mark_dirty(int x, int y, int w, int h)
{
    int i, x2 = x + w, y2 = y + h;
    for (i = 0; i < 6; i++)
        if (x < seg_x[i] + seg_w[i] && seg_x[i] < x2 &&
            y < seg_y[i] + 7 && seg_y[i] - 9 < y2)
            shelf_dirty[i] = 1;
    if (x < BOWL_X + BOWL_W + 2 && BOWL_X - 2 < x2 &&
        y < FLOOR_Y && BOWL_TOP < y2)
        bowl_dirty = 1;
    if (x < BIN_X + BIN_W && BIN_X < x2 &&
        y < FLOOR_Y && BIN_TOP < y2)
        bin_dirty = 1;
    if (x < 3 || x2 > SCR_W - 3)
        wall_dirty = 1;
    if (y2 > FLOOR_Y)
        floor_dirty = 1;
}

static void draw_jar(int x, int y, unsigned char c)
{
    rect_nc(x, y, 6, 8, c);
    rect_nc(x + 1, y + 2, 4, 5, COL_BG);
}

static void draw_shelf(int i)
{
    draw_jar(seg_x[i] + 4, seg_y[i] - 8, COL_BAD);
    draw_jar(seg_x[i] + seg_w[i] - 12, seg_y[i] - 8, COL_MAIN);
    rect_nc(seg_x[i], seg_y[i], seg_w[i], 3, COL_ACC);
    rect_nc(seg_x[i], seg_y[i] + 3, 3, 4, COL_ACC);
    rect_nc(seg_x[i] + seg_w[i] - 3, seg_y[i] + 3, 3, 4, COL_ACC);
}

/* full=1 desenha tudo (inicio da fase); full=0 so recompoe os
 * trechos tocados pelos sprites apagados neste quadro */
static void draw_bg_features(int full)
{
    int i;
    if (full || wall_dirty) {
        rect_nc(0, PLAY_TOP, 3, FLOOR_Y - PLAY_TOP, COL_ACC);
        rect_nc(SCR_W - 3, PLAY_TOP, 3, FLOOR_Y - PLAY_TOP, COL_ACC);
    }
    for (i = 0; i < 6; i++)
        if (full || shelf_dirty[i])
            draw_shelf(i);
    if (full || floor_dirty) {
        rect_nc(0, FLOOR_Y, SCR_W, 2, COL_MAIN);
        rect_nc(0, FLOOR_Y + 2, SCR_W, SCR_H - FLOOR_Y - 2, COL_ACC);
    }
    if (full || bin_dirty)
        draw_bin();
    if (full || bowl_dirty)
        draw_bowl();
}

static void draw_hud(void)
{
    int i;
    rect_fast(0, 0, SCR_W, PLAY_TOP, COL_BG);
    draw_text(2, 2, "PONTOS", COL_MAIN, 1);
    draw_num(28, 2, score, 6, COL_MAIN);
    draw_text(62, 2, "FASE", COL_MAIN, 1);
    draw_num(80, 2, level, 2, COL_MAIN);
    draw_text(94, 2, "VIDAS", COL_MAIN, 1);
    draw_num(116, 2, lives, 1, COL_MAIN);
    for (i = 0; i < 5; i++) {
        int x = 16 + i * 22;
        if (need[i] > 0) {
            draw_item_sprite(x, 13, i);
            draw_num(x + 11, 16, need[i], 1, COL_MAIN);
        } else {
            draw_text(x + 2, 16, "OK", COL_ACC, 1);
        }
    }
    rect_fast(0, PLAY_TOP - 1, SCR_W, 1, COL_ACC);
    hud_dirty = 0;
}

static void draw_charlie(void)
{
    draw_sprite(face_x < 0 ?
                &charlie_spr_flip[walk_frame & 1][0][0] :
                &charlie_spr[walk_frame & 1][0][0],
                CHAR_H, charlie_x, charlie_y);
    /* saco de farinha na frente */
    {
        int sx = face_x < 0 ? charlie_x - 5 : charlie_x + CHAR_W - 1;
        if (face_x == 0)
            sx = charlie_x + CHAR_W - 1;
        rect_fast(sx, charlie_y + 9, 6, 7, COL_ACC);
        rect_fast(sx + 1, charlie_y + 8, 4, 2, COL_MAIN);
        plot_fast(sx + 2, charlie_y + 12, COL_MAIN);
        plot_fast(sx + 3, charlie_y + 13, COL_MAIN);
    }
    if (charlie_stun > 0) {         /* estrelinhas */
        int s = (frame_no >> 2) & 3;
        plot_fast(charlie_x + 2 + s, charlie_y - 3, COL_BAD);
        plot_fast(charlie_x + 9 - s, charlie_y - 4, COL_MAIN);
        plot_fast(charlie_x + 6, charlie_y - 5, COL_BAD);
    }
    charlie_px = charlie_x;
    charlie_py = charlie_y;
}

static void erase_rect(int x, int y, int w, int h)
{
    if (y < PLAY_TOP)
        hud_dirty = 1;              /* apagou pedaco do HUD */
    mark_dirty(x, y, w, h);
    rect_fast(x, y, w, h, COL_BG);
}

static void erase_sprites(void)
{
    int i;
    for (i = 0; i < 6; i++)
        shelf_dirty[i] = 0;
    bowl_dirty = 0;
    bin_dirty = 0;
    wall_dirty = 0;
    floor_dirty = 0;
    erase_rect(charlie_px - 6, charlie_py - 6, CHAR_W + 12,
               CHAR_H + 8);
    for (i = 0; i < MAX_ITEMS; i++)
        if (items[i].active)
            erase_rect(items[i].px, items[i].py - 2,
                       ITEM_W, ITEM_H + 2);
    if (flour_drawn) {
        erase_rect(flour_px, flour_py, flour_pw, flour_ph);
        flour_drawn = 0;
    }
}

static void draw_flour(void)
{
    int i, cx, cy;
    if (flour_timer <= 0)
        return;
    cx = charlie_x + 6;
    cy = charlie_y + 8;
    if (face_x != 0) {
        flour_px = face_x > 0 ? cx : cx - 34;
        flour_py = cy - 7;
        flour_pw = 34;
        flour_ph = 14;
    } else {
        flour_px = cx - 7;
        flour_py = face_y > 0 ? cy : cy - 34;
        flour_pw = 14;
        flour_ph = 34;
    }
    flour_drawn = 1;
    for (i = 4; i < 32; i += 3) {
        int off = ((i * 7 + frame_no * 3) & 7) - 3;
        int x = cx + face_x * i;
        int y = cy + face_y * i;
        if (face_x != 0)
            y += off;
        else
            x += off;
        rect_fast(x, y, 2, 2, (i & 1) ? COL_MAIN : COL_ACC);
    }
}

/* ---------------- itens voadores ---------------- */

static int item_cx(struct item *it) { return (it->x >> 4) + 5; }
static int item_cy(struct item *it) { return (it->y >> 4) + 5; }
static int in_bowl(int cx) { return cx > BOWL_X && cx < BOWL_X + BOWL_W; }
static int in_bin(int cx) { return cx > BIN_X && cx < BIN_X + BIN_W; }
static int seg_overlap(struct item *it, int i)
{
    int ix = it->x >> 4;
    return ix + ITEM_W > seg_x[i] + 2 && ix < seg_x[i] + seg_w[i] - 2;
}

static void spawn_item(void)
{
    int i, type, bad_chance;
    for (i = 0; i < MAX_ITEMS; i++) {
        struct item *it = &items[i];
        if (it->active)
            continue;
        bad_chance = 18 + level * 3;
        if (bad_chance > 38) bad_chance = 38;
        if (rnd() % 100 < bad_chance) {
            type = T_LATA + rnd() % 3;
        } else {
            /* prefere ingrediente que a receita ainda pede */
            type = rnd() % 5;
            if (need[type] == 0)
                type = rnd() % 5;
        }
        it->active = 1;
        it->type = type;
        it->state = ST_FLY;
        it->grace = 20;
        it->timer = 0;
        if (rnd() & 1) {
            it->x = 4 << 4;
            it->vx = 11 + level * 2 + (rnd() & 7);
        } else {
            it->x = 114 << 4;
            it->vx = -(11 + level * 2 + (rnd() & 7));
        }
        it->y = (30 + rnd() % 110) << 4;
        it->vy = (int)(rnd() & 15) - 7;
        it->px = it->x >> 4;
        it->py = it->y >> 4;
        return;
    }
}

static int overlaps_charlie(struct item *it)
{
    int ix = it->x >> 4, iy = it->y >> 4;
    if (ix + ITEM_W - 2 < charlie_x + 1) return 0;
    if (ix + 2 > charlie_x + CHAR_W - 1) return 0;
    if (iy + ITEM_H - 2 < charlie_y) return 0;
    if (iy + 2 > charlie_y + CHAR_H - 1) return 0;
    return 1;
}

static void collect_in_bowl(struct item *it)
{
    it->active = 0;
    if (it->type <= T_CHOC) {
        collected++;
        if (need[it->type] > 0) {
            need[it->type]--;
            add_score(100);
        } else {
            add_score(50);          /* a mais: vale metade */
        }
        sfx_start(3);
        recount_recipe();
        hud_dirty = 1;
        if (recipe_left == 0)
            level_complete = 1;
    } else {
        /* item errado na tigela: estraga a mistura */
        wrong_count++;
        score -= 150;
        if (score < 0)
            score = 0;
        need[rnd() % 5]++;          /* volta um ingrediente */
        recount_recipe();
        hud_dirty = 1;
        mirror_score();
        sfx_start(4);
    }
}

static void drop_in_bin(struct item *it)
{
    it->active = 0;
    binned++;
    if (it->type > T_CHOC)
        add_score(50);              /* descarte certo */
    hud_dirty = 1;
    sfx_start(7);
}

/* pouso: devolve o y de pouso se o fundo cruzou prateleira/chao */
static int landing_y(struct item *it, int prev_bottom)
{
    int i, bottom = (it->y >> 4) + ITEM_H;
    for (i = 0; i < 6; i++) {
        if (prev_bottom <= seg_y[i] && bottom >= seg_y[i] &&
            seg_overlap(it, i))
            return seg_y[i] - ITEM_H;
    }
    if (bottom >= FLOOR_Y)
        return FLOOR_Y - ITEM_H;
    return -1;
}

static int supported(struct item *it)
{
    int i, bottom = (it->y >> 4) + ITEM_H;
    if (bottom >= FLOOR_Y)
        return 1;
    for (i = 0; i < 6; i++)
        if (bottom == seg_y[i] && seg_overlap(it, i))
            return 1;
    return 0;
}

/* 1 se o item caiu na tigela ou na lixeira */
static int try_collect(struct item *it, int cx)
{
    if (in_bowl(cx)) { collect_in_bowl(it); return 1; }
    if (in_bin(cx)) { drop_in_bin(it); return 1; }
    return 0;
}

static void hurt_charlie(struct item *it)
{
    /* o item ricocheteia para longe */
    it->vx = -it->vx;
    it->vy = -10;
    it->grace = 40;
    if (charlie_stun > 0) {
        /* segundo golpe ainda atordoado: perde uma vida */
        lives--;
        hud_dirty = 1;
        sfx_start(5);
        charlie_stun = 0;
        charlie_invuln = 120;
        charlie_x = 58;
        charlie_y = 150;
        if (lives <= 0)
            game_over_flag = 1;
    } else {
        charlie_stun = 50;
        charlie_invuln = 20;
        sfx_start(5);
    }
}

static void update_item(struct item *it)
{
    int prev_bottom, ly, cx;
    if (!it->active)
        return;
    if (it->grace > 0)
        it->grace--;
    cx = item_cx(it);

    if (it->state == ST_FLY) {
        it->x += it->vx;
        it->y += it->vy;
        if (it->x < (4 << 4)) { it->x = 4 << 4; it->vx = -it->vx; }
        if (it->x > (114 << 4)) { it->x = 114 << 4; it->vx = -it->vx; }
        if (it->y < (PLAY_TOP + 2) << 4) {
            it->y = (PLAY_TOP + 2) << 4;
            it->vy = iabs(it->vy) + 2;
        }
        if (it->y > 158 << 4) {
            it->y = 158 << 4;
            it->vy = -(iabs(it->vy) + 2);
        }
        if (it->grace == 0 && charlie_invuln == 0 &&
            overlaps_charlie(it))
            hurt_charlie(it);
        return;
    }

    if (it->state == ST_CARRIED) {
        it->x = (charlie_x + 1) << 4;
        it->y = (charlie_y - ITEM_H - 1) << 4;
        cx = item_cx(it);
        if (charlie_stun > 0) {
            it->state = ST_FALL;    /* derruba ao atordoar */
            it->vy = 0;
        } else if (charlie_y >= 148 && (in_bowl(cx) || in_bin(cx))) {
            it->state = ST_FALL;    /* solta sobre tigela/lixeira */
            it->vy = 0;
            it->vx = 0;
        }
        return;
    }

    if (it->state == ST_REST) {
        if (overlaps_charlie(it) && charlie_dx != 0 &&
            charlie_stun == 0) {
            it->x += charlie_dx << 4;       /* empurrando */
            if (it->x < (3 << 4)) it->x = 3 << 4;
            if (it->x > (115 << 4)) it->x = 115 << 4;
            cx = item_cx(it);
        }
        /* empurrado para dentro da tigela/lixeira no chao */
        if ((it->y >> 4) + ITEM_H >= FLOOR_Y && try_collect(it, cx))
            return;
        if (!supported(it)) {
            it->state = ST_FALL;    /* saiu da prateleira */
            it->vy = 0;
            return;
        }
        if (--it->timer <= 0) {     /* acordou */
            it->state = ST_FLY;
            it->grace = 40;
            it->vx = (rnd() & 1) ? 13 : -13;
            it->vy = -10;
        }
        return;
    }

    /* ST_FALL: atordoado caindo */
    prev_bottom = (it->y >> 4) + ITEM_H;
    it->vy += 3;
    if (it->vy > 42) it->vy = 42;
    it->x += it->vx;
    it->y += it->vy;
    if (it->x < (3 << 4)) { it->x = 3 << 4; it->vx = 0; }
    if (it->x > (115 << 4)) { it->x = 115 << 4; it->vx = 0; }
    cx = item_cx(it);

    /* Charlie embaixo segura no saco/cabeca */
    if (charlie_stun == 0 && overlaps_charlie(it) &&
        (it->y >> 4) + ITEM_H <= charlie_y + 8) {
        it->state = ST_CARRIED;
        return;
    }
    if (overlaps_charlie(it) && charlie_dx != 0)
        it->x += charlie_dx << 4;   /* desvia empurrando */

    /* tigela e lixeira recebem antes do pouso */
    if ((it->y >> 4) + ITEM_H >= BOWL_TOP &&
        (it->y >> 4) < FLOOR_Y && try_collect(it, cx))
        return;
    ly = landing_y(it, prev_bottom);
    if (ly >= 0) {
        it->y = ly << 4;
        it->vy = 0;
        it->vx = 0;
        it->state = ST_REST;
        it->timer = 200 - level * 12;   /* tempo atordoado */
        if (it->timer < 90) it->timer = 90;
    }
}

static void fire_flour(void)
{
    int i, cx, cy, hit = 0;
    if (flour_cool > 0 || charlie_stun > 0)
        return;
    flour_cool = 14;
    flour_timer = 7;
    shots_fired++;
    sfx_start(1);
    cx = charlie_x + 6;
    cy = charlie_y + 8;
    for (i = 0; i < MAX_ITEMS; i++) {
        struct item *it = &items[i];
        int ix, iy, along, across;
        if (!it->active || it->state != ST_FLY)
            continue;
        ix = item_cx(it) - cx;
        iy = item_cy(it) - cy;
        along = ix * face_x + iy * face_y;
        across = face_x != 0 ? iabs(iy) : iabs(ix);
        if (along > 2 && along < 34 && across < 11) {
            it->state = ST_FALL;    /* atordoado pela farinha */
            it->vy = 0;
            it->vx = face_x * 6;
            stuns++;
            hit = 1;
            add_score(it->type <= T_CHOC ? 10 : 5);
        }
    }
    if (hit)
        sfx_start(2);
}

static void draw_box(int x, int y, int w, int h)
{
    rect_fast(x, y, w, h, COL_BG);
    rect_fast(x, y, w, 1, COL_MAIN);
    rect_fast(x, y + h - 1, w, 1, COL_MAIN);
    rect_fast(x, y, 1, h, COL_MAIN);
    rect_fast(x + w - 1, y, 1, h, COL_MAIN);
}

/* ---------------- fase ---------------- */

static void setup_level(void)
{
    int i, total;
    memset(items, 0, sizeof(items));
    total = 4 + level;              /* fase 1: 5 ingredientes */
    if (total > 14) total = 14;
    for (i = 0; i < 5; i++)
        need[i] = 0;
    for (i = 0; i < total; i++)
        need[(i + level) % 5]++;
    need_total = total;
    recount_recipe();
    charlie_x = 58;
    charlie_y = 150;
    charlie_px = charlie_x;
    charlie_py = charlie_y;
    face_x = 1;
    face_y = 0;
    charlie_stun = 0;
    charlie_invuln = 45;
    flour_timer = 0;
    flour_cool = 0;
    flour_drawn = 0;
    level_complete = 0;
    game_over_flag = 0;
    spawn_timer = 12;
    clear_screen();
    draw_hud();
    draw_bg_features(1);
    draw_charlie();
}

static int max_concurrent(void)
{
    int n = 3 + level;
    if (n > MAX_ITEMS) n = MAX_ITEMS;
    return n;
}

/* joga uma fase; 1 = receita completa, 0 = fim de jogo */
static int play_level(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    setup_level();
    for (;;) {
        int input, dt, step, i;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE))
            fire_flour();
        prev_input = input;

        erase_sprites();
        for (step = 0; step < dt; step++) {
            charlie_dx = 0;
            charlie_dy = 0;
            if (charlie_stun > 0) {
                charlie_stun--;
            } else {
                if (input & MOVE_LEFT)  { charlie_dx = -2; face_x = -1; face_y = 0; }
                if (input & MOVE_RIGHT) { charlie_dx = 2;  face_x = 1;  face_y = 0; }
                if (input & MOVE_UP)    { charlie_dy = -2; face_x = 0;  face_y = -1; }
                if (input & MOVE_DOWN)  { charlie_dy = 2;  face_x = 0;  face_y = 1; }
                charlie_x += charlie_dx;
                charlie_y += charlie_dy;
                if (charlie_x < 3) charlie_x = 3;
                if (charlie_x > SCR_W - 3 - CHAR_W)
                    charlie_x = SCR_W - 3 - CHAR_W;
                if (charlie_y < PLAY_TOP + 2)
                    charlie_y = PLAY_TOP + 2;
                if (charlie_y > FLOOR_Y - CHAR_H)
                    charlie_y = FLOOR_Y - CHAR_H;
                if (charlie_dx != 0 || charlie_dy != 0)
                    walk_frame++;
            }
            if (charlie_invuln > 0)
                charlie_invuln--;
            if (flour_cool > 0) flour_cool--;
            if (flour_timer > 0) flour_timer--;

            items_alive = 0;
            for (i = 0; i < MAX_ITEMS; i++)
                if (items[i].active)
                    items_alive++;
            if (items_alive < max_concurrent()) {
                if (--spawn_timer <= 0) {
                    spawn_item();
                    spawn_timer = 70 - level * 6;
                    if (spawn_timer < 28) spawn_timer = 28;
                }
            }
            for (i = 0; i < MAX_ITEMS; i++)
                update_item(&items[i]);
            if (level_complete || game_over_flag)
                break;
        }

        draw_bg_features(0);
        stunned_count = 0;
        dbg_item_x = -1;
        dbg_item_y = -1;
        dbg_item_type = -1;
        dbg_item_state = -1;
        for (i = 0; i < MAX_ITEMS; i++) {
            struct item *it = &items[i];
            if (!it->active)
                continue;
            if (it->state != ST_FLY)
                stunned_count++;
            if (dbg_item_x < 0) {
                dbg_item_x = it->x >> 4;
                dbg_item_y = it->y >> 4;
                dbg_item_type = it->type;
                dbg_item_state = it->state;
            }
            it->px = it->x >> 4;
            it->py = it->y >> 4;
            draw_item_sprite(it->px, it->py, it->type);
            if (it->state != ST_FLY) {  /* atordoado: estrelas */
                plot_fast(it->px + 1, it->py - 2, COL_MAIN);
                plot_fast(it->px + 8, it->py - 2, COL_BAD);
            }
        }
        /* pisca durante a invulnerabilidade apos o golpe */
        if (charlie_invuln == 0 || charlie_stun > 0 ||
            (frame_no & 2) == 0)
            draw_charlie();
        else {
            charlie_px = charlie_x;
            charlie_py = charlie_y;
        }
        draw_flour();
        if (hud_dirty)
            draw_hud();
        sfx_tick(dt, flour_timer > 0);

        if (level_complete) {
            add_score(400 + level * 100);
            sfx_start(6);
            draw_box(24, 78, 80, 34);
            draw_text_c(84, "BOLO PRONTO!", COL_MAIN, 1);
            draw_text_c(94, "BONUS DE FASE", COL_ACC, 1);
            draw_hud();
            for (i = 0; i < 60; i++) {
                frame_wait();
                sfx_tick(1, 0);
            }
            return 1;
        }
        if (game_over_flag)
            return 0;
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo ---------------- */

static void draw_title(void)
{
    int i;
    clear_screen();
    draw_text_c(8, "COOKIE", COL_MAIN, 4);
    draw_text_c(34, "MC-1000", COL_ACC, 2);
    /* cena: Charlie, tigela e ingredientes */
    charlie_x = 30;
    charlie_y = 62;
    face_x = 1;
    face_y = 0;
    charlie_stun = 0;
    walk_frame = 0;
    draw_charlie();
    for (i = 0; i < 5; i++)
        draw_item_sprite(58 + i * 13, 60, i);
    for (i = 0; i < 3; i++)
        draw_item_sprite(64 + i * 16, 76, T_LATA + i);
    draw_text(56, 90, "CERTO", COL_ACC, 1);
    draw_text(96, 90, "ERRADO", COL_BAD, 1);
    rect_fast(0, 100, SCR_W, 2, COL_MAIN);
    draw_text_c(106, "ATORDOE E JOGUE NA TIGELA", COL_MAIN, 1);
    draw_text_c(116, "ERRADO NA TIGELA: -150", COL_BAD, 1);
    draw_text_c(128, "O P LADOS  Q A SOBE DESCE", COL_ACC, 1);
    draw_text_c(138, "M FARINHA", COL_ACC, 1);
    rect_fast(0, FLOOR_Y, SCR_W, 2, COL_MAIN);
    rect_fast(0, FLOOR_Y + 2, SCR_W, SCR_H - FLOOR_Y - 2, COL_ACC);
    draw_bin();
    draw_bowl();
    if (hi_score > 0) {
        draw_text(40, 188, "RECORDE", COL_MAIN, 1);
        draw_num(70, 188, hi_score, 6, COL_MAIN);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            rng_state ^= (unsigned int)ticks;
            sound_off();
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(8, 158, 112, 7, COL_BG);
            if ((frame_no >> 4) & 1)
                draw_text_c(158, "M TECLADO - FOGO JOYSTICK",
                            COL_MAIN, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF, i;
    sfx_start(5);
    for (i = 0; i < 30; i++) {
        frame_wait();
        sfx_tick(1, 0);
    }
    sound_off();
    draw_box(18, 58, 92, 66);
    draw_text_c(66, "FIM DE JOGO", COL_MAIN, 2);
    draw_text(38, 88, "PONTOS", COL_ACC, 1);
    draw_num(66, 88, score, 6, COL_MAIN);
    draw_text(38, 98, "RECORDE", COL_ACC, 1);
    draw_num(70, 98, hi_score, 6, COL_MAIN);
    if (score >= hi_score && score > 0)
        draw_text_c(108, "NOVO RECORDE!", COL_BAD, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(34, 116, 60, 7, COL_BG);
            if ((frame_no >> 4) & 1)
                draw_text_c(116, "FOGO VOLTA", COL_MAIN, 1);
        }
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
    int i;
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    for (i = 0; i < 256; i++)
        page[i] = 0xFF;
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (i = 0; i < 16; i++)
        MC_RECORD[i] = 0;
    for (i = 0; i < 4; i++)
        MC_KEY0[i] = 0xFF;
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
        score = 0;
        lives = 3;
        level = 1;
        collected = 0;
        wrong_count = 0;
        binned = 0;
        shots_fired = 0;
        stuns = 0;
        next_extra = 5000;
        mirror_score();
        while (play_level()) {
            level++;
            if (level > 99)
                level = 99;
        }
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
