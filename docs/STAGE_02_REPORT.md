# Stratum Engine · технический отчёт Stage 02 Math Engine

**Версия этапа** `0.1.0-math.1`  
**Дата проверки** 2 декабря 2026 года, Europe/Moscow  
**Статус** Критерии M01–M25 выполнены. Утверждение автора ожидается.

## Объём и исходное состояние

Запрос автора утвердил Stage 01 и поручил реализацию только Math Engine в существующем проекте. Из пакета `CODEX_PROMPT.md` использован как ТЗ на состав и границы, `MATH_CONVENTIONS.md` как пространственный контракт, `ACCEPTANCE.md` как критерии приёмки. README пакета описывает передачу задания, `FOUNDATION_BASELINE.md` фиксирует состав Foundation, а `REFERENCES.md` указывает справочники.

Перед изменениями выполнены существующие 19 тестов в Debug и Release. Git-репозитория в рабочей папке не было, доступ к метаданным `.git` ограничен режимом рабочей среды. Зафиксированы SHA-256 всех 91 файла исходного проекта. После работы совпали 87 файлов, включая Core, C ABI, корневой CMake, прежние модули, UI, хосты, ModuleInspector, presets и pins. Четыре изменившихся файла перечислены в разделе поставки. [Исходные SHA-256](../out/stage02-qa/foundation-baseline.sha256.json), [сравнение SHA-256](../out/stage02-qa/foundation-hashes-after.json).

## Архитектура и API

`StratumMath` — C++20 static target в `modules/Math`, alias `Stratum::Math`. Каталог распознаётся существующим CMake discovery по `module.cmake`. У библиотеки нет DLL и манифеста. Используются стандартная библиотека C++ и SSE2 intrinsics. `StratumMathTests` и `StratumMathBench` независимо линкуют target. Одиннадцать изолированных translation units в `StratumMathHeaderChecks` проверяют самостоятельность публичных заголовков. Дополнительный translation unit включает Windows.h с активными макросами SDK перед Math и проверяет AABB и имена плоскостей Frustum. ABI загружаемых модулей остаётся v1.

- Scalar и vector API охватывает углы, интерполяцию, сравнения, Vec2/3/4 и DVec3, нормирование по масштабу, проекции и ортонормальный базис.
- Mat3/4 используют column-major и векторы-столбцы. Инверсия проверяет pivot относительно масштаба строки, конечность и остатки. TRS сохраняет точную аффинную композицию, проверяет разложение и выделяет отражение на оси X. Кватернионы охватывают Hamilton product, Euler в порядке Rz·Ry·Rx, каноническую ветвь gimbal lock и кратчайшие nlerp/slerp.
- Пространственные запросы охватывают Ray, Segment, Plane, Triangle, Sphere, AABB, OBB и Frustum. SAT использует 15 кандидатных осей. Проекция и camera helpers работают в RH_NO с viewport top-left. Переводы cm ↔ m и RH Z-up ↔ RH Y-up выполняются явно.
- Random реализует PCG XSH-RR 64/32 с явными seed/stream и rejection для целых. Восемь замеряемых вариантов охватывают шесть групп операций, включая два сравнения с SSE2.

[Контракт пространств](MATH_CONVENTIONS.md), [Math API и примеры](MATH_API.md), [ADR 0004](adr/0004-math-conventions.md).

## Сборка и тесты

Среда — Windows 11 21H2 x64, build 22000.2538, AMD Ryzen 7 1700 (16 логических потоков), GeForce GTX 1050 Ti 4 ГиБ, 8 ГБ RAM. CMake 4.5.0-rc2, Visual Studio Build Tools 2022 17.14.44, MSVC 19.44.35229, v143, Windows SDK 10.0.26100.0. В песочнице процессы MSBuild запускались с `TrackFileAccess=false`. Кеш закреплённых зависимостей был локальным.

| Сборка | Foundation до | Foundation после | Math | Ошибки и пропуски в итоговом прогоне |
|---|---:|---:|---:|---:|
| Обычный Debug | 19/19 | 19/19 | 20/20 | 0 / 0 |
| Обычный Release | 19/19 | 19/19 | 20/20 | 0 / 0 |
| Headless Debug | — | 19/19 | 20/20 | 0 / 0 |
| Headless Release | — | 19/19 | 20/20 | 0 / 0 |

Обычные Debug и Release собраны с `--clean-first`. После упрощения скалярных операций Mat3/4 обе конфигурации во всех деревьях пересобраны и повторно проверены. Headless настроен отдельным preset без SDL и Editor. Адресный санитайзер MSVC на отдельном Release прошёл 19 тестов Math и CLI, интеграция с Foundation проверена в обычных сборках. UBSan **NOT RUN**. При включённом `STRATUM_MATH_FORCE_SCALAR` отдельно прошли batch и bench_cli.

