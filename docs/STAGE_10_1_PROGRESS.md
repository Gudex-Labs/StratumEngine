# Stage 10.1 — журнал

| ID | Статус | Изменения | Результат |
|---|---|---|---|
| 10.1.01 Audit & Baseline | Принят пользователем | Диагностический auditTiming в native bridge, native-viewport-baseline.cjs, локальная копия ViewportValidation, отчёт | CTest 57/57, Node 40/40, typecheck/build, реальные GPU-запуски и открытый редактор |
| 10.1.02 Native Win32 HWND | Блокер для штатного вывода, отчёт ожидает приёмки | Экспериментальная поверхность Win32/SDL, внутренний контракт bridge, маршрутизация Electron, тесты дескриптора и геометрии | 1 000 swap в стандартной конфигурации без видимой сцены, ещё 1 000 с видимой сценой при `--disable-direct-composition`. Видимый child перекрывает gizmos. Штатный `binary` сохранён. |
| 10.1.02 HWND Revision | Ожидает приёмки | Прозрачная область Chromium, HWND как штатный вывод, нативный цикл, ввод, выбор, gizmos, HUD и менеджер перекрытий | Brush Workshop отображается без флагов Chromium. GPU readback тестов вынесен в отдельный инструмент. |

| 10.1.02 HWND Hardening | Ожидает приёмки | Нативный размер кадра, защищённая очередь ввода, отмена drag при смене поверхности/меню, усиление HWND smoke test | Portable C++ PASS, Node 44/44; Windows GPU и ручная проверка не выполнены в среде подготовки патча |

[Патч HWND Hardening](STAGE_10_1_02_HWND_HOTFIX.md)

[Методика, команды, ограничения и ручной чек-лист](STAGE_10_1_BASELINE.md)

[Устройство HWND, команды, измерения, результаты и ограничения](PRESENTATION_BACKENDS.md)

## Final integration update

The rows above describe historical experiments; current production HWND supersedes the initial binary prototype. The intermediate decisions are described in the numbered stage reports. For 10.1.03/04 no separate acceptance record is present in this local journal; no shared GPU texture production backend is claimed. Other early/intermediate approvals should be reconciled with the author's actual review history rather than inferred from later code. The final acceptance explicitly covers the current architecture and remaining limitations.

| ID | Integration | Evidence |
|---|---|---|
| 10.1.05–06 | Native camera, orthographic and focus | See individual stage reports and Windows regression |
| 10.1.07–08.5 | HDR, AA, preview lighting, cascades, backend abstraction, Vulkan, API selection | See stage reports; current OpenGL/Vulkan HWND |
| 10.1.09–10 | Procedural grid, native picking, contours | Existing tests and stage reports |
| 10.1.11–12 | Native translation and rotation | 10.1.12 approved, 8/10; prior status from acceptance history |
| 10.1.13 | Scale, independent snap and group transactions | Author approved, 8/10; 63 Node tests and all listed Windows checks reported PASS |
| 10.1.14 | Toolbar, five view modes, Game View and presets | Author approved, 8/10; 27 listed checks reported PASS including 67 Node tests and both HWND APIs |
| 10.1.15 | Separate validation scene, final QA in Build-And-Run, real UI and long soak, reconnect mode fix | Accepted 2026-12-04: 73/73 local Node tests before author review; native QA and both soaks reported PASS; author confirmed Hotfix 04 works, IPC errors gone, editor stable. No fresh full QA log attached. |

[Final regression](STAGE_10_1_15.md) · [Benchmark protocol](VIEWPORT_BENCHMARKS.md) · [Current architecture](STAGE_10_1.md)


**Stage 10.1 closed by author decision.** Stage 11 transition authorized. Original 50-stage roadmap scope for Stage 11 must be recovered before implementation.
