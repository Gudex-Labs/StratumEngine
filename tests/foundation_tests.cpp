#include <stratum/core/module_manager.hpp>
#include "services.hpp"

#include <Windows.h>
#include <winioctl.h>
#include <algorithm>
#include <array>
#include <iostream>
#include <map>
#include <sstream>
#include <thread>

namespace {
using namespace stratum;
using namespace std::chrono_literals;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

void contains(std::string_view text, std::string_view pattern) {
    require(text.find(pattern) != text.npos, "Expected output: " + std::string(pattern));
}

void reject(const auto& operation, std::string_view diagnosis = {}) {
    try { operation(); }
    catch (const std::exception& error) {
        if (!diagnosis.empty()) contains(error.what(), diagnosis);
        return;
    }
    throw std::runtime_error("Expected operation to fail: " + std::string(diagnosis));
}

struct Temp {
    fs::path path;
    explicit Temp(std::string_view scenario)
        : path(fs::temp_directory_path() / (L"Stratum тест " + from_utf8(scenario).native() + L" " +
               std::to_wstring(GetCurrentProcessId()) + L"-" +
               std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        require(fs::create_directory(path), "create isolated UTF-8 test directory");
    }
    ~Temp() {
        std::error_code error;
        fs::remove_all(path, error);
        if (error) std::cerr << "Test temporary directory cleanup: " << error.message() << '\n';
    }
};

struct FakeClock : Clock {
    Nanoseconds value{};
    Nanoseconds now() const override { return value; }
};

void clock_test() {
    FakeClock fake;
    FixedClock schedule(fake, 10ms, 50ms, 3);
    fake.value = 8ms;
    const auto partial = schedule.advance();
    require(partial.dt == 8ms && partial.steps == 0 && schedule.until_next() == 2ms, "partial step");
    fake.value = 5ms;
    require(schedule.advance().dt == 0ms, "monotonic guard");
    fake.value = 13ms;
    require(schedule.advance().steps == 1 && schedule.until_next() == 7ms, "carry fractional step");
    fake.value = 121ms;
    const auto pause = schedule.advance();
    require(pause.clamped && pause.dt == 50ms && pause.steps == 3 && pause.dropped == 2 &&
                schedule.until_next() == 7ms, "clamp plus bounded catch-up");
    reject([&] { FixedClock invalid(fake, 0ns, 1ms, 1); }, "limits");
    SteadyClock sys;
    const auto before = sys.now();
    require(sys.now() >= before, "Windows steady clock");
}

void config_test(const fs::path& dir) {
    const auto initial = resolve_settings(Profile::editor, {}, dir, dir);
    require(initial.profile == Profile::editor && initial.module_dir == dir / "modules" &&
            initial.log_level == Level::info && initial.tick_hz == 60 && !initial.ticks, "defaults");

    const auto config_file = dir / L"настройки.json";
    replace_text(config_file, R"({"schema":1,"profile":"runtime","ticks":9,"log_level":"warn",
                                  "module_dir":"внешние модули","tick_hz":100})");
    const std::vector<std::string> args{"--headless", "--config", utf8(config_file), "--ticks", "5",
                                        "--log-level", "debug"};
    const auto settings = resolve_settings(Profile::editor, parse_command(args), dir, dir);
    require(settings.profile == Profile::headless && settings.ticks == 5 &&
            settings.log_level == Level::debug && settings.module_dir == dir / L"внешние модули" &&
            settings.tick_hz == 100, "defaults/config/CLI precedence and UTF-8 path");
    save_settings(config_file, settings);
    Command cli;
    cli.config = config_file;
    const auto loaded = resolve_settings(Profile::editor, cli, dir, dir);
    require(loaded.profile == settings.profile && loaded.ticks == settings.ticks &&
            loaded.module_dir == settings.module_dir && loaded.log_dir == settings.log_dir &&
            loaded.tick_hz == settings.tick_hz, "atomic save/reload");
    for (const auto* bad : {R"({"schema":2})", R"({"schema":1,"workers":0})",
                            R"({"schema":1,"schema":1})", R"({"schema":1,"unexpected":true})",
                            R"({"schema":1,"ticks":1.5})", "{"}) {
        replace_text(config_file, bad);
        reject([&] { resolve_settings(Profile::editor, cli, dir, dir); }, "Config ");
        reject([&] { save_settings(config_file, settings); }, "Config ");
        require(read_text(config_file) == bad, "save preserved invalid input");
    }
    for (const auto& bad : {std::vector<std::string>{"--ticks", "-1"}, {"--ticks"}, {"--banana"},
                            {"--ticks", "1", "--ticks", "2"}, {"--log-level", "loud"}}) {
        reject([&] { parse_command(bad); });
    }
}

void logging_test(const fs::path& dir) {
    require(from_utf8(utf8(dir)) == dir, "round-trip Windows path");
    reject([] { from_utf8("\xc0\x80"); });
    Logger logger(dir / L"журнал", Level::info);
    std::ostringstream console;
    auto* previous = std::cout.rdbuf(console.rdbuf());
    struct Restore {
        std::streambuf* buffer;
        ~Restore() { std::cout.rdbuf(buffer); }
    } restore{previous};

    logger.write(Level::debug, "test", "filtered");
    std::vector<std::jthread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] { logger.write(Level::info, "test", "Старт UTF-8"); });
    }
    threads.clear();
    logger.flush();
    const auto result = read_text(logger.path());
    contains(result, "[info] [test] Старт UTF-8");
    require(result == console.str() && std::ranges::count(result, '\n') == 4 &&
            result.find("filtered") == result.npos, "identical intact console and file messages");
    const auto file = dir / L"это файл";
    replace_text(file, "untouched");
    reject([&] { Logger invalid(file, Level::info); });
    reject([&] { read_text(file / "missing"); });
    reject([&] { replace_text(file / "child", "blocked"); });
    require(read_text(file) == "untouched", "path error preserves existing file");
}

