# Stage 03 — Graphics Renderer

**Stratum Engine `0.1.0-renderer.1` · Gudex Labs · 2 декабря 2026.**

**Статус READY.** R01–R29 выполнены. Дополнительные измерения R30 выполнены в доступном окружении. Release StratumEditor повторно открыт в режиме Lit для приёмки. [Финальный снимок окна](../out/stage03-qa/window-reopened.jpg)

## Входной контроль Stage 01 и Stage 02

До первой правки прочитаны отчёты [Foundation](STAGE_01_REPORT.md) и [Math](STAGE_02_REPORT.md), все документы пакета Stage 03, контракты и presets проекта. В отчёте Math проверены критерии M01–M25 и ссылки на исходные доказательства. `Stratum::Math`, 20 тестов Math и `StratumMathBench` присутствовали. До начала Stage 03 CTest прошёл **39/39** в каждой из четырёх комбинаций editor/headless и Debug/Release. Из них 19 Foundation/integration и 20 Math. [Baseline Debug](../out/stage03-qa/baseline-debug.log) · [Baseline Release](../out/stage03-qa/baseline-release.log) · [Baseline headless Debug](../out/stage03-qa/baseline-headless-debug.log) · [Baseline headless Release](../out/stage03-qa/baseline-headless-release.log)

Рабочий каталог без Git-репозитория. Снимок до правок охватывает 133 файла. После реализации совпали SHA-256 для 61 защищённого файла, включая весь Core и его C ABI, корневой CMake, Math, MathBench, тесты Math, RuntimeHost, window v1 и lock SDL/json. [Хеши до](../out/stage03-qa/baseline-sha256.json) · [Хеши после](../out/stage03-qa/final-sha256.json) · [Список правок с SHA-256](../out/stage03-qa/source-changes.json)

## Реализация

Renderer и RenderDemo — отдельные DLL editor-профиля, обнаруживаемые существующим CMake discovery. Renderer использует публичные ABI PlatformSDL и Stratum Math. PlatformSDL владеет окном и контекстом, а SDL3 3.4.20 собран статически в PlatformSDL. Контекст запрашивается в начале Renderer Initialize после регистрации PlatformSDL. GL dispatch загружается только при текущем контексте. Порядок освобождения проверен на штатном завершении и при сбоях Initialize и Start. [Архитектура](RENDERER_ARCHITECTURE.md) · [SDK](RENDERER_SDK.md) · [ADR 0005](adr/0005-gl-context.md)

Модуль реализует VBO/EBO, VAO, GLSL 450 Core, RGBA8/sRGBA8 текстуры с mipmaps, offscreen sRGB FBO с depth/stencil, readback, forward-проход с ambient, directional и Blinn–Phong specular. Для зеркальных моделей front face переключается, normal matrix берётся из Stratum Math. Demo включает процедурные кубы, сферу, треугольник, пол и оси, Lit/Unlit/Wireframe и две проекции. [Соглашения](RENDER_CONVENTIONS.md)

## Сборки и регрессия

| Конфигурация | Foundation | Math | Новые CPU/интеграционные | GPU CTest | Итог |
|---|---:|---:|---:|---:|---:|
| Editor Debug | 19 | 20 | 3 | 3 | 45/45 |
| Editor Release | 19 | 20 | 3 | 3 | 45/45 |
| Headless Debug | 19 | 20 | 3 | — | 42/42 |
| Headless Release | 19 | 20 | 3 | — | 42/42 |

Windows x64, MSVC v143 14.44.35229, CMake 4.5.0-rc2, SDL3 3.4.20. В среде сборки задан `TrackFileAccess=false` для MSBuild. Свежая конфигурация в out/stage03-clean собрана в Debug и Release. [Чистая Debug](../out/stage03-qa/build-clean-Debug.log) · [Чистая Release](../out/stage03-qa/build-clean-Release.log). Логи и JUnit сохранены в `out/stage03-qa`. [Debug CTest](../out/stage03-qa/test-debug.log) · [Release CTest](../out/stage03-qa/test-release.log) · [Headless Debug CTest](../out/stage03-qa/test-headless-Debug.log) · [Headless Release CTest](../out/stage03-qa/test-headless-Release.log)

## Headless и Inspector

