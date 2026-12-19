# Jetpac MC-1000

Conversão homebrew do clássico **Jetpac** (Ultimate, ZX Spectrum
16 KB, 1983) para o **CCE MC-1000**, recriada do zero em C
(z88dk, alvo `+mc1000`). Implementação original: nenhum código,
desenho ou som do original foi copiado, e nenhuma ROM foi usada —
regras recriadas, sprites e sons próprios para o hardware do
MC-1000.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Sequência 01 do conjunto **ZX Spectrum → MC-1000** (pedido de
Marcelo em 2026-12-18: Jetpac, Pssst, Cookie e Trans Am).
Entrega local, sem publicação. Alvo: MC-1000 de fábrica, **16 KB,
sem PL48**. Reaproveita o motor do Missile Command / Space
Invaders MC-1000: desenho incremental sem piscada, leitura direta
da matriz do teclado pelo AY-3-8910, IRQ própria de 368 Hz só
contando ticks, temporização compensada por dt e modo de jogo
inicializado (página de variáveis 0x0100–0x01FF reinicializada,
placar espelhado em MC_SCOREA/B, IRQ da ROM não encadeada).

## Duas versões de vídeo (mesma fonte)

- **RG6/HGR — versão fiel** (`jetpac-rg6.wav`): 256×192, 2 cores
  (branco sobre preto), porta `0x80 = 0x9E`, VRAM em `0x8000`,
  1 bit/pixel. Resolução horizontal do Spectrum, cena em linhas
  sobre fundo escuro. Custo declarado: só 2 cores.
- **CG6 — versão colorida redesenhada** (`jetpac-cg6.wav`):
  128×192, 4 cores, porta `0x80 = 0x98` (CSS=0:
  verde/amarelo/azul/vermelho), 2 bits/pixel. Aqui a cor
  acrescenta: céu azul, astronauta e foguete amarelos (faixas
  vermelhas/verdes conforme a fase), plataformas e solo verdes,
  tanque de combustível vermelho, alienígenas
  vermelhos/verdes/amarelos por tipo e laser vermelho. Custo
  declarado: metade da resolução horizontal.

De cada versão há a fita principal do **modo de jogo**
(`-subtype=gaming`, carregamento por `TLOAD`) e a reserva
**BASIC** (`-basic`, `LOAD` + `RUN`), em `.wav` (MAME) e `.cas`
(outros emuladores).

## O jogo

- Tela única com solo, base de lançamento no centro e **3
  plataformas** (duas laterais e uma alta à esquerda do centro,
  para o foguete decolar livre pelo meio). O astronauta anda,
  voa com a mochila a jato (gravidade + empuxo) e pousa nas
  plataformas e no solo.
- **Montar o foguete:** as 3 peças (base, meio e nariz) caem do
  céu uma a uma, na ordem; recolha encostando e solte sobrevoando
  a base — a peça cai e encaixa na pilha.
- **Abastecer:** com o foguete montado, caem tanques de
  combustível, um a um; são **6 tanques** (medidor ao lado da
  base). Com o tanque cheio, encoste no foguete para embarcar:
  ele **decola**, pousa no próximo planeta e o ciclo recomeça
  (foguete desmontado, faixa de outra cor).
- **Alienígenas** voadores matam no contato; o tipo muda a cada
  fase, em ciclo de 8 padrões: meteoro diagonal, disco em
  senoide, bolha viva sobe-e-desce, caçador que persegue, bolha
  à deriva, jato rápido que alinha na sua altura, orbe em
  senoide ampla e dardo que rebate nas bordas. Fases mais altas
  têm mais alienígenas simultâneos (3 até 6) e mais rápidos;
  ocasionalmente mistura o tipo da fase anterior.
- **Laser horizontal** na direção para onde o astronauta olha,
  atravessando a tela. De vez em quando cai uma **gema bônus**.
- **Pontos:** alienígena 25, peça 100, tanque 100, gema 250,
  decolagem 200 + 50 por fase já vencida. **4 vidas**, vida extra
  a cada 5.000 pontos, renascimento piscando (invulnerável por
  instantes) com o progresso do foguete preservado. Recorde
  guardado enquanto o programa estiver ligado.
- Som AY original: laser, empuxo (ruído), pegar/entregar peça,
  explosões, morte, vida extra e decolagem.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: cima=I, baixo=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Esquerda/direita | `O` / `P` | direções |
| Empuxo (subir) | `Q` | cima |
| Atirar | `M` (ou espaço) | botão de fogo |
| Título/fim: começar/voltar | `M` | botão de fogo |

