/*
 * PSSST MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada nas regras classicas do jogo de jardim de 1983 para
 * ZX Spectrum (16 KB): Robbie, o robo-jardineiro, protege com
 * spray inseticida uma planta que cresce no centro da tela.
 * Pragas voadoras tentam devora-la e cada uma so morre com a
 * lata da cor/simbolo certo; as latas ficam em prateleiras nas
 * laterais e Robbie troca de lata encostando nela. Planta
 * devorada custa uma vida; planta que floresce por completo
 * rende bonus e avanca a fase. Nenhum codigo, grafico ou som do
 * original foi copiado; desenhos e sons sao originais.
 *
 * Motor reaproveitado do Missile Command/HERO MC-1000:
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina 0x0100-0x01FF
 *    reinicializada, placar espelhado em MC_SCOREA/MC_SCOREB e
 *    IRQ da ROM NAO encadeada. IRQ propria de 368 Hz (ticks).
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    M = teclado (O/P lados, Q/A sobe/desce, M borrifa);
 *    fogo do joystick = joystick (Q eletrico = desce). Nao misturar.
 *  - Desenho incremental: cena estatica desenhada uma vez;
 *    Robbie/pragas/nuvem so apagam a propria caixa e redesenham,
 *    restaurando planta/prateleiras quando a caixa as cruza.
 *
 * VIDEO - duas versoes do mesmo fonte (coordenadas logicas
 * 256x192; na CG6 o x logico e dividido por 2):
 *  - RG6/HGR (padrao): 256x192, 2 cores, porta 0x80=0x9E
 *    (CSS=1, branco sobre preto). Como a cor e mecanica do jogo,
 *    nesta versao monocromatica lata e praga se distinguem por
 *    FORMA/PADRAO + SIMBOLO: tipo 0 circulo/corpo cheio,
 *    1 triangulo/corpo vazado, 2 quadrado/listras verticais,
 *    3 cruz/xadrez. O simbolo vai no corpo da praga e na lata.
 *  - CG6 (-DCG6_MODE): 128x192, 4 cores, porta 0x80=0x98
 *    (CSS=0: 0 verde, 1 amarelo, 2 azul, 3 vermelho). Fundo azul;
 *    tipos 0 verde, 1 amarelo, 3 vermelho e 2 azul com xadrez
 *    amarelo (o azul puro sumiria no fundo), sempre com o mesmo
 *    simbolo da versao RG6 como reforco.
 * Alvo: MC-1000 de fabrica, 16 KB, sem PL48.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva,
 * advogado OAB-ES 28266.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16

#define SCR_W    256
#define SCR_H    192
#define HUD_H    16
#define GROUND_Y 176
#define PLANT_X  128
#define POT_Y    160
#define MAX_PEST 6
#define N_SHELF  4

/* cores logicas */
#define C_BG     0
#define C_FG     1
#define C_PLANT  2
#define C_FLOWER 3
#define C_ROBBIE 4
#define C_SHELF  5
#define C_TYPE0  6              /* + tipo 0..3 */

#ifdef CG6_MODE
static const unsigned char colmap[10] = {
    2, /* BG azul */ 1, /* FG amarelo */ 0, /* planta verde */
    3, /* flor vermelha */ 1, /* Robbie amarelo */ 0, /* prateleira */
    0, /* tipo0 verde */ 1, /* tipo1 amarelo */
    2, /* tipo2 azul (xadrez amarelo) */ 3  /* tipo3 vermelho */
};
#else
static const unsigned char colmap[10] = {
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1
};
#endif

#ifdef CG6_MODE
static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);
#asm
_plot:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    and 3
    ld (plot_c),a
    ld l,(ix+6)         ; y
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)         ; x
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
plot_core:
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
    ; p = $8000 + y*32 + x/4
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
    ; shift = 6 - (x&3)*2 ; mascara = 3<<shift ; padrao = cor<<shift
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
    ld b,a              ; padrao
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

; span_small: retangulo pequeno com y/h ja validos; recorta so x.
; Entrada: span_x (dw, com sinal), span_y/w/h (db), rect_pat.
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

_rect_fast:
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
#else
static void plot(int x, int y, unsigned char c);
static void hline(int x, int y, int w, unsigned char c);
static void rect_fill(int x, int y, int w, int h, unsigned char c);
#asm
_plot:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor (0/1)
    ld (plot_c),a
    ld l,(ix+6)         ; y
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)         ; x
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
    ld a,h
    or a
    ret nz              ; x fora de 0..255 (inclui negativos)
    ld hl,(plot_y)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 192
    ret nc
    ; p = $8000 + y*32 + x/8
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
    ; mascara = $80 >> (x&7)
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
#asm
_hline:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    or a
    ld a,0
    jr z,hl_fill
    ld a,$FF
hl_fill:
    ld (hl_pat),a
    ld l,(ix+6)         ; w
    ld h,(ix+7)
    ld (hl_w),hl
    ld a,(ix+8)         ; y
    ld (hl_y),a
    ld a,(ix+9)
    or a
    jp nz,hl_ret        ; y fora de 0..255
    ld a,(hl_y)
    cp 192
    jp nc,hl_ret
    ld l,(ix+10)        ; x
    ld h,(ix+11)
    ld (hl_x),hl
    pop ix
    ; recorte a esquerda
    ld hl,(hl_x)
    bit 7,h
    jr z,hl_xok
    ld de,(hl_w)
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld (hl_w),hl
    ld hl,0
    ld (hl_x),hl