Отдельный `windows-headless` настроен с `STRATUM_BUILD_EDITOR=OFF`. В Debug и Release `renderer.profile` проверяет выходные файлы и импорты PE. Headless-артефакты и план состоят из Runtime, Inspector, Diagnostics, SampleCounter и неграфических инструментов/тестов. Runtime Release дал `Counter=120` и `Stopped ticks=120` из каталога QA. В editor-плане порядок PlatformSDL → Renderer → RenderDemo. Старый тест Inspector с манифестом и некорректными PE-байтами прошёл. [Runtime 120](../out/stage03-qa/runtime-120-release.log) · [Импорты Runtime](../out/stage03-qa/runtime-imports-release.log) · [Импорты Renderer](../out/stage03-qa/renderer-imports-release.log) · [Editor-план](../out/stage03-qa/inspector-editor.log) · [Headless-план](../out/stage03-qa/inspector-headless.log)

## Реальные GPU-тесты

Ryzen 7 1700, GTX 1050 Ti, 8 ГБ RAM, Windows 11 Pro build 22000. Фактический контекст в обоих режимах — OpenGL 4.5.0 NVIDIA 582.78 Core, GLSL 4.50. Флаг Debug 2, Release 0, default framebuffer LINEAR. Пределы GPU из действующего контекста: texture 32768, 16 атрибутов, 32 samples, 84 UBO bindings, 65536 байт на UBO. [Сведения системы](../out/stage03-qa/hardware.json)

Оба набора GPU CTest прошли **3/3**. Smoke проверяет численные пиксели в центре и вне треугольника, 0.25 linear → 137 sRGB, alpha, обе очередности depth-теста, winding и mirror, orthographic/perspective clipping, нормали при растяжении, UV, resize и handles. Ошибочный GLSL получил реальное сообщение NVIDIA о `invalid_symbol`. В smoke также проверены отклонение отсутствующего файла и traversal, завершение последовательности Wireframe → Lit, а также сохранение содержимого после отклонённого resize.

Первый Debug-прогон дошёл до проверки счётчиков и отклонил сообщения driver performance уровня Medium. Диагностика теперь отдельно считает performance при том же журналировании. Финальный Debug smoke зарегистрировал одно Medium performance о синхронном readback, 0 GL errors и 0 High. Реальный OpenGL компилятор, ошибки API и сообщения иных типов уровня Medium проверяются отдельно. [Первый прогон](../out/stage03-qa/first-gpu-debug.log) · [GPU Debug](../out/stage03-qa/gpu-debug.log) · [GPU Release](../out/stage03-qa/gpu-release.log) · [Shader и triangle](../out/stage03-qa/gpu-Release-evidence/triangle.tga)

По 20 циклов в одном процессе на конфигурацию. В каждом цикле созданы окно, контекст, сцена и кадр, затем из журналов подтверждены `live=0`, снятие callback и уничтожение контекста. Это учёт собственных объектов и повторная работоспособность на одном драйвере. Четыре отдельные проверки fault injection вернули 1 и подтвердили откат. `version` и `dispatch` подменяют условие отказа на реальном контексте. `init` срабатывает после GL-аллокаций, `start` после Initialize. [Откат на Start](../out/stage03-qa/gpu-Release-evidence/start.log) · [Откат на Initialize](../out/stage03-qa/gpu-Release-evidence/init.log)

## Производительность Release

Во всех сценариях измерены 600 кадров после 120 кадров прогрева. GPU — реальные `GL_TIME_ELAPSED` samples, CPU — wall time вызова кадровой операции, interval — разница между стартами соседних кадров. Пропускная способность равна 600 / времени участка до получения последнего GPU результата. Для перцентилей использован nearest rank, медиана усредняет два центральных значения. CPU и GPU работают с перекрытием, поэтому время не суммируется. Offscreen FBO имеет указанные физические размеры. В этой серии отсутствуют swap, compositor, fullscreen present и readback. Swap interval запрошен и подтверждён как 0. Callback включён, readback выполнялся в отдельном smoke. Ограничение очереди — 16, GPU query polls выполняются по availability.

