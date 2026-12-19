# Cookie MC-1000

Conversão homebrew do clássico **Cookie** (Ultimate, ZX Spectrum
16 KB, 1983) para o **CCE MC-1000**, recriada do zero em C
(z88dk, alvo `+mc1000`). Implementação, desenhos e sons são
originais — nenhum código, gráfico ou ROM do original foi
copiado ou baixado.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266**

Sequência 01 do conjunto **ZX Spectrum → MC-1000** (pedido de
Marcelo em 2026-12-18). Entrega local, sem publicação.
Reaproveita o motor do Missile Command/HERO/Freeway MC-1000:
modo de jogo inicializado (fita principal `-subtype=gaming`,
TLOAD, página de variáveis `0x0100`–`0x01FF` reinicializada,
IRQ da ROM não encadeada, IRQ própria de 368 Hz só contando
ticks, placar espelhado em `MC_SCOREA`/`MC_SCOREB`), leitura
direta da matriz pelo AY-3-8910 (reg7 reescrito a cada
varredura), desenho incremental sem piscada (apaga só os
sprites, recompõe só os trechos do cenário tocados) e
temporização compensada por dt. Alvo: **MC-1000 de 16 KB de
fábrica, sem PL48**.

## Versões de vídeo (mesma fonte, duas fitas)

- **RG6/HGR — versão fiel**: 256×192, 2 cores (branco/preto),
  porta `0x80 = 0x9E`, como no Missile Command. Grade lógica
  128×192: cada pixel lógico ocupa 2×1 pixels RG6. Ingredientes
  e itens errados se distinguem pela forma; os errados levam um
  **X** bem visível. Fita principal: `cookie-rg6.wav` / `.cas`.
- **CG6 — versão paralela colorida redesenhada**: 128×192,
  4 cores, porta `0x80 = 0x98`, CSS=0 (0=verde, 1=amarelo,
  2=azul, 3=vermelho), como no HERO. Fundo azul, prateleiras e
  tigela verdes, Charlie e ingredientes amarelo/verde e **itens
  errados vermelhos** — a cor separa o certo do errado. Fita
  principal: `cookie-cg6.wav` / `.cas`.

Cada versão tem ainda a reserva BASIC (`LOAD` + `RUN`):
`cookie-rg6-basic.wav` e `cookie-cg6-basic.wav` (com `.cas`).

## O jogo

Você é **Charlie**, cozinheiro com um saco de farinha, numa
despensa de tela única com prateleiras, a **tigela de mistura**
no centro do chão e uma **lixeira** no canto esquerdo.

- **Ingredientes** (açúcar, ovo, manteiga, leite e chocolate)
  voam pela despensa ricocheteando. A receita da fase aparece
  no topo (ícone + quantidade que falta de cada um).
- **Jato de farinha** atordoa o que estiver na frente de
  Charlie: o item cai, pousa numa prateleira ou no chão e fica
  atordoado por alguns segundos (estrelinhas). Aí dá para
  **empurrar** o item pela prateleira/chão até derrubá-lo na
  tigela, ou **segurá-lo na cabeça/saco** ficando embaixo dele
  enquanto cai — Charlie carrega o item e solta sozinho ao
  chegar sobre a tigela (ou a lixeira).
- **Itens errados** (lata, garrafa e saco de lixo) também voam
  e podem ser atordoados do mesmo jeito, mas **não podem cair
  na tigela**: se caírem, estragam a mistura — **−150 pontos**
  e volta um ingrediente para a receita. O destino deles é a
  **lixeira** (+50 pelo descarte certo).
- Ingrediente certo na tigela: **+100** (a mais, fora da
  receita: +50). Atordoar: +10 (ingrediente) ou +5 (errado).
  Completar a receita: **bônus de 400 + 100×fase** e a próxima
  fase pede mais ingredientes, com itens mais rápidos, mais
  itens simultâneos e mais itens errados.
- **Contato com item voando atordoa Charlie** por ~1,5 s; um
  segundo golpe ainda atordoado **tira uma vida**. São 3 vidas,
  com vida extra a cada 5.000 pontos (placar com teto de
  30.000). Recorde guardado enquanto o programa estiver ligado.
- Som AY original: jato de farinha (ruído), atordoamento,
  tigela, penalidade, golpe, tampa da lixeira e fanfarra de
  fase/vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**.

| Ação | Teclado (começar por `M`) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover Charlie | `O`/`P` lados, `Q`/`A` sobe/desce | direções |
| Jato de farinha | `M` | botão de fogo |
| Título/fim: começar/voltar | `M` (espaço também) | botão de fogo |

O jato sai **na direção para onde Charlie está virado** (a
última direção apertada, inclusive para cima/baixo). Charlie
voa livre pela despensa (sobe/desce sem gravidade), como
subindo pelas prateleiras. Não misture os modos no meio da
partida: no modo teclado, `Q` sobe; no modo joystick, o mesmo
ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina a
opção **"JOYSTICK A (P1) keyboard mapping" = On**.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`cookie-rg6.wav`** (fiel) ou
**`cookie-cg6.wav`** (colorido).

