#!/bin/sh
# Build open-vgpu's zero-CUDA-header memory virtualization shim (libopenvgpu.so).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
OUT="${1:-$HERE/build}"
CC="${CC:-gcc}"
mkdir -p "$OUT"
$CC -std=gnu11 -O2 -g -fPIC -shared -fvisibility=hidden -Wall -Wextra -Wno-unused-parameter \
    -Wl,-Bsymbolic-functions -Wl,--no-undefined -o "$OUT/libopenvgpu.so" "$HERE/openvgpu.c" -ldl -lpthread
if [ -f "$HERE/vgpu_test.c" ]; then
  $CC -std=gnu11 -O2 -Wall -o "$OUT/vgpu_test" "$HERE/vgpu_test.c" -ldl
fi
echo "built $OUT/libopenvgpu.so"
