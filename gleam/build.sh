#!/bin/sh
# build.sh - compila "sfondo" per l'iPad (ARM statico) con le librerie di NetSurf, e mette le immagini e le icone (icone.sh) accanto: le usa l'app Tema Gleam (app/compila.sh)
# Escono in out: programmi/sfondo} programmi/icone.raw} programmi/gleam-chiaro.jpg} programmi/gleam-scuro.jpg} programmi/gleam-aurora.jpg} programmi/gleam-patagonia.jpg}
cd "$(dirname "$0")"
for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
P=$B/arm-inst; O=${O:-../out/programmi}; mkdir -p "$O"
$B/tool/zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O3 -fno-sanitize=undefined -static -Wall -Wno-misleading-indentation -Wl,-z,noexecstack -Wl,--gc-sections \
    -I$P/include -o "$O/sfondo" sfondo.c $P/lib/libjpeg.a -lm && llvm-objcopy --strip-all "$O/sfondo" && cp icone.raw gleam-*.jpg "$O/" && ls -l "$O/sfondo"
