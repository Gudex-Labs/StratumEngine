# Stage 10.1.01 — Audit & Baseline

**Статус: ожидает приёмки.** База исходников — `41ba27e`. Проверена локальная Release-сборка на Windows x64, Ryzen 7 1700, GTX 1050 Ti, OpenGL 4.5 Core NVIDIA 582.78. Bridge — `0.1.0-editor.p6`, RPC protocol 1. SDL 3.4.20, Electron 45.6.0, React 19.2.6, TypeScript 5.9.3, Vite 7.3.8. ViewportValidation — отдельная копия уровня Brush Workshop с 20 Brush-объектами в `out/stage10-1-01`. Blank Template и пользовательские проекты остались вне проверки.

## Путь от ввода к отображению

| Участок | Исходник и поведение |
|---|---|
| Ввод и объём кадра | [LiveViewport.tsx](../UI/Electron/src/LiveViewport.tsx) получает DOM pointer/keyboard, управляет захватом, вычисляет размер из CSS box, DPR и render scale, ждёт единственный in-flight кадр. ResizeObserver ставит dirty. setTimeout контролирует cap и снижает частоту опроса при сворачивании/паузе. |
| Камера | [camera.ts](../UI/Electron/src/camera.ts) хранит orbit target, yaw/pitch, distance и ortho half-height. Free look сохраняет eye, orbit вращается вокруг target, TS считает pan, fly, zoom и axial poses. React сохраняет perspective pose. C++ проверяет вход и собирает RH view/projection через Stratum Math. |
| Electron IPC | [preload.cjs](../UI/Electron/desktop/preload.cjs) → [main.cjs](../UI/Electron/desktop/main.cjs). Main проверяет sender, режим и extent, получает один frame, конвертирует Buffer в Uint8Array и возвращает его через IPC. |
| Процесс bridge | [bridge.cjs](../UI/Electron/desktop/bridge.cjs) запускает subprocess, максимум 8 ожидающих RPC. Бинарный parser выделял буфер после заголовка и копировал входные фрагменты. `STRATUM_FRAME` нёс JSON-заголовок и бинарный RGBA, legacy capture отдавал base64. С ревизии 10.1.02 этот parser используется только [offscreen-тестами](../UI/Electron/tests/diagnostic-frame-parser.cjs). |
| WGL/SDL | [PlatformSDL](../modules/PlatformSDL/platform_sdl.cpp) создаёт скрытое SDL OpenGL окно, делает 4.5 Core context текущим на потоке владельца. Bridge обрабатывает SDL pump при RPC. Основной ввод камеры идёт через Electron. |
| Нативный кадр | [native/main.cpp](../UI/Electron/native/main.cpp) → `stratum.render.demo.viewport` v1 → [RenderDemo](../modules/RenderDemo/src/demo.cpp) → `stratum.renderer` v1. Demo выбирает World или прежнюю тестовую сцену, готовит grid/mesh и вызывает begin/draw/end с display extent 0×0. |
| FBO и readback | [resources.cpp](../modules/Renderer/src/resources.cpp) выделяет single-sample SRGB8_ALPHA8 + Depth24Stencil8, меняет FBO транзакционно по pixel extent. [frame.cpp](../modules/Renderer/src/frame.cpp) читает offscreen через `glGetTextureImage` в CPU-буфер, `glReadPixels` предусмотрен для default FBO. PBO в этом тракте отсутствует. Bridge переворачивает строки, пишет RGBA в stdout. |
| Показ | React копирует Uint8Array в Uint8ClampedArray, создаёт ImageData и вызывает Canvas2D putImageData. CSS canvas занимает panel и использует object-fit: contain. Swap SDL есть у отдельного нативного EditorHost, кадр Electron представляет Chromium/Win32 compositor. CPU tooltip измеряет запись Canvas, не момент сканирования дисплея. |

## Рендеринг и состояние

- [scene.vert/frag](../modules/Renderer/shaders) реализуют opaque forward, ambient + directional diffuse + Blinn–Phong. Тени, AO и постобработка отсутствуют. В режиме Lit normal matrix — inverse transpose, GLSL нормализует нормаль; отрицательный determinant меняет front face. CCW, back-face culling, depth LESS, depth clear 1. Wireframe использует polygon mode. MSAA и temporal AA в FBO отсутствуют. 
- Текстуры и целевой sRGB attachment используют аппаратный decode/encode, освещение выполняется в linear. Native present quad обрабатывает кодирование default framebuffer; в ветке Electron читается offscreen RGBA8. Более широкую цветовую сверку через системный ICC/DWM не проводил.
- World ([world.cpp](../modules/World/src/world.cpp)) хранит локальный TRS, иерархию, метаданные, stable IDs и epoch handles. Pick строит C++ ray по view/pixel и выбирает примитивы либо исходные полигоны Brush. Gizmos проецируются и рассчитывают трансформацию в C++; TS рисует SVG и управляет захватом. Undo/redo хранит bounded snapshots, commit одного drag создаёт одну запись.
- Brush ([csg.cpp](../modules/Brush/src/csg.cpp)) вычисляет BSP и triangulation на CPU. World публикует `stratum.world.brush` v1; RenderDemo переиспользует VAO/VBO/EBO по serial, освобождает заменённые ресурсы. Отдельный EGL/D3D compositor backend в этом пути отсутствует. Renderer освобождает GL names и снимает callback до teardown контекста PlatformSDL.
- Базис из [Math](MATH_CONVENTIONS.md): RH +X вперёд, +Y влево, +Z вверх, см, радианы, column-major, OpenGL RH_NO. Независимые World, Assets и Brush сохраняют существующие границы.

