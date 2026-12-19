# Pssst MC-1000

Conversão homebrew do clássico de jardim de 1983 (Ultimate,
ZX Spectrum 16 KB) para o **CCE MC-1000**, recriada do zero em
C (z88dk, alvo `+mc1000`). Código, desenhos e sons são
originais — nenhuma ROM, código ou arte do original foi
copiado ou baixado.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266**

Sequência 01 do conjunto **ZX Spectrum → MC-1000** (pedido de
2026-12-18). Entrega local, ainda não publicada. Alvo:
MC-1000 de fábrica, **16 KB, sem PL48**.

## O jogo

Você é **Robbie**, o robô-jardineiro com spray inseticida,
protegendo uma **planta que cresce no centro da tela** (a
barrinha sob o placar mostra o crescimento até a flor).
**Pragas** voadoras entram pelas laterais, voam até a planta
e começam a comê-la. Cada praga **só morre com a lata do
tipo certo**: as quatro latas ficam em **prateleiras nas
laterais** (duas de cada lado) e Robbie **troca de lata
encostando nela** — a lata que ele tinha fica na prateleira.
Borrifar com a lata errada só atordoa e empurra a praga.
Robbie começa **sem lata**: pegue uma antes de borrifar.

- Planta **devorada** (crescimento a zero): perde uma vida
  (3 vidas; vida extra a cada 10.000 pontos).
- Planta que **floresce por completo**: bônus de
  500 + 250 × fase e avança a fase — mais pragas, mais
  rápidas e de mais tipos (fase 1: 2 tipos, fase 2: 3,
  fase 3 em diante: os 4).
- Pontos por praga: 50 / 75 / 100 / 150 conforme o tipo.
  Recorde guardado enquanto o programa estiver ligado.
- Som AY original: spray (ruído), abate, troca de lata,
  mordidas, planta devorada e fanfarra da flor.

## As duas versões de vídeo

Mesmo fonte, coordenadas lógicas 256×192; muda o modo do
MC6847 (e a leitura do código de cores, que é mecânica do
jogo):

### RG6/HGR — `pssst-rg6.wav` (fiel, 256×192, 2 cores)

Porta `0x80 = 0x9E` (CSS=1, branco sobre preto), como no
Missile Command MC-1000. **Nesta versão monocromática não há
cor para distinguir lata de praga: o tipo se lê pela forma,
pelo padrão do corpo e por um símbolo**, o mesmo na lata e
na praga:

| Tipo | Símbolo | Corpo da praga/lata |
|---|---|---|
| 0 | círculo ○ | cheio |
| 1 | triângulo △ | vazado (só a borda) |
| 2 | quadrado □ | listras verticais |
| 3 | cruz ✕ | xadrez |

O símbolo também aparece no ícone da lata na mão, no canto
do placar.

### CG6 — `pssst-cg6.wav` (colorida, 128×192, 4 cores)

Porta `0x80 = 0x98` (CSS=0: verde, amarelo, azul, vermelho),
fundo azul de jardim. O código de cores volta: tipo 0
**verde**, 1 **amarelo**, 3 **vermelho** e 2 **azul em
xadrez com amarelo** (azul puro sumiria no fundo azul). Os
símbolos da versão RG6 continuam desenhados como reforço.
Custo declarado: metade da resolução horizontal (128 contra
256), desenhos mais largos em relação à tela.

## Controles

Quem começa escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9). Não misture os modos no meio da partida.

| Ação | Teclado (começar por `M`) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover o Robbie | `O`/`P` esquerda/direita, `Q`/`A` sobe/desce | direções |
| Borrifar | `M` (segurar) | botão de fogo (segurar) |
| Título/fim: começar/voltar | `M` | botão de fogo |

O spray sai na direção para onde o Robbie está virado (último
movimento horizontal). Se o joystick de tela do MAME4droid
não responder mesmo começando pelo fogo, confira nas
configurações da máquina/DIP switches a opção **"JOYSTICK A
(P1) keyboard mapping" = On**; sem ela o joystick 1 não entra
na matriz e nenhum código do jogo consegue ligá-la de dentro.

## Como carregar no MAME4droid Current (Android)

Arquivos principais: **`pssst-rg6.wav`** ou **`pssst-cg6.wav`**
(fita em áudio, carregamento de cerca de 2 min 30 s).

