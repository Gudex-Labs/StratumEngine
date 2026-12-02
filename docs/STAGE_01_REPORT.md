# Stratum Engine · отчёт Stage 01 Engine Foundation

**Версия** `0.1.0-foundation.1`  
**Проверено** 2 декабря 2026 года на Windows x64  
**Статус** приёмочные проверки Stage 01 выполнены. Утверждение автора ожидается.

## Объём работ

Запрос автора ограничивает реализацию Stage 01. `CODEX_PROMPT.md` из пакета задаёт результаты и критерии F01–F19, `ARCHITECTURE.md` — направления зависимостей и контракт расширений, `DEPENDENCIES.md` — правила допустимости компонентов. README пакета описывает передачу задания. Справочник ссылок и HTML-схема из `references` использованы для документации будущей оболочки. В Foundation включено одно окно SDL с диагностикой в журнале.

## Реализованные компоненты

- **Core**. Статическая библиотека с конфигурацией и валидацией JSON, UTF-8/UTF-16 путями, заменой файла через временный соседний файл, журналом, часами, фиксированным планировщиком, реестрами сервисов и событий, пулом задач и менеджером модулей.
- **Динамические модули**. `StratumDiagnostics` предоставляет snapshot с потоками CPU, RAM, uptime и тиками. `StratumSampleCounter` запрашивает Diagnostics v1 и подтверждает согласованный индекс тика при каждом шаге. `StratumPlatformSDL` предоставляет окно и фиксированный формат оконных событий для editor-профиля.
- **Хосты**. `StratumEditor` связывает UI/Foundation с сервисом окна. `StratumRuntime` выбирает headless по умолчанию и собирается отдельно от SDL как в общем preset, так и в headless-only конфигурации.
- **Инструменты**. `StratumModuleInspector` показывает проверенный план из манифестов. Интеграционные ExtensionProbe и ExtensionTool собираются из отдельных opt-in каталогов только в изолированной копии для теста.
- **Границы**. Core определяет ABI и последовательность фаз. DLL не линкуют Core. Сервисы становятся видимыми после успешного Initialize, а Stop/Shutdown выполняются в обратном порядке. Пул отменяет очередь и выполняет join до выгрузки DLL. CLR и браузерный UI отсутствуют.

Приняты точное сравнение версий зависимостей, отказ всего активного профиля при ошибке и синхронная доставка событий только с главного потока. API C соответствует v1 для Windows x64, MSVC v143 и одинаковой конфигурации сборки. Вывод ModuleInspector не вызывает DLL. Поиск зависимостей Core loader ограничен каталогом загружаемой DLL и System32. Отключены внешнее переопределение SDL ABI через `SDL3_DYNAMIC_API` и необязательный Windows GameInput. Публичные контракты и ограничения описаны в [SDK модулей](MODULE_SDK.md) и [ADR](adr).

## Сборка Debug и Release

Среда — Windows 11 21H2, build 22000.2538, Ryzen 7 1700, 16 логических потоков, GeForce GTX 1050 Ti 4 ГиБ, драйвер Windows 32.0.15.8278, 8 ГБ RAM. Diagnostics получил 8 521 150 464 байта физической памяти. Visual Studio Build Tools 2022 17.14.44, MSVC 19.44.35229.0 (v143), Windows SDK 10.0.26100.0, CMake 4.5.0-rc2, PowerShell 7.6.9.

Финальная конфигурация и чистые сборки обеих конфигураций выполнены локально. MSBuild FileTracker получил E_ACCESSDENIED при первом запуске в песочнице. Исправлено параметром окружения `TrackFileAccess=false` только для процессов проверки. Первый прогон Debug отклонил тестовую PowerShell-команду создания junction. Fixture перенесён на Win32 DeviceIoControl и прошёл в обеих конфигурациях при исходной системной политике.