## Измерения

ViewportValidation: фиксированная перспектива, eye (−610, −670, 435), target (0, 0, 55), up +Z, FOV 51°, Lit, сетка включена. Прямой bridge, 960×540 RGBA, render scale уже выражен в конечном extent, DPI к этому вызову не применяется, VSync/лимит Electron не участвуют. 120 кадров прогрева и 600 измеренных ответов. 2 draw, 2 850 треугольников. Raw samples и условия — [bridge.json](../out/stage10-1-01/bridge.json) и [frames.json](../out/stage10-1-01/frames.json).

| Метрика | P50, мс | P95, мс |
|---|---:|---:|
| CPU submit | 0,563 | 0,924 |
| CPU readback + flip | 1,692 | 2,604 |
| GPU GL_TIME_ELAPSED, 600/600 matching tags | 0,052 | 0,089 |
| Native round trip до заполнения буфера Node | 7,012 | 9,606 |
| Интервал завершения запросов | 7,079 | 9,711 |

137,67 последовательных кадров/с за 4,358 с, 285,47 MB/s полезного RGBA, 2 073 600 байт/кадр. Пропусков номеров нативных кадров не обнаружено. Самостоятельное время передачи N/A: round trip включает submit, readback, передачу и парсинг. Private RAM 100 818 944 → 102 985 728 байт, working set 57 942 016 → 60 002 304 байт. Собственный учёт GPU storage 4 414 568 байт. VRAM процесса N/A, фактические dropped frames compositor N/A, present-to-photon и input-to-photon N/A. GPU queries проверяются на availability после уже существующего readback; блокирующий query wait не добавлен.

Live bridge отверг 1280×720 по лимиту 518 400 пикселей, 1920×1080 по пределу extent. Отдельный Renderer-only прогон использует **другую** базовую сцену RenderLab, 6 draw, 1 867 треугольников, 120+600 кадров, без readback/swap, swap interval 0 подтверждён. Его числа позволяют сравнить разрешения внутри этого прогона.

| FBO | CPU P50/P95, мс | GPU P50/P95, мс | Интервал P50/P95, мс | Offscreen FPS |
|---|---:|---:|---:|---:|
| 960×540 | 0,103 / 0,111 | 0,049 / 0,049 | 0,109 / 0,116 | 8 918 |
| 1280×720 | 0,102 / 0,109 | 0,075 / 0,076 | 0,108 / 0,115 | 8 936 |
| 1920×1080 | 0,100 / 0,110 | 0,151 / 0,152 | 0,108 / 0,170 | 5 822 |

Окно Electron на доступном рабочем столе 1440×853, viewport 928×480, интерфейс 100%, render scale 100%, запрошено 24 FPS, наблюдалось 23–24 FPS по HUD. Физический DPI не измерялся. Режимы рабочего стола 1920×1080 и отдельные DPI 125/150% не проверены.

## Подтверждённые дефекты и границы доказательств

