#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO DEVKITA64="${DEVKITPRO}/devkitA64"
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$DEVKITPRO/portlibs/switch/bin:$PATH"
export PKG_CONFIG_LIBDIR="$DEVKITPRO/portlibs/switch/lib/pkgconfig:$DEVKITPRO/portlibs/switch/share/pkgconfig"
export PKG_CONFIG_PATH="$PKG_CONFIG_LIBDIR"
toolchain="$DEVKITPRO/cmake/Switch.cmake"
port="$PWD/nx-portlibs/switch/libuv"
uvsource="$PWD/uv-source/libuv-v1.52.1"
uvbuild="$PWD/uv-build"
shim="$port/horizon-shim"
[ -f upstream/CMakeLists.txt ] || { echo "Extract the complete release source archive first.";exit 1; }
cmake -S "$uvsource" -B "$uvbuild" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DLIBUV_BUILD_SHARED=OFF \
 -DCMAKE_C_FLAGS="-D__SWITCH__ -D_GNU_SOURCE -DSSIZE_MAX=0x7fffffffffffffffL -isystem $shim -include $shim/nx-prelude.h"
cmake --build "$uvbuild"
aarch64-none-elf-gcc -march=armv8-a+crc+crypto -mtune=cortex-a57 -fPIE -fPIC -O2 -D__SWITCH__ -D_GNU_SOURCE -DSSIZE_MAX=0x7fffffffffffffffL -isystem "$DEVKITPRO/libnx/include" -c "$port/horizon-port.c" -o "$uvbuild/libuv-horizon-port.o"
mapfile -t weaken < <(aarch64-none-elf-nm --defined-only --extern-only "$uvbuild/libuv-horizon-port.o" | awk 'NF>=3{print "--weaken-symbol=" $3}')
aarch64-none-elf-objcopy "${weaken[@]}" "$uvbuild/libuv-horizon-port.o"
flags="-D__SWITCH__ -D_GNU_SOURCE -D_DEFAULT_SOURCE -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -ftls-model=local-exec -isystem $shim"
cmake -S upstream -B build-switch -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.10 \
 -DEKA2L1_NX_UV_ROOT="$uvbuild" -DEKA2L1_NX_UV_SOURCE="$uvsource" -DEKA2L1_NX_UV_SHIM="$shim" -DCMAKE_CXX_FLAGS="$flags" -DCMAKE_C_FLAGS="$flags" "$@"
cmake --build build-switch --target EKA2L1-NX