```powershell
.\scripts\bootstrap.ps1
cmake --preset windows-msvc --fresh
cmake --build --preset windows-debug --clean-first
ctest --preset windows-debug --output-on-failure
cmake --build --preset windows-release --clean-first
ctest --preset windows-release --output-on-failure
```

| Конфигурация | Сборка | Passed | Failed | Skipped | Время CTest |
|---|---|---:|---:|---:|---:|
| Debug | PASS | 19 | 0 | 0 | 47,38 с |
| Release | PASS | 19 | 0 | 0 | 50,37 с |

[Конфигурация](../.deps/final-configure.log), [сборка Debug](../.deps/final-debug-build.log), [сборка Release](../.deps/final-release-build.log), [тесты Debug](../.deps/final-debug-test.log), [тесты Release](../.deps/final-release-test.log), [JUnit Debug](../out/stage01-qa/debug-ctest.xml), [JUnit Release](../out/stage01-qa/release-ctest.xml).

Исполняемые файлы `StratumEditor.exe`, `StratumRuntime.exe`, `StratumModuleInspector.exe` находятся в `out/windows-msvc/bin/Debug` и `out/windows-msvc/bin/Release`. В `modules` соответствующей конфигурации лежат три DLL и их JSON-манифесты. Библиотеки сборки — `StratumCore`, `StratumFoundationUI`, `SDL3-static`. Контракты — `StratumABI`, `StratumDiagnosticsContract`, `StratumCounterContract` и `StratumWindowContract`. Тестовые targets — `StratumFoundationTests`, `FixtureInitFailure`, `FixtureStartFailure`, `FixtureBadAbi` и `FixtureNoEntry`. DLL отрицательных fixtures лежат в `out/windows-msvc/fixtures/<config>`.

## Headless и инструменты

Реальный сеанс Release завершился с кодом 0 и строками `Diagnostics v1 service resolved`, `Counter=120`, `Stopped ticks=120`. Автоматическая проверка пересчитала 120 вызовов Tick в обеих конфигурациях и запустила копию Runtime без DLL PlatformSDL. Попытка использовать editor-профиль из Runtime даёт ненулевой код. [Headless Release](../out/stage01-qa/headless-release.log)

Изолированный тест discovery конфигурирует копию сначала без расширений. После добавления двух каталогов повторная конфигурация и сборка headless находит `StratumExtensionProbe` и `StratumExtensionTool`. Новый модуль регистрирует `stratum.extension.probe` v1. Лог фиксирует `Extension probe tick=1`, добавленный CLI читает значение сервиса 101. SHA-256 всех прежних исходников Core, модулей, инструментов и корневого CMake совпали. Inspector отдельно проверен с манифестом, указывающим на тестовые байты, которые Windows не может загрузить как PE. [План Release](../out/stage01-qa/inspector-release.log)

## Ручная проверка окна Windows

На интерактивном рабочем столе открыт Release с заголовком `Stratum Engine | Foundation 0.1.0`. Первоначальный логический и физический размер 1280×720, масштаб 1,0. Разворачивание через заголовок изменило клиентскую область до 1440×829. Сворачивание и восстановление подтверждены визуально и событиями SDL в журнале. Alt+F4 вызвал `Close requested`, затем Diagnostics и SampleCounter завершились и хост записал `Stopped ticks=64274`. Повторный запуск выполнен, окно Release оставлено открытым. [Снимок окна](../out/stage01-qa/foundation-window.jpg), [журнал ручной проверки](../out/stage01-qa/gui-release/stratum-16396.log), [измерения повторного запуска](../out/stage01-qa/gui-metrics.json).

Время запуска нового процесса Release до строки `Opened` составило **384,1 мс**. Замер сделан таймером PowerShell с опросом журнала каждые 20 мс при прогретом файловом кеше. Старт с холодным кешем ОС **NOT RUN**. После двух секунд стабилизации рабочий набор составил **15,55 МиБ**, частная память — **3,41 МиБ**. За 5,01 с без ввода Windows не зафиксировала прироста процессорного времени процесса в пределах разрешения счётчика.

