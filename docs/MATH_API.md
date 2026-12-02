# Stratum Math API

Подключение в CMake — `target_link_libraries(MyTarget PRIVATE Stratum::Math)`. Публичный include — `<stratum/math/math.hpp>` или отдельный заголовок из таблицы. API находится в `stratum::math`. Статический target не требует настроек на запуске. Значения передаются и хранятся обычными C++ средствами. Для будущих ABI, файлов и сети нужен отдельный формат представления.

## Типы, операции и ошибки

| Заголовок | Типы и функции |
|---|---|
| `scalar.hpp` | `Pi<T>`, `Tau<T>`, `HalfPi<T>`, конверсии углов, `Min/Max/Abs/Sign/Square/IsFinite`, `Clamp/Saturate`, `Lerp/InverseLerp/Remap`, `SmoothStep/SmootherStep`, `NearlyEqual/WrapRadians/MoveTowards` |
| `vector.hpp` | Vec2/3/4, DVec3, арифметика, ComponentMultiply/Divide, Dot/Cross, Perpendicular, Length/LengthSquared/Distance, нормирование, углы, проекция/отражение, Lerp, ограничение и базис |
| `matrix.hpp` | Mat3/4, Identity/Zero, Row/Column/data, арифметика, Transpose/Determinant, checked inverse, аффинные точки и направления, RotationX/Y/Z, Translation/Scale, LinearPart/FromLinear, TryNormalMatrix |
| `quaternion.hpp` | Quaternion и EulerAngles, нормы, inverse/conjugate, Hamilton product, RotateUnit/TryRotate, axis-angle, matrix/Euler, look rotation, shortest-path nlerp/slerp |
| `transform.hpp` | Transform, checked ToMatrix/ComposeAffine/ComposeTRS/DecomposeTRS, обратная матрица, точки, направления и нормали, world/local |
| `geometry.hpp` | Ray, Segment, Plane, Triangle, Sphere, Aabb, Obb, Frustum, HitResult, пересечения и overlap, closest point, bbox, signed distance, barycentric, frustum classification |
| `projection.hpp` | Viewport, ProjectedPoint, TryLookAtRH, RH_NO проекции, NDC/pixel project, unproject и screen ray |
| `basis.hpp` | Чистые cm↔m, world↔Y-up, скорости, ускорения, вращения и AABB |
| `random.hpp` | Random с явным seed/stream, NextU32, NextFloat01 и проверяемые диапазоны |
| `batch.hpp` | Scalar и SSE2 batch для Vec4 dot и Mat4 multiply, `HasSse2Batch` |

`Vec2/3/4` занимают 8/12/16 байт с выравниванием 4, `DVec3` — 24 байта/8, `Mat3/4` — 36/64 байта/4, `Quaternion` — 16 байт/4. Эти типы trivially copyable и standard-layout. Векторы и матрицы по умолчанию нулевые, Quaternion и Transform по умолчанию identity. Доступ по индексу начинается с нуля, неверный индекс приводит к `std::out_of_range`. Порядок `operator()(row,col)` постоянен во всех конфигурациях.

Проверяемая операция возвращает пустой optional, `false` без изменения выходного аргумента или статус `invalid` согласно типу результата. `optional<bool>` различает недопустимый запрос и корректный ответ false. Поля HitResult имеют смысл при статусе hit. `normal` и `barycentric` указывают наличие возвращённого значения. Raw arithmetic следует IEEE 754. Нормирование масштабирует на максимальную абсолютную компоненту и принимает конечный ненулевой вход, включая subnormal. Raw квадрат длины и расстояние могут потерять точность диапазона.

