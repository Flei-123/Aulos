#!/usr/bin/env bash
# Cross build of the static library for Windows: build-win/libaulos.a
# The posix thread variant of mingw is required for std::thread.
set -euo pipefail
cd "$(dirname "$0")"
CXX=${CXX:-x86_64-w64-mingw32-g++-posix} CC=${CC:-x86_64-w64-mingw32-gcc-posix} \
AR=${AR:-x86_64-w64-mingw32-ar} OUT=${OUT:-build-win} LIB_ONLY=1 exec ./build.sh
