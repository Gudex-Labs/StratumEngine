# Зависимости системы материалов

| Проект | Зафиксированная версия | Лицензия | Назначение |
| --- | --- | --- | --- |
| [MaterialX](https://github.com/AcademySoftwareFoundation/MaterialX/releases/tag/v1.39.4) | v1.39.4 | Apache-2.0 | Core, Format, GenShader, GenGlsl, генератор Vulkan GLSL и используемые определения нод |
| [pugixml](https://github.com/zeux/pugixml/tree/v1.9) | 1.9 в дереве MaterialX | MIT | XML-парсер в MaterialXFormat с изменениями авторов MaterialX |
| [DirectXTex](https://github.com/microsoft/DirectXTex/releases/tag/may2026) | may2026 | MIT | Декодирование, преобразование форматов, CPU-распаковка DDS, масштабирование и подготовка сборочных данных текстур |
| [Vulkan SDK](https://vulkan.lunarg.com/) | 1.4.363.1 на машине QA | Уведомления установленного SDK | Существующий Shaderc и glslc для SPIR-V |

| [SPIRV-Reflect](https://github.com/KhronosGroup/SPIRV-Reflect) | Из установленного Vulkan SDK | Apache-2.0 | Реальные смещения uniform и descriptor bindings MaterialX SPIR-V |

Для Vulkan bridge требуется `spirv_reflect.c` и `spirv_reflect.h` из установленного SDK, а также Shaderc. CMake ищет их в Include/Source (в том числе подкаталогах SPIRV-Reflect). Отдельная сеть или DLL не нужны; OpenGL и Headless не используют SPIRV-Reflect. При отсутствии исходников установи соответствующие компоненты SDK. Сохраняй уведомления SDK при распространении.

Официальные архивы и их SHA-256 перечислены в [реестре](../cmake/dependencies.lock.json). `scripts/bootstrap.ps1` записывает проверенные архивы в `.deps/cache`, после чего CMake проверяет их повторно и собирает статические библиотеки MSVC. Используются CMake 3.28+, Visual Studio 2022 v143, Windows SDK x64 и существующие профили Stratum. Профиль `-Headless` загружает JSON и MaterialX.

В конфигурации MaterialX отключены OSL, MDL, MSL, Python, JavaScript, тестовые и демонстрационные приложения. CMake размещает нужные определения и уведомления в `bin/<config>/materialx`. Этот каталог входит в поставку вместе с исполняемым файлом. DirectXTex использует Windows SDK и системный WIC. D3D11, D3D12, OpenMP, дополнительные декодеры и инструменты DirectXTex выключены. Лицензия размещается в `bin/<config>/licenses`.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\bootstrap.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build-And-Run.ps1 -VulkanPreview -Headless
```

Уведомления и копии лицензий находятся в [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).
