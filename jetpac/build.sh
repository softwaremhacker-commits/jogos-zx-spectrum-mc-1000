#!/bin/sh
# Recompila o Jetpac MC-1000 nas DUAS versoes de video (RG6/HGR
# fiel 256x192 branco/preto e CG6 colorida 128x192) e, de cada
# uma, a fita principal do modo de jogo (TLOAD) e a reserva
# BASIC (LOAD+RUN). Usa o z88dk local do projeto do Freeway se
# existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
for cand in ../../../../projects/freeway-mc1000/tools/z88dk \
            ../freeway-mc1000/tools/z88dk; do
    if [ -x "$cand/bin/zcc" ]; then
        Z88DK_HOME="$(cd "$cand" && pwd)"
        PATH="$Z88DK_HOME/bin:$PATH"
        ZCCCFG="$Z88DK_HOME/lib/config"
        export Z88DK_HOME PATH ZCCCFG
        break
    fi
done
zcc +mc1000 -subtype=gaming -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -DVIDEO_RG6=1 \
    -Cz--audio -Cz--fast -o jetpac-rg6 src/jetpac.c
cp jetpac-rg6 jetpac-rg6.bin
zcc +mc1000 -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -DVIDEO_RG6=1 \
    -Cz--audio -Cz--fast -o jetpac-rg6-basic src/jetpac.c
cp jetpac-rg6-basic jetpac-rg6-basic.bin
zcc +mc1000 -subtype=gaming -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -DVIDEO_RG6=0 \
    -Cz--audio -Cz--fast -o jetpac-cg6 src/jetpac.c
cp jetpac-cg6 jetpac-cg6.bin
zcc +mc1000 -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -DVIDEO_RG6=0 \
    -Cz--audio -Cz--fast -o jetpac-cg6-basic src/jetpac.c
cp jetpac-cg6-basic jetpac-cg6-basic.bin
ls -lh jetpac-rg6.bin jetpac-rg6.cas jetpac-rg6.wav \
       jetpac-rg6-basic.bin jetpac-rg6-basic.cas \
       jetpac-rg6-basic.wav \
       jetpac-cg6.bin jetpac-cg6.cas jetpac-cg6.wav \
       jetpac-cg6-basic.bin jetpac-cg6-basic.cas \
       jetpac-cg6-basic.wav
