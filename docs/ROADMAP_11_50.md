# Stratum Engine — восстановленный план 11–50

Дата: 2026-12-04. Первые десять основных этапов и дополнительные этапы 10.1 приняты пользователем. Это реконструкция, разрешённая пользователем, а не дословно восстановленный первоначальный план. Сохраняем исходные ограничения из Stage01/DEPENDENCIES.md: Jolt 16+, Recast/Detour 28+, miniaudio 31+, GameNetworkingSockets 36+; OpenGL/Vulkan, без DirectX; Core не зависит от подсистем. Новые внешние зависимости требуют отдельной проверки лицензии, версии и целесообразности. Каждый этап отдельно реализуется, проверяется и утверждается; переход только по решению автора.

## GEN II — Interactive

| Stage | Название | Статус |
| --- | --- | --- |
| 11 | Material System | Утверждён |
| 12 | Surface & Texture Editing | Утверждён (12.1, 12.2 Hotfix 03) |
| 12.M | Material Editor — дополнительный gate | 12.M.4a ожидает пользовательской приёмки. Прогресс MaterialX, Texture v2 и последующих фаз описан в [журнале системы материалов](MATERIAL_SYSTEM_PROGRESS.md) |
| 13 | Mesh Import Pipeline | Заблокирован до приёмки Material Editor 12.M |
| 14 | Model Editor | План |
| 15 | Collision Geometry | План |
| 16 | Jolt Physics Integration | План |
| 17 | Rigid Bodies & Constraints | План |
| 18 | Character Controller | План |
| 19 | Input & Gameplay Framework | План |
| 20 | Play In Editor | План |

## GEN III — Advanced

| Stage | Название | Статус |
| --- | --- | --- |
| 21 | Scripting Runtime | План |
| 22 | Gameplay Components | План |
| 23 | Skeletal Animation | План |
| 24 | Animation Editor | План |
| 25 | Particle & Effects System | План |
| 26 | World Compilation | План |
| 27 | BSP / PVS Visibility | План |
| 28 | Navigation — Recast & Detour | План |
| 29 | Baked Lighting & Lightmaps | План |
| 30 | Cinematic Editor | План |

## GEN IV — Production

| Stage | Название | Статус |
| --- | --- | --- |
| 31 | Audio Engine — miniaudio | План |
| 32 | Spatial Audio & Sound Editor | План |
| 33 | Game UI Framework | План |
| 34 | Resource Streaming | План |
| 35 | Asset Cooking & Packaging | План |
| 36 | Networking — GameNetworkingSockets | План |
| 37 | Multiplayer Replication | План |
| 38 | Dedicated Server | План |
| 39 | Save & Load Runtime | План |
| 40 | Game Build & Deployment | План |

## GEN V — SDK & Release

| Stage | Название | Статус |
| --- | --- | --- |
| 41 | Terrain & Large Worlds | План |
| 42 | Advanced Rendering | План |
| 43 | Post Processing | План |
| 44 | Performance Profiler | План |
| 45 | Editor Extensions & SDK | План |
| 46 | Import / Export Tools | План |
| 47 | Project Templates & Samples | План |
| 48 | Optimization & Security Audit | План |
| 49 | Documentation & Release Candidate | План |
| 50 | Stratum Engine 1.0 | План |

## Границы Stage 11–12

Stage 11 — базовый переиспользуемый asset материала, редактирование, назначение на Mesh Renderer, транзакция уровня, сохранение. Материал сохраняет снимок параметров, не динамическую ссылку. Stage 12 — работа с поверхностями Brush/CSG, импортом текстур, UV, переходом к ссылочной модели материалов по мере готовности; конкретные требования уточнить при переходе. Расширенный PBR/шейдерный граф, физически корректный metal/roughness, сложный импорт не заявляются реализованными Stage 11.
