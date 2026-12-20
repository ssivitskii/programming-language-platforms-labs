#!/bin/sh
set -eu

cd "$(dirname "$0")"
mkdir -p build
export LC_ALL=C

CXX=${CXX:-g++}
PIN2=
PIN4=
if command -v taskset > /dev/null; then
    PIN2="taskset -c 0,1"
    PIN4="taskset -c 0-3"
fi

set -x
uname -sm
"$CXX" --version
if [ "$(uname -s)" = Darwin ]; then
    sysctl hw.cachelinesize
else
    getconf LEVEL1_DCACHE_LINESIZE
fi

"$CXX" -std=c++20 -O3 -Wall -Wextra -pthread false_sharing.cpp -o build/false_sharing

$PIN2 ./build/false_sharing adjacent 2
$PIN2 ./build/false_sharing padded64 2
$PIN2 ./build/false_sharing padded128 2

$PIN4 ./build/false_sharing adjacent 1
$PIN4 ./build/false_sharing adjacent 4
$PIN4 ./build/false_sharing padded64 1
$PIN4 ./build/false_sharing padded64 4