void registry_test() {
    detail::Registry entries;
    constexpr std::string_view id = "stratum.test.service";
    const auto function = +[](void* context) { return *static_cast<int*>(context); };
    int state = 23;
    const StratumService service{sizeof(service), 1, &function, &state, sizeof(function)};
    StratumService out{};
    out.size = sizeof(out);
    StratumToken first{}, second{};
    const auto allow = [](detail::Owner owner) { return owner == 1; };
    require(entries.add(1, id, service, first) == STRATUM_OK, "register service");
    require(entries.query(id, 1, out, allow) == STRATUM_NOT_FOUND, "not visible during Initialize");
    require(entries.add(2, id, service, second) == STRATUM_CONFLICT, "conflict");
    auto v2 = service;
    v2.version = 2;
    require(entries.add(2, id, v2, second) == STRATUM_OK, "separate version");
    require(entries.remove(1, second) == STRATUM_NOT_FOUND, "token ownership");
    require(entries.remove(2, second) == STRATUM_OK, "registration token");
    entries.activate(1);
    require(entries.query(id, 1, out, allow) == STRATUM_OK, "query v1");
    require((*static_cast<decltype(&function)>(out.functions))(out.context) == 23, "dispatch service");
    require(entries.query(id, 2, out, allow) == STRATUM_NOT_FOUND &&
            entries.query(id, 1, out, [](auto) { return false; }) == STRATUM_NOT_FOUND, "version and access");
    require(entries.remove(1, first) == STRATUM_WRONG_STATE, "published service immutable");
    entries.remove_owner(1);
    require(entries.size() == 0 && entries.query(id, 1, out, allow) == STRATUM_NOT_FOUND, "owned cleanup");
}

void event_test() {
    detail::Events bus;
    std::vector<int> values;
    struct Handler {
        detail::Events& bus;
        std::vector<int>& values;
        int marker;
        StratumToken token{};
    } first{bus, values, 1}, second{bus, values, 2};

    const auto fn = +[](void* context, const StratumEvent* message) -> StratumResult {
        auto& handler = *static_cast<Handler*>(context);
        if (handler.bus.publish(*message) != STRATUM_WRONG_STATE ||
            handler.bus.unsubscribe(handler.marker, handler.token) != STRATUM_WRONG_STATE) return STRATUM_FAILED;
        handler.values.push_back(handler.marker + *static_cast<const int32_t*>(message->payload));
        return STRATUM_OK;
    };
    const int32_t value = 40;
    StratumEvent event{sizeof(event), 2, "stratum.test.events", &value, sizeof(value)};
    require(bus.subscribe(1, event.id, 2, sizeof(value), fn, &first, first.token) == STRATUM_OK &&
            bus.subscribe(2, event.id, 2, sizeof(value), fn, &second, second.token) == STRATUM_OK, "subscribe");
    event.payload_size = 1;
    require(bus.publish(event) == STRATUM_INVALID && values.empty(), "reject incorrect payload before dispatch");
    event.payload_size = sizeof(value);
    event.version = 1;
    require(bus.publish(event) == STRATUM_OK && values.empty(), "ignore other message versions");
    event.version = 2;
    require(bus.publish(event) == STRATUM_OK && values == std::vector{41, 42}, "token order");
    require(bus.unsubscribe(2, first.token) == STRATUM_NOT_FOUND &&
            bus.unsubscribe(1, first.token) == STRATUM_OK, "unsubscribe by owner");
    bus.remove_owner(2);
    require(bus.publish(event) == STRATUM_OK && values.size() == 2 && bus.size() == 0, "cleanup");
}

