# Зависимости

Разрешительные лицензии MIT, BSD и zlib применяются после проверки точного релиза. Любая новая зависимость требует review версии, полного набора условий, notice, реально включённых транзитивных компонентов и режимов компоновки. CMake сверяет внесённые в [lockfile](../cmake/dependencies.lock.json) пакеты до конфигурации. Политика для исходников Stratum принадлежит автору проекта.

| Компонент | Закрепление и использование |
|---|---|
| SDL3 3.4.20, Zlib | Tag release-3.4.20, revision f00dc919c. Официальный source tar.gz сверяется по SHA-256. Статическая Windows-сборка включена только в PlatformSDL. |
| SDL yuv2rgb, BSD-3-Clause | Код внутри того же закреплённого архива SDL, используется базовыми преобразованиями поверхности. Сохранён исходный notice. |
| JSON for Modern C++ 3.12.0, MIT | Официальный объединённый `json.hpp` тега v3.12.0, commit 55f9368. Приватный parser Core, без отдельных артефактов или внешних библиотек. |

Сборка SDL включает Windows video и программную поддержку поверхностей SDL. Отключены HIDAPI/libusb, аудиобэкенды, gamepad/joystick, haptics, sensors, камера, dialog, tray, GPU и renderer, Vulkan, OpenGL ES, DirectX renderer, assembly и STB/miniz. Репозиторий SDL содержит исходники для других платформ и генерируемые пустые реализации отключённых API. В Stage 03 включён SDL_OPENGL только для editor-сборки. SDL обслуживает создание и представление GL-контекста из PlatformSDL. PlatformSDL отклоняет внешний override SDL3_DYNAMIC_API до первого вызова SDL и выключает optional Windows GameInput. В исходниках SDL есть отдельный опциональный код Steam storage. Stratum не вызывает Storage API и не подключает Steamworks SDK или Steam DLL. Системные Windows API, SDK и CRT MSVC регулируются условиями Microsoft.

Stage 03 добавляет два заголовка Khronos с фиксированными ревизиями, SHA-256 и проверенным лицензированием. [Происхождение и пины](../third_party/khronos/README.md) Bootstrap скачивает исходные данные из официальных релизов, конфигурация использует только локальный кеш. Подробности лицензий в [THIRD_PARTY_NOTICES](../THIRD_PARTY_NOTICES.md). [SDL release](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.20), [JSON release](https://github.com/nlohmann/json/releases/tag/v3.12.0)
