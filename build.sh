#!/usr/bin/env bash
# Plain g++ build, no cmake required.
# Produces build/libaulos.a, build/libaulos.so, build/test_aulos, build/bench_aulos,
# build/aulos_demo. Every .cpp under src/ belongs to the library.
set -euo pipefail

cd "$(dirname "$0")"
CXX=${CXX:-c++}
CC=${CC:-cc}
AR=${AR:-ar}
OUT=${OUT:-build}
CXXFLAGS="-std=c++17 -O2 -Wall -Wextra -pthread -Iinclude -Isrc -Iextern ${EXTRA_CXXFLAGS:-}"
LIBS="-lpthread -lm -ldl"
mkdir -p "$OUT/obj"

# miniaudio takes a minute to compile and never changes
MA="$OUT/obj/miniaudio_impl.o"
[ "$MA" -nt extern/miniaudio.h ] || "$CC" -O2 -Iextern -fPIC -c src/core/miniaudio_impl.c -o "$MA"

OBJECTS="$MA"
for src in $(find src -name '*.cpp' | sort); do
    obj="$OUT/obj/$(echo "${src#src/}" | tr / _ | sed 's/\.cpp$/.o/')"
    "$CXX" $CXXFLAGS -fPIC -c "$src" -o "$obj"
    OBJECTS="$OBJECTS $obj"
done

rm -f "$OUT/libaulos.a"
"$AR" rcs "$OUT/libaulos.a" $OBJECTS
[ -n "${LIB_ONLY:-}" ] && { echo "built: $OUT/libaulos.a"; exit 0; }

"$CXX" $CXXFLAGS -shared -DAULOS_BUILD_SHARED $OBJECTS -o "$OUT/libaulos.so" $LIBS
for tool in tests/test_aulos tests/bench_aulos tools/aulos_demo; do
    "$CXX" $CXXFLAGS $tool.cpp -o "$OUT/$(basename $tool)" "$OUT/libaulos.a" $LIBS
done

echo "built: $OUT/libaulos.a, $OUT/libaulos.so, $OUT/test_aulos, $OUT/bench_aulos, $OUT/aulos_demo"