- **Picking выбирает удалённую CSG-операцией поверхность.** Два одинаковых Box, сначала Add, затем Subtract. Нативный кадр при выключенной сетке побайтово совпал с пустым, 0 draw. Центральный pick (480, 270) вернул handle 536870913. Причина — в pick входят source solids, в GPU подаётся результат CSG. Обычный клик по видимой внешней стене в редакторе дал ожидаемое выделение. [Воспроизведение](../out/stage10-1-01/reproduction/picking.json)
- **Move и Scale визуально совпадают.** На той же стене и с той же камерой сняты одинаковые линии и круговые наконечники. SVG различает только наличие rotate ring. Видимость SVG поверх стены не учитывает depth OpenGL. [Move](../out/stage10-1-01/editor-move.jpg) · [Rotate](../out/stage10-1-01/editor-rotate.jpg) · [Scale](../out/stage10-1-01/editor-scale.jpg)
- **Сетка меняет вид скачками.** Предварительно собранные 43 линии, границы ±500 до трансформации. Шаг удваивается при пороге экранного расстояния; весь grid model включая цветные оси центрируется в округлённой к шагу точке рядом с целью. Это сдвигает их от мирового начала при панорамировании. Сравнение кадров вблизи/вдали показывает изменение плотности и конечную область. [Близко](../out/stage10-1-01/near.bmp) · [Далеко](../out/stage10-1-01/far.bmp)
- **Плоское освещение воспроизведено.** Стены в Lit имеют слабое разделение света и плоский тон. Shader не вычисляет отбрасываемые тени, а объединённый Brush mesh рисуется одним tint. [Lit](../out/stage10-1-01/lit.bmp) · [Unlit](../out/stage10-1-01/unlit.bmp) · [Wireframe](../out/stage10-1-01/wireframe.bmp)
- **Камера:** существующие тесты подтверждают сохранение eye при free look и target при orbit. Жалоба на смещение позиции в конкретном пользовательском жесте в этом прогоне не воспроизведена. Кадр применяет последнюю запрошенную позу, поэтому задержку реакции и ошибку геометрии камеры следует проверять раздельно.
- **Растягивание:** у canvas object-fit: contain, у overlay preserveAspectRatio="none". Координаты picking нормализуются по holder без учёта фактического прямоугольника изображения. В стабильном размере 928×480 явного растягивания не наблюдалось. Расхождение при промежуточном resize и при отличии aspect ratio округлённого FBO от панели остаётся гипотезой с найденным участком кода.
- Ортографическое изображение получено через тот же GPU-проход. [Top](../out/stage10-1-01/top.bmp) · [Front](../out/stage10-1-01/front.bmp) · [Окно Electron](../out/stage10-1-01/editor-lit.jpg)

## Риски будущего транспорта

- **Дочерний HWND.** Нужно проверить clipping при состыковке панелей, z-order popup/tooltip, capture и focus, согласование DIP↔physical pixels при resize и смене монитора. Пересоздание родителя Electron и остановка subprocess требуют явного порядка отсоединения/уничтожения окна. Нативная поверхность может обойти привычную DOM-композицию.
- **Shared GPU texture.** Проверять конкретные возможности драйвера и формата на целевой GTX 1050 Ti, API/владельцев обеих сторон, узкие права HANDLE, синхронизацию read/write и таймауты, смену размеров, потерю устройства и fallback. Shared GL contexts сами по себе не означают совместимость с Electron compositor. Не считать сокращение копий или отсутствие CPU readback доказанными до измерений и захватов. Прототипы в этом подэтапе не запускались.

## Регрессия и повтор в 10.1.15

Инкрементальный bridge-release, **57/57 CTest Release**, **40/40 npm test**, TypeScript и production build прошли. Реальные native-live, native-viewport и native-soak прошли. Логи находятся в `out/stage10-1-01`. Изменение кода ограничено диагностикой GPU query по opt-in запросу bridge и сценарием замера.

```powershell
cmake --build --preset bridge-release
ctest --preset windows-release --output-on-failure
$bin = (Resolve-Path out/windows-msvc/bin/Release).Path
node UI/Electron/tests/native-viewport-baseline.cjs "$bin/StratumEditorGpuTest.exe" out/stage10-1-01
& "$bin/StratumRenderLab.exe" --bench --width 960 --height 540 --out out/stage10-1-01/renderer-540
& "$bin/StratumRenderLab.exe" --bench --width 1280 --height 720 --out out/stage10-1-01/renderer-720
& "$bin/StratumRenderLab.exe" --bench --width 1920 --height 1080 --out out/stage10-1-01/renderer-1080
```

Для 10.1.15 сохранить Brush Workshop, фиксированные pose, framebuffer, режим, warmup, N и нагрузку; отдельно снять штатное окно при эквивалентных настройках, повторить на каждом поддерживаемом backend и указать изменения разрешения. Сравнивать одинаковые границы CPU/GPU/RPC и включать данные compositor или инструментальную input-to-photon оценку только при доступной методике.

**Ручной чек-лист.** В уже открытом ViewportValidation выбрать наружную стену, сравнить W/E/R, затем проверить Perspective/Top/Front и Lit/Unlit/Wireframe. Колесом приблизить/отдалить grid, панорамировать и посмотреть на оси. Для проверки отклика выполнить чистое вращение с ПКМ и отдельно orbit с Alt+ЛКМ. Подтвердить приёмку фразой **«утверждаю»** либо перечислить, что нужно **«исправить»**.

## 10.1.15 replay

The current replay is `UI/Electron/tests/native-final-viewport.cjs`, invoked by `Build-And-Run.ps1 -FinalQA`. It preserves the old Brush Workshop measurement inputs and warmup/sample count without asserting the historical incorrect CSG-picking behavior. The newer ViewportValidation fixture is a separate workload. See `VIEWPORT_BENCHMARKS.md`. No current Windows measurements are present until the script runs.
