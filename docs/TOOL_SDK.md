# SDK CLI-инструментов

Инструмент добавляется каталогом `tools/<Name>` с маркером `tool.cmake`, CMakeLists и исходниками. CMake сортирует и подключает каталоги автоматически. Минимальная декларация:

```cmake
add_executable(StratumNewTool main.cpp)
stratum_target(StratumNewTool)
target_link_libraries(StratumNewTool PRIVATE Stratum::Core)
```

Пользуйтесь `wmain` и `stratum::arguments` для UTF-8 CLI на Windows. Функция `load_plan` читает и проверяет манифесты без отображения DLL в память. Если нужны сервисы модулей, явно создайте отдельные Logger, SteadyClock и ModuleManager, выберите профиль headless, запросите сервис по публичному контракту и завершите сеанс. Возвращайте ненулевой код и понятный диагноз при ошибке.

`StratumModuleInspector.exe --profile editor|runtime|headless --module-dir PATH` показывает порядок запуска, версии, зависимости и предоставляемые сервисы. Default — headless и папка `modules` рядом с инструментом. Для ошибки схемы или графа возвращается 1. Проверка экспортов и DLL ABI выполняется при запуске модуля. Интеграционный CLI [ExtensionTool](../tests/discovery-fixtures/ExtensionTool) получает и читает настоящий сервис модуля, добавленного через discovery.
