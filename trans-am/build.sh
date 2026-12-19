#!/bin/sh
# Recompila o Trans Am MC-1000 nas duas versoes de video
# (RG6 fiel e CG6 colorida), cada uma com a fita principal do
# modo de jogo (TLOAD) e a reserva BASIC (LOAD + RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o
# do PATH. As fitas saem com -Cz--fast (emulador); para
# hardware real, recompilar sem esse flag.
set -e
cd "$(dirname "$0")"
FREEWAY_TOOLS="$HOME/workspace/projects/freeway-mc1000/tools/z88dk"
if [ -x "$FREEWAY_TOOLS/bin/zcc" ]; then
    Z88DK_HOME="$FREEWAY_TOOLS"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
python3 tools/gen_map.py > /tmp/transam-map.txt
# RG6/HGR 256x192 (fiel)
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o transam-rg6 src/transam.c
cp transam-rg6 transam-rg6.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o transam-rg6-basic src/transam.c
cp transam-rg6-basic transam-rg6-basic.bin
# CG6 128x192 colorida (redesenhada)
zcc +mc1000 -subtype=gaming -create-app -m -O3 -DVIDEO_CG6 -Cz--audio -Cz--fast -o transam-cg6 src/transam.c
cp transam-cg6 transam-cg6.bin
zcc +mc1000 -create-app -m -O3 -DVIDEO_CG6 -Cz--audio -Cz--fast -o transam-cg6-basic src/transam.c
cp transam-cg6-basic transam-cg6-basic.bin
ls -lh transam-rg6.bin transam-rg6.cas transam-rg6.wav \
       transam-rg6-basic.bin transam-rg6-basic.cas transam-rg6-basic.wav \
       transam-cg6.bin transam-cg6.cas transam-cg6.wav \
       transam-cg6-basic.bin transam-cg6-basic.cas transam-cg6-basic.wav
