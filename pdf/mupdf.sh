#!/usr/bin/env bash
# mupdf.sh [pc] - compila MuPDF per l'iPad (ARM statico) o, con "pc", per le prove sul PC: solo le librerie, senza HTML, JavaScript e
# caratteri asiatici. L'archivio lo scarica terzi/scarica.sh; poi build.sh
set -euo pipefail
cd "$(dirname "$0")"; for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
[ -d "$MU" ] || { mkdir -p "$MU.x"; tar xf "$T/pdf/dl/mupdf-1.28.7-source.tar.gz" -C "$MU.x" --strip-components=1; mv "$MU.x" "$MU"; }; cd "$MU"
O="HAVE_X11=no HAVE_GLUT=no HAVE_CURL=no HAVE_LIBCRYPTO=no HAVE_OBJCOPY=no HAVE_LIBDL=no html=no xps=no svg=no mujs=no extract=no tofu=yes tofu_cjk=yes build=release"
if [ "${1:-}" = pc ]; then exec nice make -j"${J:-4}" $O OUT=build/pc libs; fi
sh "$S/browser/arm-tool.sh" "$B"; A="$(cd "$B" && pwd)/arm-tool/arm"
exec nice make -j"${J:-4}" $O OS=Linux OUT=build/arm CC="$A-cc" CXX="$A-c++" LD="$A-cc" AR="$A-ar" RANLIB="$A-ranlib" \
    XCFLAGS="-O2 -mfpu=neon -fno-sanitize=undefined -ffunction-sections -fdata-sections -DHAVE_PTHREAD=0" HAVE_PTHREAD=no libs