hl_xok:
    ld a,(hl_x+1)
    or a
    ret nz              ; x >= 256
    ld hl,(hl_w)
    bit 7,h
    ret nz              ; w negativo
    ld a,h
    or l
    ret z               ; w = 0
    ; recorte a direita: x+w <= 256
    ld de,(hl_x)
    add hl,de
    ld a,h
    or a
    jr z,hl_wok
    ld a,0              ; 256-x (x>0 aqui se estourou)
    ld hl,(hl_x)
    ld a,l
    neg
    ld l,a
    ld h,0
    ld (hl_w),hl
hl_wok:
    ; x2 = x+w-1, b1 = x/8, b2 = x2/8, n = b2-b1
    ld hl,(hl_x)
    ld de,(hl_w)
    add hl,de
    dec hl
    ld a,l
    srl a
    srl a
    srl a
    ld (hl_b2),a
    ld a,(hl_x)
    srl a
    srl a
    srl a
    ld (hl_b1),a
    ld b,a
    ld a,(hl_b2)
    sub b
    ld (hl_n),a
    ; mascaras das bordas
    ld a,(hl_x)
    and 7
    ld e,a
    ld d,0
    ld hl,hl_m1tab
    add hl,de
    ld a,(hl)
    ld (hl_m1),a
    ld hl,(hl_x)
    ld de,(hl_w)
    add hl,de
    dec hl
    ld a,l
    and 7
    ld e,a
    ld d,0
    ld hl,hl_m2tab
    add hl,de
    ld a,(hl)
    ld (hl_m2),a
    ; p = $8000 + y*32 + b1
    ld a,(hl_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(hl_b1)
    ld e,a
    ld d,0
    add hl,de
    ld a,(hl_n)
    or a
    jr z,hl_single
    ; primeiro byte
    ld a,(hl_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(hl_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(hl_n)
    dec a
    jr z,hl_last
    ld b,a
    ld a,(hl_pat)
hl_mid:
    ld (hl),a
    inc hl
    djnz hl_mid
hl_last:
    ld a,(hl_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(hl_pat)
    and b
    or c
    ld (hl),a
    ret
hl_single:
    ld a,(hl_m1)
    ld b,a
    ld a,(hl_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(hl_pat)
    and b
    or c
    ld (hl),a
    ret
hl_ret:
    pop ix
    ret
hl_m1tab: db $FF,$7F,$3F,$1F,$0F,$07,$03,$01
hl_m2tab: db $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
hl_x: dw 0
hl_w: dw 0
hl_y: db 0
hl_pat: db 0
hl_b1: db 0
hl_b2: db 0
hl_n: db 0
hl_m1: db 0
hl_m2: db 0
#endasm
#asm
_rect_fill:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    or a
    ld a,0
    jr z,rf_fill
    ld a,$FF
rf_fill:
    ld (rf_pat),a
    ld a,(ix+6)         ; h
    ld (rf_h),a
    ld a,(ix+7)
    or a
    jp nz,rf_ret
    ld a,(rf_h)
    or a
    jp z,rf_ret
    ld l,(ix+8)         ; w
    ld h,(ix+9)
    ld (rf_w),hl
    ld a,(ix+10)        ; y
    ld (rf_y),a
    ld a,(ix+11)
    or a
    jp nz,rf_ret
    ld a,(rf_y)
    cp 192
    jp nc,rf_ret
    ld l,(ix+12)        ; x
    ld h,(ix+13)
    ld (rf_x),hl
    pop ix
    ; recorte vertical: y+h <= 192
    ld a,(rf_y)
    ld b,a
    ld a,(rf_h)
    add a,b
    jr nc,rf_hok
    ld a,192
    sub b
    ld (rf_h),a
rf_hok:
    ld a,b
    ld c,a
    ld a,(rf_h)
    add a,c
    cp 193
    jr c,rf_hok2
    ld a,192
    sub c
    ld (rf_h),a
rf_hok2:
    ; recorte a esquerda
    ld hl,(rf_x)
    bit 7,h
    jr z,rf_xok
    ld de,(rf_w)
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld (rf_w),hl
    ld hl,0
    ld (rf_x),hl
rf_xok:
    ld a,(rf_x+1)
    or a
    ret nz
    ld hl,(rf_w)
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld de,(rf_x)
    add hl,de
    ld a,h
    or a
    jr z,rf_wok
    ld hl,(rf_x)
    ld a,l
    neg
    ld l,a
    ld h,0
    ld (rf_w),hl
rf_wok:
    ld hl,(rf_x)
    ld de,(rf_w)
    add hl,de
    dec hl
    ld a,l
    srl a
    srl a
    srl a
    ld (rf_b2),a
    ld a,(rf_x)
    srl a
    srl a
    srl a
    ld (rf_b1),a
    ld b,a
    ld a,(rf_b2)
    sub b
    ld (rf_n),a
    ld a,(rf_x)
    and 7
    ld e,a
    ld d,0
    ld hl,rf_m1tab
    add hl,de
    ld a,(hl)
    ld (rf_m1),a
    ld hl,(rf_x)
    ld de,(rf_w)
    add hl,de
    dec hl
    ld a,l
    and 7
    ld e,a
    ld d,0
    ld hl,rf_m2tab
    add hl,de
    ld a,(hl)
    ld (rf_m2),a
    ; p = $8000 + y*32 + b1
    ld a,(rf_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(rf_b1)
    ld e,a
    ld d,0
    add hl,de
    ld (rf_p),hl
    ld a,(rf_h)
    ld (rf_rows),a
rf_row:
    ld hl,(rf_p)
    ld a,(rf_n)
    or a
    jr z,rf_single
    ld a,(rf_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(rf_n)
    dec a
    jr z,rf_last
    ld b,a
    ld a,(rf_pat)
rf_mid:
    ld (hl),a
    inc hl
    djnz rf_mid
rf_last:
    ld a,(rf_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
    jr rf_next
rf_single:
    ld a,(rf_m1)
    ld b,a
    ld a,(rf_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
rf_next:
    ld hl,(rf_p)
    ld de,32
    add hl,de
    ld (rf_p),hl
    ld a,(rf_rows)
    dec a
    ld (rf_rows),a
    jr nz,rf_row
    ret
rf_ret:
    pop ix
    ret
rf_m1tab: db $FF,$7F,$3F,$1F,$0F,$07,$03,$01
rf_m2tab: db $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
rf_x: dw 0
rf_w: dw 0
rf_p: dw 0
rf_y: db 0
rf_h: db 0
rf_pat: db 0
rf_b1: db 0
rf_b2: db 0
rf_n: db 0
rf_m1: db 0
rf_m2: db 0
rf_rows: db 0
#endasm
#endif

/* ---- primitivas em coordenadas logicas 256x192 ---- */
static void plot_l(int x, int y, unsigned char c)
{
#ifdef CG6_MODE
    plot(x >> 1, y, colmap[c]);
#else
    plot(x, y, colmap[c]);
#endif
}

static void rect_l(int x, int y, int w, int h, unsigned char c)
{
    if (w <= 0) return;
    if (h <= 0) return;
#ifdef CG6_MODE
    {
        int cx, cw;
        cx = x >> 1;
        cw = ((x + w) >> 1) - cx;
        if (cw <= 0) cw = 1;
        rect_fast(cx, y, cw, h, colmap[c]);
    }
#else
    rect_fill(x, y, w, h, colmap[c]);
#endif
}

static void hline_l(int x, int y, int w, unsigned char c)
{
    rect_l(x, y, w, 1, c);
}

static void clear_screen(void)
{
#ifdef CG6_MODE
    memset((void *)0x8000, 0xAA, 6144);   /* tudo azul (2,2,2,2) */
#else
    memset((void *)0x8000, 0, 6144);
#endif
}

/* ---------------- fonte 3x5 original ---------------- */
struct glyph { char ch; unsigned char rows[5]; };
static const struct glyph font[] = {
    {' ', {0,0,0,0,0}},
    {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}},
    {'3', {7,1,3,1,7}}, {'4', {5,5,7,1,1}}, {'5', {7,4,7,1,7}},
    {'6', {7,4,7,5,7}}, {'7', {7,1,2,2,2}}, {'8', {7,5,7,5,7}},
    {'9', {7,5,7,1,7}},
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'J', {1,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,5,5,5}}, {'N', {5,6,7,3,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'+', {0,2,7,2,0}}, {'-', {0,0,7,0,0}}, {'.', {0,0,0,0,2}},
    {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}}, {'/', {1,1,2,4,4}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r, col;
    const struct glyph *g;
    for (; *s; s++) {
        g = font;
        while (g->ch && g->ch != *s) g++;
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++)
                if (g->rows[r] & (4 >> col))
                    rect_l(x + col * scale, y + r * scale,
                           scale, scale, c);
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

static void draw_num(int x, int y, long value, int digits,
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
    draw_text(x, y, buf, c, 2);
}

struct txt { unsigned char y, c, scale; const char *s; };
static void draw_texts_c(const struct txt *t, int n)
{
    for (; n > 0; n--, t++)
        draw_text_c(t->y, t->s, t->c, t->scale);
}

/* ---------------- som (AY-3-8910) ----------------
 * Mixer 0x5C: IOA saida, IOB entrada, tons A/B ligados, tom C
 * desligado, ruido so no C (spray). A varredura da matriz
 * reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind;    /* 1 mata 2 troca lata 3 perde 4 bonus
                           5 clique 6 vida extra 7 mordida */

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
    if (kind == 1) sfx_frames = 12;
    else if (kind == 3) sfx_frames = 40;
    else if (kind == 4) sfx_frames = 48;
    else if (kind == 6) sfx_frames = 48;
    else if (kind == 7) sfx_frames = 6;
    else sfx_frames = 6;
}

static void sfx_tick(int dt, int spraying)
{
    if (sfx_frames > 0) {
        sfx_frames -= dt;
        if (sfx_frames <= 0) {
            ay_tone(0, 0, 0);
        } else if (sfx_kind == 1) {
            ay_tone(0, 420 - sfx_frames * 28, 11);  /* sobe */
        } else if (sfx_kind == 3) {
            ay_tone(0, 150 + (40 - sfx_frames) * 14, 12);
        } else if (sfx_kind == 4 || sfx_kind == 6) {
            static const int notes[6] = { 255, 191, 152, 127, 95, 76 };
            ay_tone(0, notes[(48 - sfx_frames) / 8], 11);
        } else if (sfx_kind == 7) {
            ay_tone(0, 620, 8);                     /* mordida */
        } else if (sfx_kind == 2) {
            ay_tone(0, 190, 10);                    /* troca */
        } else {
            ay_tone(0, 700, 7);                     /* clique */
        }
    }
    if (spraying)
        ay_noise(10, 11);
    else
        ay_noise(10, 0);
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
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick sobe ou I */
    if (y1 & 0x04)                        /* Q = desce do joystick */
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;    /* A */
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
 * Pragas em vetores paralelos (SoA): o smoke test le/poe
 * posicoes pelos simbolos do .map. */
int pest_active[MAX_PEST];
int pest_x[MAX_PEST], pest_y[MAX_PEST];
int pest_type[MAX_PEST];
int pest_state[MAX_PEST];       /* 0 voando, 1 comendo, 2 atordoada */
static int pest_timer[MAX_PEST];
static int pest_phase[MAX_PEST];
static int pest_drawn_x[MAX_PEST], pest_drawn_y[MAX_PEST];
static int pest_drawn[MAX_PEST];

int robbie_x, robbie_y, robbie_facing;  /* facing: 1 dir, -1 esq */
int held_type;                          /* -1 sem lata */
int shelf_type[N_SHELF];                /* -1 prateleira vazia */
int plant_growth;                       /* 0..1000 */
long score, hi_score;
int lives, level, kills, pests_alive, spray_frames;
int dbg_pest_x, dbg_pest_y, dbg_pest_type;
static int spawn_timer, swap_cool, hud_dirty;
int frame_no;
static int robbie_drawn_x, robbie_drawn_y, robbie_drawn;
static int spray_on, spray_drawn, spray_x, spray_y, spray_w;
static long next_extra;
static unsigned int rng_state;

static const int shelf_x[N_SHELF] = { 8, 8, 234, 234 };
static const int shelf_y[N_SHELF] = { 46, 104, 46, 104 };
static const int type_points[4] = { 50, 75, 100, 150 };
static const int wobble[8] = { 0, 1, 2, 1, 0, -1, -2, -1 };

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

static void add_score(long points)
{
    score += points;
    hud_dirty = 1;
    mirror_score();
    if (score >= next_extra) {
        next_extra += 10000L;
        if (lives < 9) lives++;
        sfx_start(6);
    }
}

static int plant_top_y(void)
{
    return POT_Y - (26 + (int)(plant_growth * 96L / 1000));
}

/* ---------------- desenho ----------------
 * Simbolo do tipo (7x7 logico), o mesmo na lata e na praga:
 * 0 circulo, 1 triangulo, 2 quadrado, 3 cruz. E ele que
 * identifica o tipo na versao RG6 monocromatica. */
static void draw_symbol(int x, int y, int type, unsigned char c)
{
    int i;
    if (type == 0) {                    /* circulo */
        hline_l(x + 2, y, 3, c);
        hline_l(x + 2, y + 6, 3, c);
        rect_l(x, y + 2, 1, 3, c);
        rect_l(x + 6, y + 2, 1, 3, c);
        plot_l(x + 1, y + 1, c); plot_l(x + 5, y + 1, c);
        plot_l(x + 1, y + 5, c); plot_l(x + 5, y + 5, c);
    } else if (type == 1) {             /* triangulo */
        plot_l(x + 3, y, c);
        plot_l(x + 2, y + 2, c); plot_l(x + 4, y + 2, c);
        plot_l(x + 1, y + 4, c); plot_l(x + 5, y + 4, c);
        hline_l(x, y + 6, 7, c);
    } else if (type == 2) {             /* quadrado */
        hline_l(x, y, 7, c);
        hline_l(x, y + 6, 7, c);
        rect_l(x, y, 1, 7, c);
        rect_l(x + 6, y, 1, 7, c);
    } else {                            /* cruz */
        for (i = 0; i < 7; i++) {
            plot_l(x + i, y + i, c);
            plot_l(x + 6 - i, y + i, c);
        }
    }
}

/* Corpo da praga/lata com o padrao do tipo.
 * RG6: 0 cheio, 1 vazado (so borda), 2 listras, 3 xadrez.
 * CG6: cor do tipo; tipo 2 (azul no fundo azul) vai de xadrez
 * azul/amarelo para nao sumir. */
static void pattern_rect(int x, int y, int w, int h, int type)
{
    int i, j;
#ifdef CG6_MODE
    if (type != 2) {
        rect_l(x, y, w, h, (unsigned char)(C_TYPE0 + type));
        return;
    }
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i += 2)
            if (((i + j) & 2) == 0)
                rect_l(x + i, y + j, 2, 1, C_FG);
#else
    if (type == 0) {
        rect_l(x, y, w, h, C_FG);
    } else if (type == 1) {
        hline_l(x, y, w, C_FG);
        hline_l(x, y + h - 1, w, C_FG);
        rect_l(x, y, 2, h, C_FG);
        rect_l(x + w - 2, y, 2, h, C_FG);
    } else if (type == 2) {
        for (i = 0; i < w; i += 4)
            rect_l(x + i, y, 2, h, C_FG);
        hline_l(x, y, w, C_FG);
        hline_l(x, y + h - 1, w, C_FG);
    } else {
        for (j = 0; j < h; j++)
            for (i = 0; i < w; i += 2)
                if (((i + j) & 2) == 0)
                    rect_l(x + i, y + j, 2, 1, C_FG);
        hline_l(x, y, w, C_FG);
        hline_l(x, y + h - 1, w, C_FG);
    }
#endif
}

/* cor de contraste p/ simbolo sobre o corpo */
static unsigned char symbol_color(int type)
{
#ifdef CG6_MODE
    if (type == 1) return C_BG;         /* azul sobre amarelo */
    if (type == 2) return C_FLOWER;     /* vermelho no xadrez */
    return C_FG;                        /* amarelo no verde/vermelho */
#else
    if (type == 1) return C_FG;         /* corpo vazado: simbolo claro */
    return C_BG;                        /* corpo claro: simbolo escuro */
#endif
}

static void draw_can(int x, int y, int type)
{
    /* lata 14x20: bico, tampa e corpo com padrao + simbolo */
    rect_l(x + 5, y, 4, 3, C_FG);
    rect_l(x + 3, y + 3, 8, 2, C_FG);
    pattern_rect(x, y + 5, 14, 15, type);
    draw_symbol(x + 3, y + 9, type, symbol_color(type));
}

static void draw_shelf(int i)
{
    int x = shelf_x[i], y = shelf_y[i];
    rect_l(x - 4, y, 22, 26, C_BG);
    if (shelf_type[i] >= 0)
        draw_can(x, y, shelf_type[i]);
    rect_l(x - 4, y + 21, 22, 3, C_SHELF);     /* prateleira */
    rect_l(x - 4, y + 24, 3, 4, C_SHELF);
    rect_l(x + 15, y + 24, 3, 4, C_SHELF);
}

/* Desenha a planta so na faixa vertical [y0,y1): apagar um
 * movel que cruza a coluna da planta nao redesenha a planta
 * inteira (era o custo dominante do quadro ao borrifar). */
static void draw_plant_band(int y0, int y1)
{
    int top = plant_top_y();
    int h = POT_Y - top;
    int i, leaf_y, sy0, sy1, r;
    if (y0 < HUD_H) y0 = HUD_H;
    if (y1 > POT_Y + 16) y1 = POT_Y + 16;
    if (y1 <= y0) return;
    rect_l(PLANT_X - 20, y0, 40, y1 - y0, C_BG);
    /* caule (trecho dentro da faixa) */
    sy0 = top + 6;
    if (sy0 < y0) sy0 = y0;
    sy1 = POT_Y;
    if (sy1 > y1) sy1 = y1;
    if (sy1 > sy0)
        rect_l(PLANT_X - 1, sy0, 3, sy1 - sy0, C_PLANT);
    for (i = 0; i < 4; i++) {                          /* folhas */
        leaf_y = top + 14 + i * (h / 4);
        if (leaf_y > POT_Y - 8) break;
        if (leaf_y + 4 <= y0) continue;
        if (leaf_y - 3 >= y1) continue;
        if (i & 1) {
            rect_l(PLANT_X + 2, leaf_y, 14, 4, C_PLANT);
            rect_l(PLANT_X + 12, leaf_y - 3, 6, 3, C_PLANT);
        } else {
            rect_l(PLANT_X - 16, leaf_y, 14, 4, C_PLANT);
            rect_l(PLANT_X - 18, leaf_y - 3, 6, 3, C_PLANT);
        }
    }
    if (top + 6 > y0 && top - 12 < y1) {
        if (plant_growth >= 700) {      /* botao / flor */
            r = (plant_growth >= 900) ? 9 : 5;
            rect_l(PLANT_X - r, top - r, 2 * r, r, C_FLOWER);
            rect_l(PLANT_X - r - 3, top - r + 3, 2 * r + 6, r - 2,
                   C_FLOWER);
            rect_l(PLANT_X - 3, top - r + 2, 6, 5, C_FG);
        } else {                        /* broto */
            rect_l(PLANT_X - 6, top, 5, 4, C_PLANT);
            rect_l(PLANT_X + 2, top, 5, 4, C_PLANT);
        }
    }
    if (y1 > POT_Y) {                   /* vaso */
        rect_l(PLANT_X - 16, POT_Y, 32, 4, C_FLOWER);
        rect_l(PLANT_X - 12, POT_Y + 4, 24, 10, C_FLOWER);
        rect_l(PLANT_X - 8, POT_Y + 14, 16, 2, C_FLOWER);
    }
}

static void draw_plant(void)
{
    draw_plant_band(HUD_H, POT_Y + 16);
}

static void draw_ground(void)
{
    int i;
    rect_l(0, GROUND_Y, SCR_W, SCR_H - GROUND_Y, C_BG);
    hline_l(0, GROUND_Y, SCR_W, C_PLANT);
    for (i = 0; i < 32; i++)            /* tufos de grama */
        rect_l((i * 37 + 9) & 255, GROUND_Y + 3 + (i % 3) * 4,
               4, 2, C_PLANT);
}

static void draw_growth_bar(void)
{
    rect_l(88, HUD_H + 1, 80, 3, C_BG);
    rect_l(88, HUD_H + 1, (int)(plant_growth * 80L / 1000), 3, C_FLOWER);
}

static void draw_hud(void)
{
    int i;
    rect_l(0, 0, SCR_W, HUD_H, C_BG);
    draw_text(2, 3, "PTS", C_FG, 2);
    draw_num(28, 3, score, 6, C_FG);
    draw_text(82, 3, "FASE", C_FG, 2);
    draw_num(116, 3, level, 2, C_FG);
    draw_text(138, 3, "VIDAS", C_FG, 2);
    for (i = 0; i < lives && i < 5; i++)
        rect_l(182 + i * 9, 4, 6, 7, C_ROBBIE);
    /* lata na mao */
    if (held_type >= 0) {
        pattern_rect(238, 2, 12, 12, held_type);
        draw_symbol(241, 5, held_type, symbol_color(held_type));
    } else {
        draw_text(238, 3, "--", C_FG, 2);
    }
    hline_l(0, HUD_H - 1, SCR_W, C_PLANT);
    draw_growth_bar();
    hud_dirty = 0;
}

static void draw_static(void)
{
    int i;
    clear_screen();
    draw_ground();
    for (i = 0; i < N_SHELF; i++)
        draw_shelf(i);
    draw_plant();
    draw_hud();
}

/* Robbie 20x18: cupula, olho, corpo, bico do spray e lata */
static void draw_robbie(int x, int y)
{
    int dir = robbie_facing;
    rect_l(x + 5, y, 10, 3, C_ROBBIE);          /* cupula */
    rect_l(x + 3, y + 3, 14, 6, C_ROBBIE);      /* cabeca */
    rect_l(x + (dir > 0 ? 13 : 5), y + 5, 3, 3, C_BG);  /* olho */
    rect_l(x + 4, y + 9, 12, 6, C_ROBBIE);      /* corpo */
    rect_l(x + 7, y + 11, 6, 2, C_BG);
    rect_l(x + 3, y + 8, 14, 1, C_BG);
    rect_l(x + 9, y, 2, 3, C_BG);
    rect_l(x + 5, y + 15, 4, 3, C_ROBBIE);      /* pes/rodas */
    rect_l(x + 11, y + 15, 4, 3, C_ROBBIE);
    if (held_type >= 0) {                       /* lata na mao */
        int cx;
        cx = (dir > 0) ? x + 16 : x - 2;
        pattern_rect(cx, y + 8, 7, 9, held_type);
        rect_l(cx + 2, y + 6, 3, 2, C_FG);
    }
}

/* Praga 18x12: asas batendo, corpo com padrao, simbolo, cabeca */
static void draw_pest(int i, int x, int y)
{
    int type = pest_type[i];
    int flap = (frame_no >> 2) & 1;
    if (flap) {
        rect_l(x, y, 7, 3, C_FG);
        rect_l(x + 11, y, 7, 3, C_FG);
    } else {
        rect_l(x, y + 3, 7, 3, C_FG);
        rect_l(x + 11, y + 3, 7, 3, C_FG);
    }
    pattern_rect(x + 2, y + 4, 14, 8, type);
    draw_symbol(x + 5, y + 4, type, symbol_color(type));
    rect_l(x + 7, y + 11, 2, 2, C_FG);          /* ferrão/patas */
    rect_l(x + 11, y + 11, 2, 2, C_FG);
}

static void draw_spray(void)
{
    int i, px, py;
    /* nuvem de gotas a frente do Robbie, cor da lata */
    for (i = 0; i < 26; i++) {
        px = spray_x + ((i * 29 + frame_no * 7) % spray_w);
        py = spray_y + ((i * 17 + frame_no * 3) % 18);
        rect_l(px, py, 2, 2,
               (unsigned char)(C_TYPE0 + held_type));
    }
}

/* apaga caixa de um movel e restaura o cenario estatico que
 * ela cruzava (planta, prateleiras, solo, HUD) */
static int box_hits(int x, int y, int w, int h,
                    int x2, int y2, int w2, int h2)
{
    if (x + w <= x2) return 0;
    if (x2 + w2 <= x) return 0;
    if (y + h <= y2) return 0;
    if (y2 + h2 <= y) return 0;
    return 1;
}

static void erase_box(int x, int y, int w, int h)
{
    int i;
    rect_l(x, y, w, h, C_BG);
    if (box_hits(x, y, w, h, PLANT_X - 20, HUD_H, 40, POT_Y + 16))
        draw_plant_band(y, y + h);
    for (i = 0; i < N_SHELF; i++)
        if (box_hits(x, y, w, h, shelf_x[i] - 4, shelf_y[i], 22, 28))
            draw_shelf(i);
    if (y + h > GROUND_Y)
        draw_ground();
    if (y < HUD_H)
        hud_dirty = 1;
    else if (y < HUD_H + 5)
        draw_growth_bar();
}

/* ---------------- logica ---------------- */
static int types_available(void)
{
    int n = 1 + level;                  /* fase1: 2, fase2: 3, 3+: 4 */
    if (n > 4) n = 4;
    return n;
}

static int max_pests(void)
{
    int n = 2 + level;
    if (n > MAX_PEST) n = MAX_PEST;
    return n;
}

static void reset_field(void)
{
    int i;
    for (i = 0; i < MAX_PEST; i++) {
        pest_active[i] = 0;
        pest_drawn[i] = 0;
    }
    for (i = 0; i < N_SHELF; i++)
        shelf_type[i] = i;
    held_type = -1;
    plant_growth = 250;
    robbie_x = 52;
    robbie_y = 84;
    robbie_facing = 1;
    robbie_drawn = 0;
    spray_on = 0;
    spray_drawn = 0;
    spawn_timer = 30;
    swap_cool = 0;
    pests_alive = 0;
}

static void spawn_pest(void)
{
    int i;
    for (i = 0; i < MAX_PEST; i++) {
        if (!pest_active[i]) {
            pest_active[i] = 1;
            pest_state[i] = 0;
            pest_type[i] = rnd() % types_available();
            pest_y[i] = 28 + (rnd() % 60);
            if (rnd() & 1)
                pest_x[i] = 26;
            else
                pest_x[i] = 212;
            pest_timer[i] = 0;
            pest_phase[i] = rnd() & 7;
            pest_drawn[i] = 0;
            pests_alive++;
            return;
        }
    }
}

static void kill_pest(int i)
{
    if (pest_drawn[i])
        erase_box(pest_drawn_x[i], pest_drawn_y[i], 18, 13);
    pest_active[i] = 0;
    pest_drawn[i] = 0;
    pests_alive--;
    kills++;
    add_score(type_points[pest_type[i]]);
    sfx_start(1);
}

static void banner(const char *line1, const char *line2, int sfx)
{
    int i;
    rect_l(48, 66, 160, 52, C_BG);
    rect_l(48, 66, 160, 2, C_FG);
    rect_l(48, 116, 160, 2, C_FG);
    rect_l(48, 66, 2, 52, C_FG);
    rect_l(206, 66, 2, 52, C_FG);
    draw_text_c(76, line1, C_FG, 3);
    draw_text_c(98, line2, C_FG, 2);
    if (sfx) sfx_start(sfx);
    for (i = 0; i < 75; i++) {
        frame_wait();
        frame_no++;
        sfx_tick(1, 0);
    }
    sound_off();
}

/* devolve 1 = floresceu (avanca fase), 0 = planta devorada */
static int play_level(void)
{
    int input, prev = 0, dt, i;
    unsigned int last_ticks = ticks;
    int last_top = plant_top_y();
    int tmp;
    int msg_timer = 0;
    int eat_sfx = 0;

    draw_static();
    for (;;) {
        unsigned int now;
        frame_wait();
        frame_no++;
        now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        input = read_input();

        /* apaga movel na posicao antiga */
        if (spray_drawn) {
            erase_box(spray_x, spray_y, spray_w, 22);
            spray_drawn = 0;
        }
        for (i = 0; i < MAX_PEST; i++)
            if (pest_active[i] && pest_drawn[i]) {
                erase_box(pest_drawn_x[i], pest_drawn_y[i], 18, 13);
                pest_drawn[i] = 0;
            }
        if (robbie_drawn) {
            erase_box(robbie_drawn_x - 2, robbie_drawn_y, 26, 18);
            robbie_drawn = 0;
        }

        /* Robbie */
        if (input & MOVE_LEFT) {
            robbie_x -= 2 * dt;
            robbie_facing = -1;
        }
        if (input & MOVE_RIGHT) {
            robbie_x += 2 * dt;
            robbie_facing = 1;
        }
        if (input & MOVE_UP) robbie_y -= 2 * dt;
        if (input & MOVE_DOWN) robbie_y += 2 * dt;
        if (robbie_x < 4) robbie_x = 4;
        if (robbie_x > 232) robbie_x = 232;
        if (robbie_y < HUD_H + 4) robbie_y = HUD_H + 4;
        if (robbie_y > 152) robbie_y = 152;

        /* troca de lata encostando na prateleira */
        if (swap_cool > 0) swap_cool -= dt;
        if (swap_cool <= 0) {
            for (i = 0; i < N_SHELF; i++) {
                if (box_hits(robbie_x, robbie_y, 20, 18,
                             shelf_x[i], shelf_y[i], 14, 21)) {
                    tmp = held_type;
                    held_type = shelf_type[i];
                    shelf_type[i] = tmp;
                    swap_cool = 30;
                    hud_dirty = 1;
                    sfx_start(2);
                    draw_shelf(i);
                    break;
                }
            }
        }

        /* spray */
        spray_on = 0;
        if (input & MOVE_FIRE) {
            if (held_type >= 0) {
                spray_on = 1;
                spray_frames += dt;
                spray_w = 38;
                spray_y = robbie_y + 1;
                if (robbie_facing > 0)
                    spray_x = robbie_x + 22;
                else
                    spray_x = robbie_x - 38;
                if (spray_x < 0) spray_x = 0;
                if (spray_x + spray_w > SCR_W)
                    spray_x = SCR_W - spray_w;
            } else if (!(prev & MOVE_FIRE)) {
                sfx_start(5);
                msg_timer = 50;
                draw_text_c(182, "PEGUE UMA LATA NA PRATELEIRA",
                            C_FG, 2);
            }
        }
        if (msg_timer > 0) {
            msg_timer -= dt;
            if (msg_timer <= 0)
                draw_ground();
        }

        /* nascimento de pragas */
        spawn_timer -= dt;
        if (spawn_timer <= 0) {
            if (pests_alive < max_pests())
                spawn_pest();
            spawn_timer = 92 - level * 8;
            if (spawn_timer < 45) spawn_timer = 45;
        }

        /* pragas */
        dbg_pest_x = -1;
        dbg_pest_y = -1;
        dbg_pest_type = -1;
        for (i = 0; i < MAX_PEST; i++) {
            int cx, cy, top, tx, ty, step;
            if (!pest_active[i]) continue;
            cx = pest_x[i] + 9;
            cy = pest_y[i] + 6;
            top = plant_top_y();

            /* atingida pelo spray? */
            if (spray_on) {
                if (cx >= spray_x && cx < spray_x + spray_w &&
                    cy >= spray_y && cy < spray_y + 20) {
                    if (pest_type[i] == held_type) {
                        kill_pest(i);
                        continue;
                    }
                    if (pest_state[i] != 2) {
                        /* lata errada: so atordoa e empurra */
                        pest_state[i] = 2;
                        pest_timer[i] = 20;
                        if (robbie_facing > 0) pest_x[i] += 8;
                        else pest_x[i] -= 8;
                        sfx_start(5);
                    }
                }
            }

            if (pest_state[i] == 2) {           /* atordoada */
                pest_timer[i] -= dt;
                if (pest_timer[i] <= 0) pest_state[i] = 0;
            } else if (pest_state[i] == 1) {    /* comendo */
                plant_growth -= 3 * dt;
                eat_sfx -= dt;
                if (eat_sfx <= 0) {
                    eat_sfx = 15;
                    sfx_start(7);
                }
                pest_y[i] = top + 8 + (i % 3) * 12;
            } else {                            /* voando p/ a planta */
                tx = PLANT_X - 9 + ((i & 1) ? 14 : -14);
                ty = top + 8 + (i % 3) * 12;
                step = dt;
                if (level >= 4) step++;
                if (pest_x[i] < tx) {
                    pest_x[i] += step;
                    if (pest_x[i] > tx) pest_x[i] = tx;
                } else if (pest_x[i] > tx) {
                    pest_x[i] -= step;
                    if (pest_x[i] < tx) pest_x[i] = tx;
                }
                if (pest_y[i] < ty) {
                    pest_y[i] += step;
                    if (pest_y[i] > ty) pest_y[i] = ty;
                } else if (pest_y[i] > ty) {
                    pest_y[i] -= step;
                    if (pest_y[i] < ty) pest_y[i] = ty;
                }
                if (pest_x[i] == tx && pest_y[i] == ty)
                    pest_state[i] = 1;
            }
            if (pest_x[i] < 24) pest_x[i] = 24;
            if (pest_x[i] > 214) pest_x[i] = 214;
            if (pest_y[i] < HUD_H + 4) pest_y[i] = HUD_H + 4;
            if (pest_y[i] > 158) pest_y[i] = 158;
            if (dbg_pest_x < 0) {
                dbg_pest_x = pest_x[i];
                dbg_pest_y = pest_y[i];
                dbg_pest_type = pest_type[i];
            }
        }

        /* planta cresce (se nao estiver sendo devorada rapido) */
        plant_growth += dt;
        if (plant_top_y() != last_top) {
            last_top = plant_top_y();
            draw_plant();
            draw_growth_bar();
        }

        /* desenha movel */
        for (i = 0; i < MAX_PEST; i++) {
            if (!pest_active[i]) continue;
            pest_drawn_x[i] = pest_x[i];
            pest_drawn_y[i] = pest_y[i] +
                wobble[(frame_no >> 2) + pest_phase[i] & 7];
            if (pest_state[i] == 1) pest_drawn_y[i] = pest_y[i];
            draw_pest(i, pest_drawn_x[i], pest_drawn_y[i]);
            pest_drawn[i] = 1;
        }
        draw_robbie(robbie_x, robbie_y);
        robbie_drawn_x = robbie_x;
        robbie_drawn_y = robbie_y;
        robbie_drawn = 1;
        if (spray_on) {
            draw_spray();
            spray_drawn = 1;
        }
        if (hud_dirty) draw_hud();
        sfx_tick(dt, spray_on);
        prev = input;

        if (plant_growth >= 1000) {
            plant_growth = 1000;
            draw_plant();
            draw_hud();
            add_score(500L + 250L * level);
            banner("FLORESCEU!", "BONUS DA PLANTA", 4);
            return 1;
        }
        if (plant_growth <= 0) {
            plant_growth = 0;
            banner("DEVORADA!", "A PLANTA SE FOI", 3);
            return 0;
        }
    }
}

/* ---------------- titulo e fim de jogo ---------------- */
static void wait_fire_prompt(int y, const char *msg)
{
    int input, prev = 0xFFFF;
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
            rect_l(28, y, 200, 12, C_BG);
            if ((frame_no >> 4) & 1)
                draw_text_c(y, msg, C_FG, 2);
        }
    }
}

static void title_screen(void)
{
    int i;
    score = 0;
    level = 1;
    lives = 3;
    reset_field();
    plant_growth = 820;
    held_type = 3;
    robbie_x = 92;
    robbie_y = 126;
    robbie_facing = 1;
    draw_static();
    /* pragas de enfeite e Robbie com a lata da cruz */
    pest_type[0] = 3;
    pest_type[1] = 0;
    pest_type[2] = 1;
    pest_type[3] = 2;
    draw_pest(0, 150, 122);
    draw_pest(1, 52, 140);
    draw_pest(2, 182, 140);
    draw_robbie(robbie_x, robbie_y);
    /* painel do titulo */
    rect_l(36, 22, 184, 88, C_BG);
    rect_l(36, 22, 184, 2, C_FG);
    rect_l(36, 108, 184, 2, C_FG);
    rect_l(36, 22, 2, 88, C_FG);
    rect_l(218, 22, 2, 88, C_FG);
    draw_text_c(30, "PSSST", C_FG, 7);
    {
        static const struct txt lines[] = {
            {70, C_FG, 2, "PROTEJA A PLANTA"},
            {82, C_FG, 2, "LATA CERTA MATA PRAGA"},
            {94, C_FG, 2, "O/P Q/A - M BORRIFA"}
        };
        draw_texts_c(lines, 3);
    }
    rect_l(40, 179, 176, 12, C_BG);
    draw_text_c(180, "MARCELO COELHO SILVA", C_FG, 2);
    if (hi_score > 0) {
        draw_text(84, 164, "RECORDE", C_FG, 2);
        draw_num(142, 164, hi_score, 6, C_FG);
    }
    for (i = 0; i < N_SHELF; i++)
        draw_shelf(i);
    wait_fire_prompt(114, "M TECLADO - FOGO JOYSTICK");
}

static void game_over_screen(void)
{
    rect_l(48, 52, 160, 76, C_BG);
    rect_l(48, 52, 160, 2, C_FG);
    rect_l(48, 126, 160, 2, C_FG);
    rect_l(48, 52, 2, 76, C_FG);
    rect_l(206, 52, 2, 76, C_FG);
    draw_text_c(62, "FIM DE JOGO", C_FG, 3);
    draw_text(84, 92, "PONTOS", C_FG, 2);
    draw_num(134, 92, score, 6, C_FG);
    draw_text(84, 104, "RECORDE", C_FG, 2);
    draw_num(134, 104, hi_score, 6, C_FG);
    if (score >= hi_score && score > 0)
        draw_text_c(116, "NOVO RECORDE!", C_FLOWER, 2);
    wait_fire_prompt(136, "FOGO VOLTA");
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
        page[i] = 0xFF;             /* musica/shape/etc. desligados */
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
#ifdef CG6_MODE
    z80_outp(0x80, 0x98);           /* MC6847 CG6, CSS=0 */
#else
    z80_outp(0x80, 0x9E);           /* MC6847 RG6, CSS=1 */
#endif
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        score = 0;
        level = 1;
        lives = 3;
        kills = 0;
        spray_frames = 0;
        next_extra = 10000L;
        mirror_score();
        for (;;) {
            reset_field();
            if (play_level()) {
                level++;
                if (level > 99) level = 99;
            } else {
                lives--;
                if (lives <= 0) break;
            }
        }
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
