# ADR 0005 — Владение OpenGL-контекстом и ABI

**Принято для Stage 03.** Editor-профиль загружает PlatformSDL, затем Renderer, затем RenderDemo. Манифесты задают точные версии зависимостей. Core сохраняет существующий ABI и порядок запуска. Headless-профиль использует прежние модули.

PlatformSDL публикует отдельный `stratum.platform.opengl` v1. Существующий `stratum.window` v1 сохраняет таблицу и оконную семантику, если слот ещё свободен. Выбор графического окна передаётся PlatformSDL первым вызовом Renderer Initialize. В этот момент PlatformSDL Initialize уже завершён. Само создание окна, установка GL-атрибутов и make-current выполняются в PlatformSDL до загрузки dispatch Renderer. Так один SDL-владелец обслуживает оба контракта и запуск с обычным окном остаётся доступен потребителям window v1.

Renderer хранит типизированные GL-указатели до Shutdown. Все обращения к видеоподсистеме идут на потоке создания модулей. После Stop в порядке обратной топологии Renderer удаляет GPU-ресурсы, снимает debug callback и очищает dispatch. Затем PlatformSDL удаляет контекст и окно. Ранний отказ Initialize тоже проходит через Shutdown. Указатели SDL, OpenGL names и C++ объекты через ABI не передаются.

RenderDemo отвечает за сцену. UI/Foundation использует существующие публичные APIs Core для событий и fixed tick и представляет один результат Renderer за одну итерацию. [Архитектура Renderer](../RENDERER_ARCHITECTURE.md)
