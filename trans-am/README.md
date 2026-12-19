# TRANS AM — MC-1000

Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266

Conversão homebrew, escrita do zero, do clássico de corrida vista de
cima **Trans Am** (Ultimate, ZX Spectrum, 1983) para o **CCE MC-1000**
de fábrica (16 KB, sem PL48). Implementação original: nenhum código,
gráfico, mapa ou som do original foi copiado; desenhos, mapa e sons
são próprios, feitos para o hardware do MC-1000.

## O jogo

Você atravessa um mapa dos Estados Unidos com rolagem em todas as
direções procurando as **8 taças** espalhadas pelo país. O
combustível é limitado: pare nos **postos de gasolina** para
reabastecer. **Três carros rivais** perseguem você e batem no seu
carro; árvores, montanhas, prédios e o oceano são obstáculos — bater
forte danifica o carro. Fora da estrada o carro anda mais devagar
(terra e areia do deserto).

- **Taça:** +1000 pontos. Recolher as 8 vence a corrida, com bônus
  de tempo (até +5000, menor quanto mais demorar).
- **Vidas:** 3 tentativas. Dano total (barra de dano cheia) ou ficar
  sem gasolina parado fora de um posto custa uma vida; você renasce
  no último posto visitado, com tanque cheio e dano zerado.
- **Posto:** pare sobre ele (velocidade baixa) e o tanque enche.
- **HUD:** pontos, tempo, taças recolhidas, vidas, barras de
  gasolina e dano e o **minimapa** dos EUA com as estradas, o seu
  ponto piscando e os pontos das taças que faltam.
- **Rivais:** perseguem o seu carro; cada batida deles causa dano.
  Logo após renascer ou levar uma batida, o carro pisca por alguns
  instantes (invulnerável).

## Versões de vídeo (duas fitas)

| Versão | Modo | Resolução | Visual |
|---|---|---|---|
| **RG6** (fiel) | RG6/HGR, porta 0x80=0x9E | 256×192, 2 cores | Estrada preta com bordas brancas; terreno e oceano pretos; árvores, montanhas, prédios, postos e taças distinguidos pela forma. Minimapa 52×40. |
| **CG6** (colorida) | CG6, porta 0x80=0x98, CSS=0 | 128×192, 4 cores | Terreno verde, estrada amarela, oceano azul, montanhas/rivais/postos vermelhos, seu carro azul, taças vermelhas com miolo amarelo. Janela do mundo mais alta (escala 1/2). Minimapa 26×20. |

Cada versão tem fita principal **gaming/TLOAD** e variante de reserva
**BASIC** (`LOAD`/`RUN`), em `.wav` e `.cas`:

- `transam-rg6.wav` / `transam-rg6.cas` — RG6, TLOAD (principal)
- `transam-cg6.wav` / `transam-cg6.cas` — CG6, TLOAD (principal)
- `transam-rg6-basic.wav` / `.cas` — RG6, LOAD/RUN (reserva)
- `transam-cg6-basic.wav` / `.cas` — CG6, LOAD/RUN (reserva)

Prévias: `preview-rg6.png`, `preview-rg6-title.png`,
`preview-cg6.png`, `preview-cg6-title.png`.

## Como carregar (MAME4droid)

1. Copie o `.wav` escolhido para a pasta `MAME4droid/roms` do
   celular.
2. Inicie o MC-1000 sem cartucho/fita e espere o prompt `OK`.
3. Monte a fita no cassete do emulador e rebobine.
4. Digite `TLOAD`, aperte **Play** no cassete e aguarde a carga;
   o jogo entra sozinho na tela de título.
5. Reserva BASIC: use a fita `-basic`, digite `LOAD`, aperte
   **Play** e, ao terminar, `RUN`.

Se o joystick de tela não responder no MAME4droid, ligue a opção
**“JOYSTICK A (P1) keyboard mapping” = On** nas configurações do
emulador.

## Controles

Quem começa escolhe o controle — **não misture teclado e joystick**
na mesma partida (limitação da matriz do MC-1000):

