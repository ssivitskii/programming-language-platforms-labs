# Лабораторная 6. Задача A — Внимание, чёрный ящик!

Найденный пароль:

```text
1923855305
```

Работу делал в Linux x86-64 (Docker-образ `gcc:14`, `--platform linux/amd64`, GNU binutils 2.44). Из инструментов хватило `file`, `strings`, `readelf` и `objdump`, сам файл `sus` я не менял. Все команды есть в [run.sh](run.sh), полный вывод в [output.txt](output.txt).

## 1. Что это за файл

```text
+ file sus
sus: ELF 64-bit LSB executable, x86-64, version 1 (SYSV), dynamically linked, interpreter /lib64/ld-linux-x86-64.so.2, BuildID[sha1]=13bb296b4c5377f764ebbb9fde15b813fb25e51c, for GNU/Linux 3.2.0, not stripped
+ readelf -hW sus | grep -E 'Class|Data|Type|Machine|Entry'
  Class:                             ELF64
  Data:                              2's complement, little endian
  Type:                              EXEC (Executable file)
  Machine:                           Advanced Micro Devices X86-64
  Entry point address:               0x400390
+ readelf -dW sus | grep NEEDED
 0x0000000000000001 (NEEDED)             Shared library: [libc.so.6]
+ strings -n 8 sus | head -n 13
/lib64/ld-linux-x86-64.so.2
__isoc23_scanf
__libc_start_main
libc.so.6
GLIBC_2.38
GLIBC_2.2.5
GLIBC_2.34
__gmon_start__
Welcome to your first test!
Please input the password:
WARNING: Please input password twice
Well done, you are a master hacker!
Wrong password, try agian!
```

Это 64-битный ELF для x86-64 (little endian), тип `EXEC`, то есть адреса фиксированные и адреса строк видны прямо в инструкциях. Из библиотек нужна только `libc.so.6`, причём glibc не ниже 2.38, потому что используется `__isoc23_scanf`. Таблица символов не удалена (`not stripped`), так что `main` можно найти по имени.

Из libc программа берёт `puts` и `__isoc23_scanf`. Функций сравнения строк вроде `strcmp` в списке нет, поэтому я предположил, что пароль сравнивается как число. С этим сходится и вывод `strings`: сообщения об успехе и ошибке там есть, а похожей на пароль строки нет.

## 2. Где вводится и проверяется пароль

Дизассемблировал `main` командой `objdump -d -M intel --no-show-raw-insn --disassemble=main sus`. Ниже нужный кусок, комментарии мои:

```text
40049c:  lea    rax,[rbp-0x4]              ; адрес локальной переменной
4004a0:  mov    rsi,rax                    ; второй аргумент scanf
4004a3:  mov    edi,0x401235               ; первый аргумент: "%d\n"
4004a8:  mov    eax,0x0
4004ad:  call   400380 <__isoc23_scanf@plt>
4004b2:  mov    eax,DWORD PTR [rbp-0x4]    ; введённое число
4004b5:  cmp    eax,0x72abb3c9             ; сравнение с константой
4004ba:  jne    4004c8 <main+0x52>         ; не равно — сообщение об ошибке
4004bc:  mov    edi,0x401240               ; "Well done, you are a master hacker!"
...
4004c8:  mov    edi,0x401264               ; "Wrong password, try agian!"
```

Посмотрел, что лежит по адресу `0x401235` в `.rodata`:

```text
+ objdump -s -j .rodata sus
...
 401228 7373776f 72642074 77696365 0025640a  ssword twice.%d.
 401238 00000000 00000000 57656c6c 20646f6e  ........Well don
...
```

Там байты `25 64 0a 00`, то есть строка `%d\n`. В выводе `strings` её нет, потому что она короче четырёх символов.

## 3. Условие проверки

Если перевести `main` обратно в C, получается примерно так (имя переменной я придумал сам):

```c
#include <stdio.h>

int main(void)
{
    int password;

    puts("Welcome to your first test!");
    puts("Please input the password:");
    puts("WARNING: Please input password twice");
    scanf("%d\n", &password);

    if (password == 0x72abb3c9)
        puts("Well done, you are a master hacker!");
    else
        puts("Wrong password, try agian!");
    return 0;
}
```

Число читается через `%d` в обычный 32-битный `int` и сравнивается с `0x72abb3c9`. Значит, вводить надо ту же константу в десятичном виде:

```text
0x72abb3c9 = 1923855305
```

Вариант `0x72abb3c9` не подходит: `%d` прочитает `0` и остановится на букве `x`.

## 4. Проверка запуском

```text
+ echo 1923855305 | ./build/sus
Welcome to your first test!
Please input the password:
WARNING: Please input password twice
Well done, you are a master hacker!
input=[1923855305] -> Well done, you are a master hacker!
input=[1923855304] -> Wrong password, try agian!
input=[1923855306] -> Wrong password, try agian!
input=[0x72abb3c9] -> Wrong password, try agian!
input=[password] -> Wrong password, try agian!
input=[1923855305abc] -> Well done, you are a master hacker!
input=[-2371111991] -> Well done, you are a master hacker!
input=[6218822601] -> Well done, you are a master hacker!
```

`1923855305` принимается, соседние `1923855304` и `1923855306` уже нет.

### Почему программа просит ввести пароль дважды

Второй ввод на самом деле никак не проверяется. Всё из-за `\n` в конце формата `%d\n`: для `scanf` это значит «пропустить все пробельные символы». Поэтому после числа функция ждёт, пока появится какой-нибудь непробельный символ или закончится ввод.

В терминале это хорошо видно. После пароля и Enter программа ничего не выводит, пустая строка тоже не помогает, и ответ появляется, только когда введёшь что-нибудь ещё, например `1`. Если подавать пароль через канал (`echo ... |`), второй раз вводить ничего не нужно, потому что ввод просто заканчивается.

### Другие строки, которые проходят проверку

Сравнивается число, а не строка, поэтому подходит не только сам пароль:

| Ввод | Почему принят |
| --- | --- |
| `1923855305abc` | `%d` останавливается на первой букве, остаток не проверяется |
| `6218822601` | это 1923855305 + 2³²; в переменную попали младшие 32 бита |
| `-2371111991` | это 1923855305 − 2³²; причина та же |

Последние два случая зависят от glibc: по стандарту C результат при переполнении в `scanf` не определён, так что полагаться на них нельзя. В диапазоне `int` подходит только `1923855305`, его я и считаю ответом.

Ещё программа не проверяет, что вернул `scanf`. Если ввести не число, переменная останется неинициализированной и сравнится случайное значение. У меня строка `password` была отклонена, но гарантии этого нет.

## Вывод

Пароль записан прямо в коде, как константа в инструкции `cmp`. То, что его нет среди строк, ничего не защищает: хватило `objdump` и перевода числа в десятичную запись.
