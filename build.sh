#!/usr/bin/env bash
# Plain g++ build, no cmake required.
# Produces build/libaulos.a, build/libaulos.so, build/test_aulos, build/bench_aulos,
# build/aulos_demo, build/aulos_studio. Every .cpp under src/ belongs to the library.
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

# true when the object is missing or older than its source or any of its headers
stale() {
    [ -f "$1" ] && [ -f "${1%.o}.d" ] || return 0
    local dep
    for dep in $(sed -e 's/^[^:]*://' -e 's/\\$//' "${1%.o}.d"); do
        [ "$dep" -nt "$1" ] && return 0
    done
    return 1
}

OBJECTS="$MA"
for src in $(find src -name '*.cpp' | sort); do
    obj="$OUT/obj/$(echo "${src#src/}" | tr / _ | sed 's/\.cpp$/.o/')"
    flags=$CXXFLAGS
    # a fused multiply-add would change the last bits of speech between machines
    case "$src" in src/voice/*) flags="$CXXFLAGS -ffp-contract=off" ;; esac
    if stale "$obj"; then "$CXX" $flags -MMD -fPIC -c "$src" -o "$obj"; fi
    OBJECTS="$OBJECTS $obj"
done

rm -f "$OUT/libaulos.a"
"$AR" rcs "$OUT/libaulos.a" $OBJECTS
[ -n "${LIB_ONLY:-}" ] && { echo "built: $OUT/libaulos.a"; exit 0; }

"$CXX" $CXXFLAGS -shared -DAULOS_BUILD_SHARED $OBJECTS -o "$OUT/libaulos.so" $LIBS
for tool in tests/test_aulos tests/test_health tests/test_fx tests/test_stream tests/test_studio_music tests/test_studio_check tests/test_studio_sfx tests/test_music tests/test_events tests/test_voice tests/bench_aulos tools/aulos_demo tools/aulos_studio tools/voice_say; do
    "$CXX" $CXXFLAGS -Isrc $tool.cpp -o "$OUT/$(basename $tool)" "$OUT/libaulos.a" $LIBS
done

echo "built: $OUT/libaulos.a, $OUT/libaulos.so, tests, $OUT/bench_aulos, $OUT/aulos_demo"
