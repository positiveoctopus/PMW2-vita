#!/bin/bash
# Rebuilds everything from nothing: rayman/build.sh <empty work folder>
#   the PC port at a fixed commit -> the game's C -> objects for ARM, MIPS and PS Vita -> the comparison -> the VPK
# Needs (Ubuntu): clang-20 llvm-20-dev lld-20 python3-clang-20 cmake ninja-build unifdef qemu-user
#   gcc-arm-linux-gnueabihf libc6-dev-armhf-cross gcc-mipsel-linux-gnu libc6-dev-mipsel-cross, and VITASDK for the VPK.
# Nothing of the port or of the game is in this repository: neither has a licence. Do not distribute what this makes.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mkdir -p "${1:?work folder}" && cd "$1" && pwd)
PORT=bb4200cbf9770234b8679245bca4f6a5fc4822ca
LLVM=/usr/lib/llvm-20/bin

if [ ! -d "$WORK/pc" ]; then
    git clone -q https://github.com/got4n/rayman2-revolution-pc "$WORK/pc"
    git -C "$WORK/pc" checkout -q "$PORT"
fi
(cd "$WORK/pc" && /usr/bin/python3 tools/guest_build.py --decomp "$WORK/pc/decomp" --out "$WORK/pc/build/guest" \
    --define PC_PORT --define VERSION_USA --driver-api gli/driver.h)

$LLVM/clang++ -shared -fPIC -O1 $($LLVM/llvm-config --cxxflags) -std=c++17 "$HERE/llvm/Guest32.cpp" -o "$WORK/Guest32.so"
arm() { /usr/bin/python3 "$HERE/tools/arm_build.py" --port "$WORK/pc" --plugin "$WORK/Guest32.so" --out "$WORK/$1" --target "$2"; }
arm arm linux
arm mips mips
arm vita vita
/usr/bin/python3 "$HERE/tools/difftest.py" --work "$WORK" --seeds "${SEEDS:-1}" --cases

if [ -n "${VITASDK:-}" ]; then
    cmake -S "$HERE/vita" -B "$WORK/vpk" -DWORK="$WORK" > /dev/null
    cmake --build "$WORK/vpk" > "$WORK/vpk.log" 2>&1 || { tail -20 "$WORK/vpk.log"; exit 1; }
    /usr/bin/python3 "$HERE/tools/check_vpk.py" "$WORK/vpk/raytest.vpk"
fi
