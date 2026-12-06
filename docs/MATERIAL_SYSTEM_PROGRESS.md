# Система материалов Stratum Engine

## План MaterialX

| Пункт | Состояние |
| --- | --- |
| MX.01–03 · Native MaterialX | PASS. Content Browser создаёт нативный `.mtlx`. MaterialXCore проверяет документ, ShaderGen генерирует шейдеры OpenGL и Vulkan. Preview, меши и поверхности Brush используют нативный материал. |
| MX.04a.1 · HDR IBL | PASS. Встроенное студийное окружение даёт диффузное и зеркальное освещение. Проверено на GTX 1050 Ti в обоих API. |
| Hotfix 01 · Manual Material Editor | Автоматическая проверка интерфейса прошла на OpenGL и Vulkan. Тест меняет карты на вкладке Surface, задаёт силу normal map, сохраняет файл и сравнивает пиксели Preview. |
| MX.05 · Professional Node Editor | Готов к приёмке. Визуальный граф редактирует тот же `.mtlx` с типами и значениями из MaterialX NodeDefs. [Инструкция для художника](MATERIAL_TEXTURES.md). |
| MX.06 · Content Browser & World | Готов к приёмке. Материал можно создать прямо из цветовой текстуры и назначить нескольким мешам одной командой. MaterialX Editor и Texture Editor открываются как отдельные окна. Черновик можно проверить в Preview до сохранения. |
| MX.04a.2 · HDRI Settings | В **Window → Environment Lighting** можно выбрать студийный свет или HDRI проекта, задать яркость, поворот и качество отражений. Настройки действуют во вьюпорте и в окне MaterialX на OpenGL и Vulkan. |
| MX.04b · CSM Shadows | Объекты и поверхности Brush с MaterialX принимают каскадные тени во вьюпорте OpenGL и Vulkan. Освещение от HDRI сохраняется в тени. |
| MX.04c · Transparency | В разделе **Surface → Rendering** доступны вырезы по маске, полупрозрачность, аддитивное смешивание и двусторонняя отрисовка. Маски работают в проходах цвета, глубины и теней на OpenGL и Vulkan. |
| MX.07 · Instances, Functions & Async Compilation | Именованные параметры доступны в самом материале. Экземпляры, общие функции и фоновая компиляция остаются в плане. |
| MX.08 · Showcase & Final QA | Предстоит обновить Showcase на нативные материалы и пройти итоговую приёмку. |

## Результат аудита

- MaterialX 1.39.4 загружает стандартную библиотеку. Материал хранит стабильные ID текстур проекта. Текущий профиль поддерживает один непрозрачный Standard Surface на документ и до 16 уникальных текстур. [Нативный формат](MATERIALX_MX02_NATIVE_ASSET.md) · [HDR-освещение](MATERIALX_MX04A1_IBL_FOUNDATION.md).
- Нативный тест окна Vulkan воспроизводил сбой перемещения объекта. Во время повторного запуска входящая клавиша меняла настройки теней. Диагностический сценарий теперь отделяет свои события ввода и вычисляет координаты манипулятора с текущим DPI. Проверки выбора, перемещения, undo и отображённых пикселей прошли.
- В Material Showcase остались ресурсы `.stratummaterial` и экспорт Polished Brass с вложенным `nodegraph`. Текущий нативный редактор принимает плоские документы. Подготовка этой сцены для нативного редактора относится к обновлению Showcase. Локальные правки карты и текстуры Source Lighting Gallery остались в рабочей копии.
- MaterialX, pugixml, SPIRV-Reflect и остальные зависимости перечислены в **Help → About Stratum** и в [уведомлениях о лицензиях](../THIRD_PARTY_NOTICES.md). Графовый редактор использует уже подключённые библиотеки.
- Предпросмотр MaterialX строит кадры во время вращения объекта. В Studio у объекта есть опорная плоскость, а режим Roughness показывает значение на входе шейдера. Скалярные и векторные карты читаются как данные. Один исходный файл можно использовать как цвет и данные в одном графе.

## Архив системы материалов до перехода на нативные документы

Ниже сохранены предыдущие результаты и замеры. Актуальный статус нативного редактора указан в таблице MaterialX. [Аудит прежней системы](STAGE_12_M_COMPLETION_AUDIT.md).

### Состояние фаз

