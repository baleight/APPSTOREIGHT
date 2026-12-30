#!/bin/sh
# build.sh - compila se per l'iPad (ARM statico), per l'app SendEight (app/compila.sh), con l'OpenSSL di browser/build-arm.sh. "build.sh pc FILE": per le prove, coi controlli di gcc
cd "$(dirname "$0")"
[ "$1" = pc ] && exec gcc -g -O1 -Wall -Wno-misleading-indentation -Wno-unused-function -Wno-format-truncation -DPROVA -fsanitize=${SAN:-address,undefined} -o "$2" se.c -lssl -lcrypto -lpthread
for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
P=$B/arm-inst; O=${O:-../out/programmi/se}; mkdir -p "$(dirname "$O")"
$B/tool/zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O2 -fno-sanitize=undefined -static -Wall -Wno-misleading-indentation -Wno-unused-function -Wl,-z,noexecstack -Wl,--gc-sections -ffunction-sections -fdata-sections -I$P/include \
    $EXTRA -o "$O" se.c $P/lib/libssl.a $P/lib/libcrypto.a -lpthread && llvm-objcopy --strip-all "$O" && ls -l "$O"
