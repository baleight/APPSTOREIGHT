#!/bin/sh
# build.sh - compila cornice per l'iPad (ARM statico) con le librerie di NetSurf, per l'app Cornice (app/compila.sh)
cd "$(dirname "$0")"
for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
P=$B/arm-inst; O=${O:-../out/programmi/cornice}; mkdir -p "$(dirname "$O")"
$B/tool/zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O3 -fno-sanitize=undefined -static -Wall -Wno-misleading-indentation -Wno-unused-function -Wl,-z,noexecstack -Wl,--gc-sections \
    -I$P/include -o "$O" cornice.c $P/lib/libjpeg.a $P/lib/libpng16.a $P/lib/libz.a -lm && llvm-objcopy --strip-all "$O" && ls -l "$O"
