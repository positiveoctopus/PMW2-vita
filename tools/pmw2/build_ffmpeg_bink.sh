#!/usr/bin/env bash
# Builds the small FFmpeg subset (Bink demuxer, video and audio decoders only) that plays the game's own .bik files.
#   tools/pmw2/build_ffmpeg_bink.sh vita|linux   -> work/ffmpeg/<target>/{include,lib}
# FFmpeg is LGPL 2.1+ (no GPL or nonfree parts enabled). The source is fetched, never committed.
set -euo pipefail
cd "$(dirname "$0")/../.."
TARGET=${1:?vita or linux}
TAG=n7.1.6
COMMIT=bfc1195a2bc9b3d88cd4d1fddfb23193a6ef08ee
VERSION="$COMMIT fft8192"
ROOT=$PWD/work/ffmpeg
SRC=${FFMPEG_SRC:-$ROOT/src}
OUT=$ROOT/$TARGET
if [ -f "$OUT/lib/libavformat.a" ] && [ "$(cat "$OUT/commit" 2>/dev/null)" = "$VERSION" ]; then exit 0; fi
mkdir -p "$ROOT"
[ -d "$SRC" ] || git clone -q --depth 1 -b "$TAG" https://github.com/FFmpeg/FFmpeg "$SRC"
[ "$(git -C "$SRC" rev-parse HEAD)" = "$COMMIT" ] || { echo "unexpected FFmpeg revision in $SRC" >&2; exit 1; }
# FFmpeg reserves 16 MB of tables for transforms of up to 2 million points; Bink sound needs 4096 at most.
for n in 16384 32768 65536 131072 262144 524288 1048576 2097152; do
  sed -i -e "/^    SR_TABLE($n) /d" -e "/^DECL_SR_CODELET($n,/d" -e "/ff_tx_fft${n}_ns_def/d" "$SRC/libavutil/tx_template.c"
done
OPTS=(--disable-everything --disable-programs --disable-doc --disable-network --disable-autodetect
      --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --disable-postproc
      --disable-debug --disable-pthreads --enable-static --disable-shared
      --enable-demuxer=bink --enable-decoder=bink,binkaudio_dct,binkaudio_rdft --prefix="$OUT")
if [ "$TARGET" = vita ]; then
  export VITASDK="${VITASDK:-$HOME/vitasdk}" PATH="${VITASDK:-$HOME/vitasdk}/bin:$PATH"
  # Enums are 4 bytes here but unsigned: FFmpeg's int*/enum* mix is only a warning-level difference.
  OPTS+=(--enable-cross-compile --cross-prefix=arm-vita-eabi- --arch=armv7-a --cpu=cortex-a9 --target-os=none
         --extra-cflags="-mfpu=neon -mfloat-abi=hard -Wl,-q -Wno-incompatible-pointer-types")
else
  OPTS+=(--cc="gcc -m32" --arch=x86_32 --target-os=linux --disable-x86asm)
fi
rm -rf "$ROOT/build-$TARGET"; mkdir -p "$ROOT/build-$TARGET"; cd "$ROOT/build-$TARGET"
"$SRC/configure" "${OPTS[@]}" > configure.log
make -j"$(nproc)" > make.log 2>&1 || { grep -m5 'error' make.log >&2; exit 1; }
make install >> make.log 2>&1
echo "$VERSION" > "$OUT/commit"