`Clamp` при перевёрнутых или NaN-границах сохраняет вход. `Lerp` использует `std::lerp`, допускает extrapolation и сохраняет конечные endpoints. `InverseLerp` и `Remap` допускают убывающий исходный интервал с ненулевой шириной. `SmoothStep/SmootherStep` принимают долю и насыщают её в [0,1]. `NearlyEqual` отвергает NaN, infinities и недопустимые допуски, затем сравнивает по максимуму абсолютного и относительного допусков. `WrapRadians` возвращает [−π,π), в том числе +π→−π. `MoveTowards` проверяет конечность и неотрицательный maxDelta.

Матрицы обращаются FP64 Gauss–Jordan с выбором pivot относительно максимума строки. Относительный pivot ≤1e-7 означает отказ. Для возвращаемой FP32-матрицы оба произведения проверяются элементwise по `8e-6 * max(1, sum(abs(terms)))`. Это масштабируемый критерий остатка. Он допускает малые и большие масштабы при представимом обратном результате. Разложение TRS сверяет восстановленный линейный блок по 2e-5 от длины соответствующего столбца. Геометрические пороги и порядок пространств описаны отдельно. [Математические соглашения](MATH_CONVENTIONS.md)

Batch-функции принимают spans одинаковой длины и обычное выравнивание C++ типов. SSE2 читает по 16 байт из Vec4 или столбца Mat4, Vec3 остаётся компактным. Матрицы допускают запись на место полного входного span, частичное перекрытие возвращает false до записи. Выбор backend явный. При `STRATUM_MATH_FORCE_SCALAR=ON` функции с суффиксом Sse2 вызывают scalar reference.

## Примеры

Камера с явно заданной областью окна:

```cpp
using namespace stratum::math;
const auto view = TryLookAtRH({0, 0, 20}, {100, 0, 20}, Up);
const auto projection = TryPerspectiveRH_NO(DegreesToRadians(60.0f), 16.0f / 9.0f, 10, 1000);
if (view && projection) {
    const auto vp = *projection * *view;
    const Viewport viewport{100, 40, 1280, 720};
    const auto pixel = TryProject({130, 0, 20}, vp, viewport);
    const auto ray = TryScreenRay({740, 400}, vp, viewport);
}
```

Иерархия, raycast и адаптация физических единиц:

```cpp
using namespace stratum::math;
const Transform parent{{10, 20, 30}, Quaternion::Identity(), {2, 3, 4}};
const auto localToWorld = TryComposeAffine(parent, Transform{});
if (localToWorld) {
    const auto world = TryToWorldPoint(*localToWorld, Forward);
    if (world) {
        const auto local = TryToLocalPoint(*localToWorld, *world);
    }
}

const Aabb box{{10, -3, -3}, {20, 3, 3}};
if (const auto ray = TryRay({}, Forward)) {
    const auto hit = Intersect(*ray, box);
    if (hit.status == QueryStatus::hit) {
        const Vec3 pointMeters = ToYUpMeters(hit.point);
    }
}
const Vec3 gravityMetersPerSecondSquared = ToYUpMetersPerSecondSquared(Vec3{0, 0, -981});
```

## Детерминированный Random

PCG XSH-RR 64/32 начинает с состояния 0, шагает один раз, прибавляет seed и шагает ещё раз. Переход `state = state*6364136223846793005 + (2*stream+1)` вычисляется по модулю 2⁶⁴. Выход использует предыдущее состояние, `x=((state>>18)^state)>>27` с усечением до 32 бит, затем rotate right на `state>>59`. Stream использует младшие 63 бита. У целого диапазона оба конца включаются. Слова ниже `2^32 mod count` отклоняются для устранения modulo bias. Float использует старшие 24 бита в [0,1). В расширенном диапазоне округление верхней границы сдвигается на один representable float внутрь интервала. Невалидный диапазон не расходует состояние. Каждый владелец хранит свой генератор. Для совместного доступа нужна внешняя синхронизация. Воспроизводимость целых результатов не зависит от библиотечных распределений, результаты с тригонометрией сравниваются с допуском. [Статья PCG](https://www.pcg-random.org/paper.html)