| Сцена и FBO | Draw / треугольников / линий | CPU med / P95 / P99, мс | GPU med / P95 / P99, мс | Интервал med / P95 / P99, мс | Кадров/с offscreen |
|---|---:|---:|---:|---:|---:|
| Base 1280×720 | 6 / 1867 / 43 | 0.100 / 0.151 / 0.208 | 0.075 / 0.077 / 0.680 | 0.106 / 0.165 / 0.308 | 8018.2 |
| Base 1920×1080 | 6 / 1867 / 43 | 0.101 / 0.189 / 0.424 | 0.151 / 0.154 / 0.823 | 0.109 / 0.450 / 1.632 | 5204.0 |
| Stress 1280×720 | 1000 / 12000 / 0 | 5.049 / 6.668 / 7.702 | 4.046 / 5.700 / 6.413 | 5.060 / 6.738 / 7.757 | 186.5 |
| Stress 1920×1080 | 1000 / 12000 / 0 | 5.093 / 7.127 / 8.663 | 4.055 / 5.955 / 7.252 | 5.113 / 7.172 / 8.704 | 183.6 |

Base 1080p укладывается в 16.67 мс по времени offscreen GPU и интервалу. Stress использует 1000 самостоятельных draw calls, а CPU-медиана около 5 мс близка в обоих разрешениях. Это указывает на чувствительность stress к стоимости submit при такой сцене. Учёт объёма ресурсов — 7 493 552 байт для 720p и 16 709 552 для 1080p, включая общие текстуры и meshes. Статистика принадлежит этому deterministic workload. Оконная проверка отдельно измерялась на доступном drawable до 1440×829.

| Сценарий | Итог | Покадровые данные |
|---|---|---|
| Base 720p | [JSON](../out/stage03-qa/bench-base-720/benchmark.json) | [CSV](../out/stage03-qa/bench-base-720/frames.csv) |
| Base 1080p | [JSON](../out/stage03-qa/bench-base-1080/benchmark.json) | [CSV](../out/stage03-qa/bench-base-1080/frames.csv) |
| Stress 720p | [JSON](../out/stage03-qa/bench-stress-720/benchmark.json) | [CSV](../out/stage03-qa/bench-stress-720/frames.csv) |
| Stress 1080p | [JSON](../out/stage03-qa/bench-stress-1080/benchmark.json) | [CSV](../out/stage03-qa/bench-stress-1080/frames.csv) |

## Окно и снимки

Запуск из QA-каталога. В Debug с VSync 1 и Release с VSync 0/CAP 120 Hz выполнено по 40 кадров. В обоих логах `submitted=40 presented=40 swaps=40 errors=0`, fixed ticks 38 и 21 соответственно. На Windows desktop проверены клавиши 1/2/3/O/R, maximize 1280×720 → 1440×829, свернуть/восстановить, потеря и возврат focus по Alt+Tab, закрытие через Alt+F4. При minimize SDL сохранил размеры пикселей, пауза наступила по флагу minimize. Ветвь с нулевым drawable использует ту же паузу, нулевой extent отдельно проверен в descriptor test. [Present Debug](../out/stage03-qa/present-Debug.log) · [Present Release](../out/stage03-qa/present-Release.log) · [Журнал Windows-сессии](../out/stage03-qa/gui/stratum-4008.log)

Снимки получены непосредственно с окна Win32. [Lit](../out/stage03-qa/window-lit.jpg) · [Unlit](../out/stage03-qa/window-unlit.jpg) · [Wireframe](../out/stage03-qa/window-wireframe.jpg) · [Orthographic](../out/stage03-qa/window-ortho.jpg) · [Maximize](../out/stage03-qa/window-maximized.jpg) · [Restore](../out/stage03-qa/window-restored.jpg)

Отдельно сняты данные реальных FBO в TGA. [Lit](../out/stage03-qa/fbo-lit/scene.tga) · [Unlit](../out/stage03-qa/fbo-unlit/scene.tga) · [Wireframe](../out/stage03-qa/fbo-wireframe/scene.tga) · [Orthographic](../out/stage03-qa/fbo-ortho/scene.tga)

## Запуск и память

Три тёплых запуска Release дали 723.2, 551.3 и 563.2 мс до наблюдаемой записи первого успешного swap. Медиана — 563.2 мс. Измерение включает создание процесса и окно опроса журнала 15 мс. Первые два процесса штатно завершились после 40 кадров, третий оставлен открытым. [Warm startup](../out/stage03-qa/warm-start.json) · [Журнал финального запуска](../out/stage03-qa/warm-3/stratum-19236.log)