void task_test(const fs::path& dir) {
    Logger log(dir, Level::trace);
    detail::Executor pool(1, 1, log);
    struct Signal {
        std::atomic_bool started{};
        std::atomic_bool finished{};
        std::atomic_bool queued{};
    } state;
    pool.add_owner(7);
    const auto wait = +[](void* context, StratumCancelFn cancelled, const void* probe) -> StratumResult {
        auto& signal = *static_cast<Signal*>(context);
        signal.started.store(true);
        while (!cancelled(probe)) std::this_thread::sleep_for(1ms);
        signal.finished.store(true);
        return STRATUM_FAILED;
    };
    const auto mark = +[](void* context, StratumCancelFn, const void*) -> StratumResult {
        static_cast<Signal*>(context)->queued.store(true);
        return STRATUM_OK;
    };
    require(pool.submit(7, wait, &state) == STRATUM_OK, "submit");
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!state.started.load() && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(1ms);
    require(state.started.load(), "worker ran");
    require(pool.submit(7, mark, &state) == STRATUM_OK && pool.submit(7, mark, &state) == STRATUM_BUSY,
            "bounded queue");
    pool.cancel_and_drain(7);
    require(state.finished.load() && !state.queued.load() && pool.pending() == 0, "cancel and drain");
    require(pool.submit(7, mark, &state) == STRATUM_WRONG_STATE, "retired owner");
    pool.stop();
    require(pool.pending() == 0, "worker pool joined");
    log.flush();
    contains(read_text(log.path()), "[error] [tasks] Owner 7 returned 5");
}

void manifest(const fs::path& path, std::string_view id, std::string_view dll, std::string_view dependencies = "",
              std::string_view provides = "", unsigned abi = 1, std::string_view profiles = R"("headless")") {
    std::ostringstream data;
    data << R"({"schema":1,"id":")" << id << R"(","version":"0.1.0","abi":)" << abi
         << R"(,"library":")" << dll << R"(","profiles":[)" << profiles
         << R"(],"dependencies":[)" << dependencies << R"(],"provides":[)" << provides << "]}";
    replace_text(path, data.str());
}

void graph_test(const fs::path& dir) {
    const auto a = dir / "a.module.json";
    const auto b = dir / "b.module.json";
    replace_text(dir / "a.dll", "not a real PE");
    replace_text(dir / "b.dll", "not a real PE");
    manifest(a, "stratum.a", "a.dll");
    manifest(b, "stratum.a", "b.dll");
    reject([&] { load_plan(dir, Profile::headless); }, "Duplicate module ID");
    manifest(b, "stratum.b", "A.dll");
    reject([&] { load_plan(dir, Profile::headless); }, "Duplicate module DLL");
    constexpr auto to_c = R"({"id":"stratum.c","version":"0.1.0","required":true})";
    manifest(b, "stratum.b", "b.dll", to_c);
    reject([&] { load_plan(dir, Profile::headless); }, "missing dependency stratum.c");
    manifest(b, "stratum.b", "b.dll", R"({"id":"stratum.c","version":"0.1.0","required":false})");
    require(load_plan(dir, Profile::headless).size() == 2, "absent optional dependency");
    manifest(b, "stratum.b", "b.dll", R"({"id":"stratum.a","version":"0.2.0","required":true})");
    reject([&] { load_plan(dir, Profile::headless); }, "version mismatch");
    manifest(b, "stratum.b", "b.dll", R"({"id":"stratum.a","version":"0.1.0","required":true})");
    manifest(a, "stratum.a", "a.dll", R"({"id":"stratum.b","version":"0.1.0","required":true})");
    reject([&] { load_plan(dir, Profile::headless); }, "stratum.a -> stratum.b -> stratum.a");
    manifest(a, "stratum.a", "a.dll", "", R"({"id":"test.service","version":1})");
    manifest(b, "stratum.b", "b.dll", "", R"({"id":"test.service","version":1})");
    reject([&] { load_plan(dir, Profile::headless); }, "Declared service conflict");
}

