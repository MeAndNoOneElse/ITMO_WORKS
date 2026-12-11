# Форк учебной ОС Xv6 для ITMO CSE


```mermaid
graph TD
    start["<a href='https://github.com/secs-dev/os-course' style='color:black;'>Начало</a>"]

    subgraph fs ["Файловая система"]
        shebang["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/shebang.md' style='color:black;'>Shebang</a>"]
        symlink["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/symlink.md' style='color:black;'>Symlink</a>"]
        ext["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/ext.md' style='color:black;'>EXT</a>"]
    end

    subgraph net ["Сетевое взаимодействие"]
        nic["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/nic.md' style='color:black;'>Драйвер NIC</a>"]
    end

    subgraph setup ["Подготовка"]
        repo["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/setup/repo.md' style='color:black;'>Подготовка репозитория и порядок сдачи ЛР</a>"]
        setup_linux["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/setup/linux.md' style='color:black;'>Первый запуск ОС Xv6: Linux</a>"]
        vscode["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/dev/vscode.md' style='color:black;'>Настройка IDE: VSCode</a>"]
    end

    subgraph misc ["Прочее"]
        intro["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/intro.md' style='color:black;'>Введение в Xv6</a>"]
        backtrace["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/backtrace.md' style='color:black;'>Backtrace</a>"]
        halt["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/halt.md' style='color:black;'>Halt</a>"]
        flamegraph["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/flamegraph.md' style='color:black;'>FlameGraph</a>"]
    end

    subgraph mp ["Многозадачность"]
        allocproc["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/allocproc.md' style='color:black;'>Список процессов</a>"]
        mlfq["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/mlfq.md' style='color:black;'>MLFQ Планировщик</a>"]
        thread["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/thread.md' style='color:black;'>Потоки</a>"]
        alarm["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/alarm.md' style='color:black;'>Alarm</a>"]
    end

    subgraph mm ["Управление RAM"]
        filealloc["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/filealloc.md' style='color:black;'>Аллокатор RAM</a>"]
        pteprint["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/pteprint.md' style='color:black;'>Печать таблицы страниц</a>"]
        shmem["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/shmem.md' style='color:black;'>Shared Memory</a>"]
        cow["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/cow.md' style='color:black;'>COW Fork</a>"]
        swap["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/swap.md' style='color:black;'>Swapping</a>"]
        lazyalloc["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/lazyalloc.md' style='color:black;'>Ленивая аллокация</a>"]
        hugepage["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/hugepage.md' style='color:black;'>Большие страницы</a>"]
        aslr["<a href='https://github.com/secs-dev/xv6-riscv/blob/main/doc/lab/aslr.md' style='color:black;'>ASLR</a>"]
    end

    start --> repo
    repo --> setup_linux
    setup_linux --> vscode

    cow --> nic

    intro --> shebang
    intro --> symlink
    intro --> ext

    vscode --> intro
    intro --> backtrace
    intro --> halt
    backtrace --> flamegraph

    filealloc --> mlfq
    filealloc --> allocproc
    shmem --> thread

    intro --> filealloc
    intro --> pteprint
    pteprint --> aslr
    pteprint --> shmem
    pteprint --> lazyalloc
    lazyalloc --> hugepage
    lazyalloc --> cow
    lazyalloc --> swap

    ext ~~~ filealloc
    ext ~~~ pteprint
    nic ~~~ cow
    swap ~~~ mlfq
    swap ~~~ allocproc
    hugepage ~~~ thread
    hugepage ~~~ alarm

    classDef free fill:#eceff1,stroke:#607d8b,stroke-width:2px,color:#37474f
    classDef easy fill:#c8e6c9,stroke:#388e3c,stroke-width:2px,color:#1b5e20
    classDef medium fill:#fff9c4,stroke:#f9a825,stroke-width:2px,color:#f57f17
    classDef hard fill:#ffcdd2,stroke:#c62828,stroke-width:2px,color:#b71c1c

    class repo,setup_linux,vscode free

    class intro free
    class backtrace,halt easy
    class flamegraph medium

    class shebang,symlink medium
    class ext hard

    class nic hard

    class filealloc easy
    class thread,mlfq,allocproc,alarm medium

    class pteprint,lazyalloc free
    class cow,shmem,hugepage medium
    class aslr,swap hard
```

## Лаба «Большие страницы» (huge pages / superpages)

Цель: сократить число трансляций и TLB-промахов для больших рабочих нагрузок, используя 2 MiB страницы вместо 4 KiB.

### Что реализовано
Поддержка мегастраниц уже влита в ядро и покрыта пользовательским тестом.

### Изменённые файлы

| Файл | Что добавлено / изменено |
|------|--------------------------|
| `kernel/riscv.h` | Константы `SUPERPGSIZE` (2 MiB), `SUPERPGROUNDUP`, `SUPERPGROUNDDOWN` — границы и выравнивание мегастраницы. |
| `kernel/kalloc.c` | Резерв пула из 8 мегастраниц (`superpg_start`, `SUPERPGCOUNT`), отдельный список `superkmem`, функции `superalloc()` / `superfree()` для выделения/освобождения 2 MiB. |
| `kernel/vm.c` | `mapmegapage()` — отображение уровня L1 на 2 MiB регион; в `uvmalloc()` аллокация мегастраниц при росте `sbrk`; в `uvmunmap()` освобождение или split мегастраницы на 4 KiB при частичном unmapp; в `uvmcopy()` копирование whole 2 MiB при `fork`. |
| `user/hugepagetest.c` | Тест: выделение 4×2 MiB, наследование при `fork`, изоляция, partial unmap/regrow с обнулением. |
| `Makefile` | `_hugepagetest` добавлен в `UPROGS` (попадает в `fs.img`). |
| `doc/lab/hugepage.md` | Описание задания «Большие страницы». |

### Проверка
```
make && make fs.img
make qemu  # внутри Xv6: hugepagetest  ->  hugepagetest: PASS
usertests  ->  ALL TESTS PASSED
```

Инструментарий для сборки и запуска уже в репозитории (`.tools/root/`): `riscv64-unknown-elf-gcc` 14.2.0, `qemu-system-riscv64` 10.2.1.
