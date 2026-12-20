#!/bin/sh
set -eu

cd "$(dirname "$0")"
mkdir -p build
export LC_ALL=C

CXX=${CXX:-g++}
FLAGS="-std=c++20 -O3 -Wall -Wextra"
NO_SIMD="-fno-tree-vectorize -fno-tree-slp-vectorize"
if "$CXX" --version | grep -q clang; then
    VEC_REPORT="-Rpass=loop-vectorize"
else
    VEC_REPORT="-fopt-info-vec"
fi

set -x
uname -sm
"$CXX" --version

"$CXX" $FLAGS packing.cpp -o build/packing
./build/packing

"$CXX" $FLAGS -w -fsanitize=alignment packing.cpp -o build/packing_ubsan
./build/packing_ubsan 2> build/ubsan.log
cat build/ubsan.log

"$CXX" $FLAGS $VEC_REPORT aos_soa.cpp -o build/aos_soa
"$CXX" $FLAGS $NO_SIMD aos_soa.cpp -o build/aos_soa_scalar
./build/aos_soa 10000000 5
./build/aos_soa_scalar 10000000 5
