#!/usr/bin/env bash
# ffmpeg.sh - compila per l'iPad (ARM statico, NEON) le parti di FFmpeg che servono a yt: H.264 e AAC dentro MP4, nient'altro. E' LGPL: niente
# pezzi GPL. L'archivio lo scarica terzi/scarica.sh ffmpeg; poi build.sh
set -euo pipefail
cd "$(dirname "$0")"; for S in "${SISTEMA:-}" .. ../../*/sorgenti ../../*; do [ -f "$S/percorsi.sh" ] && break; done
[ -f "$S/percorsi.sh" ] || { echo "Servono i sorgenti del sistema: SISTEMA=/percorso/di/sorgenti $0" >&2; exit 1; }; S="$(cd "$S" && pwd)"; . "$S/percorsi.sh"
V=ffmpeg-8.1.4; F="$(realpath -m "$T")/ffmpeg"; [ -f "$F/dl/$V.tar.xz" ] || { echo "Manca l'archivio: lancia prima terzi/scarica.sh ffmpeg" >&2; exit 1; }
[ -d "$F/src/$V" ] || { mkdir -p "$F/src/x"; tar xf "$F/dl/$V.tar.xz" -C "$F/src/x" --strip-components=1; mv "$F/src/x" "$F/src/$V"; }
sh "$S/browser/arm-tool.sh" "$B"; A="$(cd "$B" && pwd)/arm-tool/arm"; mkdir -p "$F/arm"; cd "$F/arm"
[ -f ffbuild/config.mak ] || "$F/src/$V/configure" --prefix="$F/arm-inst" --enable-cross-compile --arch=arm --cpu=armv7-a --target-os=linux --cc="$A-cc" --cxx="$A-c++" --ar="$A-ar" --ranlib="$A-ranlib" \
    --nm=llvm-nm --strip=llvm-strip --host-cc=gcc --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-avdevice --disable-avfilter --disable-swscale \
    --disable-swresample --disable-bzlib --disable-zlib --disable-iconv --disable-debug --disable-shared --enable-static --enable-pthreads --enable-neon --enable-vfp --enable-vfpv3 --enable-inline-asm \
    --enable-decoder=h264,aac --enable-parser=h264,aac --enable-demuxer=mov --enable-protocol=file \
    --extra-cflags="-fno-sanitize=undefined -ffunction-sections -fdata-sections -mfpu=neon -mfloat-abi=hard" --extra-ldflags="-static -Wl,--gc-sections"
nice make -j"${J:-4}" && make install >/dev/null && ls -l "$F"/arm-inst/lib/*.a