| Фаза | Состояние |
| --- | --- |
| 01. Audit & Baseline | Исходная Release-сборка, Headless, 105 Node.js, 82 Release CTest, 56 Headless CTest, три Vulkan GPU CTest, native Assets, Brush и оба HWND прошли на GTX 1050 Ti. [Исходный отчёт](../out/qa/20261205-144052-506/summary.txt) |
| 02. Dependency Integration | В сборку включены MaterialX v1.39.4 с vendored pugixml 1.9 и DirectXTex may2026. Зафиксированы архивы, конфигурации и уведомления. [Зависимости](THIRD_PARTY_DEPENDENCIES.md) |
| 03. Texture Pipeline | DirectXTex и Texture v2 дают исходный размер, RGBA, sRGB/linear, HDR RGBA16F, импорт и Reimport с сохранением ID. Vulkan пока использует совместимый слой 256 × 256. Форматы GPU BC, mip-настройки и отдельный Texture Editor остаются в работе. |
| 04. PBR Completion | Сохранены существующие GGX, Smith и Schlick, прямой свет и тени. Материалы используют один цветовой семпл. Несколько карт, TBN, normal mapping, IBL и новые render pass остаются в работе. |
| 05. Material Expressions | Вычисляемые выражения Stage 12.M.4a проходят через MaterialX ShaderGen. Процедурные, пространственные и расширенные UV-ноды требуют соответствующих GPU-входов и проверки семантики. |
| 06. Advanced Rendering | В работе режимы смешивания, дополнительные домены и модели, двухстороннее освещение и сортировка прозрачности. |
| 07. Shader Compiler & Runtime | MaterialX выдаёт функции GLSL для обоих API. Существующий Shaderc компилирует Vulkan SPIR-V. Ключи действующих кэшей зависят от сгенерированного кода. Перестановка нод и смена ID текстуры код не меняют. Дисковый кэш, reflection и фоновая компиляция остаются в работе. |
| 08. Instances, Functions & Layers | В работе экземпляры с динамическими переопределениями, функции, слои и коллекции. |
| 09. Professional Editor | Существующее окно Material Editor и его нативный Preview выполняют MaterialX-выражения. Отдельные редакторы Texture и Instance, Dockview и миграция графа остаются в работе. |
| 10. Content Integration | Content Browser поддерживает пакетный импорт, линейные текстуры, Reimport, размеры и обмен `.mtlx`. Нативные связи используют существующие стабильные ID и транзакции уровня. |
| 11. Performance & QA | Создан [Material Showcase](../examples/MaterialShowcase/README.md) с пятью материалами, редактируемыми графами и текстурированным Brush. Полная сцена расширенных возможностей и сводный QA финальной системы остаются в работе. |

## Архитектура и миграция

`.stratummaterial` v1 содержит совместимый дескриптор. Контейнер v2 содержит тот же дескриптор как кэш и авторский JSON-граф v1. Движок проверяет типы, циклы, допустимые значения и пределы 32 ноды, 64 связи, 12 000 байт. Низкоуровневый IR сохраняет типы, идентификаторы нод и привязки. Адаптер Materials строит MaterialX Document из достижимых выражений, разрешает стандартные NodeDefs и через `GlslShaderGenerator` или `VkShaderGenerator` генерирует одну функцию вычисления входов поверхности. В OpenGL сцена привязывает свою текстуру и использует свои GPU vertex, lighting и post-processing стадии. В Vulkan сцена подаёт семпл из существующего массива и компилирует фрагмент через Shaderc. Собственные определения Stratum сохраняют ограниченное сложение, прежний BRDF и режимы диагностического отображения.

Texture v1 `STRTEX01` хранит непрозрачную RGBA8 sRGB 256 × 256 снизу вверх. Texture v2 начинается с восьми байт `STRTEX02`, трёх little-endian `uint32` ширины, высоты и формата, затем содержит тесно упакованные RGBA снизу вверх с непреумноженной альфой. Коды формата `1` sRGB RGBA8, `2` linear RGBA8, `3` linear RGBA16F. Пределы составляют 8192 на ось и 256 МиБ на декодированный ресурс. Импорт получает метаданные из тех же входных байтов, что и декодер. Reimport публикует подготовленный файл атомарной заменой. Обычный просмотр Content Browser сохраняет ревизии неизменённых материалов и текстур. Кэш декодированного содержимого ограничен 64 МиБ и 32 записями. OpenGL использует до 512 МиБ для полноразмерных импортированных текстур в RenderDemo, затем может задействовать слой совместимости. Старые файлы и ID читаются напрямую. Повторный импорт старой текстуры обновляет формат под тем же ID.

## Выражения и обмен

