#!/bin/sh
# Воспроизведение лабораторной 6 в Linux x86-64 с GNU binutils.
set -eu

cd "$(dirname "$0")"
mkdir -p build
export LC_ALL=C

PASSWORD=1923855305
hash_before=$(sha256sum sus)

# Печатает команду и выполняет её.
run() {
    printf '+ %s\n' "$1"
    sh -c "$1" 2>&1
}

# check <granted|denied> <ввод>: передаёт строку программе и проверяет ответ.
check() {
    case $1 in
        granted) expected='Well done, you are a master hacker!' ;;
        denied) expected='Wrong password, try agian!' ;;
    esac
    actual=$(printf '%s\n' "$2" | ./build/sus | tail -n 1)
    printf 'input=[%s] -> %s\n' "$2" "$actual"
    test "$actual" = "$expected"
}

run 'uname -sm'
run 'objdump --version | head -n 1'

# 1. Формат файла, зависимости, строки
run 'file sus'
run "readelf -hW sus | grep -E 'Class|Data|Type|Machine|Entry'"
run 'readelf -dW sus | grep NEEDED'
run 'strings -n 8 sus | head -n 13'

# 2. Функции, код main и константы
run "readelf -sW sus | grep -E 'main|puts|scanf'"
run "objdump -d -M intel --no-show-raw-insn --disassemble=main sus | sed -n '/<main>:/,/ret/p'"
run 'objdump -s -j .rodata sus'
run "printf '%d\n' 0x72abb3c9"

# 3. Проверка запуском
run 'install -m 755 sus build/sus'
run "echo $PASSWORD | ./build/sus"

check granted "$PASSWORD"
check denied 1923855304
check denied 1923855306
check denied 0x72abb3c9
check denied password
check granted "${PASSWORD}abc"
check granted -2371111991
check granted 6218822601

test "$(sha256sum sus)" = "$hash_before"
printf '%s\n' "$hash_before" 'ALL CHECKS PASSED'
