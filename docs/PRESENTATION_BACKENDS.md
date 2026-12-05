# Backend вывода Stratum Editor

## Stage 10.1.02 — ревизия HWND

Electron-редактор запускает Win32 HWND на Windows x64. Из штатного маршрута удалены Canvas, `frame`/`capture` RPC, передача RGBA, binary parser и переключатель backend. Нативный OpenGL Renderer, режимы сцены и C ABI сохранены. Offscreen readback для регрессий собран отдельно в `StratumEditorGpuTest.exe` при `BUILD_TESTING`. Чтение миниатюр 96×96 осталось в редакторе.

### Составной вывод окна

Поводом для ревизии стала видимость OpenGL child под Chromium. Сравнение одного и того же реального WGL child показало, что непрозрачные `BrowserWindow` и `BaseWindow` с тремя непересекающимися `WebContentsView` полностью закрывают сцену. Прозрачный `BaseWindow` и прозрачный `BrowserWindow` с очищенной альфой над viewport показывают сцену со штатными параметрами Chromium. Прозрачный `BrowserWindow` с непрозрачным HTML в этой области снова скрывает сцену. `gpu_compositing`, OpenGL, rasterization и WebGL в Electron в успешном опыте включены. [A/B BrowserWindow](../out/stage10-1-02-revision/browser-window-alpha-hole.json) · [BaseWindow](../out/stage10-1-02-revision/base-window-transparent.json) · [Electron Custom Window Styles](https://www.electronjs.org/docs/latest/tutorial/custom-window-styles)

Штатная оболочка сохраняет одно Electron-окно и существующие React-компоненты. Фон оболочки рисуется вокруг прямоугольника viewport. Win32 child живёт строго в его клиентских границах. React dropdown и диалог передают пересекающиеся прямоугольники, которые вычитаются из оконного региона child. Нативный pass затемняет остальную сцену под диалогом. В Brush Workshop снята Command Palette с видимой сценой по обе стороны диалога. [Окно](../out/stage10-1-02-revision/editor-hwnd-alpha.jpg) · [Command Palette](../out/stage10-1-02-revision/editor-hwnd-palette.jpg)

У старого прототипа открытие любого popup вызывало `ShowWindow(SW_HIDE)` для всего viewport. Это воспроизведённое мигание сцены при работе с меню. В ревизии идентичные области исключаются из повторных вызовов `SetWindowPos` и `SetWindowRgn`. Первый показ следует после первого swap, обычный resize сохраняет z-order и фокус. В 1 000 последовательных замерах на неподвижном окне счётчики всего запуска дали один `SetWindowPos`, один `ShowWindow`, один `WM_PAINT`, один `WM_SIZE`, ноль `WM_ERASEBKGND`, ноль смен контекста и одно начальное изменение размера FBO. Это исключает эти операции как причину ежекарточного мерцания в измеренном сценарии. Полного инструментального измерения мерцания всех панелей при каждом переходе нет. [Win32 Child Window Update Region](https://learn.microsoft.com/en-us/windows/win32/gdi/child-window-update-region) · [Счётчики](../out/stage10-1-02-revision/hwnd-alpha-24.json)

### Ввод и оверлеи

- Нативный `ViewportInput` обрабатывает кнопки, колесо, Raw Input для вращения, клавиатуру, capture lost и focus lost. Контроллер обновляет камеру на потоке WGL. React отправляет настройки и получает метаданные пять раз в секунду. Команда `hwndConfigure` отправляется при изменении параметров, геометрии или видимой области popup. Положение курсора переводится из клиентских пикселей HWND в текущий offscreen extent один раз.
- `NativeViewport` использует действующие команды World `pick`, `gizmoBegin`, `gizmoUpdate`, `gizmoCommit`, `brushPick` и `brushOutline`. CSG переносит ID владельца до результирующего полигона. Picking использует видимую поверхность после булевых операций. Тест совпадающих Add/Subtract подтверждает, что удалённая поверхность больше не выделяется. Выбор в сцене обновляет Outliner и Details, выбор в Outliner передаётся нативному контроллеру. Drag по оси Translate и Ctrl+Z вручную вернули стену с X=68,67972 на X=0.
- `EditorOverlayPass` рисует на backbuffer после прохода показа сцены и до `SwapBuffers`. Он задаёт viewport, framebuffer, depth mask, blending, culling и shader program. Нативно рисуются контуры выбора, Brush face/edge/vertex, gizmos, bounding boxes, marquee, индикатор XYZ, HUD и подпись инструмента. Marquee выбирает сущности по проекции их центров. Текст HUD использует компактный встроенный шрифт.
- Для переноса ресурсов введён OLE `IDropTarget` с одноразовым токеном. Content Browser хранит связь токена с Asset ID в main. Координаты `Drop` переводятся в HWND и передаются существующей нативной команде `place`. Регрессия проверяет регистрацию `IDropTarget`. Результат интерактивного переноса указан в итоговом отчёте.

### Замеры на Brush Workshop

GTX 1050 Ti, Ryzen 7 1700, Electron 45.6.0, SDL 3.4.20, Windows 100%, Lit, FBO и viewport 928×480, cap 24. В обоих прогонах 1 000 выборок после прогрева и 2 draw calls сцены. HWND запрашивал WGL VSync 1. В `binary` WGL swap отсутствовал, показ выполнял Chromium. GPU elapsed относится к проходу Renderer, нативный HUD отдельно не входит в этот запрос. У HWND CPU frame включает подготовку HUD, submit и swap. RPC `binary` включает синхронное чтение и транспорт. Сравнение не измеряет задержку ввода или число физических показов. [HWND](../out/stage10-1-02-revision/hwnd-alpha-24.json) · [Binary](../out/stage10-1-02-revision/binary-24.json)

| Метрика | Binary P50 / P95 / P99 | HWND P50 / P95 / P99 |
|---|---:|---:|
| CPU submit, мс | 0,364 / 0,497 / 0,688 | 0,233 / 0,275 / 0,352 |
| GPU elapsed, мс | 0,140 / 0,157 / 0,281 | 0,248 / 0,261 / 0,424 |
| Readback + flip, мс | 1,748 / 6,062 / 6,811 | — |
| SDL swap, мс | — | 0,554 / 0,714 / 0,873 |
| Интервал CPU между кадрами, мс | 42,469 / 48,917 / 54,191 | 42,165 / 43,259 / 43,623 |
| CPU frame, мс | — | 0,928 / 1,121 / 1,326 |
| RPC одного кадра, мс | 6,893 / 11,241 / 15,045 | нет запросов на кадр |
| Полноразмерный readback и pixel IPC, байт/кадр | 1 781 760 | 0 |

Получено 23,46 ответа/с `binary` и 23,64 swap/с HWND. В прогонах ноль ошибок GL и debug-high событий. В HWND 1 000 уникальных GPU tags и стабильные 3 830 888 байт по счётчику хранилища Renderer. Это не измерение VRAM процесса. PresentMon не найден локально. Пропущенные показы дисплея и input-to-photon остались без замера.

## История — первоначальный прототип 10.1.02

Этот раздел фиксирует исходные условия до ревизии. Штатным в исходной реализации был `binary`, а `STRATUM_EDITOR_PRESENTATION=hwnd` включал экспериментальный вывод. Команды и ограничения ниже относятся к той версии.

### Устройство и жизненный цикл

- Electron main получает восьмибайтовый `BrowserWindow.getNativeWindowHandle()`, читает его как `BigInt` и передаёт процессу bridge дескриптор `16 hex:PID`. React передаёт только координаты и видимость. PlatformSDL валидирует Win32 handle, принадлежность PID и корневое окно. [Electron BrowserWindow](https://www.electronjs.org/docs/latest/api/browser-window)
- PlatformSDL создаёт `WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_DISABLED` сразу под Electron HWND с совпадающим DPI awareness. SDL 3.4.20 оборачивает его через `SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER`. Действующая настройка SDL создаёт OpenGL 4.5 Core и запрашивает double buffer. Прототип устанавливает swap interval 1. [SDL3 SDL_CreateWindowWithProperties](https://wiki.libsdl.org/SDL3/SDL_CreateWindowWithProperties) · [Win32 SetParent](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setparent)
- Внутренний `HwndPresentation` проверяет живой parent, возрастающее поколение и границы client area. React замечает и resize, и перемещение панели через `getBoundingClientRect()`. Main переводит CSS в DIP по zoomFactor, bridge переводит DIP в физические пиксели по `GetDpiForWindow`. `setVisible`, `suspend` и `resume` управляют child. В штатном завершении bridge скрывает child, затем Renderer освобождает ресурсы, PlatformSDL уничтожает контекст, SDL-обёртку и Win32 child. [Win32 High DPI](https://learn.microsoft.com/en-us/windows/win32/hidpi/high-dpi-desktop-application-development-on-windows)
- В обоих режимах рисуют действующие RenderDemo и Renderer. `hwndFrame` указывает реальные размеры окна для финального прохода в default FBO, выполняет SDL swap и возвращает JSON-метаданные. Просмотр `render` подтверждает, что этот путь возвращается до выделения RGBA, вызова `r.api->read` и разворота строк. `frame` и `capture` с полным readback блокируются в режиме HWND. У миниатюр ассетов есть отдельный readback 96×96. Picking сохраняет действующий C++ ray cast.

### Проверка реального окна

Windows x64, Ryzen 7 1700, GTX 1050 Ti, NVIDIA 582.78, Electron 45.6.0, SDL 3.4.20, Release. Использована локальная копия Brush Workshop `ViewportHWND` с 20 сущностями. Рабочий стол 1440×900, DPI 96 (100%). Менеджер проектов открыт при 1280×720, редактор — в доступной области 1440×853. DPI 125% и 150%, 1920×1080 и перенос между мониторами не проверены.

| Проверка | Результат |
|---|---|
| HWND со штатными флагами Electron | Счётчик swap растёт, viewport пустой. Это видно в снимке окна и в захвате экрана через `desktopCapturer`. [Окно](../out/stage10-1-02/hwnd-window-capture.jpg) · [Область экрана](../out/stage10-1-02/hwnd-compositor-viewport.png) |
| Отдельный запуск с `--disable-direct-composition` | 3D-сцена и сетка видны. Флаг применён только к диагностическому процессу. [Снимок](../out/stage10-1-02/hwnd-directcomposition-disabled.jpg) · [Исходник Chromium](https://chromium.googlesource.com/chromium/src/%2B/c0d498102f4c393d9432b73c4c664e04b9270d43/ui/gl/gl_switches.cc) |
| Выбор и манипуляторы | Клик по 3D-стене выделяет `Right exterior wall` в Outliner. Видимый child перекрывает SVG Move gizmo, оси и HUD. При скрытии child снова видны SVG и HUD. [Move](../out/stage10-1-02/hwnd-move-overlay.jpg) · [Скрытая поверхность](../out/stage10-1-02/hwnd-context-menu-gizmo.jpg) |
| Меню и диалог | Command Palette и контекстное меню Outliner доступны, но временное скрытие поверхности убирает изображение всего viewport. Нативный список выбора Lit открывается поверх сцены. Полный обход всех меню, modal, tooltips и drag/drop не выполнен. [Палитра](../out/stage10-1-02/hwnd-command-palette.jpg) |
| Layout и повторное открытие | Сплиттер изменил высоту viewport с 480 до 397 при ширине 928. После maximize/restore и сворачивания с возвратом сцена была видна в границах панели. File → Close Project завершил bridge первого запуска и вернул Project Manager. Повторное открытие подняло свежий bridge. Полная проверка потери focus, drag capture и нестандартного завершения родителя остаётся открытой. [Сплиттер](../out/stage10-1-02/hwnd-splitter.jpg) |

Пустой viewport в стандартной конфигурации и перекрытие gizmos в диагностической конфигурации блокируют использование этого вывода как штатного. Для ручной проверки оставлен открытым редактор с `binary`, той же сценой и выделенной стеной. [Штатный viewport с Move gizmo](../out/stage10-1-02/editor-stable-move.jpg)

### Измерения

Сравнение с [аудитом Stage 10.1.01](STAGE_10_1_BASELINE.md). В исходном прогоне `binary` замерялся напрямую из Node при 960×540 без cap Electron. Прогон HWND шёл через Electron с cap 24 FPS и отчётом драйвера swap interval 1. В обоих прогонах сцена давала 2 draw calls и 2 850 треугольников. Разрешение, нагрузка финального прохода и условия синхронизации различаются. Round trip включает обработку bridge и парсинг ответа, поэтому отдельное время передачи и задержка показа по нему не определяются.

| P50 / P95, мс | Baseline `binary` | HWND со штатным Chromium, пустой viewport | HWND с отключённым DirectComposition, видимый viewport |
|---|---:|---:|---:|
| CPU submit | 0,563 / 0,924 | 0,223 / 0,344 | 0,191 / 0,246 |
| GPU elapsed | 0,052 / 0,089 | 0,223 / 0,240 | 0,194 / 0,204 |
| Readback + flip | 1,692 / 2,604 | отсутствует в `hwndFrame` | отсутствует в `hwndFrame` |
| SDL swap | — | 0,613 / 0,905 | 0,549 / 0,673 |
| RPC round trip | 7,012 / 9,606 | 1,360 / 2,132 | 1,210 / 1,574 |
| Интервал между ответами | 7,079 / 9,711 | 42,244 / 44,588 | 42,367 / 44,290 |

При 928×480 после 120 кадров прогрева получено 1 000 последовательных успешных swap за 43,151 с между первым и последним ответом (23,15 ответа/с), 1 000 уникальных GPU tags и 0 байт framebuffer readback в `hwndFrame`. Размер полезной нагрузки ответа — 449 байт медиана, 452 байта P95, 448 934 байта всего. Это размер JSON результата без обёрток pipe и IPC. В baseline один RGBA payload занимал 2 073 600 байт. Успешный swap сам по себе не подтверждает, что кадр виден на экране. [Замеры HWND](../out/stage10-1-02/hwnd-frames.json)

В видимом прогоне после изменения сплиттера offscreen FBO был 928×397, Win32 drawable — 928×396. Округление двух границ отдельно даёт разницу в один пиксель относительно округления размера React. Получено ещё 1 000 последовательных успешных swap после прогрева, 1 000 уникальных GPU tags и 0 байт framebuffer readback за 42,549 с между первым и последним ответом (23,48 ответа/с при лимите 24). Суммарно 448 946 байт JSON. Видимая сцена подтверждена снимком окна. Частота отображения на мониторе и задержка от ввода до показа не измерялись. [Замеры](../out/stage10-1-02/hwnd-visible-frames.json) · [Снимок](../out/stage10-1-02/hwnd-visible-benchmark.jpg)

### Сборка и повторение

Bridge собран в Debug и Release. Итоговый CTest Release — 57/57, включая 5 тестов с меткой `gpu`. Electron — 42/42, включая проверку старших битов x64 HWND и ограничение DIP-геометрии; TypeScript и production build прошли. `native-live`, `native-viewport`, `native-soak` прошли на финальном Release bridge. Дескриптор с несуществующим HWND был отклонён PlatformSDL до инициализации OpenGL. [CTest](../out/stage10-1-02/ctest-final.log) · [Electron](../out/stage10-1-02/npm-test-final.log) · [Неверный HWND](../out/stage10-1-02/invalid-parent.log)

```powershell
cmake --build --preset bridge-release
cmake --build --preset bridge-debug
ctest --preset windows-release --output-on-failure
npm --prefix UI/Electron test
npm --prefix UI/Electron run typecheck
npm --prefix UI/Electron run build
$ui = (Resolve-Path UI/Electron).Path
$qa = (Resolve-Path out/stage10-1-02).Path
$env:STRATUM_EDITOR_PRESENTATION = 'hwnd'
$env:STRATUM_HWND_BENCH_FILE = Join-Path $qa 'hwnd-visible-frames.json'
& "$ui/node_modules/electron/dist/electron.exe" "$ui" "--user-data-dir=$qa/editor-profile" --disable-direct-composition
# Откройте локальный ViewportHWND. Для штатного запуска уберите обе переменные и флаг Chromium.
```

Изменения этапа находятся в `UI/Electron/desktop/main.cjs`, `UI/Electron/desktop/hwnd-presentation.cjs`, `UI/Electron/native/main.cpp`, `UI/Electron/native/presentation.hpp`, `UI/Electron/src/LiveViewport.tsx`, `UI/Electron/src/main.tsx`, `UI/Electron/tests/hwnd-presentation.test.cjs`, `modules/PlatformSDL/platform_sdl.cpp`, `modules/PlatformSDL/hwnd_preview.hpp`, `docs/PRESENTATION_BACKENDS.md` и `docs/STAGE_10_1_PROGRESS.md`. Сборки, журналы и захваты хранятся локально в `out/stage10-1-02`.

### Ручная проверка штатного режима

1. В оставленном окне `ViewportHWND` проверьте Brush Workshop, HUD `Native GL` и цветные оси Move на правой внешней стене.
2. Откройте и закройте Command Palette (`Ctrl+K`). Сцена должна оставаться под полупрозрачным затемнением, после закрытия gizmo снова доступен для работы.
3. Сдвиньте сплиттер между Viewport и Content Browser и проверьте, что сцена и её элементы управления обновили положение вместе с панелью.

## Current 10.1.15 status (supersedes prototype status above)

Normal editor presentation uses the revised native HWND controller with transparent Chromium aperture, native input and native overlay batch; no binary frame RPC in production. Both OpenGL and optional Vulkan bridges are available. API switch restarts native session; startup-only fallback to OpenGL with warning, no Direct3D. Context/resource ownership, version checks and fallback are described in `STAGE_10_1_08_5.md`, `VIEWPORT_ARCHITECTURE.md` and renderer ADRs. Full-frame readback remains restricted to the separate diagnostic tool; thumbnail readback is separate. Earlier prototype figures are historical, not current performance. Author reported both native HWND tests PASS in 10.1.14. Final 1000-swap-per-preset runs and actual React window tests are supplied but pending execution on Windows (`STAGE_10_1_15.md`).