1. Copie o `.wav` escolhido para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`).
2. Abra o MAME4droid e inicie o **MC-1000 vazio**, até o
   prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos) → **File Manager →
   Cassette** → selecione o `.wav`.
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `cookie-rg6-basic.wav` ou
  `cookie-cg6-basic.wav`, monte do mesmo jeito, rebobine,
  digite **`LOAD`**, dê Play e, no prompt `OK`, digite
  **`RUN`**.
- Confira rebobinar antes de tentar de novo e dar Play depois
  do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. As fitas foram geradas com `-Cz--fast` (timing rápido,
para emulador); para hardware real, recompilar sem esse flag
(ver `build.sh`).

## Limites declarados

- **Ritmo**: com a tela cheia (6 itens + Charlie), o desenho
  incremental em C do sdcc/sccz80 deixa o quadro desenhado
  lento no emulador genérico (~4–8 quadros/s desenhados, com
  compensação por dt mantendo boa parte da velocidade do
  jogo); com poucos itens o ritmo é cheio. É o limite mais
  visível desta conversão.
- **Adaptações declaradas**: lixeira para descartar os itens
  errados; Charlie carrega item atordoado na cabeça/saco e
  solta sobre a tigela/lixeira; segundo golpe ainda atordoado
  tira vida; receita mostrada por ícones no topo; Charlie voa
  livre (sem gravidade nem plataformas para ele — as
  prateleiras seguram os itens). Um jogador só.
- No **RG6** só há 2 cores: a separação certo/errado é pela
  forma e pelo X dos itens errados. No **CG6** a resolução
  horizontal é metade (128), compensada pela cor.
- Placar com teto de 30.000 pontos (inteiro de 16 bits).

## Testes — o que o smoke prova e o que não prova

`tests/smoke_z80.py` roda cada binário gaming num emulador Z80
genérico (sem BIOS), simulando AY-3-8910 com a direção do reg7
imposta (começando errada de propósito), porta `0x80` e IRQ de
368 Hz, lendo variáveis do `.map` e posicionando itens por poke
na estrutura `items` (surgimentos congelados para o cenário
ser determinístico; a mecânica exercitada é a do jogo).

**RG6: 32/32 verificações OK. CG6: 32/32 verificações OK.**
Cobrem: porta de vídeo (`0x9E`/`0x98`), página do modo de jogo
inicializada, vetor IM1 próprio, título desenhado, início por
`M` e pelo fogo do joystick, Charlie nos 4 sentidos nos dois
modos (com o bit Q como baixo no modo joystick), ingredientes
surgindo, farinha atordoando, ingrediente certo na tigela
pontuando e cumprindo a receita, item errado na tigela com
penalidade (−150 e volta ingrediente), descarte na lixeira,
contato atordoando Charlie, receita completa avançando para a
fase 2, segundo golpe atordoado tirando a última vida, fim de
jogo e volta ao título. `preview-rg6.png`, `preview-cg6.png` e
os `preview-*-title.png` saem do framebuffer desse teste
(melhor quadro amostrado, aspecto 4:3).

**O que ele não prova:** carga da fita, leitura real do
teclado/joystick, ritmo e som no aparelho — isso só o teste do
Marcelo no MAME4droid confirma. Se algo sair deslocado, com
cor errada ou lento demais, uma foto da tela resolve o
diagnóstico.

## Arquivos

- `src/cookie.c` — fonte única e original das duas versões
  (CG6 com `-DVIDEO_CG6`).
- `cookie-rg6.bin` / `.cas` / `.wav` — RG6 principal
  (modo de jogo/TLOAD, 15.391 bytes; BSS termina em `0x3D1F`,
  pilha até `0x3FFF` nos 16 KB).
- `cookie-cg6.bin` / `.cas` / `.wav` — CG6 principal
  (15.356 bytes; BSS até `0x3CFC`).
- `cookie-rg6-basic.bin` / `.cas` / `.wav` — RG6 reserva
  `LOAD` + `RUN` (15.144 bytes; BSS até `0x3EFD`).
- `cookie-cg6-basic.bin` / `.cas` / `.wav` — CG6 reserva
  (15.109 bytes; BSS até `0x3EDA`).
- `cookie-*.map` — símbolos dos builds (o smoke lê por eles).
- `build.sh` — recompila as quatro fitas com o z88dk local do
  projeto do Freeway.
- `tests/smoke_z80.py` — smoke test parametrizado
  (`python3 tests/smoke_z80.py cookie-rg6 rg6` e
  `python3 tests/smoke_z80.py cookie-cg6 cg6`).
- `preview-rg6.png` / `preview-cg6.png` — prévia da partida
  nas duas versões; `preview-rg6-title.png` /
  `preview-cg6-title.png` — prévia do título.