| Состояние | Working set | Private bytes | CPU за окно замера |
|---|---:|---:|---:|
| Открытое окно 1440×829, статическая сцена, VSync | 107.4 МиБ | 161.4 МиБ | 328.1 мс за 4017.5 мс |
| Окно свёрнуто | 107.4 МиБ | 161.4 МиБ | 0 мс по счётчику ОС за 4513.4 мс |
| Stress 1080p, отдельный процесс, максимум из 31 выборки | 50.9 МиБ | 108.5 МиБ | — |

Измерения относятся к process memory. Снимки working set/private взяты через OS process counters. Пиковые значения stress — из дискретных замеров отдельного прогона, который использует offscreen без видимого окна. [Окно](../out/stage03-qa/process-visible.json) · [Minimize](../out/stage03-qa/process-minimized.json) · [Stress](../out/stage03-qa/stress-memory-samples.csv)

Cold start — **NOT RUN**, для замеров использовалась уже прогретая сессия Windows. Multi-monitor DPI — **NOT RUN**, во время проверки доступен один desktop. Scale 1.0 и изменение фактических пикселей проверены при resize.

## Приёмка R01–R30

| ID | Результат | Доказательство |
|---|---|---|
| R01 | PASS | До изменений 19 Foundation + 20 Math × 4. Проверены M01–M25 и исходный SHA-256. |
| R02 | PASS | Совпали SHA-256 Core, C ABI, корневого CMake, Math и window v1. [Аудит](../out/stage03-qa/protected-sha256.log) |
| R03 | PASS | `renderer.profile`, `integration.inspector`, `integration.discovery`. [Editor-план](../out/stage03-qa/inspector-editor.log) |
| R04 | PASS | Headless Debug/Release, `renderer.profile`, Runtime 120 ticks, PE imports. |
| R05 | PASS | Debug/Release, все 39 исходных тестов и 3 новых CPU/интеграционных в каждой конфигурации. |
| R06 | PASS | Реальный GTX 1050 Ti, GL 4.5 Core профиль 1. Атрибуты заданы до вызова `SDL_CreateWindow`. |
| R07 | PASS | `renderer.gpu_rollback`, ошибки version и dispatch. [Version](../out/stage03-qa/gpu-Release-evidence/version.log) · [Dispatch](../out/stage03-qa/gpu-Release-evidence/dispatch.log) |
| R08 | PASS | PlatformSDL — единственный SDL-владелец. Проверки owner thread, teardown Renderer перед context destruction. |
| R09 | PASS | Реальный GL callback, labels, 0 unexpected GL errors, High 0. Medium performance при readback сохранён. |
| R10 | PASS | `renderer.descriptors` и indexed GPU draw/updates в smoke. |
| R11 | PASS | GLSL 450, реальная компиляция/линковка штатной пары и лог отсутствующего GLSL символа. |
| R12 | PASS | Пиксели асимметричной текстуры, linear/sRGB, padded rows, mipmaps и ошибки stride. |
| R13 | PASS | Depth FBO, readback, resize 160×128 → 257×113, сохранение пикселей после отклонения extent. |
| R14 | PASS | Triangle readback, центр и внешняя область. [Triangle](../out/stage03-qa/gpu-Release-evidence/triangle.tga) |
| R15 | PASS | `renderer.geometry` проверяет индексы, winding и unit normals куба, плоскости и сферы. Сетка и оси — в desktop capture. |
| R16 | PASS | CPU viewport/depth и GPU XY/clipping golden для perspective и ortho. |
| R17 | PASS | GPU проверяет две очередности draw, culling и mirror. |
| R18 | PASS | GPU проверяет fill после Wireframe, inverse-transpose при nonuniform scale. Три реальных режима сняты с окна. |
| R19 | PASS | 0.25 linear → 137 sRGB проверено в FBO и default back buffer. Проверены UV, alpha, sRGBA8. |
| R20 | PASS | `renderer.descriptors`, GPU invalid/wrong kind/stale handle, double destroy, диапазоны. |
| R21 | PASS | По 40 submit/present/swap в Debug и Release. Fixed tick имеет собственный счётчик. |
| R22 | PASS | Resize, minimize/restore, Alt+Tab, закрытие и повторное открытие в Windows desktop. Пустой drawable обрабатывается той же ветвью паузы. |
| R23 | PASS | Swap interval 1 и 0 подтверждены драйвером. При 0 cap 120 Гц. Свёрнутый период 4.5 с дал 0 мс CPU по счётчику ОС. |
| R24 | PASS | GPU CTest и editor запуск из чужого CWD. Traversal и missing shader отклонены. |
| R25 | PASS | Откат частичного Init/Start, exit 1, live 0, снятие callback перед удалением контекста. |
| R26 | PASS | По 20 in-process циклов в Debug и Release с реальными draw и teardown. |
| R27 | PASS | Реальные снимки окна Lit, Unlit, Wireframe, Orthographic. Release запущен для проверки. |
| R28 | PASS | 4 Release-варианта × 600 измеренных реальных GPU samples, raw CSV и JSON, CPU/GPU/interval статистика. |
| R29 | PASS | SDK, архитектура, conventions, ADR, pins, лицензии и список правок с хешами. [Khronos](../third_party/khronos/README.md) |
| R30 | Частично | Warm startup и память измерены. Cold start и multi-monitor DPI — NOT RUN. |