| Выражение | Типы входа и выхода | Пример |
| --- | --- | --- |
| Constant, Scalar Parameter | Число `[0,1]` → Float | `0.45` → Roughness |
| Vector Parameter | Три числа `[0,1]` → RGB | `[0.5, 0.22, 0.08]` → Base Color |
| Multiply | Float/Float или RGB/RGB, Float расширяется до RGB | Texture Sample × `0.5` → Base Color |
| Add | Float или RGB, два постоянных выражения, сумма по компонентам до `1` | `0.35 + 0.7` → `1.0` |
| One Minus | Float или RGB, постоянное выражение того же типа | `1 − 0.2` → Roughness `0.8` |
| Texture Sample | ID текстуры и UV поверхности → RGB | Brick Albedo → Base Color |
| Surface Preset | Имя встроенного пресета → RGB | `brick` → Base Color |
| Reroute | Тип подключённого входа → такой же тип | Перенос сигнала без операции |
| Comment | Редактируемый текст и размеры, выводов нет | Пометка группы параметров |
| Material Output | Base Color и Emissive принимают RGB/Float. Metallic, Specular, Roughness и Ambient Occlusion принимают Float | Metallic `1` и Roughness `0.16` для латуни |

Content Browser экспортирует сохранённый граф командой **Export MaterialX**, создавая соседний `.mtlx`. Двойной щелчок по `.mtlx` в Project Content создаёт `.stratummaterial`; имя назначения должно быть свободно. Поддерживается ограниченное подмножество Standard Surface с Float/RGB, Multiply, ограниченным Add и One Minus. Экспорт сохраняет ID параметров и имена портов. Ссылки `.stratumtexture` записываются относительно документа и разрешаются через реестр Project Content. Для открытия таких текстур в стороннем DCC нужен перенос исходных изображений в читаемом им формате. Layout, комментарии и собственные процедурные Surface Preset находятся за пределами подмножества. Режим импорта исключает внешние XML-включения, DTD и пользовательские реализации; проверяет пути, reparse points, размер документа и сложность полученного графа.

## Матрица API

| Возможность | OpenGL | Vulkan |
| --- | --- | --- |
| Выражения MaterialX и прямой GGX | Нативный фрагмент GLSL | Нативный фрагмент через Shaderc и SPIR-V |
| PNG, JPEG, BMP, TGA, DDS, HDR | Общий импорт DirectXTex | Общий импорт DirectXTex |
| Прямоугольный GPU-ресурс | Исходный размер в пределах GPU и бюджета | Слой совместимости 256 × 256 |
| Linear и HDR | RGBA8 linear и RGBA16F | Конверсия в sRGB RGBA8 для существующего массива |
| Альфа | Сохраняется в ресурсе | Совместимый массив непрозрачен |
| Mipmaps | Mip-цепочка OpenGL при загрузке | Действующий сэмплер и mip-цепочка массива |
| Несколько карт, TBN, IBL | В работе | В работе |

Продолжение начинается с отдельного набора Vulkan-привязок для текстур разного размера и формата, затем с нативных проверок нескольких карт и Normal Map на сфере, кубе и Brush. Это откроет последующие MaterialX выражения, Material Instances и расширение PBR.

## Файлы этого изменения

| Область | Файлы |
| --- | --- |
| Сборка | `CMakeLists.txt`, `Build-And-Run.ps1`, `cmake/Dependencies.cmake`, `cmake/dependencies.lock.json`, `scripts/bootstrap.ps1` |
| Материалы | `modules/Materials/CMakeLists.txt`, `modules/Materials/src/materialx.cpp`, `modules/Materials/include/stratum/materialx_exchange.hpp`, `shader_graph.hpp`, `scene_shader.hpp` |
| Ресурсы | `modules/Assets/CMakeLists.txt`, `manifest.json`, `include/stratum/texture_asset.h`, `src/assets.cpp`, `src/assets.hpp`, `src/module.cpp`, `src/texture_import.cpp`, `src/texture_import.hpp` |
| Нативный рендеринг | `modules/Renderer/include/stratum/renderer.h`, `modules/Renderer/src/resources.cpp`, `modules/Renderer/src/validation.hpp`, `modules/RenderDemo/src/demo.cpp`, `tools/VulkanPreview/graph_source.hpp` |
| Редактор | `UI/Electron/desktop/assets.cjs`, `UI/Electron/src/ContentBrowser.tsx` |
| Тесты | `tests/materials/shader_graph_tests.cpp`, `scene_shader_tests.cpp`, `vulkan_graph_source_tests.cpp`, `UI/Electron/tests/native-assets.cjs`, `texture-fixture.cjs` |
| Пример | `examples/MaterialShowcase/Material Showcase.stratum`, `Maps/Untitled.stratumscene`, `README.md`, `Content/.stratum-assets.json`, пять `.stratummaterial`, `Brick Albedo.stratumtexture` и `Polished Brass.mtlx` |
| Документация и лицензии | `README.md`, `THIRD_PARTY_NOTICES.md`, `docs/THIRD_PARTY_DEPENDENCIES.md`, `docs/MATERIAL_SYSTEM_PROGRESS.md`, `docs/ROADMAP_11_50.md`, `third_party/licenses/DirectXTex.txt`, `MaterialX.txt`, `MaterialX-THIRD-PARTY.md`, `MaterialX-pugixml.txt` |

