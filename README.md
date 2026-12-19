# ZX Spectrum - MC 1000

Jogos do **ZX Spectrum** recriados do zero para o **CCE MC-1000**.
Código, desenhos e sons são originais, inspirados na mecânica dos
jogos originais — nenhum código ou gráfico das fitas foi copiado.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Critério do conjunto: clássicos de 16 KB do Spectrum, que cabem no
MC-1000 de fábrica (16 KB, sem PL48), convertidos em sequências de
4. Cada jogo sai em duas versões de vídeo:

- **RG6/HGR fiel** — 256×192, 2 cores, a geometria exata da tela
  do Spectrum.
- **CG6 colorida** — 128×192, 4 cores, redesenhada, onde a cor
  acrescentar.

**Placar: 4 convertidos** (sequência 01).

## Sequência 01

| Pasta | Jogo | Vídeo | Estado |
|---|---|---|---|
| `jetpac/` | Jetpac — montar o foguete, abastecer e decolar ao próximo planeta | RG6 + CG6 | v1 |
| `pssst/` | Pssst — proteger a planta com a lata certa para cada praga | RG6 + CG6 | v1 |
| `cookie/` | Cookie — levar os ingredientes à tigela e o lixo à lixeira | RG6 + CG6 | v1 |
| `trans-am/` | Trans Am — corrida pelo mapa dos EUA atrás das 8 taças | RG6 + CG6 | v1 |

## Como carregar (MAME4droid)

As fitas WAV/CAS das duas versões estão nos anexos da Release.
Copie o `.wav` desejado para a pasta `roms`, ao lado de
`mc1000.zip`. Ligue a máquina até o prompt do BASIC, monte e
rebobine a fita em Gerenciador de Arquivos → Cassette, digite
`TLOAD` e dê Play no Controle da Fita. Reserva: monte o
`-basic.wav`, digite `LOAD`, Play, depois `RUN`.

Início de jogo: **M** joga no teclado, **fogo** joga no joystick —
não misture os dois. Controles de cada jogo no README da pasta.

## Limites declarados

Fitas com timing rápido para emulador (`-Cz--fast`); hardware real
pede recompilar sem essa opção (`build.sh` de cada jogo). Smoke
tests em emulador não provam carga de fita, leitura real de
teclado/joystick, cores exatas nem ritmo no aparelho. Clássicos de
48 KB do Spectrum exigiriam corte de conteúdo ou a PL48 como
requisito — fora do critério atual do conjunto.
