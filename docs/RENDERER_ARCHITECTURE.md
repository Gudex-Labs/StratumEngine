# Renderer 0.1.0

Editor-профиль связывает модули через C ABI. Manifest ID `stratum.renderer` 0.1.0 зависит от `stratum.platform.sdl` 0.1.0, `stratum.render.demo` 0.1.0 зависит от Renderer. Штатные маркеры `module.cmake` и `tool.cmake` включают модули и RenderLab. EditorHost делегирует UI/Foundation запуск и кадры. Inspector читает манифесты. Headless Runtime работает с Diagnostics и SampleCounter без графики.

| Компонент | Ответственность |
|---|---|
| PlatformSDL | Единственный статический SDL3, окно, текущий контекст, события, реальные пиксели, swap |
| Renderer | GL 4.5 Core dispatch, DSA-ресурсы, forward pass, offscreen, presentation, debug callback и GPU timer |
| RenderDemo | Исходная геометрия и текстуры, Stratum Math камеры и модели, base и stress |
| UI/Foundation | Клавиши, fixed simulation, кадр после обновления, один swap, пауза на minimize |
| RenderLab | Реальный GPU smoke с чтением пикселей, откат, 20 циклов, TGA и Release benchmarks |

Контекст запрашивается у PlatformSDL на main thread с 4.5 Core, double buffer, depth 24, stencil 8 и sRGB-capable. Debug разрешает единственный повтор без debug-атрибута. Библиотека Windows OpenGL загружается по системному пути, функции получаются через SDL. Renderer сверяет версию, профиль, флаги, кодирование back buffer и возможности драйвера. Callback синхронный, журналирует severity/type/id, ограничивает текст до 600 символов и подробный журнал до 64 сообщений. Счётчики продолжают обновляться после этого лимита. Medium performance выделен для QA. В Release `glGetError` проверяется при аллокациях, readback, diagnostics и teardown.

Offscreen содержит `GL_SRGB8_ALPHA8` и `GL_DEPTH24_STENCIL8`. Resize создаёт и проверяет новую пару вложений до замены старой. Смешивание отключено. Линии рисуются с depth test и отключённой записью глубины. Представление вызывает fullscreen triangle, который считывает offscreen texture. Таймер `GL_TIME_ELAPSED` охватывает команды Begin–End, включая fullscreen pass, когда есть drawable. Кольцо имеет 64 query. Опрос читает результат после проверки availability. Бенчмарк отдельно ограничивает число кадров в работе до 16. [GL Registry](https://registry.khronos.org/OpenGL/index_gl.php), [SDL_GL_GetProcAddress](https://wiki.libsdl.org/SDL3/SDL_GL_GetProcAddress)

Окно использует фактические пиксели SDL. VSync запрашивается на 1, при 0 или недоступном 1 включается ограничение 120 Гц на UI-потоке. Minimize и пустой drawable пропускают весь render/swap и ждут 32 мс между проверками событий. Переходы focus журналируются. Конечный режим `--frames` ожидает drawable до 15 секунд и проверяет количество успешных swap.

[ADR 0005](adr/0005-gl-context.md) · [SDK](RENDERER_SDK.md) · [Соглашения](RENDER_CONVENTIONS.md)
