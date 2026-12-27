#!/bin/sh
# build.sh - compila pdf per l'iPad (ARM statico): prima MuPDF con mupdf.sh, poi questo. Va nel pacchetto di Libri (app/compila.sh).
cd "$(dirname "$0")"
for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
P=$B/arm-inst; O=${O:-../out/programmi/pdf}
mkdir -p "$(dirname "$O")"
$B/tool/zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O2 -fno-sanitize=undefined -static -Wall -Wno-misleading-indentation -Wno-unused-function -Wl,-z,noexecstack -Wl,--gc-sections \
    -I$P/include -I$MU/include -o "$O" pdf.c $MU/build/arm/libmupdf.a $MU/build/arm/libmupdf-third.a $P/lib/libjpeg.a $P/lib/libpng16.a $P/lib/libz.a -lm && llvm-objcopy --strip-all "$O" && ls -l "$O"