- **Teclado:** aperte **M** na tela de título para começar.
  **O** vira à esquerda, **P** vira à direita, **Q** acelera,
  **A** freia e, com o carro parado, engata a ré.
- **Joystick:** aperte o **fogo** na tela de título para começar.
  Esquerda/direita viram, cima acelera, baixo freia/dá ré.

No fim de jogo ou na vitória, o fogo (ou M) volta ao título.

## Limites declarados

- **Mapa menor e mais esquemático** que o do Spectrum: 52×40 tiles
  (mundo de 832×640 unidades), forma aproximada dos EUA com Grandes
  Lagos, Flórida, deserto do sudoeste, Rochosas, Apalaches, grade de
  estradas e uma diagonal tipo Rota 66. Foi o tamanho que coube nos
  16 KB nas duas versões de vídeo e nas fitas gaming/BASIC.
- **Direção com 16 rumos** (o carro vira em passos de 22,5°).
- **Taça recolhida ao passar pelo tile dela** (não exige parar).
- **Sem som de motor** — só efeitos (taça, batida, posto, morte,
  vitória e aviso de gasolina), por falta de espaço.
- **Ritmo:** a lógica roda a ~15 passos/s com compensação de tempo,
  então velocidade e cronômetro são reais; mas o desenho, com
  rolagem em todas as direções no Z80 de 3,58 MHz, fica em torno de
  **4–7 quadros/s** em emulador genérico durante a rolagem rápida —
  o movimento é aos saltos, como nos jogos de rolagem da época.
- **Fitas com timing rápido** (`-Cz--fast`), pensado para emulador.
  Para hardware real, recompile sem essa opção (ver `build.sh`).
- Fonte 3×5 própria; letras como M, N e S são esquemáticas.

## Testes

Smoke tests em emulador Z80 genérico (`tests/smoke_z80.py`),
executando os binários gaming das duas versões:

- **RG6: 29/29 verificações OK**
- **CG6: 29/29 verificações OK**

Cobrem: porta de vídeo (0x9E/0x98), direção do AY (reg7), linhas da
matriz varridas, página do modo de jogo, vetor IM1, título, início
por M e por fogo, HUD/janela/minimapa, acelerar/virar/frear/ré nos
dois controles, rolagem da câmera, recolher taça e pontuar,
reabastecer no posto, batida em obstáculo com dano, tempo correndo,
rival perseguindo e batendo, morte custando vida e renascimento,
fim de jogo, vitória na 8ª taça com bônus e retorno ao título. As
prévias PNG são geradas pelo próprio smoke.

**O que o smoke não prova:** carga real de fita (WAV/CAS), teclado e
joystick reais, cores exatas, ritmo e som no aparelho, nem o
comportamento dos modos RG6/CG6 no MAME4droid ou em hardware real.
As variantes BASIC foram compiladas do mesmo fonte e conferidas por
tamanho/BSS, mas não passaram pelo smoke. Nada foi testado no
MAME4droid nem em hardware real nesta entrega.

## Arquivos

- `src/transam.c` — fonte único das duas versões (CG6 com
  `-DVIDEO_CG6`); `src/map.h` — mapa empacotado (3 bits/tile).
- `tools/gen_map.py` — gerador do mapa original (imprime o mapa em
  ASCII e regenera `src/map.h`).
- `build.sh` — compila as 4 variantes com z88dk `+mc1000`
  (usa `~/workspace/projects/freeway-mc1000/tools/z88dk` se existir;
  senão, o `zcc` do PATH) e gera `.bin`, `.cas`, `.wav` e `.map`.
- `tests/smoke_z80.py` — smoke parametrizado:
  `python3 tests/smoke_z80.py transam-rg6 rg6` e
  `python3 tests/smoke_z80.py transam-cg6 cg6`.
- Binários gaming: RG6 15.359 bytes, CG6 15.253 bytes; variantes
  BASIC: RG6 15.112, CG6 15.006. BSS até 0x3CFF/0x3C95 (gaming) e
  0x3EDD/0x3E73 (BASIC) — pilha BASIC com ~290/400 bytes de margem.
