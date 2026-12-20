# Лабораторная работа № 5

**Дисциплина:** Платформы и среды ЯП.

**Тема:** автоматическое управление памятью и алгоритмы сборки мусора.

## Задача A. Reduce, Reuse, Recycle

В работе на C++ реализованы три модели сборщика мусора: Mark-and-Sweep, копирующий сборщик Cheney и поколенческий, который объединяет оба подхода. Тесты проверяют сохранение достижимых объектов, освобождение недостижимых, перемещение между поколениями и работу write barrier.

| Материал | Файл |
| --- | --- |
| Условие задания | [task.md](task.md) |
| Отчёт, ответы на вопросы и выводы | [answers.md](answers.md) |
| Этап 1. Mark-and-Sweep | [mark_sweep.hpp](mark_sweep.hpp), [тесты](test_mark_sweep.cpp) |
| Этап 2. Copying GC | [copying.hpp](copying.hpp), [тесты](test_copying.cpp) |
| Этап 3. Generational GC | [generational.hpp](generational.hpp), [тесты](test_generational.cpp) |
| Макрос проверки для тестов | [check.hpp](check.hpp) |
| Команды воспроизведения | [run.sh](run.sh) |
| Сохранённый вывод команд | [output.txt](output.txt) |

## Проверка результатов

Сценарий собирает тесты с AddressSanitizer и UndefinedBehaviorSanitizer в игнорируемом каталоге `build/`, запускает их и в конце печатает `ALL CHECKS PASSED`. Строки `expected error` в выводе — намеренная проверка нехватки памяти.

[Окружение и запуск](../README.md#воспроизведение-результатов) · [К списку лабораторных](../README.md#лабораторные-работы)