Проверка перехода между дисплеями с разным DPI **NOT RUN**. В протестированной среде проверены PerMonitorV2 в манифесте Windows, исходный scale=1,0 и соответствие логических и физических размеров. Эти измерения характеризуют пустой сеанс Foundation.

## Приёмка F01–F19

| ID | Статус | Доказательство |
|---|---|---|
| F01 | PASS | Чистые Debug и Release, наличие трёх exe, трёх DLL и манифестов. `integration.artifacts` |
| F02 | PASS | Процесс Runtime завершился после 120 вызовов Tick, счётчик 120. `integration.runtime` |
| F03 | PASS | Проверены фазы Initialize, Start, Tick и обратный Stop/Shutdown/Unload. `foundation.lifecycle` |
| F04 | PASS | Новый каталог модуля, реальный сервис, запуск после reconfigure, SHA-256 прежних файлов совпали. `integration.discovery` |
| F05 | PASS | Дубликаты ID и DLL, отсутствующая зависимость, цикл, неверная версия, опциональная зависимость. `foundation.graph` |
| F06 | PASS | Ошибка ABI манифеста и ABI DLL, повреждённый JSON, отсутствующие DLL и точка входа. `foundation.abi_entry` |
| F07 | PASS | Инъекции Init и Start, обратный откат. Рабочая задача вышла до Shutdown, очередь отменена, реестры пусты, DLL выгружена. `foundation.rollback_init`, `foundation.rollback_start` |
| F08 | PASS | Регистрация, публикация, конфликт, версия, владелец и очистка. SampleCounter вызывает snapshot Diagnostics. `foundation.registry`, `integration.runtime` |
| F09 | PASS | Подписка, порядок, размер, запрет реентрантности, очистка. Проверены заполнение очереди, cancel/drain и join. `foundation.events`, `foundation.tasks` |
| F10 | PASS | Fake clock проверяет монотонность, dt clamp и ограничение catch-up. `foundation.clock` |
| F11 | PASS | Консольный и файловый вывод совпадают при конкурентной записи. Проверены UTF-8 и ошибки путей. `foundation.logging` |
| F12 | PASS | Precedence, валидация JSON, атомарная запись, повторное чтение, ненулевые коды CLI. `foundation.config`, `integration.cli` |
| F13 | PASS | Inspector выводит топологический план, диагностирует ошибку и не отображает PE в память. `integration.inspector` |
| F14 | PASS | Runtime работает в изоляции без SDL DLL и редактора. Headless-only сборка не производит редакторских артефактов. `integration.runtime`, `integration.discovery` |
| F15 | PASS | Открытие, изменение размера, minimize/restore, Alt+F4 и повторный запуск на реальном desktop. Отдельный переход DPI отмечен выше. |
| F16 | PASS | SHA-256 pin обоих файлов, notices SDL, yuv2rgb и JSON. Конфигурация, сборка и headless запуск выполнены с ограниченной сетью после bootstrap. |
| F17 | PASS | Traversal, абсолютные имена DLL, ADS, зарезервированные имена и junction за root отклонены. Явные flags Windows loader. `foundation.paths`, `foundation.reparse` |
| F18 | PASS | Проверены граф линковки, includes Core, бинарные импорты Runtime и единственный экспорт DLL. `integration.boundaries` |
| F19 | PASS | Tool target обнаружен по `tool.cmake`, собран и получает результат сервиса через Core ABI. `integration.discovery` |

## Ограничения

Foundation предназначен для доверенных DLL одного toolset и build configuration. Платформа допускает замену файлов между запусками. Некооперативный callback удерживает завершение и выгрузку до возврата. GPU и драйвер отмечены в самом Engine как `unavailable`, так как он не запрашивает графический backend. Сведения о машине в этом отчёте получены отдельно из системных данных Windows. В рабочей папке при начале работы отсутствовал Git-репозиторий, поэтому условие добавления CI из пакета не применялось.

