#!/bin/sh
# Recompila o Pssst MC-1000 nas duas versoes de video:
#   RG6/HGR 256x192 (fiel, monocromatica) e CG6 128x192 (colorida),
# cada uma com fita principal gaming/TLOAD e reserva BASIC LOAD+RUN.
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../../../../projects/freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../../../../projects/freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
# RG6/HGR (padrao)
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o pssst-rg6 src/pssst.c
cp pssst-rg6 pssst-rg6.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o pssst-rg6-basic src/pssst.c
cp pssst-rg6-basic pssst-rg6-basic.bin
# CG6 colorida
zcc +mc1000 -subtype=gaming -create-app -m -O3 -DCG6_MODE -Cz--audio -Cz--fast -o pssst-cg6 src/pssst.c
cp pssst-cg6 pssst-cg6.bin
zcc +mc1000 -create-app -m -O3 -DCG6_MODE -Cz--audio -Cz--fast -o pssst-cg6-basic src/pssst.c
cp pssst-cg6-basic pssst-cg6-basic.bin
ls -lh pssst-rg6.bin pssst-rg6.cas pssst-rg6.wav \
       pssst-rg6-basic.bin pssst-rg6-basic.cas pssst-rg6-basic.wav \
       pssst-cg6.bin pssst-cg6.cas pssst-cg6.wav \
       pssst-cg6-basic.bin pssst-cg6-basic.cas pssst-cg6-basic.wav