```powershell
$env:TrackFileAccess = 'false'
cmake --preset windows-msvc --fresh
cmake --build --preset windows-debug --clean-first
ctest --preset windows-debug --output-on-failure
cmake --build --preset windows-release --clean-first
ctest --preset windows-release --output-on-failure
cmake --preset windows-headless --fresh
cmake --build out/windows-headless --config Debug --parallel 3
ctest --test-dir out/windows-headless -C Debug --output-on-failure
cmake --build out/windows-headless --config Release --parallel 3
ctest --test-dir out/windows-headless -C Release --output-on-failure
```

- Baseline. [Debug JUnit](../out/stage02-qa/baseline-debug.xml), [Release JUnit](../out/stage02-qa/baseline-release.xml).
- Обычный Debug. [Конфигурация](../out/stage02-qa/main-configure.log), [чистая сборка](../out/stage02-qa/main-debug-build.log), [сборка после оптимизации](../out/stage02-qa/main-debug-rebuild.log), [CTest](../out/stage02-qa/main-debug-test.log), [JUnit](../out/stage02-qa/main-debug.xml).
- Обычный Release. [Чистая сборка](../out/stage02-qa/main-release-build.log), [сборка после оптимизации](../out/stage02-qa/main-release-rebuild.log), [CTest](../out/stage02-qa/main-release-test.log), [JUnit](../out/stage02-qa/main-release.xml).
- Headless Debug. [Конфигурация](../out/stage02-qa/headless-configure.log), [сборка](../out/stage02-qa/headless-debug-build.log), [сборка после оптимизации](../out/stage02-qa/headless-debug-rebuild.log), [CTest](../out/stage02-qa/headless-debug-test.log), [JUnit](../out/stage02-qa/headless-debug.xml).
- Headless Release. [Сборка](../out/stage02-qa/headless-release-build.log), [сборка после оптимизации](../out/stage02-qa/headless-release-rebuild.log), [CTest](../out/stage02-qa/headless-release-test.log), [JUnit](../out/stage02-qa/headless-release.xml).
- Дополнительные проверки. [ASan конфигурация](../out/stage02-qa/asan-configure.log), [ASan сборка](../out/stage02-qa/asan-headers.log), [ASan CTest](../out/stage02-qa/asan-test.log), [ASan JUnit](../out/stage02-qa/asan.xml), [fallback CTest](../out/stage02-qa/fallback-test.log), [fallback JUnit](../out/stage02-qa/fallback.xml).

- Проверка заголовков и финальная пересборка потребителей. [Debug](../out/stage02-qa/main-debug-headers.log), [Release](../out/stage02-qa/main-release-headers.log), [headless Debug](../out/stage02-qa/headless-debug-headers.log), [headless Release](../out/stage02-qa/headless-release-headers.log), [ASan](../out/stage02-qa/asan-headers.log), [fallback](../out/stage02-qa/fallback-headers.log).

