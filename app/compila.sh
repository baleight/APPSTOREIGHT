#!/usr/bin/env bash
# compila.sh USCITA [ID...] - compila le app per l'iPad in USCITA/app/ID (il modulo, la parte per Internet e i programmi) e ne disegna le
# icone in USCITA/icone. Poi: negozio.py pubblica USCITA/app USCITA/icone NEGOZIO. Senza ID: tutte.
#   SISTEMA = la cartella "sorgenti" di Linux per iPad 1 (se no si cerca qui accanto); gli altri percorsi in SISTEMA/percorsi.sh
#   PROG = dove sono i programmi gia' compilati (foto/build.sh, musica/build.sh...)
set -euo pipefail
QUI="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; O="$(realpath -m "$1")"; shift
S="${SISTEMA:-}"; [ -n "$S" ] || for d in "$QUI"/.. "$QUI"/../../*/sorgenti "$QUI"/../../*; do [ -f "$d/desktop/moduli.py" ] && { S="$(realpath "$d")"; break; }; done
[ -f "$S/desktop/moduli.py" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0 ..." >&2; exit 1; }
. "$S/percorsi.sh"
[ $# -gt 0 ] || set -- $(cd "$QUI" && ls */scheda.txt | cut -d/ -f1); IDS="$(printf "$QUI/%s," "$@")"; IDS="${IDS%,}"; M="$S/desktop/moduli.py"
C=(-fno-stack-protector -ffreestanding -nostdlib -I"$NOLIBC" -include nolibc.h -w)
ARM=(arm-none-eabi-gcc -O2 -march=armv7-a -marm -Wl,-z,noexecstack "${C[@]}" -I"$KHDR/include")
mkdir -p "$O/gen" "$O/icone"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
python3 -I "$M" sistema "$O/gen" "${ARM[@]}"
python3 -I "$M" app "$O/gen" "$O/app" "$IDS" "${ARM[@]}"
ACC=("$B/arm-tool/arm-cc" -fno-sanitize=undefined -I"$B/arm-inst/include" -I"$B/arm-inst/include/libpng16")
python3 -I "$M" nomi "$O/gen" "${ACC[@]}"
python3 -I "$M" motore "$O/gen" "$O/app" "$IDS" "${ACC[@]}"
for i in "$@"; do for p in $(sed -n 's/^programmi //p' "$QUI/$i/scheda.txt"); do
    f=""; for d in ${PROG:-"$QUI/../out/programmi"}; do [ -f "$d/$p" ] && { f="$d/$p"; break; }; done
    s="$(cd "$QUI/.." && grep -l "programmi/$p}" */build.sh | cut -d/ -f1)"      # la cartella coi suoi sorgenti: se sono cambiati dopo, va rifatto
    [ -n "$f" ] || { echo "$i: manca il programma $p: lancia $s/build.sh" >&2; exit 1; }
    v="$(find "$QUI/../$s" -name '*.[ch]' ! -name '*_prova.c' -newer "$f" -printf '%f ')"; [ -z "$v" ] || { echo "$i: $p e' piu' vecchio di $v: rilancia $s/build.sh" >&2; exit 1; }
    install -m755 "$f" "$O/app/$i/$p"; done; done
for i in "$@"; do d="$(sed -n 's/^dati //p' "$QUI/$i/scheda.txt")"; [ -z "$d" ] || install -m644 "$QUI/$i/$d"/* "$O/app/$i/"; done        # dati CARTELLA: i file che l'app si porta dietro
# le icone le disegna il codice delle app: si fanno girare qui sul PC
H=(gcc -m32 -O1 -static -fno-pic -no-pie -fno-builtin "${C[@]}" -DUI_TEST -DAPPDIR="\"$T/app\"" -DRUNDIR="\"$T/run\"" -DFBDEV="\"$T/fb\""); mkdir "$T/run"
python3 -I "$M" sistema "$T/gen" "${H[@]}" >/dev/null; "${H[@]}" -I"$T/gen" -o "$T/ipadui" "$S/desktop/ipadui.c"
python3 -I "$M" app "$T/gen" "$T/app" "$IDS" "${H[@]}"; "$T/ipadui" icone "$O/icone"
