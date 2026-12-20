#!/bin/sh
set -eu

cd "$(dirname "$0")"
mkdir -p build

CXX=${CXX:-g++}
"$CXX" --version | head -1
uname -sm

for stage in mark_sweep copying generational; do
    printf '\n'
    "$CXX" -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror \
        -fsanitize=address,undefined -fno-sanitize-recover=all \
        "test_$stage.cpp" -o "build/test_$stage"
    "./build/test_$stage"
done

printf '\nALL CHECKS PASSED\n'