void paths_test(const fs::path& dir) {
    const auto file = dir / "paths.module.json";
    for (auto name : {"../outside.dll", "C:/outside.dll", "inner/module.dll", "a.dll:stream", "NUL.dll",
                      "space .dll", "bad.txt", "a\\\\outside.dll", ".dll", "a.dll "}) {
        manifest(file, "stratum.paths", name);
        reject([&] { load_plan(dir, Profile::headless); }, "Invalid DLL filename");
    }
    manifest(file, "stratum.paths", "missing.dll");
    reject([&] { load_plan(dir, Profile::headless); }, "Cannot access module file");

}


void reparse_test(const fs::path& dir) {
    const auto root = dir / "trusted";
    const auto target = dir / "outside";
    const auto junction = root / "escape.dll";
    fs::create_directories(junction);
    fs::create_directory(target);
    replace_text(target / "sentinel", "outside");

    // Win32 mount-point buffer. Offsets and lengths are bytes relative to paths.
    struct MountPoint {
        DWORD tag;
        WORD data_length;
        WORD reserved;
        WORD substitute_offset;
        WORD substitute_length;
        WORD print_offset;
        WORD print_length;
        wchar_t paths[4096];
    } buffer{};
    static_assert(offsetof(MountPoint, paths) == 16);
    const auto display_name = fs::canonical(target).native();
    const auto native_name = L"\\??\\" + display_name;
    const auto first = native_name.size() + 1;
    const auto total = first + display_name.size() + 1;
    require(total <= std::size(buffer.paths), "Junction target exceeds fixture buffer");
    buffer.tag = IO_REPARSE_TAG_MOUNT_POINT;
    buffer.data_length = static_cast<WORD>(8 + total * sizeof(wchar_t));
    buffer.substitute_length = static_cast<WORD>(native_name.size() * sizeof(wchar_t));
    buffer.print_offset = static_cast<WORD>(first * sizeof(wchar_t));
    buffer.print_length = static_cast<WORD>(display_name.size() * sizeof(wchar_t));
    std::ranges::copy(native_name, buffer.paths);
    std::ranges::copy(display_name, buffer.paths + first);

    const auto handle = CreateFileW(junction.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    require(handle != INVALID_HANDLE_VALUE, "Open isolated junction fixture");
    DWORD bytes{};
    const auto result = DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, &buffer, 8u + buffer.data_length,
                                        nullptr, 0, &bytes, nullptr);
    const auto error = GetLastError();
    CloseHandle(handle);
    require(result, "Set isolated junction reparse point, Win32 status=" + std::to_string(error));
    require(read_text(junction / "sentinel") == "outside", "Junction resolves outside root");
    manifest(root / "escape.module.json", "stratum.paths", "escape.dll");
    reject([&] { load_plan(root, Profile::headless); }, "non-reparse");
    require(fs::remove(junction) && read_text(target / "sentinel") == "outside", "Remove isolated junction");
}

void stage(const fs::path& root, const fs::path& shipped) {
    for (auto name : {"StratumDiagnostics", "StratumSampleCounter"}) {
        fs::copy_file(shipped / (std::string(name) + ".dll"), root / (std::string(name) + ".dll"));
        fs::copy_file(shipped / (std::string(name) + ".module.json"),
                      root / (std::string(name) + ".module.json"));
    }
}

void order(std::string_view text, std::initializer_list<std::string_view> sequence) {
    size_t start = 0;
    for (const auto token : sequence) {
        const auto at = text.find(token, start);
        require(at != text.npos, "Expected ordered phase: " + std::string(token));
        start = at + token.size();
    }
}

void rollback_test(const fs::path& dir, const fs::path& shipped, const fs::path& fixtures, bool fail_start) {
    stage(dir, shipped);
    const auto name = fail_start ? "FixtureStartFailure.dll" : "FixtureInitFailure.dll";
    fs::copy_file(fixtures / name, dir / name);
    manifest(dir / "fixture.module.json", "stratum.fixture.failure", name,
             R"({"id":"stratum.sample.counter","version":"0.1.0","required":true})",
             R"({"id":"stratum.fixture.service","version":1})");
    Logger log(dir, Level::debug);
    SteadyClock clock;
    ModuleManager manager(log, 1, {}, clock);
    reject([&] { manager.start(dir, Profile::headless); }, fail_start ? "Start failed" : "Initialize failed");
    const auto resources = manager.resources();
    require(resources.services == 0 && resources.subscriptions == 0 && resources.tasks == 0, "rollback resources");
    log.flush();
    const auto lines = read_text(log.path());
    contains(lines, "Service registration conflict");
    contains(lines, "Injected failure with a running task and a queued task");
    contains(lines, "Task drained before Shutdown");
    require(lines.find("Queued callback ran unexpectedly") == lines.npos, "queued task cancelled");
    if (fail_start) order(lines, {"[stratum.fixture.failure] Start", "[stratum.fixture.failure] Stop",
                                "[stratum.fixture.failure] Shutdown", "[stratum.sample.counter] Stop"});
    else require(lines.find("[stratum.fixture.failure] Stop") == lines.npos &&
                 lines.find("[stratum.sample.counter] Start") == lines.npos, "init failed before Start phase");
    order(lines, {"[stratum.fixture.failure] Shutdown", "[stratum.fixture.failure] Destroy",
                  "[stratum.fixture.failure] Unload", "[stratum.sample.counter] Shutdown",
                  "[stratum.diagnostics] Shutdown"});
    require(GetModuleHandleW(from_utf8(name).c_str()) == nullptr, "fixture was unloaded");
}