## Воспроизведение

Команды PowerShell из D:/Gudex/Gudex Labs/StratumEngine:

```powershell
$env:TrackFileAccess='false'
cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON
foreach ($cfg in 'debug','release') {
    cmake --build --preset "windows-$cfg"
    ctest --preset "windows-$cfg" -LE gpu --output-on-failure
    ctest --preset "windows-$cfg" -L gpu -V
}
cmake --preset windows-headless
foreach ($cfg in 'Debug','Release') {
    cmake --build out/windows-headless --config $cfg --parallel 4
    ctest --test-dir out/windows-headless -C $cfg --output-on-failure
}
& .\out\windows-headless\bin\Release\StratumRuntime.exe --headless --ticks 120
& .\out\windows-msvc\bin\Release\StratumModuleInspector.exe --profile editor

cmake --preset windows-msvc -B out/stage03-clean -DSTRATUM_RENDER_GPU_TESTS=ON
foreach ($cfg in 'Debug','Release') {
    cmake --build out/stage03-clean --config $cfg --parallel 4
}

$bin=(Resolve-Path 'out/windows-msvc/bin/Release').Path
Push-Location out/stage03-qa
try {
    & "$bin/StratumEditor.exe" --config ./editor.json --frames 40 --vsync 0
    foreach ($resolution in @(@{W=1280;H=720},@{W=1920;H=1080})) {
        & "$bin/StratumRenderLab.exe" --bench --width $resolution.W --height $resolution.H --out "bench-base-$($resolution.H)"
        & "$bin/StratumRenderLab.exe" --bench --stress --width $resolution.W --height $resolution.H --out "bench-stress-$($resolution.H)"
    }
} finally { Pop-Location }
```

## Изменённые файлы

Полный список путей, операций и SHA-256 сохранён в [source-changes.json](../out/stage03-qa/source-changes.json).

| Пути | Правка |
|---|---|
| `modules/Renderer/` | Новый DLL, C ABI, manifest/discovery, ресурсы и четыре GLSL-файла |
| `modules/RenderDemo/` | Новый DLL, API кадра, procedural geometry, base/stress |
| `modules/PlatformSDL/platform_sdl.cpp`, `manifest.json`, `include/stratum/gl_window.h` | Создание GL-контекста, capability v1 и события |
| `apps/EditorHost/main.cpp`, `UI/Foundation/CMakeLists.txt`, `renderer_window.cpp`, `include/stratum/ui/renderer_window.hpp` | Запуск окна и кадров через UI/Foundation |
| `cmake/Dependencies.cmake` | SDL_OPENGL в editor-сборке |
| `tools/RenderLab/`, `tests/render/`, `tests/CMakeLists.txt` | Инструмент, GPU fixtures, CPU и профильные проверки |
| `third_party/khronos/`, `third_party/licenses/Khronos-*.txt`, `.gitattributes` | Пины заголовков, notices и сохранение исходных байтов |
| `README.md`, `CHANGELOG.md`, `THIRD_PARTY_NOTICES.md`, `docs/DEPENDENCIES.md`, `docs/RENDER*.md`, `docs/adr/0005-gl-context.md`, `docs/STAGE_03_REPORT.md` | Сборка, архитектура, SDK, соглашения и локальные результаты |