ASan настроен через `cmake --preset windows-headless -B out/stage02-asan -DCMAKE_CONFIGURATION_TYPES=Release "-DCMAKE_CXX_FLAGS_RELEASE=/O2 /Ob2 /DNDEBUG /Zi /fsanitize=address" "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/INCREMENTAL:NO /DEBUG"`. Targets `StratumMathTests` и `StratumMathBench` собраны с `--config Release`. CTest выполнялся с `-R '^math\.' -E '^math\.integration$'`, PATH текущего процесса включал MSVC ASan runtime. Fallback использовал новое build tree `out/stage02-fallback`, `-DSTRATUM_MATH_FORCE_SCALAR=ON` и `-R '^math\.(batch|bench_cli)$'`. [MSVC AddressSanitizer](https://learn.microsoft.com/en-us/cpp/sanitizers/asan)

## Численные результаты

Seed `0x5712ba91`, отдельный stream на группу. Ни одного сгенерированного случая не отсеивали. Матрицы сдвигались до ±100 см и использовали ортогональные вращения и шкалы 0,25–4. Вырожденные примеры проверялись отдельно. TRS проверен до ±100 000 см, в том числе с отрицательным масштабом. Проекция сравнивается с аналитическим результатом в диапазоне 20–500 см. Допуски заданы до первого прогона.

| Метрика Release | Выборка | Максимальная ошибка | Допуск теста |
|---|---:|---:|---|
| Vec3 dot | 1200 | 0,000002452 | 1e-5 abs/rel |
| Vec3 cross | 1200 | 0,000001597 | 1e-5 abs/rel |
| Норма Vec3 | 1200 | 0,000000119 | 1e-5 abs/rel |
| Mat4 · inv(Mat4) | 1200 | 0,000006035 | 1e-4 abs |
| inv(Mat4) · Mat4 | 1200 | 0,000021007 | 1e-4 abs |
| Остаток Mat3 | 1200 | 0,000000054 | 1e-4 abs |
| Норма Quaternion | 1200 | 0,000000119 | 2e-5 abs |
| Quaternion rotate vs Rodrigues | 1200 | 0,000001703 | 1e-5 abs/rel |
| Матрица ↔ Quaternion | 1200 | 0,000000066 | 2e-5 по 1 − abs(dot) |
| Euler vs Rz·Ry·Rx | 1200 | 0,000000358 | 1e-5 abs/rel |
| Восстановление TRS | 1200 | 0,000000477 | 2e-5 abs/rel |
| Project → Unproject, см | 1200 | 0,00139215 | max(0,02 см, 1e-4 × view depth) |
| Относительная ошибка project/unproject | 1200 | 0,000001353 | Относительная метрика ряда выше |
| Аналитическая ошибка depth | 1200 | 0,000000114 | 2e-6 abs |
| Vec4 dot scalar / SSE2 | 1201 | 0 | 1e-5 abs/rel |
| Mat4 multiply scalar / SSE2 | 1201 | 0 | 1e-5 abs/rel |
| Vec4 dot к FP64 | 1201 | 0,000000165 | 1e-5 abs/rel |
| Mat4 multiply к FP64 | 1201 | 0,000001238 | 1e-5 abs/rel |

16-байтовые нагрузки SSE2 выполняются только для Vec4 и столбцов Mat4. В тесте 1201 элемента, входы смещены на 4 байта от границы 16, проверены хвост, in-place, частичное наложение и неверные размеры. PCG проверен на золотой последовательности и принудительном rejection. [Метрики Debug и Release](../out/stage02-qa/numerical-metrics.txt), [независимый расчёт PCG](../out/stage02-qa/pcg-reference.txt), [машинные инструкции](../out/stage02-qa/packed-sse-disassembly.log).

## Бенчмарки Release

На указанном Ryzen 7 1700, MSVC v143 `/O2 /fp:precise`, Windows x64 SSE2. Bench использует seed 42 и stream 54, 1021 объект в батче. Число проходов калибруется вне измеряемых раундов. Два прогрева, 12 замеров `steady_clock`, чередование порядка scalar/SSE2. Аллокация, генерация, I/O и checksum находятся вне интервала. Batch variants используют одинаковые данные и количество проходов, с проверкой FP64-эталоном. p95 — nearest rank, при 12 раундах это максимум. Одна операция означает один элемент соответствующей группы. Две сессии выполнены последовательно на рабочем столе после завершения сборок. Окно Foundation находилось в простое.

| Группа / backend | Проходов за раунд | Min, мс | Median, мс | p95, мс | Max, мс | нс/оп | млн оп/с | Scalar / SSE2 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `vec3_dot_cross` / scalar | 4569 | 45,02 | 48,56 | 53,00 | 53,00 | 10,409 | 96,07 | — |
| `vec4_dot` / scalar | 35978 | 69,66 | 71,20 | 84,92 | 84,92 | 1,938 | 515,95 | — |
| `vec4_dot` / sse2 | 35978 | 31,23 | 35,58 | 45,62 | 45,62 | 0,969 | 1032,48 | 2,00× |
| `mat4_multiply` / scalar | 3488 | 73,70 | 78,23 | 96,42 | 96,42 | 21,966 | 45,52 | — |
| `mat4_multiply` / sse2 | 3488 | 21,97 | 23,89 | 30,25 | 30,25 | 6,709 | 149,05 | 3,27× |
| `quaternion_rotate` / scalar | 1429 | 36,77 | 41,28 | 45,10 | 45,10 | 28,291 | 35,35 | — |
| `trs_matrix` / checked_scalar | 237 | 46,39 | 50,20 | 54,48 | 54,48 | 207,448 | 4,82 | — |
| `ray_aabb` / checked_scalar | 162 | 28,13 | 29,62 | 41,91 | 41,91 | 179,057 | 5,58 | — |

В основной и повторной сериях Vec4 dot ускорился в 2,00× и 2,04×, Mat4 multiply — в 3,27× и 3,30×. В повторе медиана SSE2 Mat4 была ниже целевого диапазона 20–100 мс после автокалибровки. Основная серия попала в диапазон для всех восьми вариантов. Выбор SIMD выполняется явно при вызове пакетного API.

Перед финальной проверкой публичные имена плоскостей Near/Far закреплены как nearPlane/farPlane, чтобы избегать макросов Windows SDK. Первый замер показал избыточную стоимость скалярной матричной цепочки с промежуточными векторами и проверками индексов. Скалярный kernel переведён на проход по столбцам напрямую. Итоговая таблица использует этот скалярный путь. [Проверка известных результатов](../out/stage02-qa/bench-verify.json), [основная серия с raw times и checksums](../out/stage02-qa/bench-release.json), [повторная серия](../out/stage02-qa/bench-release-repeat.json). [x64 SSE2 по умолчанию в MSVC](https://learn.microsoft.com/en-us/cpp/build/reference/arch-x64)

```powershell
.\out\windows-msvc\bin\Release\StratumMathBench.exe --verify --seed 42 --json
.\out\windows-msvc\bin\Release\StratumMathBench.exe --seed 42 --json
.\out\windows-headless\bin\Release\StratumRuntime.exe --headless --ticks 120
.\out\windows-msvc\bin\Release\StratumModuleInspector.exe --profile editor
.\scripts\run-editor.ps1 -Configuration Release
```

`--iterations N` позволяет задать фиксированное число проходов по батчу. Допустимы целые 1..1000000. `--verify` выполняет аналитические проверки и сравнивает 1021 результат каждого SIMD-workload с FP64, без замера. `--help` описывает параметры.

## Headless и оконная регрессия

Самостоятельный запуск headless Release завершился с кодом 0 и сообщениями `Counter=120` и `Stopped ticks=120`. Inspector показал прежние Diagnostics, PlatformSDL и SampleCounter. Импорты headless Runtime и MathBench проверены через `link /dump /dependents`. [Runtime log](../out/stage02-qa/runtime-release.log), [ModuleInspector](../out/stage02-qa/inspector-release.log), [импорты](../out/stage02-qa/headless-imports.log).

Проверены реальные сеансы Release. Первое окно открылось с клиентской областью 1280×720 и изменило её до 1440×829. На кадре разворачивания был виден светлый контур прежней области. При повторном открытии и восстановлении содержимое снова было чёрным. Во втором сеансе журнал подтвердил `Minimized`, `Restored`, `Close requested` после Alt+F4 и штатное `Stopped ticks=1797`. Итоговый Release открыт для проверки автора.

Прогретый запуск до строки `Opened` занял 343,9 мс по таймеру PowerShell с 20-мс опросом журнала. Через 2 с стабилизации и 5,01 с без ввода рабочий набор составил 15,53 МиБ, частная память 3,31 МиБ. Счётчик CPU вырос на 15,62 мс, около 0,019% от 16 логических потоков. У Stage 01 ориентиры составляли 384,1 мс, 15,55 МиБ и 3,41 МиБ. Это интервальные наблюдения одного пустого окна.

Заголовок Foundation и интерфейс сохранены, поскольку это исходники утверждённого Stage 01. [Снимок реального окна](../out/stage02-qa/foundation-window.jpg), [resize и выход](../out/stage02-qa/gui/stratum-5312.log), [minimize/restore/Alt+F4](../out/stage02-qa/gui/stratum-14544.log), [метрики](../out/stage02-qa/gui-metrics.json), [итоговое окно](../out/stage02-qa/gui/stratum-928.log).

## Приёмка M01–M25

| ID | Статус | Проверка |
|---|---|---|
| M01 | PASS | По 19 исходных тестов до и после в обычных Debug/Release, после также в headless. Baseline SHA-256 сохранён. |
| M02 | PASS | Хеши защищённых файлов совпали. Статический Math без манифеста и недопустимых зависимостей. |
| M03 | PASS | Два потребителя, 11 изолированных заголовков и Windows SDK перед Math, layout assertions, обычный и headless build. |
| M04 | PASS | Scalar, NaN/Inf, signed zero, интервалы, wrap, deg/rad, abs/rel. |
| M05 | PASS | Vec2/3/4 и DVec3, analytic/seeded reference, экстремальные нормы, отдельный Vec3 под ASan. |
| M06 | PASS | Column-major Mat3/4, порядок применения, точки и направления, GLSL layout fixture. |
| M07 | PASS | Два остатка Mat4, Mat3, FP64, determinant, scale, singular и unchanged out. |
| M08 | PASS | Кватернионы, Hamilton, inverse, q/−q, matrix/axis-angle, отказ shear/reflection. |
| M09 | PASS | Три Euler-оси ±90°, смешанный порядок и каноническое вращение у gimbal lock. |
| M10 | PASS | Nlerp/slerp, концы, shortest arc, antipodal, near-aligned, недопустимые входы. |
| M11 | PASS | TRS, матричная иерархия, inverse, нормали, reflection, нулевой scale, shear. |
| M12 | PASS | Ray–Plane/Triangle, cull, hits, miss, coplanar, t=0, barycentric, scale. |
| M13 | PASS | Slab, sphere/OBB, segment, inside exit, tangent и отрицательные t. |
| M14 | PASS | Границы, восемь углов, sphere overlap, OBB 15-axis SAT с case разделения только по рёбрам. |
| M15 | PASS | Signed distance, triangle area/normal, ближайшие точки и вырожденные случаи. |
| M16 | PASS | RH_NO, перспективная и ортографическая формы, FOV/aspect, near/far. |
| M17 | PASS | LookAt, project/unproject, screen ray, смещённые viewport, плохой w и singular VP. |
| M18 | PASS | Шесть плоскостей, контакт и классы point/sphere/AABB, повернутый frustum, проверка positive w. |
| M19 | PASS | RH Y-up, det +1, round trip, cross, gravity, rotation conjugation, AABB. |
| M20 | PASS | Шесть независимых golden words PCG, streams, float endpoints и явный rejection. |
| M21 | PASS | SSE2 и scalar fallback, входы без SIMD alignment, нечётные батчи и ошибочные длины, численная сверка. |
| M22 | PASS | Обнаружение StratumMathBench, known answers, invalid flags, две реальные серии и raw JSON. |
| M23 | PASS | Runtime 120, прежний Inspector, отсутствие Math DLL и SDL/UI в headless, неизменные pins и ABI. |
| M24 | PASS | Открытие, resize, minimize/restore, Alt+F4 и повторное открытие реального окна подтверждены артефактами. |
| M25 | PASS | API, conventions, ADR, README, changelog и отчёт с локальными доказательствами. Переход к Stage 03 требует утверждения автора. |

## Поставка

Созданы targets `StratumMath`, `Stratum::Math` (alias), `StratumMathBench`, `StratumMathTests` и `StratumMathHeaderChecks`. Исполняемый Bench находится в `out/windows-msvc/bin/{Debug,Release}` и `out/windows-headless/bin/{Debug,Release}`. Локальные доказательства находятся в `out/stage02-qa`.

Из изменённых файлов Foundation разрешённая правка сборки — добавление `add_subdirectory(math)` в `tests/CMakeLists.txt`. Изменения документации — README.md, CHANGELOG.md и docs/ARCHITECTURE.md. Новые файлы:

```text
docs/adr/0004-math-conventions.md
docs/MATH_API.md
docs/MATH_CONVENTIONS.md
docs/STAGE_02_REPORT.md
modules/Math/CMakeLists.txt
modules/Math/include/stratum/math/basis.hpp
modules/Math/include/stratum/math/batch.hpp
modules/Math/include/stratum/math/geometry.hpp
modules/Math/include/stratum/math/math.hpp
modules/Math/include/stratum/math/matrix.hpp
modules/Math/include/stratum/math/projection.hpp
modules/Math/include/stratum/math/quaternion.hpp
modules/Math/include/stratum/math/random.hpp
modules/Math/include/stratum/math/scalar.hpp
modules/Math/include/stratum/math/transform.hpp
modules/Math/include/stratum/math/vector.hpp
modules/Math/module.cmake
modules/Math/README.md
modules/Math/src/batch_scalar.cpp
modules/Math/src/batch.cpp
modules/Math/src/geometry.cpp
modules/Math/src/internal.hpp
modules/Math/src/matrix.cpp
modules/Math/src/projection.cpp
modules/Math/src/quaternion.cpp
modules/Math/src/transform.cpp
scripts/verify-stage02.ps1
tests/math/bench_cli.cmake
tests/math/CMakeLists.txt
tests/math/geometry.cpp
tests/math/integration.cmake
tests/math/main.cpp
tests/math/matrix_trs.cpp
tests/math/projection_basis.cpp
tests/math/random_batch.cpp
tests/math/rotation.cpp
tests/math/scalar_vector.cpp
tests/math/test.hpp
tests/math/windows_consumer.cpp
tools/MathBench/CMakeLists.txt
tools/MathBench/main.cpp
tools/MathBench/tool.cmake
```

Пределы точности связаны с FP32 хранением, обусловленностью матриц, near/far, обратной проекцией и округлением на границах. Переключение дисплеев с разным DPI и холодный файловый кеш ОС не измерялись. Хеши и отчёты сохранены локально. Stage 02 ожидает утверждения автора.
