#!/bin/sh
# build.sh - compila yt per l'iPad (ARM statico): FFmpeg ridotto (ffmpeg.sh), piu' curl, OpenSSL, zlib e libjpeg di browser/build-arm.sh
cd "$(dirname "$0")"
for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
P=$B/arm-inst; F=${FFMPEG:-$T/ffmpeg/arm-inst}; O=${O:-../out/programmi/yt}; mkdir -p "$(dirname "$O")"
[ -f "$F/lib/libavcodec.a" ] || { echo "Manca FFmpeg: lancia prima youtube/ffmpeg.sh" >&2; exit 1; }
$B/tool/zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O3 -fno-sanitize=undefined -static -Wall -Wl,-z,noexecstack -Wl,--gc-sections -ffunction-sections -fdata-sections -I$F/include -I$P/include \
    -o "$O" yt.c $F/lib/libavformat.a $F/lib/libavcodec.a $F/lib/libavutil.a $P/lib/libcurl.a $P/lib/libssl.a $P/lib/libcrypto.a $P/lib/libz.a $P/lib/libjpeg.a -lm -lpthread && llvm-objcopy --strip-all "$O" && ls -l "$O"
