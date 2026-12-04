**Русская версия: [README_RU.md](README_RU.md)**

# bnnc-compiler — BananCode 🍌

**BananCode** — эзотерический язык программирования, в котором вся программа — это набор «банановых рамок». Репозиторий содержит интерпретатор и компилятор на чистом C: он либо исполняет `.bnnc`-файл, либо компилирует его в **голый ELF64-бинарник**, который печатает результат.

- Версия: **2.9.1**
- Язык реализации: C (без зависимостей)
- Скриншоты работы в Termux: [`screenshot/`](screenshot/)

---

## Правила чтения

Программа **обязательно** обёрнута в рамку `Banan( ... )` — это как `<html>`.

```
Banan(
    ...вся программа здесь...
)
```

Внутри живут три вида блоков — их различает символ на обеих границах:

| Блок | Роль |
|------|------|
| `[Banan] &{ ... }&` | **данные** — объявления переменных |
| `[Banan] +{ ... }+` | **вывод** — печать текста |
| `[Banan] @{ ... }@` | **логика** — любые операторы |

Комментарий — блочный: `&__ что угодно, хоть скобки }{$ __$`. Он вырезается до парсинга.

Каждая «строка-оператор» канонически заканчивается терминатором `#$` (часто работает и без него, но лучше писать).

---

## Справочник синтаксиса

| Конструкция | Запись |
|-------------|--------|
| Переменная (объявление/присваивание) | `Banan{имя} = Banan{значение}#$` |
| Число / строка / bool | `Banan{42}#$`, `Banan{текст}#$`, `Banan[1]` / `Banan[0]` |
| Вставка переменной в текст | `[Banan<Banan>]имя` |
| Математика (`+ - * /`, скобки) | `[Banan<Banan{2}>]"6*7"` |
| Случайный выбор (`=?` — варианты) | `[Banan<Banan:&:[Banan<Banan{2}>]]"1=?2=?3"` |
| Если / иначе | `Banan[$$<Banan{Banan:2}>$$](cond) #@{ }##( )@#` |
| Пока | `Banan[$$<Banan{Banan:3}>$$](cond) #@{ }@#` |
| Цикл (счётчик) | `Banan[$$<Banan{Banan}>$$](N) #@{ }@#` |
| Класс | `[Banan<Banan{1}>] += (Имя) @#{ }##( )#@` |
| Вызов подпрограммы класса | `[Banan<Banan{1}(Имя.Подпрограмма)>]` |
| Экранирование | `\X` — любой символ печатается буквально |
| Комментарий | `&__ ...__$` |

Условия в `if`/`while`: `==`, `!=!`, `<`, `<=`, `>`, `>=`. Обе стороны — литералы или `[Banan<Banan>]имя`.

---

## Примеры

Все примеры проверены компилятором из этого репозитория; вывод приведён как есть.

### 1. Минимум

```bnnc
Banan(
    [Banan] +{
        Banan{Hello, BananCode!}
    }+
)
```

Вывод:

```
Hello, BananCode!
```

### 2. Переменные и математика

```bnnc
Banan(
    [Banan] &{
        Banan{who} = Banan{World}#$
        Banan{answer} = [Banan<Banan{2}>]"6*7"#$
    }&
    [Banan] +{
        Banan{Hello, [Banan<Banan>]who!}
        Banan{answer = [Banan<Banan>]answer}
    }+
)
```

Вывод:

```
Hello, World!
answer = 42
```

### 3. Если / иначе

```bnnc
Banan(
    [Banan] &{
        Banan{answer} = Banan{42}#$
    }&
    Banan[$$<Banan{Banan:2}>$$]([Banan<Banan>]answer == 42) #@{
        [Banan] +{Banan{correct}}+
    }##(
        [Banan] +{Banan{wrong}}+
    )@#
)
```

Вывод:

```
correct
```

### 4. Пока

```bnnc
Banan(
    [Banan] &{
        Banan{n} = Banan{3}#$
    }&
    Banan[$$<Banan{Banan:3}>$$]([Banan<Banan>]n > 0) #@{
        [Banan] +{Banan{tick [Banan<Banan>]n}}+
        [Banan] &{Banan{n} = [Banan<Banan{2}>]"[Banan<Banan>]n - 1"}&
    }@#
)
```

Вывод:

```
tick 3
tick 2
tick 1
```

### 5. Цикл-счётчик

```bnnc
Banan(
    Banan[$$<Banan{Banan}>$$](3) #@{
        [Banan] +{Banan{step}}+
    }@#
)
```

Вывод:

```
step
step
```

⚠️ Особенность: голый счётчик `(N)` делает **N−1** итераций. Чтобы получить ровно N, пишите `(N &= M)` (берётся левая часть):

```bnnc
Banan(
    Banan[$$<Banan{Banan}>$$](3 &= 3) #@{
        [Banan] +{Banan{step}}+
    }@#
)
```

Вывод:

```
step
step
step
```

### 6. Класс с подпрограммой

