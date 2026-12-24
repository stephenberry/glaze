# erlis

Простая оболочка на базе Erlang VM (или erl-interface) для перевода текстового представления Erlang-термов в бинарный формат на C++.

`erlis` — это C++ статическая библиотека, которая превращает строку с Erlang-термом (литерал в исходной форме) в байты Erlang External Term Format — того самого бинарного формата, который понимается Erlang VM, NIF и клиентские библиотеки EI.

## API

Заголовок: [`include/erlis/erlis.h`](include/erlis/erlis.h)

```cpp
namespace erlis
{
    // Реальный Erlang-шелл (erl) — медленно, ~1 с на вызов
    [[nodiscard]] std::vector<std::uint8_t> binary_term(const std::string_view term);

    // Встроенный Erlang-парсер (EI) — быстро, без запуска процесса
    [[nodiscard]] std::vector<std::uint8_t> binary_term2(const std::string_view term);
}
```

| Функция | Как работает | Плюсы | Минусы |
|---|---|---|---|
| `binary_term` | Запускает интерпретатор `erl`, найденный `FindErlang` при конфигурации (путь зашивается в библиотеку; при явных путях — `erl` из PATH), командой `-noinput -eval "io:write(erlang:term_to_binary(...))"` через `popen`, и разбирает вывод | Гарантированно семантика настоящего Erlang, поддерживает все типы, с которыми оперирует интерпретатор Erlang | Медленно (~1 с на вызов), нужен запускаемый `erl` |
| `binary_term2` | Парсит терм в процессе с помощью `ei_new_format` из `erl_interface` | Быстро, без внешних процессов, набор поддерживаемых типов ограничен (например, нет Binary) | Подмножество синтаксиса парсера EI |

Обе функции бросают исключения при ошибке (`std::runtime_error` / `std::invalid_argument`).

`binary_term2` всегда доступна, но её реализация зависит от версии `erl_interface` (переменная `Erlang_ERL_INTERFACE_VERSION`, известна только в режиме автоопределения):

- версия < 5.5 (или неизвестна) — терм разбирает встроенный парсер `ei_new_format` (бэкпорт парсера новых версий EI, в частности, с поддержкой maps);
- версия ≥ 5.5 (OTP ≥ 26.2) — `ei_new_format` и `ei_malloc` не компилируются, терм разбирает стандартный `ei_x_format`.

Определение `ERLIS_NO_EI_NEW_FORMAT` (публичное, передаётся потребителям) помечает второй вариант и позволяет при необходимости развести код по `#ifdef`.

### Пример

```cpp
#include <erlis/erlis.h>

const auto bin = erlis::binary_term2(R"({"ABC", [1,2,3], #{a=>1}})");
// bin — байты External Term Format, готовые для ei_send_term / NIF и т.д.
```

## Требования

- C++20
- CMake ≥ 3.19
- Erlang/OTP: библиотека `erl_interface` (`libei`, заголовок `ei.h`) и исполняемый `erl`

Поиск Erlang происходит через CMake-модуль [`cmake/FindErlang.cmake`](cmake/FindErlang.cmake), который поддерживает два режима:

- **Автоматический** (по умолчанию): находится `erl`, и из него запрашиваются расположение OTP-компонентов, `Erlang_OTP_VERSION` и версия приложения `erl_interface` (`Erlang_ERL_INTERFACE_VERSION`).
- **Явные пути** (например, для кросс-сборки): `erl` не запускается вообще,

  ```sh
  cmake -B build \
    -DERLANG_EI_INCLUDE=<sysroot>/lib/erlang/lib/erl_interface-5.5/include \
    -DERLANG_EI_LIB=<sysroot>/lib/erlang/lib/erl_interface-5.5/lib
  ```

  Поддерживаются переменные `Erlang_ROOT` / `ERLANG_ROOT` / `ENV{ERLANG_HOME}` / `ERLANG_INCLUDE`.

## Сборка

```sh
cmake -B build
cmake --build build
```

Результат — статическая библиотека `liberlis.a` (импортируемая цель `erlis`).

Публичные цели: `erlis` (статическая библиотека), ссылки на `Erlang::EI` и `Erlang::Erlang` передаются потребителю через `PUBLIC`.

### Подключение к своему проекту

```cmake
add_subdirectory(erlis)
target_link_libraries(my_app PRIVATE erlis)
```

```cpp
#include <erlis/erlis.h>
```

### Тесты

```sh
cmake -B build -DERLIS_TESTS=ON
cmake --build build
./build/tests/erlisTests   # main.cpp: печатает байты всеми способами
```

## Структура проекта

```
erlis/
├── include/erlis/erlis.h      # публичный заголовок
├── src/
│   ├── erlis.cpp              # реализации binary_term / binary_term2
│   ├── ei_new_format.{h,cpp}  # встроенный парсер Erlang-термов
│   └── ei_malloc.{h,cpp}      # обёртки аллокатора EI
├── cmake/FindErlang.cmake     # поиск Erlang/OTP и erl_interface
├── tests/                     # пример/тест использования
├── CMakeLists.txt
└── LICENSE                    # MIT
```

## Лицензия

[MIT](LICENSE) (c) 2023 Anton Filippov
