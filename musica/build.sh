#!/bin/sh
# build.sh - compila musica per l'iPad (ARM statico), per l'app Musica (app/compila.sh). minimp3/minimp3.h: CC0.
cd "$(dirname "$0")"
for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
O=${O:-../out/programmi/musica}; mkdir -p "$(dirname "$O")"
$B/tool/zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O2 -fno-sanitize=undefined -static -Wall -Wno-misleading-indentation -Wno-unused-function -Wl,-z,noexecstack -Wl,--gc-sections \
    -o "$O" musica.c && llvm-objcopy --strip-all "$O" && ls -l "$O"
