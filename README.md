# Imperative Language Compiler

Компилятор императивного языка с самописными лексером и recursive-descent парсером, семантическим анализом, оптимизациями и генерацией WebAssembly.

## Запуск

Все команды ниже выполняются из корня проекта.

### 1. Сборка и полный прогон проверок (Windows / PowerShell)

Требования:

- C++17-компилятор GCC/MinGW или Clang;
- Node.js (нужен для codegen/runtime-тестов);
- PowerShell.

```powershell
.\scripts\build.ps1
```

Скрипт автоматически выбирает `g++`, затем `clang++`. Компилятор можно передать явно:

```powershell
.\scripts\build.ps1 -Compiler C:\path\to\g++.exe
```

Скрипт собирает исполняемые файлы в `build/`, запускает lexer/parser-тесты и затем весь JavaScript-набор проверок генерации и исполнения WASM. При успешном завершении сейчас ожидаются `55/55`, `104/104` и `160/160`.

### 2. Сборка через CMake

```powershell
cmake -S . -B build-cmake
cmake --build build-cmake --config Release
ctest --test-dir build-cmake --output-on-failure -C Release
```

CMake регистрирует `lexer_tests`, `parser_tests` и `codegen_tests` (последний добавляется, если найден `node`). Для обычной локальной разработки лучше использовать отдельную папку `build-cmake`; папка `build/` используется скриптом `scripts/build.ps1`.

### 3. Компиляция исходной программы в WASM

```powershell
.\build\imp_compile.exe samples\codegen_demo.imp -o build\demo.wasm
```

Синтаксис:

```text
imp_compile <source.imp> [-o <output.wasm>] [--no-optimize]
```

Аргументы и флаги:

- `<source.imp>` — обязательный входной файл языка;
- `-o <output.wasm>` — путь к WASM-файлу; если флаг не указан, выходной путь получается заменой расширения входного файла на `.wasm`;
- `--no-optimize` — отключает оптимизации семантического анализатора; без этого флага оптимизации включены;
- одновременно передавать несколько входных файлов, неизвестные флаги и значение без `-o` нельзя;
- входной и выходной файл должны быть разными.

Пример сравнения режимов:

```powershell
.\build\imp_compile.exe tests\semantic_test_01_constant_folding.imp -o build\constant_opt.wasm
.\build\imp_compile.exe tests\semantic_test_01_constant_folding.imp -o build\constant_plain.wasm --no-optimize
```

### 4. Запуск WASM-модуля

Для запуска нужен Node.js:

```powershell
node runtime\run_wasm.js build\demo.wasm
```

Синтаксис:

```text
node runtime/run_wasm.js <module.wasm> [--entry <routine>] [--show-result] [-- <arg> ...]
```

Аргументы и флаги:

- `<module.wasm>` — обязательный скомпилированный модуль;
- `--entry <routine>` — экспортируемая routine для вызова; по умолчанию `main`;
- `--show-result` — печатает возвращаемое значение routine, если оно не `void`; для `record` и `array` флаг запрещён, потому что aggregate-значения нужно печатать из исходной программы;
- `--` — разделитель перед позиционными аргументами вызываемой routine;
- аргументы после `--` передаются в порядке параметров и преобразуются согласно метаданным модуля: `integer`, `real` или `boolean` (`true`/`false` либо `1`/`0`);
- количество аргументов должно совпадать с сигнатурой routine; неизвестные флаги отклоняются.

Примеры:

```powershell
node runtime\run_wasm.js build\factorial.wasm --entry testFactorial
node runtime\run_wasm.js build\factorial.wasm --entry factorial --show-result -- 5
node runtime\run_wasm.js build\conversion_error.wasm --entry toBoolean --show-result -- 1
```

Runtime печатает значения через встроенные функции `print_integer`, `print_real`, `print_boolean`; `print_end` объединяет значения одного оператора `print` в строку. Ошибки времени выполнения включают выход за границы массива, несовпадение размеров массивов, деление на ноль, недопустимое преобразование integer→boolean, исчерпание WASM-памяти и отсутствие возвращаемого значения.

### 5. Отдельные инструменты

```powershell
.\build\dump_tokens.exe samples\codegen_demo.imp
.\build\dump_ast.exe samples\codegen_demo.imp
.\build\analyze.exe samples\codegen_demo.imp
.\build\analyze.exe samples\codegen_demo.imp --no-optimize
```

- `dump_tokens` выводит позиции, виды токенов и значения литералов;
- `dump_ast` печатает AST после лексического и синтаксического анализа;
- `analyze` выполняет лексический, синтаксический и семантический анализ, показывает диагностику, статистику оптимизаций и AST. Поддерживаемые параметры: `<input_file>` и необязательный `--no-optimize`.

## Тесты

### Автоматически запускаемые

- `tests/lexer_tests.cpp` — 55 проверок лексера: ключевые слова, литералы, операторы, комментарии, переносы строк, диапазоны, ошибки чисел и все sample-файлы;
- `tests/parser_tests.cpp` — 104 проверки AST и грамматики: объявления, типы, routines, выражения, приоритеты, циклы, records и массивы;
- `tests/codegen_tests.js` — 160 проверок в двух режимах (`--no-optimize` и с оптимизациями): валидация WASM, компиляция, вызов exports, ожидаемый вывод, результаты и runtime/compile-time ошибки.

