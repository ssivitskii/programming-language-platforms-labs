#!/bin/sh
set -eu

cd "$(dirname "$0")"
mkdir -p build
export LC_ALL=C

set -x
uname -srm
perf --version
ls /sys/bus/event_source/devices
g++ -std=c++20 -O3 -g -pthread false_sharing.cpp -o build/bench
perf c2c record -o build/perf.data -- taskset -c 0,1 ./build/bench adjacent 2 300000000 3
perf c2c report -i build/perf.data --stdio