```bnnc
Banan(
    [Banan<Banan{1}>] += (Greeter) @#{
        Banan{prefix} = Banan{>> }#$
    }##(
        [Banan<Banan{1}(Say)>] @#{
            [Banan] +{Banan{[Banan<Banan>]prefix subprogram says hi}}+
        }##
    )#@

    [Banan<Banan{1}(Greeter.Say)>]
)
```

Вывод:

```
>>  subprogram says hi
```

### 7. Случайный выбор

```bnnc
Banan(
    [Banan] +{
        Banan{dice: [Banan<Banan:&:[Banan<Banan{2}>]]"1=?2=?3"}
    }+
)
```

Вывод (при каждом запуске свой):

```
dice: 2
```

### 8. Всё вместе

```bnnc
Banan(
    [Banan] &{
        Banan{who} = Banan{World}#$
        Banan{n} = Banan{3}#$
    }&

    [Banan<Banan{1}>] += (Greeter) @#{
        Banan{prefix} = Banan{>> }#$
    }##(
        [Banan<Banan{1}(Say)>] @#{
            [Banan] +{Banan{[Banan<Banan>]prefix hi}}+
        }##
    )#@
    [Banan<Banan{1}(Greeter.Say)>]

    [Banan] +{
        Banan{Hello, [Banan<Banan>]who!}
    }+

    Banan[$$<Banan{Banan:3}>$$]([Banan<Banan>]n > 0) #@{
        [Banan] +{Banan{tick [Banan<Banan>]n}}+
        [Banan] &{Banan{n} = [Banan<Banan{2}>]"[Banan<Banan>]n - 1"}&
    }@#
)
```

Вывод:

```
>>  hi
Hello, World!
tick 3
tick 2
tick 1
```

---

## Сборка и запуск

### Из исходников

```sh
gcc -O2 -o bnnc main.c parser.c runtime.c elf_codegen.c util.c -Iinclude
```

### Готовые бинарники

В [`dist/`](dist/) лежат статические сборки:

- `bnnc-x86_64-linux-musl` — Linux x86_64
- `bnnc-aarch64-android` — Android/Termux (aarch64)

Кросс-компиляция (например, через zig):

```sh
zig cc -static -O2 -s -o dist/bnnc-x86_64-linux-musl  main.c parser.c runtime.c elf_codegen.c util.c -Iinclude -target x86_64-linux-musl
zig cc -static -O2 -s -o dist/bnnc-aarch64-android    main.c parser.c runtime.c elf_codegen.c util.c -Iinclude -target aarch64-linux-musl
```

### Запуск

```
bnnc <file>                интерпретация
bnnc <file> -c             компиляция -> a.out (ELF64 x86_64)
bnnc <file> -c -o <out>    компиляция в указанный файл
bnnc <file> --ast          печать AST и выход
bnnc -v / --version        версия
```

Пример:

```sh
./bnnc demo.bnnc          # выполнить
./bnnc demo.bnnc -c       # соберёт a.out (≈500 байт)
./a.out                   # напечатает то же самое
```

---

## Подводные камни

Проверено на практике (см. историю repo):

1. **Имена переменных — без пробелов внутри скобок.** `Banan{ x }` создаст переменную с именем `" x "`, которую `[Banan<Banan>]x` не найдёт.
2. **Математика считается только в правой части присваивания.** Внутри блока печати `[Banan<Banan{2}>]"2+2"` выводится как текст — сначала посчитайте в переменную.
3. **Закрыватели различаются:** у if/else ветка else закрывается `)@#`, а список подпрограмм класса — `)#@`. Не перепутайте.
4. **Блок обязан закрываться тем же символом:** `+{ ... }+`. Конструкция `+{ ... }` без хвостового символа — ошибка парсинга.
5. **`while` защищён guard'ом:** максимум 100 000 итераций, после чего цикл молча останавливается.
6. **Терминатор `#$`** каноничен; его отсутствие обычно работает, но не всегда — надёжнее писать.

---

## Как это устроено

Пайплайн компилятора:

```
исходник (.bnnc)
  │  вырезание комментариев &__ ...__$
  ▼
парсер (parser.c)  ──►  AST (include/bnnc.h)
  │                         │
  │  режим интерпретации    │  режим -c
  ▼                         ▼
runtime.c (обход AST)   elf_codegen.c
  │                         │
  ▼                         ▼
вывод в stdout          голый ELF64 x86_64, печатающий результат
```

| Файл | Роль |
|------|------|
| `main.c` | CLI, режимы |
| `parser.c` | парсер рамок/тегов, построение AST, AST-принтер |
| `runtime.c` | интерпретатор: переменные, классы, циклы, выбор |
| `elf_codegen.c` | генерация ELF64-бинарника |
| `util.c` | чтение/запись файлов, пути, проверяемые аллокации |
| `include/bnnc.h` | AST и публичные интерфейсы |

---

## Лицензия

См. [LICENSE](LICENSE). Powered by Makskok.