Запуск вручную:

```powershell
.\build\lexer_tests.exe
.\build\parser_tests.exe
node tests\codegen_tests.js build\imp_compile.exe
```

`codegen_tests.js` удаляет свой временный каталог после выполнения. Он отдельно проверяет:

- routine с параметром-record и изменение record по ссылке;
- routine, возвращающую record;
- массивы records, итерацию и присваивание элементов;
- рекурсию с record-параметром;
- рекурсию factorial и взаимную рекурсию;
- conversion/runtime error для integer→boolean;
- границы массивов, размеры массивов, деление на ноль, отсутствие return и инициализацию глобальных значений;
- все sample-программы 01–18 и дополнительные codegen-примеры.

### Семантические входы

Файлы `tests/semantic_test_01_*.imp`–`08_*.imp` — демонстрационные входы для `analyze`, а не отдельные CTest-тесты. В них добавлены комментарии с ожидаемым результатом:

- `01` — folding констант;
- `02` — удаление неиспользуемых переменных, вывод `10`;
- `03` — упрощение ветвлений;
- `04` — удаление unreachable-кода и результаты функции;
- `05` — ожидаемая ошибка undeclared variable;
- `06` — ожидаемая ошибка top-level `return`;
- `07` — корректная проверка типов, вывод `15`;
- `08` — анализ успешно проходит; при исполнении `testArrayBounds` ожидается runtime trap из-за выхода за границы массива.

Пример проверки:

```powershell
.\build\analyze.exe tests\semantic_test_01_constant_folding.imp
.\build\analyze.exe tests\semantic_test_05_undeclared_variable.imp
```

Отрицательные semantic-примеры намеренно должны завершаться с ошибкой. `semantic_test_08_array_bounds.imp` содержит отрицательный индекс и является проверкой диагностики/генерации runtime trap, а не успешной программой.

## Поверхностная архитектура

```text
source.imp
   │
   ▼
Lexer  ── tokens, позиции, // comments, literals
   │
   ▼
Parser ── recursive descent ── AST (Program / Stmt / Expr / TypeNode)
   │                              │
   │                              ├── dump_ast
   ▼                              └── SemanticAnalyzer
SemanticAnalyzer ── scopes, symbols, types, diagnostics, optimizations
   │
   ▼
WasmGenerator ── AST → WebAssembly binary + imp.signatures metadata
   │
   ▼
module.wasm ── runtime/run_wasm.js ── Node WebAssembly API + print/fail host imports
```

- **Lexer** (`src/lexer`) превращает исходный текст в токены и сообщает координаты ошибок. Поддерживается однострочный комментарий `//`.
- **Parser** (`src/parser`) — ручной recursive-descent parser. Он строит AST с узлами `Program`, `Stmt`, `Expr` и `TypeNode`; поддерживаются routines, records, массивы, циклы, условные операторы и выражения с приоритетами.
- **Semantic analyzer** (`src/analyzer`) ведёт таблицы символов и областей видимости, разрешает типы, проверяет вызовы/присваивания/возвраты и добавляет диагностику. Включаемые по умолчанию оптимизации включают folding констант, упрощение ветвлений, удаление unreachable-кода и неиспользуемых переменных; `--no-optimize` оставляет AST без этих преобразований.
- **WASM backend** (`src/codegen`) отображает типизированный AST на бинарный WebAssembly, управляет памятью для records/массивов и добавляет custom section `imp.signatures`, которую использует runtime для проверки exports и аргументов.
- **Runtime** (`runtime/run_wasm.js`) инстанцирует WASM, предоставляет импортируемые функции печати и переводит числовые runtime-коды в понятные сообщения.

## Структура репозитория

- `src/lexer`, `src/parser`, `src/analyzer`, `src/codegen` — исходники стадий компилятора;
- `src/tools` — CLI-утилиты;
- `tests` — C++ unit-тесты, JS codegen-тесты и semantic-примеры;
- `samples` — программы языка для лексического, синтаксического и исполняемого покрытия;
- `runtime` — Node.js host для WASM;
- `scripts/build.ps1` — воспроизводимая сборка без обязательного CMake;
- `docs` — отдельные design notes по стадиям;
- `build` — локальные результаты сборки, не исходные файлы и не обязательная часть репозитория.

## Результат проверки рабочей директории

На 2 декабря 2026 года полный запуск `scripts/build.ps1` завершён успешно: `55/55` lexer checks, `104/104` parser checks и `160/160` code generation/runtime cases. В корне нет Git-метаданных, поэтому историю изменений проверить нельзя. Отдельных каталогов `defense_*` в текущей рабочей директории нет; старые защитные упоминания остаются только в design/audit-документации как исторический контекст. Сгенерированные WASM/EXE и временные файлы находятся в `build/` и исключены из Git через `.gitignore`.