## Замеры Material Showcase

На Ryzen 7 1700 и GTX 1050 Ti, драйвер 582.78, открытая OpenGL-сцена показала 58 FPS на HUD при 1043 × 478, восьми draw calls и 5 596 треугольниках. За 2,83 с нативный мост в среднем использовал 5,5% одного логического ядра. В выборке были 141,4 МиБ рабочего набора RAM, 199,3 МиБ private bytes и 40,4 МиБ выделенной GPU-памяти для процесса моста. Три выборки `nvidia-smi` показали 8% общей загрузки GPU и 1 253 МиБ общей занятости видеопамяти. Измерения общей загрузки относятся ко всему GPU Windows-сеанса.

В Material Editor на Polished Brass команда **Build SPIR-V** сгенерировала 1 216 байт и 67 SPIR-V инструкций для каждого целевого API. Снимки [Material Showcase](../out/qa/material-showcase-manual/material-showcase.jpg) и [Material Editor после компиляции](../out/qa/material-showcase-manual/material-editor.jpg) находятся в каталоге QA.

В 30 вызовах `compileShaderGraph` для Polished Brass холодный запуск MaterialX занял 84,1 мс. Для 29 последующих вызовов с генерацией обоих GLSL и IPC получены p50 3,12 мс и p95 4,84 мс. Два отдельных запуска `glslc` с записью и чтением файлов заняли 632,9 мс вместе. [Замеры в JSON](../out/qa/material-showcase-manual/metrics.json).

Кадры из обоих API показывают те же пять материалов и текстурированный Brush. На JPEG-снимках средний RGB участка Emissive Ceramic был `220, 56, 145` на обоих API. В участке тела сферы Polished Brass средние RGB были `60,8 / 49,6 / 29,7` в OpenGL и `64,4 / 55,9 / 37,3` в Vulkan. Снимки сделаны с разными размерами GPU Preview, поэтому это проверка эффекта и цвета в интерфейсе. [Vulkan Material Showcase](../out/qa/material-showcase-manual/material-showcase-vulkan.jpg) · [Vulkan Material Editor](../out/qa/material-showcase-manual/material-editor-vulkan.jpg).

## Итоговый QA

`Build-And-Run.ps1 -VulkanPreview -Headless -Benchmark -NoLaunch` завершился успешно. Результаты включают 82/82 Release CTest, 56/56 Headless CTest, 105/105 Node.js, три Vulkan GPU CTest, TypeScript, Vite, Native Assets, Native Brush, Native Levels, Native World, Source Lighting Gallery и оба Native HWND. Тест Materials проверяет генерацию двух GLSL, SPIR-V, детерминизм и `.mtlx` round-trip. Native Assets проверяет импорт всех шести форматов, декодирование BC1, сохранённые HDR и Alpha, чтение Texture v1, Reimport с изменением GPU-пикселей под тем же ID, защищённый обмен `.mtlx` и графы Material Showcase. [Сводка](../out/qa/20261205-153509-007/summary.txt) · [Native Assets](../out/qa/20261205-153509-007/native-assets.log).

Тесты Native сравнили пиксели сферы при изменении Metallic, Roughness, Specular, AO и Emissive. OpenGL на 192 × 192 обнаружил соответственно 5 353, 443, 647 и 5 353 изменившихся пикселей для первых четырёх параметров. Vulkan на 384 × 384 обнаружил 22 096, 1 588, 2 459 и 22 096. Красная эмиссия на чёрной базе дала центральный RGB `231,0,0` в OpenGL и `228,0,0` в Vulkan. Граф на Brush проверен нативными пикселями в OpenGL, а в Vulkan проверкой диапазона подачи Brush без изменения геометрии и сравнением рабочего Showcase. Сохранение связанного графа на Vulkan-кубе изменило красные пиксели на синие и затем восстановило их. [OpenGL HWND](../out/qa/20261205-153509-007/native-hwnd.log) · [Vulkan HWND](../out/qa/20261205-153509-007/native-hwnd-vulkan.log).

Контрольный диагностический OpenGL-прогон на 960 × 540 обработал 3 782 кадра за 30 с с p50 0,625 мс на submit, 1,789 мс на readback и 7,623 мс на полный RPC. Рабочий набор моста вырос с 56 918 016 до 57 802 752 байт. Это профиль диагностического процесса с чтением кадров. Vulkan GPU timestamps в отдельных `preview_hwnd` и `gallery_hwnd` дали 0,167 и 0,372 мс от теней до постобработки при исключённых present и readback. [Диагностический benchmark](../out/qa/20261205-153509-007/native-perf-diagnostic.log) · [Vulkan GPU](../out/qa/20261205-153509-007/03a-vulkan-preview.log).
