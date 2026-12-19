#!/bin/sh
# Recompila o Cookie MC-1000 nas duas versoes de video:
#   cookie-rg6  (RG6/HGR 256x192, porta 0x80=0x9E, TLOAD)
#   cookie-cg6  (CG6 128x192/4 cores, porta 0x80=0x98, TLOAD)
# e as reservas BASIC (LOAD+RUN) de cada uma.
# Usa o z88dk local do projeto do Freeway se existir.
set -e
cd "$(dirname "$0")"
# caminho ate a raiz de projetos a partir daqui:
# proactivity/jogos-zx-spectrum-mc1000/sequencia-01/cookie
FREEWAY="$PWD/../../../../projects/freeway-mc1000"
if [ -x "$FREEWAY/tools/z88dk/bin/zcc" ]; then
    Z88DK_HOME="$FREEWAY/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o cookie-rg6 src/cookie.c
cp cookie-rg6 cookie-rg6.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o cookie-rg6-basic src/cookie.c
cp cookie-rg6-basic cookie-rg6-basic.bin
zcc +mc1000 -subtype=gaming -create-app -m -O3 -DVIDEO_CG6 -Cz--audio -Cz--fast -o cookie-cg6 src/cookie.c
cp cookie-cg6 cookie-cg6.bin
zcc +mc1000 -create-app -m -O3 -DVIDEO_CG6 -Cz--audio -Cz--fast -o cookie-cg6-basic src/cookie.c
cp cookie-cg6-basic cookie-cg6-basic.bin
ls -lh cookie-rg6.bin cookie-rg6.cas cookie-rg6.wav \
       cookie-rg6-basic.bin cookie-rg6-basic.cas cookie-rg6-basic.wav \
       cookie-cg6.bin cookie-cg6.cas cookie-cg6.wav \
       cookie-cg6-basic.bin cookie-cg6-basic.cas cookie-cg6-basic.wav