## Файлы

Создано 91 файлов проекта, включая отчёт. Локальные кеши, бинарные файлы и журналы сборки находятся в `.deps` и `out`.

```text
.clang-format
.gitignore
apps/EditorHost/CMakeLists.txt
apps/EditorHost/main.cpp
apps/EditorHost/windows.manifest
apps/RuntimeHost/CMakeLists.txt
apps/RuntimeHost/main.cpp
CHANGELOG.md
cmake/Dependencies.cmake
cmake/dependencies.lock.json
cmake/StratumTargets.cmake
CMakeLists.txt
CMakePresets.json
config/editor.json
config/headless.json
config/runtime.json
core/CMakeLists.txt
core/include/stratum/core/abi.h
core/include/stratum/core/foundation.hpp
core/include/stratum/core/module_manager.hpp
core/include/stratum/core/module_sdk.hpp
core/platform/library.cpp
core/platform/library.hpp
core/platform/windows.cpp
core/src/application.cpp
core/src/clock.cpp
core/src/config.cpp
core/src/json.hpp
core/src/log.cpp
core/src/manifest.cpp
core/src/module_manager.cpp
core/src/services.cpp
core/src/services.hpp
docs/adr/0001-native-module-abi.md
docs/adr/0002-dependency-lock.md
docs/adr/0003-window-backend.md
docs/ARCHITECTURE.md
docs/DEPENDENCIES.md
docs/MODULE_SDK.md
docs/STAGE_01_REPORT.md
docs/TOOL_SDK.md
docs/UI_CONTRACT.md
modules/Diagnostics/CMakeLists.txt
modules/Diagnostics/contract.cmake
modules/Diagnostics/diagnostics.cpp
modules/Diagnostics/include/stratum/diagnostics.h
modules/Diagnostics/manifest.json
modules/Diagnostics/module.cmake
modules/PlatformSDL/CMakeLists.txt
modules/PlatformSDL/contract.cmake
modules/PlatformSDL/include/stratum/window.h
modules/PlatformSDL/manifest.json
modules/PlatformSDL/module.cmake
modules/PlatformSDL/platform_sdl.cpp
modules/SampleCounter/CMakeLists.txt
modules/SampleCounter/contract.cmake
modules/SampleCounter/include/stratum/counter.h
modules/SampleCounter/manifest.json
modules/SampleCounter/module.cmake
modules/SampleCounter/sample_counter.cpp
README.md
scripts/bootstrap.ps1
scripts/build.ps1
scripts/run-editor.ps1
scripts/test.ps1
scripts/verify-stage01.ps1
tests/CMakeLists.txt
tests/discovery-fixtures/ExtensionProbe/CMakeLists.txt
tests/discovery-fixtures/ExtensionProbe/contract.cmake
tests/discovery-fixtures/ExtensionProbe/manifest.json
tests/discovery-fixtures/ExtensionProbe/module.cmake
tests/discovery-fixtures/ExtensionProbe/probe.cpp
tests/discovery-fixtures/ExtensionProbe/probe.h
tests/discovery-fixtures/ExtensionTool/CMakeLists.txt
tests/discovery-fixtures/ExtensionTool/tool.cmake
tests/discovery-fixtures/ExtensionTool/tool.cpp
tests/discovery.cmake
tests/foundation_tests.cpp
tests/integration.cmake
tests/rollback_fixture.cpp
THIRD_PARTY_NOTICES.md
third_party/licenses/nlohmann-json.txt
third_party/licenses/SDL3-yuv2rgb.txt
third_party/licenses/SDL3.txt
tools/ModuleInspector/CMakeLists.txt
tools/ModuleInspector/main.cpp
tools/ModuleInspector/tool.cmake
UI/Editor/README.md
UI/Foundation/CMakeLists.txt
UI/Foundation/include/stratum/ui/foundation.hpp
UI/Foundation/window.cpp
```