1. Copie o `.wav` escolhido para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`).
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

- **Versão alternativa (BASIC):** `pssst-rg6-basic.wav` ou
  `pssst-cg6-basic.wav`, monte do mesmo jeito, rebobine,
  digite **`LOAD`**, dê Play e, no prompt `OK`, digite
  **`RUN`**.
- Confira rebobinar antes de tentar de novo e dar Play depois
  do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. As fitas foram geradas com `-Cz--fast` (timing
rápido, para emulador); para hardware real, recompilar sem
esse flag (`build.sh`).

## Modo de jogo do MC-1000

Como nos outros jogos do conjunto: fita principal com
`-subtype=gaming` (TLOAD, origem `0x0100`, entrada `0x0200`),
página de variáveis `0x0100`–`0x01FF` reinicializada na
partida (música/shape desligados, ganchos como `RET`, placar
espelhado em `MC_SCOREA`/`MC_SCOREB`), IRQ da ROM **não**
encadeada — IRQ própria de 368 Hz só contando ticks, entrada
pela matriz direta do AY-3-8910 (reg7 reescrito a cada
varredura) e desenho incremental sem piscada (cena estática
uma vez; Robbie/pragas/nuvem apagam só a própria caixa,
restaurando planta e prateleiras por faixa).

## Limites declarados

- **RG6 é monocromática**: tipo se distingue por
  forma/padrão/símbolo (tabela acima), não por cor.
- **CG6 tem 128 px de largura** e o tipo 2 é xadrez
  azul/amarelo, não azul puro (fundo azul).
- Quatro tipos de praga/lata; spray sem limite de carga
  (a lata não esvazia) e sem itens bônus além da flor.
  Um jogador só.
- A troca de lata é por contato com a prateleira, com uma
  pausa curta para não trocar de volta no mesmo encosto.
- Ritmo medido no emulador genérico do smoke: ~15 quadros/s
  com compensação por dt; no aparelho pode variar.

## Testes — o que o smoke prova e o que não prova

`tests/smoke_z80.py` roda os dois binários gaming num
emulador Z80 genérico (sem BIOS): simula AY-3-8910 com a
direção do reg7 imposta (começando errada de propósito),
porta `0x80` e IRQ de 368 Hz, e lê/põe variáveis do `.map`.
**58/58 verificações OK (29 na RG6 + 29 na CG6)**: vídeo
(`0x9E`/`0x98`), página do modo de jogo, vetor IM1 próprio,
título desenhado, partida nos dois modos de entrada (Robbie
nos 4 sentidos no teclado e no joystick, com o bit Q como
baixo no modo joystick), pegar/trocar lata na prateleira,
lata errada não mata, lata certa borrifada mata e pontua,
praga alcança a planta e come, planta floresce com bônus e
avança para a fase 2, planta devorada sem vidas leva ao fim
de jogo e o fogo volta ao título. As prévias
`preview-rg6.png`, `preview-cg6.png` e os títulos
`preview-*-title.png` saem do framebuffer desse teste.

**O que ele não prova:** carga da fita, leitura real do
teclado/joystick, cores exatas, ritmo e som no aparelho —
isso só o teste no MAME4droid do Marcelo confirma. Se algo
sair deslocado ou em modo errado, uma foto da tela resolve o
diagnóstico.

## Arquivos

- `src/pssst.c` — código-fonte completo e original
  (~1.980 linhas; as duas versões saem dele, CG6 com
  `-DCG6_MODE`).
- `pssst-rg6.bin` / `.cas` / `.wav` — RG6 principal
  (modo de jogo/TLOAD); `pssst-rg6-basic.*` — reserva
  `LOAD` + `RUN`.
- `pssst-cg6.bin` / `.cas` / `.wav` — CG6 principal;
  `pssst-cg6-basic.*` — reserva `LOAD` + `RUN`.
- `pssst-*.map` — símbolos dos builds (o smoke lê as
  variáveis por eles).
- `build.sh` — recompila as quatro variantes com o z88dk
  local do projeto do Freeway.
- `tests/smoke_z80.py` — smoke test das duas versões
  (`python3 tests/smoke_z80.py`, ou `rg6`/`cg6`).
- `preview-rg6.png` / `preview-cg6.png` — prévia da partida
  de cada versão; `preview-rg6-title.png` /
  `preview-cg6-title.png` — títulos.