Não misture os modos no meio da partida: no modo teclado, `Q`
empurra; no modo joystick, o mesmo ponto elétrico é o "baixo"
(ignorado — quem desce é a gravidade).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`jetpac-rg6.wav`** (fiel) ou
**`jetpac-cg6.wav`** (colorida).

1. Copie o `.wav` para a pasta **`MAME4droid/roms`** do celular
   (nome exato, sem sufixo `(1)`).
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos) → **File Manager →
   Cassette** → selecione o `.wav`.
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `jetpac-rg6-basic.wav` ou
  `jetpac-cg6-basic.wav`, monte do mesmo jeito, rebobine, digite
  **`LOAD`**, dê Play e, no prompt `OK`, digite **`RUN`**.
- Confira rebobinar antes de tentar de novo e dar Play depois do
  `TLOAD`/`LOAD`.

As fitas foram geradas com `-Cz--fast` (timing rápido, para
emulador); para hardware real, recompilar sem esse flag.

## Limites declarados

- O astronauta atravessa o foguete e as laterais das plataformas
  (colisão só com o topo das plataformas, o solo e o teto da
  tela); a entrega da carga e o embarque são automáticos ao
  sobrevoar/encostar na base, sem botão de soltar.
- Um jogador só; sem a tela de nome/recorde do original. O
  placar tem teto de 30.000 pontos (inteiro de 16 bits).
- A tela de título leva ~1,5 s para desenhar (desenho em C do
  sccz80); durante a partida o desenho é incremental.
- Para caber nos 16 KB de fábrica nas duas versões (binários de
  ~15,4 KB, BSS terminando em 0x3D0D no RG6 gaming e 0x3F19 no
  CG6 BASIC), os desenhos são tabelas de retângulos escaladas e
  o astronauta não tem animação de pernas ao andar.

## Testes — o que o smoke prova e o que não prova

`tests/smoke_z80.py` roda o binário gaming de cada versão num
emulador Z80 genérico (sem BIOS): simula o AY-3-8910 com a
direção do reg7 imposta (começando errada de propósito), a porta
`0x80` e a IRQ de 368 Hz, e lê variáveis do `.map`.
**RG6: 33/33 verificações OK. CG6: 33/33 verificações OK** —
modo de vídeo, página do modo de jogo, vetor IM1 próprio, título,
partida nos dois modos de entrada (andar O/P, empuxo Q e do
joystick, pouso, laser), peça que cai/recolhe/entrega montando a
1ª seção, laser matando alienígena, último tanque enchendo,
embarque, decolagem e pouso na fase 2 desmontado, morte por
contato, renascimento, fim de jogo e volta ao título.
`preview-rg6.png` / `preview-cg6.png` e os `preview-title-*.png`
saem do framebuffer desse teste.

**O que ele não prova:** carga da fita, leitura real do
teclado/joystick, ritmo e som no aparelho — aguardando o teste do
Marcelo no MAME4droid (inclusive confirmar o RG6 na tela dele).
Se algo sair deslocado ou em modo errado, uma foto da tela
resolve o diagnóstico.

## Arquivos

- `src/jetpac.c` — fonte única das duas versões (~1.900 linhas;
  `-DVIDEO_RG6=1` fiel, `-DVIDEO_RG6=0` colorida).
- `jetpac-rg6.bin` / `.cas` / `.wav` — RG6 principal
  (modo de jogo/TLOAD, 15.373 bytes; BSS até 0x3D0D).
- `jetpac-rg6-basic.bin` / `.cas` / `.wav` — RG6 reserva
  `LOAD` + `RUN` (15.126 bytes; BSS até 0x3EEB).
- `jetpac-cg6.bin` / `.cas` / `.wav` — CG6 principal
  (modo de jogo/TLOAD, 15.419 bytes; BSS até 0x3D3B).
- `jetpac-cg6-basic.bin` / `.cas` / `.wav` — CG6 reserva
  `LOAD` + `RUN` (15.172 bytes; BSS até 0x3F19).
- `*.map` — símbolos de cada build (o smoke lê as variáveis).
- `build.sh` — recompila as quatro fitas com o z88dk local do
  projeto do Freeway.
- `tests/smoke_z80.py` — smoke test parametrizado:
  `python3 tests/smoke_z80.py jetpac-rg6 rg6` ou
  `python3 tests/smoke_z80.py jetpac-cg6 cg6` (regenera as
  prévias da versão).
- `preview-rg6.png`, `preview-cg6.png`, `preview-title-rg6.png`,
  `preview-title-cg6.png` — prévias do framebuffer do smoke.
