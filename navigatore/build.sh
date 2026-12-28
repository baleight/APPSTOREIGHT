#!/bin/sh
# build.sh - compila nv, la parte dell'app Navigatore che riceve le immagini, per l'iPad (ARM statico), con la libjpeg di browser/build-arm.sh
cd "$(dirname "$0")"
for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
P=$B/arm-inst; O=${O:-../out/programmi/nv}; mkdir -p "$(dirname "$O")"
$B/tool/zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O2 -fno-sanitize=undefined -static -Wall -Wl,-z,noexecstack -Wl,--gc-sections -ffunction-sections -fdata-sections -I$P/include \
    -o "$O" nv.c $P/lib/libjpeg.a && llvm-objcopy --strip-all "$O" && ls -l "$O"