void abi_entry_test(const fs::path& dir, const fs::path& fixtures) {
    const auto path = dir / "bad.module.json";
    replace_text(path, "{");
    reject([&] { load_plan(dir, Profile::headless); }, "Manifest ");
    manifest(path, "stratum.fixture.failure", "bad.dll", "", "", 5);
    reject([&] { load_plan(dir, Profile::headless); }, "Manifest ABI mismatch");
    manifest(path, "stratum.fixture.failure", "bad.dll");
    reject([&] { load_plan(dir, Profile::headless); }, "Cannot access module file");

    Logger log(dir, Level::debug);
    SteadyClock clock;
    for (const auto name : {"FixtureBadAbi.dll", "FixtureNoEntry.dll"}) {
        fs::copy_file(fixtures / name, dir / name);
        manifest(path, "stratum.fixture.failure", name);
        require(load_plan(dir, Profile::headless).size() == 1, "discovery is offline and doesn't query");
        ModuleManager manager(log, 1, {}, clock);
        const auto error = name == std::string_view("FixtureBadAbi.dll") ? "Invalid module ABI" : "Missing entry point";
        reject([&] { manager.start(dir, Profile::headless); }, error);
        require(GetModuleHandleW(from_utf8(name).c_str()) == nullptr, "failed module was unloaded");
    }
}

void lifecycle_test(const fs::path& dir, const fs::path& shipped) {
    stage(dir, shipped);
    Logger log(dir, Level::debug);
    SteadyClock clock;
    ModuleManager manager(log, 1, {}, clock);
    manager.start(dir, Profile::headless);
    manager.tick(1, 1000000);
    manager.tick(2, 1000000);
    manager.stop();
    manager.stop();
    log.flush();
    order(read_text(log.path()), {"[stratum.diagnostics] Load", "[stratum.sample.counter] Load",
          "[stratum.diagnostics] Create", "[stratum.sample.counter] Create",
          "[stratum.diagnostics] Initialize", "[stratum.sample.counter] Initialize",
          "[stratum.diagnostics] Start", "[stratum.sample.counter] Start",
          "Diagnostics v1 service resolved", "[stratum.diagnostics] Tick", "[stratum.sample.counter] Tick",
          "[stratum.diagnostics] Tick", "[stratum.sample.counter] Tick", "[stratum.sample.counter] Stop",
          "Counter=2", "[stratum.sample.counter] Shutdown", "[stratum.sample.counter] Unload",
          "[stratum.diagnostics] Stop", "[stratum.diagnostics] Shutdown", "[stratum.diagnostics] Unload"});
    require(manager.resources().services == 0, "normal cleanup");
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 4) throw std::invalid_argument("Expected scenario, shipped modules and fixture directory");
        const std::string scenario = stratum::utf8(argv[1]);
        Temp temp(scenario);
        const auto& dir = temp.path;
        const stratum::fs::path shipped(argv[2]);
        const stratum::fs::path fixtures(argv[3]);
        const std::map<std::string, std::function<void()>> cases{
            {"clock", clock_test}, {"config", [&] { config_test(dir); }},
            {"logging", [&] { logging_test(dir); }}, {"registry", registry_test}, {"events", event_test},
            {"tasks", [&] { task_test(dir); }}, {"graph", [&] { graph_test(dir); }},
            {"reparse", [&] { reparse_test(dir); }}, {"paths", [&] { paths_test(dir); }}, {"abi_entry", [&] { abi_entry_test(dir, fixtures); }},
            {"rollback_init", [&] { rollback_test(dir, shipped, fixtures, false); }},
            {"rollback_start", [&] { rollback_test(dir, shipped, fixtures, true); }},
            {"lifecycle", [&] { lifecycle_test(dir, shipped); }}
        };
        cases.at(scenario)();
        std::cout << "PASS " << scenario << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
